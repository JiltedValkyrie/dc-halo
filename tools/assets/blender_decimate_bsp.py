"""Decimate the Forerunner metal chunks of one level BSP for import/3d (runs INSIDE Blender; export_3d.py writes its input).

  Blender MCP:  MAP, BSP, MODE = "b30", "b30a", "export"
                exec(open(r"<repo>/tools/assets/blender_decimate_bsp.py", encoding="utf-8").read())
  optional globals: RATIO (0.5 of metal tris), MAXERR (0.25 wu), SLIVER (0.02 wu^2); MODE "preview" leaves the result in
  collection dcdec_<bsp> and writes nothing, "export" also writes import/3d/<map>/level/<bsp>/<bsp>.obj (metal chunks only).

Whole BSP is one triangle mesh (welded); each face keeps its chunk and per-corner UV. Quadric-error half-edge collapse:
the surviving vertex keeps its original position; a moved face gets its new corner UV from its own affine texture map
(UV seams weighted in the quadric, so seam lines stay straight). That extension must land on a removed face's UV at the
kept vertex (same affine chart, tiling wrap allowed), so texture placement does not change, except where the removed
faces are slivers under SLIVER wu^2. Rules:
- verts touching a non-metal chunk, an open or a non-manifold edge never move (terrain / outline unchanged, no cracks);
- a "line" edge (chunk border) may only be collapsed along itself, from a vertex with exactly 2 line edges;
- a vertex with 0 line edges may collapse along any edge; others are fixed;
- link condition + no face flip; stop at RATIO of metal tris or when the error (wu) passes MAXERR.
Non-metal chunks are untouched and not exported. Halo maps texture every strip/panel on its own, so most metal vertices
sit on a UV or material border; expect 5-15% fewer metal tris, not 50% (2026-10-20 run: a30, b30, b40).
"""
import collections
import heapq
import os
import re
from pathlib import Path

import bpy
import numpy as np

RATIO = globals().get("RATIO", 0.5)
MAXERR = globals().get("MAXERR", 0.25)
SLIVER = globals().get("SLIVER", 0.02)   # removed faces under this area (wu^2) may shift texture
MODE = globals().get("MODE", "preview")
# the dc-halo checkout: DC_HALO_ROOT, else two folders up from this file (Blender --python sets __file__; an exec() over MCP passes it or sets DC_HALO_ROOT)
ROOT = Path(os.environ.get("DC_HALO_ROOT") or Path(globals().get("__file__") or os.sys.exit("set DC_HALO_ROOT to the dc-halo checkout")).resolve().parents[2])
SRC = ROOT / "export" / "3d" / MAP / "level" / BSP / f"{BSP}.obj"
DST = ROOT / "import" / "3d" / MAP / "level" / BSP / f"{BSP}.obj"
METAL = re.compile(r"metal|tubes|panels|strips|plate|bridgeramp", re.I)
SKIP = re.compile(r"light|alpha|ground|cliff|beach|wave|river|snow|glass|water", re.I)
COLL = f"dcdec_{BSP}"
WELD = 1e-3
LINE_W = 10.0
SEAM_W = 1.0
UV_TOL = 0.5 / 256   # half a texel of a 256 texture; tiling wrap allowed


def load():
    old = bpy.data.collections.get(COLL)
    if old:
        for ob in list(old.objects):
            me = ob.data
            bpy.data.objects.remove(ob, do_unlink=True)
            if me and me.users == 0:
                bpy.data.meshes.remove(me)
        bpy.data.collections.remove(old)
    coll = bpy.data.collections.new(COLL)
    bpy.context.scene.collection.children.link(coll)
    before = set(bpy.data.objects)
    bpy.ops.object.select_all(action='DESELECT')
    bpy.ops.wm.obj_import(filepath=str(SRC), forward_axis='NEGATIVE_Z', up_axis='Y', use_split_objects=True)
    new = [o for o in bpy.data.objects if o not in before and o.type == 'MESH']
    for o in new:
        for c in list(o.users_collection):
            c.objects.unlink(o)
        coll.objects.link(o)
    return new


def is_metal(ob):
    mat = ob.active_material.name if ob.active_material else ""
    return bool(METAL.search(mat)) and not SKIP.search(mat)


