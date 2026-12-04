"""The release path (#316, her order 2026-11-12: "the launcher builds EXACTLY the way we do for a full non-tester / non-parity release"): the image arguments,
the gates and the batch bake of a release, in the repo, so a fresh clone runs them (launcher Build) and Lead's release batch runs the same code. Parity's list
of 2026-11-12 (steps 0-12) and the b13 batch (the Lead gate script and B13_BAKE_PLAN) moved in here; docs/BUILD.md "Release path" has the order.

    python tools/release_build.py preflight            before the bake: clean tracked tree, the crossplay pins file, then the keep hashes (keep save)
    python tools/release_build.py keep save            hashes of what a bake must never change (build/release/keep_before.txt)
    python tools/release_build.py gates                after the bake: keep-identical, stale, audio consistency, a10 locks + census; stops at the first failure
    python tools/release_build.py image-args [--parity-test]   the tools/build-game.ps1 arguments of the release image (TESTER; --parity-test: Parity's), one per line (launcher, tests)
    python tools/release_build.py plan check PLAN.json   every step of a batch plan ({map: "step,step"}) is in that map's step table
    python tools/release_build.py bake PLAN.json [--a10-threads 6]   batch rebake: one hidden job per map, all at once, then gallery, then stage ONCE
    python tools/release_build.py images --expect halo-dce-v0.81-b5 [--only-pt]   PARITYTEST image, then the TESTER one (Lead; never overwrites)

Each gate prints one actionable line when it stops. Logs go to build/release/ (git-ignored). Standard library at the top level; the map tools are imported
only by the gates that read them. RAM / VRAM / AICA: host tool, nothing on the disc changes.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import os
import re
import subprocess
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
BUILT = ROOT / "assets_build"
LOGS = ROOT / "build" / "release"
KEEP_BEFORE = LOGS / "keep_before.txt"
LAST_BAKE = LOGS / "last_bake.json"   # the source and settings of the last bake whose gates passed: what the keep files of the next build came from
BUILD_GAME = ROOT / "tools" / "build-game.ps1"
CREATE_NO_WINDOW = 0x08000000
# The release image (Lead's TESTER image, docs/VERSIONING.md): both halves on ONE image, the bake already done (the gates sit between bake and image),
# -Tester = the name without -PARITYTEST, so SERIAL_VERBOSE 0 (QUIET serial) follows from the name; MP_APPROVED stays False (tools/build_number.py).
RELEASE_IMAGE_ARGS = ("-Content", "both", "-SkipProfileBake", "-Tester")
PARITYTEST_IMAGE_ARGS = ("-Content", "both", "-SkipProfileBake")
# The bake of a launcher release build: every map at once (build-game.ps1 -BakeEffort 0, its default), the saved editor version, then stop before make.
RELEASE_BAKE_ARGS = ("-Content", "both", "-BakeOnly")
# After the bake, in this order (Parity 2026-11-12, step 7): the display locks, then the golden, then the bridge isolation; census on the baked data.
LOCK_TESTS = ("test_a10_displays_locked.py", "test_a10_frozen_golden.py", "test_a10_bridge_isolation.py")
# Census on the baked data (Parity step 9): a50 (the prison door VRAM). c20's census runs when its test is in the repo (it is not today); the ratrace MP census
# of her step 9 has no test in the repo or the night folder (Senior 2026-11-12): DROPPED here until one exists.
CENSUS_TESTS = ("test_campaign_a50.py",)
OPTIONAL_CENSUS = ("test_campaign_c20.py",)
# Stale (Parity step 5): any stale step on any baked map stops, except exactly this known false positive: the 13 MP maps' `audio` record (the fanfare
# wrapper), never cleared by running `audio` (a re-encode damaged b10).
def stale_allowed(name, step):
    import mp_maps
    return step == "audio" and name in mp_maps.MP_MAPS


KEEP_NAME = re.compile(r"^(ambient|dialogue_index).*\.bin$|chunk|collision|audio.*\.pak|sound.*\.pak", re.I)
KEEP_SUFFIX = (".dcb", ".dcc", ".vis")   # .vis: the chunk visibility sidecars in <map>/bsp (#310 locked bakes)
KEEP_SKIP = ("disc", "static_bakes_candidate")   # the staged disc is a copy; static_bakes.py --refresh writes candidates there for review
# The keep kinds, by file name (first match wins). KEEP_NAME above selects the files; this says which kind each one is.
KEEP_KINDS = (
    (re.compile(r"\.dcb$", re.I), "dcb"),
    (re.compile(r"\.dcc$", re.I), "dcc"),
    (re.compile(r"\.vis$", re.I), "vis"),
    (re.compile(r"^ambient.*\.bin$", re.I), "ambient"),
    (re.compile(r"^dialogue_index.*\.bin$", re.I), "dialogue_index"),
    (re.compile(r"audio.*\.pak$|sound.*\.pak$", re.I), "audio_pak"),
    (re.compile(r"collision", re.I), "collision"),
    (re.compile(r"chunk", re.I), "chunk"),
)
# The tools that WRITE each kind into assets_build (Parity 316d, 2026-11-12: a writer must write the file, a reader is not listed; a copy into disc/ is
# not a keep file, KEEP_SKIP). tests/test_release_build.py scans tools/ for a write next to each kind's file name and fails on a writer not listed here.
# A keep file may change only when a writer that can write ITS path (writers_for) changed since the bake that made it, or the migration allowance.
KEEP_WRITERS = {
    "dcb": (
        "tools/assets/convert_bsp.py",        # <map>/bsp/<short>.dcb: the campaign and MP maps' BSPs
        "tools/assets/convert_h2bsp.py",      # h2/<name>/<name>.dcb and .objects.dcb (--out): a Halo 2 arena
        "tools/assets/refresh_materials.py",  # <map>/bsp/*.dcb rewritten in place (the material bindings)
        "tools/assets/cut_bsp_chunks.py",     # F-BSP-CHUNKS: <map>/bsp/<base>_out.dcb and _cave.dcb (cut_bsp_chunks.SPLITS: a30 only), cut from the baked base .dcb
    ),
    "dcc": (
        "tools/assets/convert_collision.py",  # <map>/bsp/<name>.dcc: the collision BSP (--map)
        "tools/assets/convert_h2bsp.py",      # h2/<name>/<name>.dcc and .objects.dcc: a Halo 2 arena
    ),
    "vis": (
        "tools/assets/export_chunk_vis.py",   # <map>/bsp/<name>.vis: the baked chunk visibility, or an empty table
        "tools/assets/static_bakes.py",       # <map>/bsp/<name>.vis: the approved bytes restored from its store before the P4 lock (#310 apply)
    ),
    "ambient": (
        "tools/assets/ambient_bank.py",       # <map>/sfx/ambient.bin
        "tools/assets/h2_ambience.py",        # <host>/sfx/ambient.bin: the hosted Halo 2 arenas' beds
    ),
    "dialogue_index": (
        "tools/assets/build_dialogue.py",     # <audio>/dialogue_index.bin (--audio: assets_build/audio, or a map's audio folder)
        "tools/assets/discography_pack.py",   # strip_map: <audio>/dialogue_index.bin rewritten in place
        "tools/assets/outpost_music.py",      # menu/dialogue_index.bin (--output: assets_build/menu)
    ),
    "audio_pak": (),   # no tool writes an audio or sound pak into assets_build today (the sfx groups are sfx_<name>.bin)
    "collision": (),   # no tool writes a file with collision in its name into assets_build today
    "chunk": (),       # no tool writes a file with chunk in its name into assets_build today
}
# Tracked data a writer copies into a keep kind: a change under these folders explains a change of that kind, as a writer change does (#310: the
# approved .vis store and its manifest; static_bakes.py writes from them).
KEEP_DATA = {"vis": ("tools/assets/static_bakes/",)}
PRODUCER_DIRS = ("tools/assets", "tools/audio", "tools")   # where a producer's `import x` is looked up (the bake scripts put these on sys.path)
MIGRATED = "migrated.json"   # written with the first record of a tree that had none (the migration allowance, used once; next to LAST_BAKE)
MAP_ORDER = ("a10", "c40", "c10", "b40", "d40", "d20", "a50", "b30", "c20", "a30")   # longest first (b13 batch)


def make_args(budget):
    """make's arguments for the image: the disc, -j at the thread budget (build-game.ps1 lowers a larger -j to the budget anyway; mkdcdisc: Makefile default)."""
    return ["disc", f"-j{max(1, int(budget))}", "LANG_ALL=0"]   # #431: a release candidate never takes the Greek / Japanese test flag (Makefile LANG_ALL; the command line beats :=)


