#include "menu_sink_hud.h"
#include "font.h"
#include "hud.h"
#include "lang.h"
#include "menu_sink_frame.h"
#include <kos.h>
#include <kos/mm.h>
#include <malloc.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "dce_mem.h"
#include "vram_copy.h"

#if MW_DOSSIER_SAIRA
#define DOSSIER_RESERVE (448u * 1024u)   /* VRAM LEDGER's gate: a match (held while the game runs) never eats it */
#define DOSSIER_PAUSE_MARGIN (64u * 1024u)   /* #201 (Lead ruling, Saira on every map): a paused game uploads nothing, so the pause borrows its 40 KB from the reserve and gives it back on close */
#define DOSSIER_VRAM_MAX (40u * 1024u)   /* the three atlases with Latin-1 (H2: 256 x (118 + 94 + 60), padded 128 + 128 + 64 = 40,960 B, tests/test_dossier_fonts.py; ASCII only was 32 KB; H1's HUD fonts freed 96 KB): a bigger pak is refused, the gate below stays true */
_Static_assert((256u * 128u + 256u * 128u + 256u * 64u) / 2u <= DOSSIER_VRAM_MAX, "the three atlases of the bake: Medium 17 px 256 x 128, 14 px 256 x 128, 11 px 256 x 64, 4 bits");
#define DOSSIER_PAK_RAM (48u * 1024u)       /* dossier_fonts.pak, read whole while a pause page is open (H2: 42,144 B; tests/test_dossier_fonts.py keeps the bake under it) */
/* dossier_copy_start's twiddle buffer, the biggest atlas: 256 x 128 at 4 bits */
#define DOSSIER_UPLOAD_RAM (16u * 1024u)
#define DOSSIER_RAM_FLOOR LANG_RAM_FLOOR   /* the gameplay floor (ram_floor.h): the pause font never takes the heap below it */
#define DOSSIER_PAL_BANK 30              /* 4 bit bank 30, entries 480..495 (inside 8 bit bank 1, so no 8 bit palette may use bank 1). Gameplay holds only the torch normal maps' palettes (8 bit banks 0 and 3, level.c torch_c_list) and the sun ramp (8 bit bank 2, sun_glow.h); the title scene (banks 31, 61, 63, 8 bit 2, 3) is shut before a level */
#define DOSSIER_ATLASES 3
typedef struct { pvr_ptr_t mem; pvr_poly_hdr_t header; float w, h; } dossier_atlas_t;
static dossier_atlas_t dossier_atlas[DOSSIER_ATLASES];
static size_t dossier_vram;

static size_t dossier_free_ram(void) {   /* = sys_free_ram (level.c), the LOADRAM rows' number */
    struct mallinfo mi = mallinfo();
    uintptr_t heap_end = (uintptr_t)mm_sbrk(0);
    size_t heap_top = _arch_mem_top - THD_KERNEL_STACK_SIZE;
    return mi.fordblks + (heap_end < heap_top ? heap_top - heap_end : 0);
}

static int pow2_at_least(int v) { int p = 8; while (p < v) p <<= 1; return p; }
/* PowerVR twiddle, as credits_art.c: x on the odd bits, y on the even bits; a rectangle is a row of twiddled squares of its shorter side (w >= h here) */
static uint32_t spread(uint32_t v) {
    v = (v | v << 8) & 0x00ff00ffu;
    v = (v | v << 4) & 0x0f0f0f0fu;
    v = (v | v << 2) & 0x33333333u;
    return (v | v << 1) & 0x55555555u;
}
#define DOSSIER_COPY_ALIGN 32u   /* the PVR DMA's source alignment */
static const font_id_t dossier_font[DOSSIER_ATLASES] = {
    FONT_DOSSIER_TITLE,
    FONT_DOSSIER_TEXT,
    FONT_DOSSIER_SMALL
};
static vram_job_t dossier_job;   /* the one atlas copy that runs: the atlases go one by one */
static uint8_t dossier_copied;   /* atlases whose copy is done: atlas i is drawn once i < this */
static uint8_t dossier_failed;   /* a copy failed: the HUD fonts until the close */

