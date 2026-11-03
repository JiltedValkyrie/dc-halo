"""Zoomed in, the held weapon and the arms are not drawn (her ruling 2026-10-28: instant, no fade, no alpha; drawn again the frame the zoom ends).

OpenCE: interface/first_person_weapons.c first_person_weapon_render_update (:653-660) makes the first person weapon visible only in the first person
perspective with player_control_get_zoom_level == NONE. The port: level.c draw_viewmodel (the first person gun and arms, every mode) and draw_models
(the Outpost / FIREFIGHT third person Chief, whose body carries the gun and the arms: skipped while zoom_level >= 0 and ff_tp_active()).
Source pins only: the draw path needs the SH-4 build and a booted image."""
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


class ZoomHidePins(unittest.TestCase):
    def setUp(self):
        self.level = (ROOT / "src/level.c").read_text(encoding="utf-8")

    def test_first_person_gun_and_arms_are_not_drawn_while_zoomed(self):
        start = self.level.index("static void draw_viewmodel(int translucent) {")
        head = self.level[start:start + 900]
        self.assertIn("(firefight_mode && chase_view_on) || zoom_level >= 0)", head)

    def test_outpost_third_person_body_with_its_gun_and_arms_is_not_drawn_while_zoomed(self):
        self.assertIn("if (zoom_level >= 0 && (int)placement_order[k].i == player_foot_placement && ff_tp_active()) continue;", self.level)

    def test_no_fade_or_alpha_for_the_held_weapon(self):
        for needle in ("zoom_fade", "weapon_alpha", "zoom_alpha"):
            self.assertNotIn(needle, self.level, needle)
        # the OpenCE camo fade (camo_viewmodel_alpha) is a separate feature: the only viewmodel_alpha is the camo one, and it never reads the zoom
        self.assertEqual(self.level.count("viewmodel_alpha"), self.level.count("camo_viewmodel_alpha"))
        body = self.level[self.level.index("static float camo_viewmodel_alpha("):]
        body = body[:body.index("\n}\n")]   # the function (a match fades by the camo value, F15.k; the campaign by camo_ticks)
        self.assertIn("camo_ticks", body)
        self.assertNotIn("zoom", body)

    def test_the_trace_row_names_the_struck_actor(self):
        self.assertIn("first %d kind %d variant %u faction %u world %d", self.level)


if __name__ == "__main__":
    unittest.main()