def thread_budget():
    sys.path.insert(0, str(ROOT / "tools" / "assets"))
    import bake_limits
    return bake_limits.budget()


# ---- keep-identical ---------------------------------------------------------------------------------------------------------------------------------
def keep_files(built=BUILT):
    """What a bake must leave byte-identical when the source did not change (b13 gate 8): BSPs, collision, chunk visibility, ambient / dialogue
    indexes and the audio paks of every map; the staged disc is a copy and is left out."""
    if not built.is_dir():
        return []
    return sorted(p for p in built.rglob("*") if p.is_file() and not set(KEEP_SKIP) & set(p.relative_to(built).parts)
                  and (p.suffix.lower() in KEEP_SUFFIX or KEEP_NAME.search(p.name)))


def producer_files(scripts, root=ROOT):
    """The scripts and the local modules they import at module level (repo-relative posix paths). One level, module level only: a full
    transitive closure reaches about 92 of the bake's modules for every keep file (convert_bsp imports convert_bitmaps, ...), which would allow
    nearly any change again; imports inside functions are other paths of the tool."""
    import ast
    import warnings
    seen = set(scripts)
    for rel in scripts:
        try:
            with warnings.catch_warnings():   # another tool's old escape sequences are not this gate's business
                warnings.simplefilter("ignore")
                tree = ast.parse((root / rel).read_text(encoding="utf-8", errors="replace"))
        except (OSError, SyntaxError):
            continue
        names = set()
        for node in tree.body:
            for sub in ([node] if isinstance(node, (ast.Import, ast.ImportFrom)) else
                        [n for n in ast.walk(node) if isinstance(n, (ast.Import, ast.ImportFrom))] if isinstance(node, ast.Try) else []):
                if isinstance(sub, ast.Import):
                    names |= {a.name.split(".")[0] for a in sub.names}
                elif sub.module and not sub.level:
                    names.add(sub.module.split(".")[0])
        for name in names:
            for d in PRODUCER_DIRS:
                if (root / d / f"{name}.py").is_file():
                    seen.add(f"{d}/{name}.py")
                    break
    return seen