def build(objs):
    """-> P (n,3) welded positions, faces [[a,b,c]], fuv [[uv,uv,uv]], fch [chunk]; fan-triangulated."""
    key, P, faces, fuv, fch = {}, [], [], [], []
    for ci, ob in enumerate(objs):
        me = ob.data
        uvd = me.uv_layers.active.data if me.uv_layers.active else None
        remap = []
        for v in me.vertices:
            k = (round(v.co.x / WELD), round(v.co.y / WELD), round(v.co.z / WELD))
            if k not in key:
                key[k] = len(P)
                P.append(tuple(v.co))
            remap.append(key[k])
        for p in me.polygons:
            vs = [remap[i] for i in p.vertices]
            uv = [tuple(uvd[li].uv) if uvd else (0.0, 0.0) for li in p.loop_indices]
            for j in range(1, len(vs) - 1):
                tri = [vs[0], vs[j], vs[j + 1]]
                if len(set(tri)) == 3:
                    faces.append(tri)
                    fuv.append([uv[0], uv[j], uv[j + 1]])
                    fch.append(ci)
    return np.array(P, np.float64), faces, fuv, fch


def normal(P, f):
    a, b, c = P[f[0]], P[f[1]], P[f[2]]
    n = np.cross(b - a, c - a)
    ln = np.linalg.norm(n)
    return n / ln if ln > 1e-12 else None, ln


def decimate(P, faces, fuv, fch, metal):
    n = len(P)
    alive = [True] * len(faces)
    vf = [set() for _ in range(n)]
    for fi, f in enumerate(faces):
        for v in f:
            vf[v].add(fi)
    locked = np.zeros(n, bool)

    def edge_faces(a, b):
        return [fi for fi in vf[a] if b in faces[fi]]

    def corner_uv(fi, v):
        return fuv[fi][faces[fi].index(v)]

    def is_seam(a, b):
        fs = edge_faces(a, b)
        if len(fs) != 2:
            return False
        f0, f1 = fs
        return fch[f0] == fch[f1] and any(abs(corner_uv(f0, v)[0] - corner_uv(f1, v)[0]) > 1e-5 or abs(corner_uv(f0, v)[1] - corner_uv(f1, v)[1]) > 1e-5
                   for v in (a, b))

    def is_line(a, b):
        fs = edge_faces(a, b)
        return len(fs) != 2 or fch[fs[0]] != fch[fs[1]]

    def nbrs(v):
        return {w for fi in vf[v] for w in faces[fi] if w != v}

    for fi, f in enumerate(faces):
        if not metal[fch[fi]]:
            locked[f] = True
    for v in range(n):
        if not locked[v] and any(len(edge_faces(v, w)) != 2 for w in nbrs(v)):
            locked[v] = True

    Q = np.zeros((n, 4, 4))
    for fi, f in enumerate(faces):
        nn, _ = normal(P, f)
        if nn is None:
            continue
        p = np.append(nn, -nn.dot(P[f[0]]))
        K = np.outer(p, p)
        for v in f:
            Q[v] += K
    for fi, f in enumerate(faces):            # line edges: plane through the edge, perpendicular to the face
        nn, _ = normal(P, f)
        if nn is None:
            continue
        for j in range(3):
            a, b = f[j], f[(j + 1) % 3]
            w = LINE_W if a < b and is_line(a, b) else SEAM_W if a < b and is_seam(a, b) else 0.0
            if w:
                d = P[b] - P[a]
                m = np.cross(d, nn)
                lm = np.linalg.norm(m)
                if lm < 1e-12:
                    continue
                m /= lm
                p = np.append(m, -m.dot(P[a]))
                K = w * np.outer(p, p)
                Q[a] += K
                Q[b] += K

    def extend_uv(fi, u, p):
        """UV at p from face fi's own affine texture map (u = the corner that moves)."""
        f, uv = faces[fi], fuv[fi]
        a, b, c = P[f[0]], P[f[1]], P[f[2]]
        e1, e2, d = b - a, c - a, p - a
        d11, d12, d22 = e1 @ e1, e1 @ e2, e2 @ e2
        den = d11 * d22 - d12 * d12
        if abs(den) < 1e-18:
            return uv[f.index(u)]
        s1 = ((d @ e1) * d22 - (d @ e2) * d12) / den
        s2 = ((d @ e2) * d11 - (d @ e1) * d12) / den
        return (uv[0][0] + s1 * (uv[1][0] - uv[0][0]) + s2 * (uv[2][0] - uv[0][0]),
                uv[0][1] + s1 * (uv[1][1] - uv[0][1]) + s2 * (uv[2][1] - uv[0][1]))

    def same_uv(a, b):
        du, dv = a[0] - b[0], a[1] - b[1]
        return abs(du - round(du)) < UV_TOL and abs(dv - round(dv)) < UV_TOL

    def line_edges(v):
        return [w for w in nbrs(v) if is_line(v, w)]

    def cost(u, v):
        if locked[u]:
            return None
        le = line_edges(u)
        if le and (len(le) != 2 or v not in le):
            return None
        q = Q[u] + Q[v]
        h = np.append(P[v], 1.0)
        return max(h @ q @ h, 0.0)

    ver = [0] * n
    heap = []

    def push(v):
        for w in nbrs(v):
            for a, b in ((v, w), (w, v)):
                c = cost(a, b)
                if c is not None:
                    heapq.heappush(heap, (c, a, b, ver[a], ver[b]))

    for v in range(n):
        if not locked[v]:
            push(v)
    tmetal = sum(1 for fi in range(len(faces)) if metal[fch[fi]])
    target = int(tmetal * RATIO)
    cur = tmetal
    lim = MAXERR * MAXERR
    while heap and cur > target:
        c, u, v, vu, vv = heapq.heappop(heap)
        if vu != ver[u] or vv != ver[v] or locked[u]:
            continue
        if c > lim:
            STATS['stop_cost'] = float(c)
            break
        shared = edge_faces(u, v)
        if len(shared) != 2:
            STATS['shared'] += 1
            continue
        opp = {w for fi in shared for w in faces[fi] if w not in (u, v)}
        if nbrs(u) & nbrs(v) != opp:
            STATS['link'] += 1
            continue
        le = line_edges(u)
        if le and (len(le) != 2 or v not in le):
            continue
        ok = True
        moved = [fi for fi in vf[u] if fi not in shared]
        side_uv = {}
        targets = [corner_uv(fi, v) for fi in shared]
        sliver = sum(normal(P, faces[fi])[1] * 0.5 for fi in shared) < SLIVER
        for fi in moved:
            side_uv[fi] = extend_uv(fi, u, P[v])
            if not sliver and not any(same_uv(side_uv[fi], t) for t in targets):
                STATS['uv'] += 1
                ok = False
                break
            n0, _ = normal(P, faces[fi])
            nf = [v if w == u else w for w in faces[fi]]
            n1, a1 = normal(P, nf)
            if n0 is None or n1 is None or n0.dot(n1) < 0.5:
                ok = False
                break
        if not ok:
            STATS['reject'] += 1
            continue
        for fi in shared:
            alive[fi] = False
            for w in faces[fi]:
                vf[w].discard(fi)
        for fi in moved:
            j = faces[fi].index(u)
            faces[fi][j] = v
            fuv[fi][j] = side_uv[fi]
            vf[v].add(fi)
        vf[u].clear()
        locked[u] = True
        Q[v] += Q[u]
        cur -= 2
        STATS['done'] += 1
        ver[v] += 1
        for w in nbrs(v):
            ver[w] += 1
        push(v)
        for w in nbrs(v):
            push(w)
    return alive, tmetal, cur


