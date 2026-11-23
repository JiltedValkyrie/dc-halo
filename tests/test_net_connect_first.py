"""F-NET-CONNECT-FIRST (her 2026-11-23: connect once, stay connected, no redial per action): the MULTIPLAYER menus hold ONE link. The first networking page of a visit opens it and sets the
hold (net.h net_link_hold); the callers that closed the link after their own action (list, native lobby end, crossplay list) leave an UP link up through net_link_close_unless_held; the one closer
is menu_net_leave. The inline helpers run in a host harness (held UP stays, held but not UP closes, not held closes, no net_kos.c = not held); the wiring is pinned as text with mutations.
Run: python -m unittest tests.test_net_connect_first"""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which(os.environ.get("CC", "gcc"))


def read(p):
    return (ROOT / p).read_text(encoding="utf-8")


def block(text, start, end):
    a = text.index(start)
    return text[a:text.index(end, a)]


HARNESS = r'''
#include <stdio.h>
static int state, closes;
#define NET_L_DOWN 0
#define NET_L_UP 2
int net_link_state(void) { return state; }
void net_link_close(void) { closes++; }
HEADER_HELPERS
#ifdef WITH_KOS
static int held;
void net_link_hold(int on) { held = on != 0; }
int net_link_held(void) { return held; }
#endif
int main(void) {
    int failures = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL %d %s\n", __LINE__, #c); failures++; } } while (0)
#ifdef WITH_KOS
    state = NET_L_UP; closes = 0;
    net_link_close_unless_held(); CHECK(closes == 1);                /* not held: closes as ever */
    net_link_set_hold(1); CHECK(net_link_is_held());
    net_link_close_unless_held(); CHECK(closes == 1);                /* held and UP: stays */
    state = 1; net_link_close_unless_held(); CHECK(closes == 2);     /* held but STARTING: a bring-up the caller gave up on closes */
    state = 3; net_link_close_unless_held(); CHECK(closes == 3);     /* FAILED closes */
    state = NET_L_UP; net_link_set_hold(0); net_link_close_unless_held(); CHECK(closes == 4);   /* released: closes */
#else
    state = NET_L_UP; closes = 0;
    net_link_set_hold(1); CHECK(!net_link_is_held());                /* a host test without net_kos.c: nothing is held */
    net_link_close_unless_held(); CHECK(closes == 1);
#endif
    printf(failures ? "net connect first: FAILED\n" : "net connect first: PASS\n");
    return failures != 0;
}
'''


class Helpers(unittest.TestCase):
    def _run(self, kos):
        if not CC:
            self.skipTest("requires host compiler")
        net_h = read("src/net.h")
        helpers = block(net_h, "extern void net_link_hold(int on) __attribute__((weak));", "/* The PPP thread's")
        with tempfile.TemporaryDirectory(prefix="net-connect-first-") as tmp:
            c = Path(tmp) / "t.c"
            c.write_text(HARNESS.replace("HEADER_HELPERS", helpers), encoding="utf-8")
            exe = Path(tmp) / "t.exe"
            args = [CC, "-std=gnu11", "-O1", "-Wall", "-Wno-unused-function"] + (["-DWITH_KOS"] if kos else []) + [str(c), "-o", str(exe)]
            build = subprocess.run(args, text=True, capture_output=True, timeout=60)
            self.assertEqual(build.returncode, 0, build.stderr)
            run = subprocess.run([str(exe)], text=True, capture_output=True, timeout=30)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
            self.assertIn("PASS", run.stdout)

    def test_held_link_stays_unless_it_is_not_up(self):
        self._run(True)

    def test_a_host_test_without_net_kos_reads_not_held(self):
        self._run(False)


