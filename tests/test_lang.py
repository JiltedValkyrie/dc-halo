"""F-LANG-TABLE, design D (Lead 2026-11-13): the English literals stay at their sites; the menu's sinks, wrap, fit and lang_snprintf ask src/lang.c for the
text in the language in use; another language is a baked table (tools/lang_strings.py bake) read from the disc.

* src/lang_en.json is what the sources hold (extract --check), and every row's text is a literal (or a literal run) of each file it names.
* No two English keys share a hash; the bake refuses a collision, a text the English list has not, a format whose % conversions differ.
* Every snprintf of the menu files is lang_snprintf (a composed text's format and pieces reach the table).
* tests/lang_test.c: English passes untouched (the pointer, snprintf's bytes), a table answers by hash and context, its own and raw text pass through,
  a bad table leaves English.
* tests/menu_overlap_test.c built with -DMENU_LANG: through a table that maps every text to itself the menu's every rect, text and glow (three builds)
  are English's bytes, and no drawn text the table holds skipped the lookup (MISS).
* LANG_PROVE_BASE=<the commit before the hooks> (per patch, not in the suite): that commit's menu, built from its own src, draws the same dump and the
  same pixels in English, and the hooked files put back (lang_strings.py restore) equal its files but for the listed hook lines.
  Per patch for a patch that adds hooks, recorded per hook commit; not a post-commit check. A later patch that only changes a hooked file moves the base
  to its own commit, and the hook-equality test is then not run (the LANG DEV marker lines differ by design); keep that skip reason named.
Nothing here touches a user directory: builds and tables live in temporary directories."""
import json
import os
import re
import shutil
import subprocess
import sys
import tarfile
import io
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import lang_strings as ls  # noqa: E402

PACK = ROOT / "assets_build" / "menu" / "fonts.pak"
MSYS_GCC = Path("C:/msys64/mingw64/bin/gcc.exe")
OVERLAP_SRC = ("menu_draw.c", "menu_widgets.c", "font.c", "menu.c", "controls.c", "map.c", "video_costs.c")
RENDER_SRC = ("menu_draw.c", "menu_widgets.c", "menu_sink_frame.c", "font.c", "menu.c", "controls.c", "map.c", "video_costs.c")
BUILDS = ([], ["-DDCE_MULTIPLAYER=1"], ["-DDCE_MULTIPLAYER=1", "-DDCE_OPENCE=1"])
PHASE1_SITE = re.compile(r"\bSTR_[A-Z0-9_]+\b|\bT\(|\bstr_id_t\b|\bLANG_STR")   # phase 1 (patches A / B) string ids, gone in design D
HOOK_LINES = ("    const mw_sink_t lang_sink = mw_lang_sink(s);", "    s = &lang_sink;", "strncat(binding, ")   # the hooks restore does not undo (the third: a translated piece may be longer)


def compiler():
    return shutil.which(os.environ.get("CC", "gcc")) or (str(MSYS_GCC) if MSYS_GCC.exists() else None)


def env_of(cc):
    env = dict(os.environ)
    env["PATH"] = str(Path(cc).parent) + os.pathsep + env.get("PATH", "")
    return env


def identity(rows):
    """A translation that gives every text back as it is: the table's path costs nothing on screen."""
    return {"lang": "en", "strings": [dict({"text": r["text"], "tr": r["text"]}, **({"ctx": r["ctx"]} if r.get("ctx") else {})) for r in rows]}


