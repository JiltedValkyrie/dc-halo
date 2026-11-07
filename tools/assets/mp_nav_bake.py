"""MULTIPLAYER bot waypoint graph (docs/archive/multiplayer/MP_PORT_PLAN.md S4; tracker F15): mpnav.bin, read by src/mp_nav.h mp_nav_parse.

DEPARTURE (bots: her ask; OpenCE has no bots and its AI paths over sbsp pathfinding surfaces the port does not export). PC side, from the map's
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
                                                                         -> <host>/mpnav_<h2>.bin)"""
import math
import struct
import sys
from pathlib import Path

MP_NAV_MAX = 1024   # src/mp_nav.h MP_NAV_MAX (tests/test_mp_nav_bake.py holds them equal)
LINK_WALK, LINK_DROP, LINK_JUMP, LINK_TELEPORT = 0, 1, 2, 3
MAP_NODE_CAP = {   # a map's own node cap under MP_NAV_MAX: the nav file sits on the heap for the match (Lead 2026-11-03)
    "bloodgulch": 560,   # 524 nodes at 5.0 wu, 36.7 KB with the #40 ledge links (469 nodes, 31.7 KB before; 512 would coarsen it to 6.0 wu), reach 97 %: 3.5 wu (978 nodes, 71.6 KB) reaches no more (Lead 11-07)
    # "sidewinder": 512,   # the fallback if the boot's end-load heap < 2 MB (Slayer vehicles, both bodies): 383 nodes at 5.0 wu, 24.2 KB, reach 90 %
}
STEP_UP = 0.6        # wu a walk link may rise or fall between neighbour cells (HYPOTHESIS: biped step + slope at 2 wu cells)
DROP_MAX = 3.0       # wu a one-way drop may fall
CHEST = 0.5          # wu above the floor the link ray runs
TELEPORT_COST = 1.0
STEPS = (1.0, 1.5, 2.0, 2.5, 3.0, 3.5, 4.0, 5.0, 6.0, 8.0, 10.0, 12.0)   # 1.0 / 1.5 / 3.5: Senior 2026-11-03 (Chiron 7 nodes at 2.0, Sidewinder 4.0 by the cap)
NAV_FOOT = 0.2       # wu: the body's ring: the cyborg_mp biped's collision radius (its biped tag in the retail bloodgulch.map, CONFIRMED 11-03). arena_bake.standable's 0.4 floor ring failed 25 of 59 Chiron starts
NAV_HEAD = (0.05, 0.4, 0.65)   # wu over the floor that must be open: under the biped's standing collision height 0.7 (tag, CONFIRMED)
NAV_WAIST = 0.4      # wu over the floor where the ring must be clear of walls
NAV_FLAT = 0.3       # wu the floor may vary under the ring (arena_bake.standable's)
NAV_OFFSETS = ((0.0, 0.0), (0.25, 0.0), (-0.25, 0.0), (0.0, 0.25), (0.0, -0.25), (0.25, 0.25), (-0.25, -0.25), (0.25, -0.25), (-0.25, 0.25))
# ^ where in its cell a node may sit (x step): the cell centre first; a bridge or a ledge narrower than the step still gets a node (Lockout, Chiron)
RING = ((NAV_FOOT, 0.0), (-NAV_FOOT, 0.0), (0.0, NAV_FOOT), (0.0, -NAV_FOOT), (0.7071 * NAV_FOOT, 0.7071 * NAV_FOOT), (-0.7071 * NAV_FOOT, -0.7071 * NAV_FOOT),
        (0.7071 * NAV_FOOT, -0.7071 * NAV_FOOT), (-0.7071 * NAV_FOOT, 0.7071 * NAV_FOOT))
