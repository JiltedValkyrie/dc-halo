#!/usr/bin/env python3
"""A Halo 2 gun's first-person model made lighter for the Dreamcast: quadric edge collapse (decimate.py) on the disc's most detailed level, written as the
corner cut tools/assets/data/h2_weapons/<gun>_cut.json (h2_weapon_model.load_cut) plus the disc's least detailed level as <gun>_low.json.

Halo: DCE DEPARTURE (SH-4 per-vertex cost). How the cut keeps the gun whole:
  - a vertex is a (source vertex, material) pair and its node is that pair's material and skin, so decimate.py never joins two materials or two bones;
  - open edges are locked, so the borders between parts stay where they are;
  - a part that carries the scope lens or the ammo readout (KEEP_WHOLE) is not cut at all;
  - every kept corner is a source vertex with its own position, uv and weights: nothing is re-skinned.
Plain Python and numpy, no Blender. The same input gives the same output.

  python tools/assets/h2_weapon_cut.py <gun key> <vertices> [--map colossus]     writes the two cut files and prints the vertex count before and after"""
import json
import sys
from pathlib import Path

import numpy as np

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import decimate as dm  # noqa: E402
import h2map  # noqa: E402
import h2_weapon_model as wm  # noqa: E402
import h2_arms_cut  # noqa: E402

KEEP_WHOLE = ("lens", "scope", "reticle", "tens", "ones", "digit")   # material name parts that stay uncut
READOUT = ("tens", "ones", "digit")   # the ammo readout: the parts around it stay uncut too (KEEP_AROUND), or a new triangle of the collapse can lie over the digits
KEEP_AROUND = 0.01   # wu past the readout's box (the Battle Rifle's counter sits in a recess: its 48 metal triangles within 1 cm)
RUNS = 10
LOCK_OPEN = "--free-edges" not in sys.argv


def _cut(rm: dict, section: int, want: int):
    sec = rm["sections"][section]
    tris = np.asarray(sec["triangles"], np.int64).reshape(-1, 3)
    mats = np.asarray(sec["materials"], np.int64)
    names = [wm.leaf(x) for x in rm["materials"]]
    whole = np.array([any(p in names[m] for p in KEEP_WHOLE) for m in mats])
    h2_arms_cut.WEIGHT_STEP = None   # a gun is rigid: the node is the vertex's strongest bone
    skin = h2_arms_cut._main_bone(sec)
    pos, uv = np.asarray(sec["positions"], np.float64), np.asarray(sec["uvs"], np.float64)
    readout = np.array([any(p in names[m] for p in READOUT) for m in mats])
    if readout.any():
        rv = pos[tris[readout].reshape(-1)]
        lo, hi = rv.min(0) - KEEP_AROUND, rv.max(0) + KEEP_AROUND
        whole |= ((pos[tris] >= lo) & (pos[tris] <= hi)).all(axis=2).any(axis=1)
    pair, verts, origin = {}, [], []

    def vid(v, m):
        k = (int(v), int(m))
        if k not in pair:
            pair[k] = len(verts)
            verts.append((int(m) * 1000 + int(skin[v]), tuple(float(x) for x in pos[v]), (float(uv[v][0]), float(uv[v][1]))))
            origin.append(int(v))
        return pair[k]
    cuttable = [(tuple(vid(v, m) for v in t), int(m)) for t, m, w in zip(tris, mats, whole) if not w]
    kept_whole = [i for i in range(len(tris)) if whole[i]]
    keep_v = {int(v) for i in kept_whole for v in tris[i]}
    mat_of = {}
    for t, m in cuttable:
        for c in t:
            mat_of[c] = m
    n_src = len({int(v) for t in tris for v in t})
    target = int(len(cuttable) * max(0.05, (want - len(keep_v)) / max(n_src - len(keep_v), 1)))
    for run in range(RUNS):
        out = dm.decimate(verts, [t for t, _ in cuttable], target, lock_open=LOCK_OPEN)
        got = len({origin[c] for t in out for c in t} | keep_v)
        if abs(got - want) <= 0.03 * want or run == RUNS - 1:
            break
        target = max(8, int(target * (want / got) ** 1.3))
    corners = [[[section, origin[a]], [section, origin[b]], [section, origin[c]], int(mat_of[a])] for a, b, c in out]
    corners += [[[section, int(v)] for v in tris[i]] + [int(mats[i])] for i in kept_whole]
    return dict(nodes=[nd["name"] for nd in rm["nodes"]], materials=names, triangles=corners), n_src, got


def main(argv):
    key, want = argv[0], int(argv[1])
    arena = argv[argv.index("--map") + 1] if "--map" in argv else "colossus"
    with h2map.H2Map(h2map.find_map(arena + ".map")) as mp:
        rm = mp.render_model(wm.WEAPONS[key]["model"])
    order = sorted(range(len(rm["sections"])), key=lambda i: len(rm["sections"][i]["positions"]))
    cut, before, after = _cut(rm, order[-1], want)
    low = wm.level_cut(rm, [order[0]])
    for name, c in (("cut", cut), ("low", low)):
        (wm.DATA / f"{key}_{name}.json").write_text(json.dumps(c, separators=(",", ":")), encoding="utf-8")
    print(f"h2_weapon_cut {key}: {before} -> {after} vertices, {len(cut['triangles'])} triangles")


if __name__ == "__main__":
    main(sys.argv[1:])
