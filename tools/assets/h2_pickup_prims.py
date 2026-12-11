#!/usr/bin/env python3
r"""#562: a pickup model built from simple shapes (boxes and an oval tube) for a Halo 2 gun whose disc pickup level is a crossed-card stand-in that draws badly.

The rocket launcher's least detailed level (rocket_launcher_lod) is three crossed cards with one picture on them, and in game it drew black. This builds the
pickup instead from a few boxes and one eight-sided tube laid over the real model's parts, each on that part's own shader (grip, body, tubes, ends). The
first person model already uploads those textures, so the pickup adds no VRAM. Each corner takes its texture coordinate, node and weight from the nearest
vertex of the disc's most detailed level that faces the same way; a face whose corners land on different texture islands takes one coordinate for all its
corners (a flat patch of that island's colour) instead of a smear.

No Blender: plain Python at bake, called from h2_weapon_model.build for the guns in SHAPES.

  python tools/assets/h2_pickup_prims.py [--map zanzibar]     prints the counts of every gun in SHAPES"""
import sys
from pathlib import Path

import numpy as np

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))

ISLAND = 0.35   # a face whose corners' texture coordinates spread more than this (in u or v) straddles two islands
TUBE_SIDES = 8

# Each shape: (kind, shader name, x0, x1, y0, y1, z0, z1, faces to leave out). Model units, the axes of the disc model (x along the barrel, z up).
# box: an axis box. tube: an oval prism along x through the box's y / z extent, its two ends on the second shader name ("tubes/ends").
SHAPES = {
    "rocket_launcher": [
        ("tube", "rocket_launcher_tubes/rocket_launcher_ends", -0.256, 0.164, -0.026, 0.026, 0.047, 0.078, ""),
        ("box", "rocket_launcher_body", -0.235, -0.185, -0.027, 0.029, 0.035, 0.091, ""),   # the rear block over the tubes
        ("box", "rocket_launcher_body", -0.100, 0.000, -0.041, 0.029, 0.022, 0.100, ""),    # the middle block, optic and push bar
        ("box", "rocket_launcher_body", -0.230, -0.100, -0.008, 0.008, 0.022, 0.035, "+z,-x,+x"),   # the rail under the rear tubes, its ends inside the blocks
        ("box", "rocket_launcher_grip", -0.090, -0.070, -0.007, 0.007, -0.033, 0.022, "+z"),   # the pistol grip
        ("box", "rocket_launcher_grip", 0.075, 0.098, -0.007, 0.007, -0.018, 0.047, "+z"),    # the front handle
    ],
}

_FACES = {   # box face: (corner indices of the box's 8 corners, counter-clockwise seen from outside, normal); corner k = (x k&1, y k>>1&1, z k>>2&1)
    "-x": ((0, 4, 6, 2), (-1, 0, 0)), "+x": ((1, 3, 7, 5), (1, 0, 0)),
    "-y": ((0, 1, 5, 4), (0, -1, 0)), "+y": ((2, 6, 7, 3), (0, 1, 0)),
    "-z": ((0, 2, 3, 1), (0, 0, -1)), "+z": ((4, 5, 7, 6), (0, 0, 1)),
}


def _box(x0, x1, y0, y1, z0, z1, skip):
    """-> [(4 corners, normal, smooth normals or None)] of the box's faces, less those in skip"""
    c = [np.array((x1 if k & 1 else x0, y1 if k >> 1 & 1 else y0, z1 if k >> 2 & 1 else z0)) for k in range(8)]
    return [([c[i] for i in idx], np.array(n, float), None, 0) for name, (idx, n) in _FACES.items() if name not in skip.split(",")]


def _tube(x0, x1, y0, y1, z0, z1):
    """-> the sides (one shared ring each end, smooth normals) and the two end caps of an oval prism along x; the last field is 0 for a side, 1 for a cap"""
    cy, cz, ry, rz = (y0 + y1) / 2, (z0 + z1) / 2, (y1 - y0) / 2, (z1 - z0) / 2
    a = [2 * np.pi * (k + 0.5) / TUBE_SIDES for k in range(TUBE_SIDES)]
    ring = [(cy + ry * np.cos(t), cz + rz * np.sin(t)) for t in a]
    nrm = [np.array((0.0, np.cos(t) / ry, np.sin(t) / rz)) for t in a]
    nrm = [n / np.linalg.norm(n) for n in nrm]
    out = []
    for k in range(TUBE_SIDES):
        j = (k + 1) % TUBE_SIDES
        quad = [np.array((x0, *ring[k])), np.array((x1, *ring[k])), np.array((x1, *ring[j])), np.array((x0, *ring[j]))]
        out.append((quad, (nrm[k] + nrm[j]) / np.linalg.norm(nrm[k] + nrm[j]), [nrm[k], nrm[k], nrm[j], nrm[j]], 0))
    out.append(([np.array((x0, *ring[k])) for k in range(TUBE_SIDES)], np.array((-1.0, 0, 0)), None, 1))
    out.append(([np.array((x1, *ring[k])) for k in reversed(range(TUBE_SIDES))], np.array((1.0, 0, 0)), None, 1))
    return out


