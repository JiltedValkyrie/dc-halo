"""Helpers several test modules share: the make dry run, a C function extractor, a staged-map fixture, the dialogue fixture and a cinematic event fixture."""
import atexit
import importlib.util
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
from functools import lru_cache
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LEVEL = (ROOT / "src/level.c").read_text(encoding="utf-8")


INCLUDE = "-include mk/mp.mk"
MP_ONLY = ("build/mp/mp_net_vehicles.o", "build/mp/net_kos.o", "build/mp/menu_net.o", "build/mp/mp_data_kos.o", "build/mp/net_manifest_io.o", "build/mp/pubaddr.o")   # mk/mp.mk MP_ONLY_OBJS


def find_make():
    for cand in (os.environ.get("MAKE_EXE"), shutil.which("make"), "C:/msys64/usr/bin/make.exe"):
        if cand and Path(cand).is_file():
            return cand
    return None


MAKE = find_make()


_EMPTY_DISC = None


def empty_disc_assets():
    """A campaign-only DISC_ASSETS: an empty folder inside the repo (make gets a relative path), made once, removed when the tests end.
    mk/mp.mk adds the MP ELF to `disc` when DISC_ASSETS/*/mpgame.bin exist (F15.exec), so with the real assets_build/disc the pins would follow
    what the last stage_discs --add-mp left there (2026-11-06: 542 lines vs 288), not the Makefiles."""
    global _EMPTY_DISC
    if _EMPTY_DISC is None:
        (ROOT / "build").mkdir(exist_ok=True)
        _EMPTY_DISC = tempfile.TemporaryDirectory(prefix="mp_makefile_disc_", dir=ROOT / "build")
        atexit.register(_EMPTY_DISC.cleanup)
    return Path(_EMPTY_DISC.name).relative_to(ROOT).as_posix()


# KOS sources that mk/mp.mk names as prerequisites (its build/mp/kos_*.c rules copy and patch them). A dry run needs them to EXIST, not their text.
KOS_SOURCES = ("kernel/net/net_tcp.c", "kernel/arch/dreamcast/hardware/cdrom.c")
_KOS_STUB = None


def kos_stub():
    """KOS_BASE for the dry runs when the environment names none: empty files at KOS_SOURCES in a folder inside the repo, made once, removed when the
    tests end. KallistiOS is git-ignored and built by the launcher, so a fresh clone has no KOS to name (2026-11-05 the MP rules began to name
    net_tcp.c: a dry run then stopped at 'No rule to make target /nokos/...'). Relative path to ROOT, as empty_disc_assets gives it."""
    global _KOS_STUB
    if _KOS_STUB is None:
        (ROOT / "build").mkdir(exist_ok=True)
        _KOS_STUB = tempfile.TemporaryDirectory(prefix="mp_makefile_kos_", dir=ROOT / "build")
        atexit.register(_KOS_STUB.cleanup)
        for rel in KOS_SOURCES:
            (Path(_KOS_STUB.name) / rel).parent.mkdir(parents=True, exist_ok=True)
            (Path(_KOS_STUB.name) / rel).write_bytes(b"")
    return Path(_KOS_STUB.name).relative_to(ROOT).as_posix()


def dry(target, makefile=None, *args):
    # make's own folder (MSYS2 usr/bin) after PATH: its $(shell sed ...) lines (config.local values, BUILD_NUMBER) need sed; a caller's PATH without it warned and went on blank
    path = os.pathsep.join(p for p in (os.environ.get("PATH", ""), str(Path(MAKE).parent)) if p)
    env = dict(os.environ, PATH=path, KOS_BASE=os.environ.get("KOS_BASE") or kos_stub(), HALO2_XISO=os.environ.get("HALO2_XISO", "/noxiso"))
    if not any(str(a).startswith("DISC_ASSETS=") for a in args):   # a caller's own DISC_ASSETS wins
        args = ("DISC_ASSETS=" + empty_disc_assets(),) + tuple(args)
    # SH4ZAM_LIB: any existing file, so a checkout without third_party/SH4DER-PVR/third_party/sh4zam still dry-runs (the same in every run compared)
    # Name/stamp helpers must use this test interpreter, even when `python` is
    # absent or a build shell exports an interpreter for another platform.
    cmd = [MAKE, "-n", "-B", f"PYTHON={Path(sys.executable).as_posix()}", "SH4ZAM_LIB=tools/sh4zam_lib.mk", "PROFILE_BAKED=1"] + (["-f", str(makefile)] if makefile else []) + list(args) + [target]
    r = subprocess.run(cmd, cwd=ROOT, env=env, capture_output=True, text=True, timeout=300,
                       creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0))
    if r.returncode:
        raise AssertionError(f"{' '.join(cmd)} failed: {r.stderr[-2000:]}")
    return r.stdout


def compiles(text):
    out = {}
    for line in text.splitlines():
        m = re.search(r" -o (\S+\.o)$", line.rstrip())
        if line.startswith("kos-cc") and " -c " in line and m:
            out[m.group(1)] = line.rstrip()
    return out


@lru_cache(maxsize=2)
def _c_code(text):
    """Blank comments and literals without moving source offsets or newlines."""
    tokens = r'//(?:\\\n|[^\n])*|/\*[\s\S]*?\*/|"(?:\\[\s\S]|[^"\\])*"|\'(?:\\[\s\S]|[^\'\\])*\''
    return re.sub(tokens, lambda m: re.sub(r"[^\n]", " ", m.group()), text)


