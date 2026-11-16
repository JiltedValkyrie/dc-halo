#!/usr/bin/env python3
"""FIREFIGHT BSP arenas (69 ARENA A1; Halo: DCE DEPARTURE, no OpenCE counterpart): bakes src/firefight_arenas.h.

The arenas are pieces of real levels (the lead's pick, 2026-10-25, from tools/assets/arena_census.py's census): a host map, one BSP, a
centre and a barrier radius. For each this finds, against the level's own collision BSP (bsp/<name>.dcc, the tree collision.c
walks: point_solid below), the points the run needs:
  starts    4 player starts nearest the centre, 1.5 wu apart (x, y, z, yaw facing the centre's open side: +x if none)
  ring      FF_RING_ITEMS weapon / ammo spots, each the valid point nearest its ideal place on ff_ring_pos's circles round start 0
  spawns    FFAR_SPAWNS enemy spots, spread (farthest point sampling) at least the arena's spawn minimum from start 0, out of the
            start's sight where possible (a vision ray against the collision)
  vehicles  FFAR_VEHICLES spots on Warthog ground (open sky, gentle: the floor within 1.5 wu varies under 0.6 wu), >= 6 wu from
            the starts, >= 10 wu apart (yaw towards the centre)
  drive     FFAR_DRIVE positions on Warthog ground, >= 3 wu clear of walls, spread (stable order: the sampling order)
A point is valid when: the collision has a floor within 3 wu under the hint (the render census' top floor), the floor's 3 x 3 patch
at 0.4 wu varies under 0.3 wu (standable), the body column 0.05 .. 0.75 wu over it is empty with 0.4 wu of room round it, it lies
within radius - 1.5 of the centre, and it is joined to the start on foot (a flood fill over 1 wu cells, steps of 0.6 wu at most).

OUTPOST M2 (her answer 2026-10-25: "Keep rooms. let there be multiple rooms for some maps. Arena can be a variety of sizes. Arena is
mostly useful for open maps where we want to contain players. If a map is really small already, no need to contain."). Each row is an
arena model:
  radius    any size; with the barrier the circle the barrier stands on, without it the reach of the play area (written as the
            farthest area cell from the centre + 1.5, so every spot lies inside it)
  barrier   1: open ground, the barrier contains the fight (the four free-play arenas, the exteriors); 0: the rooms' walls do
  floor     "raster": the render census' floors as hints (today's path, kept byte for byte for the barrier arenas); "coll": the
            collision BSP's own floors, followed cell to cell from the start's height (the interiors whose render floors fall short:
            b30b, c40_a3, d20_control, d40e, the census verify pass)
  area      barrier on + raster: the largest joined piece in the circle (today's rule). Otherwise the play area is the floor a flood
            fill reaches from the start, nearest cells first, through doors and halls (the machines' doors are not in the collision
            BSP), bounded by `cells` and by the circle (barrier on) or `reach` (barrier off), and within `zspan` of the start's floor
  near      the spawn minimum: 10 wu (FFSP_NEAR_WU) for the four existing arenas; a new piece gets 0.55 x the distance from the
            start within which 90 % of its cells lie, between 4 and 10 wu. The runtime scales ffsp_pick's distances by near / 10.
  ring_r    the weapon ring's inner radius: 5 wu (PURGATORY's) for the existing four; a new piece 5 x near / 10 (at least 2), so a
            small room's ring is a small ring, shrunk in 0.5 wu steps while a spot lands more than RING_FIT from its place (every ring
            spot is an area cell: none outside the area)
  ground_up how far over its reference the runtime's floor trace starts (level.c firefight_bsp_ground): 25 wu over the centre's
            floor for every barrier arena (today); a barrier-off piece starts over the nearest baked spot's floor (a room's roof is
            no floor), at the height that lands on the most cells' own floor
  nogo      the level's own kill volumes in the area (trigger volumes a small scenario script tests the players in and damages:
            c20's fall_killer*, b30's shafta_killer_trigger): the player dies in one as in the campaign; and the no-go cells over them
            (open air down into the volume, grown by one cell for the lip, src/firefight_nogo.h): the bots' picks keep off them and no
            start, ring spot or spawn is baked on one
  contract  the OUTPOST MISSIONS contract (docs/archive/outpost/OUTPOST_MISSIONS.md 2.1) the piece is baked for. A contract-only piece has no
            ARENA row pick (FF_PICK_CONTRACT): level_firefight_arenas and firefight_bsp_arena_find never offer it (M3 hosts them)
  seals     her request 2026-10-27 ("Since areas are removed from the map BSP add the bolthead sealed doors or the simple energy shield style
            perimeter the open area waves have to block the door off"): a FIREFIGHT run loads the level's scenery but none of its machines
            (level.c firefight_bsp_scenery), so every doorway of the BSP is an open hole, and the flood's 1 wu cells miss most of them. Each
            render portal with an area cluster on one side only (the cluster of an area cell: the collision leaf's, bsp/<name>.dcv DCLF, else
            the smallest cluster box), upright, door sized (SEAL_WIDTH_MAX x SEAL_HEIGHT_MAX), inside the barrier, its sill a step or a jump
            from area floor within SEAL_REACH, and crossed by no step between two area cells, gets a sealer (firefight.h ff_seal_t): the
            barrier's flat glow wall (2 triangles) over the portal's rectangle, solid as the barrier is. A row's `doors` (portal indices)
            asks for the level's own closed door there instead (the .pl's machine row on that portal, drawn in its bind pose; the same
            solid rectangle): at most SEAL_DOORS_MAX, each SEAL_DOOR_TRIS triangles at most. The Halo 2 war games (seal=False) are whole maps:
            nothing of them is cut away, their other floors stay open inside the barrier
  files     the free-play four are rows of src/firefight_arenas.h (resident: the ARENA row needs them with no disc read). The contract pieces are NOT resident: they are written to
            tools/assets/outpost_arenas/<map>.bin (src/firefight_arena_file.h: the image, one record a piece), staged as <map>/arenas.bin, and a run reads one piece into a heap block on
            entry and frees it on exit (docs/archive/campaign/RAM_DEGRADE_LADDER.md: ~1.2 KB a row plus the cells, in .rodata for the whole session otherwise)
  python tools/assets/arena_bake.py            (writes src/firefight_arenas.h and the .bin files; --check only compares; --assets DIR reads another
                                                 assets_build, e.g. a scratch tree's bake against the shared staging; --bin-out DIR writes the .bin files elsewhere)"""
import argparse
import heapq
import json
import math
import re
import struct
import sys
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT))
sys.path.insert(0, str(Path(__file__).resolve().parent))
from tools.mapeditor.formats import read_dcb, read_dcb_header  # noqa: E402
from arena_census import rasterise, CELL as RCELL  # noqa: E402

ASSETS = ROOT / "assets_build"


def float_dcb(path):
    """A staged disc .dcb, or its float twin assets_build/<map>/bsp/<bsp>.dcb when the disc copy is packed (#138 pack_bsp: 20 B vertices, version 8)."""
    path = Path(path)
    with open(path, "rb") as fh:
        packed = struct.unpack("<4xI", fh.read(8))[0] == 8
    return path.parents[3] / path.parents[1].name / "bsp" / path.name if packed else path


def row(m, arena, bsp, cx, cy, radius, label, name, pick, **kw):
    """One arena (see the docstring). The defaults are today's: barrier on, raster floors, near 10, ring 5, the trace from 25 wu up."""
    r = dict(map=m, arena=arena, bsp=bsp, cx=cx, cy=cy, radius=radius, label=label, name=name, pick=pick, barrier=1, floor="raster",
             flood=False, cz=None, cells=900, reach=None, zspan=8.0, near=10.0, ring_r=5.0, ground_up=25.0, contract=0, share_min=None)
    r.update(kw)
    return r


PICK_CONTRACT = 0xFF   # firefight.h FF_PICK_CONTRACT: no ARENA row (OUTPOST M2: a contract's piece, M3 hosts it)
AUTO = None            # near / ring_r / ground_up worked out by the bake (new pieces)
# The ARENA row's name of each and its index there (firefight.h FF_PICKS: 0 PURGATORY and 1 TERMINUS are the flat ones; her 2nd playtest, addendum 3 A: one name per real-level arena).
# (map id, arena, bsp, centre x, y, radius, label): FF_ARENA_PURGATORY 0, FF_ARENA_TERMINUS 1 (firefight.h): the rules of the base arena
# DOCK SHIELD (tester report b8, OUTPOST contract 2 LIFEBOAT BAY: "the lifepod docks are open to space, the allies fell off and the enemies got stuck"): a hand-placed energy shield (an
# ff_seal_t, solid to the player, the allies, the enemies and every shot, drawn as the other sealers) across the one corridor into the west dock block (probe: x -96..-87, y 36..44, floor
# 2.04; its only connection to the rest of the bay is the corridor x -89..-88 north of y 44), and no spawn spot behind it, so nobody is shut in. portal SEAL_NO_PORTAL: it shuts no BSP portal
# (the loader wants a non-negative id; ai_portal_blocked only compares it).
SEAL_NO_PORTAL = 32767
LIFEPOD_DOCKS = dict(c=(-88.5, 44.5), n=(0.0, 1.0), half=1.6, z0=1.5, z1=5.5, keep_out=(-97.0, 34.0, -86.0, 44.5))   # keep_out: x0, y0, x1, y1 of the shut-off block
# POD BAY SHIELDS (her report 2026-11-14, #343: "the lifepod airlocks are wide open to space and the bots get stuck there"; DEPARTURE as the dock shield, no OpenCE counterpart): the three pod channels (lifepod devices 217-219 at x -69.2 / -66.7 / -64.0, y 39.4)
# open onto the corridor at y 38.5 (probe of a10e.dcc at z 2.6: open x -70.0..-68.25, -67.5..-65.5, -64.75..-63.0; the walls between them end at y 37.75) and run north to the launch doors at y 43. No render portal stands on a mouth, so these are hand-placed glow walls
# like LIFEPOD_DOCKS (portal SEAL_NO_PORTAL: solid to bodies, shots and vehicles by ff_seal_trace, no lane ends behind one by ffsr_sweep). 0 KB VRAM (the barrier glow), 32 B each in the piece file.
# nogo_rect: the channel's no-go cells (firefight_nogo.h bits, no kill volume): the bots' move and cover picks keep out of them, so no bot walks into a channel and pushes on the shield (x0, y0, x1, y1 whole wu; the bots' height gate is the shield's z0 .. z1).
POD_BAY_SHIELDS = [dict(c=(cx, 38.5), n=(0.0, 1.0), half=hw, z0=1.5, z1=5.5, keep_out=(cx - 1.2, 38.6, cx + 1.2, 43.2), nogo_rect=nr)
                   for cx, hw, nr in ((-69.15, 0.95, (-70, 39, -68, 43)), (-66.5, 1.1, (-67, 39, -65, 43)), (-63.9, 0.95, (-65, 39, -63, 43)))]
