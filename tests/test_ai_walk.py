"""AI movement harness (WP7): real gameplay.c + ai.c + collision.c over the real a10a BSP, portals and ai.bin (tests/ai_walk_test.c).

The numbers it prints are the before/after table of docs/PERF_NOTES.md "AI movement (WP7)". The assertions here are guards on the fixed
behaviour (they were measured against the pre-fix baseline recorded there); run `python tests/test_ai_walk.py -v` and read the KEY lines
with `AI_WALK_PRINT=1`."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
BSP = ROOT / "assets_build/a10/bsp"
AIBIN = ROOT / "assets_build/a10/campaign/ai.bin"


def run_harness(extra=()):
    """Compile and run the harness; returns {key: float}. Raises SkipTest without a compiler or the built a10 assets."""
    compiler = shutil.which(os.environ.get("CC", "gcc"))
    if not compiler and os.name == "nt":
        candidate = Path("C:/msys64/mingw64/bin/gcc.exe")
        if candidate.exists():
            compiler = str(candidate)
    if not compiler:
        raise unittest.SkipTest("host C compiler missing")
    for need in (BSP / "a10a.dcc", BSP / "a10a.dcb", BSP / "a10a.dcv", AIBIN):
        if not need.exists():
            raise unittest.SkipTest("built a10 assets missing: %s" % need)
    env = os.environ.copy()
    env["PATH"] = str(Path(compiler).parent) + os.pathsep + env.get("PATH", "")
    with tempfile.TemporaryDirectory() as temp:
        binary = Path(temp) / ("ai_walk" + (".exe" if os.name == "nt" else ""))
        subprocess.run([compiler, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-Isrc", "-Ithird_party/sh4zam/include",
                        "-Dmemalign(a,n)=malloc(n)", "tests/ai_walk_test.c", "src/ai.c", "src/ai_nav.c", "src/campaign.c", "src/gameplay.c",
                        "src/weapon.c", "src/collision.c", "-lm", "-o", str(binary)], cwd=ROOT, env=env, check=True)
        out = subprocess.run([str(binary), str(BSP / "a10a.dcc"), str(BSP / "a10a.dcb"), str(BSP / "a10a.dcv"), str(AIBIN), *extra],
                             cwd=ROOT, env=env, capture_output=True, text=True)
    if os.environ.get("AI_WALK_PRINT"):
        print(out.stdout)
    if out.returncode != 0:
        raise AssertionError("ai_walk_test failed (%d):\n%s\n%s" % (out.returncode, out.stdout, out.stderr))
    values = {}
    for line in out.stdout.splitlines():
        parts = line.split()
        if len(parts) == 2:
            try:
                values[parts[0]] = float(parts[1])
            except ValueError:
                pass
    return values


class AiWalkTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.m = run_harness()

    def test_harness_ran_over_real_data(self):
        m = self.m
        self.assertGreaterEqual(m["leg_count"], 10)
        self.assertGreaterEqual(m["fight_leg_count"], 10)
        self.assertGreaterEqual(m["enc_runs"], 3)
        self.assertGreater(m["fight_shots"], 0)           # the engaged legs really shoot while walking

    # The numbers below are guards on the WP7 behaviour; the pre-fix baseline is in docs/PERF_NOTES.md ("AI movement (WP7)"):
    # moved ratio 0.23 / 0.30, yaw max 135 / 180 deg a tick, 1197 fight ticks with a yaw jump over 30 deg.

    def test_every_actor_moves_every_tick(self):
        # OpenCE actors.c:4200-4243: 30 Hz for every actor (the baseline moved a quarter of the ticks: 7.5 Hz hops)
        self.assertGreater(self.m["walk_moved_ratio"], 0.9)
        self.assertGreater(self.m["fight_moved_ratio"], 0.9)
        self.assertLess(self.m["walk_longest_still"], 200)

    def test_turning_is_rate_limited(self):
        # bipeds.c:3428-3460: moving_turning_speed per tick (300 deg/s = 10 deg), no snaps from sense() or the goal
        for key in ("walk", "walkm", "walks", "fight", "fightgrunt"):
            self.assertLessEqual(self.m[key + "_yaw_max_deg"], 10.01, key)
            self.assertEqual(self.m[key + "_yaw_ticks_gt30"], 0, key)

    def test_walk_clip_follows_the_throttle(self):
        # level.c reads a->moving: the legs show idle only on the ticks the unit has no throttle (a turn in place at the facing gate). The old
        # rule (a->state == GP_MOVE) is reported next to it: a shot sets GP_ATTACK, the baseline showed idle legs for 674 of 4766 travelling ticks
        # of the arrived shooting legs, WP7 for 82 of 5487.
        self.assertLess(self.m["fight_ok_not_moving"], 0.05 * self.m["fight_ok_travel_ticks"])

    def test_portal_legs_arrive_without_rubbing(self):
        self.assertEqual(self.m["walkm_arrived"], self.m["walkm_legs"])
        self.assertLess(self.m["walkm_thwarted_per_100_moves"], 1.0)

    def test_wall_rubbing_does_not_get_worse(self):
        # single-cluster legs between positions with a wall between them cannot be walked (no pathfinding surface); the unit must at least stop
        # pushing at the wall: thwarted moves (a move that made under half its step) per 100 moves, baseline 29.9 walking in one cluster,
        # 44.0 shooting marine, 36.2 shooting grunt (the baseline's moves are 4 ticks long, so the real drop is 4 times these)
        self.assertLess(self.m["walks_thwarted_per_100_moves"], 12.0)
        self.assertLess(self.m["fight_thwarted_per_100_moves"], 14.0)
        self.assertLess(self.m["fightgrunt_thwarted_per_100_moves"], 8.0)
        self.assertGreaterEqual(self.m["walks_arrived"], 50)
        self.assertGreaterEqual(self.m["fight_arrived"], 50)

    # WP7b: the body yaw against the direction to the player at the moment of every shot (docs/PERF_NOTES.md "AI movement (WP7b)").
    # Baseline before the fix (shots with the body more than 45 / 90 / 135 degrees off the player; n shots):
    #   held   (GP_AI_HOLD) fight 56/13/0 of 225, fightgrunt 41/14/0 of 200, fighthold 507/311/128 of 752, enc 1258/956/496 of 1639
    #   moving (a->moving)  fight 280/194/92 of 421, fightgrunt 187/130/62 of 287, fighthold 263/193/89 of 401, enc 102/91/83 of 182
    def shot_share(self, phase, category, over):
        n = self.m["shot_%s_%s_n" % (phase, category)]
        self.assertGreater(n, 0, (phase, category))
        return self.m["shot_%s_%s_gt%d" % (phase, category, over)] / n

    def test_held_units_face_the_target_they_shoot(self):
        # A unit at its firing position turns to its target (action_fight.c:100-122 priority 5/7, bipeds.c:3428-3526). enc: the player jumps to
        # another spot every 5 s, so a few shots fall inside the turn.
        for phase in ("fight", "fightgrunt", "fighthold"):
            self.assertGreater(self.m["shot_%s_held_n" % phase], 100, phase)
            self.assertLess(self.shot_share(phase, "held", 45), 0.02, phase)
            self.assertLess(self.shot_share(phase, "held", 90), 0.01, phase)
        self.assertGreater(self.m["shot_enc_held_n"], 1000)
        self.assertLess(self.shot_share("enc", "held", 45), 0.03)
        self.assertLess(self.shot_share("enc", "held", 90), 0.02)

    def test_moving_units_aim_with_a_candidate_facing(self):
        # A moving engaged unit keeps one of the four candidate facings of its movement (actor_moving.c:2854-2929). What stays over 90 degrees is a
        # unit that was already walking away from the player when it saw him: the hysteresis (:2913-2916) keeps the candidate it faces, as OpenCE.
        for phase in ("fight", "fightgrunt", "fighthold"):
            self.assertLess(self.shot_share(phase, "moving", 90), 0.15, phase)
            self.assertLess(self.shot_share(phase, "moving", 135), 0.10, phase)
        self.assertLess(self.shot_share("enc", "moving", 90), 0.10)
        # all four directions are used (backing away and strafing really happen)
        for k in (1, 2, 3):
            self.assertGreater(self.m["shot_fight_moving_dir%d" % k], 0, k)
        self.assertGreater(self.m["shot_enc_moving_dir1"], 0)

    def test_encounters_do_not_flip_flop(self):
        self.assertLessEqual(self.m["enc_position_switches"], 6)
        self.assertEqual(self.m["enc_reversals"], 0)
        self.assertGreater(self.m["enc_hold_ticks"], 30000)


if __name__ == "__main__":
    unittest.main()