def keep_kind(rel):
    """The kind of a keep file (KEEP_KINDS, by file name), or None."""
    name = rel.rsplit("/", 1)[-1]
    return next((kind for pattern, kind in KEEP_KINDS if pattern.search(name)), None)


def writers_for(rel, kind):
    """The tools that can write THIS keep file, decided from its path (per file, Parity 316d): the first folder is the map, 'h2' for a Halo 2 arena,
    'audio' for the shared audio folder or 'menu' for the menu music; the folder under the map is what the writer writes into: bsp/ (BSP, collision,
    vis: never h2/), sfx/ (ambient beds: ambient_bank for any map, h2_ambience only for the MP hosts of MP_H2_HOSTED), audio/ (dialogue index).
    A path with no folder above its file narrows nothing: the whole list of its kind. A path that no writer can produce narrows to nothing, so a
    change there stops the build."""
    import mp_maps   # the map sets are read only here (no top-level import: release_build stays standard library)
    parts = rel.split("/")
    if len(parts) < 2:
        return KEEP_WRITERS[kind]
    folder, inner = parts[0], parts[1:-1]
    hosts = set(mp_maps.MP_H2_HOSTED.values())

    def can_write(script):
        name = script.rsplit("/", 1)[-1]
        if name == "convert_h2bsp.py":
            return folder == "h2"
        if name in ("convert_bsp.py", "convert_collision.py", "refresh_materials.py", "export_chunk_vis.py", "static_bakes.py"):
            return folder != "h2" and inner[:1] == ["bsp"]
        if name == "ambient_bank.py":
            return folder != "h2" and inner[:1] == ["sfx"]
        if name == "h2_ambience.py":
            return folder in hosts and inner[:1] == ["sfx"]
        if name in ("build_dialogue.py", "discography_pack.py"):
            return inner == ["audio"] or (folder == "audio" and not inner)
        if name == "outpost_music.py":
            return folder == "menu" and not inner
        if name == "cut_bsp_chunks.py":   # F-BSP-CHUNKS: only the chunk halves it cuts (SPLITS), in their own map's bsp/ folder; never the base BSP
            import cut_bsp_chunks
            return inner == ["bsp"] and any(folder == m and parts[-1].rsplit(".", 1)[0] in s["chunks"] for m, s in cut_bsp_chunks.SPLITS.items())
        return True   # a writer this rule does not know is never narrowed away

    return tuple(script for script in KEEP_WRITERS[kind] if can_write(script))


def source_identity(run=subprocess.run):
    """(HEAD, clean) of this tree plus a hash of the settings a bake reads (discs, PLAY_MODE): the keep compare only means something for the same three."""
    head = run(["git", "-C", str(ROOT), "rev-parse", "HEAD"], capture_output=True, text=True).stdout.strip()
    status = run(["git", "-C", str(ROOT), "status", "--porcelain", "--untracked-files=no"], capture_output=True, text=True).stdout.strip()
    cfg = ROOT / "config" / "config.local"
    keys = {}
    if cfg.is_file():
        for line in cfg.read_text(encoding="utf-8", errors="replace").splitlines():
            m = re.match(r"^(HALO_XISO|HALO2_XISO|PLAY_MODE)=(.*)$", line.strip())
            if m:
                keys[m.group(1)] = m.group(2).strip()
    settings = hashlib.sha256(json.dumps(keys, sort_keys=True).encode()).hexdigest()[:16]   # the values are private paths: only their hash is written
    return {"head": head, "clean": not status, "settings": settings}


def dirty_files(run=subprocess.run):
    out = run(["git", "-C", str(ROOT), "status", "--porcelain", "--untracked-files=no"], capture_output=True, text=True).stdout
    return [line[3:] for line in out.splitlines() if line.strip()]


