"""F-TORCH-C (#455, her order 2026-11-22: the quadratic highlight, variant C of Cortana's torchwalk demo, in the game; "we will NOT use today's bump map"): level.c's baker (torch_c_lut / torch_c_terms / torch_c_bake)
and the piece's passes (torch_c_cell) are compiled on the host, the PVR stubbed; the maths is checked against the formula the passes stand for, every pin is a mutation that must fail.
Run: python -m unittest tests.test_torch_c"""
import os
from pathlib import Path
import re
import shutil
import sys
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
LEVEL = (ROOT / "src/level.c").read_text(encoding="utf-8")


def function(text, name):
    match = re.search(r"^(?:static )?[\w\s\*]+\b" + re.escape(name) + r"\(.*?^\}", text, re.M | re.S)
    assert match, name
    return match.group()


def block(text, start):
    i = text.index(start)
    return text[i:text.index("\n}\n", i) + 3]


def c_defs(text, keep_list):
    a = text.index("#define TORCH_C_SIDE 64u")
    b = text.index("static int tc_flip;")
    b = text.index(chr(10), b) + 1
    lst = text.index("static const torch_c_list_t torch_c_list[] = {", a)
    end = text.index("};", lst) + 2
    return text[a:end] + text[end:b] if keep_list else text[a:lst] + text[end:b]


def pak_typedef(text):
    a = text.index("typedef struct {\n    uint32_t tag, offset, size;")
    return text[a:text.index("} pak_texture;", a) + len("} pak_texture;")]


def compile_run(src, name="t"):
    cc = shutil.which(os.environ.get("CC", "gcc"))
    if not cc:
        raise unittest.SkipTest("host gcc unavailable")
    with tempfile.TemporaryDirectory() as tmp:
        c, exe = Path(tmp) / (name + ".c"), Path(tmp) / (name + ".exe")
        c.write_text(src, encoding="utf-8")
        incs = ["-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/sh4zam/include"), "-I", str(ROOT / "third_party/sh4der-core/include"), "-I", str(ROOT / "third_party/sh4dow-dc/include"), "-DSH4DOW_COLUMN_MAX=16"]
        build = subprocess.run([cc, "-std=gnu17", "-O1", "-Wall", "-Wno-unused-function", "-Wno-unused-variable", *incs, str(c), "-lm", "-o", str(exe)], capture_output=True, text=True)
        if build.returncode:
            return -1, build.stdout + build.stderr
        run = subprocess.run([str(exe)], capture_output=True, text=True)
        return run.returncode, run.stdout + run.stderr


