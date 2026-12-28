"""MULTIPLAYER bot waypoint graph (docs/archive/multiplayer/MP_PORT_PLAN.md S4; tracker F15): mpnav.bin, read by src/mp_nav.h mp_nav_parse.

DEPARTURE (bots: ; OpenCE has no bots and its AI paths over sbsp pathfinding surfaces the port does not export). PC side, from the map's
collision (collision.bin, the solid-leaf tree tools/assets/arena_bake.py Coll reads): a flood fill over a square grid from every netgame point (the player
starting locations, the netgame flags: teleporter ends, CTF / oddball / race spots, and the item spots), so a room reached only by a teleporter or holding
only a pickup still gets nodes. A cell is a node when a body can stand there (standable: the cyborg's own footprint, not arena_bake's wider one); two cells link WALK when the floor steps at most STEP_UP and a chest-high
ray between them is clear; a cell with no floor within STEP_UP but one up to DROP_MAX below links DROP one way (a jump down, no way back up).
Each teleporter pair (netgame flags, export_netgame.teleporter_pairs) links the node nearest its source to the node nearest its target (TELEPORT).
At most MP_NAV_MAX nodes (or the map's MAP_NODE_CAP): the finest grid step that fits (STEPS, 1 wu up): a small tight map (Chiron, Lockout) gets a fine graph, a big one (Sidewinder) the
coarsest it needs. All numbers HYPOTHESIS until a boot shows bots walking the map.

Format (little endian), version 1: header 12 B 'MPN1', u16 version, u16 nodes, u16 links, u16 pad; nodes 16 B (f32 pos[3], u16 first link, u16 count),
links 8 B (u16 to, u8 kind, u8 pad, f32 cost) = mp_nav_node_t / mp_nav_link_t.
Run: python tools/assets/mp_nav_bake.py <collision .dcc> <mpgame.bin> <out mpnav.bin>
     python tools/assets/mp_nav_bake.py --map <name>   (build_map's mp-nav step: assets_build/<name>/bsp/<the one BSP>.dcc + mpgame.bin -> mpnav.bin)
     python tools/assets/mp_nav_bake.py --map <host> --arena <h2 map>   (a hosted Halo 2 map: assets_build/h2/<h2>/<h2>.dcc + <host>/mpgame_<h2>.bin
                                                                         -> <host>/mpnav_<h2>.bin)
SCENERY (#204 / nav audit 2026-11-09): the placed scenery, controls and light fixtures that are SOLID in a match (campaign/objcoll.pak + placements.json, the same set and
transform as src/level.c add_object_collision: euler_ce_rotation, objcoll_add) join the BSP in every solid test, so a node never sits in a tree or a rock and a link never
runs through one. `--no-scenery` bakes from the BSP alone (the bytes of before). A hosted Halo 2 map has no placements: it is always BSP only.
PRUNE (#204 part 2): a sink strongly connected piece (no link leaves it) that is small (<= PRUNE_PIECE of the nodes) and holds no start / flag / item node is a pit a drop link falls into:
bots would take the drop and never leave; prune_dead_ends removes it (and what then only leads into it), under two guards: it is skipped whole when it would remove more than PRUNE_MAX of
the nodes or push any start / flag / item point more than NEAR_MAX wu from its nearest node. A big sink (the lowest deck of a map of drops) is never touched. `--no-prune` keeps the nodes.
POCKETS: a start / flag / item point the graph does not serve gets a fine (0.5 wu) flood around it and the cheapest route to the biggest piece joins the graph as thinned waypoints
(pocket_routes, at most POCKET_MAX = 7% of the nodes and never past MP_NAV_MAX; `--no-pockets` skips it): the bloodgulch flag rooms are reached by two 0.72 wu side passages the 5 wu cells step over.
THIN WALLS: the flood's ray steps 0.25 wu, so it passes a wall or rail thinner than that and links
the two sides; the bot then pushes into the wall. thin_wall_links walks every walk, crouch and
drop link again with a 0.05 wu ray (THIN_STEP, also used in link_kind) and cuts a shut one, unless
its far node could then not be reached from its near node any other way (train_drop's guard). The
bake prints how many links it cut and kept.
LADDERS (#227, her Boarding Action b7 play: "that map requires people to use them"): a collision surface with the CLIMBABLE flag (BIPMOVE_SURFACE_CLIMBABLE, the .dcm surface bits: the real
mover treats a contact with it as walkable, bipmove.c) is a ladder; the .dcc the baker flood reads is solid-only, so a ladder was a wall: no node in the shaft, no way up. Per ladder the
landings (a standable floor point in front of it at each level its surfaces span), a SHAFT node on the ladder between two landings, and links landing <-> shaft <-> landing both ways, kind
WALK with the link's pad byte = 2 (the file; an old reader just sees a walk: the bot pushes into the ladder face and the mover climbs), cost = the climb height x CLIMB_COST. Ladder nodes
come FIRST: the grid's node cap is lowered by them (MP_NAV_MAX 1024 is the hard array); `--no-ladders` = none.
CROUCH LINKS: a cell no standing body fits but a crouched one does (a beam 0.5-0.55 wu over the floor: the bloodgulch base flag rooms) gets a crouched node, and the WALK links that touch one are
written as kind WALK with the link's pad byte = 1: the bot crouches while it follows the link (the reader ignores the pad: an older image's bot just walks upright). `--no-crouch` = none.
tools/assets/mp_nav_verify.py reports what is left."""
import json
import math
import struct
import sys
from pathlib import Path

import numpy as np

import export_netgame

MP_NAV_MAX = 1024   # src/mp_nav.h MP_NAV_MAX (tests/test_mp_nav_bake.py holds them equal)
LINK_WALK, LINK_DROP, LINK_JUMP, LINK_TELEPORT = 0, 1, 2, 3
LINK_CLIMB = 5          # in memory only: a ladder link; the file writes kind WALK (0) with the link's pad byte = 2 (mp_nav.h mp_nav_link_t.pad: the reader ignores it)
LINK_WALK_CROUCH = 4   # in memory only: a WALK link the body takes CROUCHED; the file writes kind WALK (0) with the link's pad byte = 1 (mp_nav.h mp_nav_link_t.pad: the reader ignores it)
MAP_NODE_CAP = {   # a map's own node cap under MP_NAV_MAX: the nav file sits on the heap for the match (Lead 2026-11-03)
    "bloodgulch": 560,   # 524 nodes at 5.0 wu, 36.7 KB with the #40 ledge links (469 nodes, 31.7 KB before; 512 would coarsen it to 6.0 wu), reach 97 %: 3.5 wu (978 nodes, 71.6 KB) reaches no more (Lead 11-07)
    # "sidewinder": 512,   # the fallback if the boot's end-load heap < 2 MB (Slayer vehicles, both bodies): 383 nodes at 5.0 wu, 24.2 KB, reach 90 %
}
STEP_UP = 0.6        # wu a walk link may rise or fall between neighbour cells (HYPOTHESIS: biped step + slope at 2 wu cells)
DROP_MAX = 3.0       # wu a one-way drop may fall
DROP_LAND_BACK = 2.5  # wu before a drop's end node whose floor must not lie below the node's
DROP_LAND_STEP = 0.5  # wu between the floor samples of that stretch
CHEST = 0.5          # wu above the floor the link ray runs
TELEPORT_COST = 1.0
STEPS = (1.0, 1.5, 2.0, 2.5, 3.0, 3.5, 4.0, 5.0, 6.0, 8.0, 10.0, 12.0)   # 1.0 / 1.5 / 3.5: Senior 2026-11-03 (Chiron 7 nodes at 2.0, Sidewinder 4.0 by the cap)
NAV_FOOT = 0.2       # wu: the body's ring: the cyborg_mp biped's collision radius (its biped tag in the retail bloodgulch.map, CONFIRMED 11-03). arena_bake.standable's 0.4 floor ring failed 25 of 59 Chiron starts
NAV_HEAD = (0.05, 0.4, 0.65)   # wu over the floor that must be open: under the biped's standing collision height 0.7 (tag, CONFIRMED)
NAV_WAIST = 0.4      # wu over the floor where the ring must be clear of walls
# CROUCH LINKS (nav audit, her bloodgulch bases: low beams 0.5-0.55 wu over the floor between the doorway and the flag stand): the cyborg stands 0.7 wu and crouches to 0.5 (biped tag
# characters\cyborg_mp\cyborg_mp: standing / crouching collision height 0.7 / 0.5, radius 0.2, CONFIRMED). A crouched node is open at NAV_HEAD_CROUCH over its floor; the walls ring at
# NAV_WAIST_CROUCH; a link touching one runs its chest ray at CHEST_CROUCH and costs CROUCH_COST x its length (the crouch walk is slower).
NAV_HEAD_CROUCH = (0.05, 0.25, 0.45)
CROUCH_ABOVE = 0.4   # wu: how far over the hint the floor probe of a crouched cell starts (a ceiling 0.5 wu over the floor would otherwise swallow the start)
NAV_WAIST_CROUCH = 0.3
CHEST_CROUCH = 0.3
CROUCH_COST = 1.5
HEAD_CROUCH = NAV_HEAD_CROUCH[-1]   # wu: the second ray of a crouch link, at the crouched head (the chest ray alone let a 0.3-0.5 wu bar through: the b7 verify's scenery hits)
NAV_FLAT = 0.3       # wu the floor may vary under the ring (arena_bake.standable's)
NAV_OFFSETS = ((0.0, 0.0), (0.25, 0.0), (-0.25, 0.0), (0.0, 0.25), (0.0, -0.25), (0.25, 0.25), (-0.25, -0.25), (0.25, -0.25), (-0.25, 0.25))
# ^ where in its cell a node may sit (x step): the cell centre first; a bridge or a ledge narrower than the step still gets a node (Lockout, Chiron)
RING = ((NAV_FOOT, 0.0), (-NAV_FOOT, 0.0), (0.0, NAV_FOOT), (0.0, -NAV_FOOT), (0.7071 * NAV_FOOT, 0.7071 * NAV_FOOT), (-0.7071 * NAV_FOOT, -0.7071 * NAV_FOOT),
        (0.7071 * NAV_FOOT, -0.7071 * NAV_FOOT), (-0.7071 * NAV_FOOT, 0.7071 * NAV_FOOT))