class _Sampler:
    """the most detailed level's vertices of one shader: nearest vertex facing the same way -> uv, bones, weights"""
    def __init__(self, model, sections, material):
        rows = [(s, i) for s in sections for i in range(len(model["sections"][s]["positions"]))
                if material in {int(m) for t, m in zip(model["sections"][s]["triangles"], model["sections"][s]["materials"]) if i in t}]
        if not rows:   # the shader has no vertex in this level: any vertex
            rows = [(s, i) for s in sections for i in range(len(model["sections"][s]["positions"]))]
        sec = model["sections"]
        self.pos = np.array([sec[s]["positions"][i] for s, i in rows], float)
        self.nrm = np.array([sec[s]["normals"][i] for s, i in rows], float)
        self.uv = np.array([sec[s]["uvs"][i] for s, i in rows], float)
        self.bones = np.array([sec[s]["bones"][i] for s, i in rows])
        self.weights = np.array([sec[s]["weights"][i] for s, i in rows], float)

    def nearest(self, p, n):
        d = ((self.pos - p) ** 2).sum(1)
        d = np.where(self.nrm @ n > 0.3, d, d + 1.0)   # facing away: only when nothing faces this way
        return int(np.argmin(d))


def _material(model, name):
    import h2_weapon_model as wm
    for i, m in enumerate(model["materials"]):
        if wm.leaf(m) == name:
            return i
    raise KeyError(f"no shader {name} in the model")


def pickup(model: dict, key: str):
    """-> (model with one section added, pickup cut over that section), or None when the gun has no SHAPES row. The model passed in is not changed."""
    if key not in SHAPES:
        return None
    detail = sorted({r["permutations"][0]["sections"][5] for r in model["regions"] if r["permutations"]} - {-1})
    samplers = {}
    pos, nrm, uv, bones, weights, tris, mats = [], [], [], [], [], [], []
    for kind, shader, x0, x1, y0, y1, z0, z1, skip in SHAPES[key]:
        names = shader.split("/")
        faces = _tube(x0, x1, y0, y1, z0, z1) if kind == "tube" else _box(x0, x1, y0, y1, z0, z1, skip)
        for corners, normal, smooth, cap in faces:
            mi = _material(model, names[min(cap, len(names) - 1)])
            if mi not in samplers:
                samplers[mi] = _Sampler(model, detail, mi)
            sm = samplers[mi]
            near = [sm.nearest(p, normal) for p in corners]
            face_uv = sm.uv[near]
            if np.ptp(face_uv, 0).max() > ISLAND:   # straddles two islands: the face centre's coordinate for every corner
                centre = sm.nearest(np.mean(corners, 0), normal)
                face_uv = np.repeat(sm.uv[centre][None], len(corners), 0)
                near = [centre] * len(corners)
            base = len(pos)
            for k, p in enumerate(corners):
                pos.append(p)
                nrm.append(smooth[k] if smooth is not None else normal)
                uv.append(face_uv[k])
                bones.append(sm.bones[near[k]])
                weights.append(sm.weights[near[k]])
            for k in range(1, len(corners) - 1):   # a fan: counter-clockwise from outside, as the disc's own triangles
                tris.append((base, base + k, base + k + 1))
                mats.append(mi)
    section = dict(positions=np.array(pos, float), uvs=np.array(uv, float), normals=np.array(nrm, float), bones=np.array(bones),
                   weights=np.array(weights, float), triangles=np.array(tris, np.int64), materials=np.array(mats, np.int64))
    out = dict(model)
    out["sections"] = list(model["sections"]) + [section]
    s = len(out["sections"]) - 1
    import h2_weapon_model as wm
    cut = dict(nodes=[nd["name"] for nd in model["nodes"]], materials=[wm.leaf(x) for x in model["materials"]],
               triangles=[[[s, int(a)], [s, int(b)], [s, int(c)], int(m)] for (a, b, c), m in zip(tris, mats)])
    return out, cut


def main(argv):
    import os
    import h2_maps
    import h2map
    import h2_weapon_model as wm
    os.environ["DCE_H2_MAPS"] = os.pathsep.join([p for p in os.environ.get("DCE_H2_MAPS", "").split(os.pathsep) if p] + [str(h2_maps.MAPS)])
    name = argv[argv.index("--map") + 1] if "--map" in argv else "zanzibar"
    mp = h2map.H2Map(h2map.find_map(name + ".map"))
    for key in SHAPES:
        model, cut = pickup(mp.render_model(wm.WEAPONS[key]["model"]), key)
        sec = model["sections"][-1]
        print(f"h2_pickup_prims {key}: {len(sec['positions'])} v, {len(sec['triangles'])} t, shaders {sorted(set(int(m) for m in sec['materials']))}")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
