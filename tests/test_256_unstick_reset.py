"""#256 follow-up (Lead GO Plan A, 2026-11-14): the unstick watch's state is runtime only. It left gameplay_t (the checkpoint copy and the save temp carried 772 B of it) for gameplay.c
statics, and it is cleared at a level load (gameplay_init), an MP match start (gameplay_mp_set) and a checkpoint revert (level.c). The behaviour is tests/firefight_allies_drive_test.c."""
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def read(rel):
    return (ROOT / rel).read_text(encoding="utf-8").replace(chr(13) + chr(10), chr(10))


def body(text, head):
    at = text[text.index(head):]
    return at[:at.index("\n}\n")]


class UnstickReset(unittest.TestCase):
    def test_not_in_gameplay_t(self):
        h = read("src/gameplay.h")
        self.assertNotRegex(h, r"\} unstick\[GP_MAX_ACTORS\];")
        self.assertNotIn("uint16_t unstick_count, unstick_budget;", h)
        c = read("src/gameplay.c")
        self.assertIn("static struct { float ref[2], goal[2]; uint16_t push, seen, last; uint8_t until, tries; } unstick[GP_MAX_ACTORS];", c)
        self.assertNotRegex(c, r"g->unstick")

    def test_level_load_clears_it(self):
        self.assertIn("unstick_clear();   /* #256 */", body(read("src/gameplay.c"), "void gameplay_init(gameplay_t *g, unsigned difficulty, uint32_t seed) {"))

    def test_match_start_clears_it(self):
        self.assertIn("void gameplay_mp_set(const gameplay_mp_t *mp) { mp_match = mp; unstick_clear(); }", read("src/gameplay.c"))

    def test_revert_clears_it(self):
        lv = read("src/level.c")
        at = lv.index("if(gameplay_copy(&gameplay,&checkpoint.combat)<0 || ai_state_copy(&ai_state,&checkpoint.ai)<0) return -1;")
        self.assertLess(at, lv.index("gameplay_unstick_reset();", at))
        self.assertLess(lv.index("gameplay_unstick_reset();", at) - at, 300)   # the next line

    def test_a_reused_slot_forgets_the_escape(self):   # #348: as perception_forget, so a new unit never walks the old one's escape point
        c = read("src/gameplay.c")
        self.assertIn("static void unstick_forget(int slot) { memset(&unstick[slot], 0, sizeof unstick[slot]); }", c)
        self.assertIn("    perception_forget(slot);\n    unstick_forget(slot);   /* #348 */", body(c, "int gameplay_spawn(gameplay_t *g, uint32_t id, uint16_t encounter,"))

    def test_the_hitch_row_reads_the_count(self):
        self.assertIn("unstick %u |\", n, occ, awake, dorm, dead, gameplay_unstick_count());", read("src/level.c"))


if __name__ == "__main__":
    unittest.main()
