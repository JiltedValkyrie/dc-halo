"""F-BUMP-BAKE-METAL (tools/assets/metal_relief.py, convert_bitmaps RELIEF_FROM_BUMP): the bump relief of the metal panel family baked into the base map.
Synthetic bitmaps, no retail data: the formula (flat texel 1, dark only), the soft key light (0, 0.5, 0.85) at STRENGTH 0.55 (F-RELIEF-BAKE-B21, her 2026-11-22), the normal map sampled bilinear exactly `scale` repeats
across the base (the repeat wraps seamlessly) on the campaign maps; every other map (13 multiplayer maps, c40) keeps the old bake byte for byte (Lead 2026-11-22, her rule: no normal map work in multiplayer);
alpha untouched, the committed pair table, the converter wiring, the bake record keys."""
import json
import re
import sys
import unittest
from pathlib import Path

import numpy as np
from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
sys.path.insert(0, str(ROOT / "tools"))
import convert_bitmaps as cbm  # noqa: E402
import metal_relief as mr  # noqa: E402

CONVERT = (ROOT / "tools" / "assets" / "convert_bitmaps.py").read_text(encoding="utf-8")
VERIFY = (ROOT / "tools" / "verify_build_inputs.py").read_text(encoding="utf-8")
MR_SOURCE = (ROOT / "tools" / "assets" / "metal_relief.py").read_text(encoding="utf-8")


def normals(h, w, n):
    out = np.zeros((h, w, 3), np.float32)
    out[...] = n
    return out


def smooth_normals(rng, side):
    """(side, side, 3) unit normals that vary smoothly and wrap: a few low frequency waves."""
    y, x = np.mgrid[0:side, 0:side].astype(np.float32) / side * 2.0 * np.pi
    n = np.zeros((side, side, 3), np.float32)
    n[..., 0] = 0.35 * np.sin(3 * x + rng.uniform(0, 6)) * np.cos(2 * y)
    n[..., 1] = 0.35 * np.sin(2 * y + rng.uniform(0, 6)) * np.cos(3 * x)
    n[..., 2] = 1.0
    return n / np.linalg.norm(n, axis=-1, keepdims=True)


class Tag:
    def __init__(self, path, index):
        self.path, self.index = path, index


class FakeMap:
    def __init__(self, paths):
        self.tags = [Tag(p, i) for i, p in enumerate(paths)]

    def find(self, cls):
        return self.tags if cls == "bitm" else []


