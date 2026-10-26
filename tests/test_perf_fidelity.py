"""PERF_PLAN phases 6-8 (OpenCE fidelity: traces OpenCE never casts, dormancy, the firing position search).

The behaviour is tested in C (tests/gameplay_test.c perf_fidelity, tests/ai_test.c "PERF_PLAN phases 6-8", tests/campaign_test.c
test_wait_period); this file checks the converter side of the sleep_until period and the level wiring that the host C tests cannot reach
(level.c is Dreamcast only)."""
from pathlib import Path
import re
import sys
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools/assets"))
sys.path.insert(0, str(Path(__file__).resolve().parent))
import convert_campaign as cc
from test_campaign_skip_mode import compiled


def wait_rows(compiler):
    return [(row[3], row[4]) for row in compiler.code if row[0] == cc.OPS["wait"]]


class SleepPeriodTests(unittest.TestCase):
    """hs_runtime.c:2492-2568 hs_evaluate_sleep_until: (sleep_until condition [period [timeout]]), period 30 ticks by default, MAX(1, period)."""

    def test_default_period_is_30_ticks(self):
        self.assertEqual(wait_rows(compiled(["sleep_until", ["game_all_quiet"]])), [(30, -1.0)])

    def test_explicit_period_and_timeout(self):
        self.assertEqual(wait_rows(compiled(["sleep_until", ["game_all_quiet"], 15.0])), [(15, -1.0)])
        rows = wait_rows(compiled(["sleep_until", ["game_all_quiet"], 15.0, 90.0]))
        self.assertEqual(rows, [(15, 3.0)])   # the timeout stays seconds in `value`, the period goes to `c`

    def test_period_floor_is_one_tick(self):
        self.assertEqual(wait_rows(compiled(["sleep_until", ["game_all_quiet"], 0.0])), [(1, -1.0)])

    def test_port_waits_keep_polling_every_frame(self):
        # (sleep -1) is a port wait on a false constant: c 0, every frame (no OpenCE period applies)
        rows = wait_rows(compiled(["sleep", -1.0]))
        self.assertEqual(rows, [(0, -1.0)])


class LevelWiringTests(unittest.TestCase):
    def setUp(self):
        self.level = (ROOT / "src/level.c").read_text(encoding="utf8")

    def test_combat_world_has_sight_and_pvs_gate(self):
        self.assertIn("world_trace_n,world_trace_m,world_trace_sight,world_coarse_vis}", self.level)
        sight = self.level[self.level.index("static float world_trace_sight("):]
        sight = sight[:sight.index("\n}\n")]
        self.assertIn("coll_trace_vision(", sight)      # the solid hull without two-sided sheets
        self.assertIn("devices_trace(", sight)          # doors still block sight
        self.assertNotRegex(sight, r"(?<![a-z_])coll_trace\(")   # not the full trace with sheets (objcoll_trace: placed scenery, which blocks)

    def test_ai_ray_is_the_sight_ray(self):
        self.assertRegex(self.level, r"static float ai_trace\([^)]*\) \{ return world_trace_sight\(")

    def test_ai_frame_shares_the_catch_up_cap(self):
        frame = self.level[self.level.index("static void ai_frame(float dt)"):]
        frame = frame[:frame.index("\n}\n")]
        self.assertIn("GP_MAX_STEPS", frame)
        self.assertNotRegex(frame, r"for\(ai_acc\+=dt;ai_acc>=GP_STEP;")

    def test_sim_row_left_with_the_old_verbose_rows(self):
        self.assertNotIn('"SIM ai %lu gp %lu drop %lu dorm %u', self.level)   # the KOS panel replaced the rows; dormancy itself is pinned by its own tests

    def test_shared_cap_is_two(self):
        header = (ROOT / "src/gameplay.h").read_text(encoding="utf8")
        self.assertRegex(header, r"#define GP_MAX_STEPS 2\b")
        self.assertNotIn("#define GP_MAX_STEPS", (ROOT / "src/gameplay.c").read_text(encoding="utf8"))


if __name__ == "__main__":
    unittest.main()