NAV_SAMPLE = 0.25    # wu between the floor samples of a ramp walk (walkable)
NAV_RISE = 0.26      # wu the floor may rise or fall from one sample to the next: 45 degrees (0.25 per 0.25 wu, the cyborg_mp biped maximum_slope_angle 0.7854: OpenCE units/bipeds.c:2821-2862 walks a floor with normal k >= 0.7071, Parity 11-03) + 1 cm of Coll.floor probe error; a vertical riser never walks (no step height in OpenCE). Lead 11-03
NEIGHBOURS = ((1, 0), (-1, 0), (0, 1), (0, -1), (1, 1), (1, -1), (-1, 1), (-1, -1))
HEADER = struct.Struct("<4s4H")
NODE = struct.Struct("<3fHH")
LINK = struct.Struct("<HBBf")
assert HEADER.size == 12 and NODE.size == 16 and LINK.size == 8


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


def body_clear(coll, a, b):
    """#40 cause 3 (Junior's bot logs: 700 random WALK links, the 0.2 wu ring clipped a wall corner on chillout 8.7 %, bloodgulch 4.4 %, prisoner 2.7 %): the walk
    from floor point a to floor point b is open for the whole body, not only the chest ray the link already passed: two rays NAV_FOOT either side of it at NAV_WAIST,
    where standable checks the ring at both ends. Dropping the links that fail lost start-to-item routes on 6 of 16 graphs (a doorway, a ramp side), so they stay,
    priced NAV_TIGHT_COST: a bot takes one only when there is no other way."""
    dx, dy = b[0] - a[0], b[1] - a[1]
    d = math.hypot(dx, dy)
    if d < 1.0e-6:
        return True
    sx, sy = -dy / d * NAV_FOOT, dx / d * NAV_FOOT
    return all(coll.ray_clear((a[0] + k * sx, a[1] + k * sy, a[2] + NAV_WAIST), (b[0] + k * sx, b[1] + k * sy, b[2] + NAV_WAIST)) for k in (1.0, -1.0))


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


def flood(coll, seeds, step, standable, limit, offsets=((0.0, 0.0),), ramps=False, body=False):
    """{(i, j, level): (x, y, z)} cells reachable from the seed points, and [(a, b, kind, cost)] links. level tells floors apart at one (i, j)
    (a base's floors): the cell key is its z rounded to 1 wu. A node sits at the first standable point of its cell (offsets; the default: the centre only).
    ramps: a WALK link is any walkable floor (a ramp up a whole step), not only a rise within STEP_UP. body: a WALK link that fails body_clear costs NAV_TIGHT_COST x.
    #40: a cell also links to the point of ITS OWN floor (cell_point with a STEP_UP reach down) when the first pick sits on another floor: a ledge or deck narrower than the
    cell has its point off the cell centre, where the first pick found the floor below (the lockout deck pairs, 2 bots stuck: both cells linked one way only, a drop back). Both links stay.
    Stops early (returns None) past limit nodes."""
    def key(i, j, z):
        return (i, j, round(z))

    cells, links, todo = {}, [], []
    for sx, sy, sz in seeds:
        i, j = round(sx / step), round(sy / step)
        p = cell_point(coll, i, j, step, sz, standable, offsets, 1.5, 1.0)
        if p is None:
            continue
        k = key(i, j, p[2])
        if k not in cells:
            cells[k] = p
            todo.append(k)
    seen_links = set()
    while todo:
        k = todo.pop()
        x, y, z = cells[k]
        for di, dj in NEIGHBOURS:
            i, j = k[0] + di, k[1] + dj
            gots = []
            for below in (DROP_MAX, STEP_UP):   # #40: the old pick (any floor down to a drop), then this floor's own point when that is another floor (a ledge beside a floor below)
                got = None
                for above in ((STEP_UP, step) if ramps and step > STEP_UP else (STEP_UP,)):   # the floor at a step's height first, then one a ramp up away
                    p = cell_point(coll, i, j, step, z, standable, offsets, below, above)
                    if p is None:
                        continue
                    known = cells.get(key(i, j, p[2]))
                    nx, ny, nz = known or p   # a cell already placed keeps its point
                    rise = nz - z
                    a, b = (x, y, z + CHEST), (nx, ny, nz + CHEST)
                    clear = coll.ray_clear(a, b)
                    if ramps and clear and walkable(coll, (x, y, z), (nx, ny, nz)):
                        got = (nx, ny, nz, LINK_WALK)
                    elif rise > STEP_UP:
                        continue
                    elif rise >= -STEP_UP:
                        if clear:
                            got = (nx, ny, nz, LINK_WALK)
                    elif coll.ray_clear(a, (nx, ny, z + CHEST)):   # a drop: the way over the edge is clear; the fall is open air
                        got = (nx, ny, nz, LINK_DROP)
                    if got:
                        break
                if got and all(key(i, j, g[2]) != key(i, j, got[2]) for g in gots):
                    gots.append(got)
            for got in gots:
                nx, ny, nz, kind = got
                nk = key(i, j, nz)
                if nk not in cells:
                    if len(cells) >= limit:
                        return None
                    cells[nk] = (nx, ny, nz)
                    todo.append(nk)
                cost = math.dist((x, y, z), (nx, ny, nz))
                if body and kind == LINK_WALK and not body_clear(coll, (x, y, z), (nx, ny, nz)):
                    cost *= NAV_TIGHT_COST
                if (k, nk) not in seen_links:
                    seen_links.add((k, nk))
                    links.append((k, nk, kind, cost))
    return cells, links


