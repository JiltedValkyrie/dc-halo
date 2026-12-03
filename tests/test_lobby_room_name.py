"""Her 2026-12-03: the lobby page names the room joined (list name, LAN beacon name, or ip:port for a direct connect), cut to fit before the connection word.
Run: python3 -m unittest tests.test_lobby_room_name"""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

from tests import host_cc

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which(os.environ.get("CC", "gcc"))


def body(text, head):
    start = text.index(head)
    return text[start:text.index("\n}\n", start)]


class RoomBehaviour(unittest.TestCase):
    def test_pick_refuse_start_leave(self):   # src/net/menu_room.h: set after the join starts, a refused pick never names or renames, leave clears, host text sanitised
        if not CC:
            self.skipTest("needs a host compiler")
        for flags in (["-O2"], ["-O1", "-g", "-fsanitize=address,undefined"]):
            host_cc.skip_unless_sanitizer(self, flags)
            with tempfile.TemporaryDirectory(prefix="menu-room-") as tmp:
                exe = Path(tmp) / "t.exe"
                subprocess.run([host_cc.cc_for(flags, CC), "-std=c11", "-Wall", "-Wextra", "-Werror", *flags, "-I", str(ROOT / "src"),
                                str(ROOT / "tests/menu_room_test.c"), "-o", str(exe)], check=True, timeout=60)
                run = subprocess.run([str(exe)], capture_output=True, text=True, timeout=20)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
            self.assertIn("menu_room: PASS", run.stdout)


class RoomName(unittest.TestCase):
    def setUp(self):
        self.net = (ROOT / "src/net/menu_net.c").read_text(encoding="utf-8")

    def test_every_guest_join_names_the_room(self):
        lan = body(self.net, "static int lan_join(menu_t *m, unsigned row) {")
        self.assertLess(lan.index("mp_lobby_open("), lan.index("if (!error) room_set(b.name);"))   # named once the join starts, never by a refused one
        join = body(self.net, "int menu_directory_join(menu_t *m,unsigned row) {")
        self.assertIn("menu_room_pick(&room, picked.name);", join)   # crossplay: picked, taken at the invite
        self.assertIn("else room_set(entry.name);", join)                          # DCE directory: the HELLO
        self.assertIn("relay_guest.pending=1; menu_room_copy(relay_guest.name, entry.name);", join)   # or the relay: named when its lobby opens
        self.assertIn("else room_set(relay_guest.name);", body(self.net, "static void relay_guest_poll(menu_t *m) {"))
        invite = body(self.net, "int menu_net_join_invite(void *menu, const char *invite) {")
        self.assertIn("menu_room_take(&room, pick);", invite)
        self.assertLess(invite.index("opence_lobby_begin_invite("), invite.index("room_set(pick);"))
        self.assertLess(invite.index("opence_lobby_begin_invite("), invite.index("xp_join_capacity = pick_capacity; xp_join_hosting = pick_hosting;"))   # a refused join keeps the live lobby's tag
        direct = body(self.net, "int menu_net_join(")
        self.assertIn('snprintf(at, sizeof at, "%u.%u.%u.%u:%u"', direct)          # direct connect: its address
        self.assertLess(direct.index("opence_lobby_begin(native"), direct.index("room_set(at); native_tick(m);"))
        self.assertIn("if (!error) room_set(at);", direct)
        self.assertIn("xp_pick_capacity = 0; room.pick[0] = 0;", self.net)         # a refused pick hands the next join no old name
        self.assertIn("menu_room_leave(&room);", body(self.net, "void menu_net_end(void) {"))

    def test_bounded_copy_and_one_row(self):
        fn = body(self.net, "static void room_set(const char *name) {")
        self.assertIn("menu_room_started(&room, name);", fn)
        self.assertIn('printf("XPLOBBY room=', fn)
        self.assertEqual(self.net.count('printf("XPLOBBY room='), 1)
        shown = body(self.net, "const char *menu_net_room_name(void) {")
        self.assertIn("menu_room_shown(&room, np.opened || lobby.preparing)", shown)   # a closed or failed join shows none

    def test_draw_fits_before_the_connection_word(self):
        draw = (ROOT / "src/menu_draw.c").read_text(encoding="utf-8")
        self.assertIn("md_lobby_right = edge ? edge : PANEL_VALUE_R;", draw)   # net_indicator 0 = no word drawn
        self.assertIn("if (width != md_room.width || strcmp(room, md_room.name)) {", draw)   # cut once a change, not each frame
        self.assertIn("mw_text_fit(&cut, MW_FONT_ITEM, 0, 0, room, MW_MUTE, width, 100, 70, 0);", draw)
        self.assertIn("p->s->text(p->s->user, MW_FONT_ITEM, x, LOBBY_TITLE_Y, md_room.cut, MW_MUTE, md_room.pct);", draw)
        self.assertLess(draw.index("lang_raw++;", draw.index("const char *room = menu_net_room_name")), draw.index("mw_text_fit(&cut"))   # host text: no lookup
        self.assertIn("const char *menu_net_room_name(void) MENU_NET_OPTIONAL;", (ROOT / "src/menu.h").read_text(encoding="utf-8"))


if __name__ == "__main__":
    unittest.main()