/* The atlas's 4-bit texels twiddled into buf (bytes long), low nibble first. */
static void dossier_twiddle(uint8_t *buf, size_t bytes, const uint8_t *src, int w, int h,
                            int th) {
    dce_memset(buf, 0, bytes);
    const int stride = (w + 1) / 2;
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            const uint8_t b = src[y * stride + x / 2];
            unsigned n = b & 15u;
            if (x & 1)
                n = b >> 4;
            if (!n)
                continue;
            const uint32_t square = (uint32_t)(x / th) * th * th;
            const uint32_t i = spread((uint32_t)x % th) << 1 | spread((uint32_t)y) | square;
            uint8_t nibble = (uint8_t)n;
            if (i & 1)
                nibble = (uint8_t)(n << 4);
            buf[i / 2] |= nibble;
        }
    }
}

/* The atlas's VRAM block and header; its texels follow in the background
   (dossier_copy_step). */
static int dossier_alloc(dossier_atlas_t *a, font_id_t id) {
    int w;
    int h;
    if (!font_atlas(id, &w, &h))
        return -1;
    const int th = pow2_at_least(h);
    if (w < th)
        return -1;
    const size_t bytes = (size_t)w * th / 2;
    if (bytes > DOSSIER_VRAM_MAX - dossier_vram)
        return -1;
    dossier_vram += bytes;
    a->mem = pvr_mem_malloc(bytes);
    if (!a->mem)
        return -1;   /* the caller prints the one row and keeps the HUD fonts */
    pvr_poly_cxt_t ctx;
    pvr_poly_cxt_txr(&ctx, PVR_LIST_TR_POLY,
                     PVR_TXRFMT_PAL4BPP | PVR_TXRFMT_4BPP_PAL(DOSSIER_PAL_BANK), w, th, a->mem,
                     PVR_FILTER_BILINEAR);
    ctx.gen.culling = PVR_CULLING_NONE;
    ctx.depth.comparison = PVR_DEPTHCMP_ALWAYS;
    ctx.depth.write = PVR_DEPTHWRITE_DISABLE;
    pvr_poly_compile(&a->header, &ctx);
    a->w = (float)w;
    a->h = (float)th;
    return 0;
}

/* Atlas i's texels made in a new RAM buffer and its copy started (the job frees the buffer):
   VRAM_COPY_RUNNING, VRAM_COPY_BUSY (try later) or VRAM_COPY_FAILED. */
static int dossier_copy_start(int i) {
    int w;
    int h;
    const uint8_t *src = font_atlas(dossier_font[i], &w, &h);
    if (!src)
        return VRAM_COPY_FAILED;
    const int th = pow2_at_least(h);
    const size_t bytes = (size_t)w * th / 2;
    uint8_t *buf = memalign(DOSSIER_COPY_ALIGN, bytes);
    if (!buf)
        return VRAM_COPY_FAILED;
    dossier_twiddle(buf, bytes, src, w, h, th);
    const int got = vram_job_start(&dossier_job, dossier_atlas[i].mem, buf, (uint32_t)bytes,
                                   buf);
    if (got != VRAM_COPY_RUNNING)
        free(buf);
    return got;
}

/* Moves the atlas copies on, one at a time: the next starts once the last is done. -1 when a
   copy failed just now (dossier_failed set); the caller says so. */
static int dossier_copy_step(void) {
    while (dossier_copied < DOSSIER_ATLASES && !dossier_failed) {
        int state = vram_job_poll(&dossier_job);
        if (state == VRAM_JOB_IDLE) {
            const int got = dossier_copy_start(dossier_copied);
            if (got == VRAM_COPY_BUSY)
                return 0;
            state = VRAM_JOB_FAILED;
            if (got == VRAM_COPY_RUNNING)
                state = vram_job_poll(&dossier_job);
        }
        if (state == VRAM_JOB_RUNNING)
            return 0;
        if (state != VRAM_JOB_DONE) {
            dossier_failed = 1;
            return -1;
        }
        vram_job_cancel(&dossier_job);   /* idle again: the next atlas's copy may start */
        dossier_copied++;
    }
    return 0;
}

