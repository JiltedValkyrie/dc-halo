"""Bake support for the map editor: which commands make a model a usable card, and a runner that executes them live.

plan_bakes()      requirements (state.CardRequirement) -> BakePlanSet: the exact commands from
                  tools/assets/cutscene_baking.py build_bake_plan (static atlas, cinematic rebuild only when the profile swaps
                  models, scripted clip atlases, one final stage-only), de-duplicated across models, plus the prerequisite
                  problems found BEFORE anything is launched (missing retail map, models.pak/anims.pak, numpy/Pillow).
parse_progress()  one --json-progress stdout line -> ProgressEvent (stage, model, clip, done, total, status ...).
BakeRunner        QProcess runner: steps run one after another, stdout JSON progress and stderr text stream out live, cancel
                  kills the whole process tree, and the result tells the editor to reload the catalog.

The pure functions work without Qt; BakeRunner needs PySide6.QtCore.
"""
from __future__ import annotations

import importlib.util
import json
import os
import re
import subprocess
import sys
import tempfile
from dataclasses import dataclass, field
from pathlib import Path

from . import ROOT, ensure_asset_tools

ensure_asset_tools()
import cutscene_baking as cb  # noqa: E402
import cutscene_profiles as cp  # noqa: E402

try:   # QtCore only; the planning half of this module stays usable headless without PySide6
    from PySide6.QtCore import QObject, QProcess, QProcessEnvironment, QTimer, Signal
    HAVE_QT = True
except ImportError:   # pragma: no cover - exercised only on machines without PySide6
    HAVE_QT = False
    QObject = object


def unavailable_reason(paths) -> str:
    """'' when baking / building is allowed for the catalog's map (a10), else why not (the UI disables those actions)."""
    from .paths import rebuild_unavailable
    return rebuild_unavailable(paths)


@dataclass
class BakePlanSet:
    steps: list = field(default_factory=list)        # [cutscene_baking.BakeStep]
    notes: list = field(default_factory=list)
    problems: list = field(default_factory=list)     # what stops the bake before it starts (prerequisites, impossible models)
    models: list = field(default_factory=list)       # human names being baked
    frozen_profile: "Path | None" = None

    @property
    def ok(self) -> bool:
        return bool(self.steps) and not self.problems

    def describe(self) -> str:
        lines = [f"[{s.stage}] {s.label}" for s in self.steps]
        lines += [f"note: {n}" for n in self.notes]
        lines += [f"problem: {p}" for p in self.problems]
        return "\n".join(lines)


WORKING_CINEMATICS_NOTE = ("cinematics.bin is rebuilt from the WORKING profile (it contains your model swap), not from the pinned "
                           "version. A normal disc build bakes it again from the pin; a build with -SkipProfileBake or PROFILE_BAKED=1 "
                           "ships this file as is. Press Save (Ctrl+S) before shipping.")


def plan_bakes(ctx, requirements, profile, *, assets=None, python=None, check_prereq=True, working_is_pinned=None) -> BakePlanSet:
    """Commands that make every requirement's model a card in its scene. Never launches anything.
    `working_is_pinned` (True when the working copy equals the version the build uses) silences the working-profile warning."""
    assets = Path(assets) if assets else cb.A10
    plan = BakePlanSet()
    freeze = Path(tempfile.mkdtemp(prefix="halo-bake-")) / "profile.json"
    seen = set()
    stage_step = None
    for req in requirements:
        if not req.can_bake:
            if req.excluded:
                plan.problems.append(f"{req.title}: {req.reason}")
            continue
        try:
            sub = cb.build_bake_plan(req.model_tag, req.scene, req.include_heroes, assets=assets, working_profile=profile,
                                     freeze_path=freeze, stage=False, python=python, ctx=ctx,
                                     force_static=req.ready and req.stale)
        except cb.BakeError as error:
            plan.problems.append(f"{req.title}: {error}")
            continue
        plan.models.append(req.title if req.scene is None else f"{req.title} ({req.scene})")
        plan.notes += [f"{req.title}: {n}" for n in sub.notes if n not in plan.notes]
        if sub.frozen_profile:
            plan.frozen_profile = sub.frozen_profile
        for step in sub.steps:
            ident = tuple(step.argv)
            if step.stage == "cinematics":      # one rebuild covers every model
                ident = ("cinematics",)
            if ident in seen:
                continue
            seen.add(ident)
            plan.steps.append(step)
    if any(s.stage == "cinematics" for s in plan.steps) and not working_is_pinned:
        plan.notes.append(WORKING_CINEMATICS_NOTE)
    order = {"static": 0, "cinematics": 1, "scripted": 2}
    plan.steps.sort(key=lambda s: order.get(s.stage, 3))   # stable: keeps per-model order inside a stage
    if plan.steps:
        py = python or sys.executable
        stage_step = cb.BakeStep("Stage disc assets", "stage", [py, str(cb.HERE / "build_map.py"), "--map", "a10", "--stage-only"])
        plan.steps.append(stage_step)
        if check_prereq:
            static = any(s.stage == "static" for s in plan.steps)
            scripted = any(s.stage in ("scripted", "cinematics") for s in plan.steps)
            plan.problems += cb.check_prerequisites(assets, static=static, scripted=scripted)
    return plan


