"""F-BITMAP-HDR-LAZY safety net (#35, Junior): src/level.c's six pvr_poly_hdr_t per bitmaps.pak entry (gpu_texture op / tr / add / add_full / detail_mul2 / detail_mul)
may move into a lazily filled slab; this host test pins the header BYTES today's code produces, so the refactor must reproduce them byte for byte.

HOW: the test slices the real level.c functions (gpu_texture + pak_texture typedefs, pvr_format, make_headers, texture_for_scope / texture_for, level_hud_texture,
fit_shrink_one, vram_free_now, prim_world, multiply_header, and the `if (!keep) {...}` release statements of trim_scene_textures) into one C file, adds the REAL KOS pvr_poly_cxt_txr
and pvr_poly_compile (sliced from third_party/KallistiOS pvr_prim.c, so the bytes are the Dreamcast's own header words) and small stubs (VRAM allocator, upload_texture), compiles it with the
host gcc and diffs its output against tests/texture_headers_golden.txt (generated from the code BEFORE the refactor; regenerate with `python tests/test_texture_headers.py --write`).
The texture address in mode3 is masked in the hash (a re-upload gets another address) and checked separately against the row's `mem`.

WHAT IS COVERED (Senior's hazards, Lead 2026-11-07): (A) make_headers for every fmt x flags x side x height combination; (B) the per-frame consumers (prim_world with fog / shadow / gallery
state, multiply_header, the detail pair): they copy, they must never rewrite the stored header (F78/F82 texanim and device rows draw through them); (C) texture_for_scope at a load (texcap on and
off) and level_hud_texture; (D) fit_shrink_one until nothing is left; (E) the trim release (free + row reset), a release must not leak the old headers into the next texture; (F) the VRAM-full
failure: texture_for returns NULL, no upload retry while the pool stays full, the retry once VRAM is free, and the headers of a failed or never uploaded row read as ZERO bytes (hazard 2: today
the row is calloc'd; after the refactor GPU_TEXTURE_HDR must hand out a zeroed header for an unassigned row, never NULL); (G) the a10 F78 / F82 display bitmaps (assets_build/a10/bitmaps.pak,
skipped when absent) through make_headers and texture_for.

CONTRACT FOR THE REFACTOR: define `GPU_TEXTURE_HDR(t, f)` (-> const pvr_poly_hdr_t *, f = op / tr / add / add_full / detail_mul2 / detail_mul) next to gpu_texture; anything the slicer needs that
moves out of the sliced functions goes between `/* TEXHDR-BEGIN */` and `/* TEXHDR-END */` in level.c (this test inserts that block after the gpu_texture typedef). The a10 display lock
(tests/test_a10_displays_locked.py) also pins the text span from pvr_poly_cxt_txr to `pvr_poly_compile(&t->detail_mul2, &c)`: keep the local pointer in make_headers named `t`.
NOT COVERED (no host symbol; the refactor must handle them): (1) a slot recycled while a pointer to the old header is held: never free a slot mid-level; (4) rows realloc'd by the H2 arena
(h2_arena_textures_prepare): hold indices, not row pointers, across a load; (5) cinema scene start uploads (make_headers there too); (6) slab reset on level free (12 KB a 64-slot chunk a map)."""
import hashlib
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LEVEL = Path(os.environ.get("TEXHDR_LEVEL_C") or ROOT / "src/level.c")   # TEXHDR_LEVEL_C: a modified copy, to prove the test notices a header change
KOS_PRIM = ROOT / "third_party/KallistiOS/kernel/arch/dreamcast/hardware/pvr/pvr_prim.c"
GOLDEN = ROOT / "tests/texture_headers_golden.txt"
GOLDEN_A10 = ROOT / "tests/texture_headers_a10_golden.txt"
A10_PAK = ROOT / "assets_build/a10/bitmaps.pak"
A10_TAGS = (3275, 3277, 3276, 143, 1706, 1708, 1721)   # F82: monitors base / glow (RED mask 0xA0) / bump / pillar cube; F78: the command display's bitmaps (tests/a10_displays_locked_data.py)


def brace_slice(text, signature):
    start = text.index(signature)
    depth, i = 0, text.index("{", start)
    while True:
        depth += {"{": 1, "}": -1}.get(text[i], 0)
        i += 1
        if depth == 0:
            return text[start:i]


def define_line(text, name):
    m = re.search(r"^#define " + name + r"\b.*$", text, re.M)
    if not m:
        raise AssertionError("level.c has no #define " + name)
    return m.group(0)


