"""#522 follow-up: the Japanese pause's own paks. The whole Japanese menu pak (617 KB, 768 KB of atlas) never fits the pause (40 KB of VRAM, 48 KB of RAM), so each group of pause
pages (the pause page, the SETTINGS hub, CONTROLS, VIDEO, the resolution test) has a small pak of just its own characters, and each of its three font rows only the characters that row
draws. tools/assets/ja_pause_pages.json says which; tools/assets/ja_pause_paks.py reads them off the real menu (tests/ja_pause_dump.c, tests/ja_settings_dump.c) and this test fails
when the menu draws something the JSON lacks."""
import json
import os
import re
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
VRAM_MAX = 40 * 1024   # menu_sink_hud.c DOSSIER_VRAM_MAX
PAK_RAM = 48 * 1024    # DOSSIER_PAK_RAM
ROWS = ("title", "text", "small")
GROUPS = ("pause", "settings", "controls", "video", "wide")
PAGE_OF = {"PAUSE": "PAGE_PAUSE", "SETTINGS": "PAGE_SETTINGS", "AUDIO": "PAGE_AUDIO", "CONSOLE": "PAGE_CONSOLE", "VMU": "PAGE_VMU", "DEFAULTS": "PAGE_DEFAULTS_CONFIRM",
           "CONTROLS": "PAGE_CONTROLS", "REMAP": "PAGE_REMAP", "GUIDE": "PAGE_GUIDE", "VIDEO": "PAGE_VIDEO", "VIDEO_CONFIRM": "PAGE_VIDEO_CONFIRM", "WIDE_TEST": "PAGE_WIDE_TEST"}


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


