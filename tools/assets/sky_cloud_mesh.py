"""Sky cloud meshes with the cover mask in the VERTEX alpha (#453, Halo: DCE DEPARTURE of the sky composite).

OpenCE draws a cloud shader (shader_transparent_chicago, two maps) with map 0, the cover MASK, FIXED on the mesh and only map 1, the PICTURE, sliding under it
(shader_transparent_chicago_preprocessor.c :162-198 for the multiply feed, shader_texture_animation_evaluate for the slide). The one-texture PVR cannot multiply two
maps, so tools/assets/sky_clouds.py baked mask x picture into ONE texture and the port slid both: the mask's cloud walked onto the cloud mesh's open edge (13 of 13 and 25
of 29 vertices lie on the open boundary) and cut the picture in triangles. Here the mask is sampled per VERTEX (alpha, 0..255 in the vertex pad byte of the sky model) on a
fixed grid, the mesh is cut along that grid (conforming: a split point on a shared edge is the same vertex for both triangles), the picture is the plain tile (uv x the shader's
scale, wrapped) and only its uv moves. level.c gsky_load reads PART_SKY_CLOUD (convert_models.py).

Pure functions, host tested (tests/test_sky_cloud_mesh.py).
"""
from __future__ import annotations

import math

GRID = 16   # the mask is sampled every 1 / GRID of its uv; the mesh is cut on the same lines


def mask_alpha(mask, u: float, v: float) -> float:
    """Bilinear alpha 0..1 of `mask` (a 2D list/array of 0..1 rows), uv wrapped (CE maps tile)."""
    h = len(mask)
    w = len(mask[0])
    x = (u - math.floor(u)) * w - 0.5
    y = (v - math.floor(v)) * h - 0.5
    x0 = math.floor(x)
    y0 = math.floor(y)
    fx = x - x0
    fy = y - y0
    x0 %= w
    y0 %= h
    x1 = (x0 + 1) % w
    y1 = (y0 + 1) % h
    top = mask[y0][x0] * (1 - fx) + mask[y0][x1] * fx
    bot = mask[y1][x0] * (1 - fx) + mask[y1][x1] * fx
    return top * (1 - fy) + bot * fy


def _bary(p, a, b, c):
    """Barycentric coordinates of p in the triangle abc (2D), or None for a triangle with no area."""
    d = (b[1] - c[1]) * (a[0] - c[0]) + (c[0] - b[0]) * (a[1] - c[1])
    if abs(d) < 1e-12:
        return None
    l1 = ((b[1] - c[1]) * (p[0] - c[0]) + (c[0] - b[0]) * (p[1] - c[1])) / d
    l2 = ((c[1] - a[1]) * (p[0] - c[0]) + (a[0] - c[0]) * (p[1] - c[1])) / d
    return l1, l2, 1.0 - l1 - l2


def _delaunay(pts):
    """Bowyer-Watson on 2D points -> triangles (i, j, k), counter clockwise; O(n^2), for a few hundred points."""
    n = len(pts)
    lo = [min(p[0] for p in pts), min(p[1] for p in pts)]
    hi = [max(p[0] for p in pts), max(p[1] for p in pts)]
    span = max(hi[0] - lo[0], hi[1] - lo[1], 1e-6) * 20.0
    cx, cy = (lo[0] + hi[0]) / 2, (lo[1] + hi[1]) / 2
    P = list(pts) + [(cx - span, cy - span), (cx + span, cy - span), (cx, cy + span)]

    def circ(t):
        (ax, ay), (bx, by), (cx_, cy_) = P[t[0]], P[t[1]], P[t[2]]
        d = 2 * (ax * (by - cy_) + bx * (cy_ - ay) + cx_ * (ay - by))
        ux = ((ax * ax + ay * ay) * (by - cy_) + (bx * bx + by * by) * (cy_ - ay) + (cx_ * cx_ + cy_ * cy_) * (ay - by)) / d
        uy = ((ax * ax + ay * ay) * (cx_ - bx) + (bx * bx + by * by) * (ax - cx_) + (cx_ * cx_ + cy_ * cy_) * (bx - ax)) / d
        return ux, uy, (ax - ux) ** 2 + (ay - uy) ** 2

    first = (n, n + 1, n + 2)
    live = {first: circ(first)}
    for i in range(n):
        x, y = P[i]
        bad = [t for t, c in live.items() if (x - c[0]) ** 2 + (y - c[1]) ** 2 < c[2] * (1 - 1e-12)]
        edges = {}
        for t in bad:
            for k in range(3):
                e = (t[k], t[(k + 1) % 3])
                edges[e] = edges.get(e, 0) + 1
        for t in bad:
            live.pop(t)
        for (a, b) in edges:
            if (b, a) in edges:
                continue
            area = (P[b][0] - P[a][0]) * (P[i][1] - P[a][1]) - (P[b][1] - P[a][1]) * (P[i][0] - P[a][0])
            if abs(area) < 1e-14:
                continue
            t = (a, b, i) if area > 0 else (b, a, i)
            live[t] = circ(t)
    return [t for t in live if max(t) < n]