BAKER = r'''
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <malloc.h>
#include <sh4zam/shz_sh4zam.h>
#define TORCH_BUMP 1
#define LEVEL_HOT
#define TORCH_BUMP_RANGE_WU (5.0f / 3.0f)
#define TORCH_BUMP_RANGE_FADE 0.75f
static void *live[64]; static int live_n;   /* what memalign gave and free has not taken back: the slot array and the load's buffers must all come home */
static void *mal(size_t n) { void *p = malloc(n); live[live_n++] = p; return p; }
static void tfree(void *p) { for (int i = 0; i < live_n; i++) if (live[i] == p) { live[i] = live[--live_n]; break; } free(p); }
#define memalign(a, n) mal(n)
#define free(p) tfree(p)
#define MAP_A10 0
#define MAP_A30 1
#define MAP_A50 2
#define MAP_B30 3
#define MAP_B40 4
#define MAP_C10 5
#define MAP_C20 6
#define MAP_D20 8
#define MAP_D40 9
%(pak)s
#define TEX_FMT_BUMP 3
#define TEX_H(e) ((e)->height ? (e)->height : (e)->side)
typedef struct { int list; uint32_t fmt; int w, h; void *mem; int filter; struct { int culling, fog_type, specular; } gen; struct { int write, comparison; } depth; struct { int env; } txr; struct { int src, dst; } blend; } pvr_poly_cxt_t;
typedef struct { pvr_poly_cxt_t c; } pvr_poly_hdr_t;
typedef void *pvr_ptr_t;
#define PVR_LIST_TR_POLY 2
#define PVR_TXRFMT_PAL8BPP 0x1000u
#define PVR_TXRFMT_8BPP_PAL(b) ((uint32_t)(b))
#define PVR_TXRFMT_TWIDDLED 0x2000u
#define PVR_FILTER_BILINEAR 2
#define PVR_CULLING_NONE 0
#define PVR_FOG_DISABLE 1
#define PVR_SPECULAR_DISABLE 0
#define PVR_DEPTHWRITE_DISABLE 1
#define PVR_DEPTHCMP_GEQUAL 6
#define PVR_TXRENV_MODULATE 1
#define PVR_BLEND_DESTCOLOR 4
#define PVR_BLEND_INVDESTCOLOR 3
#define PVR_BLEND_ONE 1
#define PVR_BLEND_ZERO 0
#define PVR_PAL_ARGB8888 3
static int vram_live, fail_at = -1, vram_calls;
static pvr_ptr_t pvr_mem_malloc(size_t n) { if (fail_at >= 0 && vram_calls++ == fail_at) return NULL; vram_live++; return calloc(1, n); }
static void pvr_mem_free(pvr_ptr_t p) { vram_live--; free(p); }
static void pvr_txr_load(const void *src, pvr_ptr_t dst, size_t n) { memcpy(dst, src, n); }
static uint32_t pal[1024]; static int pal_fmt, dossier_calls;
static void pvr_set_pal_format(int f) { pal_fmt = f; }
static void pvr_set_pal_entry(unsigned i, uint32_t v) { assert(i < 1024); pal[i] = v; }
static void menu_hud_dossier_palette(void) { dossier_calls++; }
static void pvr_poly_cxt_txr(pvr_poly_cxt_t *c, int list, uint32_t fmt, int w, int h, void *mem, int filter) { memset(c, 0, sizeof(*c)); c->list = list; c->fmt = fmt; c->w = w; c->h = h; c->mem = mem; c->filter = filter; }
static void pvr_poly_compile(pvr_poly_hdr_t *h, const pvr_poly_cxt_t *c) { h->c = *c; }
static pak_texture entries[4];
static int loading_textures;
static FILE *pak;
static uint8_t *file_buf;
static int loading_read(FILE *f, long off, void *d, size_t n) { (void)f; memcpy(d, file_buf + off, n); return 1; }
static int read_at(FILE *f, uint32_t off, void *d, size_t n) { (void)f; memcpy(d, file_buf + off, n); return 1; }
%(cdefs)s
%(functions)s
static unsigned twid(unsigned x, unsigned y) { unsigned r = 0; for (unsigned i = 0; i < 8; i++) r |= (((y >> i) & 1u) << (2u * i)) | (((x >> i) & 1u) << (2u * i + 1u)); return r; }
static uint16_t *make(unsigned side, uint16_t (*fn)(unsigned, unsigned)) {
    uint16_t *t = calloc(side * side, 2);
    for (unsigned y = 0; y < side; y++) for (unsigned x = 0; x < side; x++) t[twid(x, y)] = fn(x, y);
    return t;
}
static uint16_t flat(unsigned x, unsigned y) { (void)x; (void)y; return 0xff00u; }                       /* S 255: straight up, R 0 */
static uint16_t halves(unsigned x, unsigned y) { (void)y; return x < 32u ? 0x8000u : 0xff00u; }          /* left half: S 128 (tilted), R 0 (toward +x) */
static uint16_t signs(unsigned x, unsigned y) { (void)y; return x < 32u ? 0x8000u : 0x8080u; }           /* left toward +x, right toward -x (R 128: pi) */
static uint16_t diag(unsigned x, unsigned y) { (void)y; return x < 32u ? 0x8020u : 0xff00u; }            /* left toward the +x +y diagonal (R 32: about 45 degrees) */
static uint16_t diags(unsigned x, unsigned y) { (void)y; return x < 32u ? 0x8020u : 0x8060u; }          /* left NxNy positive, right the other diagonal (R 96: about 135 degrees): NxNy negative */
static uint16_t blockq(unsigned x, unsigned y) { return x < 2u && y < 2u ? 0x8000u : 0xff00u; }        /* a 2 x 2 block tilted: one 64 px texel of a 128 px source */
static int bake(uint16_t *tw, unsigned side, int idx, const torch_c_list_t *l) {
    memset(entries, 0, sizeof(entries));
    entries[1].tag = 146; entries[1].side = (uint16_t)side; entries[1].fmt = TEX_FMT_BUMP; entries[1].size = side * side * 2u; entries[1].offset = 0;
    free(file_buf); file_buf = malloc(entries[1].size + 64); memcpy(file_buf, tw, entries[1].size);
    torch_c_free_all(); torch_c_slots_open(torch_c_list_count(l));
    return torch_c_bake(&entries[1], l, idx);
}
static unsigned texel(const torch_c_slot_t *s, unsigned map, unsigned x, unsigned y) { return ((uint8_t *)s->mem[map])[twid(x, y)]; }
static unsigned near_byte(unsigned got, unsigned want) { return got + 1u >= want && got <= want + 1u; }
int main(void) {
    const torch_c_list_t *a10 = torch_c_list_of(MAP_A10), *c20 = torch_c_list_of(MAP_C20);
    assert(a10 && c20 && !torch_c_list_of(99));
    assert(a10->bank_p == 3 && a10->bank_q == 0 && c20->bank_p == 3 && c20->bank_q == 0);       /* two banks, proven free on these maps */
    assert(torch_c_list_index(a10, 142) == 0 && torch_c_list_index(a10, 146) == 1 && torch_c_list_index(a10, 3276) == 4 && torch_c_list_index(a10, 1770) < 0 && torch_c_list_count(a10) == 5);
    assert(torch_c_list_index(c20, 1776) == 0 && torch_c_list_index(c20, 27) == 1 && torch_c_list_index(c20, 146) < 0 && torch_c_list_index(NULL, 146) < 0 && torch_c_list_count(c20) == 2 && torch_c_list_count(NULL) == 0);
    {   /* the nine campaign maps, each with a list; b40 alone has one palette bank */
        static const unsigned maps[9] = { MAP_A10, MAP_A30, MAP_A50, MAP_B30, MAP_B40, MAP_C10, MAP_C20, MAP_D20, MAP_D40 };
        static const unsigned want_n[9] = { 5, 2, 2, 2, 7, 2, 2, 2, 5 };
        for (unsigned i = 0; i < 9; i++) {
            const torch_c_list_t *l = torch_c_list_of(maps[i]);
            assert(l && torch_c_list_count(l) == want_n[i]);
            if (maps[i] == MAP_B40) assert(l->bank_p == 0 && l->bank_q == TORCH_C_ONE_BANK); else assert(l->bank_p == 3 && l->bank_q == 0);
        }
    }

    /* 1. a flat map: every term is 0, the byte of 0 is 128 in all five maps */
    uint16_t *t = make(64, flat);
    assert(bake(t, 64, 0, a10) == 1);
#define s (&torch_c_slot[0])   /* the slot array is made again by every bake() */
    assert(vram_live == 5);                                         /* five maps of 4 KB: 20 KB a material */
    for (unsigned y = 0; y < 64; y += 7) for (unsigned x = 0; x < 64; x += 5)
        for (unsigned j = 0; j < 5; j++) assert(texel(s, j, x, y) == 128);
    /* 2. half tilted toward +x: Nx^2 and Nx Nz at their largest on the left, the flat on the right; the Ny terms stay at 128 */
    free(t); t = make(64, halves); torch_c_free_all(); assert(vram_live == 0);
    assert(bake(t, 64, 0, a10) == 1);
    assert(texel(s, 0, 3, 9) == 255 && texel(s, 0, 40, 9) == 128);   /* Nx^2: 0.5 + 0.5 v / m */
    assert(texel(s, 3, 3, 9) == 255 && texel(s, 3, 40, 9) == 128);   /* NxNz */
    assert(texel(s, 1, 3, 9) == 128 && texel(s, 2, 3, 9) == 128 && texel(s, 4, 3, 9) == 128);   /* no Ny: Ny^2, NxNy, NyNz */
    {   /* the divisors are the maxima: Nx^2 = sin^2, NxNz = sin cos of 127 * pi / 510 */
        const float a = 127.0f * (1.5707963f / 255.0f), sa = sinf(a), ca = cosf(a);
        assert(fabsf(s->m[0] - sa * sa) < 1e-4f && fabsf(s->m[3] - sa * ca) < 1e-4f && s->m[1] <= 0.0005f);
    }
    /* 3. the minus side: R 128 leans toward -x: NxNz = -m, its byte 0 (v / m = -1) */
    free(t); t = make(64, signs); torch_c_free_all();
    assert(bake(t, 64, 0, a10) == 1);
    assert(texel(s, 3, 3, 9) == 255 && texel(s, 3, 40, 9) == 0);
    assert(texel(s, 0, 3, 9) == 255 && texel(s, 0, 40, 9) == 255);   /* the square does not mind the side */
    /* 4. the diagonal: NxNy and NyNz appear, Ny^2 equals Nx^2's half; the other diagonal turns NxNy to the minus side */
    free(t); t = make(64, diag); torch_c_free_all();
    assert(bake(t, 64, 0, a10) == 1);
    assert(texel(s, 1, 3, 9) == 255 && texel(s, 2, 3, 9) == 255 && texel(s, 4, 3, 9) == 255 && texel(s, 2, 40, 9) == 128);
    free(t); t = make(64, diags); torch_c_free_all();
    assert(bake(t, 64, 0, a10) == 1);
    assert(texel(s, 2, 3, 9) == 255 && texel(s, 2, 40, 9) == 0);
    /* 5. a 128 px map: four texels are one 64 px texel (twiddled neighbours), their products averaged: a block of four tilted is the full value, the rest flat */
    free(t); t = make(128, blockq); torch_c_free_all();
    assert(bake(t, 128, 0, a10) == 1);
    assert(texel(s, 0, 0, 0) == 255 && texel(s, 0, 1, 0) == 128 && texel(s, 0, 0, 1) == 128 && texel(s, 0, 17, 17) == 128);
    {   /* the divisor is the AVERAGE, not the sum: the weights in the passes are scaled by it */
        const float a = 127.0f * (1.5707963f / 255.0f), sa = sinf(a);
        assert(fabsf(s->m[0] - sa * sa) < 1e-4f);
    }
    /* 6. the palettes: P keeps the upper half of the biased value, Q the lower, in the level's format; the dossier's 4 bit entries written again */
    assert(pal_fmt == PVR_PAL_ARGB8888 && dossier_calls >= 1);
    for (unsigned q = 0; q < 256; q++) {
        const unsigned p = q < 128u ? 0u : 2u * q - 255u, n = q < 128u ? 255u - 2u * q : 0u;
        assert((pal[3 * 256 + q] >> 24) == 0xffu && (pal[0 * 256 + q] >> 24) == 0xffu);
        assert(near_byte(pal[3 * 256 + q] & 255u, p) && (pal[3 * 256 + q] & 255u) == ((pal[3 * 256 + q] >> 8) & 255u) && (pal[3 * 256 + q] & 255u) == ((pal[3 * 256 + q] >> 16) & 255u));
        assert(near_byte(pal[0 * 256 + q] & 255u, n) && (pal[0 * 256 + q] & 255u) == ((pal[0 * 256 + q] >> 8) & 255u) && (pal[0 * 256 + q] & 255u) == ((pal[0 * 256 + q] >> 16) & 255u));
    }
    /* 7. the twenty headers: map h / 4, bank P (3) for the + palette and Q (0) for the - palette, dark = bit 0: bilinear, 64 px, MODULATE, bright DESTCOLOR x ONE, dark ZERO x INVDESTCOLOR, no depth write, no mip */
    for (unsigned h = 0; h < TORCH_C_HDRS; h++) {
        const pvr_poly_cxt_t *c = &s->hdr[h].c;
        const unsigned map = h >> 2, bank = (h & 2u) ? 0u : 3u, dark = h & 1u;
        assert(c->mem == s->mem[map] && c->w == 64 && c->h == 64);
        assert(c->fmt == (PVR_TXRFMT_PAL8BPP | PVR_TXRFMT_8BPP_PAL(bank) | PVR_TXRFMT_TWIDDLED));
        assert(c->filter == PVR_FILTER_BILINEAR && c->txr.env == PVR_TXRENV_MODULATE);
        assert(c->blend.src == (dark ? PVR_BLEND_ZERO : PVR_BLEND_DESTCOLOR) && c->blend.dst == (dark ? PVR_BLEND_INVDESTCOLOR : PVR_BLEND_ONE));
        assert(c->depth.write == PVR_DEPTHWRITE_DISABLE && c->depth.comparison == PVR_DEPTHCMP_GEQUAL && c->gen.culling == PVR_CULLING_NONE && c->gen.specular == PVR_SPECULAR_DISABLE);
    }
    /* 8. refusals: too small, not square, mipmapped, not a normal map: nothing allocated; a failed allocation frees what it took */
    torch_c_free_all(); free(t); t = make(64, flat);
    torch_c_slots_open(5);
    memset(entries, 0, sizeof(entries));
    entries[1].tag = 146; entries[1].side = 32; entries[1].fmt = TEX_FMT_BUMP; entries[1].size = 2048; assert(!torch_c_bake(&entries[1], a10, 0));
    entries[1].side = 64; entries[1].height = 32; entries[1].size = 8192; assert(!torch_c_bake(&entries[1], a10, 0));
    entries[1].height = 0; entries[1].flags = 4; assert(!torch_c_bake(&entries[1], a10, 0));
    entries[1].flags = 0; entries[1].fmt = 1; assert(!torch_c_bake(&entries[1], a10, 0));
    entries[1].fmt = TEX_FMT_BUMP; assert(!torch_c_bake(&entries[1], a10, -1) && !torch_c_bake(&entries[1], a10, 5) && !torch_c_bake(&entries[1], NULL, 0));
    assert(vram_live == 0);
    for (int at = 0; at < 5; at++) {
        fail_at = at; vram_calls = 0;
        assert(bake(t, 64, 0, a10) == 0 && vram_live == 0 && !torch_c_slot[0].mem[0] && !torch_c_slot[0].mem[4]);
    }
    fail_at = -1; assert(bake(t, 64, 1, a10) == 1 && vram_live == 5 && torch_c_n == 2);
    torch_c_free_all(); assert(vram_live == 0 && torch_c_n == 0 && torch_c_slot == NULL && torch_c_cap == 0 && live_n == 0);
    /* 9. b40: one palette bank, eight maps (32 KB): the squares v / m, each cross as its + half and its - half; the identity ramp; the - half maps behind the crosses' Q headers */
    {
        const torch_c_list_t *b40 = torch_c_list_of(MAP_B40);
        free(t); t = make(64, flat);
        assert(bake(t, 64, 0, b40) == 1 && vram_live == 8);
        for (unsigned j = 0; j < 8; j++) assert(texel(s, j, 3, 9) == 0 && texel(s, j, 40, 9) == 0);   /* flat: every value is 0 (no bias in this mode) */
        free(t); t = make(64, signs); torch_c_free_all();
        assert(bake(t, 64, 0, b40) == 1);
        assert(texel(s, 0, 3, 9) == 255 && texel(s, 0, 40, 9) == 255);                              /* Nx^2 does not mind the side */
        assert(texel(s, 3, 3, 9) == 255 && texel(s, 6, 3, 9) == 0);                                 /* left, NxNz positive: its + map full, its - map 0 */
        assert(texel(s, 3, 40, 9) == 0 && texel(s, 6, 40, 9) == 255);                               /* right, NxNz negative: the other way round */
        free(t); t = make(64, diags); torch_c_free_all();
        assert(bake(t, 64, 0, b40) == 1);
        assert(texel(s, 2, 3, 9) == 255 && texel(s, 5, 3, 9) == 0 && texel(s, 2, 40, 9) == 0 && texel(s, 5, 40, 9) == 255);   /* NxNy: maps 2 and 5 */
        assert(pal_fmt == PVR_PAL_ARGB8888);
        for (unsigned q = 0; q < 256; q++) assert(pal[0 * 256 + q] == (0xff000000u | q * 0x010101u));
        for (unsigned h = 0; h < TORCH_C_HDRS; h++) {
            const pvr_poly_cxt_t *c = &s->hdr[h].c;
            const unsigned map = h >> 2, neg = (h & 2u) != 0, dark = h & 1u, tex = neg && map >= 2u ? 5u + map - 2u : map;
            assert(c->mem == s->mem[tex] && c->fmt == (PVR_TXRFMT_PAL8BPP | PVR_TXRFMT_8BPP_PAL(0u) | PVR_TXRFMT_TWIDDLED));   /* every header on bank 0 */
            assert(c->blend.src == (dark ? PVR_BLEND_ZERO : PVR_BLEND_DESTCOLOR) && c->blend.dst == (dark ? PVR_BLEND_INVDESTCOLOR : PVR_BLEND_ONE));
        }
        torch_c_free_all(); assert(vram_live == 0);
        free(t); t = make(64, flat);
        for (int at = 0; at < 8; at++) {
            fail_at = at; vram_calls = 0;
            assert(bake(t, 64, 0, b40) == 0 && vram_live == 0 && !torch_c_slot[0].mem[0] && !torch_c_slot[0].mem[7]);
        }
        fail_at = -1;
        torch_c_free_all(); assert(vram_live == 0 && live_n == 0);
    }
    return 0;
}
'''

