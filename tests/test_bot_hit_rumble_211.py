"""#211 B (her b3 log 20261109-v0.77b3-0822): rumble_player_damage(source 0) of an MP bot read the 426,436 B scenario tag twice (2 x 158 ms, the first bot hit of a match);
a tag that is not an actor variant (class vtca) is skipped. Source pins; no map data needed."""
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
RUMBLE = (ROOT / "src" / "rumble.c").read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")


class RumbleVariantGuard(unittest.TestCase):
    def test_guard_before_the_read(self):
        body = RUMBLE[RUMBLE.index("static uint32_t damage_tag_for_variant("):]
        guard = body.index('memcmp(cls, "vtca", 4)')
        self.assertLess(guard, body.index("load_tag(variant, &memory, &size)"))
        self.assertIn("const char *cls = asset_tag_class(variant);\n    if (cls &&", body)   # an unknown class (no tag index) keeps the old walk

    def test_tracker_row(self):
        gaps = (ROOT / "docs" / "plans" / "FEATURE_GAPS.md").read_text(encoding="utf-8")
        self.assertIn("| F-MP-BOT-HIT-RUMBLE (#211 B) |", gaps)




if __name__ == "__main__":
    unittest.main()