class Formula(unittest.TestCase):
    def test_flat_texel_stays_exact(self):
        i = mr.relief_intensity(normals(4, 4, (0, 0, 1)))
        self.assertTrue(np.allclose(i, 1.0, atol=1e-6))

    def test_never_brighter_than_the_diffuse(self):
        rng = np.random.default_rng(1)
        n = rng.normal(size=(64, 64, 3)).astype(np.float32)
        n[..., 2] = np.abs(n[..., 2]) + 0.2
        n /= np.linalg.norm(n, axis=-1, keepdims=True)
        i = mr.relief_intensity(n)
        self.assertLessEqual(float(i.max()), 1.0)
        self.assertGreaterEqual(float(i.min()), 0.0)

    def test_campaign_key_light_is_soft_and_straight_along_the_image_y_axis(self):
        # the palette: +x = image right, +y = image up. A slope facing the light is lit (1), one facing away is dark, a slope turned sideways (x) is lit the same either way (light x = 0).
        toward = normals(2, 2, (0.0, 0.4, 0.917))
        away = normals(2, 2, (0.0, -0.4, 0.917))
        side = normals(2, 2, (0.4, 0.0, 0.917))
        self.assertAlmostEqual(float(mr.relief_intensity(toward, "a50").mean()), 1.0, places=5)
        self.assertLess(float(mr.relief_intensity(away, "a50").mean()), 0.9)
        self.assertGreater(float(mr.relief_intensity(away, "a50").mean()), 0.7)   # soft: the old STRENGTH 1.0 key took this slope under 0.7
        self.assertAlmostEqual(float(mr.relief_intensity(side, "a50").mean()), float(mr.relief_intensity(normals(2, 2, (-0.4, 0.0, 0.917)), "a50").mean()), places=5)
        self.assertEqual(mr.LIGHT[0], 0.0)
        self.assertGreater(mr.LIGHT[1], 0.0)
        self.assertEqual(mr.STRENGTH, 0.55)

    def test_the_formula_is_the_approved_one(self):
        """a50 preview a50_055.py: I = clip(1 + S * (n.L - Lz)), L = (0, 0.5, 0.85) normalised, S = 0.55; one texel by hand."""
        l = np.array([0.0, 0.5, 0.85], np.float32)
        l /= np.linalg.norm(l)
        n = np.array([0.3, -0.5, 0.8124], np.float32)
        n /= np.linalg.norm(n)
        want = 1.0 + 0.55 * (float(n @ l) - float(l[2]))
        self.assertAlmostEqual(float(mr.relief_intensity(normals(1, 1, n), "a50")[0, 0]), want, places=5)

    def test_the_light_is_the_approved_one(self):
        l = np.array(mr.LIGHT, np.float32)
        l /= np.linalg.norm(l)
        self.assertTrue(np.allclose(l, [0.0, 0.5071, 0.8619], atol=2e-4))   # her 2026-11-22: soft, straight (the upper left key (-0.55, 0.45, 0.70) at 1.0 is gone)

    def test_every_other_map_keeps_the_old_upper_left_key(self):
        """The 13 multiplayer maps and c40 (no map id = the old bake too): (-0.55, 0.45, 0.70) at STRENGTH 1.0, image upper left."""
        self.assertEqual(mr.LEGACY_LIGHT, (-0.55, 0.45, 0.70))
        self.assertEqual(mr.LEGACY_STRENGTH, 1.0)
        for mid in (None, "c40", "beavercreek", "chillout"):
            toward = normals(2, 2, (-0.5, 0.4, 0.77))
            away = normals(2, 2, (0.5, -0.4, 0.77))
            self.assertAlmostEqual(float(mr.relief_intensity(toward, mid).mean()), 1.0, places=5, msg=mid)
            self.assertLess(float(mr.relief_intensity(away, mid).mean()), 0.7, mid)

    def test_alpha_and_size_are_kept(self):
        rgba = np.zeros((8, 8, 4), np.uint8)
        rgba[..., :3] = 200
        rgba[..., 3] = np.arange(64, dtype=np.uint8).reshape(8, 8) * 4
        img = Image.fromarray(rgba, "RGBA")
        out = mr.apply_relief(img, normals(8, 8, (0.5, -0.4, 0.77)))
        self.assertEqual(out.size, img.size)
        self.assertEqual(out.mode, "RGBA")
        self.assertTrue(np.array_equal(np.asarray(out)[..., 3], rgba[..., 3]))
        self.assertLess(int(np.asarray(out)[..., 0].max()), 200)

    def test_flat_bump_changes_nothing(self):
        rgba = np.random.default_rng(2).integers(0, 256, (8, 8, 4), dtype=np.uint8)
        img = Image.fromarray(rgba, "RGBA")
        self.assertTrue(np.array_equal(np.asarray(mr.apply_relief(img, normals(8, 8, (0, 0, 1)))), rgba))


