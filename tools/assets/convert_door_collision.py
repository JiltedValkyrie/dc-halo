#!/usr/bin/env python3
"""Bake the OpenCE collision model (coll tag) of every a10 door machine, to sweep the player pill against.

  python tools/assets/convert_door_collision.py [assets_build/a10]

Output: <dir>/campaign/doorcoll.pak
  'DCDC' | model_count u32 | model_count x { model_tag u32, first_part u32, part_count u32 }
  | part_total x { to_node 3x4 f32 (row major: node = M * (x y z 1)), blob_offset u32, blob_size u32 } | DCCB blobs

OpenCE (objects collision_model, bipeds.c biped_fix_position) collides a machine's own `coll` tag: one collision BSP per
coll node, in that node's space. Each part here is one coll node's BSP (convert_collision.py DCCB, unchanged) with the matrix
taking model space (the door model's default pose, as drawn) into the node's space.  Door animation (open / closed) is not
baked: the runtime hides a door's collision once it is open, as it already hides the model.
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import convert_campaign as cc  # noqa: E402
import convert_collision as coll  # noqa: E402

BOUNDS_SLACK = 0.05


def model_blob(directory, tag):
    pak = (directory / "models.pak").read_bytes()
    count, = struct.unpack_from("<I", pak, 4)
    for i in range(count):
        t, offset, size = struct.unpack_from("<III", pak, 8 + 12 * i)
        if t == tag:
            return pak[offset:offset + size]
    raise ValueError(f"model {tag} not in models.pak")


def matmul(a, b):
    """3x4 affine a . b (rows of 4)."""
    out = []
    for r in range(3):
        out += [sum(a[r][k] * b[k][c] for k in range(3)) + (a[r][3] if c == 3 else 0) * (1 if c == 3 else 0) for c in range(4)]
    return [out[0:4], out[4:8], out[8:12]]


def local_matrix(q, t):
    """anim.c anim_mat_from (OpenCE matrix4x3_rotation_from_quaternion): forward, left, up are the columns."""
    n2 = sum(c * c for c in q)
    s = 2.0 / n2 if n2 > 1e-12 else 0.0
    x, y, z, w = s * q[0], s * q[1], s * q[2], q[3]
    wx, wy, wz = w * x, w * y, w * z
    xx, xy, xz, yy, yz, zz = q[0] * x, q[0] * y, q[0] * z, q[1] * y, q[1] * z, q[2] * z
    fwd, left, up = (1 - (yy + zz), xy - wz, xz + wy), (xy + wz, 1 - (xx + zz), yz - wx), (xz - wy, yz + wx, 1 - (xx + yy))
    return [[fwd[r], left[r], up[r], t[r]] for r in range(3)]


def node_world(blob):
    """Default (bind) pose of every model node in model space."""
    nodes, = struct.unpack_from("<H", blob, 4)
    first, = struct.unpack_from("<I", blob, 36)
    world = []
    for n in range(nodes):
        parent, _, _, _, tx, ty, tz, qx, qy, qz, qw = struct.unpack_from("<4h7f", blob, first + n * 44)
        local = local_matrix((qx, qy, qz, qw), (tx, ty, tz))
        world.append(local if parent < 0 else matmul(world[parent], local))
    return world


def inverse(m):
    """Rigid inverse of a 3x4 whose 3x3 is a rotation."""
    r = [[m[c][r_] for c in range(3)] for r_ in range(3)]
    return [[r[i][0], r[i][1], r[i][2], -sum(r[i][k] * m[k][3] for k in range(3))] for i in range(3)]


def apply(m, p):
    return [sum(m[i][k] * p[k] for k in range(3)) + m[i][3] for i in range(3)]


def model_bounds(blob):
    count, = struct.unpack_from("<I", blob, 20)
    first, = struct.unpack_from("<I", blob, 36 + 7 * 4)
    pts = [struct.unpack_from("<3f", blob, first + i * 24) for i in range(count)]
    return [min(p[k] for p in pts) for k in range(3)], [max(p[k] for p in pts) for k in range(3)]


def bake(directory):
    pack = cc.Pack(directory)
    scenario = next(pack.node(i) for i, t in pack.tags.items() if t.cls == "scnr")
    models, parts, blobs = {}, [], []
    for entry in scenario["machine palette"]:
        mach = pack.dep(entry, "name")
        if mach == cc.NONE or "\\doors\\" not in pack.tags[mach].path.lower():
            continue   # same door test as convert_campaign.py
        node = pack.node(mach)
        model, tag = pack.dep(node, "model"), pack.dep(node, "collision model")
        if model == cc.NONE or tag == cc.NONE or model in models:
            continue
        label = pack.tags[tag].path
        mblob = model_blob(directory, model)
        world = node_world(mblob)
        lo, hi = model_bounds(mblob)
        coll_nodes = pack.node(tag)["nodes"]
        if len(coll_nodes) != len(world):
            raise ValueError(f"{label}: {len(coll_nodes)} coll nodes but {len(world)} model nodes")
        offset, size = pack.entries[tag]
        pack.stream.seek(offset)
        raw = pack.stream.read(size)
        first = len(parts)
        for n, cnode in enumerate(coll_nodes):
            for bsp in cnode["bsps"]:
                for v in bsp["vertices"]:
                    p = apply(world[n], v["point"])
                    if any(p[k] < lo[k] - BOUNDS_SLACK or p[k] > hi[k] + BOUNDS_SLACK for k in range(3)):
                        raise ValueError(f"{label}: node {n} collision vertex {p} outside the model bounds {lo} {hi}")
                parts.append((inverse(world[n]), coll.convert_bsp(raw, bsp.off)[0]))
                blobs.append(parts[-1][1])
        if len(parts) == first:
            raise ValueError(f"{label}: no collision bsp")
        models[model] = (first, len(parts) - first)
    pack.stream.close()
    head = b"".join(struct.pack("<3I", tag, f, c) for tag, (f, c) in sorted(models.items()))
    tables = 8 + len(head) + len(parts) * 56
    at = (tables + 15) & ~15   # blobs 16 byte aligned: the runtime reads planes with FIPR
    table, body = b"", b""
    for matrix, blob in parts:
        flat = [x for row in matrix for x in row]
        table += struct.pack("<12f2I", *flat, at + len(body), len(blob))
        body += blob + b"\0" * (-len(blob) % 16)
    target = directory / "campaign" / "doorcoll.pak"
    target.parent.mkdir(parents=True, exist_ok=True)
    target.write_bytes(b"DCDC" + struct.pack("<I", len(models)) + head + table + b"\0" * (at - tables) + body)
    return target, len(models), len(parts)


if __name__ == "__main__":
    args = sys.argv[1:]
    root = Path(__file__).resolve().parents[2] / "assets_build"
    target = root / args[args.index("--map") + 1] if "--map" in args else Path(args[0]) if args else root / "a10"
    out, count, total = bake(target)
    print(f"{out}: {count} door collision models, {total} node bsps, {out.stat().st_size} bytes")
