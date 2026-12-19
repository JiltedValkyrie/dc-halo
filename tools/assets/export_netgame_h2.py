"""MULTIPLAYER Halo 2 map data (docs/archive/multiplayer/MP_PORT_PLAN.md S4b; tracker F15): a Halo 2 multiplayer scenario's netgame rows as the same mpgame.bin v1
export_netgame.py writes for a CE map, read by src/mp_netgame.h. Halo: DCE DEPARTURE (MIDSHIP hosted in a CE multiplayer folder); OpenCE has no
Halo 2 anything, so the rows are decoded from retail disc's data and the RULES that read them stay OpenCE's (game/game_engine.c:3670 match_game_type,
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
so Race stays without a track: F-MP-RACE-NOFLAGS. Teleporters (#594): Halo 2 pairs a type 7 (source) and a type 8 (destination) row by identifier alone, team ignored: the
first source and the first destination of an identifier, in flag block order, make one one-way CE pair (usage g, g = the pair's order). Identifiers above 15 are ignored, as
Halo 2 ignores them; an identifier with only sources or only destinations is skipped with a warning (Halo 2 builds no link for it).
Weapons: Scholar's swap (MP_DISC3_MAP_PICKS.md "MIDSHIP weapon swap") maps each Halo 2 item path onto the HOST map's CE tag path (H2_TO_CE); an unmapped path fails.
Run: python tools/assets/export_netgame_h2.py <midship> <out mpgame.bin>   (the map from DCE_H2_MAPS / export/h2/maps, h2map.find_map)"""
import itertools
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
H2_TELEPORT_TYPES = (7, 8)   # source, destination
H2_TELEPORT_ID_MAX = 15   # Halo 2 ignores a teleporter identifier above this (decomp src/teleporters.cpp 70-80, h2_mp_maps_on_disc.md; CONFIRMED)
H2_FLAG_SPAWN, H2_BALL_SPAWN, H2_HILL_FIRST, H2_HILL_LAST = 0, 4, 11, 18
CE_FLAG_CTF, CE_FLAG_BALL, CE_FLAG_RACE, CE_FLAG_HILL = 0, 2, 3, 8   # export_netgame.FLAG_TYPES
CE_FLAG_TELE_FROM, CE_FLAG_TELE_TO = 6, 7   # export_netgame.FLAG_TELEPORT_FROM / _TO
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
    # Colossus and Burial Mounds (#541): the beam rifle is the Halo 2 long-range rifle, the CE sniper rifle is its swap
    "objects\\weapons\\rifle\\beam_rifle\\beam_rifle": "weapons\\sniper rifle\\sniper rifle",
    "objects\\weapons\\support_high\\rocket_launcher\\rocket_launcher": "weapons\\rocket launcher\\rocket launcher",
    "objects\\powerups\\over_shield\\over_shield": "powerups\\over shield",
    "objects\\powerups\\rocket_launcher_ammo\\rocket_launcher_ammo": "powerups\\rocket launcher ammo\\rocket launcher ammo",
    # Zanzibar (#52), host bloodgulch: camo, same pattern as over_shield (the CE eqip is powerups\active camouflage); the vehicle itmc rows wait for Scholar
    "objects\\powerups\\active_camouflage\\active_camouflage": "powerups\\active camouflage",
}
# The Map Pack maps (#589), stand-ins decided 2026-12-11 (tracker F-MMP-SWAP-*): the Brute plasma rifle is the CE plasma rifle, the Sentinel beam the CE sniper
# rifle (as the beam rifle); an ammo pickup is its gun's swap's CE ammo pickup (both hosts carry each one). Kept apart so the retail hosts' tables stay as they were.
H2_PACK_TO_CE = {
    "objects\\weapons\\rifle\\brute_plasma_rifle\\brute_plasma_rifle": "weapons\\plasma rifle\\plasma rifle",
    "objects\\characters\\sentinel_aggressor\\weapons\\beam\\sentinel_aggressor_beam": "weapons\\sniper rifle\\sniper rifle",
    "objects\\powerups\\sniper_rifle_ammo\\sniper_rifle_ammo": "powerups\\sniper rifle ammo\\sniper rifle ammo",
    "objects\\powerups\\battle_rifle_ammo\\br_ammo": "powerups\\pistol ammo\\pistol ammo",
    "objects\\powerups\\pistol_ammo\\pistol_ammo": "powerups\\pistol ammo\\pistol ammo",
    "objects\\powerups\\shotgun_ammo\\shotgun_ammo": "powerups\\shotgun ammo\\shotgun ammo",
    "objects\\powerups\\smg_ammo\\smg_ammo": "powerups\\assault rifle ammo\\assault rifle ammo",
}


