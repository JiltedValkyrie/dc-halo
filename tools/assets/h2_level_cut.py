#!/usr/bin/env python3
"""A Halo 2 arena's level mesh made lighter before the converter builds its chunks (convert_h2bsp.py): quadric edge collapse (decimate.py) aimed at
75 % of the vertices.

Halo: DCE DEPARTURE (Dreamcast RAM and vertex cost; a Halo 2 arena has no OpenCE counterpart). Decided 2026-12-10 on looks: the seven Halo 2 arenas other
than Midship take this cut; Midship (SKIP) is converted as before.

How the cut keeps the level whole:
  - node = material: a vertex where two materials meet holds one position in two nodes, so decimate.py never moves it, and the material borders stay
    where they are; open edges are locked (lock_open), so no gap opens;
  - back faces: a double-sided sheet is a triangle plus a back face on the same positions (opposite winding, its own vertices). Welded by position, the
    pair looks closed, its edges are not open, and the collapse folds both sides away (whole floors went: the Cyclotron plane, the Ascension ground).
    So the back faces leave the mesh before the cut, the fronts are cut with their sheet edges now open and locked, and each surviving front triangle
    gets its back face again on the back vertices at its corners' positions;
  - ground is never cut: a triangle facing up (normal within 60 degrees of straight up, GROUND_NZ), and both sides of a two sided sheet whose upper
    side faces up, are kept as they are. The collision is not cut, so a cut floor sat apart from where the player stands (a player walked below the
    drawn ground). The cut's edges that touch the ground are open in what is cut, so they are locked and stay on the ground's border;
  - the aim: decimate.py takes a triangle target; it starts at SHARE of the front triangles that may be cut and is moved toward SHARE of their
    vertices, at most AIM_RUNS runs. A level whose locked edges stop the cut earlier keeps what it has (with the ground kept, the arenas end at 92 to
    99 % of their vertices).
Plain Python and numpy, no Blender. The same input gives the same output (decimate.py breaks ties by index)."""
import sys
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))
import decimate as dm  # noqa: E402

GROUND_NZ = 0.5      # a triangle whose normal is within 60 degrees of straight up is ground: never cut
VERSION = 3          # the record convert_h2bsp.py writes (<short>.h2b.json level_cut); h2_maps.py converts an arena again when its record has another version
SHARE = 0.75         # of the level's vertices
AIM_RUNS = 4
AIM_TOLERANCE = 0.02
SKIP = ("midship",)  # converted as before


# The weld (#589, Map Pack maps only): in these maps nearly every vertex is copied at each lightmap and normal seam (Warlock: 84 % of its vertices belong to
# one triangle), so decimate.py finds no vertex to collapse onto and the cut stops at once. Before the cut, the copies at one position and texture coordinate
# whose normals lie within the angle (degrees) and whose baked light lies within the tolerance (of 255) become one vertex, with their mean light and normal.
# Keyed by the arena name; an arena not listed is converted as before, byte for byte. Halo: DCE DEPARTURE (vertex cost): light is averaged across the
# merged seams, creases under dynamic light are softer.
WELD = {"warlock": (45, 64), "turf": (30, 32)}


def applies(short: str) -> bool:
    return short not in SKIP


def weld_record(short: str):
    """What convert_h2bsp.py writes as level_cut.weld for this arena, without the counts (h2_maps.uncut compares it): None for an arena with no weld."""
    w = WELD.get(short)
    return dict(angle=w[0], light=w[1]) if w else None


def weld_part(pos, uv, nrm, lit, angle, light, gain, match=None):
    """One part's vertices -> (index of each vertex's kept vertex, light, normals).
    Copies at the same position and texture coordinate whose normals lie within `angle`
    degrees and whose light (times `gain`, of 255) differs by at most `light` become the
    first of them, with the mean light and normal.
    match: the light the test reads instead of `lit` (default `lit`)."""
    test = lit if match is None else match
    rgb = np.clip(np.asarray(test, np.float64) * gain, 0, 1) * 255
    n = np.asarray(nrm, np.float64)
    nn = n / np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-9)
    _, group = np.unique(np.column_stack([np.round(pos, 4), np.round(uv, 4)]), axis=0, return_inverse=True)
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
    lit2, nrm2 = np.array(lit, np.float64), n.copy()
    total, count, ntotal = np.zeros_like(lit2), np.zeros(len(pos)), np.zeros_like(nrm2)
    np.add.at(total, rep, lit2)
    np.add.at(count, rep, 1)
    np.add.at(ntotal, rep, nn)
    keep = np.unique(rep)
    lit2[keep] = total[keep] / count[keep, None]
    nrm2[keep] = ntotal[keep] / np.maximum(np.linalg.norm(ntotal[keep], axis=1, keepdims=True), 1e-9)
    return rep, lit2.astype(np.asarray(lit).dtype), nrm2.astype(np.asarray(nrm).dtype)


def _back_faces(pos, tris):
    """(back: bool per triangle, twin: front vertex -> back vertex at the same position, front: the index of each triangle's front). A back face is a
    triangle whose three corners sit on the positions of an earlier triangle's corners."""
    _, weld = np.unique(np.round(pos, 4), axis=0, return_inverse=True)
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
    """True per triangle that a player can stand on, and the back faces of those: a front facing up (its normal's z at least GROUND_NZ), or a front
    facing down that has a back face (a two sided sheet whose upper side is the back)."""
    p = np.asarray(pos, np.float64)
    n = np.cross(p[tris[:, 1]] - p[tris[:, 0]], p[tris[:, 2]] - p[tris[:, 0]])
    nz = n[:, 2] / np.maximum(np.linalg.norm(n, axis=1), 1e-12)
    sheet = np.bincount(front[back], minlength=len(tris)) > 0
    up = ~back & ((nz >= GROUND_NZ) | ((nz <= -GROUND_NZ) & sheet))
    return up[front]


