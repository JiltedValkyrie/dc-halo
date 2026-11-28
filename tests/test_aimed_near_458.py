"""#458 (her real-hardware report, Lead GO v1 2026-11-20): at OBJECT DETAIL DYNAMIC (aimf.on) the aimed hostile is pinned to the NEAR mesh in draw_models after the character LOD rules;
a full list, the mesh range and the xxfar past 55 wu (#265) stay in charge; the match build has a stub; the VERBOSE row is capped. Source pins, no suite."""
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def read(rel):
    return (ROOT / rel).read_text(encoding="utf-8").replace(chr(13) + chr(10), chr(10))


class AimedNear(unittest.TestCase):
    def setUp(self):
        self.level = read("src/level.c")

    def test_the_test_is_campaign_dynamic_only(self):
        at = self.level.index("static int aimf_pinned(const placement_t *pl) {")
        body = self.level[at:self.level.index("}\n", at)]
        for part in ("aimf.on", "campaign_mode", "!cinema_mode", "!gallery_on", "!firefight_mode", "aimf.target.actor >= 0", "pl->actor == aimf.target.actor"):
            self.assertIn(part, body)

    def test_match_build_has_a_stub(self):
        self.assertIn("static int aimf_pinned(const placement_t *pl) { (void)pl; return 0; }", self.level)

    def test_the_pin_follows_the_lod_rules_and_keeps_full_list_and_mesh_range(self):
        lod = self.level.index("mode = placement_lod_mode(&lod_in);")
        pin = self.level.index("const int aim_pin = placement_enemy(pl)")
        far = self.level.index("&& !aim_pin && (int)placement_order[k].i != near_ally && frame_far(")
        bal = self.level.index("mode == IMPOSTOR_DRAW_NEAR && !aim_pin && (int)placement_order[k].i != near_ally && balanced_far(m, pl)")
        xx = self.level.index("if (enemy_xxfar && mode == IMPOSTOR_DRAW_NEAR) mode = IMPOSTOR_DRAW_FAR;")
        self.assertLess(lod, pin)
        self.assertLess(pin, far)
        self.assertLess(far, bal)
        self.assertLess(bal, xx)   # the xxfar past 55 wu still turns a near pick far
        line = self.level[pin:self.level.index("\n", pin)]
        for part in ("!choice.list_full", "!choice.beyond_mesh", "!m->hero", "!m->chief", "!pl->vehicle", "!pl->bot"):
            self.assertIn(part, line)

    def test_verbose_row_is_capped_and_once_per_actor(self):
        self.assertIn("#define AIM_PIN_ROWS 40u", self.level)
        self.assertIn("!translucent && show_stats >= 2 && pl->actor != aim_pin_last && aim_pin_rows < AIM_PIN_ROWS", self.level)
        self.assertIn("aim_pin_last = -1; aim_pin_rows = 0;", self.level)


if __name__ == "__main__":
    unittest.main()
