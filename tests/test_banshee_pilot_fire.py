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
        self.assertIn("#define VEHICLE_PILOT_SPECIAL_DELAY 10.0f", source())


CC = shutil.which(os.environ.get("CC", "gcc"))


@unittest.skipUnless(CC and (ROOT / "third_party/sh4zam/include").exists(), "host compiler or SH4ZAM unavailable")
class Harness(unittest.TestCase):
    """tests/banshee_pilot_fire_test.c runs the REAL vehicle_pilot_fire (copied out of level.c) tick by tick: pulses of 8 ticks, rods only at a vehicle target and one burst per
    delay + 3 strafing charges, the delay running with no target, the patterns, the reset."""

    def test_pilot_trigger(self):
        level = source()
        a, a2 = level.index("static int16_t vehicle_pilot_burst[VEHICLE_MAX]"), level.index("static const wpn_mount_t *vehicle_mount")
        b = level.index("/* actor_combat.c:1051-1090 actor_combat_allow_special_fire_situation")
        tail = "    return held;" + chr(10) + "}" + chr(10)
        b2 = level.index(tail, b) + len(tail)
        with tempfile.TemporaryDirectory() as directory:
            (Path(directory) / "pilot_code.inc").write_text(level[a:a2] + chr(10) + level[b:b2])
            exe = Path(directory) / "t.exe"
            subprocess.run([CC, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-Dmemalign(a,n)=malloc(n)", '-DPILOT_CODE="pilot_code.inc"', "-I", str(ROOT / "src"), "-I", directory,
                            "-I", str(ROOT / "third_party/sh4zam/include"), str(ROOT / "tests/banshee_pilot_fire_test.c"), "-lm", "-o", str(exe)], check=True, capture_output=True, text=True)
            run = subprocess.run([str(exe)], capture_output=True, text=True)
        self.assertEqual(run.returncode, 0, run.stdout)
        self.assertIn("0 failures", run.stdout)


class Wiring(unittest.TestCase):
    def setUp(self):
        self.level = source()
        self.fire = function(self.level, "static int vehicle_pilot_fire(")

    def test_m1_damage_modifier_comes_from_the_firing_block(self):
        self.assertIn("p->weapon_damage_modifier", self.fire)
        self.assertIn("p->special_damage_modifier", self.fire)
        self.assertIn("gameplay.actors[pilot].fire.damage_mod = dm;", self.fire)

    def test_m2_the_primary_is_pulsed_with_the_team_row_and_pattern(self):
        self.assertIn("wpn_difficulty_team(WPN_DIFF_RATE_OF_FIRE, gameplay.difficulty, enemy)", self.fire)
        self.assertIn("pat->rate_of_fire > 0.0f", self.fire)
        self.assertIn("delay < 2 ? 2 : delay", self.fire)

    def test_m3_special_burst_is_timed_and_secondary_only(self):
        self.assertIn("VEHICLE_PILOT_SPECIAL_DELAY + 1.5f", self.fire)
        self.assertIn("if (vehicle_pilot_sec[vi]) held = 2;", self.fire)
        self.assertNotIn("held |= 2", self.level[self.level.index("static void vehicle_guns_frame(float dt) {"):])

    def test_clocks_tick_before_any_target_test(self):
        head = self.fire[:self.fire.index("if (!fire)")]
        for clock in ("special", "pulse", "gap"):
            self.assertIn(f"if (vehicle_pilot_{clock}[vi] > 0) vehicle_pilot_{clock}[vi]--;", head)

    def test_patterns_and_truncation(self):
        self.assertIn("WPN_DIFF_NEW_TARGET_DELAY", self.fire)
        self.assertIn("&p->new_target", self.fire)
        self.assertIn("&p->moving", self.fire)
        self.assertIn("moving > 1.0f", self.fire)   # actor_combat.c:1226-1227: |velocity|^2 > 1 in wu per tick (vehicle_t.vel is wu/tick)
        self.assertIn("shz_vec3_magnitude_sqr(shz_vec3_init(v->vel[0], v->vel[1], v->vel[2]))", self.fire)
        self.assertIn("(int16_t)(duration * 30.0f)", self.fire)
        self.assertIn("(int16_t)(sep * 30.0f)", self.fire)
        self.assertIn("pat->separation", self.fire)
        self.assertNotIn("+ 0.5f", self.fire)

    def test_trigger_delay_rounds_like_fast_ftol(self):
        self.assertIn("(int)lrintf(30.0f / rof)", self.fire)

    def test_new_target_timer_follows_the_target_not_the_alignment(self):
        head = self.fire[:self.fire.index("if (!fire)")]
        self.assertIn("vehicle_pilot_tgt[vi] != pa->target", head)   # :1696-1701 reset only when the target changes
        self.assertIn("vehicle_pilot_target[vi]++", head)            # :1657-1660 every tick a fire target exists
        self.assertNotIn("vehicle_pilot_target[vi] = 0; return", self.fire)

    def test_special_fire_allow_and_deny(self):
        allow = function(self.level, "static int vehicle_pilot_allow_special(int pilot)")
        self.assertIn("return player_vehicle >= 0;", allow)            # the player: only in a vehicle (:1051-1090)
        self.assertIn("GP_AI_SEATED) return 1;", allow)                # a unit in a vehicle: a vehicle prop
        self.assertIn("threats >= 3", allow)
        self.assertIn("6.0f * 6.0f", allow)
        self.assertIn("threats += player_vehicle >= 0 ? 15 : 10;", allow)
        self.assertIn("vehicle_pilot_deny[vi] = 3;", self.fire)      # :1820
        self.assertIn("vehicle_pilot_deny[vi] == 0", self.fire)      # :1767
        self.assertIn("vehicle_pilot_deny[vi]--;", self.fire)        # action_charge.c:146-150 per strafing charge
        self.assertIn("vehicle_pilot_next_sec[vi] = 0;   /* :1207-1212", self.fire)   # the allow rule again at the burst
        # the delay is spent whether or not the allow rule passes (:1807-1811 before :1812)
        spent = self.fire.index("vehicle_pilot_special[vi] = (int16_t)")
        self.assertLess(spent, self.fire.index("if (vehicle_pilot_allow_special(pilot))"))

    def test_state_is_reset(self):
        reset = function(self.level, "static void vehicle_pilot_reset(int vi)")
        for name in ("burst", "gap", "pulse", "special", "target", "sec", "next_sec", "pat", "deny", "was_strafe", "tgt"):
            self.assertIn(f"vehicle_pilot_{name}[vi]", reset)
        state = function(self.level, "static vehweapon_t *vehicle_gun_state(")
        self.assertIn("vehicle_pilot_reset(vi);", state)
        frame = function(self.level, "static void vehicle_guns_frame(float dt) {")
        self.assertRegex(frame, r"pilot < 0\) \{\n\s+vehicle_pilot_reset\(vi\);")
        self.assertIn("vehicle_pilot_reset_all();", function(self.level, "static void vehicle_checkpoint_restore(void) {"))
        self.assertIn("vehicle_pilot_reset_all();", function(self.level, "static void vehicle_defs_free(void)"))

    def test_the_pilot_hands_the_result_to_the_gun(self):
        frame = function(self.level, "static void vehicle_guns_frame(float dt) {")
        self.assertIn("held = vehicle_pilot_fire(vi, v, pilot, wpn_vehicle_ai_fire(m->weapon), wants && aim_dot >= VEHICLE_GUN_ALIGNED, strafe);", frame)


if __name__ == "__main__":
    unittest.main()
