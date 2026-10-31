#!/usr/bin/env python3
"""Halo ring water sheen (docs/archive/graphics/SPACE_RENDERING.md "Ring water sheen", docs/archive/campaign/MAPS.md "Sky ring sheen").

x10 ring (scenery\\halo\\halo, the cutscene object): OpenCE draws `halo inner ring` (soso) with its cube reflection `cubemap halo`, perpendicular
brightness 1, parallel 1, cutoff 0 (rasterizer_xbox_models.c:1748-1761: reflection_fraction 1), masked PER PIXEL by the multipurpose map RED
(white on the oceans). The port's per vertex mask (env_reflect.part_vertex_mask) cannot follow it: the inner ring is 145 vertex columns by 2 rows
over six repeats of a 2048 x 128 map, about 85 mask texels per column. Dreamcast adaptation: one additive pass with the RED channel as its own
texture (this module's mask, bitmaps.pak data index MASK_DATA_INDEX of the multipurpose tag), the vertex colour the OpenCE reflection colour at the
vertex (env_reflect.h env_vertex: tints, Fresnel) times the sphere map sampled along the reflected view (env_probe.h). The glint is Gouraud
between vertices instead of per pixel; the coastlines are the mask's. Always drawn, no video setting (the user's ruling 2026-10-20).

Sky rings (the arch of a30, a50, b30, d20, d40 skies): NOT OpenCE. Each is a sotr, alpha blend, one painted map, no cube and no mask; the user
asked for a sheen anyway (2026-10-20), fixed at the BASIC kind (no reflected image), whatever the reflection settings. Invented here:
  mask   the ring's painted map, per UV island of the ring's own triangles: texels bluer and darker than that island's median (water), faded over
         the island's border (the blue rim walls) and off on a haze island (median brightness above HAZE); blurred, MASK_DATA_INDEX of the ring map
  colour the sky tag's outdoor fog colour (the horizon the water would mirror) times the x10 inner ring's own tints (Fresnel between them),
         at SKY_STRENGTH; the panels face the camera, so the runtime bakes it per vertex once at sky load (src/level.c gsky_load)."""
import sys
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFilter

sys.path.insert(0, str(Path(__file__).resolve().parent))

import convert_bsp as cb  # noqa: E402
import env_reflect as er  # noqa: E402

ENV_LEVEL_RING = 5        # src/env_levels.h ENV_LEVEL_RING: the masked x10 pass
ENV_LEVEL_SKY_RING = 6    # src/env_levels.h ENV_LEVEL_SKY_RING: the invented sky sheen
MASK_DATA_INDEX = 0xF0    # bitmaps.pak data index of a derived sheen mask (src/env_levels.h ENV_MASK_DATA_INDEX)
X10_MODEL = "scenery\\halo\\halo"
X10_SHADER = "scenery\\halo\\shaders\\halo inner ring"
RING_SPEC = er.EnvSpec(ENV_LEVEL_RING, False, False, (X10_MODEL,))
SKY_SPEC = er.EnvSpec(ENV_LEVEL_SKY_RING, False, False, None)
X10_PERP = (0.6000000238418579, 0.5882350206375122, 0.7607839703559875)   # a10 `halo inner ring` perpendicular tint
X10_PARA = (1.0, 0.9843140244483948, 0.9843140244483948)                  # its parallel tint
SKY_STRENGTH = 0.4        # both brightnesses of the invented sky sheen
HAZE = 0.7                # an island this bright (median) is atmosphere, not ground: no sheen
RING_MASK_SIDE = 256
SKY_MASK_SIDE = 128
_SKIES = {}


def sky_models(m):
    """model tag index -> the first sky tag that names it."""
    key = id(m)
    if key not in _SKIES:
        out = {}
        for t in (m.find("sky ") if hasattr(m, "find") else ()):   # a test's stand-in map has no tag table
            if t.node["model"] and t.node["model"].tag:
                out.setdefault(t.node["model"].tag.index, t)
        _SKIES[key] = out
    return _SKIES[key]


def is_sky_ring(shader):
    return bool(shader) and shader.cls in ("sotr", "schi") and shader.path.split("\\")[-1].startswith("ring")