# PIT SHIELD (her report 2026-10-29, OUTPOST contract 3 CRASH SITE: "I still fall down a tiny waterfall area and get stuck"; debug POS 9.37 -74.01 56.69): the river bed west of the landing zone is a pocket
# whose floor (55.3 .. 56.9) lies 1.0 .. 2.6 wu under the bank (57.9 and over). The slope up is under the ledge recovery's ORC_DROP_WU (outpost_recover.h, 2 wu: a drop of 1.5 is a step by its test), so
# nothing fetched her out. Her spot is 21.5 wu from the centre (the pocket starts 18.9), inside the barrier circle (22 wu) and out of the baked area (its west edge is about x 13.3): a hand-placed shield
# across the bank at x 12.4 (y -80 .. -69, floor 54 .. 62) so it cannot be entered (level.c ffsr_sweep honours it, so no enemy lane ends in the pocket); nothing is baked behind it (the keep-out box drops any spot there, there are none).
PIT_SHIELD = dict(c=(12.4, -74.5), n=(1.0, 0.0), half=5.5, z0=54.0, z1=62.0, keep_out=(-20.0, -90.0, 12.4, -60.0))
ARENAS = [
    row("b30", 0, "b30a", -61.75, -13.75, 22.0, "b30a beach", "BEACHHEAD", 2, contract=9),   # Lead 11-03: pick 2 BEACHHEAD (contract 9 keeps its place LANDFALL)
    row("b30", 1, "b30a", 28.75, -15.75, 22.0, "b30a plateau", "HIGH GROUND", 3, contract=10),
    row("c40", 0, "c40_a", 46.84, -42.34, 22.0, "c40_a canyon", "ICEFALL", 4, contract=20),
    row("c40", 1, "c40_a", 162.84, -114.84, 22.0, "c40_a snow bowl", "WHITEOUT", 5, contract=21),
]
# OUTPOST M2: the 19 new Halo CE pieces of the chain (docs/archive/outpost/OUTPOST_MISSIONS.md 2.1; spots: <scratch>/outpost_census docs/archive/feature/VEHICLES_CENSUS.md, the verify pass's corrected primary
# table: 22 moved to (175.8, -45.3), 24 widened to r 14, 26 moved to the engine_room trigger's centre). Contract-only: no ARENA row until M3. Exteriors keep the barrier
# (open ground), the rooms do without (their walls contain the fight); cz is the start floor's height (the census' z) for the coll floors and the room's seed.
NEW = dict(pick=PICK_CONTRACT, near=AUTO, ring_r=AUTO)
ROOM = dict(NEW, barrier=0, flood=True, ground_up=AUTO, cells=700, reach=26.0)
# A rooms piece whose floor goes on past the reach (the bake's open frontier check, bake_arena): the barrier stands on the flood's own circle, radius = the old reach + 1.5
# (THE STACKS: the library floor runs on 44 wu out; INDEX VAULT: the Index ledge ring 60 wu and more). Big, open floors: contained, as her rule says.
CUT = dict(ROOM, barrier=1)
ARENAS += [
    row("a10", 0, "a10b", -22.2, -1.6, 12.0, "a10b cafeteria", "MESS HALL", contract=1, cz=0.0, **ROOM),
    row("a10", 0, "a10e", -68.7, 33.7, 12.0, "a10e lifepod bay", "LIFEBOAT BAY", contract=2, cz=2.0, **dict(ROOM, reach=30.0, docks=[LIFEPOD_DOCKS] + POD_BAY_SHIELDS)),
    row("a30", 0, "a30_a", 24.0, -58.3, 22.0, "a30_a lz", "CRASH SITE", contract=3, **dict(NEW, docks=[PIT_SHIELD])),
    row("a30", 0, "a30_b", -523.9, 54.3, 22.0, "a30_b cliff", "THE CLIFFSIDE", contract=4, **NEW),
    row("a30", 0, "a30_b", -382.9, 174.1, 22.0, "a30_b rubble", "THE RUBBLE", contract=5, **NEW),
    row("a50", 0, "a50_exterior", 25.9, 20.4, 22.0, "a50 grav pad", "GRAV LIFT FIELD", contract=7, **NEW),
    row("a50", 0, "a50_hangar", 37.3, -40.1, 14.0, "a50 hangar", "SHUTTLE BAY", contract=8, cz=-26.8, **ROOM),
    row("b30", 0, "b30b", 13.9, -19.3, 12.0, "b30b shaft a control", "SECURITY CENTRE", contract=11, floor="coll", cz=-13.6, **ROOM),
    row("b40", 0, "b40_b", 260.7, -531.4, 22.0, "b40_b canyon", "BRIDGE CANYON", contract=12, **NEW),
    row("b40", 0, "b40_c", 272.3, -651.9, 22.0, "b40_c approach", "CONTROL ROOM APPROACH", contract=13, **NEW),
    row("c10", 0, "c10_exteriora", -131.4, -54.1, 22.0, "c10 swamp a", "THE SWAMP", contract=15, **NEW),
    row("c10", 0, "c10_exteriorb", -135.9, 64.7, 18.0, "c10 monitor yard", "THE FACILITY YARD", contract=16, **NEW),
    row("c20", 0, "c20_2", 78.5, -63.2, 27.5, "c20_2 floor 2", "THE STACKS", contract=17, cz=11.4, **CUT),
    row("c20", 0, "c20_4", 28.6, -7.1, 27.5, "c20_4 index chamber", "INDEX VAULT", contract=18, cz=43.4, **CUT),
    row("c40", 0, "c40_a3", 175.8, -45.3, 12.0, "c40_a3 pulse 3", "THE GENERATOR", contract=22, floor="coll", cz=32.1, **ROOM),
    row("d20", 0, "d20_hangar", -8.7, -61.5, 12.0, "d20 hangar", "SHUTTLE BAY, FLOODED", contract=23, cz=-82.3, **dict(ROOM, reach=30.0)),
    row("d20", 0, "d20_control", 17.7, -100.9, 14.0, "d20 control room", "THE CONTROL DECK", contract=24, floor="coll", cz=-73.8, **dict(ROOM, reach=30.0)),
    row("d40", 0, "d40e", -93.0, -1.3, 14.0, "d40e engine room", "ENGINE ROOM", contract=26, floor="coll", cz=2.7, **dict(ROOM, share_min=0.85)),
    row("d40", 0, "d40h", 1052.1, -3.8, 18.0, "d40h longsword", "THE LAST RUN", contract=27, **NEW),
]
STARTS, RING, SPAWNS, VEHICLES, DRIVE = 4, 20, 24, 6, 12
RING_INNER, RING_R = 12, 5.0          # firefight.h FF_RING_INNER, PURGATORY's ring_r (ff_ring_pos: the outer ring is ring_r + 1.6)
SPAWN_MIN = 10.0                      # firefight_waves.h FF_SPAWN_MIN_DIST (firefight_spawn.h FFSP_NEAR_WU)
NEAR_MIN, RING_MIN = 4.0, 2.0         # a new piece's spawn minimum and ring radius at the least
RING_FIT = 1.5                        # wu: a new piece's ring shrinks (0.5 wu steps) until every spot lies this near its place
NOGO_MAX = 2                          # firefight_nogo.h FFNG_BOXES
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

    def leaf(self, p):
        """The collision leaf at p (collision.c coll_point_leaf), -1 in solid."""
        n = 0
        nodes, planes = self.nodes, self.planes
        while n != NONE and not (n & LEAF):
            plane, back, front = nodes[n]
            a, b, c, dd = planes[plane]
            n = int(front if a * p[0] + b * p[1] + c * p[2] - dd >= 0 else back)
        return -1 if n == NONE else n & ~LEAF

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


def raster_hints(ras):
    if ras.get("hints_fn"):   # H2b: the floors come from the collision itself (collision_hints)
        return ras["hints_fn"]
    x0, y0, top, bottom = ras["x0"], ras["y0"], ras["top"], ras["bottom"]

    def hints(x, y):
        """The census' floors at (x, y): the lowest (the ground) and, when a deck lies 1.5 wu or more over it, the top (a bridge)."""
        i, j = int((x - x0) / RCELL), int((y - y0) / RCELL)
        if not (0 <= j < top.shape[0] and 0 <= i < top.shape[1]) or not np.isfinite(top[j, i]):
            return []
        lo = float(bottom[j, i]) if np.isfinite(bottom[j, i]) and bottom[j, i] < top[j, i] else float(top[j, i])
        return [lo] if top[j, i] - lo < 1.5 else [lo, float(top[j, i])]
    return hints


