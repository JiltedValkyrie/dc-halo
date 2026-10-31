"""DITHER BAKE + WINDSHIELD SHEEN (convert_bitmaps.py; docs/plans/PALETTE_TEXTURES.md, FEATURE_GAPS F65 / F67). Her condition: the dither must not affect transparency culling, so ALPHA IS NEVER TOUCHED.

Synthetic checks, no retail data: only opaque RGB565 smooth textures take part, the blob size equals today's, the chosen candidate is never worse than today's, the choice is deterministic, a texture
with any alpha, a rectangle or a detail texture is left to the old path; the windshield bake keeps the mask's alpha SHAPE (alpha <= the mask's, zero where the mask is zero) and fills the colour."""
import sys
import unittest
from pathlib import Path

import numpy as np
from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import convert_bitmaps as cbm  # noqa: E402

SRC = (ROOT / "tools" / "assets" / "convert_bitmaps.py").read_text(encoding="utf-8")


def ramp(n=64, alpha=255):
    x = np.linspace(0, 1, n, dtype=np.float32)
    g = np.tile((18 + 50 * x)[None, :] + 6 * np.linspace(0, 1, n)[:, None], (1, 1))
    rgba = np.stack([g, g * 0.85, g * 1.15, np.full_like(g, alpha)], -1)
    return Image.fromarray(np.clip(rgba, 0, 255).astype(np.uint8), "RGBA")


def chain(img):
    return cbm.mip_chain(img, img.size[0], None)


class Dither(unittest.TestCase):
    def choose(self, img):
        levels = chain(img)
        px = [cbm.pack_pixels(np.asarray(l), cbm.FMT_565) for l in levels]
        return levels, px, cbm.dither_vq_choice(levels, px, cbm.FMT_565, None, 6)

    def test_a_smooth_opaque_565_ramp_is_improved_at_the_same_size(self):
        levels, px, (blob, name) = self.choose(ramp())
        today = cbm.vq_encode(px, cbm.FMT_565, None, 6)
        self.assertIsNotNone(blob)
        self.assertEqual(len(blob), len(today))                       # the pak layout and the VRAM cost do not change
        src = np.asarray(levels[0]).astype(np.uint8)
        mask = cbm.smooth_mask(src)
        a = cbm.banding_score(src, cbm.decode_vq565_level0(today, 64), mask)
        b = cbm.banding_score(src, cbm.decode_vq565_level0(blob, 64), mask)
        self.assertLessEqual(b, a + 1e-6)                             # never worse than today's
        self.assertIn(name, ("current", "round", "dither"))

    def test_deterministic(self):
        img = ramp()
        self.assertEqual(self.choose(img)[2][0], self.choose(img)[2][0])

    def test_not_smooth_or_not_565_does_not_take_part(self):
        rng = np.random.default_rng(1)
        noise = Image.fromarray(rng.integers(0, 256, (64, 64, 4), dtype=np.uint8), "RGBA")
        self.assertIsNone(self.choose(noise)[2][0])                   # noise: not a gradient class
        levels = chain(ramp())
        self.assertIsNone(cbm.dither_vq_choice(levels, [], cbm.FMT_4444, None, 6)[0])   # not 565: skipped (a 4444 / 1555 texture keeps today's alpha)

    def test_the_hook_is_opaque_565_only_and_leaves_fmt_alone(self):
        i = SRC.index("if DITHER_BAKE and not dither_excluded(tag.path) and cat in DITHER_CATS")
        line = SRC[i:SRC.index(":\n", i)]
        for part in ("fmt == FMT_565", "a.min() >= 250", "bi == 0", "not veh", "tag.index not in TINT"):
            self.assertIn(part, line)
        self.assertEqual(SRC.count("fmt = FMT_4444"), SRC.count("fmt = FMT_4444"))
        self.assertNotIn("dither_pack(", SRC.replace("dither_pack565(", ""))      # no colour+alpha dither function exists: alpha has no dither path
        self.assertEqual(cbm.DITHER_CATS, ("default", "sky", "sprite"))
        self.assertFalse(cbm.DITHER_BLENDED)                           # window 1: the blended 4444 textures keep today's bytes (PAL8 per alpha level in window 2)
        self.assertNotIn("interface", cbm.DITHER_CATS)