class TableTests(unittest.TestCase):
    def test_json_is_the_sources(self):
        self.assertEqual(ls.JSON.read_text(encoding="utf-8"), ls.dump(ls.extract(old=ls.load())), "python tools/lang_strings.py extract")

    def test_every_key_is_a_literal_of_its_files(self):
        rows = ls.load()
        files = sorted({f for r in rows for f in r["files"] if f != ls.STORY_FILES})   # #344: the story folder's rows (blob S): tests/test_344_story_lang.py
        self.assertLessEqual(set(files), set(ls.blob_files()))
        src = {f: (ROOT / f).read_text(encoding="utf-8") for f in files}
        found = {f: {t for _, _, _, t, _ in ls.literals(src[f])} for f in files}
        sites = {f: {(ls.text_of(m.group(2)), ls.text_of(m.group(1))) for m in ls.CTX_SITE.finditer(src[f])} for f in files}   # lang_trc: text, ctx
        for r in rows:
            self.assertTrue(r["files"], r["text"])
            for f in (f for f in r["files"] if f != ls.STORY_FILES):
                self.assertTrue(r["text"] in found[f] or (r["text"], r.get("ctx")) in sites[f], f"{f} no longer holds {r['text']!r}")

    def test_no_two_keys_share_a_hash(self):
        rows = ls.load()
        hashes = [ls.fnv1a(r.get("ctx"), r["text"]) for r in rows]
        self.assertEqual(len(set(hashes)), len(rows))
        self.assertGreater(len(ls.bake(rows, identity(rows))), 12 + 8 * len(rows))

    def test_bake_refuses(self):
        rows = [{"text": "BACK", "files": []}, {"text": "%u KILLS", "files": [], "fmt": True}, {"text": "100% distance", "files": []}]
        with self.assertRaisesRegex(ValueError, "not in the English list"):
            ls.bake(rows, {"strings": [{"text": "FORWARD", "tr": "FRENTE"}]})
        with self.assertRaisesRegex(ValueError, "conversions differ"):
            ls.bake(rows, {"strings": [{"text": "%u KILLS", "tr": "%s ABATES"}]})
        ls.bake(rows, {"strings": [{"text": "100% distance", "tr": "distancia 100%"}]})   # a text, not a format
        with self.assertRaisesRegex(ValueError, "past the 65536 B"):   # the whole blob, though every text starts below 64 KB
            ls.bake(rows, {"strings": [{"text": "BACK", "tr": "V" * 40000}, {"text": "100% distance", "tr": "D" * 30000}]})
        real = ls.fnv1a
        try:
            ls.fnv1a = lambda ctx, text: 7   # every key the same hash: the build must stop
            with self.assertRaisesRegex(ValueError, "hash collision"):
                ls.bake(rows, {"strings": []})
        finally:
            ls.fnv1a = real

    def test_bake_own_text(self):   # O2 (Parity 2026-11-13): "QUIET" is a log level in M and the OUTPOST voice in O; a "blob" row is that table's text only
        rows = [{"text": "QUIET", "files": [], "blob": "MO"}, {"text": "BACK", "files": []}]
        tr = {"strings": [{"text": "QUIET", "tr": "MINIMO"}, {"text": "QUIET", "blob": "O", "tr": "QUIETO"}, {"text": "BACK", "tr": "VOLTAR"}]}
        m, o = ls.bake(rows, tr), ls.bake(rows, tr, blob="O")
        self.assertIn(b"MINIMO\0", m)
        self.assertNotIn(b"QUIETO", m)
        self.assertIn(b"QUIETO\0", o)
        self.assertNotIn(b"MINIMO", o)
        self.assertEqual(ls.bake(rows, {"strings": [{"text": "QUIET", "blob": "O", "tr": "QUIETO"}]}, blob="M")[4:8], b"\0\0\0\0")   # O's row alone: M has none
        with self.assertRaisesRegex(ValueError, "is not one of its tables"):
            ls.bake(rows, {"strings": [{"text": "QUIET", "blob": "H", "tr": "X"}]})
        with self.assertRaisesRegex(ValueError, "is not one of its tables"):
            ls.bake(rows, {"strings": [{"text": "QUIET", "blob": "MO", "tr": "X"}]}, blob="O")

    def test_own_rows_are_real_tables(self):   # every "blob" row of a translation names one of its text's tables (the bake refuses otherwise)
        en = {(r["text"], r.get("ctx")): r for r in ls.load_all()}
        for path in sorted((ROOT / "src").glob("lang_*.json")):
            if path.name == "lang_en.json":
                continue
            for r in json.loads(path.read_text(encoding="utf-8"))["strings"]:
                if r.get("blob"):
                    self.assertIn(r["blob"], ls.blob_of(en[(r["text"], r.get("ctx"))]), (path.name, r["text"]))

    def test_outpost_scenes_read_their_table(self):   # O2: the opening and the readers have no menu table (release_menu_buffers): H and O for the scene, no T
        level = (ROOT / "src/level.c").read_text(encoding="utf-8")
        for fn in ("int level_outpost_intro(", "int level_outpost_reader_doc(", "int level_outpost_reader("):
            body = level[level.index(fn):]
            body = body[:body.index("\n}\n")]
            self.assertIn("    hud_init();\n    lang_level_open(NULL, LANG_MODE_OUTPOST);", body, fn)   # O3: after hud_init, whose atlas decides
            self.assertIn("lang_level_close();\n    hud_shutdown();", body, fn)
        lang = (ROOT / "src/lang.c").read_text(encoding="utf-8")
        self.assertIn("if (i == 1 && !map_dir) continue;", lang)
        intro = (ROOT / "src/outpost_intro.h").read_text(encoding="utf-8")
        self.assertIn('LB(d->lines[i].text)', intro)   # the template is the key (pick fields, {TAG}, {SIR}), never the filled line
        self.assertIn('with = female ? LB("ma\'am") : LB("sir");', intro)
        self.assertIn("LB(opx_interest_name[interest])", (ROOT / "src/outpost_chat.h").read_text(encoding="utf-8"))

    def test_bake_code_page(self):   # RU (Gouache 2026-11-13): a language's texts in its single-byte page, the blob cap still the cap
        rows = [{"text": "BACK", "files": []}, {"text": "ON", "files": []}]
        ru = {"lang": "ru", "strings": [{"text": "BACK", "tr": "\u041d\u0410\u0417\u0410\u0414"}, {"text": "ON", "tr": "\u0412\u041a\u041b"}]}
        blob = ls.bake(rows, ru)
        self.assertIn("\u041d\u0410\u0417\u0410\u0414".encode("cp1251") + b"\0", blob)
        self.assertNotIn("\u041d".encode("utf-8"), blob)
        self.assertEqual(ls.bake(rows, dict(ru, lang=None), "ru"), blob)   # --lang when the file says none
        with self.assertRaisesRegex(ValueError, "not in latin-1"):   # Cyrillic in a Latin table: refused, never "?"
            ls.bake(rows, dict(ru, lang="pt-br"))
        with self.assertRaisesRegex(ValueError, "not in cp1251"):
            ls.bake(rows, {"lang": "ru", "strings": [{"text": "BACK", "tr": "\u65e5"}]})
        with self.assertRaisesRegex(ValueError, "no code page"):
            ls.bake(rows, {"lang": "jp", "strings": []})
        with self.assertRaisesRegex(ValueError, "past the 65536 B"):
            ls.bake(rows, {"lang": "ru", "strings": [{"text": "BACK", "tr": "\u0416" * 40000}, {"text": "ON", "tr": "\u0416" * 30000}]})

    def test_context_sites(self):   # lang_trc("ctx", "text"): its own row, any length; restore gives the plain literal back
        rows = {(r["text"], r.get("ctx")) for r in ls.load()}
        self.assertNotIn(("s", "plural"), rows)   # a glued "s" cannot agree in Russian: whole phrases per count (Parity 2026-11-13)
        for one in ("%u free block required for online setup.", "you and %u bot: ", "%s%s%d track. Press A to see them."):
            self.assertIn((one, None), rows)
            self.assertIn((one.replace("block", "blocks").replace("bot:", "bots:").replace("track.", "tracks."), None), rows)
        for goal in ("%u captures", "%u laps", "%u min", "%u kills"):   # the score to win: a key per unit, one %u (RU unit first)
            self.assertIn((goal, None), rows)
        self.assertIn(("READ", "state"), rows)   # the lore entry's state ...
        self.assertIn(("READ", None), rows)   # ... and the A hint, one English text
        self.assertEqual(ls.restore_text('x = y ? lang_trc("state", "READ") : "NEW";\n'), 'x = y ? "READ" : "NEW";\n')

    def test_russian_text(self):   # H3: src/lang_ru.json is Gouache's translation, CP1251, each table under the cap, formats kept
        ru = json.loads((ROOT / "src/lang_ru.json").read_text(encoding="utf-8"))
        rows = ls.load_all()   # D2 T: the tag rows too
        self.assertLessEqual({(r["text"], r.get("ctx")) for r in ru["strings"]}, {(r["text"], r.get("ctx")) for r in rows})   # D2: H, F, O rows come later
        for blob in ls.BLOB_ORDER:
            data = ls.bake(rows, ru, "ru", blob)
            self.assertLessEqual(len(data), 12 + 8 * len(rows) + 0x10000)

    def test_portuguese_text(self):   # the translator's PT-BR (2026-11-13): every key, Latin-1 (the Latin Saira pak, no font of its own), under the cap, formats kept
        pt = json.loads((ROOT / "src/lang_pt.json").read_text(encoding="utf-8"))
        rows = ls.load_all()   # D2 T: the tag rows too
        self.assertEqual(pt["lang"], "pt-br")
        self.assertLessEqual({(r["text"], r.get("ctx")) for r in pt["strings"]}, {(r["text"], r.get("ctx")) for r in rows})   # D2: H, F, O rows come later
        for blob in ls.BLOB_ORDER:
            data = ls.bake(rows, pt, blob=blob)   # the file's "lang": Latin-1; refuses a letter outside it, a format whose conversions differ
            self.assertLessEqual(len(data), 12 + 8 * len(rows) + ls.BLOB_MAX)

    def test_dev_rows_are_not_in_the_list(self):   # D2 (Lead): the dev-image rows (LANG DEV regions) read English and are in no table
        texts = {r["text"] for r in ls.load()}
        for dev in ("BOULDER HULLS", "WATER DEPTH TEST", "TELEPORT TO CLUSTER", "SH4DER", "TRIS / VERTS", "START POINT", "DEBUG INFO", "GODMODE"):
            self.assertNotIn(dev, texts)
        for frag in ("ata", "but", "_shielded", "_defensive"):   # a piece of a run or of a tag path (FF_SE "_defensive") is no key
            self.assertNotIn(frag, texts)
        self.assertIn("Body-shaped blue-grey shadows. Next load. Used with permission by John\x1fBrooks.", texts)   # a header's macro joins the run

    def test_blobs(self):   # D2: M the menu, H the HUD (with the level), F FIREFIGHT, O OUTPOST (each only in its mode); the cap is per table
        rows = ls.load()
        of = lambda f: {b for r in rows if r["files"] == [f] for b in ls.blob_of(r)}   # a text of that file alone (a shared one is in each file's tables)
        self.assertEqual(of("src/menu_draw.c"), {"M"})
        self.assertEqual(of("src/hud_game.c"), {"H"})
        self.assertEqual(of("src/firefight_wavehud.h"), {"F"})
        self.assertEqual(of("src/outpost_talk.c"), {"O"})
        self.assertLessEqual({"M", "H"}, of("src/controls.c"))
        by = {r["text"]: ls.blob_of(r) for r in rows}
        self.assertEqual(by["SKULL FOUND"], "H")   # level.c: LH / a /* LANG H */ line
        self.assertEqual(by["WAVE %d OF %d%s"], "F")
        for r in rows:
            if ls.blob_of(r) != "M":
                self.assertIsNone(ls.NOT_TEXT.search(r["text"]), r["text"])   # no path, file name, tag identifier
        for blob, (keys, size) in ls.blob_sizes(rows).items():
            self.assertLessEqual(size * 4 // 3, ls.BLOB_MAX, f"{blob}: {size} B English leaves no room for a longer translation")

    def test_restore_drops_the_markers(self):
        for f in ("src/menu_draw.c", "src/menu.c", "src/level.c", "src/hud_game.c"):
            text = ls.restore(ROOT / f, True)
            self.assertNotIn("LANG DEV", text, f)
            self.assertIsNone(re.search(r"/\*\s*LANG [HB]\s*\*/", text), f)
            self.assertIsNone(re.search(r"\bL[HBA]\(", text), f)

    def test_outpost_table_is_the_menus(self):   # D2b (Lead 2026-11-13): OUTPOST draws on menu pages: its table comes with them, goes with the menu table
        main = (ROOT / "src/main.c").read_text(encoding="utf-8")
        self.assertIn("lang_menu_mode_open(m->page >= PAGE_OUTPOST && m->page <= PAGE_OP_FIELDOPS ? LANG_MODE_OUTPOST : LANG_MODE_CAMPAIGN);", main)
        lang = (ROOT / "src/lang.c").read_text(encoding="utf-8")
        release = lang[lang.index("size_t lang_table_release(void) {"):]
        self.assertIn("lang_menu_mode ? lang_slots[LANG_BLOB_B].owned_size : 0", release[:400])   # freed before every load (menu_buffers)
        self.assertIn("lang_slots[LANG_BLOB_B].keys) return 0;", lang)   # never over a level's own B (the FIREFIGHT pause)
        self.assertIn('"/cd/lang_%s_op.bin"', lang)

    def test_level_tables_off_until_the_hud_draws_the_letters(self):   # O3: PT-BR and RU read in a level only when hud_init made their atlas (tests/test_hud_lang_atlas.py)
        lang = (ROOT / "src/lang.c").read_text(encoding="utf-8")
        self.assertIn("#define LANG_LEVEL_GLYPHS { 0, 1, 1, 1, 1, 1, 1, 1 }", lang)
        self.assertIn("if (lang_now == LANG_EN || !lang_level_glyphs[lang_now] || !lang_hud_ok) return 0;", lang)
        level = (ROOT / "src/level.c").read_text(encoding="utf-8")
        a, b = level.index("    subtitles_level_open();   /* F-SUBTITLES: before the HEAP row"), level.index("struct mallinfo mi=mallinfo();", level.index("    subtitles_level_open();   /* F-SUBTITLES: before the HEAP row"))
        self.assertIn("lang_level_open(mp_mode ? NULL : map_root(), firefight_mode ? LANG_MODE_FIREFIGHT : LANG_MODE_CAMPAIGN)", level[a:b])   # MP: H only (no map, no T)
        u = level.index("static void unload_assets(void) {")
        self.assertIn("lang_level_close();", level[u:level.index("\n}\n", u)])

    def test_language_names(self):   # each in itself, in the codes of the pak in use (convert_fonts LATIN_NAME_GLYPHS / RU_NAME_GLYPHS)
        sys.path.insert(0, str(ROOT / "tools/assets"))
        import convert_fonts as cf
        c = (ROOT / "src/lang.c").read_text(encoding="utf-8")
        latin = "".join(chr(code) for code, _ in cf.LATIN_NAME_GLYPHS)
        to_latin = {ch: chr(code) for code, ch in cf.LATIN_NAME_GLYPHS}
        self.assertEqual("".join(to_latin[ch] for ch in "\u0420\u0423\u0421\u0421\u041a\u0418\u0419"), "\x80\x81\x82\x82\x83\x84\x85")
        self.assertTrue(latin)
        self.assertIn('"\\x80\\x81\\x82\\x82\\x83\\x84\\x85"', c)
        self.assertIn('"\\xD0\\xD3\\xD1\\xD1\\xCA\\xC8\\xC9"', c)
        self.assertEqual("\u0420\u0423\u0421\u0421\u041a\u0418\u0419".encode("cp1251"), b"\xD0\xD3\xD1\xD1\xCA\xC8\xC9")
        self.assertEqual(dict(cf.RU_NAME_GLYPHS)[0x80], "\u00ca")
        self.assertIn('"PORTUGU\\x80" "S"', c)
        text = "".join(r["tr"] for r in json.loads((ROOT / "src/lang_ru.json").read_text(encoding="utf-8"))["strings"])
        self.assertNotIn(b"\x80", text.encode("cp1251"))   # the spare code is spare

    def test_table_only_off_gameplay(self):   # H3: the table never lives in gameplay; a pause page reads it, the close frees it
        lv = (ROOT / "src/level.c").read_text(encoding="utf-8")
        self.assertIn('{ "language table", lang_table_release },', lv)
        sync = lv[lv.index("static void pause_lang_sync(int open) {"):lv.index("static int save_write_ex(int won,int quiet);")]
        self.assertIn("if (!open) lang_table_close();", sync)
        self.assertIn("else if (mw_dossier_loaded) lang_table_open();", sync)
        self.assertIn("if (mp_mode) { pause_lang_sync(open); return; }", sync)
        menu = (ROOT / "src/menu.c").read_text(encoding="utf-8")
        self.assertIn("if (id == SROW_LANGUAGE) return !m->campaign_active && !lang_locked() && (lang_offered & ~(1u << LANG_EN)) != 0;", menu)
        self.assertIn("if (m->campaign_active || lang_locked()) return MENU_SILENT;", menu)   # the row's action refuses too (user order 2026-11-16: no change in a mission)
        self.assertIn("lang_mission(1);", lv)   # after every load (any mode), cleared by unload_assets
        self.assertIn("lang_mission(0);", lv)

    def test_version_footer_mode_word_is_an_argument(self):   # Gouache 2026-11-16: the footer's mode word is a table row ("MP " -> the full mode word); a whole format with the version number is no key
        draw = (ROOT / "src/menu_draw.c").read_text(encoding="utf-8")
        self.assertIn('lang_snprintf(out, size, "%s" VERSION_MP_C " b%s", "MP ", b)', draw)
        self.assertIn('lang_snprintf(out, size, "v" VERSION_C " b%s  %s" VERSION_MP_C, b, "MP ")', draw)
        self.assertEqual(sum(1 for r in ls.load() if r["text"] == "MP "), 1)
        for code, word in (("pt", "MULTIPLAYER "), ("it", "MULTIPLAYER "), ("ru", "MULTIPLAYER "), ("fr", "MULTIJOUEUR "), ("de", "MEHRSPIELER ")):
            rows = json.loads((ROOT / "src" / f"lang_{code}.json").read_text(encoding="utf-8"))["strings"]
            self.assertEqual([r["tr"] for r in rows if r["text"] == "MP "], [word], code)

    def test_two_letter_words(self):   # a value alone (ON, OK, LT) is a text; a format of two letters is not
        rows = {r["text"] for r in ls.load()}
        for t in ("ON", "< ON >", "OFF", "OK", "NO", "LT", "RT"):
            self.assertIn(t, rows)
        self.assertTrue(ls.is_text("ON") and ls.is_text("< ON >"))
        for t in ("%lu", "%dx%d", "< %dx%d >", "#%d  %lu", "s"):
            self.assertFalse(ls.is_text(t), t)

    def test_menu_snprintf_is_lang_snprintf(self):
        for f in ls.FILES:
            self.assertEqual(ls.lt(ROOT / f)[1], 0, f"{f}: python tools/lang_strings.py lt {f}")

    def test_formats_use_the_walked_conversions(self):   # src/lang.c lang_snprintf walks s, d i u x X c (l), f and * only: another one would read the wrong argument
        for f in ls.FILES:
            text = (ROOT / f).read_text(encoding="utf-8")
            for call in re.finditer(r"\blang_snprintf\(", text):
                fmt = re.search(r'"((?:[^"\\]|\\.)*)"', text[call.end():call.end() + 400])
                for conv in ls.CONV.findall(fmt.group(1) if fmt else ""):
                    self.assertRegex(conv, r"^%(%|[-+ #0]*(\d+|\*)?(\.(\d+|\*))?l?[diuxXcsf])$", f"{f}: {conv}")

    def test_restore_round_trip(self):
        text = '#include "a.h"\n#include "lang.h"\nvoid f(char *b) { lang_snprintf(b, 9, "< %s >", LT(x ? "A" : "B")); }\n'
        self.assertEqual(ls.restore_text(text), '#include "a.h"\nvoid f(char *b) { snprintf(b, 9, "< %s >", x ? "A" : "B"); }\n')

    def test_macro_runs(self):
        rows = {r["text"] for r in ls.load()}
        self.assertIn("Set up a match for your network. Alone, it is you and the bots.", rows)   # "..." MP_ALONE_BOTS: one text on screen

    def test_settings_byte(self):
        h = (ROOT / "src/settings.h").read_text(encoding="utf-8")
        self.assertIn("#define SETTINGS_SIZE 370", h)
        self.assertIn("#define SETTINGS_SIZE_LANG 364", h)
        self.assertIn("#define SETTINGS_SIZE_SUBS 365", h)
        self.assertIn("lang_set(menu.language);", (ROOT / "src/main.c").read_text(encoding="utf-8"))   # the saved language at boot


@unittest.skipUnless(compiler(), "no host C compiler")
class HostTests(unittest.TestCase):
    def test_lookup(self):
        cc = compiler()
        rows = [{"text": "BACK", "files": []}, {"text": "BACK", "ctx": "verb", "files": []}, {"text": "< %s >", "files": [], "fmt": True},
                {"text": "30 CAP", "files": []}, {"text": "%u KILLS", "files": [], "fmt": True},
                {"text": "WAVE %d", "files": [], "fmt": True, "blob": "HF"}, {"text": "JUMP", "files": [], "blob": "MH"}]
        tr = {"strings": [{"text": "BACK", "tr": "VOLTAR"}, {"text": "BACK", "ctx": "verb", "tr": "RECUAR"}, {"text": "< %s >", "tr": "<< %s >>"},
                          {"text": "30 CAP", "tr": "LIMITE 30"}, {"text": "%u KILLS", "tr": "%u ABATES"},
                          {"text": "WAVE %d", "tr": "ONDA %d"}, {"text": "JUMP", "tr": "PULAR"}]}
        with tempfile.TemporaryDirectory() as d:
            table = Path(d) / "pt.lang"
            table.write_bytes(ls.bake(rows, tr))
            hud = Path(d) / "pt_hud.lang"
            hud.write_bytes(ls.bake(rows, tr, blob="H"))   # D2: WAVE %d and JUMP only
            exe = Path(d) / "lang_test.exe"
            subprocess.run([cc, "-std=c11", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), str(ROOT / "tests/lang_test.c"), str(ROOT / "src/lang.c"),
                            "-o", str(exe)], check=True, env=env_of(cc))
            run = subprocess.run([str(exe), str(table), str(hud)], capture_output=True, text=True, env=env_of(cc))
            self.assertEqual(run.returncode, 0, run.stdout)
            self.assertIn("lang_test: ok", run.stdout)

    def test_outpost_own_text(self):   # O2 pseudo-locale pair: QUIET -> MINIMO on a menu page, QUIETO on the OUTPOST pages and in its scenes
        cc = compiler()
        rows = [{"text": "QUIET", "files": [], "blob": "MO"}, {"text": "BACK", "files": []}]
        tr = {"strings": [{"text": "QUIET", "tr": "MINIMO"}, {"text": "QUIET", "blob": "O", "tr": "QUIETO"}, {"text": "BACK", "tr": "VOLTAR"}]}
        with tempfile.TemporaryDirectory() as d:
            (Path(d) / "m.lang").write_bytes(ls.bake(rows, tr))
            (Path(d) / "o.lang").write_bytes(ls.bake(rows, tr, blob="O"))
            exe = Path(d) / "lang_o2_test.exe"
            subprocess.run([cc, "-std=c11", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), str(ROOT / "tests/lang_o2_test.c"), "-o", str(exe)],
                           check=True, env=env_of(cc))
            run = subprocess.run([str(exe), str(Path(d) / "m.lang"), str(Path(d) / "o.lang")], capture_output=True, text=True, env=env_of(cc))
            self.assertEqual(run.returncode, 0, run.stdout)
            self.assertIn("lang_o2_test: ok", run.stdout)

    def test_chat_lower_case(self):   # O2: the %I word lower-cased in the language's code page; English A-Z as before
        cc = compiler()
        head = (ROOT / "src/outpost_chat.h").read_text(encoding="utf-8")
        fn = head[head.index("static inline char oct_lower(char ch) {"):]
        fn = fn[:fn.index("\n}\n") + 3]
        main = ('#include <stdio.h>\nstatic int now;\nenum { LANG_EN, LANG_PT_BR, LANG_RU };\nstatic int lang_get(void) { return now; }\n' + fn +
                'int main(void) {\n    int bad = 0;\n    for (int c = 1; c < 256; c++) {\n        const unsigned l = (unsigned char)oct_lower((char)c);\n'
                '        const unsigned en = c >= 65 && c <= 90 ? (unsigned)c + 32u : (c >= 0xC0 && c <= 0xDE && c != 0xD7 ? (unsigned)c + 32u : (unsigned)c);\n'
                '        if (l != en) { printf("latin %02x %02x\\n", c, l); bad = 1; }\n    }\n    now = LANG_RU;\n'
                '    for (int c = 1; c < 256; c++) {\n        const unsigned l = (unsigned char)oct_lower((char)c);\n'
                '        const unsigned ru = c >= 65 && c <= 90 ? (unsigned)c + 32u : c >= 0xC0 && c <= 0xDF ? (unsigned)c + 32u : c == 0xA8 ? 0xB8u : (unsigned)c;\n'
                '        if (l != ru) { printf("cp1251 %02x %02x\\n", c, l); bad = 1; }\n    }\n    puts(bad ? "FAILED" : "ok");\n    return bad;\n}\n')
        with tempfile.TemporaryDirectory() as d:
            src, exe = Path(d) / "oct_lower.c", Path(d) / "oct_lower.exe"
            src.write_text(main, encoding="utf-8")
            subprocess.run([cc, "-std=c11", "-Wall", "-Wextra", "-Werror", str(src), "-o", str(exe)], check=True, env=env_of(cc))
            run = subprocess.run([str(exe)], capture_output=True, text=True, env=env_of(cc))
            self.assertEqual(run.returncode, 0, run.stdout)