def circle_area(coll, cx, cy, radius, ras):
    """Today's area (barrier on, raster floors): every valid point in the circle, the largest piece joined on foot, the start nearest the centre."""
    hints = raster_hints(ras)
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
        raise SystemExit(f"({cx}, {cy}): no standable point")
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
    return pts, reach, seed


def flood_area(coll, r, ras):
    """The play area of a piece that is not today's circle: the floor a flood fill reaches from the start, nearest cells first (a heap on the distance from the
    start, ties by cell), through doors and halls, at most r['cells'] cells, within the circle (barrier on) or r['reach'] of the centre (barrier off), and within
    r['zspan'] of the start's floor. The floors: the render census' hints (raster) or the collision BSP's own, followed from the neighbour's height (coll). Also the open
    frontier: the joined standable cells the limit, zspan or budget left out (a barrier-off piece must have none: its walls, not the reach, close it in)."""
    cx, cy = r["cx"], r["cy"]
    hints = raster_hints(ras) if r["floor"] == "raster" else None
    limit = r["radius"] - 1.5 if r["barrier"] else r["reach"]
    cols, bad = {}, {}   # (gi, gj) -> [z of each kept layer] / [z refused]

    def candidates(x, y, z_from):
        if hints:
            out = [coll.floor(x, y, h) for h in hints(x, y)]
        elif z_from is None:
            out = [coll.floor(x, y, r["cz"], below=3.0, above=1.0)]
        else:
            out = [coll.floor(x, y, z_from, below=0.7, above=0.7)]
        return [z for z in out if z is not None]

    def take(gi, gj, z):
        """Keep the floor z of column (gi, gj) when it is standable; the layer index, or None."""
        if any(abs(z - q) < 1.0 for q in cols.get((gi, gj), [])) or any(abs(z - q) < 0.05 for q in bad.get((gi, gj), [])):
            return None
        x, y = cx + gi * GRID, cy + gj * GRID
        if not standable(coll, x, y, z):
            bad.setdefault((gi, gj), []).append(z)
            return None
        cols.setdefault((gi, gj), []).append(z)
        return len(cols[(gi, gj)]) - 1

    pts, seed = {}, None
    ring = sorted(((gi, gj) for gj in range(-3, 4) for gi in range(-3, 4)), key=lambda c: (c[0] * c[0] + c[1] * c[1], c))
    z_ref = r["cz"]
    for gi, gj in ring:   # the start: the standable floor nearest the centre (nearest the given height when there are two)
        x, y = cx + gi * GRID, cy + gj * GRID
        zs = candidates(x, y, None)
        if z_ref is not None:
            zs.sort(key=lambda z: abs(z - z_ref))
        for z in zs:
            layer = take(gi, gj, z)
            if layer is not None:
                roof = any(coll.solid((x, y, z + k)) for k in (1.5, 3.0, 6.0, 12.0))
                seed = (gi, gj, layer)
                pts[seed] = (x, y, z, roof)
                break
        if seed:
            break
    if not seed:
        raise SystemExit(f"{r['map']}/{r['bsp']} ({cx}, {cy}): no standable start")
    s0 = pts[seed]
    heap = [(0.0, seed)]
    done, cut = set(), set()   # cut: the joined standable floor the limit or zspan left out (the open frontier: 0 when walls close the area in)
    while heap and len(done) < r["cells"]:
        _, k = heapq.heappop(heap)
        if k in done:
            continue
        done.add(k)
        z0 = pts[k][2]
        for d in ((1, 0), (-1, 0), (0, 1), (0, -1)):
            gi, gj = k[0] + d[0], k[1] + d[1]
            x, y = cx + gi * GRID, cy + gj * GRID
            outside = math.hypot(x - cx, y - cy) > limit
            for z in candidates(x, y, z0):
                if abs(z - z0) > 0.6:
                    continue
                if outside or abs(z - s0[2]) > r["zspan"]:
                    if standable(coll, x, y, z):
                        cut.add((gi, gj, round(z, 1)))
                    continue
                q = next(((gi, gj, li) for li, zz in enumerate(cols.get((gi, gj), [])) if abs(zz - z) < 1.0), None)
                if q is None:
                    li = take(gi, gj, z)
                    if li is None:
                        continue
                    q = (gi, gj, li)
                    roof = any(coll.solid((x, y, z + kk)) for kk in (1.5, 3.0, 6.0, 12.0))
                    pts[q] = (x, y, cols[(gi, gj)][li], roof)
                if q not in done and abs(pts[q][2] - z0) <= 0.6:
                    heapq.heappush(heap, (math.hypot(x - s0[0], y - s0[1]), q))
    cut |= {(k[0], k[1], round(pts[k][2], 1)) for _, k in heap if k not in done}   # the budget's leftovers
    return pts, done, seed, len(cut)


def ring_place(good, s0, yaw, ring_r):
    """The weapon ring round the start: each spot the area cell nearest its place on ff_ring_pos's circles (ring_r, ring_r + 1.6); the worst distance from a place."""
    ring, used, ring_off = [], set(), 0.0
    for i in range(RING):
        outer = i >= RING_INNER
        k = i - RING_INNER if outer else i
        count = RING - RING_INNER if outer else RING_INNER
        r = ring_r + 1.6 if outer else ring_r
        a = yaw + 2 * math.pi * (k + (0.5 if outer else 0.0)) / count
        want = (s0[0] + r * math.cos(a), s0[1] + r * math.sin(a))
        cand = sorted((p for p in good if (round(p[0], 2), round(p[1], 2)) not in used),
                      key=lambda p: math.hypot(p[0] - want[0], p[1] - want[1]))
        p = cand[0]
        used.add((round(p[0], 2), round(p[1], 2)))
        ring.append(p)
        ring_off = max(ring_off, math.hypot(p[0] - want[0], p[1] - want[1]))
    return ring, ring_off


def place(coll, cx, cy, pts, reach, seed, spawn_min, ring_r, ring_fit=False, keep=None):
    """Everything the run places, from the area (reach: the keys of pts that are the arena; seed: the start's key; keep: the keys a spot may use, reach less the no-go
    cells; ring_fit: shrink the ring until it fits the area)."""
    good = [pts[k] for k in sorted(reach if keep is None else keep)]
    s0 = pts[seed]
    cols = {(k[0], k[1]) for k in reach}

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
        while d < 12.0 and (round((s0[0] + (d + 1) * math.cos(ang) - cx) / GRID), round((s0[1] + (d + 1) * math.sin(ang) - cy) / GRID)) in cols:
            d += 1.0
        if d > best_d:
            best_a, best_d = ang, d
    yaw = best_a

    if ring_fit:   # a new piece: the largest ring up to ring_r whose every spot lands within RING_FIT of its place, else ring_r (no ring spot outside the area either way)
        tries = []
        r = ring_r
        while r >= RING_MIN - 1e-9:
            ring, off = ring_place(good, s0, yaw, round(r, 1))
            tries.append((off, -r, ring, round(r, 1)))
            if off <= RING_FIT:
                break
            r -= 0.5
        off, _, ring, ring_r = next((t for t in tries if t[0] <= RING_FIT), tries[0])   # none fits (a start by a cliff): the scaled ring, each spot still an area cell
        ring_off = off
    else:
        ring, ring_off = ring_place(good, s0, yaw, ring_r)

    eye0 = (s0[0], s0[1], s0[2] + 0.6)
    far = [p for p in good if math.hypot(p[0] - s0[0], p[1] - s0[1]) >= spawn_min]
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
                hidden=len(hidden), far=len(far), z=s0[2], decks=sum(1 for k in reach if k[2] == 1), ring_off=ring_off, ring_r=ring_r)


def spawn_near(good, s0):
    """A new piece's spawn minimum: 0.55 x the distance from the start within which 90 % of the area lies (a whole 22 wu circle: 10 wu, today's), 4 .. 10 wu, to 0.1 wu."""
    d = sorted(math.hypot(p[0] - s0[0], p[1] - s0[1]) for p in good)
    d90 = d[min(len(d) - 1, int(0.9 * len(d)))]
    return max(NEAR_MIN, min(SPAWN_MIN, math.floor(5.5 * d90) / 10.0))


def first_down(coll, x, y, ztop, zbot, step=0.1):
    """What the runtime's down trace from ztop meets first at (x, y): the top of the first solid, None when the start is solid or nothing is there."""
    if coll.solid((x, y, ztop)):
        return None
    z = ztop
    while z > zbot:
        z2 = z - step
        if coll.solid((x, y, z2)):
            return z
        z = z2
    return None


def ground_ref(refs, x, y):
    """The runtime's height reference of a barrier-off piece (firefight.h ff_ground_ref): the floor of the nearest baked spot (the starts, the ring, the spawns, in that order;
    the first of equals), the values as the header prints them."""
    return min(refs, key=lambda p: (p[0] - x) * (p[0] - x) + (p[1] - y) * (p[1] - y))[2]


GROUND_SHARE_MIN = 0.9   # a new piece's floor trace must land on the cell's own floor for this share of the cells at least (the bake fails otherwise)


