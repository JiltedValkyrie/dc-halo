"""O3 (Lead 2026-11-13, Gouache the look, Refs #327): the HUD atlas in the player's language (src/hud.c hud_layout / make_atlas, the RU letters pak from
tools/assets/convert_fonts.py hud_ru).

- PT-BR: ASCII + Halo's own Latin-1 0xA0-0xFF (191 cells of 192); RU: ASCII + the 69 bytes of hud_fonts_ru.pak (Exo 2 А-я, Ё ё, « », the em dash).
- Every letter the language's HUD text uses (the H, T, F, O rows of src/lang_<code>.json) has a cell; nothing is clipped: each cell's ink equals the
  glyph drawn on an open canvas; the ASCII cells are the same in both languages.
- The pak: two rows (LARGE Exo 2 700 em 17, SMALL 600 em 13), Н's cap 12 / 10 px (Halo's H 13 / 10), CP1251 bytes.
- English: tests/test_hud_text_dr.py and test_hud_pal4.py prove the English quads and texels are the old ones.
Host build, the real fonts.pak; nothing on the disc."""
import json
import os
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which(os.environ.get("CC", "gcc"))
PAK = ROOT / "assets_build" / "menu" / "fonts.pak"
HUD = (ROOT / "src/hud.c").read_text(encoding="utf-8")
sys.path.insert(0, str(ROOT / "tools"))
sys.path.insert(0, str(ROOT / "tools" / "assets"))


def piece(start, end_mark="\n}\n"):
    a = HUD.index(start)
    return HUD[a:HUD.index(end_mark, a) + len(end_mark)]


def line(start):
    a = HUD.index(start)
    return HUD[a:HUD.index("\n", a) + 1]


PRELUDE = r'''
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "font.h"
#define memalign(a, n) malloc(n)
#define PVR_LIST_TR_POLY 2
#define PVR_TXRFMT_PAL4BPP (5u << 27)
#define PVR_TXRFMT_TWIDDLED 0u
#define PVR_TXRFMT_4BPP_PAL(x) ((x) << 21)
#define PVR_FILTER_BILINEAR 2
#define PVR_CULLING_NONE 1
#define PVR_DEPTHCMP_ALWAYS 7
#define PVR_DEPTHWRITE_DISABLE 1
#define PVR_TXRLOAD_4BPP 1
typedef void *pvr_ptr_t;
typedef struct { uint32_t w[8]; } pvr_poly_hdr_t;
typedef struct { struct { int culling; } gen; struct { int comparison, write; } depth; } pvr_poly_cxt_t;
enum { LANG_EN, LANG_PT_BR, LANG_RU, LANG_FR, LANG_IT, LANG_DE, LANG_JA, LANG_EL };
static pvr_ptr_t pvr_mem_malloc(size_t n) { return calloc(1, n); }
static void pvr_txr_load_ex(const void *src, pvr_ptr_t dst, uint32_t w, uint32_t h, uint32_t flags) { (void)flags; memcpy(dst, src, w * h / 2); }
static void pvr_poly_cxt_txr(pvr_poly_cxt_t *c, int list, uint32_t fmt, int w, int h, pvr_ptr_t t, int filter) { (void)c; (void)list; (void)fmt; (void)w; (void)h; (void)t; (void)filter; }
static void pvr_poly_compile(pvr_poly_hdr_t *h, pvr_poly_cxt_t *c) { (void)h; (void)c; }
'''

