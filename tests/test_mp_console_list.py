"""F-MP-CONSOLE-LIST (Gouache FINAL, her 2026-11-23): the MULTIPLAYER hub has OFFLINE (BOTS), FIND MATCH, CONSOLE LIST, LOCAL (LAN), HEAD-TO-HEAD (IP), CUSTOMISE, GAME OPTIONS.
CONSOLE LIST is the signed console list (ONLINE SETUP is its first row where the disc offers it, then JOIN, HOST). FIND MATCH is the crossplay list (native admission always on, JOIN and HOST, no
CROSSPLAY row) and shows only in a crossplay image: hidden, no faint row (her 2026-11-05 rule). A gated CONSOLE LIST (a console setup disc with no DIRDCE.CFG) is faint and says why.
The hub and both pages run through the real menu.c / menu_draw.c in a host harness (three image shapes); the wiring, the lang rows and the docs are pinned as text.
Run: python -m unittest tests.test_mp_console_list"""
import json
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which(os.environ.get("CC", "gcc"))
LANGS = ("de", "el", "fr", "it", "ja", "pt", "ru")
NEW_STRINGS = ("CONSOLE LIST", "Play consoles that have online setup.", "Console matches are unavailable.")
REWORDED = "This connection hides your address. Use CONSOLE LIST to host."


def read(p):
    return (ROOT / p).read_text(encoding="utf-8")


