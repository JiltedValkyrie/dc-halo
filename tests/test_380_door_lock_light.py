"""#380 (her Xbox reference, a bright green strip above the a10 door keypads): the doors' `obj-light lock` soso is map-less and was skipped (draw_part_missing). It is drawn flat and self-lit in
lerp(GREEN, RED, locked), locked = the door's `device a in locked` (devices.c:306-332, device_function_inputs). Runtime only: by name at load. F78 / F82 displays untouched."""
import json
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
BS = chr(92)


def read(rel):
    return (ROOT / rel).read_text(encoding="utf-8").replace(chr(13) + chr(10), chr(10))


def body(text, head):
    at = text[text.index(head):]
    return at[:at.index("\n}\n")]


class DoorLockLight(unittest.TestCase):
    def setUp(self):
        self.level = read("src/level.c")
        self.regions = body(self.level, "static void draw_regions(const model_t *m, int lod, int translucent, int variant) {")
        at = self.regions.index("#380 DOOR LOCK LIGHT")
        self.branch = self.regions[self.regions.rindex("            if (", 0, at):self.regions.index("                continue;\n            }\n", at)]

    def test_name_rule_and_flag(self):
        self.assertIn('#define LOCK_LIGHT_SHADER "obj-light lock"', self.level)
        fn = body(self.level, "static int shader_lock_light_name(const model_t *m, unsigned i) {")
        self.assertIn("strstr(name, LOCK_LIGHT_SHADER) != NULL", fn)
        self.assertIn("if (m->kind[i] == 0 && m->tex[i] < 0 && shader_lock_light_name(m, i)) m->lock_light |= 1u << i;   /* #380 */", self.level)
        self.assertIn("m->screen_glass = m->screen_open = m->add_glow = m->lock_light = 0;", self.level)
        self.assertEqual(self.level.count("lock_light |= 1u << i;"), 1)

    def test_colours_are_the_machine_tags_bounds(self):
        for name, value in (("UNLOCKED_R", "0.15f"), ("UNLOCKED_G", "1.0f"), ("UNLOCKED_B", "0.37f"), ("LOCKED_R", "1.0f"), ("LOCKED_G", "0.08f"), ("LOCKED_B", "0.10f")):
            self.assertIn("#define LOCK_LIGHT_%s %s" % (name, value), self.level)

    def test_branch_is_before_the_missing_map_skip_and_only_for_the_flagged_part(self):
        self.assertLess(self.regions.index("#380 DOOR LOCK LIGHT"), self.regions.index("if (!t && kind != 4 && !sh4) { draw_part_missing = 1; continue; }"))
        self.assertIn("if (!t && kind == 0 && !sh4 && shader < 32 && (m->lock_light >> shader & 1u)) {", self.branch)
        self.assertIn("device_function_inputs(&devices.dev[lock_pl->device], &din);", self.branch)
        self.assertIn("locked = shz_saturatef(din.locked);", self.branch)
        self.assertIn("device_functions_live()", self.branch)
        self.assertIn("&models[lock_pl->model] == m", self.branch)
        self.assertIn("prim_world(&flat_model_header);", self.branch)
        self.assertIn("glass_rgb_reset();", self.branch)

    def test_the_placement_is_set_per_drawn_placement(self):
        self.assertIn("static const placement_t *lock_pl;", self.level)
        self.assertIn("lock_pl = m->lock_light ? pl : NULL;   /* #380: the door whose lock strip draw_regions colours */", self.level)
        self.assertLess(self.level.index("static const placement_t *lock_pl;"), self.level.index("static void device_function_inputs("))

    def test_f78_f82_displays_are_not_in_the_path(self):
        for word in ("screen", "monitor", "display", "F78", "F82"):
            self.assertNotIn(word, self.branch)
        self.assertEqual(self.level.count("LOCK_LIGHT_SHADER"), 2)   # the define and the one reader

    def test_baked_doors_carry_the_shader(self):
        p = ROOT / "assets_build" / "a10" / "models.json"
        if not p.is_file():
            self.skipTest("no baked a10 models.json")
        names = set()
        for r in json.loads(p.read_text(encoding="utf-8")):
            if "doors" in r["name"]:
                names.update(r.get("shaders", []))
        self.assertIn("levels" + BS + "a10" + BS + "shaders" + BS + "obj-light lock", names)


if __name__ == "__main__":
    unittest.main()
