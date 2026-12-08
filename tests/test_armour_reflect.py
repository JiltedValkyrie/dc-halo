"""CHIEF ARMOUR REFLECTION, BAKED (her pick Option 1, 2026-10-30; docs/archive/graphics/CHIEF_ARMOUR_GRAPHICS.md): convert_bitmaps.apply_reflection adds REFLECT_K x cube mean x the multipurpose RED per texel
after the change-colour tint; level.c stops the per-vertex armour pass in gameplay (ARMOUR_REFLECTION_BAKED), cutscenes and the viewer keep it."""
import sys
import unittest
from pathlib import Path
from types import SimpleNamespace

import numpy as np
from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import convert_bitmaps as cb  # noqa: E402

LEVEL = (ROOT / "src" / "level.c").read_text(encoding="utf-8", errors="replace")


from tests import xiso_config   # HALO_XISO: a named skip on each class; the module imports without the disc
XISO = xiso_config.present()
@unittest.skipUnless(XISO, xiso_config.REASON)
class Bake(unittest.TestCase):
    def test_constants(self):
        self.assertEqual(cb.REFLECT_K, 0.5)   # the default object lighting reflection tint alpha (object_lights.c:471-484)

    def test_adds_mean_times_red_per_texel(self):
        red = Image.fromarray(np.stack([np.array([[0, 255], [128, 0]], np.uint8)] * 3 + [np.full((2, 2), 255, np.uint8)], -1), "RGBA")
        img = Image.fromarray(np.full((2, 2, 4), (100, 100, 100, 255), np.uint8), "RGBA")
        orig = cb.decode
        cb.decode = lambda m, bd: red
        try:
            out = np.asarray(cb.apply_reflection(None, img, (SimpleNamespace(node={"bitmap data": [None]}), [200.0, 100.0, 0.0])))
        finally:
            cb.decode = orig
        self.assertEqual(tuple(out[0, 0, :3]), (100, 100, 100))                   # RED 0: matte, whatever the cube
        self.assertEqual(tuple(out[0, 1, :3]), (200, 150, 100))                   # RED 255: + 0.5 x mean
        self.assertEqual(tuple(out[1, 0, :3]), (150, 125, 100))                   # RED 128: about half of that
        self.assertEqual(out[0, 1, 3], 255)                                       # alpha untouched

    def test_order_after_the_tint_in_every_path(self):
        src = (ROOT / "tools" / "assets" / "convert_bitmaps.py").read_text(encoding="utf-8")
        self.assertEqual(src.count("img = detail_and_reflection(m, img, tag.index, "), 3)   # the bot copy, the player's map, the hero 512 (F-CHIEF-DETAIL-BAKE: with the detail, in the shader's order)
        self.assertIn("        img = apply_reflection(m, img, REFLECT[index])", src)
        self.assertIn("REFLECT.update(reflect_table(m))", src)


