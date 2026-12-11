#!/usr/bin/env python3
"""Makes a Halo 2 arena's level mesh lighter before convert_h2bsp.py builds its chunks.

The cut is a quadric edge collapse (decimate.py) aimed at SHARE of the vertices.
Halo: DCE DEPARTURE (Dreamcast RAM and vertex cost; a Halo 2 arena has no OpenCE
counterpart). Every Halo 2 arena takes the cut except those in SKIP.

How the cut keeps the level whole:
  - node = material: a vertex where two materials meet holds one position in two
    nodes, so decimate.py never moves it and material borders stay put. Open edges
    are locked (lock_open), so no gap opens.
  - back faces: a double-sided sheet is a triangle plus a back face on the same
    positions (opposite winding, own vertices). Welded by position, the pair looks
    closed and the collapse would fold both sides away. So back faces leave the mesh
    before the cut, the fronts are cut with their sheet edges open and locked, and
    each surviving front gets its back face again on the back vertices at its
    corners' positions.
  - ground is never cut: a triangle facing up (normal within 60 degrees of straight
    up, GROUND_NZ), and both sides of a two-sided sheet whose upper side faces up,
    stay as they are, because the collision is not cut. Cut edges touching the
    ground are locked and stay on the ground's border.
  - the aim: decimate.py takes a triangle target. It starts at SHARE of the front
    triangles that may be cut and moves toward SHARE of their vertices, at most
    AIM_RUNS runs. A level whose locks stop the cut earlier keeps what it has.
Plain Python and numpy, no Blender. Same input gives same output (decimate.py
breaks ties by index)."""
import sys
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))
import decimate as dm  # noqa: E402

# A triangle whose normal is within 60 degrees of straight up is ground: never cut.
GROUND_NZ = 0.5
NODES_PER_MATERIAL = 2   # a one-sided node and a sheet node for each material
# Version of the level_cut record convert_h2bsp.py writes (<short>.h2b.json);
# h2_maps.py converts an arena again when its record has another version.
VERSION = 3
SHARE = 0.75         # of the level's vertices
AIM_RUNS = 4
AIM_TOLERANCE = 0.02
AIM_OVERSHOOT = 50   # kept triangles above target + this: the locks stopped the cut
AIM_STEP_POWER = 1.3  # how hard each run moves the target toward the aimed share
ROUND_DECIMALS = 4   # positions and texture coordinates match after rounding to this
NORM_FLOOR = 1e-9    # a zero-length row is divided by this, not by 0
SKIP = ("midship",)  # converted as before

# The weld (Map Pack maps only). In these maps nearly every vertex is copied at each
# lightmap and normal seam, so decimate.py finds no vertex to collapse onto. Before
# the cut, copies at one position and texture coordinate whose normals lie within
# the angle (degrees) and whose baked light lies within the tolerance (of 255)
# become one vertex, with their mean light and normal. Keyed by arena name; an arena
# not listed is converted as before, byte for byte. Halo: DCE DEPARTURE (vertex
# cost): light is averaged across merged seams, creases under dynamic light soften.
WELD = {
    "warlock": (45, 64),
    "turf": (30, 32),
}


def applies(short: str) -> bool:
    return short not in SKIP


def weld_record(short: str):
    """Returns level_cut.weld as convert_h2bsp.py writes it, without the counts
    (h2_maps.uncut compares it), or None for an arena with no weld."""
    w = WELD.get(short)
    if w:
        return dict(angle=w[0], light=w[1])
    return None


def _unit_rows(v):
    """Each row of v scaled to length 1 (zero rows stay near zero)."""
    return v / np.maximum(np.linalg.norm(v, axis=1, keepdims=True), NORM_FLOOR)


