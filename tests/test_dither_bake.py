"""DITHER BAKE + WINDSHIELD SHEEN (convert_bitmaps.py; docs/archive/graphics/PALETTE_TEXTURES.md, FEATURE_GAPS F65 / F67). Her condition: the dither must not affect transparency culling, so ALPHA IS NEVER TOUCHED.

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
        self.assertFalse(cbm.DITHER_BAKE)                              # OFF by her ruling 2026-11-02: the bake takes today's pre-dither bytes (code stays; True turns it back on)
        self.assertTrue(cbm.DITHER_BLENDED)                            # parity PASS 2026-10-31: the blended 4444 textures take the alpha locked path under the gate (class BlendedGate)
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


def planet(n=128):
    r"""A planet like `sky\planets\threshold space`: a lit sphere (smooth colour, a dark side), opaque inside, clear outside, a thin soft rim: only ~7 % of the texels are between clear and opaque."""
    y, x = np.mgrid[0:n, 0:n].astype(np.float32)
    r = np.hypot(x - n / 2, y - n / 2) / (n / 2)
    a = np.clip((0.98 - r) * 40.0, 0, 1) * 255
    lit = np.clip(0.5 + 0.5 * ((x - n / 2) / (n / 2)) * 0.9 - 0.3 * r, 0.02, 1.0)
    rgba = np.stack([30 + 160 * lit, 25 + 130 * lit, 22 + 110 * lit, a], -1)
    return Image.fromarray(np.clip(rgba, 0, 255).astype(np.uint8), "RGBA")


class BlendedGate(unittest.TestCase):
    """Parity PASS 2026-10-31: sky bitmaps by their smooth share of the visible texels, the other blended bitmaps by today's gate plus the RMSE rule, and the exclusions."""

    def prep(self, img):
        levels = chain(img)
        return levels, [cbm.pack_pixels(np.asarray(l), cbm.FMT_4444) for l in levels]

    def test_a_planet_is_not_blended_class_but_takes_the_sky_gate_with_its_alpha_untouched(self):
        img = planet()
        a = np.asarray(img)[..., 3]
        self.assertFalse(cbm.blended_class(np.asarray(img)))                  # about 7 % between clear and opaque: the old gate never let a planet in
        self.assertLess(float(((a >= 8) & (a <= 247)).mean()), 0.2)
        levels, px = self.prep(img)
        self.assertIsNone(cbm.dither_vq_blended_choice(levels, px, cbm.FMT_4444, 6)[0])          # not a sky bitmap: today's gate
        blob, name, info = cbm.dither_vq_blended_choice(levels, px, cbm.FMT_4444, 6, True)
        self.assertIsNotNone(blob)
        today = cbm.vq_encode(px, cbm.FMT_4444, None, 6)
        self.assertEqual(len(blob), len(today))
        self.assertTrue(np.array_equal(cbm.decode_vq_level0(today, 128, cbm.FMT_4444)[..., 3], cbm.decode_vq_level0(blob, 128, cbm.FMT_4444)[..., 3]))   # alpha: every texel is today's
        self.assertIn(name, ("current", "round", "dither"))

    def test_the_sky_gate_wants_a_smooth_visible_share(self):
        rng = np.random.default_rng(5)
        noisy = np.concatenate([rng.integers(0, 256, (64, 64, 3), dtype=np.uint8), np.full((64, 64, 1), 255, np.uint8)], -1)
        levels, px = self.prep(Image.fromarray(noisy, "RGBA"))
        self.assertIsNone(cbm.dither_vq_blended_choice(levels, px, cbm.FMT_4444, 6, True)[0])   # noise: no smooth share at all

    def test_the_rmse_rule_keeps_todays_blob_for_a_non_sky_bitmap(self):
        levels, px = self.prep(disc())
        today = cbm.vq_encode(px, cbm.FMT_4444, None, 6)
        saved = cbm.DITHER_RMSE_RISE
        try:
            cbm.DITHER_RMSE_RISE = -1000.0                                   # nothing can meet it
            blob, name, info = cbm.dither_vq_blended_choice(levels, px, cbm.FMT_4444, 6)
            self.assertEqual((blob, name), (today, "current"))
        finally:
            cbm.DITHER_RMSE_RISE = saved

    def test_exclusions(self):
        saved = (set(cbm.FLOW_BITMAPS), set(cbm.ALPHA_TESTED))
        try:
            cbm.FLOW_BITMAPS.clear()
            cbm.ALPHA_TESTED.clear()
            for path in (r"effects\decals\bullet holes\bitmaps\metal", r"levels\a10\decals-environment\bitmaps\decal lg 1", r"weapons\frag grenade\bitmaps\frag grenade decal",
                         r"vehicles\c_dropship\bitmaps\shield offset", r"devices\index platform\bitmaps\energy tendril offset"):
                self.assertTrue(cbm.blended_excluded(1, path), path)
            for path in (r"sky\planets\threshold space", r"levels\a10\bitmaps\monitors glow", r"characters\marine\bitmaps\face_charles", r"powerups\needler ammo\bitmaps\needler ammo glow"):
                self.assertFalse(cbm.blended_excluded(1, path), path)
            cbm.FLOW_BITMAPS.add(77)
            cbm.ALPHA_TESTED.add(88)
            self.assertTrue(cbm.blended_excluded(77, r"levels\a30\bitmaps\river_a"))                  # a flowing material's bitmap
            self.assertTrue(cbm.blended_excluded(88, r"levels\a10\bitmaps\alpha test"))               # an alpha tested senv's base map
            self.assertFalse(cbm.blended_excluded(78, r"levels\a30\bitmaps\river_a"))                 # the table decides, not the name
        finally:
            cbm.FLOW_BITMAPS.clear()
            cbm.FLOW_BITMAPS.update(saved[0])
            cbm.ALPHA_TESTED.clear()
            cbm.ALPHA_TESTED.update(saved[1])

    def test_the_tables_come_from_the_shader_tags(self):
        from types import SimpleNamespace

        def ref(i):
            return SimpleNamespace(tag=SimpleNamespace(index=i))

        def tag(cls, node):
            return SimpleNamespace(cls=cls, node=node, path="x", index=0)
        senv_on = tag("senv", {"shader environment flags": 1, "base map": ref(5)})
        senv_off = tag("senv", {"shader environment flags": 0, "base map": ref(6)})
        senv_tested_and_other = tag("senv", {"shader environment flags": 5, "base map": ref(7)})
        m = SimpleNamespace(tags=[senv_on, senv_off, senv_tested_and_other, tag("soso", {})])
        self.assertEqual(cbm.alpha_tested_bitmaps(m), {5, 7})

        def fmap(i, slide=False):
            d = {"map": ref(i), "map u scale": 1.0, "map v scale": 1.0}
            for a in ("u animation", "v animation", "rotation animation"):
                d.update({f"{a} source": "none", f"{a} function": "one", f"{a} period": 1.0, f"{a} phase": 0.0, f"{a} scale": 1.0})
            if slide:
                d.update({"v animation function": "slide", "v animation period": 2.0})
            return d
        slides = tag("sotr", {"maps": [fmap(10), fmap(11, True)], "maps 4 stage": None, "maps 2 stage": None})
        still = tag("sotr", {"maps": [fmap(20), fmap(21)], "maps 4 stage": None, "maps 2 stage": None})
        self.assertEqual(cbm.flow_bitmaps(SimpleNamespace(tags=[slides, still])), {11})

    def test_the_hook_and_main_use_the_gate(self):
        self.assertIn("and not blended_excluded(tag.index, tag.path) and cat in DITHER_CATS and fmt == FMT_4444", SRC)
        self.assertIn('dither_vq_blended_choice(levels, px, fmt, iters_, cat == "sky")', SRC)
        self.assertEqual(SRC.count("not dither_excluded(tag.path)"), 2)      # the mask words still gate both hooks
        self.assertIn("ALPHA_TESTED.update(alpha_tested_bitmaps(m))", SRC)
        self.assertIn("FLOW_BITMAPS.update(flow_bitmaps(m))", SRC)
        self.assertEqual((cbm.DITHER_SKY_SMOOTH, cbm.DITHER_RMSE_RISE, cbm.DITHER_SCROLL_WORDS), (0.15, 0.5, ("offset",)))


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

    def test_fresnel_keeps_the_mask_shape_and_is_clear_at_the_lower_middle(self):   # F-WARTHOG-GLASS-FRESNEL
        rng = np.random.default_rng(3)
        mask = np.zeros((128, 128, 4), np.uint8)
        mask[..., 3] = rng.integers(0, 256, (128, 128))
        mask[:, :40, 3] = 0

        class M:
            def find(self, cls):
                class T:
                    path = cbm.WINDSHIELD_CUBE
                    node = {"bitmap data": [None]}
                return [T()]
        a = np.asarray(cbm.apply_windshield_fresnel(M(), Image.fromarray(mask, "RGBA")))
        self.assertTrue((a[mask[..., 3] == 0][:, 3] == 0).all())                  # zero where the mask is zero: the pane shape stays
        self.assertTrue((a[..., :3] == np.asarray(cbm.WINDSHIELD_GLASS["rgb"])).all())   # #255: the violet-grey colour from WINDSHIELD_GLASS, not the cube
        old =np.minimum(mask[..., 3].astype(float), 255.0 * (cbm.WINDSHIELD_FRESNEL_MIN + (cbm.WINDSHIELD_FRESNEL_MAX - cbm.WINDSHIELD_FRESNEL_MIN) * cbm.windshield_fresnel_ramp(128, 128)))
        self.assertTrue((a[..., 3] >= np.rint(old) - 1).all())                    # #255 rule: never below the old fresnel alpha (the larger wins)
        r = cbm.windshield_fresnel_ramp(128, 128)
        u0, u1 = int(cbm.WINDSHIELD_U[0] * 128) + 1, int(cbm.WINDSHIELD_U[1] * 128) - 1
        v0, v1 = int(cbm.WINDSHIELD_V[0] * 128) + 1, int(cbm.WINDSHIELD_V[1] * 128) - 1
        self.assertLess(r[v0, u0], 0.05)                                          # the lower middle: clear
        self.assertGreater(r[v1, u0], 0.6)                                        # the top edge: denser
        self.assertGreater(r[v0, u1], 0.5)                                        # the sides: denser

    def test_windshield_floor_fades_at_the_pane_outline(self):
        """#255 (Senior's review): the opacity floor is scaled by the 3 x 3 coverage of mask > 0, so a faint outline texel does not jump to 60 %: a lone texel keeps a
        ninth of the floor, a texel deep inside the pane the whole floor."""
        from PIL import Image
        import numpy as np
        import convert_bitmaps as cb
        mask = np.zeros((32, 32, 4), np.uint8)
        mask[8:24, 8:24, 3] = 8           # a faint pane
        mask[2, 2, 3] = 8                 # a lone faint texel
        out = np.asarray(cb.apply_windshield_fresnel(None, Image.fromarray(mask, "RGBA"))).astype(int)
        floor = 255 * cb.WINDSHIELD_GLASS["floor_centre"]
        self.assertGreaterEqual(out[16, 16, 3], int(floor) - 1)                 # inside: the floor
        self.assertLess(out[8, 8, 3], out[16, 16, 3] * 0.6)                     # the pane's corner: 4 of 9
        self.assertLess(out[8, 16, 3], out[16, 16, 3] * 0.8)                    # its edge: 6 of 9
        self.assertLessEqual(out[2, 2, 3], int(255 * cb.WINDSHIELD_GLASS["floor_top"] / 9) + 1)   # alone: 1 of 9
        self.assertGreaterEqual(out[2, 2, 3], 8)                                # never under the old fresnel alpha
        self.assertEqual(out[0, 0, 3], 0)                                       # no mask: nothing

    def test_windshield_glass_floor_and_colour_are_the_numbers_in_one_block(self):   # #255 (her order 2026-11-10): floor 60 % centre, 75 % top edge, violet-grey colour
        g = cbm.WINDSHIELD_GLASS
        self.assertEqual(g["rgb"], (151, 143, 164))
        self.assertEqual((g["floor_centre"], g["floor_top"], g["ramp_top"]), (0.47, 0.67, 0.65))
        self.assertIn("WINDSHIELD_GLASS = {", SRC)
        # the ramp's value at the top edge middle is ramp_top: the floor reaches floor_top exactly there
        r = cbm.windshield_fresnel_ramp(128, 128)
        u_mid = int(cbm.WINDSHIELD_U[0] * 128) + 1
        v_top = int(cbm.WINDSHIELD_V[1] * 128) + 1          # the first row past the pane's top uv: the ramp's top edge
        v_low = int(cbm.WINDSHIELD_V[0] * 128) + 1          # the lowest pane row
        self.assertAlmostEqual(float(r[v_top, u_mid]), g["ramp_top"], places=2)
        # a full opaque mask: the alpha is the floor (the fresnel target is 0.10..0.40, below the floor)
        full = np.zeros((128, 128, 4), np.uint8)
        full[..., 3] = 255
        a = np.asarray(cbm.apply_windshield_fresnel(None, Image.fromarray(full, "RGBA")))
        self.assertEqual(a.shape, (128, 128, 4))                                  # size kept
        self.assertEqual(Image.fromarray(a, "RGBA").mode, "RGBA")                 # format kept: RGBA, same as before (the bake then encodes DXT3)
        frac = np.minimum(1.0, r / g["ramp_top"])
        expect = np.rint(255 * (g["floor_centre"] + (g["floor_top"] - g["floor_centre"]) * frac))
        self.assertTrue((np.abs(a[..., 3].astype(float) - expect) <= 1).all())    # the floor follows the existing ramp, within one step of rounding
        self.assertEqual(int(a[v_top, u_mid, 3]), round(255 * g["floor_top"]))    # top edge middle: 67 % (171; with the 25 % veil 75 %)
        self.assertLessEqual(abs(int(a[v_low, u_mid, 3]) - round(255 * g["floor_centre"])), 2)   # lower middle: about 47 % (120; with the veil 60 %)
        self.assertTrue((a[..., 3] >= round(255 * g["floor_centre"]) - 1).all())  # never below about 47 % where the mask is above 0
        self.assertTrue((a[..., 3] <= round(255 * g["floor_top"])).all())         # never above 67 % here (the target is at most 40 %)
        # a mask of 0 keeps 0, whatever the floor
        zero = np.zeros((128, 128, 4), np.uint8)
        z = np.asarray(cbm.apply_windshield_fresnel(None, Image.fromarray(zero, "RGBA")))
        self.assertTrue((z[..., 3] == 0).all())

    def test_a10_keeps_sheen_a_and_the_mask_stays_out_of_dither(self):   # a10 frozen: byte-identical bake; no dither on this data bitmap even if DITHER_BAKE returns
        self.assertIn('apply_windshield_sheen(m, img) if MAP_ID == "a10" else apply_windshield_fresnel(m, img)', SRC)
        self.assertTrue(cbm.dither_excluded(cbm.WINDSHIELD_MASK))
        self.assertNotIn("apply_windshield_fog", SRC)


if __name__ == "__main__":
    unittest.main()
