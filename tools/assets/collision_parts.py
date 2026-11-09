"""Shared helpers for baking OpenCE collision models (coll tags) of placed objects: doors (convert_door_collision.py) and
scenery / controls / light fixtures (convert_object_collision.py).

OpenCE physics/collision_models.c collision_model_test_vector (and the sphere / pill / point tests beside it) walks
`instance->node_count` coll nodes, skips a node whose region fails collision_node_region_valid (NONE, or not one of the
object's MAXIMUM_REGIONS_PER_OBJECT = 8), takes ONE bsp of the node, `bsps[PIN(region_permutations[region], 0, count - 1)]`,
skips it when its bsp3d has no nodes, and tests it in that node's space (inverse of the node matrix).
collision_model_instance_new sets node_count = min(coll nodes, the object's node matrices).

Dreamcast departure: the bsp taken is always bsps[0] (permutation 0), as the renderer draws permutation 0 of every region.
OpenCE picks a random permutation per region at object creation (objects.c:3771 object_new ->
object_choose_random_region_permutations). The two agree on any node with a single bsp; convert_object_collision.py's census
counts the nodes with more than one.

A part is (to_node 3x4 row major: node = M * (x y z 1) from model space in the bind pose, DCCB v3 blob from
convert_collision.convert_bsp, unchanged). The part table + blob layout is the same in doorcoll.pak and objcoll.pak:
  part (56 B): to_node 12 f32, blob_offset u32 (from file start), blob_size u32;  blobs 16 byte aligned (FIPR plane reads).
doorcoll.pak parts are PART_DOOR (88 B): the same 56 bytes, then node s32, pad u32, lo[3], hi[3] f32.
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import convert_collision as coll  # noqa: E402

MAXIMUM_REGIONS_PER_OBJECT = 8   # OpenCE objects/object_definitions.h
PART = struct.Struct("<12f2I")
# Door part (doorcoll.pak 'DCD2'): to_node 12 f32, blob offset, blob size, node s32 (coll node = model node, the node whose
# animated matrix moves the panel), pad u32, lo[3] / hi[3] = bind-space bounds of that node's collision vertices.
PART_DOOR = struct.Struct("<12f2IiI6f")


def model_blobs(directory):
    """models.pak ('DCMP' | count | count x {tag, offset, size} | blobs) -> {model tag: DCMD blob}."""
    pak = (directory / "models.pak").read_bytes()
    count, = struct.unpack_from("<I", pak, 4)
    out = {}
    for i in range(count):
        t, offset, size = struct.unpack_from("<III", pak, 8 + 12 * i)
        out[t] = pak[offset:offset + size]
    return out


def model_blob(directory, tag):
    blob = model_blobs(directory).get(tag)
    if blob is None:
        raise ValueError(f"model {tag} not in models.pak")
    return blob


def matmul(a, b):
    """3x4 affine a . b (rows of 4)."""
    return [[sum(a[r][k] * b[k][c] for k in range(3)) + (a[r][3] if c == 3 else 0.0) for c in range(4)] for r in range(3)]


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
    """Default (bind) pose of every DCMD model node in model space."""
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
    """Render bounds of a DCMD model (its vertices, model space)."""
    count, = struct.unpack_from("<I", blob, 20)
    first, = struct.unpack_from("<I", blob, 36 + 7 * 4)
    pts = [struct.unpack_from("<3f", blob, first + i * 24) for i in range(count)]
    return [min(p[k] for p in pts) for k in range(3)], [max(p[k] for p in pts) for k in range(3)]


def node_bsp(cnode, perms=None):
    """The one bsp OpenCE tests for this coll node (collision_models.c collision_model_test_vector), or None:
    region NONE / out of range -> none; else bsps[PIN(permutation, 0, count - 1)] with permutation 0 (Dreamcast: see the module docstring)
    unless `perms` {region: permutation} names the region (#142: a shield region on its `~shield_off` permutation, damage.c:2660-2689)."""
    region = cnode["region"]
    if region < 0 or region >= MAXIMUM_REGIONS_PER_OBJECT or not len(cnode["bsps"]):
        return None
    return cnode["bsps"][min((perms or {}).get(region, 0), len(cnode["bsps"]) - 1)]


def node_parts(raw, coll_nodes, world, convert=coll.convert_bsp, features=None, perms=None):
    """Parts of one coll tag: [(node index, to_node, DCCB blob, model-space collision vertices)].
    `features` (optional): a callable (raw, bsp offset) -> the part's DCMF bytes (collision_features.py, objects=True); each part then carries it as a fifth item.

    raw: the coll tag's relocated blob (bsp.off points into it); world: model node bind matrices. Only the first
    min(len(coll_nodes), len(world)) nodes are tested (collision_model_instance_new node_count); a bsp whose bsp3d has
    no nodes is skipped as OpenCE does. perms: node_bsp's region permutations (default: permutation 0 everywhere)."""
    parts = []
    for n in range(min(len(coll_nodes), len(world))):
        bsp = node_bsp(coll_nodes[n], perms)
        if bsp is None:
            continue
        blob, bsp3d_nodes, _ = convert(raw, bsp.off)
        if bsp3d_nodes == 0:
            continue
        points = [apply(world[n], v["point"]) for v in bsp["vertices"]]
        part = (n, inverse(world[n]), blob, points)
        parts.append(part + (features(raw, bsp.off),) if features else part)
    return parts


def points_bounds(points):
    return [min(p[k] for p in points) for k in range(3)], [max(p[k] for p in points) for k in range(3)]


def pack_parts(parts, tables_end, fmt=PART):
    """Part table + blob area for [(to_node, blob, *extra)] whose table ends at byte `tables_end` of the file:
    returns (table, padding, body); the first blob starts 16 byte aligned. `extra` values follow offset and size in `fmt`."""
    at = (tables_end + 15) & ~15
    table, body = b"", b""
    for matrix, blob, *extra in parts:
        table += fmt.pack(*[x for row in matrix for x in row], at + len(body), len(blob), *extra)
        body += blob + b"\0" * (-len(blob) % 16)
    return table, b"\0" * (at - tables_end), body
