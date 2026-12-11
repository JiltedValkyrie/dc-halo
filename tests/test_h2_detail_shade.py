"""tools/assets/convert_h2bsp.py bump shade layer: a repeating shade shows no border where it
wraps, a joint line drawn on the edge and a seamless pattern stay, and the 64 px tier is the
first bytes of the 128 px texture. A detail map keeps Halo 2's own mip levels."""
import sys
import unittest
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools/assets"))
import convert_bitmaps as cbm  # noqa: E402
import convert_h2bsp as c2  # noqa: E402

SIDE = 128


def grain(seed):
    """A periodic grain with mean 1 (one repeat, SIDE x SIDE)."""
    rng = np.random.default_rng(seed)
    return 1.0 + 0.2 * rng.standard_normal((SIDE, SIDE))


def wrap_step(p):
    """Mean step across the wrap over the median step inside, across columns."""
    inside = np.median(np.abs(np.diff(p, axis=1)).mean(0))
    return np.abs(p[:, 0] - p[:, -1]).mean() / inside


class ShadeSeam(unittest.TestCase):
    def test_soft_seam_is_healed(self):
        p = grain(1)
        p[:, :8] += 0.3   # a soft step at the wrap, as on Zanzibar's sand bump
        self.assertGreater(wrap_step(p), 1.2)
        healed = c2.heal_seams(p)
        self.assertLess(wrap_step(healed), 1.1)
        self.assertAlmostEqual(float(healed.mean()), float(p.mean()), places=6)

    def test_crease_beside_the_edge_is_evened(self):
        p = grain(4)
        p[:, 8:14] -= 0.15   # a dark band a few texels in, as on Zanzibar's sand bump
        healed = c2.heal_seams(p)
        before = abs(float(p[:, 8:14].mean() - p.mean()))
        after = abs(float(healed[:, 8:14].mean() - healed.mean()))
        self.assertLess(after, 0.5 * before)

    def test_seamless_pattern_is_kept(self):
        x = np.arange(SIDE) * (2 * np.pi / SIDE)
        p = grain(5) + 0.1 * np.sin(6 * x)[None, :]
        healed = c2.heal_seams(p)
        change = float(np.sqrt(((healed - p) ** 2).mean()))
        self.assertLess(change, 0.1 * float(p.std()))

    def test_joint_line_is_kept(self):
        p = grain(2)
        p[:, 0] = 0.2   # a dark joint drawn on the edge, as on the paver bump
        self.assertIs(c2.heal_axis(p, 1), p)

    def test_wrap_resize_has_no_seam(self):
        x = np.arange(SIDE) * (2 * np.pi / SIDE)
        p = np.tile(1.0 + 0.3 * np.sin(3 * x), (SIDE, 1))
        out = c2.wrap_resize(p, (96, 96))
        across = np.abs(out[:, 0] - out[:, -1]).mean()
        beside = np.abs(out[:, 1] - out[:, 0]).mean()
        self.assertLess(abs(across - beside), 0.1 * beside)

    def test_wrap_resize_follows_a_shift(self):
        p = grain(6)
        moved = c2.wrap_resize(np.roll(p, 4, 1), (96, 96))
        np.testing.assert_allclose(moved, np.roll(c2.wrap_resize(p, (96, 96)), 3, 1), atol=1e-9)


class ShadeTiers(unittest.TestCase):
    def test_half_tier_is_the_blob_prefix(self):
        e = c2.shade_texture(c2.box_mips(grain(3)))
        side, blob = e[2], e[6]
        self.assertEqual((side, len(blob)), (SIDE, 7510))
        half = blob[:len(blob) - (side // 2) ** 2]
        self.assertEqual(len(half), 3414)
        level1 = cbm.decode_vq_level0(half, side // 2, cbm.FMT_565)
        self.assertEqual(level1.shape, (side // 2, side // 2, 4))
        want = np.clip(np.rint(c2.box_mips(grain(3))[1] * c2.SHADE_NEUTRAL), 0, 255)
        error = np.sqrt(((level1[..., 1].astype(np.float64) - want) ** 2).mean())
        self.assertLess(float(error), 12.0)


class StoredMips(unittest.TestCase):
    """Detail maps keep Halo 2's own smaller levels, which fade toward grey."""

    class FakeMap:
        def __init__(self, levels):
            self.levels = levels

        def bitmap_levels(self, _name):
            return [lv.copy() for lv in self.levels]

    def test_stored_levels_then_box(self):
        from PIL import Image
        sides = (256, 128, 64, 32, 16, 8, 4)
        levels = [Image.new("RGBA", (s, s), (s % 251, 10, 20, 7)) for s in sides]
        chain = c2.stored_chain(self.FakeMap(levels), "detail", 128)
        self.assertEqual([lv.width for lv in chain], [128, 64, 32, 16, 8, 4, 2, 1])
        self.assertEqual(chain[1].getpixel((0, 0)), (64, 10, 20, 255))
        self.assertEqual(chain[-1].getpixel((0, 0)), (4, 10, 20, 255))

    def test_no_level_of_the_side(self):
        from PIL import Image
        levels = [Image.new("RGBA", (64, 32), (0, 0, 0, 255))]
        self.assertIsNone(c2.stored_chain(self.FakeMap(levels), "detail", 64))


if __name__ == "__main__":
    unittest.main()