DRIVER = r'''
#define dcache_alloc_line_with_value(d, v) (((pvr_poly_hdr_t *)(d))->cmd = (v))
#define assert_msg(c, m) ((void)0)
#define dce_memcpy memcpy   /* dce_mem.h: SH4ZAM on the console, libc on the host */
#define dce_memmove memmove
#define dce_memset memset
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>
#include <dc/pvr.h>
#include <kos/regfield.h>
@@KOS@@
#include "texcap.h"

@@DEFINES@@
@@PAKTEX@@
#ifndef DCE_MULTIPLAYER
#define DCE_MULTIPLAYER 0
#endif
#include "tex_dedup.h"   /* upload once (5db13719): gpu_texture carries a tex_share_t */
@@GPUTEX@@
@@BLOCK@@
#ifndef GPU_TEXTURE_HDR
#define GPU_TEXTURE_HDR(t, f) ((const pvr_poly_hdr_t *)&(t)->f)
#endif

/* ---- stubs: everything the sliced functions call that is not under test ---- */
static pak_texture *entries;
static gpu_texture *textures;
static uint32_t entry_count;
static FILE *pak, *gallery_pak_file, *h2_pak_file;
static int gallery_on, tex_cap_on, loading_textures, serial_verbose, pvr_free_valid;
static unsigned upload_fail_logged;
static float bump_far;
static struct { uint32_t capped, kept_no_mips, saved_bytes; } tex_cap_stats;
static uint32_t prof_uploads, frame_upload_us, prof_upload_fails, lazy_vram_rows, fit_levels, fit_saved, fit_rows, fail_recent_n;
#define FIT_ROWS_MAX 8u   /* #466: fit_shrink_one names the pictures it gave up, at most eight a load */
static int cinema_mode = 1;   /* the #466 row is a serial print, outside a cutscene: 1 keeps the harness's output (and its pinned golden) the same */
static char fail_recent[3][32];
static size_t pvr_free_cache;
static uint64_t timer_us_gettime64(void) { return 0; }
#define PROFILE_JOB(job, statement) do { statement; } while (0)
enum { LOAD_KIND_MODELS, LOAD_KIND_ANIMS, LOAD_KIND_TEXTURES, LOAD_KINDS };
static void load_kind_add(int kind, uint32_t tag, uint64_t t0, uint32_t bytes) { (void)kind; (void)tag; (void)t0; (void)bytes; }
static const char *asset_tag_name(uint32_t tag) { (void)tag; return "tex"; }
static void upfail_note(const char *what, const char *why, uint32_t tag, int entry, uint32_t asked) { (void)what; (void)why; (void)tag; (void)entry; (void)asked; }
static void vram_report(void) {}
static void render_drain(void) {}
/* The upload ladder around upload_texture: the load path only, no copy in the background,
 * no RAM copy, no reader thread. upload_ladder_on, upload_dma_miss and tex_retry_due are
 * sliced from level.c. */
enum {
    UPLOAD_OK,
    UPLOAD_NO_RAM,
    UPLOAD_NO_READ,
    UPLOAD_NO_VRAM,
    UPLOAD_DMA_BUSY,
    UPLOAD_DMA_FAILED,
    UPLOAD_DMA_RUNNING,
};
#define UPLOAD_BUSY_TRIES 4u
#define UPLOAD_BUSY_SLEEP_MS 20u
static uint8_t upload_result, tex_hdr_logged;
static struct { uint32_t hash; int32_t entry; uint8_t background; } tex_lazy = { .entry = -1 };
static void thd_sleep(unsigned ms) { (void)ms; }
static void tex_lazy_settle(void) {}
static int tex_lazy_channel_free(void) { return 1; }
static void tex_seen(gpu_texture *t) { (void)t; }
static const void *tex_ram_bytes(int entry) { (void)entry; return NULL; }
static int tex_async_want(int entry, unsigned src, uint32_t off, uint32_t size) {
    (void)entry; (void)src; (void)off; (void)size;
    return 0;
}
static unsigned upload_src_id(const pak_texture *e) { (void)e; return 0; }
static void tex_make_room(int entry) { (void)entry; }
static void tex_retry_from_ram(gpu_texture *t, int entry) { (void)t; (void)entry; }
static void tex_note_return(gpu_texture *t) { (void)t; }
static void upload_dma_fail(gpu_texture *t, int entry) { (void)t; (void)entry; }
static void lazy_vram_note(gpu_texture *t, int entry) { (void)t; (void)entry; }
static size_t vram_free_now(void);
static int fit_room(uint32_t bytes) { (void)bytes; return 0; }
static int find_entry(uint32_t tag, int data_index) {
    for (uint32_t i = 0; i < entry_count; i++) if (entries[i].tag == tag && entries[i].data_index == data_index) return (int)i;
    return -1;
}
/* the VRAM pool: a counter, no reuse of addresses; cap_bytes = what the pool can still give */
static size_t vram_left;
static uintptr_t vram_next = 0x00100000u;
static unsigned upload_calls;
static int upload_self = -1, upload_shared = -1;   /* upload once: the stub never shares, so texture_for_scope never borrows */
static uint32_t upload_hash;
pvr_ptr_t pvr_mem_malloc(size_t size) {
    if (size > vram_left) return NULL;
    vram_left -= size;
    pvr_ptr_t p = (pvr_ptr_t)vram_next;
    vram_next += (size + 31u) & ~31u;
    return p;
}
void pvr_mem_free(pvr_ptr_t chunk) { (void)chunk; vram_left += 32; }   /* the exact give-back does not matter here: the tests set vram_left themselves */
size_t pvr_mem_available(void) { return vram_left; }
static pvr_ptr_t upload_texture(const pak_texture *e) { upload_calls++; return pvr_mem_malloc((e->size + 31u) & ~31u); }

int hardware_sys_mode(int *region) { (void)region; return HW_TYPE_RETAIL; }   /* PVR_RAM_SIZE_MB: a retail console */
static int fit_shrink_one(void);
static int fog_on, ship_vfog, shadow_tint;
static uint32_t prim_mod_cmd;
static uint8_t gallery_bias, gallery_ss, ta_mod2, tf_point;
static uint8_t prim_buf[64];
static unsigned prim_n;
static void pvr_prim_stub(const void *p, size_t n) { memcpy(prim_buf, p, n); prim_n = (unsigned)n; }
#define pvr_prim(p, n) pvr_prim_stub((p), (n))

@@SLICES@@

/* ---- driver ---- */
static uint64_t fnv(const void *p, size_t n) {
    const uint8_t *b = p;
    uint64_t h = 1469598103934665603ull;
    for (size_t i = 0; i < n; i++) { h ^= b[i]; h *= 1099511628211ull; }
    return h;
}
static uint64_t hdr_hash(const pvr_poly_hdr_t *h) {
    pvr_poly_hdr_t c = *h;
    c.mode3 &= ~0x1fffffu;   /* the texture address: checked apart (addr_ok) */
    return fnv(&c, sizeof(c));
}
static int addr_ok(const gpu_texture *t, const pvr_poly_hdr_t *h) {
    return (h->mode3 & 0x1fffffu) == ((((uintptr_t)t->mem) & 0x00fffff8u) >> 3);
}
static int bad;
static void fail(const char *what, int a, int b) { printf("FAIL %s %d %d\n", what, a, b); bad++; }
#define HDRS(t) GPU_TEXTURE_HDR((t), op), GPU_TEXTURE_HDR((t), tr), GPU_TEXTURE_HDR((t), add), GPU_TEXTURE_HDR((t), add_full), GPU_TEXTURE_HDR((t), detail_mul2), GPU_TEXTURE_HDR((t), detail_mul)
static void print_hdrs(const char *key, const gpu_texture *t) {
    const pvr_poly_hdr_t *h[6] = { HDRS(t) };
    printf("%s op=%016llx tr=%016llx add=%016llx addf=%016llx dm2=%016llx dm=%016llx\n", key, (unsigned long long)hdr_hash(h[0]), (unsigned long long)hdr_hash(h[1]),
           (unsigned long long)hdr_hash(h[2]), (unsigned long long)hdr_hash(h[3]), (unsigned long long)hdr_hash(h[4]), (unsigned long long)hdr_hash(h[5]));
}
static uint64_t all_hash(const gpu_texture *t) {
    const pvr_poly_hdr_t *h[6] = { HDRS(t) };
    uint64_t a = 1;
    for (int i = 0; i < 6; i++) a = a * 1099511628211ull ^ hdr_hash(h[i]);
    return a;
}
static int hdrs_zero(const gpu_texture *t) {
    const pvr_poly_hdr_t *h[6] = { HDRS(t) };
    static const uint8_t z[sizeof(pvr_poly_hdr_t)];
    for (int i = 0; i < 6; i++) if (!h[i] || memcmp(h[i], z, sizeof(z))) return 0;
    return 1;
}
static void reset(uint32_t n) {
    free(entries); free(textures);
    entries = calloc(n + 1, sizeof(pak_texture));
    textures = calloc(n + 1, sizeof(gpu_texture));
    entry_count = n;
    vram_left = 64u << 20; vram_next = 0x00100000u; upload_calls = 0; pvr_free_valid = 0;
    memset(&tex_cap_stats, 0, sizeof(tex_cap_stats)); fit_levels = fit_saved = 0; upload_fail_logged = 0;
}
static pak_texture mk(uint32_t tag, int fmt, int flags, unsigned side, unsigned height) {
    pak_texture e; memset(&e, 0, sizeof(e));
    e.tag = tag; e.w = (uint16_t)side; e.h = (uint16_t)(height ? height : side); e.side = (uint16_t)side; e.height = (uint16_t)height;
    e.fmt = (uint8_t)fmt; e.flags = (uint8_t)flags;
    unsigned bpp = (flags & 2) ? 1 : 2;   /* VQ: 8 bits a 2x2 block (size is not hashed, only grows the pool use) */
    e.size = (uint32_t)(side * (height ? height : side) * bpp);
    if (flags & 4) { e.size = e.size * 4 / 3; e.mips = 0; for (unsigned s = side; s >= 8; s >>= 1) e.mips++; }
    e.mips = (flags & 4) ? e.mips : 1;
    return e;
}
static const int FLAGS[] = { 0, 1, 4, 5, 3, 7, 13 };   /* none, twiddled, mip, twiddled+mip, twiddled+VQ, twiddled+VQ+mip, twiddled+mip+KEEP512 */
#define NFLAGS ((int)(sizeof(FLAGS) / sizeof(FLAGS[0])))
static const unsigned SIDES[] = { 8, 32, 128, 256, 512, 1024 };
#define NSIDES ((int)(sizeof(SIDES) / sizeof(SIDES[0])))

static void part_a(void) {   /* (A) make_headers on a fresh row */
    reset(1);
    for (int fmt = 0; fmt < 4; fmt++)
        for (int f = 0; f < NFLAGS; f++)
            for (int s = 0; s < NSIDES; s++)
                for (int rect = 0; rect < 2; rect++) {
                    if (rect && (FLAGS[f] & 4)) continue;   /* a rectangle (sky clouds) has no mips */
                    pak_texture e = mk(100, fmt, FLAGS[f], SIDES[s], rect ? SIDES[s] / 2 : 0);
                    entries[0] = e;
                    memset(&textures[0], 0, sizeof(textures[0]));
                    vram_next = 0x00100000u; vram_left = 64u << 20;   /* one address a scenario: the header holds 21 bits of it */
                    textures[0].mem = pvr_mem_malloc(e.size);
                    make_headers(&textures[0], &entries[0]);
                    char key[96];
                    snprintf(key, sizeof(key), "A fmt%d fl%02d side%4u h%4u", fmt, FLAGS[f], SIDES[s], rect ? SIDES[s] / 2 : 0u);
                    print_hdrs(key, &textures[0]);
                    if (fmt != 3) {
                        const pvr_poly_hdr_t *h[6] = { HDRS(&textures[0]) };
                        for (int i = 0; i < 6; i++) if (!addr_ok(&textures[0], h[i])) fail("addr", fmt, i);
                    }
                }
}

static void part_b(void) {   /* (B) the consumers copy; the stored header never changes */
    reset(1);
    for (int fmt = 0; fmt < 3; fmt++) {
        pak_texture e = mk(101, fmt, 5, 256, 0);
        entries[0] = e; memset(&textures[0], 0, sizeof(textures[0]));
        textures[0].mem = pvr_mem_malloc(e.size);
        make_headers(&textures[0], &entries[0]);
        const uint64_t before = all_hash(&textures[0]);
        uint64_t acc = 1;
        for (int frame = 0; frame < 64; frame++) {   /* 64 "frames" of every fog / shadow / gallery state */
            fog_on = frame & 1; ship_vfog = (frame >> 1) & 1; prim_mod_cmd = (frame & 4) ? (1u << 7) : 0; shadow_tint = (frame >> 3) & 1; gallery_bias = (uint8_t)((frame >> 4) & 3); gallery_ss = (uint8_t)(frame & 1);
            const pvr_poly_hdr_t *h[4] = { GPU_TEXTURE_HDR(&textures[0], op), GPU_TEXTURE_HDR(&textures[0], tr), GPU_TEXTURE_HDR(&textures[0], add), GPU_TEXTURE_HDR(&textures[0], add_full) };
            for (int i = 0; i < 4; i++) {
                prim_world(h[i]);
                pvr_poly_hdr_t out; memcpy(&out, prim_buf, sizeof(out));
                out.mode3 &= ~0x1fffffu;
                acc = acc * 1099511628211ull ^ fnv(&out, prim_n) ^ ta_mod2;
            }
            pvr_poly_hdr_t m = multiply_header(h[1]);
            m.mode3 &= ~0x1fffffu;
            acc = acc * 1099511628211ull ^ fnv(&m, sizeof(m));
        }
        printf("B fmt%d frames=%016llx\n", fmt, (unsigned long long)acc);
        if (all_hash(&textures[0]) != before) fail("consumer rewrote a stored header", fmt, 0);
    }
    fog_on = ship_vfog = shadow_tint = 0; prim_mod_cmd = 0; gallery_bias = gallery_ss = 0;
}

static void load_set(void) {   /* 14 entries: colour, mipped, rect, bump, a KEEP512 map, a 512 detail map */
    reset(14);
    entries[0] = mk(10, 1, 5, 256, 0);  entries[1] = mk(11, 2, 5, 128, 0);  entries[2] = mk(12, 0, 5, 512, 0);  entries[3] = mk(13, 1, 1, 64, 32);
    entries[4] = mk(14, 3, 1, 128, 0);  entries[5] = mk(15, 1, 13, 512, 0); entries[6] = mk(16, 2, 7, 256, 0);  entries[7] = mk(17, 1, 5, 64, 0);
    entries[8] = mk(18, 2, 4, 256, 0);  entries[9] = mk(19, 1, 5, 1024, 0); entries[10] = mk(20, 1, 5, 32, 0);  entries[11] = mk(21, 0, 5, 128, 0);
    entries[12] = mk(22, 1, 5, 256, 0); entries[13] = mk(23, 1, 5, 256, 0);
    for (int i = 0; i < 14; i++) entries[i].data_index = (uint8_t)(i & 1);
    for (int i = 0; i < 14; i++) if (i != 4) textures[i].shrink_ok = 1;
}

static void part_c(void) {   /* (C) texture_for at a load, texcap off / on; level_hud_texture */
    for (int cap = 0; cap < 2; cap++) {
        load_set();
        tex_cap_on = cap; loading_textures = 1;
        bump_far = 10.0f;   /* the bump entry uploads */
        for (int i = 0; i < 14; i++) {
            gpu_texture *t = texture_for(i);
            char key[64];
            snprintf(key, sizeof(key), "C cap%d entry%02d side%4u size%7u mips%u", cap, i, entries[i].side, entries[i].size, entries[i].mips);
            if (!t) { printf("%s NULL zero=%d\n", key, hdrs_zero(&textures[i])); continue; }
            print_hdrs(key, t);
        }
        loading_textures = 0;
        unsigned w = 0, h = 0;
        const pvr_poly_hdr_t *add = level_hud_texture(11, 1, &w, &h);   /* entry 1: tag 11 data index 1 */
        printf("C cap%d hud tag11 %s w%u h%u add=%016llx\n", cap, add ? "hdr" : "NULL", w, h, add ? (unsigned long long)hdr_hash(add) : 0ull);
        printf("C cap%d stats capped=%u nomips=%u saved=%u uploads=%u\n", cap, tex_cap_stats.capped, tex_cap_stats.kept_no_mips, tex_cap_stats.saved_bytes, upload_calls);
    }
    tex_cap_on = 0;
}

static void part_d(void) {   /* (D) fit_shrink_one until nothing is left */
    load_set();
    tex_cap_on = 0; loading_textures = 1; bump_far = 10.0f;
    for (int i = 0; i < 14; i++) texture_for(i);
    loading_textures = 0;
    for (int step = 0; step < 40; step++) {
        uint64_t before[14];
        for (int i = 0; i < 14; i++) before[i] = textures[i].mem ? all_hash(&textures[i]) : 0;
        if (!fit_shrink_one()) { printf("D step%02d none\n", step); break; }
        int moved = -1;
        for (int i = 0; i < 14; i++) {
            if (!textures[i].mem) { if (before[i]) { printf("D step%02d entry%02d LOST\n", step, i); bad++; } continue; }
            if (all_hash(&textures[i]) != before[i]) { if (moved >= 0) fail("two textures changed", moved, i); moved = i; }
        }
        if (moved < 0) { printf("D step%02d no header change\n", step); continue; }
        char key[64];
        snprintf(key, sizeof(key), "D step%02d entry%02d side%4u size%7u", step, moved, entries[moved].side, entries[moved].size);
        print_hdrs(key, &textures[moved]);
        const pvr_poly_hdr_t *h[6] = { HDRS(&textures[moved]) };
        for (int k = 0; k < 6; k++) if (entries[moved].fmt != 3 && !addr_ok(&textures[moved], h[k])) fail("addr after shrink", moved, k);
    }
    printf("D fit_levels=%u saved=%u\n", (unsigned)fit_levels, (unsigned)fit_saved);
}

static void trim_one(uint32_t i, int keep) {
@@TRIM@@
}

static void part_e(void) {   /* (E) the trim release, then another texture takes the freed slot */
    load_set();
    tex_cap_on = 0; loading_textures = 1; bump_far = 10.0f;
    for (int i = 0; i < 6; i++) texture_for(i);
    uint64_t keep[6], first[6];
    for (int i = 0; i < 6; i++) first[i] = keep[i] = textures[i].mem ? all_hash(&textures[i]) : 0;
    trim_one(1, 0); trim_one(3, 0);
    if (!hdrs_zero(&textures[1]) || !hdrs_zero(&textures[3])) fail("released row headers not zero", 1, 3);
    printf("E released zero=%d%d\n", hdrs_zero(&textures[1]), hdrs_zero(&textures[3]));
    for (int i = 6; i < 10; i++) texture_for(i);   /* four new textures; they may take freed slots */
    for (int i = 0; i < 6; i++) if (i != 1 && i != 3 && all_hash(&textures[i]) != keep[i]) fail("kept texture changed", i, 0);
    if (!hdrs_zero(&textures[1]) || !hdrs_zero(&textures[3])) fail("released row headers show another texture", 1, 3);
    for (int i = 6; i < 10; i++) { char key[64]; snprintf(key, sizeof(key), "E new entry%02d", i); print_hdrs(key, &textures[i]); }
    loading_textures = 1;
    texture_for(1); texture_for(3);   /* reloaded as baked: same headers as the first time */
    char key[64];
    for (int i = 0; i < 6; i++) { snprintf(key, sizeof(key), "E reload entry%02d", i); print_hdrs(key, &textures[i]); }
    if (all_hash(&textures[1]) != first[1]) fail("reload of 1 differs", 1, 0);
    if (all_hash(&textures[3]) != first[3]) fail("reload of 3 differs", 3, 0);
    loading_textures = 0;
}

static void part_f(void) {   /* (F) VRAM full: NULL, no retry storm, retry when free; failed / untouched rows read zero */
    load_set();
    tex_cap_on = 0; loading_textures = 0; bump_far = 10.0f;
    printf("F untouched zero=%d\n", hdrs_zero(&textures[5]));
    if (!hdrs_zero(&textures[5])) fail("untouched row not zero", 5, 0);
    vram_left = 4096; pvr_free_valid = 0;
    gpu_texture *t = texture_for(9);   /* 1024 px: does not fit */
    unsigned calls = upload_calls;
    gpu_texture *t2 = texture_for(9), *t3 = texture_for(9);
    printf("F full t=%p calls=%u again=%u zero=%d\n", (void *)t, calls, upload_calls - calls, hdrs_zero(&textures[9]));
    if (t || t2 || t3) fail("full pool returned a texture", 9, 0);
    if (upload_calls != calls) fail("upload retried while the pool is full", (int)calls, (int)upload_calls);
    if (!hdrs_zero(&textures[9])) fail("failed row not zero", 9, 0);
    unsigned w = 0, h = 0;
    printf("F hud-null %d\n", level_hud_texture(19, 1, &w, &h) == NULL);
    vram_left = 64u << 20; pvr_free_valid = 0;   /* a card / bump / trim freed VRAM */
    t = texture_for(9);
    if (!t) fail("no retry after VRAM was freed", 9, 0);
    else { print_hdrs("F retry entry09", t); const pvr_poly_hdr_t *hh = GPU_TEXTURE_HDR(t, op); if (!addr_ok(t, hh)) fail("addr retry", 9, 0); }
}

static int a10_file(const char *path) {   /* (G) real entries: argv[1] = packed 32 B pak_texture rows */
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    fseek(f, 0, SEEK_END); long n = ftell(f) / (long)sizeof(pak_texture); fseek(f, 0, SEEK_SET);
    reset((uint32_t)n);
    if (fread(entries, sizeof(pak_texture), (size_t)n, f) != (size_t)n) { fclose(f); return 0; }
    fclose(f);
    for (long i = 0; i < n; i++) textures[i].shrink_ok = 1;
    for (int cap = 0; cap < 2; cap++) {
        uint64_t acc = 1;
        for (long i = 0; i < n; i++) {
            pak_texture e = entries[i];
            if (cap == 0) {   /* the direct path on a copy of the baked row */
                memset(&textures[i], 0, sizeof(textures[i]));
                textures[i].mem = pvr_mem_malloc(e.size);
                make_headers(&textures[i], &entries[i]);
            } else {
                memset(&textures[i], 0, sizeof(textures[i])); entries[i] = e;
                tex_cap_on = 0; loading_textures = 1; bump_far = 10.0f;
                texture_for((int)i);
                loading_textures = 0;
            }
            char key[96];
            snprintf(key, sizeof(key), "G %s tag%u di%02x fmt%u fl%02x side%u size%u", cap ? "texture_for" : "make_headers", e.tag, e.data_index, e.fmt, e.flags, e.side, e.size);
            if (textures[i].mem || cap == 0) print_hdrs(key, &textures[i]); else printf("%s NULL\n", key);
            acc ^= all_hash(&textures[i]);
        }
        printf("G cap%d all=%016llx\n", cap, (unsigned long long)acc);
    }
    return 1;
}

int main(int argc, char **argv) {
    if (argc > 1) { int ok = a10_file(argv[1]); printf("G %s\n", ok ? "done" : "UNREADABLE"); return bad || !ok; }
    part_a(); part_b(); part_c(); part_d(); part_e(); part_f();
    printf("texture_headers: %s\n", bad ? "FAIL" : "ok");
    return bad != 0;
}
'''


