"""The Chief's body hole (her b10 boot 2026-10-29: the Chief missing on b30 / b40, invisible in the vehicles). level.c holds a block of the body's build budget from
the package load on and frees it right before player_body_load, so the fragmented heap after load_assets cannot decline the body."""
import re
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
LEVEL = (ROOT / "src" / "level.c").read_text(encoding="utf-8")


class BodyPlaceholder(unittest.TestCase):
    def test_hole_is_the_body_budget(self):
        import player_body
        size = re.search(r"#define PLAYER_BODY_HOLE \((\d+)u \* (\d+)u\)", LEVEL)
        self.assertEqual(int(size.group(1)) * int(size.group(2)), player_body.PLAYER_BODY_LIMIT)

    def test_held_with_the_bsp_placeholder(self):
        self.assertRegex(LEVEL, r"campaign_bsp_placeholder_reserve\(map_current\(\)\);[^\n]*\n\s*campaign_body_placeholder_reserve\(\);")

    def test_freed_before_the_first_person_rigs_and_so_before_the_body(self):
        # F68 (her a50 serial: "fp graphs not loaded: out of RAM", "Player body: RAM 1055 KB free"): the 1 MiB hole was freed one line AFTER load_viewmodel, so the first person rigs
        # (gameplay) starved against our own addition. It goes back BEFORE load_viewmodel; the body (an addition) then takes what the rigs left, or declines first.
        models = LEVEL[LEVEL.index("static int load_models(const char *name) {"):]
        free_at = models.index("campaign_body_placeholder_free();   /* the body's hole goes back BEFORE the first person rigs load")
        view_at = models.index("load_viewmodel(pakf, table, mcount);")
        body_at = models.index("player_body_load(pakf, table, mcount);   /* M4")
        self.assertLess(free_at, view_at)
        self.assertLess(view_at, body_at)
        self.assertEqual(models[:body_at].count("campaign_body_placeholder_free();"), 1)   # one free in the load, none between the rigs and the body

    def test_freed_on_every_exit(self):
        self.assertRegex(LEVEL, r"campaign_bsp_placeholder_free\(\);[^\n]*every error path[^\n]*\n\s*campaign_body_placeholder_free\(\);")

    def test_a_loaded_body_holds_nothing(self):
        body = LEVEL[LEVEL.index("static void campaign_body_placeholder_reserve(void) {"):]
        body = body[:body.index("\n}") + 2]
        self.assertIn("if (player_body >= 0) return;", body)
        self.assertLess(body.index("campaign_body_placeholder_free();"), body.index("memalign"))   # a stale hole is freed first

    def test_the_bsp_wins_over_the_hole(self):
        self.assertRegex(LEVEL, r"bsp = memalign\(32, \(size_t\)n\);\n\s*bsp_in_arena = 0;\n\s*\}\n\s*if \(!bsp && campaign_body_placeholder_held\(\)\) \{[^\n]*\n\s*campaign_body_placeholder_free\(\);\n\s*bsp = memalign\(32, \(size_t\)n\);")   # the arena path first (BSP ARENA), then the plain memalign, then the body's hole back


if __name__ == "__main__":
    unittest.main()