def config_value(key):
    if os.environ.get(key):
        return os.environ[key]
    cfg = ROOT / "config" / "config.local"
    value = ""
    if cfg.is_file():
        for line in cfg.read_text(encoding="utf-8", errors="replace").splitlines():
            if line.startswith(key + "="):
                value = line[len(key) + 1:].strip()   # the last line wins, as mk/mp.mk's sed | tail -n 1
    return value


def pins_problem(content, say=print):
    """Lead's ruling 2026-11-12 (as mk/mp.mk behaves): XP_OFFICIAL_PINS_FILE set but missing or invalid = stop (a release build named one); unset = one
    warning and the build goes on (a player's fresh clone: no pins file is in the repo). The file's path and lines are never printed."""
    if content == "campaign":
        return ""
    pins = config_value("XP_OFFICIAL_PINS_FILE")
    if not pins and (ROOT / "config" / "xppins.cfg").is_file():
        pins = str(ROOT / "config" / "xppins.cfg")   # the repo default: the official servers (her ruling 2026-11-13)
    if not pins:
        say("warning: no official crossplay server on this disc (XP_OFFICIAL_PINS_FILE is not set); broadband still lists v42 servers")
        return ""
    if not Path(pins).is_file():
        return "XP_OFFICIAL_PINS_FILE is set but that file is not there: fix the line in config/config.local (layout config/xppins.example.cfg) or remove it"
    sys.path.insert(0, str(ROOT / "tools" / "net"))
    import prepare_crossplay_pins
    try:
        prepare_crossplay_pins.parse(Path(pins).read_bytes())
    except ValueError as exc:
        return f"the crossplay pins file is not valid ({exc}): fix it (layout config/xppins.example.cfg)"
    say("crossplay pins file: valid")
    return ""


def preflight(content="both", run=subprocess.run, say=print):
    """Before the bake (Parity step 0): a clean tracked tree (a bake never starts on edits, and a bake that edits a tracked file is caught after it),
    the crossplay pins file (pins_problem), then keep save."""
    dirty = dirty_files(run)
    if dirty:
        return f"the tracked tree has changes ({dirty[0]}{' and more' if len(dirty) > 1 else ''}): an image is built from a clean checkout; commit or undo them"
    line = pins_problem(content, say)
    if line:
        return line
    say(f"keep-identical: {keep_save(run=run)} file(s) hashed before the bake")
    return ""


def keep_save(path=KEEP_BEFORE, built=BUILT, run=subprocess.run, last=LAST_BAKE):
    """The keep files' hashes, with this build's source and settings and those of the bake that made the files (last_bake.json, written when its gates passed)."""
    path.parent.mkdir(parents=True, exist_ok=True)
    head = {"now": source_identity(run), "made_by": json.loads(last.read_text(encoding="utf-8")) if last.is_file() else None}
    rows = [f"{hashlib.sha256(p.read_bytes()).hexdigest()[:16]} {p.relative_to(built).as_posix()}" for p in keep_files(built)]
    path.write_text(json.dumps(head) + "\n" + "\n".join(rows) + ("\n" if rows else ""), encoding="utf-8")
    return len(rows)


def read_keep(path):
    lines = path.read_text(encoding="utf-8").splitlines()
    return json.loads(lines[0]), dict(reversed(line.split(" ", 1)) for line in lines[1:] if line.strip())


def changed_files(old, new, run=subprocess.run):
    """Files that differ between two commits; None when git cannot tell (the old commit is not in this clone)."""
    r = run(["git", "-C", str(ROOT), "diff", "--name-only", old, new], capture_output=True, text=True)
    return None if r.returncode else {line.strip() for line in r.stdout.splitlines() if line.strip()}


