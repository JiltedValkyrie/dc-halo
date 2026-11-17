"""H1 (Lead 2026-11-13, Refs #327): the HUD text atlases (hud.c, Halo's large and small UI fonts from fonts.pak) as PAL4BPP twiddled, 16 KB each instead of
ARGB4444 64 KB: VRAM -96 KB. English must draw what it drew before:

- the quads: text_draw is the function of f8680a27 plus one pal_sync line (its text hashed below), and the cell layout it reads (CELL_*, ATLAS_W / ATLAS_H) is
  pinned, so every quad's count, position, UV and colour is the old one (tests/test_hud_text_dr.py checks the vertex words);
- the texels: make_atlas of f8680a27 (kept below) and the new one run on the real fonts.pak with a mock PVR; every texel, read through the palette, equals the
  old ARGB4444 texel, in both palette formats (ARGB4444 as written; ARGB8888 as the PVR widens a 4444 texel, nibble x 17);
- the palette: bank 29 is written when the format register changes (the sun ramp sets ARGB8888, a scene ARGB4444, HUD text draws under both), and only then.
"""
import hashlib
import os
import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which(os.environ.get("CC", "gcc"))
PAK = ROOT / "assets_build" / "menu" / "fonts.pak"
HUD = (ROOT / "src/hud.c").read_text(encoding="utf-8")
TEXT_DRAW_F8680A27 = "806542549706dc7e98200acfc004fc11fabfa0e3590a8a34f735798f119c363e"   # sha256 of text_draw at f8680a27

OLD = r'''
static int make_atlas_old_(text_atlas_t *out,font_id_t font) {
    if(!font_ready()) return -1;
    uint16_t *pixels=memalign(32,ATLAS_W*ATLAS_H*2);
    if(!pixels) return -1;
    memset(pixels,0,ATLAS_W*ATLAS_H*2);
    for(unsigned k=32;k<128;k++) {
        const unsigned c=k==127?0xF1u:k,cell=k==127?HUD_CELL_NTILDE:k-32;
        uint16_t tile[CELL_W*CELL_H]={0};
        char text[2]={(char)c,0};
        font_draw(font,FONT_ARGB4444,tile,CELL_W,CELL_W,CELL_H,CELL_PAD,CELL_BASE-font_ascent(font),0xffff,text);
        const font_glyph_t *g=font_glyph(font,(unsigned char)c,NULL,NULL);
        out->advance[cell]=g?g->advance:0;
        uint16_t *dst=pixels+(cell/16)*CELL_H*ATLAS_W+(cell%16)*CELL_W;
        for(unsigned row=0;row<CELL_H;row++) memcpy(dst+row*ATLAS_W,tile+row*CELL_W,CELL_W*2);
    }
    pvr_ptr_t atlas=out->atlas=pvr_mem_malloc(ATLAS_W*ATLAS_H*2);
    if(atlas) {
        pvr_txr_load(pixels,atlas,ATLAS_W*ATLAS_H*2);
        pvr_poly_cxt_t ctx;
        pvr_poly_cxt_txr(&ctx,PVR_LIST_TR_POLY,PVR_TXRFMT_ARGB4444|PVR_TXRFMT_NONTWIDDLED,ATLAS_W,ATLAS_H,atlas,PVR_FILTER_BILINEAR);
        ctx.gen.culling=PVR_CULLING_NONE;
        ctx.depth.comparison=PVR_DEPTHCMP_ALWAYS;
        ctx.depth.write=PVR_DEPTHWRITE_DISABLE;
        pvr_poly_compile(&out->header,&ctx);
    }
    free(pixels);
    return atlas?0:-1;
}
'''

