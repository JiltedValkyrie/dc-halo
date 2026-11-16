"""#388 (her boot v0.82 b2: the player walked inside an Elite): after the frame's walk the player's pill is pushed out of each live actor's sphere (level.c player_bipeds_push;
OpenCE physics/collisions.c:1813-1846, units/bipeds.c:665 / :4043). Her order: extremely cheap, so the pins keep the cheap reject first and no allocation in it."""
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def body(text, name):
    start = text.index("static void %s(" % name)
    end = text.index("\n}\n", start)
    return text[start:end]


class PlayerBipeds(unittest.TestCase):
    def setUp(self):
        self.level = (ROOT / "src/level.c").read_text(encoding="utf-8")
        self.push = body(self.level, "player_bipeds_push")

    def test_called_once_a_frame_after_the_walk(self):
        walk = self.level[self.level.index("static int player_walk_bip("):]
        walk = walk[:walk.index("\n}\n")]
        self.assertEqual(walk.count("player_bipeds_push(feet,crouch,vel);"), 1)
        self.assertLess(walk.index("*impact=worst;"), walk.index("player_bipeds_push("))   # after the pieces loop: once a frame, not per piece

    def test_the_actors_opence_skips(self):
        self.assertIn("!a->occupied || a->state==GP_DEAD || (a->ai_flags & GP_AI_SEATED)", self.push)   # dead (:1802) and seated (:1829) bipeds are no features
        self.assertIn("BIPMOVE_KIND_PASSES_THROUGH_BIPEDS", self.push)   # the infection forms (:1820)
        self.assertIn("#define BIPMOVE_KIND_PASSES_THROUGH_BIPEDS (1u << 5)", (ROOT / "src/bipmove.h").read_text(encoding="utf-8"))   # _biped_passes_through_bipeds_bit

    def test_cheap_reject_first(self):
        reject = self.push.index("if(d2>reach*reach) continue;")
        self.assertLess(reject, self.push.index("amove_row("))   # the row lookup only for an actor within 1 wu
        self.assertLess(self.push.index("if(d2>=touch*touch"), self.push.index("shz_sqrtf("))   # the square root only for one that touches
        for alloc in ("malloc", "calloc", "printf"):
            self.assertNotIn(alloc, self.push)
        self.assertIsNone(re.search(r"(?<![\w])sqrtf\(", self.push))   # SH4ZAM

    def test_never_into_a_wall(self):
        self.assertIn("bipmove_point_solid(bsp,to) || bipmove_objects_point_solid(to)", self.push)
        self.assertIn("if(into<0.0f)", self.push)   # the walk velocity loses only its part into the actor


if __name__ == "__main__":
    unittest.main()
