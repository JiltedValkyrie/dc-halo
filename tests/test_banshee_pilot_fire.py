"""Banshee pilot fire = OpenCE actor_combat.c (her report 2026-10-26: two a30 Banshees too strong on Normal).
Pinned: the tag numbers (the a30 map's real tags through halotags, and a30 weapons.json; each skipped when not built) and the wiring in level.c:
M1 burst damage modifier (ai.c:636, actor_combat.c:1285-1345), M2 trigger pulse every max(2, 30 / (rof x row)) ticks (:2371-2404), M3 special (secondary trigger) burst every
special_fire_delay 10 s + 0..1.5 s while strafing (:1763-1832), the burst fires the secondary only (:2328); v2: clocks tick every tick (:1645-1656), moving / new target patterns
(:466-495), truncation, the pilot's team rows, state reset on a new vehicle, no pilot, level start and checkpoint revert."""
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]


def source():
    return (ROOT / "src/level.c").read_text()


def function(level, signature):
    start = level.index(signature)
    return level[start:level.index("\n}\n", start)]


class TagNumbers(unittest.TestCase):
    def test_a30_banshee_numbers(self):
        path = ROOT / "assets_build/a30/weapons.json"
        if not path.exists():
            self.skipTest("a30 not built")
        gun = [w for w in json.loads(path.read_text())["vehicle_weapons"] if w["path"].endswith("banshee gun")][0]
        fire = gun["firing"]
        self.assertEqual((fire["rate_of_fire"], fire["weapon_damage_modifier"], fire["special_fire_mode"]), (4.0, 0.5, 2))
        self.assertEqual((fire["burst_duration"], fire["burst_separation"]), ([1.0, 1.25], [0.6000000238418579, 0.800000011920929]))
        self.assertEqual(fire["moving"], [0.75, 1.0, 0.0, 2.0])
        self.assertEqual(fire["new_target"], [0.75, 1.5, 1.0, 2.0])
        self.assertEqual(gun["chamber_ticks"], 120)
        self.assertEqual(round(30 / 4.0), 8)   # (short)fast_ftol(30 / 4): rint(7.5) = 8 ticks on Normal (cseries.h:335-343), not the weapon's 5-6

    def test_special_fire_delay_is_the_tag_value(self):
        sys.path.insert(0, str(ROOT / "tools/assets"))
        try:
            import halotags as ht
            tags = ht.load_map("a30").tags
        except (Exception, SystemExit) as error:   # no map data on this machine
            self.skipTest(f"a30 map unavailable: {error}")
        pilot = [t for t in tags if t.path.endswith("banshee pilot")][0].node
        self.assertEqual(float(pilot["special fire delay"]), 10.0)
        self.assertEqual(float(pilot["special fire chance"]), 1.0)
        self.assertEqual(str(pilot["special fire situation"]), "strafing")
        self.assertEqual(str(pilot["special fire mode"]), "secondary trigger")
        self.assertIn("10.0f + 1.5f", (ROOT / "src/pilot_fire.h").read_text())


CC = shutil.which(os.environ.get("CC", "gcc"))


@unittest.skipUnless(CC, "host compiler unavailable")
class Harness(unittest.TestCase):
    """tests/banshee_pilot_fire_test.c runs the REAL src/pilot_fire.h tick by tick: bursts spaced lastfire + 1 + pause, a burst that outlives range and alignment, the rod roll without
    strafe or alignment, the new target clock, pulses of 8 ticks, the reset."""

    def test_pilot_trigger(self):
        with tempfile.TemporaryDirectory() as directory:
            exe = Path(directory) / "t.exe"
            subprocess.run([CC, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"),
                            str(ROOT / "tests/banshee_pilot_fire_test.c"), "-lm", "-o", str(exe)], check=True, capture_output=True, text=True)
            run = subprocess.run([str(exe)], capture_output=True, text=True)
        self.assertEqual(run.returncode, 0, run.stdout)
        self.assertIn("0 failures", run.stdout)