def keep_compare(path=KEEP_BEFORE, built=BUILT, run=subprocess.run, say=print, last=LAST_BAKE, verdict=None):
    """'' = pass, else the one line that stops the build. Never a silent skip (Parity 2026-11-12): a source or settings change during the build, or a
    bake that edits a tracked file, stops. A keep file may only change when a writer that can write ITS path (writers_for) changed since the bake that
    made it, or that bake had other discs / play mode, or the tree has no record (migration, used once: the marker is written with the first record).
    Every changed file gets one line in build/release/keep_changed.txt: the producer change that explains it, or NO producer changed. A first bake (no
    keep files yet) has nothing to protect. verdict (a dict) gets migrated=True when this bake makes the tree's first record."""
    verdict = {} if verdict is None else verdict
    if not path.is_file():
        return "no keep hashes from before the bake: run python tools/release_build.py preflight before the bake"
    head, before = read_keep(path)
    now = source_identity(run)
    dirty = dirty_files(run)
    if dirty:
        return f"the bake changed a tracked file ({dirty[0]}): report it; the image was not built"
    if head["now"] != now:
        return "the source or the settings changed while this build ran: Build again"
    made = head.get("made_by")
    if made is None and (last.parent / MIGRATED).is_file():   # Parity 316e: before any compare, changed files or not
        return ("the migration already ran (build/release/migrated.json) and build/release/last_bake.json is gone: restore that file (to start this "
                "tree over on purpose, move migrated.json out of build/release too)")
    changed = []
    for rel, digest in before.items():
        p = built / rel
        if not p.is_file():
            changed.append(f"{rel} (gone)")
        elif hashlib.sha256(p.read_bytes()).hexdigest()[:16] != digest:
            changed.append(rel)
    if not before:
        say("keep-identical: first bake in this tree (no keep files before it)")
        return ""
    if made is None:
        verdict["migrated"] = True   # the tree's first record goes out with the migration marker (record_bake), changed files or not
    say(f"keep-identical: {len(before)} file(s) compared, {len(changed)} changed")
    if not changed:
        return ""
    LOGS.mkdir(parents=True, exist_ok=True)
    keep_log = LOGS / "keep_changed.txt"
    if made is None:
        keep_log.write_text("\n".join(f"{r}: migration, the bake had no record" for r in changed) + "\n", encoding="utf-8")
        say("keep-identical: allowed, the files come from a bake with no record (migration); every changed file is in build/release/keep_changed.txt")
        return ""
    if made["settings"] != now["settings"]:
        keep_log.write_text("\n".join(f"{r}: other discs or play mode since the bake that made it" for r in changed) + "\n", encoding="utf-8")
        say("keep-identical: allowed, the discs or the way you play changed since the bake that made them; every changed file is in build/release/keep_changed.txt")
        return ""
    diff = changed_files(made["head"], now["head"], run) if made["head"] != now["head"] else set()
    if diff is None:
        return (f"the bake that made the keep files ({made['head'][:8]}) is not in this clone's history, so {len(changed)} changed file(s) cannot be "
                f"checked against their producers (first: {changed[0]}): report it with build/release/keep_changed.txt")
    cache, unexplained, explained = {}, [], []
    for rel in changed:
        name = rel.replace(" (gone)", "")
        kind = keep_kind(name)
        scripts = writers_for(name, kind) if kind else ()
        if scripts not in cache:
            cache[scripts] = producer_files(scripts)
        data = KEEP_DATA.get(kind, ()) if any(s.endswith("/static_bakes.py") for s in scripts) else ()
        hit = sorted((cache[scripts] & diff) | {d for d in diff if d.startswith(data)})   # startswith(()) is False: no data, no extra hit
        (explained.append(f"{rel}: {hit[0]}") if hit else unexplained.append(rel))
    keep_log.write_text("\n".join([*(f"{r}: NO producer changed" for r in unexplained), *explained]) + "\n", encoding="utf-8")
    if unexplained:
        return (f"{len(unexplained)} file(s) a bake must never change did change while their producers did not (first: {unexplained[0]}): report it "
                f"with build/release/keep_changed.txt; the image was not built")
    say(f"keep-identical: {len(explained)} change(s), each with its producer changed since {made['head'][:8]} (build/release/keep_changed.txt)")
    return ""


def record_bake(run=subprocess.run, last=LAST_BAKE, migrated=False):
    """After the gates passed: this source and these settings made the keep files the next build compares. migrated (keep_compare's verdict): this is the
    tree's first record, so the migration marker goes in with it (once); with the marker and no last_bake.json the allowance is refused."""
    last.parent.mkdir(parents=True, exist_ok=True)
    now = source_identity(run)
    last.write_text(json.dumps(now) + "\n", encoding="utf-8")
    marker = last.parent / MIGRATED
    if migrated and not marker.is_file():
        marker.write_text(json.dumps({"date": time.strftime("%Y-%m-%d"), "head": now["head"]}) + "\n", encoding="utf-8")


# ---- stale, audio, locks ----------------------------------------------------------------------------------------------------------------------------
def stale_problem(say=print, advice=True):
    sys.path[:0] = [str(ROOT / "tools"), str(ROOT / "tools" / "assets")]
    import build_map
    import mp_maps
    import verify_build_inputs as vbi
    stops, notes = {}, {}
    for name in ["a10", *build_map.BUILDABLE, *mp_maps.MP_MAPS]:
        if not (build_map.B / name / "models.pak").is_file():
            continue
        steps = vbi.stale_bake_steps(build_map.B, name, build_map.ROOT)
        hard = [s for s in steps if not stale_allowed(name, s)]
        if hard:
            stops[name] = hard
        if len(hard) < len(steps):
            notes[name] = [s for s in steps if stale_allowed(name, s)]
    for name, steps in notes.items():
        say(f"stale, known false positive (MP fanfare record, never cleared by running audio): {name}: {', '.join(steps)}")
    if not stops:
        say("stale: every recorded step current on every baked map")
        return ""
    first = next(iter(stops))
    line = f"stale bake on {len(stops)} map(s) (first: {first}: {', '.join(stops[first])})"
    return f"{line}: run python tools/assets/build_map.py --refresh-stale, then Build again" if advice else line