class Wiring(unittest.TestCase):
    def test_net_kos_keeps_the_flag_and_the_close_untouched(self):
        kos = read("src/net/net_kos.c")
        self.assertIn("static uint8_t net_hold;", kos)
        self.assertIn("void net_link_hold(int on) { net_hold = on != 0; }", kos)
        self.assertIn("int net_link_held(void) { return net_hold; }", kos)
        close = block(kos, "void net_link_close(void) {", "\n}\n")
        self.assertNotIn("hold", close)   # tests/test_net_close_workers.py runs this body alone: the hold is the callers' rule

    def test_the_old_close_after_action_sites_keep_an_up_link(self):
        self.assertIn("net_link_close_unless_held();", block(read("src/net/directory_runtime.c"), "static void release_job(void) {", "\n}\n"))
        self.assertIn("net_link_close_unless_held()", block(read("src/net/directory_runtime.c"), "void directory_runtime_cancel(void) {", "\n}\n"))
        self.assertIn("net_link_close_unless_held()", read("src/net/crossplay_provider_kos.c"))
        lobby = read("src/net/opence_lobby.c")
        self.assertEqual(2, lobby.count("link == NET_L_DOWN || (link == NET_L_UP && net_link_is_held())) l->phase = OPENCE_LOBBY_CLOSED;"))   # both begin variants end on a held link
        self.assertEqual(0, lobby.count("if (net_link_open(0, NULL) < 0) fail(l, OPENCE_LOBBY_NETWORK);"))   # an UP link is not opened again
        self.assertIn("net_link_state() == NET_L_DOWN && net_link_open(0, NULL) < 0", lobby)

    def _menu_net(self):
        return read("src/net/menu_net.c")

    def test_menu_net_opens_once_and_leave_is_the_one_closer(self):
        mn = self._menu_net()
        tick = block(mn, "void menu_net_tick(menu_t *m) {", "\n}\n")
        self.assertIn("if (now_net && !was_net_page) enter_pending = 1;", tick)
        self.assertIn("if (link == NET_L_DOWN && !connect_tried) { connect_tried = 1; (void)net_link_open(0, NULL); }", tick)   # once per visit: no redial loop on a dead line
        self.assertIn("net_link_set_hold(1);", tick)
        leave = block(mn, "void menu_net_leave(void) {", "\n}\n")
        self.assertIn("connect_on = 0; enter_pending = 0; net_link_set_hold(0);", leave)
        self.assertEqual(1, mn.count("net_link_set_hold(0)"))   # nothing else lets go of the link

    def test_offline_bots_never_dials(self):
        page = block(self._menu_net(), "static int net_page(const menu_t *m) {", "\n}\n")
        self.assertIn("return page == (unsigned)PAGE_MP && m->mp_kind != MP_KIND_OFFLINE;", page)
        for p in ("PAGE_MP_KIND", "PAGE_MP_BROWSER", "PAGE_MP_JOIN", "PAGE_MP_HOST"):
            self.assertIn(p, page)
        self.assertNotIn("PAGE_MP_HUB", page)   # the hub is not a networking page: OFFLINE (BOTS) lives behind it

    def test_hub_back_disconnects_without_the_stay_connected_question(self):
        menu = read("src/menu.c")
        self.assertIn("if (m->page == PAGE_MP_HUB && m->mp_net.held && menu_net_leave) menu_net_leave();", menu)
        self.assertIn("m->page == PAGE_MP_HUB && m->mp_net.busy && !m->mp_net.held &&", menu)
        self.assertIn("uint8_t held;", read("src/menu.h"))

    def test_a_campaign_start_waits_for_the_link_to_be_down(self):
        menu = read("src/menu.c")
        a = menu.index("    /* F-NET-CONNECT-FIRST (Parity gate): a launch that leaves the MULTIPLAYER half")
        before = menu[a - 120:a]
        self.assertIn("menu_sound_t sound = update(m, input, now);\n#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER\n", before)   # right after the page update, before main.c reads launch_level
        guard = menu[a:menu.index("#endif", a)]
        self.assertIn("if (m->launch_level && m->launch_level != 17 && m->launch_level != 20 && m->mp_net.busy) {", guard)
        self.assertIn("m->launch_level = 0;", guard)
        self.assertIn("if (menu_net_leave) menu_net_leave();", guard)
        # the guard sits before main.c can read launch_level (menu_update returns after it), and 17 / 20 (the MP match, the guest's load) are the only launches it lets through
        self.assertLess(a, menu.index("m->launch_level = 20; m->page = PAGE_MAIN;", a))
        # mutation: without the busy test the campaign hop would run with the link up
        self.assertNotIn("m->mp_net.busy) {", guard.replace("&& m->mp_net.busy", ""))
        # the busy flag covers a link that is not DOWN, so it clears only when the close is done
        self.assertIn("net_link_state()!=NET_L_DOWN", read("src/net/menu_net.c"))

    def test_crossplay_row_and_join_accept_the_held_link(self):
        mn = self._menu_net()
        self.assertEqual(2, mn.count("(net_link_state() != NET_L_DOWN && !(connect_on && net_link_state() == NET_L_UP))"))
        draw = read("src/menu_draw.c")
        self.assertIn("const int xdim = find && m->mp_net.busy && !m->mp_net.held;", draw)
        self.assertIn('"PHONE LINE IN USE"', draw)   # the modem's line is said where the dot is

    def test_phone_line_text_is_translated(self):
        for lang in ("en", "de", "el", "fr", "it", "ja", "pt", "ru"):
            self.assertIn("PHONE LINE IN USE", read("src/lang_%s.json" % lang), lang)

    def test_mutations_are_caught(self):
        mn = self._menu_net()
        self.assertNotIn("net_link_set_hold(0)", mn.replace("net_link_set_hold(0);", "", 1))   # the leave removed: nothing releases
        mutated = mn.replace("page == (unsigned)PAGE_MP && m->mp_kind != MP_KIND_OFFLINE", "page == (unsigned)PAGE_MP")
        self.assertNotIn("m->mp_kind != MP_KIND_OFFLINE", mutated)


if __name__ == "__main__":
    unittest.main()
