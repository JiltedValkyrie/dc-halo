#!/usr/bin/env python3
"""FIREFIGHT BSP arenas (69 ARENA A1; Halo: DCE DEPARTURE, no OpenCE counterpart): bakes src/firefight_arenas.h.

The arenas are pieces of real levels (the lead's pick, 2026-10-25, from tools/assets/arena_census.py's census): a host map, one BSP, a
centre and a barrier radius. For each this finds, against the level's own collision BSP (bsp/<name>.dcc, the tree collision.c
walks: point_solid below), the points the run needs:
  starts    4 player starts nearest the centre, 1.5 wu apart (x, y, z, yaw facing the centre's open side: +x if none)
  ring      FF_RING_ITEMS weapon / ammo spots, each the valid point nearest its ideal place on ff_ring_pos's circles round start 0
  spawns    FFAR_SPAWNS enemy spots, spread (farthest point sampling) at least FFAR_SPAWN_MIN from start 0, out of the start's sight
            where possible (a vision ray against the collision)
  vehicles  FFAR_VEHICLES spots on Warthog ground (open sky, gentle: the floor within 1.5 wu varies under 0.6 wu), >= 6 wu from
            the starts, >= 10 wu apart (yaw towards the centre)
  drive     FFAR_DRIVE positions on Warthog ground, >= 3 wu clear of walls, spread (stable order: the sampling order)
A point is valid when: the collision has a floor within 3 wu under the hint (the render census' top floor), the floor's 3 x 3 patch
at 0.4 wu varies under 0.3 wu (standable), the body column 0.05 .. 0.75 wu over it is empty with 0.4 wu of room round it, it lies
within radius - 1.5 of the centre, and it is joined to the start on foot (a flood fill over 1 wu cells, steps of 0.6 wu at most).
  python tools/assets/arena_bake.py            (writes src/firefight_arenas.h; --check only compares)"""
import argparse
import math
import struct
import sys
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT))
sys.path.insert(0, str(Path(__file__).resolve().parent))
from tools.mapeditor.formats import read_dcb  # noqa: E402
from arena_census import rasterise, CELL as RCELL  # noqa: E402

# (map id, arena, bsp, centre x, y, radius, name): FF_ARENA_PURGATORY 0, FF_ARENA_TERMINUS 1 (firefight.h)
ARENAS = [
    ("b30", 0, "b30a", -61.75, -13.75, 22.0, "b30a beach"),
    ("b30", 1, "b30a", 28.75, -15.75, 22.0, "b30a plateau"),
    ("c40", 0, "c40_a", 46.84, -42.34, 22.0, "c40_a canyon"),
    ("c40", 1, "c40_a", 162.84, -114.84, 22.0, "c40_a snow bowl"),
]
# The ARENA row's name of each and its index there (firefight.h FF_PICKS: 0 PURGATORY and 1 TERMINUS are the flat ones; her 2nd playtest, addendum 3 A: one name per real-level arena)
PICKS = {"b30a beach": (2, "LANDFALL"), "b30a plateau": (3, "HIGH GROUND"), "c40_a canyon": (4, "ICEFALL"), "c40_a snow bowl": (5, "WHITEOUT")}
STARTS, RING, SPAWNS, VEHICLES, DRIVE = 4, 20, 24, 6, 12
RING_INNER, RING_R = 12, 5.0          # firefight.h FF_RING_INNER, PURGATORY's ring_r (ff_ring_pos: the outer ring is ring_r + 1.6)
SPAWN_MIN = 10.0                      # firefight_waves.h FF_SPAWN_MIN_DIST
GRID = 1.0
NONE, LEAF = 0xFFFFFFFF, 0x80000000


