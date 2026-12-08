#!/usr/bin/env python3
"""Lane walk table (SH4ZAM b9, docs/archive/reference/SH4ZAM_B9_COLLISION.md): the REAL mover, structure BSP, scenery collision and door panels on the baked assets_build maps,
one pass / block row per lane, so a change to bipmove.c / objcoll.c / collision.c can be compared before and after with ONE command.

  python tests/lane_walk_table.py --out before.json                      # the table of THIS tree (sources from <root>/src), saved
  python tests/lane_walk_table.py --src <other tree> --compare before.json   # table of the other tree's sources, row by row against the saved one

Lanes (walk = nine lateral offsets -0.4 .. +0.4 wu through the door, door panels posed open; fall = dropped 0.3 wu over the floor, stands or falls):
  a10 hatch   bsp5_door (the #121 Jeffries tube hatch, a10f) and the 15 `door jeff tube` machines of a10, the not-automatic scenery kept out the way the runtime keeps it out
  #16 doors   c10 1446/113, d20 220/112 and 835/48, d40 125/148 129/16 130/150 136/133  (scenery id / door machine id of the map's placements.json)
  #16 falls   d20_hangar (-12.5, -79.0), a50_exterior (0.5, -40.5) and (-29.5, -8.0)
Hidden: the probe window and the build run with no console; output is read from pipes. Exit status 1 when --compare finds a pass / block flip, or when any lane's probe did not run (ERROR).
The assets are the BAKED ones (assets_build/<map>); a lane whose map is not baked is reported as `no assets` and skipped.
"""
import argparse
import json
import math
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
NO_WINDOW = 0x08000000 if os.name == "nt" else 0
SOURCES = ("actor_mover.c", "anim.c", "bipmove.c", "collision.c", "devices.c", "objcoll.c")
DOORS = (("c10", 1446, 113), ("d20", 220, 112), ("d20", 835, 48), ("d40", 125, 148), ("d40", 129, 16), ("d40", 130, 150), ("d40", 136, 133))
FALLS = (("d20", "d20_hangar", -12.5, -79.0), ("a50", "a50_exterior", 0.5, -40.5), ("a50", "a50_exterior", -29.5, -8.0))
A10_HATCH_NAME = "bsp5_door"
VALID_STATUS = re.compile(r'^([PB]{9}|STANDS|FALL|NOFLOOR)$')   # anything else is a probe failure (`probe rc N`, `no placement`)
POS_TOL = 0.001   # wu: end positions closer than this count as identical


def build_probe(src_root: Path, out: Path) -> Path:
    cc = shutil.which(os.environ.get("CC", "gcc"))
    if not cc:
        raise SystemExit("lane_walk_table: no host compiler (set CC)")
    exe = out / "lane_walk_probe.exe"
    srcs = [str(src_root / "src" / n) for n in SOURCES] + [str(ROOT / "tests/lane_walk_probe.c"), str(src_root / "third_party/SH4DER-PVR/third_party/sh4zam/source/sw/shz_xmtrx_sw.c")]
    cmd = [cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Dmemalign(a,n)=malloc(n)", "-include", "malloc.h", "-I" + str(src_root / "src"), "-I" + str(src_root / "third_party/SH4DER-PVR/third_party/sh4zam/include"),
           *srcs, "-lm", "-o", str(exe)]
    r = subprocess.run(cmd, capture_output=True, text=True, creationflags=NO_WINDOW, env=dict(os.environ, LC_ALL="C"))
    if r.returncode:
        raise SystemExit("lane_walk_table: probe build failed\n" + r.stderr[-3000:])
    return exe


def pl_rows(map_dir: Path, bsp: str):
    data = (map_dir / "bsp" / f"{bsp}.pl").read_bytes()
    count = struct.unpack_from("<I", data, 4)[0]
    return [(struct.unpack_from("<I", data, 8 + 48 * i)[0], struct.unpack_from("<3f", data, 8 + 48 * i + 4), data[8 + 48 * i + 28]) for i in range(count)]