def ce_target(h2):
    """the tag path a Halo 2 item is placed as: the Halo 2 gun itself when the engine has it as a kind (a row of mp_h2_guns.GUNS, with WPN_H2_ON), else its Halo CE swap"""
    import mp_h2_guns
    import mp_h2_weapons
    return h2 if mp_h2_weapons.enabled() and any(g["weapon"] == h2 for g in mp_h2_guns.GUNS) else H2_TO_CE[h2] if h2 in H2_TO_CE else H2_PACK_TO_CE[h2]


H2_ZANZIBAR_ONLY = ("objects\\powerups\\active_camouflage\\active_camouflage",)   # Zanzibar's host (bloodgulch) has the camo eqip, hangemhigh does not
H2_COMMON_TARGETS = tuple(dict.fromkeys(v for k, v in H2_TO_CE.items() if k not in H2_ZANZIBAR_ONLY))   # Midship \\ Lockout \\ Ivory Tower (hangemhigh)
H2_MAP_TARGETS = {   # the CE paths a hosted map's mpgame rows name = what the host's weapons.bin must carry (export_weapons.mp_hosted_item_tags); Zanzibar: the 11 its export lists (#52)
    "zanzibar": ("weapons\\pistol\\pistol", "weapons\\shotgun\\shotgun", "weapons\\needler\\needler", "weapons\\plasma rifle\\plasma rifle", "weapons\\rocket launcher\\rocket launcher",
                 "weapons\\assault rifle\\assault rifle", "weapons\\sniper rifle\\sniper rifle", "weapons\\frag grenade\\frag grenade", "weapons\\plasma grenade\\plasma grenade",
                 "powerups\\rocket launcher ammo\\rocket launcher ammo", "powerups\\active camouflage"),
    "burial_mounds": ("weapons\\pistol\\pistol", "weapons\\shotgun\\shotgun", "weapons\\needler\\needler", "weapons\\plasma rifle\\plasma rifle", "weapons\\plasma pistol\\plasma pistol",
                      "weapons\\rocket launcher\\rocket launcher", "weapons\\assault rifle\\assault rifle", "weapons\\sniper rifle\\sniper rifle", "weapons\\frag grenade\\frag grenade",
                      "weapons\\plasma grenade\\plasma grenade"),   # #541: its 10 targets, host bloodgulch
}
_P, _SG, _ND, _PR, _PP, _RL, _AR, _SR = ("weapons\\pistol\\pistol", "weapons\\shotgun\\shotgun", "weapons\\needler\\needler", "weapons\\plasma rifle\\plasma rifle",
                                         "weapons\\plasma pistol\\plasma pistol", "weapons\\rocket launcher\\rocket launcher", "weapons\\assault rifle\\assault rifle", "weapons\\sniper rifle\\sniper rifle")
_FG, _PG, _RLA, _CAMO, _OS = ("weapons\\frag grenade\\frag grenade", "weapons\\plasma grenade\\plasma grenade", "powerups\\rocket launcher ammo\\rocket launcher ammo",
                              "powerups\\active camouflage", "powerups\\over shield")
H2_MAP_TARGETS.update({   # the Map Pack maps (#589): the swaps of the items each map's collections name (listed from the maps 2026-12-11)
    "dune": (_P, _SG, _ND, _PR, _PP, _RL, _AR, _SR, _FG, _PG),
    "warlock": (_P, _SG, _ND, _PR, _FG, _PG, _CAMO),
    "deltatap": (_P, _SG, _ND, _PR, _PP, _SR, _FG, _PG),
    "gemini": (_SG, _ND, _PR, _PP, _RL, _SR, _PG, _OS),
    "elongation": (_P, _SG, _PR, _PP, _RL, _AR, _FG, _PG),
    "containment": (_P, _SG, _ND, _PR, _PP, _RL, _AR, _SR, _FG, _PG, _RLA, _CAMO, _OS),
    "triplicate": (_P, _SG, _PR, _PP, _RL, _AR, _SR, _FG, _PG, _RLA, "powerups\\sniper rifle ammo\\sniper rifle ammo", _OS),
    "turf": (_P, _SG, _PR, _PP, _RL, _AR, _SR, _FG, _PG, "powerups\\pistol ammo\\pistol ammo", "powerups\\shotgun ammo\\shotgun ammo",
             "powerups\\assault rifle ammo\\assault rifle ammo", "powerups\\sniper rifle ammo\\sniper rifle ammo"),
    "backwash": (_P, _SG, _PR, _PP, _RL, _AR, _SR, _FG, _PG, _CAMO),
    # #594 (listed from the maps 2026-12-11)
    "coagulation": (_P, _SG, _ND, _PR, _PP, _RL, _SR, _FG, _PG, _RLA, _CAMO, _OS, "powerups\\sniper rifle ammo\\sniper rifle ammo"),
    "headlong": (_P, _SG, _ND, _PR, _PP, _RL, _AR, _SR, _FG, _PG, _RLA, _CAMO, _OS, "powerups\\sniper rifle ammo\\sniper rifle ammo"),
    "waterworks": (_P, _SG, _ND, _PR, _PP, _RL, _AR, _SR, _FG, _PG, _RLA),
    "h2_beavercreek": (_P, _SG, _ND, _PR, _PP, _RL, _AR, _SR, _FG, _PG, _OS),
})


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