class Coll:
    """collision.c's solid-leaf tree (DCCB v2-4): point_solid only."""
    def __init__(self, path):
        d = path.read_bytes()
        assert d[:4] == b"DCCB", path
        _, nn, pn = struct.unpack_from("<III", d, 4)
        self.nodes = np.frombuffer(d, "<u4", nn * 3, 16).reshape(nn, 3)
        off = 16 + ((nn * 12 + 15) & ~15)
        self.planes = np.frombuffer(d, "<f4", pn * 4, off).reshape(pn, 4).astype(np.float64)

    def solid(self, p):
        n = 0
        nodes, planes = self.nodes, self.planes
        while n != NONE and not (n & LEAF):
            plane, back, front = nodes[n]
            a, b, c, dd = planes[plane]
            n = int(front if a * p[0] + b * p[1] + c * p[2] - dd >= 0 else back)
        return n == NONE

    def floor(self, x, y, hint, below=3.0, above=1.0):
        """The floor z under (x, y) nearest under hint + above: the first empty -> solid step going down, refined to 1 cm."""
        z = hint + above
        if self.solid((x, y, z)):
            return None
        step = 0.1
        while z > hint - below:
            z2 = z - step
            if self.solid((x, y, z2)):
                lo, hi = z2, z
                for _ in range(4):
                    mid = (lo + hi) / 2
                    if self.solid((x, y, mid)):
                        lo = mid
                    else:
                        hi = mid
                return hi
            z = z2
        return None

    def ray_clear(self, a, b, step=0.25):
        d = math.dist(a, b)
        n = max(int(d / step), 1)
        for i in range(1, n):
            t = i / n
            if self.solid(tuple(a[k] + (b[k] - a[k]) * t for k in range(3))):
                return False
        return True


def standable(coll, x, y, z):
    zs = []
    for dx in (-0.4, 0.0, 0.4):
        for dy in (-0.4, 0.0, 0.4):
            f = coll.floor(x + dx, y + dy, z, below=0.8, above=0.5)
            if f is None:
                return False
            zs.append(f)
    if max(zs) - min(zs) > 0.3:
        return False
    for h in (0.05, 0.4, 0.75):
        if coll.solid((x, y, z + h)):
            return False
        for dx, dy in ((0.4, 0), (-0.4, 0), (0, 0.4), (0, -0.4)):
            if h > 0.2 and coll.solid((x + dx, y + dy, z + h)):
                return False
    return True


def gentle(coll, x, y, z):
    zs = []
    for a in range(8):
        for r in (0.75, 1.5):
            f = coll.floor(x + r * math.cos(a * math.pi / 4), y + r * math.sin(a * math.pi / 4), z, below=1.0, above=0.8)
            if f is None:
                return False
            zs.append(f)
    return max(zs) - min(zs) < 0.6


def wall_clear(coll, x, y, z, r):
    for a in range(12):
        if coll.solid((x + r * math.cos(a * math.pi / 6), y + r * math.sin(a * math.pi / 6), z + 0.6)):
            return False
    return True


