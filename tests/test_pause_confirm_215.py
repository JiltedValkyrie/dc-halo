"""#215 (her ask): the campaign pause asks before RESTART CHECKPOINT, RESTART LEVEL and SAVE AND QUIT; NO is lit on open. Source pins, not gameplay proof."""
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def text(name):
    return (ROOT / "src" / name).read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")


class PauseConfirm(unittest.TestCase):
    menu = text("menu.c")

    def test_rows_open_the_card(self):
        self.assertIn("else if (m->pause_row) { m->pause_confirm=(uint8_t)(m->pause_row+1); m->pause_confirm_yes=0; }", self.menu)   # NO lit on open
        self.assertIn("else m->launch_level=2;   /* RESUME GAME */", self.menu)

    def test_card_before_the_generic_back(self):
        card = self.menu.index("if (m->page == PAGE_PAUSE && m->pause_confirm) {")
        self.assertLess(card, self.menu.index("    if (pressed & INPUT_BACK) {\n        if (m->page == PAGE_TITLE) return MENU_SILENT;"))   # B on the card is NO, never RESUME
        body = self.menu[card:self.menu.index("\n    }\n", card)]
        self.assertIn("if ((pressed & INPUT_BACK) || !m->pause_confirm_yes) return MENU_BACK;", body)
        self.assertIn("m->launch_level = row == 1 ? 3 : row == PAUSE_ROW_RESTART_LEVEL ? 14 : 4;", body)

    def test_strings_and_reset(self):
        draw = text("menu_draw.c")
        for line in ("The whole level starts over.", "No checkpoint yet, so nothing is saved.", "Play since the last checkpoint is lost."):
            self.assertIn(line, draw)
            self.assertLessEqual(len(line), 60)
        self.assertIn("pause_menu->pause_confirm=0;", text("level.c"))   # every pause opens without a card


if __name__ == "__main__":
    unittest.main()
