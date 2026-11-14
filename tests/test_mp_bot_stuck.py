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

    def test_unstick_kinds(self):   # #169 S1: hop, crouch, around in turn; the crouched walk stays down; the level's hop keeps its room check
        bot = read("src/mp_bot.h")
        self.assertIn("return stuck_n ? (stuck_n - 1u) % 3u : MP_UNSTICK_AROUND;", bot)
        self.assertIn("o->hop = kind == MP_UNSTICK_HOP;", bot)
        self.assertIn("if (o->move && !(w->tick < b->unstick_until && b->unstick_kind == MP_UNSTICK_CROUCH)) o->crouch = 0;", bot)

    def test_push_rule(self):   # #256 (her rule 2026-11-10): 1 s of pushing, then a random open way with floor (never off a ledge); tests/mp_bot_test.c runs it
        bot = read("src/mp_bot.h")
        self.assertIn("#define MP_BOT_PUSH_TICKS 60", bot)
        self.assertIn("if (++b->stuck_walk < MP_BOT_PUSH_TICKS) return;", bot)
        self.assertIn("if (w->los(w->user, from, to)) return 0;   /* nothing under it: a ledge */", bot)
        self.assertIn("if (!open) { o->move = 0; return; }", bot)
        self.assertIn("if (o->hop && !r->hop[b] && !o->crouch && !amove_falling((unsigned)s) && mp_level_hop_room(a, o))", read("src/level.c"))

    def test_low_link_crouch(self):   # F-MP-NAV-CROUCH: the think's last word on the crouch (after the walk-stands rule); the level poses a crouch flag
        bot = read("src/mp_bot.h")
        self.assertIn("    if (o->move && mp_bot_low_link(b, w, o)) o->crouch = 1;", bot)
        self.assertIn("if (w->nav->links[k].to == to) return w->nav->links[k].kind == MP_LINK_WALK && (w->nav->links[k].pad & 1u);", bot)
        self.assertIn("if (o->crouch) a->dcrouch |= (uint8_t)(GP_DCROUCH_HELD | GP_DCROUCH_DOWN);", read("src/level.c"))

    def test_level_row(self):
        level = read("src/level.c")
        self.assertIn("w.stuck_watch = 1;", level)
        self.assertIn('printf("BOT stuck %d at %.1f,%.1f,%.1f %s:', level)
        self.assertIn("#define MP_LEVEL_STUCK_ROWS 24", level)
        self.assertIn('"BOT stuck"', read("src/serial_tier.h"))   # QUIET images leave it out

    def test_teleport_row(self):   # #227: a bot's ride through a gate leaves one row on a PARITYTEST image (SERIAL_VERBOSE), under the BOT rows' cap; a release image has none
        level = read("src/level.c")
        i = level.index('printf("BOT teleport %d: flag %d -> %d, %s')
        self.assertGreater(i, level.rindex("#if SERIAL_VERBOSE", 0, i))
        self.assertLess(i, level.index("#endif", i))
        self.assertIn("if (r->stuck_rows < MP_LEVEL_STUCK_ROWS) {   /* #227", level)

    def test_goal_row(self):   # #228 / #233: one BOT goal row a goal change on a PARITYTEST image (SERIAL_VERBOSE), its own cap; a release image has none
        level = read("src/level.c")
        i = level.index('printf("BOT goal %d persona %u at %.1f,%.1f: %s item')
        self.assertGreater(i, level.rindex("#if SERIAL_VERBOSE", 0, i))
        self.assertLess(i, level.index("#endif", i))
        self.assertIn("#define MP_LEVEL_GOAL_ROWS 32", level)
        self.assertIn("r->goal_rows < MP_LEVEL_GOAL_ROWS", level)

    def test_tracker(self):
        self.assertIn("| F-MP-BOT-STUCK |", read("docs/plans/FEATURE_GAPS.md"))


if __name__ == "__main__":
    unittest.main()
