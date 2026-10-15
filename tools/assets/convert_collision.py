#!/usr/bin/env python3
"""Flatten the collision BSP of every sbsp in tags.pak into a compact runtime file.

  python tools/assets/convert_collision.py

Reads assets_build/a10/tags.pak + tagindex.bin (already relocated blobs) and writes assets_build/a10/bsp/<name>.dcc.

The collision BSP is a solid-leaf tree: a child with bit 31 set is an empty leaf (surface lists are not needed), 0xFFFFFFFF is
solid, anything else is a node.  So the runtime only needs the 3D nodes and their planes (the 2D surface trees, edges and
vertices are dropped), and traces clip against the planes like a Quake hull.

DCCB file (little endian):  'DCCB' | version u32 (2) | node_count u32 | plane_count u32 | then
  node  (12)  plane u32, back u32, front u32       back/front: node index | 0x80000000 | leaf | 0xFFFFFFFF solid
  (nodes padded to a 16 byte boundary so the planes are 16 byte aligned for FIPR)
  plane (16)  a b c d (f32)                         a*x + b*y + c*z = d, front is a*x + b*y + c*z >= d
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
    nn, no, _ = struct.unpack_from("<III", blob, off)       # bsp3d nodes
    pn, po, _ = struct.unpack_from("<III", blob, off + 12)  # planes
    nodes, planes = bytes(blob[no:no + nn * 12]), bytes(blob[po:po + pn * 16])
    for i in range(nn):
        p, b, f = struct.unpack_from("<III", nodes, i * 12)
        assert p < pn and all(c == 0xFFFFFFFF or c & 0x80000000 or c < nn for c in (b, f)), f"bad node {i}"
    return b"DCCB" + struct.pack("<III", 2, nn, pn) + nodes + b"\0" * (-len(nodes) % 16) + planes, nn, pn


def convert_pvs(blob):
    """The BSP's own potentially visible sets (Bungie's, computed from the real geometry): row e, bit c = cluster c can be seen from e.
    'DCPV' | cluster_count u32 | words u32 (32 clusters each) | rows. This is what halo-64 culls the level and the objects with."""
    count = struct.unpack_from("<I", blob, SBSP_CLUSTERS)[0]
    size, _, _, off = struct.unpack_from("<IIII", blob, SBSP_CLUSTER_DATA)
    words = (count + 31) // 32
    if count < 1 or size < count * words * 4 or not off:
        return None
    return b"DCPV" + struct.pack("<II", count, words) + bytes(blob[off:off + count * words * 4])


def main():
    d = ROOT / "assets_build" / "a10"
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
