"""F-BUMP-BAKE-METAL (her order 2026-11-05: the live bump pass goes, the relief is pre-baked): the bump relief of the metal panel family baked into the base map.

The key light, the depth and the formula are the ones she approved on the b30 `metal plate floor` (three_looks, 2026-11-05: "the key light upper left is quite nice on that"):
    I = clamp(1 + STRENGTH * (dot(n_bump, L) - dot(n_geom, L)), 0, 1),  texel = diffuse x I     (n_geom = (0, 0, 1))
L is tangent space, toward the light. The bump bitmap's palette (pvr_bump.VECTOR_PALETTE, OpenCE bitmaps.c global_vector_palette) has +x = image right and +y = image UP (measured on four
materials: the normal's x and y correlate NEGATIVELY with the albedo's brightness gradient, grooves are dark = recessed), so (-0.55, +0.45, 0.70) is the image's upper left. The light
sits in the texture, so it follows the texture's u/v axes, not the world: a wall (v vertical) is lit from above, a floor or ceiling by its own u axis. Flat texel = 1, dark only.

Source: the bump bitmap's TOP level at its original size (the runtime pass only had 64 x 64), the normals resized (Cartesian, LANCZOS) to the base map's source size and renormalised.
Alpha is never touched (an alpha tested base keeps the cut-out apply_bump_alpha gave it). The table metal_relief.json (base bitmap path -> bump bitmap path) lists the pairs; a base
that several bumps share is baked with ONE of them (the one most surfaces use; the choice is in the tracker row F-BUMP-BAKE-METAL). Rocks, terrain, self-illuminated and display materials are not in it.
Offline numpy math: SH4ZAM has no Python/image-array equivalent.
"""
import json
from pathlib import Path

import numpy as np
from PIL import Image

import pvr_bump

LIGHT = (-0.55, 0.45, 0.70)   # tangent space toward the light, image upper left; normalised below
STRENGTH = 1.0
TABLE_PATH = Path(__file__).resolve().parent / "metal_relief.json"


def _light():
    L = np.array(LIGHT, np.float32)
    return L / np.linalg.norm(L)


def pairs():
    """base bitmap path (lower case) -> bump bitmap path (lower case)."""
    return json.loads(TABLE_PATH.read_text(encoding="utf-8"))["pairs"]


def relief_table(m):
    """Base bitmap tag index -> bump bitmap tag, for the pairs whose two tags this map has."""
    bitmaps = {t.path.lower(): t for t in m.find("bitm")}
    out = {}
    for base, bump in pairs().items():
        if base in bitmaps and bump in bitmaps:
            out[bitmaps[base].index] = bitmaps[bump]
    return out


def relief_scales(m):
    """#109: base bitmap tag index -> the senv 'bump map scale' of a shader drawing that pair (the bump repeats that many times across the base map; OpenCE
    rasterizer_xbox_environment.c scales the bump texcoords by it). Only pairs whose scale is not 1 are listed; the first shader found wins."""
    pairs_ = pairs()
    out = {}
    for t in m.find("senv"):
        n = t.node
        base, bump = n.get("base map"), n.get("bump map")
        if not base or not bump or not base.tag or not bump.tag or pairs_.get(base.path.lower()) != bump.path.lower():
            continue
        s = float(n.get("bump map scale") or 1.0)
        if s > 0.0 and abs(s - 1.0) > 1e-6:
            out.setdefault(base.tag.index, s)
    return out


def tile_normals(n, size, scale):
    """#109: n (h, w, 3) laid over size = (w, h) repeated `scale` times on each axis (one repeat resized to size / scale, tiled, cropped), renormalised."""
    w, h = size
    tw, th = max(1, int(round(w / scale))), max(1, int(round(h / scale)))
    one = np.stack([np.asarray(Image.fromarray(np.ascontiguousarray(n[..., k]), "F").resize((tw, th), Image.Resampling.LANCZOS)) for k in range(3)], -1)
    out = np.tile(one, (-(-h // th), -(-w // tw), 1))[:h, :w]
    return out / np.maximum(np.linalg.norm(out, axis=-1, keepdims=True), 1e-6)


def bump_normals(m, tag, size, morton_unswizzle, scale=1.0):
    """(h, w, 3) float32 unit normals of the bump bitmap's base level, resized to size = (w, h); scale != 1: repeated that many times (#109, relief_scales)."""
    bd = tag.node["bitmap data"][0]
    w, h = bd["width"], bd["height"]
    data = m.data[bd["pixel data offset"]:bd["pixel data offset"] + bd["pixel data size"]]
    idx = morton_unswizzle(data, w, h, 1)[..., 0] if bd["flags"] & 8 else np.frombuffer(data[:w * h], np.uint8).reshape(h, w)
    n = pvr_bump.normal_vectors(idx)
    if abs(scale - 1.0) > 1e-6:
        return tile_normals(n, size, scale)
    if (w, h) != size:
        n = np.stack([np.asarray(Image.fromarray(n[..., k], "F").resize(size, Image.Resampling.LANCZOS)) for k in range(3)], -1)
        n /= np.maximum(np.linalg.norm(n, axis=-1, keepdims=True), 1e-6)
    return n


def relief_intensity(n):
    """I per texel (h, w): 1 flat, below 1 where the surface turns away from the light."""
    L = _light()
    return np.clip(1.0 + STRENGTH * (n @ L - L[2]), 0.0, 1.0)


def apply_relief(img, normals):
    """The base map (RGBA) with colour x I, alpha as it was."""
    rgba = np.asarray(img.convert("RGBA"), np.float32)
    rgba[..., :3] *= relief_intensity(normals)[..., None]
    return Image.fromarray(np.clip(rgba + 0.5, 0, 255).astype(np.uint8), "RGBA")