def function(name, text=LEVEL):
    """Extract a definition, balancing alternative preprocessor arms separately."""
    clean = _c_code(text)
    m = re.search(r"^(?:static )?[^\n;{}#]*\b" + re.escape(name) + r"\([^;{]*\)\s*\{", clean, re.M)
    assert m, name
    depth, branches = 0, []
    # A directive (including continued macro lines) contributes no C braces.
    tokens = re.compile(r"^[ \t]*#(?:[^\\\n]|\\[\s\S])*|[{}]", re.M)
    for token in tokens.finditer(clean, m.end() - 1):
        value = token.group()
        if value.lstrip().startswith("#"):
            directive = re.match(r"\s*#\s*(\w+)", value)
            kind = directive[1] if directive else ""
            if kind in ("if", "ifdef", "ifndef"):
                branches.append((depth, []))
            elif kind in ("else", "elif") and branches:
                start, ends = branches[-1]
                ends.append(depth)
                depth = start
            elif kind == "endif" and branches:
                _, ends = branches.pop()
                assert all(end == depth for end in ends), f"{name}: unequal conditional brace depths"
            continue
        depth += 1 if value == "{" else -1
        if depth == 0:
            return text[m.start():token.end()]
    raise AssertionError(name)


MAP = "beavercreek"


def make_stage(root: Path, extra_map: dict[str, bytes] | None = None) -> Path:
    folder = root / MAP
    files = {
        "map.bin": b"map data",
        "mpgame.bin": b"netgame",
        "weapons.bin": b"weapons",
        "tagindex.bin": b"tags",
        f"bsp/{MAP}.dcc": b"collision",
        "bsp/render.dcb": b"render",
    }
    files.update(extra_map or {})
    for name, value in files.items():
        path = folder / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(value)
    for name, value in {
        "shared.bin": b"shared bin",
        "shared.pak": b"shared pak",
        "HALO.BIN": b"boot",
        "MP.BIN": b"boot",
        "1ST_READ.BIN": b"boot",
        "devmode.bin": b"metadata",
        "image.bin": b"metadata",
        "unrelated.txt": b"ignore",
    }.items():
        (root / name).write_bytes(value)
    return folder


_spec = importlib.util.spec_from_file_location("build_dialogue", ROOT / "tools/assets/build_dialogue.py")
build_dialogue = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(build_dialogue)


# OpenCE snd! mouth data of the fixture's permutations (30 Hz bytes); tag 13 and the rest have none (tests/dialogue_test.c reads tag 12's)
MOUTHS = {(12, "0"): bytes([0, 204])}


def dialogue_fixture():
    entries = [dict(tag=tag, perm="0", offset=i * 416, size=400, samples=800, rate=8000,
                    channels=1, gain=1, pak="dialog", **({"priority": 4} if tag == 13 else {})) for i, tag in enumerate((12, 13, 14))]   # tag 13: a sound class of priority 4
    entries.append(dict(tag=15, perm="0", offset=1248, size=400, samples=400, rate=8000,
                        channels=2, gain=1, pak="dialog", dialogue_class=True, priority=6))   # a scripted dialogue class sound: pak bit 7, it ducks the others; class priority 6
    return dict(entries=entries, loops=[dict(tag=20, name="levels\\a10\\music\\a10_01",
                tracks=[dict(start=12, loop=13, stop=14, gain=1)]),
                dict(tag=21, name="levels/a10/music/alt", tracks=[dict(start=None, loop=12, stop=None, gain=1, alt_loop=13, alt_stop=14)]),
                # lsnd flag bit 1 "not a loop": the loop sound plays once (a10_cryoexit_foley has no start, the combat stingers may)
                dict(tag=22, name="once/with_start", flags=2, tracks=[dict(start=12, loop=13, stop=None, gain=1)]),
                dict(tag=23, name="once/no_start", flags=2, tracks=[dict(start=None, loop=14, stop=None, gain=1)])])


def mixed_fixture():
    """A crewman-like model (208) that is a card for some actors and a mesh for others in one BSP: the x10-alt a10b case.
    Object ids: 10 card, 11 default, 12 explicit mesh, 13 vehicle card, 14 plain mesh; 15 is a card for one tick; 16 is a
    card that CREATE resets to a mesh at tick 8."""
    def event(tick, op, arg=0, aux=0, values=()):
        return struct.pack("<4I8f", tick, op, arg, aux, *values, *([0] * (8 - len(values))))
    def create(tick, obj, model):
        return event(tick, 3, obj, model, (1, 2, 3, 0, 0, 0, 1, 1))
    events = [
        event(0, 2, 0, 1, (0, 0, 0, 0, 0, 0, 1.2, 0)),
        create(0, 10, 208), event(0, 18, 10, 2), create(0, 11, 208), create(0, 12, 208), event(0, 18, 12, 1),
        create(0, 13, 169), event(0, 18, 13, 2), create(0, 14, 77),
        event(5, 1, 2),
        create(5, 15, 99), event(5, 18, 15, 2), event(5, 4, 15),
        create(5, 16, 55), event(5, 18, 16, 2),
        *[event(6, 4, obj) for obj in (10, 11, 12, 13, 14)],
        create(8, 16, 55),
    ]
    header = struct.pack("<4s5I", b"DCCI", 1, 3, len(events) * 3, 48, 0)
    return header + b"".join(struct.pack("<4I", i * len(events), len(events), 30, 0) for i in range(3)) + b"".join(events) * 3
