"""F-DOSSIER-SAIRA: dossier_fonts.pak is never resident in gameplay, FEET FIRST loads nothing, every width and draw of a page take one font."""
import json
import os
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SRC = ROOT / "src"
MSYS_GCC = Path("C:/msys64/mingw64/bin/gcc.exe")
MAIN = (SRC / "main.c").read_text(encoding="utf-8", errors="replace")
SINK = (SRC / "menu_sink_frame.c").read_text(encoding="utf-8", errors="replace")
HUD = (SRC / "menu_sink_hud.c").read_text(encoding="utf-8", errors="replace")
DOSSIER_PAK_BYTES = 42542   # H2 Latin-1 (was 23,482 with ASCII + two accents) + H3 the Russian name's six letters + F-LANG-JA the Japanese name's three (Plex JP, +1,754 B): RAM only while a pause page is open
DOSSIER_RU_PAK_BYTES = 41386   # F-LANG-JA +2,394 B for 日本語 in Plex JP (39,120 before) H3: ASCII + the Cyrillic and marks src/lang_ru.json uses + the Ê of PORTUGUÊS (D2: 39,150 before the dev rows left the table)
LEVEL = (SRC / "level.c").read_text(encoding="utf-8", errors="replace")
WIDGETS = (SRC / "menu_widgets.c").read_text(encoding="utf-8", errors="replace")


