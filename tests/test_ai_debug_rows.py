"""#441 DEBUG > AI rows (dev images, session only): AI MOVE HZ (gameplay_set_move_groups) and AI DETOUR MEMO (ai_set_detour_memo). Both default to today's behaviour BYTE FOR BYTE: the host harness
(tests/ai_walk_test.c, the real gameplay.c + ai.c over a10a) gives the same numbers unset, with groups 1 and with the memo untouched; groups 3 steps a third as often; the source pins keep the rows
dev-only, unsaved, and greyed in a match."""
import re
import unittest
from pathlib import Path

from test_ai_walk import run_harness

ROOT = Path(__file__).resolve().parents[1]


def read(name):
    return (ROOT / name).read_text(encoding="utf-8")


def stable(values):
    return {k: v for k, v in values.items() if "_us" not in k}   # the timing keys are host clock


class MoveGroupsAndMemo(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.base = stable(run_harness())
        cls.one = stable(run_harness(env_extra={"AI_MOVE_GROUPS": "1"}))
        cls.three = stable(run_harness(env_extra={"AI_MOVE_GROUPS": "3"}))

    def test_one_group_is_byte_identical(self):
        self.assertEqual(self.base, self.one)

    def test_three_groups_step_a_third_as_often(self):
        self.assertLess(self.three["step_calls"], 0.45 * self.base["step_calls"])
        self.assertGreater(self.three["step_calls"], 0.2 * self.base["step_calls"])

    def test_memo_off_is_the_default(self):
        self.assertEqual(self.base, stable(run_harness(env_extra={"X_UNUSED": "1"})))


class Pins(unittest.TestCase):
    def test_gameplay_runtime_groups(self):
        gp = read("src/gameplay.c")
        self.assertIn("static unsigned gp_move_groups = 1;", gp)
        self.assertIn("#define GP_MOVE_GROUPS gp_move_groups", gp)
        self.assertIn("speed * (GP_STEP * (float)GP_MOVE_GROUPS)", gp)
        self.assertIn("(1.0f / (float)GP_MOVE_GROUPS)", gp)
        self.assertIn("if ((unsigned)i % GP_MOVE_GROUPS == g->tick % GP_MOVE_GROUPS) move_actor(g, a, world);", gp)   # attack() stays on every tick, after it

    def test_ai_memo_is_off_by_default_and_keyed_to_a_quarter_wu(self):
        ai = read("src/ai.c")
        self.assertIn("static int detour_memo_on;", ai)
        self.assertIn("#define DMEMO_CELLS_PER_WU 4.0f", ai)
        self.assertIn("const int memo_r = detour_memo_on ? dmemo_get(a, target, memo_pt) : 0;", ai)
        self.assertIn("if (!known_none && memo_r == 0 && !nc->detour_ring && w && w->body_trace) {", ai)

    def test_rows_are_dev_only_unsaved_and_locked_in_a_match(self):
        level, menu, draw, mh = read("src/level.c"), read("src/menu.c"), read("src/menu_draw.c"), read("src/menu.h")
        self.assertIn("ai_set_detour_memo(menu_dev_image && (dbg_bits & MENU_DBG_DETOUR_MEMO) != 0);", level)
        self.assertIn("gameplay_set_move_groups(menu_dev_image && campaign_mode && !firefight_mode && !mp_mode && !cinema_mode && !cinematic_on ? (unsigned)((30 + menu_ai_move_hz_value() / 2) / menu_ai_move_hz_value()) : 1u);", level)
        self.assertIn("menu_ai_move_hz = MENU_AI_HZ_DEFAULT_IDX;", menu)   # a release image keeps 30
        self.assertIn("int menu_ai_move_hz = MENU_AI_HZ_DEFAULT_IDX;", menu)
        self.assertIn("#define MENU_AI_HZ_STEPS 30", mh)
        self.assertIn("#define MENU_AI_HZ_DEFAULT_IDX 29", mh)   # the Hz minus one: the default 30 is the last step
        self.assertNotIn("DETOUR_MEMO", read("src/settings.c"))
        self.assertNotIn("ai_move_hz", read("src/settings.c"))
        self.assertIn("{ VROW_DEBUG_AI_MOVE_HZ, VROW_DEBUG_DETOUR_MEMO, VROW_DEBUG_AI_UNREACHABLE },", menu)
        self.assertEqual(len(re.findall(r"VROW_DEBUG_AI_MOVE_HZ: case VROW_DEBUG_DETOUR_MEMO: case VROW_DEBUG_AI_UNREACHABLE:", menu)), 1)   # the MP ELF greys all three (menu_dbg_row_locked)   # the MP ELF greys both (menu_dbg_row_locked)
        self.assertIn('*label = "AI MOVE HZ";', draw)
        self.assertIn('*label = "AI DETOUR MEMO";', draw)
        self.assertIn('"TOOLS", "AI", /* LANG DEV END */', draw)

    def test_unreachable_pins(self):
        ai, level, draw = read("src/ai.c"), read("src/level.c"), read("src/menu_draw.c")
        self.assertIn("static int unreach_on;", ai)
        self.assertIn("#define UNR_TICKS 150u", ai)   # OpenCE actor_perception.c:4351-4355: 150 ticks
        self.assertIn("if (unreach_on && unreach_marked(e->first_position + i, a->kind)) { unr_stat[1]++; marked_skipped++; continue; }", ai)
        self.assertIn("else if (unreach_on && unr_all_marked) {", ai)   # hold when every position is marked
        self.assertIn("ai_set_unreachable(menu_dev_image && (dbg_bits & MENU_DBG_AI_UNREACHABLE) != 0);", level)
        self.assertIn('*label = "AI UNREACHABLE";', draw)
        self.assertNotIn("UNREACHABLE", read("src/settings.c"))

    def test_notes_are_short_and_neutral(self):
        draw = read("src/menu_draw.c")
        for note in ("Steps a second enemies walk. Not saved.", "Stuck enemies reuse a way round found nearby. Not saved.", "Enemies drop firing spots they cannot reach. Not saved."):
            self.assertIn('*note = "%s";' % note, draw)
            self.assertLessEqual(len(note), 100)


if __name__ == "__main__":
    unittest.main()
