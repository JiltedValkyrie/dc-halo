"""P1 (tester b8 report 2026-10-28, a10 lifepod bay 20 fps): the a10 lifepod's interior_* groups (3080 of 4615 triangles) are left out beyond
LIFEPOD_INTERIOR_WU in gameplay. Source pins: the mask is built from the shader names, draw_regions honours it, every draw_regions walk of a placement sets and clears it,
and cutscenes and the viewer are exempt."""
import re
import unittest
from pathlib import Path

LEVEL = (Path(__file__).resolve().parents[1] / "src" / "level.c").read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")


def body(sig):
    start = LEVEL.index(sig)
    return LEVEL[start:LEVEL.index("\n}\n", start)]


class LifepodInteriorTests(unittest.TestCase):
    def test_mask_from_names(self):
        self.assertIn('strcmp(name, "vehicles\\\\lifepod\\\\lifepod")', LEVEL)
        self.assertIn('strstr(sn, "\\\\interior_")', LEVEL)

    def test_rule_exempts_cutscenes_and_viewer(self):
        rule = body("static uint32_t interior_hide_mask(")
        for term in ("!cinema_mode", "!cinematic_on", "!gallery_on", "LIFEPOD_INTERIOR_WU"):
            self.assertIn(term, rule)

    def test_draw_regions_skips_masked_shaders(self):
        self.assertIn("draw_hide_mask >> shader & 1u", body("static void draw_regions("))

    def test_every_object_walk_sets_and_clears(self):
        sets = len(re.findall(r"draw_hide_mask = interior_hide_mask\(", LEVEL))
        clears = len(re.findall(r"draw_hide_mask = 0;", LEVEL))
        self.assertEqual(sets, 3)   # draw_models, the object detail walk, the planar fog walk
        self.assertGreaterEqual(clears, sets)


if __name__ == "__main__":
    unittest.main()
