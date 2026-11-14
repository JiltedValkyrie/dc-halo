"""convert_bitmaps.opaque_flatten: an opaque_at_runtime map (RGB565, alpha never read) is resized with alpha 255, so an alpha 0 texel with lit RGB stays lit
(PIL premultiplies RGBA in resize: cell01_ground / cell02_ground changed 50 % of their texels). Synthetic images, no retail data."""
import re
import sys
import unittest
from pathlib import Path

import numpy as np
from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import convert_bitmaps as cbm  # noqa: E402

LIT = (200, 120, 40)


def checker(alpha0_every=2):
    """64x64: a lit RGB everywhere; alpha 0 on whole 8 px blocks (a checker of them), 255 elsewhere: a block's resize has no alpha to weight its RGB."""
    px = np.zeros((64, 64, 4), np.uint8)
    px[..., :3] = LIT
    px[..., 3] = 255
    yy, xx = np.indices((64, 64))
    px[((yy // 8 + xx // 8) % alpha0_every) == 0, 3] = 0
    return Image.fromarray(px, "RGBA")


class Flatten(unittest.TestCase):
    def test_alpha_0_lit_texel_stays_lit_through_the_bake_resize(self):
        for img in cbm.mip_chain(cbm.opaque_flatten(checker()), 32):
            rgb = np.asarray(img)[..., :3].reshape(-1, 3)
            self.assertTrue((np.abs(rgb.astype(int) - LIT) <= 1).all(), "every level keeps the lit colour")

    def test_without_it_pil_premultiplies_the_lit_texels_dark(self):
        """The control: the same image through mip_chain unflattened is dark (this is what the fix removes)."""
        rgb = np.asarray(cbm.mip_chain(checker(), 32)[0])[..., :3].reshape(-1, 3)
        self.assertGreater(np.abs(rgb.astype(int) - LIT).max(), 100)

    def test_result_is_opaque_rgba_and_the_rgb_is_unchanged_at_size(self):
        src = checker()
        out = cbm.opaque_flatten(src)
        self.assertEqual(out.mode, "RGBA")
        a = np.asarray(out)
        self.assertEqual(a[..., 3].min(), 255)
        self.assertTrue((a[..., :3] == np.asarray(src)[..., :3]).all())

    def test_p_and_la_modes_do_not_crash(self):
        p = Image.new("P", (16, 16))
        p.putpalette([10, 20, 30] * 256)
        la = Image.new("LA", (16, 16), (90, 0))
        for img in (p, la, Image.new("RGB", (8, 8), LIT), Image.new("L", (8, 8), 7)):
            out = cbm.opaque_flatten(img)
            self.assertEqual(out.mode, "RGBA")
            self.assertEqual(np.asarray(out)[..., 3].min(), 255)
        self.assertEqual(tuple(np.asarray(cbm.opaque_flatten(p))[0, 0]), (10, 20, 30, 255))
        self.assertEqual(tuple(np.asarray(cbm.opaque_flatten(la))[0, 0]), (90, 90, 90, 255))


class Branch(unittest.TestCase):
    """Cut-out and blended textures cannot reach the branch: the gate is opaque_at_runtime (the list) behind `a.min() >= 250` false."""

    def setUp(self):
        self.saved = (cbm.MAP_ID, cbm.OPAQUE_AT_RUNTIME)
        cbm.MAP_ID, cbm.OPAQUE_AT_RUNTIME = "a30", frozenset({7})

    def tearDown(self):
        cbm.MAP_ID, cbm.OPAQUE_AT_RUNTIME = self.saved

    def test_only_a_listed_default_base_reaches_the_branch(self):
        self.assertTrue(cbm.opaque_at_runtime(7, "default", 0, None, None))
        self.assertFalse(cbm.opaque_at_runtime(8, "default", 0, None, None))      # a cut-out / blended base is not on the list
        self.assertFalse(cbm.opaque_at_runtime(7, "sprite", 0, None, None))
        cbm.MAP_ID = "a10"
        self.assertFalse(cbm.opaque_at_runtime(7, "default", 0, None, None))      # a10 never

    def test_source_branch_keeps_565_does_not_touch_the_gate_and_flattens_after_it(self):
        text = (ROOT / "tools" / "assets" / "convert_bitmaps.py").read_text(encoding="utf-8")
        gate = ('        a = np.asarray(img)[..., 3]\n'
                '        if cat in ("detail", "bump"):\n')
        self.assertEqual(text.count(gate), 1, "`a` is computed from the image before the format chain")
        m = re.search(r"        elif a\.min\(\) >= 250:\n            fmt = FMT_565\n"
                      r"        elif opaque_at_runtime\(tag\.index, cat, bi, veh, cc\) or \(cat == \"sky\" and bi == 0 and tag\.index in SKY_DOMES\):\n            fmt = FMT_565\n"
                      r"            img = opaque_flatten\(img\)[^\n]*\n"
                      r"        elif \(\(a < 8\) \| \(a > 247\)\)\.mean\(\) > 0\.98:\n            fmt = FMT_1555\n"
                      r"        else:\n            fmt = FMT_4444\n"
                      r"(?:        if tag\.path\.lower\(\) in KEY_TO_ALPHA and fmt == FMT_1555:\n            fmt = FMT_4444[^\n]*\n)?"   # #196: the vent sheet's ramped edge needs 4444 (a 1555 would cut it at one bit)
                      r"(?:        if tag\.path\.lower\(\) in SCRUB_OUTLIERS[^\n]*\n(?:            [^\n]*\n)+)?"   # #141: the outlier scrub between the chain and the mips
                      r"        levels = mip_chain\(img, side, height or None\)\n", text)
        self.assertIsNotNone(m, "the dither / 1555 / 4444 gates are as before, the flatten is only in the opaque branch")


if __name__ == "__main__":
    unittest.main()
