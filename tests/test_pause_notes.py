"""The pause page's wording and the panel's note reserve (GitHub #48, Gouache's text): SAVE AND QUIT, the MAIN MENU note, three note lines reserved under every card with the
OBJECTIVE fixed below them, and the SKULLS line as the note's last, right-aligned line."""
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def read(rel):
    return (ROOT / rel).read_text(encoding="utf-8")


class PauseNotes(unittest.TestCase):
    def test_wording(self):
        draw = read("src/menu_draw.c")
        self.assertIn('"SETTINGS", "SAVE", "SAVE AND QUIT", "MAIN MENU" };', draw)   # #123: the menu row last
        self.assertIn('"Saves your last checkpoint.", "Saves your last checkpoint, then leaves for the title.", "Opens the main menu. Your game waits here; B comes back." };', draw)
        self.assertLessEqual(len("Opens the main menu. Your game waits here; B comes back."), 60)
        menu_h = read("src/menu.h")
        for row in ("#define PAUSE_ROW_SAVE 4", "#define PAUSE_ROW_SAVE_QUIT 5", "#define PAUSE_ROW_MAIN 6", "#define PAUSE_ROWS 7"):
            self.assertIn(row, menu_h)
        self.assertNotIn('"QUIT TO TITLE" };', draw)
        self.assertIn("SAVE AND QUIT (saves your last checkpoint, then leaves for the title)", read("docs/CONTROLS.md"))

    def test_save_and_quit_is_the_campaign_pause_only(self):
        draw = read("src/menu_draw.c")
        self.assertEqual(draw.count("SAVE AND QUIT"), 1)   # one label: the campaign's page_pause
        body = draw[draw.index("static void page_pause("):draw.index("static const char *const theme_names")]
        self.assertLess(body.index("if (m->mp_pause) {"), body.index('begin(p, "PAUSED"'))   # a match's pause returns before the campaign rows
        self.assertIn('"QUIT MATCH"', body)
        self.assertIn("QUIT RUN", read("src/firefight_overlay.h"))   # FIREFIGHT / OUTPOST pause has its own overlay and its own word
        self.assertNotIn("SAVE AND QUIT", read("src/firefight_overlay.h"))

    def test_three_note_lines_and_a_fixed_objective(self):
        draw = read("src/menu_draw.c")
        self.assertIn("#define PANEL_NOTE_LINES 3", draw)
        self.assertIn("base + (PANEL_NOTE_LINES - 1) * 14, 100, 70)", draw)
        self.assertIn("fixed = lines_cap * 14 + 8", draw)   # lines_cap = PANEL_NOTE_LINES (+ the ledger lines when a card has one)
        self.assertIn("lines_cap = PANEL_NOTE_LINES + (has_dim ? PANEL_DIM_LINES : 0)", draw)
        self.assertIn("const int ey = base + (used > fixed ? used : fixed) + 14;", draw)

    def test_skulls_line_is_the_notes_last_right_aligned_line(self):
        draw = read("src/menu_draw.c")
        self.assertIn('mw_text_right(p->s, MW_FONT_SMALL, PANEL_VALUE_R, md_rows_end + 4 + 18 + (PANEL_NOTE_LINES - 1) * 14, "Skulls on, achievements off.", MW_FAINT, 100);', draw)


if __name__ == "__main__":
    unittest.main()
