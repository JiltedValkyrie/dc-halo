"""#431 (her report: switching EN -> EL / JA kept the Latin menu pak; her idea: the LANGUAGE row names every language in the language in use).
1. main.c dossier_fonts_sync reloads the pak whenever the language's pak changes (lang.c lang_dossier_changed), the real loader (font.c) reads each one.
2. lang.c lang_name: Scholar's table (2026-12-04), each UI language's row in the codes of its own pak; every byte of it has a glyph in that pak (none falls to '?').
3. The LANGUAGE row stays off every running game (her rule: main menu only): pins of menu.c / level.c.
Run: python -m unittest tests.test_lang_names_431"""
import os
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SRC = ROOT / "src"
PAKS = ROOT / "assets_build" / "menu"
MSYS_GCC = Path("C:/msys64/mingw64/bin/gcc.exe")
EN, PT, RU, FR, IT, DE, JA, EL = range(8)
SCHOLAR = {   # names in the language in use, slots EN PT-BR RU FR IT DE JA EL (Scholar 2026-12-04)
    EN: "ENGLISH|PORTUGUESE|RUSSIAN|FRENCH|ITALIAN|GERMAN|JAPANESE|GREEK",
    PT: "INGLÊS|PORTUGUÊS|RUSSO|FRANCÊS|ITALIANO|ALEMÃO|JAPONÊS|GREGO",
    RU: "АНГЛИЙСКИЙ|ПОРТУГАЛЬСКИЙ|РУССКИЙ|ФРАНЦУЗСКИЙ|ИТАЛЬЯНСКИЙ|НЕМЕЦКИЙ|ЯПОНСКИЙ|ГРЕЧЕСКИЙ",
    FR: "ANGLAIS|PORTUGAIS|RUSSE|FRANÇAIS|ITALIEN|ALLEMAND|JAPONAIS|GREC",
    IT: "INGLESE|PORTOGHESE|RUSSO|FRANCESE|ITALIANO|TEDESCO|GIAPPONESE|GRECO",
    DE: "ENGLISCH|PORTUGIESISCH|RUSSISCH|FRANZÖSISCH|ITALIENISCH|DEUTSCH|JAPANISCH|GRIECHISCH",
    JA: "英語|ポルトガル語|ロシア語|フランス語|イタリア語|ドイツ語|日本語|ギリシャ語",
    EL: "ΑΓΓΛΙΚΑ|ΠΟΡΤΟΓΑΛΙΚΑ|ΡΩΣΙΚΑ|ΓΑΛΛΙΚΑ|ΙΤΑΛΙΚΑ|ΓΕΡΜΑΝΙΚΑ|ΙΑΠΩΝΙΚΑ|ΕΛΛΗΝΙΚΑ",
}
CODEPAGE = {EN: "latin-1", PT: "latin-1", RU: "cp1251", FR: "latin-1", IT: "latin-1", DE: "latin-1", EL: "cp1253"}
PAK = {EN: "dossier_fonts.pak", PT: "dossier_fonts.pak", FR: "dossier_fonts.pak", IT: "dossier_fonts.pak", DE: "dossier_fonts.pak", RU: "dossier_fonts_ru.pak",
       EL: "dossier_fonts_el.pak", JA: "dossier_fonts_ja.pak"}


def tools():
    sys.path.insert(0, str(ROOT / "tools"))
    sys.path.insert(0, str(ROOT / "tools/assets"))
    import lang_strings
    return lang_strings


def run_host(paks=None):
    cc = shutil.which(os.environ.get("CC", "gcc")) or (str(MSYS_GCC) if MSYS_GCC.exists() else None)
    if not cc:
        raise unittest.SkipTest("no gcc")
    env = dict(os.environ, PATH=str(Path(cc).parent) + os.pathsep + os.environ.get("PATH", ""))
    with tempfile.TemporaryDirectory() as tmp:
        exe = Path(tmp) / "t.exe"
        subprocess.run([cc, "-std=c11", "-w", "-DLANG_DISABLED_MASK=0", "-I", str(SRC), str(ROOT / "tests/lang_names_431_test.c"), str(SRC / "lang.c"), str(SRC / "font.c"),
                        "-o", str(exe), "-lm"], check=True, env=env)
        out = subprocess.run([str(exe), *([str(paks)] if paks else [])], capture_output=True, text=True, env=env)
    return out.returncode, out.stdout


def names(stdout):
    got = {}
    for line in stdout.splitlines():
        if line.startswith("name "):
            _, ui, lang, *hexed = line.split(" ")
            got[int(ui), int(lang)] = bytes.fromhex(hexed[0] if hexed else "")
    return got


def pak_rows(path):
    data = path.read_bytes()
    rows = []
    for i in range(struct.unpack_from("<I", data, 4)[0]):
        off = struct.unpack_from("<I", data, 8 + i * 12 + 4)[0]
        count = struct.unpack_from("<H", data, off + 6)[0]
        rows.append((struct.unpack_from("<256H", data, off + 16), count))
    return rows