def bake_arena(m, bsp, cx, cy, radius, ras, coll=None, hints_fn=None):
    coll = coll or Coll(ROOT / "assets_build" / "disc" / m / "bsp" / f"{bsp}.dcc")
    x0, y0, top, bottom, roofed = ras["x0"], ras["y0"], ras["top"], ras["bottom"], ras["roofed"]

    def hints(x, y):
        if hints_fn:
            return hints_fn(x, y)
        """The census' floors at (x, y): the lowest (the ground) and, when a deck lies 1.5 wu or more over it, the top (a bridge)."""
        i, j = int((x - x0) / RCELL), int((y - y0) / RCELL)
        if not (0 <= j < top.shape[0] and 0 <= i < top.shape[1]) or not np.isfinite(top[j, i]):
            return []
        lo = float(bottom[j, i]) if np.isfinite(bottom[j, i]) and bottom[j, i] < top[j, i] else float(top[j, i])
        return [lo] if top[j, i] - lo < 1.5 else [lo, float(top[j, i])]

    pts = {}   # (gi, gj, layer) -> (x, y, z, open sky over it)
    n = int(radius / GRID)
    for gj in range(-n, n + 1):
        for gi in range(-n, n + 1):
            x, y = cx + gi * GRID, cy + gj * GRID
            if math.hypot(x - cx, y - cy) > radius - 1.5:
                continue
            seen = []
            for layer, h in enumerate(hints(x, y)):
                z = coll.floor(x, y, h)
                if z is None or any(abs(z - q) < 1.0 for q in seen) or not standable(coll, x, y, z):
                    continue
                seen.append(z)
                roof = any(coll.solid((x, y, z + k)) for k in (1.5, 3.0, 6.0, 12.0))
                pts[(gi, gj, layer)] = (x, y, z, roof)
    # the start: the ground point nearest the centre; then everything joined to it on foot (a ramp up to a deck included)
    if not pts:
        raise SystemExit(f"{m}/{bsp} ({cx}, {cy}): no standable point")
    def component(start):
        comp, stack = {start}, [start]
        while stack:
            k = stack.pop()
            for d in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                for layer in (0, 1):
                    q = (k[0] + d[0], k[1] + d[1], layer)
                    if q in pts and q not in comp and abs(pts[q][2] - pts[k][2]) <= 0.6:
                        comp.add(q)
                        stack.append(q)
        return comp
    left, reach = set(pts), set()
    while left:   # the largest piece joined on foot is the arena (a pocket under a deck or a rock top is not)
        c = component(next(iter(left)))
        left -= c
        if len(c) > len(reach):
            reach = c
    seed = min(reach, key=lambda k: (k[0] * k[0] + k[1] * k[1], k[2]))
    good = [pts[k] for k in sorted(reach)]
    s0 = pts[seed]

    starts = [s0]
    for p in sorted(good, key=lambda p: math.hypot(p[0] - s0[0], p[1] - s0[1])):
        if len(starts) >= STARTS:
            break
        if all(math.hypot(p[0] - q[0], p[1] - q[1]) >= 1.5 for q in starts):
            starts.append(p)
    # the yaw: towards the most open direction (the farthest valid point within 8 wu, by angle)
    best_a, best_d = 0.0, -1.0
    for a in range(16):
        ang = a * math.pi / 8
        d = 0.0
        while d < 12.0 and any((round((s0[0] + (d + 1) * math.cos(ang) - cx) / GRID), round((s0[1] + (d + 1) * math.sin(ang) - cy) / GRID), layer) in reach for layer in (0, 1)):
            d += 1.0
        if d > best_d:
            best_a, best_d = ang, d
    yaw = best_a

    ring, used = [], set()
    for i in range(RING):
        outer = i >= RING_INNER
        k = i - RING_INNER if outer else i
        count = RING - RING_INNER if outer else RING_INNER
        r = RING_R + 1.6 if outer else RING_R
        a = yaw + 2 * math.pi * (k + (0.5 if outer else 0.0)) / count
        want = (s0[0] + r * math.cos(a), s0[1] + r * math.sin(a))
        cand = sorted((p for p in good if (round(p[0], 2), round(p[1], 2)) not in used),
                      key=lambda p: math.hypot(p[0] - want[0], p[1] - want[1]))
        p = cand[0]
        used.add((round(p[0], 2), round(p[1], 2)))
        ring.append(p)

    eye0 = (s0[0], s0[1], s0[2] + 0.6)
    far = [p for p in good if math.hypot(p[0] - s0[0], p[1] - s0[1]) >= SPAWN_MIN]
    hidden = [p for p in far if not coll.ray_clear(eye0, (p[0], p[1], p[2] + 0.6))]
    pool = hidden if len(hidden) >= SPAWNS else far
    spawns = []
    if pool:
        spawns.append(max(pool, key=lambda p: math.hypot(p[0] - s0[0], p[1] - s0[1])))
        while len(spawns) < SPAWNS and len(spawns) < len(pool):
            spawns.append(max(pool, key=lambda p: min(math.hypot(p[0] - q[0], p[1] - q[1]) for q in spawns)))

    hog = [p for p in good if not p[3] and gentle(coll, p[0], p[1], p[2])]
    veh = []
    for p in sorted(hog, key=lambda p: -min(math.hypot(p[0] - q[0], p[1] - q[1]) for q in starts)):
        if len(veh) >= VEHICLES:
            break
        if min(math.hypot(p[0] - q[0], p[1] - q[1]) for q in starts) >= 6.0 and all(math.hypot(p[0] - q[0], p[1] - q[1]) >= 10.0 for q in veh) and wall_clear(coll, p[0], p[1], p[2], 1.8):
            veh.append(p)
    roomy = [p for p in hog if wall_clear(coll, p[0], p[1], p[2], 3.0)]
    drive = []
    if roomy:
        drive.append(min(roomy, key=lambda p: math.hypot(p[0] - cx, p[1] - cy)))
        while len(drive) < DRIVE and len(drive) < len(roomy):
            drive.append(max(roomy, key=lambda p: min(math.hypot(p[0] - q[0], p[1] - q[1]) for q in drive)))
    return dict(starts=starts, yaw=yaw, ring=ring, spawns=spawns, vehicles=veh, drive=drive, valid=len(good), hog=len(hog),
                hidden=len(hidden), z=s0[2], decks=sum(1 for k in reach if k[2] == 1), grid=GRID)


