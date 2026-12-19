"""MULTIPLAYER map data (docs/archive/multiplayer/MP_PORT_PLAN.md S4; tracker F15): the scenario's netgame rows as mpgame.bin, read by src/mp_netgame.h.

What OpenCE reads from the scenario for a game engine, kept 1:1 (field names as invader's scenario.json):
  - player starting locations: position, facing, team index, bsp index, type 0-3 (game/players.c:1279 find_best_starting_location_index,
    game/game_engine.c:3670 match_game_type);
  - netgame flags: position, facing, type (ctf flag ... teleport from, teleport to, hill flag), usage id (a teleporter pair's channel; a flag's team);
  - netgame equipment: flags, type 0-3, team index, spawn time, position, facing, item collection (game/game_engine.c:9045 game_engine_update_item_spawn);
  - the item collections those name: default spawn time, permutations (weight, item tag path).
Item tag paths are kept as text (64 B rows): the level maps them to its weapon / equipment slots at load (S6). No starting equipment yet (S5 check).

Format (little endian), version 2:
  header 20 B   'MPG1', u16 version, u16 starts, u16 flags, u16 items, u16 collections, u16 permutations, u16 paths, u16 lifts (0: none)
  extra   4 B   u16 kill boxes (0: none), u16 pad (version 2 only)
  start  28 B   f32 pos[3], f32 facing, i16 team, i16 bsp, i16 type[4]
  flag   20 B   f32 pos[3], f32 facing, i16 type, i16 usage
  item   32 B   f32 pos[3], f32 facing, i16 type[4], i16 team, i16 spawn_time, u16 flags, i16 collection (-1 none)
  coll    8 B   u16 first permutation, u16 count, i16 default spawn time, u16 pad
  perm    8 B   f32 weight, i16 path (-1 none), u16 pad
  path   64 B   tag path, NUL padded
  lift  112 B   u8 kind, 3 pad, f32 a[3], b[3], axes[9], half[3], dir[3], acc[6]: src/mp_lift.h mp_lift_t as the SH-4 lays it out (a Halo 2 Map Pack map's gravity lifts, #589)
  kill   60 B   f32 origin[3], forward[3], left[3], up[3], extent[3]: src/mp_kill.h
                mp_kill_box_t (a Halo 2 arena's kill boxes)
Run: python tools/assets/export_netgame.py <map name> <out mpgame.bin>   (reads the map through halotags, HALO_XISO in config/config.local)"""
import struct
import sys
from pathlib import Path

MAGIC = b"MPG1"
VERSION = 2
HEADER = struct.Struct("<4s8H")
EXTRA = struct.Struct("<HH")
START = struct.Struct("<4f6h")
FLAG = struct.Struct("<4f2h")
ITEM = struct.Struct("<4f6hHh")
COLL = struct.Struct("<HHhH")
PERM = struct.Struct("<fhH")
PATH_BYTES = 64
LIFT = struct.Struct("<B3x27f")
KILL = struct.Struct("<15f")

# invader ScenarioSpawnType / ScenarioNetgameFlagType option order = OpenCE's enums (src/mp_engine.h MP_GT_*: none 0 ... all games 12)
SPAWN_TYPES = ["none", "ctf", "slayer", "oddball", "king of the hill", "race", "terminator", "stub", "ignored1", "ignored2", "ignored3", "ignored4",
               "all games", "all except ctf", "all except race and ctf"]
FLAG_TYPES = ["ctf flag", "ctf vehicle", "oddball ball spawn", "race track", "race vehicle", "vegas bank", "teleport from", "teleport to", "hill flag"]
FLAG_TELEPORT_FROM, FLAG_TELEPORT_TO = 6, 7
assert HEADER.size == 20 and START.size == 28 and FLAG.size == 20 and ITEM.size == 32 and COLL.size == 8 and PERM.size == 8 and LIFT.size == 112


def enum_index(value, options):
    """halotags gives an enum as its option name (or the raw number past the list)."""
    if isinstance(value, int):
        return value
    return options.index(value)


def index16(v):
    """An Index field: 0xFFFF / -1 = none."""
    v = int(v)
    return -1 if v in (-1, 0xFFFF) else v


