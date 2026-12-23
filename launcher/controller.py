"""Halo: DCE launcher controller: every decision and every piece of state of the window, with no toolkit in it (S1 of the launcher GUI work).

launcher.py keeps the logic (config, checks, the checklist, installers, the build runner, updates); this module is what cmd_gui's ~45 closures were: the settings the
window shows, the build thread and its queue, the update flow, launching the emulator. A view (Tk today: launcher/gui_tk.py) draws `model()` and forwards clicks to the
methods below; it never decides anything. The only things a view must provide are the `ui` calls listed here, so a test drives the whole window with a fake:

  ui.say(text) / ui.clear_log()          the log drawer (every page has it, closed until a build or a check writes)
  ui.show_log(open)                      open or close the drawer
  ui.set_status(text) / ui.set_title(text)
  ui.refresh()                           redraw from model()
  ui.select_page(name)                   "play" | "build" | "setup" | "settings"
  ui.after(ms, fn)                       run fn on the window thread later (Tk root.after)
  ui.error(title, text) / ui.info(title, text) / ui.warn(title, text)
  ui.yes_no(title, text) -> bool         ui.yes_no_cancel(title, text) -> True / False / None
  ui.pick(kind, key, initial) -> str     a file or folder dialog; kind "disc_file" | "disc_folder" | "file" | "folder" | "image" | "exe"; "" when cancelled
  ui.close()                             destroy the window

`logic` is the launcher module (or a stand-in): every name used below is looked up on it, so the controller imports nothing from launcher.py and tests can hand in a fake.
Threads: only the build, the update and the update check run on workers; they talk to the window through a queue / a result dict polled with ui.after, so the view only ever
runs on the window thread."""
from __future__ import annotations

import collections
import contextlib
import importlib.util
import os
import queue
import re
import subprocess
import sys
import threading
import time
from pathlib import Path


HINT = "Fetch, install and build output shows here. Copy log puts all of it on the clipboard.\n"


def _sibling(name):
    """A module that lives beside this file, loaded by path (the launcher is a plain folder of scripts, not a package)."""
    spec = importlib.util.spec_from_file_location("launcher_" + name, Path(__file__).with_name(name + ".py"))
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


PLAY_LABELS = {"emulator": "Emulator", "gdemu": "GDemu", "gdrom": "GD-ROM", "build": "Just build"}
SKIPPED = {"gdemu": "Skipped: you play on GDemu.", "gdrom": "Skipped: you play on GD-ROM.", "build": "Skipped: build only."}
LONG_BUILD = "A full build bakes every map at once and takes a long time, often hours. More cores make it faster."
BACKGROUND = "It runs in the background. Keep using the PC. Closing the launcher stops the build."
STEP_LINE = re.compile(r"== Build step (\d+) of (\d+): (.*?)( \(second try\))? ==")
STEP_HEADER = re.compile(r"^\s*={2,3} (.+?) ={2,3}\s*$")   # the line that opens a step of a fetch or an install
GIT_PROGRESS = re.compile(r"^\s*(?:remote: )?(?:Counting|Compressing|Receiving|Resolving|Updating|Checking out)[^:]*:\s+\d+%")


METER_TOKEN = re.compile(r"^(\d+(\.\d+)?[kKMGTP]?|\d+:\d\d(:\d\d)?|-+(:-+)*)$")   # a number, a size, a time or dashes: what a curl meter row holds
SKIPPED_PACKAGE = re.compile(r"^warning: \S+ is up to date -- skipping$")   # pacman, once for every package already there
CHILD_LINE = "\x1f"   # the mark launcher.run_command puts before each line a child printed
# A line that says something went wrong: the word stands alone, so -Wno-error, strerror and error.o do not count.
ERROR_LINE = re.compile(r"(?<![-\w./=])(error|errors|fatal|failed|failure|cannot|unable|not found|no such file|traceback|exception"
                        r"|denied|refused|unexpected|timed out|timeout|too slow)(?![\w/=-]|\.\w)|\*\*\*", re.IGNORECASE)
QUIET_TAIL = 20     # quiet lines kept to show when a step fails
PANEL_CHARS = 110   # the longest line the working panel shows
RAW_LOG_NAME = "launcher-work-last.log"   # beside the serial logs: every line of the last fetch, install or check


def is_error_line(line):
    """True for a child's line the log keeps: it reports an error. Configure's "checking ..." lines are never errors."""
    return not line.startswith("checking ") and ERROR_LINE.search(line) is not None


def progress_report(line):
    """What a line that only reports a transfer means, in one short sentence (curl's meter row, git's percent counter);
    "" for a line that says nothing new (curl's column titles, a meter row with no size yet, pacman's up-to-date notes);
    None for a line the log should keep."""
    text = line.strip()
    parts = text.split()
    if text.startswith("% Total") or text.startswith("Dload  Upload") or SKIPPED_PACKAGE.match(text):
        return ""
    if len(parts) >= 7 and all(METER_TOKEN.match(part) for part in parts):
        if not parts[1][-1].isalpha():   # no size yet, or the few bytes of a redirect page
            return ""
        speed = f"{int(parts[6]) / 1024:.0f} KB/s" if parts[6].isdigit() else f"{parts[6]}/s"
        report = f"Downloading: {parts[2]}% of {parts[1]}, {parts[3]} so far, {speed} on average"
        return report + (", nothing arriving right now" if parts[-1] == "0" else "")
    if GIT_PROGRESS.match(line) and ", done" not in line:
        return text
    return None


class _LineWriter:
    """The text sink of a check: redirect_stdout / redirect_stderr write here; each complete line goes to emit (the window's log)."""

    def __init__(self, emit):
        self.emit = emit
        self.rest = ""

    def write(self, text):
        parts = (self.rest + text).split("\n")
        self.rest = parts.pop()
        for line in parts:
            self.emit(line + "\n")
        return len(text)

    def flush(self):
        if self.rest:
            self.emit(self.rest)
            self.rest = ""