def f(v):
    return f"{v:.3f}f"


def emit(results, picks=None):
    picks = PICKS if picks is None else picks
    out = ["/* GENERATED by tools/assets/arena_bake.py from the staged collision BSPs: do not edit (tests/test_firefight_arena.py checks it is current).",
           " * FIREFIGHT's BSP arenas (69 ARENA; Halo: DCE DEPARTURE, no OpenCE counterpart): pieces of real levels, see docs/plans/FIREFIGHT.md \"BSP arenas\". */",
           "#ifndef DCE_FIREFIGHT_ARENAS_H", "#define DCE_FIREFIGHT_ARENAS_H", "", '#include "firefight.h"', "",
           "static const ff_bsp_arena_t ff_bsp_arenas[] = {"]
    for (m, arena, bsp, cx, cy, radius, label), r in results:
        def rows(points, n, four=False, yaw_to=None):
            s = []
            for p in points[:n]:
                if four:
                    y = math.atan2(cy - p[1], cx - p[0]) if yaw_to else r["yaw"]
                    s.append(f"{{ {f(p[0])}, {f(p[1])}, {f(p[2])}, {f(y)} }}")
                else:
                    s.append(f"{{ {f(p[0])}, {f(p[1])}, {f(p[2])} }}")
            return "{ " + ", ".join(s) + " }" if s else "{ { 0 } }"
        out.append(f"    {{   /* {label}: {r['valid']} standable {r['grid']:g} wu cells joined to the start, {r['hog']} on Warthog ground, {r['hidden']} spawn cells out of the start's sight */")
        out.append(f'        "{m}", {arena}, "{bsp}", {{ {f(cx)}, {f(cy)}, {f(r["z"])} }}, {f(radius)},')
        out.append(f"        {len(r['starts'][:STARTS])}, {len(r['ring'][:RING])}, {len(r['spawns'][:SPAWNS])}, {len(r['vehicles'][:VEHICLES])}, {len(r['drive'][:DRIVE])},")
        out.append(f"        {rows(r['starts'], STARTS, True)},")
        out.append(f"        {rows(r['ring'], RING)},")
        out.append(f"        {rows(r['spawns'], SPAWNS)},")
        out.append(f"        {rows(r['vehicles'], VEHICLES, True, True)},")
        out.append(f"        {rows(r['drive'], DRIVE)},")
        pick, pick_name = picks[label]
        out.append(f'        "{pick_name}", {pick},')
        out.append("    },")
    out += ["};", "#define FF_BSP_ARENA_COUNT (sizeof(ff_bsp_arenas) / sizeof(ff_bsp_arenas[0]))", "", "#endif", ""]
    return "\n".join(out)