def hidden_rows(map_dir: Path, bsp: str, placements):
    """pl rows of the not-automatic scenery (the runtime keeps them out until a script creates them): matched to the placements by model tag and position."""
    out = []
    keep_out = [p for p in placements if p.get("not_automatic") and p["kind"] == "scenery" and bsp in p.get("bsps", [])]
    for i, (tag, pos, kind) in enumerate(pl_rows(map_dir, bsp)):
        if kind in (0, 6, 7) and any(p["model_tag"] == tag and math.dist(p["pos"], pos) < 0.02 for p in keep_out):
            out.append(i)
    return ",".join(map(str, out)) or "-"


def walk_args(pos, yaw):
    fx, fy = math.cos(yaw), math.sin(yaw)
    return [*map(str, pos), str(pos[0] - 3 * fx), str(pos[1] - 3 * fy), str(pos[0] + 3 * fx), str(pos[1] + 3 * fy)]


def lanes(assets: Path):
    """[(lane id, map, bsp, args for the probe)]"""
    out = []
    a10 = assets / "a10"
    if (a10 / "placements.json").is_file() and (a10 / "campaign/inventory.json").is_file():
        placements = json.loads((a10 / "placements.json").read_text(encoding="utf-8"))
        hatch = [p for p in placements if p.get("name") == A10_HATCH_NAME and p["kind"] == "machine"]
        for p in hatch:
            for bsp in p["bsps"]:
                if (a10 / "bsp" / f"{bsp}.dcm").is_file():
                    out.append((f"a10 hatch {A10_HATCH_NAME}", "a10", bsp, ["walk", hidden_rows(a10, bsp, placements), *walk_args(p["pos"], p["rot"][0])]))
        inv = json.loads((a10 / "campaign/inventory.json").read_text(encoding="utf-8"))
        palette = inv["machine palette"]
        for i, m in enumerate(inv["machines"]):
            if "jeff" not in json.dumps(palette[m["type"]]):
                continue
            for bsp in sorted(p.stem for p in (a10 / "bsp").glob("*.pl")):
                if (a10 / "bsp" / f"{bsp}.dcm").is_file() and any(k == 5 and math.dist(pos, m["position"]) < 0.01 for _, pos, k in pl_rows(a10, bsp)):
                    out.append((f"a10 tube machine {i}", "a10", bsp, ["walk", hidden_rows(a10, bsp, placements), *walk_args(m["position"], m["rotation"][0])]))
    for name, scenery, door in DOORS:
        pj = assets / name / "placements.json"
        if not pj.is_file():
            continue
        by_id = {p["id"]: p for p in json.loads(pj.read_text(encoding="utf-8"))}
        ps, pd = by_id.get(f"scenery:{scenery}"), by_id.get(f"machine:{door}")
        if not ps or not pd:
            out.append((f"{name} door {scenery}/{door}", name, "-", ["missing"]))
            continue
        for bsp in ps["bsps"]:
            out.append((f"{name} door {scenery}/{door}", name, bsp, ["walk", "-", *walk_args(pd["pos"], pd["rot"][0])]))
    for name, bsp, x, y in FALLS:
        if (assets / name / "bsp" / f"{bsp}.dcc").is_file():
            out.append((f"{bsp} fall {x:g},{y:g}", name, bsp, ["fall", "-", str(x), str(y)]))
    return out


def run_lane(exe: Path, assets: Path, lane):
    lid, name, bsp, args = lane
    row = {"lane": lid, "map": name, "bsp": bsp}
    if args == ["missing"]:
        row["status"] = "no placement"
        return row
    r = subprocess.run([str(exe), args[0], str(assets / name), bsp, args[1], *args[2:]], capture_output=True, text=True, creationflags=NO_WINDOW, timeout=300)
    lines = [l for l in r.stdout.splitlines() if l.startswith("LANE ")]
    if r.returncode or not lines:
        row["status"] = f"probe rc {r.returncode}"
        return row
    if args[0] == "fall":
        row["status"] = "STANDS" if " STANDS " in lines[0] else "FALL" if " FELL " in lines[0] else "NOFLOOR"
        row["detail"] = [lines[0]]
        return row
    flags, ends = "", []
    for l in lines:
        flags += "P" if l.rstrip().endswith("PASS") else "B"
        ends.append(l)
    row["status"] = flags
    row["detail"] = ends
    return row