SPREAD_MAPS = ("foundation", "colossus", "burial_mounds", "ascension", "dune", "warlock", "deltatap", "gemini", "elongation", "containment", "triplicate", "turf", "backwash", "coagulation", "headlong", "waterworks", "h2_beavercreek")   # #541, Map Pack (#589) and #594 maps: the cut by spread; Lockout (66 rows) and Zanzibar (112) keep the match's own first 64
MAX_STARTS = 64   # src/mp_level.h MP_LEVEL_MAX_STARTS: the match keeps the first 64 starts of its game type and drops the rest


def spread_starts(starts, cap=MAX_STARTS):
    """The `cap` starts that lie furthest apart, in scenario order (#541: Ascension 68, Burial Mounds 158, Foundation 70 rows; the match would keep the first 64 in file order, a
    clump of the map). Farthest-point order from the first start: each pick is the start whose distance to its nearest pick is largest (ties: the earlier row). Starts of one game
    type keep their share, no team is read here. Fewer than `cap` rows: unchanged."""
    if len(starts) <= cap:
        return starts
    pts = [s[0] for s in starts]
    near = [sum((pts[i][j] - pts[0][j]) ** 2 for j in range(3)) for i in range(len(pts))]
    picked = {0}
    while len(picked) < cap:
        best = max((i for i in range(len(pts)) if i not in picked), key=lambda i: (near[i], -i))
        picked.add(best)
        for i in range(len(pts)):
            d = sum((pts[i][j] - pts[best][j]) ** 2 for j in range(3))
            if d < near[i]:
                near[i] = d
    return [s for i, s in enumerate(starts) if i in picked]


RULE_BLOCK, RULE_SIZE, RULE_CHOICES = 0x128, 0x9C, 0x40   # scnr weapon rules: count +0x128, rows of 0x9c bytes, five itmc references from +0x40, 8 bytes each, datum first (dce_notes h2_mp_loadout.md)


def start_weapons(m, o):
    """the Halo 2 weapon paths the scenario's weapon rules can give a spawning player: every weapon of every item collection a rule names"""
    mm = m.m
    n, a = m.block(o, RULE_BLOCK)
    out = []
    for k in range(n):
        for j in range(5):
            e = a + RULE_SIZE * k + RULE_CHOICES + 8 * j
            datum, = struct.unpack_from("<I", mm, e)
            if datum == NONE or not m.ref_name(datum):
                continue
            to = m.tag_offset("itmc", m.ref_name(datum))
            pn, po = m.block(to, 0)
            for p in range(pn):
                h2 = m.ref_name(struct.unpack_from("<I", mm, po + 16 * p + 8)[0])
                if h2 and h2 not in out:
                    out.append(h2)
    return out