CELL = r'''
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <sh4zam/shz_sh4zam.h>
#include "bsp_xform.h"
#define LEVEL_HOT
#define TORCH_BUMP 1
#define TORCH_BUMP_RANGE_WU (5.0f / 3.0f)
#define TORCH_BUMP_RANGE_FADE 0.75f
typedef struct { uint32_t w[8]; } pvr_poly_hdr_t;
typedef void *pvr_ptr_t;
static const pvr_poly_hdr_t *cur_hdr;
static void pvr_prim(const void *p, size_t n) { (void)n; cur_hdr = p; }
static float emit_z_scale = 1.0f;
static uint32_t bump_parameters, verts_left = 30000, torch_c_passes;
static shz_vec3_t tc_tan, tc_bit, tc_nrm;
%(cdefs)s
static torch_c_slot_t fx;
static float rec_c[16], rec_z[16]; static unsigned rec_h[16], rec_n, clips;
static void note(const float *a, int clip) {
    clips += (unsigned)clip;
    verts_left = verts_left > 3 ? verts_left - 3 : 0;
    assert(cur_hdr >= fx.hdr && cur_hdr < fx.hdr + TORCH_C_HDRS && rec_n < 16);
    assert(a[5] == a[6] && a[6] == a[7] && a[5] >= 0.0f && a[5] <= 1.0f);
    rec_h[rec_n] = (unsigned)(cur_hdr - fx.hdr); rec_c[rec_n] = a[5]; rec_z[rec_n++] = emit_z_scale;
}
static void emit(const float *a, const float *b, const float *c) { (void)b; (void)c; note(a, 0); }
static void clip_emit(const float *a, const float *b, const float *c) { (void)b; (void)c; note(a, 1); }
%(functions)s
/* g: the texel's value under each of the five maps, as the baker's byte means it: squares N^2 / m (0 .. 1), crosses N N / m (-1 .. 1); a header's palette keeps the positive half (P) or the negative (Q) */
static void terms_of(const float N[3], const float m[5], float g[5]) {
    g[0] = N[0] * N[0] / m[0]; g[1] = N[1] * N[1] / m[1]; g[2] = N[0] * N[1] / m[2]; g[3] = N[0] * N[2] / m[3]; g[4] = N[1] * N[2] / m[4];
}
static float value(const float g[5], unsigned h) { const float x = g[h >> 2]; return (h & 2u) ? fmaxf(0.0f, -x) : fmaxf(0.0f, x); }
static float product(const float N[3], const float m[5]) {   /* what the pass chain does to a frame of 1: x (1 + c V) bright, x (1 - c V) dark, one pass after the other */
    float g[5], f = 1.0f; terms_of(N, m, g);
    for (unsigned j = 0; j < rec_n; j++) f *= (rec_h[j] & 1u) ? 1.0f - rec_c[j] * value(g, rec_h[j]) : 1.0f + rec_c[j] * value(g, rec_h[j]);
    return f;
}
static float sum(const float N[3], const float m[5]) {      /* the same with the passes added instead: the identity the chain approximates */
    float g[5], f = 1.0f; terms_of(N, m, g);
    for (unsigned j = 0; j < rec_n; j++) f += ((rec_h[j] & 1u) ? -1.0f : 1.0f) * rec_c[j] * value(g, rec_h[j]);
    return f;
}
int main(void) {
    static const float Ns[4][3] = { { 0.0f, 0.0f, 1.0f }, { 0.3f, 0.2f, 0.9327f }, { -0.25f, 0.15f, 0.9566f }, { 0.1f, -0.3f, 0.9487f } };
    static const float Hs[6][3] = { { 0.3f, 0.2f, 0.9327f }, { -0.5f, 0.1f, 0.8602f }, { 0.0f, 0.0f, 1.0f }, { 0.6f, -0.5f, 0.6245f }, { -0.2f, -0.7f, 0.6856f }, { 0.8f, 0.3f, 0.5196f } };
    float m[5] = { 0.0001f, 0.0001f, 0.0001f, 0.0001f, 0.0001f };
    for (int k = 0; k < 4; k++) {
        const float *N = Ns[k];
        m[0] = fmaxf(m[0], N[0] * N[0]); m[1] = fmaxf(m[1], N[1] * N[1]); m[2] = fmaxf(m[2], fabsf(N[0] * N[1])); m[3] = fmaxf(m[3], fabsf(N[0] * N[2])); m[4] = fmaxf(m[4], fabsf(N[1] * N[2]));
    }
    memcpy(fx.m, m, sizeof(m)); torch_c_cur = &fx;
    tc_tan = shz_vec3_init(1.0f, 0.0f, 0.0f); tc_bit = shz_vec3_init(0.0f, 1.0f, 0.0f); tc_nrm = shz_vec3_init(0.0f, 0.0f, 1.0f);
    double worst = 0.0, worst_sum = 0.0;
    unsigned most = 0;
    for (int flip = 0; flip < 2; flip++) for (int hi = 0; hi < 6; hi++) {
        tc_flip = flip;
        const float s = 0.8f;
        float r[3][XF_STRIDE];
        memset(r, 0, sizeof(r));
        for (int i = 0; i < 3; i++) { r[i][0] = (float)i; r[i][1] = 1.0f; r[i][2] = 2.0f; r[i][5] = s; }
        verts_left = 30000; torch_c_passes = 0; rec_n = 0;
        torch_c_cell(r, 0, shz_vec3_init(Hs[hi][0], Hs[hi][1], Hs[hi][2]), s);
        assert(rec_n >= 1 && rec_n <= 8 && torch_c_passes == rec_n && verts_left == 30000u - 3u * rec_n);
        if (rec_n > most) most = rec_n;
        for (unsigned j = 1; j < rec_n; j++) assert(rec_z[j] > rec_z[j - 1]);   /* each pass a hair nearer than the one before */
        const float d[3] = { Hs[hi][0], (flip ? 1.0f : -1.0f) * Hs[hi][1], Hs[hi][2] };
        for (int k = 0; k < 4; k++) {
            const float *N = Ns[k];
            const float nh = N[0] * d[0] + N[1] * d[1] + N[2] * d[2];
            const float want = 1.0f + s * TORCH_C_STRENGTH * (nh * nh - d[2] * d[2]);   /* 1 + s S ((N.H)^2 - Hz^2): the demo's C */
            const double es = fabs((double)sum(N, m) - (double)want), ep = fabs((double)product(N, m) - (double)want);
            if (es > worst_sum) worst_sum = es;
            if (ep > worst) worst = ep;
        }
    }
    printf("passes at most %%u, sum error %%.5f, product error %%.4f\n", most, worst_sum, worst);
    assert(worst_sum < 0.008);   /* the passes added up ARE the formula (unit normals): the passes that weigh no byte (TORCH_C_MIN_W) are the only error */
    assert(worst < 0.08);        /* multiplied one after the other (the blend): second order in the terms, 8 bit frame */
    {   /* the flat texel leaves the frame as it was, whatever the light: no term has a value there */
        for (int hi = 0; hi < 6; hi++) {
            tc_flip = 0;
            float r[3][XF_STRIDE]; memset(r, 0, sizeof(r));
            for (int i = 0; i < 3; i++) { r[i][1] = 1.0f; r[i][2] = 2.0f; r[i][5] = 1.0f; }
            rec_n = 0; torch_c_cell(r, 0, shz_vec3_init(Hs[hi][0], Hs[hi][1], Hs[hi][2]), 1.0f);
            assert(fabsf(product(Ns[0], m) - 1.0f) < 1e-6f);
        }
    }
    {   /* no strength, no pass: nothing weighs a byte; a clipped piece clips every pass */
        float r[3][XF_STRIDE]; memset(r, 0, sizeof(r));
        for (int i = 0; i < 3; i++) { r[i][1] = 1.0f; r[i][2] = 2.0f; r[i][5] = 0.001f; }
        rec_n = 0; torch_c_cell(r, 0, shz_vec3_init(0.3f, 0.2f, 0.9327f), 0.001f);
        assert(rec_n == 0);
        for (int i = 0; i < 3; i++) r[i][5] = 0.8f;
        clips = 0; rec_n = 0; torch_c_cell(r, OUT_NEAR, shz_vec3_init(0.3f, 0.2f, 0.9327f), 0.8f);
        assert(clips == rec_n && rec_n >= 1);
        verts_left = 4; rec_n = 0; torch_c_cell(r, 0, shz_vec3_init(0.3f, 0.2f, 0.9327f), 0.8f);   /* the list nearly full: no more passes than the room */
        assert(rec_n == 1);
    }
    return 0;
}
'''


