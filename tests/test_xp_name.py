"""The Dreamcast name ending on the crossplay path (src/xp_name.h: "(F)" / "(M)" made, read, cut; her idea 2026-11-19) and its wiring: sent on the native path only, cut off on
every Dreamcast screen, "DC" on the lobby list and the carnage / scoreboard report. Host build of tests/xp_name_test.c."""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which(os.environ.get("CC", "gcc"))


def read(rel):
    return (ROOT / rel).read_text(encoding="utf-8").replace("\r\n", "\n")


class XpName(unittest.TestCase):
    @unittest.skipUnless(CC, "needs a host C compiler")
    def test_make_read_cut(self):
        with tempfile.TemporaryDirectory(prefix="xp-name-") as tmp:
            exe = Path(tmp) / "t.exe"
            subprocess.run([CC, "-std=c11", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), str(ROOT / "tests/xp_name_test.c"), "-o", str(exe)], check=True, timeout=120)
            run = subprocess.run([str(exe)], capture_output=True, text=True, timeout=30)
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
        self.assertIn("xp_name: 0 failures", run.stdout)

    def test_sent_on_the_crossplay_path_only(self):
        net = read("src/net/menu_net.c")
        self.assertEqual(net.count("xp_name_make(xp_me, me.name, menu_mp_female(m));"), 2)   # the direct join and the invite join
        self.assertIn("opence_lobby_begin(native, xp_me, ip, port, generation)", net)
        self.assertIn("opence_lobby_begin_invite(native, xp_me, route_invite, generation)", net)
        self.assertNotIn("xp_name", net[net.index("static void menu_net_me("):net.index("static void menu_net_fresh(")])   # Dreamcast to Dreamcast: the colour byte, no ending

    def test_cut_once_where_the_name_is_stored(self):
        lv = read("src/level.c")
        name = lv[lv.index("static void mp_native_name("):lv.index("static void mp_native_take_joined(")]
        self.assertIn("const int tag=xp_name_strip(r->native->name[slot]);", name)
        self.assertIn("if (g==0 || tag!=XP_NAME_NONE) r->match.game.dreamcast|=bit;", name)
        self.assertIn("if (tag==XP_NAME_FEMALE && mp_female_mesh) mp_female_players|=bit;", name)   # the male body only if the mesh did not load
        self.assertIn("mp_female_always = r->native != NULL;", lv)   # every crossplay match loads the mesh (her order 2026-11-20), so a late join draws female
        load = lv[lv.index("static void mp_female_load(void) {"):lv.index("static const model_t *mp_body_pick(")]
        self.assertIn("if (!mp_female_always)\n", load)
        self.assertIn("sys_free_ram() >= (size_t)size + XFAR_RAM_MARGIN", load)   # still refused when RAM is short
        self.assertIn("if (r->native) mp_female_players |= r->native->female;", lv)
        self.assertLess(lv.index("mp_female_players = mp_loadout_female_mask("), lv.index("if (r->native) mp_female_players |= r->native->female;"))
        net = read("src/net/menu_net.c")
        self.assertIn("(void)xp_name_strip(next.name[i]);", net)
        self.assertIn("(void)xp_name_strip(sl->name);", net)

    def test_the_mark_is_on_the_list_and_the_report_only(self):
        self.assertIn('#define MP_DC_MARK "DC"', read("src/xp_name.h"))
        self.assertEqual(read("src/mp_carnage.h").count("MP_DC_MARK, MW_MUTE, 100);"), 2)   # the report and the scoreboard (SPEC 2026-11-20: SMALL, MW_MUTE)
        self.assertEqual(read("src/menu_draw.c").count("MP_DC_MARK, MW_MUTE, 100);"), 1)   # the roster list (SPEC 2026-11-20: SMALL, MW_MUTE)
        self.assertEqual(read("src/menu_draw.c").count("MP_DC_MARK, MP_DC_MARK_ARGB, MP_DC_MARK_PCT);"), 1)   # the two plates (the HOST page, the JOIN page's two-player plates)
        for name in ("src/mp_hud.h", "src/level.c"):   # never in the kill feed or over a head
            self.assertNotIn("MP_DC_MARK", read(name), name)
        self.assertNotIn('"text": "DC"', read("src/lang_en.json"))   # letters, not a text to translate


if __name__ == "__main__":
    unittest.main()