def from_h2(m, spread=False):
    """The mpgame.bin rows (export_netgame.pack order) of an h2map.H2Map's scenario; spread: cut the starts over MAX_STARTS to the ones furthest apart (SPREAD_MAPS)."""
    scn = next(t for t in m.tags if t[0] == "scnr")
    o, mm = m.off(scn[2]), m.m
    starts = []
    n, a = m.block(o, START_BLOCK)
    for k in range(n):
        e = a + START_SIZE * k
        pos = struct.unpack_from("<3f", mm, e)
        facing, = struct.unpack_from("<f", mm, e + 0x0C)
        starts.append((pos, facing, i16(mm, e + 0x10), i16(mm, e + 0x12), tuple(i16(mm, e + 0x14 + 2 * j) for j in range(4))))
    if spread and len(starts) > MAX_STARTS:
        print(f"export_netgame_h2: {len(starts)} starts, keeping the {MAX_STARTS} furthest apart")
        starts = spread_starts(starts)
    flags, balls, hills, pads = [], 0, {}, {}
    n, a = m.block(o, FLAG_BLOCK)
    for k in range(n):
        e = a + FLAG_SIZE * k
        typ, team, ident = i16(mm, e + 0x10), i16(mm, e + 0x12), i16(mm, e + 0x14)
        pos = struct.unpack_from("<3f", mm, e)
        facing, = struct.unpack_from("<f", mm, e + 0x0C)
        if typ in H2_TELEPORT_TYPES:
            pads.setdefault(ident, {}).setdefault(typ, []).append((pos, facing))   # #594: a pair is its identifier alone (team ignored), rows in flag block order
        elif typ == H2_FLAG_SPAWN and team in (0, 1):
            flags.append((pos, facing, CE_FLAG_CTF, team))
        elif typ == H2_BALL_SPAWN:
            flags.append((pos, facing, CE_FLAG_BALL, balls))
            balls += 1
        elif H2_HILL_FIRST <= typ <= H2_HILL_LAST and ident == 0:
            hills.setdefault(typ - H2_HILL_FIRST, []).append(pos)
    for hill in sorted(hills):
        flags += [(p, 0.0, CE_FLAG_HILL, hill) for p in hill_points(hills[hill])]
    g = 0
    for key in sorted(pads):   # #594: one way, source to destination, as Halo 2 pairs them: the first source and the first destination of an identifier
        src, dst = pads[key].get(H2_TELEPORT_TYPES[0], []), pads[key].get(H2_TELEPORT_TYPES[1], [])
        if not 0 <= key <= H2_TELEPORT_ID_MAX or not src or not dst:   # Halo 2 links neither
            print(f"export_netgame_h2: teleporter identifier {key}: {len(src)} sources, {len(dst)} destinations, skipped")
            continue
        if len(src) > 1 or len(dst) > 1:
            print(f"export_netgame_h2: teleporter identifier {key}: {len(src)} sources, {len(dst)} destinations, the first of each kept")
        (pa, fa), (pb, fb) = src[0], dst[0]
        flags += [(pa, fa, CE_FLAG_TELE_FROM, g), (pb, fb, CE_FLAG_TELE_TO, g)]
        g += 1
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
                if h2 not in H2_TO_CE and h2 not in H2_PACK_TO_CE:
                    raise ValueError(f"{itmc}: Halo 2 item {h2!r} has no CE swap (H2_TO_CE)")
                perms.append((weight, path_id(ce_target(h2))))
            coll_index[itmc] = len(collections)
            collections.append((0, perms))
        pos = struct.unpack_from("<3f", mm, e + EQUIP_POS)
        yaw, = struct.unpack_from("<f", mm, e + EQUIP_POS + 12)
        items.append((pos, yaw, tuple(i16(mm, e + 4 + 2 * j) for j in range(4)), -1, i16(mm, e + EQUIP_SPAWN),
                      struct.unpack_from("<I", mm, e)[0] & 0xFFFF, coll_index[itmc]))
    for h2 in start_weapons(m, o):   # a map's starting gun that is a Halo 2 gun is a path of the match with no row: the engine keeps the kind of every path (level.c mp_h2_kinds_skipped). A gun that swaps to a CE one needs no path, the CE kinds always load
        if h2 not in H2_TO_CE and h2 not in H2_PACK_TO_CE:
            raise ValueError(f"starting weapon {h2!r} has no CE swap (H2_TO_CE)")
        if ce_target(h2) == h2:
            path_id(h2)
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


H2_RETAIL_MAPS = ("midship", "lockout", "cyclotron", "zanzibar", "foundation", "colossus", "burial_mounds", "ascension")   # mp_maps rows 13 .. (src/map.c: the Halo 2 maps follow the CE ones; #541 adds the rows after Zanzibar); the lifts header covers these
H2_MAPS = H2_RETAIL_MAPS + ("dune", "warlock", "deltatap", "gemini", "elongation", "containment", "triplicate", "turf", "backwash") + ("coagulation", "headlong", "waterworks", "h2_beavercreek")   # then the Map Pack rows 21-29 (#589, mp_maps.MP_H2_PACK order) and rows 30-33 (#594, MP_H2_RETAIL2): the types header has every row; their lifts ride in their own mpgame file


def types_header(masks):
    rows = ", ".join(f"0x{m:02X}u" for m in masks)
    return ("/* GENERATED: python tools/assets/export_netgame_h2.py --types src/mp_h2_types.h. Bit per MP_TYPE_* each Halo 2 map's netgame rows can run; "
            f"rows 13-{12 + len(H2_MAPS)} = {', '.join(H2_MAPS)}. tests/test_export_netgame_h2.py checks it against the maps. */\n"
            "#ifndef MP_H2_TYPES_H\n#define MP_H2_TYPES_H\n#define MP_H2_FIRST_MAP 13\n"
            f"#define MP_H2_MAP_COUNT {len(masks)}   /* the Halo 2 rows, MP_H2_FIRST_MAP .. + MP_H2_MAP_COUNT - 1 */\n"
            f"static const unsigned char mp_h2_types[MP_H2_MAP_COUNT] = {{ {rows} }};\n#endif\n")


def map_masks():
    import h2map
    out = []
    for name in H2_MAPS:
        with h2map.H2Map(h2map.require_maps(name + ".map")[name + ".map"]) as m:
            out.append(type_mask(from_h2(m)[1]))
    return out