class Table(unittest.TestCase):
    def test_pairs_are_lower_case_tag_paths(self):
        pairs = mr.pairs()
        self.assertGreaterEqual(len(pairs), 50)
        for base, bump in pairs.items():
            self.assertEqual(base, base.lower())
            self.assertEqual(bump, bump.lower())
            self.assertIn("\\bitmaps\\", base)
            self.assertIn("\\bitmaps\\", bump)

    def test_no_rock_terrain_or_display(self):
        bad = re.compile(r"cliff|rock|ground|snow|ice|swamp|tree|moss|bark|mud|water|canopy|debris|boulder|monitor|display|screen|holo|glow|lamp|console", re.I)
        for base, bump in mr.pairs().items():
            self.assertIsNone(bad.search(base), base)
            self.assertIsNone(bad.search(bump), bump)

    def test_the_flat_bump_and_the_monitors_are_out(self):
        pairs = mr.pairs()
        for name in ("levels\\b30\\bitmaps\\metal flat generic bump", "levels\\a10\\bitmaps\\burn monitors"):
            self.assertNotIn(name, pairs)

    def test_every_picture_the_torch_normal_map_lights_has_its_relief(self):
        """F-RELIEF-BAKE-B21: the pairs C draws (derived from the maps' senv shaders, dry run 2026-11-22) that the table did not hold. The cliff rock family of b40 (cmap, cmapb, snow, wall) waits for Gouache."""
        pairs = mr.pairs("a50")
        want = {
            "levels\\a10\\bitmaps\\engine piston": "levels\\a10\\bitmaps\\steel bump",
            "levels\\a10\\bitmaps\\hot steel": "levels\\a10\\bitmaps\\steel bump",
            "levels\\b30\\bitmaps\\metal flat generic": "levels\\b30\\bitmaps\\metal flat generic bump",
            "levels\\b30\\bitmaps\\metal panels generator": "levels\\b30\\bitmaps\\metal panels generator bump",
            "levels\\a50\\bitmaps\\covenant circuits": "levels\\a50\\bitmaps\\covenant circuits bump",
            "levels\\a50\\bitmaps\\covenant metal generic": "levels\\a50\\bitmaps\\covenant plate floor bump",
            "levels\\a50\\bitmaps\\covenant cor floor": "levels\\a50\\bitmaps\\covenant plate floor bump",
        }
        for base, bump in want.items():
            self.assertEqual(bump, pairs.get(base), base)
        for base in list(want)[:-1]:   # the six new rows are campaign only: the old table, and any other map, never holds them
            self.assertNotIn(base, mr.pairs(), base)
            self.assertNotIn(base, mr.pairs("beavercreek"), base)
            self.assertNotIn(base, mr.pairs("c40"), base)
        self.assertEqual(53, len(mr.pairs()))   # the old table, row for row (HEAD f61cef20)
        self.assertEqual(59, len(mr.pairs("d40")))

    def test_ambiguous_bases_have_the_recorded_pick(self):
        pairs = mr.pairs()
        self.assertEqual(pairs["levels\\c20\\bitmaps\\metal flat generic-copper"], "levels\\c20\\bitmaps\\bump generic pattern")
        self.assertEqual(pairs["levels\\a50\\bitmaps\\covenant alpha grate"], "levels\\a50\\bitmaps\\covenant alpha grate bump")

    def test_relief_table_needs_both_tags_in_the_map(self):
        base = "levels\\b30\\bitmaps\\metal plate floor"
        bump = "levels\\b30\\bitmaps\\metal plate floor bump"
        both = mr.relief_table(FakeMap(["x", base, bump]))
        self.assertEqual(list(both), [1])
        self.assertIs(both[1].path, bump)
        self.assertEqual(mr.relief_table(FakeMap([base])), {})
        self.assertEqual(mr.relief_table(FakeMap(["levels\\a10\\bitmaps\\command display", bump])), {})


