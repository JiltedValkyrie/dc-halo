"""Per-step stamps of a map bake (#315 S1 / S2, docs: the #315 design note): what a step was last run from, so a later build can tell that the
step would write the same bytes again.

A stamp is the sha256 of, for one (map, step), taken BEFORE the step runs:
  sources   the step's scripts and every local module they import, at module level or inside a function, all the way down, plus packages
            (closure: a source too many only loses a skip, a source too few gives a wrong one; the #316 keep gate keeps its narrow rule)
  data      tracked repo files the step reads (declared globs)
  inputs    the files the step reads from assets_build (declared globs, relative to the map folder, or to assets_build with a leading ^): what
            earlier steps wrote; hashing the files themselves covers any upstream step, declared or not
  settings  the config / environment keys the step reads (values hashed, never written: they hold private paths); a source disc counts by
            its path, size and modified time
  tools     the external programs whose output is in the bytes (ffmpeg version, wav2adpcm hash, gcc version)
and the record keeps the sha16 of every output the step wrote (declared globs). A step is "current" only when its stamp matches AND every
recorded output is there with the same bytes (a hand edit, a half-written file, or a later step that rewrote it in place: not current). A step
with no row in STEPS is never current: undeclared = always run. bitmaps and models are not declared (Lead 2026-11-12, option B): later steps
(preferred-models, ff-terminal, skull-model) rewrite their paks in place, so a skip would apply those edits twice.

S2 (DCE_STEP_STAMPS=dry): build_map.py prints "would skip" for a current step and runs it anyway; the dry report
(build/reports/step_stamps_dry.jsonl) is compared with a full bake before any skip is turned on (S3). Host only: nothing here reaches the disc.

    python tools/assets/step_stamps.py --map c40            # each declared step: current, or why not
"""
from __future__ import annotations

import argparse
import ast
import functools
import hashlib
import json
import os
import shutil
import subprocess
import sys
import threading
import time
import warnings
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
B = ROOT / "assets_build"
STAMPS = "step_stamps.json"   # assets_build/<map>/step_stamps.json, PC only (never staged: .json)
DRY_REPORT = ROOT / "build" / "reports" / "step_stamps_dry.jsonl"
MODE_VAR = "DCE_STEP_STAMPS"  # unset: record only; "dry": record + report "would skip" (S2); a skip mode comes with S3
DISC_KEYS = ("HALO_XISO", "HALO2_XISO")
MODULE_DIRS = ("tools/assets", "tools/audio", "tools")   # where a bake script's `import x` is found (the bake puts these on sys.path)
CREATE_NO_WINDOW = 0x08000000 if os.name == "nt" else 0
RECORD_LOCK = threading.Lock()   # a map's jobs run side by side (a host and its arenas, #315 sharding 1): one writer of step_stamps.json at a time

VEHICLE_C = ("tests/vehicle_bake_probe.c", "tests/plane_probe.c", "src/vehicle.c", "src/vehicle.h", "src/collision.c", "src/collision.h",
             "src/campaign.h", "third_party/sh4zam/include/**/*")   # the host DLLs cinematic_vehicles / recorded_paths compile (their %TEMP% cache is keyed by mtime)
NAV = {"sources": ("tools/assets/mp_nav_bake.py",)}

