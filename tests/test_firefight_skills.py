"""OUTPOST O3 (Halo: DCE DEPARTURE): the bots' skills (src/firefight_allies_skills.h) in the allies' AI (tests/firefight_skills_test.c), and the level.c wiring:
the skill resolved per slot before the stand-ins (the preferred weapon's variant first), applied to every fresh bot actor, the ENGINEER's refill, the seat ranks."""
import unittest

import sys as _sys
from pathlib import Path as _Path
_sys.path.insert(0, str(_Path(__file__).resolve().parent))   # tests/ siblings import each other by module name (python -m unittest tests.X)
import test_firefight
from test_firefight import read


class SkillsHost(unittest.TestCase):
    run_c = test_firefight.FirefightHost.run_c

    def test_skills(self):
        self.assertIn("firefight_skills_test: ok", self.run_c(["tests/firefight_skills_test.c"]))


class SkillsWiring(unittest.TestCase):
    def test_level(self):
        level = read("src/level.c")
        self.assertIn('#include "outpost.h"', level)   # OUTPOST_RELEASE 0: every record all zero, today's bots
        self.assertIn("row = ffs_row_from_roster(o->skill, o->kind == OPR_KIND_MAR, o->pref_weapon, o->drive_pref, o->drive_skill, ob_companion_index(name) >= 0);", level)
        self.assertIn("ffs_resolve(OUTPOST_RELEASE, firefight_bot_row(i), &ff_bot_skill[i]);", level)
        self.assertIn("const char *suffix = ffs_variant_suffix(ff_bot_skill[i].weapon);", level)
        self.assertIn("memcpy(ff_allies.skill, ff_bot_skill, sizeof(ff_allies.skill));", level)
        self.assertIn("ff_allies.player_revive_time = ffs_player_revive_time(OUTPOST_RELEASE, ff_base_medbay);", level)
        self.assertEqual(level.count("firefight_bot_apply_skill(i);"), 3)   # the run's start, a revive, a ghost retry
        apply = level[level.index("static void firefight_bot_apply_skill(unsigned i) {"):]
        apply = apply[:apply.index("\n}\n")]
        for needle in ("gameplay_set_speed_scale(s, k->speed / gameplay_walk_speed(a->kind));", "gameplay_set_aim_scale(s, k->aim_error, k->turret_error);", "a->max_body *= k->health;"):
            self.assertIn(needle, apply)
        # F-AI-SPEED (Parity BACK 11-07): a bot with no skill (plain FIREFIGHT) gets the 1.0 wu/s base before the early return, not its kind's clip speed
        base = "if (!k->skill) { gameplay_set_speed_scale(s, 1.0f / gameplay_walk_speed(a->kind)); return; }"
        self.assertIn(base, apply)
        self.assertNotIn("if (!k->skill) return;", apply)
        self.assertLess(apply.index("gameplay_actor_t *a = &gameplay.actors[s];"), apply.index(base))
        revive =level[level.index("static void firefight_bot_revive(unsigned i) {"):]
        revive = revive[:revive.index("\n}\n")]
        self.assertLess(revive.index("firefight_bot_apply_skill(i);"), revive.index("a->health = a->max_body * FFV_HEALTH;"))   # the revive's health is a fraction of the scaled maximum
        self.assertIn("ffs_refill_step(&ff_refill[i], &ff_allies.skill[i], dt, to_player, ffa_nearest_enemy(&gameplay, b->pos))", level)
        self.assertIn("for (unsigned i = 0; i < FFA_BOTS; i++) ffs_refill_wave(&ff_refill[i]);", level)
        self.assertIn("o->drive_skill = ff_allies.skill[i].drive_skill;", level)

    def test_gameplay_aim_scale(self):
        g = read("src/gameplay.c")
        self.assertIn("actor_aim_scale[slot][0] = actor_aim_scale[slot][1] = 0.0f;", g)   # a fresh unit aims with its own error
        self.assertEqual(g.count("aim_scale_rows(&in.rows, slot, "), 2)                  # on foot and from a vehicle gun
        self.assertIn("void gameplay_set_aim_scale(int slot, float foot, float turret);", read("src/gameplay.h"))

    def test_caps_are_03s(self):
        """The capped amounts live in one table (03's outpost_caps.h); the skills header only names the flag."""
        h = read("src/firefight_allies_skills.h")
        self.assertIn('#include "outpost_caps.h"', h)
        for flag in ("OC_SK_MEDIC", "OC_SK_RUNNER", "OC_SK_GUNNER"):
            self.assertIn(flag, h)


if __name__ == "__main__":
    unittest.main()