class Controller:
    PUMP_MS = 200
    POLL_MS = 300

    def __init__(self, logic, ui, now=time.time, cores=None, logical=None, clock=None, bake_logical=None):
        self.L = logic
        self.ui = ui
        self.now = now
        self.cores = cores or _sibling("launcher_cores")
        self.logical = max(1, int(logical if logical is not None else self.cores.detect_logical_cores()))
        # bake_limits counts os.cpu_count(): BAKE_RESERVE_THREADS is written against that count, so a PC whose affinity mask is narrower than its cores still bakes with the cores shown
        self.bake_logical = max(self.logical, int(bake_logical if bake_logical is not None else (self.logical if logical is not None else self.cores.bake_logical_cores())))
        self.clock = clock or (lambda t: time.strftime("%H:%M", time.localtime(t)))   # a time of day, for 'Started 21:40'
        L = logic
        self.file_cfg = L.load_file()
        self.cfg = L.load()
        for k, v in L.guess(self.cfg).items():
            if not self.cfg.get(k):
                self.cfg[k] = v
        self.values = {k: self.cfg.get(k, "") for k in L.KEYS}
        if self.values.get("EMU", "") not in L.EMU_CHOICES:
            self.values["EMU"] = ""   # empty = the first emulator found (Flycast first); only a click on a choice saves one
        self.console = bool(L.flycast_console_on(self.file_cfg))
        self.km = bool(L.flycast_km_on(self.file_cfg))   # PLAY checkbox (FLYCAST_KM, #507): Dreamcast mouse + keyboard for Flycast
        self.image = self.file_cfg.get("DC_IMAGE") or str(L.built_image(self.cfg))
        self.status = "Pick your image and emulator, then Play. Close any running emulator game first."
        self.building = False
        self.stop = {"on": False, "proc": None}   # the Stop button / closing the window ends the running build step and its children
        self.emulator = {"proc": None}            # the emulator this window started: one at a time
        self.bba = {"proc": None, "log": None}    # F-BBA-BOOT: tools/bba_boot.py, the game on a Dreamcast over the Broadband Adapter
        self.updating = False
        self.checking = False
        self.worker_busy = False    # an install, a fetch or a check runs on its worker thread (_run_worker)
        self.worker_thread = None
        self._work = None           # (name, failure text) of the running worker
        self._work_t0 = 0.0         # when it started, the step its log is on now, and what a transfer reports right now
        self._work_step = ""
        self._work_report = ""
        self._work_lines = None
        self._work_tail = collections.deque(maxlen=QUIET_TAIL)   # the last quiet lines of the step, shown when it fails
        self._work_log = ""         # the file that holds every line of the run, quiet ones too
        self.badge = ""
        self.auto_update = L.update_choice(self.file_cfg) is True
        self.shown = self.fields()   # what each field showed when it was last filled or saved: a field that differs was edited on hardware
        self._lines = None
        self.progress = None        # the running build: {step, total, label, t0, cores}
        self.build_error = None     # (line 1, line 2) of the last build that did not finish, shown under the Build title

    # ---- state ---------------------------------------------------------------------------------------------------------
    def playing(self):
        p = self.emulator["proc"]
        return p is not None and p.poll() is None

    def fields(self):
        return dict(self.values)

    def current(self):   # what the fields say right now, without writing anything
        return {**self.L.load(), **{k: v for k, v in self.fields().items() if v.strip()}}

    def set_value(self, key, value):   # a field edited by the view (typing, a Browse dialog)
        self.values[key] = value

    def grab(self):
        L = self.L
        if self.worker_busy:   # an install or a check is writing config.local now: nothing is saved over its writes; _finish_work saves the window's edits
            return L.load()
        now = self.fields()
        c = L.gui_config_to_save(self.file_cfg, now, self.image, L.built_image({**self.cfg, **{k: v for k, v in now.items() if v.strip()}}),
                                 edited={k for k, v in now.items() if v != self.shown.get(k)})
        c.update({k: v for k, v in L.load_file().items() if k in L.UPDATE_KEYS})   # the update check writes these behind the window
        c["FLYCAST_CONSOLE"] = "1" if self.console else "0"
        c["FLYCAST_KM"] = "1" if self.km else "0"
        L.save(c)
        self.file_cfg = L.load_file()
        self.shown.update(now)
        return L.load()

    def set_setting(self, key, value):
        was = self.values.get(key)
        self.values[key] = value
        self.grab()
        self.ui.refresh()
        if key == "PLAY_MODE" and value == "gdrom" and was != "gdrom" and self.L.GDROM_WARNING:
            self.ui.info("Halo: DCE", self.L.GDROM_WARNING)

    def set_status(self, text):
        self.status = text
        self.ui.set_status(text)

    # ---- the page models -----------------------------------------------------------------------------------------------
    # ---- cores (BAKE_RESERVE_THREADS, launcher_cores.py) -----------------------------------------------------------------------
    def threads(self):
        """Cores a build may use, as the Build page shows them: a saved BAKE_RESERVE_THREADS wins, else the recommendation."""
        return self.cores.chosen_threads(self.file_cfg, self.logical, self.bake_logical)

    def set_threads(self, n):
        """The - / + buttons and a build start: write BAKE_RESERVE_THREADS now (every control saves as it changes); a running build keeps the cores it started with."""
        (low, high), _ = self.cores.budget_range(self.logical)
        c = self.cores.set_threads(self.L.load_file(), max(low, min(high, int(n))), self.logical, self.bake_logical)
        self.L.save(c)
        self.file_cfg = self.L.load_file()
        self.ui.refresh()

    def cores_model(self):
        (low, high), note = self.cores.budget_range(self.logical)
        n = max(low, min(high, self.threads()))
        rec = max(low, min(high, self.cores.recommend_threads(self.logical)))
        return {"use": n, "of": high, "min": low, "max": high, "can_dec": n > low, "can_inc": n < high, "recommended": rec, "free": max(0, self.logical - rec), "note": note,
                "recommend_text": f"Recommended: {rec}. Keeps {max(0, self.logical - rec)} free for you.",
                "hint": ("Fewer cores: a slower build, the PC stays easy to use." if n <= rec else "More cores: a faster build, the PC may feel slow.")}

    def last_build_text(self):
        t = self.cores.last_build_text(self.file_cfg)
        return f"Last build on this PC: {t}." if t else None

    # ---- the page models: what a view draws -----------------------------------------------------------------------------------
    def elapsed_text(self):
        t = max(0, int(self.now() - self.progress["t0"])) if self.progress else 0
        h, rest = divmod(t, 3600)
        return f"{h}:{rest // 60:02d}:{rest % 60:02d}" if h else f"{rest // 60}:{rest % 60:02d}"

    def build_model(self):
        L = self.L
        c = self.current()
        content = L.build_content(c)
        m = {"title": "Building" if self.building else "Build an image", "building": self.building, "error": self.build_error,
             "content": {"options": [(k, L.CONTENT_NAMES[k]) for k in L.CONTENTS], "selected": content, "enabled": not self.building},
             "cores": self.cores_model(), "long": LONG_BUILD, "background": BACKGROUND, "last": self.last_build_text(), "button": "BUILD",
             "button_enabled": not (self.worker_busy or self.updating),   # a fetch, an install or a check runs: Build waits for it
             "subtitle": (L.CONTENT_NAMES[content].split(" +")[0] + ".") if self.building else "Makes a disc image from your discs."}
        m["work"] = self.work_model()
        if m["work"]:
            m["title"] = "Working"
            m["subtitle"] = f"{self._work[0]} is running. Build waits for it."
        if self.building and self.progress:
            p = self.progress
            m["progress"] = {"label": p["label"], "step": p["step"], "total": p["total"], "elapsed": self.elapsed_text(), "fraction": (max(1, p["step"]) - 1) / max(1, p["total"]),
                             "text": f"Step {p['step']} of {p['total']}   \u00b7   {self.elapsed_text()}", "started": f"Started {self.clock(p['t0'])} \u00b7 {p['cores']} core{'' if p['cores'] == 1 else 's'}"}
        return m

    def play_model(self):
        L = self.L
        c = self.current()
        mode = L.play_mode(c)
        image = Path(self.image.strip().strip('"')) if self.image.strip() else None
        have = bool(image and image.is_file())
        m = {"mode": mode, "playing": self.playing(), "console": {"on": self.console, "enabled": bool(L.console_allowed(c))},
             "km": {"on": self.km, "enabled": bool(L.console_allowed(c))}, "other": "Other image..."}
        if mode in L.COVER_MODES:   # F-GDEMU-COVER: one product number, one cover in openMenu: the player picks which
            m["cover"] = {"title": "Cover in the GDemu menu", "options": [(r, r) for r in L.COVER_REGIONS], "selected": self.cover_region(c),
                          "link": "Write it to GDMENU Card Manager"}
        if not have:
            m.update(state="noimage", title="No image yet", line="Build one to play.", button="BUILD", action="build", link=None)
            return m
        stamp = time.strftime("%d %b, %H:%M", time.localtime(image.stat().st_mtime)).lstrip("0")
        m.update(title=image.stem, built=f"Built {stamp}")
        m["bba"] = {"label": "Stop the Dreamcast session (BBA)" if self.bba_running() else "Boot on Dreamcast (BBA)", "enabled": not self.building}
        if mode == "emulator" and any(L.emulator_exe(c, e) for e in L.EMULATORS):
            name = (c.get("EMU") if c.get("EMU") in L.EMULATORS else next(e for e in L.EMULATORS if L.emulator_exe(c, e))).capitalize()
            m.update(state="ready", emulator=name, button="PLAYING" if self.playing() else "PLAY", action="play", enabled=not (self.building or self.playing()), line=None, link=None)
        elif mode == "emulator":
            m.update(state="noemu", line="No emulator set up.", button="OPEN IMAGE FOLDER", action="folder", link="Set up an emulator to play here.", link_page="setup")
        elif mode == "gdemu":
            m.update(state="gdemu", line="You play on GDemu.", button="OPEN IMAGE FOLDER", action="folder", note="Copy it to your GDemu.", link=None)
        elif mode == "gdrom":
            m.update(state="gdrom", line="You play on GD-ROM.", button="OPEN DISC FOLDER", action="folder", note="Testing only: CD-R does not work yet. Use Flycast." if L.GDROM_WARNING else "Burn both images to CD-R.", link=None)
        else:
            m.update(state="build", line="You build only.", button="OPEN IMAGE FOLDER", action="folder", note="Your image is in the output folder.", link=None)
        return m

    def settings_model(self):
        L = self.L
        v = self.values
        log_dir = str(L.serial_log_dir({**self.current(), "FLYCAST_LOG_DIR": self.file_cfg.get("FLYCAST_LOG_DIR", "")})) if hasattr(L, "serial_log_dir") else ""
        item = lambda key, label, value=None: {"key": key, "label": label, "value": v.get(key, "") if value is None else value}
        groups = [("Discs", [item("HALO_XISO", "Halo CE"), item("HALO2_XISO", "Halo 2"), item("HALO2_MMP_XISO", "Halo 2 Map Pack (optional)")]),
                  ("Tools", [item("KOS_BASE", "KallistiOS"), item("KOS_CC_BASE", "Compiler")]),
                  ("Emulators", [item("FLYCAST_EXE", "Flycast"), item("DC_EMU", "Demul")]),
                  ("Output", [item("DC_OUT", "Images"), item("FLYCAST_LOG_DIR", "Serial log folder", self.file_cfg.get("FLYCAST_LOG_DIR") or log_dir)]),
                  ("Dreamcast (BBA)", [dict(item("DC_IP", "Console IP", self.file_cfg.get("DC_IP", "")), text=True)])]
        return {"groups": [{"title": t, "items": its} for t, its in groups], "auto_update": self.auto_update, "badge": self.badge, "updating": self.updating,
                "actions": [("Check everything", self.check_everything), ("Fetch source repos", self.fetch_repos), ("Fetch Tools", self.get_tools)]}

    def setup_model(self):
        """The seven (eight with How will you play) steps in the order a player does them: done / current / skipped / pending, each with its actions."""
        L = self.L
        c = self.current()
        steps = {s["id"]: s for s in L.checklist(c)}
        mode = L.play_mode(c)
        nxt = L.next_step(list(steps.values()))
        order = ["mode", "disc_ce", "disc_h2", "tools", "emulator", "content", "build", "play"]
        rows = []
        for sid in order:
            s = steps.get(sid)
            if s is None and sid != "emulator":
                continue
            if s is None:   # the emulator step does not exist for GDemu / GD-ROM / build only: shown skipped
                rows.append({"id": sid, "title": "Emulator", "detail": SKIPPED.get(mode, "Skipped."), "state": "skipped", "actions": [{"label": "Set one up anyway", "fn": self.get_flycast, "enabled": not self.worker_busy}]})
                continue
            state = "done" if s["ok"] else "current" if s is nxt else "pending"
            row = {"id": sid, "title": s["title"], "detail": s["detail"], "state": state,
                   "actions": [{"label": a, "fn": fn, "enabled": fn is not None and not (self.building and sid == "play") and not self.worker_blocks(fn)} for a, fn in self.actions_for(s, mode)]}
            if sid == "mode":
                row["options"] = [(m, PLAY_LABELS.get(m, m), m == mode) for m in L.MODES]
                row["detail"] = None
                row["actions"] = []
            rows.append(row)
        steps_count = len(rows)   # the optional Map Pack step below is not one of the steps counted
        at = next((i for i, r in enumerate(rows) if r["id"] == "disc_h2"), None)
        if at is not None:
            rows.insert(at + 1, self.map_pack_row(c))
        return {"title": "Set up", "rows": rows, "next_id": nxt["id"] if nxt else None, "next": f"Next: {nxt['title']}" if nxt else "Everything is ready.",
                "subtitle": f"{'Eight' if steps_count == 8 else str(steps_count)} steps, once.",
                "queue": {"label": "Set up everything", "fn": self.set_up_everything, "enabled": not (self.worker_busy or self.building or self.updating)}}

    def map_pack_row(self, cfg):
        """The optional Halo 2 Map Pack disc as an indented step under Halo 2: filled dot and its path when chosen, a dash when not
        (the Map Pack maps then stay out of the build and the menu)."""
        path = cfg.get("HALO2_MMP_XISO", "").strip().strip('"')
        chosen = bool(path)
        return {"id": "disc_mmp", "sub": True, "title": "Map Pack (optional)", "state": "done" if chosen else "skipped",
                "detail": (path if len(path) <= 36 else "..." + path[-33:]) if chosen else "Not chosen: its maps are left out.",
                "actions": [{"label": "Change..." if chosen else "Choose...", "fn": lambda: self.choose("HALO2_MMP_XISO"), "enabled": True},
                            {"label": "Folder...", "fn": lambda: self.choose("HALO2_MMP_XISO", True), "enabled": True}]}

    def built_text(self):   # the file is the truth: a build finishing, or the emulator holding the old image, shows here
        return "Image " + self.L.image_built(self.image.strip().strip('"'))

    def first_page(self):   # everything set up: open on the Play page, else on Set up
        nxt = self.L.next_step(self.L.checklist(self.current()))
        return "play" if not nxt or nxt["id"] == "play" else "setup"

    def actions_for(self, step, mode):
        L = self.L
        sid = step["id"]
        if sid in ("disc_ce", "disc_h2"):
            key = "HALO_XISO" if sid == "disc_ce" else "HALO2_XISO"
            # Xbox discs are the only input. MCC (PC) installs are not build input (docs/BUILD.md): shown, never wired in.
            pack = (("Map Pack ISO (optional)...", lambda: self.choose("HALO2_MMP_XISO")),) if sid == "disc_h2" else ()
            return (("Xbox ISO...", lambda: self.choose(key)), ("Xbox folder...", lambda: self.choose(key, True))) + pack + (
                    ("MCC (PC): not supported", None),)
        if sid == "tools":
            return (("Fetch Tools", self.get_tools),)
        if sid == "mode":
            return tuple((L.MODE_NAMES[m] + (" *" if step["ok"] and m == mode else ""), lambda m=m: self.set_setting("PLAY_MODE", m)) for m in L.MODES)
        if sid == "content":
            chosen = L.build_content(self.current())
            return tuple((L.CONTENT_NAMES[c] + (" *" if c == chosen else ""), lambda c=c: self.set_setting("BUILD_CONTENT", c)) for c in L.CONTENTS)
        if sid == "emulator":
            return (("Get Flycast", self.get_flycast),) + tuple(
                (name + (" *" if self.values.get("EMU") == key else ""), lambda key=key: self.set_setting("EMU", key))
                for name, key in (("Flycast", "flycast"), ("Demul", "demul"), ("Ask me", "ask")))
        if sid == "build":
            return (("Stop build", self.stop_build),) if self.building else (("Build game", self.start_build),)
        return (("Play", self.launch),) if mode == "emulator" else (("Open output folder", self.open_output),)

    # ---- dialogs that fill a field ---------------------------------------------------------------------------------------
    def choose(self, key, folder=False):
        cur = self.values.get(key) or str(self.L.ROOT)
        initial = cur if Path(cur).is_dir() else str(self.L.ROOT)
        p = self.ui.pick("disc_folder" if folder else "disc_file", key, initial)
        if p:
            self.values[key] = p
            self.ui.refresh()

    def browse(self, key):   # the Settings page's Browse button
        if key == "DC_IP":   # F-BBA-BOOT: typed, not browsed
            self.ask_ip()
            return
        cur = self.values.get(key) or str(self.L.ROOT)
        kind = "disc_file" if key in {"HALO_XISO", "HALO2_XISO", "HALO2_MMP_XISO"} else "file" if key in self.L.FILE_KEYS else "folder"
        p = self.ui.pick(kind, key, cur)
        if p:
            self.values[key] = p
            self.save_setting(key, p)

    def save_setting(self, key, value):   # a typed or browsed value on the Settings page: saved as it changes
        self.values[key] = value
        if key in ("FLYCAST_LOG_DIR", "DC_IP"):   # not KEYS fields: they live in config.local beside the others
            c = self.L.load_file()
            c[key] = value
            self.L.save(c)
            self.file_cfg = self.L.load_file()
        else:
            self.grab()
        self.ui.refresh()

    def set_console(self, on):
        self.console = bool(on)
        self.grab()
        self.ui.refresh()

    def set_km(self, on):
        self.km = bool(on)
        self.grab()
        self.ui.refresh()

    def browse_exe(self, key):
        cur = self.values.get(key, "")
        p = self.ui.pick("exe", key, str(Path(cur).parent) if cur else str(self.L.ROOT.parent))
        if p:
            self.values[key] = p
            self.ui.refresh()

    def browse_image(self):
        current = Path(self.image)
        p = self.ui.pick("image", None, str(current.parent if current.parent.is_dir() else self.L.ROOT / "out"))
        if p:
            self.image = p
            self.set_status("Image selected. Ready to play.")
            self.ui.refresh()

    # ---- the installers (their console prompts become dialogs) ---------------------------------------------------------------
    def ask(self, prompt):
        if prompt.startswith("Install Flycast"):
            return "1" if self.ui.yes_no("Install Flycast", "Download the official Flycast release zip? (No: build from source, which is long)") else "2"
        return "y" if self.ui.yes_no("Halo: DCE", prompt.replace(" [y/N] ", "")) else "n"

    def reload_after_install(self):
        """Installers write config.local themselves: take their values into the window, then save what the window kept while they ran
        (self.shown still holds what was last saved, so those edits show up as edits)."""
        old, self.file_cfg = self.file_cfg, self.L.load_file()
        for k, v in self.L.installed_values(old, self.file_cfg, self.fields()).items():
            self.values[k] = v
        self.grab()
        self.ui.refresh()

    # ---- the workers: an install, a fetch or a check runs on its own thread; the window never waits for it -------------------
    def worker_blocks(self, fn):
        """True while a worker runs and `fn` must wait for it: another fetch or install, and the build (the SETUP and BUILD buttons read this)."""
        return self.worker_busy and fn in (self.get_tools, self.get_flycast, self.start_build)

    def work_model(self):
        """What the Build page shows while a fetch, an install or a check runs: the step it is on and how long it has run."""
        if not (self.worker_busy and self._work):
            return None
        seconds = max(0, int(self.now() - self._work_t0))
        hours, rest = divmod(seconds, 3600)
        clock = f"{hours}:{rest // 60:02d}:{rest % 60:02d}" if hours else f"{rest // 60}:{rest % 60:02d}"
        return {"name": self._work[0], "label": self._work_step or self._work[0], "text": f"Running {clock}", "report": self._work_report}

    def _can_start_work(self):
        if self.building or self.updating or self.worker_busy:
            self.ui.info("Halo: DCE", "Something else is running. Wait for it to finish, then try again.")
            return False
        return True

    def _run_worker(self, name, work, failed=None):
        """Run work(emit, ask) on a worker thread; it returns an exit code (None counts as 0). Its lines go to the log and its questions
        open as dialogs on the window thread, through a queue the window pumps (the build's shape), so the window keeps moving."""
        if not self._can_start_work():
            return
        self.worker_busy = True
        self._work = (name, failed)
        self._work_t0, self._work_step, self._work_report = self.now(), name, ""
        self._work_tail.clear()
        self.ui.select_page("build")   # the log drawer is drawn on the Build page only
        self.ui.clear_log()
        self.ui.show_log(True)
        self.set_status(f"{name}...")
        lines = self._work_lines = queue.Queue()

        def ask_from_worker(prompt):   # a dialog must open on the window thread: the pump below shows it and wakes the worker
            box = {"answer": "n", "done": threading.Event()}
            lines.put(("ask", prompt, box))
            box["done"].wait()
            return box["answer"]

        raw = self._open_raw_log()

        def emit(text):
            if raw:
                raw.write(text[1:] if text.startswith(CHILD_LINE) else text)
            lines.put(("text", text))
        emit.marks_children = True   # run_command sends a child's lines behind CHILD_LINE: the pump keeps the errors only

        def run():
            code = 1
            try:
                code = work(emit, ask_from_worker) or 0
            except Exception as exc:   # a missing tool or a bad path must not leave the window stuck in "busy"
                emit(f"\n{name} could not run: {exc}\n")
            finally:
                if raw:
                    raw.close()
                lines.put(("done", code))
        self.worker_thread = threading.Thread(target=run, daemon=True)
        self.worker_thread.start()
        self.ui.refresh()
        self._pump_work()

    def _pump_work(self):
        """Take what the worker queued: its text, its questions (dialogs open here, on the window thread), its end. The pump is scheduled
        again even when one dialog or line fails, and a failed question still wakes the worker (with the default answer)."""
        lines = self._work_lines
        finished = False
        try:
            while True:
                try:
                    kind, value, *extra = lines.get_nowait()
                except queue.Empty:
                    break
                if kind == "ask":
                    try:
                        extra[0]["answer"] = self.ask(value)
                    finally:
                        extra[0]["done"].set()
                elif kind == "text":
                    self._take_text(value)
                else:
                    finished = True
                    self._finish_work(value)
                    break
        finally:
            if not finished:
                self.ui.after(self.PUMP_MS, self._pump_work)

    def _open_raw_log(self):
        """The file every line of the run goes to (the window shows errors and results only); None when it cannot be written."""
        try:
            folder = Path(self.L.serial_log_dir(self.current()))
            folder.mkdir(parents=True, exist_ok=True)
            self._work_log = str(folder / RAW_LOG_NAME)
            return open(self._work_log, "w", encoding="utf-8", errors="replace", buffering=1)
        except (AttributeError, OSError, TypeError, ValueError):
            self._work_log = ""
            return None

    def _take_text(self, text):
        """One piece of worker text. The log shows the launcher's own lines (steps, results, questions) and a child's error lines.
        What a child printed otherwise only moves the panel: a transfer reports its progress, any other line is what it works on."""
        if text.startswith(CHILD_LINE):
            self._take_child_line(text[1:])
            return
        header = STEP_HEADER.match(text)
        if header and ": failed" in header.group(1):
            self._show_tail()
        self.ui.say(text)
        if header and ": " not in header.group(1):   # "== X: done ==" closes a step, it does not open one
            self._work_step, self._work_report = header.group(1), ""
            self._work_tail.clear()

    def _take_child_line(self, line):
        report = progress_report(line)
        if report is not None:   # a transfer meter: the panel keeps the latest
            self._work_report = report or self._work_report
            return
        if is_error_line(line):
            self.ui.say(line)
            return
        quiet = line.strip()
        if quiet:
            self._work_report = quiet[:PANEL_CHARS]
            self._work_tail.append(line)

    def _show_tail(self):
        """A step failed: the quiet lines just before it are the context its error lines need."""
        if self._work_tail:
            self.ui.say("\n--- the last output before it failed ---\n" + "".join(self._work_tail) + "---\n")
            self._work_tail.clear()

    def _finish_work(self, code):
        name, failed = self._work
        self.worker_busy = False
        self._work_lines = None
        self.reload_after_install()
        if code == 0:
            self.ui.say(f"\n== {name}: done ==\n")
            self.set_status("Done.")
        else:
            self.ui.say(f"\n== {name}: failed, exit code {code}. The lines above say why. ==\n")
            if self._work_log:
                self.ui.say(f"Every line it printed: {self._work_log}\n")
            self.set_status(f"{name} failed (exit {code}). The reason is in the log.")
            if failed:
                self.ui.error("Halo: DCE", failed)
        self.ui.refresh()

    def get_tools(self):
        if not self._can_start_work():
            return
        cfg = self.grab()

        def work(emit, ask):   # the missing tools, then staging's Broadband Adapter step: asked and built on the worker, its output in the log
            code = self.L.install_missing(cfg, emit) or 0   # every missing tool, no question per tool; what is there is skipped
            if not self.L.bba_tool(cfg) and ask("Get dc-tool-ip and the dcload-ip loader disc, to boot on a Dreamcast over the Broadband Adapter?") == "y":
                rc = self.L.bba_setup(emit)
                emit("dc-tool-ip ready; the loader disc is dcload-ip.cdi in the output folder.\n" if rc == 0
                     else "dc-tool-ip or its loader disc was not built: the line above names the step and its log in build/bba.\n")
                code = code or (0 if rc == 0 else 1)
            return code
        self._run_worker("Fetch Tools", work)

    def get_flycast(self):
        if not self._can_start_work():
            return
        cfg = self.grab()
        self._run_worker("Install Flycast", lambda emit, ask: self.L.run_installer("flycast", cfg, self.L.auto_yes, emit),
                         failed="Flycast was not installed. The reason is in the log below.")

    def fetch_repos(self):
        if not self._can_start_work():
            return
        self.grab()

        def work(emit, ask):
            emit("Cloning the public source repos (KallistiOS, SH4DER-PVR with SH4ZAM and KOSMOS Maths, Invader, OpenCE, mkdcdisc) "
                 "into third_party/. No BIOS or game files are involved.\n")
            return self.L.cmd_repos(None, None, emit, offer_tools=False)
        self._run_worker("Fetch source repos", work)

    def set_up_everything(self):
        """One question for the whole queue (the repos, then every missing tool), then the worker runs it with no more dialogs."""
        if not self._can_start_work():
            return
        cfg = self.grab()
        steps = ["Fetch the source repos"] + [why for _, why in self.L.setup_plan(cfg)]
        text = ("Set up everything now? These run one after the other and ask nothing more:\n\n- " + "\n- ".join(steps)
                + "\n\nSome take long: the toolchain build can run an hour or more. The log shows every line.")
        if self.ui.yes_no("Halo: DCE", text):
            self._run_worker("Set up everything", lambda emit, ask: self.L.setup_everything(cfg, emit))

    def check_everything(self):
        self.run_check(self.L.cmd_doctor)

    def run_check(self, fn):
        if not self._can_start_work():
            return
        self.grab()

        def work(emit, ask):
            out = _LineWriter(emit)
            code = 0
            with contextlib.redirect_stdout(out), contextlib.redirect_stderr(out):
                try:
                    code = fn(None) or 0   # cmd_doctor returns 1 when a check failed: the status line says so
                except SystemExit as exc:
                    print(exc)
                    code = exc.code if isinstance(exc.code, int) else 1
            out.flush()
            return code
        self._run_worker("Check everything", work)

    # ---- the GDemu menu's cover (F-GDEMU-COVER, tools/gdemu_cover.py) ----------------------------------------------------
    def cover_region(self, cfg=None):
        """The saved pick (GDEMU_COVER, saved as the radio changes); NA until one is picked."""
        value = ((cfg or self.current()).get("GDEMU_COVER") or "").upper()
        return value if value in self.L.COVER_REGIONS else self.L.COVER_REGIONS[0]

    def write_cover(self):
        """Writes the picked cover into GDMENU Card Manager's menu files. Asks for the Card Manager's folder the first time (saved as GDMENU_DIR)."""
        L = self.L
        region = self.cover_region()
        menu_data = L.gdmenu_menu_data(self.file_cfg.get("GDMENU_DIR"))
        if menu_data is None:
            picked = self.ui.pick("gdmenu", "GDMENU_DIR", self.file_cfg.get("GDMENU_DIR") or str(L.ROOT.parent))
            if not picked:
                return
            menu_data = L.gdmenu_menu_data(picked)
            if menu_data is None:
                self.ui.error("Cover", "That folder is not GDMENU Card Manager: it has no tools\\openMenu\\menu_data folder.")
                return
            c = L.load_file()
            c["GDMENU_DIR"] = picked
            L.save(c)
            self.file_cfg = L.load_file()
        if not self.ui.yes_no("Cover", f"Write the {region} cover into GDMENU Card Manager? Its three menu files are backed up first."):
            return
        ok, text = L.write_gdemu_cover(self.current(), region, menu_data)
        (self.ui.info if ok else self.ui.error)("Cover", text)
        self.set_status(f"{region} cover written. Rebuild the card's menu in GDMENU Card Manager." if ok else "Cover not written.")

    def open_output(self):
        folder = Path(self.values.get("DC_OUT", "").strip() or self.L.ROOT / "out")
        if folder.is_dir() and hasattr(os, "startfile"):
            os.startfile(folder)
        else:
            self.ui.info("Halo: DCE", f"Your images are in {folder}")

    # ---- the build ------------------------------------------------------------------------------------------------------
    def start_build(self):
        L = self.L
        if self.building:
            return
        if self.worker_busy:
            self.ui.info("Halo: DCE", "A tool install or check is running. Wait for it to finish, then build.")
            return
        self.set_threads(self.threads())   # what the Build page shows is what the build uses: a build without a saved value would reserve its own default
        c = self.grab()
        problem = L.build_problem(c)
        if problem:
            self.build_error = (problem, "Set it in Settings, then build again.")
            self.ui.refresh()
            return
        if self.updating:
            self.ui.info("Halo: DCE", "An update is running. Build after it finishes.")
            return
        ok, who = L.acquire_build_lock("the launcher BUILD page")   # one build at a time across the launcher and the map editor's bake (tools/build_lock.py)
        if not ok:
            self.ui.info("Halo: DCE", f"A build is already running: {who}. Wait for it to finish.")
            return
        try:   # the lock is taken. This try covers the thread START too: a failure up to and including thread.start() gives the lock back here; once the worker runs, its own finally gives it back (a second release is a no-op)
            self.building = True
            self.build_error = None
            self.progress = {"step": 0, "total": 0, "label": "Getting ready", "t0": self.now(), "cores": self.threads()}
            self.stop.update(on=False, proc=None, thread=None)
            self.ui.select_page("build")
            self.ui.clear_log()
            lines = self._lines = queue.Queue()
            stop = self.stop

            def ask_from_worker(prompt):   # a dialog must open on the window thread: the pump below shows it and wakes the worker
                box = {"answer": "n", "done": threading.Event()}
                lines.put(("ask", prompt, box))
                while not box["done"].wait(0.2):
                    if stop["on"]:
                        return "n"
                return box["answer"]

            def work():
                code = 1
                try:
                    say = lambda t: lines.put(("text", t))
                    notice = L.cdr_notice(c)
                    if notice:
                        say(notice)
                    L.prepare_build_env(c, ask_from_worker, say,
                                        lambda argv: L.run_streaming([("Set up the build Python", argv)], L.kos_env(c), say,
                                                                     on_proc=lambda p: stop.update(proc=p), stopped=lambda: stop["on"]))
                    code = L.run_streaming(L.build_steps(c), L.kos_env(c), say,
                                           on_proc=lambda p: stop.update(proc=p), stopped=lambda: stop["on"],
                                           recover=L.make_recover(c, ask_from_worker, say), guard=getattr(L, "build_lock_problem", None))
                except Exception as exc:   # a missing powershell or a bad path must not leave the window stuck in "building"
                    lines.put(("text", f"\nThe build could not run: {exc}\n"))
                finally:
                    if L.release_build_lock() is False:   # the lock was lost to another build while this one ran (the guard stops it at the next step; this says it at the end too)
                        lines.put(("text", "\nThe build lock (build/build.lock) was taken by another build while this one ran: check the log above.\n"))
                    lines.put(("done", code))
            stop["thread"] = threading.Thread(target=work, daemon=True)
            stop["thread"].start()
        except BaseException:
            self.building = False
            L.release_build_lock()
            raise
        self.ui.refresh()
        self.pump()

    def pump(self):
        """Take what the build worker queued: its text, its questions (dialogs open here, on the window thread), its end."""
        L = self.L
        lines = self._lines
        try:
            while True:
                kind, value, *extra = lines.get_nowait()
                if kind == "ask":
                    extra[0]["answer"] = self.ask(value)
                    extra[0]["done"].set()
                elif kind == "text":
                    self.ui.say(value)
                    m = STEP_LINE.search(value)
                    if m and self.progress:
                        self.progress.update(step=int(m.group(1)), total=int(m.group(2)), label=m.group(3))
                else:
                    self.building = False
                    self.finish_build(value)
                    self.ui.refresh()
                    return
        except queue.Empty:
            pass
        self.ui.after(self.PUMP_MS, self.pump)

    def finish_build(self, value):
        """The worker ended: the status line, the image swap, the last-build record (a successful build only), the error under the title."""
        L = self.L
        p, self.progress = self.progress, None
        self.set_status("Build finished." if value == 0 else "Build stopped." if value == L.STOPPED else f"Build failed (exit {value}); see the log below.")
        if value == 0:
            self.use_build()
            if p:
                c = self.cores.record_last_build(L.load_file(), self.now() - p["t0"], p["cores"], True)
                L.save(c)
                self.file_cfg = L.load_file()
        elif value != L.STOPPED:
            where = f" at step {p['step']}: {p['label']}" if p and p["step"] else ""
            self.build_error = (f"Build stopped{where}.", "Read the log below, fix what it names, then build again.")
            self.ui.show_log(True)

    def stop_build(self):
        if self.building and self.ui.yes_no("Stop the build?", "Stop now? Files it is writing may be incomplete: build again before you play."):
            self.L.stop_build_now(self.stop, 0.5)

    def request_close(self):
        """The window's close button. Returns True when the window was closed."""
        if self.updating:
            self.ui.info("Halo: DCE", "An update is running: wait for it to finish, then close the window.")
            return False
        if self.building:
            if not self.ui.yes_no("Stop the build?", "Closing the launcher stops the build. Files it is writing may be incomplete: build again before you play."):
                return False
            self.L.stop_build_now(self.stop)
        if self.worker_busy:
            if not self.ui.yes_no("Stop the install or check?", "Closing the launcher stops the tool install or check that is running. What it was writing may be incomplete: run it again."):
                return False
            self.L.stop_children()
        self.ui.close()
        return True

    # ---- Play ---------------------------------------------------------------------------------------------------------
    def use_build(self):
        latest, message = self.L.newest_build({**self.cfg, "DC_OUT": self.values.get("DC_OUT") or self.cfg.get("DC_OUT", "")})
        if latest:
            self.image = str(latest)
        self.set_status(message)

    def launch(self):
        L = self.L
        if self.playing() or self.building:
            return   # one emulator at a time (Demul.ini is rewritten at every start); not while a build writes the image
        try:
            c = self.grab()
            which = None
            if c.get("EMU") == "ask" and all(L.emulator_exe(c, e) for e in L.EMULATORS):
                answer = self.ui.yes_no_cancel("Which emulator?", "Yes: Flycast\nNo: Demul\n\n(Settings, Emulator step: choose one to stop being asked.)")
                if answer is None:
                    return
                which = L.EMULATORS[0] if answer else L.EMULATORS[1]
            name = (which or L.pick_emulator(c)).capitalize()
            process = L.launch_image(c, None, which)
            self.emulator["proc"] = process
            self.set_status(f"Game started in {name}.")
            self.ui.refresh()

            def poll():
                result = process.poll()
                if result is None:
                    self.ui.after(500, poll)
                else:
                    self.ui.refresh()
                    self.set_status(f"{name} closed. Ready to play." if result == 0 else f"{name} exited ({result}). Check its BIOS/plugin settings.")
            self.ui.after(500, poll)
        except (OSError, ValueError) as exc:
            self.set_status("Could not start the game.")
            self.ui.error("Cannot start the game", str(exc))
            if "not found" in str(exc) and self.ui.yes_no("Halo: DCE", "Get the missing emulator now? (It asks again before every download.)"):
                self.get_tools()

    # ---- F-BBA-BOOT: the game on a real Dreamcast over the Broadband Adapter (tools/bba_boot.py) ----------------------------------
    def bba_running(self):
        p = self.bba["proc"]
        return p is not None and p.poll() is None

    def ask_ip(self):
        ip = self.ui.ask_text("Console IP", "The IP the dcload-ip loader disc shows on the Dreamcast's screen:", self.file_cfg.get("DC_IP", ""))
        if ip is not None:
            self.save_setting("DC_IP", ip.strip())
        return bool(self.file_cfg.get("DC_IP"))

    def boot_bba(self):
        L = self.L
        if self.bba_running():   # the same link stops it: dc-tool-ip waits for a console that never answers, and serves files until stopped
            L.stop_tree(self.bba["proc"])
            self.set_status("Dreamcast session stopped.")
            self.ui.refresh()
            return
        if self.building:
            return
        c = self.grab()
        if not c.get("DC_IP") and not self.ask_ip():
            return
        if not L.bba_tool(c):
            if self.ui.yes_no("Halo: DCE", "dc-tool-ip is not set up yet. Get it now?"):
                self.get_tools()
            return
        image = self.image.strip().strip('"')
        log = L.serial_log_path(c, image)
        self.bba.update(proc=L.bba_boot(image, log), log=log)
        self.set_status(f"Linking and sending the game to {c.get('DC_IP')}; the console's output goes to {log.name}.")
        self.ui.refresh()

        def poll():
            p = self.bba["proc"]
            if p.poll() is None:
                self.ui.after(1000, poll)
                return
            self.ui.refresh()
            self.set_status("Dreamcast session ended." if p.returncode == 0 else f"BBA boot stopped (exit {p.returncode}): see {self.bba['log']} and build/bba/*.log.")
        self.ui.after(1000, poll)

    # ---- updates: opt-in check of the main branch, a badge, and an Update that never discards anything --------------------------
    def show_badge(self, behind):
        self.badge = f"Update available: {behind} new change{'s' if behind != 1 else ''}" if behind else ""
        self.ui.set_title("Halo: DCE launcher" + (" - update available" if behind else ""))
        self.ui.refresh()

    def check_now(self, boot=False):
        """Fetch main in the background and set the badge; nothing is shown when it cannot reach GitHub."""
        L = self.L
        if self.checking or not L.update_check_due(L.load_file(), self.now(), boot):
            return
        self.checking = True
        L.remember_update_values(UPDATE_LAST=int(self.now()))
        result = {}

        def work():
            result["behind"] = L.check_for_update()
            result["done"] = True
        threading.Thread(target=work, daemon=True).start()

        def poll():
            if not result.get("done"):
                self.ui.after(self.POLL_MS, poll)
                return
            self.checking = False
            if result["behind"] is not None:
                self.show_badge(result["behind"])
        poll()

    def set_auto_update(self, on=None):
        if on is not None:
            self.auto_update = bool(on)
        self.L.remember_update_values(UPDATE_CHECK="yes" if self.auto_update else "no")
        self.file_cfg = self.L.load_file()
        self.shown.update(self.fields())
        if self.auto_update:
            self.check_now(True)
        else:
            self.show_badge(0)

    def ask_auto_update_once(self):
        if self.L.update_choice(self.file_cfg) is not None:
            return
        yes = self.ui.yes_no("Halo: DCE", "Check for Halo: Dreamcast Evolved updates automatically?\n\n"
                             "Once a day, and when the launcher starts, it asks GitHub whether a newer version exists "
                             "(it only looks at the main branch). It never changes anything unless you press Update now.\n"
                             "You can change this in Settings. Update now always works.")
        self.set_auto_update(yes)

    def update_now(self):
        """git and the requirement question run on a worker thread; only the window thread touches the view."""
        L = self.L
        if self.updating:
            return
        if self.building:
            self.ui.info("Halo: DCE", "A build is running. Update after it finishes.")
            return
        if not self.ui.yes_no("Update now", "Bring this folder up to date with the main branch on GitHub?\n"
                              "Only a clean fast-forward is done; your changes are never touched."):
            return
        before = L.failing_requirements(self.current())
        self.updating = True   # an update cannot be stopped half way: the button and Build wait until it ends
        self.set_status("Updating ... (this can take a minute; the window stays open)")
        self.ui.refresh()
        result = {}

        def work():
            result.update(L.run_update(before))
            result["done"] = True
        threading.Thread(target=work, daemon=True).start()

        def poll():
            if not result.get("done"):
                self.ui.after(self.POLL_MS, poll)
                return
            self.updating = False
            self.ui.refresh()
            self.finish_update(result)
        poll()

    def finish_update(self, result):
        message = result["message"]
        self.set_status(message)
        if not result["ok"]:
            self.ui.warn("Update", message)
            return
        self.show_badge(0)
        if message.startswith("Already"):
            self.ui.info("Update", message)
            return
        added = result.get("added")
        text = message + "\n\n"
        if added is None:
            text += "The new version could not be asked what it needs; Check everything after the restart."
        elif added:
            text += "The new version also needs:\n" + "\n".join(f"- {a['message']}\n    {a['fix']}" for a in added)
        else:
            text += "The new version needs nothing you do not already have."
        if self.ui.yes_no("Update", text + "\n\nRestart the launcher now?"):
            subprocess.Popen([sys.executable, str(Path(self.L.__file__).resolve())])
            self.ui.close()

    def update_tick(self):
        self.check_now()
        self.ui.after(3600 * 1000, self.update_tick)

    def tick(self):   # the built-image line follows the file on disk
        self.ui.refresh()
        self.ui.after(2000, self.tick)

    def start(self):
        """Called once by the view after it drew the first time: the opening message, the one-time update question, the checks."""
        self.ui.say(HINT)
        self.ui.after(200, lambda: (self.ask_auto_update_once(), self.check_now(True), self.ui.after(3600 * 1000, self.update_tick)))
        self.ui.after(2000, self.tick)
        return self.first_page()


def version_label(header):
    """Rail footer: the campaign percent as the game spells it ("v0.62"), read from src/version.h at run time; blank when the file or a number is missing."""
    import re
    try:
        text = Path(header).read_text(encoding="utf-8", errors="replace")
        n = {k: re.search(r"#define\s+HALO_VERSION_%s\s+(\d+)" % k, text) for k in ("MAJOR", "MINOR", "PATCH")}
        if not all(n.values()):
            return ""
        return "v%s.%s%s" % (n["MAJOR"].group(1), n["MINOR"].group(1), n["PATCH"].group(1))
    except OSError:
        return ""