class Pak(unittest.TestCase):
    def test_real_pak(self):
        cc = shutil.which(os.environ.get("CC", "gcc")) or (str(MSYS_GCC) if MSYS_GCC.exists() else None)
        if not cc:
            self.skipTest("no gcc")
        try:
            sys.path.insert(0, str(ROOT / "tools/assets"))
            import convert_fonts as cf
            import PIL  # noqa: F401
        except ImportError:
            self.skipTest("needs the font tools")
        if not (cf.SAIRA / "OFL.txt").exists():
            self.skipTest("needs third_party/saira-semi-condensed")
        env = dict(os.environ, PATH=str(Path(cc).parent) + os.pathsep + os.environ.get("PATH", ""))
        with tempfile.TemporaryDirectory() as directory:
            pak = Path(directory) / "dossier_fonts.pak"
            cf.write_pak(pak, [cf.build_saira(cf.SAIRA / (name + ".ttf"), size, track) for name, size, track in cf.DOSSIER_FONTS])
            data = pak.read_bytes()
            self.assertEqual(len(data), DOSSIER_PAK_BYTES)   # Gouache's three Saira Medium rows (17 / 14 / 11 px, tracking 1) with Latin-1 (H2): the pak on the disc
            self.assertEqual(struct.unpack_from("<I", data, 4)[0], 3)
            vram = 0
            sizes = []
            for i in range(3):
                off, length = struct.unpack_from("<II", data, 8 + i * 12 + 4)
                w, h = struct.unpack_from("<2H", data, off + 8)
                sizes.append((w, h, length))
                th = 8
                while th < h:
                    th *= 2
                self.assertGreaterEqual(w, th)
                vram += w * th // 2
            self.assertEqual(sizes, [(256, 119, 17760), (256, 94, 14560), (256, 60, 10178)])
            self.assertEqual(vram, 40 * 1024)   # 256 x 128 + 256 x 128 + 256 x 64 at 4 bits: exactly menu_sink_hud.c DOSSIER_VRAM_MAX
            self.assertLessEqual(vram, 40 * 1024)   # menu_sink_hud.c DOSSIER_VRAM_MAX
            for size_row in range(3):   # every Latin-1 code from 0xA1 has a glyph row (H2); 0xA0 (no-break space) and the C1 codes none but the name's 0x80..0x85 (H3)
                off = struct.unpack_from("<I", data, 8 + size_row * 12 + 4)[0]
                mapping = struct.unpack_from("<256H", data, off + 16)
                self.assertTrue(all(mapping[c] != 0xFFFF for c in range(0xA1, 0x100)))
                self.assertTrue(all(mapping[c] == 0xFFFF for c in (0x7F, *range(0x8A, 0xA1))))   # 0x86..0x88 日本語 (F-LANG-JA, rows 17 and 14 px) and 0x89 the Greek name's lambda are the other spare codes
                self.assertTrue(all(mapping[c] != 0xFFFF for c in range(0x80, 0x86)))
            exe = Path(directory) / "t.exe"
            subprocess.run([cc, "-std=c11", "-w", "-I", str(SRC), str(ROOT / "tests/font_dossier_test.c"), str(SRC / "font.c"), "-o", str(exe), "-lm"], check=True, env=env)
            result = subprocess.run([str(exe), str(pak)], capture_output=True, text=True, env=env)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)


    def test_russian_pak(self):
        """H3: dossier_fonts_ru.pak: ASCII, every character the Russian text uses (by CP1251 byte), Exo 2's cap height = Saira's per row, inside the VRAM and RAM caps."""
        cc = shutil.which(os.environ.get("CC", "gcc")) or (str(MSYS_GCC) if MSYS_GCC.exists() else None)
        try:
            sys.path.insert(0, str(ROOT / "tools/assets"))
            import convert_fonts as cf
            import PIL  # noqa: F401
        except ImportError:
            self.skipTest("needs the font tools")
        if not cc or not (cf.SAIRA / "OFL.txt").exists() or not cf.EXO2.exists():
            self.skipTest("needs gcc, third_party/saira-semi-condensed and third_party/exo2")
        self.assertTrue((cf.EXO2.parent / "OFL.txt").exists())
        text = "".join(r["tr"] for r in json.loads(cf.LANG_RU_JSON.read_text(encoding="utf-8"))["strings"])
        blobs = [cf.build_saira(cf.SAIRA / (name + ".ttf"), size, track, cf.ru_codes(i)) for i, (name, size, track) in enumerate(cf.DOSSIER_FONTS)]
        vram = 0
        for blob, (_, size, _) in zip(blobs, cf.DOSSIER_FONTS):
            count, w, h = struct.unpack_from("<3H", blob, 6)
            mapping = struct.unpack_from("<256H", blob, 16)
            th = 8
            while th < h:
                th *= 2
            vram += w * th // 2
            for b in set(text.replace("\x1f", " ").replace("\n", " ").replace("\t", " ").encode("cp1251")) | set(range(32, 127)) | {0x80}:   # MW_HARD_SPACE draws as a space; a HUD row's tab (the match HUD blob, #433) is no dossier glyph
                self.assertNotEqual(mapping[b], 0xFFFF, f"{size} px byte {b:#x}")

            def height(code):
                return struct.unpack_from("<HHBB", blob, 16 + 512 + 10 * mapping[code])[3]
            cyr_cap, cyr_x = height("\u041d".encode("cp1251")[0]), height("\u043e".encode("cp1251")[0])
            self.assertEqual(height(ord("x")), cyr_x, f"{size} px: Exo 2 x-height = Saira's")
            # the hinted em is a whole pixel: at 17 px no Exo 2 size draws Saira's 12 px cap (16 px: 11, 17 px: 13); 17 keeps the x-height (Gouache's call)
            self.assertEqual(height(ord("H")) + (size == 17), cyr_cap, f"{size} px: Exo 2 cap = Saira cap (+1 at 17 px)")
        self.assertLessEqual(vram, 40 * 1024)   # menu_sink_hud.c DOSSIER_VRAM_MAX: the same three atlas sizes
        env = dict(os.environ, PATH=str(Path(cc).parent) + os.pathsep + os.environ.get("PATH", ""))
        with tempfile.TemporaryDirectory() as directory:
            pak = Path(directory) / "dossier_fonts_ru.pak"
            self.assertEqual(cf.write_pak(pak, blobs), DOSSIER_RU_PAK_BYTES)
            self.assertLessEqual(DOSSIER_RU_PAK_BYTES, 48 * 1024)   # DOSSIER_PAK_RAM
            exe = Path(directory) / "t.exe"
            subprocess.run([cc, "-std=c11", "-w", "-I", str(SRC), str(ROOT / "tests/font_dossier_test.c"), str(SRC / "font.c"), "-o", str(exe), "-lm"], check=True, env=env)
            result = subprocess.run([str(exe), str(pak)], capture_output=True, text=True, env=env)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)