@dataclass
class ProgressEvent:
    stage: str
    status: str = ""
    model: "int | None" = None
    clip: "int | None" = None
    done: int = 0
    total: int = 0
    extra: dict = field(default_factory=dict)

    @property
    def fraction(self) -> float:
        return min(1.0, self.done / self.total) if self.total else 0.0

    @property
    def text(self) -> str:
        bits = [self.stage]
        if self.model is not None:
            bits.append(f"model {self.model}")
        if self.clip is not None:
            bits.append(f"clip {self.clip}")
        if self.status:
            bits.append(self.status)
        if self.total:
            bits.append(f"({self.done}/{self.total})")
        reason = self.extra.get("reason")
        if reason:
            bits.append(f"- {reason}")
        return " ".join(bits)


def parse_progress(line: str) -> "ProgressEvent | None":
    """A --json-progress line (`{"stage": ..., "model": ..., "done": ..., "total": ...}`), or None for ordinary text."""
    line = line.strip()
    if not line.startswith("{"):
        return None
    try:
        data = json.loads(line)
    except ValueError:
        return None
    if not isinstance(data, dict) or "stage" not in data:
        return None
    known = {"stage", "status", "model", "clip", "done", "total"}
    return ProgressEvent(str(data["stage"]), str(data.get("status", "")), data.get("model"), data.get("clip"),
                         int(data.get("done") or 0), int(data.get("total") or 0),
                         {k: v for k, v in data.items() if k not in known})


NUMBERED_IMAGE = re.compile(r"^halo-dce-v\d+\.\d+(?:\.\d+)?-b\d+\.cdi$")   # every game image: halo-dce-v<NN>-b<N>.cdi (AGENTS.md)


def _build_number_module():
    """tools/build_number.py loaded from its file (the one source of the numbered image name; no sys.path change)."""
    spec = importlib.util.spec_from_file_location("build_number", ROOT / "tools" / "build_number.py")
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


@dataclass
class BuildStep:
    """One command of the game build (the BakeRunner reads label, stage, argv and env)."""
    label: str
    stage: str
    argv: list
    env: dict = field(default_factory=dict)


def _config_value(root: Path, key: str) -> str:
    cfg = Path(root) / "config" / "config.local"
    try:
        for line in cfg.read_text(encoding="utf-8", errors="replace").splitlines():
            if line.startswith(key + "="):
                return line.split("=", 1)[1].strip()
    except OSError:
        pass
    return ""


def game_image_path(root: Path = ROOT) -> Path:
    """Where the editor's game build writes: <DC_OUT>/<the numbered image name the next build gets> (DC_OUT from the environment,
    config/config.local, else <root>/out), the same folder tools/build-game.ps1 uses. The name is tools/build_number.py name,
    the same number the build stamps and records, so the path shown is the file written."""
    dc_out = os.environ.get("DC_OUT") or _config_value(root, "DC_OUT") or str(Path(root) / "out")
    return Path(dc_out) / _build_number_module().image_name()


