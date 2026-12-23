#!/usr/bin/env python3
"""Halo: DCE launcher: find/save user paths, check toolchain, build, run.

All paths come from env vars or config/config.local (git-ignored).
Nothing in repo hardcodes a user path.

Usage:
  python launcher/launcher.py           # window: Start here (checklist), Play, Settings
  python launcher/launcher.py status    # the checklist in the terminal: what is done, what is next
  python launcher/launcher.py setup     # choose your discs; detect the rest; write config/config.local
  python launcher/launcher.py repos     # fetch public build/reference source repos
  python launcher/launcher.py install   # offer to fetch/build missing emulators and tools (asks first)
  python launcher/launcher.py doctor    # every check, with a fix for each failure
  python launcher/launcher.py build     # menu assets, then compile and write the disc image
  python launcher/launcher.py run       # start emulator on built image (Flycast first, or --emu demul; --console: Flycast's serial console to a log file; --km: Dreamcast mouse + keyboard)
"""
import bz2
import gzip
import lzma
import os
import re
import zlib
import hashlib
import importlib.util
import json
import shutil
import subprocess
import sys
import tempfile
import threading
import time
import urllib.error
import urllib.request
import webbrowser
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent


def console_emit(text):
    """The console's emit: the text as it is (every line the fetches and installs send already ends in a newline). Defined before its
    first use: the default argument of emit=console_emit is read when each function is defined."""
    print(text, end="")


_LOCK_MODULES = {}


def _build_lock():
    """tools/build_lock.py (the one build lock the map editor shares, #316 / #317), loaded by path; None when this checkout has no such file."""
    path = ROOT / "tools" / "build_lock.py"
    if not path.is_file():
        return None
    if path not in _LOCK_MODULES:   # loaded once per path: the token this process took the lock with lives in the module (release and the step guard must see it)
        spec = importlib.util.spec_from_file_location("dce_build_lock", path)
        module = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(module)
        _LOCK_MODULES[path] = module
    return _LOCK_MODULES[path]


def acquire_build_lock(owner):
    """(True, "") when this process may build now; (False, text naming the live build) when another build (the map editor's bake, another launcher) holds the lock."""
    lock = _build_lock()
    return lock.acquire(owner, ROOT) if lock else (True, "")


def release_build_lock():
    """Give the lock back; False when it was lost meanwhile (another build took it: tools/build_lock.py lost())."""
    lock = _build_lock()
    return lock.release(ROOT) if lock else True


def build_lock_problem():
    """None while this build still holds the lock; else the text saying it no longer does (the build stops at its next step boundary)."""
    lock = _build_lock()
    return lock.lost(ROOT) if lock else None
CFG = ROOT / "config" / "config.local"
KEYS = {
    "KOS_BASE": "KallistiOS root (contains kernel/ and include/)",
    "KOS_CC_BASE": "sh-elf toolchain root (contains bin/sh-elf-gcc)",
    "HALO_XISO": "YOUR OWN Halo CE Xbox disc image (.iso/.xiso) or extracted folder",
    "HALO2_XISO": "YOUR OWN Halo 2 Xbox disc image (.iso/.xiso) or extracted folder",
    "HALO2_MMP_XISO": "YOUR OWN Halo 2 Multiplayer Map Pack Xbox disc image (.iso/.xiso) or extracted folder (optional: adds its nine maps)",
    "HALO_DECOMP": "OpenCE decomp checkout (OpenCommunityEdition/OpenCE), reference only: read for behaviour, not compiled in",
    "PLAY_MODE": "how you play: emulator, gdemu or gdrom (see the 'How to play' step)",
    "BUILD_CONTENT": "what to build: campaign, multiplayer or both (see the 'What to build' step)",
    "EMU": "emulator Play starts: flycast (default), demul, or ask (asks each time)",
    "FLYCAST_EXE": "Flycast executable (portable install: emu.cfg and data/ beside it)",
    "DC_EMU": "Demul executable (optional)",
    "DC_BIOS_DIR": "Dreamcast BIOS directory (optional)",
    "DC_OUT": "output directory for assets + disc image",
}
OPTIONAL = {"DC_BIOS_DIR", "HALO_DECOMP", "HALO2_MMP_XISO", "EMU", "FLYCAST_EXE", "DC_EMU", "PLAY_MODE", "BUILD_CONTENT"}
# Plain-language names for the settings screen and setup; the KEY stays visible in small print for config.local readers.
LABELS = {
    "HALO_XISO": "Halo CE disc",
    "HALO2_XISO": "Halo 2 disc",
    "HALO2_MMP_XISO": "Halo 2 Map Pack disc",
    "KOS_BASE": "KallistiOS folder",
    "KOS_CC_BASE": "sh-elf compiler folder",
    "HALO_DECOMP": "OpenCE source folder",
    "PLAY_MODE": "How to play",
    "BUILD_CONTENT": "What to build",
    "EMU": "Emulator",
    "FLYCAST_EXE": "Flycast program",
    "DC_EMU": "Demul program",
    "DC_BIOS_DIR": "Dreamcast BIOS folder",
    "DC_OUT": "Output folder",
}
L = "python launcher/launcher.py"   # how the steps are typed in the terminal (dc-halo.bat <step> does the same)
# #316 (2026-11-12): no bake-effort choice; every build bakes all maps at once (build-game.ps1 -BakeEffort 0, its default), and the Cores setting
# (BAKE_RESERVE_THREADS, #314) is the only throttle. An old BAKE_EFFORT line in config.local is ignored.
RELEASE = ROOT / "tools" / "release_build.py"   # the release path: image arguments and gates (docs/BUILD.md "Release path")


def release_build():
    spec = importlib.util.spec_from_file_location("release_build", RELEASE)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module

# What to do about each failed doctor line: the same words in the terminal and in the window.
FIX = {
    "HALO_XISO": f"run '{L} setup' and pick your own Halo CE Xbox disc image (.iso/.xiso) or its extracted folder",
    "HALO2_XISO": f"run '{L} setup' and pick your own Halo 2 Xbox disc image (.iso/.xiso) or its extracted folder (both discs are required)",
    "KOS_BASE": f"run '{L} install kos' (clones and builds KallistiOS), or '{L} setup' if you already have it",
    "KOS_CC_BASE": f"run '{L} install kos' (builds the sh-elf compiler), or '{L} setup' if you already have it",
    "libkallisti": f"KallistiOS is not built yet: run '{L} install kos'",
    "sh-elf-gcc": f"the compiler is not built yet: run '{L} install kos'",
    "make": "install MSYS2 (https://www.msys2.org), then 'pacman -S make git' in an MSYS2 shell",
    "mkdcdisc": f"run '{L} install mkdcdisc'",
    "ffmpeg": "install FFmpeg and put it on PATH (for example: winget install Gyan.FFmpeg)",
    "invader": f"run '{L} repos' (public source repos only, no game files)",
    "emulator": f"run '{L} install flycast' (asks before it downloads anything)",
    "path": f"the saved path does not exist: run '{L} setup' and pick it again",
    "python-package": "python -m pip install {pkg}   (the launcher offers this when a build step needs it)",
    "mingw-gcc": "in an MSYS2 MINGW64 shell: pacman -S --needed mingw-w64-x86_64-gcc   (the launcher offers this before a build)",
}
# The Python packages the asset tools import: the one list the doctor, the build recovery and an update read.
PY_REQUIREMENTS = (("numpy", "numpy"), ("PIL", "Pillow"), ("pymeshlab", "pymeshlab"))
# The build Python (tools/setup_build_venv.py): a venv inside the checkout that holds the asset tools' packages, so a fresh clone builds
# without touching the system Python. build_python() is that venv's python once it exists, else the launcher's own.
BUILD_VENV_SETUP = ROOT / "tools" / "setup_build_venv.py"


def build_venv_python():
    return ROOT / "tools" / "bin" / "build-venv" / ("Scripts/python.exe" if os.name == "nt" else "bin/python")


def build_python():
    venv = build_venv_python()
    return str(venv) if venv.is_file() else sys.executable
# Updates (2026-10-26): opt-in, a plain `git fetch` of main only, a badge, and an Update that never discards anything.
UPDATE_URL = "https://github.com/JiltedValkyrie/dc-halo.git"
UPDATE_BRANCH = "main"
UPDATE_EVERY = 24 * 60 * 60   # seconds between two automatic checks (a launcher start always checks once)
UPDATE_KEYS = ("UPDATE_CHECK", "UPDATE_LAST")   # in config.local, not in KEYS: not paths, no settings row, no doctor line
EMULATORS = ("flycast", "demul")   # Flycast first: it is the default pick
EMU_CHOICES = (*EMULATORS, "ask")   # EMU in config.local; "ask" asks which one at every Play
# How the player runs the game: what the build makes for each (the words are the maintainer's own).
MODES = ("emulator", "gdemu", "gdrom", "build")
MODE_NAMES = {"emulator": "Emulator", "gdemu": "GDemu", "gdrom": "GD-ROM (CD-R)", "build": "Just build"}
GDROM_WARNING = ("CD-R is for testing only and does not work yet: the game crashes at the start of every mission. "
                 "Use Flycast for now.")   # shown wherever the CD-R option is chosen or built; set to "" once CD-R works
MODE_TEXT = {"emulator": "creates a single image, no disc swap",
             "gdemu": "creates a single image, no disc swap",
             "gdrom": "creates two disc images, the game is split between them, disc swapping. Testing only, does not work yet: use Flycast",
             "build": "creates a single image and stops: no emulator step, you play it your own way"}
# What the build holds (F15.content, Lead 2026-11-03; docs/archive/multiplayer/MP_PORT_PLAN.md sec 14): a person who wants one half stores or burns only it.
# The game's menu keeps every row: a half that is not on the image says so (single image) or asks for its disc (GD-ROM). Sizes from the 2026-11-03 stage.
CONTENTS = ("campaign", "multiplayer", "both")
CONTENT_NAMES = {"campaign": "Campaign + Outpost", "multiplayer": "Multiplayer", "both": "Both"}
CONTENT_TEXT = {"campaign": "the campaign, OUTPOST and FIREFIGHT: about 1,250 MB, or 2 CD-Rs",
                "multiplayer": "multiplayer only: about 300 MB, or 1 CD-R",
                "both": "both halves: about 1,550 MB, or 3 CD-Rs"}
# Images with the MULTIPLAYER half are Parity test images until approved MULTIPLAYER (tools/build_number.py MP_APPROVED, mk/mp.mk mp-disc).
MP_APPROVED = False
# BOTH as ONE single image (tracker F15.exec): the campaign ELF boots, MULTIPLAYER hops to the MP ELF on the same image (build-game.ps1 -Content both).
FULL_IMAGE_READY = True
FLYCAST_API = "https://api.github.com/repos/flyinghead/flycast/releases/latest"
FLYCAST_REPO = "https://github.com/flyinghead/flycast"
DEMUL_URL = "https://demul.emulation64.com/"
FLYCAST_BIOS = ("dc_boot.bin", "dc_bios.bin")   # the names Flycast looks for in its data/ folder
# "With the console" for Flycast (checked on the Play tab, or run --console): Flycast's own serial console, on Windows an
# AllocConsole() window that prints the game's serial/printf lines (flycast core/hw/sh4/modules/serial.cpp PTYPipe::init).
# It is the transient -config value of that one run (core/cfg/cl.cpp parseConfigOption): emu.cfg is never read for it,
# never written, nothing to back up. Demul has no such switch: the checkbox is greyed out when Play starts Demul.
FLYCAST_CONSOLE_CONFIG = "config:Debug.SerialConsoleEnabled=yes"
# The tick no longer opens that window: the serial text goes to a file in the log folder, as if typed `flycast.exe ... > log.txt`.
# A plain `>` does not work with the stock exe: the AllocConsole() above swaps the inherited stdout for the new console, so the file
# stays empty (tested 2026-11-01 with a stand-in that runs the same AllocConsole / _dup2 steps). When the process already has a
# console, AllocConsole() fails and the lines go out through the inherited stdout (serial.cpp: tty stays 1). A GUI exe never gets a
# console, so the launcher runs a COPY of the exe with the PE subsystem set to console (3), hidden (CREATE_NO_WINDOW).
# The copy sits beside the exe (portable emu.cfg and data/ are found there), named from the source size and time; the original is untouched.
PE_SUBSYSTEM_CONSOLE = 3
CREATE_NO_WINDOW = 0x08000000
# config.local flags that are not paths: no settings row, no doctor line (the same idea as UPDATE_KEYS)
OPTION_KEYS = ("FLYCAST_CONSOLE", "FLYCAST_KM", "BAKE_RESERVE_THREADS", "LAST_BUILD_SECONDS", "LAST_BUILD_CORES",   # the last three: launcher_cores.py (cores a build may use, the last build's time and cores)
               "GDEMU_COVER", "GDMENU_DIR")   # F-GDEMU-COVER: the cover the Play page writes (NA, EU, JP) and GDMENU Card Manager's folder
# F-GDEMU-COVER: openMenu on a GDemu finds a disc's art by its product number alone, so the player picks one of the three box covers and the
# launcher writes it into GDMENU Card Manager's menu databases (tools/gdemu_cover.py, run with the build Python: it needs Pillow).
COVER_TOOL = ROOT / "tools" / "gdemu_cover.py"
COVER_REGIONS = ("NA", "EU", "JP")   # NA first: the default until the player picks another (the pick is saved as GDEMU_COVER)
COVER_MODES = ("emulator", "gdemu")   # the ways of playing whose Play page offers the cover
HALO_MCC_URL = "https://www.halowaypoint.com/halo-the-master-chief-collection"
STEAM_MCC_URL = "https://store.steampowered.com/app/976730/Halo_The_Master_Chief_Collection/"
HALO2_REQUIRED = ("HALO2_XISO is required: set it to your own Halo 2 Xbox XISO or extracted disc folder; "
                  "DCE needs maps/01b_spacestation.map for Cortana.")


def load_file():
    """Only what config/config.local says: what setup and the window save back (an env var is never written to the file)."""
    cfg = {}
    if CFG.exists():
        for line in CFG.read_text(encoding="utf-8").splitlines():
            line = line.strip()
            if line and not line.startswith("#") and "=" in line:
                k, v = line.split("=", 1)
                cfg[k.strip()] = v.strip()
    return cfg


def env_overrides(file_cfg=None):
    """{key: value} for every setting an environment variable currently overrides."""
    return {k: os.environ[k] for k in (*KEYS, "DC_IMAGE") if os.environ.get(k)
            and (file_cfg is None or file_cfg.get(k) != os.environ[k])}


def load():
    cfg = load_file()
    cfg.update(env_overrides())  # env wins over file
    return cfg


def save(cfg):
    CFG.parent.mkdir(parents=True, exist_ok=True)
    lines = ["# written by launcher.py; private, git-ignored"]
    lines += [f"{k}={v}" for k, v in cfg.items()]
    CFG.write_text("\n".join(lines) + "\n", encoding="utf-8")