def build_source():
    text = LEVEL.read_text(encoding="utf-8")
    kos = KOS_PRIM.read_text(encoding="utf-8").split("\n")
    s = next(i for i, l in enumerate(kos) if l.startswith("void pvr_poly_compile"))
    e = next(i for i, l in enumerate(kos) if l.startswith("void pvr_sprite_cxt_col"))
    defines = "\n".join(define_line(text, n) if n != "TEX_H" else re.search(r"^#define TEX_H\(e\).*$", text, re.M).group(0)
                        for n in ("TEX_H", "TEX_FMT_BUMP", "TEX_FMT_PAL8", "TEX_PAL8_BANK", "TEX_F_PAL0", "DETAIL_BLEND_SRCCOLOR", "GALLERY_PAK_MARK", "H2_PAK_MARK", "GALLERY_SIDE_LIMIT", "FIT_MIN_SIDE", "VEHICLE_HULL_FLOOR", "UPLOAD_FAIL_LOG"))
    end_pak = text.index("} pak_texture;") + len("} pak_texture;")
    pak = text[text.rindex("typedef struct {", 0, end_pak):end_pak]
    end_gpu = text.index("} gpu_texture;") + len("} gpu_texture;")
    gpu = text[text.rindex("typedef struct {", 0, end_gpu):end_gpu]
    block = ""
    if "/* TEXHDR-BEGIN */" in text:
        block = text[text.index("/* TEXHDR-BEGIN */"):text.index("/* TEXHDR-END */")]
    trim = brace_slice(text, "static void trim_scene_textures(void) {")
    tstart = trim.index("        if (!keep) {")
    trim_stmt = trim[tstart:trim.rindex("    }\n}")]   # the release statements of the for loop body, ends before the loop's closing brace
    slices = "\n".join([
        brace_slice(text, "static inline unsigned tex_pal8_bank(const pak_texture *e) {"),   # #474: the skull map's PAL8 bank
        brace_slice(text, "static size_t vram_free_now(void) {"),
        brace_slice(text, "static void tex_vram_free(gpu_texture *t) {"),
        brace_slice(text, "static int upload_dma_miss(void) {"),
        brace_slice(text, "static int upload_ladder_on(const gpu_texture *t, int entry) {"),
        brace_slice(text, "static int tex_retry_due(const gpu_texture *t, int entry) {"),   # upload once: a row's VRAM goes through tex_share_release
        brace_slice(text, "static uint32_t pvr_format(const pak_texture *e) {"),
        brace_slice(text, "static void make_headers(gpu_texture *t, const pak_texture *e) {"),
        brace_slice(text, "static void make_headers_work(texhdr_work_t *t, const pak_texture *e) {") if "make_headers_work(texhdr_work_t *t, const pak_texture *e) {" in text else "",   # F-BITMAP-HDR-LAZY: the header code, built on the stack
        brace_slice(text, "static gpu_texture *texture_for_scope(int entry, int scope) {"),
        brace_slice(text, "static gpu_texture *texture_for(int entry) {"),
        brace_slice(text, "const pvr_poly_hdr_t *level_hud_texture(uint32_t tag, unsigned data_index, unsigned *width, unsigned *height) {"),
        brace_slice(text, "static int fit_shrink_one(void) {"),
        brace_slice(text, "static __attribute__((noinline)) const pvr_poly_hdr_t *world_header(const pvr_poly_hdr_t *h, pvr_poly_hdr_t *f, uint8_t *mod2) {"),
        brace_slice(text, "static __attribute__((noinline)) void prim_world(const pvr_poly_hdr_t *h) {"),
        brace_slice(text, "static inline pvr_poly_hdr_t multiply_header(const pvr_poly_hdr_t *tr) {"),
    ])
    return (DRIVER.replace("@@KOS@@", "\n".join(kos[s:e])).replace("@@DEFINES@@", defines).replace("@@PAKTEX@@", pak).replace("@@GPUTEX@@", gpu)
            .replace("@@BLOCK@@", block).replace("@@FOG@@", "").replace("@@SLICES@@", slices).replace("@@TRIM@@", trim_stmt.replace("textures[i]", "textures[i]")))