MAIN = r'''
static unsigned nib(const uint8_t *a, unsigned x, unsigned y, unsigned h) { (void)h; const unsigned i = y * ATLAS_W + x; return i & 1 ? a[i >> 1] >> 4 : a[i >> 1] & 15u; }
int main(int argc, char **argv) {
    if (argc < 4 || font_load(argv[1])) { printf("no pak\n"); return 2; }
    hud_lang = (uint8_t)atoi(argv[3]);
    if (hud_lang == LANG_RU && font_hud_ru_load(argv[2])) { printf("no ru pak\n"); return 2; }
    hud_layout();
    unsigned cells = 0;
    for (unsigned c = 0; c < 256; c++) if (cell_of[c] != HUD_NO_CELL) cells++;
    printf("cells %u\n", cells);
    for (int i = 0; i < 2; i++) {
        text_atlas_t a; memset(&a, 0, sizeof a);
        if (make_atlas(&a, i)) { printf("atlas failed\n"); return 2; }
        printf("atlas %d h %u cell %u base %u\n", i, a.atlas_h, a.cell_h, a.base);
        long clipped = 0, empty = 0;
        for (unsigned c = 33; c < 256; c++) {
            const unsigned cell = cell_of[c];
            if (cell == HUD_NO_CELL || c == 0xA0 || c == 0xAD) continue;   /* the no-break space and the soft hyphen draw no ink */
            static uint16_t open_[64 * 64];
            memset(open_, 0, sizeof open_);
            const font_id_t f = glyph_font(i, c);
            char t[2] = { (char)c, 0 };
            font_draw(f, FONT_ARGB4444, open_, 64, 64, 64, 24, 24, 0xffff, t);
            long want = 0, got = 0;
            for (unsigned p = 0; p < 64 * 64; p++) want += open_[p] >> 12;
            for (unsigned y = 0; y < a.cell_h; y++) for (unsigned x = 0; x < CELL_W * cell_span(c); x++) got += nib(a.atlas, (cell % 16) * CELL_W + x, (cell / 16) * a.cell_h + y, a.atlas_h);
            if (!want) empty++;
            if (got != want) { clipped++; printf("clipped %d %02x %ld of %ld\n", i, c, got, want); }
        }
        printf("font %d clipped %ld empty %ld\n", i, clipped, empty);
        if (i == 0) for (unsigned c = 32; c < 127; c++) printf("%u ", a.advance[cell_of[c]]);
        if (i == 0) printf("\nadv\n");
        free(a.atlas);
    }
    for (unsigned c = 0; c < 256; c++) if (cell_of[c] != HUD_NO_CELL) printf("%02x ", c);
    printf("\nend\n");
    return 0;
}
'''


def hud_letters(code):
    """The non-ASCII characters the HUD draws in this language: the H, T, F, O rows of its table."""
    import lang_strings as ls
    en = {(r["text"], r.get("ctx")): r for r in ls.load_all()}
    used = set()
    for r in json.loads((ROOT / "src" / f"lang_{code}.json").read_text(encoding="utf-8"))["strings"]:
        if set(ls.blob_of(en[(r["text"], r.get("ctx"))])) & set("HTFO"):
            used |= {ch for ch in r["tr"] if ord(ch) > 126}
    return used


HALO_CLIPS = {0x25, 0x5B, 0x60, 0x6A, 0x74}   # % [ ` j t: Halo LARGE's ink past its 16 px cell, in English's atlas too (the cells are English's)