def baker_source(text):
    return BAKER % {"pak": pak_typedef(text), "cdefs": c_defs(text, True),
                    "functions": "\n".join([function(text, "torch_c_list_of"), function(text, "torch_c_list_index"), function(text, "torch_c_list_count"), function(text, "torch_c_free_all"), function(text, "torch_c_slots_open"), function(text, "torch_c_lut"),
                                            function(text, "torch_c_terms"), function(text, "torch_c_bake")])}


def cell_source(text):
    return CELL % {"cdefs": c_defs(text, False), "functions": block(text, "static void __attribute__((noinline)) torch_c_cell(")}


class Baker(unittest.TestCase):
    def test_the_baker_on_the_host(self):
        rc, out = compile_run(baker_source(LEVEL), "baker")
        self.assertEqual(rc, 0, out)


class Cell(unittest.TestCase):
    def test_the_passes_are_the_demos_sum(self):
        rc, out = compile_run(cell_source(LEVEL), "cell")
        self.assertEqual(rc, 0, out)


MUTATIONS_BAKER = [
    ("Q is not the negative half", "shz_saturatef(1.0f - x) * 255.0f + 0.5f", "shz_saturatef(x - 1.0f) * 255.0f + 0.5f"),
    ("P keeps the bias", "shz_saturatef(x - 1.0f) * 255.0f + 0.5f) * 0x010101u);   /* P", "shz_saturatef(x) * 255.0f + 0.5f) * 0x010101u);   /* P"),
    ("the bytes lose their bias", "(shz_saturatef(0.5f + 0.5f * v[j] * k[j]) * 255.0f + 0.5f)", "(shz_saturatef(0.5f * v[j] * k[j]) * 255.0f + 0.5f)"),
    ("the slope byte is not turned (S is stored xor 0xff)", "(float)(k ^ 0xffu) * (1.57079633f", "(float)(k) * (1.57079633f"),
    ("the terms are not divided by their maxima", "k[j] = shz_invf(m[j]);   /* v / m, -1 .. 1 */", "k[j] = 1.0f;"),
    ("NxNz and NyNz swapped", "sum[3] += nx * nz; sum[4] += ny * nz;", "sum[3] += ny * nz; sum[4] += nx * nz;"),
    ("NxNy has the wrong sign", "sum[2] += nx * ny;", "sum[2] -= nx * ny;"),
    ("the neighbours of a 128 px texel are not averaged", "const float inv = shz_invf((float)per);", "const float inv = 1.0f;"),
    ("nearest, not bilinear", "TORCH_C_SIDE, TORCH_C_SIDE, s->mem[tex], PVR_FILTER_BILINEAR", "TORCH_C_SIDE, TORCH_C_SIDE, s->mem[tex], 0"),
    ("the Q headers sit on the P bank", "!one && neg ? lst->bank_q : lst->bank_p", "lst->bank_p"),
    ("one bank: a cross's - half is the + texture", "const unsigned tex = one && neg && map >= 2u ? TORCH_C_MAPS + map - 2u : map;", "const unsigned tex = map;"),
    ("one bank: the - half has the + sign", "shz_saturatef(-v[j] * k[j])", "shz_saturatef(v[j] * k[j])"),
    ("one bank: the ramp is not the identity", "0xff000000u | q * 0x010101u); continue;", "0xff000000u | (255u - q) * 0x010101u); continue;"),
    ("one bank: the squares lose their scale", "g[j * TORCH_C_BYTES + t] = (uint8_t)(shz_saturatef(v[j] * k[j]) * 255.0f + 0.5f);\n                for (unsigned j = 2;", "g[j * TORCH_C_BYTES + t] = (uint8_t)(shz_saturatef(v[j]) * 255.0f + 0.5f);\n                for (unsigned j = 2;"),
    ("a slot array is not freed", "    free(torch_c_slot);\n    torch_c_slot = NULL;", "    torch_c_slot = NULL;"),
    ("the dark passes keep the bright destination", "c.blend.dst = dark ? PVR_BLEND_INVDESTCOLOR : PVR_BLEND_ONE;", "c.blend.dst = PVR_BLEND_ONE;"),
    ("the dark passes keep the bright source", "c.blend.src = dark ? PVR_BLEND_ZERO : PVR_BLEND_DESTCOLOR;", "c.blend.src = PVR_BLEND_DESTCOLOR;"),
    ("a failed allocation leaks", "if (s->mem[j]) { pvr_mem_free(s->mem[j]); s->mem[j] = NULL; }", "if (0) { pvr_mem_free(s->mem[j]); s->mem[j] = NULL; }"),
    ("a mipmapped map is baked", " || (e->flags & 4) ||", " ||"),
    ("the dossier's entries are not written again", "    menu_hud_dossier_palette();             /* as the volume light", "    /* as the volume light"),
]
MUTATIONS_CELL = [
    ("a square's dark is the wrong way round", "/* a square: palette P, dark when negative */\n            w[n] = a; hdr[n++] = (uint8_t)(j * 4u + (t[j] < 0.0f ? 1u : 0u));", "/* a square: palette P, dark when negative */\n            w[n] = a; hdr[n++] = (uint8_t)(j * 4u + (t[j] < 0.0f ? 0u : 1u));"),
    ("a cross's + half is dark the wrong way round", "its - half on Q (dark when positive) */\n            w[n] = a; hdr[n++] = (uint8_t)(j * 4u + (t[j] < 0.0f ? 1u : 0u));", "its - half on Q (dark when positive) */\n            w[n] = a; hdr[n++] = (uint8_t)(j * 4u + (t[j] < 0.0f ? 0u : 1u));"),
    ("a cross's - half is dark the wrong way round", "(t[j] > 0.0f ? 1u : 0u)", "(t[j] > 0.0f ? 0u : 1u)"),
    ("a cross's - half uses the P palette", "j * 4u + 2u +", "j * 4u +"),
    ("the azimuth is not turned", "((tc_flip ^ NM_SLOT_FLIP(s)) ? 1.0f : -1.0f)", "((tc_flip ^ NM_SLOT_FLIP(s)) ? -1.0f : 1.0f)"),
    ("a cross weighs half", "2.0f * TORCH_C_STRENGTH * d0 * d1 * s->m[2]", "TORCH_C_STRENGTH * d0 * d1 * s->m[2]"),
    ("the squares lose the Hz^2", "TORCH_C_STRENGTH * (d0 * d0 - dz) * s->m[0]", "TORCH_C_STRENGTH * (d0 * d0) * s->m[0]"),
    ("a term loses its divisor", "TORCH_C_STRENGTH * (d1 * d1 - dz) * s->m[1]", "TORCH_C_STRENGTH * (d1 * d1 - dz)"),
    ("the passes sit at the same depth", "rung * (1.0f + TORCH_C_Z_STEP * (float)j)", "rung"),
    ("a clipped piece sends its passes unclipped", "if (out & (OUT_NEAR | OUT_GUARD)) clip_emit(r[0], r[1], r[2]); else emit(r[0], r[1], r[2]);", "emit(r[0], r[1], r[2]);"),
    ("the room is not checked", "j < n && verts_left > 3;", "j < n;"),
    ("a pass that weighs no byte is sent", "if (smax * a < TORCH_C_MIN_W) continue;", "if (0) continue;"),
    ("the colour has no weight", "shz_saturatef(sv[i] * w[j])", "shz_saturatef(sv[i])"),
]