def guess(cfg):
    """Cheap auto-detect from PATH and sibling dirs. User confirms in setup."""
    g = {}
    cc = shutil.which("sh-elf-gcc")
    if cc:
        g["KOS_CC_BASE"] = str(Path(cc).resolve().parent.parent)
    if "KOS_CC_BASE" not in g:  # default dc-chain output under MSYS2
        for m in (os.environ.get("MSYS2_ROOT"), "C:\\msys64"):
            cand = Path(m or "") / "opt" / "toolchains" / "dc" / "sh-elf"
            if m and (cand / "bin").is_dir():
                g["KOS_CC_BASE"] = str(cand)
                break
    sib = ROOT / "third_party" / "KallistiOS"
    if (sib / "kernel").is_dir():
        g["KOS_BASE"] = str(sib)
    decomp = ROOT / "third_party" / "OpenCE"
    if (decomp / "source").is_dir():
        g["HALO_DECOMP"] = str(decomp)
    for d in ROOT.parent.glob("demul*"):
        exe = d / "demul.exe"
        if exe.exists():
            g["DC_EMU"] = str(exe)
            if (d / "Bios").is_dir():
                g["DC_BIOS_DIR"] = str(d / "Bios")
    for d in sorted(ROOT.parent.glob("flycast*")):   # a portable release (or a build copied beside its exe)
        exe = d / ("flycast.exe" if os.name == "nt" else "flycast")
        if exe.is_file():
            g["FLYCAST_EXE"] = str(exe)
            break
    g["DC_OUT"] = str(ROOT / "out")
    return g


def _ask(prompt):
    """input() that turns a closed stdin (a double-click, a pipe) into a plain message instead of a traceback."""
    try:
        return input(prompt)
    except EOFError:
        raise SystemExit("\nNo keyboard to ask: run this step in a terminal, or use the window (dc-halo.bat).")


def play_mode(cfg):
    """PLAY_MODE from the settings; anything else (not chosen yet, a typo) is the emulator."""
    value = (cfg.get("PLAY_MODE") or "").strip().lower()
    return value if value in MODES else "emulator"


def build_content(cfg):
    """BUILD_CONTENT from the settings; anything else (not chosen yet, a typo) is the campaign: the build as it always was."""
    value = (cfg.get("BUILD_CONTENT") or "").strip().lower()
    return value if value in CONTENTS else "campaign"


def content_menu():
    return "\n".join(f"  {i}) {CONTENT_NAMES[c]}: {CONTENT_TEXT[c]}" for i, c in enumerate(CONTENTS, 1))


def choose_content(cfg, ask=input):
    """The 'What do you want to build?' question; Enter keeps the saved choice (Campaign + Outpost the first time)."""
    default = build_content(cfg)
    answer = ask(f"What do you want to build?\n{content_menu()}\n  [{CONTENTS.index(default) + 1}]: ").strip().lower()
    if answer in CONTENTS:
        return answer
    if answer.isdigit() and 1 <= int(answer) <= len(CONTENTS):
        return CONTENTS[int(answer) - 1]
    return default


def mode_menu():
    return "\n".join(f"  {i}) {MODE_NAMES[m]}: {MODE_TEXT[m]}" for i, m in enumerate(MODES, 1))


def cdr_notice(cfg):
    """The CD-R warning with its newline when the saved mode is CD-R, else ''."""
    return GDROM_WARNING + "\n" if GDROM_WARNING and play_mode(cfg) == "gdrom" else ""


def choose_mode(cfg, ask=input, say=print):
    """The 'How do you want to play?' question; Enter keeps the saved choice (Emulator the first time). Choosing CD-R prints its warning."""
    default = play_mode(cfg)
    answer = ask(f"How do you want to play?\n{mode_menu()}\n  [{MODES.index(default) + 1}]: ").strip().lower()
    if answer.isdigit() and 1 <= int(answer) <= len(MODES):
        answer = MODES[int(answer) - 1]
    picked = answer if answer in MODES else default
    if picked == "gdrom" and GDROM_WARNING:
        say(GDROM_WARNING)
    return picked


def choose_emu_setting(cfg, ask=input):
    """Both emulators found: which one Play starts (1 Flycast, 2 Demul, 3 ask each time). Enter keeps the saved choice."""
    saved = (cfg.get("EMU") or "").lower()
    default = saved if saved in EMU_CHOICES else EMULATORS[0]
    names = ("Flycast", "Demul", "Ask me each time")
    answer = ask("Both emulators are set up. Which one should Play start?  "
                 + "  ".join(f"{i}) {n}" for i, n in enumerate(names, 1)) + f"  [{EMU_CHOICES.index(default) + 1}]: ").strip().lower()
    if answer in EMU_CHOICES:
        return answer
    if answer.isdigit() and 1 <= int(answer) <= len(EMU_CHOICES):
        return EMU_CHOICES[int(answer) - 1]
    return default


def cmd_setup(_):
    """Ask only what is needed: the two discs, then anything not detected. Advanced settings stay behind one question."""
    file_cfg = load_file()
    cfg = dict(file_cfg)
    g = guess(cfg)
    print("Halo: DCE setup. Press Enter to keep the value in [brackets]. Nothing is downloaded or changed here;\n"
          "answers go to config/config.local (private, git-ignored). We ship NO game files: give your own discs.\n")
    for k in env_overrides(file_cfg):
        print(f"Note: the environment variable {k} is set and overrides the saved value; it is not written to the file.")

    def ask_key(k):
        cur = cfg.get(k) or g.get(k, "")
        ans = _ask(f"{LABELS[k]}  ({k})\n  {KEYS[k]}\n  [{cur}]: ").strip().strip('"')
        cfg[k] = ans or cur
    for k in ("HALO_XISO", "HALO2_XISO", "HALO2_MMP_XISO"):
        ask_key(k)
    for k in ("KOS_BASE", "KOS_CC_BASE"):
        if k in env_overrides(file_cfg) or (cfg.get(k) and Path(cfg[k]).exists()):
            continue   # set by the environment, or saved already and still there: no question
        if g.get(k):
            cfg[k] = g[k]   # found automatically: shown in the status below, changeable under the advanced question
            continue
        ask_key(k)
    cfg["DC_OUT"] = cfg.get("DC_OUT") or g["DC_OUT"]
    for k in ("FLYCAST_EXE", "DC_EMU"):
        cfg[k] = cfg.get(k) or g.get(k, "")
    if "PLAY_MODE" in env_overrides(file_cfg):
        print("Note: the environment variable PLAY_MODE is set and overrides the saved value; it is not written to the file.")
    else:
        cfg["PLAY_MODE"] = choose_mode(cfg, _ask)
    if "BUILD_CONTENT" in env_overrides(file_cfg):
        print("Note: the environment variable BUILD_CONTENT is set and overrides the saved value; it is not written to the file.")
    else:
        cfg["BUILD_CONTENT"] = choose_content(cfg, _ask)
    if play_mode(cfg) == "emulator" and all(emulator_exe(cfg, e) for e in EMULATORS) and "EMU" not in env_overrides(file_cfg):
        cfg["EMU"] = choose_emu_setting(cfg, _ask)
    if _ask("\nChange emulator, BIOS, OpenCE, compiler or output folder settings? [y/N] ").strip().lower() in ("y", "yes"):
        for k in ("EMU", "FLYCAST_EXE", "DC_EMU", "DC_BIOS_DIR", "HALO_DECOMP", "KOS_BASE", "KOS_CC_BASE", "DC_OUT"):
            ask_key(k)
    if cfg.get("EMU", "").lower() not in EMU_CHOICES:
        cfg["EMU"] = ""   # unset: Flycast first, Demul when it is the only one found
    else:
        cfg["EMU"] = cfg["EMU"].lower()
    save(cfg)
    print(f"\nSaved {CFG}.\n")
    code = cmd_status(None)
    if sys.stdin.isatty():
        offer_missing(load())
    return code


def mkdcdisc_found():
    bundled_packer = ROOT / "third_party" / "mkdcdisc" / "build" / "mkdcdisc.exe"
    legacy_packer = ROOT / "tools" / "bin" / "mkdcdisc.exe"
    packer = os.environ.get("MKDCDISC") or str(bundled_packer if bundled_packer.is_file() else legacy_packer)
    return Path(packer).is_file() or shutil.which("mkdcdisc") is not None


def run_checks(cfg):
    """[(level, message, fix, group)] for every doctor line; level is ok, FAIL or info, fix is set on a FAIL."""
    out = []

    def add(level, msg, fix=None, group="tools"):
        out.append((level, msg, fix, group))

    def chk(ok, msg, fix, group="tools"):
        add("ok" if ok else "FAIL", msg, None if ok else fix, group)

    groups = {"HALO_XISO": "disc_ce", "HALO2_XISO": "disc_h2", "HALO2_MMP_XISO": "disc_mmp", "EMU": "emulator", "FLYCAST_EXE": "emulator",
              "DC_EMU": "emulator", "DC_BIOS_DIR": "emulator", "PLAY_MODE": "mode", "BUILD_CONTENT": "content"}
    for k in KEYS:
        v = cfg.get(k, "")
        group = groups.get(k, "tools")
        name = f"{LABELS[k]} ({k})"
        if k == "HALO_DECOMP":
            add("info", f"{name} is not required for the menu build")
            continue
        if k == "PLAY_MODE":
            chk(not v or v.lower() in MODES, f"{name} is emulator, gdemu or gdrom (or empty: emulator)",
                f"run '{L} setup' and answer the 'How do you want to play?' question", group)
            continue
        if k == "BUILD_CONTENT":
            chk(not v or v.lower() in CONTENTS, f"{name} is campaign, multiplayer or both (or empty: campaign)",
                f"run '{L} setup' and answer the 'What do you want to build?' question", group)
            continue
        if k == "EMU":
            chk(not v or v.lower() in EMU_CHOICES, "EMU is flycast, demul or ask (or empty: Flycast first)",
                f"run '{L} setup' and choose which emulator Play starts, or leave it empty", group)
            continue
        if not v and k in ("FLYCAST_EXE", "DC_EMU"):
            continue   # judged together below: one emulator is enough
        if not v:
            if k == "DC_OUT":
                add("ok", f"{name} not set: defaults to the out/ folder of this repo", group=group)
            elif k in OPTIONAL:
                add("ok", f"{name} not set (optional)", group=group)
            else:
                chk(False, f"{name} not set", FIX.get(k, f"run '{L} setup'"), group)
        else:
            chk(Path(v).exists() or k == "DC_OUT", f"{name} found: {v}", FIX["path"], group)
    found = [e for e in EMULATORS if emulator_exe(cfg, e)]
    if play_mode(cfg) == "emulator":
        chk(bool(found), "an emulator is set up (" + (", ".join(found) or "none") + "); Flycast or Demul", FIX["emulator"], "emulator")
        want = (cfg.get("EMU") or "").lower()
        if want in EMULATORS and not emulator_exe(cfg, want):
            chk(False, f"Play is set to {want.capitalize()} but its program was not found",
                f"run '{L} setup' and pick the {want.capitalize()} program (Settings tab), or choose the other emulator", "emulator")
    else:
        add("info", f"no emulator needed: you chose {MODE_NAMES[play_mode(cfg)]} in 'How to play'", group="emulator")
    fly = emulator_exe(cfg, "flycast")
    if fly and play_mode(cfg) == "emulator":
        bios = flycast_bios(fly)
        add("info", f"Flycast BIOS: {bios.name} in {bios.parent.name}/" if bios else
            "Flycast has no dc_boot.bin in its data/ folder: it falls back to its built-in HLE BIOS (less accurate). "
            "Your own BIOS file goes in that folder; the launcher never downloads one.", group="emulator")
    kb, cc = cfg.get("KOS_BASE", ""), cfg.get("KOS_CC_BASE", "")
    if kb:
        chk((Path(kb) / "lib" / "dreamcast" / "libkallisti.a").exists(),
            "KallistiOS built (lib/dreamcast/libkallisti.a)", FIX["libkallisti"])
    if cc:
        exe = Path(cc) / "bin" / ("sh-elf-gcc.exe" if os.name == "nt" else "sh-elf-gcc")
        chk(exe.exists(), "sh-elf-gcc found", FIX["sh-elf-gcc"])
    chk(shutil.which("make") is not None or (Path(os.environ.get("MSYS2_ROOT") or "C:/msys64") / "usr" / "bin" / "make.exe").exists(),
        "make available (PATH or MSYS2)", FIX["make"])
    chk(mkdcdisc_found(), "mkdcdisc available (third_party build/, legacy tools/bin/, MKDCDISC or PATH)", FIX["mkdcdisc"])
    for module, package in PY_REQUIREMENTS:
        chk(importlib.util.find_spec(module) is not None, f"Python package {package} available (asset tools)",
            FIX["python-package"].format(pkg=package))
    chk(shutil.which("ffmpeg") is not None, "FFmpeg available for Xbox menu audio decoding", FIX["ffmpeg"])
    invader = ROOT / "third_party" / "invader" / "src" / "tag" / "hek" / "definition"
    chk(invader.is_dir(), "Invader tag definitions available", FIX["invader"])
    for name, why, fix in fresh_deps().problems(build_content(cfg)):   # #313: SH4DER-PVR at its pin with its submodules, OpenCE's pinned commit (Build fetches them)
        if name != "Invader definitions":
            chk(False, f"{name}: {why}", fix)
    return out


def cmd_doctor(_):
    cfg = load()
    bad = 0
    for k in env_overrides(load_file()):
        print(f"[info] {k} comes from the environment and overrides config.local")
    for level, msg, fix, _group in run_checks(cfg):
        print(f"[{level}]".ljust(7) + msg)
        if fix:
            print(f"       -> {fix}")
        bad += level == "FAIL"
    print("doctor: all good" if not bad else f"doctor: {bad} problem(s). Each '->' line says what to do; more in docs/BUILD.md")
    return 1 if bad else 0


