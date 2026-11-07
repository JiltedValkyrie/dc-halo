"""MULTIPLAYER Halo 2 map data (docs/archive/multiplayer/MP_PORT_PLAN.md S4b; tracker F15): a Halo 2 multiplayer scenario's netgame rows as the same mpgame.bin v1
export_netgame.py writes for a CE map, read by src/mp_netgame.h. Halo: DCE DEPARTURE (her pick: MIDSHIP hosted in a CE multiplayer folder); OpenCE has no
Halo 2 anything, so the rows are decoded from her disc's data and the RULES that read them stay OpenCE's (game/game_engine.c:3670 match_game_type,
:7524 game_engine_get_starting_location_rating).

Halo 2 Xbox scnr layout (cache version 8), decoded 2026-11-03 from midship.map (HALO2_DECOMP clone, branch dce-notes, docs/dce_notes/h2_mp_netgame.md):
  +0x100 player starting locations, 0x34: f32 pos[3], f32 facing (rad), i16 team (+0x10), i16 bsp (+0x12), i16 game type[4] (+0x14), i16 spawn type[4] (+0x1C)
  +0x118 netgame flags, 0x20: f32 pos[3], f32 facing, i16 type (+0x10), i16 team (+0x12), i16 identifier (+0x14), i16 flags (+0x16), string id x2
  +0x120 netgame equipment, 0x90: u32 flags, i16 game type[4] (+0x04), i16 spawn time s (+0x0E; 0 = the collection's; Scholar MED-HIGH),
         f32 pos[3] (+0x40), f32 yaw pitch roll (+0x4C), itmc tagref (+0x58)
  itmc +0x00 permutations, 16 B: f32 weight, weap / eqip tagref (+0x04)
Game type values: the 48 Midship starts and 21 equipment rows all hold 12 (CE's "all games", game_engine.c:637 _game_engine_all), so the CE enum is kept as is.
Flag type enum (XboxChaos Assembly Plugins/Halo2/scnr.xml, Netgame Flags; agrees with the rows of midship, lockout, cyclotron): 0 CTF flag spawn, 1 CTF flag return,
2 bomb spawn, 3 bomb return, 4 oddball spawn, 5 unknown, 6 race checkpoint, 7 / 8 teleporter source / destination, 9 headhunter bin, 10 territories flag, 11-18 King hill 0-7.
Team: 0 red, 1 blue, 8 neutral. Flags bit 2: neutral flag / bomb game (dropped: CE CTF has two teams).
Kept as CE rows: flag spawn of team 0 / 1 -> ctf flag, usage team; oddball spawn -> ball spawn, usage = its order (H2 ids are all 0; CE usage = ball index);
King hill k, identifier 0 -> hill flag, usage k. A hill is a ring of floor points, the shape CE hills have (no trigger volume), so find_hill reads it as is.
CE reads at most 12 points of a hill: a ring over that is cut to its convex hull, then the corners that lose least area go (hill_points). Identifier 1 of a hill type
is one lone point inside the ring (midship, cyclotron), not ring: dropped, purpose not decoded. Dropped: bomb, flag return, territories. No map here has a race checkpoint,
so Race stays without a track: F-MP-RACE-NOFLAGS. A teleporter row is refused: the pairing is not decoded.
Weapons: Scholar's swap (MP_DISC3_MAP_PICKS.md "MIDSHIP weapon swap") maps each Halo 2 item path onto the HOST map's CE tag path (H2_TO_CE); an unmapped path fails.
Run: python tools/assets/export_netgame_h2.py <midship> <out mpgame.bin>   (the map from DCE_H2_MAPS / export/h2/maps, h2map.find_map)"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import export_netgame as en  # noqa: E402

START_BLOCK, START_SIZE = 0x100, 0x34
FLAG_BLOCK, FLAG_SIZE = 0x118, 0x20
EQUIP_BLOCK, EQUIP_SIZE = 0x120, 0x90
EQUIP_SPAWN, EQUIP_POS, EQUIP_ITMC = 0x0E, 0x40, 0x58
NONE = 0xFFFFFFFF   # an empty tag reference
H2_TELEPORT_TYPES = (7, 8)   # no row on the three hosted maps
H2_FLAG_SPAWN, H2_BALL_SPAWN, H2_HILL_FIRST, H2_HILL_LAST = 0, 4, 11, 18
CE_FLAG_CTF, CE_FLAG_BALL, CE_FLAG_RACE, CE_FLAG_HILL = 0, 2, 3, 8   # export_netgame.FLAG_TYPES
CE_HILL_POINTS = 12   # src/mp_king.h MP_KING_MAX_POINTS
H2_TO_CE = {   # Scholar 2026-11-02 (MP_DISC3_MAP_PICKS.md), Lead ratified; Halo 2 weapon / equipment tag path -> CE tag path in the host map
    "objects\\weapons\\rifle\\battle_rifle\\battle_rifle": "weapons\\pistol\\pistol",
    "objects\\weapons\\rifle\\smg\\smg": "weapons\\assault rifle\\assault rifle",
    "objects\\weapons\\rifle\\covenant_carbine\\covenant_carbine": "weapons\\plasma rifle\\plasma rifle",
    "objects\\weapons\\melee\\energy_blade\\energy_blade": "weapons\\shotgun\\shotgun",
    "objects\\weapons\\support_low\\brute_shot\\brute_shot": "weapons\\rocket launcher\\rocket launcher",
    "objects\\weapons\\pistol\\needler\\needler": "weapons\\needler\\needler",
    "objects\\weapons\\pistol\\plasma_pistol\\plasma_pistol": "weapons\\plasma pistol\\plasma pistol",
    "objects\\weapons\\rifle\\plasma_rifle\\plasma_rifle": "weapons\\plasma rifle\\plasma rifle",
    "objects\\weapons\\rifle\\shotgun\\shotgun": "weapons\\shotgun\\shotgun",
    "objects\\weapons\\grenade\\frag_grenade\\frag_grenade": "weapons\\frag grenade\\frag grenade",
    "objects\\weapons\\grenade\\plasma_grenade\\plasma_grenade": "weapons\\plasma grenade\\plasma grenade",
    # Lockout / Ivory Tower additions, Scholar 2026-11-03 (MP_DISC3_MAP_PICKS.md "H2 -> CE swap additions"); the host hangemhigh holds every target tag
    "objects\\weapons\\pistol\\magnum\\magnum": "weapons\\pistol\\pistol",
    "objects\\weapons\\rifle\\sniper_rifle\\sniper_rifle": "weapons\\sniper rifle\\sniper rifle",
    "objects\\weapons\\support_high\\rocket_launcher\\rocket_launcher": "weapons\\rocket launcher\\rocket launcher",
    "objects\\powerups\\over_shield\\over_shield": "powerups\\over shield",
    "objects\\powerups\\rocket_launcher_ammo\\rocket_launcher_ammo": "powerups\\rocket launcher ammo\\rocket launcher ammo",
    # Zanzibar (#52), host bloodgulch: camo, same pattern as over_shield (the CE eqip is powerups\active camouflage); the vehicle itmc rows wait for Scholar
    "objects\\powerups\\active_camouflage\\active_camouflage": "powerups\\active camouflage",
}
H2_ZANZIBAR_ONLY = ("objects\\powerups\\active_camouflage\\active_camouflage",)   # Zanzibar's host (bloodgulch) has the camo eqip, hangemhigh does not
H2_COMMON_TARGETS = tuple(dict.fromkeys(v for k, v in H2_TO_CE.items() if k not in H2_ZANZIBAR_ONLY))   # Midship \\ Lockout \\ Ivory Tower (hangemhigh)
H2_MAP_TARGETS = {   # the CE paths a hosted map's mpgame rows name = what the host's weapons.bin must carry (export_weapons.mp_hosted_item_tags); Zanzibar: the 11 its export lists (#52)
    "zanzibar": ("weapons\\pistol\\pistol", "weapons\\shotgun\\shotgun", "weapons\\needler\\needler", "weapons\\plasma rifle\\plasma rifle", "weapons\\rocket launcher\\rocket launcher",
                 "weapons\\assault rifle\\assault rifle", "weapons\\sniper rifle\\sniper rifle", "weapons\\frag grenade\\frag grenade", "weapons\\plasma grenade\\plasma grenade",
                 "powerups\\rocket launcher ammo\\rocket launcher ammo", "powerups\\active camouflage"),
}


def i16(mm, off):
    return struct.unpack_from("<h", mm, off)[0]


def hill_points(rows):
    """A hill's (x, y, z) rows, at most CE_HILL_POINTS: as they are when they fit, else the convex hull, then the corner cutting the smallest triangle goes, in turn."""
    if len(rows) <= CE_HILL_POINTS:
        return list(rows)

    def cross(o, a, b):
        return (a[0] - o[0]) * (b[1] - o[1]) - (a[1] - o[1]) * (b[0] - o[0])

    def half(pts):
        out = []
        for p in pts:
            while len(out) >= 2 and cross(out[-2], out[-1], p) <= 0:
                out.pop()
            out.append(p)
        return out[:-1]

    pts = sorted(set(rows), key=lambda p: (p[0], p[1]))
    hull = half(pts) + half(pts[::-1])
    while len(hull) > CE_HILL_POINTS:
        n = len(hull)
        cut = min(range(n), key=lambda i: abs(cross(hull[i - 1], hull[i], hull[(i + 1) % n])))
        del hull[cut]
    return hull


