#!/usr/bin/env python3
"""Bake the OpenCE collision model (coll tag) of every vehicle type, so the biped mover collides with vehicle hulls.

  python tools/assets/convert_vehicle_collision.py [assets_build/a30 | --map X]

Output (next to vehicles.bin, a map with VEHICLES only):
  <dir>/vehcoll.pak  'DCVC' | version u32 (1) | type_count u32 | pad u32 | type_count x { first_part u32, part_count u32 } (rows of one coll tag share parts)
                     | part_total x collision_parts.PART_DOOR (88 B: to_node 3x4, blob offset, blob size, node s32, pad, lo[3], hi[3])
                     | DCCB blobs (16 byte aligned, offsets from the file start)
  <dir>/vehfeat.pak  'DCOF' (convert_object_collision.FEAT_*): one DCMF per part, in vehcoll.pak's part order.
Types are in scenario `vehicle palette` order = the DCVH type rows of vehicles.bin (export_vehicles.collect). to_node takes the vehicle MODEL frame
(the frame of vehicle.c vehicle_model_to_world, the frame of the DCVH hull spheres) at the bind pose into the coll node's space.

OpenCE (traced, docs/VEHICLES.md "Ship collision"): a biped's move collision_move_pill (units/bipeds.c:2593-2644) uses
_collision_test_for_bipeds_living_flags (physics/collisions.h: structure, objects, bipeds, vehicles, scenery, machines), and
object_get_features_in_sphere (physics/collisions.c:1847-1881) takes a vehicle's features from its coll model (collision_models.c, per coll node
with a valid region, one bsp in that node's space; collision_parts.py). So every vehicle hull is a feature source of the biped mover, like the
door panels (convert_door_collision.py) and the placed scenery (convert_object_collision.py).

Dreamcast departures: bsps[0] of each node (collision_parts.py); the parts stay in the BIND pose (the Pelican and dropship door clips and the
Banshee's flaps move no collision here; OpenCE tests each node in its posed matrix). STAGED: only the ship families in SOLID get parts (VEHICLES B
piece 1); every other type (Warthog, lifepods, turrets, Wraith, Ghost, props) gets a row with no parts and stays non-solid to bipeds as before,
a departure from OpenCE (every vehicle with a coll tag is solid) until its own boarding / exit / start-inside cases are proven.
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import collision_parts as cparts  # noqa: E402
import convert_campaign as cc  # noqa: E402
import convert_object_collision as coc  # noqa: E402

MAGIC, VERSION = b"DCVC", 1
HEADER = struct.Struct("<4s3I")
TYPE_ROW = struct.Struct("<2I")
SOLID = ("vehicles\\pelican\\", "vehicles\\c_dropship\\", "vehicles\\banshee\\",
         "vehicles\\warthog\\", "vehicles\\rwarthog\\")   # tag path prefixes of the types that get hull parts (piece 2: the Warthogs, the bug of bipeds running through them)


def collect(directory):
    """[(type path, coll tag, [(node, to_node, DCCB blob, model-space points, DCMF)])] in vehicle palette order (coll tag NONE: no parts)."""
    pack = cc.Pack(directory)
    try:
        scenario = next(pack.node(i) for i, t in pack.tags.items() if t.cls == "scnr")
        blobs = cparts.model_blobs(directory)
        out = []
        for entry in scenario["vehicle palette"]:
            vehi = pack.dep(entry, "name")
            if vehi == cc.NONE:
                raise ValueError("vehicle palette entry without a vehicle tag")
            node = pack.node(vehi)
            model, tag = pack.dep(node, "model"), pack.dep(node, "collision model")
            label = pack.tags[vehi].path
            if tag == cc.NONE or not label.lower().startswith(SOLID):
                out.append((label, cc.NONE, []))   # no coll tag (OpenCE has no hull features either), or not staged yet (SOLID)
                continue
            if model not in blobs:
                raise ValueError(f"{label}: model {model} not in models.pak")
            world = cparts.node_world(blobs[model])
            coll_nodes = pack.node(tag)["nodes"]
            offset, size = pack.entries[tag]
            pack.stream.seek(offset)
            raw = pack.stream.read(size)
            out.append((label, tag * 0x10000 + model, cparts.node_parts(raw, coll_nodes, world, features=coc.object_features)))
        return out
    finally:
        pack.stream.close()


def build(types):
    """(vehcoll.pak bytes, vehfeat.pak bytes) for collect()'s list. Rows of the same coll tag and model (a50 and d40 list a ship twice in the palette) share one set of parts."""
    rows, parts, feats, shared = [], [], [], {}
    for _, key, found in types:
        if found and key in shared:
            rows.append(shared[key])
            continue
        rows.append((len(parts), len(found)))
        if found:
            shared[key] = rows[-1]
        for n, matrix, blob, points, dcm in found:
            lo, hi = cparts.points_bounds(points)
            parts.append((matrix, blob, n, 0, *lo, *hi))
            feats.append(dcm)
    head = HEADER.pack(MAGIC, VERSION, len(types), 0) + b"".join(TYPE_ROW.pack(*r) for r in rows)
    table, pad, body = cparts.pack_parts(parts, len(head) + len(parts) * cparts.PART_DOOR.size, cparts.PART_DOOR)
    at = coc.FEAT_HEADER.size + 8 * len(feats)
    ftable, fbody = b"", b""
    for blob in feats:
        ftable += struct.pack("<II", at + len(fbody), len(blob))
        fbody += blob + b"\0" * (-len(blob) % 4)
    return head + table + pad + body, coc.FEAT_HEADER.pack(coc.FEAT_MAGIC, coc.FEAT_VERSION, len(feats), 0) + ftable + fbody


def bake(directory):
    directory = Path(directory)
    types = collect(directory)
    pak, feat = build(types)
    (directory / "vehcoll.pak").write_bytes(pak)
    (directory / "vehfeat.pak").write_bytes(feat)
    return types, len(pak), len(feat)


if __name__ == "__main__":
    args = sys.argv[1:]
    root = Path(__file__).resolve().parents[2] / "assets_build"
    target = root / args[args.index("--map") + 1] if "--map" in args else Path(args[0]) if args else root / "a30"
    types, pak_bytes, feat_bytes = bake(target)
    for label, _, found in types:
        print(f"  {label}: {len(found)} node bsps")
    print(f"{target / 'vehcoll.pak'}: {len(types)} vehicle types, {pak_bytes} + {feat_bytes} bytes")