def collision_hints(coll, z0, window=2.5, step=0.2):
    """H2 arenas: the floor at (x, y) read from the collision itself (the render census misses most Halo 2 floors, and a Halo 2 map stacks decks: Lockout's play
    area has floors every 2 wu). One layer: the floor nearest z0 (the starts' height) inside z0 +- window, found as an empty -> solid step going down the
    column; ramps join the levels through the flood fill's 0.6 wu steps."""
    cache = {}

    def hints(x, y):
        key = (round(x, 3), round(y, 3))
        if key not in cache:
            floors, z, prev = [], z0 + window + 3.0, None
            while z > z0 - window - 3.0:
                sol = coll.solid((x, y, z))
                if prev is False and sol:
                    lo, hi = z, z + step
                    for _ in range(4):
                        mid = (lo + hi) / 2
                        lo, hi = (mid, hi) if coll.solid((x, y, mid)) else (lo, mid)
                    floors.append(hi)
                prev = sol
                z -= step
            near = [f for f in floors if abs(f - z0) <= window]
            cache[key] = [min(near, key=lambda f: abs(f - z0))] if near else []
        return cache[key]
    return hints


H2_RADIUS = 22.0
H2_GRID = 0.5
# WAR GAMES (Halo: DCE departure, docs/plans/H2B_WAR_GAMES.md): the Halo 2 arenas baked into src/firefight_arenas.h beside the Halo CE ones. short name -> (host map ids that
# offer it, its ARENA row pick (firefight.h FF_PICK_H2 ..), the row's name). The converted files are read from assets_build/h2/<short> (convert_h2bsp.py --out), the same
# folder tools/assets/build_map.py stages from; without that folder the table keeps its committed Halo 2 rows (see main).
H2_ARENAS = {"lockout": (("c40", "b30"), 12, "LOCKOUT"), "zanzibar": (("c40", "b30"), 13, "ZANZIBAR"), "midship": (("c40", "b30"), 14, "MIDSHIP"), "cyclotron": (("c40", "b30"), 15, "IVORY TOWER")}
H2_SRC = ROOT / "assets_build" / "h2"


def bake_h2(directory, short, hosts, pick, name):
    """One Halo 2 arena, baked for each host: [(row, result)] and the picks table for emit(). `directory` holds <short>.dcc and <short>.h2b.json (convert_h2bsp.py). The centre is the
    mean of the scenario's player starts (the json's `centre`), the radius the CE arenas' 22 wu; floors come from the collision (collision_hints), on a 0.5 wu grid."""
    import json
    global GRID
    meta = json.loads((Path(directory) / f"{short}.h2b.json").read_text())
    cx, cy = meta["centre"]
    ras = dict(x0=0.0, y0=0.0, top=np.zeros((1, 1)), bottom=np.zeros((1, 1)), roofed=None)   # unused: the collision gives the floors
    coll = Coll(Path(directory) / f"{short}.dcc")
    label = f"{short} (Halo 2)"
    GRID, saved = H2_GRID, GRID   # Halo 2 walkways are narrow: half the cell of the Halo CE arenas
    try:
        results = [((host, 0, short, cx, cy, H2_RADIUS, label), bake_arena(host, short, cx, cy, H2_RADIUS, ras, coll, collision_hints(coll, meta["start_z"]))) for host in hosts]
    finally:
        GRID = saved
    return results, {label: (pick, name)}


def h2_rows(directory, hosts, pick):
    """Every <short>.h2b.json of `directory` baked for `hosts`, picks counting up from `pick` (the --h2 command line)."""
    results, picks = [], {}
    for jf in sorted(Path(directory).glob("*.h2b.json")):
        short = jf.name[:-len(".h2b.json")]
        r, p = bake_h2(directory, short, hosts, pick, short.upper())
        results += r
        picks.update(p)
        pick += 1
    return results, picks


def strip_h2(text):
    """The table text without its Halo 2 rows (a row's comment names `(Halo 2)`): what a machine without assets_build/h2 can regenerate and compare."""
    import re
    return re.sub(r"    \{   /\* [a-z0-9_]+ \(Halo 2\):.*?\n    \},\n", "", text, flags=re.S)


