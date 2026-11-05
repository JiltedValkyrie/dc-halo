"""GODMODE (her ruling 2026-10-28, bug report "General 1"): no SETTINGS row; the DEBUG TOOLS row only; in force in the campaign only, never in OUTPOST or FIREFIGHT
(firefight_mode, one flag for both), and the bit is cleared when their level loads. Source pins: the rows are menu.c / menu_draw.c, the rule is level.c god_active()."""
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def read(rel):
    return (ROOT / rel).read_text(encoding="utf-8")


class GodModePins(unittest.TestCase):
    def test_settings_has_no_god_row(self):
        menu_h, menu_c, draw = read("src/menu.h"), read("src/menu.c"), read("src/menu_draw.c")
        self.assertIn("#define SETTINGS_ROWS 6 ", menu_h)
        self.assertNotIn("SROW_GOD", menu_h + menu_c + draw)
        self.assertNotIn('"GOD MODE"', draw)
        self.assertNotIn("god_mode", menu_h)   # the session field went with the row
        self.assertNotIn("m->god_mode", menu_c + draw)

    def test_level_gates_godmode_to_the_campaign(self):
        level = read("src/level.c")
        self.assertIn("static int god_active(void) { return campaign_mode && !firefight_mode && !mp_mode && (dbg_bits & MENU_DBG_GOD) != 0; }", level)
        self.assertIn("const int god_now = god_active();", level)
        self.assertIn("if (firefight_mode) dbg_bits &= ~MENU_DBG_GOD;", level)   # force off when OUTPOST / FIREFIGHT loads
        self.assertIn("if (!god_active() && campaign_armed) gameplay.player.invulnerable = 0;", level)
        self.assertIn('god_active() ? "GODMODE " : ""', level)

    def test_no_path_sets_godmode_from_the_settings(self):
        main_c, header = read("src/main.c"), read("src/level.h")
        self.assertNotIn("level_set_god_mode", main_c + header)
        self.assertIn("(action==7 && menu.debug_info && (menu.video.debug_bits & MENU_DBG_GOD))", main_c)

    def test_the_tools_row_refuses_an_outpost_or_firefight_run(self):
        menu_c = read("src/menu.c")
        self.assertIn("if (m->run_active && bits[i].bit == MENU_DBG_GOD) return MENU_SILENT;", menu_c)

    def test_docs_say_campaign_only(self):
        guide, controls = read("docs/GAME_GUIDE.md"), read("docs/CONTROLS.md")
        self.assertIn("TOOLS: GODMODE | You take no damage. At once. Campaign only: never in OUTPOST or FIREFIGHT.", guide)
        self.assertNotIn("Settings GOD MODE", controls)
        self.assertIn("never OUTPOST or FIREFIGHT", controls)


if __name__ == "__main__":
    unittest.main()
