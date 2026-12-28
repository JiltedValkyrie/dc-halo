"""F-BUMP-BAKE-METAL (2026-11-05: the live bump pass goes, the relief is pre-baked): the bump relief of the metal panel family baked into the base map.
F-RELIEF-BAKE-B21 (2026-11-22: "bake the 128 normal on the 256"): on the CAMPAIGN maps (CAMPAIGN_MAPS, the maps the torch normal map C lights) the picture under C holds the relief of the SAME normal map.
Every other map (the 13 multiplayer maps, c40) keeps the old bake byte for byte (no normal map work in multiplayer, the crossplay look must not move): the old key light, STRENGTH, LANCZOS resize and
round(w / scale) tile, and the pairs of the "pairs" table only. Every function that bakes takes the map id; no map id (None) = the old bake.

CAMPAIGN bake. The depth and the formula are the ones maintainers approved on the b30 `metal plate floor` (three_looks, 2026-11-05) and the key light is the soft one maintainers approved on the a50 Covenant floor (preview a50_055, 2026-11-22):
    I = clamp(1 + STRENGTH * (dot(n_bump, L) - dot(n_geom, L)), 0, 1),  texel = diffuse x I     (n_geom = (0, 0, 1))
L is tangent space, toward the light: (0, 0.5, 0.85), soft and straight along the image's y axis, STRENGTH 0.55 (one constant). The bump bitmap's palette (pvr_bump.VECTOR_PALETTE, OpenCE bitmaps.c
global_vector_palette) has +x = image right and +y = image UP. The light sits in the texture, so it follows the texture's u/v axes, not the world. Flat texel = 1, dark only.
Source: the bump bitmap's TOP level at its own size (the runtime pass only had 64 x 64), sampled BILINEAR (no 64 px step, no filter ringing) at the base map's source size, exactly `scale` repeats
across the base (the shader's bump map scale, OpenCE rasterizer_xbox_environment.c scales the bump texcoords by it): u = x / W * scale, wrapping, so the repeat lines up with the base tile at any
scale, a power of two or not (a50 cor floor 6.0: 128 px normal over 42.7 px a repeat). Point sampled (MAX_TAPS 1, the approved look); MAX_TAPS > 1 area averages a repeat that covers fewer base texels than
the normal has (softer). The pairs: "pairs" + "campaign_pairs" (the pictures C draws that the old table did not hold).

OLD bake (every other map): LEGACY_LIGHT (-0.55, 0.45, 0.70) at LEGACY_STRENGTH 1.0 (the image's upper left, approved 2026-11-05), the normals resized (Cartesian, LANCZOS) to the base map's source size and
renormalised, a pair drawn with a bump map scale repeated round(w / scale) px wide and cropped (tile_normals), the "pairs" table only.

Alpha is never touched (an alpha tested base keeps the cut-out apply_bump_alpha gave it). The table metal_relief.json (base bitmap path -> bump bitmap path) lists the pairs; a base
that several bumps share is baked with ONE of them (the one most surfaces use; the choice is in the tracker row F-BUMP-BAKE-METAL). Self-illuminated and display materials are not in it.
Offline numpy math: SH4ZAM has no Python/image-array equivalent.
"""
import json
from pathlib import Path

import numpy as np
from PIL import Image

import pvr_bump

CAMPAIGN_MAPS = frozenset(("a10", "a30", "a50", "b30", "b40", "c10", "c20", "d20", "d40"))   # = torch_bump.MAPS (tests/test_metal_relief.py checks it)
LIGHT = (0.0, 0.5, 0.85)   # campaign: tangent space toward the light, soft, along the image y axis (a50 preview a50_055, 2026-11-22); normalised below
STRENGTH = 0.55
LEGACY_LIGHT = (-0.55, 0.45, 0.70)   # every other map: tangent space toward the light, image upper left; normalised below
LEGACY_STRENGTH = 1.0
MAX_TAPS = 1   # per axis: 1 = point sampled bilinear (the look maintainers approved on the a50 preview); N = a repeat with fewer base texels than the normal map is the mean of up to N x N taps a texel
TABLE_PATH = Path(__file__).resolve().parent / "metal_relief.json"


def campaign(map_id):
    """True for the maps that take the campaign bake (CAMPAIGN_MAPS); None and every other id take the old one."""
    return map_id in CAMPAIGN_MAPS


def _light(map_id=None):
    L = np.array(LIGHT if campaign(map_id) else LEGACY_LIGHT, np.float32)
    return L / np.linalg.norm(L)


def pairs(map_id=None):
    """base bitmap path (lower case) -> bump bitmap path (lower case); a campaign map also gets the "campaign_pairs"."""
    table = json.loads(TABLE_PATH.read_text(encoding="utf-8"))
    return {**table["pairs"], **table.get("campaign_pairs", {})} if campaign(map_id) else dict(table["pairs"])


def relief_table(m, map_id=None):
    """Base bitmap tag index -> bump bitmap tag, for the pairs whose two tags this map has."""
    bitmaps = {t.path.lower(): t for t in m.find("bitm")}
    out = {}
    for base, bump in pairs(map_id).items():
        if base in bitmaps and bump in bitmaps:
            out[bitmaps[base].index] = bitmaps[bump]
    return out


