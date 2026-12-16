"""Lighter level shell and scenery for chosen multiplayer maps, without editing the shared converters.

The shell cut reuses the Halo 2 arena cut (h2_level_cut.cut): quadric edge collapse, open
edges and chunk outline locked, ground never cut (a triangle within 60 degrees of straight
up keeps all its vertices and pins the cut next to it), so the drawn floor stays on the
collision. Scenery models take decimate.py through convert_models' MODEL_DECIMATE.
Collision, textures, placements and nav are untouched.

  CUTS: BSP short name -> (share of each chunk's vertices aimed at, share of each scenery
  part's triangles kept). A map not listed converts as before, byte for byte."""
import sys
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))
import h2_level_cut as lc  # noqa: E402

CUTS = {
    "damnation": (0.75, 0.6),
    "putput": (0.75, 0.6),
    "sidewinder": (0.75, 0.6),
    "boardingaction": (0.75, 0.6),
    "prisoner": (0.75, 0.6),
    "bloodgulch": (0.75, 0.6),
    "chillout": (0.75, 0.6),
    "hangemhigh": (0.75, 0.6),
    "carousel": (0.75, 0.6),
    "ratrace": (0.75, 0.6),
    "wizard": (0.75, 0.6),
    "beavercreek": (0.75, 0.6),
    "longest": (0.75, 0.6),
}
SCENERY_PREFIX = "scenery\\"
MIN_TRIANGLES = 24   # as convert_bsp.decimate: a chunk this small stays whole
SINGLE_MATERIAL = 0  # a chunk is one material


def ground_set(v, tris):
    """Corner positions (rounded) of every triangle facing up within 60 degrees."""
    p = v[:, :3].astype(np.float64)
    n = np.cross(p[tris[:, 1]] - p[tris[:, 0]], p[tris[:, 2]] - p[tris[:, 0]])
    nz = n[:, 2] / np.maximum(np.linalg.norm(n, axis=1), 1e-12)
    up = tris[nz >= lc.GROUND_NZ]
    return {tuple(sorted(tuple(np.round(p[i], 4)) for i in t)) for t in up}


def cut_chunk(v, idx, share):
    """convert_bsp.decimate stand-in: (vertices (N, 10), triangles (T, 3)) -> the same, cut."""
    idx = np.asarray(idx, np.int64).reshape(-1, 3)
    if share >= 1 or len(idx) < MIN_TRIANGLES:
        return v, idx
    nodes = np.full(len(v), SINGLE_MATERIAL, np.int64)
    kept, _ = lc.cut(v[:, :3], v[:, 3:5], idx, nodes, share)
    used = np.unique(kept)
    remap = np.full(len(v), -1, np.int64)
    remap[used] = np.arange(len(used))
    lost = len(ground_set(v, idx) - ground_set(v[used], remap[kept]))
    print(f"mp_cut ground_lost {lost}", flush=True)
    print(f"mp_cut chunk vertices {len(np.unique(idx))} -> {len(used)} "
          f"triangles {len(idx)} -> {len(kept)}", flush=True)
    return v[used], remap[kept]


def patch_bsp(convert_bsp):
    """Sets each listed BSP's share and swaps the chunk cut. Call before convert_bsp.main."""
    for short, (shell_share, _) in CUTS.items():
        convert_bsp.BSP_RATIO[short] = shell_share
    convert_bsp.decimate = cut_chunk


class SceneryCut(dict):
    """convert_models.MODEL_DECIMATE with every scenery model cut at the map's ratio."""

    def __init__(self, base, ratio):
        super().__init__(base)
        self.ratio = ratio

    def get(self, path, default=None):
        if path.startswith(SCENERY_PREFIX):
            return (self.ratio, None)
        return super().get(path, default)


def patch_models(convert_models, name):
    """Cuts the scenery of map `name` (if listed). Call before convert_models.main."""
    if name not in CUTS:
        return
    convert_models.MODEL_DECIMATE = SceneryCut(convert_models.MODEL_DECIMATE, CUTS[name][1])