/* The copies moved on from a draw; a failed one is said once. */
static void dossier_copy_pump(void) {
    if (dossier_copy_step() < 0)
        printf("DOSSIER: pause keeps the HUD fonts (VRAM %lu KB free)\n",
               (unsigned long)(pvr_mem_available() / 1024));
}

/* Every atlas's block and header made and the first copy started; -1: the HUD fonts. */
static int dossier_atlases_open(void) {
    vram_job_cancel(&dossier_job);
    dossier_copied = 0;
    dossier_failed = 0;
    for (int i = 0; i < DOSSIER_ATLASES; i++) {
        if (dossier_alloc(&dossier_atlas[i], dossier_font[i]))
            return -1;
    }
    return dossier_copy_step();
}

/* Stops the running copy, then frees every atlas's VRAM block. */
static void dossier_atlases_free(void) {
    vram_job_cancel(&dossier_job);
    for (int i = 0; i < DOSSIER_ATLASES; i++) {
        if (dossier_atlas[i].mem)
            pvr_mem_free(dossier_atlas[i].mem);
        dossier_atlas[i].mem = NULL;
    }
    dossier_copied = 0;
    dossier_failed = 0;
}

/* 1 while the atlases can still draw (no copy failed). */
static int dossier_usable(void) {
    return !dossier_failed;
}

/* The atlas of a dossier font. */
static int dossier_index(font_id_t id) {
    if (id == FONT_DOSSIER_TITLE)
        return 0;
    if (id == FONT_DOSSIER_TEXT)
        return 1;
    return 2;
}

#if SERIAL_VERBOSE
uintptr_t menu_hud_dossier_atlas(int i, uint32_t *bytes) {   /* #263 VRAM CHECK: pause atlas i, 0 none */
    if (i < 0 || i >= DOSSIER_ATLASES) { *bytes = 0; return 0; }
    *bytes = (uint32_t)(dossier_atlas[i].w * dossier_atlas[i].h) / 2u;
    return (uintptr_t)dossier_atlas[i].mem;
}
#endif

void menu_hud_dossier_close(void) {
    mw_dossier_loaded = 0;
    const int held = dossier_vram != 0;
    dossier_vram = 0;
    dossier_atlases_free();
    font_dossier_free();
    if (held) printf("DOSSIER: pause fonts freed, VRAM %lu KB free\n", (unsigned long)(pvr_mem_available() / 1024));   /* #201: the boot check, equal to the open row's "before" */
}

void menu_hud_dossier_palette(void) {
    if (!mw_dossier_loaded) return;
    const int wide = (PVR_GET(PVR_PALETTE_CFG) & 3u) == PVR_PAL_ARGB8888;
    for (unsigned n = 0; n < 16; n++) pvr_set_pal_entry(DOSSIER_PAL_BANK * 16 + n, wide ? (n * 17u) << 24 | 0x00ffffffu : n << 12 | 0x0fffu);   /* linear coverage */
}