def relief_scales(m, map_id=None):
    """#109: base bitmap tag index -> the senv 'bump map scale' of a shader drawing that pair (the bump repeats that many times across the base map; OpenCE
    rasterizer_xbox_environment.c scales the bump texcoords by it). Only pairs whose scale is not 1 are listed; the first shader found wins."""
    pairs_ = pairs(map_id)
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
    """OLD bake, #109: n (h, w, 3) laid over size = (w, h) repeated `scale` times on each axis (one repeat resized to size / scale, tiled, cropped), renormalised."""
    w, h = size
    tw, th = max(1, int(round(w / scale))), max(1, int(round(h / scale)))
    one = np.stack([np.asarray(Image.fromarray(np.ascontiguousarray(n[..., k]), "F").resize((tw, th), Image.Resampling.LANCZOS)) for k in range(3)], -1)
    out = np.tile(one, (-(-h // th), -(-w // tw), 1))[:h, :w]
    return out / np.maximum(np.linalg.norm(out, axis=-1, keepdims=True), 1e-6)


def scaled_normals(n, size, scale=1.0):
    """CAMPAIGN bake: n (h, w, 3) unit normals laid over size = (w, h) exactly `scale` times on each axis: bilinear, u = x / W * scale wrapping (so the base tile wraps seamlessly at any scale), renormalised.
    MAX_TAPS > 1: a repeat with fewer base texels than the normal map has (k = ceil(normal texels / texels a repeat), at most MAX_TAPS) is the mean of k x k bilinear taps a texel. scale 1 and equal sizes: n itself."""
    h0, w0 = n.shape[:2]
    W, H = size

    def axis(count, n0):
        k = int(min(MAX_TAPS, max(1, np.ceil(n0 * scale / count))))
        u = (((np.arange(count * k) + 0.5) / (count * k) * scale) % 1.0) * n0 - 0.5
        i0 = np.floor(u).astype(int)
        f = (u - i0).astype(np.float32)
        return k, i0 % n0, (i0 + 1) % n0, f
    kx, x0, x1, fx = axis(W, w0)
    ky, y0, y1, fy = axis(H, h0)
    row = n[:, x0] * (1.0 - fx)[None, :, None] + n[:, x1] * fx[None, :, None]            # (h0, W kx, 3)
    big = row[y0] * (1.0 - fy)[:, None, None] + row[y1] * fy[:, None, None]               # (H ky, W kx, 3)
    out = big.reshape(H, ky, W, kx, 3).mean(axis=(1, 3))
    return (out / np.maximum(np.linalg.norm(out, axis=-1, keepdims=True), 1e-6)).astype(np.float32)


def bump_normals(m, tag, size, morton_unswizzle, scale=1.0, map_id=None):
    """(h, w, 3) float32 unit normals of the bump bitmap's base level over size = (w, h): a campaign map at its own size, bilinear, exactly `scale` repeats (scaled_normals); any other map the old way
    (LANCZOS resize, tile_normals for scale != 1)."""
    bd = tag.node["bitmap data"][0]
    w, h = bd["width"], bd["height"]
    data = m.bitmap_bytes(bd) if hasattr(m, "bitmap_bytes") else m.data[bd["pixel data offset"]:bd["pixel data offset"] + bd["pixel data size"]]
    if bd["format"] == "p8 bump":
        idx = morton_unswizzle(data, w, h, 1)[..., 0] if bd["flags"] & 8 else np.frombuffer(data[:w * h], np.uint8).reshape(h, w)
        n = pvr_bump.normal_vectors(idx)
    else:
        from convert_bitmaps import decode_raw
        img = decode_raw(m, bd)
        if img is None:
            raise ValueError(f"unsupported bump format {bd['format']} for {tag.path}")
        rgb = np.asarray(img.convert("RGB"), dtype=np.float32) / 127.5 - 1.0
        n = rgb / np.maximum(np.linalg.norm(rgb, axis=-1, keepdims=True), 1e-6)
    if campaign(map_id):
        return scaled_normals(n, size, scale)
    if abs(scale - 1.0) > 1e-6:
        return tile_normals(n, size, scale)
    if (w, h) != size:
        n = np.stack([np.asarray(Image.fromarray(n[..., k], "F").resize(size, Image.Resampling.LANCZOS)) for k in range(3)], -1)
        n /= np.maximum(np.linalg.norm(n, axis=-1, keepdims=True), 1e-6)
    return n


def relief_intensity(n, map_id=None):
    """I per texel (h, w): 1 flat, below 1 where the surface turns away from the light (the campaign key light, or the old one)."""
    L = _light(map_id)
    return np.clip(1.0 + (STRENGTH if campaign(map_id) else LEGACY_STRENGTH) * (n @ L - L[2]), 0.0, 1.0)


def apply_relief(img, normals, map_id=None):
    """The base map (RGBA) with colour x I, alpha as it was."""
    rgba = np.asarray(img.convert("RGBA"), np.float32)
    rgba[..., :3] *= relief_intensity(normals, map_id)[..., None]
    return Image.fromarray(np.clip(rgba + 0.5, 0, 255).astype(np.uint8), "RGBA")