def checklist(cfg):
    """The steps in the order a new player does them: [{id, title, ok, detail, fix, command}]."""
    checks = run_checks(cfg)

    def failed(name):
        return [c for c in checks if c[3] == name and c[0] == "FAIL"]

    steps = []
    for sid, title, key in (("disc_ce", "Halo CE disc", "HALO_XISO"), ("disc_h2", "Halo 2 disc", "HALO2_XISO")):
        bad = failed(sid)
        steps.append({"id": sid, "title": title, "ok": not bad, "detail": cfg.get(key) or "not chosen yet",
                      "fix": bad[0][2] if bad else None, "command": "setup"})
    bad = failed("tools")
    steps.append({"id": "tools", "title": "Build tools", "ok": not bad,
                  "detail": bad[0][1] if bad else "KallistiOS, compiler, make, mkdcdisc, FFmpeg, Invader found",
                  "fix": bad[0][2] if bad else None, "command": "install"})
    mode = play_mode(cfg)
    chosen = (cfg.get("PLAY_MODE") or "").strip().lower() in MODES
    steps.append({"id": "mode", "title": "How to play", "ok": chosen,
                  "detail": f"{MODE_NAMES[mode]}: {MODE_TEXT[mode]}" if chosen else "\n".join(f"{MODE_NAMES[m]}: {MODE_TEXT[m]}" for m in MODES),
                  "fix": None if chosen else f"run '{L} setup' and answer 'How do you want to play?'", "command": "setup"})
    content = build_content(cfg)
    steps.append({"id": "content", "title": "What to build", "ok": True, "detail": f"{CONTENT_NAMES[content]}: {CONTENT_TEXT[content]}",
                  "fix": None, "command": "setup"})   # never blocks: unset is the campaign build, as before
    if mode == "emulator":   # GDemu, GD-ROM and Just build need no emulator
        bad = failed("emulator")
        which = [e for e in EMULATORS if emulator_exe(cfg, e)]
        pick = (cfg.get("EMU") or "").lower()
        starts = {"ask": "Play asks which", "demul": "Play starts Demul", "flycast": "Play starts Flycast"}.get(pick, "Play starts the first found")
        steps.append({"id": "emulator", "title": "Emulator", "ok": not bad and bool(which),
                      "detail": (", ".join(e.capitalize() for e in which) + f" found; {starts}") if which else "none found",
                      "fix": bad[0][2] if bad else None, "command": "install flycast"})
    images = built_images(cfg)
    have = all(i.is_file() for i in images)
    if have:
        detail = ", ".join(i.name for i in images) + ": " + image_built(images[0])
    elif mode == "gdrom":
        detail = f"no disc images yet ({len(images)} images; the build takes a while)"
    else:
        detail = "no game image yet (the build takes a while)"
    steps.append({"id": "build", "title": "Build the game", "ok": have, "detail": detail, "fix": None, "command": "build"})
    ready = have and all(s["ok"] for s in steps)
    final = {"emulator": ("Play", "ready: start it in the emulator"),
             "gdemu": ("Copy to GDemu", f"ready: copy {images[0].name} to your GDemu"),
             "gdrom": ("Burn the discs", f"ready: burn the {len(images)} images to CD-R; swap discs when the game asks" if len(images) != 2 else
                       "ready: burn both images to CD-R; swap discs when the game asks"),
             "build": ("Your image", f"ready: {images[0].name} is in the output folder")}[mode]   # every mode of MODES has its row (test_play_mode_build.EveryMode)
    steps.append({"id": "play", "title": final[0], "ok": False, "ready": ready, "fix": None, "command": "run",
                  "detail": final[1] if ready else "needs the steps above"})
    return steps


def next_step(steps):
    """The first step still open (Play counts only when everything before it is done), else None."""
    return next((s for s in steps if not s["ok"] and (s["id"] != "play" or s["ready"])), None)


def cmd_status(_):
    """Where am I: the checklist, and the one next command."""
    steps = checklist(load())
    print("Halo: DCE - where you are\n")
    for n, s in enumerate(steps, 1):
        mark = "[x]" if s["ok"] else ("[>]" if s["id"] == "play" and s["ready"] else "[ ]")
        print(f" {mark} {n}. {s['title']:<15} " + s["detail"].replace("\n", "\n" + " " * 24))
        if s["fix"] and not s["ok"]:
            print(f"        -> {s['fix']}")
    nxt = next_step(steps)
    print()
    print(f"Next: {nxt['title']}:  {L} {nxt['command']}" if nxt else "Everything is ready.")
    return 0


def emulator_exe(cfg, which):
    """The configured executable of one emulator when it is a file, else None."""
    value = cfg.get("FLYCAST_EXE" if which == "flycast" else "DC_EMU") or ""
    return Path(value) if value and Path(value).is_file() else None


def pick_emulator(cfg):
    """EMU when set; otherwise the first emulator found, Flycast before Demul (Flycast when none is)."""
    want = (cfg.get("EMU") or "").strip().lower()
    if want in EMULATORS:
        return want
    return next((e for e in EMULATORS if emulator_exe(cfg, e)), EMULATORS[0])


def flycast_console_on(cfg):
    """FLYCAST_CONSOLE=1 in config.local (the Play tab checkbox, or `run --console`): Flycast opens its serial console."""
    return (cfg.get("FLYCAST_CONSOLE") or "").strip().lower() in ("1", "yes", "on", "true")


def console_allowed(cfg):
    """The checkbox is live when Play starts Flycast: EMU is flycast, nothing is chosen and Flycast is the one found, or EMU asks."""
    return (cfg.get("EMU") or "").strip().lower() == "ask" or pick_emulator(cfg) == "flycast"


def flycast_km_on(cfg):
    """FLYCAST_KM=1 in config.local (the Play tab checkbox, or `run --km`): a Dreamcast mouse and keyboard for the PC ones."""
    return (cfg.get("FLYCAST_KM") or "").strip().lower() in ("1", "yes", "on", "true")


# #507: Flycast gives a Dreamcast mouse / keyboard to the game only when a port is set to one AND the PC device is assigned to that port;
# out of the box port A is the pad, ports B-D are empty, so KEYBOARD + MOUSE sees no mouse. The game reads both by type on any maple port
# (src/controls_dc.c: maple_enum_type(0, MAPLE_FUNC_MOUSE / MAPLE_FUNC_KEYBOARD)). Mouse on port B, keyboard on port C, the pad stays on A.
# Form of a -config value (core/cfg/cl.cpp parseConfigOption): section:key=value. The device types are options "device1".."device4" of
# section "input" (core/cfg/option.cpp MapleMainDevices), values MDT_Keyboard 5 and MDT_Mouse 6 (core/hw/maple/maple_cfg.h); a PC device's
# port is the key "maple_" + its id in section "input" (core/input/gamepad_device.cpp). Raw-input devices carry their own id, so the
# names already in emu.cfg are read (never written). Read in the Flycast source, not yet seen in a boot (CONTROLS: keyboard row).
FLYCAST_KM_PORTS = {"keyboard": 2, "mouse": 1}            # maple port index: A 0, B 1, C 2, D 3
FLYCAST_KM_DEVICES = {"keyboard": 5, "mouse": 6}          # Flycast [input] deviceN type: 5 keyboard, 6 mouse
# the whole key up to "=": a raw-input id is the Windows HID path (core/windows/rawinput.cpp), e.g. maple_raw_keyboard_VID_046D&PID_C31C&MI_00#7&2b8e0c4e&0&0000#{<guid>}
FLYCAST_KM_HOST = re.compile(r"(?im)^[ \t]*(maple_(?:sdl|raw)_(keyboard|mouse)[^=\r\n]*?)[ \t]*=")


def flycast_km_config(emu_cfg_text=""):
    """The -config values (this run only, emu.cfg is never written) that put a Dreamcast mouse on port B and a keyboard on port C and
    assign the PC keyboard / mouse to them. emu_cfg_text: Flycast's emu.cfg, read for the PC device names it already lists; the two SDL names are always set."""
    host = {"maple_sdl_keyboard": "keyboard", "maple_sdl_mouse": "mouse"}
    for m in FLYCAST_KM_HOST.finditer(emu_cfg_text or ""):
        host.setdefault(m.group(1), m.group(2).lower())
    out = [f"input:device{FLYCAST_KM_PORTS[k] + 1}={FLYCAST_KM_DEVICES[k]}" for k in ("mouse", "keyboard")]
    return out + [f"input:{name}={FLYCAST_KM_PORTS[kind]}" for name, kind in sorted(host.items())]


def flycast_km_values(cfg, emu):
    """flycast_km_config for this install when FLYCAST_KM is on, else (). A missing or unreadable emu.cfg = the SDL names only."""
    if not flycast_km_on(cfg):
        return ()
    try:
        text = (Path(emu).parent / "emu.cfg").read_text(encoding="utf-8", errors="replace")
    except OSError:
        text = ""
    return tuple(flycast_km_config(text))


def flycast_argv(exe, image, console=False, extra=()):
    """exe, [-config FLYCAST_CONSOLE_CONFIG], [-config value for each of extra], image. Unchecked it is exactly exe and image."""
    more = [x for v in extra for x in ("-config", v)]
    return [str(exe), *(["-config", FLYCAST_CONSOLE_CONFIG] if console else []), *more, str(image)]


def serial_log_dir(cfg):
    """FLYCAST_LOG_DIR in config.local, else a dc-halo-logs folder beside this repo folder."""
    return Path(cfg.get("FLYCAST_LOG_DIR") or ROOT.parent / "dc-halo-logs")


def serial_log_path(cfg, image, now=None):
    """A new, unused file in the log folder named like the existing logs: <date>-v<version>b<N>-<HHMM>.txt (-2, -3 if that minute is taken)."""
    now = now or time.localtime()
    m = re.search(r"halo-dce-v(\d+\.\d+(?:\.\d+)?)-b(\d+)", Path(image).name)
    tag = f"v{m.group(1)}b{m.group(2)}" if m else re.sub(r"[^A-Za-z0-9._-]+", "_", Path(image).stem)
    base = f"{time.strftime('%Y%m%d', now)}-{tag}-{time.strftime('%H%M', now)}"
    folder = serial_log_dir(cfg)
    folder.mkdir(parents=True, exist_ok=True)
    path, n = folder / f"{base}.txt", 1
    while path.exists():
        n += 1
        path = folder / f"{base}-{n}.txt"
    return path


BBA_BOOT = ROOT / "tools" / "bba_boot.py"   # F-BBA-BOOT: the game on a Dreamcast over the Broadband Adapter, the disc read from this PC


def bba_tool(cfg):
    """dc-tool-ip.exe (DC_TOOL_IP, else the one tools/bba_boot.py --setup builds), or None."""
    p = Path(cfg.get("DC_TOOL_IP") or ROOT / "third_party" / "dcload-ip" / "host-src" / "tool" / "dc-tool-ip.exe")
    return p if p.is_file() else None


def bba_setup(emit=console_emit):
    """tools/bba_boot.py --setup, hidden: dcload-ip's source, dc-tool-ip.exe and the loader disc. Its lines go to emit, so the step that
    failed and its log file are named in the window. Its exit code."""
    return run_command("dc-tool-ip and the loader disc", [build_python(), str(BBA_BOOT), "--setup"], emit)


def bba_boot(image, log):
    """tools/bba_boot.py for this image, hidden: links the BBA ELFs, sends one to the console, logs its output to `log`. The process, still running."""
    out = ROOT / "build" / "bba"
    out.mkdir(parents=True, exist_ok=True)
    with open(out / "boot.log", "w", encoding="utf-8") as f:   # its own refusals ("no console IP", "build first"); the child keeps the handle
        return subprocess.Popen([build_python(), str(BBA_BOOT), "--image", str(image), "--log", str(log)], cwd=ROOT,
                                stdout=f, stderr=subprocess.STDOUT, creationflags=CREATE_NO_WINDOW if os.name == "nt" else 0)


def console_copy(exe):
    """On Windows: a copy of the Flycast exe whose PE subsystem is console, so it can write the serial lines to a redirected stdout
    (see PE_SUBSYSTEM_CONSOLE). Made once per exe version, never overwritten; anything that is not a Windows PE is returned as it is."""
    exe = Path(exe)
    if os.name != "nt":
        return exe   # no AllocConsole there: the serial lines already go to the inherited stdout
    head = exe.read_bytes()[:4096]
    pe = int.from_bytes(head[0x3C:0x40], "little") if len(head) >= 0x40 else 0
    off = pe + 24 + 68   # optional header: Subsystem is 68 bytes in (the same for PE32 and PE32+)
    if pe < 0x40 or off + 2 > len(head) or head[pe:pe + 4] != b"PE\0\0":
        return exe
    if int.from_bytes(head[off:off + 2], "little") == PE_SUBSYSTEM_CONSOLE:
        return exe
    st = exe.stat()
    copy = exe.with_name(f"{exe.stem}-serial-{st.st_size:x}-{st.st_mtime_ns // 10**9:x}{exe.suffix}")
    if not copy.exists():
        data = bytearray(exe.read_bytes())
        data[off:off + 2] = PE_SUBSYSTEM_CONSOLE.to_bytes(2, "little")
        tmp = copy.with_name(copy.name + ".part")
        tmp.write_bytes(data)
        tmp.replace(copy)
    return copy


def choose_emulator(cfg, ask=input):
    """The Launch step's choice: Flycast first (the default, Enter), Demul second. One found emulator needs no question."""
    found = [e for e in EMULATORS if emulator_exe(cfg, e)]
    if len(found) < 2:
        return pick_emulator(cfg)
    default = pick_emulator(cfg)
    names = "  ".join(f"{i + 1}) {e.capitalize()}{' (default)' if e == default else ''}" for i, e in enumerate(EMULATORS))
    answer = ask(f"Emulator: {names} [{EMULATORS.index(default) + 1}]: ").strip().lower()
    if answer in EMULATORS:
        return answer
    if answer.isdigit() and 1 <= int(answer) <= len(EMULATORS):
        return EMULATORS[int(answer) - 1]
    return default


def flycast_bios(exe):
    """The BIOS file in Flycast's data/ folder beside its exe, or None (Flycast then uses its HLE BIOS)."""
    data = Path(exe).parent / "data"
    return next((data / n for n in FLYCAST_BIOS if (data / n).is_file()), None)


def confirm(question, ask=input):
    return ask(f"{question} [y/N] ").strip().lower() in ("y", "yes")


# #317 (Lead 2026-11-12, her answers: MSYS2 in the default C:\msys64): ONE question installs MSYS2 (winget) and these with one pacman line: make and
# git for the build scripts, the host gcc for the bake, meson / ninja / autotools / libtool / libiconv / libpng for mkdcdisc's standalone MINGW64 build
# (third_party/mkdcdisc/BUILDING.md; libisofs is bundled there). The sh-elf toolchain's own packages stay in tools/build-toolchain.sh.
MSYS2_PACKAGES = ("make", "git", "mingw-w64-x86_64-gcc", "mingw-w64-x86_64-meson", "mingw-w64-x86_64-ninja", "mingw-w64-x86_64-autotools",
                  "mingw-w64-x86_64-libtool", "mingw-w64-x86_64-libiconv", "mingw-w64-x86_64-libpng")
BUILD_LAUNCHER_EXE = ROOT / "tools" / "build_launcher_exe.py"


def msys2_root():
    return Path(os.environ.get("MSYS2_ROOT") or "C:/msys64")


MKDCDISC_BUILD_PACKAGES = MSYS2_PACKAGES[3:]   # only needed while mkdcdisc is not built yet (a built mkdcdisc.exe is standalone)


