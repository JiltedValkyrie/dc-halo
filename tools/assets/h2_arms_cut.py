#!/usr/bin/env python3
"""The Halo 2 first-person arms (objects\\characters\\masterchief\\fp\\fp) made lighter for the Dreamcast: quadric edge collapse (decimate.py) aimed at
the vertex count of the Halo CE arms the port draws (TARGET_VERTICES).

Halo: DCE DEPARTURE (SH-4 per-vertex cost; the arms are drawn in every first-person frame). Decided 2026-12-10, like the Halo CE hands' Performance
cut (convert_models.py HAND_PART_CUTS).

How the cut keeps the arms whole and skinned:
  - node = the vertex's skin (its bones and weights rounded to WEIGHT_STEP): decimate.py never collapses an edge between two nodes and never moves a position that
    two nodes share, so every finger, the wrist and each bone border keep their joints and bend as before (the hands' fingers melted when nodes were crossed);
  - open edges are locked (lock_open), so the sleeve ends and the borders between the two sections stay where they are;
  - the collapse is a half-edge collapse: every kept vertex is a source vertex, with its own position, uv, bones and weights; nothing is re-skinned;
  - each section is cut alone, to its share of TARGET_VERTICES (by its share of the source vertices).
Plain Python and numpy, no Blender. The same input gives the same output (decimate.py breaks ties by index).

  cut(level) -> (level, report)   level: {"sections": [section, ...]} as h2map.H2Map.render_model gives it (per section positions, uvs, bones,
                                  weights, triangles, optional normals and materials); the returned level has the same keys, only used vertices kept."""
import sys
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))
import decimate as dm  # noqa: E402

VERSION = 2
TARGET_VERTICES = 1093   # the Halo CE arms the port draws (characters\cyborg\fp\fp, the Performance level in models.pak)
AIM_RUNS = 4
AIM_TOLERANCE = 0.02
PER_VERTEX = ("positions", "uvs", "normals", "bones", "weights")


MAX_DEVIATION = None     # wu: a collapse that moves the surface further than this is refused (decimate.py max_deviation)
WEIGHT_STEP = 0.25       # the node is the vertex's whole skin (bones and weights rounded to the step), so a joint's blended vertices collapse only onto like-weighted ones (worst finger error 14.3 mm over the three guns' clips, 20.5 with the main bone alone; decided 2026-12-10); None: the main bone alone


def _main_bone(sec):
    n = len(sec["positions"])
    bones = np.asarray(sec["bones"]).reshape(n, -1)
    weights = np.asarray(sec["weights"], np.float64).reshape(n, -1)
    if WEIGHT_STEP is None:
        return bones[np.arange(n), np.argmax(weights, 1)]
    keys = {}
    out = np.zeros(n, np.int64)
    for i in range(n):
        k = tuple(sorted((int(b), round(float(w) / WEIGHT_STEP)) for b, w in zip(bones[i], weights[i]) if round(float(w) / WEIGHT_STEP)))
        out[i] = keys.setdefault(k, len(keys))
    return out


def _decimate(sec, nodes, target):
    pos, uv = np.asarray(sec["positions"], np.float64), np.asarray(sec["uvs"], np.float64)
    verts = [(int(n), (float(p[0]), float(p[1]), float(p[2])), (float(u[0]), float(u[1]))) for p, u, n in zip(pos, uv, nodes)]
    tris = np.asarray(sec["triangles"], np.int64).reshape(-1, 3)
    out = dm.decimate(verts, [tuple(int(x) for x in t) for t in tris], target, max_deviation=MAX_DEVIATION, lock_open=True)
    return np.array(out, np.int64).reshape(-1, 3)


def _cut_section(sec, want):
    """sec cut toward `want` vertices -> (kept triangles (k, 3) in the section's indices, runs)."""
    tris = np.asarray(sec["triangles"], np.int64).reshape(-1, 3)
    nodes = _main_bone(sec)
    nv0 = len(np.unique(tris))
    share = want / max(nv0, 1)
    target, runs = int(len(tris) * share), 0
    while True:
        kept = _decimate(sec, nodes, target)
        runs += 1
        got = len(np.unique(kept)) / max(nv0, 1)
        if runs >= AIM_RUNS or abs(got - share) < AIM_TOLERANCE or len(kept) > target + 20:   # within reach, or the locks stop it before the target
            return kept, runs
        target = int(target * (share / got) ** 1.3)


def _compact(sec, tris):
    used = np.unique(tris)
    remap = -np.ones(len(sec["positions"]), np.int64)
    remap[used] = np.arange(len(used))
    out = dict(sec)
    for k in PER_VERTEX:
        if k in sec and sec[k] is not None:
            out[k] = np.asarray(sec[k])[used]
    out["triangles"] = remap[tris]
    if "materials" in sec and sec["materials"] is not None and len(sec["materials"]) == len(sec["triangles"]):
        src = np.asarray(sec["triangles"], np.int64).reshape(-1, 3)   # a kept triangle's corners may be other vertices than the source triangle's: its material is its first corner's
        mat = np.zeros(len(sec["positions"]), np.asarray(sec["materials"]).dtype)
        mat[src[::-1].reshape(-1)] = np.repeat(np.asarray(sec["materials"])[::-1], 3)
        out["materials"] = mat[tris[:, 0]]
    return out


def cut(level, target_vertices=TARGET_VERTICES):
    secs = level["sections"]
    counts = [len(np.unique(np.asarray(s["triangles"]).reshape(-1))) for s in secs]
    total = max(sum(counts), 1)
    out, rows = [], []
    for s, n in zip(secs, counts):
        kept, runs = _cut_section(s, target_vertices * n / total)
        c = _compact(s, kept)
        out.append(c)
        rows.append(dict(vertices=[int(n), int(len(c["positions"]))], triangles=[int(len(np.asarray(s["triangles"]).reshape(-1, 3))), int(len(kept))], runs=runs))
    report = dict(version=VERSION, target_vertices=int(target_vertices), sections=rows,
                  vertices=[sum(r["vertices"][0] for r in rows), sum(r["vertices"][1] for r in rows)],
                  triangles=[sum(r["triangles"][0] for r in rows), sum(r["triangles"][1] for r in rows)])
    return dict(level, sections=out), report