def weld_part(pos, uv, nrm, lit, angle, light, gain, match=None):
    """One part's vertices -> (index of each vertex's kept vertex, light, normals).

    Copies at the same position and texture coordinate whose normals lie within
    `angle` degrees and whose light (times `gain`, of 255) differs by at most
    `light` become the first of them, with the mean light and normal.
    match: the light the test reads instead of `lit` (default `lit`)."""
    test = lit if match is None else match
    rgb = np.clip(np.asarray(test, np.float64) * gain, 0, 1) * 255
    n = np.asarray(nrm, np.float64)
    nn = _unit_rows(n)
    keys = np.column_stack([np.round(pos, ROUND_DECIMALS), np.round(uv, ROUND_DECIMALS)])
    _, group = np.unique(keys, axis=0, return_inverse=True)
    group = group.reshape(-1)
    cos_a = np.cos(np.radians(angle))
    rep = np.arange(len(pos))
    firsts = {}
    for v in np.argsort(group, kind="stable"):
        kept = firsts.setdefault(int(group[v]), [])
        for r in kept:
            if nn[v] @ nn[r] >= cos_a and np.abs(rgb[v] - rgb[r]).max() <= light:
                rep[v] = r
                break
        else:
            kept.append(int(v))
    lit2 = np.array(lit, np.float64)
    nrm2 = n.copy()
    total = np.zeros_like(lit2)
    count = np.zeros(len(pos))
    ntotal = np.zeros_like(nrm2)
    np.add.at(total, rep, lit2)
    np.add.at(count, rep, 1)
    np.add.at(ntotal, rep, nn)
    keep = np.unique(rep)
    lit2[keep] = total[keep] / count[keep, None]
    nrm2[keep] = _unit_rows(ntotal[keep])
    return rep, lit2.astype(np.asarray(lit).dtype), nrm2.astype(np.asarray(nrm).dtype)


def _back_faces(pos, tris):
    """Returns (back: bool per triangle, twin: front vertex -> back vertex at the
    same position, front: index of each triangle's front). A back face is a
    triangle whose three corners sit on an earlier triangle's corner positions."""
    _, weld = np.unique(np.round(pos, ROUND_DECIMALS), axis=0, return_inverse=True)
    weld = weld.reshape(-1)
    key = np.sort(weld[tris], 1)
    _, first, inv = np.unique(key, axis=0, return_index=True, return_inverse=True)
    inv = inv.reshape(-1)
    front = first[inv]
    back = np.arange(len(tris)) != front
    twin = {}
    for b in np.nonzero(back)[0]:
        for vf in tris[front[b]]:
            for vb in tris[b]:
                if weld[vf] == weld[vb]:
                    twin.setdefault(int(vf), int(vb))
    return back, twin, front


def _ground(pos, tris, back, front):
    """True per triangle a player can stand on, and for the back faces of those.

    Ground is a front facing up (normal z at least GROUND_NZ), or a front facing
    down that has a back face (a two-sided sheet whose upper side is the back)."""
    p = np.asarray(pos, np.float64)
    n = np.cross(p[tris[:, 1]] - p[tris[:, 0]], p[tris[:, 2]] - p[tris[:, 0]])
    nz = n[:, 2] / np.maximum(np.linalg.norm(n, axis=1), 1e-12)
    sheet = np.bincount(front[back], minlength=len(tris)) > 0
    up = ~back & ((nz >= GROUND_NZ) | ((nz <= -GROUND_NZ) & sheet))
    return up[front]


def _decimate(pos, uv, tris, nodes, target, pinned=()):
    """pinned: positions that must not move. Each gets a vertex no triangle uses,
    in a node of its own: decimate.py locks a position held by more than one node."""
    verts = [
        (int(n), (float(p[0]), float(p[1]), float(p[2])), (float(u[0]), float(u[1])))
        for p, u, n in zip(pos, uv, nodes)
    ]
    pin_node = int(np.min(nodes)) - 1 if len(nodes) else -1
    verts += [(pin_node, (float(p[0]), float(p[1]), float(p[2])), (0.0, 0.0)) for p in pinned]
    out = dm.decimate(verts, [tuple(int(x) for x in t) for t in tris], target, lock_open=True)
    return np.array(out, np.int64).reshape(-1, 3)


def _rebuilt_backs(kept, twin):
    """Back faces for the kept triangles whose corners all have a back vertex."""
    if len(kept):
        whole = np.array([all(int(v) in twin for v in t) for t in kept], bool)
    else:
        whole = np.zeros(0, bool)
    backs = [[twin[int(t[0])], twin[int(t[2])], twin[int(t[1])]] for t in kept[whole]]
    return np.array(backs, np.int64).reshape(-1, 3)