# #77 the gravity lifts (DEPARTURE: Halo 2 Havok phantoms, no CE source; HALO2_DECOMP dce-notes h2_mp_lift_phantom.md). A lift is a crate (scnr +0x328) whose phmo holds
# phantom types (+0x28, 0x68 B: marker sid +0x08, center acc / max +0x20, axis acc / max +0x28, direction acc / max +0x30, LIKELY) and their shapes: pills (+0x58, 0x50 B: radius +0x2C,
# bottom +0x30, top +0x40) or six-plane polyhedra (+0x80 plane equations, 16 B, inside n.p + d <= 0). The push direction is the marker's forward (mode +0x58 marker groups, marker 36 B:
# translation +4, quaternion xyzw +0x10). The shape -> type pairing is not decoded from the phantoms block: LIFT_PAIRS names it per tag (by order, or by the pill's name).
LIFT_PHMO_TYPES, LIFT_PHMO_PILLS, LIFT_PHMO_PLANES, LIFT_MODE_MARKERS = 0x28, 0x58, 0x80, 0x58
LIFT_TYPE_SIZE, LIFT_PILL_SIZE, LIFT_MARKER_SIZE = 0x68, 0x50, 36
LIFT_PAIRS = {   # object tag (last path part) -> [(shape, phantom type marker)]: ("pill", i) / ("box", first plane) / ("prism", first plane: a regular polygon round z, read as a pill)
    "lockout_lift_tube": [(("box", 0), "lower_lift_direction"), (("box", 6), "upper_lift_direction")],
    "cov_power_lift": [(("pill", 0), "direction")],
    "midpillar_lift": [(("pill", 0), "direction")],
    "hvac_lift": [(("pill", 1), "direction_up"), (("pill", 0), "direction_lat")],   # pill 1 is power_up, pill 0 power_forward
    "hvac_lift_short": [(("pill", 1), "direction_up"), (("pill", 0), "direction_lat")],
    # #541: Foundation's short vent lift (pill 0 is the upright one, pill 1 the one at the top leaning in: the marker's push runs along it), Colossus' power lift (one upright pill)
    # and its four gravity columns (a machine, an 8 sided prism 5 high, radius .739)
    "foun_hvac_lift_short": [(("pill", 0), "direction_up"), (("pill", 1), "direction_in")],
    "col_power_lift_high": [(("pill", 0), "direction")],
    "grav_colossus": [(("prism", 0), "vector")],
    # #589 the Map Pack lifts (their mpgame file carries them, export_netgame.pack lifts). ("hbox", i): the phmo's Havok box i (+0x60); ("wedge", first plane): six planes, an
    # axis-aligned box cut by one slanted plane. Gemini's jump pad (box "lift", marker up); Warlock's lift (a box with a slanted top, the push 28 degrees off upright);
    # Backwash's lift (LIKELY): box 1 (phantom_01_new, z 0.05-2.56) rises at the align type, box 0 (phantom_02_new, z 2.56-3.43) throws the body out along the spit marker
    # (-x, toward the middle of the four lifts). The other way round the narrow lower box would push a body sideways out of it. Shape byte +0x1E indexes the phmo phantoms
    # block (+0x108, phantom i = shape i in every lift tag), so by order it would pair phantom i with type i; that fails on Cyclotron (its upright power_up pill would get the
    # lateral type), so the pairing stays by name, marker and shape.
    # Not lifts: Gemini's grav_column_gemini (type holder: a centre pull only, no push, as midship_phantom_volume); Relic's watchtower (cov_watchtower_base / _pod):
    # OFF until its push is read (a project decision, FEATURE_GAPS F-MMP-LIFTS).
    "jump_pad": [(("hbox", 0), "direction")],
    "warlock_lift": [(("wedge", 0), "direction_up")],
    "backwash_lift": [(("hbox", 1), "align"), (("hbox", 0), "spit")],
}
LIFT_PHMO_BOXES, LIFT_BOX_SIZE = 0x60, 0x90   # a Havok box: half sizes +0x30, rotation rows +0x50 / +0x60 / +0x70 (16 B each), translation +0x80 (its volume field +0x14 = 8 x the half sizes' product)
LIFT_SHAPE_BOX, LIFT_SHAPE_PILL, LIFT_SHAPE_WEDGE = 0, 1, 2


def quat_forward(q):
    """The marker's forward (+x) rotated by the unit quaternion q = (x, y, z, w)."""
    x, y, z, w = q
    return (1.0 - 2.0 * (y * y + z * z), 2.0 * (x * y + w * z), 2.0 * (x * z - w * y))