def _decimate(pos, uv, tris, nodes, target, pinned=()):
    """pinned: positions that must not move. Each gets a vertex no triangle uses, in a node of its own: decimate.py locks a position held by more than
    one node."""
    verts = [(int(n), (float(p[0]), float(p[1]), float(p[2])), (float(u[0]), float(u[1]))) for p, u, n in zip(pos, uv, nodes)]
    pin_node = int(np.min(nodes)) - 1 if len(nodes) else -1
    verts += [(pin_node, (float(p[0]), float(p[1]), float(p[2])), (0.0, 0.0)) for p in pinned]
    out = dm.decimate(verts, [tuple(int(x) for x in t) for t in tris], target, lock_open=True)
    return np.array(out, np.int64).reshape(-1, 3)


def cut(pos, uv, tris, materials, share=SHARE):
    """pos (n, 3), uv (n, 2), tris (m, 3) vertex indices, materials (n,) a node per VERTEX (the vertex's material) -> (tris kept (k, 3), report).
    The kept triangles index the same vertices; a rebuilt back face takes the back vertices at its front's corners. share: of the vertices aimed at."""
    SHARE = share   # noqa: N806 (the aim below reads it)
    tris = np.asarray(tris, np.int64).reshape(-1, 3)
    back, twin, front_of = _back_faces(pos, tris)
    ground = _ground(pos, tris, back, front_of)   # kept whole: the floors stay where the collision is
    front = tris[~back & ~ground]
    # a sheet's vertices (those with a back vertex) in a node apart from the rest: a sheet vertex only collapses onto another sheet vertex, so every
    # kept sheet triangle gets its back face again, and the border between a sheet and a one sided surface is locked
    sheet = np.zeros(len(pos), np.int64)
    sheet[list(twin)] = 1
    nodes = np.asarray(materials, np.int64) * 2 + sheet
    # where a cut surface meets the kept ground, in the source: those positions stay, so no crack opens along the ground's border
    pinned = np.asarray(pos, np.float64)[np.unique(tris[ground])] if ground.any() else ()
    nv0 = len(np.unique(tris))
    nv_rest = len(np.unique(tris[~ground])) if (~ground).any() else 0
    target, runs = int(len(front) * SHARE), 0
    while True:
        kept = _decimate(pos, uv, front, nodes, target, pinned) if len(front) else np.zeros((0, 3), np.int64)
        runs += 1
        whole = np.array([all(int(v) in twin for v in t) for t in kept], bool) if len(kept) else np.zeros(0, bool)
        backs = np.array([[twin[int(t[0])], twin[int(t[2])], twin[int(t[1])]] for t in kept[whole]], np.int64).reshape(-1, 3)
        rest = np.concatenate([kept, backs])
        share = len(np.unique(rest)) / max(nv_rest, 1)   # the aim is a share of the vertices of what may be cut
        if not len(front) or runs >= AIM_RUNS or abs(share - SHARE) < AIM_TOLERANCE or len(kept) > target + 50:   # within reach, or the locks stop it before the target
            break
        target = int(target * (SHARE / share) ** 1.3)
    out = np.concatenate([tris[ground], rest])
    report = dict(version=VERSION, share_aimed=SHARE, vertices=[int(nv0), int(len(np.unique(out)))], triangles=[int(len(tris)), int(len(out))],
                  ground_triangles=int(ground.sum()), back_faces=[int(back.sum()), int(len(backs) + (back & ground).sum())], runs=runs)
    return out, report


# The placed props of an arena's objects variant (convert_h2bsp.py object_sources): each distinct prop model is cut once, before it is placed, by the same
# method (node = material, open edges locked, back faces rebuilt), aimed at PROP_SHARE of its vertices. Decided 2026-12-10 (Dreamcast RAM and vertex cost;
# no look test). The level cut then runs over the whole variant as before (Midship: SKIP, the props cut only).
PROP_VERSION = 5   # the record convert_h2bsp.py writes (<short>.h2b.json with_objects.prop_cut); h2_maps.py converts an objects arena again when it differs
PROP_SHARE = 0.6
PROP_MIN_TRIANGLES = 24   # a smaller prop is kept whole: the locks leave nothing to take


def cut_prop(mesh):
    """mesh: h2_objects.model_mesh's dict (positions, uv, normals, tris, shaders: one per triangle) -> (the same dict with the kept triangles and their
    shaders, report). Vertices are not renumbered: unused ones are dropped where the converter gathers the used vertices of each part."""
    tris = np.asarray(mesh["tris"], np.int64).reshape(-1, 3)
    if len(tris) < PROP_MIN_TRIANGLES:
        return mesh, dict(vertices=[int(len(np.unique(tris)))] * 2, triangles=[int(len(tris))] * 2, kept_whole=True)
    shader_ids = {}
    tri_mat = np.array([shader_ids.setdefault(s, len(shader_ids)) for s in mesh["shaders"]], np.int64)
    vm = np.full(len(mesh["positions"]), -1, np.int64)
    vm[tris[::-1].reshape(-1)] = np.repeat(tri_mat[::-1], 3)   # a vertex's material: its first triangle's
    uv = mesh["uv"] if mesh["uv"] is not None else np.zeros((len(mesh["positions"]), 2))
    kept, report = cut(np.asarray(mesh["positions"], np.float64), np.asarray(uv, np.float64), tris, vm, PROP_SHARE)
    names = list(shader_ids)
    out = dict(mesh, tris=kept, shaders=[names[int(vm[t[0]])] for t in kept])
    return out, report
