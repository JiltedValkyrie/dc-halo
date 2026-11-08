"""F-BUMP-BAKE-METAL (tools/assets/metal_relief.py, convert_bitmaps RELIEF_FROM_BUMP): the bump relief of the metal panel family baked into the base map.
Synthetic bitmaps, no retail data: the formula (flat texel 1, dark only), the key light (image upper left), alpha untouched, the committed pair table, the converter wiring, the bake record keys."""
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


def normals(h, w, n):
    out = np.zeros((h, w, 3), np.float32)
    out[...] = n
    return out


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

    def test_key_light_is_the_image_upper_left(self):
        # the palette: +x = image right, +y = image up. A slope facing the upper left is lit (1), one facing the lower right is dark.
        toward = normals(2, 2, (-0.5, 0.4, 0.77))
        away = normals(2, 2, (0.5, -0.4, 0.77))
        self.assertAlmostEqual(float(mr.relief_intensity(toward).mean()), 1.0, places=5)
        self.assertLess(float(mr.relief_intensity(away).mean()), 0.7)
        self.assertLess(mr.LIGHT[0], 0.0)
        self.assertGreater(mr.LIGHT[1], 0.0)
        self.assertEqual(mr.STRENGTH, 1.0)

    def test_the_light_is_the_approved_one(self):
        l = np.array(mr.LIGHT, np.float32)
        l /= np.linalg.norm(l)
        self.assertTrue(np.allclose(np.abs(l), [0.5514, 0.4511, 0.7018], atol=2e-4))   # memory bump-bake-keylight, mirrored to the image upper left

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

    def test_the_two_flat_bumps_and_the_monitors_are_out(self):
        pairs = mr.pairs()
        for name in ("levels\\b30\\bitmaps\\metal flat generic", "levels\\a50\\bitmaps\\covenant metal generic", "levels\\a10\\bitmaps\\burn monitors"):
            self.assertNotIn(name, pairs)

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
    def test_tile_repeats_the_pattern(self):
        rng = np.random.default_rng(3)
        n = rng.normal(size=(32, 32, 3)).astype(np.float32)
        n[..., 2] = np.abs(n[..., 2]) + 0.5
        n /= np.linalg.norm(n, axis=-1, keepdims=True)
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
        self.assertIn("RELIEF_SCALE.update(mrel.relief_scales(m))", CONVERT)


class Wiring(unittest.TestCase):
    def test_default_is_empty(self):
        self.assertEqual(cbm.RELIEF_FROM_BUMP, {})

    def test_applied_after_the_bump_alpha_on_the_base_level_only(self):
        a = CONVERT.index("img = apply_bump_alpha(m, img, ALPHA_FROM_BUMP[tag.index])")
        b = CONVERT.index("if bi == 0 and tag.index in RELIEF_FROM_BUMP:")
        self.assertLess(a, b)
        self.assertIn("mrel.apply_relief(img, mrel.bump_normals(m, RELIEF_FROM_BUMP[tag.index], img.size, morton_unswizzle, RELIEF_SCALE.get(tag.index, 1.0)))", CONVERT)
        self.assertLess(b, CONVERT.index("target_size(tag.path, bd[\"width\"]"))   # at the source size: the resize to the baked size follows

    def test_main_fills_the_table_per_map(self):
        self.assertIn("RELIEF_FROM_BUMP.update(mrel.relief_table(m))", CONVERT)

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