# step -> {"sources", "data", "inputs", "settings", "tools", "outputs"}; {map} and {arena} are filled per map / hosted arena. Traced 2026-11-12
# (build_map.steps and the step scripts, file:line in the #315 S1 patch note). Only these steps can ever be current; every other step always runs.
STEPS: dict = {
    "audio": {   # campaign: fanfare_audio.py (convert_audio + the fanfare, rewrites sfx.bin / audio_manifest.json / tagindex.bin); MP: mp_audio.py
        "sources": ("tools/audio/convert_audio.py", "tools/assets/fanfare_audio.py", "tools/assets/mp_audio.py"),
        "data": ("tools/audio/sfx_tiers.json", "tools/audio/data/grunt_birthday_party.json"),
        "inputs": ("sfx/sfx_quality.json", "tagindex.bin"),   # sfx_quality.json: written by the later sfx step (the re-encode loop)
        "settings": ("HALO_XISO", "PLAY_MODE", "DISC_CUTS", "FFMPEG", "KOS_BASE"),
        "tools": ("ffmpeg", "wav2adpcm"),
        "outputs": ("audio/*.bin", "audio/audio_manifest.json", "tagindex.bin"),
    },
    "cinematics": {
        "sources": ("tools/assets/build_cinematics.py",),
        "data": ("tools/assets/cs_patch/{map}.json", "assets_editable/dce-map-editor/maps/{map}/**/*", "tools/mapeditor/recommended/profiles/{map}.json",
                 *VEHICLE_C),
        "inputs": ("campaign/inventory.json", "campaign/scripts.json", "audio/audio_manifest.json", "models.json", "tags.pak", "tagindex.bin",
                   "attachments.json", "anims.pak", "bsp/*.dcc", "impostors.json", "campaign/scripted_impostors.json", "campaign/cinematic_anims.json",
                   "placements.json", "campaign/runtime_audit.json", "campaign/cinematics.bin"),
        "settings": ("HALO_XISO",),
        "tools": ("gcc",),   # no gcc: the vehicles hold their pose (other bytes, no error), so "none" is an identity too
        "outputs": ("campaign/cinematics.bin", "campaign/cinematic_paths.bin", "campaign/cinematic_vpaths.bin", "campaign/cinematic_anims.pak",
                    "campaign/cinematic_anims.json", "campaign/cinematics_report.json"),
    },
    "mp-nav": {**NAV, "inputs": ("bsp/*.dcc", "bsp/*.dcm", "mpgame.bin", "campaign/objcoll.pak", "placements.json"), "outputs": ("mpnav.bin",)},
}


def _arena_steps():
    import mp_maps
    return {f"mp-nav-{h2}": {**NAV, "arena": h2, "inputs": ("^h2/{arena}/{arena}.dcc", "^h2/{arena}/{arena}.dcm", "mpgame_{arena}.bin"),
                             "outputs": ("mpnav_{arena}.bin",)} for h2 in mp_maps.MP_H2_HOSTED}


STEPS.update(_arena_steps())   # mp-nav-<h2>: the hosted Halo 2 arenas (mp_maps.MP_H2_HOSTED), each its own inputs and output


def config_value(key):
    """The environment first, then config/config.local (the last line wins, as mk/mp.mk)."""
    if os.environ.get(key):
        return os.environ[key]
    value = ""
    cfg = ROOT / "config" / "config.local"
    if cfg.is_file():
        for line in cfg.read_text(encoding="utf-8", errors="replace").splitlines():
            if line.startswith(key + "="):
                value = line[len(key) + 1:].strip()
    return value


