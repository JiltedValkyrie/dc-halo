"""MULTIPLAYER bot waypoint graph (docs/archive/multiplayer/MP_PORT_PLAN.md S4; tracker F15): mpnav.bin, read by src/mp_nav.h mp_nav_parse.

DEPARTURE (bots: her ask; OpenCE has no bots and its AI paths over sbsp pathfinding surfaces the port does not export). PC side, from the map's
collision (collision.bin, the solid-leaf tree tools/assets/arena_bake.py Coll reads): a flood fill over a square grid from the player starting
locations. A cell is a node when a body can stand there (arena_bake.standable); two cells link WALK when the floor steps at most STEP_UP and a chest-high
ray between them is clear; a cell with no floor within STEP_UP but one up to DROP_MAX below links DROP one way (a jump down, no way back up).
Each teleporter pair (netgame flags, export_netgame.teleporter_pairs) links the node nearest its source to the node nearest its target (TELEPORT).
At most MP_NAV_MAX nodes: the grid step grows (STEPS) until the graph fits. All numbers HYPOTHESIS until a boot shows bots walking the map.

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

MP_NAV_MAX = 512
LINK_WALK, LINK_DROP, LINK_JUMP, LINK_TELEPORT = 0, 1, 2, 3
STEP_UP = 0.6        # wu a walk link may rise or fall between neighbour cells (HYPOTHESIS: biped step + slope at 2 wu cells)
DROP_MAX = 3.0       # wu a one-way drop may fall
CHEST = 0.5          # wu above the floor the link ray runs
TELEPORT_COST = 1.0
STEPS = (2.0, 2.5, 3.0, 4.0, 5.0, 6.0, 8.0, 10.0, 12.0)
NEIGHBOURS = ((1, 0), (-1, 0), (0, 1), (0, -1), (1, 1), (1, -1), (-1, 1), (-1, -1))
HEADER = struct.Struct("<4s4H")
NODE = struct.Struct("<3fHH")
LINK = struct.Struct("<HBBf")
assert HEADER.size == 12 and NODE.size == 16 and LINK.size == 8


def flood(coll, seeds, step, standable, limit):
    """{(i, j, level): (x, y, z)} cells reachable from the seed points, and [(a, b, kind, cost)] links. level tells floors apart at one (i, j)
    (a base's floors): the cell key is its z rounded to 1 wu. Stops early (returns None) past limit nodes."""
    def key(i, j, z):
        return (i, j, round(z))

    cells, links, todo = {}, [], []
    for sx, sy, sz in seeds:
        i, j = round(sx / step), round(sy / step)
        z = coll.floor(i * step, j * step, sz, below=1.5, above=1.0)
        if z is None or not standable(coll, i * step, j * step, z):
            continue
        k = key(i, j, z)
        if k not in cells:
            cells[k] = (i * step, j * step, z)
            todo.append(k)
    seen_links = set()
    while todo:
        k = todo.pop()
        x, y, z = cells[k]
        for di, dj in NEIGHBOURS:
            i, j = k[0] + di, k[1] + dj
            nx, ny = i * step, j * step
            nz = coll.floor(nx, ny, z, below=DROP_MAX, above=STEP_UP)
            if nz is None or not standable(coll, nx, ny, nz):
                continue
            rise = nz - z
            if rise > STEP_UP:
                continue
            kind = LINK_WALK if rise >= -STEP_UP else LINK_DROP
            a, b = (x, y, z + CHEST), (nx, ny, nz + CHEST)
            if kind == LINK_WALK and not coll.ray_clear(a, b):
                continue
            if kind == LINK_DROP and not coll.ray_clear(a, (nx, ny, z + CHEST)):   # the way over the edge is clear; the fall is open air
                continue
            nk = key(i, j, nz)
            if nk not in cells:
                if len(cells) >= limit:
                    return None
                cells[nk] = (nx, ny, nz)
                todo.append(nk)
            cost = math.dist((x, y, z), (nx, ny, nz))
            if (k, nk) not in seen_links:
                seen_links.add((k, nk))
                links.append((k, nk, kind, cost))
    return cells, links


def build(coll, seeds, standable, teleports=(), max_nodes=MP_NAV_MAX, steps=STEPS):
    """(nodes [(x, y, z)], links per node [[(to, kind, cost)]], step) at the finest step that fits max_nodes. teleports: [((x, y, z) from, (x, y, z) to)]."""
    for step in steps:
        got = flood(coll, seeds, step, standable, max_nodes)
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


def map_paths(name, root=None, arena=None):
    """(collision .dcc, mpgame.bin, mpnav.bin) of a built MP map. A CE multiplayer map has one BSP; more is an error. arena: a Halo 2 map hosted in `name`
    (MIDSHIP in hangemhigh, mp_maps.MP_H2_HOSTED): its converted collision (convert_h2bsp.py, assets_build/h2/<arena>/) and the host's _<arena> rows."""
    root = Path(root or Path(__file__).resolve().parents[2] / "assets_build")
    base = root / name
    if arena:
        return root / "h2" / arena / f"{arena}.dcc", base / f"mpgame_{arena}.bin", base / f"mpnav_{arena}.bin"
    dccs = sorted((base / "bsp").glob("*.dcc"))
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
    import arena_bake
    import export_netgame
    coll = arena_bake.Coll(Path(argv[0]))
    starts, flags, _items, _colls, _paths = export_netgame.unpack(Path(argv[1]).read_bytes())
    seeds = [s[0] for s in starts]
    teleports = [(flags[a][0], flags[b][0]) for a, b in export_netgame.teleporter_pairs(flags)]
    nodes, out, step = build(coll, seeds, arena_bake.standable, teleports)
    data = pack(nodes, out)
    Path(argv[2]).write_bytes(data)
    kinds = [k for row in out for _, k, _ in row]
    print(f"mp_nav_bake: {len(nodes)} nodes at {step} wu, {len(kinds)} links (walk {kinds.count(LINK_WALK)}, drop {kinds.count(LINK_DROP)}, "
          f"teleport {kinds.count(LINK_TELEPORT)}) -> {argv[2]} {len(data)} B")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
