"""PERF #7 (Networking's report 2026-11-06): hud.c text_draw writes each glyph quad straight into the store queues (pvr_dr_target / pvr_dr_commit) instead of four pvr_prim calls of a zeroed vertex struct.

The emitted vertex data must be identical. The function is copied out of src/hud.c (its text) into a host harness with a mock PVR: pvr_prim appends the 32 bytes it is handed, pvr_dr_target hands out a
slot pre-filled with 0xA5 junk (so a word the code forgot to write shows up) and pvr_dr_commit appends that slot. The reference is the pvr_prim version kept below, as it stood before. Random strings
(ASCII, controls, newlines), scale, aspect, hud_scale / hud_scale_x / hud_off, column limits, start positions and colours are compared byte for byte, header packet included."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which(os.environ.get("CC", "gcc"))
HUD = (ROOT / "src/hud.c").read_text()


def text_draw_source():
    start = HUD.index("static void text_draw(int small,")
    ghost = HUD.index("static int ru_gap(unsigned prev,unsigned c)")   # O3: the RU gap and the cell map's lookup, then #159's hidden-chevron helper
    body = HUD[start:HUD.index("\n}\n", start) + 3].replace("    text=LH(text);   /* D2: the level's language (English: the hook is NULL, the text itself) */\n", "")   # D2: LH, English the text itself
    helpers = HUD[ghost:HUD.index("\n", HUD.index("static unsigned ghost_char(unsigned c)")) + 1]
    span = HUD.index("static unsigned cell_span(unsigned c)")
    helpers = HUD[span:HUD.index("\n", span) + 1] + helpers   # O3: a wide RU letter's two cells (never in English)
    return "#define FONT_GHOST_LT '\\x01'\n#define FONT_GHOST_GT '\\x02'\n" + helpers + body


OLD = r'''
static void text_draw_old(int small,float x,float y,const char *text,float scale,unsigned max_columns,uint32_t color) {
    const text_atlas_t *font=&fonts[small];
    if(!font->atlas || !text || !max_columns) return;
    float k=scale*(small?1.0f:SIZE_BOOST),left=x; unsigned column=0;
    pvr_prim(&font->header,sizeof(font->header));
    text_calls++;
    for(;*text && y<480;text++) {
        unsigned c=(unsigned char)*text;
        if(c=='\n' || column==max_columns) { x=left;y+=font_line_height(small?FONT_SMALL:FONT_LARGE)*k;column=0;if(c=='\n') continue; }
        if(c==1u || c==2u) { x+=font->advance[(c==1u?'<':'>')-32]*k;column++;continue; }   /* #159 hidden chevron: advance, no quad */
        unsigned cell;
        if(c==0xF1) cell=HUD_CELL_NTILDE;
        else { if(c<32 || c>126) c='?'; cell=c-32; }
        float u=((cell%16)*CELL_W+.5f)/ATLAS_W,vv=((cell/16)*CELL_H+.5f)/ATLAS_H;
        float du=(CELL_W-1)/(float)ATLAS_W,dv=(CELL_H-1)/(float)ATLAS_H;
        pvr_vertex_t v={0};v.argb=color;v.z=2000;
        float draw_x=320+(x-CELL_PAD*k-320)*aspect;
        float w=CELL_W*k*aspect,h=CELL_H*k;
        float sx=draw_x*hud_scale_x+hud_off,sy=y*hud_scale;w*=hud_scale_x;h*=hud_scale;
        v.flags=PVR_CMD_VERTEX;v.x=sx;v.y=sy;v.u=u;v.v=vv;pvr_prim(&v,sizeof(v));
        v.x=sx+w;v.u=u+du;pvr_prim(&v,sizeof(v));
        v.x=sx;v.y=sy+h;v.u=u;v.v=vv+dv;pvr_prim(&v,sizeof(v));
        v.flags=PVR_CMD_VERTEX_EOL;v.x=sx+w;v.u=u+du;pvr_prim(&v,sizeof(v));
        x+=font->advance[cell]*k;column++;text_chars++;
    }
}
'''

PRELUDE = r'''
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CELL_W 16
#define HUD_CELL_NTILDE 95
#define CELL_H 20
#define CELL_BASE 14
#define HUD_NO_CELL 0xffu
#define LANG_RU 2
#define LANG_EL 7
#define LANG_JA 6
typedef struct { int ox; } jg_entry_t;   /* F-LANG-JA stubs: no ja glyphs in this harness (text_draw's pair branch never runs) */
static int ja_glyphs_ready(void) { return 0; }
static int ja_is_pair(const char *p) { (void)p; return 0; }
static unsigned ja_glyph_id(unsigned char a, unsigned char b) { (void)a; (void)b; return 0; }
static unsigned ja_pair_advance(unsigned char a, unsigned char b) { (void)a; (void)b; return 16; }
static const jg_entry_t *ja_glyph_use(unsigned id, const void **h) { (void)id; (void)h; return 0; }
static float ja_unit(int s, float k) { (void)s; return k; }
static void ja_quad(float x, float y, float u, const jg_entry_t *e, const void *h, uint32_t c, float k) { (void)x; (void)y; (void)u; (void)e; (void)h; (void)c; (void)k; }
#define CELL_PAD 1
#define ATLAS_W 256
#define ATLAS_H 128
#define SIZE_BOOST 1.5f
#define PVR_CMD_VERTEX 0xe0000000u
#define PVR_CMD_VERTEX_EOL 0xf0000000u
#define FONT_SMALL 1
#define FONT_LARGE 0
typedef struct { uint32_t flags; float x, y, z, u, v; uint32_t argb, oargb; } pvr_vertex_t;
typedef struct { uint32_t w[8]; } pvr_poly_hdr_t;
typedef void *pvr_ptr_t;
typedef struct { pvr_ptr_t atlas; pvr_poly_hdr_t header; uint8_t advance[192]; uint16_t atlas_h; uint8_t cell_h, base; } text_atlas_t;   /* O3: hud.c's */
static text_atlas_t fonts[2];
static uint8_t cell_of[256], wide_of[32], hud_lang;   /* O3: English's layout (hud_layout): ASCII c - 32, the n tilde 95, any other byte '?' */
static float aspect = 1, hud_scale = 1, hud_scale_x = 1, hud_off = 0, hud_lift = 0;   /* hud_lift: 0 outside a menu pop-up */
static unsigned text_calls, text_chars;
static void pal_sync(void) {}   /* H1: the palette check (tests/test_hud_pal4.py); no vertex words */
static float font_line_height(int f) { return f ? 17.0f : 23.0f; }
static uint8_t stream[1 << 22]; static size_t used;
static pvr_vertex_t slot;
static void pvr_prim(const void *p, size_t n) { memcpy(stream + used, p, n); used += n; }
static pvr_vertex_t *pvr_dr_target(void) { memset(&slot, 0xA5, sizeof(slot)); return &slot; }
static void pvr_dr_commit(pvr_vertex_t *d) { memcpy(stream + used, d, 32); used += 32; }
'''

MAIN = r'''
static uint32_t state = 99u;
static uint32_t rnd(void) { state = state * 1664525u + 1013904223u; return state >> 8; }
static float frnd(float lo, float hi) { return lo + (hi - lo) * (float)(rnd() & 0xffff) / 65535.0f; }
int main(void) {
    fonts[0].atlas = fonts[1].atlas = (pvr_ptr_t)1;
    memset(cell_of, HUD_NO_CELL, sizeof cell_of);
    for (unsigned c = 32; c < 127; c++) cell_of[c] = (uint8_t)(c - 32);
    cell_of[0xF1] = HUD_CELL_NTILDE;
    for (int f = 0; f < 2; f++) { fonts[f].atlas_h = ATLAS_H; fonts[f].cell_h = CELL_H; fonts[f].base = CELL_BASE; }
    for (int f = 0; f < 2; f++) { for (int i = 0; i < 8; i++) fonts[f].header.w[i] = 0x1000u * (f + 1) + i; for (int i = 0; i < 95; i++) fonts[f].advance[i] = 3 + (i * 7 + f) % 14; }
    long runs = 0, bad = 0, quads = 0;
    for (int run = 0; run < 3000; run++) {
        char text[96]; unsigned len = rnd() % 80;
        for (unsigned i = 0; i < len; i++) { const unsigned r = rnd() % 20; text[i] = r == 0 ? '\n' : r == 1 ? (char)(rnd() % 256) : (char)(32 + rnd() % 95); }
        text[len] = 0;
        aspect = frnd(0.6f, 1.2f); hud_scale = frnd(0.4f, 1.6f); hud_scale_x = frnd(0.4f, 1.6f); hud_off = frnd(-40, 80);
        const int small = rnd() & 1; const float x = frnd(-20, 620), y = frnd(-30, 480), scale = frnd(0.3f, 3.0f);
        const unsigned cols = rnd() % 7 == 0 ? 1 + rnd() % 6 : 100; const uint32_t color = rnd() * 2654435761u;
        used = 0; text_draw_old(small, x, y, text, scale, cols, color); const size_t a = used; static uint8_t ref[1 << 22]; memcpy(ref, stream, a);
        used = 0; text_new(small, x, y, text, scale, cols, color);
        quads += (long)(a / 32);
        runs++; if (used != a || memcmp(ref, stream, a)) bad++;
    }
    printf("runs %ld quad_words %ld bad %ld\n", runs, quads, bad);
    return bad != 0;
}
'''


@unittest.skipUnless(CC, "host compiler unavailable")
class HudTextDrTests(unittest.TestCase):
    def test_vertex_stream_identical(self):
        new = text_draw_source().replace("text_draw(", "text_new(", 1)
        self.assertIn("pvr_dr_target()", new)
        self.assertNotIn("pvr_prim(&v", new)
        with tempfile.TemporaryDirectory() as folder:
            c = Path(folder) / "text.c"
            exe = Path(folder) / "text.exe"
            c.write_text(PRELUDE + OLD + new + MAIN)
            # -ffast-math -ffp-contract=fast as the Dreamcast build, so the folded arithmetic is the one the target compiles
            build = subprocess.run([CC, "-std=gnu17", "-O2", "-ffast-math", "-ffp-contract=off", "-Wall", "-Wextra", "-Werror", "-Wno-unused-function", str(c), "-o", str(exe)], capture_output=True, text=True)
            self.assertEqual(build.returncode, 0, build.stderr)
            run = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
            self.assertIn("bad 0", run.stdout)
            self.assertNotIn("quad_words 0 ", run.stdout)

    def test_header_still_goes_through_pvr_prim(self):
        body = text_draw_source()
        self.assertIn("pvr_prim(&font->header,sizeof(font->header));", body)
        self.assertEqual(body.count("pvr_dr_target()"), 4)
        self.assertEqual(body.count("pvr_dr_commit(d)"), 4)
        self.assertEqual(body.count("d->oargb=0;"), 4)
        self.assertEqual(body.count("d->flags=PVR_CMD_VERTEX;"), 3)
        self.assertEqual(body.count("d->flags=PVR_CMD_VERTEX_EOL;"), 1)


if __name__ == "__main__":
    unittest.main()