def build(cc, src, tmp, main, files, flags, name):
    exe = Path(tmp) / f"{name}.exe"
    subprocess.run([cc, "-std=c11", *flags, "-Wall", "-Wextra", "-Werror", "-I", str(src), "-I", str(ROOT / "third_party/sh4zam/include"), str(ROOT / "tests" / main),
                    *[str(Path(src) / s) for s in files], "-o", str(exe), "-lm"], check=True, env=env_of(cc))
    return exe


def overlap_dump(cc, exe, **extra):
    run = subprocess.run([str(exe), str(PACK)], capture_output=True, env=dict(env_of(cc), MENU_TEXT_DUMP="1", **extra))
    return run.returncode, run.stdout, run.stderr.decode("latin-1")[-2000:]


@unittest.skipUnless(compiler() and PACK.exists(), "needs a host C compiler and assets_build/menu/fonts.pak")
class TablePathTests(unittest.TestCase):
    def test_identity_table_draws_english_and_misses_nothing(self):
        cc = compiler()
        rows = ls.load()
        with tempfile.TemporaryDirectory() as d:
            table = Path(d) / "xx.lang"
            table.write_bytes(ls.bake(rows, identity(rows)))
            for k, flags in enumerate(BUILDS):
                exe = build(cc, ROOT / "src", d, "menu_overlap_test.c", OVERLAP_SRC + ("lang.c",), ["-DMENU_LANG=1", *flags], f"overlap_{k}")
                rc_en, en, err = overlap_dump(cc, exe)
                self.assertEqual(rc_en, 0, err)
                rc_tb, tb, err = overlap_dump(cc, exe, LANG_TABLE=str(table))
                self.assertEqual(rc_tb, 0, err)
                lines = tb.split(b"\n")
                self.assertGreater(sum(l.startswith(b"K ") for l in lines), 1000, "the table answered too few texts")
                misses = sorted({l.decode("latin-1") for l in lines if l.startswith(b"MISS ")})
                self.assertEqual(misses, [], f"build {flags}: drawn without a lookup")
                same = b"\n".join(l for l in lines if not l.startswith((b"K ", b"ASKED ")))
                self.assertGreater(en.count(b"\nT "), 1000, "the dump drew too few texts")
                self.assertEqual(same, en, f"build {flags}: the table's path moved the menu")


    def test_language_rows_lay_out(self):   # patch S: a disc offering PORTUGUES and subtitles: LANGUAGE and SUBTITLES on the hub, no overlap, inside the screen
        cc = compiler()
        with tempfile.TemporaryDirectory() as d:
            for k, flags in enumerate(BUILDS[:2]):
                exe = build(cc, ROOT / "src", d, "menu_overlap_test.c", OVERLAP_SRC + ("lang.c",), ["-DMENU_LANG=1", *flags], f"offer_{k}")
                rc, dump, err = overlap_dump(cc, exe, LANG_OFFER="1")
                self.assertEqual(rc, 0, err)
                hub = [l.rstrip(b"\r") for l in dump.split(b"\n") if l.startswith(b"T ")]
                for text in (b" LANGUAGE", b" SUBTITLES", b" < PORTUGU\xcaS >", b" < ENGLISH >", b" < ON >", b" < OFF >"):
                    self.assertTrue(any(l.endswith(text) for l in hub), text)
                rc, ingame, err = overlap_dump(cc, exe, LANG_OFFER="1", LANG_INGAME="1")   # the pause / in-level SETTINGS: SUBTITLES, no LANGUAGE
                self.assertEqual(rc, 0, err)
                lines = [l.rstrip(b"\r") for l in ingame.split(b"\n") if l.startswith(b"T ")]
                self.assertTrue(any(l.endswith(b" SUBTITLES") for l in lines))
                self.assertFalse(any(l.endswith(b" LANGUAGE") for l in lines))
                rc, plain, err = overlap_dump(cc, exe)   # the same build on an English-only disc: neither row
                self.assertEqual(rc, 0, err)
                lines = [l.rstrip(b"\r") for l in plain.split(b"\n")]
                self.assertFalse(any(l.endswith((b" SUBTITLES", b" LANGUAGE")) for l in lines))


