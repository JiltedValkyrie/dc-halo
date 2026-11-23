"""F-DC-HOST-BBA-LIST (her 2026-11-23, #468 option A): the LOCAL (LAN) beacon list, the BBA host's ALLOW MODEM switch, a phone line hosting 1 vs 1. The pure rules run in the host tests
(tests/net_limits_test.c via tests.test_net_players, tests/lan_beacon_test.c via tests.test_lan_beacon, tests/mp_menu_test.c via tests.test_mp_engine, the room mock in tests/net_players_test.c);
this file pins the wiring as text, with mutations. Run: python -m unittest tests.test_dc_host_bba_list"""
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def read(p):
    return (ROOT / p).read_text(encoding="utf-8")


def block(text, start, end):
    a = text.index(start)
    return text[a:text.index(end, a)]


class Rules(unittest.TestCase):
    def test_limits_header_names_the_rules(self):
        h = read("src/net_limits.h")
        self.assertIn("NET_LIMIT_ONE_V_ONE = 32u", h)
        self.assertIn("if (flags & NET_LIMIT_ONE_V_ONE) return 2u;", h)
        self.assertIn("host_link == NET_LINK_MODEM ? NET_LIMIT_ONE_V_ONE : 0u", h)   # only a phone line HOST sets it
        self.assertIn("static inline int net_limit_modem_ok(int host_link, int joiner_link, int allow_modem)", h)
        self.assertNotIn("ONE_V_ONE", block(h, "#define NET_LIMIT_LISTING_MASK", "\n"))   # the listing carries bits 0-1 only: no wire change for the directory

    def test_a_bba_host_gates_modem_joiners_and_runs_the_dialup_limits_from_the_start(self):
        play = read("src/net_play.h")
        self.assertIn("uint8_t locked, rx_from, vehicles, peer_change, allow_modem;", play)
        self.assertIn("net_limit_flags(p->s.link, modem || p->allow_modem, p->vehicles)", play)
        admit = block(play, "static inline void net_play_admit(", "\n}\n")
        self.assertIn("net_limit_modem_ok(p->s.link, b[1], p->allow_modem)", admit)
        lobby = read("src/mp_lobby.h")
        self.assertIn("uint8_t allow_modem_wanted;", lobby)
        self.assertIn("p->allow_modem = l->allow_modem_wanted;", lobby)   # before any HELLO is read
        self.assertIn("net_limit_flags(p->s.link, modem || p->allow_modem, (int)vehicles)", lobby)   # a round change judges the room the same way
        # mutation: without the gate a modem walks in on any room
        self.assertNotIn("net_limit_modem_ok", admit.replace("net_limit_modem_ok(p->s.link, b[1], p->allow_modem) && ", ""))