def run_harness(extra=None):
    cc = shutil.which(os.environ.get("CC", "gcc"))
    if not cc or not KOS_PRIM.exists():
        return None
    k = ROOT / "third_party/KallistiOS"
    with tempfile.TemporaryDirectory() as tmp:
        src = Path(tmp) / "drv.c"
        src.write_text(build_source(), encoding="utf-8")
        exe = Path(tmp) / "drv.exe"
        r = subprocess.run([cc, "-std=gnu17", "-O1", "-w", "-mno-ms-bitfields", "-D__pure2=", "-I", str(ROOT / "src"), "-I", str(k / "include"), "-I", str(k / "kernel/arch/dreamcast/include"),
                            "-I", str(k / "addons/include"), str(src), "-o", str(exe)], capture_output=True, text=True)
        if r.returncode:
            raise AssertionError("texture header harness did not compile (a refactor of the sliced functions must keep GPU_TEXTURE_HDR and the TEXHDR block, see the docstring):\n" + r.stderr[-3000:])
        args = [str(exe)] + ([extra] if extra else [])
        return subprocess.run(args, capture_output=True, text=True, cwd=ROOT).stdout


def a10_rows(tmp):
    data = A10_PAK.read_bytes()
    count = struct.unpack_from("<I", data, 4)[0]
    out = bytearray()
    for i in range(count):
        row = data[8 + 32 * i:8 + 32 * (i + 1)]
        if struct.unpack_from("<I", row, 0)[0] in A10_TAGS:
            out += row
    p = Path(tmp) / "a10_rows.bin"
    p.write_bytes(bytes(out))
    return p


