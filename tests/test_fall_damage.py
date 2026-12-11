"""The player's falling damage (src/fall_damage.h; OpenCE bipeds.c biped_falling_damage :803-870, matg falling damage + jpt globals\falling)."""
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
H = (ROOT / "src" / "fall_damage.h").read_text(encoding="utf-8")
LEVEL = (ROOT / "src" / "level.c").read_text(encoding="utf-8", errors="replace")
G = 0.0035651792 * 900.0   # wu/s^2: physics.c global_gravity per tick^2 x 30^2


def amount(v):
    lo, hi, kill = 0.14625687 * 30, 0.20683894 * 30, 0.3430028 * 30
    if not v > lo:
        return 0.0
    if v >= kill:
        return 10000.0
    s = min(max((v - lo) / (hi - lo), 0.0), 1.0)
    return (1 - s) * 10 + s * 155


class FallDamage(unittest.TestCase):
    def test_constants_are_the_matg_numbers(self):
        for name, value in (("FALL_MIN_SPEED", 0.14625687), ("FALL_MAX_SPEED", 0.20683894), ("FALL_KILL_SPEED", 0.3430028)):
            self.assertRegex(H, rf"#define {name} \({re.escape(str(value))}f \* 30\.0f\)")
        self.assertIn("#define FALL_DAMAGE_MINIMUM 10.0f", H)
        self.assertIn("#define FALL_DAMAGE_MAXIMUM 155.0f", H)

    def test_the_distances_of_the_tag_match_gravity(self):
        """harmful falling distance (3, 6) wu is the velocity pair: v = sqrt(2 g d)."""
        self.assertAlmostEqual((2 * G * 3.0) ** 0.5, 0.14625687 * 30, delta=0.05)
        self.assertAlmostEqual((2 * G * 6.0) ** 0.5, 0.20683894 * 30, delta=0.05)
        self.assertAlmostEqual((2 * G * 16.5) ** 0.5, 0.3430028 * 30, delta=0.1)

    def test_the_law(self):
        self.assertEqual(amount(1.4), 0.0)                  # a jump
        self.assertEqual(amount(4.38), 0.0)                 # 3 wu is the edge
        self.assertAlmostEqual(amount(4.40), 10.0, delta=1.0)
        self.assertAlmostEqual(amount((4.3877 + 6.2052) / 2), (10 + 155) / 2, delta=1.0)
        self.assertEqual(amount(6.3), 155.0)                # past the upper bound
        self.assertEqual(amount((2 * G * 58.0) ** 0.5), 10000.0)   # the 58 wu lift shaft: a kill

    def test_level_applies_it_to_the_walking_player_only(self):
        self.assertIn('#include "fall_damage.h"', LEVEL)
        i = LEVEL.index("static void player_fall_damage(float impact) {")
        body = LEVEL[i:LEVEL.index("\n}\n", i)]
        for gate in ("!campaign_mode", "firefight_mode", "cinema_mode", "gameplay.player.dead", "god_active()", "fall_damage_for_map(impact)", "gameplay_damage_player"):
            self.assertIn(gate, body)
        self.assertEqual(LEVEL.count("player_fall_damage(impact);"), 2)   # both landing branches


if __name__ == "__main__":
    unittest.main()