class Menu(unittest.TestCase):
    def test_host_open_sets_the_rules(self):
        mn = read("src/net/menu_net.c")
        host = block(mn, "static int host_open(menu_t *m) {", "\n}\n")
        self.assertIn("const int modem_host = menu_mp_modem_host(m);", host)
        self.assertIn("(uint8_t)(modem_host ? MP_TYPE_SLAYER : m->mp_type)", host)
        self.assertIn("modem_host ? MP_MODEM_HOST_SCORE : mp_type_score_value(m->mp_type, m->mp_score)", host)
        self.assertIn("lobby.allow_modem_wanted = (uint8_t)(m->mp_allow_modem != 0 && !modem_host);", host)
        self.assertIn("lobby.bots_wanted = (uint8_t)(menu_mp_bots_locked(m)", host)   # a phone line host: locked, so 0 bots
        veh = block(mn, "static int menu_net_match_vehicles(const menu_t *m) {", "\n}\n")
        self.assertIn("if (menu_mp_dialup_room(m)) return 0;", veh)   # ALLOW MODEM on or a phone line: no vehicles

    def test_the_menu_locks_a_phone_line_host(self):
        h = read("src/menu.h")
        self.assertIn("#define MP_MODEM_HOST_SCORE 10", h)
        self.assertIn("return m->mp_kind != MP_KIND_OFFLINE && m->mp_net.link == NET_LINK_MODEM;", h)   # OFFLINE (BOTS) never reads the line
        self.assertIn("return menu_mp_crossplay(m) || menu_mp_modem_host(m);", h)
        c = read("src/menu.c")
        upd = block(c, "    if (m->page == PAGE_MP) {   /* SET UP MATCH: UP / DOWN", "const int locked = menu_mp_bots_locked(m);")
        self.assertIn("mp_modem_host_rules(m);", upd)
        self.assertIn("case MP_ROW_TYPE: if (menu_mp_modem_host(m)) return MENU_SILENT;", c)
        self.assertIn("case MP_ROW_SCORE: if (menu_mp_modem_host(m)) return MENU_SILENT;", c)
        self.assertIn("case MP_ROW_VEHICLES: if (menu_mp_dialup_room(m)) return MENU_SILENT;", c)
        self.assertIn("m->mp_allow_modem = !m->mp_allow_modem;", c)
        self.assertIn("row == MP_ROW_MODEM ? mp_modem_row_live(m)", c)
        self.assertIn("(m->mp_kind == MP_KIND_FIND || (m->mp_kind == MP_KIND_LAN && !menu_mp_crossplay_on(m))) && m->mp_kind_row == MP_KIND_JOIN", c)   # LOCAL (LAN) JOIN opens the list

    def test_the_rows_and_notes_are_drawn_and_translated(self):
        d = read("src/menu_draw.c")
        for t in ('"ALLOW MODEM"', '"Dial-up players can join: 4 players, no vehicles."', '"Only broadband players can join."', '"A phone line plays one-on-one: Slayer to 10."'):
            self.assertIn(t, d)
        self.assertIn("modem_host ? LIST_VALUE_DIM : 0", d)
        self.assertIn('mp_title(p, "LOCAL (LAN)", "JOIN", "CONNECTION LOST")', d)
        for lang in ("en", "de", "el", "fr", "it", "ja", "pt", "ru"):
            j = read("src/lang_%s.json" % lang)
            for t in ("ALLOW MODEM", "Dial-up players can join: 4 players, no vehicles.", "Only broadband players can join.", "A phone line plays one-on-one: Slayer to 10."):
                self.assertIn('"%s"' % t, j, lang)


