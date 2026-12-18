"""Far meshes cut at bake time from a model's own near mesh (the game data on the user's disc).

The repo holds only the cut's settings. Every vertex of a cut is a vertex of the near mesh it was
cut from, and the same near mesh and settings always give the same cut.

  cut(parts, spec) -> per part (rows, triangles), report

parts: the near mesh, one dict per part (one shader each):
  positions (n, 3) float, uvs (n, 2) float, normals (n, 3) float (unit),
  triangles (m, 3) int, bones (n,) int (the vertex's first node), blended (n,) bool (skinned to two
  nodes: such a vertex never moves, so a joint bends as the near mesh's).
spec: ratio (share of the near triangles to keep), maxerr (quadric stop, world units), and the
  optional decimate limits uv_tol, sliver, collapse_area_tol, piece_floor, piece_min.

Steps: weld every part by position into one mesh, so a cut opens no crack between parts; the
quadric half-edge collapse of blender_sealed_qem.decimate (plain numpy, no Blender: a vertex
collapses only into a vertex of its own bone, the kept vertex keeps its place); each corner snapped
back to a near vertex row; then every hole the cut leaves is closed over its own vertices (an ear
fill), except an opening the near mesh has too (a sleeve, a neck seam): a loop whose vertices all
lie on the near mesh's own open edges stays open.

rows index the part's near vertices (the cut keeps their position, UV, normal and skin);
triangles index rows.
"""
from __future__ import annotations

import collections

import numpy as np

import blender_sealed_qem as sq

WELD = 1e-4            # world units: positions this close are one vertex
UV_TOL = 0.5 / 256     # decimate's default: a moved corner keeps its UV within half a texel
SLIVER = 1e-4          # world units squared: a thinner triangle may lose its UV match


def weld(positions):
    """-> per row its welded vertex, and the welded positions (first row's)."""
    keys = np.round(np.asarray(positions, np.float64) / WELD).astype(np.int64)
    _, first, inverse = np.unique(keys, axis=0, return_index=True, return_inverse=True)
    order = np.argsort(first)
    rank = np.empty_like(order)
    rank[order] = np.arange(len(order))
    return rank[inverse.reshape(-1)], np.asarray(positions, np.float64)[first[order]]


def open_edges(faces, alive=None):
    """Undirected edges used by exactly one live face."""
    count = collections.Counter()
    for fi, f in enumerate(faces):
        if alive is not None and not alive[fi]:
            continue
        for j in range(3):
            count[frozenset((f[j], f[(j + 1) % 3]))] += 1
    return {e for e, n in count.items() if n == 1}


def hole_loops(faces, alive):
    """Each hole of the live faces as a vertex loop, in hole direction (against its rim faces).
    A vertex where two loops touch is split so each loop is simple."""
    face_of_edge = {}
    for fi, f in enumerate(faces):
        if alive[fi]:
            for j in range(3):
                face_of_edge[(f[j], f[(j + 1) % 3])] = fi
    out_edges = collections.defaultdict(list)
    for e in open_edges(faces, alive):
        a, b = tuple(e)
        start, end = (a, b) if (a, b) in face_of_edge else (b, a)
        out_edges[end].append(start)
    for v in out_edges:
        out_edges[v].sort()
    loops = []
    for start in sorted(out_edges):
        while out_edges[start]:
            path = [start]
            cur = start
            while True:
                nxt = out_edges[cur].pop()
                if nxt == start:
                    loops.append(path)
                    break
                if nxt in path:
                    k = path.index(nxt)
                    loops.append(path[k:])
                    path = path[:k + 1]
                    cur = nxt
                    continue
                path.append(nxt)
                cur = nxt
                if not out_edges[cur]:
                    break
    return [lp for lp in loops if len(lp) >= 3]


def _area2(a, b, c):
    return (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0])


def _inside(p, a, b, c):
    return _area2(a, b, p) > 0 and _area2(b, c, p) > 0 and _area2(c, a, p) > 0


