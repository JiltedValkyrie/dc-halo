"""#195: the first-person flash (and the player's tracer start) sits on the posed gun's `primary trigger` marker, OpenCE's firing effect location
(interface/first_person_weapons.c:624); no marker or no rig keeps the old fixed offset."""
import re
import unittest
from pathlib import Path

LEVEL = (Path(__file__).resolve().parents[1] / "src" / "level.c").read_text(encoding="utf-8")


def function(name):
    m = re.search(r"\n(?:static )?[a-z_ ]+\b" + name + r"\([^;{]*\) \{", LEVEL)
    assert m, name
    end = LEVEL.index("\n}\n", m.end())
    return LEVEL[m.start():end + 3]


class FpMuzzle(unittest.TestCase):
    def test_marker_first_then_the_old_offset(self):
        body = function("player_hand_muzzle")
        self.assertIn('if (!tp && weapon_effect_position("primary trigger", out)) return;', body)
        self.assertLess(body.index("held_muzzle_usable"), body.index('weapon_effect_position("primary trigger"'))   # third person first, as before
        self.assertIn("m_fwd = tp ? 0.40f : 0.5f, m_up = tp ? 0.10f : 0.06f, m_right = tp ? 0.08f : 0.10f;", body)   # the fallback is unchanged

    def test_effect_position_says_found(self):
        body = function("weapon_effect_position")
        self.assertTrue(body.startswith("\nstatic int weapon_effect_position("))
        self.assertIn("found = 1;", body)
        self.assertIn("return found;", body)
        self.assertIn("shz_vec3_init(0.5f, -0.10f, -0.06f)", body)   # no marker: the same point as before


if __name__ == "__main__":
    unittest.main()
