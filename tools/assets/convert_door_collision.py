#!/usr/bin/env python3
"""Bake the OpenCE collision model (coll tag) of every door machine, to sweep the player pill against.

  python tools/assets/convert_door_collision.py [assets_build/a10 | --map X]

Output: <dir>/campaign/doorcoll.pak
  'DCD2' | model_count u32 | model_count x { model_tag u32, first_part u32, part_count u32 }
  | part_total x { to_node 3x4 f32 (row major: node = M * (x y z 1)), blob_offset u32, blob_size u32 (at +48, +52),
                   node s32, pad u32, lo[3] f32, hi[3] f32 } (88 B, collision_parts.PART_DOOR) | DCCB blobs
  (blobs 16 byte aligned, offsets from the file start)

OpenCE (objects collision_model, bipeds.c biped_fix_position) collides a machine's own `coll` tag: per coll node with a valid
region, ONE collision BSP (collision_models.c collision_model_test_vector, see collision_parts.py; Dreamcast: permutation 0,
bsps[0]), in that node's space. Each part here is one such node's BSP (convert_collision.py DCCB, unchanged) with the matrix
taking model space (the door model's default pose) into the node's space, plus the model node index and the bind-space
bounds (lo / hi) of that node's collision vertices. The runtime poses the node with the device animation (the same pose
that draws the panel) and multiplies to_node by the inverse of the posed node matrix, so the collision follows the panels
(OpenCE tests each node's BSP in that node's current matrix space). Door animation itself lives in anims.pak (DCDV).

Companion <dir>/campaign/doorfeat.pak ('DCOF', the objfeat.pak layout of convert_object_collision.py): the OpenCE collision FEATURES of the
same parts in doorcoll.pak's part order, so a posed door panel is a feature source of the biped mover's collision_move_pill
(physics/collisions.c collision_get_features_in_sphere object pass): the edge cylinders climb a panel's low lip (the blast door's
floor half) exactly as they climb the structure's.
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import collision_parts as cparts  # noqa: E402
import convert_campaign as cc  # noqa: E402
import convert_object_collision as coc  # noqa: E402

BOUNDS_SLACK = 0.05
EXTRA_SLACK = 0.5
NAME_SLACK = 1.0   # a door found by its tag name only (no folder): 0.004 to 0.57 wu past its mesh bounds (c20 door_large is the 0.57)
points_bounds = cparts.points_bounds


def bake(directory):
    import campaign_maps
    module = campaign_maps.load(Path(directory).name)   # a30 lists COLLIDING_MACHINES besides the \doors\ ones
    pack = cc.Pack(directory)
    scenario = next(pack.node(i) for i, t in pack.tags.items() if t.cls == "scnr")
    blobs = cparts.model_blobs(directory)
    models, parts, feats = {}, [], []
    for entry in scenario["machine palette"]:
        mach = pack.dep(entry, "name")
        if mach == cc.NONE or not cc.machine_tag_collides(pack, module, mach):
            continue   # same collider test as convert_campaign.py (the name rules, and every machine whose tag has a collision model)
        node = pack.node(mach)
        model, tag = pack.dep(node, "model"), pack.dep(node, "collision model")
        if model == cc.NONE or tag == cc.NONE or model in models:
            continue
        label = pack.tags[tag].path
        if model not in blobs:
            if not cc.machine_collides(module, pack.tags[mach].path):
                continue   # found by its tag data only: a model the map does not carry has no collider
            raise ValueError(f"model {model} not in models.pak")
        mblob = blobs[model]
        world = cparts.node_world(mblob)
        lo, hi = cparts.model_bounds(mblob)
        coll_nodes = pack.node(tag)["nodes"]
        if len(coll_nodes) != len(world):
            raise ValueError(f"{label}: {len(coll_nodes)} coll nodes but {len(world)} model nodes")
        offset, size = pack.entries[tag]
        pack.stream.seek(offset)
        raw = pack.stream.read(size)
        found = cparts.node_parts(raw, coll_nodes, world, features=coc.object_features)
        # A door's collision hugs its mesh (a folder door: at most 0.02 wu past the bounds). The check only catches a mismapped node: a door found by its tag name
        # (a50 small door and prison door, d20 small door: 0.06 wu past the bounds; c20 door_large, placed 11 times: 0.57) gets a full unit, and a map-listed
        # machine (the torpedo bridge: a slab 0.24 wu below the mesh, z -2.09 against -1.85) half a unit.
        low = pack.tags[mach].path.lower()
        slack = BOUNDS_SLACK if "\\doors\\" in low else NAME_SLACK if cc.machine_collides(None, low) else EXTRA_SLACK
        by_tag = not cc.machine_collides(module, pack.tags[mach].path)   # found by its tag data only (the c10 bridge: its deck slabs rest 3.4 wu outside the mesh bounds until the animation slides them in)
        for n, _, _, points, _ in found:
            for p in points:
                if not by_tag and any(p[k] < lo[k] - slack or p[k] > hi[k] + slack for k in range(3)):
                    raise ValueError(f"{label}: node {n} collision vertex {p} outside the model bounds {lo} {hi}")
        if not found:
            raise ValueError(f"{label}: no collision bsp")
        models[model] = (len(parts), len(found))
        # The part's OpenCE collision material (collision_model_get_material_type, objects collision_model): the coll tag's one material type,
        # stored +1 in the part's pad word (0 = none, which is what a file baked before this reads). A tag with several materials (a glass pane
        # beside the metal) has no per-surface type in this converter, so it carries none (DEPARTURE, tracker row).
        import halotags as ht
        mtypes = [m["material type"] for m in pack.node(tag)["materials"]]
        code = ht.schema().defs["MaterialType"]["options"].index(mtypes[0]) + 1 if len(mtypes) == 1 else 0
        parts += [(matrix, blob, n, code, *points_bounds(points)[0], *points_bounds(points)[1]) for n, matrix, blob, points, _ in found]
        feats += [dcm for *_, dcm in found]
    pack.stream.close()
    head = b"".join(struct.pack("<3I", tag, f, c) for tag, (f, c) in sorted(models.items()))
    table, pad, body = cparts.pack_parts(parts, 8 + len(head) + len(parts) * cparts.PART_DOOR.size, cparts.PART_DOOR)
    target = directory / "campaign" / "doorcoll.pak"
    target.parent.mkdir(parents=True, exist_ok=True)
    target.write_bytes(b"DCD2" + struct.pack("<I", len(models)) + head + table + pad + body)
    at = coc.FEAT_HEADER.size + 8 * len(feats)
    ftable, fbody = b"", b""
    for blob in feats:
        ftable += struct.pack("<II", at + len(fbody), len(blob))
        fbody += blob + b"\0" * (-len(blob) % 4)
    (target.parent / "doorfeat.pak").write_bytes(coc.FEAT_HEADER.pack(coc.FEAT_MAGIC, coc.FEAT_VERSION, len(feats), 0) + ftable + fbody)
    return target, len(models), len(parts)


if __name__ == "__main__":
    args = sys.argv[1:]
    root = Path(__file__).resolve().parents[2] / "assets_build"
    target = root / args[args.index("--map") + 1] if "--map" in args else Path(args[0]) if args else root / "a10"
    out, count, total = bake(target)
    print(f"{out}: {count} door collision models, {total} node bsps, {out.stat().st_size} bytes")