def write_back(objs, P, faces, fuv, fch, alive, todo):
    for ci in todo:
        idx, co, polys, uvs = {}, [], [], []
        for fi, f in enumerate(faces):
            if not alive[fi] or fch[fi] != ci:
                continue
            poly = []
            for v, uv in zip(f, fuv[fi]):
                if v not in idx:
                    idx[v] = len(co)
                    co.append(tuple(P[v]))
                poly.append(idx[v])
                uvs.append(uv)
            polys.append(poly)
        me = objs[ci].data
        mats = list(me.materials)
        me.clear_geometry()
        me.from_pydata(co, [], polys)
        uvl = me.uv_layers.new(name="UVMap")
        for i, u in enumerate(uvs):
            uvl.data[i].uv = u
        for m in mats:
            me.materials.append(m)
        me.update()
        objs[ci]["dcdec"] = 1


STATS = collections.Counter()
objs = load()
metal = [is_metal(o) for o in objs]
todo = [i for i, m in enumerate(metal) if m]
P, faces, fuv, fch = build(objs)
total = len(faces)
alive, t0, t1 = decimate(P, faces, fuv, fch, metal)
write_back(objs, P, faces, fuv, fch, alive, todo)
if MODE == "export":
    DST.parent.mkdir(parents=True, exist_ok=True)
    bpy.ops.object.select_all(action='DESELECT')
    for i in todo:
        objs[i].select_set(True)
    bpy.ops.wm.obj_export(filepath=str(DST), forward_axis='NEGATIVE_Z', up_axis='Y', export_selected_objects=True,
                          export_uv=True, export_normals=False, export_materials=True, apply_modifiers=True)
result = {"stats": dict(STATS), "bsp": BSP, "metal_before": t0, "metal_after": t1, "bsp_before": total, "bsp_after": total - t0 + t1,
          "chunks": len(todo), "maxverts": max([len(objs[i].data.vertices) for i in todo] or [0])}
