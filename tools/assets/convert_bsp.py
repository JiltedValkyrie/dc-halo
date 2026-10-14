#!/usr/bin/env python3
"""Convert scenario_structure_bsp tags to Dreamcast-ready render chunks ('DCBS').

  python tools/assets/convert_bsp.py [--map a10] [--obj] [--ratio 0.5] [--lm-gain 1.0]

Output: assets_build/<map>/bsp/<bsp name>.dcb  (+ .obj preview with --obj) and bsp/bsp_index.json

Layout (little endian, every section 32-byte aligned):
  header 128B: 'DCBS', version u32=2, counts: materials, clusters, chunks, vertices, indices, portals, portal_verts (7 x u32),
              bounds min xyz max xyz (6 x f32), lightmap_bitmap_tag_index u32, 7 section offsets u32
              (materials, clusters, chunks, vertices, indices, portals, portal_verts),
              start position xyz f32 + yaw f32 (player start inside this BSP, else centre of cluster 0), reserved
  material 16B : shader_tag_index u32, lightmap_index s16 (index into the lightmap bitmap's data list, -1 none), flags u16,
                 base_bitmap_tag_index u32 (0xFFFFFFFF none), kind u16 (0 opaque, 1 alpha blend, 3 punch-through), pad 2
  (tag indices = indices into tagindex.bin, the same ids used by bitmaps.pak / tags.pak / models.pak)
  cluster  32B : first_chunk u32, chunk_count u32, first_portal u32, portal_count u32, sky s16, fog s16, sound_env s16, bg_sound s16, reserved 8
  chunk    48B : cluster u16, material u16, first_index u32, index_count u32, first_vertex u32, vertex_count u32, aabb min/max 6 x f32
  vertex   32B : x y z (f32), u v (f32), lightmap_u lightmap_v (f32; only valid at --ratio 1), argb u32 (the lightmap
                 sampled per vertex = baked lighting, ready for the PVR vertex colour)  -- the PVR 32-byte vertex slot
  Chunks are decimated with quadric edge collapse (--ratio, default 0.5, chunk borders preserved) and lit per vertex,
  so no lightmap texture or second pass is needed at runtime.
  index    u16 triangle list, relative to the chunk's first_vertex
  portal   28B : front s16, back s16, first_vert u32, vert_count u32, centroid 3 x f32, reserved 4
  portal vertex 12B: x y z
World units are Halo world units (1 wu = 10 feet); the engine scales."""
import json
import struct
import sys
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))
import convert_bitmaps as cbm  # noqa: E402
import halotags as ht  # noqa: E402

RATIO = 0.5       # fraction of triangles kept per chunk (--ratio 1 disables decimation)
QUALITY = 0.6     # MeshLab qualitythr: higher rejects collapses that create thin triangles
LM_GAIN = 1.6     # lightmap -> vertex colour gain (--lm-gain)


def base_map(shader):
    """(bitmap tag index or None, kind) for a shader tag: kind 0 opaque, 1 alpha blend, 3 punch-through."""
    if not shader or not shader.tag:
        return None, 0
    n = shader.tag.node
    cls = shader.cls
    def first(*names):
        for nm in names:
            if nm in n and n[nm]:
                return n[nm].tag.index
        return None
    if cls == "senv":
        tested = n["shader environment flags"] & 1
        return first("base map", "primary detail map", "secondary detail map"), (3 if tested else 0)
    if cls in ("soso",):
        return first("base map"), 0
    if cls in ("schi", "scex", "sotr"):
        maps = n["maps"]
        flags = n["shader transparent chicago flags"] if cls != "sotr" else n["shader transparent generic flags"]
        bm = maps[0]["map"].tag.index if maps and maps[0]["map"] else None
        return bm, (3 if flags & 1 else 1)
    if cls == "sgla":
        return first("diffuse map", "background tint map", "reflection map"), 1
    if cls == "swat":
        return first("base map", "reflection map"), 1
    return None, 1


def lightmap_images(m, lmdep):
    """Decoded RGB float arrays of the BSP's lightmap bitmap, one per bitmap data element."""
    out = []
    if not lmdep or not lmdep.tag:
        return out
    for bd in lmdep.tag.node["bitmap data"]:
        img = cbm.decode(m, bd)
        out.append(None if img is None else np.asarray(img.convert("RGB"), np.float32) / 255.0)
    return out


