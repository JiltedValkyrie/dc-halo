#!/usr/bin/env python3
"""MULTIPLAYER: the vehicles of a Halo 2 map hosted in a CE folder (mp_maps.MP_H2_HOSTED, Zanzibar in bloodgulch; #52) -> <host>/vehicles_<h2>.bin.

The host's vehicles.bin (export_vehicles.py, Blood Gulch's Warthog, Scorpion and Ghost types) is read back and its placements replaced by the Halo 2 map's own spawns,
swapped onto the host's types (H2_VEHICLE_SWAP, Scholar 2026-11-07): the type table, physics and seats stay byte for byte, so the model, hull and sound loads are a CE map's
(level.c load_models only loads the types a placement uses). The match places them through its variant set as every vehicle (src/mp_vehicles.h: Slayer places the Warthog
only, game_engine.c:6226), so the Ghosts stand on sets that allow them. #185: each spawn's Halo 2 game type (the netgame equipment row's game type[0], +0x04: 1 CTF only, 12 every
game, 13 every game but CTF, the CE game_engine.h values) rides in the placement flags bits 8..11; the match keeps it by OpenCE's match_game_type (game_engine.c:3670). level.c mp_vehicles_file reads this file through map_mp_t vehicles.
Run: python tools/assets/export_vehicles_h2.py <zanzibar> <assets_build/bloodgulch/vehicles.bin> <out vehicles_zanzibar.bin>   (the map from DCE_H2_MAPS / export/h2/maps)"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import export_netgame_h2 as en2  # noqa: E402
import export_vehicles as ev  # noqa: E402

BS = chr(92)
EQUIP_ITMC_DATUM = en2.EQUIP_ITMC + 4
EQUIP_GAME_TYPE = 0x04   # i16 game type[4] (export_netgame_h2.py layout)
# Halo 2 vehicle spawn (netgame equipment row naming a vehc) -> the host's vehicle type path(s), first present wins; None = dropped (Scholar's final rows 2026-11-07).
H2_VEHICLE_SWAP = {
    BS.join(("multiplayer", "single_vehicles", "warthog_gauss")): (BS.join(("vehicles", "rwarthog", "rwarthog")), BS.join(("vehicles", "warthog", "warthog"))),   # the rocket Warthog if the host has it, else the chain gun
    BS.join(("multiplayer", "single_vehicles", "warthog")): (BS.join(("vehicles", "warthog", "warthog")),),
    BS.join(("multiplayer", "single_vehicles", "ghost")): (BS.join(("vehicles", "ghost", "ghost_mp")),),
    # the Halo 2 gun turret itself (mp_banshee.py appends it, EXTRA_TYPES); an arena whose
    # MP_VEHICLE_ARENAS row lacks it drops its spawns (Zanzibar's row does: mp_maps.py).
    BS.join(("multiplayer", "single_vehicles", "h_turret_ap")):
        (BS.join(("objects", "vehicles", "h_turret_ap", "h_turret_ap")),),
    # the Map Pack maps (#589, tracker F-MMP-SWAP-*): Containment's Scorpions are the host's. Its Banshees are the campaign Banshee (vehicles\banshee\banshee),
    # which mp_banshee.py appends to the host's types after this file is written (EXTRA_TYPES); Terminal's Wraith is the campaign Wraith (vehicles\wraith\wraith,
    # F-MMP-WRAITH), appended the same way
    BS.join(("multiplayer", "single_vehicles", "scorpion")): (BS.join(("vehicles", "scorpion", "scorpion_mp")),),
    BS.join(("multiplayer", "single_vehicles", "banshee")): (BS.join(("vehicles", "banshee", "banshee")),),
    BS.join(("multiplayer", "single_vehicles", "wraith")): (BS.join(("vehicles", "wraith", "wraith")),),
}


# Types a map's spawns name that the host's vehicles.bin does not have: appended after the host's types by mp_banshee.py (the step that also writes
# their model, animation and weapon rows). The placements here take the index the type will have (the host's type count + its position).
import mp_banshee  # noqa: E402
EXTRA_TYPES = {a: tuple(mp_banshee.VEHICLES[k]["type"] for k in ks) for a, ks in mp_banshee.ARENAS.items()}
ALL_EXTRA_TYPES = {p for paths in EXTRA_TYPES.values() for p in paths}


def from_h2(m, host_blob, extra_types=()):
    """(vehicles.bin bytes, [(h2 vehicle, host type path, pos, yaw)]) of an h2map.H2Map and the host's vehicles.bin bytes. extra_types: the paths of
    the types appended after the host's (EXTRA_TYPES); a spawn of one of them takes the index it will have."""
    model = ev.unpack(host_blob) if host_blob is not None else mp_banshee.empty_vehicle_table()
    by_path = {t["path"]: i for i, t in enumerate(model["types"])}
    by_path.update({p: len(model["types"]) + k for k, p in enumerate(extra_types)})
    scn = next(t for t in m.tags if t[0] == "scnr")
    o, mm = m.off(scn[2]), m.m
    n, a = m.block(o, en2.EQUIP_BLOCK)
    placements, report = [], []
    for k in range(n):
        e = a + en2.EQUIP_SIZE * k
        if mm[e + en2.EQUIP_ITMC:e + en2.EQUIP_ITMC + 4][::-1] != b"vehc":
            continue
        datum, = struct.unpack_from("<I", mm, e + EQUIP_ITMC_DATUM)
        name = m.ref_name(datum)
        if name not in H2_VEHICLE_SWAP:
            raise ValueError(f"netgame equipment {k}: Halo 2 vehicle {name!r} has no CE swap (H2_VEHICLE_SWAP)")
        want = H2_VEHICLE_SWAP[name]
        if want is None:
            continue
        path = next((p for p in want if p in by_path), None)
        if path is None and any(p in ALL_EXTRA_TYPES for p in want):   # a map whose file lacks the appended type (EXTRA_TYPES names it for Containment only): dropped as before
            continue
        if path is None:
            raise ValueError(f"{name}: none of {want} is a vehicle type of the host (vehicles.bin has {sorted(by_path)})")
        types = struct.unpack_from("<4h", mm, e + EQUIP_GAME_TYPE)
        if types[1:] != (0, 0, 0) or not 0 < types[0] < 16:
            raise ValueError(f"netgame equipment {k}: {name} game types {types}: only one, 1..15, fits the placement flags (bits 8..11)")
        pos = struct.unpack_from("<3f", mm, e + en2.EQUIP_POS)
        yaw, = struct.unpack_from("<f", mm, e + en2.EQUIP_POS + 12)
        placements.append({"block_index": len(placements), "type": by_path[path], "name_index": -1, "flags": types[0] << 8, "variant": 0, "team": 0, "pos": pos,
                           "rot": (yaw, 0.0, 0.0), "body_vitality": 0.0, "bsp_mask": 1})   # bsp_mask 1: the hosted map is its folder's one BSP (map.c bsps[0])
        report.append((name, path, pos, yaw))
    model["placements"] = placements
    return ev.pack(model), report


def main(argv):
    if len(argv) != 3:
        print(__doc__)
        return 2
    import h2map
    path = h2map.require_maps(argv[0] + ".map")[argv[0] + ".map"]
    host_path = Path(argv[1])
    host = host_path.read_bytes() if host_path.is_file() else None   # hangemhigh: no vehicles
    with h2map.H2Map(path) as m:
        blob, report = from_h2(m, host, EXTRA_TYPES.get(argv[0], ()))
    Path(argv[2]).write_bytes(blob)
    print(f"export_vehicles_h2: {argv[0]}: {len(report)} placements ({', '.join(sorted({r[1].rsplit(BS, 1)[-1] for r in report}))}) -> {argv[2]} {len(blob)} B")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
