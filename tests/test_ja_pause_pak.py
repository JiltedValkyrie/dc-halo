"""#522 follow-up: the Japanese pause's own pak. The pause page and its confirm card draw 86 Japanese glyphs; a pak of just those fits the pause's 40 KB of VRAM and 48 KB of
RAM, so the Japanese pause is Japanese (the whole menu pak, 617 KB, never fits). tools/assets/ja_pause_pages.json says which glyphs; tools/assets/ja_pause_paks.py reads them off
the real menu (tests/ja_pause_dump.c) and this test fails when the menu draws something the JSON lacks."""
import json
import os
import shutil
import struct
import subprocess
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
sys.path.insert(0, str(ROOT / "tools"))
MSYS_GCC = Path("C:/msys64/mingw64/bin/gcc.exe")
SRC = ROOT / "src"
LEVEL = (SRC / "level.c").read_text(encoding="utf-8", errors="replace")
HUD = (SRC / "menu_sink_hud.c").read_text(encoding="utf-8", errors="replace")
LANG_C = (SRC / "lang.c").read_text(encoding="utf-8", errors="replace")
NL = chr(10)
BS = chr(92)


def compiler():
    return shutil.which(os.environ.get("CC", "gcc")) or (str(MSYS_GCC) if MSYS_GCC.exists() else None)


def fonts():
    try:
        import convert_fonts as cf
        import PIL  # noqa: F401
    except ImportError:
        return None
    return cf if cf.PLEX_JP.is_file() else None


def p2(v):
    p = 8
    while p < v:
        p *= 2
    return p


def page(cf):
    return json.loads(cf.JA_PAUSE_PAGES.read_text(encoding="utf-8"))["pause"]


