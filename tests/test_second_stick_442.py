"""#442 SECOND STICK (SETTINGS > CONTROLS: AUTO / ON / OFF). Her PantherDC on a USB4Maple answers the capability word 0xFFFF3F00 (every bit set, the second D-pad, Z and D too) and sends the right
stick as the D-pad: the game believed it had a second stick and the look was dead. The decision is host tested in tests/controls_test.c (test_second_stick_442), the save in tests/settings_test.c, the
row in tests/menu_test.c; these pins keep the wiring (controls_dc.c, the menu text in every language, the docs, the tracker) together."""
import json
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LANGS = ("de", "el", "fr", "it", "ja", "pt", "ru")
NOTE = "AUTO checks the pad; ON or OFF is your choice."


def read(rel):
    return (ROOT / rel).read_text(encoding="utf-8").replace("\r\n", "\n")


class SecondStick442(unittest.TestCase):
    def test_the_poll_asks_the_decision_not_the_raw_bits(self):
        c = read("src/controls_dc.c")
        self.assertIn("in->second_stick = controls_second_stick_decide(controls_second_stick_mode, caps, seen);", c)
        self.assertNotIn("cont_has_capabilities(pad, CONT_CAPABILITY_ANALOG2_X | CONT_CAPABILITY_ANALOG2_Y)", c)   # the bits alone are what her adapter lied about

    def test_the_untrusted_bits_are_the_ones_no_sega_pad_sets(self):
        h = read("src/controls.h")
        self.assertIn("#define CONTROLS_CAPS_NOT_SEGA 0x00F90000u", h)   # Z (16), D (19), the second D-pad (20-23)
        self.assertIn("#define CONTROLS_CAPS_ANALOG2 0x00003000u", h)    # KOS CONT_CAPABILITY_ANALOG2_X | _Y (bits 12, 13)
        self.assertIn("enum { STICK2_AUTO, STICK2_ON, STICK2_OFF, STICK2_MODES };", h)

    def test_the_row_and_the_save(self):
        m = read("src/menu.h")
        self.assertIn("enum { CROW_SCHEME, CROW_SECOND_STICK, CROW_LOOK_SPEED,", m)
        self.assertIn("int second_stick;", m)
        s = read("src/settings.c")
        self.assertIn("<< 2);   /* FISHING ROD (EXP); #442 SECOND STICK */", s)   # byte 366 bits 2-3: no size step
        self.assertIn("#define SETTINGS_SIZE 370", read("src/settings.h"))
        self.assertIn("controls_second_stick_mode = m->controls.second_stick;", s)   # a load applies it
        mc = read("src/menu.c")
        self.assertIn("controls_second_stick_mode = m->controls.second_stick;", mc)   # a step applies it at once
        self.assertIn("controls_second_stick_mode = STICK2_AUTO;", mc)                # RESTORE DEFAULTS

    def test_the_card_text_is_short_and_in_every_language(self):
        d = read("src/menu_draw.c")
        self.assertIn('"SECOND STICK"', d)
        self.assertIn('"%s"' % NOTE, d)
        self.assertLessEqual(len(NOTE), 60)   # menu notes: one short sentence, about 60 characters
        en = {e["text"] for e in json.loads(read("src/lang_en.json"))["strings"]}
        for text in ("SECOND STICK", "AUTO", NOTE):
            self.assertIn(text, en)
        for lang in LANGS:
            tr = {e["text"]: e["tr"] for e in json.loads(read("src/lang_%s.json" % lang))["strings"]}
            for text in ("SECOND STICK", "AUTO", NOTE):
                self.assertTrue(tr.get(text), (lang, text))

    def test_docs_and_tracker(self):
        self.assertIn("SETTINGS > CONTROLS > SECOND STICK", read("docs/GAME_GUIDE.md"))
        self.assertIn("**SECOND STICK** (#442", read("docs/CONTROLS.md"))
        self.assertIn("F-CTRL-SECOND-STICK-442", read("docs/plans/FEATURE_GAPS.md"))


if __name__ == "__main__":
    unittest.main()