class Beacon(unittest.TestCase):
    def test_host_beacons_only_a_lan_lobby_on_the_bba(self):
        mn = read("src/net/menu_net.c")
        poll = block(mn, "static void lan_host_poll(void) {", "\n}\n")
        self.assertIn("!lan_host || !np.opened || !np.started || np.role != NET_ROLE_HOST || net_link_state() != NET_L_UP || net_link_type() != NET_LINK_BBA", poll)
        self.assertIn("mp_lobby_phase(&lobby) >= NET_PRE_LOAD", poll)   # a started match is not advertised
        self.assertIn("if ((int32_t)(now - lan_beacon_next) < 0) return;", poll)   # once a second, never per frame
        self.assertIn("net_lan_send(LAN_BEACON_PORT", poll)
        host = block(mn, "static int host_open(menu_t *m) {", "\n}\n")
        self.assertIn("lan_host = (uint8_t)(m->mp_kind == MP_KIND_LAN && !menu_mp_crossplay_on(m) && !modem_host);", host)
        self.assertIn("directory_host_poll();lan_host_poll();return status;", mn)
        # printed once per lobby
        self.assertIn("if (!lan_host_logged)", poll)

    def test_listener_is_bounded_and_freed(self):
        mn = read("src/net/menu_net.c")
        tick = block(mn, "static void lan_list_tick(menu_t *m) {", "\n}\n")
        self.assertIn("for (unsigned k = 0; k < 8u; k++) {", tick)   # at most 8 datagrams a frame
        self.assertIn("uint8_t buf[LAN_BEACON_BYTES + 1u];", tick)   # one byte over: a longer datagram reads as too long
        self.assertIn("net_link_type() != NET_LINK_BBA", tick)   # a modem line has no LAN
        self.assertIn("lan_ui = calloc(1, sizeof *lan_ui)", mn)   # heap only while the page is open
        self.assertIn("static void lan_ui_close(void) { net_lan_close(); free(lan_ui); lan_ui = NULL; }", mn)
        cancel = block(mn, "void menu_directory_cancel(void) {", "\n}\n")
        self.assertIn("lan_ui_close();", cancel)
        leave = block(mn, "void menu_net_leave(void) {", "\n}\n")
        self.assertIn("lan_ui_close();", leave)
        join = block(mn, "static int lan_join(menu_t *m, unsigned row) {", "\n}\n")
        self.assertIn("!u->view.rows[row].joinable", join)   # a greyed row never joins
        self.assertLess(join.index("const lan_beacon_t b = r->b;"), join.index("lan_ui_close();"))   # the row is copied before the table is freed
        self.assertIn("if(lan_ui)return lan_join(m,row);", mn)
        self.assertIn("if(m->mp_kind==MP_KIND_LAN&&!menu_mp_crossplay_on(m)){lan_list_refresh(m);return;}", mn)
        self.assertIn("return lan_ui ? &lan_ui->view :", mn)

    def test_the_socket_is_bba_only_and_goes_with_the_link(self):
        kos = read("src/net/net_kos.c")
        make = block(kos, "static int net_lan_make(uint16_t listen_port) {", "\n}\n")
        self.assertIn("net.state != NET_L_UP || net.type != NET_LINK_BBA", make)
        send = block(kos, "int net_lan_send(", "\n}\n")
        self.assertIn("net_sockaddr(&a, 0xFFFFFFFFu, port);", send)   # KallistiOS kernel/net/net_ipv4.c:254 sends 255.255.255.255 as an ethernet broadcast
        self.assertIn("net_lan_close();   /* and the LAN beacon's */", block(kos, "static void net_close_start(void) {", "\n}\n"))
        self.assertIn("net_lan_close();", block(kos, "static void net_park(void) {", "\n}\n"))
        h = read("src/net.h")
        for f in ("int net_lan_open(uint16_t listen_port);", "int net_lan_send(uint16_t port, const void *buf, unsigned len);", "void net_lan_close(void);"):
            self.assertIn(f, h)

    def test_no_opence_in_the_network_path(self):
        for p in ("src/net_lan_beacon.h",):
            self.assertNotIn("opence", read(p).lower().replace("no opence", ""))


class ArenaNote(unittest.TestCase):
    """v5d (Gouache FINAL): the ALLOW MODEM row made SET UP MATCH 12 rows; the Halo 2 arena MAP note then wrapped onto the footer hints (tests.test_menu_overlap, 112 problems with the font pack present)."""
    SUFFIX = " Some weapons swapped."
    OLD = " Some weapons swapped for their closest match."

    def test_suffix_is_cut_in_the_source_and_all_eight_languages(self):
        import json
        d = read("src/menu_draw.c")
        self.assertIn('swapped ? "' + self.SUFFIX + '" : ""', d)
        self.assertNotIn("closest match", d)
        for lang in ("en", "de", "el", "fr", "it", "ja", "pt", "ru"):
            rows = {e["text"]: e for e in json.loads(read("src/lang_%s.json" % lang))["strings"]}
            self.assertIn(self.SUFFIX, rows, lang)
            self.assertNotIn(self.OLD, rows, lang)
            if lang != "en":
                self.assertTrue(rows[self.SUFFIX]["tr"].strip() and rows[self.SUFFIX]["tr"] != self.SUFFIX, lang)
                self.assertLessEqual(len(rows[self.SUFFIX]["tr"]), 30, lang)   # it was 39 to 47 and wrapped onto the hints


if __name__ == "__main__":
    unittest.main()