def _loop_frame(P, loop):
    """Two axes of the loop's best-fit plane (Newell normal), None for a flat-zero loop."""
    newell = np.zeros(3)
    for i, v in enumerate(loop):
        a, b = P[v], P[loop[(i + 1) % len(loop)]]
        newell += ((a[1] - b[1]) * (a[2] + b[2]), (a[2] - b[2]) * (a[0] + b[0]),
                   (a[0] - b[0]) * (a[1] + b[1]))
    length = np.linalg.norm(newell)
    if length < 1e-12:
        return None
    n = newell / length
    helper = np.array([1.0, 0.0, 0.0]) if abs(n[0]) < 0.9 else np.array([0.0, 1.0, 0.0])
    u = np.cross(n, helper)
    u /= np.linalg.norm(u)
    return u, np.cross(n, u)


def ear_fill(P, loop, edge_taken):
    """Triangles closing one hole loop over its own vertices, wound as the loop. An ear is never
    closed along an edge that already has two faces (edge_taken). -> triangles, corners left."""
    frame = _loop_frame(P, loop)
    if frame is None:
        return [], loop
    u, w = frame
    flat = {v: (float(P[v] @ u), float(P[v] @ w)) for v in loop}
    poly = list(loop)
    tris = []
    while len(poly) > 3:
        best = None
        for i in range(len(poly)):
            a, b, c = poly[i - 1], poly[i], poly[(i + 1) % len(poly)]
            area = _area2(flat[a], flat[b], flat[c])
            if area <= 0 or edge_taken(a, c):
                continue
            if any(_inside(flat[p], flat[a], flat[b], flat[c]) for p in poly if p not in (a, b, c)):
                continue
            sides = sum(float(np.sum((P[x] - P[y]) ** 2)) for x, y in ((a, b), (b, c), (c, a)))
            quality = area / sides
            if best is None or quality > best[0]:
                best = (quality, i)
        if best is None:
            return tris, poly
        i = best[1]
        tris.append((poly[i - 1], poly[i], poly[(i + 1) % len(poly)]))
        poly.pop(i)
    a, b, c = poly
    if edge_taken(a, b) or edge_taken(b, c) or edge_taken(c, a):
        return tris, poly
    tris.append((a, b, c))
    return tris, []


class _Mesh:
    """The welded near mesh of all parts, with each corner's source row."""

    def __init__(self, parts):
        offsets = np.cumsum([0] + [len(p["positions"]) for p in parts])
        allpos = np.concatenate([np.asarray(p["positions"], np.float64) for p in parts])
        self.welded, self.P = weld(allpos)
        self.offsets = offsets
        self.parts = parts
        self.faces, self.fuv, self.fpart, self.fnrm = [], [], [], []
        for pi, p in enumerate(parts):
            uv = np.asarray(p["uvs"], np.float64)
            nrm = np.asarray(p["normals"], np.float64)
            for t in np.asarray(p["triangles"], np.int64).reshape(-1, 3):
                face = [int(self.welded[offsets[pi] + r]) for r in t]
                if len(set(face)) < 3:
                    continue
                self.faces.append(face)
                self.fuv.append([tuple(uv[r]) for r in t])
                self.fnrm.append([tuple(nrm[r]) for r in t])
                self.fpart.append(pi)
        self.rows_at = collections.defaultdict(list)   # (welded vertex, part) -> part rows
        for pi, p in enumerate(parts):
            for r in range(len(p["positions"])):
                self.rows_at[(int(self.welded[offsets[pi] + r]), pi)].append(r)

    def groups(self):
        """Per welded vertex its bone, and the vertices that never move (skinned to two nodes)."""
        bone = np.zeros(len(self.P), np.int64)
        fixed = set()
        for pi, p in enumerate(self.parts):
            ids = self.welded[self.offsets[pi]:self.offsets[pi + 1]]
            bone[ids] = np.asarray(p["bones"], np.int64)
            fixed.update(int(v) for v, b in zip(ids, np.asarray(p["blended"], bool)) if b)
        return bone.tolist(), fixed

    def row_of(self, v, part, uv, nrm):
        """The part's near row at welded vertex v nearest the corner's UV and normal, or None."""
        best, best_d = None, None
        for r in self.rows_at.get((v, part), ()):
            ruv = self.parts[part]["uvs"][r]
            rn = self.parts[part]["normals"][r]
            d = abs(ruv[0] - uv[0]) + abs(ruv[1] - uv[1]) + 0.01 * (1.0 - float(np.dot(rn, nrm)))
            if best_d is None or d < best_d:
                best, best_d = r, d
        return best