def env_source(m, model_tag, shader):
    """(soso or stand-in, cube tag or None, EnvSpec, mask bitmap tag) for a ring sheen shader of this model, else None."""
    if not shader or not getattr(shader, "tag", None):
        return None
    if model_tag.path == X10_MODEL and shader and shader.path == X10_SHADER:
        src = er.reflection_cube_source(shader, "soso")
        mp = src[0]["multipurpose map"] if src else None
        return (*src, RING_SPEC, mp.tag.index) if src and mp and mp.tag else None
    sky = sky_models(m).get(model_tag.index)
    if sky is None or not is_sky_ring(shader):
        return None
    base = cb.base_map(shader)[0]
    if base is None:
        return None
    fog = sky.node["outdoor fog color"]
    stand_in = {"perpendicular tint color": [fog[k] * X10_PERP[k] for k in range(3)], "perpendicular brightness": SKY_STRENGTH,
                "parallel tint color": [fog[k] * X10_PARA[k] for k in range(3)], "parallel brightness": SKY_STRENGTH,
                "reflection falloff distance": 0.0, "reflection cutoff distance": 0.0, "multipurpose map": None}
    return stand_in, None, SKY_SPEC, base


def ring_mask(m, mp_tag):
    import convert_bitmaps as cbm
    img = cbm.decode(m, mp_tag.node["bitmap data"][0])
    return None if img is None else Image.fromarray(np.asarray(img)[..., 0].copy(), "L")


def sky_mask(m, model_tag, shader_index, ring_tag):
    import convert_bitmaps as cbm
    import convert_models as cm
    img = cbm.decode(m, ring_tag.node["bitmap data"][0])
    if img is None:
        return None
    a = np.asarray(img).astype(np.float64) / 255.0
    H, W = a.shape[:2]
    n = model_tag.node
    us, vs = n["base map u scale"] or 1.0, n["base map v scale"] or 1.0
    label = Image.new("I", (W, H), 0)
    draw = ImageDraw.Draw(label)
    islands = 0
    for g in n["geometries"]:
        for p in g["parts"]:
            if p["shader index"] != shader_index or not p["vertex count"] or not p["triangle count"]:
                continue
            v, tris = cm.read_part(m, p)
            uv = v["uv"].astype(np.float64) / 32767.0 * [us, vs]
            key = [tuple(np.round(x, 4)) for x in uv]
            t = np.array(tris).reshape(-1, 3)
            parent = list(range(len(t)))

            def find(x):
                while parent[x] != x:
                    parent[x] = parent[parent[x]]
                    x = parent[x]
                return x
            owner = {}
            for i, tri in enumerate(t):   # triangles sharing a uv corner are one island
                for k in tri:
                    if key[k] in owner:
                        parent[find(i)] = find(owner[key[k]])
                    else:
                        owner[key[k]] = i
            roots = {}
            for i, tri in enumerate(t):
                lab = roots.setdefault(find(i), islands + len(roots) + 1)
                draw.polygon([(uv[k, 0] % 1.0 * W, uv[k, 1] % 1.0 * H) for k in tri], fill=lab)
            islands += len(roots)
    lab = np.asarray(label)
    r, g, b = a[..., 0], a[..., 1], a[..., 2]
    lum = a[..., :3].mean(-1)
    blue = b - (r + g) / 2.0
    edge = max(3, (W // 64) | 1)
    mask = np.zeros((H, W))
    for island in range(1, islands + 1):
        sel = lab == island
        if sel.sum() < 64 or np.median(lum[sel]) > HAZE:
            continue
        b50, b90 = np.percentile(blue[sel], [50, 90])
        l10, l50 = np.percentile(lum[sel], [10, 50])
        water = np.clip((blue - b50) / max(b90 - b50, 1e-3) + 0.5, 0, 1) * np.clip((l50 - lum) / max(l50 - l10, 1e-3) + 0.5, 0, 1)
        inner = np.asarray(Image.fromarray((sel * 255).astype(np.uint8)).filter(ImageFilter.MinFilter(edge)).filter(ImageFilter.GaussianBlur(edge / 2))) / 255.0
        mask[sel] = (water * inner)[sel]
    mask = np.asarray(Image.fromarray((mask * 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(1.5))) * (lab > 0)
    return Image.fromarray(mask.astype(np.uint8), "L")


def mask_sources(m):
    """bitmap tag index -> (side, make() -> "L" image or None): every derived sheen mask of the map (convert_bitmaps.py MASK_DATA_INDEX entries)."""
    out = {}
    for t in m.find("mode"):
        for i, s in enumerate(t.node["shaders"]):
            src = env_source(m, t, s["shader"])
            if not src or src[3] in out:
                continue
            tag = m.tags[src[3]]
            if src[2] is RING_SPEC:
                out[src[3]] = (RING_MASK_SIDE, lambda tag=tag: ring_mask(m, tag))
            else:
                out[src[3]] = (SKY_MASK_SIDE, lambda t=t, i=i, tag=tag: sky_mask(m, t, i, tag))
    return out