@unittest.skipUnless(CC and PAK.exists(), "needs a host compiler and assets_build/menu/fonts.pak")
class LanguageAtlasTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        import convert_fonts as cf
        cls.cf = cf
        cls.tmp = tempfile.TemporaryDirectory()
        d = Path(cls.tmp.name)
        cls.ru_pak = d / "hud_fonts_ru.pak"
        cf.write_pak(cls.ru_pak, cf.hud_ru())
        defines = "".join(l + "\n" for l in HUD.splitlines() if l.startswith(("#define CELL_", "#define HUD_CELL_", "#define ATLAS_", "#define HUD_PAL_BANK",
                                                                                  "#define LANG_ATLAS_H", "#define LANG_CELL_", "#define CELLS", "#define HUD_NO_CELL")))
        code = (defines + line("typedef struct { pvr_ptr_t atlas;") + line("static uint8_t cell_of[256];") + line("static uint8_t wide_of[32];") + line("static uint8_t hud_lang;")
                + line("static font_id_t glyph_font(") + line("static unsigned cell_span(") + piece("static void hud_layout(void)") + piece("static int make_atlas("))
        c, cls.exe = d / "atlas.c", d / "atlas.exe"
        c.write_text(PRELUDE + code + MAIN, encoding="utf-8")
        build = subprocess.run([CC, "-std=c11", "-O1", "-Wall", "-Werror", "-I", str(ROOT / "src"), str(c), str(ROOT / "src/font.c"), "-o", str(cls.exe)],
                               capture_output=True, text=True)
        assert build.returncode == 0, build.stderr

    @classmethod
    def tearDownClass(cls):
        cls.tmp.cleanup()

    def run_lang(self, lang):
        out = subprocess.run([str(self.exe), str(PAK), str(self.ru_pak), str(lang)], capture_output=True, text=True)
        self.assertEqual(out.returncode, 0, out.stdout)
        return out.stdout

    def clipped(self, out):
        return {int(l.split()[2], 16) for l in out.splitlines() if l.startswith("clipped ")}

    def cells(self, out):
        return {int(x, 16) for x in out.split("\nend")[0].splitlines()[-1].split()}   # the line before "end": every byte with a cell

    def test_portuguese(self):
        out = self.run_lang(1)
        self.assertIn("cells 191\n", out)
        self.assertIn("atlas 0 h 256 cell 21 base 17", out)
        clipped = self.clipped(out)
        self.assertLessEqual(clipped, HALO_CLIPS | {0xAF, 0xB4, 0xB8, 0xC6})   # Halo's own (English the same); ¯ ´ ¸ Æ: no PT text has them
        self.assertFalse(clipped & {ch.encode("latin-1")[0] for ch in hud_letters("pt")})
        have = self.cells(out)
        for ch in hud_letters("pt"):
            self.assertIn(ch.encode("latin-1")[0], have, ch)

    def test_russian(self):
        out = self.run_lang(2)
        self.assertIn(f"cells {95 + len(self.cf.HUD_RU_CODES)}\n", out)
        self.assertLessEqual(self.clipped(out), HALO_CLIPS)   # every Cyrillic glyph whole (a wide LARGE letter takes two cells)
        have = self.cells(out)
        for ch in hud_letters("ru"):
            self.assertIn(ch.encode("cp1251")[0], have, ch)
        self.assertEqual(out.split("cells")[0], "")
        pt = self.run_lang(1)
        self.assertEqual(out.split("\nadv")[0].split("\n")[-1], pt.split("\nadv")[0].split("\n")[-1])   # the ASCII advances: Halo's in both

    def test_the_pak(self):
        cf = self.cf
        rows = cf.hud_ru()
        self.assertEqual(len(rows), 2)
        self.assertEqual(cf.HUD_RU, ((700, 17), (600, 13)))   # Gouache 2026-11-13: the strips she approved
        self.assertEqual(len(cf.HUD_RU_CODES), 69)
        self.assertEqual({bytes([c]).decode("cp1251") for c in cf.HUD_RU_CODES},
                         {chr(c) for c in range(0x410, 0x450)} | set("Ёё«»—"))
        self.assertIn(cf.HUD_RU_OUT, cf.outputs())
        self.assertLess(self.ru_pak.stat().st_size, 20 * 1024)
        self.assertIn('"hud_fonts_ru.pak"', (ROOT / "tools/disc_sort.py").read_text(encoding="utf-8"))


class RuntimePins(unittest.TestCase):
    def test_init_and_gate(self):
        init = piece("int hud_init(void)")
        self.assertIn("lang_hud_glyphs(on);", init)
        lang_atl = piece("static int hud_lang_atlases(int lang)")
        for want in ("pvr_mem_available()<2*bytes+HUD_LANG_VRAM_RESERVE", "lang_free_ram()<HUD_LANG_RAM+LANG_RAM_FLOOR", 'font_hud_ru_load("/cd/hud_fonts_ru.pak")',
                     "font_hud_ru_free();", "VRAM LEDGER: hud language atlas", "English text this level"):
            self.assertIn(want, lang_atl)
        self.assertIn("lang_hud_glyphs(0);", piece("void hud_shutdown(void)"))
        lang = (ROOT / "src/lang.c").read_text(encoding="utf-8")
        self.assertIn("#define LANG_LEVEL_GLYPHS { 0, 1, 1, 1, 1, 1, 1, 1 }", lang)
        self.assertIn("|| !lang_hud_ok) return 0;", lang)
        level = (ROOT / "src/level.c").read_text(encoding="utf-8")
        self.assertLess(level.index("    hud_init();", level.index("int level_outpost_intro(")), level.index("lang_level_open(NULL", level.index("int level_outpost_intro(")))
        self.assertLess(level.index("    hud_init();\n    if (resident_fallback_note)"), level.index("lang_level_open(mp_mode ? NULL : map_root()"))


if __name__ == "__main__":
    unittest.main()