def msys2_missing_packages(root=None):
    """MSYS2_PACKAGES not installed (pacman's local database: one <name>-<version>-<release> folder per package); all of them when MSYS2 is missing.
    The mkdcdisc build packages count only while mkdcdisc is not there."""
    local = (root or msys2_root()) / "var" / "lib" / "pacman" / "local"
    have = {d.name.rsplit("-", 2)[0] for d in local.iterdir() if d.is_dir()} if local.is_dir() else set()
    need = MSYS2_PACKAGES if not mkdcdisc_found() else tuple(p for p in MSYS2_PACKAGES if p not in MKDCDISC_BUILD_PACKAGES)
    return [pkg for pkg in need if pkg not in have]


def missing_tools(cfg):
    """(install name, why) for every tool, emulator or library the launcher can offer to fetch, in the order SETUP offers them (#317: MSYS2 first, the
    build Python, FFmpeg; the KallistiOS toolchain needs MSYS2; dc-halo.exe last)."""
    out = []
    if os.name == "nt" and msys2_missing_packages():
        out.append(("msys2", "MSYS2 and its build packages" if not (msys2_root() / "usr" / "bin" / "bash.exe").is_file() else
                    "MSYS2 build packages: " + ", ".join(msys2_missing_packages())))
    if not build_env_ready():
        out.append(("build-python", "the build Python packages (requirements.txt, with Numba)"))
    if not shutil.which("ffmpeg"):
        out.append(("ffmpeg", "FFmpeg (Xbox menu audio)"))
    if not any(emulator_exe(cfg, e) for e in EMULATORS):
        out.append(("flycast", "no emulator found"))
    kb = cfg.get("KOS_BASE", "")
    if not kb or not (Path(kb) / "lib" / "dreamcast" / "libkallisti.a").exists():
        out.append(("kos", "KallistiOS and the sh-elf toolchain"))
    if not (ROOT / "build" / "sh4zam" / "libsh4zam.a").is_file():   # tools/sh4zam_lib.mk builds it from SH4DER-PVR's SH4ZAM
        out.append(("sh4zam", "SH4ZAM static library"))
    if not (ROOT / "third_party" / "mkdcdisc" / "build" / "mkdcdisc.exe").is_file() and not shutil.which("mkdcdisc"):
        out.append(("mkdcdisc", "disc image builder"))
    if os.name == "nt" and not (ROOT / "dc-halo.exe").is_file():
        out.append(("exe", "dc-halo.exe (the launcher's own program file)"))
    return out


def registry_path(read=None):
    """PATH as a new window would get it: the machine's, then the maintainer's (each from the registry, %VARS% expanded); '' off Windows."""
    if read is None:
        if os.name != "nt":
            return ""
        import winreg

        def read(hive, key):
            try:
                with winreg.OpenKey(getattr(winreg, hive), key) as k:
                    return winreg.QueryValueEx(k, "Path")[0]
            except OSError:
                return ""
    parts = (read("HKEY_LOCAL_MACHINE", r"SYSTEM\CurrentControlSet\Control\Session Manager\Environment"), read("HKEY_CURRENT_USER", "Environment"))
    return ";".join(os.path.expandvars(x) for x in parts if x)


def refresh_path(read=None):
    """After a winget install: this process (and every step it starts) sees the new PATH entries, so no relaunch is needed. Entries already here stay."""
    fresh = [x for x in registry_path(read).split(";") if x]
    have = os.environ.get("PATH", "").split(";")
    os.environ["PATH"] = ";".join(have + [x for x in fresh if x not in have])


GET_WINGET = "https://aka.ms/getwinget"   # Microsoft Store: App Installer
MANUAL_DOWNLOADS = {   # what: where to get it without winget
    "Git": "https://git-scm.com/download/win",
    "MSYS2": "https://www.msys2.org (install it into C:\\msys64, the default folder, so the launcher finds it)",
    "FFmpeg": "https://www.gyan.dev/ffmpeg/builds/ (the release essentials zip; put ffmpeg.exe on the PATH)",
    "GitHub CLI": "https://cli.github.com",
}


def winget_missing_text(what):
    """The message when winget is absent: the two ways on, each with its address."""
    text = f"winget is not on this PC: install {what} by hand, then Fetch Tools again."
    if what in MANUAL_DOWNLOADS:
        text += f" Get {what} from {MANUAL_DOWNLOADS[what]}."
    return text + f" Or get winget (Microsoft Store, App Installer: {GET_WINGET}) and run Fetch Tools again."


def winget(package, what, run=None, emit=console_emit):
    """winget install of one package; raises ValueError naming what failed. Its lines go to emit (the window's log)."""
    if not shutil.which("winget"):
        raise ValueError(winget_missing_text(what))
    argv = ["winget", "install", "--id", package, "-e", "--accept-package-agreements", "--accept-source-agreements"]
    code = run(argv) if run else run_command(f"winget install {package}", argv, emit)
    if code:
        raise ValueError(f"winget stopped with exit code {code}: {what} was not installed.")
    refresh_path()


def install_msys2(cfg, ask=input, emit=console_emit):
    """One question: MSYS2 (winget, default C:/msys64) when it is missing, then MSYS2_PACKAGES with one pacman line."""
    root = msys2_root()
    missing = msys2_missing_packages(root)
    if not missing:
        return None
    bash_there = (root / "usr" / "bin" / "bash.exe").is_file()
    question = (f"Install MSYS2's build packages with pacman ({', '.join(missing)})?" if bash_there else
                f"Install MSYS2 (winget install MSYS2.MSYS2, into {root}) and then its build packages with pacman ({', '.join(MSYS2_PACKAGES)})? A large download.")
    if not confirm(question, ask):
        return None
    if not bash_there:
        winget("MSYS2.MSYS2", "MSYS2", emit=emit)
        if not (root / "usr" / "bin" / "bash.exe").is_file():
            raise ValueError(f"MSYS2 is not at {root} after winget: install it from https://www.msys2.org, then Fetch Tools again.")
    code = msys_bash("pacman -S --needed --noconfirm " + " ".join(missing if bash_there else MSYS2_PACKAGES), kos_env(cfg), emit, label="pacman (MSYS2 packages)")
    if code:
        raise ValueError(f"pacman stopped with exit code {code}: the lines above say why.")
    return None


def install_build_python(cfg, ask=input, emit=console_emit):
    if build_env_ready():
        return None
    if confirm("Set up the build Python now (tools/setup_build_venv.py: requirements.txt, with Numba for a faster bake)?", ask):
        if run_command("Set up the build Python", [sys.executable, str(BUILD_VENV_SETUP)], emit):
            raise ValueError("The build Python setup failed: the lines above say why.")
    return None


def install_ffmpeg(cfg, ask=input, emit=console_emit):
    if shutil.which("ffmpeg"):
        return None
    if confirm("Install FFmpeg with winget (winget install Gyan.FFmpeg)?", ask):
        winget("Gyan.FFmpeg", "FFmpeg", emit=emit)
    return None


def install_git(cfg, ask=input, emit=console_emit):
    """Git for Windows (winget): fetching the source repos needs it. Asked first."""
    if shutil.which("git"):
        return None
    if confirm("Install Git with winget (winget install Git.Git)?", ask):
        winget("Git.Git", "Git", emit=emit)
        if not shutil.which("git"):
            raise ValueError("Git was installed, but this window cannot see it yet: close the launcher, open it again, then run Fetch Tools.")
    return None


def install_gh(cfg, ask=input, emit=console_emit):
    """GitHub CLI (gh), for updates from GitHub. Offered by Fetch Tools, never required; winget, asked first."""
    if shutil.which("gh"):
        return None
    if confirm("Install the GitHub CLI (gh) with winget (winget install GitHub.cli)?", ask):
        winget("GitHub.cli", "GitHub CLI", emit=emit)
    return None


def install_exe(cfg, ask=input, emit=console_emit):
    if (ROOT / "dc-halo.exe").is_file():
        return None
    if confirm("Make dc-halo.exe (tools/build_launcher_exe.py: no download)?", ask):
        if run_command("Make dc-halo.exe", [sys.executable, str(BUILD_LAUNCHER_EXE)], emit):
            raise ValueError("dc-halo.exe was not made: build/launcher-exe/build.log says why. dc-halo.bat works meanwhile.")
    return None


def _fetch_json(url):
    request = urllib.request.Request(url, headers={"User-Agent": "dc-halo-launcher"})
    with urllib.request.urlopen(request, timeout=30) as response:
        return json.load(response)


def _download(url, dest):
    request = urllib.request.Request(url, headers={"User-Agent": "dc-halo-launcher"})
    with urllib.request.urlopen(request, timeout=120) as response, open(dest, "wb") as out:
        shutil.copyfileobj(response, out)


def safe_members(names):
    """Zip members that stay inside the destination: no absolute paths, no '..' parts."""
    bad = [n for n in names if Path(n).is_absolute() or ".." in Path(n.replace("\\", "/")).parts or n.startswith(("/", "\\"))]
    if bad:
        raise ValueError("The archive has unsafe paths, not extracting: " + ", ".join(bad[:3]))
    return list(names)


def install_flycast_release(dest, ask=input, fetch_json=_fetch_json, download=_download, emit=console_emit):
    """Download the official Windows release zip of Flycast into `dest` (a portable install). Returns flycast.exe.

    The zip is fetched into a new temp folder, listed and hashed, and only extracted after a yes; a file that already
    exists in `dest` stops the extraction (nothing is overwritten)."""
    try:
        release = fetch_json(FLYCAST_API)
    except (urllib.error.URLError, OSError, json.JSONDecodeError) as exc:
        raise ValueError(f"Could not read the Flycast release list ({exc}). Check your internet connection, "
                         f"or download Flycast yourself from {FLYCAST_REPO}/releases and pick it in Settings.") from exc
    asset = next((a for a in release.get("assets", []) if re.search(r"win64.*\.zip$", a["name"], re.I)), None)
    if not asset:
        raise ValueError("No Windows zip in the latest Flycast release. Get one from " + FLYCAST_REPO + "/releases")
    work = Path(tempfile.mkdtemp(prefix="flycast-dl-"))
    try:
        archive = work / asset["name"]
        emit(f"Downloading {release.get('tag_name', '?')}: {asset['browser_download_url']}\n")
        try:
            download(asset["browser_download_url"], archive)
        except (urllib.error.URLError, OSError) as exc:
            raise ValueError(f"The Flycast download failed ({exc}). Check your internet connection and try again.") from exc
        emit(f"sha256 {hashlib.sha256(archive.read_bytes()).hexdigest()} (not signed by the project; compare with the release page)\n")
        try:
            archive_file = zipfile.ZipFile(archive)
        except zipfile.BadZipFile as exc:
            raise ValueError("The downloaded file is not a valid zip (an incomplete download?). Try again.") from exc
        with archive_file as z:
            names = safe_members([i.filename for i in z.infolist() if not i.is_dir()])
            exe_name = next((n for n in names if Path(n).name.lower() == "flycast.exe"), None)
            if not exe_name:
                raise ValueError("The archive has no flycast.exe.")
            dest = Path(dest)
            clash = [n for n in names if (dest / n).exists()]
            if clash:
                raise ValueError(f"{dest} already has {', '.join(clash[:3])}: not overwriting. Choose another folder.")
            emit("Contents: " + ", ".join(names) + "\n")
            if not confirm(f"Extract into {dest}?", ask):
                raise ValueError("Cancelled; nothing installed.")
            dest.mkdir(parents=True, exist_ok=True)
            for n in names:
                z.extract(n, dest)
        emit(f"Archive kept in {work} (recycle it by hand when you like).\n")
        return dest / exe_name
    except ValueError:
        emit(f"The download is kept in {work} (recycle it by hand when you like).\n")
        raise


def install_flycast_build(dest, ask=input, run=None, emit=console_emit):
    """Clone Flycast with its submodules and build it with CMake (long; needs a C++ compiler). Returns the exe or None."""
    dest = Path(dest)
    run = run or (lambda argv: run_command("Flycast source build", argv, emit))
    if not shutil.which("git") or not shutil.which("cmake"):
        raise ValueError("A source build needs git and cmake on PATH (and Visual Studio 2022 or MinGW). Use the release download instead.")
    if not confirm(f"Build Flycast from source in {dest}? Fetches many submodules (hundreds of MB) and takes a long time.", ask):
        return None
    if (dest / ".git").is_dir():   # an existing checkout: only the missing submodules are fetched, nothing is replaced
        if run(["git", "-C", str(dest), "submodule", "update", "--init", "--recursive"]):
            raise ValueError("git submodule update failed.")
    elif dest.exists() and any(dest.iterdir()):
        raise ValueError(f"{dest} exists and is not a git checkout: not touching it. Choose another folder.")
    elif run(["git", "clone", "--recursive", FLYCAST_REPO, str(dest)]):
        raise ValueError("git clone failed.")
    build = dest / "build"
    if run(["cmake", "-S", str(dest), "-B", str(build), "-DCMAKE_BUILD_TYPE=Release"]) or \
            run(["cmake", "--build", str(build), "--config", "Release", "--parallel"]):
        raise ValueError("The Flycast build failed. Use the release download instead.")
    return next(build.rglob("flycast.exe"), None) or next(build.rglob("flycast"), None)


def offer_flycast_bios(exe, cfg, ask=input, emit=console_emit):
    """Offer to COPY the maintainer's own Dreamcast boot ROM into Flycast's data/ (never moves, never overwrites)."""
    exe = Path(exe)
    if flycast_bios(exe):
        return None
    src_dir = cfg.get("DC_BIOS_DIR") or ""
    src = next((Path(src_dir) / n for n in FLYCAST_BIOS if src_dir and (Path(src_dir) / n).is_file()), None)
    if not src:
        emit(f"Flycast: put YOUR OWN Dreamcast boot ROM named dc_boot.bin in {exe.parent / 'data'} (the launcher never downloads a BIOS).\n")
        return None
    target = exe.parent / "data" / "dc_boot.bin"
    if confirm(f"Copy {src} to {target}?", ask):
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(src, target)
        return target
    return None


def explain_demul(emit=console_emit):
    emit("Demul is closed source and cannot be fetched automatically by this launcher.\n"
         f"  Download it yourself from {DEMUL_URL}\n"
         f"  and unpack it beside this repository (e.g. {ROOT.parent / 'demul'}), then set DC_EMU to demul.exe in setup.\n")


def msys_bash(command, env=None, emit=console_emit, label="MSYS2 command"):
    """Run a shell command in MSYS2 MINGW64 (the build scripts need it); returns the exit code. Its lines go to emit."""
    root = Path((env or {}).get("MSYS2_ROOT") or os.environ.get("MSYS2_ROOT") or "C:/msys64")
    bash = root / "usr" / "bin" / "bash.exe"
    if not bash.is_file():
        raise ValueError(f"MSYS2 not found at {root}. Install it or set MSYS2_ROOT.")
    full = dict(os.environ)
    full.update(env or {})
    full.update({"MSYSTEM": "MINGW64", "CHERE_INVOKING": "1", "LANG": "C"})
    return run_command(label, [str(bash), "-lc", command], emit, env=full)


