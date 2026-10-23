"""OBJECT SHADOWS names and help texts (user 2026-10-22): the WORLD SERIES credit John Brooks asked for stands in the menu help text and the README row."""
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CREDIT = "Used with permission by John Brooks"


class CreditTests(unittest.TestCase):
    def test_world_series_credit_in_menu_and_readme(self):
        menu_draw = (ROOT / "src/menu_draw.c").read_text(encoding="utf-8")
        start = menu_draw.index("case VROW_OBJECT_SHADOWS:")
        row = menu_draw[start:menu_draw.index("break;", menu_draw.index("snprintf(value, cap", start))]
        notes = [line for line in row.splitlines() if "front-row seats" in line]
        self.assertTrue(notes, "the WORLD SERIES help text")
        for line in notes:
            self.assertIn(CREDIT, line)
        readme = (ROOT / "README.md").read_text(encoding="utf-8")
        shadows = next(line for line in readme.splitlines() if line.startswith("| Object shadows | off,"))
        self.assertIn(CREDIT, shadows)

    def test_value_names(self):
        menu_draw = (ROOT / "src/menu_draw.c").read_text(encoding="utf-8")
        for name in ("ITALIAN", "FAIRY", "FOGGY HILL", "HEDGEHOG (LOW)", "HEDGEHOG (MED)", "HEDGEHOG (HIGH)", "WORLD SERIES (LOW)"):
            self.assertIn(f'"{name}"', menu_draw)


class FairyWiringTests(unittest.TestCase):
    """FAIRY (user 2026-10-22): the six nearest characters' feet are captured in the opaque pass and drawn as two cones on the caster's floor plane."""

    def test_wiring(self):
        level = (ROOT / "src/level.c").read_text(encoding="utf-8")
        self.assertIn("#define FAIRY_CASTERS 6", level)
        self.assertIn("shadow_pick_feet(m->node_c, m->node_r, m->nodes", level)
        self.assertIn("fairy_capture(m, pl, placement_order[k].i)", level)
        draw = level[level.index("static void draw_shadows(void) {"):]
        draw = draw[:draw.index("\n}\n")]
        for text in ("fairy_rank++ >= FAIRY_CASTERS", "shadow_foot_quad(", "shadow_foot_hdr", "fig_f->lit"):
            self.assertIn(text, draw)
        self.assertIn("shadow_fairy = video_shadow_fairy[s];", level)


if __name__ == "__main__":
    unittest.main()
