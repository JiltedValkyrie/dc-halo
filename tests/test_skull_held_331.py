"""#331 (her b7: the pickup works; the held skull is very tiny, sits a little high, and she could switch to weapons nobody sees): source pins of the three changes. The look numbers are
Gouache's to judge on the test image; the switch rule is the gate: while a skull is held the weapon switch does nothing (SKULL_NO_FIRE: campaign, on foot)."""
import re
import unittest
from pathlib import Path

LEVEL = (Path(__file__).resolve().parents[1] / "src" / "level.c").read_text(encoding="utf-8")


class HeldSkull(unittest.TestCase):
    def test_the_weapon_switch_waits_while_a_skull_is_held(self):
        line = next(l for l in LEVEL.splitlines() if "co.pressed>>ACT_SWITCH_WEAPON" in l and "weapon_switch(&weapon)" in l)
        self.assertIn("!SKULL_NO_FIRE()", line)
        self.assertLess(line.index("!SKULL_NO_FIRE()"), line.index("weapon_switch(&weapon)"))   # before the switch runs, so it never cycles
        self.assertIn("#define SKULL_NO_FIRE() (skull_held && skull_world_ok() && player_vehicle < 0)", LEVEL)

    def test_a_held_skull_throws_no_grenade_as_the_ball_does_in_opence(self):
        line = next(l for l in LEVEL.splitlines() if "co.pressed>>ACT_GRENADE" in l and "player_throw_begin()" in l)
        self.assertIn("!SKULL_NO_FIRE()", line)           # weapons\ball\ball weapon flags 216 = prevents grenade throwing (items/weapon_definitions.h:34); melee stays allowed (no prevents-melee bit)
        self.assertLess(line.index("!SKULL_NO_FIRE()"), line.index("player_throw_begin()"))

    def test_the_skull_is_bigger_and_sits_lower_in_the_hands(self):
        span = float(re.search(r"#define SKULL_HAND_SPAN ([0-9.]+)f", LEVEL).group(1))
        drop = float(re.search(r"#define SKULL_HAND_DROP ([0-9.]+)f", LEVEL).group(1))
        self.assertGreater(span, 72.0)          # the b7 size (15 % of the screen height) was 'very tiny'
        self.assertLessEqual(span, 150.0)       # not the 40 % of the very first cut
        self.assertTrue(0.0 < drop <= 0.3)
        at = LEVEL[LEVEL.index("static void skull_hand_at("):]
        at = at[:at.index("\n}\n")]
        self.assertIn("SKULL_HAND_DROP * SKULL_HAND_SPAN * k", at)   # the posed grip only: the screen spot (no arms) keeps its place
        place = LEVEL[LEVEL.index("static void skull_hand_place("):]
        self.assertNotIn("SKULL_HAND_DROP", place[:place.index("\n}\n")])


if __name__ == "__main__":
    unittest.main()