int menu_hud_dossier_open(int paused, const char *pak_path) {
    const uint64_t start = timer_ms_gettime64();
    const size_t before = pvr_mem_available(), ram = dossier_free_ram();
    if (ram < DOSSIER_PAK_RAM + DOSSIER_UPLOAD_RAM + DOSSIER_RAM_FLOOR) {   /* RAM first: the pak is read before the VRAM upload */
        printf("DOSSIER: pause keeps the HUD fonts (RAM %lu KB free, %lu KB needed)\n", (unsigned long)(ram / 1024),
               (unsigned long)((DOSSIER_PAK_RAM + DOSSIER_UPLOAD_RAM + DOSSIER_RAM_FLOOR) / 1024));   /* once per open: the pause draws in the HUD fonts */
        menu_hud_dossier_close();
        return -1;
    }
    const size_t pak = font_pak_size(pak_path);   /* #522: sized before it is read; the whole Japanese pak (617 KB, 768 KB of atlas) never fits the pause: no read, no hitch (the pause has its own: lang_pause_pak) */
    if (pak > DOSSIER_PAK_RAM) {
        printf("DOSSIER: pause keeps the HUD fonts (%s is %lu KB, the pause takes %lu KB)\n", pak_path + 4, (unsigned long)(pak / 1024), (unsigned long)(DOSSIER_PAK_RAM / 1024));
        menu_hud_dossier_close();
        return -1;
    }
    size_t margin = DOSSIER_RESERVE;
    if (paused)
        margin = DOSSIER_PAUSE_MARGIN;
    /* the atlases' copies run in the background: each is drawn once its copy is done */
    if (before < margin + DOSSIER_VRAM_MAX || font_dossier_load(pak_path) ||
        dossier_atlases_open()) {
        printf("DOSSIER: pause keeps the HUD fonts (VRAM %lu KB free)\n", (unsigned long)(pvr_mem_available() / 1024));
        menu_hud_dossier_close();
        return -1;
    }
    /* The entry format is one PVR register (PVR_PALETTE_CFG), shared with the in-level sun ramp (ARGB8888, level.c): write the 16 entries in the format in force and
     * never change it, or the sun would read as ARGB4444 after a pause. Only when no palette format is set yet (1555 / 565: nothing palettised is live then) take ARGB4444. */
    if ((PVR_GET(PVR_PALETTE_CFG) & 3u) != PVR_PAL_ARGB8888 && (PVR_GET(PVR_PALETTE_CFG) & 3u) != PVR_PAL_ARGB4444) pvr_set_pal_format(PVR_PAL_ARGB4444);
    mw_dossier_loaded = 1;
    menu_hud_dossier_palette();
    printf("DOSSIER: pause fonts in %lu ms, VRAM %lu -> %lu KB free\n", (unsigned long)(timer_ms_gettime64() - start), (unsigned long)(before / 1024), (unsigned long)(pvr_mem_available() / 1024));
    return 0;
}

/* One quad per glyph, as hud.c text_draw; texel edges on whole pixels at 100 %: Saira draws 1:1. */
static void dossier_text(mw_font_t font, int x, float baseline, const char *s, uint32_t argb, int pct) {
    const font_id_t id = menu_page_font(font, &pct);
    const int index = dossier_index(id);
    dossier_copy_pump();
    if (index >= dossier_copied)   /* its copy is not done: not drawn yet */
        return;
    const dossier_atlas_t *a = &dossier_atlas[index];
    const float k = (float)pct / 100.0f, aspect = hud_get_aspect();
    float pen = (float)x;
    pvr_prim(&a->header, sizeof(a->header));
    for (; *s; s++) {
        const font_glyph_t *g = font_glyph(id, (unsigned char)*s, NULL, NULL);
        if (!g) continue;
        if (g->w) {
            const float u0 = g->x / a->w, v0 = g->y / a->h, u1 = (g->x + g->w) / a->w, v1 = (g->y + g->h) / a->h;
            const float gx = 320.0f + (pen - g->origin_x * k - 320.0f) * aspect, gy = baseline - g->origin_y * k;
            const float sx = gx * hud_scale_x + hud_off, sy = gy * hud_scale, w = g->w * k * aspect * hud_scale_x, h = g->h * k * hud_scale;
            pvr_vertex_t v = {0};
            v.argb = argb; v.z = 2000.0f + hud_lift;
            v.flags = PVR_CMD_VERTEX; v.x = sx; v.y = sy; v.u = u0; v.v = v0; pvr_prim(&v, sizeof(v));
            v.x = sx + w; v.u = u1; pvr_prim(&v, sizeof(v));
            v.x = sx; v.y = sy + h; v.u = u0; v.v = v1; pvr_prim(&v, sizeof(v));
            v.flags = PVR_CMD_VERTEX_EOL; v.x = sx + w; v.u = u1; pvr_prim(&v, sizeof(v));
        }
        pen += g->advance * k;
    }
}
#else   /* DOSSIER v2 (Gouache, 2026-11-03): the Halo fonts; the Saira pause path compiles out (F-DOSSIER-SAIRA PARKED), menu_widgets.h MW_DOSSIER_SAIRA 1 brings it back */
void menu_hud_dossier_close(void) { mw_dossier_loaded = 0; }
#if SERIAL_VERBOSE
uintptr_t menu_hud_dossier_atlas(int i, uint32_t *bytes) { (void)i; *bytes = 0; return 0; }
#endif
int menu_hud_dossier_open(int paused, const char *pak_path) { (void)paused; (void)pak_path; return -1; }
void menu_hud_dossier_palette(void) {}