def refresh_stale_hidden():
    """#329: build_map.py --refresh-stale, hidden, logged to build/release/refresh_stale.log like the other bake steps. -> its exit code."""
    LOGS.mkdir(parents=True, exist_ok=True)
    proc, out = hidden([sys.executable, str(ROOT / "tools" / "assets" / "build_map.py"), "--refresh-stale"], LOGS / "refresh_stale.log")
    code = proc.wait()
    out.close()
    return code


def keep_digests(built=BUILT):
    return {p.relative_to(built).as_posix(): hashlib.sha256(p.read_bytes()).hexdigest()[:16] for p in keep_files(built)}


def keep_rebaseline(pre, post, path=KEEP_BEFORE, say=print):
    """#329: the keep baseline (keep_before.txt) takes the files a stale refresh itself rewrote. Only a file that still equalled the baseline just before the
    refresh (the refresh, not the bake, changed it: a models rebake changes dialogue_index.bin and the refresh rebakes it from the new models / tagindex).
    A file the bake had already changed, or one the refresh did not write, keeps its baseline, so keep_compare still stops it unless its producer changed.
    Listed in build/release/keep_refreshed.txt. -> the files re-baselined."""
    if not path.is_file():
        return []
    lines = path.read_text(encoding="utf-8").splitlines()
    rows = {}
    for i, line in enumerate(lines[1:], 1):
        if line.strip():
            digest, rel = line.split(" ", 1)
            rows[rel] = (i, digest)
    taken = [rel for rel, (i, digest) in sorted(rows.items()) if pre.get(rel) == digest and post.get(rel) not in (None, digest)]
    for rel in taken:
        lines[rows[rel][0]] = f"{post[rel]} {rel}"
    if taken:
        path.write_text("\n".join(lines) + "\n", encoding="utf-8")
        (path.parent / "keep_refreshed.txt").write_text("\n".join(f"{r}: rewritten by the stale refresh" for r in taken) + "\n", encoding="utf-8")
        say(f"keep-identical: {len(taken)} file(s) the stale refresh rewrote are the new baseline (build/release/keep_refreshed.txt)")
    return taken


def stale_gate(say=print, refresh=None, keep_path=KEEP_BEFORE, built=BUILT):
    """#329 (her rule: nothing by hand): a stale bake the refresh can clear (a10 audio after a models rebake) is refreshed here, once, then checked again; the
    build stops only when it is still stale, with the plain reason. The 13 MP false positives never reach the refresh (stale_allowed). The files the refresh
    rewrote become the keep baseline (keep_rebaseline), so the keep check that follows does not stop its own outputs."""
    line = stale_problem(say, advice=False)
    if not line:
        return ""
    say(f"{line}: refreshing it now (build_map.py --refresh-stale, hidden, build/release/refresh_stale.log)")
    pre = keep_digests(built) if keep_path.is_file() else {}
    code = (refresh or refresh_stale_hidden)()
    if code:
        return f"{line}: the automatic refresh failed (exit {code}, build/release/refresh_stale.log)"
    if pre:
        keep_rebaseline(pre, keep_digests(built), keep_path, say)
    again = stale_problem(say, advice=False)
    return f"{again} even after the automatic refresh (build/release/refresh_stale.log)" if again else ""


def audio_problem(say=print):
    sys.path.insert(0, str(ROOT / "tools"))
    import audio_consistency
    lines = []
    bad = audio_consistency.check(ROOT, say=lambda t: (lines.append(t), say(t) if t.startswith(("FAIL", "audio_consistency")) else None))
    if not bad:
        return ""
    LOGS.mkdir(parents=True, exist_ok=True)
    (LOGS / "audio_consistency.log").write_text("\n".join(lines) + "\n", encoding="utf-8")
    return (f"audio consistency: {bad} problem(s) (build/release/audio_consistency.log): rebake that map's audio chain "
            f"(python tools/assets/build_map.py --map <map>), then Build again")


def unit_problem(name, run=subprocess.run, say=print):
    """'' when tests/<name> passed with at least one test run; else its one line. Only an OPTIONAL_CENSUS test may be missing from the repo."""
    if not (ROOT / "tests" / name).is_file():
        if name in OPTIONAL_CENSUS:
            say(f"{name}: not in this repo")
            return ""
        return f"tests/{name} is missing: this checkout is incomplete; get a fresh copy of the source"
    LOGS.mkdir(parents=True, exist_ok=True)
    log = LOGS / name.replace(".py", ".log")
    result = run([sys.executable, "-B", "-m", "unittest", "discover", "-s", "tests", "-p", name], cwd=str(ROOT), capture_output=True, text=True,
                 creationflags=CREATE_NO_WINDOW if os.name == "nt" else 0)
    text = (result.stdout or "") + (result.stderr or "")
    log.write_text(text, encoding="utf-8")
    ran = re.search(r"^Ran (\d+) test", text, re.M)
    skipped = re.search(r"skipped=(\d+)", text)
    total, skip = int(ran.group(1)) if ran else 0, int(skipped.group(1)) if skipped else 0
    if result.returncode != 0:
        return f"{name} failed (build/release/{log.name}): report it with that log; never re-pin a lock to pass"
    if total == 0 or skip >= total:
        return f"{name} did not run (all skipped, build/release/{log.name}): the a10 bake or the host gcc is missing; Build again after SETUP"
    say(f"{name}: {total - skip} test(s) OK")
    return ""


