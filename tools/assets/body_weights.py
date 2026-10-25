"""Approved Cortana hips / bob tips, separate from the existing chest pad byte.

PART_BODY_MOTION (0x2000), part +36: model-relative offset to sparse channel.
Channel = count u16, sorted local vertex indices u16[count], weights u8[count].
Byte 0 = fixed; 1..127 = hip weight; 129..255 = hair weight (low 7 bits).
Only weighted vertices consume a weight byte; indices cost two bytes each.
Only parts with nonzero weights have a channel. The old vertices are untouched.
Topology identifies the isolated bob shell in every H2 tier: head-owned, spans
both cheeks, reaches the crown, and has no connection to neck/body/face.
The mask is computed from geometry, not a blanket head-bone weight.
"""
from __future__ import annotations
import numpy as np

VERSION = 2
PART_BODY_MOTION = 0x2000
HAIR = 128
HEAD_HEIGHT = 0.02881
HAIR_LIMIT = HEAD_HEIGHT * 0.08  # same fraction as BODY_HAIR_CAP
FACE_CLEARANCE = HEAD_HEIGHT * 0.02
# Model faces +x; y is left/right. The measured hip band is pelvis-owned only.
HIP_Z_LO, HIP_Z_HI = 0.086, 0.1055
# The lowest band of the pelvis region skins to the thigh bones: a fraction of the
# pelvis weight, rear only, faded out before the leg.
LOWER_PEAK = 0.40
LOWER_Z_LO, LOWER_Z_FULL, LOWER_Z_HOLD, LOWER_Z_HI = 0.080, 0.090, 0.096, 0.104


def smooth(x, lo, hi):
    t = np.clip((np.asarray(x) - lo) / (hi - lo), 0, 1)
    return t * t * (3 - 2 * t)


def hair_island(pos, nodes, triangles):
    p = np.asarray(pos, float)
    parent = np.arange(len(p))
    def find(i):
        while parent[i] != i:
            parent[i] = parent[parent[i]]
            i = parent[i]
        return i
    def join(a, b):
        parent[find(a)] = find(b)
    # Weld geometry seams for classification only; never edit actual vertices.
    seen = {}
    for i, v in enumerate(p):
        key = tuple(np.round(v, 7))
        if key in seen:
            join(i, seen[key])
        else:
            seen[key] = i
    for a, b, c in np.asarray(triangles).reshape(-1, 3):
        join(a, b); join(a, c)
    groups = {}
    for i in range(len(p)):
        groups.setdefault(find(i), []).append(i)
    selected = []
    for ids in groups.values():
        q = p[ids]
        if (len(ids) >= 50 and q[:, 2].min() > 0.15 and q[:, 2].min() < 0.156
            and q[:, 2].max() > 0.175 and q[:, 1].min() < -0.008
            and q[:, 1].max() > 0.008 and np.isin(nodes[ids], (12, 26, 27, 28, 29)).all()):
            selected.append(ids)
    result = np.zeros(len(p), bool)
    if len(selected) == 1:  # unknown/ambiguous mesh fails closed, never paint face
        result[selected[0]] = True
    return result


def mesh_distance(points, triangles):
    """Exact point-to-triangle distances, including edges; build-time NumPy only."""
    tri = np.asarray(triangles, float).reshape(-1, 3, 3)
    if not len(tri):
        return np.full(len(points), np.inf)
    a, b, c = tri[:, 0], tri[:, 1], tri[:, 2]
    ab, ac = b - a, c - a
    normal = np.cross(ab, ac)
    n2 = np.einsum('ij,ij->i', normal, normal)
    result = []
    for point in points:
        distance2 = np.full(len(tri), np.inf)
        for start, edge in ((a, ab), (a, ac), (b, c-b)):
            e2 = np.einsum('ij,ij->i', edge, edge)
            t = np.clip(np.einsum('ij,ij->i', point-start, edge) / np.maximum(e2, 1e-30), 0, 1)
            delta = point - (start + t[:, None]*edge)
            distance2 = np.minimum(distance2, np.einsum('ij,ij->i', delta, delta))
        d = np.einsum('ij,ij->i', point-a, normal)
        projected = point - (d / np.maximum(n2, 1e-30))[:, None]*normal
        inside = n2 > 1e-24
        for start, end in ((a,b),(b,c),(c,a)):
            inside &= np.einsum('ij,ij->i', np.cross(end-start, projected-start),normal) >= -1e-20
        distance2 = np.where(inside, np.minimum(distance2, d*d/np.maximum(n2,1e-30)), distance2)
        result.append(np.sqrt(distance2.min()))
    return np.asarray(result)