def tessellate(verts, tris, grid=GRID, margin=0.25):
    """verts: list of attribute tuples (px, py, pz, u, v, ...rest), tris: list of (i, j, k) -> (verts2, tris2).

    Grid nodes (every 1 / grid of u and v) that lie inside the mesh, at least `margin` of a cell from an original vertex, join the original vertices; the Delaunay
    triangulation of the lot, cut to the mesh (a triangle stays when its centre lies in an original triangle), is the new mesh. Every attribute of a node is the
    barycentric blend of its original triangle. The outline may differ from the original by less than a cell: the cover mask is 0 along the outline (measured on b30 and d40),
    so the cut shows nothing. Each output triangle keeps the winding of the original triangle it lies in."""
    verts = [tuple(v) for v in verts]
    uv = [(v[3], v[4]) for v in verts]
    tri_uv = [(uv[a], uv[b], uv[c]) for a, b, c in tris]
    lo_u = min(p[0] for p in uv)
    hi_u = max(p[0] for p in uv)
    lo_v = min(p[1] for p in uv)
    hi_v = max(p[1] for p in uv)
    new = []
    for iu in range(math.ceil(lo_u * grid), math.floor(hi_u * grid) + 1):
        for iv in range(math.ceil(lo_v * grid), math.floor(hi_v * grid) + 1):
            p = (iu / grid, iv / grid)
            if any((p[0] - q[0]) ** 2 + (p[1] - q[1]) ** 2 < (margin / grid) ** 2 for q in uv):
                continue
            for k, (a, b, c) in enumerate(tri_uv):
                w = _bary(p, a, b, c)
                if w and min(w) > 0.02:
                    ia, ib, ic = tris[k]
                    attr = [w[0] * x + w[1] * y + w[2] * z for x, y, z in zip(verts[ia], verts[ib], verts[ic])]
                    attr[3], attr[4] = p
                    new.append(tuple(attr))
                    break
    allv = verts + new
    pts = [(v[3], v[4]) for v in allv]
    out = []
    for t in _delaunay(pts):
        c = ((pts[t[0]][0] + pts[t[1]][0] + pts[t[2]][0]) / 3, (pts[t[0]][1] + pts[t[1]][1] + pts[t[2]][1]) / 3)
        for a, b, cc in tri_uv:
            w = _bary(c, a, b, cc)
            if w and min(w) >= -1e-9:
                orient = (b[0] - a[0]) * (cc[1] - a[1]) - (b[1] - a[1]) * (cc[0] - a[0])
                out.append(t if orient > 0 else (t[0], t[2], t[1]))   # Delaunay is counter clockwise in (u, v); the original's own winding decides
                break
    return allv, out


def open_boundary(tris):
    """The vertex indices on an edge used by one triangle only."""
    count = {}
    for t in tris:
        for k in range(3):
            e = tuple(sorted((t[k], t[(k + 1) % 3])))
            count[e] = count.get(e, 0) + 1
    out = set()
    for e, n in count.items():
        if n == 1:
            out.update(e)
    return out