def vram(blobs):
    return sum(256 * p2(struct.unpack_from("<H", b, 10)[0]) // 2 for b in blobs)


def pages(cf):
    return json.loads(cf.JA_PAUSE_PAGES.read_text(encoding="utf-8"))


def body_of(text, head):
    """The function that starts with `head`, to the line that closes it."""
    body = text[text.index(head):]
    return body[:body.index(NL + "}" + NL)]


class Pak(unittest.TestCase):
    def setUp(self):
        self.cf = fonts()
        if not self.cf:
            self.skipTest("needs the font tools")
        self.paks = {g: self.cf.build_ja_pause_pak(name=g) for g in GROUPS}

    def test_every_group_has_three_sparse_wide_linear_rows(self):
        self.assertEqual(list(self.cf.JA_PAUSE_OUTS), list(GROUPS))
        for g, (blobs, glyphs, ascii_counts) in self.paks.items():
            self.assertEqual(len(blobs), 3)
            for row, blob in enumerate(blobs):
                asc, desc, line, count, w, h, space, packed = struct.unpack_from("<8H", blob)
                self.assertEqual(count, glyphs[row] + ascii_counts[row], g)
                self.assertEqual(packed, 2 | 0x100 | 0x200)   # linear coverage, 2-byte glyph codes, sparse
                self.assertEqual(w, 256)

    def test_the_ids_ascend_and_the_ascii_entries_come_last(self):
        for g, (blobs, glyphs, _) in self.paks.items():
            for row, blob in enumerate(blobs):
                count = struct.unpack_from("<H", blob, 6)[0]
                ids = struct.unpack_from(f"<{count}H", blob, 16 + 512 + 10 * count)
                self.assertEqual(list(ids), sorted(ids), g)
                self.assertEqual(len(set(ids[:glyphs[row]])), glyphs[row])
                self.assertTrue(all(i == 0xFFFF for i in ids[glyphs[row]:]))
                self.assertLess(max(ids[:glyphs[row]]), 0x3FFF)

    def test_each_pak_fits_the_pause_vram_and_ram(self):
        for g, (blobs, _, _) in self.paks.items():
            self.assertLessEqual(vram(blobs), VRAM_MAX, g)   # DOSSIER_VRAM_MAX: the dense pack pads each row to the least power of two
            self.assertLessEqual(sum(len(b) for b in blobs) + 8 + 36, PAK_RAM, g)   # DOSSIER_PAK_RAM

    def test_the_rows_are_the_reason_they_fit(self):
        """One glyph list for all three rows (every glyph any row draws) would not fit CONTROLS and VIDEO: a page name is a few glyphs, the notes are the many."""
        cf = self.cf
        charset = cf.ja_charset_of(cf.LANG_JA_JSON)
        for g in ("controls", "video"):
            group = pages(cf)[g]
            ids = sorted({charset.index(c) for r in ROWS for c in group[r]["glyphs"]})
            asc = sorted({c for r in ROWS for c in group[r]["ascii"]})
            loose = [cf.build_saira(cf.PLEX_JP, em, cf.JA_TRACK, codes=[(256 + i, charset[i], None) for i in ids] + [(ord(c), c, cf.EXO2_EM[r]) for c in asc],
                                    weight=cf.JA_WEIGHT, wide=True, dense=True, sparse=True) for r, em in enumerate(cf.JA_EM)]
            self.assertGreater(vram(loose), VRAM_MAX, g)

    def test_the_pause_page_is_smaller_than_it_was(self):
        blobs, glyphs, _ = self.paks["pause"]
        self.assertLessEqual(vram(blobs), 16 * 1024)   # was 40,960 B with one list of 86 glyphs for every row

    def test_the_kanji_are_joyo(self):
        """Her rule for the bake: a kanji outside the Joyo list is written in kana (tools/assets/joyo_kanji.json, KANJIDIC2 grades 1 to 8)."""
        joyo = set(json.loads((ROOT / "tools" / "assets" / "joyo_kanji.json").read_text(encoding="utf-8"))["joyo"])
        for g, rows in pages(self.cf).items():
            for r, entry in rows.items():
                for c in entry["glyphs"]:
                    self.assertTrue(c in joyo or not ("一" <= c <= "鿿"), f"{g} {r} {c}")

    def test_the_pause_footer_buttons_are_ascii(self):
        self.assertEqual(pages(self.cf)["pause"]["small"]["ascii"], "AB")   # the A and B of the footer hints; every other text of the page is Japanese


class Menu(unittest.TestCase):
    def test_the_json_is_what_the_menu_draws(self):
        if not compiler() or not fonts():
            self.skipTest("needs gcc and the font tools")
        import ja_pause_paks
        try:
            now = ja_pause_paks.current()
        except SystemExit as e:   # TEMP is not set off C:
            self.skipTest(str(e))
        old = json.loads(ja_pause_paks.PAGES.read_text(encoding="utf-8"))
        self.assertEqual(now, old, "the pause menu draws other characters than ja_pause_pages.json: python tools/assets/ja_pause_paks.py --write")


class Host(unittest.TestCase):
    def test_a_sparse_pak_finds_glyphs_by_id_in_every_row(self):
        cc = compiler()
        cf = fonts()
        if not cc or not cf:
            self.skipTest("needs gcc and the font tools")
        import ja_pause_paks
        charset = cf.ja_charset_of(cf.LANG_JA_JSON)
        env = dict(os.environ, PATH=str(Path(cc).parent) + os.pathsep + os.environ.get("PATH", ""))
        try:
            scratch = ja_pause_paks.scratch()
        except SystemExit as e:   # TEMP is not set off C:
            self.skipTest(str(e))
        with scratch as d:
            whole, exe = Path(d) / "dossier_fonts.pak", Path(d) / "font_sparse_test.exe"
            cf.write_pak(whole, [cf.build_saira(cf.SAIRA / (n + ".ttf"), s, t) for n, s, t in cf.DOSSIER_FONTS])
            subprocess.run([cc, "-std=c11", "-w", "-I", str(SRC), str(ROOT / "tests" / "font_sparse_test.c"), str(SRC / "font.c"), "-o", str(exe), "-lm"], check=True, env=env)
            for g in GROUPS:
                sparse = Path(d) / f"ja_{g}.pak"
                cf.write_pak(sparse, cf.build_ja_pause_pak(name=g)[0])
                for row, key in enumerate(ROWS):
                    entry = pages(cf)[g][key]
                    have = sorted(charset.index(c) for c in entry["glyphs"])
                    lack = [i for i in range(len(charset)) if i not in set(have)]
                    asc_absent = "z" if "z" not in entry["ascii"] else "Q"
                    args = [str(row)] + [str(i) for i in have[:8] + have[-8:]] + ["-"] + [str(i) for i in lack[:6] + lack[-6:]] + ["~" + asc_absent]
                    if entry["ascii"]:
                        args.append("+" + entry["ascii"])
                    out = subprocess.run([str(exe), str(sparse), str(whole), *args], capture_output=True, text=True, env=env)
                    self.assertEqual(out.returncode, 0, f"{g} {key}: " + out.stdout + out.stderr)
                    self.assertIn("font_sparse_test: ok", out.stdout)


class Wiring(unittest.TestCase):
    def test_japanese_has_a_pak_for_each_group_and_none_for_other_pages(self):
        import convert_fonts as cf
        body = body_of(LANG_C, "const char *lang_pause_pak(int group) {")
        listed = body.split("ja[LANG_PAUSE_PAKS] = { NULL, ")[1].split(" };")[0]
        self.assertEqual(re.findall(r'"/cd/([^"]+)"', listed), [p.name for p in cf.JA_PAUSE_OUTS.values()])   # the group order of src/lang.h
        self.assertIn("if (lang_now != LANG_JA) return lang_dossier_pak();", body)
        self.assertIn("group > 0 && group < LANG_PAUSE_PAKS ? ja[group] : NULL", body)
        header = (SRC / "lang.h").read_text(encoding="utf-8", errors="replace")
        self.assertIn("enum { LANG_PAUSE_PAK_NONE, LANG_PAUSE_PAK_PAUSE, LANG_PAUSE_PAK_SETTINGS, LANG_PAUSE_PAK_CONTROLS, LANG_PAUSE_PAK_VIDEO, LANG_PAUSE_PAK_WIDE, LANG_PAUSE_PAKS };", header)

    def test_the_pages_of_each_group_are_the_ones_the_dump_groups(self):
        import ja_pause_paks
        body = body_of(LEVEL, "static int pause_pak_group(const menu_t *m) {")
        for label, page in PAGE_OF.items():
            group = ja_pause_paks.PAGE_GROUPS[label]
            rest = body[body.index("case " + page + ":"):]
            self.assertTrue(rest[rest.index("return "):].startswith("return LANG_PAUSE_PAK_" + group.upper() + ";"), f"{page} is in the {group} group")
        self.assertEqual(sorted(set(ja_pause_paks.PAGE_GROUPS.values())), sorted(ja_pause_paks.GROUPS))
        self.assertIn("default: return LANG_PAUSE_PAK_NONE;", body)

    def test_the_pause_asks_for_the_pak_of_its_group(self):
        sync = LEVEL[LEVEL.index("static void pause_fonts_sync(int open) {"):LEVEL.index("static int save_write_ex(int won,int quiet);   /* below")]
        self.assertIn("lang_pause_pak(pause_pak_group(pause_menu))", sync)
        self.assertIn("if (loaded_pak && loaded_pak != pak && mw_dossier_loaded) {", sync)
        self.assertIn("refused = menu_hud_dossier_open(1, pak) != 0;", sync)
        self.assertLess(sync.index("loaded_pak != pak && mw_dossier_loaded"), sync.index("menu_hud_dossier_open(1, pak)"))
        lang = LEVEL[LEVEL.index("static void pause_lang_sync(int open) {"):LEVEL.index("/* The pak group of a pause page")]
        self.assertIn("    else lang_table_close();", lang)   # no pak: English text, not the table over the Halo fonts

    def test_a_text_the_pak_lacks_is_drawn_and_measured_by_the_hud_fonts(self):
        self.assertIn("static int dossier_covers(mw_font_t font, const char *s) {", HUD)
        self.assertIn("if (mw_dossier_text() && dossier_covers(font, s)) { dossier_text(font, x, (float)baseline, s, argb, pct); return; }", HUD)
        self.assertIn("if (mw_dossier_text() && dossier_covers(font, s)) { const font_id_t id = menu_page_font(font, &pct); return font_width_scaled(id, s, pct); }", HUD)

    def test_the_match_keeps_the_whole_pak(self):
        self.assertIn("menu_hud_dossier_open(0, lang_dossier_pak());", LEVEL)

    def test_the_paks_are_staged_and_ordered_and_go_with_japanese(self):
        build = (ROOT / "tools" / "assets" / "build_map.py").read_text(encoding="utf-8")
        self.assertIn('off = {"ja": (convert_fonts.DOSSIER_JA_OUT.name, *convert_fonts.ja_pause_names()),', build)
        self.assertIn("convert_fonts.DOSSIER_JA_OUT.name, *convert_fonts.ja_pause_names()))", build)
        import convert_fonts as cf
        self.assertEqual(cf.ja_pause_names(), ("ja_pause.pak", "ja_settings.pak", "ja_controls.pak", "ja_video.pak", "ja_wide.pak"))
        order = (ROOT / "tools" / "disc_sort.py").read_text(encoding="utf-8")
        self.assertIn('"dossier_fonts_ja.pak", "ja_pause.pak", "ja_settings.pak", "ja_controls.pak", "ja_video.pak", "ja_wide.pak", "dossier_fonts_el.pak"', order)
        conv = (ROOT / "tools" / "assets" / "convert_fonts.py").read_text(encoding="utf-8")
        self.assertIn("JA_PAUSE_PAGES, EXO2,", conv)   # the stamp: a new page list rebakes the paks

    def test_the_serial_rows_stay(self):
        self.assertIn("DOSSIER: pause keeps the HUD fonts (VRAM %lu KB free)" + BS + "n", HUD)
        self.assertIn("DOSSIER: pause fonts in %lu ms, VRAM %lu -> %lu KB free" + BS + "n", HUD)


if __name__ == "__main__":
    unittest.main()
