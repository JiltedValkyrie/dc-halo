"""OUTPOST fixes of the b8 tester report (2026-10-28): source pins for the glue in level.c / gameplay.c and the dock shield in arena_bake.py.
The numbers are host tested elsewhere (outpost_intro_test.c reader hold, ff_loot_test.c drops, ff_terminal_test.c). Run: python -m unittest tests.test_outpost_b8"""
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def read(rel):
    return (ROOT / rel).read_text(encoding="utf8")


class Advance(unittest.TestCase):
    """O5: enemies press on instead of camping (GP_AI_ADVANCE)."""

    def test_flag_lifts_the_crouch_halt_and_the_hold(self):
        gp = read("src/gameplay.c")
        self.assertIn("if (a->ai_flags & GP_AI_ADVANCE) return 0;", gp)
        self.assertIn("(a->ai_flags & GP_AI_HOLD) && !(a->ai_flags & GP_AI_ADVANCE)", gp)
        self.assertIn("#define GP_AI_ADVANCE 1024u", read("src/gameplay.h"))

    def test_hunt_tick_sets_it_within_100_m_or_in_the_zone(self):
        level = read("src/level.c")
        self.assertIn("#define FF_ADVANCE_WU 32.8f", level)   # 100 m at 3.048 m a wu
        tick = level[level.index("static void firefight_hunt_tick("):]
        tick = tick[:tick.index("\n}\n")]
        self.assertIn("a->ai_flags |= GP_AI_ADVANCE;", tick)
        self.assertIn("in_zone || d2t < FF_ADVANCE_WU * FF_ADVANCE_WU", tick)


class FallenAllies(unittest.TestCase):
    """O2: an ally under the kill plane is put back on its last ground alive, a downed one is revived there."""

    def test_killz_respawns_bots(self):
        level = read("src/level.c")
        killz = level[level.index("static void firefight_killz(void) {"):]
        killz = killz[:killz.index("\n}\n")]
        self.assertIn("continue;", killz[killz.index("okz_place(&okz_bot[bot]"):][:400])
        self.assertIn("firefight_bot_revive(b);", killz)


class DockShield(unittest.TestCase):
    def test_bake_row_and_shield(self):
        bake = read("tools/assets/arena_bake.py")
        self.assertIn("docks=[LIFEPOD_DOCKS]", bake)
        self.assertIn("SEAL_NO_PORTAL = 32767", bake)
        self.assertIn("out[key] = [q for q in out[key] if not (x0 <= q[0] <= x1 and y0 <= q[1] <= y1)]", bake)   # nobody spawns shut in


if __name__ == "__main__":
    unittest.main()