def pack(starts, flags, items, collections, paths, lifts=(), kills=()):
    """starts: [(pos, facing, team, bsp, types)]; flags: [(pos, facing, type, usage)]; items: [(pos, facing, types, team, spawn_time, flags, coll)];
    collections: [(default_spawn_time, [(weight, path index)])]; paths: [str];
    lifts: [(kind, a[3], b[3], axes 3x3, half[3], dir[3], acc x6)] (export_netgame_h2.lift_rows);
    kills: [(origin, forward, left, up, extent), each 3 floats] (export_netgame_h2.kill_rows)."""
    perms = [p for _, ps in collections for p in ps]
    for n, what in ((len(starts), "starts"), (len(flags), "flags"), (len(items), "items"), (len(collections), "collections"), (len(perms), "permutations"),
                    (len(paths), "paths"), (len(lifts), "lifts"), (len(kills), "kill boxes")):
        if n > 0xFFFF:
            raise ValueError(f"{n} {what}: over 65535")
    out = bytearray(HEADER.pack(MAGIC, VERSION, len(starts), len(flags), len(items), len(collections), len(perms), len(paths), len(lifts)))
    out += EXTRA.pack(len(kills), 0)
    for pos, facing, team, bsp, types in starts:
        out += START.pack(*pos, facing, team, bsp, *types)
    for pos, facing, typ, usage in flags:
        out += FLAG.pack(*pos, facing, typ, usage)
    for pos, facing, types, team, spawn_time, fl, coll in items:
        out += ITEM.pack(*pos, facing, *types, team, spawn_time, fl, coll)
    first = 0
    for default_time, ps in collections:
        out += COLL.pack(first, len(ps), default_time, 0)
        first += len(ps)
    for weight, path in perms:
        out += PERM.pack(weight, path, 0)
    for p in paths:
        b = p.encode("latin-1")
        if len(b) >= PATH_BYTES:
            raise ValueError(f"tag path over {PATH_BYTES - 1} B: {p}")
        out += b.ljust(PATH_BYTES, b"\0")
    for kind, a, b, axes, half, d, *acc in lifts:
        if kind not in (0, 1, 2):   # mp_netgame.h refuses the whole file
            raise ValueError(f"lift shape {kind}: not a box, pill or wedge")
        out += LIFT.pack(kind, *a, *b, *[float(x) for r in axes for x in r], *half, *d, *acc)
    for box in kills:
        out += KILL.pack(*[float(x) for v in box for x in v])
    return bytes(out)


def unpack(data):
    """The inverse of pack (tests, the census)."""
    magic, version, ns, nf, ni, nc, np_, nt, nl = HEADER.unpack_from(data, 0)
    if magic != MAGIC or version != VERSION:
        raise ValueError(f"not an mpgame.bin v{VERSION}")
    nk = EXTRA.unpack_from(data, HEADER.size)[0]
    o = HEADER.size + EXTRA.size
    starts = []
    for _ in range(ns):
        v = START.unpack_from(data, o); o += START.size
        starts.append((v[0:3], v[3], v[4], v[5], v[6:10]))
    flags = []
    for _ in range(nf):
        v = FLAG.unpack_from(data, o); o += FLAG.size
        flags.append((v[0:3], v[3], v[4], v[5]))
    items = []
    for _ in range(ni):
        v = ITEM.unpack_from(data, o); o += ITEM.size
        items.append((v[0:3], v[3], v[4:8], v[8], v[9], v[10], v[11]))
    colls = []
    for _ in range(nc):
        colls.append(COLL.unpack_from(data, o)); o += COLL.size
    perms = []
    for _ in range(np_):
        w, path, _ = PERM.unpack_from(data, o); o += PERM.size
        perms.append((w, path))
    paths = []
    for _ in range(nt):
        paths.append(data[o:o + PATH_BYTES].split(b"\0")[0].decode("latin-1")); o += PATH_BYTES
    o += nl * LIFT.size   # the lifts: unpack_lifts
    o += nk * KILL.size   # the kill boxes: unpack_kills
    if o != len(data):
        raise ValueError(f"mpgame.bin: {len(data) - o} B past the rows")
    collections = [(dt, perms[first:first + n]) for first, n, dt, _ in colls]
    return starts, flags, items, collections, paths


def unpack_lifts(data):
    """The lift rows after the paths: [(kind, a, b, axes 3x3, half, dir, acc x6)], pack's order (unpack checks the size)."""
    nl = HEADER.unpack_from(data, 0)[8]
    first = len(data) - nl * LIFT.size - _kill_count(data) * KILL.size
    rows = []
    for k in range(nl):
        v = LIFT.unpack_from(data, first + k * LIFT.size)
        rows.append((v[0], v[1:4], v[4:7], (v[7:10], v[10:13], v[13:16]), v[16:19], v[19:22], *v[22:28]))
    return rows