NAV_SAMPLE = 0.25    # wu between the floor samples of a ramp walk (walkable)
NAV_RISE = 0.245    # wu the floor may rise or fall from one sample to the next: just under 45 degrees. The mover walks a floor with normal k >= 0.7071 (cyborg_mp maximum_slope_angle 0.7854; OpenCE units/bipeds.c:2821-2862, 2026-11-03), and a slope of exactly 45 degrees (0.25 per 0.25 wu) sits on that limit, where float rounding can stop it; 0.245 keeps a margin
NAV_STEP_FACE = 0.12   # wu the floor must jump within a fifth of a sample: a step face, not a slope
NAV_FACE_PARTS = 5
NAV_JUMP_STEP = 0.65   # wu a floor step may rise and still be jumped (bot jump top is 0.69)
NAV_RIM_REACH = 1.0    # wu a bot's jump carries it on past the step's top node
NAV_RIM_DROP = 1.0     # wu the floor may fall below the top node before it counts as a rim
NAV_RIM_STEP = 0.5     # wu between the floor samples past the top node
NEIGHBOURS = ((1, 0), (-1, 0), (0, 1), (0, -1), (1, 1), (1, -1), (-1, 1), (-1, -1))
HEADER = struct.Struct("<4s4H")
NODE = struct.Struct("<3fHH")
LINK = struct.Struct("<HBBf")
assert HEADER.size == 12 and NODE.size == 16 and LINK.size == 8


SCENERY_GRID = 8.0   # wu: the broad phase of the placed solids (instance spheres by 8 wu cell)
PRUNE_PIECE = 0.05   # a sink piece bigger than this share of the nodes is a real area, never pruned
PRUNE_MAX = 0.10     # the prune is skipped whole when it would remove more than this share of the nodes
FLAG_CTF = export_netgame.FLAG_TYPES.index("ctf flag")   # mp_nav_verify gates it like a start
FLAG_HILL = export_netgame.FLAG_TYPES.index("hill flag")
HILL_FLAGS_MAX = 12  # src/mp_king.h MP_KING_MAX_POINTS: the hill flags one hill reads
NEAR_MAX = 3.0       # wu a start / flag / item point may be from its nearest node (mp_nav_verify FAR; the prune guard)


def _matmul(a, b):
    return [[sum(a[i][k] * b[k][j] for k in range(3)) for j in range(3)] for i in range(3)]


def world_to_model(yaw, pitch, roll):
    """src/euler_ce.h euler_ce_rotation: M = Rx(roll) Ry(-pitch) Rz(yaw) (r = M, objcoll_add keeps rt = r^T): returns M^T as rows, the world -> model rotation."""
    cy, sy, cp, sp, cr, sr = math.cos(yaw), math.sin(yaw), math.cos(-pitch), math.sin(-pitch), math.cos(roll), math.sin(roll)
    rx = [[1, 0, 0], [0, cr, -sr], [0, sr, cr]]
    ry = [[cp, 0, sp], [0, 1, 0], [-sp, 0, cp]]
    rz = [[cy, -sy, 0], [sy, cy, 0], [0, 0, 1]]
    m = _matmul(_matmul(rx, ry), rz)
    return [[m[j][i] for j in range(3)] for i in range(3)]


class PartTree:
    """One object collision part: the DCCB blob's solid-leaf tree (convert_collision.py format, as arena_bake.Coll), lists not numpy (called per sample)."""
    LEAF, NONE = 0x80000000, 0xFFFFFFFF

    def __init__(self, blob):
        if blob[:4] != b"DCCB":
            raise ValueError("an objcoll part is not a DCCB blob")
        _ver, nn, pn = struct.unpack_from("<III", blob, 4)
        self.nodes = [struct.unpack_from("<III", blob, 16 + 12 * i) for i in range(nn)]
        off = 16 + ((nn * 12 + 15) & ~15)
        self.planes = [struct.unpack_from("<4f", blob, off + 16 * i) for i in range(pn)]

    def solid(self, p):
        n, nodes, planes, LEAF, NONE = 0, self.nodes, self.planes, self.LEAF, self.NONE
        while n != NONE and not (n & LEAF):
            plane, back, front = nodes[n]
            a, b, c, d = planes[plane]
            n = front if a * p[0] + b * p[1] + c * p[2] - d >= 0 else back
        return n == NONE


def load_scenery(map_dir):
    """[(pos, world -> model rows, radius, [(to_node 3 rows of 4, PartTree)])] of the map's solid placements, [] when it has no objcoll.pak / placements.json.
    Kinds 0 scenery, 6 control, 7 light fixture whose model has a coll tag (the pak's models); a not-automatic, disabled or hidden placement is not solid (add_object_collision)."""
    d = Path(map_dir)
    pak, pl = d / "campaign" / "objcoll.pak", d / "placements.json"
    if not pak.is_file() or not pl.is_file():
        return []
    import convert_object_collision as occ
    models = {}
    for tag, lo, hi, parts in occ.read_pak(pak.read_bytes()):
        radius = math.sqrt(sum(max(abs(lo[k]), abs(hi[k])) ** 2 for k in range(3))) + 0.3
        models[tag] = (radius, [([list(m[0:4]), list(m[4:8]), list(m[8:12])], PartTree(blob)) for m, blob in parts])
    out = []
    for row in json.loads(pl.read_text(encoding="utf-8")):
        if row["kind"] not in ("scenery", "control", "light fixture") or row["model_tag"] not in models:
            continue
        if row.get("not_automatic") or row.get("pl_disabled") or row.get("pl_hidden"):
            continue
        radius, parts = models[row["model_tag"]]
        out.append((tuple(row["pos"]), world_to_model(*row["rot"]), radius, parts))
    return out


