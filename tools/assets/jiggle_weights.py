"""The chest weights of the Halo 2 Cortana (CHEST MOTION, src/secondary_motion.h).

DEPARTURE, not OpenCE (the user's request 2026-10-22, lead approved): a per-vertex weight 0..255 for the chest region, baked into the DCMD vertex pad byte
(byte 15) of the Cortana package's vertices by custom_models.build_blob (`jiggle=True`). The runtime (src/level.c part_vertices) moves a vertex by the
spring's offset times weight / 255. The pad byte is otherwise only read as the reflection / detail mask (level.c pad_red), which her additive parts
have not: build_blob refuses to write it into a part that has one.

The mask is a position rule on the bind pose (the mesh stands in the Halo 1 rig's bind pose, model units, she faces +x, 0.18 tall), no extra bones:
  - owned by a torso node (spine, spine1, the clavicles), so neither the arms nor the head can move;
  - a height band round the bust (Z_LO..Z_HI) with a smooth bell, zero at both edges;
  - a width band (|y|) with a smooth shoulder and a slightly weaker centre line (the bust is two masses, not one);
  - the front of the torso only (x grows from X_BACK to X_FRONT), so the back never moves.
The product is one smooth bump that is zero where the mask ends, so the cut never shows; widening the bands is what a bigger CAP in secondary_motion.h
needs. Numbers measured on the retargeted package (the torso's front surface at z 0.12 to 0.14 sits at x 0.006 to 0.0074, its half width is 0.013 to 0.015)."""
from __future__ import annotations

import numpy as np

VERSION = 1                    # bumped with any change of the mask: apply_preferred_models rebuilds a map built with another one
TORSO_NODES = (3, 6, 7, 10)    # bip01 spine, spine1, l clavicle, r clavicle (the Halo 1 Cortana / halo_enhanced rig, same node order in both)
Z_LO, Z_HI = 0.108, 0.146      # the bust's height band in model units (zero at both ends)
Y_FULL, Y_END = 0.0105, 0.0170 # |y| below Y_FULL: full, falling to zero at Y_END
CENTRE = 0.55                  # the weight on the centre line (y = 0) relative to the sides
X_BACK, X_FRONT = -0.0040, 0.0035   # forward of this the vertex counts; full from X_FRONT
MIN_WEIGHT = 1                 # weights under this many 1/255 are written as 0 (a vertex the spring would not visibly move)


def smoothstep(edge0: float, edge1: float, x: np.ndarray) -> np.ndarray:
    t = np.clip((x - edge0) / (edge1 - edge0), 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


def chest_weights(positions: np.ndarray, n0: np.ndarray) -> np.ndarray:
    """(N, 3) bind pose positions, (N,) first bone of each vertex -> (N,) uint8 weights."""
    pos = np.asarray(positions, np.float64).reshape(-1, 3)
    owner = np.isin(np.asarray(n0).reshape(-1), TORSO_NODES)
    z = pos[:, 2]
    bell = np.where((z > Z_LO) & (z < Z_HI), np.sin(np.pi * (z - Z_LO) / (Z_HI - Z_LO)) ** 2, 0.0)
    ay = np.abs(pos[:, 1])
    side = 1.0 - smoothstep(Y_FULL, Y_END, ay)
    side *= CENTRE + (1.0 - CENTRE) * smoothstep(0.0, 0.0045, ay)   # a softer centre line
    front = smoothstep(X_BACK, X_FRONT, pos[:, 0])
    w = np.where(owner, bell * side * front, 0.0)
    out = np.clip(np.rint(w * 255.0), 0, 255).astype(np.uint8)
    out[out < MIN_WEIGHT] = 0
    return out


def summary(weights: np.ndarray) -> dict:
    w = np.asarray(weights)
    return dict(vertices=int((w > 0).sum()), strong=int((w >= 128).sum()), max=int(w.max()) if len(w) else 0)