def lift_rows(m):
    """[(shape kind, a[3], b[3], axes[9], half[3] / radius, direction[3], center acc, center max, axis acc, axis max, direction acc, direction max)] in world space.
    A box: a = the centre, axes = its three unit axes (rows), half = its half sizes. A pill: a, b = the segment ends, half[0] = the radius.
    A wedge: a box, and b = the cut plane's normal over its distance past the centre (inside: b . (p - a) <= 1)."""
    import h2_objects
    import numpy as np
    out = []
    for p in h2_objects.placements(m):
        name = p["tag"].split("\\")[-1]
        if p["kind"] not in ("crate", "machine") or name not in LIFT_PAIRS or p["flags"] & 1:   # bit 0 'not automatically' (LIKELY, the editor's flag names): not created
            continue                                                                           # at load (Backwash's two hvac_lift_short crates; every retail lift has it clear)
        po, mo = m.tag_offset("phmo", p["tag"]), m.tag_offset("mode", p["tag"])
        tn, ta = m.block(po, LIFT_PHMO_TYPES)
        types = {m.sid(m.u32(ta + LIFT_TYPE_SIZE * i + 8)): struct.unpack_from("<6f", m.m, ta + LIFT_TYPE_SIZE * i + 0x20) for i in range(tn)}
        gn, ga = m.block(mo, LIFT_MODE_MARKERS)
        markers = {}
        for i in range(gn):
            kn, ka = m.block(ga + 12 * i, 4)
            if kn:
                markers[m.sid(m.u32(ga + 12 * i))] = struct.unpack_from("<4f", m.m, ka + 0x10)
        pn, pa = m.block(po, LIFT_PHMO_PILLS)
        qn, qa = m.block(po, LIFT_PHMO_PLANES)
        R, s, P = np.asarray(p["R"], np.float64), p["scale"], np.asarray(p["position"], np.float64)
        world = lambda v: P + s * (np.asarray(v, np.float64) @ R)   # noqa: E731 (convert_h2bsp.py: position + scale * (local @ R))
        for (kind, index), marker in LIFT_PAIRS[name]:
            if marker not in types or marker not in markers:
                raise ValueError(f"{name}: phantom type / marker {marker!r} absent")
            d = np.asarray(quat_forward(markers[marker])) @ R
            d /= np.linalg.norm(d)
            if kind == "prism":   # a regular polygon about the object's z axis (n . p + d <= 0 per side), read as the pill of its inradius from the floor plane to the top plane
                planes = [struct.unpack_from("<4f", m.m, qa + 16 * k) for k in range(index, qn)]
                sides = [q for q in planes if abs(q[2]) < 1e-3]
                lows = [q[3] for q in planes if q[2] < -0.999]
                highs = [-q[3] for q in planes if q[2] > 0.999]
                if len(sides) < 3 or len(lows) != 1 or len(highs) != 1:
                    raise ValueError(f"{name}: planes {index}.. are not a prism (sides {len(sides)}, floors {len(lows)}, tops {len(highs)})")
                r = -sum(q[3] for q in sides) / len(sides)
                centre = np.sum([[q[0], q[1]] for q in sides], axis=0)
                if r <= 0 or max(abs(-q[3] - r) for q in sides) > 0.01 or np.abs(centre).max() > 1e-3:
                    raise ValueError(f"{name}: the prism's sides are not a regular polygon round the axis")
                a, b = world((0.0, 0.0, lows[0])), world((0.0, 0.0, max(lows[0], highs[0] - r)))
                out.append((LIFT_SHAPE_PILL, a, b, np.eye(3), (r * s, 0.0, 0.0), d, *types[marker]))
            elif kind == "hbox":
                bn, ba = m.block(po, LIFT_PHMO_BOXES)
                if index >= bn:
                    raise ValueError(f"{name}: box {index} absent")
                e = ba + LIFT_BOX_SIZE * index
                rot = np.asarray([struct.unpack_from("<3f", m.m, e + 0x50 + 16 * k) for k in range(3)])
                if np.abs(rot - np.eye(3)).max() > 1e-3:   # every pack lift box is unrotated; a turned one needs its row / column order read first
                    raise ValueError(f"{name}: box {index} is rotated in its object")
                half = struct.unpack_from("<3f", m.m, e + 0x30)
                centre = world(struct.unpack_from("<3f", m.m, e + 0x80))
                out.append((LIFT_SHAPE_BOX, centre, centre, R, tuple(s * h for h in half), d, *types[marker]))
            elif kind == "wedge":
                if index + 6 > qn:
                    raise ValueError(f"{name}: planes {index}..{index + 5} absent")
                planes = [np.asarray(struct.unpack_from("<4f", m.m, qa + 16 * (index + k)), np.float64) for k in range(6)]
                corners = []   # the solid's corners: every three planes that meet at a point inside the other three
                for i, j, k in itertools.combinations(range(6), 3):
                    A = np.stack([planes[i][:3], planes[j][:3], planes[k][:3]])
                    if abs(np.linalg.det(A)) < 1e-6:
                        continue
                    q = np.linalg.solve(A, -np.asarray([planes[i][3], planes[j][3], planes[k][3]]))
                    if all(pl[:3] @ q + pl[3] <= 1e-4 for pl in planes):
                        corners.append(q)
                slanted = [pl for pl in planes if np.abs(np.abs(pl[:3]) - 1.0).min() > 1e-3]
                if len(corners) < 6 or len(slanted) != 1:
                    raise ValueError(f"{name}: planes {index}.. are not a box cut by one plane ({len(corners)} corners, {len(slanted)} slanted)")
                lo, hi = np.min(corners, axis=0), np.max(corners, axis=0)
                centre = world((lo + hi) / 2)
                n = slanted[0][:3] @ R   # the cut in the world: n . p <= n . P - s d, kept as b = n / c with c its distance past the centre (inside: b . (p - centre) <= 1)
                c = float(n @ P - s * slanted[0][3] - n @ centre)
                if c <= 1e-3:
                    raise ValueError(f"{name}: the slanted plane does not hold the box's centre")
                out.append((LIFT_SHAPE_WEDGE, centre, n / c, R, tuple(s * (hi[k] - lo[k]) / 2 for k in range(3)), d, *types[marker]))
            elif kind == "pill":
                if index >= pn:
                    raise ValueError(f"{name}: pill {index} absent")
                e = pa + LIFT_PILL_SIZE * index
                r, = struct.unpack_from("<f", m.m, e + 0x2C)
                a, b = world(struct.unpack_from("<3f", m.m, e + 0x30)), world(struct.unpack_from("<3f", m.m, e + 0x40))
                out.append((LIFT_SHAPE_PILL, a, b, np.eye(3), (r * s, 0.0, 0.0), d, *types[marker]))
            else:
                if index + 6 > qn:
                    raise ValueError(f"{name}: planes {index}..{index + 5} absent")
                planes = [struct.unpack_from("<4f", m.m, qa + 16 * (index + k)) for k in range(6)]
                lo, hi = [None] * 3, [None] * 3
                for nx, ny, nz, dd in planes:   # an axis-aligned box in the crate's frame: n = +-e_k, n.p + d <= 0
                    n = (nx, ny, nz)
                    k = max(range(3), key=lambda j: abs(n[j]))
                    if abs(abs(n[k]) - 1.0) > 1e-3:
                        raise ValueError(f"{name}: plane {n} is not axis aligned")
                    if n[k] > 0:
                        hi[k] = -dd
                    else:
                        lo[k] = dd
                if None in lo or None in hi:
                    raise ValueError(f"{name}: planes {index}.. are not a box")
                centre = world([(lo[k] + hi[k]) / 2 for k in range(3)])
                out.append((LIFT_SHAPE_BOX, centre, centre, R, tuple(s * (hi[k] - lo[k]) / 2 for k in range(3)), d, *types[marker]))
    return out