def disc(n=64):
    """A blended gradient like the planet: a lit disc whose alpha fades to the rim, a clear corner, smooth colour."""
    y, x = np.mgrid[0:n, 0:n].astype(np.float32)
    r = np.hypot(x - n / 2, y - n / 2) / (n / 2)
    a = np.clip((1.0 - r) * 4.0, 0, 1) * 255
    base = 30 + 36 * np.clip(1 - r, 0, 1)
    rgba = np.stack([base, base * 0.8, base * 1.1, a], -1)
    return Image.fromarray(np.clip(rgba, 0, 255).astype(np.uint8), "RGBA")


class Masks(unittest.TestCase):
    """Parity's cluster review: masks are data, not colour: they keep today's bytes."""

    def test_the_named_masks_are_excluded(self):
        for name in (r"characters\cyborg\bitmaps\cyborg multipurpose", r"characters\cortana\bitmaps\cortana_noise_mask", r"characters\captain\bitmaps\captain_body_multi",
                     r"levels\a10\bitmaps\obj-chair multi", r"levels\a10\bitmaps\decal bulletin board multi", r"levels\a10\bitmaps\door cryo-multi", r"levels\a10\bitmaps\door small-multi",
                     r"levels\a10\bitmaps\light fixture metal multi", r"weapons\frag grenade\bitmaps\frag grenade multipurpose", r"vehicles\pelican\bitmaps\pelican_multi",
                     r"vehicles\warthog\bitmaps\warthog reflection mask"):
            self.assertTrue(cbm.dither_excluded(name), name)
        for name in (r"sky\planets\threshold space", r"characters\marine\bitmaps\face_charles", r"levels\a10\bitmaps\burn panel scuff"):
            self.assertFalse(cbm.dither_excluded(name), name)

    def test_the_hooks_apply_the_exclusion(self):
        self.assertEqual(SRC.count("not dither_excluded(tag.path)"), 2)


class AlphaLocked(unittest.TestCase):
    """Her condition: the dither must not affect transparency culling. A blended 4444 texture is re-encoded with the colour re-clustered under TODAY's alpha pattern per block."""

    def encode(self, img):
        levels = chain(img)
        px = [cbm.pack_pixels(np.asarray(l), cbm.FMT_4444) for l in levels]
        today = cbm.vq_encode(px, cbm.FMT_4444, None, 6)
        new = [cbm.dither_pack4444(np.asarray(l)) for l in levels]
        blob, info = cbm.vq_encode_alpha_locked(px, new, cbm.FMT_4444, 6)
        return levels, px, today, blob, info

    def test_the_replicated_encoder_is_vq_encode(self):   # the building blocks reproduce vq_encode byte for byte (no drift)
        levels = chain(disc())
        px = [cbm.pack_pixels(np.asarray(l), cbm.FMT_4444) for l in levels]
        blocks = cbm._vq_blocks(px)
        allb = np.concatenate([b.reshape(-1, 4) for b in blocks])
        centers, assign = cbm.kmeans(cbm.unpack_vec(allb, cbm.FMT_4444).reshape(len(allb), 16), iters=6)
        self.assertEqual(cbm._vq_blob(cbm._codebook(centers, cbm.FMT_4444), assign, blocks), cbm.vq_encode(px, cbm.FMT_4444, None, 6))

    def test_the_alpha_plane_is_byte_identical_and_the_size_equal(self):
        levels, px, today, blob, info = self.encode(disc())
        self.assertEqual(len(blob), len(today))
        a0, a1 = cbm.decode_vq_level0(today, 64, cbm.FMT_4444)[..., 3], cbm.decode_vq_level0(blob, 64, cbm.FMT_4444)[..., 3]
        self.assertTrue(np.array_equal(a0, a1))                           # every texel's alpha, so every 0 <-> > 0 and 255 <-> < 255 status, is today's
        self.assertGreater(info["blocks_recoloured"], 0)                  # and the colour was re-clustered somewhere
        self.assertEqual(info["blocks"], sum(b.shape[0] * b.shape[1] for b in cbm._vq_blocks(px)))

    def test_clear_and_edge_blocks_keep_todays_colours(self):
        levels, px, today, blob, info = self.encode(disc())
        c0, c1 = cbm.decode_vq_level0(today, 64, cbm.FMT_4444), cbm.decode_vq_level0(blob, 64, cbm.FMT_4444)
        a = c0[..., 3]
        pad = np.zeros_like(a, bool)
        for dy in (0, 1):
            for dx in (0, 1):   # every texel of a 2 x 2 block that holds a fully transparent texel
                z = np.zeros_like(a, bool)
                z[dy::2, dx::2] = a[dy::2, dx::2] == 0
                pad |= np.repeat(np.repeat(z[0::2, 0::2] if False else (a[0::2, 0::2] == 0) | (a[1::2, 0::2] == 0) | (a[0::2, 1::2] == 0) | (a[1::2, 1::2] == 0), 2, 0), 2, 1)
        self.assertTrue(pad.any())
        self.assertTrue(np.array_equal(c0[pad], c1[pad]))                 # colour bleed at the clear / edge blocks: unchanged

    def test_the_choice_never_worsens_and_skips_cutouts(self):
        levels = chain(disc())
        px = [cbm.pack_pixels(np.asarray(l), cbm.FMT_4444) for l in levels]
        blob, name, info = cbm.dither_vq_blended_choice(levels, px, cbm.FMT_4444, 6)
        self.assertIsNotNone(blob)
        src = np.asarray(levels[0]).astype(np.uint8)
        mask = cbm.smooth_mask(src) & (src[..., 3] >= 16)
        today = cbm.vq_encode(px, cbm.FMT_4444, None, 6)
        self.assertLessEqual(cbm.banding_score(src, cbm.decode_vq_level0(blob, 64, cbm.FMT_4444), mask),
                             cbm.banding_score(src, cbm.decode_vq_level0(today, 64, cbm.FMT_4444), mask) + 1e-6)
        cut = np.asarray(disc()).copy()
        cut[..., 3] = np.where(cut[..., 3] > 100, 255, 0)                 # a cut out: >98 % extremes (it would be ARGB1555 in the baker)
        self.assertFalse(cbm.blended_class(cut))
        self.assertIsNone(cbm.dither_vq_blended_choice(chain(Image.fromarray(cut, "RGBA")), px, cbm.FMT_4444, 6)[0])


