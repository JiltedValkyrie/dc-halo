"""The MAIN MENU order (her ruling 2026-10-24; VIDEO and CONTROLS under SETTINGS, F-MENU-REDO): CAMPAIGN, FIREFIGHT, DREAMCAST MAGIC, DISCOGRAPHY, SETTINGS, CREDITS, from ONE table (src/menu.c menu_main_order);
every row found by id, so its behaviour is unchanged. Run: python tests/test_menu_order.py"""
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def read(path):
    return (ROOT / path).read_text(encoding="utf-8")


class Order(unittest.TestCase):
    def test_the_one_table(self):
        menu = read("src/menu.c")
        table = menu[menu.index("menu_main_order[MAIN_TABLE_ROWS] = {\n"):]
        table = table[table.index("{\n") + 2:]
        table = table[:table.index("};")]
        ids = re.findall(r"MAIN_[A-Z]+", re.sub(r"#if[^\n]*|#endif", "", table))
        self.assertEqual(ids, ["MAIN_CAMPAIGN", "MAIN_MULTIPLAYER", "MAIN_FIREFIGHT", "MAIN_EXTRAS", "MAIN_SETTINGS", "MAIN_CREDITS"])
        header = read("src/menu.h")
        self.assertIn("MAIN_CAMPAIGN, MAIN_MULTIPLAYER, MAIN_FIREFIGHT, MAIN_GALLERY, MAIN_DISCOGRAPHY, MAIN_SETTINGS, MAIN_CREDITS, MAIN_RECORDINGS, MAIN_EXTRAS, MAIN_IDS", header)
        self.assertNotIn("static const menu_page_t pages[] = {\n            PAGE_CAMPAIGN", menu)   # no second, hand written order

    def test_rows_are_found_by_id(self):
        menu = read("src/menu.c")
        for needle in ("id == MAIN_EXTRAS", "id == MAIN_FIREFIGHT", "m->extras_row == EXTRAS_DISCOG", "id == MAIN_CREDITS && !m->campaign_active"):
            self.assertIn(needle, menu)
        self.assertNotIn("*row == 5", menu)
        draw = read("src/menu_draw.c")
        self.assertIn('labels[MAIN_IDS] = { "CAMPAIGN", "MULTIPLAYER", "OUTPOST FIREFIGHT", "ONI DATABASE", "DISCOGRAPHY", "SETTINGS", "CREDITS", "RECORDINGS", "EXTRAS" }', draw)   # UI-11 row set (Gouache 11-05): OUTPOST FIREFIGHT in every build (d2's O1 OUTPOST under the release switch retired)
        self.assertIn("const int id = menu_main_id(m, i);", draw)   # the list shown now (a running campaign hides three modes)
        self.assertNotIn("Quit the campaign first.", draw)   # hidden rows, not greyed ones
        self.assertIn("menu_main_rows(m)", draw)
        self.assertIn("main_hidden(int id, int campaign)", menu)
        self.assertIn("id == MAIN_FIREFIGHT || id == MAIN_EXTRAS", menu)
        self.assertNotIn("menu_main_id(m, *row) == MAIN_MULTIPLAYER) *row =", menu)   # F15.exec: the row is live in both ELFs (F-MP-GREY's skip is gone)
        self.assertNotIn("if (id == MAIN_MULTIPLAYER) return MENU_SILENT;", menu)
        self.assertNotIn('"MULTIPLA"', draw)   # ... and drawn as every other row
        self.assertIn("(campaign & 3) && (id == MAIN_MULTIPLAYER", menu)
        self.assertIn('"RESUME"', draw)   # the pause menu's first row stays on top

    def test_docs_agree(self):
        self.assertIn("select Campaign, Multiplayer, Outpost Firefight, EXTRAS (A opens ONI DATABASE, DISCOGRAPHY, THEATRE, ACHIEVEMENTS and SKULLS", read("docs/CONTROLS.md"))
        if (ROOT / "docs/archive/ui/MENU_LAYOUT.md").exists():
            layout = read("docs/archive/ui/MENU_LAYOUT.md")
            self.assertIn("## MAIN MENU order (2026-10-24)", layout)
            self.assertIn("CAMPAIGN, OUTPOST FIREFIGHT** (the play modes)", layout)
            self.assertIn("a running campaign hides OUTPOST FIREFIGHT, ONI DATABASE and DISCOGRAPHY", layout)
        self.assertNotIn("Quit the campaign first", read("README.md"))
        self.assertIn("over a running campaign the main menu lists only", read("docs/CONTROLS.md"))


if __name__ == "__main__":
    unittest.main()