def sh4zam_include():
    for candidate in (ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include", Path(os.environ.get("SH4ZAM", "")) / "include"):
        if (candidate / "sh4zam/shz_sh4zam.h").exists():
            return candidate
    return None


class ConsoleListHarness(unittest.TestCase):
    def run_shape(self, flags):
        inc = sh4zam_include()
        if not CC or not inc:
            self.skipTest("needs a host compiler and SH4ZAM (third_party/SH4DER-PVR/third_party/sh4zam or SH4ZAM)")
        srcs = ("menu.c", "lang.c", "controls.c", "map.c", "menu_draw.c", "menu_widgets.c", "font.c")
        with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as tmp:
            exe = Path(tmp) / "t.exe"
            subprocess.run([CC, "-std=c11", "-fasm", "-O2", "-DDCE_MULTIPLAYER=1", *flags, "-Wundef", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(inc),
                            str(ROOT / "tests/mp_console_list_test.c"), *(str(ROOT / "src" / s) for s in srcs), "-lm", "-o", str(exe)], check=True)
            run = subprocess.run([str(exe)], capture_output=True, text=True)
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
        self.assertIn("mp_console_list: 0 failures", run.stdout)

    def test_ordinary_image_hides_find_match_and_has_no_online_setup_row(self):
        self.run_shape([])

    def test_console_setup_image_opens_console_list_on_online_setup(self):
        self.run_shape(["-DDIRECTORY_CONSOLE_SETUP=1"])

    def test_crossplay_image_shows_find_match_as_native_only(self):
        self.run_shape(["-DDCE_OPENCE=1", "-DDIRECTORY_CONSOLE_SETUP=1"])


class ConsoleListWiring(unittest.TestCase):
    def test_hub_ids_and_hidden_find_match(self):
        h = read("src/menu.h")
        self.assertIn("enum { MP_HUB_OFFLINE, MP_HUB_ONLINE, MP_HUB_FIND, MP_HUB_CONSOLE, MP_HUB_LAN, MP_HUB_H2H, MP_HUB_CUSTOM,", h)
        self.assertNotIn("MP_HUB_SETUP", h)   # ONLINE SETUP is a row of the CONSOLE LIST page, not of the hub
        self.assertIn("MP_KIND_SETUP = MP_KIND_XPLAY", h)
        self.assertIn("return id != MP_HUB_FIND && id != MP_HUB_CONSOLE;", h)   # both ids open only from PLAY ONLINE (her 2026-11-30)
        self.assertIn("static inline int menu_mp_console_list(const menu_t *m) { return m->mp_kind == MP_KIND_FIND && !menu_mp_crossplay_on(m); }", h)

    def test_find_match_has_no_crossplay_row_and_the_hub_turns_native_on(self):
        c = read("src/menu.c")
        self.assertIn("if (!m->mp_native && (!menu_net_crossplay || menu_net_crossplay(m, 1)))", c)
        self.assertIn("if (m->mp_native && (!menu_net_crossplay || menu_net_crossplay(m, 0))) return MENU_SILENT;", c)
        self.assertIn("if (m->mp_kind == MP_KIND_FIND && m->mp_native && menu_net_crossplay) menu_net_crossplay(m, 0);", c)   # LOCAL (LAN) never inherits it
        self.assertIn("if (menu_console_list_gated && menu_console_list_gated()) return MENU_SILENT;", c)
        self.assertNotIn("m->mp_hub_row = MP_HUB_SETUP", c)

    def test_draw_is_one_loop_over_the_shown_rows(self):
        d = read("src/menu_draw.c")
        self.assertIn("if (!menu_mp_hub_shown(id)) continue;", d)
        self.assertIn('"Console matches are unavailable."', d)
        self.assertIn('"Play consoles that have online setup."', d)
        self.assertIn("LIST_DIM | LIST_GATED", d)
        self.assertIn('static const char *find_title(const menu_t *m) { return menu_mp_crossplay_on(m) ? "FIND MATCH" : "CONSOLE LIST"; }', d)
        self.assertNotIn('mp_title(p, "FIND MATCH"', d)   # every title of the kind FIND pages goes through find_title
        self.assertIn(REWORDED, d)
        self.assertNotIn("Use FIND MATCH to host", d)   # a crossplay FIND MATCH cannot host: CONSOLE LIST does

    def test_gate_is_one_cached_static_check(self):
        n = read("src/net/menu_net.c")
        self.assertIn("int menu_console_list_gated(void) {", n)
        self.assertIn("if (gated < 0) gated = (int8_t)!directory_console_disc_configured();", n)   # one fopen, never one per frame

    def test_lang_rows_in_all_eight_files(self):
        en = {e["text"]: e for e in json.loads(read("src/lang_en.json"))["strings"]}
        for t in NEW_STRINGS + (REWORDED,):
            self.assertIn(t, en)
            self.assertEqual(en[t]["files"], ["src/menu_draw.c"], t)
        self.assertNotIn("Use FIND MATCH to host", read("src/lang_en.json"))
        self.assertNotIn("Disconnect before changing this setting.", read("src/lang_en.json"))   # its row (the CROSSPLAY row's note) is gone
        for lang in LANGS:
            rows = {e["text"]: e["tr"] for e in json.loads(read("src/lang_%s.json" % lang))["strings"]}
            for t in NEW_STRINGS + (REWORDED,):
                self.assertTrue(rows.get(t) and rows[t] != t, (lang, t))
            self.assertNotIn("Disconnect before changing this setting.", rows, lang)
            self.assertLessEqual(len(rows["CONSOLE LIST"]), 20, lang)   # a hub row label
            self.assertLessEqual(len(rows["Console matches are unavailable."]), 45, lang)   # one note line

    def test_docs_and_tracker(self):
        guide, controls, gaps = read("docs/GAME_GUIDE.md"), read("docs/CONTROLS.md"), read("docs/plans/FEATURE_GAPS.md")
        self.assertIn("| CONSOLE LIST |", guide)
        self.assertIn("| PLAY ONLINE |", guide)
        self.assertIn("CROSSPLAY ON / OFF", guide)
        self.assertIn("CONSOLE LIST", controls)
        row = gaps[gaps.index("| F-MP-CONSOLE-LIST"):].split("\n")[0]
        for word in ("FIND MATCH hidden without a crossplay build (DCE_OPENCE): her 11-05 rule", "WHAT FIND MATCH BUILDS", "OPEN (ruling owed", "DEPARTURE", "RAM", "VRAM"):
            self.assertIn(word, row)


class HubValue(unittest.TestCase):
    """Gouache FINAL (2026-11-23): the CONSOLE LIST hub value is the ONLINE SETUP row's short status as it is today, no new mapping."""

    def test_value_is_online_setup_short_unchanged(self):
        d = read("src/menu_draw.c")
        self.assertIn("if (!gated) console_value = online_setup_short(&console_dim);", d)
        self.assertIn('if (console_value && !strcmp(console_value, "SET UP")) console_value = NULL;', d)   # v1d: SET UP is blank on the hub row only
        self.assertNotIn('console_value = "CHECK"', d)
        self.assertNotIn("strcmp(setup_value", d)
        self.assertIn("gated ? LIST_DIM | LIST_GATED : console_dim }", d)
        a = d.index("static const char *online_setup_short(int *dim) {")
        fn = d[a:d.index("\n}\n", a)]
        self.assertIn('return "SET UP";', fn)
        self.assertIn('return "NOT SET UP";', fn)
        self.assertIn('return "...";', fn)
        self.assertIn('v->state == DSET_RENEW ? "RENEW" : "CHECK"', fn)   # RENEW never reads CHECK
        self.assertIn("*dim = LIST_VALUE_MUTE;", fn)   # the slate colour stays

    def test_the_hub_and_the_page_row_use_the_same_function(self):
        d = read("src/menu_draw.c")
        self.assertEqual(d.count("online_setup_short(&"), 2)   # the hub row and the CONSOLE LIST page's ONLINE SETUP row


if __name__ == "__main__":
    unittest.main()