def from_h2(m):
    """The mpgame.bin rows (export_netgame.pack order) of an h2map.H2Map's scenario."""
    scn = next(t for t in m.tags if t[0] == "scnr")
    o, mm = m.off(scn[2]), m.m
    starts = []
    n, a = m.block(o, START_BLOCK)
    for k in range(n):
        e = a + START_SIZE * k
        pos = struct.unpack_from("<3f", mm, e)
        facing, = struct.unpack_from("<f", mm, e + 0x0C)
        starts.append((pos, facing, i16(mm, e + 0x10), i16(mm, e + 0x12), tuple(i16(mm, e + 0x14 + 2 * j) for j in range(4))))
    flags, balls, hills = [], 0, {}
    n, a = m.block(o, FLAG_BLOCK)
    for k in range(n):
        e = a + FLAG_SIZE * k
        typ, team, ident = i16(mm, e + 0x10), i16(mm, e + 0x12), i16(mm, e + 0x14)
        pos = struct.unpack_from("<3f", mm, e)
        facing, = struct.unpack_from("<f", mm, e + 0x0C)
        if typ in H2_TELEPORT_TYPES:
            raise ValueError(f"netgame flag {k}: Halo 2 type {typ} (teleporter pairing) is not decoded: check it before a map with teleporters ships")
        if typ == H2_FLAG_SPAWN and team in (0, 1):
            flags.append((pos, facing, CE_FLAG_CTF, team))
        elif typ == H2_BALL_SPAWN:
            flags.append((pos, facing, CE_FLAG_BALL, balls))
            balls += 1
        elif H2_HILL_FIRST <= typ <= H2_HILL_LAST and ident == 0:
            hills.setdefault(typ - H2_HILL_FIRST, []).append(pos)
    for hill in sorted(hills):
        flags += [(p, 0.0, CE_FLAG_HILL, hill) for p in hill_points(hills[hill])]
    homes = {f[3]: f[0] for f in reversed(flags) if f[2] == CE_FLAG_CTF}
    if len(homes) == 2:   # DEPARTURE: Halo 2 starts carry no usable team (midship all neutral, lockout / cyclotron all red) and CE CTF spawns a team only at its own starts
        starts = [(p, fa, min(homes, key=lambda t: sum((p[j] - homes[t][j]) ** 2 for j in range(3))), b, ty) for p, fa, _, b, ty in starts]   # team_bound reads it, only CTF: nearer own flag
    paths, path_index, collections, coll_index, items = [], {}, [], {}, []

    def path_id(p):
        if p not in path_index:
            path_index[p] = len(paths)
            paths.append(p)
        return path_index[p]

    n, a = m.block(o, EQUIP_BLOCK)
    empty = vehicles = 0
    for k in range(n):
        e = a + EQUIP_SIZE * k
        datum, = struct.unpack_from("<I", mm, e + EQUIP_ITMC + 4)
        if datum == NONE or not m.ref_name(datum):   # an equipment row naming no collection (Lockout has 2): nothing to spawn, skipped
            empty += 1
            continue
        if mm[e + EQUIP_ITMC:e + EQUIP_ITMC + 4][::-1] == b"vehc":   # a vehicle spawn (Zanzibar has 7): the host's vehicles.bin / vehpaths.bin carry vehicles, not mpgame (#52, Scholar's vehicle swap)
            vehicles += 1
            continue
        if mm[e + EQUIP_ITMC:e + EQUIP_ITMC + 4][::-1] != b"itmc":
            raise ValueError(f"netgame equipment {k}: no itmc reference at +0x{EQUIP_ITMC:x}")
        itmc = m.ref_name(datum)
        if itmc not in coll_index:
            to = m.tag_offset("itmc", itmc)
            pn, po = m.block(to, 0)
            perms = []
            for p in range(pn):
                weight, = struct.unpack_from("<f", mm, po + 16 * p)
                h2 = m.ref_name(struct.unpack_from("<I", mm, po + 16 * p + 8)[0])
                if h2 not in H2_TO_CE:
                    raise ValueError(f"{itmc}: Halo 2 item {h2!r} has no CE swap (H2_TO_CE)")
                perms.append((weight, path_id(H2_TO_CE[h2])))
            coll_index[itmc] = len(collections)
            collections.append((0, perms))
        pos = struct.unpack_from("<3f", mm, e + EQUIP_POS)
        yaw, = struct.unpack_from("<f", mm, e + EQUIP_POS + 12)
        items.append((pos, yaw, tuple(i16(mm, e + 4 + 2 * j) for j in range(4)), -1, i16(mm, e + EQUIP_SPAWN),
                      struct.unpack_from("<I", mm, e)[0] & 0xFFFF, coll_index[itmc]))
    if empty:
        print(f"export_netgame_h2: skipped {empty} empty itmc")
    if vehicles:
        print(f"export_netgame_h2: skipped {vehicles} vehicle spawns (vehc)")
    return starts, flags, items, collections, paths