def weights(pos, nodes, triangles):
    p, n = np.asarray(pos, float), np.asarray(nodes)
    z = p[:, 2]
    hip = (n == 0) * smooth(z, HIP_Z_LO, 0.095) * (1 - smooth(z, 0.095, HIP_Z_HI))
    hip *= (1 - smooth(p[:, 0], -0.014, -0.004)) * smooth(np.abs(p[:, 1]), 0.0005, 0.004)
    # Blend across three mesh rings at the pelvis/thigh ownership join. Weld
    # geometric duplicates for the mask, so a UV seam cannot get two weights.
    key = [tuple(np.round(v,7)) for v in p]
    adjacency = {k:set() for k in key}
    for a,b,c in np.asarray(triangles).reshape(-1,3):
        for u,v in ((a,b),(b,c),(c,a)):
            adjacency[key[u]].add(key[v]); adjacency[key[v]].add(key[u])
    distance = {key[i]:0 for i in range(len(p)) if n[i] != 0}
    frontier = set(distance)
    for ring in range(1,4):
        follow = set()
        for k in frontier:
            for neighbor in adjacency[k]:
                if neighbor not in distance: distance[neighbor]=ring; follow.add(neighbor)
        frontier=follow
    hip *= smooth(np.array([distance.get(k,3) for k in key]),0,3)
    for side in (p[:,1]>=0,p[:,1]<0):
        peak = hip[side].max() if side.any() else 0
        if peak>0: hip[side]/=peak
    lower = ((n == 1) | (n == 2)).astype(np.float64)
    lower *= smooth(z, LOWER_Z_LO, LOWER_Z_FULL) * (1.0 - smooth(z, LOWER_Z_HOLD, LOWER_Z_HI))
    lower *= (1.0 - smooth(p[:, 0], -0.016, -0.009))
    lower *= smooth(np.abs(p[:, 1]), 0.003, 0.008)
    hip = np.maximum(hip, lower * LOWER_PEAK)
    out = np.rint(127 * hip).astype(np.uint8)
    hair = hair_island(p, n, triangles)
    if hair.any():
        lo, hi = p[hair, 2].min(), p[hair, 2].max()
        tip = 1 - smooth(z, lo, lo + 0.35 * (hi - lo))
        tip *= smooth(np.abs(p[:, 1]), 0.005, 0.0075)
        # The facing-away plane: hair moves only laterally OUT from the head.
        # Exclude the face/neck proximity using nearest non-hair geometry.
        tri = np.asarray(triangles).reshape(-1,3)
        face_tri = p[tri[(~hair[tri]).all(1) & (p[tri,2].max(1) > 0.145)]]
        for i in np.flatnonzero(hair & (tip > 0)):
            side = 1 if p[i, 1] >= 0 else -1
            step = np.linspace(0, HAIR_LIMIT, 17)
            q = p[i] + np.c_[np.zeros(17), side * step, np.zeros(17)]
            distances = mesh_distance(q, face_tri)
            if distances[0] < FACE_CLEARANCE or distances.min() < distances[0] * 0.998:
                continue
            weight = int(round(127 * tip[i]))
            if weight:
                out[i] = HAIR | weight
    return out
