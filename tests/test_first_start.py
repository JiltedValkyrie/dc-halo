"""The first start's control scheme question, the DUAL STICK adapter warning and the keyboard menu chips (user 2026-10-24; platform UI, OpenCE is not involved).
The behaviour is tested by tests/menu_test.c (flow), settings_test.c (byte 321 bit), menu_widgets_test.c (the key plates); this pins the wording and the docs."""
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[1]


def text(path):
    return (ROOT / path).read_text(encoding="utf-8")


class FirstStart(unittest.TestCase):
    def test_wording_and_storage(self):
        draw, menu_h, settings = text("src/menu_draw.c"), text("src/menu.h"), text("src/settings.c")
        self.assertIn("PantherDC or a USB4Maple adapter", draw)
        self.assertIn('"KEEP DUAL STICK"', draw)
        self.assertIn('"CHOOSE ANOTHER"', draw)
        self.assertIn('mw_keyboard_keys() ? "PRESS ENTER" : "PRESS START"', draw)
        self.assertIn("mw_set_keyboard_keys(m->controls.scheme == SCHEME_KEY_MOUSE);", draw)
        self.assertIn("#define MENU_FLAG_SCHEME_ASKED 2u", menu_h)
        self.assertIn("m->unlocks", settings)   # the scheme answer rides the unlocks byte; the theme answer is byte 327 (v42)
        self.assertIn("#define VERSION 42", settings)

    def test_guide_shows_only_the_selected_scheme_from_the_live_map(self):
        draw = text("src/menu_draw.c")
        guide = draw[draw.index("static void page_guide("):draw.index("static void page_title(")]
        self.assertIn("&m->controls.maps[m->controls.scheme]", guide)
        self.assertNotIn("controls_scheme_defaults", guide)
        self.assertNotIn("controls_keyboard_mouse_extra_map", guide)

    def test_docs(self):
        readme, controls = text("docs/GAME_GUIDE.md"), text("docs/CONTROLS.md")
        for doc in (readme, controls):
            self.assertIn("PantherDC", doc)
            self.assertIn("USB4Maple", doc)
            self.assertIn("PRESS ENTER", doc)
        self.assertIn("MENU_FLAG_SCHEME_ASKED", controls)


if __name__ == "__main__":
    unittest.main()