def base_src(tmp, base):
    """src/ of the commit before the hooks, from git (no checkout)."""
    data = subprocess.run(["git", "archive", base, "src"], cwd=ROOT, capture_output=True, check=True).stdout
    with tarfile.open(fileobj=io.BytesIO(data)) as tar:
        tar.extractall(tmp, filter="data")
    return Path(tmp) / "src"


@unittest.skipUnless(os.environ.get("LANG_PROVE_BASE") and compiler() and PACK.exists(), "the per-patch proof: LANG_PROVE_BASE=<the commit before the hooks>")
class EnglishIdentityTests(unittest.TestCase):
    """This tree against the base commit's own src: the menu's every rect, text and glow, and its pixels, must not move a byte."""

    @classmethod
    def setUpClass(cls):
        cls.cc = compiler()
        cls.tmp = tempfile.TemporaryDirectory()
        cls.base = base_src(cls.tmp.name, os.environ["LANG_PROVE_BASE"])
        cls.base_has_lang = (cls.base / "lang.c").exists()

    @classmethod
    def tearDownClass(cls):
        cls.tmp.cleanup()

    def files(self, src, files):
        return files + (("lang.c",) if src == ROOT / "src" or self.base_has_lang else ())

    def test_menu_layout_dump(self):
        for k, flags in enumerate(BUILDS):
            out = []
            for which, src in (("hooked", ROOT / "src"), ("base", self.base)):
                exe = build(self.cc, src, self.tmp.name, "menu_overlap_test.c", self.files(src, OVERLAP_SRC), flags, f"overlap_{which}_{k}")
                rc, dump, err = overlap_dump(self.cc, exe)
                self.assertEqual(rc, 0, err)
                out.append(dump)
            self.assertGreater(out[0].count(b"\nT "), 1000, "the dump drew too few texts")
            self.assertEqual(out[0], out[1], f"build {flags}: English moved (first difference near byte "
                                             f"{next((i for i, (a, b) in enumerate(zip(*out)) if a != b), min(map(len, out)))})")

    def test_menu_pixels(self):
        for theme in (False, True):
            shots = []
            for which, src in (("hooked", ROOT / "src"), ("base", self.base)):
                exe = build(self.cc, src, self.tmp.name, "menu_draw_render.c", self.files(src, RENDER_SRC), [], f"render_{which}")
                d = Path(self.tmp.name) / f"shots_{which}_{int(theme)}"
                d.mkdir()
                env = env_of(self.cc)
                if theme:
                    env["THEME"] = "1"
                run = subprocess.run([str(exe), str(PACK), "-", str(d)], capture_output=True, env=env)
                self.assertEqual(run.returncode, 0, run.stderr.decode("latin-1"))
                shots.append({p.name: p.read_bytes() for p in sorted(d.glob("*.ppm"))})
            self.assertGreaterEqual(len(shots[0]), 24)
            self.assertEqual(sorted(shots[0]), sorted(shots[1]))
            for name in shots[0]:
                self.assertEqual(shots[0][name], shots[1][name], f"theme {int(theme)} {name}: pixels differ")

    def test_hooked_files_put_back_equal_the_base(self):
        for f in ls.FILES:
            if f == "src/menu_widgets.c":
                continue   # the sinks' proxy, wrap and fit wrappers: the dump and the pixels prove it
            old = (self.base.parent / f).read_text(encoding="utf-8").replace("\r\n", "\n").split("\n")
            new = [l for l in ls.restore(ROOT / f, ls.INCLUDE_LINE in old).split("\n")]   # a base past phase 1 (c79888f3) holds menu.c's include
            kept = [l for l in new if not any(h in l for h in HOOK_LINES[:2])]
            hooks = [(a, b) for a, b in zip(kept, old) if a != b]
            self.assertEqual(len(kept), len(old), f"{f}: lines added or removed beyond the hooks")
            for a, b in hooks:   # a phase 1 site of the base (c79888f3: T(STR_x), str_id_t) is a literal again; the dump and pixels prove the text
                if not PHASE1_SITE.search(b):
                    self.assertIn(HOOK_LINES[2], a, f"{f}: more than literals changed:\n{b}\n{a}")


if __name__ == "__main__":
    unittest.main()
