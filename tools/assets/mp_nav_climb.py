#!/usr/bin/env python3
"""S0 (JUMP plan 2026-11-09, host only, writes only into --work): which ISLAND nodes of a baked MP nav can OpenCE's biped mover WALK to?

  python tools/assets/mp_nav_climb.py --exe <climb_probe> [--assets <assets_build>] [--work <dir>] [map ...]
  <climb_probe> = tests/mp_nav_climb_probe.c built as its header says (src/bipmove.c through src/actor_mover.c, a stateless amove_probe_reach per leg).

Island = a node the biggest strongly connected piece's forward reach does not contain (mp_nav_verify ISLAND). For each island node the (up to) 4 nearest walkable nodes within 8 wu are
tried as take-off points; the node is CLIMBABLE when the mover walks any of them straight to it. Per map: the island count, how many the mover climbs (the baker's NAV_RISE / STEP_UP
refuse them: S1 = widen the walk test), and the rest by the rise they need (a jump of <= 0.6 wu: S2). Writes pairs.txt and result.txt in --work; nothing else."""
import subprocess
import sys
from collections import Counter
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import mp_nav_bake as nb  # noqa: E402
import mp_nav_verify as nv  # noqa: E402

BINS = ((0.0, 0.3), (0.3, 0.6), (0.6, 0.8), (0.8, 1.4), (1.4, 2.0), (2.0, 99.0))


def island_pairs(nodes, out, per_node=4, reach_xy=8.0):
    comp, ncomp = nb.components(out)
    sizes = Counter(comp)
    big = max(sizes, key=sizes.get)
    rep = next(v for v in range(len(nodes)) if comp[v] == big)
    fwd = nb.reach(out, rep)
    pairs = []
    for v in range(len(nodes)):
        if v in fwd:
            continue
        x, y, z = nodes[v]
        near = sorted((((nodes[m][0] - x) ** 2 + (nodes[m][1] - y) ** 2, m) for m in fwd if (nodes[m][0] - x) ** 2 + (nodes[m][1] - y) ** 2 <= reach_xy ** 2 and abs(nodes[m][2] - z) <= 3.0))
        for _d, m in near[:per_node]:
            pairs.append((v, m))
    return pairs, len(nodes) - len(fwd)


def run_map(exe, root, name, work):
    dcc, _game, mpnav = nb.map_paths(name, root)
    dcm = dcc.with_suffix(".dcm")
    nodes, out = nb.unpack(Path(mpnav).read_bytes())
    pairs, islands = island_pairs(nodes, out)
    wd = Path(work) / name
    wd.mkdir(parents=True, exist_ok=True)
    (wd / "pairs.txt").write_text("".join(f"{nodes[m][0]:.3f} {nodes[m][1]:.3f} {nodes[m][2]:.3f} {nodes[v][0]:.3f} {nodes[v][1]:.3f} {nodes[v][2]:.3f}\n" for v, m in pairs))
    run = subprocess.run([str(exe), str(dcc), str(dcm), str(wd / "pairs.txt")], capture_output=True, text=True, timeout=1800)
    (wd / "result.txt").write_text(run.stdout + run.stderr)
    if run.returncode:
        return name, len(nodes), islands, None, run.stderr.strip()[:80]
    lines = [ln for ln in run.stdout.splitlines() if ln.startswith(("CLIMB", "NO"))]
    ok_nodes = {pairs[i][0] for i, ln in enumerate(lines) if ln.startswith("CLIMB")}
    tried = {v for v, _m in pairs}
    rise = Counter()
    for v in sorted(tried - ok_nodes):
        best = min(abs(nodes[v][2] - nodes[m][2]) for vv, m in pairs if vv == v)
        for lo, hi in BINS:
            if lo <= best < hi:
                rise[f"{lo:.1f}-{hi:.1f}" if hi < 99 else f">{lo:.1f}"] += 1
                break
    return name, len(nodes), islands, (len(tried), len(ok_nodes), dict(rise), islands - len(tried)), ""


def main(argv):
    args = list(argv)
    exe = root = work = None
    for flag in ("--exe", "--assets", "--work"):
        if flag in args:
            i = args.index(flag)
            val = Path(args[i + 1])
            del args[i:i + 2]
            if flag == "--exe":
                exe = val
            elif flag == "--assets":
                root = val
            else:
                work = val
    if exe is None:
        print(__doc__)
        return 2
    root = root or Path(__file__).resolve().parents[2] / "assets_build"
    work = work or Path("mp_nav_climb_work")
    for m in args or list(nv.MP_MAPS):
        name, nn, islands, got, why = run_map(exe, root, m, work)
        if got is None:
            print(f"{name:15} {nn:4} nodes, {islands:3} islands: probe failed: {why}")
        else:
            tried, ok, rise, no_takeoff = got
            print(f"{name:15} {nn:4} nodes, {islands:3} islands: mover climbs {ok:3} of {tried:3} tried ({no_takeoff} have no walkable node within 8 wu); the rest need a rise of {rise}", flush=True)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
