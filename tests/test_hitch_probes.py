"""F-HITCH-PROBES (Lead ruling 2026-11-06, issue #15): the corner skip's body probes are budgeted (SKIP_BUDGET a tick, a unit waits at most SKIP_MAX_WAIT ticks, then
probes anyway) and a SERIAL_VERBOSE image's Hitch row gets a HITCHM row: the frame's probes by caller. The behaviour is host tested by ai_steer_follow_test.c (a crowd that
goes over the budget ends where it ends without one; test_actor_kinds) and ai_walk_test.c (AI_SKIP_BUDGET); level.c cannot be built on the host: source pins."""
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def read(path):
    return (ROOT / path).read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")


class HitchProbes(unittest.TestCase):
    def test_budget(self):
        ai = read("src/ai.c")
        self.assertIn("#define SKIP_BUDGET 4", ai)
        self.assertIn("#define SKIP_MAX_WAIT 4", ai)
        self.assertIn("if (!skip_budget_per_tick || skip_budget_left > 0 || nc->skip_wait >= SKIP_MAX_WAIT) {", ai)   # 0: no budget; a unit never waits past SKIP_MAX_WAIT
        self.assertIn("skip_budget_left = skip_budget_per_tick;", ai)   # once a tick, in ai_update
        self.assertEqual(1, len(re.findall(r"skip_budget_left = skip_budget_per_tick;", ai)))
        for caller in ("AI_PROBE_SKIP", "AI_PROBE_DETOUR", "AI_PROBE_REACH"):
            self.assertIn(f"ai_probe_caller = {caller};", ai)

    def test_hitchm_row_is_verbose_only_and_capped(self):
        level = read("src/level.c")
        start = level.index("/* HITCHM (F-HITCH-PROBES")
        block = level[start:level.index("#else\n#define HITCHM_ADD(a, length, us, blocked) ((void)0)\n#endif", start)]
        self.assertIn("#if SERIAL_VERBOSE", block)
        self.assertIn("#define HITCHM_ADD(a, length, us, blocked) do { if (serial_verbose) hitchm_add(", block)
        self.assertIn("if(frame_profile.hitches<=40 && serial_verbose) hitchm_row();", level)   # the Hitch row's cap of 40
        self.assertIn("HITCHM_ADD(actor,length,(uint32_t)(t1-t0),reach<0.999f);", level)

    def test_tracker(self):
        self.assertIn("| F-HITCH-PROBES |", read("docs/plans/FEATURE_GAPS.md"))


if __name__ == "__main__":
    unittest.main()