def clone_repo(name, emit=console_emit):
    """Clone one public source repo with tools/setup-repos.ps1 (it keeps existing folders and never overwrites). Its lines go to emit."""
    script = ROOT / "tools" / "setup-repos.ps1"
    return run_command(f"Clone {name}", ["powershell", "-NoProfile", "-ExecutionPolicy", "Bypass", "-File", str(script), "-Only", name], emit)


def _ps(script, cfg, emit=console_emit):
    return run_command(f"tools/{script}", ["powershell", "-NoProfile", "-ExecutionPolicy", "Bypass", "-File", str(ROOT / "tools" / script)], emit, env=kos_env(cfg))


def archive_is_complete(path):
    """True when the archive reads to its end. A download that was stopped leaves a short file, and the toolchain build takes any
    file that exists for a finished download: it never fetches the rest, it only fails to unpack it."""
    opener = {".xz": lzma.open, ".gz": gzip.open, ".bz2": bz2.open}.get(Path(path).suffix)
    if opener is None:
        return True
    try:
        with opener(path, "rb") as stream:
            while stream.read(1 << 20):
                pass
    except (EOFError, OSError, lzma.LZMAError, zlib.error):
        return False
    return True


def set_aside_incomplete_downloads(folder, emit=console_emit):
    """Rename every incomplete archive in `folder` to NAME.partial (nothing is deleted), so the build downloads it again."""
    folder = Path(folder)
    for path in sorted(folder.glob("*.tar.*")) if folder.is_dir() else []:
        if archive_is_complete(path):
            continue
        moved, n = path.with_name(path.name + ".partial"), 1
        while moved.exists():
            moved, n = path.with_name(f"{path.name}.partial{n}"), n + 1
        size = path.stat().st_size / 1e6
        path.rename(moved)
        emit(f"{path.name} is incomplete ({size:.1f} MB: an earlier download was stopped). Moved to {moved.name}; it downloads again.\n")


def install_kos(cfg, ask=input, emit=console_emit):
    kos = ROOT / "third_party" / "KallistiOS"
    if not (kos / "kernel").is_dir() and confirm("Clone KallistiOS into third_party/?", ask):
        if clone_repo("KallistiOS", emit):
            raise ValueError("Cloning KallistiOS failed: the lines above say why.")
    if not (kos / "kernel").is_dir():
        return None
    cfg = dict(cfg, KOS_BASE=str(kos))
    if not guess(cfg).get("KOS_CC_BASE") and confirm(
            "Build the sh-elf toolchain (dc-chain, MSYS2)? It downloads and compiles GCC: a very long run (an hour or more).", ask):
        set_aside_incomplete_downloads(kos / "utils" / "kos-chain", emit)
        if _ps("build-toolchain.ps1", cfg, emit):
            raise ValueError("The sh-elf toolchain build failed: the lines above say why.")
    cfg.update({k: v for k, v in guess(cfg).items() if k == "KOS_CC_BASE"})
    if cfg.get("KOS_CC_BASE") and not (kos / "lib" / "dreamcast" / "libkallisti.a").exists() and confirm(
            "Build KallistiOS (tools/build-kos.ps1)?", ask):
        if _ps("build-kos.ps1", cfg, emit):
            raise ValueError("The KallistiOS build failed: the lines above say why.")
    return cfg


def install_sh4zam(cfg, ask=input, emit=console_emit):
    if not (ROOT / "third_party" / "SH4DER-PVR" / "third_party" / "sh4zam" / "source").is_dir() and confirm("Clone SH4DER-PVR (with its SH4ZAM and KOSMOS Maths) into third_party/?", ask):
        if clone_repo("SH4DER-PVR", emit):
            raise ValueError("Cloning SH4DER-PVR failed: the lines above say why.")
    if not cfg.get("KOS_BASE"):
        raise ValueError("SH4ZAM builds with KallistiOS: run 'install kos' first (KOS_BASE is not set).")
    if confirm("Build SH4ZAM (tools/build-sh4zam.sh, MSYS2)?", ask):
        script = (ROOT / "tools" / "build-sh4zam.sh").as_posix()
        if msys_bash(f"bash \"$(cygpath -u '{script}')\"", {k: v for k, v in cfg.items() if v}, emit, label="Build SH4ZAM"):
            raise ValueError("The SH4ZAM build failed: the lines above say why.")
    return None


def install_mkdcdisc(cfg, ask=input, emit=console_emit):
    src = ROOT / "third_party" / "mkdcdisc"
    if not (src / "meson.build").is_file() and confirm("Clone mkdcdisc into third_party/?", ask):
        if clone_repo("mkdcdisc", emit):
            raise ValueError("Cloning mkdcdisc failed: the lines above say why.")
    if not (src / "meson.build").is_file():
        return None
    if (src / "build").exists():
        emit(f"mkdcdisc: {src / 'build'} exists; not touching it.\n")
        return None
    if confirm("Build mkdcdisc with meson and ninja (MSYS2 MINGW64; needs meson and libisofs, see its BUILDING.md)?", ask):
        if msys_bash(f"cd \"$(cygpath -u '{src.as_posix()}')\" && meson setup build && ninja -C build", emit=emit, label="Build mkdcdisc"):
            raise ValueError("The mkdcdisc build failed: the lines above say why.")
    return None


def install_flycast(cfg, ask=input, emit=console_emit):
    """Offer the release download (default) or a source build; records FLYCAST_EXE in config/config.local."""
    dest = ROOT.parent / "flycast"
    emit("Flycast is the default emulator (open source, GPL-2.0).\n")
    choice = ask("Install Flycast: 1) official release zip (small, recommended)  2) build from source (long)  3) cancel [1]: ").strip() or "1"
    exe = None
    if choice == "1":
        if dest.exists() and any(dest.iterdir()):
            emit(f"{dest} exists; the release is extracted into it only if no file clashes.\n")
        exe = install_flycast_release(dest, ask, emit=emit)
    elif choice == "2":
        exe = install_flycast_build(dest, ask, emit=emit)
    if exe:
        cfg["FLYCAST_EXE"] = str(exe)
        save({**load_file(), "FLYCAST_EXE": str(exe)})
        offer_flycast_bios(exe, cfg, ask, emit)
    return exe


INSTALLERS = {"msys2": install_msys2, "build-python": install_build_python, "ffmpeg": install_ffmpeg, "flycast": install_flycast, "kos": install_kos,
              "sh4zam": install_sh4zam, "mkdcdisc": install_mkdcdisc, "exe": install_exe, "gh": install_gh, "git": install_git}


def run_installer(name, cfg, ask=input, emit=console_emit):
    try:
        result = INSTALLERS[name](cfg, ask, emit)
    except (OSError, ValueError, urllib.error.URLError) as exc:
        emit(f"install {name} failed: {exc}\n")
        return 1
    if isinstance(result, dict):   # KOS: remember the paths it found
        found = {k: v for k, v in result.items() if k in ("KOS_BASE", "KOS_CC_BASE")}
        cfg.update(found)
        save({**load_file(), **found})
    return 0


def offer_missing(cfg, ask=input, emit=console_emit):
    """Walk the missing tools and ask about each one; never silent. Every line goes to emit (the window's log, or the console).
    Returns 1 when an install failed, else 0. GitHub CLI (gh) comes last: offered while it is missing, never required."""
    todo = setup_plan(cfg)
    if not todo:
        emit("Nothing missing that the launcher can fetch.\n")
    code = 0
    for name, why in todo:
        if confirm(f"Missing: {why}. Set up {name} now?", ask):
            code |= run_installer(name, cfg, ask, emit)
    if not any(emulator_exe(cfg, e) for e in EMULATORS):
        explain_demul(emit)
    return code


def setup_plan(cfg):
    """(install name, why) for every tool Set up everything installs, in order: Git (the repos need it), the missing tools, GitHub CLI (gh)."""
    git = [] if shutil.which("git") else [("git", "Git, which fetching the source repos needs")]
    gh = [] if shutil.which("gh") else [("gh", "GitHub CLI (gh), for updates from GitHub")]
    return git + missing_tools(cfg) + gh


def auto_yes(prompt):
    """The answer to every question an installer asks when it runs without one: yes; Flycast takes the release zip, never the long source build."""
    return "1" if prompt.startswith("Install Flycast") else "y"


def install_missing(cfg, emit=console_emit, skip=()):
    """Install every tool that is missing, one after the other, with no questions. A tool that is already there is not in the plan, so it is
    skipped. Stops at the first install that fails. Returns 0 or that install's exit code."""
    plan = [(name, why) for name, why in setup_plan(cfg) if name not in skip]
    if not plan:
        emit("Every tool the launcher can fetch is already set up.\n")
        return 0
    for name, why in plan:
        emit(f"\n=== {why} ===\n")
        code = run_installer(name, cfg, auto_yes, emit)
        if code:
            emit(f"\nStopped at: {why}. The lines above say why.\n")
            return code
    emit("\nEvery tool the launcher can fetch is set up.\n")
    return 0


def setup_everything(cfg, emit=console_emit):
    """The queue behind Set up everything: fetch the repos, then install every missing tool, one after the other with no questions
    (the caller asked once for the whole queue). Stops at the first step that fails. Returns 0 or that step's exit code."""
    if not shutil.which("git"):   # the repos come from git: it goes first
        emit("\n=== Git, which fetching the source repos needs ===\n")
        code = run_installer("git", cfg, auto_yes, emit)
        if code:
            emit("\nSet up stopped: Git is not installed. The lines above say why.\n")
            return code
    script = ROOT / "tools" / "setup-repos.ps1"
    code = run_command("Fetch source repos", ["powershell", "-NoProfile", "-ExecutionPolicy", "Bypass", "-File", str(script)], emit)
    if code:
        emit("\nSet up stopped: the source repos were not fetched. The lines above say why.\n")
        return code
    cfg = load()
    for k, v in guess(cfg).items():
        if not cfg.get(k):
            cfg[k] = v
    return install_missing(cfg, emit, skip=("git",))   # git is done above; this window may not see it on PATH yet


def cmd_install(args):
    """install [flycast|demul|kos|sh4zam|mkdcdisc ...]: offer to fetch and build, asking before every step."""
    cfg = load()
    for k, v in guess(cfg).items():
        if not cfg.get(k):
            cfg[k] = v
    names = [a.lower() for a in args or []]
    if not names:
        return offer_missing(cfg)
    code = 0
    for n in names:
        if n == "demul":
            explain_demul()
        elif n in INSTALLERS:
            code |= run_installer(n, cfg)
        else:
            print(f"Unknown tool {n!r}. Choose from: {', '.join(INSTALLERS)}, demul", file=sys.stderr)
            code = 2
    return code



def cmd_repos(_, ask=None, emit=console_emit, offer_tools=True):
    """Fetch public source dependencies only; game images and BIOS stay user supplied. `ask` replaces input() (the window passes its dialogs);
    `emit` gets every line of the fetch (the window's log, or the console). offer_tools=False: the repos only, no questions after them."""
    script = ROOT / "tools" / "setup-repos.ps1"
    code = run_command("Fetch source repos", ["powershell", "-NoProfile", "-ExecutionPolicy", "Bypass", "-File", str(script)], emit)
    if code == 0 and offer_tools and (ask or sys.stdin.isatty()):
        emit("\nThe libraries are cloned. The launcher can also build them and fetch an emulator; it asks before every step.\n")
        return offer_missing(load(), ask or input, emit)   # 1 when an offered install failed
    return code


def missing_build_deps(cfg):
    """[(install name, why)] of what a build step needs and this machine lacks: Python packages, FFmpeg, mkdcdisc.
    The names are `pip:<package>`, `ffmpeg` or an INSTALLERS key. The Python packages are the build Python's: while it imports them
    all, the launcher's own interpreter (which runs no asset tool) is not asked."""
    out = []
    if not build_env_ready():
        out = [(f"pip:{package}", f"Python package {package}") for module, package in PY_REQUIREMENTS
               if importlib.util.find_spec(module) is None]
    if not shutil.which("ffmpeg"):
        out.append(("ffmpeg", "FFmpeg"))
    if not mkdcdisc_found():
        out.append(("mkdcdisc", "mkdcdisc (disc image builder)"))
    if os.name == "nt" and not mingw_gcc_found():
        out.append(("mingw-gcc", "the host gcc (MinGW, used by the asset bake)"))
    return out


def mingw_bin(cfg=None):
    """The MinGW bin folder the bake puts first on PATH: MINGW_BIN from the config, else MSYS2's mingw64/bin."""
    configured = (cfg or {}).get("MINGW_BIN") or load().get("MINGW_BIN")
    if configured:
        return Path(configured)
    return Path(os.environ.get("MSYS2_ROOT") or "C:/msys64") / "mingw64" / "bin"


def mingw_gcc_found(cfg=None):
    return (mingw_bin(cfg) / "gcc.exe").is_file()


def build_dep_fix(name):
    if name.startswith("pip:"):
        return FIX["python-package"].format(pkg=name[4:])
    return FIX[name]


def install_build_dep(name, cfg, ask=input, say=print):
    """Offer to install one missing build dependency with the existing install paths; True when it is there now, "restart"
    when it is installed but needs a new launcher process to be seen, False when declined or failed.
    Always a visible question first, never a silent download."""
    if name.startswith("pip:"):
        package = name[4:]
        if not confirm(f"A build step needs the Python package {package}. Install it with pip now?", ask):
            return False
        say(f"Installing {package} ...\n")
        return subprocess.call([sys.executable, "-m", "pip", "install", package]) == 0
    if name == "mingw-gcc":
        if not confirm("The asset bake needs the host gcc (MinGW). Install it with MSYS2's pacman (pacman -S --needed mingw-w64-x86_64-gcc)?", ask):
            return False
        try:
            code = msys_bash("pacman -S --needed --noconfirm mingw-w64-x86_64-gcc", kos_env(cfg), emit=say, label="pacman (mingw gcc)")
        except ValueError as exc:
            say(f"{exc}\n")
            return False
        return code == 0 and mingw_gcc_found(cfg)
    if name == "mkdcdisc":
        if not confirm("A build step needs mkdcdisc. Set it up now (clone and build)?", ask):
            return False
        return run_installer("mkdcdisc", cfg, ask, say) == 0 and mkdcdisc_found()
    if name == "ffmpeg" and shutil.which("winget"):
        if not confirm("A build step needs FFmpeg. Install it with winget (winget install Gyan.FFmpeg)?", ask):
            return False
        code = subprocess.call(["winget", "install", "Gyan.FFmpeg"])
        if code != 0:
            say(f"winget stopped with exit code {code}: FFmpeg was not installed.\n")
            return False
        refresh_path()   # #317: the new PATH from the registry, so this build sees FFmpeg with no relaunch
        if shutil.which("ffmpeg"):
            return True
        say("FFmpeg is installed. Close and reopen the launcher so it is on PATH, then build again.\n")
        return "restart"   # installed, but this process cannot see it yet: no retry, and no "not installed" line either
    return False