class Switch(unittest.TestCase):
    def test_every_pak_change_reloads(self):
        paks = PAKS if all((PAKS / p).exists() for p in set(PAK.values())) else None
        code, out = run_host(paks)
        self.assertEqual(code, 0, out)
        self.assertIn("lang_names_431_test: ok", out)
        if paks is None:
            self.skipTest("assets_build/menu has not every dossier pak: the switch is checked, the real loads are not")

    def test_main_uses_the_pak_not_russian(self):
        main = (SRC / "main.c").read_text(encoding="utf-8")
        self.assertIn("if (lang_dossier_changed(&loaded_pak) && (mw_dossier_loaded || refused)) { dossier_fonts_free(); refused = 0; }", main)
        self.assertNotIn("loaded_ru", main)


class Names(unittest.TestCase):
    def test_scholars_table_in_the_pak_codes(self):
        ls = tools()
        code, out = run_host()
        self.assertEqual(code, 0, out)
        got = names(out)
        for ui, row in SCHOLAR.items():
            for lang, want in enumerate(row.split("|")):
                raw = got[ui, lang]
                if ui == JA:
                    self.assertEqual(len(raw) % 2, 0)
                    text = "".join(ls.JA_NAME_CHARS[(raw[i] & 0x7F) << 7 | (raw[i + 1] & 0x7F)] for i in range(0, len(raw), 2))
                    self.assertTrue(all(b >= 0x80 for b in raw), (ui, lang))
                else:
                    text = raw.decode(CODEPAGE[ui])
                self.assertEqual(text, want, (ui, lang))

    def test_ja_letters_are_fixed_ids(self):
        """the ja row's letters sit in JA_NAME_CHARS (fixed ids in every ja charset); the punctuation keeps ids 12..19 (src/subtitles.c kinsoku)"""
        ls = tools()
        import convert_fonts as cf
        self.assertEqual(ls.JA_NAME_CHARS, cf.JA_NAME_CHARS)
        self.assertEqual(ls.JA_NAME_CHARS[12:20], "、。！？」ー・「")
        self.assertEqual(len(set(ls.JA_NAME_CHARS)), len(ls.JA_NAME_CHARS))
        self.assertLessEqual(set(SCHOLAR[JA].replace("|", "")), set(ls.JA_NAME_CHARS))
        self.assertLess(len(ls.JA_NAME_CHARS), 128)   # one lead byte 0x80: the pairs in lang.c

    def test_every_byte_has_a_glyph_in_the_real_pak(self):
        code, out = run_host()
        self.assertEqual(code, 0, out)
        got = names(out)
        missing = [p for p in set(PAK.values()) if not (PAKS / p).exists()]
        if missing:
            self.skipTest(f"assets_build/menu lacks {missing}")
        for ui in SCHOLAR:
            for size, (mapping, count) in enumerate(pak_rows(PAKS / PAK[ui])):
                for lang in range(8):
                    raw = got[ui, lang]
                    if ui == JA:   # code 256 + id: a glyph when the id is under the pak's glyph count (the ja pak's charset leads with JA_NAME_CHARS)
                        ids = [(raw[i] & 0x7F) << 7 | (raw[i + 1] & 0x7F) for i in range(0, len(raw), 2)]
                        self.assertTrue(all(g < count for g in ids), (ui, size, lang))
                    else:
                        self.assertTrue(all(mapping[b] != 0xFFFF for b in raw), (ui, size, lang, [hex(b) for b in raw if mapping[b] == 0xFFFF]))


class MainMenuOnly(unittest.TestCase):
    def test_no_language_change_in_a_running_game(self):
        """her rule: LANGUAGE only from the main menu. Every in-game menu sets campaign_active (the row is hidden, its action refuses) and every load locks lang_set."""
        menu = (SRC / "menu.c").read_text(encoding="utf-8")
        level = (SRC / "level.c").read_text(encoding="utf-8")
        self.assertIn("if (id == SROW_LANGUAGE) return !m->campaign_active && !lang_locked()", menu)
        self.assertIn("if (m->campaign_active || lang_locked()) return MENU_SILENT;", menu)
        mp = level[level.index("static void mp_pause_toggle(void) {"):]
        self.assertIn("pause_menu->campaign_active = 1;", mp[:mp.index("\n}\n")])   # the MP match pause
        rp = level[level.index("static int resident_pause(void) {"):]
        self.assertIn("pause_menu->campaign_active=1;", rp[:rp.index("\n}\n")])     # the campaign / FIREFIGHT pause
        self.assertIn("lang_mission(1);   /* user order 2026-11-16: no language change from here to unload_assets, every mode", level)


if __name__ == "__main__":
    unittest.main()