def _decimate(mesh, spec):
    """blender_sealed_qem.sealed_cut without its camera hole pass (that one needs Blender):
    decimate, then snap each corner back onto a near corner."""
    faces = [list(f) for f in mesh.faces]
    fuv = [list(u) for u in mesh.fuv]
    fnrm = [list(n) for n in mesh.fnrm]
    bone, fixed = mesh.groups()
    limits = {key: spec[name] for key, name in (("area_tol", "collapse_area_tol"),
                                                ("piece_floor", "piece_floor"),
                                                ("piece_min", "piece_min")) if name in spec}
    stats = collections.Counter()
    cutp = [True] * len(mesh.parts)
    alive, _, _ = sq.decimate(mesh.P, faces, fuv, mesh.fpart, fnrm, cutp, spec["ratio"],
                              spec["maxerr"], spec.get("sliver", SLIVER),
                              spec.get("uv_tol", UV_TOL), stats, fixed=fixed, vgroup=bone,
                              **limits)
    src = sq.source_corners(mesh.faces, mesh.fuv, mesh.fpart, mesh.fnrm)
    sq.snap_corners(faces, fuv, mesh.fpart, fnrm, alive, src, stats=stats)
    return faces, fuv, fnrm, alive


def _fill_part(mesh, loop, faces, alive):
    """The part a fill takes: the commonest part of the loop's rim faces."""
    on_loop = set(loop)
    rim = collections.Counter(mesh.fpart[fi] for fi, f in enumerate(faces)
                              if alive[fi] and sum(v in on_loop for v in f) >= 2)
    return min(rim, key=lambda p: (-rim[p], p))


def cut(parts, spec):
    """The far cut of a near mesh. -> [(rows, triangles)] per part, report (see the module doc)."""
    mesh = _Mesh(parts)
    faces, fuv, fnrm, alive = _decimate(mesh, spec)
    near_open = {v for e in open_edges(mesh.faces) for v in e}
    out = [[] for _ in parts]   # per part: triangles as near rows
    corner_row = {}             # (welded vertex, part) -> a row a live face uses there
    for fi, f in enumerate(faces):
        if not alive[fi]:
            continue
        pi = mesh.fpart[fi]
        rows = []
        for j, v in enumerate(f):
            r = mesh.row_of(v, pi, fuv[fi][j], fnrm[fi][j])
            rows.append(r)
            corner_row.setdefault((v, pi), r)
        out[pi].append(tuple(rows))
    edge_faces = collections.Counter()
    for fi, f in enumerate(faces):
        if alive[fi]:
            for j in range(3):
                edge_faces[frozenset((f[j], f[(j + 1) % 3]))] += 1

    def edge_taken(a, b):
        return edge_faces[frozenset((a, b))] >= 2

    loops = hole_loops(faces, alive)
    filled = kept_open = left = 0
    for loop in loops:
        if all(v in near_open for v in loop):
            kept_open += 1
            continue
        tris, rest = ear_fill(mesh.P, loop, edge_taken)
        left += len(rest)
        pi = _fill_part(mesh, loop, faces, alive)
        for t in tris:
            rows = [corner_row.get((v, pi)) for v in t]
            if None in rows:
                left += 1
                continue
            out[pi].append(tuple(rows))
            for j in range(3):
                edge_faces[frozenset((t[j], t[(j + 1) % 3]))] += 1
            filled += 1
    result = []
    for tris in out:
        used = sorted({r for t in tris for r in t})
        index = {r: k for k, r in enumerate(used)}
        result.append((np.array(used, np.int64),
                       np.array([[index[r] for r in t] for t in tris], np.int64).reshape(-1, 3)))
    cut_faces = [f for fi, f in enumerate(faces) if alive[fi]]
    report = dict(near_tris=len(mesh.faces), near_welded=len(mesh.P), cut_tris=len(cut_faces),
                  fill_tris=filled, loops=len(loops), loops_kept_open=kept_open,
                  corners_unfilled=left, rows=sum(len(r) for r, _ in result),
                  welded=len({v for f in cut_faces for v in f}))
    return result, report