def main(argv=None):
    ap = argparse.ArgumentParser()
    ap.add_argument("--h2", help="a folder of convert_h2bsp.py output: bake the Halo 2 arenas in it to --out only (never src/firefight_arenas.h; the table takes them from assets_build/h2)")
    ap.add_argument("--h2-hosts", default="c40", help="with --h2: host map ids the arenas are baked for, comma separated")
    ap.add_argument("--h2-pick", type=int, default=12, help="with --h2: the ARENA row index of the first Halo 2 arena (firefight.h FF_PICKS)")
    ap.add_argument("--h2-src", default=str(H2_SRC), help="the converted Halo 2 folders the table's Halo 2 rows are baked from (default assets_build/h2)")
    ap.add_argument("--check", action="store_true")
    ap.add_argument("--out", default=str(ROOT / "src" / "firefight_arenas.h"))
    a = ap.parse_args(argv)
    if a.h2:
        if a.out == str(ROOT / "src" / "firefight_arenas.h"):
            raise SystemExit("--h2 needs an --out of its own: the table in src/firefight_arenas.h takes its Halo 2 rows from assets_build/h2")
        results, picks = h2_rows(a.h2, a.h2_hosts.split(","), a.h2_pick)
        for (row, r) in results:
            print(f"{row[0]} {row[2]}: start ({r['starts'][0][0]:.2f}, {r['starts'][0][1]:.2f}, {r['z']:.2f}), {r['valid']} cells, ring {len(r['ring'])}, spawns {len(r['spawns'])} "
                  f"({r['hidden']} hidden), decks {r['decks']}, vehicles {len(r['vehicles'])}, drive {len(r['drive'])}")
        Path(a.out).write_text(emit(results, picks), encoding="utf-8", newline="\n")
        print("wrote", a.out)
        return 0
    cache, results = {}, []
    for row in ARENAS:
        m, arena, bsp, cx, cy, radius, label = row
        if (m, bsp) not in cache:
            cache[(m, bsp)] = rasterise(read_dcb(ROOT / "assets_build" / "disc" / m / "bsp" / f"{bsp}.dcb"))
        r = bake_arena(m, bsp, cx, cy, radius, cache[(m, bsp)])
        print(f"{label}: start ({r['starts'][0][0]:.2f}, {r['starts'][0][1]:.2f}, {r['z']:.2f}), {r['valid']} cells, ring {len(r['ring'])}, spawns {len(r['spawns'])} "
              f"({r['hidden']} hidden), decks {r['decks']}, vehicles {len(r['vehicles'])}, drive {len(r['drive'])}")
        results.append((row, r))
    picks, have_h2 = dict(PICKS), True
    for short, (hosts, pick, name) in H2_ARENAS.items():
        folder = Path(a.h2_src) / short
        if not (folder / f"{short}.dcc").exists():
            have_h2 = False
            print(f"{short} (Halo 2): no {folder}: its rows are left as they are")
            continue
        r, p = bake_h2(folder, short, hosts, pick, name)
        for (row, res) in r:
            print(f"{row[2]} on {row[0]} (Halo 2): start ({res['starts'][0][0]:.2f}, {res['starts'][0][1]:.2f}, {res['z']:.2f}), {res['valid']} cells, ring {len(res['ring'])}, spawns {len(res['spawns'])} "
                  f"({res['hidden']} hidden), vehicles {len(res['vehicles'])}, drive {len(res['drive'])}")
        results += r
        picks.update(p)
    text = emit(results, picks)
    path = Path(a.out)
    committed = path.read_text(encoding="utf-8") if path.exists() else None
    if a.check:
        same = committed is not None and (committed == text if have_h2 else strip_h2(committed) == text)   # no Halo 2 files here: compare the Halo CE part alone
        print("current" if same else "STALE")
        return 0 if same else 1
    if not have_h2 and committed and committed != strip_h2(committed):
        raise SystemExit("the table holds Halo 2 rows and assets_build/h2 is missing: convert them (tools/assets/convert_h2bsp.py <map> --out assets_build/h2/<name>) or pass --h2-src")
    path.write_text(text, encoding="utf-8", newline="\n")
    print("wrote", path)
    return 0


if __name__ == "__main__":
    sys.exit(main())
