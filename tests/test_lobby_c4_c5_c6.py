"""GAPS C4 / C5 / C6 (Lead 2026-12-03): a PC host's lobby shows its game name (C4), its time limit (C5) and PLAYERS n / m from the host's maximum (C6).

Wire facts are Chupathingy's (pin 93e5a61c, source/networking/network_game_manager.h struct network_game): name wchar_t[16] at raw [0, 0x20), maximum_players at
map_rules[238], variant_options after random_seed and number_of_games_played (ending[8]), its time_limit a short in minutes (0 none). The name's parse is a host test in
tests/opence_session_test.c (compact_settings); these are the pins of the menu side.
"""
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
NET = (ROOT / "src/net/menu_net.c").read_text(encoding="utf-8")
DRAW = (ROOT / "src/menu_draw.c").read_text(encoding="utf-8")
SESSION = (ROOT / "src/net/opence_session.c").read_text(encoding="utf-8")
HDR = (ROOT / "src/net/opence_session.h").read_text(encoding="utf-8")
MENU_H = (ROOT / "src/menu.h").read_text(encoding="utf-8")


class C4Name(unittest.TestCase):
    def test_name_kept_as_ascii(self):
        self.assertIn("char name[16];", HDR)
        self.assertIn("if (at < 30u) {", SESSION)
        self.assertIn("else if (value) *c = '?';", SESSION)

    def test_room_line_prefers_the_hosts_name_and_logs_once(self):
        i = NET.index("const char *menu_net_room_name(void) {")
        body = NET[i:NET.index("\n}\n", i)]
        self.assertIn("native->session.settings_valid && native->session.settings.name[0]) return native->session.settings.name;", body)
        self.assertIn('printf("XPLOBBY server=\\"%s\\" max=%u time=%u\\n"', NET)
        self.assertIn("if (memcmp(said, s->settings.name, sizeof said))", NET)   # one row a change, never a frame


class C5Time(unittest.TestCase):
    def test_time_limit_read_from_variant_options(self):
        self.assertIn("next.time_limit = (uint8_t)(s->settings.ending[8] | s->settings.ending[9] << 8);", NET)
        self.assertIn("uint8_t time_limit;", MENU_H)

    def test_fifth_row_only_for_a_pc_host(self):
        self.assertIn('const char *lab[5] = { "MAP", "GAME", "SCORE", "VEHICLES", "TIME" };', DRAW)
        self.assertIn("rows = time_limit < 0 ? 4 : 5", DRAW)
        self.assertIn("lobby_info(p, v, -1);", DRAW)                     # a DC host's room: four rows as before
        self.assertIn("lobby_info(p, v, lobby_time_limit(m));", DRAW)
        self.assertIn('"%u min"', DRAW)
        self.assertIn('"No limit"', DRAW)


class C6Capacity(unittest.TestCase):
    def test_capacity_from_the_hosts_maximum(self):
        self.assertIn("next.capacity = s->settings.map_rules[238];", NET)
        self.assertIn("v->capacity = s->settings.map_rules[238];", NET)
        self.assertIn("maximum = h[238]", SESSION)                       # 1..128 checked before the settings are taken


if __name__ == "__main__":
    unittest.main()
