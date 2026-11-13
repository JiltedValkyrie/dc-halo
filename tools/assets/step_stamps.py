"""Per-step stamps of a map bake (#315 S1 / S2, docs: the #315 design note): what a step was last run from, so a later build can tell that the
step would write the same bytes again.

A stamp is the sha256 of, for one (map, step):
  sources   the step's scripts and the local modules they import at module level, one level (release_build.producer_files, the #316 rule)
  data      tracked repo files the step reads (declared globs)
  inputs    the files of the map folder the step reads (declared globs: what earlier steps wrote; hashing the files themselves covers any
            upstream step, declared here or not)
  settings  the config / environment keys the step reads (values hashed, never written: they hold private paths); a source disc counts by
            its path, size and modified time
and the record keeps the sha16 of every output the step wrote (declared globs). A step is "current" only when its stamp matches AND every
recorded output is there with the same bytes (a hand edit or a half-written file is not current). A step with no row in STEPS is never
current: undeclared = always run.

S2 (DCE_STEP_STAMPS=dry): build_map.py prints "would skip" for a current step and runs it anyway; the dry report
(build/reports/step_stamps_dry.jsonl) is compared with a full bake before any skip is turned on (S3). Host only: nothing here reaches the disc.

    python tools/assets/step_stamps.py --map c40            # each step: current, or why not
"""
from __future__ import annotations

import argparse
import hashlib
import json
import os
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
B = ROOT / "assets_build"
STAMPS = "step_stamps.json"   # assets_build/<map>/step_stamps.json, PC only (never staged: .json)
DRY_REPORT = ROOT / "build" / "reports" / "step_stamps_dry.jsonl"
MODE_VAR = "DCE_STEP_STAMPS"  # unset: record only; "dry": record + report "would skip" (S2); a skip mode comes with S3
DISC_KEYS = ("HALO_XISO", "HALO2_XISO")

# step -> {"sources": scripts, "data": repo globs, "inputs": map-folder globs, "settings": keys, "outputs": map-folder globs}. Only the steps whose
# reads and writes are traced are here (the long ones, b10 MEASURED: bitmaps, models, audio, cinematics, mp-nav). Every other step always runs.
STEPS: dict = {}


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


def producer_files(scripts):
    tools = str(ROOT / "tools")
    if tools not in sys.path:
        sys.path.append(tools)
    import release_build
    return sorted(release_build.producer_files(tuple(scripts), ROOT))


def stamp(map_dir, step, name=None):
    """{"stamp", "parts"} of a declared step, or None for an undeclared one."""
    row = STEPS.get(step)
    if row is None:
        return None
    sources = producer_files([s.format(map=name or Path(map_dir).name) for s in row.get("sources", ())])
    parts = {
        "sources": {s: sha16(ROOT / s) for s in sources if (ROOT / s).is_file()},
        "data": files(ROOT, [g.format(map=name or Path(map_dir).name) for g in row.get("data", ())]),
        "inputs": files(map_dir, row.get("inputs", ())),
        "settings": {k: setting(k) for k in row.get("settings", ())},
    }
    return {"stamp": hashlib.sha256(json.dumps(parts, sort_keys=True).encode()).hexdigest()[:16], "parts": parts}


def read(map_dir):
    try:
        return json.loads((Path(map_dir) / STAMPS).read_text(encoding="utf-8"))
    except (OSError, ValueError):
        return {}


def record(map_dir, step, since=None, secs=None):
    """After a step ran: its stamp and its outputs' hashes. A declared step only, and only when it wrote at or after `since` (a stubbed command
    or a step that wrote nothing claims nothing). True when recorded."""
    row = STEPS.get(step)
    map_dir = Path(map_dir)
    if row is None or not map_dir.is_dir():
        return False
    outputs = files(map_dir, row.get("outputs", ()))
    if not outputs:
        return False
    if since is not None and max((map_dir / rel).stat().st_mtime for rel in outputs) < since - 2:
        return False
    s = stamp(map_dir, step)
    rec = read(map_dir)
    rec[step] = {"stamp": s["stamp"], "parts": s["parts"], "outputs": outputs, "utc": time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime()),
                 **({"secs": round(secs, 1)} if secs is not None else {})}
    tmp = map_dir / (STAMPS + ".tmp")
    tmp.write_text(json.dumps(rec, indent=1, sort_keys=True), encoding="utf-8")
    os.replace(tmp, map_dir / STAMPS)
    return True


def current(map_dir, step):
    """(True, "current") when the step would write the same bytes, else (False, the first reason)."""
    map_dir = Path(map_dir)
    if step not in STEPS:
        return False, "not declared (always runs)"
    rec = read(map_dir).get(step)
    if not rec:
        return False, "no stamp yet"
    now = stamp(map_dir, step)
    if now["stamp"] != rec["stamp"]:
        for part in ("sources", "data", "inputs", "settings"):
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


def dry_report(name, step, verdict, reason, report=None):
    """S2: one JSON line per decision (build/reports/step_stamps_dry.jsonl), read by the comparison with a full bake."""
    report = report or DRY_REPORT
    report.parent.mkdir(parents=True, exist_ok=True)
    with open(report, "a", encoding="utf-8") as out:
        out.write(json.dumps({"map": name, "step": step, "would_skip": verdict, "why": reason,
                              "utc": time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime())}) + "\n")


def mode():
    return os.environ.get(MODE_VAR, "").strip().lower()


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--map", required=True)
    args = ap.parse_args(argv)
    for step in STEPS:
        ok, why = current(B / args.map, step)
        print(f"{args.map} {step}: {why}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
