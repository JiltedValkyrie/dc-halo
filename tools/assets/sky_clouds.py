"""Sky cloud composites: the product of a cloud shader's two maps, baked once so the one-texture PVR can draw it.

A b30 / d40 cloud shader (`convert_bsp.sky_composite`) multiplies a cover mask (white, alpha = the swirl of cloud and the clear sky between) with a
cloud picture that tiles `scale` times over the same uv (OpenCE shader_transparent_chicago_preprocessor.c :162-198: map 0's multiply feeds stage 1).
The composite is a SIDE px square: RGB = the picture tiled `scale` times and box filtered down, alpha = the mask's alpha times the picture's. It
replaces the picture's own base map for that shader (bitmaps.pak entry of the picture tag at data index convert_bsp.SKY_COMPOSITE_BASE + scale) and
the sky model's uv carries no scale for it (convert_bsp.sky_uv_scale). Dreamcast departures: the picture's detail is averaged over its tiles (about
3x at scale 6) and its u scroll (30 s period on b30) is not drawn.
"""
from types import SimpleNamespace

import numpy as np
from PIL import Image

import convert_bsp as cb

SIDE = 256   # the same size as the picture tile it replaces: no extra VRAM


def scan(m):
    """{picture tag index: {data index: (mask tag, scale)}} of every sky cloud shader of the map."""
    out = {}
    for t in m.find("schi"):
        path = str(t.path)
        if not path.startswith("sky\\"):
            continue
        composite = cb.sky_composite(SimpleNamespace(tag=t, cls=t.cls, path=path))
        if composite:
            picture, mask, scale, data_index = composite
            previous = out.setdefault(picture.index, {}).get(data_index)
            if previous and previous[0].index != mask.index:
                raise ValueError(f"sky composites of {picture.path} at scale {scale} use two masks")
            out[picture.index][data_index] = (mask, scale)
    return out


def mask_rows(m, mask):
    """The cover mask's alpha as rows of 0..1 floats (sky_cloud_mesh: sampled per vertex), None when the map cannot be decoded."""
    import convert_bitmaps as cbm
    k = cbm.decode(m, mask.node["bitmap data"][0])
    if k is None:
        return None
    return (np.asarray(k.convert("RGBA").split()[3], np.float32) / 255.0).tolist()


def make(m, picture, mask, scale, side=SIDE):
    """The composite as an RGBA PIL image, or None when a map cannot be decoded."""
    import convert_bitmaps as cbm
    p = cbm.decode(m, picture.node["bitmap data"][0])
    k = cbm.decode(m, mask.node["bitmap data"][0])
    if p is None or k is None:
        return None
    p = p.convert("RGBA")
    w, h = p.size
    tiled = Image.new("RGBA", (w * scale, h * scale))
    for y in range(scale):
        for x in range(scale):
            tiled.paste(p, (x * w, y * h))
    tiled = np.asarray(tiled.resize((side, side), Image.BOX))
    cover = np.asarray(k.convert("RGBA").split()[3].resize((side, side), Image.BILINEAR), np.float32)
    alpha = cover * tiled[..., 3].astype(np.float32) / 255.0
    return Image.fromarray(np.dstack([tiled[..., :3], np.rint(alpha).astype(np.uint8)]), "RGBA")
