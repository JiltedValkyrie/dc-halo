"""#159 (Gouache ruling (a)): a stepped row hides the chevron at its end, and a row drawn in BOTH forms (the list row of a panel theme and the card) hides it in both.

Parity's send-back: the campaign DIFFICULTY list row drew "< LEGENDARY >" while its card hid the ">". The pages that have a list form and a card form for one stepped row are
pinned on the source here: the card gets `c.ends`, the list row gets the LIST_END bits from the same menu_row_ends / menu_video_row_ends call. Behaviour of the ends themselves is
tests/menu_test.c; the glyph is tests/font_test.c."""
from pathlib import Path
import re
import unittest

SRC = (Path(__file__).resolve().parents[1] / "src/menu_draw.c").read_text()


def function(name):
    start = SRC.index(f"static void {name}(")
    return SRC[start:SRC.index("\n}\n", start)]


class ChevronEnds(unittest.TestCase):
    def test_campaign_difficulty_list_and_card_agree(self):
        body = function("page_campaign")
        self.assertIn("menu_row_ends(m, PAGE_CAMPAIGN, i)", body)   # the list row
        self.assertIn("c.ends = menu_row_ends(m, PAGE_CAMPAIGN, r)", body)   # the card
        self.assertIn("LIST_END_FIRST", body)
        self.assertIn("LIST_END_LAST", body)
        # LEVEL and START POINT wrap: only the DIFFICULTY row asks for ends
        self.assertIn("const unsigned ends = i == diff_row ?", body)

    def test_audio_volume_list_and_card_agree(self):
        body = function("page_audio")
        self.assertIn("menu_row_ends(m, PAGE_AUDIO, AROW_VOLUME)", body)
        self.assertIn("c.ends = menu_row_ends(m, PAGE_AUDIO, m->audio_row)", body)
        self.assertIn("LIST_END_FIRST", body)

    def test_video_list_and_card_agree(self):
        body = function("page_video")
        self.assertEqual(body.count("menu_video_row_ends(m, row_id)"), 1)
        self.assertIn("c.ends = ends", body)
        self.assertIn("LIST_END_FIRST", body)

    def test_every_list_end_bit_comes_from_a_row_ends_call(self):
        # a LIST_END_* in a list item without a menu_*row_ends call in the same function would hide a chevron the card still draws
        for name in ("page_campaign", "page_audio", "page_video"):
            body = function(name)
            self.assertRegex(body, r"menu_(video_)?row_ends\(")

    def test_controls_card_only(self):
        # CONTROLS has no list form with brackets (the page carries its own card): the card gets the ends
        self.assertIn("c.ends = menu_row_ends(m, PAGE_CONTROLS, m->controls_row)", function("page_controls"))


if __name__ == "__main__":
    unittest.main()