_LOCK_MODULE = []


def _build_lock_module():
    """tools/build_lock.py, loaded ONCE: the token this process took the lock with lives in the module, so every call here must see the same one."""
    if not _LOCK_MODULE:
        spec = importlib.util.spec_from_file_location("dce_build_lock", Path(__file__).resolve().parents[1] / "build_lock.py")   # beside the editor package, whatever ROOT is
        module = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(module)
        _LOCK_MODULE.append(module)
    return _LOCK_MODULE[0]


def build_lock_holder(root: Path = ROOT):
    """Text naming the live build that holds the one build lock (tools/build_lock.py: the launcher's full build or another bake), or None."""
    return _build_lock_module().holder(root)


def _windowless_python() -> str:
    """pythonw.exe beside this python.exe (no console window beside the launcher's own, as dc-halo.exe does); python itself where there is none."""
    exe = Path(sys.executable)
    pythonw = exe.with_name("pythonw.exe")
    return str(pythonw) if os.name == "nt" and pythonw.is_file() else str(exe)


def launcher_command(root: Path = ROOT):
    """argv that opens the game launcher on its BUILD page, the first of: dc-halo.exe, dc-halo.bat, python launcher/launcher.py --page build. None when the folder has no launcher.
    Build > Build game starts this and nothing else: the launcher is the one build path (her ruling 2026-11-12, #316 / #317)."""
    root = Path(root)
    if (root / "dc-halo.exe").is_file():
        return [str(root / "dc-halo.exe"), "--page", "build"]
    if (root / "dc-halo.bat").is_file():
        return ["cmd", "/c", str(root / "dc-halo.bat"), "--page", "build"]
    if (root / "launcher" / "launcher.py").is_file():
        return [_windowless_python(), str(root / "launcher" / "launcher.py"), "--page", "build"]
    return None


def open_launcher(argv, root: Path = ROOT):
    """Start the launcher visible (not hidden, not waited for): its own window, its own process; closing the editor does not touch it."""
    flags = getattr(subprocess, "CREATE_NEW_PROCESS_GROUP", 0) if os.name == "nt" else 0
    return subprocess.Popen([str(a) for a in argv], cwd=str(root), creationflags=flags)


def prerequisite_text(problems) -> str:
    """The dialog text for a bake that cannot start: every problem with its fix."""
    return "The bake cannot start yet:\n\n" + "\n".join(f"  - {p}" for p in problems)