def type_mask(flags):
    """Bit per MP_TYPE_* (src/mp_types.h) the rows can run: both CTF flags, hill 0, a ball spawn, a race track; Slayer always."""
    kinds = {(f[2], f[3]) for f in flags}
    mask = 3
    if {(CE_FLAG_CTF, 0), (CE_FLAG_CTF, 1)} <= kinds:
        mask |= 1 << 2
    if (CE_FLAG_HILL, 0) in kinds:
        mask |= 3 << 3
    if any(k == CE_FLAG_BALL for k, _ in kinds):
        mask |= 1 << 5
    if any(k == CE_FLAG_RACE for k, _ in kinds):
        mask |= 1 << 6
    return mask


H2_MAPS = ("midship", "lockout", "cyclotron")   # mp_maps rows 13, 14, 15


def types_header(masks):
    rows = ", ".join(f"0x{m:02X}u" for m in masks)
    return ("/* GENERATED: python tools/assets/export_netgame_h2.py --types src/mp_h2_types.h. Bit per MP_TYPE_* each Halo 2 map's netgame rows can run; "
            f"rows 13-15 = {', '.join(H2_MAPS)}. tests/test_export_netgame_h2.py checks it against the maps. */\n"
            "#ifndef MP_H2_TYPES_H\n#define MP_H2_TYPES_H\n#define MP_H2_FIRST_MAP 13\n"
            f"static const unsigned char mp_h2_types[3] = {{ {rows} }};\n#endif\n")


def map_masks():
    import h2map
    out = []
    for name in H2_MAPS:
        with h2map.H2Map(h2map.require_maps(name + ".map")[name + ".map"]) as m:
            out.append(type_mask(from_h2(m)[1]))
    return out


def main(argv):
    if len(argv) == 2 and argv[0] == "--types":
        Path(argv[1]).write_text(types_header(map_masks()), newline="\n")
        return 0
    if len(argv) != 2:
        print(__doc__)
        return 2
    import h2map
    path = h2map.require_maps(argv[0] + ".map")[argv[0] + ".map"]
    with h2map.H2Map(path) as m:
        rows = from_h2(m)
    data = en.pack(*rows)
    Path(argv[1]).write_bytes(data)
    s, f, i, c, p = rows
    slayer = sum(1 for x in s if en.slayer_start(x))
    print(f"export_netgame_h2: {argv[0]}: {len(s)} starts ({slayer} Slayer), {len(f)} flags, {len(i)} items, {len(c)} collections, {len(p)} item paths -> {argv[1]} "
          f"{len(data)} B")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
