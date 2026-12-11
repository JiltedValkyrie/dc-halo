"""The Halo 2 first-person arms' colour map with the Chief's baked light (#chief-wiring recipe, 2026-12-10), in the arms' own 256 px layout: the arms' diffuse
(objects\\characters\\masterchief\\fp\\bitmaps\\fp_arms) tinted through its colour mask (fp_arms_cc) like outpost_mark_vi_f.armour_diffuse, the relief gain
from the arms' own normal map (fp_arms_bump) multiplied in, then the sheen added at outpost_mark_vi_f.SHEEN_GAIN (75 %).

The maths is chief_sheen.py's, unchanged (light, relief formula, GGX sheen, sky, sun shadow, margin), run on the arms' mesh (the render model's two sections, all
of it: the arms have no emblem or visor) and maps at the arms' map size. The cut arms (h2_arms_cut.py) keep a subset of these vertices with their uvs, so this
one map serves the cut and the source alike. Plain numpy, no Blender, deterministic.

  arms_diffuse(mp, primary=None, secondary=None) -> (RGB PIL image, the diffuse alpha uint8)"""
from __future__ import annotations

from contextlib import contextmanager

import numpy as np

import chief_sheen

FP_ARMS = "objects\\characters\\masterchief\\fp\\fp"
BMP = "objects\\characters\\masterchief\\fp\\bitmaps\\"
DIFFUSE, CC_MASK, BUMP = BMP + "fp_arms", BMP + "fp_arms_cc", BMP + "fp_arms_bump"


def _mesh(mp):
    """Both sections merged, per corner, through chief_sheen's OBJ rounding (no material is left out)."""
    model = mp.render_model(FP_ARMS)
    P, UV, N, T, base = [], [], [], [], 0
    for s in model["sections"]:
        P.append(np.asarray(s["positions"], np.float64)); UV.append(np.asarray(s["uvs"], np.float64)); N.append(np.asarray(s["normals"], np.float64))
        T.append(np.asarray(s["triangles"]).reshape(-1, 3) + base); base += len(s["positions"])
    top = dict(positions=np.vstack(P), uvs=np.vstack(UV), normals=np.vstack(N), triangles=np.vstack(T))
    top["materials"] = np.zeros(len(top["triangles"]), np.int64)
    return chief_sheen._mesh(top, emblem=-1)


@contextmanager
def _arms(mp):
    """chief_sheen's two passes pointed at the arms: its picture size and its inputs (mesh, normal map, reflection mask), restored after."""
    d = mp.bitmap(DIFFUSE)
    side = d.size[0]
    normal = np.asarray(mp.bitmap(BUMP).convert("RGB").resize((side, side))).astype(np.float64) / 255.0
    mask = np.asarray(d.convert("RGBA"))[..., 3].astype(np.float64) / 255.0
    mesh = _mesh(mp)
    old = chief_sheen.SIDE, chief_sheen._inputs
    chief_sheen.SIDE, chief_sheen._inputs = side, (lambda _mp, _hc: (mesh, normal, mask))
    try:
        yield
    finally:
        chief_sheen.SIDE, chief_sheen._inputs = old


def layers(mp, cache_dir=None):
    """(relief gain float32 (side, side), sheen uint8 (side, side, 3)) of the arms: they do not depend on the colour, so they are rendered once and kept in
    cache_dir (assets_build/arms_sheen by default) under a hash of everything they read (mesh, normal map, reflection mask, this file and chief_sheen.py)."""
    if id(mp) in _MEMO:
        return _MEMO[id(mp)]
    import hashlib
    from pathlib import Path
    with _arms(mp):
        (P, UV, N), normal, mask = chief_sheen._inputs(mp, None)
        h = hashlib.sha256()
        for a in (P, UV, N, normal, mask):
            h.update(np.ascontiguousarray(a).tobytes())
        h.update(Path(__file__).read_bytes())
        h.update(Path(chief_sheen.__file__).read_bytes())
        cache_dir = Path(cache_dir) if cache_dir else Path(__file__).resolve().parents[2] / "assets_build" / "arms_sheen"
        path = cache_dir / f"arms_sheen_{h.hexdigest()[:16]}.npz"
        if path.is_file():
            with np.load(path) as z:
                relief, sheen = z["relief"], z["sheen"]
        else:
            relief, sheen = chief_sheen.relief_gain(mp), chief_sheen.sheen_layer(mp)
            cache_dir.mkdir(parents=True, exist_ok=True)
            tmp = path.with_suffix(".tmp.npz")
            np.savez(tmp, relief=relief, sheen=sheen)
            tmp.replace(path)
    _MEMO[id(mp)] = (relief, sheen)
    return relief, sheen


_MEMO: dict = {}


def arms_diffuse(mp, primary=None, secondary=None):
    import outpost_mark_vi_f as om
    from PIL import Image
    primary = om.FOREST if primary is None else primary
    secondary = om.FOREST_SECOND if secondary is None else secondary
    d = np.asarray(mp.bitmap(DIFFUSE).convert("RGBA")).astype(np.float32) / 255.0
    cc = np.asarray(mp.bitmap(CC_MASK).convert("RGB").resize((d.shape[1], d.shape[0]), Image.BILINEAR)).astype(np.float32) / 255.0
    r, g = cc[..., 0:1], cc[..., 1:2]
    tint = r * primary + g * secondary + (1.0 - np.clip(r + g, 0.0, 1.0))
    relief, sheen = layers(mp)
    rgb = np.clip(d[..., :3] * tint * 1.5 * relief[..., None], 0.0, 1.0)
    rgb = np.clip(rgb + om.SHEEN_GAIN * sheen.astype(np.float32) / 255.0, 0.0, 1.0)
    return Image.fromarray(np.rint(rgb * 255).astype(np.uint8), "RGB"), np.rint(d[..., 3] * 255).astype(np.uint8)