def gates(run=subprocess.run, say=print):
    """Every release gate after the bake, in Parity's order; '' = all passed, else the line of the first that stopped."""
    verdict = {}
    for gate in (lambda: stale_gate(say), lambda: keep_compare(run=run, say=say, verdict=verdict), lambda: audio_problem(say),   # #329: the stale refresh first, so the keep check sees its files
                 *(lambda n=n: unit_problem(n, run, say) for n in LOCK_TESTS + CENSUS_TESTS + OPTIONAL_CENSUS)):
        line = gate()
        if line:
            return line
    record_bake(run, migrated=verdict.get("migrated", False))
    return ""


# ---- batch bake (Lead's release batch; the launcher bakes everything through build-game.ps1 instead) -------------------------------------------------
def plan_problems(plan):
    sys.path[:0] = [str(ROOT / "tools"), str(ROOT / "tools" / "assets")]
    import build_map
    bad = []
    for name, steps in plan.items():
        table = build_map.A10_STEPS if name == "a10" else build_map.steps(name)
        bad += [f"{name}: {s} not in its step table" for s in steps.split(",") if s not in table]
    return bad


def hidden(argv, log, env=None):
    out = open(log, "w", encoding="utf-8")
    return subprocess.Popen(argv, cwd=str(ROOT), stdout=out, stderr=subprocess.STDOUT, env=env,
                            creationflags=CREATE_NO_WINDOW if os.name == "nt" else 0), out


