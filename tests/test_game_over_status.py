"""F-MP-LOBBY-C13-INTERIM: a joined lobby that closes after the game's own end says GAME OVER, not THE HOST LEFT.

Source pins (menu_net.c needs the whole menu to build on the host): the status is chosen in the orderly-close branch only, by the lobby's `finished` flag (set by
packets 23 / 30, src/net/opence_lobby.c), so a host exit before the game (packet 9) keeps THE HOST LEFT. The words are an existing translated row.
"""
import json
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def text(path):
    return (ROOT / path).read_text(encoding="utf-8")


class GameOverStatus(unittest.TestCase):
    def test_reason_is_set_only_for_a_finished_orderly_close(self):
        src = text("src/net/menu_net.c")
        branch = re.search(r"else if \(!native_close_by\) \{(.*?)\n        \}", src, re.S)
        self.assertIsNotNone(branch)
        body = branch.group(1)
        self.assertIn("v->status = NET_PLAY_ENDED", body)
        self.assertIn("if (native->finished) v->reason = MENU_NATIVE_GAME_OVER;", body)
        self.assertEqual(src.count("MENU_NATIVE_GAME_OVER"), 1)   # nowhere else: failures keep their own texts

    def test_finished_comes_from_the_game_over_packets_only(self):
        lobby = text("src/net/opence_lobby.c")
        self.assertIn("l->finished=e->packet_kind==23?1:2", lobby)

    def test_status_text_is_the_report_title_row(self):
        draw = text("src/menu_draw.c")
        self.assertIn('case MENU_NATIVE_GAME_OVER: st = "GAME OVER"; break;', draw)
        self.assertIn("MENU_NATIVE_GAME_OVER", text("src/menu.h"))
        row = [t for t in json.loads(text("src/lang_en.json"))["strings"] if t["text"] == "GAME OVER"]
        self.assertEqual(len(row), 1)
        self.assertIn("src/menu_draw.c", row[0]["files"])


if __name__ == "__main__":
    unittest.main()
