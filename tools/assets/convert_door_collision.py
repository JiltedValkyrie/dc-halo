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
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import collision_parts as cparts  # noqa: E402
import convert_campaign as cc  # noqa: E402

BOUNDS_SLACK = 0.05
points_bounds = cparts.points_bounds


def bake(directory):
    pack = cc.Pack(directory)
    scenario = next(pack.node(i) for i, t in pack.tags.items() if t.cls == "scnr")
    blobs = cparts.model_blobs(directory)
    models, parts = {}, []
    for entry in scenario["machine palette"]:
        mach = pack.dep(entry, "name")
        if mach == cc.NONE or "\\doors\\" not in pack.tags[mach].path.lower():
            continue   # same door test as convert_campaign.py
        node = pack.node(mach)
        model, tag = pack.dep(node, "model"), pack.dep(node, "collision model")
        if model == cc.NONE or tag == cc.NONE or model in models:
            continue
        label = pack.tags[tag].path
        if model not in blobs:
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
        found = cparts.node_parts(raw, coll_nodes, world)
        for n, _, _, points in found:
            for p in points:
                if any(p[k] < lo[k] - BOUNDS_SLACK or p[k] > hi[k] + BOUNDS_SLACK for k in range(3)):
                    raise ValueError(f"{label}: node {n} collision vertex {p} outside the model bounds {lo} {hi}")
        if not found:
            raise ValueError(f"{label}: no collision bsp")
        models[model] = (len(parts), len(found))
        parts += [(matrix, blob, n, 0, *points_bounds(points)[0], *points_bounds(points)[1]) for n, matrix, blob, points in found]
    pack.stream.close()
    head = b"".join(struct.pack("<3I", tag, f, c) for tag, (f, c) in sorted(models.items()))
    table, pad, body = cparts.pack_parts(parts, 8 + len(head) + len(parts) * cparts.PART_DOOR.size, cparts.PART_DOOR)
    target = directory / "campaign" / "doorcoll.pak"
    target.parent.mkdir(parents=True, exist_ok=True)
    target.write_bytes(b"DCD2" + struct.pack("<I", len(models)) + head + table + pad + body)
    return target, len(models), len(parts)


if __name__ == "__main__":
    args = sys.argv[1:]
    root = Path(__file__).resolve().parents[2] / "assets_build"
    target = root / args[args.index("--map") + 1] if "--map" in args else Path(args[0]) if args else root / "a10"
    out, count, total = bake(target)
    print(f"{out}: {count} door collision models, {total} node bsps, {out.stat().st_size} bytes")