def bake(plan, a10_threads=6, say=print):
    """One hidden build_map.py --map X --only LIST job per map, all at once; a10 gets a10_threads, the others share the rest. Then gallery, then
    stage ONCE. '' or the line that stopped."""
    bad = plan_problems(plan)
    if bad:
        return f"plan: {bad[0]} ({len(bad)} problem(s))"
    line = preflight("both", say=say)
    if line:
        return line
    budget = thread_budget()
    names = [m for m in MAP_ORDER if m in plan] + [m for m in plan if m not in MAP_ORDER]
    other = max(1, (budget - a10_threads) // max(1, len(names) - 1))
    jobs = {}
    for name in names:
        t = a10_threads if name == "a10" else other
        env = dict(os.environ, NUMBA_NUM_THREADS=str(t), OMP_NUM_THREADS=str(t), OPENBLAS_NUM_THREADS=str(t), BAKE_WIDTH=str(max(1, budget // t)))
        jobs[name] = hidden([sys.executable, str(ROOT / "tools" / "assets" / "build_map.py"), "--map", name, "--only", plan[name]],
                            LOGS / f"bake_{name}.log", env)
        say(f"started {name} ({t} threads)")
    exits = {}
    while len(exits) < len(jobs):
        for name, (proc, out) in jobs.items():
            if name not in exits and proc.poll() is not None:
                out.close()
                exits[name] = proc.returncode
                say(f"finished {name} exit {proc.returncode}")
        time.sleep(5)
    failed = []
    for name, code in exits.items():
        if not code:
            continue
        if name == "a10":   # a10 stages at the end of its own job, early: only a step that did not finish counts (the stage below restages)
            log = (LOGS / "bake_a10.log").read_text(encoding="utf-8", errors="replace")
            missing = [s for s in plan["a10"].split(",") if not re.search(rf"(?m)^\s+{re.escape(s)} done in", log)]
            if not missing:
                say("a10: every step finished, only its early stage failed (the stage below restages)")
                continue
            failed.append(f"a10 (steps not finished: {','.join(missing)})")
        else:
            failed.append(f"{name} (exit {code})")
    if failed:
        return f"map jobs failed: {'; '.join(failed)}: NOT staged, no image (build/release/bake_<map>.log)"
    for label, argv in (("gallery", [sys.executable, str(ROOT / "tools" / "assets" / "build_gallery.py"), "--all"]),
                        ("stage", [sys.executable, str(ROOT / "tools" / "assets" / "build_map.py"), "--map", "a10", "--stage-only"])):
        proc, out = hidden(argv, LOGS / f"{label}.log")
        code = proc.wait()
        out.close()
        if code:
            return f"{label} failed (build/release/{label}.log)"
    say("all map jobs finished, gallery built, disc staged once")
    return ""


def images(expect, only_pt=False, run=subprocess.run, say=print):
    """Lead's image pair after the gates: PARITYTEST, then TESTER, from a clean tracked tree; never overwrites an image; each BUILDS row is kept as a
    diff in build/release/ for Lead's own commit."""
    if run(["git", "-C", str(ROOT), "status", "--porcelain", "--untracked-files=no"], capture_output=True, text=True).stdout.strip():
        return "tracked tree has changes: images come from a clean committed tree"
    namer = [sys.executable, str(ROOT / "tools" / "build_number.py"), "name", "--content", "both"]
    pt, tester = (run(namer + extra, capture_output=True, text=True).stdout.strip() for extra in ([], ["--tester"]))
    if not pt.startswith(f"{expect}-full-mp") or not pt.endswith("-PARITYTEST.cdi"):
        return f"PARITYTEST name {pt} is not {expect}-full-mp<0.NN>-PARITYTEST.cdi"
    if not tester.startswith(f"{expect}-full-mp") or "PARITYTEST" in tester:
        return f"TESTER name {tester} is not {expect}-full-mp<0.NN>.cdi"
    out = Path(os.environ.get("DC_OUT") or ROOT / "out")
    for name in (pt,) + (() if only_pt else (tester,)):
        if (out / name).exists():
            return f"{name} already exists: never overwrite an image"
    LOGS.mkdir(parents=True, exist_ok=True)
    quote = lambda text: "'" + text.replace("'", "''") + "'"
    for tag, args, name in (("pt", PARITYTEST_IMAGE_ARGS, pt), ("tester", RELEASE_IMAGE_ARGS, tester))[:1 if only_pt else 2]:
        command = (f"& {quote(str(BUILD_GAME))} {' '.join(args)} -MakeArgs @({','.join(quote(a) for a in make_args(thread_budget()))}); "
                   "exit $LASTEXITCODE")
        with open(LOGS / f"{tag}.log", "w", encoding="utf-8") as log:
            code = subprocess.call(["powershell", "-NoProfile", "-ExecutionPolicy", "Bypass", "-Command", command], cwd=str(ROOT), stdout=log,
                                   stderr=subprocess.STDOUT, creationflags=CREATE_NO_WINDOW if os.name == "nt" else 0)
        if code or not (out / name).is_file():
            return f"{tag} image failed (build/release/{tag}.log)"
        digest = hashlib.sha256((out / name).read_bytes()).hexdigest()
        say(f"{tag} image {name} {(out / name).stat().st_size / 2**20:.1f} MB sha256 {digest}")
        (LOGS / f"BUILDS_row_{tag}.diff").write_text(run(["git", "-C", str(ROOT), "diff", "--", "docs/BUILDS.md"], capture_output=True,
                                                          text=True).stdout, encoding="utf-8")
        run(["git", "-C", str(ROOT), "checkout", "--", "docs/BUILDS.md"])   # the row goes in by Lead's own commit (the diff above), so the next image is clean
    return ""


def main(argv=None):
    os.environ.pop("DCE_LANG_ALL", None)   # #431: a release candidate never takes the Greek / Japanese test flag (Makefile LANG_ALL, tools/lang_strings.py); every child inherits this
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    sub = ap.add_subparsers(dest="cmd", required=True)
    pf = sub.add_parser("preflight")
    pf.add_argument("--content", choices=("campaign", "multiplayer", "both"), default="both")
    keep = sub.add_parser("keep")
    keep.add_argument("what", choices=("save", "compare"))
    sub.add_parser("gates")
    ia = sub.add_parser("image-args")
    ia.add_argument("--parity-test", action="store_true")
    pc = sub.add_parser("plan")
    pc.add_argument("what", choices=("check",))
    pc.add_argument("plan")
    bk = sub.add_parser("bake")
    bk.add_argument("plan")
    bk.add_argument("--a10-threads", type=int, default=6)
    im = sub.add_parser("images")
    im.add_argument("--expect", required=True)
    im.add_argument("--only-pt", action="store_true")
    a = ap.parse_args(argv)
    if a.cmd == "preflight":
        line = preflight(a.content)
    elif a.cmd == "keep":
        if a.what == "save":
            print(f"keep-identical: {keep_save()} file(s) hashed before the bake")
            return 0
        line = keep_compare()
    elif a.cmd == "gates":
        line = gates()
    elif a.cmd == "image-args":
        print("\n".join(PARITYTEST_IMAGE_ARGS if a.parity_test else RELEASE_IMAGE_ARGS))
        return 0
    elif a.cmd == "plan":
        bad = plan_problems(json.loads(Path(a.plan).read_text(encoding="utf-8")))
        print("\n".join(bad) or "plan: every step is in its map's step table")
        return 1 if bad else 0
    elif a.cmd == "bake":
        line = bake(json.loads(Path(a.plan).read_text(encoding="utf-8")), a.a10_threads) or gates()
    else:
        line = images(a.expect, a.only_pt)
    if line:
        print(f"Release gate stopped: {line}", file=sys.stderr)
        return 1
    print("release: passed")
    return 0


if __name__ == "__main__":
    sys.exit(main())
