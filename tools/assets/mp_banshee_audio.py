#!/usr/bin/env python3
r"""MULTIPLAYER: the Banshee's engine and contrail loops for the arenas that place a Banshee.

  python tools/assets/mp_banshee_audio.py --map bloodgulch
  (build_map.steps: after "vehicle-audio", before "sfx")

An arena that places the Halo CE Banshee (mp_maps.MP_VEHICLE_ARENAS) has its own vehicle sound
table, <host>/vehsfx_<arena>.bin: the host's rows, then one type row for each imported vehicle in
the order of its vehicles_<arena>.bin. The Banshee row, its sound attachments and its functions
are copied from the built b30 vehsfx.bin; its two loops (engine, contrail) become the play block
vehl2 of the host's sound index, attached only to the arenas that place a Banshee. The runtime
loads that block after every other sound and only when the audio chip keeps room (src/vehsound.c
vehsound_preload_late). Other arenas read the host's sfx/vehsfx.bin and never see the block.

Output (assets_build/<host>/): vehsfx_<arena>.bin, vehicle_audio/banshee_loops.bin (the two clips,
each on a 32 byte boundary), sfx/play_blocks_vehban.json (read by sfx_areas.py). A host with no
Banshee arena writes nothing, and a rerun removes the files of an earlier bake."""
import argparse
import json
import struct
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import mp_maps  # noqa: E402
import vehicle_audio as va  # noqa: E402

ROOT = HERE.parents[1]
DONOR = "b30"
BLOCK = "vehl2"                  # src/vehsound.c VS_LATE_BLOCK
TAG_BASE = 0x4F5A0000            # synthetic sfx tags (vehicle_audio uses 0x4F570000)
SIDE_FILE = "play_blocks_vehban.json"
CLIPS_FILE = "banshee_loops.bin"
CLIP_ALIGN = 32
BANSHEE_LOOPS = 2                # engine, contrail
NONE32 = 0xFFFFFFFF
HOST_TYPE_COUNT = 2   # index in the vehicles.bin header: the type count
NO_SHOT = dict(tag=NONE32, gain=0.0, zero_gain=0.0, one_gain=0.0, min_dist=0.0, max_dist=0.0)
# vehicle_type of the type rows an arena adds for the vehicles that have no sound here
DCVH_TYPE = {"banshee": 5, "wraith": 0, "h_turret_ap": 6}


def banshee_arenas(host):
    """the hosted arenas of `host` that place a Banshee, in map order"""
    return [a for a, h in mp_maps.MP_H2_HOSTED.items()
            if h == host and "banshee" in mp_maps.MP_VEHICLE_ARENAS.get(a, ())]


def donor_banshee(model):
    """the one type row of the donor's table with the Banshee's two loops"""
    rows = [t for t in model["types"]
            if t["vehicle_type"] == DCVH_TYPE["banshee"] and t["att_count"] == BANSHEE_LOOPS]
    if len(rows) != 1:
        raise ValueError(f"{DONOR} vehsfx.bin: {len(rows)} Banshee rows, expected 1")
    return rows[0]


def donor_clips(donor_dir, model, row):
    """-> [(block entry dict of the donor's play blocks, clip bytes)] of the type's loops"""
    side = json.loads((donor_dir / "sfx" / va.SIDE_FILE).read_text(encoding="utf-8"))
    blocks = {b["name"]: b for b in side["blocks"]}
    data = (donor_dir / va.SOUND_DIR / "loops.bin").read_bytes()
    out = []
    for att in model["atts"][row["att_first"]:row["att_first"] + row["att_count"]]:
        loop = model["loops"][att["loop"]]
        entry = blocks[model["blocks"][loop["block"]]]["entries"][loop["entry"]]
        out.append((entry, data[entry["offset"]:entry["offset"] + entry["size"]]))
    return out


def pack_clips(clips):
    """-> (the clips back to back on CLIP_ALIGN boundaries, one play entry each)"""
    blob = bytearray()
    entries = []
    for i, (entry, clip) in enumerate(clips):
        blob.extend(b"\0" * (-len(blob) % CLIP_ALIGN))
        entries.append(dict(tag=TAG_BASE + i, file=f"{va.SOUND_DIR}/{CLIPS_FILE}", offset=len(blob),
                            size=len(clip), rate=entry["rate"], channels=entry["channels"],
                            samples=entry["samples"], loop=True))
        blob.extend(clip)
    blob.extend(b"\0" * (-len(blob) % CLIP_ALIGN))
    return bytes(blob), entries