def sample(img, u, v):
    """Bilinear lookup, u/v in [0,1] (clamped)."""
    h, w = img.shape[:2]
    x = np.clip(u, 0, 1) * (w - 1)
    y = np.clip(v, 0, 1) * (h - 1)
    x0, y0 = np.floor(x).astype(int), np.floor(y).astype(int)
    x1, y1 = np.minimum(x0 + 1, w - 1), np.minimum(y0 + 1, h - 1)
    fx, fy = (x - x0)[:, None], (y - y0)[:, None]
    return (img[y0, x0] * (1 - fx) * (1 - fy) + img[y0, x1] * fx * (1 - fy) +
            img[y1, x0] * (1 - fx) * fy + img[y1, x1] * fx * fy)


_SCRATCH = []


def _scratch():
    if not _SCRATCH:
        import tempfile
        from PIL import Image
        d = Path(tempfile.mkdtemp(prefix="dcbsp_"))
        Image.new("RGB", (2, 2)).save(d / "t.png")
        (d / "m.mtl").write_text("newmtl m\nmap_Kd t.png\n")
        _SCRATCH.append(d)
    return _SCRATCH[0]


def decimate(v, idx, ratio):
    """Quadric edge collapse of one chunk with texture seams preserved (MeshLab, wedge UVs).
    v: (N,10) x y z u v lu lv r g b; idx: (T,3).  Vertices are welded by position, UVs travel per face corner, so
    planar faces with continuous UVs collapse while UV seams and the chunk outline (no cracks between chunks) stay.
    Baked colours are re-sampled from the nearest original vertex."""
    import pymeshlab
    n = len(idx)
    if ratio >= 1 or n < 24:
        return v, idx
    pos, inv = np.unique(np.round(v[:, :3] * 1000).astype(np.int64), axis=0, return_inverse=True)
    inv = inv.reshape(-1)
    wf = inv[idx]
    keep = (wf[:, 0] != wf[:, 1]) & (wf[:, 1] != wf[:, 2]) & (wf[:, 0] != wf[:, 2])
    wf, corner_uv = wf[keep], v[idx[keep]][:, :, 3:5].reshape(-1, 2).astype(np.float64)
    if len(wf) < 24:
        return v, idx
    wpos = pos / 1000.0
    cnt = np.bincount(inv, minlength=len(pos)).astype(np.float64)
    wcol = np.stack([np.bincount(inv, weights=v[:, 7 + c], minlength=len(pos)) / cnt for c in range(3)], 1)
    # MeshLab only accepts wedge UVs from a file that names a texture, so go through a tiny OBJ + dummy material
    tmp = _scratch()
    lines = ["mtllib m.mtl", "usemtl m"]
    lines += ["v %.5f %.5f %.5f" % tuple(p_) for p_ in wpos]
    lines += ["vt %.6f %.6f" % tuple(t_) for t_ in corner_uv]
    lines += ["f %d/%d %d/%d %d/%d" % (a + 1, 3 * i + 1, b + 1, 3 * i + 2, c + 1, 3 * i + 3) for i, (a, b, c) in enumerate(wf)]
    (tmp / "c.obj").write_text("\n".join(lines))
    ms = pymeshlab.MeshSet()
    ms.load_new_mesh(str(tmp / "c.obj"))
    ms.meshing_decimation_quadric_edge_collapse_with_texture(
        targetfacenum=max(8, int(len(wf) * ratio)), qualitythr=QUALITY, extratcoordw=1.0, preserveboundary=True,
        boundaryweight=1.0, optimalplacement=False, preservenormal=True, planarquadric=True)
    m2 = ms.current_mesh()
    nv, nf, wuv = m2.vertex_matrix(), m2.face_matrix(), m2.wedge_tex_coord_matrix()
    if len(nf) == 0:
        return v, idx
    # one output vertex per (position, uv) pair
    key = np.concatenate([nf.reshape(-1, 1).astype(np.float64), np.round(wuv * 4096)], 1)
    uniq, first, out_idx = np.unique(key, axis=0, return_index=True, return_inverse=True)
    out_idx = out_idx.reshape(-1)
    vi = nf.reshape(-1)[first]
    out = np.zeros((len(uniq), 10), np.float32)
    out[:, :3] = nv[vi]
    out[:, 3:5] = wuv[first]
    near = np.empty(len(vi), np.int64)
    for i in range(0, len(vi), 1024):
        d = ((nv[vi[i:i + 1024], None, :] - wpos[None, :, :]) ** 2).sum(-1)
        near[i:i + 1024] = d.argmin(1)
    out[:, 7:10] = wcol[near]
    return out, out_idx.reshape(-1, 3)