class Lifetime(unittest.TestCase):
    def test_english_glyphs_unchanged_by_latin1(self):
        """H2: every glyph the ASCII + e-acute + n-tilde pak drew keeps its metrics (w, h, origin, advance) and its 4 bit pixels; only its atlas place moves."""
        try:
            sys.path.insert(0, str(ROOT / "tools/assets"))
            import convert_fonts as cf
            import PIL  # noqa: F401
        except ImportError:
            self.skipTest("needs the font tools")
        if not (cf.SAIRA / "OFL.txt").exists():
            self.skipTest("needs third_party/saira-semi-condensed")

        def glyphs(blob):
            asc, desc, line, count, w, h, space, kind = struct.unpack_from("<8H", blob)
            mapping = struct.unpack_from("<256H", blob, 16)
            table, atlas = 16 + 512, 16 + 512 + 10 * count   # rows "<HHBBbbBB", 10 B
            out = {}
            for code in range(256):
                if mapping[code] == 0xFFFF:
                    continue
                gx, gy, gw, gh, ox, oy, adv, _ = struct.unpack_from("<HHBBbbBB", blob, table + 10 * mapping[code])
                px = bytes((blob[atlas + (gy + r) * (w // 2) + (gx + c) // 2] >> (4 if (gx + c) & 1 else 0)) & 15 for r in range(gh) for c in range(gw))
                out[code] = (gw, gh, ox, oy, adv, px)
            return (asc, desc, line, space), out

        old_set = cf.SAIRA_LATIN1
        try:
            for name, size, track in cf.DOSSIER_FONTS:
                cf.SAIRA_LATIN1 = (0xE9, 0xF1)
                old_head, old = glyphs(cf.build_saira(cf.SAIRA / (name + ".ttf"), size, track))
                cf.SAIRA_LATIN1 = old_set
                new_head, new = glyphs(cf.build_saira(cf.SAIRA / (name + ".ttf"), size, track))
                self.assertEqual(old_head, new_head, size)
                self.assertEqual(len(old), 97 + 6 + (0 if size == 11 else 3) + 1)   # + the Russian name's letters (H3), 日本語 in the 17 and 14 px rows (F-LANG-JA; not the 11 px row: its atlas stays 64 rows) and the Greek name's lambda
                for code, g in old.items():
                    self.assertEqual(new[code], g, f"{size} px code {code:#x}")
        finally:
            cf.SAIRA_LATIN1 = old_set

    def test_freed_before_a_level(self):
        self.assertLess(MAIN.index("dossier_fonts_free();   /* F-DOSSIER-SAIRA: gameplay resident 0 */"), MAIN.index("release_menu_buffers();   /* F1-F4:"))

    def test_feet_first_loads_nothing(self):
        self.assertIn("if (!want) { dossier_fonts_free(); refused = 0; return; }", MAIN)

    def test_one_font_per_page(self):
        self.assertEqual(SINK.count("menu_page_font(font, &scale_pct)"), 2)
        self.assertEqual(HUD.count("menu_page_font(font, &pct)"), 3)   # the draw, the width and the coverage test (dossier_covers)

    def test_pause_opens_and_closes(self):
        body = LEVEL[LEVEL.index("static int resident_pause(void) {"):]
        self.assertLess(body.index("pause_fonts_sync(1);"), body.index("render();"))
        self.assertIn("pvr_wait_ready();\n    pause_fonts_sync(0);", body)
        for fn in ("static int resident_pause(void) {", "static void resident_help_screen(int index) {"):
            start = LEVEL.index(fn)
            text = LEVEL[LEVEL.index("pause_fonts_sync(1);", start):LEVEL.index("pause_fonts_sync(0);", start)]
            self.assertNotIn("return", text, fn)   # no way out of the modal loop past the close
            self.assertNotIn("goto", text, fn)
        self.assertIn("else if (!want && mw_dossier_loaded) { mw_dossier_loaded = 0; render_drain(); menu_hud_dossier_close(); }", LEVEL)

    def test_refused_keeps_the_hud_fonts_and_the_reserve(self):
        self.assertIn("if (before < (paused ? DOSSIER_PAUSE_MARGIN : DOSSIER_RESERVE) + DOSSIER_VRAM_MAX ||", HUD)   # #201: a pause needs 104 KB, a match the reserve + 32 KB
        self.assertIn("#define DOSSIER_PAUSE_MARGIN (64u * 1024u)", HUD)
        # H2b (Parity): RAM before the pak: pak + upload buffer + the 2 MB gameplay floor, refused = the HUD fonts and one logged line
        self.assertIn("#define DOSSIER_RAM_FLOOR (2048u * 1024u)", HUD)
        self.assertLessEqual(DOSSIER_PAK_BYTES, 48 * 1024)   # DOSSIER_PAK_RAM
        self.assertIn("#define DOSSIER_PAK_RAM (48u * 1024u)", HUD)
        self.assertIn("#define DOSSIER_UPLOAD_RAM (16u * 1024u)", HUD)   # 256 x 128 / 2
        open_fn = HUD[HUD.index("int menu_hud_dossier_open(int paused, const char *pak_path) {"):]
        guard = open_fn.index("if (ram < DOSSIER_PAK_RAM + DOSSIER_UPLOAD_RAM + DOSSIER_RAM_FLOOR) {")
        self.assertLess(guard, open_fn.index("font_dossier_load("))
        self.assertIn("DOSSIER: pause keeps the HUD fonts (RAM %lu KB free, %lu KB needed)", open_fn[guard:open_fn.index("font_dossier_load(")])
        self.assertIn("menu_hud_dossier_open(0, lang_dossier_pak());", LEVEL)   # the match: the game runs
        self.assertIn("DOSSIER: pause fonts freed, VRAM %lu KB free", HUD)   # the boot check: freed equals the open row before
        self.assertIn("if (bytes > DOSSIER_VRAM_MAX - dossier_vram) return -1;", HUD)
        self.assertIn("{ render_drain(); refused = menu_hud_dossier_open(1, pak) != 0; }", LEVEL)
        self.assertIn("#define DOSSIER_RESERVE (448u * 1024u)", HUD)
        self.assertIn("if (mw_dossier_text() && dossier_covers(font, s)) { dossier_text(", HUD)

    def test_palette_bank_is_free(self):
        for name in SRC.iterdir():
            if name.suffix in (".c", ".h") and name.name not in ("scene.c", "menu_sink_hud.c", "level.c", "hud.c", "subtitles.c", "ja_glyphs.c"):   # ja_glyphs.c: F-LANG-JA the glyph pool on bank 29; hud.c: H1 HUD text atlases, 4 bit bank 29 (tests/test_hud_pal4.py); subtitles.c: its font row on the same bank 29
                self.assertNotIn("PVR_TXRFMT_PAL", name.read_text(encoding="utf-8", errors="replace"), name.name)

    def test_dossier_keeps_the_global_palette_format(self):
        self.assertEqual(HUD.count("pvr_set_pal_format"), 1, "only the no-format fallback may set it")
        self.assertIn("PVR_GET(PVR_PALETTE_CFG)", HUD)
        call = [l for l in HUD.splitlines() if "pvr_set_pal_format" in l]
        self.assertTrue(call and call[0].lstrip().startswith("if (") and "!= PVR_PAL_ARGB8888" in call[0] and "!= PVR_PAL_ARGB4444" in call[0], "the call sits only in the non-8888 / non-4444 branch")
        self.assertIn("(n * 17u) << 24 | 0x00ffffffu", HUD)

    def test_a_format_change_rewrites_the_loaded_entries(self):
        # #84: a match holds the pak from its first frame (4444 entries); the sun ramp's 8888 switch came later and every Saira line read alpha 0 to the match's end
        import re
        body = HUD[HUD.index("void menu_hud_dossier_palette(void) {"):]
        body = body[:body.index("\n}\n")]
        self.assertIn("if (!mw_dossier_loaded) return;", body)
        self.assertIn("(n * 17u) << 24 | 0x00ffffffu : n << 12 | 0x0fffu", body)
        opener = HUD[HUD.index("int menu_hud_dossier_open(int paused, const char *pak_path) {"):]
        self.assertIn("mw_dossier_loaded = 1;\n    menu_hud_dossier_palette();", opener[:opener.index("\n}\n")])
        self.assertIn("void menu_hud_dossier_palette(void) {}", HUD)   # MW_DOSSIER_SAIRA 0
        calls = [m.start() for m in re.finditer(r"pvr_set_pal_format\(", LEVEL)]
        self.assertTrue(calls)
        for at in calls:   # every in-level format change, then the dossier entries again (before the next frame draws them)
            self.assertIn("menu_hud_dossier_palette();", LEVEL[at:LEVEL.index("pvr_poly_cxt_txr", at)], LEVEL[at:at + 120])

    def test_dossier_entries_clear_of_sun_ramp(self):
        import re
        dossier = int(re.search(r"#define DOSSIER_PAL_BANK (\d+)", HUD).group(1))
        sun = int((SRC / "sun_glow.h").read_text(encoding="utf-8").split("#define SUN_GLOW_PAL_BANK ")[1].split()[0])
        self.assertTrue(sun * 256 > dossier * 16 + 15 or (sun + 1) * 256 <= dossier * 16, "the pause's 4 bit entries overlap the 8 bit sun ramp")
        self.assertGreaterEqual(sun, 2, "bank 0 is the a10 planet, bank 1 holds the dossier entries")

    def test_needs_the_theme_and_the_pak(self):
        header = (SRC / "menu_widgets.h").read_text(encoding="utf-8", errors="replace")
        self.assertIn("return MW_DOSSIER_SAIRA && (mw_menu_page || MW_MP_SAIRA) && mw_dossier_loaded;", header)   # UI-11: both themes, menu pages; F-MP-SAIRA: a match's names / report (MP ELF only)
        self.assertIn("#else\n#define MW_MP_SAIRA 0", header)   # the campaign: menu pages only

    def test_saira_dormant_under_dossier_v2(self):
        # UI-11 (Gouache 2026-11-04): Saira Medium on both themes, 17 / 14 / 11 px, three atlases in 32,768 B; 0 brings the Halo fonts back
        header = (SRC / "menu_widgets.h").read_text(encoding="utf-8", errors="replace")
        self.assertIn("#define MW_DOSSIER_SAIRA 1", header)
        self.assertIn("const int want = MW_DOSSIER_SAIRA;", MAIN)
        self.assertIn("lang_pause_pak(pause_menu && pause_menu->page == PAGE_PAUSE) : NULL;   /* UI-11: both themes */", LEVEL)
        self.assertIn("#define DOSSIER_ATLASES 3", HUD)
        self.assertIn("#define DOSSIER_VRAM_MAX (40u * 1024u)", HUD)
        self.assertIn("int menu_hud_dossier_open(int paused, const char *pak_path) { (void)paused; (void)pak_path; return -1; }", HUD)

    def test_the_pak_and_its_credit_ship_with_the_flag(self):
        # F-DOSSIER-SAIRA-DISC (Lead 11-03): MW_DOSSIER_SAIRA 0 writes no dossier_fonts.pak, stages none (23,422 B off the disc) and rolls no Saira credit
        sys.path.insert(0, str(ROOT / "tools" / "assets"))
        import convert_fonts as cf
        self.assertTrue(cf.dossier_ships())
        conv = (ROOT / "tools/assets/convert_fonts.py").read_text(encoding="utf-8")
        self.assertIn("    if dossier_ships():\n        print(f\"DOSSIER fonts: {DOSSIER_OUT} ({write_pak(DOSSIER_OUT,", conv)
        stage = (ROOT / "tools/assets/build_map.py").read_text(encoding="utf-8")
        stage = stage[stage.index("def stage_a10_disc("):stage.index("def main(")]
        self.assertIn("skip = RETIRED_MENU_FILES + switched_off + (() if convert_fonts.dossier_ships() else (DOSSIER_FONTS_PAK, convert_fonts.DOSSIER_RU_OUT.name, convert_fonts.DOSSIER_EL_OUT.name, convert_fonts.DOSSIER_JA_OUT.name, convert_fonts.DOSSIER_JA_PAUSE_OUT.name))", stage)   # H3: the Russian pak goes with it
        self.assertIn("f.name not in skip:", stage)
        credits = (SRC / "credits_text.c").read_text(encoding="utf-8")
        self.assertLess(credits.index("#if MW_DOSSIER_SAIRA"), credits.index('H("Typeface"), N("Saira Semi Condensed")'))

    def test_the_image_check_refuses_a_stray_pak(self):
        # Makefile DISC_ASSETS can fall back to assets_build/menu, where an old pak stays: tools/verify_build_inputs.py refuses it at MW_DOSSIER_SAIRA 0
        sys.path.insert(0, str(ROOT / "tools"))
        import verify_build_inputs as vb
        with tempfile.TemporaryDirectory() as directory:
            tmp = Path(directory)
            (tmp / "src").mkdir()
            disc, built = tmp / "disc", tmp / "built"
            disc.mkdir(); built.mkdir()
            for flag, pak, refused in (("0", True, True), ("1", True, False), ("0", False, False), ("1", False, True)):   # the pak exactly when the flag is 1
                (tmp / "src" / "menu_widgets.h").write_text("#define MW_DOSSIER_SAIRA %s   /* test */\n" % flag, encoding="utf-8")
                if pak:
                    (disc / "dossier_fonts.pak").write_bytes(b"DCFT")
                elif (disc / "dossier_fonts.pak").exists():
                    (disc / "dossier_fonts.pak").unlink()   # the test's own temporary file
                bad, _warn = vb.check(disc, built, root=tmp, gallery_only=True)
                self.assertEqual(any("dossier_fonts.pak" in line for line in bad), refused, (flag, pak, bad))


if __name__ == "__main__":
    unittest.main()