def end_of(line: str):
    parts = line.split("end ")
    return tuple(float(v) for v in parts[1].split()[:3]) if len(parts) > 1 else None


def compare(old, new):
    """([(lane id, bsp, verdict)], failures); verdict `identical`, `positions differ (max N mm)`, `PASS/BLOCK FLIP a -> b` or `ERROR` (a probe that did not run is a failure, never `identical`)."""
    key = lambda r: (r["lane"], r["bsp"])
    before = {key(r): r for r in old}
    flips, rows = 0, []
    for r in new:
        o = before.get(key(r))
        if not VALID_STATUS.match(r['status']) or (o and not VALID_STATUS.match(o['status'])):
            flips += 1
            rows.append((r['lane'], r['bsp'], f"ERROR: probe did not run ({o['status'] if o else '-'} -> {r['status']})"))
            continue
        if not o:
            rows.append((r["lane"], r["bsp"], "new lane"))
            continue
        if o["status"] != r["status"]:
            flips += 1
            rows.append((r["lane"], r["bsp"], f"PASS/BLOCK FLIP {o['status']} -> {r['status']}"))
            continue
        worst = 0.0
        for a, b in zip(o.get("detail", []), r.get("detail", [])):
            ea, eb = end_of(a), end_of(b)
            if ea and eb:
                worst = max(worst, max(abs(x - y) for x, y in zip(ea, eb)))
        rows.append((r["lane"], r["bsp"], "identical" if worst <= POS_TOL else f"positions differ (max {worst * 1000:.1f} mm)"))
    for k in before:
        if k not in {key(r) for r in new}:
            rows.append((k[0], k[1], "lane missing now"))
            flips += 1
    return rows, flips


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--src", default=str(ROOT), help="tree whose src/ is compiled (default: this tree)")
    ap.add_argument("--assets", default=None, help="assets_build folder (default: <root>/assets_build)")
    ap.add_argument("--out", help="save the table as JSON")
    ap.add_argument("--compare", help="saved JSON to compare this run against")
    ap.add_argument("--jobs", type=int, default=4)
    args = ap.parse_args(argv)
    assets = Path(args.assets) if args.assets else ROOT / "assets_build"
    if not (assets / "a10").is_dir():
        print(f"lane_walk_table: no baked assets at {assets}")
        return 2
    with tempfile.TemporaryDirectory() as tmp:
        exe = build_probe(Path(args.src), Path(tmp))
        todo = lanes(assets)
        with ThreadPoolExecutor(args.jobs) as pool:
            rows = list(pool.map(lambda l: run_lane(exe, assets, l), todo))
    print(f"{'lane':34} {'bsp':16} result (P = walked through, B = blocked; offsets -0.4 .. +0.4)")
    for r in rows:
        print(f"{r['lane']:34} {r['bsp']:16} {r['status']}")
    broken = [r for r in rows if not VALID_STATUS.match(r['status'])]
    if args.out:
        Path(args.out).write_text(json.dumps(rows, indent=1) + "\n", encoding="utf-8", newline="\n")
    if args.compare:
        old = json.loads(Path(args.compare).read_text(encoding="utf-8"))
        verdicts, flips = compare(old, rows)
        print("\nbefore / after:")
        for lid, bsp, v in verdicts:
            print(f"{lid:34} {bsp:16} {v}")
        print(f"\n{flips} pass / block flip(s) or error(s) in {len(verdicts)} lanes")
        return 1 if flips else 0
    if broken:
        print(f"\n{len(broken)} lane(s) did not run")
    return 1 if broken else 0


if __name__ == "__main__":
    sys.exit(main())