PRELUDE = r'''
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "font.h"
#define memalign(a, n) malloc(n)
#define PVR_LIST_TR_POLY 2
#define PVR_TXRFMT_ARGB4444 (2u << 27)
#define PVR_TXRFMT_PAL4BPP (5u << 27)
#define PVR_TXRFMT_TWIDDLED 0u
#define PVR_TXRFMT_NONTWIDDLED (1u << 26)
#define PVR_TXRFMT_4BPP_PAL(x) ((x) << 21)
#define PVR_FILTER_BILINEAR 2
#define PVR_CULLING_NONE 1
#define PVR_DEPTHCMP_ALWAYS 7
#define PVR_DEPTHWRITE_DISABLE 1
#define PVR_TXRLOAD_4BPP 1
#define PVR_PAL_ARGB1555 0u
#define PVR_PAL_ARGB4444 2u
#define PVR_PAL_ARGB8888 3u
#define PVR_PALETTE_CFG 0
typedef void *pvr_ptr_t;
typedef struct { uint32_t w[8]; } pvr_poly_hdr_t;
typedef struct { struct { int culling; } gen; struct { int comparison, write; } depth; uint32_t fmt; } pvr_poly_cxt_t;
typedef struct { pvr_ptr_t atlas; pvr_poly_hdr_t header; uint8_t advance[192]; uint16_t atlas_h; uint8_t cell_h, base; } text_atlas_t;
static uint8_t cell_of[256], wide_of[32], hud_lang;
enum { LANG_EN, LANG_PT_BR, LANG_RU, LANG_FR, LANG_IT, LANG_DE, LANG_JA, LANG_EL };   // lang.h lang_t (hud.c glyph_font names LANG_EL)
static uint32_t reg_cfg, pal[1024], pal_writes, load_flags, load_w, load_h, txr_fmt;
#define PVR_GET(r) (reg_cfg)
static void pvr_set_pal_format(uint32_t f) { reg_cfg = f; }
static void pvr_set_pal_entry(uint32_t i, uint32_t v) { pal[i] = v; pal_writes++; }
static pvr_ptr_t pvr_mem_malloc(size_t n) { return calloc(1, n); }
static void pvr_txr_load(const void *src, pvr_ptr_t dst, size_t n) { memcpy(dst, src, n); }
static void pvr_txr_load_ex(const void *src, pvr_ptr_t dst, uint32_t w, uint32_t h, uint32_t flags) { memcpy(dst, src, w * h / 2); load_w = w; load_h = h; load_flags = flags; }
#define make_atlas_old(o, f) make_atlas_old_(o, f)
static void pvr_poly_cxt_txr(pvr_poly_cxt_t *c, int list, uint32_t fmt, int w, int h, pvr_ptr_t t, int filter) { (void)list; (void)w; (void)h; (void)t; (void)filter; c->fmt = txr_fmt = fmt; }
static void pvr_poly_compile(pvr_poly_hdr_t *h, pvr_poly_cxt_t *c) { (void)h; (void)c; }
'''

MAIN = r'''
static uint32_t widen(uint16_t t) { uint32_t o = 0; for (int s = 0; s < 16; s += 4) o |= (uint32_t)((t >> s & 15u) * 17u) << (2 * s); return o; }
int main(int argc, char **argv) {
    if (argc < 2 || font_load(argv[1])) { printf("no pak\n"); return 2; }
    long texels = 0, bad = 0, bad8 = 0, bad_adv = 0;
    reg_cfg = PVR_PAL_ARGB1555;   /* no format set yet: pal_sync takes ARGB4444 */
    for (int i = 0; i < 2; i++) {
        text_atlas_t a, b; memset(&a, 0, sizeof a); memset(&b, 0, sizeof b);
        hud_lang = LANG_EN; hud_layout();
        if (make_atlas_old(&a, i ? FONT_SMALL : FONT_LARGE) || make_atlas(&b, i)) { printf("atlas failed\n"); return 2; }
        if (load_flags != PVR_TXRLOAD_4BPP || load_w != ATLAS_W || load_h != ATLAS_H) { printf("load %u %u %u\n", load_flags, load_w, load_h); return 2; }
        if (txr_fmt != (PVR_TXRFMT_PAL4BPP | PVR_TXRFMT_4BPP_PAL(HUD_PAL_BANK) | PVR_TXRFMT_TWIDDLED)) { printf("fmt %x\n", txr_fmt); return 2; }
        bad_adv += memcmp(a.advance, b.advance, 96) != 0 || b.atlas_h != ATLAS_H || b.cell_h != CELL_H || b.base != CELL_BASE;
        const uint16_t *old = a.atlas; const uint8_t *idx = b.atlas;
        pal_sync();
        if (reg_cfg != PVR_PAL_ARGB4444) { printf("format %u\n", reg_cfg); return 2; }
        for (unsigned t = 0; t < ATLAS_W * ATLAS_H; t++) {
            const unsigned n = t & 1 ? idx[t >> 1] >> 4 : idx[t >> 1] & 15u;
            texels++; bad += pal[HUD_PAL_BANK * 16 + n] != old[t];
        }
        reg_cfg = PVR_PAL_ARGB8888; pal_sync();   /* the sun ramp's format */
        for (unsigned t = 0; t < ATLAS_W * ATLAS_H; t++) {
            const unsigned n = t & 1 ? idx[t >> 1] >> 4 : idx[t >> 1] & 15u;
            bad8 += pal[HUD_PAL_BANK * 16 + n] != widen(old[t]);
        }
        reg_cfg = PVR_PAL_ARGB4444; pal_sync();
        free(a.atlas); free(b.atlas);
    }
    /* the format switches: written on a change only */
    pal_format = ~0u; reg_cfg = PVR_PAL_ARGB4444; pal_writes = 0;
    pal_sync(); const unsigned first = pal_writes;
    pal_sync(); pal_sync(); const unsigned same = pal_writes - first;
    reg_cfg = PVR_PAL_ARGB8888; pal_sync(); const unsigned to8888 = pal_writes - first - same;
    pal_sync(); const unsigned again = pal_writes - first - same - to8888;
    reg_cfg = PVR_PAL_ARGB4444; pal_sync(); const unsigned to4444 = pal_writes - first - same - to8888 - again;
    printf("texels %ld bad %ld bad8888 %ld advance %ld writes %u %u %u %u %u\n", texels, bad, bad8, bad_adv, first, same, to8888, again, to4444);
    return 0;
}
'''