def build(coll, seeds, standable, teleports=(), max_nodes=MP_NAV_MAX, steps=STEPS, offsets=((0.0, 0.0),), ramps=False, body=False):
    """(nodes [(x, y, z)], links per node [[(to, kind, cost)]], step) at the finest step that fits max_nodes. teleports: [((x, y, z) from, (x, y, z) to)]."""
    for step in steps:
        got = flood(coll, seeds, step, standable, max_nodes, offsets, ramps, body)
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
            data += LINK.pack(to, kind, 0, cost)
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
    return nodes, [[(links[i][0], links[i][1], links[i][3]) for i in range(first, first + count)] for first, count in spans]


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
        return root / "h2" / arena / f"{arena}.dcc", base / f"mpgame_{arena}.bin", base / f"mpnav_{arena}.bin"
    import mp_maps
    hosted = {h2 for h2, host in mp_maps.MP_H2_HOSTED.items() if host == name}   # the staged Halo 2 arenas' collision sits beside the host's own (midship.dcc in hangemhigh/bsp)
    dccs = sorted(p for p in (base / "bsp").glob("*.dcc") if p.stem not in hosted)
    if len(dccs) != 1:
        raise SystemExit(f"mp_nav_bake: {name}: {len(dccs)} collision BSPs in {base / 'bsp'} (one expected)")
    return dccs[0], base / "mpgame.bin", base / "mpnav.bin"


def main(argv):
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
    coll = arena_bake.Coll(Path(argv[0]))
    starts, flags, items, _colls, _paths = export_netgame.unpack(Path(argv[1]).read_bytes())
    seeds = seed_points(starts, flags, items)
    teleports = [(flags[a][0], flags[b][0]) for a, b in export_netgame.teleporter_pairs(flags)]
    nodes, out, step = build(coll, seeds, standable, teleports, max_nodes=node_cap(argv[2]), offsets=NAV_OFFSETS, ramps=True, body=True)
    data = pack(nodes, out)
    Path(argv[2]).write_bytes(data)
    kinds = [k for row in out for _, k, _ in row]
    print(f"mp_nav_bake: {len(nodes)} nodes at {step} wu, {len(kinds)} links (walk {kinds.count(LINK_WALK)}, drop {kinds.count(LINK_DROP)}, "
          f"teleport {kinds.count(LINK_TELEPORT)}) from {len(seeds)} seeds -> {argv[2]} {len(data)} B, {time.time() - t0:.0f} s")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