def align(buf, n=32):
    while len(buf) % n:
        buf.append(0)


def bsp_node(m, entry):
    start, size, addr = entry["bsp start"], entry["bsp size"], entry["bsp address"]
    m.regions[:] = [(addr, addr + size, start)]  # BSP address windows overlap between BSPs: one at a time
    ptr = struct.unpack_from("<I", m.data, start)[0]
    return ht.Node(m, "ScenarioStructureBSP", m.a2o(ptr))


def player_start(m, lo, hi, chunks):
    """(x, y, z, yaw): first scenario player start inside this BSP's bounds, else the middle of cluster 0."""
    for p in m.find("scnr")[0].node["player starting locations"]:
        x, y, z = p["position"]
        if all(lo[i] - 0.5 <= v <= hi[i] + 0.5 for i, v in enumerate((x, y, z))):
            return (x, y, z + 0.6, p["facing"])
    first = [c for c in chunks if c["cluster"] == chunks[0]["cluster"]]
    a = np.min([c["lo"] for c in first], 0)
    b = np.max([c["hi"] for c in first], 0)
    c = (a + b) / 2
    return (float(c[0]), float(c[1]), float(c[2]), 0.0)


def convert(m, entry, tag_by_id, with_obj=False):
    n = bsp_node(m, entry)
    surf = n["surfaces"]
    tri = np.frombuffer(m.data, dtype="<u2", count=len(surf) * 3, offset=surf[0].off).reshape(-1, 3)
    # materials: flatten lightmap -> material lists
    mats, mat_of_surface = [], np.full(len(surf), -1, np.int32)
    verts = []  # per material: (N,10) float32  x y z u v lu lv r g b (baked lightmap colour)
    lm_imgs = lightmap_images(m, n["lightmaps bitmap"])
    for lm_i, lm in enumerate(n["lightmaps"]):
        for mat in lm["materials"]:
            cnt = mat["rendered vertices count"]
            data = mat["compressed vertices"]
            raw = data.bytes()
            has_lm = len(raw) >= cnt * 40
            if cnt and len(raw) < cnt * 32:
                raise ValueError("vertex data too small")
            if cnt:
                rv = np.frombuffer(raw, dtype=np.dtype([("p", "<f4", 3), ("n", "<u4"), ("b", "<u4"), ("t", "<u4"), ("uv", "<f4", 2)]), count=cnt)
                arr = np.ones((cnt, 10), np.float32)
                arr[:, 0:3] = rv["p"]
                arr[:, 3:5] = rv["uv"]
                if has_lm:
                    lv = np.frombuffer(raw, dtype=np.dtype([("n", "<u4"), ("u", "<i2"), ("v", "<i2")]), count=cnt, offset=cnt * 32)
                    arr[:, 5] = lv["u"] / 32767.0
                    arr[:, 6] = lv["v"] / 32767.0
                    if lm_i < len(lm_imgs) and lm_imgs[lm_i] is not None:
                        arr[:, 7:10] = np.clip(sample(lm_imgs[lm_i], arr[:, 5], arr[:, 6]) * LM_GAIN, 0, 1)
            else:
                arr = np.zeros((0, 10), np.float32)
            first, count = mat["surfaces"], mat["surface count"]
            mat_of_surface[first:first + count] = len(mats)
            shader = mat["shader"]
            bm, kind = base_map(shader)
            mats.append(dict(shader=shader.tag.index if shader else 0xFFFFFFFF, base=0xFFFFFFFF if bm is None else bm, kind=kind, shader_path=shader.path if shader else None,
                             lightmap=lm_i if has_lm else -1, flags=mat["flags"], first=first, count=count))
            verts.append(arr)
    # cluster -> surfaces via subclusters
    cluster_surfaces = []
    owner = np.full(len(surf), -1, np.int32)
    for ci, cl in enumerate(n["clusters"]):
        for sc_ in cl["subclusters"]:
            for si in sc_["surface indices"]:
                s_ = si["index"]
                if 0 <= s_ < len(surf) and owner[s_] < 0:
                    owner[s_] = ci
        for si in cl["surface indices"]:
            s_ = si["index"]
            if 0 <= s_ < len(surf) and owner[s_] < 0:
                owner[s_] = ci
    orphan = int((owner < 0).sum())
    owner[owner < 0] = 0  # unreferenced surfaces fall into cluster 0 (rare; reported)

    cl_count = len(n["clusters"])
    out_verts, out_idx, chunks = [], [], []
    vbase = ibase = 0
    cluster_first = []
    for ci in range(cl_count):
        cluster_first.append(len(chunks))
        sel = np.nonzero(owner == ci)[0]
        if not len(sel):
            continue
        by_mat = {}
        for s_ in sel:
            by_mat.setdefault(int(mat_of_surface[s_]), []).append(s_)
        for mi, ss in sorted(by_mat.items()):
            if mi < 0:
                continue
            mat = mats[mi]
            local = tri[ss]  # indices are relative to the material's vertex array
            used, inv = np.unique(local, return_inverse=True)
            v = verts[mi][used]
            idx = inv.reshape(-1, 3)
            v, idx = decimate(v, idx, RATIO)
            used_v = np.unique(idx)               # drop vertices orphaned by the collapse
            remap = np.zeros(len(v), np.int64)
            remap[used_v] = np.arange(len(used_v))
            v, idx = v[used_v], remap[idx].astype(np.uint16)
            used = v
            if len(used) > 65535:
                raise ValueError("chunk exceeds 16-bit vertex range")
            chunks.append(dict(cluster=ci, material=mi, first_index=ibase, index_count=idx.size, first_vertex=vbase,
                               vertex_count=len(used), lo=v[:, :3].min(0), hi=v[:, :3].max(0)))
            out_verts.append(v)
            out_idx.append(idx.reshape(-1))
            vbase += len(used)
            ibase += idx.size
    V = np.concatenate(out_verts) if out_verts else np.zeros((0, 10), np.float32)
    I = np.concatenate(out_idx) if out_idx else np.zeros(0, np.uint16)

    portals, pverts = [], []
    for p in n["cluster portals"]:
        pv = [v["point"] for v in p["vertices"]]
        portals.append((p["front cluster"], p["back cluster"], len(pverts), len(pv), p["centroid"]))
        pverts.extend(pv)
    cl_portals = {}
    for ci, cl in enumerate(n["clusters"]):
        cl_portals[ci] = [struct.unpack_from("<i", m.data, p.off)[0] for p in cl["portals"]]

    lo = V[:, :3].min(0) if len(V) else np.zeros(3, np.float32)
    hi = V[:, :3].max(0) if len(V) else np.zeros(3, np.float32)
    lmdep = n["lightmaps bitmap"]

    blobs = {}
    b = bytearray()
    for mt in mats:
        b += struct.pack("<IhHIHxx", mt["shader"], mt["lightmap"], mt["flags"], mt["base"], mt["kind"])
    blobs["materials"] = bytes(b)
    b = bytearray()
    for ci, cl in enumerate(n["clusters"]):
        nxt = cluster_first[ci + 1] if ci + 1 < cl_count else len(chunks)
        ps = cl_portals[ci]
        b += struct.pack("<IIIIhhhh8x", cluster_first[ci], nxt - cluster_first[ci], 0, len(ps), cl["sky"], cl["fog"], cl["sound environment"], cl["background sound"])
    blobs["clusters"] = bytes(b)
    b = bytearray()
    for c in chunks:
        b += struct.pack("<HHIIII6f", c["cluster"], c["material"], c["first_index"], c["index_count"], c["first_vertex"], c["vertex_count"], *c["lo"], *c["hi"])
        b += b"\0" * 4
    blobs["chunks"] = bytes(b)
    vb = np.zeros((len(V), 8), np.float32)
    vb[:, :7] = V[:, :7]
    rgb = np.clip(np.rint(V[:, 7:10] * 255), 0, 255).astype(np.uint32)
    argb = np.uint32(0xFF000000) | (rgb[:, 0] << 16) | (rgb[:, 1] << 8) | rgb[:, 2]
    vb[:, 7] = argb.view(np.float32)
    blobs["vertices"] = vb.tobytes()
    blobs["indices"] = I.astype("<u2").tobytes()
    b = bytearray()
    for fr, bk, first, cnt, cen in portals:
        b += struct.pack("<hhII3f4x", fr, bk, first, cnt, *cen)
    blobs["portals"] = bytes(b)
    blobs["portal_verts"] = b"".join(struct.pack("<3f", *p) for p in pverts)

    order = ["materials", "clusters", "chunks", "vertices", "indices", "portals", "portal_verts"]
    counts = [len(mats), cl_count, len(chunks), len(V), len(I), len(portals), len(pverts)]
    hdr_size = 128
    offs, pos = [], hdr_size
    for k in order:
        pos = (pos + 31) & ~31
        offs.append(pos)
        pos += len(blobs[k])
    start = player_start(m, lo, hi, chunks)
    header = b"DCBS" + struct.pack("<I7I6fI7I4f", 2, *counts, *lo, *hi, lmdep.tag.index if lmdep and lmdep.tag else 0xFFFFFFFF, *offs, *start)
    out = bytearray(header)
    out += bytes(hdr_size - len(out))
    for k in order:
        while len(out) < offs[order.index(k)]:
            out.append(0)
        out += blobs[k]
    stats = dict(materials=len(mats), clusters=cl_count, chunks=len(chunks), vertices=len(V), triangles=len(I) // 3,
                 portals=len(portals), orphan_surfaces=orphan, bytes=len(out), lo=[float(x) for x in lo], hi=[float(x) for x in hi],
                 lightmap_bitmap=lmdep.path if lmdep else None, start=[float(x) for x in start], shaders=sorted({mt["shader_path"] for mt in mats if mt["shader_path"]}))
    obj = None
    if with_obj:
        # indices are chunk-local, emit with per-chunk offsets
        base = 1
        lines2 = []
        for c in chunks:
            lines2.append(f"o c{c['cluster']}_m{c['material']}")
            vs = V[c["first_vertex"]:c["first_vertex"] + c["vertex_count"]]
            lines2 += [f"v {x:.3f} {y:.3f} {z:.3f}" for x, y, z in vs[:, :3]]
            ii = I[c["first_index"]:c["first_index"] + c["index_count"]].reshape(-1, 3).astype(np.int64)
            lines2 += [f"f {a + base} {b_ + base} {c_ + base}" for a, b_, c_ in ii]
            base += c["vertex_count"]
        obj = "\n".join(lines2)
    return bytes(out), stats, obj