def sha16(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for block in iter(lambda: f.read(1 << 20), b""):
            h.update(block)
    return h.hexdigest()[:16]


def files(base, globs):
    """{posix path relative to base: sha16} of every file the globs match, sorted."""
    found = sorted({p for g in globs for p in Path(base).glob(g) if p.is_file()})
    return {p.relative_to(base).as_posix(): sha16(p) for p in found}


def setting(key):
    value = config_value(key)
    if key in DISC_KEYS and value and Path(value).is_file():   # a disc: its identity, never its bytes (GBs) and never its path in clear
        st = Path(value).stat()
        value = f"{value}|{st.st_size}|{st.st_mtime_ns}"
    return hashlib.sha256(value.encode("utf-8")).hexdigest()[:16]


def _first_line(argv):
    try:
        r = subprocess.run(argv, capture_output=True, text=True, timeout=30, creationflags=CREATE_NO_WINDOW)
        return (r.stdout or r.stderr).splitlines()[0] if (r.stdout or r.stderr) else f"exit {r.returncode}"
    except (OSError, subprocess.SubprocessError):
        return "none"


def tool_identity(name):
    """What a bake's output depends on of an external program: its version line (ffmpeg, gcc) or its bytes (wav2adpcm); "none" when absent."""
    if name == "ffmpeg":
        exe = config_value("FFMPEG") or shutil.which("ffmpeg")
        line = _first_line([exe, "-version"]) if exe else "none"
    elif name == "gcc":
        exe = shutil.which("gcc")
        line = _first_line([exe, "--version"]) if exe else "none"
    elif name == "wav2adpcm":
        kos = config_value("KOS_BASE")
        exe = next((p for p in (Path(kos) / "utils" / "wav2adpcm" / n for n in ("wav2adpcm.exe", "wav2adpcm")) if p.is_file()), None) if kos else None
        line = sha16(exe) if exe else "none"
    else:
        raise KeyError(name)
    return hashlib.sha256(line.encode("utf-8")).hexdigest()[:16]


def _module_path(name, root):
    """A local module (tools/assets/x.py, tools/audio/x.py, tools/x.py), a package (its folder), or a dotted repo path (tools.mapeditor.formats)."""
    if "." in name:
        p = root.joinpath(*name.split("."))
        return p.with_suffix(".py") if p.with_suffix(".py").is_file() else p if (p / "__init__.py").is_file() else None
    for d in MODULE_DIRS:
        if (root / d / f"{name}.py").is_file():
            return root / d / f"{name}.py"
        if (root / d / name / "__init__.py").is_file():
            return root / d / name
    return None


def source_closure(scripts, root=ROOT):
    """Every local .py the scripts import, at any level of the file (module level or inside a function), followed all the way down; a package
    brings all its .py files. Repo-relative posix paths, sorted. The file list is worked out once per process (a bake does not add imports
    while it runs); the files themselves are hashed on every stamp."""
    return list(_closure(tuple(scripts), Path(root)))


@functools.lru_cache(maxsize=None)
def _closure(scripts, root):
    todo = [root / s for s in scripts if (root / s).is_file()]
    seen = set()
    while todo:
        path = todo.pop()
        rel = path.relative_to(root).as_posix()
        if rel in seen:
            continue
        seen.add(rel)
        try:
            with warnings.catch_warnings():   # another tool's old escape sequences are not this stamp's business
                warnings.simplefilter("ignore")
                tree = ast.parse(path.read_text(encoding="utf-8", errors="replace"))
        except (OSError, SyntaxError):
            continue
        names = set()
        for node in ast.walk(tree):
            if isinstance(node, ast.Import):
                names |= {a.name for a in node.names} | {a.name.split(".")[0] for a in node.names}
            elif isinstance(node, ast.ImportFrom) and node.module and not node.level:
                names |= {node.module, node.module.split(".")[0]}
        for name in names:
            found = _module_path(name, root)
            if found is None:
                continue
            for f in ([found] if found.is_file() else sorted(found.glob("*.py"))):
                if f.relative_to(root).as_posix() not in seen:
                    todo.append(f)
    return tuple(sorted(seen))


def producer_files(scripts):
    """The #316 rule (release_build.producer_files: module-level imports, one level), for keys that review asked to keep narrow."""
    tools = str(ROOT / "tools")
    if tools not in sys.path:
        sys.path.append(tools)
    import release_build
    return sorted(release_build.producer_files(tuple(scripts), ROOT))


def declared(step):
    return STEPS.get(step)


def _fill(globs, name, row):
    return [g.format(map=name, arena=row.get("arena", "")) for g in globs]


def _inputs(map_dir, globs):
    local = [g for g in globs if not g.startswith("^")]
    built = [g[1:] for g in globs if g.startswith("^")]
    out = files(map_dir, local)
    out.update({"^" + k: v for k, v in files(Path(map_dir).parent, built).items()})
    return out


def stamp(map_dir, step):
    """{"stamp", "parts"} of a declared step, or None for an undeclared one. Take it before the step runs (it may rewrite its own inputs)."""
    row = declared(step)
    if row is None:
        return None
    map_dir = Path(map_dir)
    name = map_dir.name
    parts = {
        "sources": {s: sha16(ROOT / s) for s in source_closure(_fill(row.get("sources", ()), name, row))},
        "data": files(ROOT, _fill(row.get("data", ()), name, row)),
        "inputs": _inputs(map_dir, _fill(row.get("inputs", ()), name, row)),
        "settings": {k: setting(k) for k in row.get("settings", ())},
        "tools": {t: tool_identity(t) for t in row.get("tools", ())},
    }
    return {"stamp": hashlib.sha256(json.dumps(parts, sort_keys=True).encode()).hexdigest()[:16], "parts": parts}


def read(map_dir):
    try:
        return json.loads((Path(map_dir) / STAMPS).read_text(encoding="utf-8"))
    except (OSError, ValueError):
        return {}


def record(map_dir, step, before, since=None, secs=None):
    """After a step ran: `before` (stamp() taken before it ran) and its outputs' hashes. A declared step only, and only when it wrote at or after
    `since` (a stubbed command or a step that wrote nothing claims nothing). True when recorded."""
    row = declared(step)
    map_dir = Path(map_dir)
    if row is None or before is None or not map_dir.is_dir():
        return False
    outputs = files(map_dir, _fill(row.get("outputs", ()), map_dir.name, row))
    if not outputs:
        return False
    if since is not None and max((map_dir / rel).stat().st_mtime for rel in outputs) < since - 2:
        return False
    with RECORD_LOCK:
        _write(map_dir, step, before, outputs, secs)
    return True


def _write(map_dir, step, before, outputs, secs):
    rec = read(map_dir)
    rec[step] = {"stamp": before["stamp"], "parts": before["parts"], "outputs": outputs, "utc": time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime()),
                 **({"secs": round(secs, 1)} if secs is not None else {})}
    tmp = map_dir / (STAMPS + ".tmp")
    tmp.write_text(json.dumps(rec, indent=1, sort_keys=True), encoding="utf-8")
    os.replace(tmp, map_dir / STAMPS)