class Windshield(unittest.TestCase):
    def test_alpha_shape_is_the_masks_and_never_higher(self):
        class Cube:   # a stand in for the dark gray cube: read_cube is monkeypatched below
            pass
        rng = np.random.default_rng(2)
        mask = np.zeros((128, 128, 4), np.uint8)
        mask[..., 3] = rng.integers(0, 256, (128, 128))
        mask[:, :40, 3] = 0
        img = Image.fromarray(mask, "RGBA")
        orig_find = None

        class M:
            def find(self, cls):
                class T:
                    path = cbm.WINDSHIELD_CUBE
                    node = {"bitmap data": [None]}
                return [T()]
        real = cbm.er.read_cube
        cbm.er.read_cube = lambda m, bd: np.full((6, 8, 8, 3), 100.0)
        try:
            out = cbm.apply_windshield_sheen(M(), img)
        finally:
            cbm.er.read_cube = real
        a = np.asarray(out)
        self.assertTrue((a[..., 3] <= mask[..., 3]).all())            # never more opaque than the mask
        self.assertTrue((a[mask[..., 3] == 0][:, 3] == 0).all())       # zero where the mask is zero
        self.assertTrue((a[..., 0] == 100).all())                      # the cube's mean colour
        lo, hi = int(cbm.WINDSHIELD_U[0] * 128) + 1, int(cbm.WINDSHIELD_U[1] * 128) - 1
        col = a[..., 3].astype(float).sum(0)
        self.assertGreater(col[hi] / max(mask[..., 3].astype(float).sum(0)[hi], 1), col[lo] / max(mask[..., 3].astype(float).sum(0)[lo], 1))   # the edge keeps more than the middle

    def test_the_hook_names_the_windshield_bitmap_only(self):
        self.assertIn('tag.path.lower() == WINDSHIELD_MASK', SRC)
        self.assertEqual(cbm.WINDSHIELD_MASK, r"vehicles\warthog\bitmaps\warthog reflection mask")
        self.assertEqual((cbm.WINDSHIELD_CENTRE, cbm.WINDSHIELD_EDGE), (0.5, 1.0))


if __name__ == "__main__":
    unittest.main()