class Scale(unittest.TestCase):
    """#109: a pair drawn with a bump map scale repeats the bump that many times across the base, as OpenCE's texcoords do."""
    def test_the_normal_map_repeats_exactly_scale_times(self):
        n = smooth_normals(np.random.default_rng(3), 32)
        out = mr.scaled_normals(n, (64, 64), 4.0)
        self.assertEqual(out.shape, (64, 64, 3))
        self.assertTrue(np.allclose(out[:16, :16], out[16:32, 16:32], atol=1e-5))
        self.assertTrue(np.allclose(out[:16, :16], out[48:, 48:], atol=1e-5))
        self.assertTrue(np.allclose(np.linalg.norm(out, axis=-1), 1.0, atol=1e-4))

    def test_scale_one_at_the_same_size_is_the_normal_map_itself(self):
        n = smooth_normals(np.random.default_rng(4), 32)
        self.assertTrue(np.allclose(mr.scaled_normals(n, (32, 32), 1.0), n, atol=1e-5))

    def test_sampling_is_bilinear_and_wraps(self):
        """Two texels a, b over 4 base texels, scale 1: texel x sits at u = (x + 0.5) / 4 * 2 - 0.5, i.e. -0.25, 0.25, 0.75, 1.25: a quarter of the way from the neighbour (b wrapped round at the left end, a wrapped round at the right end)."""
        a = np.array([0.6, 0.0, 0.8], np.float32)
        b = np.array([0.0, 0.6, 0.8], np.float32)
        nat = np.zeros((1, 2, 3), np.float32)
        nat[0, 0], nat[0, 1] = a, b
        out = mr.scaled_normals(nat, (4, 1), 1.0)
        for x, (wa, wb) in enumerate(((0.75, 0.25), (0.75, 0.25), (0.25, 0.75), (0.25, 0.75))):
            want = wa * a + wb * b
            want /= np.linalg.norm(want)
            self.assertTrue(np.allclose(out[0, x], want, atol=1e-5), x)

    def test_a_scale_that_is_not_a_power_of_two_wraps_seamlessly(self):
        """Her 2026-11-22 (a50 cor floor, scale 6.0, 128 px normal on a 256 px base: 42.7 px a repeat): the base's left and right columns are as close as two neighbour columns. The old round(w / scale) tile cropped mid motif."""
        n = smooth_normals(np.random.default_rng(5), 128)
        flat = np.full((256, 256, 3), 180, np.uint8)

        def seam_and_step(normals_):
            baked = np.clip(flat.astype(np.float32) * mr.relief_intensity(normals_)[..., None] + 0.5, 0, 255).astype(np.uint8).astype(float)
            return float(np.abs(baked[:, 0] - baked[:, -1]).mean()), float(np.abs(np.diff(baked, axis=1)).mean())
        seam, step = seam_and_step(mr.scaled_normals(n, (256, 256), 6.0))
        self.assertGreater(step, 0.2, "the test needs a pattern that moves between columns")
        self.assertLessEqual(seam, step * 1.5, (seam, step))
        tw = int(round(256 / 6.0))   # mutation: the old tile (round(w / scale) px, tiled and cropped) misses the wrap
        one = mr.scaled_normals(n, (tw, tw), 1.0)
        old = np.tile(one, (-(-256 // tw), -(-256 // tw), 1))[:256, :256]
        old_seam, old_step = seam_and_step(old)
        self.assertGreater(old_seam, old_step * 2.0, (old_seam, old_step))

    def test_taps_average_a_repeat_with_fewer_texels_than_the_normal_map(self):
        n = smooth_normals(np.random.default_rng(6), 128)
        n = n + np.random.default_rng(7).normal(scale=0.08, size=n.shape).astype(np.float32)   # fine grain a point sample aliases
        n /= np.linalg.norm(n, axis=-1, keepdims=True)
        old = mr.MAX_TAPS
        try:
            mr.MAX_TAPS = 1
            point = mr.scaled_normals(n, (256, 256), 6.0)
            mr.MAX_TAPS = 8
            area = mr.scaled_normals(n, (256, 256), 6.0)
        finally:
            mr.MAX_TAPS = old
        self.assertEqual(old, 1)   # the approved look is the point sample
        self.assertLess(float(np.abs(np.diff(area, axis=1)).mean()), float(np.abs(np.diff(point, axis=1)).mean()))

    def test_the_old_tile_is_kept_for_the_other_maps(self):
        rng = np.random.default_rng(3)
        n = smooth_normals(rng, 32)
        out = mr.tile_normals(n, (64, 64), 4.0)
        self.assertEqual(out.shape, (64, 64, 3))
        self.assertTrue(np.allclose(out[:16, :16], out[16:32, 16:32], atol=1e-5))
        self.assertTrue(np.allclose(np.linalg.norm(out, axis=-1), 1.0, atol=1e-4))

    def test_scales_list_only_non_unit_pairs(self):
        base, bump = "levels\\c20\\bitmaps\\metal flat generic-copper", "levels\\c20\\bitmaps\\bump generic pattern"

        class Dep:
            def __init__(self, path, index):
                self.path, self.tag = path, Tag(path, index)

        class Senv:
            def __init__(self, scale, b=base):
                self.node = {"base map": Dep(b, 7), "bump map": Dep(bump, 8), "bump map scale": scale}

        class M:
            def find(self, cls):
                return [Senv(10.0), Senv(1.0, "levels\\c20\\bitmaps\\other")] if cls == "senv" else []
        self.assertEqual(mr.relief_scales(M()), {7: 10.0})

    def test_converter_fills_the_scales(self):
        self.assertIn("RELIEF_SCALE.update(mrel.relief_scales(m, MAP_ID))", CONVERT)


OLD_LIGHT = (-0.55, 0.45, 0.70)


def old_intensity(n):
    """Reference: tools/assets/metal_relief.py before F-RELIEF-BAKE-B21 (HEAD f61cef20), relief_intensity."""
    L = np.array(OLD_LIGHT, np.float32)
    L = L / np.linalg.norm(L)
    return np.clip(1.0 + 1.0 * (n @ L - L[2]), 0.0, 1.0)


def old_apply(img, n):
    rgba = np.asarray(img.convert("RGBA"), np.float32)
    rgba[..., :3] *= old_intensity(n)[..., None]
    return Image.fromarray(np.clip(rgba + 0.5, 0, 255).astype(np.uint8), "RGBA")


def old_normals(n, size, scale):
    """Reference: the old bump_normals after the palette decode: tile_normals for a scale, LANCZOS to the base size otherwise."""
    if abs(scale - 1.0) > 1e-6:
        w, h = size
        tw, th = max(1, int(round(w / scale))), max(1, int(round(h / scale)))
        one = np.stack([np.asarray(Image.fromarray(np.ascontiguousarray(n[..., k]), "F").resize((tw, th), Image.Resampling.LANCZOS)) for k in range(3)], -1)
        out = np.tile(one, (-(-h // th), -(-w // tw), 1))[:h, :w]
        return out / np.maximum(np.linalg.norm(out, axis=-1, keepdims=True), 1e-6)
    if (n.shape[1], n.shape[0]) != size:
        n = np.stack([np.asarray(Image.fromarray(n[..., k], "F").resize(size, Image.Resampling.LANCZOS)) for k in range(3)], -1)
        n /= np.maximum(np.linalg.norm(n, axis=-1, keepdims=True), 1e-6)
    return n


class FakeBump:
    def __init__(self, idx):
        h, w = idx.shape
        self.node = {"bitmap data": [{"width": w, "height": h, "pixel data offset": 0, "pixel data size": w * h, "flags": 0}]}
        self.data = idx.tobytes()


def unswizzle(*a):
    raise AssertionError("linear bitmaps only")


class OtherMapsKeepTheOldBake(unittest.TestCase):
    """Lead 2026-11-22: the 13 multiplayer maps and c40 keep the old relief bake byte for byte; only the nine campaign maps take the new one."""
    OTHERS = (None, "c40", "beavercreek", "bloodgulch", "boardingaction", "carousel", "chillout", "damnation", "hangemhigh", "longest", "prisoner", "putput", "ratrace", "sidewinder", "wizard")

    def idx(self, side=16, seed=11):
        return np.random.default_rng(seed).integers(0, 256, (side, side), dtype=np.uint8)

    def test_the_campaign_set_is_the_torch_bump_list(self):
        import torch_bump
        self.assertEqual(frozenset(torch_bump.MAPS), mr.CAMPAIGN_MAPS)
        self.assertEqual(9, len(mr.CAMPAIGN_MAPS))
        for mid in self.OTHERS:
            self.assertFalse(mr.campaign(mid), mid)

    def test_intensity_and_apply_are_the_old_bytes(self):
        n = smooth_normals(np.random.default_rng(8), 32)
        img = Image.fromarray(np.random.default_rng(9).integers(0, 256, (32, 32, 4), dtype=np.uint8), "RGBA")
        for mid in self.OTHERS:
            self.assertTrue(np.array_equal(mr.relief_intensity(n, mid), old_intensity(n)), mid)
            self.assertTrue(np.array_equal(np.asarray(mr.apply_relief(img, n, mid)), np.asarray(old_apply(img, n))), mid)
        self.assertFalse(np.array_equal(mr.relief_intensity(n, "a50"), old_intensity(n)))   # the campaign maps do take the new key

    def test_normals_are_the_old_bytes(self):
        import pvr_bump
        idx = self.idx()
        bump = FakeBump(idx)
        n16 = pvr_bump.normal_vectors(idx)
        for size, scale in (((16, 16), 1.0), ((32, 32), 1.0), ((64, 16), 1.0), ((32, 32), 3.0), ((64, 64), 6.0)):
            for mid in self.OTHERS:
                got = mr.bump_normals(bump, bump, size, unswizzle, scale, mid)
                self.assertTrue(np.array_equal(got, old_normals(n16, size, scale)), (mid, size, scale))
            new = mr.bump_normals(bump, bump, size, unswizzle, scale, "a50")
            if size != (16, 16) or scale != 1.0:
                self.assertFalse(np.array_equal(new, old_normals(n16, size, scale)), (size, scale))   # the campaign sampling is another one

    def test_tables_are_the_old_ones(self):
        base = mr.pairs()
        for mid in self.OTHERS:
            self.assertEqual(base, mr.pairs(mid), mid)
        self.assertGreater(len(mr.pairs("a50")), len(base))
        new = "levels\\a50\\bitmaps\\covenant circuits"
        self.assertEqual(1, len(mr.relief_table(FakeMap([new, "levels\\a50\\bitmaps\\covenant circuits bump"]), "a50")))
        self.assertEqual({}, mr.relief_table(FakeMap([new, "levels\\a50\\bitmaps\\covenant circuits bump"]), "beavercreek"))
        self.assertEqual({}, mr.relief_table(FakeMap([new, "levels\\a50\\bitmaps\\covenant circuits bump"])))

    def test_mutation_a_campaign_gate_that_is_always_on_moves_the_other_maps(self):
        src = MR_SOURCE.replace("return map_id in CAMPAIGN_MAPS", "return True")
        self.assertNotEqual(src, MR_SOURCE)
        ns = {"__file__": str(ROOT / "tools" / "assets" / "metal_relief.py"), "__name__": "metal_relief_mut"}
        exec(compile(src, "metal_relief_mut", "exec"), ns)
        n = smooth_normals(np.random.default_rng(8), 32)
        self.assertFalse(np.array_equal(ns["relief_intensity"](n, "beavercreek"), old_intensity(n)))
        self.assertGreater(len(ns["pairs"]("beavercreek")), len(mr.pairs("beavercreek")))

    def test_the_converter_passes_the_map(self):
        for call in ("mrel.relief_table(m, MAP_ID)", "mrel.relief_scales(m, MAP_ID)", "RELIEF_SCALE.get(tag.index, 1.0), MAP_ID), MAP_ID)"):
            self.assertIn(call, CONVERT)


class Wiring(unittest.TestCase):
    def test_default_is_empty(self):
        self.assertEqual(cbm.RELIEF_FROM_BUMP, {})

    def test_applied_after_the_bump_alpha_on_the_base_level_only(self):
        a = CONVERT.index("img = apply_bump_alpha(m, img, ALPHA_FROM_BUMP[tag.index])")
        b = CONVERT.index("if bi == 0 and tag.index in RELIEF_FROM_BUMP:")
        self.assertLess(a, b)
        self.assertIn("mrel.apply_relief(img, mrel.bump_normals(m, RELIEF_FROM_BUMP[tag.index], img.size, morton_unswizzle, RELIEF_SCALE.get(tag.index, 1.0), MAP_ID), MAP_ID)", CONVERT)
        self.assertLess(b, CONVERT.index("target_size(tag.path, bd[\"width\"]"))   # at the source size: the resize to the baked size follows

    def test_main_fills_the_table_per_map(self):
        self.assertIn("RELIEF_FROM_BUMP.update(mrel.relief_table(m, MAP_ID))", CONVERT)

    def test_gallery_build_never_bakes_it(self):
        self.assertNotIn("RELIEF_FROM_BUMP", (ROOT / "tools" / "assets" / "build_gallery.py").read_text(encoding="utf-8"))

    def test_a_changed_light_makes_the_bitmaps_step_stale(self):
        row = re.search(r'"bitmaps": \(([^\n]*\n[^\n]*)\)', VERIFY).group(1)
        self.assertIn("tools/assets/metal_relief.py", row)
        self.assertIn("tools/assets/metal_relief.json", row)

    def test_entries_record_the_bump_used(self):
        self.assertIn('sub["relief"] = RELIEF_FROM_BUMP[tag.index].path', CONVERT)


if __name__ == "__main__":
    unittest.main()