class TextureHeaderTests(unittest.TestCase):
    def test_synthetic_matrix_and_paths(self):
        out = run_harness()
        if out is None:
            self.skipTest("host gcc or third_party/KallistiOS unavailable")
        self.assertNotIn("FAIL", out)
        self.assertIn("texture_headers: ok", out)
        self.assertEqual(out, GOLDEN.read_text(encoding="utf-8").replace("\r\n", "\n"), "a header the harness pins changed; if the change is intended, print and review the diff: python tests/test_texture_headers.py --write")

    @unittest.skipUnless(A10_PAK.exists(), "the a10 bake is absent")
    def test_a10_display_bitmaps(self):
        with tempfile.TemporaryDirectory() as tmp:
            rows = a10_rows(tmp)
            self.assertGreater(rows.stat().st_size, 0, "no F78 / F82 display bitmap in the a10 bitmaps.pak")
            out = run_harness(str(rows))
        if out is None:
            self.skipTest("host gcc or third_party/KallistiOS unavailable")
        self.assertNotIn("FAIL", out)
        self.assertEqual(out, GOLDEN_A10.read_text(encoding="utf-8").replace("\r\n", "\n"))

    def test_trim_release_statements_are_the_pinned_ones(self):
        text = LEVEL.read_text(encoding="utf-8")
        body = brace_slice(text, "static void trim_scene_textures(void) {")
        self.assertIn("if (textures[i].mem) tex_vram_free(&textures[i]);", body)   # 5db13719: upload once, a borrower frees nothing
        self.assertIn("memset(&textures[i], 0, sizeof(textures[i]));", body)   # a release resets the row: the slot must go with it (hazard 1: never recycled mid-level)


if __name__ == "__main__":
    if "--write" in sys.argv:   # regenerate the golden files from the CURRENT level.c (only for an intended change; review the diff)
        GOLDEN.write_text(run_harness() or "", encoding="utf-8", newline="\n")
        if A10_PAK.exists():
            with tempfile.TemporaryDirectory() as tmp:
                GOLDEN_A10.write_text(run_harness(str(a10_rows(tmp))) or "", encoding="utf-8", newline="\n")
    else:
        unittest.main()
