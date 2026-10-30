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

    def test_freed_right_before_the_body_loads(self):
        self.assertRegex(LEVEL, r"campaign_body_placeholder_free\(\);[^\n]*\n\s*if \(campaign_mode && !cinema_mode && player_body < 0\) player_body_load\(")

    def test_freed_on_every_exit(self):
        self.assertRegex(LEVEL, r"campaign_bsp_placeholder_free\(\);[^\n]*every error path[^\n]*\n\s*campaign_body_placeholder_free\(\);")

    def test_a_loaded_body_holds_nothing(self):
        body = LEVEL[LEVEL.index("static void campaign_body_placeholder_reserve(void) {"):]
        body = body[:body.index("\n}") + 2]
        self.assertIn("if (player_body >= 0) return;", body)
        self.assertLess(body.index("campaign_body_placeholder_free();"), body.index("memalign"))   # a stale hole is freed first

    def test_the_bsp_wins_over_the_hole(self):
        self.assertRegex(LEVEL, r"bsp = memalign\(32, \(size_t\)n\);\n\s*if \(!bsp && campaign_body_placeholder_held\(\)\) \{[^\n]*\n\s*campaign_body_placeholder_free\(\);\n\s*bsp = memalign\(32, \(size_t\)n\);")


if __name__ == "__main__":
    unittest.main()