class Mutations(unittest.TestCase):
    def run_mutations(self, source, mutations):
        for name, old, new in mutations:
            with self.subTest(name):
                self.assertEqual(1, LEVEL.count(old), "the pin text is not in level.c exactly once: " + name)
                rc, _ = compile_run(source(LEVEL.replace(old, new)), "mut")
                self.assertGreater(rc, 0, "the host test did not catch (a build error is not a catch): " + name)

    def test_baker_mutations_are_caught(self):
        self.run_mutations(baker_source, MUTATIONS_BAKER)

    def test_cell_mutations_are_caught(self):
        self.run_mutations(cell_source, MUTATIONS_CELL)


class Wiring(unittest.TestCase):
    def test_no_old_overlay_left_for_the_torch(self):
        self.assertNotIn("torch_cell_light", LEVEL)
        self.assertNotIn("torch_c_level", LEVEL)
        self.assertNotIn("C_LEVEL_HDR", LEVEL)
        leaf = block(LEVEL, "static void __attribute__((noinline)) torch_cell_leaf(")
        self.assertNotIn("bump_parameters =", leaf)

    def test_bsp_load_bakes_and_uploads_nothing_for_a_torch_layer(self):
        self.assertIn("const int screen = 0;", LEVEL)   # no bump layer takes a texture slot any more (material_detail_texture -1)
        self.assertIn("if (bump_layer && torch_bump_map && material_c_slot && d->tag != DETAIL_NONE) {", LEVEL)
        self.assertIn("torch_c_list_index(c_list, entries[ce].tag)", LEVEL)
        self.assertIn("torch_c_bake(&entries[ce], c_list, ci)", LEVEL)
        self.assertIn("if (c_list) torch_c_slots_open(torch_c_list_count(c_list));", LEVEL)   # the slots exist only while a listed map is loaded
        self.assertIn("const torch_c_list_t *const c_list = torch_bump_map ? torch_c_list_of(map_current()) : NULL;", LEVEL)   # a map not on the list has no slots: no normal pass
        unload = block(LEVEL, "static void unload_bsp(void) {")
        self.assertIn("torch_c_free_all();", unload)
        self.assertIn("free(material_c_slot); material_c_slot = NULL;", unload)

    def test_the_layer_loop_chooses_the_grey_terms(self):
        loop = LEVEL[LEVEL.index("int torch_layer = 0, c_screen = 0;"):LEVEL.index("torch_c_screen = c_screen;")]
        self.assertIn("const int c_slot = torch_layer && material_c_slot ? material_c_slot[c->material * 2u + (unsigned)l] : -1;", loop)
        self.assertIn("if (torch_layer && c_slot < 0) continue;", loop)   # a torch layer without grey terms has no pass: no fallback to the bump unit
        self.assertIn("gpu_texture *t = c_slot >= 0 ? NULL : texture_for(", loop)
        self.assertIn("const pvr_poly_hdr_t *header = c_slot >= 0 ? NULL :", loop)   # the grey passes send their own header a pass
        self.assertIn("if (is_bump && c_slot < 0 && !bump_setup(c)) continue;", loop)   # no chunk frame for a torch layer: torch_tri_frame is per triangle
        self.assertIn("if (header) pvr_prim(header, sizeof(*header));", LEVEL)
        self.assertIn("torch_c_cur = c_slot >= 0 ? &torch_c_slot[c_slot] : NULL;", LEVEL)
        self.assertIn("torch_c_reach = c_screen ? bump_screen_far : torch_bump_reach;", LEVEL)

    def list_rows(self):
        lst = LEVEL[LEVEL.index("static const torch_c_list_t torch_c_list[] = {"):LEVEL.index("\n};", LEVEL.index("static const torch_c_list_t torch_c_list[] = {"))]
        rows = re.findall(r"\{ MAP_(\w+), (\w+), (\w+), \{ ([-\d, ]+) \} \}", lst)
        return {m.lower(): (bp, bq, [int(t) for t in tags.split(",") if int(t) >= 0]) for m, bp, bq, tags in rows}

    def test_the_map_list_is_data_banks_proven(self):
        rows = self.list_rows()
        self.assertEqual(["a10", "a30", "a50", "b30", "b40", "c10", "c20", "d20", "d40"], sorted(rows))
        for m, (p, q, tags) in rows.items():
            self.assertEqual(("0u", "TORCH_C_ONE_BANK") if m == "b40" else ("3u", "0u"), (p, q), m)   # 1: the dossier's and the HUD's 4 bit entries, 2: the sun's ramp, 3: b40 / c40's volume light (b40 has bank 0 alone)
            self.assertEqual(len(tags), len(set(tags)), m)
        self.assertEqual([142, 146, 1577, 2242, 3276], rows["a10"][2])
        self.assertEqual([1776, 27], rows["c20"][2])

    def test_the_list_is_the_bake_list(self):
        """tools/assets/torch_bump.py MAPS and the list name the same normal maps (a10 adds the frozen monitors, 3276): the clean base is only where C lights it. Tags from assets_build/<map>/bitmaps.json where it is staged."""
        import json
        sys.path.insert(0, str(ROOT / "tools" / "assets"))
        import torch_bump
        rows = self.list_rows()
        self.assertEqual(sorted(torch_bump.MAPS), sorted(rows))
        for m, (_, _, tags) in rows.items():
            self.assertEqual(len(torch_bump.MAPS[m]) + (1 if m == "a10" else 0), len(tags), m)
            f = ROOT / "assets_build" / m / "bitmaps.json"
            if not f.is_file():
                continue
            names = {e["tag"]: e["name"].lower() for e in json.loads(f.read_text(encoding="utf-8"))}
            want = {n.lower() for n in torch_bump.MAPS[m]} | ({chr(92).join(["levels", "a10", "bitmaps", "monitors bump"])} if m == "a10" else set())
            self.assertEqual(want, {names[t] for t in tags}, m)

    def test_the_passes_have_no_print_and_the_row_is_once_a_level(self):
        for body in (block(LEVEL, "static void __attribute__((noinline)) torch_c_cell("), function(LEVEL, "torch_c_screen_strength")):
            self.assertNotIn("printf", body)
        frame = function(LEVEL, "torch_muzzle_frame")
        self.assertIn("!(torch_cells_logged & 32)", frame)
        self.assertIn("torch_c_passes = 0;", frame)
        self.assertEqual(2, LEVEL.count('printf("TORCH C: tag %u'))   # the baker's row: a line per normal map at the load (two banks, one bank)

    def test_the_flip_follows_the_frame_and_her_screenshot(self):
        frame = block(LEVEL, "static int torch_tri_frame(")
        self.assertIn("tc_flip = (shz_vec3_dot(shz_vec3_cross(t, b2), n) > 0.0f) ^ NM_AZIMUTH_DOWN;", frame)
        self.assertIn("#define TORCH_C_AZIMUTH_DOWN 1", LEVEL)
        self.assertIn("#define NM_AZIMUTH_DOWN TORCH_C_AZIMUTH_DOWN", LEVEL)   # outside the dev tier the name is the constant (F-NM-DEBUG-ROWS)

    def test_strength_is_the_torchs_or_the_nav_wall_eye_light(self):
        leaf = block(LEVEL, "static void __attribute__((noinline)) torch_cell_leaf(")
        self.assertIn("const float s = torch_c_screen ? torch_c_screen_strength(pt) : torch_bump_strength(pt);", leaf)
        self.assertIn("1.0f - shz_smoothstepf(shz_vec3_magnitude(p), torch_c_reach * TORCH_BUMP_RANGE_FADE, torch_c_reach)", function(LEVEL, "torch_c_screen_strength"))

    def test_off_in_the_default_image(self):
        a = LEVEL.index("#define TORCH_C_SIDE 64u")
        self.assertIn("#if TORCH_BUMP", LEVEL[LEVEL.rindex("#if TORCH_BUMP", 0, a):a])
        self.assertIn("#else\n            const int c_slot = -1;\n#endif", LEVEL)   # without TORCH_BUMP the layer loop has no grey passes


if __name__ == "__main__":
    unittest.main()