class SceneryIndex:
    """The placed solids by 8 wu cell: solid(p) is True inside any part of any instance (scale 1, as every MP placement)."""

    def __init__(self, scenery):
        self.cells = {}
        for inst in scenery:
            pos, _rt, radius, _parts = inst
            for i in range(int((pos[0] - radius) // SCENERY_GRID), int((pos[0] + radius) // SCENERY_GRID) + 1):
                for j in range(int((pos[1] - radius) // SCENERY_GRID), int((pos[1] + radius) // SCENERY_GRID) + 1):
                    self.cells.setdefault((i, j), []).append(inst)

    def solid(self, p):
        near = self.cells.get((int(p[0] // SCENERY_GRID), int(p[1] // SCENERY_GRID)))
        if not near:
            return False
        for pos, rt, radius, parts in near:
            dx, dy, dz = p[0] - pos[0], p[1] - pos[1], p[2] - pos[2]
            if dx * dx + dy * dy + dz * dz > radius * radius:
                continue
            m = (rt[0][0] * dx + rt[0][1] * dy + rt[0][2] * dz, rt[1][0] * dx + rt[1][1] * dy + rt[1][2] * dz, rt[2][0] * dx + rt[2][1] * dy + rt[2][2] * dz)
            for a, tree in parts:
                if tree.solid((a[0][0] * m[0] + a[0][1] * m[1] + a[0][2] * m[2] + a[0][3], a[1][0] * m[0] + a[1][1] * m[1] + a[1][2] * m[2] + a[1][3],
                               a[2][0] * m[0] + a[2][1] * m[1] + a[2][2] * m[2] + a[2][3])):
                    return True
        return False


def scenery_coll(path, scenery):
    """arena_bake.Coll of the BSP at `path` whose solid() also counts the placed solids: floor, ray_clear and every test of this file go through it."""
    import arena_bake
    index = SceneryIndex(scenery)

    class SceneryColl(arena_bake.Coll):
        def solid(self, p):
            return arena_bake.Coll.solid(self, p) or index.solid(p)
    return SceneryColl(Path(path))


def standable(coll, x, y, z):
    """A body stands at (x, y) on the floor z (the caller found it under the centre): open air at NAV_HEAD over the centre, no wall inside the NAV_FOOT ring at
    NAV_WAIST, and the floor under the ring, where it has one, within NAV_FLAT of z. A ring point over air is fine (a bridge, a ledge: a biped stands on its
    centre); arena_bake.standable wants floor under a 0.4 wu square, wider than the body."""
    if any(coll.solid((x, y, z + h)) for h in NAV_HEAD):
        return False
    if any(coll.solid((x + dx, y + dy, z + NAV_WAIST)) for dx, dy in RING):
        return False
    for dx, dy in RING:
        f = coll.floor(x + dx, y + dy, z, below=0.8, above=0.5)
        if f is not None and abs(f - z) > NAV_FLAT:
            return False
    return True


def standable_crouched(coll, x, y, z):
    """standable() for the crouched body: the head samples NAV_HEAD_CROUCH (open to 0.45 wu), the wall ring at NAV_WAIST_CROUCH."""
    if any(coll.solid((x, y, z + h)) for h in NAV_HEAD_CROUCH):
        return False
    if any(coll.solid((x + dx, y + dy, z + NAV_WAIST_CROUCH)) for dx, dy in RING):
        return False
    for dx, dy in RING:
        f = coll.floor(x + dx, y + dy, z, below=0.8, above=CROUCH_ABOVE)
        if f is not None and abs(f - z) > NAV_FLAT:
            return False
    return True


def walkable(coll, a, b):
    """The floor from a to b, sampled every NAV_SAMPLE wu, never rises or falls more than NAV_RISE from one sample to the next: a ramp or stairs a body walks
    up and down, whatever the total rise (STEP_UP alone made Boarding Action's ramps one-way drops at 2 wu cells)."""
    n = max(int(math.ceil(math.dist(a[:2], b[:2]) / NAV_SAMPLE)), 1)
    prev = a[2]
    for s in range(1, n + 1):
        t = s / n
        f = coll.floor(a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t, prev, below=NAV_RISE + 0.05, above=NAV_RISE + 0.05)
        if f is None or abs(f - prev) > NAV_RISE:
            return False
        prev = f
    return abs(prev - b[2]) <= NAV_RISE


NAV_TIGHT_COST = 3.0   # x its length: a WALK link a body clips (body_clear) costs this much more, so a route goes round it when it can (Lead 11-07: no start-to-item route lost)


def body_clear(coll, a, b, waist=NAV_WAIST):
    """#40 cause 3 (Junior's bot logs: 700 random WALK links, the 0.2 wu ring clipped a wall corner on chillout 8.7 %, bloodgulch 4.4 %, prisoner 2.7 %): the walk
    from floor point a to floor point b is open for the whole body, not only the chest ray the link already passed: two rays NAV_FOOT either side of it at NAV_WAIST,
    where standable checks the ring at both ends. Dropping the links that fail lost start-to-item routes on 6 of 16 graphs (a doorway, a ramp side), so they stay,
    priced NAV_TIGHT_COST: a bot takes one only when there is no other way."""
    dx, dy = b[0] - a[0], b[1] - a[1]
    d = math.hypot(dx, dy)
    if d < 1.0e-6:
        return True
    sx, sy = -dy / d * NAV_FOOT, dx / d * NAV_FOOT
    return all(coll.ray_clear((a[0] + k * sx, a[1] + k * sy, a[2] + waist), (b[0] + k * sx, b[1] + k * sy, b[2] + waist)) for k in (1.0, -1.0))


def seed_points(starts, flags, items):
    """Every netgame point the flood starts from (export_netgame.unpack rows): starts, flags, item spots; positions only."""
    return [tuple(s[0]) for s in starts] + [tuple(f[0]) for f in flags] + [tuple(i[0]) for i in items]


def cell_point(coll, i, j, step, z, standable, offsets, below, above):
    """The first point of cell (i, j) (offsets x step from its centre) with a floor near z a body stands on: (x, y, floor z), or None."""
    for ox, oy in offsets:
        x, y = (i + ox) * step, (j + oy) * step
        f = coll.floor(x, y, z, below=below, above=above)
        if f is not None and standable(coll, x, y, f):
            return x, y, f
    return None


def flood(coll, seeds, step, standable, limit, offsets=((0.0, 0.0),), ramps=False, body=False, crouch=None, region=None):
    """{(i, j, level): (x, y, z)} cells reachable from the seed points, and [(a, b, kind, cost)] links. level tells floors apart at one (i, j)
    (a base's floors): the cell key is its z rounded to 1 wu. A node sits at the first standable point of its cell (offsets; the default: the centre only).
    ramps: a WALK link is any walkable floor (a ramp up a whole step), not only a rise within STEP_UP. body: a WALK link that fails body_clear costs NAV_TIGHT_COST x.
    #40: a cell also links to the point of ITS OWN floor (cell_point with a STEP_UP reach down) when the first pick sits on another floor: a ledge or deck narrower than the
    cell has its point off the cell centre, where the first pick found the floor below (the lockout deck pairs, 2 bots stuck: both cells linked one way only, a drop back). Both links stay.
    crouch: a standable test for the CROUCHED body (standable_crouched): a cell no standing body fits gets a crouched node, and a WALK link that touches one is LINK_WALK_CROUCH (the chest ray and
    the body ring at the crouched heights). None: no crouched node (the bake of before). region = (x, y, radius): the flood never leaves that circle (pocket_routes).
    Stops early (returns None) past limit nodes."""
    def key(i, j, z):
        return (i, j, round(z))

    crouched = set()   # keys of the cells whose node is a crouched one

    def point(i, j, z, below, above):
        """(point, crouched) of a cell: the standing pick first, the crouched one only when no standing body fits."""
        got = cell_point(coll, i, j, step, z, standable, offsets, below, above)
        if got is not None or crouch is None:
            return got, False
        return cell_point(coll, i, j, step, z, crouch, offsets, below, min(above, CROUCH_ABOVE)), True   # under a low ceiling the floor probe must start below it

    cells, links, todo = {}, [], []
    for sx, sy, sz in seeds:
        i, j = round(sx / step), round(sy / step)
        p, pc = point(i, j, sz, 1.5, 1.0)
        if p is None:
            continue
        k = key(i, j, p[2])
        if k not in cells:
            cells[k] = p
            todo.append(k)
            if pc:
                crouched.add(k)
    seen_links = set()
    while todo:
        k = todo.pop()
        x, y, z = cells[k]
        for di, dj in NEIGHBOURS:
            i, j = k[0] + di, k[1] + dj
            if region is not None and (i * step - region[0]) ** 2 + (j * step - region[1]) ** 2 > region[2] ** 2:
                continue
            gots = []
            for below in (DROP_MAX, STEP_UP):   # #40: the old pick (any floor down to a drop), then this floor's own point when that is another floor (a ledge beside a floor below)
                got = None
                for above in ((STEP_UP, step) if ramps and step > STEP_UP else (STEP_UP,)):   # the floor at a step's height first, then one a ramp up away
                    p, pc = point(i, j, z, below, above)
                    if p is None:
                        continue
                    known = cells.get(key(i, j, p[2]))
                    nx, ny, nz = known or p   # a cell already placed keeps its point
                    cr = pc or k in crouched or key(i, j, nz) in crouched   # a crouched end: the whole link is taken crouched
                    ch = CHEST_CROUCH if cr else CHEST
                    walk = LINK_WALK_CROUCH if cr else LINK_WALK
                    rise = nz - z
                    a, b = (x, y, z + ch), (nx, ny, nz + ch)
                    clear = coll.ray_clear(a, b) and (not cr or coll.ray_clear((x, y, z + HEAD_CROUCH), (nx, ny, nz + HEAD_CROUCH)))
                    if not clear and not cr and crouch is not None:   # two standing ends with a beam between them (the bloodgulch flag room): the same link crouched
                        ac, bc = (x, y, z + CHEST_CROUCH), (nx, ny, nz + CHEST_CROUCH)
                        if coll.ray_clear(ac, bc) and coll.ray_clear((x, y, z + HEAD_CROUCH), (nx, ny, nz + HEAD_CROUCH)):
                            cr, ch, walk, a, b, clear = True, CHEST_CROUCH, LINK_WALK_CROUCH, ac, bc, True
                    if ramps and clear and walkable(coll, (x, y, z), (nx, ny, nz)):
                        got = (nx, ny, nz, walk, pc)
                    elif rise > STEP_UP:
                        continue
                    elif rise >= -STEP_UP:
                        if clear:
                            got = (nx, ny, nz, walk, pc)
                    elif (coll.ray_clear(a, (nx, ny, z + ch))
                            and drop_lands(coll, (x, y, z), (nx, ny, nz))):
                        # a drop: clear over the edge, open air, lands on the node's floor
                        got = (nx, ny, nz, LINK_DROP, pc)
                    if got:
                        break
                if got and all(key(i, j, g[2]) != key(i, j, got[2]) for g in gots):
                    gots.append(got)
            for got in gots:
                nx, ny, nz, kind, pc = got
                nk = key(i, j, nz)
                if nk not in cells:
                    if len(cells) >= limit:
                        return None
                    cells[nk] = (nx, ny, nz)
                    todo.append(nk)
                    if pc:
                        crouched.add(nk)
                cost = math.dist((x, y, z), (nx, ny, nz))
                if kind == LINK_WALK_CROUCH:
                    cost *= CROUCH_COST
                if body and kind in (LINK_WALK, LINK_WALK_CROUCH) and not body_clear(coll, (x, y, z), (nx, ny, nz), NAV_WAIST_CROUCH if kind == LINK_WALK_CROUCH else NAV_WAIST):
                    cost *= NAV_TIGHT_COST
                if (k, nk) not in seen_links:
                    seen_links.add((k, nk))
                    links.append((k, nk, kind, cost))
    return cells, links


def build(coll, seeds, standable, teleports=(), max_nodes=MP_NAV_MAX, steps=STEPS, offsets=((0.0, 0.0),), ramps=False, body=False, crouch=None, region=None):
    """(nodes [(x, y, z)], links per node [[(to, kind, cost)]], step) at the finest step that fits max_nodes. teleports: [((x, y, z) from, (x, y, z) to)].
    region (x, y, radius): the flood stays inside that circle (#410: a FIREFIGHT contract piece, arena_bake.piece_nav); None: the whole map (every MP bake)."""
    for step in steps:
        got = flood(coll, seeds, step, standable, max_nodes, offsets, ramps, body, crouch, region)
        if got is None:
            continue
        cells, links = got
        order = sorted(cells)   # stable node numbering: by grid key
        index = {k: n for n, k in enumerate(order)}
        nodes = [cells[k] for k in order]
        out = [[] for _ in nodes]
        for a, b, kind, cost in links:
            out[index[a]].append((index[b], kind, cost))
        for src, dst in teleports:
            if not nodes:
                break
            sa, sb = nearest(nodes, src), nearest(nodes, dst)
            if sa != sb:
                out[sa].append((sb, LINK_TELEPORT, TELEPORT_COST))
        for row in out:
            row.sort()
        return nodes, out, step
    raise ValueError(f"no grid step in {steps} fits {max_nodes} nodes")


def nearest(nodes, p):
    """As mp_nav_nearest: height x3."""
    return min(range(len(nodes)), key=lambda n: (nodes[n][0] - p[0]) ** 2 + (nodes[n][1] - p[1]) ** 2 + (3.0 * (nodes[n][2] - p[2])) ** 2)


def components(out):
    """Strongly connected components (iterative Tarjan): [component id per node], count."""
    n = len(out)
    index, low, comp = [-1] * n, [0] * n, [-1] * n
    on, stack, counter, ncomp = [False] * n, [], 0, 0
    for root in range(n):
        if index[root] != -1:
            continue
        work = [(root, 0)]
        while work:
            v, i = work.pop()
            if i == 0:
                index[v] = low[v] = counter
                counter += 1
                stack.append(v)
                on[v] = True
            recurse = False
            for k in range(i, len(out[v])):
                w = out[v][k][0]
                if index[w] == -1:
                    work.append((v, k + 1))
                    work.append((w, 0))
                    recurse = True
                    break
                if on[w]:
                    low[v] = min(low[v], index[w])
            if recurse:
                continue
            if low[v] == index[v]:
                while True:
                    w = stack.pop()
                    on[w] = False
                    comp[w] = ncomp
                    if w == v:
                        break
                ncomp += 1
            if work:
                u = work[-1][0]
                low[u] = min(low[u], low[v])
    return comp, ncomp


def reach(out, start):
    seen, todo = {start}, [start]
    while todo:
        v = todo.pop()
        for w, _k, _c in out[v]:
            if w not in seen:
                seen.add(w)
                todo.append(w)
    return seen


def _drop_nodes(nodes, out, dead):
    index = {}
    for v in range(len(nodes)):
        if v not in dead:
            index[v] = len(index)
    return ([nodes[v] for v in range(len(nodes)) if v not in dead],
            [sorted((index[w], k, c) for w, k, c in out[v] if w not in dead) for v in range(len(nodes)) if v not in dead])


def prune_dead_ends(nodes, out, seeds=()):
    """(nodes, out, removed): removes the TRUE SINK pieces that are small and hold no seed. A sink is a strongly connected piece no link leaves (a pit a drop link falls into, a
    ledge with one way down); small = at most PRUNE_PIECE of the nodes; a seed is the nearest node of a start / flag / item point (`seeds`: the points), a piece that holds one stays.
    Repeats while a piece goes (what only led into the pit is a sink then). b3 log: 17 of 24 'BOT stuck' rows at ONE spot, the bloodgulch red base: a drop link into the 2 x 2 wu pit under
    the flag pad (z -0.3, no way out, 'route 0/0 goal -1'). A big sink (the lowest deck of a map of one-way drops) and the spawn decks stay: Parity's review of the first version (a biggest-piece
    rule) took boardingaction from 723 to 84 nodes. Two guards: more than PRUNE_MAX of the nodes would go, or a point would end up further than NEAR_MAX from its nearest node: the graph is
    returned as it was (removed 0)."""
    total = len(nodes)
    if not total:
        return nodes, out, 0
    protected = {nearest(nodes, p) for p in seeds}
    cur_nodes, cur_out, protect = list(nodes), [list(r) for r in out], set(protected)
    labels = list(range(total))   # the original number of each remaining node
    while True:
        comp, ncomp = components(cur_out)
        size = [0] * ncomp
        leaves = [False] * ncomp
        for v, c in enumerate(comp):
            size[c] += 1
        for v, row in enumerate(cur_out):
            if any(comp[w] != comp[v] for w, _k, _c in row):
                leaves[comp[v]] = True
        held = {comp[v] for v in range(len(cur_nodes)) if labels[v] in protect}
        gone = {c for c in range(ncomp) if not leaves[c] and size[c] <= PRUNE_PIECE * total and c not in held}
        if not gone:
            break
        dead = {v for v, c in enumerate(comp) if c in gone}
        cur_nodes, cur_out = _drop_nodes(cur_nodes, cur_out, dead)
        labels = [labels[v] for v in range(len(labels)) if v not in dead]
    removed = total - len(cur_nodes)
    if not removed:
        return nodes, out, 0
    if removed > PRUNE_MAX * total:
        return nodes, out, 0
    def far(ns, p):
        n = nearest(ns, p)
        return ((ns[n][0] - p[0]) ** 2 + (ns[n][1] - p[1]) ** 2 + (ns[n][2] - p[2]) ** 2) ** 0.5 > NEAR_MAX
    if any(far(cur_nodes, p) and not far(nodes, p) for p in seeds):
        return nodes, out, 0
    return cur_nodes, cur_out, removed


def cut_sink_entries(nodes, out, seeds=()):
    """(out, cut): a small sink piece (<= PRUNE_PIECE of the nodes, no link leaves it) that HOLDS a start / flag / item node keeps its nodes (the item stays in the graph) but loses the DROP
    links that fall into it from outside: a bot cannot take the drop and be stuck (mp_nav_verify: TRAP -> ISLAND, an item on a ledge the bots do not fetch). A big sink is a real area: never touched."""
    total = len(nodes)
    if not total:
        return out, 0
    comp, ncomp = components(out)
    size = [0] * ncomp
    leaves = [False] * ncomp
    for c in comp:
        size[c] += 1
    for v, row in enumerate(out):
        if any(comp[w] != comp[v] for w, _k, _c in row):
            leaves[comp[v]] = True
    sinks = {c for c in range(ncomp) if not leaves[c] and size[c] <= PRUNE_PIECE * total}
    held = {comp[nearest(nodes, p)] for p in seeds} & sinks
    if not held:
        return out, 0
    cut, new = 0, []
    for v, row in enumerate(out):
        keep = [(w, k, c) for w, k, c in row if not (comp[w] in held and comp[v] != comp[w] and k == LINK_DROP)]
        cut += len(row) - len(keep)
        new.append(keep)
    return new, cut


POCKET_STEP = 0.5     # wu: the fine grid of a pocket (a doorway 0.72 wu wide has a cell centre in it)
POCKET_RADIUS = 6.0   # wu around an unserved point the fine flood may roam
POCKET_JOIN = 1.5     # wu: a fine cell this close (3D) to a coarse node is joined to it
POCKET_SPACING = 1.5  # wu: the waypoints kept along a pocket route are at least this far apart unless the straight link fails
POCKET_MAX = 0.07     # the pockets of a map add at most this share of its nodes (nodes ~ 20 B: the heap gate is untouched); never past MP_NAV_MAX (src/mp_nav.h: the reader's array size, a hard limit)
POCKET_MIN = 8        # ... but always room for 8 (a toy graph in a test)


def drop_lands(coll, a, b):
    """A drop to b lands on b's own floor: along the last DROP_LAND_BACK wu before b no floor lies
    more than STEP_UP under b's, so the body that lands walks on to b. A lower floor in front of
    the node (the node sits on a ledge or pad) is no landing."""
    run = math.hypot(b[0] - a[0], b[1] - a[1])
    back = DROP_LAND_BACK
    while back > 0.0 and run > back:
        t = (run - back) / run
        x = a[0] + (b[0] - a[0]) * t
        y = a[1] + (b[1] - a[1]) * t
        floor = coll.floor(x, y, a[2], below=DROP_MAX + 0.5, above=0.5)
        if floor is not None and floor < b[2] - STEP_UP:
            return False
        back -= DROP_LAND_STEP
    return True


def link_kind(coll, a, b):
    """The link a body takes from floor point a to floor point b, as flood(): LINK_WALK, LINK_WALK_CROUCH (the chest ray only clear crouched), LINK_DROP, or None."""
    rise = b[2] - a[2]
    if rise > STEP_UP and not walkable(coll, a, b):
        return None
    for ch, kind in ((CHEST, LINK_WALK), (CHEST_CROUCH, LINK_WALK_CROUCH)):
        a_c, b_c = (a[0], a[1], a[2] + ch), (b[0], b[1], b[2] + ch)
        clear = coll.ray_clear(a_c, b_c, THIN_STEP)
        if clear and (walkable(coll, a, b) or -STEP_UP <= rise <= STEP_UP):
            if kind == LINK_WALK_CROUCH and not coll.ray_clear((a[0], a[1], a[2] + HEAD_CROUCH), (b[0], b[1], b[2] + HEAD_CROUCH)):
                continue   # the crouched head does not pass
            return kind
        if (rise < -STEP_UP and rise >= -DROP_MAX
                and coll.ray_clear(a_c, (b[0], b[1], a[2] + ch), THIN_STEP)
                and drop_lands(coll, a, b)):
            return LINK_DROP
    return None


def _dijkstra(adj, start):
    import heapq
    dist, prev, heap = {start: 0.0}, {}, [(0.0, start)]
    while heap:
        d, v = heapq.heappop(heap)
        if d > dist.get(v, 1e30):
            continue
        for w, c in adj.get(v, ()):
            nd = d + c
            if nd < dist.get(w, 1e30):
                dist[w], prev[w] = nd, v
                heapq.heappush(heap, (nd, w))
    return dist, prev


def pocket_routes(coll, nodes, out, seeds, flags=0, budget=None):
    """(nodes, out, added, dropped): a start / flag / item point the graph does not serve (its nearest node further than NEAR_MAX, or a node the biggest piece cannot reach both ways) gets a
    FINE flood (POCKET_STEP, inside POCKET_RADIUS, crouched cells included) from its own floor point; the fine cells are joined to the coarse nodes around them; the cheapest route from the
    point to the coarse nodes that DO belong to the biggest piece is thinned to waypoints (string pulling: a waypoint where the straight link link_kind finds both ways fails, else every
    POCKET_SPACING) and only those join the graph, with the links both ways. Her bloodgulch bases: the flag room is reached by two 0.72 wu side passages the 5 wu cells and the 0.25 offsets
    step over (the retail free-space scan: x 93.04..93.8 and 97.2..97.98 at body height; floor_arrow scenery marks their centres). A pocket with no route is left as it was. At most POCKET_MAX of
    the original nodes are added in all; a pocket is built whole or not at all (dropped = [(point, nodes it needed)]), the caller passes the flags first, then the starts, then the items."""
    if not nodes:
        return nodes, out, 0, []
    nodes, out = list(nodes), [list(r) for r in out]
    if budget is None:   # budget: the nodes this call may add; None: the POCKET_MAX share
        budget = max(POCKET_MIN, int(POCKET_MAX * len(nodes)))
    budget = min(budget, MP_NAV_MAX - len(nodes))   # MP_NAV_MAX: pack() refuses more
    comp, ncomp = components(out)
    sizes = [0] * ncomp
    for c in comp:
        sizes[c] += 1
    big = max(range(ncomp), key=lambda c: sizes[c])
    rep_node = next(v for v in range(len(nodes)) if comp[v] == big)
    rev = [[] for _ in out]
    for v, row in enumerate(out):
        for w, k, c in row:
            rev[w].append((v, k, c))
    both = reach(out, rep_node) & reach(rev, rep_node)
    done, added, dropped = [], 0, []
    for sp in seeds:
        n = nearest(nodes, sp)
        if math.dist(nodes[n], sp) <= NEAR_MAX and n in both:
            continue
        if any(math.dist(sp, d) < POCKET_RADIUS / 2 for d in done):
            continue   # the pocket of the point before already looked around here
        done.append(sp)
        if added >= budget and len(done) > flags:   # the cap is spent: only the flag pockets (the first `flags` points) still look, to say what they would need
            dropped.append((sp, 0))
            continue
        spot = None
        for ring in (0.0, 0.5, 1.0, 1.5):
            for ox, oy in ((0.0, 0.0),) if ring == 0.0 else ((ring * math.cos(a * math.pi / 4), ring * math.sin(a * math.pi / 4)) for a in range(8)):
                f = coll.floor(sp[0] + ox, sp[1] + oy, sp[2], below=1.0, above=0.5)
                if f is not None and (standable(coll, sp[0] + ox, sp[1] + oy, f) or standable_crouched(coll, sp[0] + ox, sp[1] + oy, f)):
                    spot = (sp[0] + ox, sp[1] + oy, f)
                    break
            if spot:
                break
        if spot is None:
            continue
        got = flood(coll, [spot], POCKET_STEP, standable, 4000, ramps=True, body=True, crouch=standable_crouched, region=(spot[0], spot[1], POCKET_RADIUS))
        if got is None:
            continue
        cells, links = got
        if not cells:   # the point's own cell has no standing / crouched spot at the fine grid: nothing to route
            continue
        pts = {("f", k): v for k, v in cells.items()}
        adj = {}
        for a_, b_, kind, cost in links:
            adj.setdefault(("f", a_), []).append((("f", b_), cost))
        coarse = [m for m in range(len(nodes)) if math.dist(nodes[m][:2], spot[:2]) <= POCKET_RADIUS + 1.0]
        for m in coarse:   # the coarse nodes join the fine graph both ways through the fine cells beside them
            for k, v in cells.items():
                if math.dist(v, nodes[m]) <= POCKET_JOIN:
                    lk = link_kind(coll, nodes[m], v)
                    kb = link_kind(coll, v, nodes[m])
                    if lk is not None:
                        adj.setdefault(("c", m), []).append((("f", k), math.dist(v, nodes[m])))
                    if kb is not None:
                        adj.setdefault(("f", k), []).append((("c", m), math.dist(v, nodes[m])))
        start = min(cells, key=lambda k: math.dist(cells[k], spot))
        dist, prev = _dijkstra(adj, ("f", start))
        targets = [("c", m) for m in coarse if m in both and ("c", m) in dist]
        if not targets:
            continue
        goal = min(targets, key=lambda t: dist[t])
        route, v = [], goal
        while v != ("f", start):
            route.append(v)
            v = prev[v]
        route.append(("f", start))
        route.reverse()
        pos = [pts[v] if v[0] == "f" else nodes[v[1]] for v in route]
        keep = [0]   # string pulling: the farthest later point both links still find, at least POCKET_SPACING on
        while keep[-1] < len(pos) - 1:
            i = keep[-1]
            j = len(pos) - 1
            while j > i + 1 and not (link_kind(coll, pos[i], pos[j]) is not None and link_kind(coll, pos[j], pos[i]) is not None and math.dist(pos[i], pos[j]) <= 4.0):
                j -= 1
            keep.append(j)
        wp = [route[i] for i in keep]
        need = sum(1 for v in wp if v[0] == "f")
        if added + need > budget:   # the pocket is built whole or not at all: no orphan waypoints behind (Parity's review)
            dropped.append((sp, need))
            continue
        base = len(nodes)
        ids, local = [], []
        for v in wp:
            if v[0] == "c":
                ids.append(v[1])
            else:
                ids.append(base + len(local))
                local.append(pts[v])
        all_nodes = nodes + local
        new_links = {}
        for a_, b_ in zip(ids, ids[1:]):
            for u, w in ((a_, b_), (b_, a_)):
                k = link_kind(coll, all_nodes[u], all_nodes[w])
                if k is not None:
                    new_links.setdefault(u, []).append((w, k, math.dist(all_nodes[u], all_nodes[w]) * (CROUCH_COST if k == LINK_WALK_CROUCH else 1.0)))
        fresh = range(base, base + len(local))
        if any(i not in new_links or not any(i == w for row in new_links.values() for w, _k, _c in row) for i in fresh):
            dropped.append((sp, need))   # a waypoint with no way in or no way out: not committed
            continue
        nodes = all_nodes
        out.extend([] for _ in local)
        for u, row in new_links.items():
            for w, k, c in row:
                if all(x[0] != w for x in out[u]):
                    out[u].append((w, k, c))
        for row in out:
            row.sort()
        added += len(local)
    return nodes, out, added, dropped


def far_gates(nodes, starts, flags):
    """The CTF flags and starts (the points mp_nav_verify gates) further than NEAR_MAX
    from their nearest node."""
    if not nodes:
        return []
    gates = [tuple(f[0]) for f in flags if f[2] == FLAG_CTF]
    gates += [tuple(st[0]) for st in starts]
    far = []
    for p in gates:
        if math.dist(nodes[nearest(nodes, p)], p) > NEAR_MAX:
            far.append(p)
    return far


def hill_centres(flags):
    """The point a bot walks to on each hill: the middle of the box around the hill's
    first HILL_FLAGS_MAX flags (src/mp_king.h mp_king_find_hill, by usage id)."""
    hills = {}
    for f in flags:
        if f[2] == FLAG_HILL:
            pts = hills.setdefault(f[3], [])
            if len(pts) < HILL_FLAGS_MAX:
                pts.append(f[0])
    centres = []
    for pts in hills.values():
        lo = [min(p[a] for p in pts) for a in range(3)]
        hi = [max(p[a] for p in pts) for a in range(3)]
        centres.append(tuple((lo[a] + hi[a]) * 0.5 for a in range(3)))
    return centres


def gate_pass(coll, nodes, out, starts, flags, lost):
    """(nodes, out, added, lost): a pocket for each start / CTF flag still FAR, allowed
    the room left under MP_NAV_MAX. A far point the pass skips is still reported."""
    far = far_gates(nodes, starts, flags)
    if not far:
        return nodes, out, 0, lost
    nodes, out, added, still = pocket_routes(coll, nodes, out, far, budget=MP_NAV_MAX)
    lost = [d for d in lost if d[0] not in far] + still
    for p in far_gates(nodes, starts, flags):
        if all(d[0] != p for d in lost):
            lost.append((p, 0))
    return nodes, out, added, lost


def serve_pockets(coll, nodes, out, starts, flags, items):
    """(nodes, out, added, gate_added, lost): the pockets in the usual order (flags,
    starts, items), then gate_pass. A map with no far start / CTF flag after the usual
    order is unchanged.

    A large map's many hill flags can spend the POCKET_MAX share before any start. If a
    start / CTF flag is still far, the pockets are built again from the same graph in a
    second order: the hill centres, the other flags, the starts, the hill flags, the
    items. That graph is kept when it leaves fewer far starts / CTF flags."""
    usual = [tuple(f[0]) for f in flags]
    others = [tuple(f[0]) for f in flags if f[2] != FLAG_HILL]
    hills = [tuple(f[0]) for f in flags if f[2] == FLAG_HILL]
    first = hill_centres(flags) + others
    pts_starts = [tuple(st[0]) for st in starts]
    pts_items = [tuple(i[0]) for i in items]
    orders = (
        (usual + pts_starts + pts_items, len(flags)),
        (first + pts_starts + hills + pts_items, len(first)),
    )
    best = None
    for seeds, nflags in orders:
        n1, o1, added, lost = pocket_routes(coll, nodes, out, seeds, nflags)
        n1, o1, gate_added, lost = gate_pass(coll, n1, o1, starts, flags, lost)
        far = len(far_gates(n1, starts, flags))
        if best is None or far < best[0]:
            best = (far, (n1, o1, added, gate_added, lost))
        if not far:
            break
    return best[1]


LADDER_MERGE_XY = 1.0    # wu: climbable surfaces whose centres are this close (horizontal) are one ladder (its stacked segments share an xy)
LADDER_LEVEL_MERGE = 0.3  # wu: surface z values this close are one level
LADDER_LANDING_RING = (0.6, 0.9, 1.2, 1.6)   # wu from the ladder centre: where a landing point is looked for (16 directions each)
LADDER_JOIN_REACH = 4.0   # wu: a landing node is linked to the grid nodes this close (horizontal) that link_kind accepts, up to LADDER_JOIN_LINKS each way
LADDER_JOIN_LINKS = 4
LADDER_HEIGHT_MAX = 6.0   # wu: two landings further apart than this are not one segment (the sidewinder ladders are 4.9 wu: one ladder, one climb)
CLIMB_COST = 2.0          # the route cost of a climb: its height x this (Lead 2026-11-09: a bot prefers the stairs)
PC_MP_MAPS = ("dangercanyon", "deathisland", "gephyrophobia", "icefields", "infinity", "timberland")
PC_LADDER_HEIGHT_MAX = 10.0   # Halo PC Infinity bridge ladders span 6.45 wu and 9.13 wu (vanilla Xbox/H2 stay at 6.0 wu)
PC_LADDER_JOIN_REACH = 6.5    # Halo PC Death Island 5 wu coarse grid: Red base ladder bottom sits 5.81 wu from nearest node
PC_ISLAND_FUSE_DIST = 2.8     # Halo PC: fuse pocket/ladder/ramp nodes to adjacent base islands (Ice Fields, Timberland, Danger Canyon)


def climbable_surfaces(dcm_path):
    """[[(x, y, z) ring vertices] ...] of every surface with the CLIMBABLE flag (BIPMOVE_SURFACE_CLIMBABLE = 4) in a .dcm (collision_features.Dcm, the reference reader)."""
    import collision_features
    dcm = collision_features.Dcm(Path(dcm_path).read_bytes())
    out = []
    for sid in range(dcm.ns):
        _plane, flags, _n, _mat, verts, _owners = dcm.surface(sid)
        if flags & 4:
            out.append([dcm.vertex(v) for v in verts])
    return out


def ladder_clusters(surfaces):
    """[{cx, cy, z0, z1, levels}] one per ladder: surfaces merged by the xy of their centres (union-find); levels = the distinct vertex z values (merged within LADDER_LEVEL_MERGE), ascending."""
    boxes = []
    for vs in surfaces:
        xs, ys, zs = [v[0] for v in vs], [v[1] for v in vs], [v[2] for v in vs]
        boxes.append(((min(xs) + max(xs)) / 2, (min(ys) + max(ys)) / 2, min(zs), max(zs), zs))
    parent = list(range(len(boxes)))

    def find(i):
        while parent[i] != i:
            parent[i] = parent[parent[i]]
            i = parent[i]
        return i
    for i in range(len(boxes)):
        for j in range(i):
            if math.hypot(boxes[i][0] - boxes[j][0], boxes[i][1] - boxes[j][1]) <= LADDER_MERGE_XY:
                parent[find(i)] = find(j)
    groups = {}
    for i in range(len(boxes)):
        groups.setdefault(find(i), []).append(boxes[i])
    ladders = []
    for members in groups.values():
        zs = sorted(z for m in members for z in m[4])
        levels = []
        for z in zs:
            if not levels or z - levels[-1][-1] > LADDER_LEVEL_MERGE:
                levels.append([z])
            else:
                levels[-1].append(z)
        ladders.append({"cx": sum(m[0] for m in members) / len(members), "cy": sum(m[1] for m in members) / len(members),
                        "z0": min(m[2] for m in members), "z1": max(m[3] for m in members), "levels": [sum(l) / len(l) for l in levels]})
    return sorted(ladders, key=lambda l: (l["cx"], l["cy"]))


def ladder_landings(coll, ladder):
    """[(floor z, (x, y, z))] the standable floor points in front of a ladder at the levels its surfaces span, nearest ring first; a level without one is left out."""
    found = []
    for level in ladder["levels"]:
        spot = None
        for ring in LADDER_LANDING_RING:
            for k in range(16):
                a = k * math.pi / 8
                x, y = ladder["cx"] + ring * math.cos(a), ladder["cy"] + ring * math.sin(a)
                f = coll.floor(x, y, level, below=0.4, above=0.4)
                if f is not None and abs(f - level) <= 0.4 and (standable(coll, x, y, f) or standable_crouched(coll, x, y, f)):
                    spot = (x, y, f)
                    break
            if spot:
                break
        if spot and (not found or spot[2] - found[-1][0] > LADDER_LEVEL_MERGE):
            found.append((spot[2], spot))
    return found


def ladder_plan(coll, dcm_path, max_height=LADDER_HEIGHT_MAX):
    """[(ladder, landings)] of a map: only ladders with two landings at most max_height apart count."""
    plan = []
    for ladder in ladder_clusters(climbable_surfaces(dcm_path)):
        landings = ladder_landings(coll, ladder)
        if any(b[0] - a[0] <= max_height for a, b in zip(landings, landings[1:])):
            plan.append((ladder, landings))
    return plan


def ladder_node_count(plan):
    """The nodes the plan adds at most: a landing and a shaft node per segment (landings shared)."""
    return sum(len(landings) + max(len(landings) - 1, 0) for _ladder, landings in plan)


def add_ladders(coll, nodes, out, plan, max_height=LADDER_HEIGHT_MAX, join_reach=LADDER_JOIN_REACH):
    """(nodes, out, added, segments): the ladder nodes and links (see the module doc, LADDERS). Landing nodes are joined to the grid nodes around them with link_kind, both ways."""
    nodes, out = list(nodes), [list(r) for r in out]
    grid = len(nodes)
    added = segments = 0
    for ladder, landings in plan:
        ids = []
        for floor_z, spot in landings:
            near = next((i for i in range(grid, len(nodes)) if math.dist(nodes[i], spot) < 0.3), None)
            if near is None:
                near = len(nodes)
                nodes.append(spot)
                out.append([])
                added += 1
                cands = sorted((((nodes[m][0] - spot[0]) ** 2 + (nodes[m][1] - spot[1]) ** 2, m) for m in range(grid)
                                if (nodes[m][0] - spot[0]) ** 2 + (nodes[m][1] - spot[1]) ** 2 <= join_reach ** 2 and abs(nodes[m][2] - spot[2]) <= 0.8))
                into = outof = 0
                for _d, m in cands:
                    if outof < LADDER_JOIN_LINKS:
                        k = link_kind(coll, spot, nodes[m])
                        if k is not None:
                            out[near].append((m, k, math.dist(spot, nodes[m]) * (CROUCH_COST if k == LINK_WALK_CROUCH else 1.0)))
                            outof += 1
                    if into < LADDER_JOIN_LINKS:
                        k = link_kind(coll, nodes[m], spot)
                        if k is not None:
                            out[m].append((near, k, math.dist(spot, nodes[m]) * (CROUCH_COST if k == LINK_WALK_CROUCH else 1.0)))
                            into += 1
            ids.append(near)
        for (z_a, _sa), (z_b, _sb), a, b in zip(landings, landings[1:], ids, ids[1:]):
            height = z_b - z_a
            if height > max_height or a == b:
                continue
            shaft = len(nodes)
            nodes.append((ladder["cx"], ladder["cy"], (z_a + z_b) / 2))
            out.append([])
            added += 1
            segments += 1
            cost = height * CLIMB_COST
            for u, w in ((a, shaft), (shaft, a), (shaft, b), (b, shaft)):
                out[u].append((w, LINK_CLIMB, cost / 2))   # two legs: the whole climb costs height x CLIMB_COST
        for row in out:
            row.sort()
    return nodes, out, added, segments


TRAIN_DIR = Path(__file__).resolve().parent / "data" / "nav_train"   # mp_nav_train.py writes it
TRAIN_MATCH = 0.01   # wu: a training row's position names the node this close to it
TRAIN_KINDS = (LINK_WALK, LINK_WALK_CROUCH, LINK_DROP)   # the links a drop row may remove
THIN_STEP = 0.05   # wu: the step of the ray that finds a wall as thin as 0.2 wu between two nodes
HAND_RADIUS = 12.0   # wu: a moved or new node links to nodes this near
HAND_LINKS = 6   # most links such a node gets each way


def train_path(nav_path):
    """tools/assets/data/nav_train/<map or arena>.tsv for <map>/mpnav.bin or
    <host>/mpnav_<arena>.bin."""
    return TRAIN_DIR / f"{nav_name(nav_path)}.tsv"


def nav_name(nav_path):
    """The map or arena name of <map>/mpnav.bin or <host>/mpnav_<arena>.bin."""
    p = Path(nav_path)
    return p.stem[len("mpnav_"):] if p.stem.startswith("mpnav_") else p.parent.name


def read_training(path):
    """[(op, a, b)] of a training file (mp_nav_train.py); a and b are (x, y, z)."""
    rows = []
    for line in Path(path).read_text(encoding="utf-8").splitlines():
        if not line or line.startswith("#"):
            continue
        op, a, b, _count = line.split("\t")
        rows.append((op, tuple(map(float, a.split())), tuple(map(float, b.split()))))
    return rows


def find_node(nodes, p):
    best = nearest(nodes, p)
    return best if math.dist(nodes[best], p) <= TRAIN_MATCH else None


def reaches(out, a, b, skip):
    """b can be reached from a without the link a -> skip."""
    seen, todo = {a}, [a]
    while todo:
        u = todo.pop()
        for to, _kind, _cost in out[u]:
            if (u == a and to == skip) or to in seen:
                continue
            if to == b:
                return True
            seen.add(to)
            todo.append(to)
    return False


def trained_cost(coll, a, b, kind):
    """The cost flood() gives a link of this kind from a to b."""
    cost = math.dist(a, b)
    if kind == LINK_WALK_CROUCH:
        cost *= CROUCH_COST
    waist = NAV_WAIST_CROUCH if kind == LINK_WALK_CROUCH else NAV_WAIST
    if kind in (LINK_WALK, LINK_WALK_CROUCH) and not body_clear(coll, a, b, waist):
        cost *= NAV_TIGHT_COST
    return cost


def stance(coll, p):
    """'stand' or 'crouch' as flood() places a node at floor point p (crouched only when no
    standing body fits), None for a point no body stands on (a ladder shaft node)."""
    if standable(coll, *p):
        return "stand"
    if standable_crouched(coll, *p):
        return "crouch"
    return None


def crouch_clear(coll, a, b):
    """The crouched body's chest and head rays from a to b are clear (flood's crouch link)."""
    for h in (CHEST_CROUCH, HEAD_CROUCH):
        if not coll.ray_clear((a[0], a[1], a[2] + h), (b[0], b[1], b[2] + h)):
            return False
    return True


def trained_kind(coll, a, b):
    """The link flood() would make from floor point a to b, or None: link_kind's, taken
    crouched when an end is a crouched node."""
    ends = (stance(coll, a), stance(coll, b))
    if None in ends:
        return None
    kind = link_kind(coll, a, b)
    if kind != LINK_WALK or "crouch" not in ends:
        return kind
    return LINK_WALK_CROUCH if crouch_clear(coll, a, b) else None


def train_add(coll, nodes, out, a, b):
    """'added', 'present' or 'refused' (no link flood() would make)."""
    if any(to == b for to, _kind, _cost in out[a]):
        return "present"
    kind = trained_kind(coll, nodes[a], nodes[b])
    if kind is None:
        return "refused"
    out[a].append((b, kind, trained_cost(coll, nodes[a], nodes[b], kind)))
    return "added"


def train_drop(out, a, b):
    """'dropped', 'absent' or 'kept' (b is reached from a by that link only)."""
    at = [i for i, (to, kind, _cost) in enumerate(out[a]) if to == b and kind in TRAIN_KINDS]
    if not at:
        return "absent"
    if not reaches(out, a, b, b):
        return "kept"
    out[a].pop(at[0])
    return "dropped"


WALL_MAX_NZ = 0.5          # a surface whose normal leans less than this from level is a wall
WALL_SKIP_FLAGS = 4 | 8    # climbable and breakable surfaces do not shut a link
WALL_PAD = 0.02            # wu: the bounding box of a wall surface is grown by this
WALL_SKIP_MAPS = ("longest",)   # maps the wall pass makes worse in the simulated walk
CUT_FALSE_WALK_MAPS = ("turf", "backwash", "longest")   # maps whose simulated walk improves


class Walls:
    """The near-vertical surfaces of a .dcm. A wall with no thickness has no volume in the
    solid-leaf tree (Coll), so only the mover's surfaces show it."""

    def __init__(self, polys):
        self.polys = polys
        self.normal = np.array([q[0] for q in polys]).reshape(-1, 3)
        self.dist = np.array([q[1] for q in polys])
        self.lo = np.array([q[2].min(axis=0) for q in polys]).reshape(-1, 3) - WALL_PAD
        self.hi = np.array([q[2].max(axis=0) for q in polys]).reshape(-1, 3) + WALL_PAD

    def hits(self, p, q):
        """True when the segment p-q crosses a wall surface."""
        if not self.polys:
            return False
        p, q = np.array(p, float), np.array(q, float)
        sp = self.normal @ p - self.dist
        sq = self.normal @ q - self.dist
        near = (sp * sq <= 0.0) & (sp != sq)
        near &= (np.minimum(p, q) <= self.hi).all(axis=1)
        near &= (np.maximum(p, q) >= self.lo).all(axis=1)
        for i in np.nonzero(near)[0]:
            point = p + (q - p) * (sp[i] / (sp[i] - sq[i]))
            if inside_polygon(self.polys[i][2], self.normal[i], point):
                return True
        return False


def inside_polygon(ring, normal, point):
    """True when point, on the plane of ring (n x 3), lies inside the ring."""
    axis = int(np.argmax(np.abs(normal)))
    keep = [k for k in range(3) if k != axis]
    px, py = point[keep[0]], point[keep[1]]
    xs, ys = ring[:, keep[0]], ring[:, keep[1]]
    inside = False
    for k in range(len(ring)):
        x0, y0, x1, y1 = xs[k - 1], ys[k - 1], xs[k], ys[k]
        if (y0 > py) != (y1 > py) and px < x0 + (x1 - x0) * (py - y0) / (y1 - y0):
            inside = not inside
    return inside


def wall_surfaces(dcm_path):
    """Walls of the .dcm at dcm_path: its near-vertical, solid surfaces."""
    import collision_features
    dcm = collision_features.Dcm(Path(dcm_path).read_bytes())
    polys = []
    for sid in range(dcm.ns):
        _plane, flags, _n, _mat, verts, _owners = dcm.surface(sid)
        if flags & WALL_SKIP_FLAGS:
            continue
        ring = np.array([dcm.vertex(v) for v in verts], float)
        normal = np.cross(ring[1] - ring[0], ring[2] - ring[0])
        length = float(np.linalg.norm(normal))
        if length < 1e-9 or abs(normal[2]) / length >= WALL_MAX_NZ:
            continue
        normal /= length
        polys.append((normal, float(normal @ ring[0]), ring))
    return Walls(polys)


def thin_wall_links(coll, nodes, out, walls=None):
    """(cut, kept): the walk, crouch and drop links a thin wall or rail shuts (the flood's ray
    steps past a wall under 0.25 wu) are dropped, each unless its far node could then not be
    reached from its near node any other way. A drop's ray runs level over the edge, as the
    flood's does. With walls, a link that crosses a wall surface of the .dcm is shut too (a wall
    with no volume is not in coll). out changes in place."""
    cut = kept = 0
    for a, row in enumerate(out):
        for to, kind, _cost in list(row):
            if kind not in TRAIN_KINDS:
                continue
            chest = CHEST_CROUCH if kind == LINK_WALK_CROUCH else CHEST
            p, q = nodes[a], nodes[to]
            end_z = p[2] if kind == LINK_DROP else q[2]
            start = (p[0], p[1], p[2] + chest)
            end = (q[0], q[1], end_z + chest)
            if coll.ray_clear(start, end, THIN_STEP) and not (walls and walls.hits(start, end)):
                continue
            if train_drop(out, a, to) == "dropped":
                cut += 1
            else:
                kept += 1
    return cut, kept


def step_links(coll, nodes, out):
    """How many walk links are marked JUMP: a link whose floor steps up more than NAV_RISE between
    two samples (walkable fails) but never more than NAV_JUMP_STEP, and has floor all the way. A
    body cannot walk up such a step; it jumps it. Only links that rise are marked, a step down is
    still walked off. out changes in place."""
    marked = 0
    for a, row in enumerate(out):
        for i, (to, kind, cost) in enumerate(row):
            if kind != LINK_WALK or walkable(coll, nodes[a], nodes[to]):
                continue
            if jump_step(coll, nodes[a], nodes[to]) and not rim_ahead(coll, nodes[a], nodes[to]):
                row[i] = (to, LINK_JUMP, cost)
                marked += 1
    return marked


def rim_ahead(coll, a, b):
    """True when the floor falls away within NAV_RIM_REACH past b on the way a to b: a body
    that jumps the step is carried on that way and would go over the rim, so the link stays a
    walk link. A wall past b stops the body: no rim."""
    length = math.dist(a[:2], b[:2])
    if length <= 0.0:
        return False
    ux = (b[0] - a[0]) / length
    uy = (b[1] - a[1]) / length
    d = NAV_RIM_STEP
    while d <= NAV_RIM_REACH:
        x = b[0] + ux * d
        y = b[1] + uy * d
        if coll.solid((x, y, b[2] + NAV_RISE)):
            return False
        if coll.floor(x, y, b[2], below=NAV_RIM_DROP, above=NAV_RISE) is None:
            return True
        d += NAV_RIM_STEP
    return False


def trained_adds(nodes, rows):
    """The (a, b) node pairs of the training 'add' rows: links a body was seen to walk."""
    keep = set()
    for op, pa, pb in rows:
        if op != "add":
            continue
        a, b = find_node(nodes, pa), find_node(nodes, pb)
        if a is not None and b is not None:
            keep.add((a, b))
    return keep


def cut_false_walks(coll, nodes, out, keep):
    """Cut the WALK links a body cannot walk: walkable() fails and step_links did not make them
    a jump. A link stays when its far node could not be reached from its near node any other
    way (so no route is lost) or when a training row added it. out changes in place; returns the
    number cut."""
    cut = 0
    for a, row in enumerate(out):
        for link in list(row):
            to, kind, _cost = link
            if kind != LINK_WALK or (a, to) in keep or walkable(coll, nodes[a], nodes[to]):
                continue
            if reaches(out, a, to, to):
                row.remove(link)
                cut += 1
    return cut


def has_step_face(coll, a, b, t0, t1, z0):
    """True when the floor from fraction t0 to t1 of the way a to b (starting at height z0)
    jumps by NAV_STEP_FACE or more within one of NAV_FACE_PARTS parts: a step face, not a
    slope too steep to walk."""
    prev = z0
    for k in range(1, NAV_FACE_PARTS + 1):
        t = t0 + (t1 - t0) * k / NAV_FACE_PARTS
        x = a[0] + (b[0] - a[0]) * t
        y = a[1] + (b[1] - a[1]) * t
        f = coll.floor(x, y, prev, below=NAV_RISE + 0.05, above=NAV_JUMP_STEP + 0.05)
        if f is None:
            return False
        if f - prev >= NAV_STEP_FACE:
            return True
        prev = f
    return False


def jump_step(coll, a, b):
    """True when the floor from a to b has floor at every sample, rises at most NAV_JUMP_STEP
    between two samples, and at least one rise over NAV_RISE is a step face."""
    n = max(int(math.ceil(math.dist(a[:2], b[:2]) / NAV_SAMPLE)), 1)
    prev = a[2]
    stepped = False
    for s in range(1, n + 1):
        t = s / n
        x = a[0] + (b[0] - a[0]) * t
        y = a[1] + (b[1] - a[1]) * t
        f = coll.floor(x, y, prev, below=NAV_RISE + 0.05, above=NAV_JUMP_STEP + 0.05)
        if f is None or f - prev > NAV_JUMP_STEP:
            return False
        if f - prev > NAV_RISE and has_step_face(coll, a, b, (s - 1) / n, t, prev):
            stepped = True
        prev = f
    return stepped and abs(prev - b[2]) <= NAV_RISE


def relink(coll, nodes, out, i):
    """Give node i the links flood() would make to its nearest nodes, both ways, in place of
    its walk, crouch and drop links. Its climb, jump and teleport links stay as they were, so
    a ladder, jump or teleport node is not one to move."""
    for row in out:
        row[:] = [link for link in row if link[0] != i or link[1] not in TRAIN_KINDS]
    out[i] = [link for link in out[i] if link[1] not in TRAIN_KINDS]
    near = sorted((math.dist(nodes[i], q), j) for j, q in enumerate(nodes) if j != i)
    made_out = made_in = 0
    for dist, j in near:
        if dist > HAND_RADIUS or min(made_out, made_in) >= HAND_LINKS:
            break
        if made_out < HAND_LINKS and train_add(coll, nodes, out, i, j) == "added":
            made_out += 1
        if made_in < HAND_LINKS and train_add(coll, nodes, out, j, i) == "added":
            made_in += 1


def train_move(coll, nodes, out, a, p):
    """'moved' (node a goes to floor point p and is linked again) or 'refused' (no body
    stands at p)."""
    if stance(coll, p) is None:
        return "refused"
    nodes[a] = p
    relink(coll, nodes, out, a)
    return "moved"


def train_node(coll, nodes, out, p):
    """'placed' (a new node at floor point p, linked) or 'refused' (no body stands at p, or
    the graph is at MP_NAV_MAX nodes). For a Halo 2 arena only: a map has its own lower node
    cap (MAP_NODE_CAP), which this does not check."""
    if stance(coll, p) is None or len(nodes) >= MP_NAV_MAX:
        return "refused"
    nodes.append(p)
    out.append([])
    relink(coll, nodes, out, len(nodes) - 1)
    return "placed"


def apply_hand_rows(coll, nodes, out, rows, counts):
    """The 'move' and 'node' rows, before any link row: their positions name nodes of the
    baked graph, and later rows name the new positions."""
    for op, pa, pb in rows:
        if op == "move" and find_node(nodes, pa) is not None:
            counts[train_move(coll, nodes, out, find_node(nodes, pa), pb)] += 1
        elif op == "move":
            counts["stale"] += 1
        elif op == "node":
            counts[train_node(coll, nodes, out, pa)] += 1


def apply_training(coll, nodes, out, rows):
    """(out, counts): the training rows applied, 'move' and 'node' rows first, then the rest in
    file order. A row whose node is no longer in the graph counts as 'stale'. nodes grows and
    changes in place."""
    out = [list(r) for r in out]
    counts = dict.fromkeys(("moved", "placed", "added", "present", "refused", "dropped", "absent",
                            "kept", "stale"), 0)
    apply_hand_rows(coll, nodes, out, rows, counts)
    for op, pa, pb in rows:
        if op in ("move", "node"):
            continue
        a, b = find_node(nodes, pa), find_node(nodes, pb)
        if a is None or b is None or a == b:
            counts["stale"] += 1
        elif op == "add":
            counts[train_add(coll, nodes, out, a, b)] += 1
        elif op == "drop":
            counts[train_drop(out, a, b)] += 1
    return out, counts


def pack(nodes, out):
    if len(nodes) > MP_NAV_MAX:
        raise ValueError(f"{len(nodes)} nodes: over {MP_NAV_MAX}")
    nlinks = sum(len(r) for r in out)
    if nlinks > 0xFFFF:
        raise ValueError(f"{nlinks} links: over 65535")
    data = bytearray(HEADER.pack(b"MPN1", 1, len(nodes), nlinks, 0))
    first = 0
    for (x, y, z), row in zip(nodes, out):
        data += NODE.pack(x, y, z, first, len(row))
        first += len(row)
    for row in out:
        for to, kind, cost in row:
            data += LINK.pack(to, LINK_WALK if kind in (LINK_WALK_CROUCH, LINK_CLIMB) else kind, {LINK_WALK_CROUCH: 1, LINK_CLIMB: 2}.get(kind, 0), cost)
    return bytes(data)


def unpack(data):
    magic, version, nn, nl, _ = HEADER.unpack_from(data, 0)
    if magic != b"MPN1" or version != 1 or len(data) != HEADER.size + nn * NODE.size + nl * LINK.size:
        raise ValueError("not an mpnav.bin v1")
    nodes, spans = [], []
    for n in range(nn):
        x, y, z, first, count = NODE.unpack_from(data, HEADER.size + n * NODE.size)
        nodes.append((x, y, z))
        spans.append((first, count))
    base = HEADER.size + nn * NODE.size
    links = [LINK.unpack_from(data, base + i * LINK.size) for i in range(nl)]
    return nodes, [[(links[i][0], {1: LINK_WALK_CROUCH, 2: LINK_CLIMB}.get(links[i][2], links[i][1]) if links[i][1] == LINK_WALK else links[i][1], links[i][3]) for i in range(first, first + count)] for first, count in spans]


def node_cap(nav_path):
    """The node cap of the map an mpnav file belongs to (MAP_NODE_CAP, else MP_NAV_MAX): <map>/mpnav.bin, or <host>/mpnav_<arena>.bin."""
    p = Path(nav_path)
    name = p.stem[len("mpnav_"):] if p.stem.startswith("mpnav_") else p.parent.name
    return min(MAP_NODE_CAP.get(name, MP_NAV_MAX), MP_NAV_MAX)


def map_paths(name, root=None, arena=None):
    """(collision .dcc, mpgame.bin, mpnav.bin) of a built MP map. A CE multiplayer map has one BSP; more is an error. arena: a Halo 2 map hosted in `name`
    (MIDSHIP in hangemhigh, mp_maps.MP_H2_HOSTED): its converted collision (convert_h2bsp.py, assets_build/h2/<arena>/) and the host's _<arena> rows."""
    root = Path(root or Path(__file__).resolve().parents[2] / "assets_build")
    base = root / name
    if arena:
        import mp_maps
        stem = arena + (".objects" if arena in mp_maps.MP_H2_OBJECTS else "")   # the collision the match stages (build_map.stage_mp_hosted): the objects variant's solids are in the nav too
        return root / "h2" / arena / f"{stem}.dcc", base / f"mpgame_{arena}.bin", base / f"mpnav_{arena}.bin"
    import mp_maps
    hosted = {h2 for h2, host in mp_maps.MP_H2_HOSTED.items() if host == name}   # the staged Halo 2 arenas' collision sits beside the host's own (midship.dcc in hangemhigh/bsp)
    dccs = sorted(p for p in (base / "bsp").glob("*.dcc") if p.stem not in hosted)
    if len(dccs) != 1:
        raise SystemExit(f"mp_nav_bake: {name}: {len(dccs)} collision BSPs in {base / 'bsp'} (one expected)")
    return dccs[0], base / "mpgame.bin", base / "mpnav.bin"


def pc_both_scc(nodes, out):
    if not nodes:
        return set()
    comp, ncomp = components(out)
    sizes = [0] * ncomp
    for c in comp:
        sizes[c] += 1
    big = max(range(ncomp), key=lambda c: sizes[c])
    rep = next(v for v in range(len(nodes)) if comp[v] == big)
    rev = [[] for _ in out]
    for v, row in enumerate(out):
        for w, k, c in row:
            rev[w].append((v, k, c))
    return reach(out, rep) & reach(rev, rep)


def pc_fuse_islands(coll, nodes, out, walls=None, max_dist=PC_ISLAND_FUSE_DIST):
    """PC-only post-pass: add bidirectional walk/crouch links between non-main-SCC nodes and
    main-SCC nodes within max_dist (wall-checked). Fuses Ice Fields Blue base (54 nodes),
    Timberland ladder landings, and Infinity base islands with zero vanilla map impact."""
    out = [list(r) for r in out]
    added = 0
    while True:
        both = pc_both_scc(nodes, out)
        changed = False
        for i in range(len(nodes)):
            if i in both:
                continue
            for j in both:
                d = math.dist(nodes[i], nodes[j])
                if d > max_dist:
                    continue
                ki = link_kind(coll, nodes[i], nodes[j])
                kj = link_kind(coll, nodes[j], nodes[i])
                if ki not in (LINK_WALK, LINK_WALK_CROUCH) or kj not in (LINK_WALK, LINK_WALK_CROUCH):
                    continue
                if walls is not None:
                    ci = CHEST_CROUCH if ki == LINK_WALK_CROUCH else CHEST
                    cj = CHEST_CROUCH if kj == LINK_WALK_CROUCH else CHEST
                    if walls.hits((nodes[i][0], nodes[i][1], nodes[i][2] + ci),
                                  (nodes[j][0], nodes[j][1], nodes[j][2] + ci)):
                        continue
                    if walls.hits((nodes[j][0], nodes[j][1], nodes[j][2] + cj),
                                  (nodes[i][0], nodes[i][1], nodes[i][2] + cj)):
                        continue
                if all(x[0] != j for x in out[i]):
                    out[i].append((j, ki, d * (CROUCH_COST if ki == LINK_WALK_CROUCH else 1.0)))
                    added += 1
                    changed = True
                if all(x[0] != i for x in out[j]):
                    out[j].append((i, kj, d * (CROUCH_COST if kj == LINK_WALK_CROUCH else 1.0)))
                    added += 1
                    changed = True
        if not changed:
            break
    for row in out:
        row.sort()
    return out, added


def pc_gate_repair(coll, nodes, out, starts, flags, walls=None):
    """PC-only post-pass: fuse adjacent islands, bridge large disconnected decks (>= 8 nodes),
    and serve any remaining FAR start / CTF flag or island CTF flag individually."""
    out, fused = pc_fuse_islands(coll, nodes, out, walls=walls)
    added = 0
    for _pass in range(2):
        both = pc_both_scc(nodes, out)
        far = far_gates(nodes, starts, flags)
        ctf_isl = [tuple(f[0]) for f in flags if f[2] == FLAG_CTF and nearest(nodes, f[0]) not in both and tuple(f[0]) not in far]
        pass_added = 0
        for sp in ctf_isl + far:
            if len(nodes) >= MP_NAV_MAX:
                break
            nodes, out, a, _ = pocket_routes(coll, nodes, out, [sp], budget=MP_NAV_MAX - len(nodes))
            if a:
                pass_added += a
                added += a
                out, f2 = pc_fuse_islands(coll, nodes, out, walls=walls)
                fused += f2
        if pass_added == 0:
            break
    # Bridge large disconnected upper decks (e.g., Danger Canyon upper platform scc >= 8)
    both = pc_both_scc(nodes, out)
    comp, ncomp = components(out)
    sizes = [0] * ncomp
    for c in comp:
        sizes[c] += 1
    for c in sorted(range(ncomp), key=lambda x: -sizes[x]):
        if sizes[c] < 8 or len(nodes) >= MP_NAV_MAX:
            continue
        cn = [i for i in range(len(comp)) if comp[i] == c]
        if any(i in both for i in cn):
            continue
        best = min(
            ((math.dist(nodes[i], nodes[j]), i) for i in cn for j in both),
            default=(1e9, -1),
        )
        if best[1] < 0 or best[0] > POCKET_RADIUS:
            continue
        nodes, out, a, _ = pocket_routes(coll, nodes, out, [nodes[best[1]]], budget=MP_NAV_MAX - len(nodes))
        if a:
            added += a
            out, f2 = pc_fuse_islands(coll, nodes, out, walls=walls)
            fused += f2
            both = pc_both_scc(nodes, out)
    return nodes, out, added, fused


NO_SCENERY = NO_PRUNE = NO_CROUCH = NO_POCKETS = NO_LADDERS = ARENA = False


def main(argv):
    global NO_SCENERY, NO_PRUNE, NO_CROUCH, NO_POCKETS, NO_LADDERS, ARENA
    argv = list(argv)
    for flag in ("--no-scenery", "--no-prune", "--no-crouch", "--no-pockets", "--no-ladders"):   # --no-scenery: the BSP alone (the bake before the nav audit); --no-prune: keep the dead-end nodes
        if flag in argv:
            argv.remove(flag)
            if flag == "--no-scenery":
                NO_SCENERY = True
            elif flag == "--no-prune":
                NO_PRUNE = True
            elif flag == "--no-pockets":
                NO_POCKETS = True
            elif flag == "--no-ladders":
                NO_LADDERS = True
            else:
                NO_CROUCH = True
    ARENA = "--arena" in argv
    if len(argv) == 2 and argv[0] == "--map":
        argv = [str(p) for p in map_paths(argv[1])]
    elif len(argv) == 4 and argv[0] == "--map" and argv[2] == "--arena":
        argv = [str(p) for p in map_paths(argv[1], arena=argv[3])]
    if len(argv) != 3:
        print(__doc__)
        return 2
    sys.path.insert(0, str(Path(__file__).resolve().parent))
    import time
    import arena_bake
    import export_netgame
    t0 = time.time()
    scenery = [] if (NO_SCENERY or ARENA) else load_scenery(Path(argv[0]).parent.parent)   # <map>/bsp/<bsp>.dcc -> <map>/campaign/objcoll.pak + <map>/placements.json
    coll = scenery_coll(argv[0], scenery) if scenery else arena_bake.Coll(Path(argv[0]))
    starts, flags, items, _colls, _paths = export_netgame.unpack(Path(argv[1]).read_bytes())
    seeds = seed_points(starts, flags, items)
    teleports = [(flags[a][0], flags[b][0]) for a, b in export_netgame.teleporter_pairs(flags)]
    dcm = Path(argv[0]).with_suffix(".dcm")
    is_pc = nav_name(argv[2]) in PC_MP_MAPS
    lad_max = PC_LADDER_HEIGHT_MAX if is_pc else LADDER_HEIGHT_MAX
    lad_join = PC_LADDER_JOIN_REACH if is_pc else LADDER_JOIN_REACH
    plan = [] if (NO_LADDERS or not dcm.is_file()) else ladder_plan(coll, dcm, max_height=lad_max)
    reserve = ladder_node_count(plan)   # the ladder nodes come first: the grid gives them room under the cap (MP_NAV_MAX is the hard array)
    nodes, out, step = build(coll, seeds, standable, teleports, max_nodes=node_cap(argv[2]) - reserve, offsets=NAV_OFFSETS, ramps=True, body=True, crouch=None if NO_CROUCH else standable_crouched)
    pruned = cut = pockets = gate_added = ladder_nodes = ladder_segments = pc_added = pc_fused = 0
    lost = []
    if not NO_PRUNE:
        nodes, out, pruned = prune_dead_ends(nodes, out, seeds)
        out, cut = cut_sink_entries(nodes, out, seeds)
    if plan:
        nodes, out, ladder_nodes, ladder_segments = add_ladders(coll, nodes, out, plan, max_height=lad_max, join_reach=lad_join)
    if not NO_POCKETS:
        served = serve_pockets(coll, nodes, out, starts, flags, items)
        nodes, out, pockets, gate_added, lost = served
    use_walls = dcm.is_file() and dcm.stem not in WALL_SKIP_MAPS
    walls = wall_surfaces(dcm) if use_walls else None
    if is_pc and not NO_POCKETS:
        nodes, out, pc_added, pc_fused = pc_gate_repair(coll, nodes, out, starts, flags, walls=walls)
    thin_cut, thin_kept = thin_wall_links(coll, nodes, out, walls)
    trained = None
    if train_path(argv[2]).is_file():
        out, trained = apply_training(coll, nodes, out, read_training(train_path(argv[2])))
    jumps = step_links(coll, nodes, out)
    false_walks = 0
    if nav_name(argv[2]) in CUT_FALSE_WALK_MAPS:
        rows = read_training(train_path(argv[2])) if train_path(argv[2]).is_file() else []
        false_walks = cut_false_walks(coll, nodes, out, trained_adds(nodes, rows))
    data = pack(nodes, out)
    Path(argv[2]).write_bytes(data)
    kinds = [k for row in out for _, k, _ in row]
    print(f"mp_nav_bake: {len(nodes)} nodes at {step} wu, {len(kinds)} links (walk {kinds.count(LINK_WALK)}, drop {kinds.count(LINK_DROP)}, "
          f"teleport {kinds.count(LINK_TELEPORT)}, crouch {kinds.count(LINK_WALK_CROUCH)}, climb {kinds.count(LINK_CLIMB)}) from {len(seeds)} seeds -> {argv[2]} {len(data)} B, {time.time() - t0:.0f} s"
          f"{f', {len(scenery)} placed solids' if scenery else ''}{f', {pruned} dead-end nodes pruned' if pruned else ''}{f', {cut} drop links into item pits cut' if cut else ''}{f', {ladder_segments} ladder segments ({ladder_nodes} nodes)' if ladder_segments else ''}{f', {pockets} pocket waypoints' if pockets else ''}{f', {len(lost)} POCKETS DROPPED over the 7% cap (' + ', '.join(f'{p[0]:.0f},{p[1]:.0f} needs {n or "?"}' for p, n in lost[:6]) + ')' if lost else ''}")
    if gate_added or pc_added or pc_fused:
        print(f"mp_nav_bake: {gate_added + pc_added} more pocket waypoints for far starts / CTF flags"
              f"{f', {pc_fused} PC island fusion links' if pc_fused else ''}")
    print(f"mp_nav_bake: thin walls: {thin_cut} links cut, {thin_kept} kept (only way in)")
    print(f"mp_nav_bake: {jumps} step links marked jump")
    if false_walks:
        print(f"mp_nav_bake: {false_walks} walk links cut where the floor is not walkable")
    if trained is not None:
        print("mp_nav_bake: training " + ", ".join(f"{k} {v}" for k, v in trained.items()))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