def empty_type(vehicle):
    return dict(modes=[[0, 0, 0]] * 4, att_first=0, att_count=0, fn_first=0, fn_count=0,
                vehicle_type=DCVH_TYPE[vehicle])


def arena_model(host_model, donor_model, donor_row, arena):
    """the host's table plus a row for each of the arena's imported vehicles"""
    model = {k: list(v) for k, v in host_model.items()}
    block = len(model["blocks"])
    model["blocks"].append(BLOCK)
    first_loop = len(model["loops"])
    first_att = donor_row["att_first"]
    atts = donor_model["atts"][first_att:first_att + donor_row["att_count"]]
    for i, att in enumerate(atts):
        src = donor_model["loops"][att["loop"]]
        model["loops"].append(dict(block=block, entry=i, rate=src["rate"]))
    for vehicle in mp_maps.MP_VEHICLE_ARENAS[arena]:
        shots = [NO_SHOT] * 2
        if vehicle != "banshee":
            model["types"].append(empty_type(vehicle))
            model["shots"].extend(shots)
            continue
        row = dict(donor_row, att_first=len(model["atts"]), fn_first=len(model["fns"]))
        for i, att in enumerate(atts):
            model["atts"].append(dict(att, loop=first_loop + i))
        first_fn = donor_row["fn_first"]
        fns = donor_model["fns"][first_fn:first_fn + donor_row["fn_count"]]
        model["fns"].extend(fns)
        model["types"].append(row)
        model["shots"].extend(shots)
    return model


def check_type_rows(host_dir, host_model):
    """the host's sound rows are one per type of its vehicles.bin, so an arena's rows line up"""
    head = (host_dir / "vehicles.bin").read_bytes()[:20]
    types = struct.unpack_from("<8H", head, 4)[HOST_TYPE_COUNT]
    if types != len(host_model["types"]):
        raise ValueError(f"{host_dir.name}: {len(host_model['types'])} vehicle sound rows for "
                         f"{types} vehicle types")


def own_files(host_dir):
    return ([host_dir / f"vehsfx_{a}.bin" for a in mp_maps.MP_VEHICLE_ARENAS]
            + [host_dir / va.SOUND_DIR / CLIPS_FILE, host_dir / "sfx" / SIDE_FILE])


def run(host, assets=None):
    assets = Path(assets) if assets else ROOT / "assets_build"
    host_dir, donor_dir = assets / host, assets / DONOR
    for f in own_files(host_dir):
        f.unlink(missing_ok=True)
    arenas = banshee_arenas(host)
    if not arenas:
        return []
    host_model = va.unpack((host_dir / "sfx" / va.BANK).read_bytes())
    check_type_rows(host_dir, host_model)
    donor_model = va.unpack((donor_dir / "sfx" / va.BANK).read_bytes())
    if host_model.get("machines"):
        raise ValueError(f"{host} vehsfx.bin has machine rows: an arena type row would follow them")
    row = donor_banshee(donor_model)
    blob, entries = pack_clips(donor_clips(donor_dir, donor_model, row))
    (host_dir / va.SOUND_DIR / CLIPS_FILE).write_bytes(blob)
    side = {"blocks": [dict(name=BLOCK, bsps=arenas, entries=entries)]}
    (host_dir / "sfx" / SIDE_FILE).write_text(json.dumps(side, indent=1), encoding="utf-8")
    for arena in arenas:
        model = arena_model(host_model, donor_model, row, arena)
        (host_dir / f"vehsfx_{arena}.bin").write_bytes(va.pack(model))
    return arenas


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--map", required=True, help="the host map folder, e.g. bloodgulch")
    a = ap.parse_args(argv)
    arenas = run(a.map)
    print(f"banshee audio: {a.map}: {', '.join(arenas) if arenas else 'no Banshee arena'}")


if __name__ == "__main__":
    main()
