"""OUTPOST / FIREFIGHT spawn lanes (src/outpost_lanes.h, level.c firefight_lanes_ensure / firefight_outside_tick): the numbers on the host, the real collision of the four CE arenas
(skipped when not built) and the wiring."""
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which(os.environ.get("CC", "gcc"))
NL = chr(10)
SH4ZAM = ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"


def build(directory, test, extra=()):
    exe = Path(directory) / "t.exe"
    subprocess.run([CC, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-Dmemalign(a,n)=malloc(n)", "-I", str(ROOT / "src"), "-I", str(SH4ZAM), str(ROOT / "tests" / test), *extra, "-lm", "-o", str(exe)],
                   check=True, capture_output=True, text=True)
    return exe


@unittest.skipUnless(CC and SH4ZAM.exists(), "host compiler or SH4ZAM unavailable")
class Host(unittest.TestCase):
    def test_lanes_and_timers(self):
        with tempfile.TemporaryDirectory() as directory:
            run = subprocess.run([str(build(directory, "outpost_lanes_test.c"))], capture_output=True, text=True)
        self.assertEqual(run.returncode, 0, run.stdout)
        self.assertIn("0 failures", run.stdout)

    def test_real_arenas(self):
        built = ROOT / "assets_build"
        if not (built / "b30/bsp/b30a.dcc").exists() or not (built / "c40/bsp/c40_a.dcc").exists():
            self.skipTest("b30a / c40_a collision not built")
        with tempfile.TemporaryDirectory() as directory:
            run = subprocess.run([str(build(directory, "outpost_lanes_real_test.c", [str(ROOT / "src/collision.c")])), str(built), str(ROOT / "tools/assets/outpost_arenas")], capture_output=True, text=True)
        self.assertEqual(run.returncode, 0, run.stdout)
        self.assertIn("4 free play arenas run, 0 failures", run.stdout)
        for name, lanes in (("BEACHHEAD", 17), ("HIGH GROUND", 11), ("ICEFALL", 13), ("WHITEOUT", 15)):
            self.assertRegex(run.stdout, name + r"\s+\w+\s+\w+\s+barrier 1:\s+" + str(lanes) + " of 24 lanes")
        self.assertRegex(run.stdout, r"contract 17\s.*too few lanes")   # THE STACKS keeps its baked spots
        self.assertRegex(run.stdout, r"contract 2\s.*room: no barrier")
        self.assertRegex(run.stdout, r"contract 27\s.*too few lanes")   # d40h: two lanes ended under an unsteppable ledge, six are left, below the minimum
        self.assertRegex(run.stdout, r"HIGH GROUND.*lane ground 2\d\.\d \.\. 2\d\.\d")   # only the plateau: no lane at the cliff foot (ground 7)   # LIFEBOAT BAY is a room


class Wiring(unittest.TestCase):
    def setUp(self):
        self.level = (ROOT / "src/level.c").read_text()
        a = self.level.index("static void firefight_outside_tick(float dt) {")
        self.tick = self.level[a:self.level.index(NL + "}" + NL, a)]

    def test_the_picker_uses_the_lanes_first_and_falls_back(self):
        pick = self.level[self.level.index("static void firefight_spawn_spot("):]
        pick = pick[:pick.index("ffsp_watcher_t w[")]
        self.assertIn("if (ff_lanes.count) {", pick)
        self.assertIn("} else if (a && a->spawn_count) {", pick)   # the old inside spots when there is no lane
        z = self.level[self.level.index("static float firefight_bsp_spot_z("):]
        z = z[:z.index(NL + "}" + NL)]
        self.assertIn("ffsr_lane_at(&ff_lanes, x, y)", z)

    def test_lanes_are_built_lazily_once_the_collision_is_loaded(self):
        """level_firefight sets the run up BEFORE level_view loads the arena's .dcc (and the last run's unload left the collision empty): a build there found no ground at all."""
        self.assertIn("ff_arenas[arena].spawn_r, ff_arenas[arena].mayhem);" + NL + "        ff_lanes_ready = 0; memset(&ff_lanes, 0, sizeof(ff_lanes));", self.level)
        ensure = self.level[self.level.index("static void firefight_lanes_ensure(void) {"):]
        ensure = ensure[:ensure.index(NL + "}" + NL)]
        self.assertIn("if (a && !coll_loaded()) return;", ensure)
        self.assertLess(ensure.index("if (a && !coll_loaded()) return;"), ensure.index("ff_lanes_ready = 1;"))
        self.assertIn("ffsr_plan(&ff_lanes", ensure)
        self.assertIn("free(zc); free(reach);", ensure)
        self.assertNotIn("firefight_lanes_build", self.level)
        self.assertIn("firefight_lanes_ensure();" + NL + "    if (ff.over || !ff_lanes.count) return;", self.level)
        pick = self.level[self.level.index("static void firefight_spawn_spot("):]
        self.assertIn("firefight_lanes_ensure();", pick[:200])

    def test_the_tick_runs_after_the_kill_floor(self):
        self.assertIn("    firefight_killz();" + NL + "    firefight_pit_tick();" + NL + "    firefight_outside_tick(dt);", self.level)   # the river pit tick runs right after the kill floor, then the outside walkers (the ledge recovery that sat between them is removed, her order 2026-11-03)
        self.assertGreater(self.level.index("static void firefight_outside_tick(float dt) {"), self.level.index("static const gameplay_world_t combat_world="))   # it uses the death event

    def test_enemies_walk_in_and_die_by_the_clock(self):
        self.assertIn("ffsr_enemy_step(&ffsr_timer[i], a->id, outside, flyer, dt)", self.tick)
        self.assertIn("gameplay_damage_actor(&gameplay, i, 1.0e6f, &combat_world);", self.tick)
        self.assertIn("a->goal_valid = 1; ffsr_walking[i] = 1;", self.tick)
        self.assertIn("a->ai_flags |= GP_AI_FORCE_ACTIVE;", self.tick)   # an outside walker never sleeps (tick_dormancy)
        self.assertIn("a->goal_valid = 0; a->ai_flags &= (uint16_t)~GP_AI_FORCE_ACTIVE; ffsr_walking[i] = 0;", self.tick)
        self.assertIn("if (!ffa_enemy_faction(a->faction)) continue;", self.tick)   # only enemies are on the clock
        self.assertIn("(a->ai_flags & GP_AI_SEATED)", self.tick)                    # a seated unit is the vehicle's

    def test_the_player_and_the_bots_are_put_back(self):
        self.assertIn("ffsr_friend_step(&ffsr_player_out, outside, dt)", self.tick)
        self.assertIn("firefight_killz_player_to(to);", self.tick)
        self.assertIn("ffsr_friend_step(&ffsr_bot_out[bot], outside, dt)", self.tick)
        self.assertNotIn("gameplay_damage_player", self.tick)   # no damage, no death

    def test_the_constants_are_named_with_reasons(self):
        h = (ROOT / "src/outpost_lanes.h").read_text()
        for name, value in (("FFSR_WALKIN_S", "90.0f"), ("FFSR_OUT_S", "10.0f"), ("FFSR_PLAYER_BACK_S", "5.0f")):
            self.assertRegex(h, r"#define " + name + r"\s+" + value.replace(".", r"\.") + r"\s+/\*")


if __name__ == "__main__":
    unittest.main()