class Pak(unittest.TestCase):
    def setUp(self):
        self.cf = fonts()
        if not self.cf:
            self.skipTest("needs the font tools")
        self.blobs, self.glyphs, self.ascii = self.cf.build_ja_pause_pak()

    def test_three_rows_sparse_wide_and_linear(self):
        self.assertEqual(len(self.blobs), 3)
        for blob in self.blobs:
            asc, desc, line, count, w, h, space, packed = struct.unpack_from("<8H", blob)
            self.assertEqual(count, self.glyphs + self.ascii)
            self.assertEqual(packed, 2 | 0x100 | 0x200)   # linear coverage, 2-byte glyph codes, sparse
            self.assertEqual(w, 256)

    def test_the_ids_ascend_and_the_ascii_entries_come_last(self):
        for blob in self.blobs:
            count = struct.unpack_from("<H", blob, 6)[0]
            ids = struct.unpack_from(f"<{count}H", blob, 16 + 512 + 10 * count)
            self.assertEqual(list(ids), sorted(ids))
            self.assertEqual(len(set(ids[:self.glyphs])), self.glyphs)
            self.assertTrue(all(i == 0xFFFF for i in ids[self.glyphs:]))
            self.assertLess(max(ids[:self.glyphs]), 0x3FFF)

    def test_it_fits_the_pause_vram_and_ram(self):
        vram = sum(256 * p2(struct.unpack_from("<H", b, 10)[0]) // 2 for b in self.blobs)
        self.assertLessEqual(vram, 40 * 1024)   # DOSSIER_VRAM_MAX: the dense pack makes 99 / 71 / 60 rows, padded to 128 + 128 + 64
        self.assertLessEqual(sum(len(b) for b in self.blobs) + 8 + 36, 48 * 1024)   # DOSSIER_PAK_RAM

    def test_the_loose_pack_would_not_fit(self):
        """Why the pack is dense: the same glyphs packed loose pad to more than 40 KB."""
        cf = self.cf
        charset = cf.ja_charset_of(cf.LANG_JA_JSON)
        p = page(cf)
        ids = sorted(charset.index(c) for c in p["glyphs"])
        loose = [cf.build_saira(cf.PLEX_JP, em, cf.JA_TRACK, codes=[(256 + i, charset[i], None) for i in ids] + [(ord(c), c, cf.EXO2_EM[r]) for c in p["ascii"]],
                                weight=cf.JA_WEIGHT, wide=True, sparse=True) for r, em in enumerate(cf.JA_EM)]
        self.assertGreater(sum(256 * p2(struct.unpack_from("<H", b, 10)[0]) // 2 for b in loose), 40 * 1024)

    def test_the_pause_kanji_are_joyo(self):
        """Her rule for the bake: a kanji outside the 常用 list is written in hiragana. There is no 常用 list in the tree: the pause's kanji are pinned here, checked by eye;
        Scholar's list replaces this when it exists."""
        p = page(self.cf)
        kanji = {c for c in p["glyphs"] if "\u4e00" <= c <= "\u9fff"}
        joyo = set("一中了以体何作保停像全再初声失存定後戻択操映時最本標止目直終設読込選開降音")
        self.assertEqual(kanji, joyo & kanji)
        self.assertEqual(len(p["glyphs"]), 86)

    def test_the_ascii_is_the_buttons(self):
        self.assertEqual(page(self.cf)["ascii"], "AB")   # the A and B of the footer hints; every other text of the page is Japanese


class Menu(unittest.TestCase):
    def test_the_json_is_what_the_menu_draws(self):
        if not compiler() or not fonts():
            self.skipTest("needs gcc and the font tools")
        import ja_pause_paks
        try:
            now = ja_pause_paks.current()
        except SystemExit as e:   # TEMP is not set off C:
            self.skipTest(str(e))
        old = json.loads(ja_pause_paks.PAGES.read_text(encoding="utf-8"))["pause"]
        self.assertEqual(now, old, "the pause menu draws other characters than ja_pause_pages.json: python tools/assets/ja_pause_paks.py --write")


class Host(unittest.TestCase):
    def test_a_sparse_pak_finds_glyphs_by_id(self):
        cc = compiler()
        cf = fonts()
        if not cc or not cf:
            self.skipTest("needs gcc and the font tools")
        import ja_pause_paks
        charset = cf.ja_charset_of(cf.LANG_JA_JSON)
        have = sorted(charset.index(c) for c in page(cf)["glyphs"])
        lack = [i for i in range(len(charset)) if i not in set(have)]
        env = dict(os.environ, PATH=str(Path(cc).parent) + os.pathsep + os.environ.get("PATH", ""))
        try:
            scratch = ja_pause_paks.scratch()
        except SystemExit as e:   # TEMP is not set off C:
            self.skipTest(str(e))
        with scratch as d:
            sparse, whole, exe = Path(d) / "ja_pause.pak", Path(d) / "dossier_fonts.pak", Path(d) / "font_sparse_test.exe"
            cf.write_pak(sparse, cf.build_ja_pause_pak()[0])
            cf.write_pak(whole, [cf.build_saira(cf.SAIRA / (n + ".ttf"), s, t) for n, s, t in cf.DOSSIER_FONTS])
            subprocess.run([cc, "-std=c11", "-w", "-I", str(SRC), str(ROOT / "tests" / "font_sparse_test.c"), str(SRC / "font.c"), "-o", str(exe), "-lm"], check=True, env=env)
            ids = [str(i) for i in have[:8] + have[-8:]] + ["-"] + [str(i) for i in lack[:6] + lack[-6:]]
            out = subprocess.run([str(exe), str(sparse), str(whole), *ids], capture_output=True, text=True, env=env)
            self.assertEqual(out.returncode, 0, out.stdout + out.stderr)
            self.assertIn("font_sparse_test: ok", out.stdout)


class Wiring(unittest.TestCase):
    def test_japanese_has_a_pak_for_the_pause_page_only(self):
        self.assertIn('const char *lang_pause_pak(int pause_page) { return lang_now == LANG_JA ? (pause_page ? "/cd/ja_pause.pak" : NULL) : lang_dossier_pak(); }', LANG_C)

    def test_the_pause_asks_for_the_pak_of_its_page(self):
        sync = LEVEL[LEVEL.index("static void pause_fonts_sync(int open) {"):LEVEL.index("static int save_write_ex(int won,int quiet);   /* below")]
        self.assertIn("lang_pause_pak(pause_menu && pause_menu->page == PAGE_PAUSE)", sync)
        self.assertIn("if (loaded_pak && loaded_pak != pak && mw_dossier_loaded) {", sync)
        self.assertIn("refused = menu_hud_dossier_open(1, pak) != 0;", sync)
        self.assertLess(sync.index("loaded_pak != pak && mw_dossier_loaded"), sync.index("menu_hud_dossier_open(1, pak)"))
        lang = LEVEL[LEVEL.index("static void pause_lang_sync(int open) {"):LEVEL.index("/* The pak the pause draws with")]
        self.assertIn("    else lang_table_close();", lang)   # no pak: English text, not the table over the Halo fonts

    def test_a_text_the_pak_lacks_is_drawn_and_measured_by_the_hud_fonts(self):
        self.assertIn("static int dossier_covers(mw_font_t font, const char *s) {", HUD)
        self.assertIn("if (mw_dossier_text() && dossier_covers(font, s)) { dossier_text(font, x, (float)baseline, s, argb, pct); return; }", HUD)
        self.assertIn("if (mw_dossier_text() && dossier_covers(font, s)) { const font_id_t id = menu_page_font(font, &pct); return font_width_scaled(id, s, pct); }", HUD)

    def test_the_match_keeps_the_whole_pak(self):
        self.assertIn("menu_hud_dossier_open(0, lang_dossier_pak());", LEVEL)

    def test_the_pak_is_staged_and_ordered_and_goes_with_japanese(self):
        build = (ROOT / "tools" / "assets" / "build_map.py").read_text(encoding="utf-8")
        self.assertIn('off = {"ja": (convert_fonts.DOSSIER_JA_OUT.name, convert_fonts.DOSSIER_JA_PAUSE_OUT.name),', build)
        self.assertIn("convert_fonts.DOSSIER_JA_OUT.name, convert_fonts.DOSSIER_JA_PAUSE_OUT.name))", build)
        self.assertIn('"dossier_fonts_ja.pak", "ja_pause.pak", "dossier_fonts_el.pak"', (ROOT / "tools" / "disc_sort.py").read_text(encoding="utf-8"))
        import convert_fonts as cf
        self.assertEqual(cf.DOSSIER_JA_PAUSE_OUT.name, "ja_pause.pak")
        conv = (ROOT / "tools" / "assets" / "convert_fonts.py").read_text(encoding="utf-8")
        self.assertIn("JA_PAUSE_PAGES, EXO2,", conv)   # the stamp: a new page list rebakes the pak

    def test_the_serial_rows_stay(self):
        self.assertIn("DOSSIER: pause keeps the HUD fonts (VRAM %lu KB free)" + BS + "n", HUD)
        self.assertIn("DOSSIER: pause fonts in %lu ms, VRAM %lu -> %lu KB free" + BS + "n", HUD)


if __name__ == "__main__":
    unittest.main()