static int dossier_usable(void) {
    return 1;
}
#endif

static void hud_rect(void *user, int x, int y, int w, int h, uint32_t argb) {
    ((menu_hud_t *)user)->rect((float)x, (float)y, (float)w, (float)h, argb);
}

/* the text at a baseline that is not a whole pixel (the credits' scrolling lines: the quads' vertices take the fraction, the atlas is bilinear) */
void menu_hud_text_f(mw_font_t font, int x, float baseline, const char *s, uint32_t argb, int pct) {
    if (font == MW_FONT_SMALL) {   /* hud.c CELL_BASE 14 */
        if (pct == 100) hud_small_text((float)x, baseline - 14.0f, s, argb);
        else hud_small_text_scaled((float)x, baseline - 14.0f * (float)pct / 100.0f, s, (float)pct / 100.0f, argb);
        return;
    }
    hud_text((float)x, baseline - 14.0f * (float)pct / 100.0f, s, (float)pct / 150.0f, 100, argb);
}

/* The pause paks of Japanese hold only the glyphs of their pages, one list per font row (tools/assets/ja_pause_paks.py): a text with another glyph, the level's objective, is drawn and
 * measured whole by the HUD fonts and the level's glyph pool. The other paks hold every glyph a text can have. */
static int dossier_covers(mw_font_t font, const char *s) {
    int pct = 100;
    if (!dossier_usable())   /* a failed atlas copy: drawn and measured by the HUD fonts */
        return 0;
    return font_has_text(menu_page_font(font, &pct), s);
}

static void hud_line(void *user, mw_font_t font, int x, int baseline, const char *s, uint32_t argb, int pct) {
    (void)user;
#if MW_DOSSIER_SAIRA
    if (mw_dossier_text() && dossier_covers(font, s)) { dossier_text(font, x, (float)baseline, s, argb, pct); return; }   /* else the HUD's own glyphs: a text the Japanese pause pak lacks a glyph of (the objective) */
#endif
    menu_hud_text_f(font, x, (float)baseline, s, argb, pct);
}

static int hud_width(void *user, mw_font_t font, const char *s, int pct) {
    (void)user;
    if (mw_dossier_text() && dossier_covers(font, s)) { const font_id_t id = menu_page_font(font, &pct); return font_width_scaled(id, s, pct); }
    return font == MW_FONT_SMALL ? font_width_scaled(FONT_SMALL, s, pct) : (int)(hud_text_width(s, (float)pct / 150.0f) + 0.5f);
}

static void hud_grad(void *user, int x, int y, int w, int h, uint32_t argb_left, uint32_t argb_right) {
    ((menu_hud_t *)user)->grad((float)x, (float)y, (float)w, (float)h, argb_left, argb_right);
}

static void hud_glow(void *user, int x, int y, int w, int h) {   /* the HUD quads are drawn every frame: the pulse is free */
    ((menu_hud_t *)user)->rect((float)x, (float)y, (float)w, (float)h, ((uint32_t)mw_glow_alpha(timer_ms_gettime64()) << 24) | MW_ACCENT_RGB);
}

static void hud_layer(void *user, int up) {   /* a pop-up: its rects and letters in front of the page's (hud.h hud_lift) */
    (void)user;
    hud_lift = up ? HUD_POP_LIFT : 0.0f;
}

void menu_hud_sink(mw_sink_t *sink, menu_hud_t *state, menu_hud_rect_fn rect) {
    state->rect = rect;
    sink->user = state;
    sink->rect = hud_rect;
    sink->text = hud_line;
    sink->width = hud_width;
    sink->glow = hud_glow;
    sink->image = NULL;   /* the resident pause: no banners (VRAM for the gameplay), the text and chips only */
    sink->layer = hud_layer;
    sink->grad = NULL;
    state->grad = NULL;
}

void menu_hud_sink_grad(mw_sink_t *sink, menu_hud_t *state, menu_hud_rect_fn rect, menu_hud_grad_fn grad) {
    menu_hud_sink(sink, state, rect);
    if (grad) { state->grad = grad; sink->grad = hud_grad; }
}
