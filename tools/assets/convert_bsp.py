#!/usr/bin/env python3
"""Convert scenario_structure_bsp tags to Dreamcast-ready render chunks ('DCBS').

  python tools/assets/convert_bsp.py [--map a10] [--obj] [--ratio 1] [--lm-gain 1.0] [--no-import]

Output: assets_build/<map>/bsp/<bsp name>.dcb  (+ .obj preview with --obj) and bsp/bsp_index.json

Layout (little endian, every section 32-byte aligned):
  header 128B: 'DCBS', version u32=4 (3: triangles wound front = (b-a)x(c-a) along the surface normal, see orient();
              4: indices are strips, see below), counts: materials, clusters, chunks, vertices, indices, portals, portal_verts (7 x u32),
              bounds min xyz max xyz (6 x f32), lightmap_bitmap_tag_index u32, 7 section offsets u32
              (materials, clusters, chunks, vertices, indices, portals, portal_verts),
              start position xyz f32 + yaw f32 (player start inside this BSP, else centre of cluster 0), reserved
  material 16B : shader_tag_index u32, lightmap_index s16 (index into the lightmap bitmap's data list, -1 none), flags u16,
                 base_bitmap_tag_index u32 (0xFFFFFFFF none), kind u16 (0 opaque, 1 alpha, 2 additive, 3 punch-through, 4 glass),
                 two_sided u16 (1: drawn without back-face culling)
  (tag indices = indices into tagindex.bin, the same ids used by bitmaps.pak / tags.pak / models.pak)
  cluster  32B : first_chunk u32, chunk_count u32, first_portal u32, portal_count u32, sky s16, fog s16, sound_env s16, bg_sound s16, reserved 8
  chunk    48B : cluster u16, material u16, first_index u32, index_count u32, first_vertex u32, vertex_count u32, aabb min/max 6 x f32
  vertex   32B : x y z (f32), u v (f32), lightmap_u lightmap_v (f32; only valid at --ratio 1), argb u32 (the lightmap
                 sampled per vertex = baked lighting, ready for the PVR vertex colour)  -- the PVR 32-byte vertex slot
  Chunks keep Halo's own triangles (as halo-64 does: --ratio < 1 decimates with quadric edge collapse, but MeshLab's collapses
  leave stretched texture slivers) and are lit per vertex, so no lightmap texture or second pass is needed at runtime.
  index    u16 strips, relative to the chunk's first_vertex: per strip its length n then n vertex indices; triangle k of a strip is
           (s[k], s[k+1], s[k+2]), every other one turned round (s[k+1], s[k], s[k+2]) (halo-64 triangle_strips); index_count
           counts every u16 including the lengths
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
import import_3d as i3  # noqa: E402  (hand-decimated chunks from import/3d)

RATIO = 1.0       # fraction of triangles kept per chunk (1: Halo's own triangles, as halo-64; < 1 decimates)
# Keep source room topology. Independent free-boundary collapses open the room
# shell and stretch UVs; submission limits must not change authored geometry.
# Explicit --ratio remains available for asset experiments with locked borders.
BSP_RATIO = {}
FREE_BOUNDARY = set()
PRESERVE_BOUNDARY = True
QUALITY = 0.6     # MeshLab qualitythr: higher rejects collapses that create thin triangles
LM_GAIN = 1.6     # lightmap -> vertex colour gain (--lm-gain)
CAPTURE = None    # optional callable(ci, mi, mat, v, idx) seeing every undecimated chunk (tools/assets/export_3d.py)
OVERRIDE = {}     # (cluster, material) -> callable(v, idx) -> (v, idx): hand-decimated replacement (import/3d, see import_3d.py)


def base_map(shader):
    """Single-pass DC approximation: 0 opaque, 1 alpha, 2 additive, 3 tested, 4 glass."""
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
        # Uniform patches are decals over the body, not opaque rectangles.
        return first("base map"), (1 if n["shader model flags"] & 8 else 0)
    if cls in ("schi", "scex", "sotr"):
        maps = (n["maps 4 stage"] or n["maps 2 stage"]) if cls == "scex" else n["maps"]
        flags = n[{"schi": "shader transparent chicago flags", "scex": "shader transparent chicago extended flags",
                   "sotr": "shader transparent generic flags"}[cls]]
        index = 0
        # Cortana's first stage is a scrolling monochrome noise mask. The
        # second stage contains her actual face/body/hair image. Keep that
        # image and the additive framebuffer blend in our one-pass shader.
        if shader.path.startswith("characters\\cortana\\shaders\\") and len(maps) > 1:
            index = 1
        reflection = n["first map type"] != "2d map"
        if reflection:
            index = 1
        bm = maps[index]["map"].tag.index if index < len(maps) and maps[index]["map"] else None
        blend = n["framebuffer blend function"]
        kind = 3 if flags & 1 else 4 if reflection else 2 if blend in ("add", "alpha multiply add") else 1
        return bm, kind
    if cls == "sgla":
        # A reflection cube cannot be pasted on glass using its surface UVs:
        # its opaque face hides the entire view. Reflection-only glass uses
        # the runtime's low-opacity tint; textured monitor faces keep theirs.
        bm = first("diffuse map", "background tint map")
        return bm, (1 if bm is not None else 4)
    if cls == "swat":
        return first("base map", "reflection map"), 1
    return None, 1


def two_sided(shader):
    """Whether Halo draws the shader without back-face culling (its flags; water and unknown kinds are kept two-sided)."""
    if not shader or not shader.tag:
        return True
    n, cls = shader.tag.node, shader.cls
    if cls == "senv":
        return False
    if cls == "soso":
        return bool(n["shader model flags"] & 2)
    field = {"schi": "shader transparent chicago flags", "scex": "shader transparent chicago extended flags",
             "sotr": "shader transparent generic flags", "sgla": "shader transparent glass flags"}.get(cls)
    return True if field is None else bool(n[field] & 4)


def unpack_normal(packed):
    """Halo compressed vector: x 11 bits, y 11 bits, z 10 bits, signed fixed point."""
    def sx(v, bits):
        v = v.astype(np.int32)
        m = 1 << (bits - 1)
        return ((v ^ m) - m) / float(m - 1)
    return np.stack([sx(packed & 0x7FF, 11), sx((packed >> 11) & 0x7FF, 11), sx((packed >> 22) & 0x3FF, 10)], -1)


def nearest_index(src, dst):
    """For every row of src (N,3) the index of the nearest row of dst (M,3)."""
    near = np.empty(len(src), np.int64)
    for i in range(0, len(src), 1024):
        near[i:i + 1024] = ((src[i:i + 1024, None, :] - dst[None, :, :]) ** 2).sum(-1).argmin(1)
    return near


def orient(pos, idx, nrm, double_weak=False):
    """Wind every triangle so (b-a)x(c-a) points along its corners' summed vertex normals (Halo culls back faces; the runtime does
    the same on the CPU so they never reach the PVR's vertex buffer).  -> (idx, agreeing, flipped, weak): weak = triangles whose
    normals barely say which side is front; with double_weak those are also added wound the other way, so whichever side is
    seen one copy is drawn (a wrong guess would be a hole)."""
    p = pos[idx]
    f = np.cross(p[:, 1] - p[:, 0], p[:, 2] - p[:, 0])
    ref = nrm[idx].sum(1)
    d = (f * ref).sum(1)
    scale = np.linalg.norm(f, axis=1) * np.linalg.norm(ref, axis=1) + 1e-20
    weak = int((np.abs(d) < 0.3 * scale).sum())
    flip = d < 0
    idx = idx.copy()
    idx[flip] = idx[flip][:, [0, 2, 1]]
    if double_weak and weak:
        idx = np.concatenate([idx, idx[np.abs(d) < 0.3 * scale][:, [0, 2, 1]]])
    return idx, int((~flip).sum()), int(flip.sum()), weak


def triangle_strips(triangles):
    """Strips (lists of vertex numbers) drawing these triangles with their winding: triangle k is (s[k], s[k+1], s[k+2]), every
    other one turned round (s[k+1], s[k], s[k+2]).  From halo-64 tools/n64/level.py (CC0): greedy, longest of the three starts."""
    by_edge = {}
    for i, (a, b, c) in enumerate(triangles):
        for edge, third in (((a, b), c), ((b, c), a), ((c, a), b)):
            by_edge.setdefault(edge, []).append((i, third))
    used = [False] * len(triangles)

    def extend(strip, taken):
        while True:
            n = len(strip)
            edge = (strip[n - 2], strip[n - 1]) if (n - 2) % 2 == 0 else (strip[n - 1], strip[n - 2])
            for i, third in by_edge.get(edge, ()):
                if not used[i] and i not in taken:
                    taken.add(i)
                    strip.append(third)
                    break
            else:
                return strip

    out = []
    for i, triangle in enumerate(triangles):
        if used[i]:
            continue
        best = None
        for r in range(3):
            taken = {i}
            strip = extend(list(triangle[r:] + triangle[:r]), taken)
            if best is None or len(strip) > len(best[0]):
                best = (strip, taken)
        for t in best[1]:
            used[t] = True
        out.append(best[0])
    return out


def strip_indices(idx):
    """(T,3) triangles -> flat u16 strip stream [n, s0 .. sn-1, n, ...] and the strip count."""
    strips = triangle_strips([tuple(int(x) for x in t) for t in idx])
    flat = []
    for st in strips:
        flat.append(len(st))
        flat += st
    return np.array(flat, np.uint16), len(strips)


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
        targetfacenum=max(8, int(len(wf) * ratio)), qualitythr=QUALITY, extratcoordw=1.0, preserveboundary=PRESERVE_BOUNDARY,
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


def strip_triangles(stream):
    """The triangles of a chunk's strip stream (strip_indices), with their winding."""
    out, i = [], 0
    while i < len(stream):
        n = int(stream[i])
        st = [int(x) for x in stream[i + 1:i + 1 + n]]
        i += 1 + n
        for k in range(n - 2):
            out.append((st[k], st[k + 1], st[k + 2]) if k % 2 == 0 else (st[k + 1], st[k], st[k + 2]))
    return out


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
    norms = []  # per material: (N,3) vertex normals (winding, orient())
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
                nrm = unpack_normal(rv["n"]).astype(np.float32)
                if has_lm:
                    lv = np.frombuffer(raw, dtype=np.dtype([("n", "<u4"), ("u", "<i2"), ("v", "<i2")]), count=cnt, offset=cnt * 32)
                    arr[:, 5] = lv["u"] / 32767.0
                    arr[:, 6] = lv["v"] / 32767.0
                    if lm_i < len(lm_imgs) and lm_imgs[lm_i] is not None:
                        arr[:, 7:10] = np.clip(sample(lm_imgs[lm_i], arr[:, 5], arr[:, 6]) * LM_GAIN, 0, 1)
            else:
                arr = np.zeros((0, 10), np.float32)
                nrm = np.zeros((0, 3), np.float32)
            first, count = mat["surfaces"], mat["surface count"]
            mat_of_surface[first:first + count] = len(mats)
            shader = mat["shader"]
            bm, kind = base_map(shader)
            mats.append(dict(shader=shader.tag.index if shader else 0xFFFFFFFF, base=0xFFFFFFFF if bm is None else bm, kind=kind, shader_path=shader.path if shader else None,
                             two_sided=two_sided(shader), wind=[0, 0, 0],
                             lightmap=lm_i if has_lm else -1, flags=mat["flags"], first=first, count=count))
            verts.append(arr)
            norms.append(nrm)
    # cluster -> surfaces via subclusters
    cluster_surfaces = []
    owner = np.full(len(surf), -1, np.int32)
    listed_by = {}   # surface -> bit mask of EVERY cluster that lists it (a surface where clusters meet is listed by several)
    for ci, cl in enumerate(n["clusters"]):
        for sc_ in cl["subclusters"]:
            for si in sc_["surface indices"]:
                s_ = si["index"]
                if 0 <= s_ < len(surf):
                    listed_by[s_] = listed_by.get(s_, 0) | (1 << ci)
                    if owner[s_] < 0:
                        owner[s_] = ci
        for si in cl["surface indices"]:
            s_ = si["index"]
            if 0 <= s_ < len(surf):
                listed_by[s_] = listed_by.get(s_, 0) | (1 << ci)
                if owner[s_] < 0:
                    owner[s_] = ci
    orphan = int((owner < 0).sum())
    owner[owner < 0] = 0  # unreferenced surfaces fall into cluster 0 (rare; reported)

    cl_count = len(n["clusters"])
    out_verts, out_idx, chunks = [], [], []
    vbase = ibase = 0
    tri_count = strip_count = 0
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
            vn = norms[mi][used]
            idx = inv.reshape(-1, 3)
            v_in = v
            if CAPTURE:
                CAPTURE(ci, mi, mat, v, idx)
            if (ci, mi) in OVERRIDE:
                v, idx = OVERRIDE[(ci, mi)](v, idx)
            else:
                v, idx = decimate(v, idx, RATIO)
            used_v = np.unique(idx)               # drop vertices orphaned by the collapse
            remap = np.zeros(len(v), np.int64)
            remap[used_v] = np.arange(len(used_v))
            v, idx = v[used_v], remap[idx]
            # winding from the source normals (decimated / imported vertices take their nearest source vertex's)
            vn_out = vn[nearest_index(v[:, :3], v_in[:, :3])]
            idx, *w = orient(v[:, :3], idx, vn_out, not mat["two_sided"])
            mat["wind"] = [a + b for a, b in zip(mat["wind"], w)]
            tri_count += len(idx)
            idx, n_strips = strip_indices(idx)
            strip_count += n_strips
            used = v
            if len(used) > 65535:
                raise ValueError("chunk exceeds 16-bit vertex range")
            owners = 0
            for s_ in ss:
                owners |= listed_by.get(int(s_), 1 << ci)
            chunks.append(dict(cluster=ci, material=mi, first_index=ibase, index_count=idx.size, first_vertex=vbase,
                               vertex_count=len(used), lo=v[:, :3].min(0), hi=v[:, :3].max(0), owners=owners))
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
        good, flipped, weak = mt["wind"]
        if weak > 0.25 * max(1, good + flipped):   # the normals do not say which side is front: leave it unculled
            mt["two_sided"] = True
        b += struct.pack("<IhHIHH", mt["shader"], mt["lightmap"], mt["flags"], mt["base"], mt["kind"], int(mt["two_sided"]))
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
    header = b"DCBS" + struct.pack("<I7I6fI7I4f", 4, *counts, *lo, *hi, lmdep.tag.index if lmdep and lmdep.tag else 0xFFFFFFFF, *offs, *start)
    out = bytearray(header)
    out += bytes(hdr_size - len(out))
    for k in order:
        while len(out) < offs[order.index(k)]:
            out.append(0)
        out += blobs[k]
    chunk_owners = [c["owners"] & 0xFFFFFFFFFFFFFFFF for c in chunks]   # clusters 0..63
    wind = np.sum([mt["wind"] for mt in mats], 0) if mats else np.zeros(3, int)
    stats = dict(chunk_owners=chunk_owners, wound_as_stored=int(wind[0]), wound_flipped=int(wind[1]), wound_weak=int(wind[2]),
                 two_sided_materials=sum(1 for mt in mats if mt["two_sided"]), materials=len(mats), clusters=cl_count, chunks=len(chunks), vertices=len(V), triangles=tri_count, strips=strip_count,
                 strip_vertices=len(I) - strip_count,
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
            for a, b_, c_ in strip_triangles(I[c["first_index"]:c["first_index"] + c["index_count"]]):
                lines2.append(f"f {a + base} {b_ + base} {c_ + base}")
            base += c["vertex_count"]
        obj = "\n".join(lines2)
    return bytes(out), stats, obj


def main(argv):
    global RATIO, LM_GAIN, PRESERVE_BOUNDARY
    name = argv[argv.index("--map") + 1] if "--map" in argv else "a10"
    RATIO = float(argv[argv.index("--ratio") + 1]) if "--ratio" in argv else RATIO
    LM_GAIN = float(argv[argv.index("--lm-gain") + 1]) if "--lm-gain" in argv else LM_GAIN
    want_obj = "--obj" in argv
    out = ht.ROOT / "assets_build" / name / "bsp"
    out.mkdir(parents=True, exist_ok=True)
    m = ht.load_map(name)
    scn = m.find("scnr")[0].node
    index_path = out / "bsp_index.json"
    index = json.loads(index_path.read_text()) if "--bsp" in argv and index_path.exists() else {}   # one BSP rebuilt: keep the rest
    total = 0
    cli_ratio = "--ratio" in argv
    for entry in scn["structure bsps"]:
        dep = entry["structure bsp"]
        short = dep.path.split("\\")[-1]
        if "--bsp" in argv and short != argv[argv.index("--bsp") + 1]:
            continue
        if not cli_ratio:
            RATIO = BSP_RATIO.get(short, 1.0)
        PRESERVE_BOUNDARY = short not in FREE_BOUNDARY
        OVERRIDE.clear()
        if "--no-import" not in argv:
            OVERRIDE.update(i3.bsp_overrides(short))
        blob, stats, obj = convert(m, entry, m.by_id, want_obj)
        (out / f"{short}.dcb").write_bytes(blob)
        # chunk owners (OpenCE-less, after halo-64 tools/n64/level.py surface_homes): a surface where clusters meet is listed by several of
        # them but a chunk only has one home cluster; with the BSP's visibility sets a chunk must be drawn when ANY cluster listing its
        # surfaces is visible, or ground and walls at cluster borders vanish.  'DCOW' | count u32 | count x u64
        owners = stats.pop("chunk_owners")
        (out / f"{short}.dco").write_bytes(b"DCOW" + struct.pack("<I", len(owners)) + b"".join(struct.pack("<Q", o) for o in owners))
        if obj:
            (out / f"{short}.obj").write_text(obj)
        index[short] = dict(tag=dep.id, path=dep.path, **stats)
        total += len(blob)
        print(f"{short:10} tris {stats['triangles']:6} strip verts {stats['strip_vertices']:6} verts {stats['vertices']:6} chunks {stats['chunks']:4} "
              f"clusters {stats['clusters']:3} orphans {stats['orphan_surfaces']:4} {len(blob) / 1048576:.2f} MB  "
              f"wind kept {stats['wound_as_stored']} flipped {stats['wound_flipped']} weak {stats['wound_weak']} two-sided mats {stats['two_sided_materials']}")
    (out / "bsp_index.json").write_text(json.dumps(index, indent=1))
    print(f"total {total / 1048576:.2f} MB")


if __name__ == "__main__":
    main(sys.argv[1:])