def main(argv):
    global RATIO, LM_GAIN
    name = argv[argv.index("--map") + 1] if "--map" in argv else "a10"
    RATIO = float(argv[argv.index("--ratio") + 1]) if "--ratio" in argv else RATIO
    LM_GAIN = float(argv[argv.index("--lm-gain") + 1]) if "--lm-gain" in argv else LM_GAIN
    want_obj = "--obj" in argv
    out = ht.ROOT / "assets_build" / name / "bsp"
    out.mkdir(parents=True, exist_ok=True)
    m = ht.load_map(name)
    scn = m.find("scnr")[0].node
    index = {}
    total = 0
    for entry in scn["structure bsps"]:
        dep = entry["structure bsp"]
        short = dep.path.split("\\")[-1]
        if "--bsp" in argv and short != argv[argv.index("--bsp") + 1]:
            continue
        blob, stats, obj = convert(m, entry, m.by_id, want_obj)
        (out / f"{short}.dcb").write_bytes(blob)
        if obj:
            (out / f"{short}.obj").write_text(obj)
        index[short] = dict(tag=dep.id, path=dep.path, **stats)
        total += len(blob)
        print(f"{short:10} tris {stats['triangles']:6} verts {stats['vertices']:6} chunks {stats['chunks']:4} "
              f"clusters {stats['clusters']:3} orphans {stats['orphan_surfaces']:4} {len(blob) / 1048576:.2f} MB")
    (out / "bsp_index.json").write_text(json.dumps(index, indent=1))
    print(f"total {total / 1048576:.2f} MB")


if __name__ == "__main__":
    main(sys.argv[1:])