@unittest.skipUnless(XISO, xiso_config.REASON)
class VisorKeepsItsTexels(unittest.TestCase):
    """The visor shader shares the armour's base map: the baked reflection must skip its texels (her b6 x20 shot, FEATURE_GAPS F75: the visor turned pale lemon instead of the Xbox amber)."""

    def test_the_cover_is_the_uv_triangles_plus_a_texel(self):
        poly = np.array([[[0.25, 0.25], [0.75, 0.25], [0.25, 0.75]]])
        cover = cb.visor_cover([poly], (8, 8))
        self.assertTrue(cover[2, 2] and cover[3, 2] and cover[2, 3])           # inside
        self.assertFalse(cover[7, 7] and cover[0, 0])                           # far outside
        self.assertTrue(cover.sum() > 6)                                        # dilated, not a few texels
        self.assertEqual(cb.visor_cover(None, (4, 4)).sum(), 0)                 # no visor: nothing kept out

    def test_the_visor_texels_are_left_out_of_the_reflection(self):
        red = Image.fromarray(np.full((8, 8, 4), 255, np.uint8), "RGBA")
        img = Image.fromarray(np.full((8, 8, 4), (10, 10, 10, 255), np.uint8), "RGBA")
        poly = np.array([[[0.0, 0.0], [0.5, 0.0], [0.0, 0.5]]])
        orig = cb.decode
        cb.decode = lambda m, bd: red
        try:
            out = np.asarray(cb.apply_reflection(None, img, (SimpleNamespace(node={"bitmap data": [None]}), [100.0, 100.0, 100.0], [poly])))
            plain = np.asarray(cb.apply_reflection(None, img, (SimpleNamespace(node={"bitmap data": [None]}), [100.0, 100.0, 100.0])))   # the old two element row still works
        finally:
            cb.decode = orig
        self.assertEqual(tuple(out[0, 0, :3]), (10, 10, 10))                    # the visor's corner: its own colour
        self.assertEqual(tuple(out[7, 7, :3]), (60, 60, 60))                    # the armour: + 0.5 x 100
        self.assertEqual(tuple(plain[0, 0, :3]), (60, 60, 60))

    def test_wiring(self):
        src = (ROOT / "tools" / "assets" / "convert_bitmaps.py").read_text(encoding="utf-8")
        self.assertIn("visor_polys(m, n[\"base map\"].tag.index)", src)
        self.assertIn("red = np.where(visor_cover(refl[2], img.size), 0.0, red)", src)
        self.assertIn("shader.path != er.VISOR", src)

    def test_real_a10_chief_visor_region(self):
        try:
            import halotags as ht
            m = ht.load_map("a10")
        except Exception as exc:   # no disc image on this machine
            self.skipTest(str(exc))
        refl = cb.reflect_table(m)
        self.assertTrue(refl)
        rows = [r for r in refl.values() if len(r) == 3 and r[2]]
        self.assertTrue(rows, "the Chief's base map has visor triangles")
        cover = cb.visor_cover(rows[0][2], (512, 512))
        n = int(cover.sum())
        self.assertTrue(1500 < n < 6000, n)                                     # the visor is a small patch of the map (about 1,900 texels plus the dilation at 512)
        ys, xs = np.nonzero(cover)
        self.assertTrue(0.55 < xs.mean() / 512 < 0.72 and 0.15 < ys.mean() / 512 < 0.32)   # u .58-.69, v .21-.29 of the Chief colour map


@unittest.skipUnless(XISO, xiso_config.REASON)
class Runtime(unittest.TestCase):
    def test_gameplay_drops_the_armour_pass_only(self):
        self.assertIn("#define ARMOUR_REFLECTION_BAKED 1", LEVEL)
        self.assertIn("return ARMOUR_REFLECTION_BAKED && ev->min_level >= ENV_LEVEL_FULL && ev->min_level <= ENV_LEVELS && ev->mask >= 0 && (!gallery_on || gallery_baked_entry);", LEVEL)   # the visor (min level 1) stays; the viewer only for a baked Chief row (F77)
        self.assertIn("env_level_draws(level, ev->min_level) && !env_texture_baked_away(ev)", LEVEL)

    def test_only_mask_records_are_baked_away(self):   # review 2026-10-30: vehicles, monitor, Mark VI, H2 Chief are min level FULL too
        self.assertIn("ev->mask >= 0 && (!gallery_on || gallery_baked_entry)", LEVEL)
        self.assertIn("const int takes_glint = m->chief || cinema_mode || (gallery_on && gallery_baked_entry);", LEVEL)   # F85: the Chief in every scene and in play (no CHARACTER SHINE value gates the glint), with the scene's tint or the object's own (F73): no env_light_from_tint gate

    def test_cutscene_mask_pass_and_wear_bake(self):
        self.assertIn("static int cine_armour_mask_on(", LEVEL)
        gate = LEVEL[LEVEL.index("static int cine_armour_mask_on("):]
        gate = gate[:gate.index("\n}\n")]
        self.assertNotIn("env_light_from_tint", gate)                       # her b6 boot: the a10 / a30 scenes set no scene tint and had no moving glint
        self.assertIn("draw_env_light[0] * chief_glint_gain(m) > ARMOUR_BAKED_REFLECTION", gate)  # the part beyond the baked 0.5 (a30 bridge's default 0.5 draws nothing); REFLECTION X is in the gain where the alpha does not carry it
        self.assertIn("draw_ring_part(m, part, (unsigned)shader, ARMOUR_BAKED_REFLECTION)", LEVEL)
        self.assertIn("(ext & 255u) == ENV_LEVEL_FULL && env_record_mask_tag(ext)", LEVEL)
        bm = (ROOT / "tools" / "assets" / "convert_bitmaps.py").read_text(encoding="utf-8")
        self.assertIn("def apply_wear(", bm)
        self.assertIn("WEAR_BAKE_ON and tag.index in WEAR", bm)
        self.assertGreaterEqual(bm.count("img = apply_wear(m, img, WEAR[tag.index])"), 3)
        self.assertIn("def chief_mask_sources(", bm)


if __name__ == "__main__":
    unittest.main()