def make_recover(cfg, ask=input, say=print):
    """The `recover(label)` hook of run_streaming: after a failed step, offer what is missing; True when something was installed."""
    def recover(_label):
        missing = missing_build_deps(cfg)
        if not missing:
            return False
        say("\nThe step failed and something the build needs is missing: " + ", ".join(why for _, why in missing) + ".\n")
        fixed = False
        for name, why in missing:
            done = install_build_dep(name, cfg, ask, say)
            if done is True:
                fixed = True
            elif done is False:
                say(f"Not installed: {why}. Fix by hand: {build_dep_fix(name)}\n")
        return fixed
    return recover


def git_run(args, run=subprocess.run, timeout=90):
    """git in this checkout; never prompts for a password. Raises OSError / TimeoutExpired like subprocess does."""
    return run(["git", "-C", str(ROOT), *args], capture_output=True, text=True, timeout=timeout,
               env=dict(os.environ, GIT_TERMINAL_PROMPT="0"))


def update_choice(file_cfg):
    """True / False once she answered the first-run question, None while it was never asked (nothing is checked then)."""
    return {"yes": True, "no": False}.get((file_cfg.get("UPDATE_CHECK") or "").strip().lower())


def update_check_due(file_cfg, now, boot=False):
    """An automatic check runs only after a yes, at a launcher start, or once a day after the last one."""
    if update_choice(file_cfg) is not True:
        return False
    try:
        last = float(file_cfg.get("UPDATE_LAST") or 0)
    except ValueError:
        last = 0
    return boot or now - last >= UPDATE_EVERY or last > now


def remember_update_values(**values):
    """Write UPDATE_CHECK / UPDATE_LAST into config.local without touching any other line."""
    save({**load_file(), **{k: str(v) for k, v in values.items() if k in UPDATE_KEYS}})


def check_for_update(url=UPDATE_URL, run=git_run):
    """How many commits the main branch on GitHub has that this checkout lacks, or None when anything is odd (no network,
    not a git checkout, a timeout, not on main, history that is not a fast-forward of GitHub's main): the badge stays off and nothing is said. The only network call is a fetch of main."""
    try:
        if run(["rev-parse", "--is-inside-work-tree"]).returncode != 0:
            return None
        if run(["fetch", "--quiet", "--no-tags", url, UPDATE_BRANCH]).returncode != 0:
            return None
        branch = run(["rev-parse", "--abbrev-ref", "HEAD"])
        if branch.returncode != 0 or branch.stdout.strip() != UPDATE_BRANCH:
            return None   # Update only works on main
        if run(["merge-base", "--is-ancestor", "HEAD", "FETCH_HEAD"]).returncode != 0:
            return None   # not a fast-forward: Update would refuse, so no badge
        counted = run(["rev-list", "--count", "HEAD..FETCH_HEAD"])
        return int(counted.stdout.strip()) if counted.returncode == 0 else None
    except (OSError, ValueError, subprocess.SubprocessError):
        return None


def apply_update(url=UPDATE_URL, run=git_run):
    """Pull main by fast-forward only. Returns (ok, plain message). A changed file, another branch or a history that does not
    line up is refused with what to do; nothing is ever discarded, overwritten or reset."""
    try:
        branch = run(["rev-parse", "--abbrev-ref", "HEAD"])
        if branch.returncode != 0:
            return False, "This folder is not a git checkout (a downloaded zip?), so it cannot update itself. Clone the project to get updates."
        if branch.stdout.strip() != UPDATE_BRANCH:
            return False, (f"You are on the branch '{branch.stdout.strip()}'. The launcher only updates '{UPDATE_BRANCH}'. "
                           f"Switch with: git switch {UPDATE_BRANCH}   Nothing was changed.")
        state = run(["status", "--porcelain", "--untracked-files=no"])
        if state.returncode != 0:
            return False, "git could not tell whether you have changes that are not committed, so nothing was changed. Run 'git status' to see why."
        dirty = state.stdout.strip()
        if dirty:
            return False, ("You have changes that are not committed (" + dirty.splitlines()[0].strip() + (", ..." if len(dirty.splitlines()) > 1 else "")
                           + "). The launcher never overwrites them. Commit them, or move them aside, then press Update again. Nothing was changed.")
        if run(["fetch", "--quiet", "--no-tags", url, UPDATE_BRANCH]).returncode != 0:
            return False, "Could not reach GitHub. Nothing was changed; try again when you are online."
        old = run(["rev-parse", "HEAD"]).stdout.strip()
        if run(["merge-base", "--is-ancestor", "FETCH_HEAD", "HEAD"]).returncode == 0:
            return True, "Already up to date."
        if run(["merge-base", "--is-ancestor", "HEAD", "FETCH_HEAD"]).returncode != 0:
            return False, ("Your main has commits that GitHub's main does not, so it cannot be brought up to date by a plain pull "
                           "(it is not a fast-forward). Nothing was changed. Merge or rebase by hand with git.")
        merged = run(["merge", "--ff-only", "--quiet", "FETCH_HEAD"])
        if merged.returncode != 0:
            return False, "git could not update: " + (merged.stderr.strip().splitlines() or ["unknown reason"])[0] + " Nothing was changed."
        new = run(["rev-parse", "HEAD"]).stdout.strip()
        count = run(["rev-list", "--count", f"{old}..{new}"]).stdout.strip()
        return True, f"Updated: {count} new commit(s) ({old[:7]} to {new[:7]})."
    except (OSError, subprocess.SubprocessError) as exc:
        return False, f"git could not run: {exc}. Nothing was changed."


def run_update(before, apply=None, ask_new=None):
    """The whole Update, with no Tk in it (the window runs it on a worker thread): {ok, message, added}."""
    try:
        ok, message = (apply or apply_update)()
        out = {"ok": ok, "message": message}
        if ok and not message.startswith("Already"):
            out["added"] = (ask_new or new_requirements)(before)
        return out
    except Exception as exc:   # never leave the window waiting
        return {"ok": False, "message": f"The update failed: {exc}. Nothing was changed by the launcher."}


def failing_requirements(cfg):
    """[{message, fix}] for every doctor FAIL: the one list an update compares before and after."""
    return [{"message": m, "fix": f} for level, m, f, _g in run_checks(cfg) if level == "FAIL"]


def cmd_requirements(_):
    """Print the failing doctor checks as JSON (the launcher runs this in the NEW code after an update)."""
    print(json.dumps(failing_requirements(load())))
    return 0


def new_requirements(before, run=subprocess.run):
    """What the updated code needs that was not already a problem: asks the new launcher.py on disk (this process still holds
    the old code). Returns [{message, fix}], or None when the new code cannot be asked."""
    try:
        done = run([sys.executable, str(ROOT / "launcher" / "launcher.py"), "requirements"], capture_output=True, text=True, timeout=120)
        after = json.loads(done.stdout.strip().splitlines()[-1])
    except (OSError, ValueError, IndexError, subprocess.SubprocessError):
        return None
    known = {b["message"] for b in before}
    return [a for a in after if a["message"] not in known]


BAKE_LIMITS = ROOT / "tools" / "assets" / "bake_limits.py"


def bake_limits():
    spec = importlib.util.spec_from_file_location("bake_limits", BAKE_LIMITS)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def cap_cores(say=print):
    """#314 (b5 report: "I set it to 28 cores and it used all 32"): the Cores number is the most logical cores the WHOLE build may use. Only the bake
    tools pinned themselves (bake_limits.apply); the launcher's own steps (Halo 2 map preparation, menu audio / graphics), build-game.ps1's other children,
    make, the compilers and ffmpeg ran on every core. The launcher pins its own process to the first <budget> cores before the first step: every process
    a step starts inherits that mask from its creation (no race). Returns the budget."""
    limits = bake_limits()
    limits.leave_cores_free()
    n = limits.budget()
    say(f"Cores: this build uses at most {n} of {os.cpu_count() or n} logical cores.\n")
    return n


CURL_RC = """# written by the launcher for every toolchain download: one that stops moving is dropped and tried again from where it was
# (curl -C -), the script's next mirror follows, and after that the step fails with curl's message instead of waiting for ever
speed-limit = 20480
speed-time = 30
connect-timeout = 20
retry = 6
retry-delay = 3
retry-all-errors
"""


def curl_home():
    """The folder curl reads its .curlrc from (CURL_HOME): the toolchain build downloads GCC and more with plain curl, which has no
    stall timeout of its own."""
    folder = ROOT / "build" / "curl-home"
    rc = folder / ".curlrc"
    if not rc.is_file() or rc.read_text(encoding="utf-8") != CURL_RC:
        folder.mkdir(parents=True, exist_ok=True)
        rc.write_text(CURL_RC, encoding="utf-8", newline="\n")
    return folder.as_posix()


def kos_env(cfg):
    env = dict(os.environ)
    env.update({k: v for k, v in cfg.items() if v})
    env.setdefault("CURL_HOME", curl_home())
    try:
        n = bake_limits().budget(reserve=env.get("BAKE_RESERVE_THREADS") or None)
    except ValueError:
        n = None
    if n:   # the libraries' worker pools (Numba, OpenMP, OpenBLAS) never above the Cores number; bake_limits.apply lowers it further per process
        for var in ("NUMBA_NUM_THREADS", "OMP_NUM_THREADS", "OPENBLAS_NUM_THREADS"):
            env[var] = str(min(n, int(env[var]) if str(env.get(var, "")).isdigit() else n))
    if not cfg.get("PYTHON") and build_venv_python().is_file():
        env["PYTHON"] = str(build_venv_python())   # build-game.ps1 (Find-WindowsPython) and its child steps use the build Python too
    return env


