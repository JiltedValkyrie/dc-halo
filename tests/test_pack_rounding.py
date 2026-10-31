"""Sky cloud composites are packed with round-to-nearest (tools/assets/convert_bitmaps.py pack_pixels_rounded): truncation sent every value up to 15/255 (4444) to 0, so a dim, thin
cloud layer lost its alpha and colour (the bake crush from her 2026-10-25 note). The other bitmaps keep pack_pixels."""
import sys
import unittest
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools" / "assets"))
import convert_bitmaps as cbm  # noqa: E402


def px(v, a=255):
    return np.array([[[v, v, v, a]]], dtype=np.uint8)


class RoundedPack(unittest.TestCase):
    def test_dead_zone_halves(self):
        for fmt in (cbm.FMT_4444,):
            for v in range(0, 9):
                self.assertEqual(int(cbm.pack_pixels_rounded(px(v, 255), fmt)[0, 0]) & 0xF, 0, v)   # blue nibble: 0..8 -> 0
            self.assertEqual(int(cbm.pack_pixels_rounded(px(9), cbm.FMT_4444)[0, 0]) & 0xF, 1)    # 9/255 -> 1/15 (truncation: 0 until 16)
            self.assertEqual(int(cbm.pack_pixels(px(15), cbm.FMT_4444)[0, 0]) & 0xF, 0)           # truncation still crushes 15
            self.assertEqual(int(cbm.pack_pixels_rounded(px(15), cbm.FMT_4444)[0, 0]) & 0xF, 1)

    def test_full_scale_and_alpha_survive(self):
        self.assertEqual(int(cbm.pack_pixels_rounded(px(255), cbm.FMT_4444)[0, 0]), 0xFFFF)
        self.assertEqual(int(cbm.pack_pixels_rounded(px(0, 0), cbm.FMT_4444)[0, 0]), 0x0000)
        self.assertEqual(int(cbm.pack_pixels_rounded(px(255), cbm.FMT_565)[0, 0]), 0xFFFF)
        self.assertEqual((int(cbm.pack_pixels_rounded(px(255), cbm.FMT_1555)[0, 0]) >> 15) & 1, 1)
        a = cbm.pack_pixels_rounded(px(100, 8), cbm.FMT_4444)
        self.assertEqual(int(a[0, 0]) >> 12, 0)   # alpha 8/255 -> 0 (nearest), 9 -> 1: the dead zone is 8, not 16
        self.assertEqual(int(cbm.pack_pixels_rounded(px(100, 9), cbm.FMT_4444)[0, 0]) >> 12, 1)

    def test_worst_error_halves(self):
        ramp = np.arange(256, dtype=np.uint8)
        img = np.stack([ramp, ramp, ramp, np.full(256, 255, np.uint8)], -1)[None]
        worst = {}
        for fn in (cbm.pack_pixels, cbm.pack_pixels_rounded):
            g = ((fn(img, cbm.FMT_4444)[0] >> 4) & 0xF).astype(float) * 255.0 / 15.0
            worst[fn.__name__] = float(np.abs(g - ramp).max())
            self.assertLess(abs(float((g - ramp).mean())), 0.6)   # neither has a mean bias
        self.assertGreaterEqual(worst["pack_pixels"], 15.0)
        self.assertLessEqual(worst["pack_pixels_rounded"], 8.0)

    def test_only_the_sky_composite_uses_it(self):
        src = (Path(__file__).resolve().parents[1] / "tools" / "assets" / "convert_bitmaps.py").read_text(encoding="utf-8")
        i = src.index("def sky_composite_entry(")
        self.assertIn("pack_pixels_rounded(", src[i:i + 900])
        # its definition, the sky composite's use, and the two "round" candidates of the DITHER BAKE (dither_vq_choice, dither_vq_blended_choice: the baker keeps the best of
        # today's truncating pack / round / dither for opaque 565 and (behind DITHER_BLENDED) blended 4444 gradients); every other bitmap still truncates
        self.assertEqual(src.count("pack_pixels_rounded("), 4)
        self.assertIn('"round": [pack_pixels_rounded(a, fmt) for a in imgs]', src)


if __name__ == "__main__":
    unittest.main()