class Wiring(unittest.TestCase):
    def setUp(self):
        self.level = source()
        self.fire = function(self.level, "static int vehicle_pilot_fire(")
        self.header = (ROOT / "src/pilot_fire.h").read_text()

    def test_m1_damage_modifier_comes_from_the_firing_block(self):
        self.assertIn("p->weapon_damage_modifier", self.header)
        self.assertIn("p->special_damage_modifier", self.header)
        self.assertIn("gameplay.actors[pilot].fire.damage_mod = s->damage_mod;", self.fire)

    def test_m2_the_primary_is_pulsed_with_the_team_row_and_pattern(self):
        self.assertIn("wpn_difficulty_team(WPN_DIFF_RATE_OF_FIRE, gameplay.difficulty, enemy)", self.fire)
        self.assertIn("pat->rate_of_fire > 0.0f", self.header)
        self.assertIn("delay < 2 ? 2 : delay", self.header)
        self.assertIn("(int)lrintf(30.0f / rof)", self.header)   # fast_ftol rounds to nearest: 8 ticks at rate 4

    def test_m3_special_burst_is_timed_and_secondary_only(self):
        self.assertIn("10.0f + 1.5f", self.header)
        self.assertIn("if (s->sec) return 2;", self.header)
        self.assertNotIn("held |= 2", self.level[self.level.index("static void vehicle_guns_frame(float dt) {"):])

    def test_the_roll_needs_no_strafe_and_no_alignment(self):
        roll = self.header[self.header.index("if (p->special_fire_mode"):]
        roll = roll[:roll.index(chr(10))]
        self.assertIn("has_target", roll)
        self.assertNotIn("strafe", roll)
        self.assertNotIn("aligned", roll)
        self.assertNotIn("strafe", self.header[self.header.index("actor_start_burst */"):self.header.index("s->sec = s->next_sec")])   # :1207-1212 has no strafe term

    def test_patterns_and_truncation(self):
        self.assertIn("&p->new_target", self.header)
        self.assertIn("&p->moving", self.header)
        self.assertIn("shz_vec3_magnitude_sqr(shz_vec3_init(v->vel[0], v->vel[1], v->vel[2])) > 1.0f", self.fire)   # :1226-1227 in wu per tick
        self.assertIn("(int16_t)(seconds * 30.0f)", self.header)
        self.assertIn("pat->separation", self.header)
        self.assertIn("WPN_DIFF_NEW_TARGET_DELAY", self.fire)
        self.assertIn("WPN_DIFF_BURST_SEPARATION", self.fire)

    def test_state_machine_follows_actor_combat(self):
        h = self.header
        self.assertIn("else if (s->state == PF_BURSTING) fire = 1;", h)   # :1976-1979 range and alignment are not asked again
        self.assertIn("hold = fire && !in->aligned;", h)                    # :2025-2028
        self.assertIn("case PF_BURSTING: if (s->timer == 0) next = PF_PAUSING; break;", h)   # the tick the timer is 0: no shot, then the pause
        self.assertIn("if (!hold && s->timer == 0) next = PF_BURSTING;", h)
        self.assertIn("if (s->state != PF_BURSTING) {   /* :1662-1701 */", h)   # the target is re-read only while not bursting
        # the clock increments before the target test resets it
        self.assertLess(h.index("s->clock++"), h.index("if (target != s->target) s->clock = 0;"))

    def test_state_is_reset(self):
        self.assertIn("pilot_fire_reset(&vehicle_pilot[vi])", function(self.level, "static void vehicle_pilot_reset(int vi)"))
        state = function(self.level, "static vehweapon_t *vehicle_gun_state(")
        self.assertIn("vehicle_pilot_reset(vi);", state)
        frame = function(self.level, "static void vehicle_guns_frame(float dt) {")
        self.assertRegex(frame, r"pilot < 0\) \{\n\s+vehicle_pilot_reset\(vi\);")
        self.assertIn("vehicle_pilot_reset_all();", function(self.level, "static void vehicle_checkpoint_restore(void) {"))
        self.assertIn("vehicle_pilot_reset_all();", function(self.level, "static void vehicle_defs_free(void)"))

    def test_special_fire_allow(self):
        allow = function(self.level, "static int vehicle_pilot_allow_special(int pilot)")
        self.assertIn("return player_vehicle >= 0;", allow)
        self.assertIn("GP_AI_SEATED) return 1;", allow)
        self.assertIn("threats >= 3", allow)
        self.assertIn("6.0f * 6.0f", allow)
        self.assertIn("threats += player_vehicle >= 0 ? 15 : 10;", allow)

    def test_the_pilot_hands_the_result_to_the_gun(self):
        frame = function(self.level, "static void vehicle_guns_frame(float dt) {")
        self.assertIn("held = vehicle_pilot_fire(vi, v, pilot, wpn_vehicle_ai_fire(m->weapon), wants, aim_dot >= VEHICLE_GUN_ALIGNED, strafe);", frame)


if __name__ == "__main__":
    unittest.main()