def lifts_header(per_map):
    """src/mp_h2_lifts.h: every lift volume of the three maps (H2_MAPS order) and each map's first row."""
    rows, first = [], []
    for lifts in per_map:
        first.append(len(rows))
        for kind, a, b, axes, half, d, *acc in lifts:
            f = lambda v: ", ".join(f"{float(x):.4f}f" for x in v)   # noqa: E731
            rows.append(f"    {{ {kind}, {{ {f(a)} }}, {{ {f(b)} }}, {{ {f([x for r in axes for x in r])} }}, {{ {f(half)} }}, {{ {f(d)} }}, {{ {f(acc)} }} }},")
    first.append(len(rows))
    return ("/* GENERATED: python tools/assets/export_netgame_h2.py --lifts src/mp_h2_lifts.h. #77 the Halo 2 gravity lifts (DEPARTURE: Havok phantoms, no CE source) of rows 13-" + str(12 + len(H2_RETAIL_MAPS)) + " = "
            f"{', '.join(H2_RETAIL_MAPS)}: shape (0 box, 1 pill), a, b, box axes, half sizes / radius, push direction, center / axis / direction acc and max (wu/s^2, wu/s). "
            "tests/test_mp_lift.py checks it against the maps. */\n"
            "#ifndef MP_H2_LIFTS_H\n#define MP_H2_LIFTS_H\n#include \"mp_lift.h\"\n"
            f"#define MP_H2_LIFT_COUNT {len(rows)}\n"
            f"static const mp_lift_t mp_h2_lifts[MP_H2_LIFT_COUNT] = {{\n" + "\n".join(rows) + "\n};\n"
            f"static const unsigned char mp_h2_lift_first[{len(first)}] = {{ {', '.join(str(x) for x in first)} }};   /* map k's rows: first[k] .. first[k + 1] - 1 */\n#endif\n")


