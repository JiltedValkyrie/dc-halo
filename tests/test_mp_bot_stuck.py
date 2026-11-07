"""#40 (Parity b2: bots stood in one spot for minutes on bloodgulch / hangemhigh; F-MP-BOT-STUCK). The behaviour is host tested by tests/mp_bot_test.c (test_mp_engine): the
cautious watch ends after MP_BOT_WATCH_TICKS, a blocked walk recovers, a follower pair breaks, 8 bots on a nav grid all see and fire within 10 s (the ray share). level.c cannot
be built on the host: source pins for the BOT stuck row and the level's stuck_watch."""
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def read(path):
    return (ROOT / path).read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")


class MpBotStuck(unittest.TestCase):
    def test_brain(self):
        bot = read("src/mp_bot.h")
        self.assertIn("#define MP_BOT_WATCH_TICKS 150", bot)
        self.assertIn("#define MP_BOT_STUCK_TICKS 60", bot)
        self.assertIn("if (!w->stuck_watch) return;", bot)   # still bodies (the brain's host tests): never
        self.assertIn("mp_bot_stuck(b, w, o);\n    mp_bot_avoid(b, w, o);", bot)   # a grenade still outranks the unstick walk
        self.assertIn("const int cap = n > rays ? 1 : rays;", bot)
        self.assertIn("#define MP_BOT_WALL_HOLD_TICKS 150", bot)   # a BLOCKED chase stands and fires 5 s, tests/mp_bot_test.c
        self.assertEqual(bot.count("w->tick >= b->wall_until) mp_bot_go(b, w, b->known, o);"), 2)   # both hunt walks (the zerger's and the hunter's)
        self.assertIn("if (b->state == MP_BOT_ENGAGE) b->wall_until = w->tick + MP_BOT_WALL_HOLD_TICKS;", bot)

    def test_level_row(self):
        level = read("src/level.c")
        self.assertIn("w.stuck_watch = 1;", level)
        self.assertIn('printf("BOT stuck %d at %.1f,%.1f,%.1f %s:', level)
        self.assertIn("#define MP_LEVEL_STUCK_ROWS 24", level)
        self.assertIn('"BOT stuck"', read("src/serial_tier.h"))   # QUIET images leave it out

    def test_tracker(self):
        self.assertIn("| F-MP-BOT-STUCK |", read("docs/plans/FEATURE_GAPS.md"))


if __name__ == "__main__":
    unittest.main()