if HAVE_QT:
    class BakeRunner(QObject):
        """Run BakeSteps one after another. Signals:

          stepStarted(index, count, label)    log(text)      progress(fraction 0..1, text)
          finished(ok, message)               ok False with the failing step's message, or 'Cancelled'.
        """
        stepStarted = Signal(int, int, str)
        log = Signal(str)
        progress = Signal(float, str)
        finished = Signal(bool, str)

        def __init__(self, parent=None, done_message="Bake finished"):
            super().__init__(parent)
            self.done_message = done_message      # the finished(True, ...) text (the game build reuses this runner)
            self._steps, self._index = [], -1
            self._proc = None
            self._cancelled = False
            self._buffers = {"out": "", "err": ""}
            self._running = False
            self._tail = []

        @property
        def running(self) -> bool:
            return self._running

        def start(self, steps) -> bool:
            if self._running:
                return False
            lock = _build_lock_module()
            ok, who = lock.acquire("the map editor's bake", ROOT)   # one build at a time across the editor and the launcher
            if not ok:
                self.log.emit(f"A build is already running: {who}. Wait for it to finish.")
                self.finished.emit(False, f"A build is already running: {who}")
                return False
            try:   # the lock is taken: a failure before the first step runs must give it back (a normal end gives it back in _finish)
                self._steps = list(steps)
                self._index = -1
                self._cancelled = False
                self._running = True
                self._tail = []
                self._next()
            except BaseException:
                self._running = False
                lock.release(ROOT)
                raise
            return True

        def cancel(self):
            if not self._running:
                return
            self._cancelled = True
            self.log.emit("Cancelling...")
            proc = self._proc
            if proc is not None and proc.state() != QProcess.NotRunning:
                pid = int(proc.processId())
                if os.name == "nt" and pid:   # a console python does not honour terminate(); take its children too
                    try:
                        subprocess.run(["taskkill", "/PID", str(pid), "/T", "/F"], capture_output=True, timeout=10,
                                       creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0))
                    except (OSError, subprocess.SubprocessError):
                        pass
                proc.kill()
            else:
                self._finish(False, "Cancelled")

        # -- internals
        def _next(self):
            problem = _build_lock_module().lost(ROOT)   # one holder is DETECTED at every step boundary (bounded to one step): the lock must still carry this bake's token
            if problem:
                self._finish(False, "Bake stopped: " + problem)
                return
            self._index += 1
            if self._index >= len(self._steps):
                self._finish(True, self.done_message)
                return
            step = self._steps[self._index]
            self.stepStarted.emit(self._index, len(self._steps), step.label)
            self.log.emit(f"\n== {step.label} ==\n$ " + " ".join(f'"{a}"' if " " in a else a for a in step.argv))
            proc = QProcess(self)
            env = QProcessEnvironment.systemEnvironment()
            env.insert("PYTHONUNBUFFERED", "1")
            env.insert("PYTHONIOENCODING", "utf-8")
            for name, value in (getattr(step, "env", None) or {}).items():   # e.g. the game build's CDI_OUT
                env.insert(str(name), str(value))
            proc.setProcessEnvironment(env)
            proc.setWorkingDirectory(str(ROOT))
            proc.readyReadStandardOutput.connect(lambda: self._read(proc, "out"))
            proc.readyReadStandardError.connect(lambda: self._read(proc, "err"))
            proc.finished.connect(lambda code, status, p=proc: self._done(p, code, status))
            proc.errorOccurred.connect(lambda err, p=proc: self._error(p, err))
            self._proc = proc
            self._buffers = {"out": "", "err": ""}
            proc.start(step.argv[0], step.argv[1:])

        def _read(self, proc, channel):
            data = bytes(proc.readAllStandardOutput() if channel == "out" else proc.readAllStandardError()).decode("utf-8", "replace")
            self._buffers[channel] += data
            while "\n" in self._buffers[channel]:
                line, self._buffers[channel] = self._buffers[channel].split("\n", 1)
                self._line(line.rstrip("\r"), channel)

        def _line(self, line, channel):
            if not line.strip():
                return
            event = parse_progress(line) if channel == "out" else None
            if event is not None:
                count = max(1, len(self._steps))
                self.progress.emit((self._index + event.fraction) / count, event.text)
                self.log.emit(event.text)
                return
            self._tail = (self._tail + [line])[-8:]
            self.log.emit(line)

        def _flush(self):
            for channel, rest in self._buffers.items():
                if rest.strip():
                    self._line(rest.rstrip("\r\n"), channel)
            self._buffers = {"out": "", "err": ""}

        def _done(self, proc, code, status):
            if proc is not self._proc:
                return
            self._read(proc, "out")
            self._read(proc, "err")
            self._flush()
            self._proc = None         # the QProcess stays a child of the runner and dies with it
            if self._cancelled:
                self._finish(False, "Cancelled")
            elif status != QProcess.NormalExit or code != 0:
                step = self._steps[self._index]
                hint = f" Last output: {self._tail[-1]}" if self._tail else ""
                self._finish(False, f"{step.label} failed (exit code {code}).{hint}")
            else:
                self.progress.emit((self._index + 1) / max(1, len(self._steps)), f"{self._steps[self._index].label} done")
                self._next()

        def _error(self, proc, error):
            if proc is not self._proc or error != QProcess.FailedToStart:
                return
            step = self._steps[self._index]
            self._proc = None
            self._finish(False, f"Could not start {step.argv[0]}: check that it is installed and on PATH.")

        def _finish(self, ok, message):
            if not self._running:
                return
            self._running = False
            if _build_lock_module().release(ROOT) is False and ok:   # a bake that ended fine but lost its lock on the way says so
                ok, message = False, "Bake stopped: build/build.lock was taken by another build while this one ran."
            self.log.emit(message)
            self.finished.emit(ok, message)
