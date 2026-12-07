"""VQ PROTECT (convert_bitmaps.py, F-AR-DOT-VQ): a small detail one VQ codebook starves (the first person rifle's green dot) gets codebook entries of its
own. Its blocks weigh VQ_PROTECT_WEIGHT in the fit only; the indices still come from the real blocks. Synthetic checks, no retail data: same blob
size, the detail's error goes down, and every texture without a box keeps today's bytes."""
import sys
import unittest
from pathlib import Path

import numpy as np
from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import convert_bitmaps as cbm  # noqa: E402

SRC = (ROOT / "tools" / "assets" / "convert_bitmaps.py").read_text(encoding="utf-8")
BOX = (40 / 64, 20 / 64, 48 / 64, 26 / 64)   # x0, y0, x1, y1


def busy_with_dot(n=64):
    """busy grey-blue noise (more 2x2 blocks than codebook entries) with a small dim green dot close to it, as on the rifle: the fit shares its entries with the grey."""
    rng = np.random.default_rng(7)
    g = rng.integers(20, 120, (n, n)).astype(np.float32)
    rgba = np.stack([g, g * 0.9, g * 1.1, np.full_like(g, 255)], -1)
    d = g[20:26, 40:48]
    rgba[20:26, 40:48, :3] = np.stack([d * 0.8, d * 1.3, d * 0.7], -1)
    return Image.fromarray(np.clip(rgba, 0, 255).astype(np.uint8), "RGBA")


def encode(img, protect=None):
    px = [cbm.pack_pixels(np.asarray(lv), cbm.FMT_565) for lv in cbm.mip_chain(img, img.size[0], None)]
    return cbm.vq_encode(px, cbm.FMT_565, None, cbm.VQ_KMEANS_ITERS, protect)


class VqProtect(unittest.TestCase):
    def test_no_box_keeps_todays_bytes(self):
        img = busy_with_dot()
        px = [cbm.pack_pixels(np.asarray(lv), cbm.FMT_565) for lv in cbm.mip_chain(img, 64, None)]
        self.assertEqual(encode(img), cbm.vq_encode(px, cbm.FMT_565, None, cbm.VQ_KMEANS_ITERS))   # protect=None is the old call
        self.assertEqual(encode(img, ()), encode(img))   # an empty box list too

    def test_the_dot_keeps_its_colour(self):
        img = busy_with_dot()
        ref = np.asarray(img)[..., :3].astype(float)
        today, fixed = encode(img), encode(img, (BOX,))
        self.assertEqual(len(today), len(fixed))   # same size: 0 VRAM
        err = {k: np.abs(cbm.decode_vq565_level0(b, 64).astype(float) - ref).mean(-1) for k, b in (("today", today), ("fixed", fixed))}
        self.assertLess(err["fixed"][20:26, 40:48].mean(), 0.75 * err["today"][20:26, 40:48].mean())   # 8.09 -> 5.00
        self.assertLess(err["fixed"].mean(), 1.05 * err["today"].mean())   # the whole map loses little: 5.89 -> 6.04

    def test_table_and_wiring(self):
        self.assertEqual(list(cbm.VQ_PROTECT), ["weapons\\assault rifle\\fp\\bitmaps\\assault rifle_fp"])
        self.assertEqual(cbm.VQ_PROTECT_WEIGHT, 64)
        self.assertIn("protect = VQ_PROTECT.get(tag.path.lower()) if bi == 0 else None", SRC)
        self.assertIn("blob = vq_encode(px, fmt, grey_px, iters_, protect)", SRC)
        self.assertIn("elif DITHER_BAKE and not dither_excluded(tag.path)", SRC)   # no dither on a protected map


if __name__ == "__main__":
    unittest.main()