def build_env_ready():
    """True when the build Python exists and imports every package the asset tools need."""
    py = build_venv_python()
    if not py.is_file():
        return False
    return all(subprocess.call([str(py), "-c", f"import {module}"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL) == 0
               for module, _package in PY_REQUIREMENTS)


FRESH_DEPS = ROOT / "tools" / "fresh_deps.py"   # #313: the public repos a fresh clone lacks (SH4DER-PVR at its pin, Invader, OpenCE's pinned commit)


def fresh_deps():
    spec = importlib.util.spec_from_file_location("fresh_deps", FRESH_DEPS)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def ensure_fresh_deps(cfg, say=print):
    """Clone / fetch the public source a build of this content needs (tools/fresh_deps.py ensure); RuntimeError with the fix when something is still
    missing, before the first long step (b5 log: the OpenCE pinned commit stopped Build after the whole campaign compile, #313)."""
    left = fresh_deps().ensure(build_content(cfg), say=lambda t: say(t + "\n"))
    if left:
        raise RuntimeError("; ".join(f"{name}: {why}. Fix: {fix}" for name, why, fix in left))


def prepare_build_env(cfg, ask=input, say=print, run_step=None):
    """Repair missing build Python packages automatically before any long step.
    Other tools (host gcc, FFmpeg, mkdcdisc) still use their install questions.
    A failed Python setup stops the build instead of falling through to a partial environment.
    First the public source repos and pins a fresh clone lacks (ensure_fresh_deps): fetched, or the build stops here."""
    ensure_fresh_deps(cfg, say)
    cap_cores(say)
    if not build_env_ready():
        say("Setting up missing build Python packages automatically ...\n")
        argv = [sys.executable, str(BUILD_VENV_SETUP)]
        if (run_step(argv) if run_step else subprocess.call(argv)) != 0:   # run_step: the window streams the output into its log
            raise RuntimeError("Build Python setup failed. See the install error above, then retry Build.")
        if not build_env_ready():
            raise RuntimeError("Build Python packages still cannot load after setup. See the install output above, then retry Build.")
    use_venv = build_env_ready()
    for name, why in missing_build_deps(cfg):
        if name.startswith("pip:") and use_venv:
            continue   # the build Python has them; the launcher's own Python is not what builds
        if install_build_dep(name, cfg, ask, say) is False:
            say(f"Not installed: {why}. Fix by hand: {build_dep_fix(name)}\n")
    left = [why for name, why in missing_build_deps(cfg) if not (name.startswith("pip:") and use_venv)]
    if left:   # #317: never a build with something missing (it would stop after a long step); SETUP offers each one
        raise RuntimeError(f"The build needs {', '.join(left)}. SETUP > Fetch Tools installs them, then Build again.")


def build_problem(cfg):
    """Why a build cannot start (plain words and the fix), or None. Checked before any long step runs."""
    if not cfg.get("HALO2_XISO"):
        return HALO2_REQUIRED
    if not cfg.get("HALO_XISO"):
        return f"HALO_XISO is required: choose your own original Halo CE Xbox disc image. Run: {L} setup"
    for k in ("HALO_XISO", "HALO2_XISO"):
        if not Path(cfg[k]).exists():
            return f"{LABELS[k]} not found at {cfg[k]}. Run: {L} setup"
    if cfg.get("HALO2_MMP_XISO") and not Path(cfg["HALO2_MMP_XISO"]).exists():   # optional, but a saved path must still be there
        return f"{LABELS['HALO2_MMP_XISO']} not found at {cfg['HALO2_MMP_XISO']}. Pick it again or clear it in Settings (or: {L} setup)"
    if not cfg.get("KOS_BASE"):
        return f"KallistiOS is not set up yet. Run: {L} setup (or {L} install kos), then {L} doctor"
    if not (Path(cfg["KOS_BASE"]) / "lib" / "dreamcast" / "libkallisti.a").exists():
        return f"KallistiOS at {cfg['KOS_BASE']} is not built yet. Run: {L} install kos"
    if os.name == "nt" and msys2_missing_packages():   # #317: the build never starts with a prerequisite missing; SETUP offers it in one question
        return (f"MSYS2 or its build packages are missing ({', '.join(msys2_missing_packages()[:3])}, ...). "
                f"SETUP > Fetch Tools installs them (or: {L} install msys2).")
    content = build_content(cfg)
    campaign, multiplayer = content in ("campaign", "both"), content in ("multiplayer", "both")
    discs = ROOT / "assets_build" / "discs"
    if play_mode(cfg) == "gdrom":
        if campaign and not (ROOT / "assets_build" / "disc" / "a10" / "map.bin").is_file():
            return ("GD-ROM splits the staged campaign maps between two discs, and assets_build/disc/a10/map.bin is not there: "
                    "python tools/assets/build_map.py --all, then python tools/assets/build_map.py --map a10 (docs/BUILD.md, step 7).")
        old = [d for d in (discs / "disc1", discs / "disc2") if campaign and d.exists()] + [d for d in (discs / "disc3",) if multiplayer and d.exists()]
        if old:
            return (f"{', '.join(str(d) for d in old)} already exist from an earlier disc build, and the launcher never deletes or overwrites. "
                    "Move that folder away (Recycle Bin), then build again.")
        images = built_images(cfg)
        have = [i for i in images if i.exists()]
        if have:
            return (f"{', '.join(str(i) for i in have)} already exist, and the launcher never overwrites an image. "
                    "Rename or move them (for example add -old to the name), then build again.")
        spaced = [str(x) for x in (discs, *images) if " " in str(x)]
        if spaced:   # these paths go into make's command line, which build-game.ps1 does not quote
            return (f"The disc build cannot use a path with a space in it ({spaced[0]}). "
                    "Choose an output folder without spaces in Settings (Output folder); a repo folder with spaces has to move.")
    elif multiplayer and not (campaign and FULL_IMAGE_READY):   # the MULTIPLAYER-only single image's stage (tools/stage_discs.py --mp-stage) is made new each build
        stage = ROOT / "assets_build" / "disc_mp"
        if stage.exists():
            return (f"{stage} already exists from an earlier multiplayer build, and the launcher never deletes or overwrites. "
                    "Move that folder away (Recycle Bin), then build again.")
        if " " in str(stage):
            return (f"The multiplayer build cannot use a path with a space in it ({stage}): a repo folder with spaces has to move.")
    return None


def build_steps(cfg):
    """[(label, argv)] of one build, in order. Emulator and GDemu write one image; GD-ROM then splits it into two discs.
    The GDemu image is byte for byte the Emulator image (same steps, same arguments, every map on it), so the game's single-image rule
    (src/disc_prompt.c disc_single_image) holds on it and it never asks for a disc.
    BUILD_CONTENT (F15.content): campaign is exactly that build; multiplayer bakes and stages the MULTIPLAYER half instead (build-game.ps1 -Content
    multiplayer: one single image, or disc 3 for GD-ROM); both is ONE single image of both halves (build-game.ps1 -Content both, F15.exec), or for GD-ROM
    discs 1 and 2 then disc 3."""
    py = build_python()
    script = ROOT / "tools" / "build-game.ps1"
    content = build_content(cfg)
    steps = [("Prepare the Halo 2 map for Cortana", [py, str(ROOT / "tools" / "assets" / "h2_cortana.py"), "--prepare-map"]),
             ("Extract and convert the Halo 2 maps", [py, str(ROOT / "tools" / "assets" / "h2_maps.py")]),
             ("Extract menu audio", [py, str(ROOT / "tools" / "extract-menu-audio.py")]),
             ("Extract menu graphics", [py, str(ROOT / "tools" / "extract-menu-graphics.py")])]
    quote = lambda text: "'" + text.replace("'", "''") + "'"
    if content == "both" and FULL_IMAGE_READY and play_mode(cfg) != "gdrom":   # F15.exec: one image, the campaign ELF boots and MULTIPLAYER hops on it
        # #316: the release path, the same as Lead's TESTER image (tools/release_build.py): bake, gates, then the image from the checked bake.
        rb = release_build()
        try:
            budget = bake_limits().budget(reserve=cfg.get("BAKE_RESERVE_THREADS") or None)
        except ValueError:
            budget = 1
        make_args = ','.join(quote(a) for a in rb.make_args(budget))
        image_args = ' '.join(rb.RELEASE_IMAGE_ARGS)
        image = f"& {quote(str(script))} {image_args} -MakeArgs @({make_args}); exit $LASTEXITCODE"
        bake = f"& {quote(str(script))} {' '.join(rb.RELEASE_BAKE_ARGS)}; exit $LASTEXITCODE"
        steps += [("Check the tree and note what the bake must not change", [py, str(RELEASE), "preflight"]),
                  ("Bake both halves", ["powershell", "-NoProfile", "-ExecutionPolicy", "Bypass", "-Command", bake]),
                  # VQ k-means SHA256 locks depend on CPU/OpenBLAS float32 sgemm; run them in release_build.py gates without --skip-locks.
                  ("Check the bake", [py, str(RELEASE), "gates", "--skip-locks"]),
                  ("Compile the game and write the disc image", ["powershell", "-NoProfile", "-ExecutionPolicy", "Bypass", "-Command", image])]
        return steps
    if content in ("campaign", "both"):
        steps.append(("Compile the game and write the disc image",
                      ["powershell", "-NoProfile", "-ExecutionPolicy", "Bypass", "-File", str(script)]))
        if play_mode(cfg) == "gdrom":
            # -File cannot pass a list to -MakeArgs, so the disc builds go through -Command (docs/BUILD.md "The two release discs").
            discs = ROOT / "assets_build" / "discs"
            steps.append(("Split the game into disc 1 and disc 2", [py, str(ROOT / "tools" / "disc_drop.py")]))   # stage_discs.py minus the three DISCOGRAPHY songs (a wrapper: stage_discs.py is in the bake fingerprint)
            for n, image in enumerate(built_images(cfg)[:2], 1):
                make_args = ",".join(quote(a) for a in ("disc", f"DISC_ASSETS={(discs / f'disc{n}').as_posix()}", f"CDI_OUT={image.as_posix()}", "DISC_GATE=1"))   # DISC GATE: the CD-R discs only (Makefile)
                command = f"& {quote(str(script))} -SkipProfileBake -MakeArgs @({make_args}); exit $LASTEXITCODE"
                steps.append((f"Write the disc {n} image", ["powershell", "-NoProfile", "-ExecutionPolicy", "Bypass", "-Command", command]))
    if content in ("multiplayer", "both"):
        if play_mode(cfg) == "gdrom":
            image = built_images(cfg)[-1]
            make_args = ",".join(quote(a) for a in ("mp-disc", f"MP_CDI_OUT={image.as_posix()}", "DISC_GATE=1"))   # DISC GATE: the CD-R discs only (Makefile)
            command = f"& {quote(str(script))} -Content multiplayer -MpRelease -MakeArgs @({make_args}); exit $LASTEXITCODE"
            steps.append(("Bake multiplayer and write the disc 3 image", ["powershell", "-NoProfile", "-ExecutionPolicy", "Bypass", "-Command", command]))
        else:
            steps.append(("Bake multiplayer and write its image",
                          ["powershell", "-NoProfile", "-ExecutionPolicy", "Bypass", "-File", str(script), "-Content", "multiplayer"]))
    return steps


def cmd_build(_):
    cfg = load()
    problem = build_problem(cfg)
    if problem:
        print(f"Cannot build yet. '{L} status' shows what is left; '{L} setup' sets the paths.", file=sys.stderr)
        sys.exit(problem)
    print(cdr_notice(cfg), end="")
    try:
        prepare_build_env(cfg, input if sys.stdin.isatty() else lambda _q: "n", print)
    except RuntimeError as exc:
        print(str(exc), file=sys.stderr)
        return 1
    ok, who = acquire_build_lock("launcher build")
    if not ok:
        print(f"A build is already running: {who}. Wait for it to finish.", file=sys.stderr)
        return 1
    try:
        return build_all(cfg)
    finally:
        release_build_lock()


def build_all(cfg):
    steps = build_steps(cfg)
    for n, (label, argv) in enumerate(steps, 1):
        problem = build_lock_problem()
        if problem:
            print(f"\nBuild stopped: {problem}", file=sys.stderr)
            return 1
        print(f"\n== Build step {n} of {len(steps)}: {label} ==", flush=True)
        result = subprocess.call(argv, env=kos_env(cfg))
        if result and sys.stdin.isatty() and make_recover(cfg, input, print)(label):
            print(f"\n== Build step {n} of {len(steps)}: {label} (second try) ==", flush=True)
            result = subprocess.call(argv, env=kos_env(cfg))
        if result:
            print(f"\nBuild stopped in step {n} ({label}), exit code {result}. Read the lines above for the reason; "
                  f"'{L} doctor' checks your setup.", file=sys.stderr)
            return result
    shown = ", ".join(str(i) for i in built_images(cfg))
    print(f"\nBuild finished. Image: {shown}\n" + (f"Start it with: {L} run" if play_mode(cfg) == "emulator" else f"Next: {L} status"))
    return 0


IMAGE_NAMES = {   # docs/VERSIONING.md "CDI file names": one build counter, the suffix names the content (F15.content)
    "campaign": re.compile(r"^halo-dce-v\d+\.\d+(?:\.\d+)?-b\d+\.cdi$"),   # v0.55 (percent) and the old v0.5.5 triple both stay launchable
    "multiplayer": re.compile(r"^halo-dce-v\d+\.\d+(?:\.\d+)?-b\d+-mp(?:\d+\.\d+(?:\.\d+)?)?(-PARITYTEST)?\.cdi$"),   # -mp0.15: the MP version, a label and not a counter
    "both": re.compile(r"^halo-dce-v\d+\.\d+(?:\.\d+)?-b\d+-full-mp(?:\d+\.\d+(?:\.\d+)?)?(-PARITYTEST)?\.cdi$"),
}
IMAGE_SUFFIX = {"campaign": "", "multiplayer": "-mp*", "both": "-full-mp*"}   # the glob shown while there is no image yet


FALLBACK_ORDER = ("both", "multiplayer", "campaign")   # no image of the chosen content: the newest of the first of these that has one


def newest_of(out, content):
    """The newest image of `content` in `out` (newest by file time), or None."""
    images = [p for p in Path(out).glob("halo-dce-v*-b*.cdi") if p.is_file() and IMAGE_NAMES[content].match(p.name)]
    return max(images, key=lambda p: p.stat().st_mtime) if images else None


def built_image(cfg, content=None):
    """The newest numbered image of `content` in the output folder (halo-dce-v<NN>-b<N>[-mp<NN>|-full-mp<NN>].cdi, newest by file time); None = what this
    build makes first (the multiplayer image for BUILD_CONTENT multiplayer, else the campaign one). With none of that content and `content` not named
    (Use newest build, Play with an empty image field), the newest numbered image of any content is taken: both first, then multiplayer, then campaign
    (BUILD_CONTENT empty means campaign, while out/ may hold only -full-mp images). With no image at all, the pattern itself is returned, so the screens
    say there is no image yet."""
    named = content is not None
    content = content or ("multiplayer" if build_content(cfg) == "multiplayer" else "both" if build_content(cfg) == "both" and FULL_IMAGE_READY else "campaign")
    out = Path(cfg.get("DC_OUT") or ROOT / "out")
    image = newest_of(out, content)
    if image:
        return image
    if not named:
        for other in FALLBACK_ORDER:
            image = newest_of(out, other)
            if image:
                return image
    return out / f"halo-dce-v*-b*{IMAGE_SUFFIX[content]}{'-PARITYTEST' if content == 'multiplayer' and not MP_APPROVED else ''}.cdi"   # both: the TESTER name (#316)


def newest_build(cfg):
    """The Use newest build button: (image path or None, the status line). The chosen content's newest image when there is one, else the newest of any
    content (built_image); the status names the file."""
    latest = Path(built_image(cfg))
    if latest.is_file():
        return latest, f"Newest build selected: {latest.name}"
    return None, "No built image found; image unchanged. Use Start here, step \"Build the game\"."


def built_images(cfg):
    """The image file(s) the chosen way of playing and the chosen content need: Emulator and GDemu one single image per half (BOTH: one image once
    F15.exec lands), GD-ROM disc 1 and disc 2 for the campaign half and disc 3 for the multiplayer half."""
    content = build_content(cfg)
    campaign, multiplayer = content in ("campaign", "both"), content in ("multiplayer", "both")
    if play_mode(cfg) == "gdrom":
        out = Path(cfg.get("DC_OUT") or ROOT / "out")
        return ([out / "halo-dce-disc1.cdi", out / "halo-dce-disc2.cdi"] if campaign else []) + \
               ([out / ("halo-dce-disc3.cdi" if MP_APPROVED else "halo-dce-disc3-PARITYTEST.cdi")] if multiplayer else [])
    if content == "both" and FULL_IMAGE_READY:
        return [built_image(cfg, "both")]
    return ([built_image(cfg, "campaign")] if campaign else []) + ([built_image(cfg, "multiplayer")] if multiplayer else [])


def gdmenu_menu_data(folder):
    """openMenu's menu_data folder for a picked folder: GDMENU Card Manager's own folder (tools/openMenu/menu_data inside it) or menu_data
    itself; None when it is neither."""
    if not folder:
        return None
    folder = Path(str(folder).strip().strip('"'))
    for cand in (folder / "tools" / "openMenu" / "menu_data", folder):
        if cand.is_dir() and cand.name.lower() == "menu_data":
            return cand
    return None


def write_gdemu_cover(cfg, region, menu_data, run=subprocess.run):
    """(ok, text): tools/gdemu_cover.py with the build Python, no console window. The backups go to <output folder>/gdemu-cover-backup."""
    backup = Path(cfg.get("DC_OUT") or ROOT / "out") / "gdemu-cover-backup"
    argv = [build_python(), str(COVER_TOOL), "--region", region, "--menu-data", str(menu_data), "--backup", str(backup)]
    try:
        r = run(argv, capture_output=True, text=True, cwd=ROOT, timeout=120, creationflags=CREATE_NO_WINDOW if os.name == "nt" else 0)
    except (OSError, subprocess.SubprocessError) as e:
        return False, f"Cover not written: {e}"
    return r.returncode == 0, (r.stdout if r.returncode == 0 else r.stderr or r.stdout).strip()


def image_built(path, now=None):
    """'built 2026-10-14 17:44:49 (3 min ago)' for the image file, or why there is none."""
    path = Path(path)
    if not path.is_file():
        return "no image at this path yet"
    stamp = path.stat().st_mtime
    secs = max(0, int((now if now is not None else time.time()) - stamp))
    if secs < 60:
        ago = f"{secs} s ago"
    elif secs < 3600:
        ago = f"{secs // 60} min ago"
    elif secs < 86400:
        ago = f"{secs // 3600} h {secs % 3600 // 60} min ago"
    else:
        ago = f"{secs // 86400} d {secs % 86400 // 3600} h ago"
    return f"built {time.strftime('%Y-%m-%d %H:%M:%S', time.localtime(stamp))} ({ago})"


def launch_image(cfg, image_path=None, emulator=None):
    """Start the image in `emulator` (flycast or demul); None = EMU from the config, Flycast first."""
    which = (emulator or pick_emulator(cfg)).lower()
    if which not in EMULATORS:
        raise ValueError(f"Unknown emulator {which!r}: choose flycast or demul.")
    emu = Path(cfg.get("FLYCAST_EXE" if which == "flycast" else "DC_EMU") or "")
    image = Path(image_path or cfg.get("DC_IMAGE") or built_image(cfg)).resolve()
    if not emu.is_file():
        if which == "flycast":
            raise ValueError("Flycast not found. Pick it on the Play tab, or run: python launcher/launcher.py install flycast")
        raise ValueError("Choose your Demul executable on the Play tab (Demul cannot be downloaded for you: python launcher/launcher.py install demul says where to get it).")
    if not image.is_file():
        raise ValueError(f"Image missing: {image}\nChoose a CDI/GDI image, or build the game first: {L} build")
    if image.suffix.lower() not in {".cdi", ".gdi"}:
        raise ValueError("Choose a bootable Dreamcast CDI or GDI image.")
    emu = emu.resolve()
    if which == "flycast":   # portable Flycast reads emu.cfg and data/ beside its exe; the image is its only argument (plus -config with the console)
        km = flycast_km_values(cfg, emu)
        if not flycast_console_on(cfg):
            return subprocess.Popen(flycast_argv(emu, image, extra=km), cwd=str(emu.parent))
        log = serial_log_path(cfg, image)
        run_exe = console_copy(emu)
        flags = {"creationflags": CREATE_NO_WINDOW} if os.name == "nt" else {}
        with open(log, "xb") as out:   # the child inherits its own duplicate: closing ours here does not stop the log
            proc = subprocess.Popen(flycast_argv(run_exe, image, True, km), cwd=str(emu.parent), stdout=out, stderr=subprocess.STDOUT, **flags)
        print(f"Flycast serial console is written to {log}")
        return proc
    # Demul retains its last GD-ROM plugin; gdrCHD cannot load our CDI.
    # Preserve the original INI verbatim except for this one plugin setting.
    plugin = emu.parent / "plugins" / "gdrImage.dll"
    ini = emu.parent / "Demul.ini"
    if not plugin.is_file() or not ini.is_file():
        raise ValueError("Demul needs Demul.ini and plugins/gdrImage.dll. Configure Demul once first.")
    raw = ini.read_bytes()
    content = raw.decode("latin1")
    section = re.search(r"(?ims)^\[plugins\][^\r\n]*\r?\n.*?(?=^\[|\Z)", content)
    if not section:
        raise ValueError("Demul.ini has no plugins section. Configure Demul once first.")
    block = section.group()
    replacement, count = re.subn(r"(?im)^(gdr\s*=\s*)[^\r\n]*", r"\g<1>gdrImage.dll", block)
    if count != 1:
        raise ValueError("Demul.ini has no unique GD-ROM plugin setting.")
    updated = content[:section.start()] + replacement + content[section.end():]
    if updated != content:
        backup = ini.with_suffix(".ini.launcher-backup")
        if not backup.exists():
            backup.write_bytes(raw)
        ini.write_bytes(updated.encode("latin1"))
        print(f"Demul: set its GD-ROM plugin to gdrImage.dll in {ini} (the original is kept as {backup.name}).")
    return subprocess.Popen([str(emu), "-run=dc", f"-image={image}"], cwd=str(emu.parent))


def cmd_run(args):
    """run [--emu flycast|demul] [--console] [--km] [image]: with both emulators found and no EMU saved, a terminal asks which.
    --console starts Flycast with its serial console written to a log file (same as the Play tab checkbox, for this run only).
    --km starts Flycast with a Dreamcast mouse on port B and keyboard on port C (#507; same as the Play tab checkbox, this run only)."""
    args = list(args or [])
    emulator = None
    if "--emu" in args:
        i = args.index("--emu")
        if i + 1 >= len(args):
            print("--emu needs flycast or demul", file=sys.stderr)
            return 2
        emulator = args[i + 1].lower()
        del args[i:i + 2]
    console, km = "--console" in args, "--km" in args
    args = [a for a in args if a not in ("--console", "--km")]
    try:
        cfg = load()
        if play_mode(cfg) != "emulator" and emulator is None and not args:
            print(f"You chose {MODE_NAMES[play_mode(cfg)]}, which needs no emulator. Your image(s): "
                  + ", ".join(str(i) for i in built_images(cfg)) + f"\nTo try one in an emulator anyway: {L} run --emu flycast <image>")
            return 0
        if emulator is None and cfg.get("EMU", "") in ("", "ask") and sys.stdin.isatty():
            emulator = choose_emulator(cfg)
        if console:
            cfg = {**cfg, "FLYCAST_CONSOLE": "1"}   # this run only: config.local is not written
            if (emulator or pick_emulator(cfg)) != "flycast":
                print("--console saves Flycast's serial console; Demul has no such console, so it starts as usual.")
        if km:
            cfg = {**cfg, "FLYCAST_KM": "1"}        # this run only: config.local is not written
            if (emulator or pick_emulator(cfg)) != "flycast":
                print("--km sets Flycast's ports; Demul has its own input settings, so it starts as usual.")
        launch_image(cfg, args[0] if args else None, emulator)
        return 0
    except (OSError, ValueError) as exc:
        print(f"Launch failed: {exc}", file=sys.stderr)
        return 1


STOPPED = 130


def stop_tree(proc):
    """End a running build step and everything it started (make, python, mkdcdisc): taskkill /T on Windows."""
    if proc is None or proc.poll() is not None:
        return
    if os.name == "nt":
        subprocess.run(["taskkill", "/F", "/T", "/PID", str(proc.pid)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    else:
        proc.terminate()


def stop_build_now(state, wait=3.0):
    """Stop flag, end the running step's tree, give the worker a moment, and end a step it started in the meantime."""
    state["on"] = True
    stop_tree(state.get("proc"))
    worker = state.get("thread")
    if worker is not None:
        worker.join(wait)
    stop_tree(state.get("proc"))


def _run_step(argv, env, emit, popen, on_proc, stopped):
    """One build step: its lines go to emit; returns the exit code."""
    proc = popen(argv, env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, encoding="utf-8", errors="replace")
    if on_proc:
        on_proc(proc)
    if stopped():   # Stop landed between two steps: the new process was not registered yet
        stop_tree(proc)
    for line in proc.stdout:
        emit(line)
    return proc.wait()


_CHILDREN = set()   # the children run_command started and has not finished: closing the window ends them
_CHILDREN_LOCK = threading.Lock()


def _popen(argv, **kw):
    """subprocess.Popen for the fetches and installs. On Windows no black console window opens: the lines come back through the pipe."""
    if os.name == "nt":
        kw.setdefault("creationflags", subprocess.CREATE_NO_WINDOW)
    return subprocess.Popen(argv, **kw)


CHILD_LINE = "\x1f"   # starts every line a child printed, for an emit that sets marks_children: the window keeps errors and drops the rest


def run_command(label, argv, emit=console_emit, env=None, popen=None):
    """Run one command and send each output line to emit(text); returns its exit code. The window has no console, so a child started
    without a pipe showed nothing: every fetch and install goes through here. GIT_TERMINAL_PROMPT=0: git never waits for a password.
    An emit with marks_children set gets the child's lines behind CHILD_LINE; the header and the result line carry no mark."""
    full = dict(os.environ)
    full.update(env or {})
    full["GIT_TERMINAL_PROMPT"] = "0"
    started = {}

    def register(proc):
        started["proc"] = proc
        with _CHILDREN_LOCK:
            _CHILDREN.add(proc)
    emit(f"\n== {label} ==\n")
    child_emit = (lambda line: emit(CHILD_LINE + line)) if getattr(emit, "marks_children", False) else emit
    try:
        code = _run_step(argv, full, child_emit, popen or _popen, register, lambda: False)
    finally:
        with _CHILDREN_LOCK:
            _CHILDREN.discard(started.get("proc"))
    outcome = "done" if code == 0 else f"failed, exit code {code}"
    emit(f"== {label}: {outcome} ==\n")
    return code


def stop_children():
    """Closing the window: end every child a fetch or an install still runs, with its whole tree (taskkill /T on Windows)."""
    with _CHILDREN_LOCK:
        procs = list(_CHILDREN)
    for proc in procs:
        stop_tree(proc)


def run_streaming(steps, env, emit, popen=subprocess.Popen, on_proc=None, stopped=lambda: False, recover=None, guard=None):
    """Run [(label, argv)] one after another, sending every output line to emit(text). Returns 0, the first failing exit
    code, or STOPPED when `stopped()` turned true (on_proc(proc) hands the running process to whoever may stop it).
    A failing step asks recover(label) once; when that fixed something (an installed package) the step runs again, once.
    guard() is asked before every step and after the last: a text back (the build lock was lost to another build) stops the build with exit code 1."""
    def lost():
        problem = guard() if guard else None
        if problem:
            emit(f"\nBuild stopped: {problem}\n")
        return bool(problem)
    for n, (label, argv) in enumerate(steps, 1):
        if stopped():
            break
        if lost():
            return 1
        emit(f"\n== Build step {n} of {len(steps)}: {label} ==\n")
        code = _run_step(argv, env, emit, popen, on_proc, stopped)
        if code and not stopped() and recover is not None and recover(label):
            emit(f"\n== Build step {n} of {len(steps)}: {label} (second try) ==\n")
            code = _run_step(argv, env, emit, popen, on_proc, stopped)
        if stopped():
            break
        if code:
            emit(f"\nBuild stopped in step {n} ({label}), exit code {code}. Read the lines above for the reason.\n")
            return code
    else:
        if lost():
            return 1
        emit("\nBuild finished.\n")
        return 0
    emit("\nBuild stopped by you. Files it was writing may be incomplete: build again before you play.\n")
    return STOPPED


FILE_KEYS = {"DC_EMU", "FLYCAST_EXE"}


def installed_values(old_file, new_file, fields):
    """The saved values the window's fields should now show: an installer wrote config.local behind the window, so a field
    that is empty, or that still shows what the file held before and the file has changed since, takes the new value."""
    return {k: v for k, v in new_file.items() if k in KEYS and v and fields.get(k, "").strip() != v
            and (not fields.get(k, "").strip() or old_file.get(k) != v)}


def gui_config_to_save(file_cfg, fields, image_text, newest, edited=None):
    """What the window writes to config.local: the file's values plus the edited fields.

    `edited` names the fields the user changed since they were shown: only those may be emptied to clear a saved value.
    An environment variable the user did not change is not copied into the file, and DC_IMAGE is kept only when it is a
    different image from the newest build (otherwise every later build would be ignored in favour of a stale path)."""
    cfg = dict(file_cfg)
    env = env_overrides()
    for k, v in fields.items():
        v = v.strip().strip('"')
        if k in env and v == env[k]:
            continue
        if not v and cfg.get(k) and (edited is None or k not in edited):
            continue   # a field the user did not empty (an installer wrote the file after the window filled it) never erases a saved value
        cfg[k] = v
    image = image_text.strip().strip('"')
    if image and Path(image) != Path(newest):
        cfg["DC_IMAGE"] = image
    else:
        cfg.pop("DC_IMAGE", None)
    return cfg


GUI_HIDDEN = False   # tests: the window is built and drawn, never shown


GUI_PAGES = ("play", "build", "setup", "settings")   # gui_tk.PAGES: the pages `--page NAME` can open on


def gui_page(args):
    """The page named by `--page NAME` in the window's arguments: (page or None, error text or None). None = the launcher's own choice (unchanged default)."""
    args = list(args or [])
    if "--page" not in args:
        return None, None
    at = args.index("--page")
    name = args[at + 1].lower() if at + 1 < len(args) else ""
    if name not in GUI_PAGES:
        return None, "--page needs one of: " + ", ".join(GUI_PAGES)
    return name, None


def cmd_gui(args):
    """The window: gui_tk.TkView draws, controller.Controller decides (both toolkit-free except gui_tk). Nothing is written to config.local until a control is used."""
    page, error = gui_page(args)
    if error:
        print(error, file=sys.stderr)
        return 2
    here = Path(__file__).resolve().parent
    quiet = ROOT / "tools" / "quiet_proc.py"   # #322: pythonw has no console: every console child (a Build's powershell, python, git, ...) would flash its own window and take the focus
    if quiet.is_file() and not GUI_HIDDEN:   # (tests build the window hidden and must not patch their own process)
        spec = importlib.util.spec_from_file_location("dce_quiet_proc", quiet)
        module = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(module)
        module.install()

    def sibling(name):
        spec = importlib.util.spec_from_file_location("launcher_" + name, here / (name + ".py"))
        module = importlib.util.module_from_spec(spec)
        sys.modules[spec.name] = module
        spec.loader.exec_module(module)
        return module
    controller, view = sibling("controller"), sibling("gui_tk")

    class Logic:   # this module as the controller's `logic`: looked up in the module's own globals, so a test that patches one sees it
        def __getattr__(self, name):
            try:
                return globals()[name]
            except KeyError:
                raise AttributeError(name) from None
    code = view.run(lambda ui: controller.Controller(Logic(), ui), version_text=controller.version_label(ROOT / "src" / "version.h"), hidden=GUI_HIDDEN, page=page)
    if not GUI_HIDDEN:
        _end_process(code)
    return code


def _end_process(code):
    """The window is closed: the process ends with it. pythonw has no console to show a hang, and a thread or handle left behind
    kept the process alive after its window was gone."""
    for stream in (sys.stdout, sys.stderr):
        try:
            stream.flush()
        except (AttributeError, OSError, ValueError):
            pass
    os._exit(code)


HELP = f"""Halo: DCE launcher. First time? Run 'setup', then follow the line that says Next.

  {L}             open the window (Start here / Play / Settings); '--page build' opens it on the BUILD page (also: play, setup, settings)
  {L} status      the checklist: what is done, what is next
  {L} setup       choose your Halo CE and Halo 2 discs (asks; saves to config/config.local)
  {L} install     fetch Flycast and the build tools, one question at a time
  {L} repos       clone the public source repos (no BIOS, no game files)
  {L} doctor      every check, with a fix for each failure
  {L} build       build the game image
  {L} run         start the game in the emulator ([--emu flycast|demul] [--console] [--km] [image]; --console: Flycast's serial console to a log file; --km: Dreamcast mouse + keyboard)
"""


def main():
    cmds = {"gui": cmd_gui, "setup": cmd_setup, "doctor": cmd_doctor, "status": cmd_status, "repos": cmd_repos,
            "install": cmd_install, "build": cmd_build, "run": cmd_run, "requirements": cmd_requirements}
    if len(sys.argv) < 2 or sys.argv[1] == "--page":   # no command (or only --page NAME): the window
        try:
            import tkinter  # noqa: F401
        except ImportError:
            print("This Python has no tkinter, so there is no window. The terminal steps work the same:\n")
            print(HELP)
            return cmd_status(None)
        return cmd_gui(sys.argv[1:])
    if sys.argv[1] not in cmds:
        print(HELP, file=sys.stderr if sys.argv[1] not in ("help", "-h", "--help") else sys.stdout)
        return 0 if sys.argv[1] in ("help", "-h", "--help") else 2
    return cmds[sys.argv[1]](sys.argv[2:])


if __name__ == "__main__":
    sys.exit(main())