def piece(start, end_mark="\n}\n"):
    a = HUD.index(start)
    return HUD[a:HUD.index(end_mark, a) + len(end_mark)]


@unittest.skipUnless(CC, "host compiler unavailable")
class HudPal4Tests(unittest.TestCase):
    def test_text_draw_is_the_old_one_plus_the_palette_check(self):
        draw = piece("static void text_draw(int small,")
        line = "    pal_sync();   /* one register read; the 16 entries only after a format change */\n"
        self.assertEqual(draw.count(line), 1)
        lh = "    text=LH(text);   /* D2: the level's language (English: the hook is NULL, the text itself) */\n"   # D2: the level's language, English the text itself
        self.assertEqual(draw.count(lh), 1)
        # O3: the cell map and the per-atlas cell height changed the text (TEXT_DRAW_F8680A27 was its hash); tests/test_hud_text_dr.py proves the English
        # vertex words are f8680a27's (the old function kept there), byte for byte
        self.assertIn("const unsigned cell=cell_at(c),cw=CELL_W*cell_span(c);", draw)
        for define in ("#define CELL_W 16", "#define CELL_H 20", "#define CELL_PAD 1", "#define ATLAS_W 256", "#define ATLAS_H 128", "#define SIZE_BOOST 1.5f"):
            self.assertIn(define, HUD)   # the cells the UVs and the quads come from

    def test_vram_and_bank(self):
        self.assertIn("#define ATLAS_BYTES (ATLAS_W*ATLAS_H/2)", HUD)
        self.assertIn("*bytes=ATLAS_W*fonts[i].atlas_h/2;", HUD)   # the VRAM LEDGER's owner row (O3: the atlas's own height)
        self.assertIn("#define LANG_ATLAS_H 256", HUD)   # O3: the language atlas, 32 KB each
        self.assertIn("#define HUD_PAL_BANK 29", HUD)
        self.assertIn("pal_format=~0u;   /* the next hud_init writes the entries again */", piece("void hud_shutdown(void)"))
        dossier = (ROOT / "src/menu_sink_hud.c").read_text(encoding="utf-8")
        self.assertIn("#define DOSSIER_PAL_BANK 30", dossier)
        sun = (ROOT / "src/sun_glow.h").read_text(encoding="utf-8")
        self.assertIn("#define SUN_GLOW_PAL_BANK 2", sun)   # 8 bit bank 2 = 4 bit banks 32..47

    @unittest.skipUnless(PAK.exists(), "assets_build/menu/fonts.pak missing")
    def test_texels_equal_through_the_palette(self):
        defines = "".join(l + "\n" for l in HUD.splitlines() if re.match(r"#define (CELL_|HUD_CELL_|ATLAS_|HUD_PAL_BANK|LANG_ATLAS_H|LANG_CELL_|CELLS|HUD_NO_CELL)", l))
        new = HUD[HUD.index("static uint32_t pal_format"):HUD.index("\n", HUD.index("static uint32_t pal_format")) + 1]
        new += piece("static void pal_sync(void)") + HUD[HUD.index("static font_id_t glyph_font("):HUD.index("\n", HUD.index("static font_id_t glyph_font(")) + 1]
        new += HUD[HUD.index("static unsigned cell_span("):HUD.index("\n", HUD.index("static unsigned cell_span(")) + 1]
        new += piece("static void hud_layout(void)") + piece("static int make_atlas(")
        with tempfile.TemporaryDirectory() as folder:
            c, exe = Path(folder) / "pal4.c", Path(folder) / "pal4.exe"
            c.write_text(PRELUDE + defines + OLD + new + MAIN)
            build = subprocess.run([CC, "-std=c11", "-O1", "-Wall", "-Werror", "-I", str(ROOT / "src"), str(c), str(ROOT / "src/font.c"), "-o", str(exe)],
                                   capture_output=True, text=True)
            self.assertEqual(build.returncode, 0, build.stderr)
            out = subprocess.run([str(exe), str(PAK)], capture_output=True, text=True, check=True).stdout.strip()
        self.assertEqual(out, "texels 65536 bad 0 bad8888 0 advance 0 writes 16 0 16 0 16", out)


if __name__ == "__main__":
    unittest.main()
