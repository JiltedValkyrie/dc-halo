"""F-RING-RELIEF: the baked relief of the title ring (hull 1024x512, land 1024x64), and its star glint. Her ask 2026-11-02; numbers from Cortana's bake.

Hull shade art: tools/assets/data/ring_hull_shade.png, grey 8 bit, authored only. S = v / 255 * 3. Game pixels are read at build time, never committed.
"""
from pathlib import Path

import numpy as np
from PIL import Image

RELIEF_K = 1.0   # 1.0 full, 0.5 soft (hull only): the fallback if the boot shimmers
SHADE = Path(__file__).resolve().parent / "data" / "ring_hull_shade.png"
GLINT_POINT = (29.347, -9.421, 18.848)   # the rim vertex on the sun flare direction side (sky light 0, yaw -30 pitch 70, render_sky.c:62-70)
LUMA = np.array((.299, .587, .114), np.float32)


def blur(a, passes, radius):
    for _ in range(passes):
        for axis in (0, 1):
            s = a.copy()
            for k in range(1, radius + 1): s = s + np.roll(a, k, axis) + np.roll(a, -k, axis)
            a = s / (2 * radius + 1)
    return a


def shaded(t, g):
    g = g[..., None]
    def out(m): return np.clip(t * m * np.minimum(g, 1) + np.maximum(g - 1, 0) * m * (.28 + t * .6), 0, 1)
    m = 1.0
    for _ in range(12): m *= float((t @ LUMA).mean()) / max(float((out(m) @ LUMA).mean()), 1e-6)
    return out, m


def hull(t, k=None):
    k = RELIEF_K if k is None else k
    s = np.asarray(Image.open(SHADE).convert("L"), np.float32) / 255 * 3
    gy, gx = np.gradient(blur(t.mean(2), 2, 2))
    g = 1 + (s * (1 + np.clip((.62 * gx + .78 * gy) * 3, -.35, .35)) - 1) * k
    out, m = shaded(t, g)
    return out(m * (1.04 + .2 * k))   # 1.24 at k 1, 1.14 at k 0.5


def land(t):
    a = np.clip((t[..., 1] - t[..., 2]) * 6 + .4, 0, 1) * (1 - np.clip((t.min(2) - .45) * 5, 0, 1))
    gy, gx = np.gradient(blur(a, 2, 1) * 3)
    out, m = shaded(t, np.clip(1 + (.62 * gx + .78 * gy) * .9, .55, 1.45))
    return out(m)


def apply(image):
    """RGBA image of the ring's hull or land -> the same with relief, alpha kept; any other size unchanged."""
    if image.size == (1024, 512): fn = hull
    elif image.width == 16 * image.height and image.width >= 1024:   # the land's source is larger: Scene.texture's own halving, first
        image, fn = image.resize((1024, 64), Image.Resampling.LANCZOS), land
    else: return image
    a = np.asarray(image.convert("RGBA"), np.float32) / 255
    rgb = np.floor(fn(a[..., :3]) * 255 + .5).astype(np.uint8)
    return Image.fromarray(np.dstack((rgb, (a[..., 3] * 255 + .5).astype(np.uint8))), "RGBA")


def glint_levels():
    """32x32 star, levels 0..15, row order."""
    y, x = np.mgrid[0:32, 0:32].astype(np.float64)
    g = np.exp(-((x - 15.5) / 7) ** 2 - ((y - 15.5) / .8) ** 2) + np.exp(-((y - 15.5) / 5) ** 2 - ((x - 15.5) / .8) ** 2)
    return np.round(np.clip(g, 0, 1) * 15).astype(np.uint8)
