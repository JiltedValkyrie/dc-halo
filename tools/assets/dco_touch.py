#!/usr/bin/env python3
"""MULTIPLAYER chunk owners, the touch rule (her wizard / beavercreek missing wall; Lead GO 2026-11-04, F-MP-DCO-TOUCH).

  python tools/assets/dco_touch.py --map wizard [--check]

convert_bsp.py gives a chunk the clusters whose surface lists name its surfaces (the .dco, DCO2: 4 x u64 per chunk). A wall within about 0.2 wu of a cluster border is
often listed by one side only, and the runtime draws a chunk only when an owner cluster is visible (level.c build_chunk_order), so the neighbour's view loses the wall.
This step runs after "collision" (it needs the .dcc and the DCLF leaf table in the .dcv), samples every triangle of every chunk at its centroid +- EPS wu along the face
normal, finds the cluster of each sample the way the runtime does (level.c cluster_at: collision.c coll_point_leaf on the .dcc tree, leaf -> cluster through DCLF) and ORs
every cluster found into the chunk's owner mask. The file size is fixed by the chunk count, so disc, RAM, VRAM and AICA do not change. Idempotent: the mask only grows,
a second run writes nothing. Only the MULTIPLAYER maps run it (build_map.py steps, mp_maps.MP_MAPS); the campaign maps keep the owners convert_bsp.py wrote (a10 frozen).
--check: report the gaps (a chunk touching a cluster its mask lacks), write nothing, exit 1 when there are any.

Formats: convert_bsp.py (DCBS: header 128 B, chunk 48 B, vertex 32 B, u16 strips; DCO2), convert_collision.py (DCCB v4 nodes + planes; DCPV rows then DCLF)."""
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
EPS = (0.05, 0.2)   # wu either side of a triangle: the first catches a surface on the border, the second the ones within a wall's thickness of it
OWNER_WORDS = 4
OWNER_MASK = (1 << (64 * OWNER_WORDS)) - 1   # level.c holds 256 clusters per chunk
LEAF = 0x80000000
NONE = 0xFFFFFFFF


def read_dcb(path):
    """-> (cluster count, [chunk dict], vertices (n, 3) f64, indices u16) of a DCBS file."""
    import numpy as np
    d = Path(path).read_bytes()
    if d[:4] != b"DCBS":
        raise ValueError(f"not a DCBS file: {path}")
    counts = struct.unpack_from("<7I", d, 8)   # materials, clusters, chunks, vertices, indices, portals, portal verts
    offs = struct.unpack_from("<7I", d, 64)   # materials, clusters, chunks, vertices, indices, portals, portal verts
    chunks = []
    for i in range(counts[2]):
        cluster, material, first_index, index_count, first_vertex, vertex_count = struct.unpack_from("<HHIIII", d, offs[2] + 48 * i)
        chunks.append(dict(cluster=cluster, first_index=first_index, index_count=index_count, first_vertex=first_vertex, vertex_count=vertex_count))
    verts = np.frombuffer(d, dtype="<f4", count=counts[3] * 8, offset=offs[3]).reshape(counts[3], 8)[:, :3].astype(np.float64)
    index = np.frombuffer(d, dtype="<u2", count=counts[4], offset=offs[4])
    return counts[1], chunks, verts, index


def strip_triangles(index):
    """The triangles of a chunk's u16 strips (n, v0 .. vn-1, ...), every other one turned round (convert_bsp.py layout)."""
    import numpy as np
    out, i = [], 0
    while i < len(index):
        n = int(index[i])
        s = index[i + 1:i + 1 + n]
        for k in range(len(s) - 2):
            a, b, c = int(s[k]), int(s[k + 1]), int(s[k + 2])
            out.append((b, a, c) if k & 1 else (a, b, c))
        i += 1 + n
    return np.array(out, np.int64).reshape(-1, 3)


def read_owners(path, count):
    d = Path(path).read_bytes()
    if d[:4] != b"DCO2" or struct.unpack_from("<I", d, 4)[0] != count:
        raise ValueError(f"{path}: not a DCO2 file of {count} chunks")
    words = struct.unpack_from(f"<{count * OWNER_WORDS}Q", d, 8)
    return [sum(words[i * OWNER_WORDS + k] << (64 * k) for k in range(OWNER_WORDS)) for i in range(count)]


def pack_owners(owners):
    """DCO2, the bytes convert_bsp.py pack_owners writes."""
    out = [b"DCO2", struct.pack("<I", len(owners))]
    for o in owners:
        o &= OWNER_MASK
        out.append(struct.pack("<4Q", *[(o >> (64 * k)) & 0xFFFFFFFFFFFFFFFF for k in range(OWNER_WORDS)]))
    return b"".join(out)


def read_tree(path):
    """-> (nodes (n, 3) u32 plane / back / front, planes (p, 4) f64) of a DCCB file (convert_collision.py)."""
    import numpy as np
    d = Path(path).read_bytes()
    if d[:4] != b"DCCB":
        raise ValueError(f"not a DCCB file: {path}")
    nn, pn = struct.unpack_from("<II", d, 8)
    nodes = np.frombuffer(d, dtype="<u4", count=nn * 3, offset=16).reshape(nn, 3)
    off = 16 + nn * 12
    off += -off % 16
    planes = np.frombuffer(d, dtype="<f4", count=pn * 4, offset=off).reshape(pn, 4).astype(np.float64)
    return nodes, planes


