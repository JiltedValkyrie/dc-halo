"""#342 (her 11-14): COVER ME stays at the player's back within a limit, ATTACK hunts and ends. The behaviour is tests/firefight_allies_drive_test.c; these pin the wiring."""
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
NL = chr(92) + "n"   # the two characters backslash n, as a C printf format has them


def read(rel):
    return (ROOT / rel).read_text(encoding="utf-8").replace(chr(13) + chr(10), chr(10))


class Orders(unittest.TestCase):
    def test_limits(self):
        a = read("src/firefight_allies.h")
        for name, value in (("FFA_COVER_FOLLOW_WU", "3.5f"), ("FFA_COVER_MAX_WU", "6.0f"), ("FFA_COVER_ENGAGE_WU", "15.0f"), ("FFA_HUNT_WU", "40.0f"),
                            ("FFA_HUNT_QUIET_S", "10.0f"), ("FFA_HUNT_MAX_S", "60.0f"), ("FFA_HUNT_LEG_S", "5.0f")):
            self.assertIn("#define %s %s" % (name, value), a)
        self.assertIn("if (ffa_bot_hunt(a, slot, in, dt, t, out)) return;", a)

    def test_wiring(self):
        d = read("src/firefight_allies_drive.h")
        self.assertIn("view.hunt_ok = a->orders[i].stance == FFB_STANCE_PUSH && ffa_hunt_enemy(", d)   # only an ATTACK bot scans
        self.assertIn("case FFA_WANT_HUNT:", d)
        lv = read("src/level.c")
        self.assertIn('printf("FF ORDER: %s %s, follow %s' + NL + '"', lv)
        self.assertIn('printf("FF ORDER: %s ATTACK over (%s), follows' + NL + '"', lv)
        self.assertIn("ff.chat.orders[i].stance = ff_allies.orders[i].stance = FFB_STANCE_NORMAL;", lv)


if __name__ == "__main__":
    unittest.main()
