#!/usr/bin/env python3
"""Flatten the collision BSP of every sbsp in tags.pak into a compact runtime file.

  python tools/assets/convert_collision.py

Reads assets_build/a10/tags.pak + tagindex.bin (already relocated blobs) and writes assets_build/a10/bsp/<name>.dcc.

The solid-leaf tree handles solid volumes. Empty leaves can also contain thin,
two-sided surfaces: preserve those as bounded triangles alongside the hull.

DCCB file (little endian):  'DCCB' | version u32 (3) | node_count u32 | plane_count u32 | then
  node  (12)  plane u32, back u32, front u32       back/front: node index | 0x80000000 | leaf | 0xFFFFFFFF solid
  (nodes padded to a 16 byte boundary so the planes are 16 byte aligned for FIPR)
  plane (16)  a b c d (f32)                         a*x + b*y + c*z = d, front is a*x + b*y + c*z >= d
  sheet_count u32 + 12 padding bytes, then sheet_count * 80-byte triangles (two_sided_triangles)
Runtime also reads legacy v2 hull-only files.
"""
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SBSP_COLL_BSP = 176   # sbsp root: reflexive 'collision bsp'
SBSP_CLUSTERS = 308    # reflexive 'clusters'
SBSP_CLUSTER_DATA = 320   # tag data: the potentially visible sets, one row of bits (cluster_count wide) per eye cluster


def read_index(d):
    ti = (d / "tagindex.bin").read_bytes()
    n = struct.unpack_from("<I", ti, 4)[0]
    out = []
    for i in range(n):
        cls, noff, fl = struct.unpack_from("<4sII", ti, 8 + 12 * i)
        name = ti[noff:ti.index(b"\0", noff)].decode("latin-1")
        out.append((cls[::-1].decode("latin-1"), name, fl))
    return out


def read_pak(d):
    pk = (d / "tags.pak").read_bytes()
    n = struct.unpack_from("<I", pk, 4)[0]
    ent = {}
    for i in range(n):
        idx, cls, off, size = struct.unpack_from("<I4sII", pk, 8 + 16 * i)
        ent[idx] = (cls[::-1].decode("latin-1"), pk[off:off + size])
    return ent


def convert(blob):
    cnt, off, _ = struct.unpack_from("<III", blob, SBSP_COLL_BSP)
    if cnt < 1:
        return None
    return convert_bsp(blob, off)


def convert_bsp(blob, off):
    """DCCB for the collision bsp struct at `off` (an sbsp's, or a coll tag's nodes[0].bsps[0]: same layout)."""
    nn, no, _ = struct.unpack_from("<III", blob, off)       # bsp3d nodes
    pn, po, _ = struct.unpack_from("<III", blob, off + 12)  # planes
    nodes, planes = bytes(blob[no:no + nn * 12]), bytes(blob[po:po + pn * 16])
    for i in range(nn):
        p, b, f = struct.unpack_from("<III", nodes, i * 12)
        assert p < pn and all(c == 0xFFFFFFFF or c & 0x80000000 or c < nn for c in (b, f)), f"bad node {i}"
    sheets = two_sided_triangles(blob, off)
    return (b"DCCB" + struct.pack("<III", 3, nn, pn) + nodes + b"\0" * (-len(nodes) % 16) + planes
            + struct.pack("<4I", len(sheets), 0, 0, 0) + b"".join(sheets)), nn, pn


def two_sided_triangles(blob, bsp):
    """Keep authored thin collision sheets, lost by the solid-leaf hull alone.

    OpenCE collision_leaf_test_vector tests leaf surface references as well as
    solid boundaries. Only two-sided surfaces need this supplemental DC path.
    80 bytes: origin, two edges, plane, low/high bounds, padding (20 floats).
    """
    pn, po, _ = struct.unpack_from("<III", blob, bsp + 12)
    sn, so, _ = struct.unpack_from("<III", blob, bsp + 60)
    en, eo, _ = struct.unpack_from("<III", blob, bsp + 72)
    vn, vo, _ = struct.unpack_from("<III", blob, bsp + 84)
    result = []
    for surface in range(sn):
        plane, first, flags = struct.unpack_from("<IIB", blob, so + surface * 12)
        if not flags & 1:
            continue
        assert (plane & 0x7fffffff) < pn
        normal = struct.unpack_from("<4f", blob, po + (plane & 0x7fffffff) * 16)
        vertices, edge = [], first
        for _ in range(en):
            assert edge < en
            a, b, forward, backward, left, right = struct.unpack_from("<6I", blob, eo + edge * 24)
            assert surface in (left, right)
            vertex, edge = (a, forward) if left == surface else (b, backward)
            assert vertex < vn
            vertices.append(struct.unpack_from("<3f", blob, vo + vertex * 16))
            if edge == first:
                break
        else:
            raise ValueError("collision surface edge ring does not close")
        for i in range(1, len(vertices) - 1):
            a, b, c = vertices[0], vertices[i], vertices[i + 1]
            u = [b[k] - a[k] for k in range(3)]
            v = [c[k] - a[k] for k in range(3)]
            lo = [min(a[k], b[k], c[k]) for k in range(3)]
            hi = [max(a[k], b[k], c[k]) for k in range(3)]
            result.append(struct.pack("<20f", *a, *u, *v, *normal, *lo, *hi, 0))
    return result


def convert_pvs(blob):
    """The BSP's own potentially visible sets (Bungie's, computed from the real geometry): row e, bit c = cluster c can be seen from e.
    'DCPV' | cluster_count u32 | words u32 (32 clusters each) | rows. This is what halo-64 culls the level and the objects with."""
    count = struct.unpack_from("<I", blob, SBSP_CLUSTERS)[0]
    size, _, _, off = struct.unpack_from("<IIII", blob, SBSP_CLUSTER_DATA)
    words = (count + 31) // 32
    if count < 1 or size < count * words * 4 or not off:
        return None
    leaves, leaf_off, _ = struct.unpack_from("<III", blob, 224)
    if leaves > 65536 or leaf_off + leaves * 16 > len(blob):
        raise ValueError("invalid structure leaves")
    clusters = [struct.unpack_from("<h", blob, leaf_off + i * 16 + 8)[0] for i in range(leaves)]
    if any(c < -1 or c >= count for c in clusters):
        raise ValueError("invalid leaf cluster")
    # Optional trailing table: legacy readers still consume only the PVS rows.
    return (b"DCPV" + struct.pack("<II", count, words) + bytes(blob[off:off + count * words * 4])
            + b"DCLF" + struct.pack("<I", leaves) + struct.pack(f"<{leaves}h", *clusters))


def main(argv=None):
    argv = sys.argv[1:] if argv is None else argv
    d = ROOT / "assets_build" / (argv[argv.index("--map") + 1] if "--map" in argv else "a10")
    index, pak = read_index(d), read_pak(d)
    for idx, (cls, blob) in sorted(pak.items()):
        if cls != "sbsp":
            continue
        name = index[idx][1].replace("\\", "/").split("/")[-1]
        r = convert(blob)
        if not r:
            print(f"  {name}: no collision bsp")
            continue
        pvs = convert_pvs(blob)
        if pvs:
            (d / "bsp" / f"{name}.dcv").write_bytes(pvs)
        data, nn, pn = r
        (d / "bsp" / f"{name}.dcc").write_bytes(data)
        print(f"  {name}.dcc {len(data) / 1024:.0f} KB  nodes={nn} planes={pn}")


if __name__ == "__main__":
    main()