def read_leaf_clusters(path):
    """The DCLF table at the end of a .dcv (leaf -> cluster, -1 none), or None."""
    import numpy as np
    d = Path(path).read_bytes()
    if d[:4] != b"DCPV":
        return None
    count, words = struct.unpack_from("<II", d, 4)
    off = 12 + count * words * 4
    if d[off:off + 4] != b"DCLF":
        return None
    n = struct.unpack_from("<I", d, off + 4)[0]
    return np.frombuffer(d, dtype="<i2", count=n, offset=off + 8).astype(np.int64)


def leaf_of(nodes, planes, points):
    """collision.c coll_point_leaf for many points: the leaf index, -1 in solid. Front is a*x + b*y + c*z - d >= 0."""
    import numpy as np
    cur = np.zeros(len(points), np.uint32)
    res = np.full(len(points), -1, np.int64)
    active = np.arange(len(points))
    for _ in range(len(nodes) + 2):
        if not len(active):
            break
        c = cur[active]
        solid = c == NONE
        leaf = ((c & LEAF) != 0) & ~solid
        res[active[leaf]] = (c[leaf] & ~np.uint32(LEAF)).astype(np.int64)
        active = active[~(solid | leaf)]
        if not len(active):
            break
        nd = nodes[cur[active]]
        pl = planes[nd[:, 0]]
        dist = pl[:, 0] * points[active, 0] + pl[:, 1] * points[active, 1] + pl[:, 2] * points[active, 2] - pl[:, 3]
        cur[active] = np.where(dist >= 0, nd[:, 2], nd[:, 1])
    return res


def touched_masks(bsp_dir, short, eps=EPS):
    """-> (chunk count, [mask of the clusters each chunk's triangles touch]) of bsp/<short>.dcb; None when the BSP has no .dcc or no DCLF table."""
    import numpy as np
    bsp_dir = Path(bsp_dir)
    clusters, chunks, verts, index = read_dcb(bsp_dir / f"{short}.dcb")
    if not chunks or not (bsp_dir / f"{short}.dcc").is_file() or not (bsp_dir / f"{short}.dcv").is_file():
        return None
    leaf_cluster = read_leaf_clusters(bsp_dir / f"{short}.dcv")
    if leaf_cluster is None:
        return None
    nodes, planes = read_tree(bsp_dir / f"{short}.dcc")
    masks = []
    for c in chunks:
        tri = strip_triangles(index[c["first_index"]:c["first_index"] + c["index_count"]]) + c["first_vertex"]
        mask = 0
        if len(tri):
            a, b, d = verts[tri[:, 0]], verts[tri[:, 1]], verts[tri[:, 2]]
            n = np.cross(b - a, d - a)
            area2 = np.linalg.norm(n, axis=1)
            ok = area2 > 1e-9
            if ok.any():
                n = n[ok] / area2[ok, None]
                centre = ((a + b + d) / 3.0)[ok]
                for e in eps:
                    for side in (1.0, -1.0):
                        leaf = leaf_of(nodes, planes, centre + side * e * n)
                        found = np.where(leaf >= 0, leaf_cluster[np.clip(leaf, 0, len(leaf_cluster) - 1)], -1)
                        for k in np.unique(found):
                            if 0 <= k < 64 * OWNER_WORDS:
                                mask |= 1 << int(k)
        masks.append(mask)
    return len(chunks), masks


def bsps_of(bsp_dir):
    return sorted(p.stem for p in Path(bsp_dir).glob("*.dcb") if p.with_suffix(".dco").is_file())


def gaps(bsp_dir, short, eps=EPS):
    """[(chunk, cluster)]: the clusters a chunk touches that its owner mask lacks (empty when the BSP cannot be checked)."""
    got = touched_masks(bsp_dir, short, eps)
    if got is None:
        return []
    count, touched = got
    owners = read_owners(Path(bsp_dir) / f"{short}.dco", count)
    return [(i, k) for i, (o, t) in enumerate(zip(owners, touched)) for k in range(64 * OWNER_WORDS) if t >> k & 1 and not o >> k & 1]


def touch(bsp_dir, short, eps=EPS, write=True):
    """OR the touched clusters into bsp/<short>.dco. -> (chunks, bits added, chunks changed); the file is written only when a bit was added."""
    got = touched_masks(bsp_dir, short, eps)
    if got is None:
        return 0, 0, 0
    count, touched = got
    path = Path(bsp_dir) / f"{short}.dco"
    owners = read_owners(path, count)
    new = [o | t for o, t in zip(owners, touched)]
    added = sum(bin(n & ~o).count("1") for o, n in zip(owners, new))
    changed = sum(1 for o, n in zip(owners, new) if o != n)
    if write and added:
        path.write_bytes(pack_owners(new))
    return count, added, changed


def main(argv):
    if "--map" not in argv:
        raise SystemExit("usage: dco_touch.py --map <multiplayer map> [--check]")
    name = argv[argv.index("--map") + 1]
    bsp_dir = ROOT / "assets_build" / name / "bsp"
    check = "--check" in argv
    left = 0
    for short in bsps_of(bsp_dir):
        if check:
            found = gaps(bsp_dir, short)
            left += len(found)
            print(f"dco-touch: {name}/{short}: {len(found)} chunk-cluster gaps" + (f" (chunks {sorted({c for c, _ in found})[:12]})" if found else ""))
        else:
            count, added, changed = touch(bsp_dir, short)
            print(f"dco-touch: {name}/{short}: {count} chunks, {added} owner bits added to {changed} chunks (.dco size unchanged)")
    return 1 if left else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