def _kill_count(data):
    return EXTRA.unpack_from(data, HEADER.size)[0]


def unpack_kills(data):
    """The kill boxes, last in the file: [(origin, forward, left, up, extent)]."""
    nk = _kill_count(data)
    first = len(data) - nk * KILL.size
    rows = []
    for k in range(nk):
        v = KILL.unpack_from(data, first + k * KILL.size)
        rows.append(tuple(v[3 * j:3 * j + 3] for j in range(5)))
    return rows


def from_scenario(scn):
    """The rows of a halotags scenario node (any object with ["player starting locations"] etc. of nodes / dicts)."""
    starts = [(tuple(s["position"]), float(s["facing"]), index16(s["team index"]), index16(s["bsp index"]),
               tuple(enum_index(s[f"type {k}"], SPAWN_TYPES) for k in range(4))) for s in scn["player starting locations"]]
    flags = [(tuple(f["position"]), float(f["facing"]), enum_index(f["type"], FLAG_TYPES), index16(f["usage id"])) for f in scn["netgame flags"]]
    paths, path_index, collections, coll_index, items = [], {}, [], {}, []

    def path_id(p):
        if not p:
            return -1
        if p not in path_index:
            path_index[p] = len(paths)
            paths.append(p)
        return path_index[p]

    for e in scn["netgame equipment"]:
        dep = e["item collection"]
        coll = -1
        if dep and getattr(dep, "tag", None) is not None:
            key = dep.path
            if key not in coll_index:
                node = dep.tag.node
                perms = [(float(p["weight"]), path_id(p["item"].path if p["item"] else None)) for p in node["permutations"]]
                coll_index[key] = len(collections)
                collections.append((int(node["default spawn time"]), perms))
            coll = coll_index[key]
        items.append((tuple(e["position"]), float(e["facing"]), tuple(enum_index(e[f"type {k}"], SPAWN_TYPES) for k in range(4)),
                      index16(e["team index"]), int(e["spawn time"]), int(e["flags"]) & 0xFFFF, coll))
    return starts, flags, items, collections, paths


GT_CTF, GT_SLAYER, GT_RACE, GT_ALL, GT_ALL_NON_TEAM, GT_ALL_NORMAL = 1, 2, 5, 12, 13, 14


def match_game_type(game_type, types):
    """OpenCE game/game_engine.c:3670 match_game_type with a game engine running (src/mp_engine.h mp_match_game_type, the runtime's copy)."""
    r = False
    for e in types:
        r |= e == game_type
        if e == GT_ALL:
            r = True
        elif e == GT_ALL_NON_TEAM:
            r |= game_type != GT_CTF
        elif e == GT_ALL_NORMAL:
            r |= game_type != GT_CTF and game_type != GT_RACE
    return r


def slayer_start(start):
    """A start row a Slayer match may rate (game_engine.c:7725-7728: a start whose types miss the game type rates 0)."""
    return match_game_type(GT_SLAYER, start[4])


def teleporter_pairs(flags):
    """[(from flag index, to flag index)]: each 'teleport from' to the first 'teleport to' of the same usage id (OpenCE's team_index:
    game/game_engine.c:4537-4564 game_engine_update_teleporter, :5469 find_netgame_flags with maximum 1)."""
    to = {}
    for i, (_, _, typ, usage) in enumerate(flags):
        if typ == FLAG_TELEPORT_TO:
            to.setdefault(usage, i)
    return [(i, to[usage]) for i, (_, _, typ, usage) in enumerate(flags) if typ == FLAG_TELEPORT_FROM and usage in to]


def main(argv):
    if len(argv) != 2:
        print(__doc__)
        return 2
    sys.path.insert(0, str(Path(__file__).resolve().parent))
    import halotags
    m = halotags.load_map(argv[0])
    scn = m.tags[m.scenario_id & 0xFFFF].node
    rows = from_scenario(scn)
    import mp_starts
    out_path = Path(argv[1])
    mp_starts.write_source(out_path, rows[0])
    rows = mp_starts.apply_to_rows(rows, out_path.parent.name, out_path.parent, "export_netgame")
    data = pack(*rows)
    out_path.write_bytes(data)
    s, f, i, c, p = rows
    print(f"export_netgame: {argv[0]}: {len(s)} starts ({sum(1 for x in s if slayer_start(x))} Slayer), {len(f)} flags ({len(teleporter_pairs(f))} teleporter pairs), {len(i)} items, {len(c)} collections, "
          f"{len(p)} item paths -> {argv[1]} {len(data)} B")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