def pick_ground_up(coll, good, ref):
    """A new piece's floor trace: from ground_up over its reference (ref(x, y): the centre's floor with the barrier, the nearest baked spot's without), down 25 wu (level.c
    firefight_bsp_ground). The height over it that lands on the most cells' own floor (a 0.3 wu match; ties: the higher; at most 150 cells sampled): a room's roof is no floor,
    a ramp's top still is. The share of the sampled cells it lands right on."""
    sample = good[::max(1, len(good) // 150)]
    best = None
    for up in (3.0, 2.5, 2.0, 1.5, 1.2, 1.0, 0.8):
        hit = 0
        for p in sample:
            z0 = ref(p[0], p[1])
            z = first_down(coll, p[0], p[1], z0 + up, z0 - 25.0)
            hit += z is not None and abs(z - p[2]) < 0.3
        if best is None or hit > best[1]:
            best = (up, hit)
    return best[0], best[1] / len(sample)


KILLER_CALLS = {"begin", "if", "sleep", "sleep_until", "volume_test_object", "volume_test_objects", "volume_test_objects_all", "list_get", "players",
                "player0", "player1", "unit", "damage_object", "unit_kill", "and", "or"}


def kill_volumes(m):
    """The level's kill volumes: the trigger volumes of every small scenario script that only tests players in volumes and damages or kills them (c20 fall_killerz:
    (if (volume_test_object fall_killer1 (list_get (players) 0)) (damage_object ... (list_get (players) 0))); b30 shafta_killer). Axis-aligned boxes (x0, y0, z0, x1, y1, z1)."""
    camp = ASSETS / m / "campaign"
    if not (camp / "scripts.json").exists():
        return {}
    names = set()
    for e in json.loads((camp / "scripts.json").read_text())["expressions"]:
        calls = {c["name"] for c in e.get("calls", [])}
        if e.get("category") != "script" or not calls & {"damage_object", "unit_kill"} or not calls <= KILLER_CALLS:
            continue
        for c in e["calls"]:
            names.update(re.findall(r"\(volume_test_objects?(?:_all)? (\S+) ", c.get("review_expression", "")))
    out = {}
    for t in json.loads((camp / "inventory.json").read_text())["trigger volumes"]:
        if t["name"] not in names:
            continue
        fwd, up = t["rotation vector forward"], t["rotation vector up"]
        assert [abs(v) for v in fwd] == [1.0, 0.0, 0.0] and [abs(v) for v in up] == [0.0, 0.0, 1.0] and fwd[0] > 0 and up[2] > 0, (m, t["name"], fwd, up)
        a, o = t["starting corner"], t["ending corner offset"]
        out[t["name"]] = tuple(min(a[k], a[k] + o[k]) for k in range(3)) + tuple(max(a[k], a[k] + o[k]) for k in range(3))
    return out


def area_nogo(m, good):
    """The kill volumes that touch the area: the xy box within 2 wu of an area cell and the z range within 12 wu under to 3 wu over the area's floors."""
    xs, ys, zs = [p[0] for p in good], [p[1] for p in good], [p[2] for p in good]
    kept = []
    for name, b in sorted(kill_volumes(m).items()):
        if b[3] < min(xs) - 2 or b[0] > max(xs) + 2 or b[4] < min(ys) - 2 or b[1] > max(ys) + 2 or b[5] < min(zs) - 12 or b[2] > max(zs) + 3:
            continue
        if not any(b[0] - 2 <= p[0] <= b[3] + 2 and b[1] - 2 <= p[1] <= b[4] + 2 for p in good):
            continue
        kept.append((name, b))
    assert len(kept) <= NOGO_MAX, (m, kept)
    return kept


NOGO_PAD = 2        # wu of grid round the kill volumes' boxes
NOGO_GATE = (0.5, 1.5)   # the bots' height gate: from this far under the volumes' bottom to this far over their top (firefight_nogo.h gz0 / gz1)


def nogo_grid(coll, kept, z_floor):
    """The no-go cells (firefight_nogo.h): 1 wu cells over a kill volume's xy box where, from 0.6 wu over the area's floor there (z_floor), the way down meets no floor before the
    volume's top (open air: the shaft); a cell whose start is solid is a wall, not a hole. Grown by one cell (8 neighbours: the lip). (gx, gy, gw, gh, set of (i, j), set of the holes)."""
    gx = math.floor(min(b[0] for _, b in kept)) - NOGO_PAD
    gy = math.floor(min(b[1] for _, b in kept)) - NOGO_PAD
    gw = math.ceil(max(b[3] for _, b in kept)) + NOGO_PAD - gx
    gh = math.ceil(max(b[4] for _, b in kept)) + NOGO_PAD - gy
    assert 0 < gw <= 255 and 0 < gh <= 255, (gw, gh)
    holes = set()
    for j in range(gh):
        for i in range(gw):
            x, y = gx + i + 0.5, gy + j + 0.5
            for _, b in kept:
                if not (b[0] <= x <= b[3] and b[1] <= y <= b[4]):
                    continue
                top = z_floor + 0.6
                if coll.solid((x, y, top)):
                    continue
                z = first_down(coll, x, y, top, b[2] - 0.5)
                if z is None or z < b[5] - 0.05:
                    holes.add((i, j))
    bits = {(i + di, j + dj) for i, j in holes for di in (-1, 0, 1) for dj in (-1, 0, 1) if 0 <= i + di < gw and 0 <= j + dj < gh}
    return gx, gy, gw, gh, bits, holes


def nogo_cell(grid, x, y):
    """firefight_nogo.h ff_nogo_cell on the baked grid."""
    gx, gy, gw, gh, bits = grid[:5]
    i, j = math.floor(x - gx), math.floor(y - gy)
    return 0 <= i < gw and 0 <= j < gh and (i, j) in bits


SEAL_WIDTH_MAX, SEAL_HEIGHT_MIN, SEAL_HEIGHT_MAX = 5.0, 0.5, 5.5   # wu: a doorway, not a cluster split across open ground or a floor
SEAL_UPRIGHT = 0.3       # |normal z| under this: an upright opening
SEAL_REACH = 12.0        # wu: an area cell within this (horizontally) of the opening ...
SEAL_JUMP, SEAL_DROP = 1.6, 1.0   # ... whose floor the sill is at most this far over (a jump) or under (a step down)
SEAL_PAD = 0.05          # wu round the portal's rectangle (the frame)
SEALS_MAX = 24           # firefight.h FF_SEALS_MAX
SEAL_DOORS_MAX, SEAL_DOOR_TRIS = 2, 650   # a door sealer: the level's closed door model (a10 door small 602 triangles, door blast closed 424)
SEAL_DOOR_NEAR = 1.0     # wu: the machine row's origin to the portal's centre (horizontal) and to its sill (z)


def dcb_portals(path):
    """The render portals of a .dcb: [(front, back, vertices (n, 3))] (convert_bsp.py: portal 28 B, portal vertex 12 B)."""
    path = float_dcb(path)
    data = Path(path).read_bytes()
    with open(path, "rb") as fh:
        _, counts, _, _, _, offs, _ = read_dcb_header(fh)
    out = []
    for i in range(counts[5]):
        fr, bk, fv, vc = struct.unpack_from("<hhII", data, offs[5] + 28 * i)
        out.append((fr, bk, np.frombuffer(data, "<f4", vc * 3, offs[6] + fv * 12).reshape(vc, 3).astype(np.float64)))
    return out


def cluster_lookup(coll, bsp_dir, bsp):
    """p -> cluster id: the collision leaf's cluster (bsp/<name>.dcv's DCLF table, level.c cluster_at), else the smallest cluster box holding p (level.c's
    fallback; the Halo 2 arenas have no .dcv)."""
    dcv = Path(bsp_dir) / f"{bsp}.dcv"
    if dcv.exists():
        d = dcv.read_bytes()
        count, words = struct.unpack_from("<II", d, 4)
        o = 12 + count * words * 4
        if d[o:o + 4] == b"DCLF":
            lc = np.frombuffer(d, "<i2", struct.unpack_from("<I", d, o + 4)[0], o + 8)
            return lambda p: (int(lc[lf]) if 0 <= (lf := coll.leaf(p)) < len(lc) else -1)
    ch = read_dcb(float_dcb(Path(bsp_dir) / f"{bsp}.dcb")).chunks
    boxes = [(int(c), ch["lo"][ch["cluster"] == c].min(0), ch["hi"][ch["cluster"] == c].max(0)) for c in np.unique(ch["cluster"])]

    def by_box(p):
        best, home = 1e30, -1
        for c, lo, hi in boxes:
            if all(lo[k] <= p[k] <= hi[k] for k in range(3)):
                vol = float(np.prod(hi - lo + 0.01))
                if vol < best:
                    best, home = vol, c
        return home
    return by_box


def door_rows(m, bsp_dir, bsp):
    """The level's machine rows (.pl kind 5) of this BSP: [(row index, x, y, z, model tag, model name, triangles)] (models.json for the name and the count)."""
    pl = Path(bsp_dir) / f"{bsp}.pl"
    if not pl.exists():
        return []
    d = pl.read_bytes()
    if d[:4] != b"DCPL":
        return []
    names = {}
    mj = ASSETS / m / "models.json"
    if mj.exists():
        names = {e["tag"]: (e["name"], e["triangles"]) for e in json.loads(mj.read_text())}
    out = []
    row = 48   # a .pl row: 32-byte base row + 16-byte halo block (convert_placements.py, src/level.c PL_ROW_BYTES)
    for i in range(struct.unpack_from("<I", d, 4)[0]):
        tag, x, y, z = struct.unpack_from("<I3f", d, 8 + row * i)
        if d[8 + row * i + 28] == 5:
            name, tris = names.get(tag, ("?", 0))
            out.append((i, x, y, z, tag, name, tris))
    return out


def find_seals(r, coll, pts, reach, radius, bsp_dir):
    """The sealers of an arena (see the docstring, `seals`): ([seal dict], {portal: why not sealed} for the boundary portals left open, {portal: [door rows]})."""
    cluster_of = cluster_lookup(coll, bsp_dir, r["bsp"])
    area = {}
    for k in reach:
        x, y, z = pts[k][:3]
        c = cluster_of((x, y, z + 0.5))
        area[c] = area.get(c, 0) + 1
    cells = [pts[k][:3] for k in reach]
    steps = []   # every step of the flood between two area cells (the sealers may cross none)
    for k in reach:
        for d in ((1, 0), (0, 1)):
            for layer in range(3):
                q = (k[0] + d[0], k[1] + d[1], layer)
                if q in reach and abs(pts[q][2] - pts[k][2]) <= 0.6:
                    steps.append((pts[k][:3], pts[q][:3]))
    machines = door_rows(r["map"], bsp_dir, r["bsp"])
    seals, open_, doors = [], {}, {}
    for i, (front, back, pv) in enumerate(dcb_portals(Path(bsp_dir) / f"{r['bsp']}.dcb")):
        if (front in area) == (back in area) or len(pv) < 3:
            continue
        n = np.zeros(3)
        for a, b in zip(pv, np.roll(pv, -1, 0)):   # Newell (portal_door.h): the first three corners may be collinear
            n += ((a[1] - b[1]) * (a[2] + b[2]), (a[2] - b[2]) * (a[0] + b[0]), (a[0] - b[0]) * (a[1] + b[1]))
        nl = float(np.linalg.norm(n))
        if nl < 1e-9 or abs(n[2]) / nl >= SEAL_UPRIGHT:
            open_[i] = "not upright"
            continue
        nxy = n[:2] / math.hypot(n[0], n[1])
        u = np.array((-nxy[1], nxy[0]))
        c = pv.mean(0)
        along = (pv[:, :2] - c[:2]) @ u
        lo_u, hi_u = float(along.min()), float(along.max())
        mid = (lo_u + hi_u) / 2
        c2 = c[:2] + u * mid   # the rectangle's centre on the portal's plane
        half = (hi_u - lo_u) / 2 + SEAL_PAD
        zlo, zhi = float(pv[:, 2].min()), float(pv[:, 2].max())
        if 2 * half > SEAL_WIDTH_MAX + 2 * SEAL_PAD or not SEAL_HEIGHT_MIN <= zhi - zlo <= SEAL_HEIGHT_MAX:
            open_[i] = f"not door sized ({2 * half:.1f} x {zhi - zlo:.1f} wu)"
            continue
        if r["barrier"] and any(math.hypot(v[0] - r["cx"], v[1] - r["cy"]) > radius for v in pv):
            open_[i] = "outside the barrier"
            continue
        if not any(math.hypot(p[0] - c2[0], p[1] - c2[1]) <= SEAL_REACH and p[2] - SEAL_DROP <= zlo <= p[2] + SEAL_JUMP for p in cells):
            open_[i] = "no area floor at its sill"
            continue
        cut = False
        for a, b in steps:
            sa, sb = (a[0] - c2[0]) * nxy[0] + (a[1] - c2[1]) * nxy[1], (b[0] - c2[0]) * nxy[0] + (b[1] - c2[1]) * nxy[1]
            if sa * sb >= 0:
                continue
            t = sa / (sa - sb)
            px, py, pz = a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t, a[2] + (b[2] - a[2]) * t
            if abs((px - c2[0]) * u[0] + (py - c2[1]) * u[1]) <= half and zlo - 0.5 <= pz <= zhi:
                cut = True
                break
        if cut:
            open_[i] = "inside the play area (a step between two area cells crosses it)"
            continue
        near = [mr for mr in machines if math.hypot(mr[1] - c2[0], mr[2] - c2[1]) <= SEAL_DOOR_NEAR and abs(mr[3] - zlo) <= SEAL_DOOR_NEAR]
        if near:
            doors[i] = near
        seals.append(dict(portal=i, c=(float(c2[0]), float(c2[1])), n=(float(nxy[0]), float(nxy[1])), half=half, z0=zlo - SEAL_PAD, z1=zhi + SEAL_PAD, door=-1, door_name=None, door_tris=0))
    want = set(r.get("doors") or ())
    for s in seals:
        if s["portal"] in want:
            near = doors.get(s["portal"])
            if not near:
                raise SystemExit(f"{r['name']}: portal {s['portal']} asks for a door and no machine row of {r['bsp']}.pl stands on it")
            row_i, _, _, _, _, name, tris = min(near, key=lambda mr: math.hypot(mr[1] - s["c"][0], mr[2] - s["c"][1]))
            if tris > SEAL_DOOR_TRIS:
                raise SystemExit(f"{r['name']}: portal {s['portal']}'s door {name} has {tris} triangles (over {SEAL_DOOR_TRIS})")
            s.update(door=row_i, door_name=name, door_tris=tris)
    if want - {s["portal"] for s in seals}:
        raise SystemExit(f"{r['name']}: doors asked for portals that get no sealer: {sorted(want - {s['portal'] for s in seals})}")
    assert sum(s["door"] >= 0 for s in seals) <= SEAL_DOORS_MAX and len(seals) <= SEALS_MAX, (r["name"], len(seals))
    return seals, open_, doors


def bake_arena(r, ras, coll=None, bsp_dir=None):
    m, bsp, cx, cy = r["map"], r["bsp"], r["cx"], r["cy"]
    bsp_dir = bsp_dir or ASSETS / "disc" / m / "bsp"
    coll = coll or Coll(ASSETS / "disc" / m / "bsp" / f"{bsp}.dcc")
    frontier = None
    if r["barrier"] and r["floor"] == "raster" and not r["flood"]:
        pts, reach, seed = circle_area(coll, cx, cy, r["radius"], ras)
    else:
        pts, reach, seed, frontier = flood_area(coll, r, ras)
        if not r["barrier"] and frontier:   # her rule: no barrier only where the rooms' walls contain the fight, never where the reach or the budget cut the floor
            raise SystemExit(f"{r['name']}: barrier off but {frontier} joined standable cells lie past the play area's edge: give it the barrier or a larger reach")
    s0 = pts[seed]
    good = [pts[k] for k in sorted(reach)]
    kept = area_nogo(m, good) if r["pick"] == PICK_CONTRACT else []   # the free-play four: as today (none)
    grid, keep = None, None
    if kept:   # no spot on a no-go cell (the shaft's lip): the area keeps them for its reach, the spots do not use them
        near_box = sorted(p[2] for p in good if any(b[0] - 2 <= p[0] <= b[3] + 2 and b[1] - 2 <= p[1] <= b[4] + 2 for _, b in kept))
        z_floor = near_box[len(near_box) // 2] if near_box else s0[2]
        grid = nogo_grid(coll, kept, z_floor)
        keep = {k for k in reach if not nogo_cell(grid, pts[k][0], pts[k][1])}
        assert seed in keep, (m, bsp, "the start is on a no-go cell")
        low = [pts[k] for k in reach if any(b[0] < pts[k][0] < b[3] and b[1] < pts[k][1] < b[4] and pts[k][2] < b[5] for _, b in kept)]
        assert not low, (m, bsp, "area floor under a kill volume's top: a body there would count as fallen (firefight_nogo.h ff_nogo_fell)", low[:4])
        good = [pts[k] for k in sorted(keep)]
    near = r["near"] if r["near"] is not AUTO else spawn_near(good, s0)
    fit = r["ring_r"] is AUTO
    ring_r = r["ring_r"] if not fit else max(RING_MIN, round(RING_R * near / SPAWN_MIN, 1))
    out = place(coll, cx, cy, pts, reach, seed, near, ring_r, ring_fit=fit, keep=keep)
    if kept:   # a piece with a kill volume has no Warthog: the vehicle code (firefight_vehicles.h, the FFVEH2 drivers) has no no-go test (and the Library has none in the campaign)
        out["vehicles"], out["drive"] = [], []
    radius = r["radius"]
    if not r["barrier"]:   # the reach of the area: every cell inside it
        radius = math.ceil((max(math.hypot(pts[k][0] - cx, pts[k][1] - cy) for k in reach) + 1.5) * 10.0) / 10.0
    if r["ground_up"] is AUTO:
        refs = [tuple(float(f"{v:.3f}") for v in q[:3]) for q in out["starts"][:STARTS] + out["ring"][:RING] + out["spawns"][:SPAWNS]]
        zc = float(f"{s0[2]:.3f}")   # barrier on: the runtime's reference is the centre's z, the start's floor as the header prints it
        ref = (lambda x, y: zc) if r["barrier"] else (lambda x, y: ground_ref(refs, x, y))
        out["ground_up"], out["ground_share"] = pick_ground_up(coll, good, ref)
        share_min = r["share_min"] or GROUND_SHARE_MIN
        if out["ground_share"] < share_min:
            raise SystemExit(f"{r['name']}: the floor trace lands on the cell's own floor for {out['ground_share'] * 100:.0f} % of cells only (under {share_min * 100:.0f} %)")
    else:
        out["ground_up"], out["ground_share"] = r["ground_up"], None
    out["seals"], out["seal_open"], out["seal_doors"] = find_seals(r, coll, pts, reach, radius, bsp_dir) if r.get("seal", True) else ([], {}, {})
    for d in r.get("docks", []):   # hand-placed shields; the spots behind them are dropped so no enemy spawns shut in
        out["seals"].append(dict(portal=SEAL_NO_PORTAL, c=d["c"], n=d["n"], half=d["half"], z0=d["z0"], z1=d["z1"], door=-1, door_name=None, door_tris=0))
        x0, y0, x1, y1 = d["keep_out"]
        for key in ("spawns", "ring", "starts"):
            out[key] = [q for q in out[key] if not (x0 <= q[0] <= x1 and y0 <= q[1] <= y1)]
    assert len(out["seals"]) <= SEALS_MAX
    out["keepouts"] = [(d["nogo_rect"], d["z0"], d["z1"]) for d in r.get("docks", []) if d.get("nogo_rect")]
    assert not (out["keepouts"] and kept), (r["name"], "kill volumes and keep-out cells in one piece: the file has one grid")
    out.update(near=near, radius=radius, nogo=kept, grid=grid, frontier=frontier, cell=GRID)
    return out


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
# WAR GAMES (Halo: DCE departure, docs/archive/multiplayer/H2B_WAR_GAMES.md): the Halo 2 arenas baked into src/firefight_arenas.h beside the Halo CE ones. short name -> (host map ids that
# offer it, its ARENA row pick (firefight.h FF_PICK_H2 ..), the row's name). The converted files are read from assets_build/h2/<short> (convert_h2bsp.py --out), the same
# folder tools/assets/build_map.py stages from; without that folder the table keeps its committed Halo 2 rows (see main). They are free-play rows (the defaults of row()).
H2_ARENAS = {"lockout": (("c40", "b30"), 12, "LOCKOUT"), "zanzibar": (("c40", "b30"), 13, "ZANZIBAR"), "midship": (("c40", "b30"), 14, "MIDSHIP"), "cyclotron": (("c40", "b30"), 15, "IVORY TOWER")}
H2_SRC = ROOT / "assets_build" / "h2"


def bake_h2(directory, short, hosts, pick, name):
    """One Halo 2 arena, baked for each host: [(row, result)]. `directory` holds <short>.dcc and <short>.h2b.json (convert_h2bsp.py). The centre is the
    mean of the scenario's player starts (the json's `centre`), the radius the CE arenas' 22 wu; floors come from the collision (collision_hints), on a 0.5 wu grid."""
    global GRID
    meta = json.loads((Path(directory) / f"{short}.h2b.json").read_text())
    cx, cy = meta["centre"]
    coll = Coll(Path(directory) / f"{short}.dcc")
    ras = dict(hints_fn=collision_hints(coll, meta["start_z"]))   # no render census: the collision gives the floors
    label = f"{short} (Halo 2)"
    GRID, saved = H2_GRID, GRID   # Halo 2 walkways are narrow: half the cell of the Halo CE arenas
    try:
        return [(rw, bake_arena(rw, ras, coll, Path(directory))) for rw in (row(host, 0, short, cx, cy, H2_RADIUS, label, name, pick, seal=False) for host in hosts)]
    finally:
        GRID = saved


def h2_rows(directory, hosts, pick):
    """Every <short>.h2b.json of `directory` baked for `hosts`, picks counting up from `pick` (the --h2 command line)."""
    results = []
    for jf in sorted(Path(directory).glob("*.h2b.json")):
        short = jf.name[:-len(".h2b.json")]
        results += bake_h2(directory, short, hosts, pick, short.upper())
        pick += 1
    return results


def strip_h2(text):
    """The table text without its Halo 2 rows (a row's comment names `(Halo 2)`): what a machine without assets_build/h2 can regenerate and compare."""
    return re.sub(r"    \{   /\* [a-z0-9_]+ \(Halo 2\):.*?\n    \},\n", "", text, flags=re.S)


def f(v):
    return f"{v:.3f}f"


def dm(v, up):
    """A kill volume's bound in decimetres, rounded outwards (int16: +-3276.7 wu)."""
    q = math.ceil(v * 10.0) if up else math.floor(v * 10.0)
    assert -32768 <= q <= 32767, v
    return q


def seal_c(s):
    """One sealer as firefight.h ff_seal_t's initialiser."""
    return f"{{ {{ {f(s['c'][0])}, {f(s['c'][1])} }}, {{ {f(s['n'][0])}, {f(s['n'][1])} }}, {f(s['half'])}, {f(s['z0'])}, {f(s['z1'])}, {s['portal']}, {s['door']} }}"


def emit(results):
    results = [(a, r) for a, r in results if a["pick"] != PICK_CONTRACT]   # the contract pieces are files (emit_files), not resident rows
    out = ["/* GENERATED by tools/assets/arena_bake.py from the staged collision BSPs: do not edit (tests/test_firefight_arena.py checks it is current).",
           " * FIREFIGHT's BSP arenas (69 ARENA; Halo: DCE DEPARTURE, no OpenCE counterpart): pieces of real levels, see docs/archive/firefight/FIREFIGHT.md \"BSP arenas\".",
           " * These are free play's ARENA row. The OUTPOST MISSIONS contract pieces are not rows: tools/assets/outpost_arenas/<map>.bin, read one at a time (src/firefight_arena_file.h). */",
           "#ifndef DCE_FIREFIGHT_ARENAS_H", "#define DCE_FIREFIGHT_ARENAS_H", "", '#include "firefight.h"', ""]
    nogo_name = {}
    for idx, (a, r) in enumerate(results):
        if not r["nogo"]:
            continue
        gx, gy, gw, gh, bits, holes = r["grid"]
        name = f"ff_nogo_{a['bsp']}"
        nogo_name[idx] = name
        names = ", ".join(n for n, _ in r["nogo"])
        out.append(f"/* {a['label']}: the kill volumes {names}; {gw} x {gh} cells of 1 wu from ({gx}, {gy}), {len(holes)} over open air (_holes), {len(bits)} no-go with the lip (_bits) */")
        for layer, cells in (("bits", bits), ("holes", holes)):
            raw = bytearray((gw * gh + 7) // 8)
            for i, j in cells:
                n = j * gw + i
                raw[n >> 3] |= 1 << (n & 7)
            out.append(f"static const uint8_t {name}_{layer}[{len(raw)}] = {{")
            for k in range(0, len(raw), 24):
                out.append("    " + ", ".join(f"0x{v:02x}" for v in raw[k:k + 24]) + ",")
            out.append("};")
        boxes = ", ".join(f"{{ {', '.join(str(dm(b[k], k >= 3)) for k in range(6))} }}" for _, b in r["nogo"])
        z0 = dm(min(b[2] for _, b in r["nogo"]) - NOGO_GATE[0], False)
        z1 = dm(max(b[5] for _, b in r["nogo"]) + NOGO_GATE[1], True)
        out.append(f"static const ff_nogo_t {name} = {{ {len(r['nogo'])}, {gw}, {gh}, {{ {boxes} }}, {gx * 10}, {gy * 10}, {z0}, {z1}, {name}_bits, {name}_holes }};")
        out.append("")
    seal_name = {}
    for idx, (a, r) in enumerate(results):
        if not r["seals"]:
            continue
        name = f"ff_seal_{a['bsp']}_{a['arena']}_{idx}"
        seal_name[idx] = name
        doors = sum(s["door"] >= 0 for s in r["seals"])
        out.append(f"/* {a['label']}: {len(r['seals'])} sealers over the doorways out of the play area ({len(r['seals']) - doors} glow walls, {doors} doors): portal, centre, normal, half width, sill, top */")
        out.append(f"static const ff_seal_t {name}[{len(r['seals'])}] = {{")
        out += [f"    {seal_c(s)}," for s in r["seals"]]
        out.append("};")
        out.append("")
    out.append("static const ff_bsp_arena_t ff_bsp_arenas[] = {")
    for idx, (a, r) in enumerate(results):
        m, arena, bsp, cx, cy, label = a["map"], a["arena"], a["bsp"], a["cx"], a["cy"], a["label"]
        def rows(points, n, four=False, yaw_to=None):
            s = []
            for p in points[:n]:
                if four:
                    y = math.atan2(cy - p[1], cx - p[0]) if yaw_to else r["yaw"]
                    s.append(f"{{ {f(p[0])}, {f(p[1])}, {f(p[2])}, {f(y)} }}")
                else:
                    s.append(f"{{ {f(p[0])}, {f(p[1])}, {f(p[2])} }}")
            return "{ " + ", ".join(s) + " }" if s else "{ { 0 } }"
        near_dm, up_dm = round(r["near"] * 10.0), round(r["ground_up"] * 10.0)
        assert abs(near_dm - r["near"] * 10.0) < 1e-6 and abs(up_dm - r["ground_up"] * 10.0) < 1e-6 and 0 < near_dm <= 255 and 0 < up_dm <= 255, (label, r["near"], r["ground_up"])
        floor = a["floor"] if a["barrier"] else f"{a['floor']}, rooms: {r['valid']} cells within {r['radius']:.1f} wu, closed by walls (open frontier {r['frontier']})"
        names = ", ".join(n for n, _ in r["nogo"]) or "none"
        out.append(f"    {{   /* {label}: {r['valid']} standable {r['cell']:g} wu cells joined to the start, {r['hog']} on Warthog ground, {r['hidden']} spawn cells out of the start's sight */")
        out.append(f"        /* M2: barrier {a['barrier']} ({floor}), spawn minimum {r['near']:.1f} wu, ring {r['ring_r']:.1f} wu, floor trace from {r['ground_up']:.1f} wu up, contract {a['contract']}, kill volumes: {names} */")
        out.append(f'        "{m}", {arena}, {a["barrier"]}, {near_dm}, {up_dm}, "{bsp}", {{ {f(cx)}, {f(cy)}, {f(r["z"])} }}, {f(r["radius"])},')
        out.append(f"        {len(r['starts'][:STARTS])}, {len(r['ring'][:RING])}, {len(r['spawns'][:SPAWNS])}, {len(r['vehicles'][:VEHICLES])}, {len(r['drive'][:DRIVE])}, {a['contract']},")
        out.append(f"        {rows(r['starts'], STARTS, True)},")
        out.append(f"        {rows(r['ring'], RING)},")
        out.append(f"        {rows(r['spawns'], SPAWNS)},")
        out.append(f"        {rows(r['vehicles'], VEHICLES, True, True)},")
        out.append(f"        {rows(r['drive'], DRIVE)},")
        ptr = "&" + nogo_name[idx] if idx in nogo_name else "NULL"
        seals = f"{len(r['seals'])}, {seal_name[idx]}" if idx in seal_name else "0, NULL"
        out.append(f'        "{a["name"]}", {a["pick"]}, {ptr}, {seals},')
        out.append("    },")
    out += ["};", "#define FF_BSP_ARENA_COUNT (sizeof(ff_bsp_arenas) / sizeof(ff_bsp_arenas[0]))", "", "#endif", ""]
    return "\n".join(out)


FILE_MAGIC, FILE_VERSION = b"DFAR", 2   # src/firefight_arena_file.h (#410: 2 = the index carries each piece's walk graph)
NAV_PIECE_CAP = 400       # #410 (Lead 2026-11-15): a piece's walk graph nodes at most (about 25-30 KB, + the A*'s 17 KB work arrays: about 45 KB of heap during the run)
FF_SCENERY_REACH = 40.0   # level.c FF_SCENERY_REACH: the placed solids a run keeps, within the radius + this of the centre


def seal_crossed(seal, a, b):
    """The step a -> b crosses the sealer's rectangle (firefight.h ff_seal_t: centre c, normal n, half width, z0 .. z1): the walk would go through its glow wall or door."""
    (cx, cy), (nx, ny) = seal["c"], seal["n"]
    da, db = (a[0] - cx) * nx + (a[1] - cy) * ny, (b[0] - cx) * nx + (b[1] - cy) * ny
    if (da > 0.0) == (db > 0.0) or da == db:
        return False
    t = da / (da - db)
    x, y, z = a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t, a[2] + (b[2] - a[2]) * t
    return abs((x - cx) * -ny + (y - cy) * nx) <= seal["half"] + 0.25 and seal["z0"] - 0.5 <= z + 0.4 <= seal["z1"] + 0.5


def arena_scenery_coll(a):
    """#414 (her v0.86 b2 boot: items inside props, trees, rocks; census: 7 FIREFIGHT ring spots inside a boulder or a pine, 35 in a surface): the arena's floor, starts, ring and
    spawns were baked against the BSP alone, but a run keeps the level's placed solids within the radius + FF_SCENERY_REACH (level.c FF_SCENERY_REACH). The same Coll piece_nav walks:
    the BSP plus those solids (mp_nav_bake.scenery_coll, the set and transform of level.c add_object_collision). None when the level places none there: the BSP alone, as before."""
    import mp_nav_bake as nb
    reach = max(a["radius"], a["reach"] or 0.0) + FF_SCENERY_REACH
    scenery = [q for q in nb.load_scenery(ASSETS / a["map"]) if math.hypot(q[0][0] - a["cx"], q[0][1] - a["cy"]) <= reach]
    return nb.scenery_coll(ASSETS / "disc" / a["map"] / "bsp" / f"{a['bsp']}.dcc", scenery) if scenery else None


def piece_nav(a, r, coll=None):
    """#410 (her report 2026-11-15: the squad runs at the wall under the ramps of THE CLIFFSIDE): the piece's walk graph, an 'MPN1' blob (src/mp_nav.h), built by
    tools/assets/mp_nav_bake.py over this piece's floor: seeds = its starts, ring, spawns and drive spots; the flood inside the piece's circle; the level's placed solids within
    FF_SCENERY_REACH (the run keeps them); no node on a no-go cell (a shaft's lip) or a keep-out; no link through a sealer; the dead-end pits pruned. Halo: DCE DEPARTURE (OpenCE
    paths over the sbsp pathfinding surfaces, ai/path.c, which the port does not export). The finest grid step that fits NAV_PIECE_CAP. Returns (blob, nodes, step)."""
    import mp_nav_bake as nb
    m = a["map"]
    path = ASSETS / "disc" / m / "bsp" / f"{a['bsp']}.dcc"
    scenery = [q for q in nb.load_scenery(ASSETS / m) if math.hypot(q[0][0] - a["cx"], q[0][1] - a["cy"]) <= r["radius"] + FF_SCENERY_REACH]
    coll = nb.scenery_coll(path, scenery) if scenery else (coll or Coll(path))
    seeds = [tuple(p[:3]) for key in ("starts", "ring", "spawns", "drive") for p in r[key]]
    nodes, out, step = nb.build(coll, seeds, nb.standable, max_nodes=NAV_PIECE_CAP, offsets=nb.NAV_OFFSETS, ramps=True, body=True, region=(a["cx"], a["cy"], r["radius"]))
    dead = set()
    if r["grid"]:
        dead |= {v for v, p in enumerate(nodes) if nogo_cell(r["grid"], p[0], p[1])}
    for (x0, y0, x1, y1), _, _ in r["keepouts"]:
        dead |= {v for v, p in enumerate(nodes) if x0 <= p[0] <= x1 and y0 <= p[1] <= y1}
    if dead:
        nodes, out = nb._drop_nodes(nodes, out, dead)
    if r["seals"]:
        out = [[(w, k, c) for w, k, c in row if not any(seal_crossed(q, nodes[v], nodes[w]) for q in r["seals"])] for v, row in enumerate(out)]
    nodes, out, _pruned = nb.prune_dead_ends(nodes, out, seeds)
    return nb.pack(nodes, out), len(nodes), step


def f32(v):
    """The float the header prints (3 decimals) as a little endian f32, so the file and the free-play rows round the same way."""
    return struct.pack("<f", float(f"{v:.3f}"))


def name_field(text, size):
    raw = text.encode("ascii")
    assert 0 < len(raw) < size and all(0x20 <= c < 0x7F for c in raw), text
    return raw + b"\0" * (size - len(raw))


def piece_bytes(a, r):
    """One contract piece's record (firefight_arena_file.h): the fields of a row of the header, packed."""
    near_dm, up_dm = round(r["near"] * 10.0), round(r["ground_up"] * 10.0)
    assert 0 < near_dm <= 255 and 0 < up_dm <= 255 and 1 <= a["contract"] <= 27, a["name"]
    cx, cy = a["cx"], a["cy"]
    starts, ring, spawns = r["starts"][:STARTS], r["ring"][:RING], r["spawns"][:SPAWNS]
    vehicles, drive = r["vehicles"][:VEHICLES], r["drive"][:DRIVE]
    out = name_field(a["map"], 8) + name_field(a["bsp"], 24) + name_field(a["name"], 28)
    out += bytes([a["arena"], a["barrier"], near_dm, up_dm, len(starts), len(ring), len(spawns), len(vehicles), len(drive), a["contract"], 1 if r["nogo"] or r["keepouts"] else 0, len(r["seals"])])   # the last byte: the sealers (0: none, as the files before them)
    out += b"".join(f32(v) for v in (cx, cy, r["z"], r["radius"]))
    for p in starts:
        out += f32(p[0]) + f32(p[1]) + f32(p[2]) + f32(r["yaw"])
    for pts in (ring, spawns):
        for p in pts:
            out += f32(p[0]) + f32(p[1]) + f32(p[2])
    for p in vehicles:
        out += f32(p[0]) + f32(p[1]) + f32(p[2]) + f32(math.atan2(cy - p[1], cx - p[0]))
    for p in drive:
        out += f32(p[0]) + f32(p[1]) + f32(p[2])
    if r["nogo"]:
        gx, gy, gw, gh, bits, holes = r["grid"]
        assert gw * gh <= 2048 * 8 and gw < 256 and gh < 256 and len(r["nogo"]) <= NOGO_MAX, a["name"]
        out += bytes([len(r["nogo"]), gw, gh, 0])
        for _, b in r["nogo"]:
            out += b"".join(struct.pack("<h", dm(b[k], k >= 3)) for k in range(6))
        z0 = dm(min(b[2] for _, b in r["nogo"]) - NOGO_GATE[0], False)
        z1 = dm(max(b[5] for _, b in r["nogo"]) + NOGO_GATE[1], True)
        out += struct.pack("<hhhh", gx * 10, gy * 10, z0, z1)
        for layer, cells in ((0, bits), (1, holes)):
            raw = bytearray((gw * gh + 7) // 8)
            for i, j in cells:
                n = j * gw + i
                raw[n >> 3] |= 1 << (n & 7)
            if layer == 0:
                out += bytes(raw) + bytes([1 if holes else 0, 0, 0, 0])
            elif holes:
                out += bytes(raw)
    if r["keepouts"]:   # keep-out cells only (no kill volume): boxes 0, the grid over the rectangles, the height gate over their z (firefight_nogo.h; holes none)
        x0 = min(k[0][0] for k in r["keepouts"]); y0 = min(k[0][1] for k in r["keepouts"])
        x1 = max(k[0][2] for k in r["keepouts"]); y1 = max(k[0][3] for k in r["keepouts"])
        gw, gh = x1 - x0, y1 - y0
        assert 0 < gw < 256 and 0 < gh < 256 and gw * gh <= 2048 * 8, a["name"]
        out += bytes([0, gw, gh, 0])
        out += struct.pack("<hhhh", x0 * 10, y0 * 10, dm(min(k[1] for k in r["keepouts"]), False), dm(max(k[2] for k in r["keepouts"]), True))
        raw = bytearray((gw * gh + 7) // 8)
        for (rx0, ry0, rx1, ry1), _, _ in r["keepouts"]:
            for j in range(ry0 - y0, ry1 - y0):
                for i in range(rx0 - x0, rx1 - x0):
                    n = j * gw + i
                    raw[n >> 3] |= 1 << (n & 7)
        out += bytes(raw) + bytes([0, 0, 0, 0])
    for q in r["seals"]:   # firefight_arena_file.h: f32 centre[2] normal[2] half z0 z1, i16 portal, i16 door row
        out += b"".join(f32(v) for v in (q["c"][0], q["c"][1], q["n"][0], q["n"][1], q["half"], q["z0"], q["z1"])) + struct.pack("<hh", q["portal"], q["door"])
    assert len(out) <= 8192, (a["name"], len(out))
    return out


def emit_files(results):
    """{map id: the map's arenas file}: a header, an index of (contract, offset, length) in contract order, then the records."""
    by_map = {}
    for a, r in results:
        if a["contract"]:   # #413: the free-play ARENA rows that carry a contract number (LANDFALL 9, HIGH GROUND 10, ICEFALL 20, WHITEOUT 21) too, for their walk graph
            by_map.setdefault(a["map"], []).append((a["contract"], piece_bytes(a, r), r.get("nav", b"")))
    files = {}
    for m, pieces in by_map.items():
        pieces.sort()
        assert len({c for c, _, _ in pieces}) == len(pieces) and len(pieces) <= 32, m
        off = 8 + 20 * len(pieces)
        head, body = FILE_MAGIC + struct.pack("<HH", FILE_VERSION, len(pieces)), b""
        for c, rec, nav in pieces:   # version 2: the record, then its walk graph 4-aligned (firefight_arena_file.h; mp_nav_parse wants the 4-aligned rows)
            rec_off = off + len(body)
            body += rec
            body += b"\0" * (-(off + len(body)) % 4)
            nav_off = off + len(body) if nav else 0
            body += nav
            head += struct.pack("<BBHIIII", c, 0, 0, rec_off, len(rec), nav_off, len(nav))
        files[m] = head + body
    return files


def committed_navs(bin_dir):
    """{(map id, contract): walk graph bytes} from the version 2 files in bin_dir (--keep-nav: a check that does not bake the graphs again)."""
    navs = {}
    for f in sorted(Path(bin_dir).glob("*.bin")):
        raw = f.read_bytes()
        if raw[:4] != FILE_MAGIC or struct.unpack_from("<H", raw, 4)[0] != FILE_VERSION:
            continue
        for i in range(struct.unpack_from("<H", raw, 6)[0]):
            c, _, _, _, _, nav_off, nav_len = struct.unpack_from("<BBHIIII", raw, 8 + 20 * i)
            if nav_len:
                navs[(f.stem, c)] = raw[nav_off:nav_off + nav_len]
    return navs


def show_seals(r, b):
    """The sealers of a piece, the boundary portals left open and why, and the doors that could take a sealer's place (portal: model, triangles)."""
    doors = sum(s["door"] >= 0 for s in b["seals"])
    print(f"    seals {len(b['seals'])} ({len(b['seals']) - doors} glow walls of 2 triangles, {doors} doors): portals {[s['portal'] for s in b['seals']]}"
          + (f"; left open {dict(sorted(b['seal_open'].items()))}" if b["seal_open"] else ""))
    for p, rows in sorted(b["seal_doors"].items()):
        print(f"      portal {p}: a door could seal it: " + ", ".join(f"{name} ({tris} triangles, .pl row {i})" for i, _, _, _, _, name, tris in rows))


def main(argv=None):
    global ASSETS
    ap = argparse.ArgumentParser()
    ap.add_argument("--h2", help="a folder of convert_h2bsp.py output: bake the Halo 2 arenas in it to --out only (never src/firefight_arenas.h; the table takes them from assets_build/h2)")
    ap.add_argument("--h2-hosts", default="c40", help="with --h2: host map ids the arenas are baked for, comma separated")
    ap.add_argument("--h2-pick", type=int, default=12, help="with --h2: the ARENA row index of the first Halo 2 arena (firefight.h FF_PICKS)")
    ap.add_argument("--h2-src", default=str(H2_SRC), help="the converted Halo 2 folders the table's Halo 2 rows are baked from (default assets_build/h2)")
    ap.add_argument("--check", action="store_true")
    ap.add_argument("--out", default=str(ROOT / "src" / "firefight_arenas.h"))
    ap.add_argument("--assets", default=str(ASSETS))
    ap.add_argument("--bin-out", default=str(ROOT / "tools" / "assets" / "outpost_arenas"), help="where the contract pieces' <map>.bin files go (repo data, committed)")
    ap.add_argument("--keep-nav", action="store_true", help="take each piece's walk graph from the files in --bin-out instead of baking it (the graphs take minutes; tests/test_firefight_arena.py)")
    ap.add_argument("--only", default="", help="labels or names (; separated) to bake and print; nothing is written")
    a = ap.parse_args(argv)
    ASSETS = Path(a.assets)
    only = {s.strip() for s in a.only.split(";") if s.strip()}
    def show_h2(results):
        for (rw, b) in results:
            print(f"{rw['map']} {rw['bsp']} (Halo 2): start ({b['starts'][0][0]:.2f}, {b['starts'][0][1]:.2f}, {b['z']:.2f}), {b['valid']} cells, ring {len(b['ring'])}, spawns {len(b['spawns'])} "
                  f"({b['hidden']} hidden), decks {b['decks']}, vehicles {len(b['vehicles'])}, drive {len(b['drive'])}")
            show_seals(rw, b)
    if a.h2:
        if a.out == str(ROOT / "src" / "firefight_arenas.h"):
            raise SystemExit("--h2 needs an --out of its own: the table in src/firefight_arenas.h takes its Halo 2 rows from assets_build/h2")
        results = h2_rows(a.h2, a.h2_hosts.split(","), a.h2_pick)
        show_h2(results)
        Path(a.out).write_text(emit(results), encoding="utf-8", newline="\n")
        print("wrote", a.out)
        return 0
    cache, results = {}, []
    kept = committed_navs(a.bin_out) if a.keep_nav else None
    for r in ARENAS:
        if only and r["label"] not in only and r["name"] not in only:
            continue
        m, bsp = r["map"], r["bsp"]
        if (m, bsp) not in cache:
            cache[(m, bsp)] = rasterise(read_dcb(float_dcb(ASSETS / "disc" / m / "bsp" / f"{bsp}.dcb")))
        b = bake_arena(r, cache[(m, bsp)], arena_scenery_coll(r))   # #414: no floor cell, start, ring spot or spawn inside a placed tree or rock
        if r["contract"] and kept is not None:
            b["nav"] = kept.get((m, r["contract"]), b"")
        elif r["contract"]:   # #410: its walk graph; #413 (her v0.86 b2 shot: an Elite stuck on an ICEFALL ice rock): the resident ARENA rows with a contract number too
            b["nav"], nav_nodes, nav_step = piece_nav(r, b)
            print(f"    nav {nav_nodes} nodes at {nav_step} wu, {len(b['nav'])} B")
        print(f"{r['label']}: start ({b['starts'][0][0]:.2f}, {b['starts'][0][1]:.2f}, {b['z']:.2f}), {b['valid']} cells, ring {len(b['ring'])}, spawns {len(b['spawns'])} "
              f"({b['hidden']} hidden), decks {b['decks']}, vehicles {len(b['vehicles'])}, drive {len(b['drive'])}")
        if r["contract"] and r["pick"] == PICK_CONTRACT:
            share = f", {b['ground_share'] * 100:.0f} % of cells" if b["ground_share"] is not None else ""
            print(f"    M2 {r['contract']} {r['name']}: barrier {r['barrier']} {r['floor']}, radius {b['radius']:.1f}, near {b['near']:.1f} (far {b['far']}), ring {b['ring_r']:.1f} "
                  f"(worst ring spot {b['ring_off']:.1f} wu off its place), floor trace {b['ground_up']:.1f} wu up{share}, kill volumes {[n for n, _ in b['nogo']]}"
                  + (f", no-go cells {len(b['grid'][4])} ({len(b['grid'][5])} over open air)" if b['grid'] else "")
                  + (f", open frontier {b['frontier']} cells" if b["frontier"] is not None else ""))
        show_seals(r, b)
        results.append((r, b))
    if only:
        return 0
    files = emit_files(results)   # the contract pieces: the Halo CE rows alone (the Halo 2 war games are free-play rows)
    have_h2 = True
    for short, (hosts, pick, name) in H2_ARENAS.items():
        folder = Path(a.h2_src) / short
        if not (folder / f"{short}.dcc").exists():
            have_h2 = False
            print(f"{short} (Halo 2): no {folder}: its rows are left as they are")
            continue
        r = bake_h2(folder, short, hosts, pick, name)
        show_h2(r)
        results += r
    text = emit(results)
    path, bin_dir = Path(a.out), Path(a.bin_out)
    committed = path.read_text(encoding="utf-8") if path.exists() else None
    if a.check:
        same = committed is not None and (committed == text if have_h2 else strip_h2(committed) == text)   # no Halo 2 files here: compare the Halo CE part alone
        have = sorted(p.name for p in bin_dir.glob("*.bin")) if bin_dir.is_dir() else []
        same_files = have == sorted(f"{m}.bin" for m in files) and all((bin_dir / f"{m}.bin").read_bytes() == raw for m, raw in files.items())
        print("current" if same and same_files else "STALE" + ("" if same else " (header)") + ("" if same_files else " (arenas files)"))
        return 0 if same and same_files else 1
    if not have_h2 and committed and committed != strip_h2(committed):
        raise SystemExit("the table holds Halo 2 rows and assets_build/h2 is missing: convert them (tools/assets/convert_h2bsp.py <map> --out assets_build/h2/<name>) or pass --h2-src")
    path.write_text(text, encoding="utf-8", newline="\n")
    print("wrote", path)
    bin_dir.mkdir(parents=True, exist_ok=True)
    for m, raw in sorted(files.items()):
        (bin_dir / f"{m}.bin").write_bytes(raw)
        print("wrote", bin_dir / f"{m}.bin", len(raw), "bytes")
    return 0


if __name__ == "__main__":
    sys.exit(main())