SCNR_TRIGGERS = 0x108      # trigger volumes: 0x44 B each
SCNR_KILL_LIST = 0x230     # kill volumes: shorts, each a trigger volume index
TRIGGER_SIZE = 0x44
TRIGGER_OBJECT = 0x04      # short: the object the volume rides on, -1 none
TRIGGER_FORWARD = 0x0C
TRIGGER_UP = 0x18
TRIGGER_ORIGIN = 0x24
TRIGGER_EXTENT = 0x30
UNIT_SLACK = 1e-3


def cross(a, b):
    return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])


def kill_rows(m):
    """The scenario's kill boxes: [(origin, forward, left, up, extent)], each 3 floats.

    A kill volume is a trigger volume the scenario's kill list names. It is a box in its own
    frame: a point is inside when its coordinates along forward, left and up are all between 0
    and the extent. Left is up x forward. Halo 2 decomp: unknown_11c380.cpp function_11c470,
    unknown_141590.cpp function_1420f0, unknown_1eb8a0.cpp 661-684 (HALO2_DECOMP dce-notes
    h2_kill_volumes.md).
    """
    scn = next(t for t in m.tags if t[0] == "scnr")
    o = m.off(scn[2])
    tn, ta = m.block(o, SCNR_TRIGGERS)
    kn, ka = m.block(o, SCNR_KILL_LIST)
    out = []
    for k in range(kn):
        t = i16(m.m, ka + 2 * k)
        if t < 0:   # NONE ends the list
            break
        if t >= tn:
            raise ValueError(f"kill volume {k}: trigger volume {t} of {tn}")
        e = ta + TRIGGER_SIZE * t
        if i16(m.m, e + TRIGGER_OBJECT) != -1:   # placed on an object's node: not read here
            raise ValueError(f"kill volume {k}: trigger volume {t} rides on an object")
        forward = struct.unpack_from("<3f", m.m, e + TRIGGER_FORWARD)
        up = struct.unpack_from("<3f", m.m, e + TRIGGER_UP)
        origin = struct.unpack_from("<3f", m.m, e + TRIGGER_ORIGIN)
        extent = struct.unpack_from("<3f", m.m, e + TRIGGER_EXTENT)
        for v in (forward, up):
            if abs(sum(x * x for x in v) - 1.0) > UNIT_SLACK:
                raise ValueError(f"kill volume {k}: axis {v} is not a unit vector")
        if min(extent) <= 0.0:
            raise ValueError(f"kill volume {k}: extent {extent}")
        out.append((origin, forward, cross(up, forward), up, extent))
    return out


def map_lifts():
    import h2map
    out = []
    for name in H2_RETAIL_MAPS:   # a Map Pack map's lifts ride in its own mpgame file (#589), not in this always-resident table
        with h2map.H2Map(h2map.require_maps(name + ".map")[name + ".map"]) as m:
            out.append(lift_rows(m))
    return out


def main(argv):
    if len(argv) == 2 and argv[0] == "--types":
        Path(argv[1]).write_text(types_header(map_masks()), newline="\n")
        return 0
    if len(argv) == 2 and argv[0] == "--lifts":
        Path(argv[1]).write_text(lifts_header(map_lifts()), newline="\n")
        return 0
    if len(argv) != 2:
        print(__doc__)
        return 2
    import h2map
    path = h2map.require_maps(argv[0] + ".map")[argv[0] + ".map"]
    with h2map.H2Map(path) as m:
        rows = from_h2(m, spread=argv[0] in SPREAD_MAPS)
        lifts = lift_rows(m) if argv[0] not in H2_RETAIL_MAPS else []   # a retail map's lifts are in src/mp_h2_lifts.h; a Map Pack map's ride in its own file (#589)
        kills = kill_rows(m)
    import mp_starts
    mp_starts.write_source(argv[1], rows[0])
    h2_assets = Path(__file__).resolve().parents[2] / "assets_build" / "h2" / argv[0]
    rows = mp_starts.apply_to_rows(rows, "h2/" + argv[0], h2_assets, "export_netgame_h2")
    data = en.pack(*rows, lifts=lifts, kills=kills)
    Path(argv[1]).write_bytes(data)
    s, f, i, c, p = rows
    slayer = sum(1 for x in s if en.slayer_start(x))
    print(f"export_netgame_h2: {argv[0]}: {len(s)} starts ({slayer} Slayer), {len(f)} flags, "
          f"{len(i)} items, {len(c)} collections, {len(p)} item paths, {len(lifts)} lifts, "
          f"{len(kills)} kill boxes -> {argv[1]} {len(data)} B")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
