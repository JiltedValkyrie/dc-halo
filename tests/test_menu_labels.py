"""F-MENU-LABELS (MENU_WORDING.md G3g + G3h, her ask 11-03): WALL + GLASS SHINE reads OFF / LOW / MEDIUM / HIGH / MAX in cost order, stored values unchanged;
the VIDEO tab is OBJECTS. Menu, GAME_GUIDE and CONTROLS say the same."""
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


class MenuLabels(unittest.TestCase):
    def test_wall_shine_words_by_stored_value_and_menu_order(self):
        draw = (ROOT / "src" / "menu_draw.c").read_text(encoding="utf-8")
        self.assertIn('static const char *const wall_levels[] = { "< OFF >", "< MEDIUM >", "< HIGH >", "< MAX >", "< LOW >" };', draw)
        menu = (ROOT / "src" / "menu.c").read_text(encoding="utf-8")
        self.assertIn("video_wall_order[VIDEO_WALL_COUNT] = { VIDEO_REFL_OFF, VIDEO_WALL_GLASS, VIDEO_REFL_BASIC, VIDEO_REFL_MEDIUM, VIDEO_REFL_FULL };", menu)   # 0, 4, 1, 2, 3: OFF LOW MEDIUM HIGH MAX
        for old in ("< GLASS ONLY >", "< TINTED CHROME >", "< REAL MAP >", "< CHROME >"):
            self.assertNotIn(old, draw)

    def test_objects_tab(self):
        draw = (ROOT / "src" / "menu_draw.c").read_text(encoding="utf-8")
        self.assertIn('"DISPLAY", "CAMERA", "DISTANCE", "OBJECTS", "SHINE", "EFFECTS",', draw)
        for doc in ("GAME_GUIDE.md", "CONTROLS.md"):
            self.assertNotIn("CHARACTERS + OBJECTS", (ROOT / "docs" / doc).read_text(encoding="utf-8"))

    def test_docs_agree(self):
        guide = (ROOT / "docs" / "GAME_GUIDE.md").read_text(encoding="utf-8")
        controls = (ROOT / "docs" / "CONTROLS.md").read_text(encoding="utf-8")
        self.assertIn("| Wall + glass shine | off, low, medium, high, max |", guide)
        self.assertIn("Performance off, Balanced low, Fidelity high, Xtreme max. |", guide)
        self.assertIn("  | Wall + glass shine | OFF | LOW | HIGH | MAX |", controls)


if __name__ == "__main__":
    unittest.main()
