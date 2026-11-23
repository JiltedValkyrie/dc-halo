"""A running game cannot change its resolution (the user, 2026-10-22): the menu rules are in tests/menu_test.c; this pins the host wiring of XTREME's save-and-quit."""
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


class Wiring(unittest.TestCase):
    def text(self, rel):
        return (ROOT / rel).read_text(encoding="utf-8")

    def test_pause_menu_saves_before_it_quits(self):
        level = self.text("src/level.c")
        i = level.index("if(pause_menu->launch_level==8)")
        block = level[i:i + 400]
        self.assertIn("level_save_for_quit()", block)
        self.assertIn("pause_menu->launch_level=4", block)
        self.assertIn("menu_save_failed(pause_menu,level_save_message())", block, "a failed save keeps the game")
        self.assertLess(i, level.index("int action=pause_menu->launch_level;"), "decided inside the pause loop, before the pause returns")

    def test_quit_does_not_write_twice(self):
        level = self.text("src/level.c")
        self.assertEqual(level.count("if(!quit_saved) save_write(0);quit_saved=0;"), 2, "action 4 and status 6")
        self.assertIn("quit_saved=save_write_ex(0,1);", level)

    def test_main_menu_route(self):
        main = self.text("src/main.c")
        i = main.index("if(action==8)")
        self.assertIn("level_save_for_quit()", main[i:i + 300])
        self.assertIn("menu_save_failed(&menu,level_save_message())", main[i:i + 300])
        self.assertLess(i, main.index("scene_shutdown();", i), "a failed save never tears the menu down")

    def test_row_is_greyed(self):
        draw = self.text("src/menu_draw.c")
        self.assertIn("menu_pause_locked(m, row_id)", draw)   # her order 2026-11-23: RESOLUTION and the other rows that need a load, one helper (menu.c)
        self.assertIn("#define MENU_MAIN_ONLY_NOTE \"Change this from the main menu.\"", draw)
        self.assertNotIn("Locked in a running game", draw)

    def test_docs_say_it(self):
        self.assertIn("RESOLUTION, ANTI-ALIASING and FILTER are greyed", self.text("docs/GAME_GUIDE.md"))   # v2: OBJECT SHADOWS stays live except across the volume bit
        self.assertNotIn("XTREME", self.text("docs/GAME_GUIDE.md"))   # her call 2026-11-15: no FIDELITY / XTREME in the player's text (the save-and-quit route's code stays, the menu cannot reach it)


if __name__ == "__main__":
    unittest.main()