def current(map_dir, step, now=None):
    """(True, "current") when the step would write the same bytes, else (False, the first reason). now: stamp() if already taken."""
    map_dir = Path(map_dir)
    if declared(step) is None:
        return False, "not declared (always runs)"
    rec = read(map_dir).get(step)
    if not rec:
        return False, "no stamp yet"
    now = now or stamp(map_dir, step)
    if now["stamp"] != rec["stamp"]:
        for part in ("sources", "data", "inputs", "settings", "tools"):
            old, new = rec["parts"].get(part, {}), now["parts"][part]
            moved = sorted(k for k in set(old) | set(new) if old.get(k) != new.get(k))
            if moved:
                return False, f"{part} changed: {moved[0]}" + (f" (+{len(moved) - 1})" if len(moved) > 1 else "")
        return False, "stamp changed"
    for rel, digest in rec["outputs"].items():
        p = map_dir / rel
        if not p.is_file():
            return False, f"output missing: {rel}"
        if sha16(p) != digest:
            return False, f"output changed since its bake: {rel}"
    return True, "current"


def dry_report(name, step, verdict, reason, report=None, expected=None):
    """S2: one JSON line per decision (build/reports/step_stamps_dry.jsonl). A "would skip" line carries the outputs the skip would have kept
    (expected); the step still runs, and compare() checks what it wrote against them."""
    report = report or DRY_REPORT
    report.parent.mkdir(parents=True, exist_ok=True)
    with open(report, "a", encoding="utf-8") as out:
        out.write(json.dumps({"map": name, "step": step, "would_skip": verdict, "why": reason, **({"expected": expected} if expected else {}),
                              "utc": time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime())}) + "\n")


def compare(report=None, built=None):
    """S2 acceptance: every "would skip" decision (its last line per map and step) against what the step then wrote (the stamp it recorded).
    Returns (identical, different) lists of "map step" and "map step: file"; the skip turns on (S3) only with different == []."""
    report, built = report or DRY_REPORT, built or B
    last = {}
    for line in Path(report).read_text(encoding="utf-8").splitlines():
        row = json.loads(line)
        last[(row["map"], row["step"])] = row
    same, diff = [], []
    for (name, step), row in sorted(last.items()):
        if not row["would_skip"]:
            continue
        wrote = read(built / name).get(step, {}).get("outputs", {})
        moved = sorted(k for k in set(row["expected"]) | set(wrote) if row["expected"].get(k) != wrote.get(k))
        (diff.extend(f"{name} {step}: {k}" for k in moved) if moved else same.append(f"{name} {step}"))
    return same, diff


def mode():
    return os.environ.get(MODE_VAR, "").strip().lower()


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--map")
    ap.add_argument("--compare", action="store_true", help="S2: the dry report's would-skip steps against what they then wrote")
    args = ap.parse_args(argv)
    if args.compare:
        same, diff = compare()
        print(f"would skip, then wrote the same bytes: {len(same)}; DIFFERENT: {len(diff)}")
        for d in diff:
            print("  DIFFERENT " + d)
        return 1 if diff else 0
    if not args.map:
        ap.error("--map or --compare")
    for step in STEPS:
        if step.startswith("mp-nav-") and not (B / args.map / f"mpnav_{STEPS[step]['arena']}.bin").exists():
            continue   # an arena another host carries
        ok, why = current(B / args.map, step)
        print(f"{args.map} {step}: {why}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
