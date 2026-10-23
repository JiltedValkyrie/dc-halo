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
        self.assertEqual(len(notes), 2, "the WORLD SERIES (LOW) and (HIGH) help texts")
        for line in notes:
            self.assertIn(CREDIT, line)
        readme = (ROOT / "README.md").read_text(encoding="utf-8")
        shadows = next(line for line in readme.splitlines() if line.startswith("| Object shadows | off,"))
        self.assertIn(CREDIT, shadows)

    def test_value_names(self):
        menu_draw = (ROOT / "src/menu_draw.c").read_text(encoding="utf-8")
        for name in ("ITALIAN", "FAIRY", "FOGGY HILL", "HEDGEHOG (LOW)", "HEDGEHOG (MED)", "HEDGEHOG (HIGH)", "WORLD SERIES (LOW)", "WORLD SERIES (HIGH)"):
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


class TwoVolumeTests(unittest.TestCase):
    """WORLD SERIES (HIGH) (user 2026-10-22): the receivers go out as PVR two-volume polygons, tinted inside Brooks' volumes; 64 B vertices cost two units."""

    def test_wiring(self):
        level = (ROOT / "src/level.c").read_text(encoding="utf-8")
        prim = level[level.index("static inline void prim_world("):]
        prim = prim[:prim.index("\n}\n")]
        for text in ("PVR_TA_CMD_MODIFIERMODE", "f.mode2_1 = f.mode2;", "f.mode3_1 = f.mode3;", "ta_mod2 = (uint8_t)two;"):
            self.assertIn(text, prim)
        self.assertIn("#define pvr_prim(data, size) level_prim((data), (size))", level)
        self.assertIn("if ((*(const uint32_t *)data >> 29) != 7u) ta_mod2 = 0;", level)
        for fn in ("static inline __attribute__((always_inline)) void ta_vertex(", "static void emit(", "static inline void mstrip_send("):
            body = level[level.index(fn):]
            body = body[:body.index("\n}\n")]
            self.assertIn("ta_vertex_inside(", body, fn)
        self.assertIn("chunk_strips(c, idx, cull, reject, SM_BASE, 1)", level)
        self.assertIn("if (m2) ta_vertex_inside(vu, vv, argb, oargb);", level)
        self.assertIn("t->vl -= m2 ? 2 : 1;", level)
        self.assertIn("pvr_set_shadow_scale(!shadow_tint, sv_scale);", level)
        self.assertIn("shadow_tint = shadow_mesh_mode >= 2;", level)
        self.assertIn("m2 %lu", level)

    def test_readme_cost(self):
        readme = (ROOT / "README.md").read_text(encoding="utf-8")
        row = next(line for line in readme.splitlines() if line.startswith("| Object shadows | off,"))
        self.assertIn("World Series (high)", row)
        self.assertIn("15,000", row)   # the floor's vertex budget in numbers


if __name__ == "__main__":
    unittest.main()
