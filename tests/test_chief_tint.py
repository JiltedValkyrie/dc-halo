"""convert_bitmaps.apply_tint: the Chief's olive change colour baked into his silver map, duller and a little darker than the tag colour times
1.2 (user side by side with the Xbox, 2026-10-21: same hue, saturation 0.39 against 0.31)."""
from pathlib import Path
import colorsys
import sys
import unittest
from unittest import mock

import numpy as np
from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import convert_bitmaps as cbm  # noqa: E402

OLIVE = (0.341, 0.404, 0.145)   # characters\cyborg\cyborg change colors[c] (a10)


def tint_of(gain, sat, grey=160):
    img = Image.fromarray(np.full((4, 4, 4), (grey, grey, grey, 255), np.uint8), "RGBA")
    with mock.patch.object(cbm, "cbm_decode_mask", return_value=np.ones((4, 4), np.float32)), \
            mock.patch.object(cbm, "TINT_GAIN", gain), mock.patch.object(cbm, "TINT_SAT", sat):
        out = np.asarray(cbm.apply_tint(None, img, (None, OLIVE))).astype(float)
    return out[0, 0, :3]


class TintTests(unittest.TestCase):
    def test_the_bake_is_duller_and_darker_than_before(self):
        old = tint_of(1.2, 1.0)
        new = tint_of(cbm.TINT_GAIN, cbm.TINT_SAT)
        h_old, s_old, v_old = colorsys.rgb_to_hsv(*(old / 255))
        h_new, s_new, v_new = colorsys.rgb_to_hsv(*(new / 255))
        self.assertLess(s_new, s_old * 0.95)    # less neon
        self.assertLess(v_new, v_old)           # not brighter
        self.assertAlmostEqual(h_new, h_old, delta=0.03)   # still the same olive hue, within about 10 degrees
        self.assertAlmostEqual(new[1] / new[0], old[1] / old[0], delta=0.08)   # green over red stays near the 1.16 both screenshots show

    def test_full_saturation_keeps_the_old_colour(self):
        np.testing.assert_allclose(tint_of(1.2, 1.0), np.clip(160 * np.array(OLIVE) * 1.2, 0, 255), atol=1.0)

    def test_the_mask_still_picks_where_it_applies(self):
        img = Image.fromarray(np.full((2, 2, 4), (160, 160, 160, 255), np.uint8), "RGBA")
        mask = np.array([[1.0, 0.0], [0.0, 1.0]], np.float32)
        with mock.patch.object(cbm, "cbm_decode_mask", return_value=mask):
            out = np.asarray(cbm.apply_tint(None, img, (None, OLIVE)))
        self.assertTrue((out[0, 1, :3] == 160).all() and (out[1, 0, :3] == 160).all())
        self.assertTrue((out[0, 0, :3] != 160).any())


if __name__ == "__main__":
    unittest.main()
