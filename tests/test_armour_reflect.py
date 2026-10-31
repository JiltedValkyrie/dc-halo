"""CHIEF ARMOUR REFLECTION, BAKED (her pick Option 1, 2026-10-30; docs/plans/CHIEF_ARMOUR_GRAPHICS.md): convert_bitmaps.apply_reflection adds REFLECT_K x cube mean x the multipurpose RED per texel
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


class Bake(unittest.TestCase):
    def test_constants(self):
        self.assertEqual(cb.REFLECT_K, 0.5)   # the default object lighting reflection tint alpha (object_lights.c:469-482)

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
        self.assertGreaterEqual(src.count("img = apply_reflection(m, img, REFLECT[tag.index])"), 3)   # the bot copy, the player's map, the hero 512
        self.assertIn("REFLECT.update(reflect_table(m))", src)


class Runtime(unittest.TestCase):
    def test_gameplay_drops_the_armour_pass_only(self):
        self.assertIn("#define ARMOUR_REFLECTION_BAKED 1", LEVEL)
        self.assertIn("return ARMOUR_REFLECTION_BAKED && ev->min_level >= ENV_LEVEL_FULL && ev->min_level <= ENV_LEVELS && ev->mask >= 0 && !gallery_on;", LEVEL)   # the visor (min level 1) stays
        self.assertIn("env_level_draws(level, ev->min_level) && !env_texture_baked_away(ev)", LEVEL)

    def test_only_mask_records_are_baked_away(self):   # review 2026-10-30: vehicles, monitor, Mark VI, H2 Chief are min level FULL too
        self.assertIn("ev->mask >= 0 && !gallery_on", LEVEL)
        self.assertIn("return cinema_mode && draw_env_on && m->env &&", LEVEL)   # every baked scene, with the scene's tint or the object's own (F73): no env_light_from_tint gate

    def test_cutscene_mask_pass_and_wear_bake(self):
        self.assertIn("static int cine_armour_mask_on(", LEVEL)
        gate = LEVEL[LEVEL.index("static int cine_armour_mask_on("):]
        gate = gate[:gate.index("\n}\n")]
        self.assertNotIn("env_light_from_tint", gate)                       # her b6 boot: the a10 / a30 scenes set no scene tint and had no moving glint
        self.assertIn("draw_env_light[0] > ARMOUR_BAKED_REFLECTION", gate)  # the part beyond the baked 0.5 (a30 bridge's default 0.5 draws nothing)
        self.assertIn("draw_ring_part(m, part, (unsigned)shader, ARMOUR_BAKED_REFLECTION)", LEVEL)
        self.assertIn("(ext & 255u) == ENV_LEVEL_FULL && env_record_mask_tag(ext)", LEVEL)
        bm = (ROOT / "tools" / "assets" / "convert_bitmaps.py").read_text(encoding="utf-8")
        self.assertIn("def apply_wear(", bm)
        self.assertIn("WEAR_BAKE_ON and tag.index in WEAR", bm)
        self.assertGreaterEqual(bm.count("img = apply_wear(m, img, WEAR[tag.index])"), 3)
        self.assertIn("def chief_mask_sources(", bm)


if __name__ == "__main__":
    unittest.main()