def cut(pos, uv, tris, materials, share=SHARE):
    """Cuts a level mesh -> (tris kept (k, 3), report).

    pos (n, 3), uv (n, 2), tris (m, 3) vertex indices, materials (n,) a node per
    VERTEX (its material). The kept triangles index the same vertices; a rebuilt
    back face takes the back vertices at its front's corners.
    share: the share of the vertices aimed at."""
    aim = share
    tris = np.asarray(tris, np.int64).reshape(-1, 3)
    back, twin, front_of = _back_faces(pos, tris)
    ground = _ground(pos, tris, back, front_of)   # kept whole: floors stay on the collision
    front = tris[~back & ~ground]
    # Sheet vertices (those with a back vertex) get a node apart from the rest: a
    # sheet vertex only collapses onto another, so every kept sheet triangle gets its
    # back face again, and a sheet's border with a one-sided surface is locked.
    sheet = np.zeros(len(pos), np.int64)
    sheet[list(twin)] = 1
    nodes = np.asarray(materials, np.int64) * NODES_PER_MATERIAL + sheet
    # Source positions where a cut surface meets kept ground stay put: no crack opens.
    if ground.any():
        pinned = np.asarray(pos, np.float64)[np.unique(tris[ground])]
    else:
        pinned = ()
    nv0 = len(np.unique(tris))
    nv_rest = len(np.unique(tris[~ground])) if (~ground).any() else 0
    target = int(len(front) * aim)
    runs = 0
    while True:
        if len(front):
            kept = _decimate(pos, uv, front, nodes, target, pinned)
        else:
            kept = np.zeros((0, 3), np.int64)
        runs += 1
        backs = _rebuilt_backs(kept, twin)
        rest = np.concatenate([kept, backs])
        share = len(np.unique(rest)) / max(nv_rest, 1)   # share of the cuttable vertices
        # Stop when within reach, or when the locks stop the cut before the target.
        if (not len(front)
                or runs >= AIM_RUNS
                or abs(share - aim) < AIM_TOLERANCE
                or len(kept) > target + AIM_OVERSHOOT):
            break
        target = int(target * (aim / share) ** AIM_STEP_POWER)
    out = np.concatenate([tris[ground], rest])
    report = dict(
        version=VERSION,
        share_aimed=aim,
        vertices=[int(nv0), int(len(np.unique(out)))],
        triangles=[int(len(tris)), int(len(out))],
        ground_triangles=int(ground.sum()),
        back_faces=[int(back.sum()), int(len(backs) + (back & ground).sum())],
        runs=runs,
    )
    return out, report


# Prop cut: the placed props of an arena's objects variant (convert_h2bsp.py
# object_sources). Each distinct prop model is cut once, before it is placed, by the
# same method (node = material, open edges locked, back faces rebuilt), aimed at
# PROP_SHARE of its vertices (Dreamcast RAM and vertex cost). The level cut then
# runs over the whole variant as before (SKIP arenas: the props cut only).
# Version of the with_objects.prop_cut record convert_h2bsp.py writes
# (<short>.h2b.json); h2_maps.py converts an objects arena again when it differs.
PROP_VERSION = 5
PROP_SHARE = 0.6
PROP_MIN_TRIANGLES = 24   # a smaller prop is kept whole: the locks leave nothing to take


def cut_prop(mesh):
    """Cuts one prop model -> (the same dict with kept triangles and their shaders,
    report).

    mesh: h2_objects.model_mesh's dict (positions, uv, normals, tris, shaders: one
    per triangle). Vertices are not renumbered: the converter drops unused ones when
    it gathers the used vertices of each part."""
    tris = np.asarray(mesh["tris"], np.int64).reshape(-1, 3)
    if len(tris) < PROP_MIN_TRIANGLES:
        whole = dict(
            vertices=[int(len(np.unique(tris)))] * 2,
            triangles=[int(len(tris))] * 2,
            kept_whole=True,
        )
        return mesh, whole
    shader_ids = {}
    tri_mat = np.array([shader_ids.setdefault(s, len(shader_ids)) for s in mesh["shaders"]],
                       np.int64)
    vm = np.full(len(mesh["positions"]), -1, np.int64)
    # A vertex's material: its first triangle's (later writes win, so write reversed).
    vm[tris[::-1].reshape(-1)] = np.repeat(tri_mat[::-1], 3)
    uv = mesh["uv"] if mesh["uv"] is not None else np.zeros((len(mesh["positions"]), 2))
    positions = np.asarray(mesh["positions"], np.float64)
    kept, report = cut(positions, np.asarray(uv, np.float64), tris, vm, PROP_SHARE)
    names = list(shader_ids)
    out = dict(mesh, tris=kept, shaders=[names[int(vm[t[0]])] for t in kept])
    return out, report
