"""Gouache's crossplay player wording (2026-11-14, his table items 1a-1e, 2, 3, 4): what happened, then what to do; no POC, no PC map test, no number on screen (the error code goes to the
serial log). Strings and the title split only: src/crossplay_text.h, level.c campaign_error "TITLE\nline", menu_draw_load_error. The pop-up itself is tests/load_error_popup_test.c."""
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
NL = chr(92) + "n"   # the two characters backslash n, as they sit in the C source


def read(rel):
    return (ROOT / rel).read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")


class Wording(unittest.TestCase):
    def test_the_pieces_are_gouaches(self):
        header = read("src/crossplay_text.h")
        for name, text in (("JOIN", ("COULD NOT JOIN", "The other console stopped answering. Try again.")),
                           ("SYNC", ("MATCH DID NOT START", "The other players did not answer in time. Try again.")),
                           ("BIND", ("MATCH CANNOT START", "This match is not available on this console. Pick another."))):
            self.assertIn(f'#define XPLAY_TITLE_{name} "{text[0]}"', header)
            self.assertIn(f'#define XPLAY_LINE_{name} "{text[1]}"', header)
            self.assertEqual(text[0], text[0].upper())   # the title in capitals, the line in sentence case
            self.assertLessEqual(len(text[0]), 24)

    def test_level_c_joins_title_and_line_and_keeps_the_code_for_the_serial(self):
        level = read("src/level.c")
        for name in ("JOIN", "SYNC", "BIND"):
            self.assertEqual(level.count(f'XPLAY_TITLE_{name} "{NL}" XPLAY_LINE_{name}'), 2, name)   # the POC and the baseline branch
        self.assertEqual(level.count('printf("CROSSPLAY: world or connection failed (%d)' + NL + '"'), 2)
        calls = re.findall(r"snprintf\(campaign_error,[^;]*XPLAY_[^;]*;", level)
        self.assertEqual(len(calls), 6)
        for call in calls:
            self.assertNotIn("%d", call)   # no number on screen
        self.assertNotIn("CROSSPLAY POC", level)
        self.assertNotIn("PC map test", re.sub(r"printf\([^;]*;", "", level))   # (a serial row may still say it)
        self.assertEqual(level.count('loading_show(LH("CROSSPLAY"), LH("Waiting for the other players. B: cancel"));'), 2)

    def test_menu_notes_and_the_split(self):
        draw = read("src/menu_draw.c")
        for old in ("PC map test", "Gameplay is incomplete", "Gameplay: not in this build", "PC gameplay: not in this build", "Security certificate", "UNSUPPORTED MATCH", "This match is not supported"):
            self.assertNotIn(old, draw)
        self.assertNotIn("Matches come in a later build", draw)   # #428: matches work; the stale placeholder is gone everywhere
        self.assertEqual(draw.count('"Connect to a compatible PC host."'), 1)   # the join page before a connection; the kind page's CROSSPLAY row (two build branches) went with F-MP-CONSOLE-LIST: FIND MATCH is native, no row to carry the note
        self.assertNotIn('"Waiting for the host to start the match."', draw)   # #487 (Gouache 11-30): the LOBBY's guest line, once, for every host
        self.assertEqual(draw.count('"Waiting for the host to start."'), 1)
        self.assertNotIn("CONNECTED, NO MATCHES YET", draw)
        self.assertEqual(draw.count('st = "WAITING FOR THE HOST"; break;'), 3)   # a roster that does not count this console yet, and a host that has not started
        self.assertNotIn("GAMEPLAY PENDING", draw)
        self.assertIn("c->note = v->error == DB_ERR_CA ? DCON_TEXT_NO_CONFIG :", draw)   # one string for both disc notes (Gouache v2)
        self.assertNotIn("Use the online disc", draw)
        self.assertIn('#define DCON_TEXT_NO_CONFIG "This disc cannot go online. LOCAL (LAN) still works."', read("src/net/directory_console_text.h"))
        self.assertIn('st = "MATCH NOT AVAILABLE"', draw)
        self.assertIn('"Choose another game type."', draw)
        self.assertIn("const char *title = \"COULD NOT LOAD LEVEL\";", draw)   # no newline: today's title
        self.assertIn("strchr(text, '" + NL + "')", draw)


if __name__ == "__main__":
    unittest.main()
