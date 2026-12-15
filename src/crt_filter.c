/* VIDEO FILTER (#155): the PVR half. src/crt_filter.h has the look, the departure and the numbers.
 * VRAM, made on the first draw after a PVR start, none at OFF: FLATSCREEN 128 B (its dot + line texture); DAD'S TV 128 B (T1) + 2,048 B (corner mask) + 8,192 B (band tile, only while
 * VRAM keeps CRT_BAND_RESERVE). A failed allocation leaves that part out.
 * TA a frame: FLATSCREEN 5 quads (20 vertices); DAD'S TV 9 + the head-switch 3, the dropout 1 (two frames now and then), the band 4 (4 s, about one roll in 30 s) = up to 17 quads, 68 vertices.
 * Fill: one full-screen multiply layer (both, as the old line quad), the band 2 x 36 rows, the head-switch 2 x 8 rows.
 * GRAMPA'S TV: all of DAD'S TV + the bleed map 8,192 B (4,096 B small; only while VRAM keeps
 * CRT_BLEED_RESERVE) + 2 full-screen layers (bleed, grain: the band tile, no VRAM more), 2 quads.
 * CPU: 30 map rows a frame (1,920 front-buffer reads, 3,840 under AA 2X), the row maths, the
 * smear's spots, one background copy of the rows made. RAM: ~46 B static, the map's RAM copy
 * (the map's size, heap, while the map exists), the stack (~2.4 KB in bleed_read).
 * At 320x240: + the trail, 1 full-screen additive layer textured from the front buffer (VRAM 0). */
#include <kos.h>
#include <malloc.h>
#include <string.h>
#include "crt_filter.h"
#include "dce_mem.h"
#include "vram_copy.h"

#define CRT_COPY_ALIGN 32u          /* the PVR DMA's source alignment */
#define CRT_BLEED_NEUTRAL 0x8410u   /* the bleed map's x1.0 texel */
#define CRT_BAND_INV (1.0f / CRT_BAND_TILE)   /* one band tile texel in u and v */
#define CRT_LINE_INV (1.0f / CRT_LINE_SIDE)   /* one line texture texel in u and v */
#define CRT_BLEED_V ((float)CRT_BLEED_ROWS / CRT_BLEED_TEX_ROWS)   /* bleed map rows in use, in v */

_Static_assert(CRT_BLEED_ROWS == 2u * CRT_BLEED_STEP, "a frame makes one half of the map");
_Static_assert(CRT_BLEED_TEX_ROWS > CRT_BLEED_ROWS, "the texture has the edge row");

/* The bleed map's halves, as a frame makes them and a copy carries them. */
enum {
    BLEED_HALF_TOP = 1,      /* rows 0 to CRT_BLEED_STEP - 1 */
    BLEED_HALF_BOTTOM = 2    /* rows CRT_BLEED_STEP to CRT_BLEED_ROWS - 1, and the edge row */
};

enum {
    BLEED_BUSY = -1,   /* the copy channel was busy: try again next frame */
    BLEED_NONE = 0,    /* no map at this size */
    BLEED_MADE = 1,
    BLEED_COPYING = 2  /* the map's copy runs in the background */
};

/* A texture part's state (line_ready, t1_ready, corner_ready, band_ready). */
enum {
    CRT_PART_UNTRIED = 0,
    CRT_PART_READY = 1,
    CRT_PART_NONE = 2,      /* left out until the next PVR start */
    CRT_PART_COPYING = 3    /* its copy runs: not drawn until it is done */
};

/* Whether a bleed map's copy may run in the background (a frame is drawn) or waits (a load). */
enum {
    CRT_COPY_WAIT = 0,
    CRT_COPY_IN_PLAY = 1
};

static int crt_mode;
static pvr_ptr_t line_mem, t1_mem, corner_mem, band_mem, bleed_mem;
static pvr_poly_hdr_t line_hdr, t1_hdr, haze_hdr, dark_hdr, corner_hdr, band_mul_hdr, band_add_hdr, bleed_hdr;
static uint8_t bleed_cols, bleed_tried, bleed_next;   /* #199 GRAMPA'S: the map's width (0: none), tried this PVR start, the next map row to read */
static float quad_z = CRT_Z;   /* #199: CRT_BLEED_Z while the early layers go in */
static float wobble[4][3];   /* #199: each corner's R G B gain now (from 0: the first frames fade in) */
static uint8_t line_ready, t1_ready, corner_ready, band_ready;   /* 1 made, 2 no VRAM: not tried again until the next PVR start */
static uint8_t crawl;   /* #199: the T1 pattern's phase, flips each frame */
static uint32_t flat_tick;   /* #155 FLATSCREEN: the 33 ms tick its flicker last stepped on */
/* b6 REC ROOM: the degauss (start ms, its peak, the next bump's ms, 1: start on the next read), the map read-back (1: it reads 0x8410 as written), the front buffer
 * read (1: a lit pixel seen this PVR start; frames read; the load row's sums), the trail (on this frame / the last, the front buffer it reads, its size). */
static uint32_t degauss_at, bump_at;
static float degauss_peak, dev_sum;
static uint8_t degauss_pending, untex_ok, fb_live, trail_on, trail_prev, trail_said;
static uint16_t bleed_frames, trail_w, trail_h;
static uint32_t dev_lit;
static pvr_ptr_t trail_fb;
/* Each texture part's background copy to its VRAM block. */
static vram_job_t line_job;
static vram_job_t t1_job;
static vram_job_t corner_job;
static vram_job_t band_job;
static vram_job_t bleed_job;
static uint8_t bleed_copy_cols;   /* the bleed map's width while its copy runs (0: none) */
static uint16_t *bleed_ram;   /* the bleed map's RAM copy, 32-byte aligned: rows are made here */
static uint8_t bleed_dirty;   /* map halves made but not yet copied to VRAM (BLEED_HALF_*) */
static uint8_t bleed_sending;   /* map halves the running row copy carries */
static uint16_t bleed_waits;    /* frames the rows waited for the copy channel, this map */
#define BLEED_WAITS_MAX 0xFFFFu

/* Drops the bleed map's RAM copy: its copy is stopped first. */
static void bleed_ram_free(void) {
    if (bleed_waits)
        printf("CRT: bleed rows waited %u frames for the copy channel\n", bleed_waits);
    bleed_waits = 0;
    vram_job_cancel(&bleed_job);
    free(bleed_ram);
    bleed_ram = NULL;
    bleed_dirty = 0;
    bleed_sending = 0;
}

/* Stops every part's copy: the PVR restart takes the blocks. */
static void crt_jobs_cancel(void) {
    vram_job_cancel(&line_job);
    vram_job_cancel(&t1_job);
    vram_job_cancel(&corner_job);
    vram_job_cancel(&band_job);
    vram_job_cancel(&bleed_job);
    bleed_copy_cols = 0;
}

void crt_filter_forget(void) {
    crt_jobs_cancel();
    bleed_ram_free();
    line_mem = t1_mem = corner_mem = band_mem = bleed_mem = NULL;
    line_ready = t1_ready = corner_ready = band_ready = 0;
    bleed_cols = bleed_tried = bleed_next = 0;
    trail_on = trail_prev = 0;
}
void crt_filter_set(int mode) {
    mode = mode >= 1 && mode <= 3 ? mode : 0;
    if (mode == 3 && crt_mode != 3) degauss_pending = 1;   /* b6: switched to REC ROOM: the set warms up */
    crt_mode = mode;
}   /* 1 FLATSCREEN, 2 DAD'S TV, 3 GRAMPA'S TV */
int crt_filter_mode(void) { return crt_mode; }

static void cxt_over(pvr_poly_cxt_t *c) {
    c->gen.culling = PVR_CULLING_NONE;
    c->depth.comparison = PVR_DEPTHCMP_ALWAYS;
    c->depth.write = PVR_DEPTHWRITE_DISABLE;
}

/* A texture part that cannot be made or copied: its VRAM block, if any, is freed and the part
   left out. */
static void texture_drop(pvr_ptr_t *mem, const char *what, const char *why) {
    printf("CRT: %s texture %s, left out\n", what, why);
    if (*mem)
        pvr_mem_free(*mem);
    *mem = NULL;
}

/* Starts the copy of a made texture px (32-byte aligned; the job frees it) into its VRAM
   block: *ready is CRT_PART_COPYING while it runs. A busy copy channel keeps the block and
   clears *ready, so a later frame makes it again; a failed start drops the part. */
static void texture_start(pvr_ptr_t *mem, uint8_t *ready, vram_job_t *job, void *px,
                          uint32_t bytes, const char *what) {
    const int got = vram_job_start(job, *mem, px, bytes, px);
    if (got == VRAM_COPY_RUNNING) {
        *ready = CRT_PART_COPYING;
        return;
    }
    free(px);
    if (got == VRAM_COPY_BUSY) {
        *ready = CRT_PART_UNTRIED;
        return;
    }
    texture_drop(mem, what, "copy failed");
}

/* 1 once the copy texture_start began is done. A failed copy drops the part (*ready
   CRT_PART_NONE). */
static int texture_done(pvr_ptr_t *mem, uint8_t *ready, vram_job_t *job, const char *what) {
    const int state = vram_job_poll(job);
    if (state == VRAM_JOB_DONE)
        return 1;
    if (state == VRAM_JOB_RUNNING)
        return 0;
    *ready = CRT_PART_NONE;
    texture_drop(mem, what, "copy failed");
    return 0;
}

#define CRT_LINE_BYTES (CRT_LINE_SIDE * CRT_LINE_SIDE * sizeof(uint16_t))
#define CRT_CORNER_BYTES (CRT_CORNER_SIDE * CRT_CORNER_SIDE * sizeof(uint16_t))
#define CRT_BAND_BYTES (CRT_BAND_TILE * CRT_BAND_TILE * sizeof(uint16_t))

/* The frame x the texel texture: FLATSCREEN's dots + lines (crt_flat_texel) or DAD'S TV's T1. */
static void line_texels(uint16_t *px, int t1) {
    for (unsigned y = 0; y < CRT_LINE_SIDE; y++) {
        for (unsigned x = 0; x < CRT_LINE_SIDE; x++) {
            uint16_t texel = crt_flat_texel(x, y);
            if (t1)
                texel = crt_t1_texel(x, y);
            px[y * CRT_LINE_SIDE + x] = texel;
        }
    }
}

/* The line texture's VRAM block (0: no VRAM, the part is left out). */
static int line_vram(pvr_ptr_t *mem, const char *what) {
    *mem = pvr_mem_malloc(CRT_LINE_BYTES);
    if (!*mem)
        return 0;
#if SERIAL_VERBOSE
    printf("CRT: %s texture %u B at %08lx, %lu KB free\n", what, (unsigned)CRT_LINE_BYTES,
           (unsigned long)(uintptr_t)*mem, (unsigned long)(pvr_mem_available() / 1024u));
#else
    (void)what;
#endif
    return 1;
}

/* Makes the line texture in a new RAM buffer and starts its copy. */
static void line_start(pvr_ptr_t *mem, uint8_t *ready, vram_job_t *job, int t1,
                       const char *what) {
    *ready = CRT_PART_NONE;
    uint16_t *px = memalign(CRT_COPY_ALIGN, CRT_LINE_BYTES);
    if (!px) {
        texture_drop(mem, what, "no RAM to make it");
        return;
    }
    line_texels(px, t1);
    if (!*mem && !line_vram(mem, what)) {   /* a busy copy channel last time kept the block */
        free(px);
        return;
    }
    texture_start(mem, ready, job, px, (uint32_t)CRT_LINE_BYTES, what);
}

/* The line texture's multiply header, and the colour-only headers (no VRAM). */
static void line_headers(pvr_ptr_t mem, pvr_poly_hdr_t *hdr) {
    pvr_poly_cxt_t c;
    pvr_poly_cxt_txr(&c, PVR_LIST_TR_POLY, PVR_TXRFMT_ARGB4444 | PVR_TXRFMT_NONTWIDDLED,
                     CRT_LINE_SIDE, CRT_LINE_SIDE, mem, PVR_FILTER_NONE);   /* each row exact */
    cxt_over(&c);
    c.gen.shading = PVR_SHADE_GOURAUD;
    c.blend.src = PVR_BLEND_DESTCOLOR;
    c.blend.dst = PVR_BLEND_ZERO;
    c.txr.env = PVR_TXRENV_MODULATE;
    pvr_poly_compile(hdr, &c);
    pvr_poly_cxt_col(&c, PVR_LIST_TR_POLY);   /* the haze, the dropout: vertex colour, added */
    cxt_over(&c);
    c.gen.shading = PVR_SHADE_GOURAUD;
    c.blend.src = PVR_BLEND_SRCALPHA;
    c.blend.dst = PVR_BLEND_ONE;
    pvr_poly_compile(&haze_hdr, &c);
    c.blend.dst = PVR_BLEND_INVSRCALPHA;   /* the head-switch: black over */
    pvr_poly_compile(&dark_hdr, &c);
}

/* The frame x the texel (x the corners' flicker: DAD'S TV), made and copied on first use;
   1 once its copy is done and its headers made. */
static int tex_make(pvr_ptr_t *mem, uint8_t *ready, pvr_poly_hdr_t *hdr, int t1) {
    vram_job_t *job = &line_job;
    const char *what = "FLATSCREEN";
    if (t1) {
        job = &t1_job;
        what = "T1";
    }
    if (*ready == CRT_PART_UNTRIED && vram_channel_free())
        line_start(mem, ready, job, t1, what);
    if (*ready != CRT_PART_COPYING)
        return *ready == CRT_PART_READY;
    if (!texture_done(mem, ready, job, what))
        return 0;
    line_headers(*mem, hdr);
    *ready = CRT_PART_READY;
    return 1;
}

/* Makes the corner mask in a new RAM buffer and starts its copy. */
static void corner_start(void) {
    corner_ready = CRT_PART_NONE;
    uint16_t *px = memalign(CRT_COPY_ALIGN, CRT_CORNER_BYTES);
    if (!px) {
        texture_drop(&corner_mem, "corner", "no RAM to make it");
        return;
    }
    for (unsigned y = 0; y < CRT_CORNER_SIDE; y++) {
        for (unsigned x = 0; x < CRT_CORNER_SIDE; x++)
            px[y * CRT_CORNER_SIDE + x] = crt_corner_texel(x, y);
    }
    if (!corner_mem)   /* a busy copy channel last time kept the block */
        corner_mem = pvr_mem_malloc(CRT_CORNER_BYTES);
    if (!corner_mem) {
        free(px);
        return;
    }
    texture_start(&corner_mem, &corner_ready, &corner_job, px, (uint32_t)CRT_CORNER_BYTES,
                  "corner");
}

static void corner_header(void) {
    pvr_poly_cxt_t c;
    pvr_poly_cxt_txr(&c, PVR_LIST_TR_POLY, PVR_TXRFMT_ARGB4444 | PVR_TXRFMT_NONTWIDDLED,
                     CRT_CORNER_SIDE, CRT_CORNER_SIDE, corner_mem, PVR_FILTER_BILINEAR);
    cxt_over(&c);
    c.blend.src = PVR_BLEND_SRCALPHA;
    c.blend.dst = PVR_BLEND_INVSRCALPHA;
    c.txr.env = PVR_TXRENV_MODULATEALPHA;
    c.txr.uv_clamp = PVR_UVCLAMP_UV;
    pvr_poly_compile(&corner_hdr, &c);
}

/* The corner mask, made and copied on first use; 1 once its copy is done. */
static int corner_make(void) {
    if (corner_ready == CRT_PART_UNTRIED && vram_channel_free())
        corner_start();
    if (corner_ready != CRT_PART_COPYING)
        return corner_ready == CRT_PART_READY;
    if (!texture_done(&corner_mem, &corner_ready, &corner_job, "corner"))
        return 0;
    corner_header();
    corner_ready = CRT_PART_READY;
    return 1;
}

static int band_vram(size_t bytes) {
    if (pvr_mem_available() >= CRT_BAND_RESERVE && (band_mem = pvr_mem_malloc(bytes)))
        return 1;
    printf("CRT: tracking band off, VRAM %lu KB free\n",
           (unsigned long)(pvr_mem_available() / 1024u));
    return 0;
}

/* The whole tile is made in one aligned RAM buffer, which its copy job frees. */
static void band_fill(size_t bytes) {
    uint16_t *px = memalign(CRT_COPY_ALIGN, bytes);
    if (!px) {
        texture_drop(&band_mem, "band", "no RAM to make it");
        return;
    }
    for (unsigned y = 0; y < CRT_BAND_TILE; y++)
        for (unsigned x = 0; x < CRT_BAND_TILE; x++)
            px[y * CRT_BAND_TILE + x] = crt_band_texel(x, y);
    texture_start(&band_mem, &band_ready, &band_job, px, (uint32_t)bytes, "band");
}

/* The band's VRAM block (kept from a busy copy channel last time) and its copy started. */
static void band_start(void) {
    band_ready = CRT_PART_NONE;
    if (!band_mem && !band_vram(CRT_BAND_BYTES))
        return;
    band_fill(CRT_BAND_BYTES);
}

/* The multiply header lerps the frame toward the noise by the vertex grey a, its offset colour
   adding back 1 - a (frame x (a x noise + 1 - a)); the add header puts the sparks on by the
   vertex alpha. */
static void band_headers(void) {
    pvr_poly_cxt_t c;
    pvr_poly_cxt_txr(&c, PVR_LIST_TR_POLY, PVR_TXRFMT_ARGB4444 | PVR_TXRFMT_NONTWIDDLED,
                     CRT_BAND_TILE, CRT_BAND_TILE, band_mem, PVR_FILTER_NONE);
    cxt_over(&c);
    c.gen.shading = PVR_SHADE_GOURAUD;
    c.gen.specular = PVR_SPECULAR_ENABLE;
    c.blend.src = PVR_BLEND_DESTCOLOR;
    c.blend.dst = PVR_BLEND_ZERO;
    c.txr.env = PVR_TXRENV_MODULATE;
    pvr_poly_compile(&band_mul_hdr, &c);
    c.gen.specular = PVR_SPECULAR_DISABLE;
    c.blend.src = PVR_BLEND_SRCALPHA;
    c.blend.dst = PVR_BLEND_ONE;
    c.txr.env = PVR_TXRENV_MODULATEALPHA;
    pvr_poly_compile(&band_add_hdr, &c);
}

/* The band's noise tile, only while VRAM keeps the reserve + the tile (said once a PVR start
   when it does not); 1 once its copy is done. */
static int band_make(void) {
    if (band_ready == CRT_PART_UNTRIED && vram_channel_free())
        band_start();
    if (band_ready != CRT_PART_COPYING)
        return band_ready == CRT_PART_READY;
    if (!texture_done(&band_mem, &band_ready, &band_job, "band"))
        return 0;
    band_headers();
    band_ready = CRT_PART_READY;
    return 1;
}

/* One quad: corners (x0, y0) (x1, y1), uv (u0, v0) (u1, v1) (the bottom row's u moved by du: the band's slant), a colour and an offset colour a corner
 * (top-left, top-right, bottom-left, bottom-right; off NULL: none). */
static void quad_o(const pvr_poly_hdr_t *h, float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1, float du, const uint32_t argb[4], const uint32_t *off) {
    pvr_prim((void *)h, sizeof(*h));
    pvr_vertex_t v = { 0 };
    v.z = quad_z;
    v.flags = PVR_CMD_VERTEX; v.x = x0; v.y = y0; v.u = u0; v.v = v0; v.argb = argb[0]; v.oargb = off ? off[0] : 0u; pvr_prim(&v, sizeof(v));
    v.x = x1; v.u = u1; v.argb = argb[1]; v.oargb = off ? off[1] : 0u; pvr_prim(&v, sizeof(v));
    v.x = x0; v.y = y1; v.u = u0 + du; v.v = v1; v.argb = argb[2]; v.oargb = off ? off[2] : 0u; pvr_prim(&v, sizeof(v));
    v.flags = PVR_CMD_VERTEX_EOL; v.x = x1; v.u = u1 + du; v.argb = argb[3]; v.oargb = off ? off[3] : 0u; pvr_prim(&v, sizeof(v));
}
static void quad(const pvr_poly_hdr_t *h, float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1, const uint32_t argb[4]) {
    quad_o(h, x0, y0, x1, y1, u0, v0, u1, v1, 0.0f, argb, NULL);
}

static uint32_t grey(unsigned a, unsigned g) { return (uint32_t)a << 24 | g << 16 | g << 8 | g; }

/* #199: a noise strip of the band tile from y0 to y1, its strength a0 at the top and a1 at the bottom (0..255), its noise rows from v0 (texels at 480 lines). */
static void band_strip(float x0, float x1, float y0, float y1, float s, float v0, unsigned a0, unsigned a1, int sparks) {
    const float rows = (y1 - y0) / s, u1 = (x1 - x0) / s;
    const uint32_t col[4] = { grey(255u, a0), grey(255u, a0), grey(255u, a1), grey(255u, a1) }, off[4] = { grey(0u, 255u - a0), grey(0u, 255u - a0), grey(0u, 255u - a1), grey(0u, 255u - a1) };
    const float k = CRT_BAND_INV;
    quad_o(&band_mul_hdr, x0, y0, x1, y1, 0.0f, v0 * k, u1 * k, (v0 + rows) * k, rows * CRT_BAND_SLANT * k, col, off);
    if (!sparks) return;
    const uint32_t add[4] = { grey(a0, 255u), grey(a0, 255u), grey(a1, 255u), grey(a1, 255u) };
    quad_o(&band_add_hdr, x0, y0, x1, y1, 0.0f, v0 * k, u1 * k, (v0 + rows) * k, rows * CRT_BAND_SLANT * k, add, NULL);
}

/* #199 DAD'S TV's moments: the band, the head-switch, a dropout. */
static void dads_moments(float x0, float x1, float h, float s, uint32_t ms) {
    const int band = band_make();
    const uint32_t frame_rnd = crt_hash(ms >> 4, 0x7a9eu);
    const uint32_t roll = ms / CRT_BAND_PERIOD_MS, in = ms % CRT_BAND_PERIOD_MS;
    if (band && in < CRT_BAND_ON_MS && crt_hash(roll, 0x5eedu) % CRT_BAND_ODDS == 0u) {   /* rolls down from a start row picked by the roll */
        const float half = CRT_BAND_ROWS * 0.5f * s;
        const float yc = (float)(crt_hash(roll, 0xb4du) % 300u + 60u) * s + (float)in * (CRT_BAND_SPEED / 1000.0f) * s;
        const float v0 = (float)(frame_rnd & 63u);
        if (yc + half < h) {
            band_strip(x0, x1, yc - half, yc, s, v0, 0u, 255u, 1);
            band_strip(x0, x1, yc, yc + half, s, v0 + CRT_BAND_ROWS * 0.5f, 255u, 0u, 1);
        }
    }
    const float hy = h - CRT_HEAD_ROWS * s;   /* the head-switch */
    const uint32_t dark = (uint32_t)CRT_HEAD_DARK << 24, edge = (uint32_t)CRT_HEAD_EDGE << 24;
    const uint32_t d4[4] = { dark, dark, dark, dark }, e4[4] = { edge, edge, edge, edge };
    quad(&dark_hdr, x0, hy, x1, h, 0, 0, 0, 0, d4);
    quad(&dark_hdr, x0, hy - s, x1, hy, 0, 0, 0, 0, e4);
    if (band) band_strip(x0, x1, hy, h, s, (float)((frame_rnd >> 8) & 63u), 255u, 255u, 0);
    const uint32_t slot = ms / CRT_DROP_SLOT_MS, drop = crt_dropout(slot);
    if (drop && ms % CRT_DROP_SLOT_MS < CRT_DROP_MS) {   /* one thin white line: its row, start and span from the slot's hash */
        const float y = (float)(drop % 320u + 80u) * s, xs = x0 + (float)((drop >> 9) % 280u + 40u) * s, len = (float)((drop >> 18) % 140u + 120u) * s;
        const uint32_t wv = (uint32_t)CRT_DROP_ALPHA << 24 | 0xffffffu, w4[4] = { wv, wv, wv, wv };
        quad(&haze_hdr, xs, y, xs + len < x1 ? xs + len : x1, y + (s < 1.0f ? 1.0f : s), 0, 0, 0, 0, w4);
    }
}

/* A bleed map copy that did not start (VRAM_COPY_BUSY or VRAM_COPY_FAILED): a busy channel
   frees the block and says BLEED_BUSY; a failed copy frees it and says BLEED_NONE. The RAM
   copy goes with it. */
static int bleed_unstarted(int got) {
    bleed_ram_free();
    if (got == VRAM_COPY_FAILED) {
        texture_drop(&bleed_mem, "REC ROOM map", "copy failed");
        return BLEED_NONE;
    }
    pvr_mem_free(bleed_mem);
    bleed_mem = NULL;
    return BLEED_BUSY;
}

/* The map's copy from its RAM copy started in the background: BLEED_COPYING while it runs. */
static int bleed_start(size_t bytes) {
    const int got = vram_job_start_lazy(&bleed_job, bleed_mem, bleed_ram, (uint32_t)bytes,
                                        NULL);
    if (got == VRAM_COPY_RUNNING)
        return BLEED_COPYING;
    return bleed_unstarted(got);
}

/* The whole neutral map made in its RAM copy (kept while the map exists) and copied once: in
   the background in play (BLEED_COPYING), waited for at a load. */
static int bleed_fill(size_t bytes, int in_play) {
    bleed_ram = memalign(CRT_COPY_ALIGN, bytes);
    if (!bleed_ram) {
        texture_drop(&bleed_mem, "REC ROOM map", "no RAM to make it");
        return BLEED_NONE;
    }
    const size_t texels = bytes / sizeof(*bleed_ram);
    for (size_t i = 0; i < texels; i++)   /* a load-time pattern fill, not a memset */
        bleed_ram[i] = CRT_BLEED_NEUTRAL;
    if (in_play)
        return bleed_start(bytes);
    const int got = vram_copy(bleed_mem, bleed_ram, (uint32_t)bytes);
    if (got == VRAM_COPY_DONE)
        return BLEED_MADE;
    return bleed_unstarted(got);
}

/* The bleed map of `cols` cells across, once its neutral texels are in VRAM: its header, the
   read-back check and the switch-on. */
static void bleed_setup(unsigned cols) {
    pvr_poly_cxt_t c;
    pvr_poly_cxt_txr(&c, PVR_LIST_TR_POLY, PVR_TXRFMT_RGB565 | PVR_TXRFMT_NONTWIDDLED, cols,
                     CRT_BLEED_TEX_ROWS, bleed_mem, PVR_FILTER_BILINEAR);
    cxt_over(&c);
    /* frame x texel + texel x frame: the frame x 2 x the texel (0x8410 x the vertex colour
       = 1.0) */
    c.blend.src = PVR_BLEND_DESTCOLOR;
    c.blend.dst = PVR_BLEND_DESTCOLOR;
    c.txr.env = PVR_TXRENV_MODULATE;
    c.txr.uv_clamp = PVR_UVCLAMP_UV;   /* the map's edges do not wrap */
    pvr_poly_compile(&bleed_hdr, &c);
    bleed_cols = (uint8_t)cols;
    bleed_next = 0;
    bleed_dirty = 0;
    bleed_sending = 0;
    /* the CPU reads the map back as written (else the older, damped strength) */
    const uint16_t back = *(const volatile uint16_t *)bleed_mem;
    untex_ok = back == CRT_BLEED_NEUTRAL;
    if (!untex_ok)
        printf("CRT: REC ROOM map read-back %04x, not 8410: bleed at %.1f\n", back,
               (double)CRT_BLEED_STRENGTH_OLD);
    degauss_pending = 1;   /* a load (a new PVR start) switches the set on */
    fb_live = 0;
    trail_said = 0;
    bleed_frames = 0;
    dev_sum = 0.0f;
    dev_lit = 0;
}

/* The bleed map of `cols` cells across, neutral (0x8410: x1.0) until the first strips are
   read, while VRAM keeps the reserve after it. */
static int bleed_alloc(unsigned cols, int in_play) {
    const size_t bytes = cols * CRT_BLEED_TEX_ROWS * 2u;
    if (pvr_mem_available() < CRT_BLEED_RESERVE + bytes)
        return BLEED_NONE;
    if (!(bleed_mem = pvr_mem_malloc(bytes)))
        return BLEED_NONE;
    const int filled = bleed_fill(bytes, in_play);
    if (filled == BLEED_COPYING)
        bleed_copy_cols = (uint8_t)cols;
    if (filled != BLEED_MADE)
        return filled;
    bleed_setup(cols);
    return BLEED_MADE;
}

/* The map at 64 cells, else 32 (a busy copy channel tries no smaller map). */
static int bleed_try(int in_play) {
    const int big = bleed_alloc(CRT_BLEED_COLS, in_play);
    if (big != BLEED_NONE)
        return big;
    return bleed_alloc(CRT_BLEED_COLS / 2u, in_play);
}

/* A bleed map try in play: a busy channel tries again next frame, no map says so once. */
static void bleed_tried_in_play(int got) {
    if (got == BLEED_BUSY) {
        bleed_tried = 0;
        return;
    }
    if (got == BLEED_NONE)
        printf("CRT: REC ROOM colour map off, VRAM %lu KB free: AERIALS look\n",
               (unsigned long)(pvr_mem_available() / 1024u));
}

/* The map's background copy: set up once it is done; a failed copy drops the map and tries
   the small one, as a failed copy at the try did. */
static void bleed_settle(void) {
    const int state = vram_job_poll(&bleed_job);
    if (state == VRAM_JOB_RUNNING)
        return;
    const unsigned cols = bleed_copy_cols;
    bleed_copy_cols = 0;
    if (state == VRAM_JOB_DONE) {
        bleed_setup(cols);
        return;
    }
    bleed_ram_free();
    texture_drop(&bleed_mem, "REC ROOM map", "copy failed");
    int got = BLEED_NONE;
    if (cols == CRT_BLEED_COLS)
        got = bleed_alloc(CRT_BLEED_COLS / 2u, CRT_COPY_IN_PLAY);
    bleed_tried_in_play(got);
}

void crt_filter_load(uint32_t (*fit)(void)) {
    if (crt_mode != 3 || bleed_tried) return;
    bleed_tried = 1;
    uint32_t saved = 0;
    int got = bleed_try(CRT_COPY_WAIT);   /* a load: no frame is drawn */
    if (got == BLEED_NONE && fit && (saved = fit()))
        got = bleed_try(CRT_COPY_WAIT);
    if (got == BLEED_BUSY) {   /* the first early draw tries again */
        bleed_tried = 0;
        return;
    }
    const int ok = got == BLEED_MADE;
    if (!ok) printf("CRT: REC ROOM colour map off, VRAM %lu KB free: AERIALS look\n", (unsigned long)(pvr_mem_available() / 1024u));
    else if (saved) printf("CRT: REC ROOM colour map %u KB after one texture fit step (%lu KB), %lu KB free\n", (unsigned)bleed_cols / 8u, (unsigned long)(saved / 1024u),
                           (unsigned long)(pvr_mem_available() / 1024u));
    else printf("CRT: REC ROOM colour map %u KB, %lu KB free\n", (unsigned)bleed_cols / 8u, (unsigned long)(pvr_mem_available() / 1024u));
}

/* #199 GRAMPA'S: CRT_BLEED_STEP map rows from the frame on screen (the scan-out register PVR_FB_ADDR, a 32-bit view offset as KOS vid_set_start writes it; b8: KOS
 * pvr_get_front_buffer hands the half-drawn render target while a render runs, b7 log; as level.c sun_probe_read), one sample a cell at its centre (AA 2X: the two halves of the screen pixel, one 32-bit read). b6: each sample divided by the multiply that frame drew
 * on it (the map texel read back, the trail's compensation), so the ratio sees the scene and not its own bleed, then half way from that texel (host check on a30 / a10:
 * the swing a frame 0.45 at 1.0 undivided, 0.01 divided, 0.002 eased; b5's 0.6: 0.014); the smear and the degauss multiply in; one load row. */
#if defined(SERIAL_VERBOSE) && SERIAL_VERBOSE
/* PARITYTEST, one row a load: the lit share of a 64 x 60 sample of the visible fb_w x fb_h at the offset the read uses (b8: the scan-out one), at the scan-out
 * register's (PVR_FB_ADDR, what the TV shows) and at the render target's (PVR_RENDER_ADDR), with the offsets: which buffer is lit, and whether the read's is one. */
static __attribute__((noinline)) unsigned fb_lit(uintptr_t off, unsigned fb_w, unsigned fb_h) {
    const volatile uint16_t *p = (const volatile uint16_t *)((uintptr_t)PVR_RAM_BASE + (off & 0x7fffffu));
    unsigned n = 0;
    for (unsigned y = 0; y < 60u; y++)
        for (unsigned x = 0; x < 64u; x++) n += p[(fb_h * y / 60u) * fb_w + fb_w * x / 64u] != 0u;
    return n * 100u / 3840u;
}
static __attribute__((noinline)) void fb_where(unsigned fb_w, unsigned fb_h, uintptr_t read) {
    const uintptr_t shown = PVR_GET(PVR_FB_ADDR) & 0xffffffu, target = PVR_GET(PVR_RENDER_ADDR) & 0xffffffu;
    printf("CRT: REC ROOM frames %ux%u: read %06lx %u%% lit, shown %06lx %u%%, render target %06lx %u%%\n", fb_w, fb_h, (unsigned long)read, fb_lit(read, fb_w, fb_h),
           (unsigned long)shown, fb_lit(shown, fb_w, fb_h), (unsigned long)target, fb_lit(target, fb_w, fb_h));
}
#endif

/* Out of line: inlined into bleed_read they ran the SH-4 compiler out of registers (an internal error in reload). */
static __attribute__((noinline)) unsigned smear_spots(float t, float amp, float wob, crt_spot_t *s) { return crt_smear_spots(t, amp, wob, s); }
static __attribute__((noinline)) void smear_row(unsigned r, unsigned n, const crt_spot_t *s, unsigned ns, float t, float amp, float (*fx)[3]) { crt_smear_row(r, n, s, ns, t, amp, fx); }

/* Before a frame's rows are made: the last row copy, if still running or stopped, gives its
   halves back to the next copy, so no copy reads a row while it is rewritten. */
static void bleed_claim(void) {
    const int state = vram_job_poll(&bleed_job);
    if (state == VRAM_JOB_RUNNING)
        vram_job_cancel(&bleed_job);
    if (state == VRAM_JOB_RUNNING || state == VRAM_JOB_FAILED)
        bleed_dirty |= bleed_sending;
    bleed_sending = 0;
}

/* The map half that starts at row first. */
static uint8_t bleed_half(unsigned first) {
    if (first < CRT_BLEED_STEP)
        return BLEED_HALF_TOP;
    return BLEED_HALF_BOTTOM;
}

/* The bilinear edge below the last row: row CRT_BLEED_ROWS, a copy of the row above it. */
static void bleed_edge_row(uint16_t *last, unsigned cols) {
    shz_memcpy32(last + cols, last, cols * sizeof(*last));   /* 64 or 128 B, 32-aligned rows */
}

/* One background copy of every half made and not yet in VRAM (rows contiguous: the top half
   starts at row 0, the bottom half ends with the edge row). A busy channel keeps them dirty
   for the next frame. */
static void bleed_send(unsigned first, unsigned cols) {
    bleed_dirty |= bleed_half(first);
    unsigned top = CRT_BLEED_STEP;
    unsigned end = CRT_BLEED_STEP;
    if (bleed_dirty & BLEED_HALF_TOP)
        top = 0;
    if (bleed_dirty & BLEED_HALF_BOTTOM)
        end = CRT_BLEED_ROWS + 1u;
    const uint32_t row_bytes = cols * sizeof(*bleed_ram);
    uint8_t *vram = (uint8_t *)bleed_mem + top * row_bytes;
    const int got = vram_job_start_lazy(&bleed_job, vram, bleed_ram + top * cols,
                                        (end - top) * row_bytes, NULL);
    if (got == VRAM_COPY_BUSY && bleed_waits < BLEED_WAITS_MAX)
        bleed_waits++;
    if (got != VRAM_COPY_RUNNING)
        return;
    bleed_sending = bleed_dirty;
    bleed_dirty = 0;
}

static void bleed_read(unsigned fb_w, unsigned fb_h, int aa) {
    const unsigned cols = bleed_cols, step_x = fb_w / cols;
    const uintptr_t frame = PVR_GET(PVR_FB_ADDR) & (PVR_RAM_SIZE - 1u);   /* the frame on screen (b8, #199), never the half-drawn render target */
    const volatile uint16_t *fb = (const volatile uint16_t *)((uintptr_t)PVR_RAM_BASE + frame);
    const unsigned first = bleed_next;
    bleed_claim();
    const float shift = CRT_BLEED_SHIFT_PX * (1.0f / 640.0f) * (float)cols;
    const uint32_t ms = (uint32_t)timer_ms_gettime64();
    if (degauss_pending || (int32_t)(ms - bump_at) >= 0) {   /* the switch-on, else the rare bump */
        degauss_peak = degauss_pending ? 1.0f : CRT_DEGAUSS_BUMP;
        degauss_pending = 0;
        degauss_at = ms;
        bump_at = ms + CRT_DEGAUSS_GAP_MS + crt_hash(ms, 0xd6a5u) % CRT_DEGAUSS_GAP_MS;
    }
    float amp, wob;
    crt_degauss((float)(ms - degauss_at) * 0.001f, degauss_peak, &amp, &wob);
    const float t = (float)(ms % 3600000u) * (0.001f * CRT_SMEAR_SPEED);   /* the smear's clock (b7: 15 %); an hour's wrap: one odd frame */
    crt_spot_t spots[CRT_SMEAR_MAX];
    const unsigned ns = smear_spots(t, amp, wob, spots);
    const float inv_comp[3] = { trail_prev ? 247.0f / 173.0f : 1.0f, trail_prev ? 251.0f / 191.0f : 1.0f, trail_prev ? 247.0f / 206.0f : 1.0f };   /* the trail frame's map was dimmer */
    const float strength = untex_ok ? CRT_BLEED_STRENGTH : CRT_BLEED_STRENGTH_OLD;
    float c[CRT_BLEED_COLS][3], fx[CRT_BLEED_COLS][3];
    uint16_t was[CRT_BLEED_COLS];
    unsigned lit = 0;
    float dev = 0.0f;
    for (unsigned k = 0; k < CRT_BLEED_STEP; k++) {
        const unsigned r = bleed_next;
        bleed_next = (uint8_t)(r + 1u < CRT_BLEED_ROWS ? r + 1u : 0u);
        uint16_t *out = bleed_ram + r * cols;   /* the row in the map's RAM copy */
        const volatile uint16_t *row = fb + (fb_h * r / CRT_BLEED_ROWS + fb_h / (2u * CRT_BLEED_ROWS)) * fb_w;
        for (unsigned x = 0; x < cols; x++) {
            const unsigned px = step_x * x + step_x / 2u;
            if (aa) {
                const uint32_t two = *(const volatile uint32_t *)(row + (px & ~1u));
                float b[3];
                crt_rgb565((uint16_t)two, c[x]);
                crt_rgb565((uint16_t)(two >> 16), b);
                for (unsigned ch = 0; ch < 3; ch++) c[x][ch] = (c[x][ch] + b[ch]) * 0.5f;
                lit += two != 0u;
            } else {
                const uint16_t p = row[px];
                crt_rgb565(p, c[x]);
                lit += p != 0u;
            }
            if (untex_ok) {
                float m[3];
                was[x] = out[x];
                crt_bleed_untexel(was[x], m);
                for (unsigned ch = 0; ch < 3; ch++) c[x][ch] *= shz_invf(m[ch] > 0.05f ? m[ch] : 0.05f) * inv_comp[ch];
            }
        }
        smear_row(r, cols, spots, ns, t, amp, fx);
        dev += crt_bleed_row(c, cols, shift, strength, (const float (*)[3])fx, out);
        if (untex_ok) {
            for (unsigned x = 0; x < cols; x++)
                out[x] = crt_bleed_ease(out[x], was[x]);
        }
        if (r + 1u == CRT_BLEED_ROWS)
            bleed_edge_row(out, cols);
    }
    bleed_send(first, cols);
    if (lit) fb_live = 1;
    if (bleed_frames > CRT_TRAIL_GUARD) return;
    const uint16_t f = bleed_frames++;
    if (f == 180u || f == 181u) { dev_sum += dev; dev_lit += lit; }   /* 3 s in (the degauss is gone): one whole map, its two halves */
    if (f == 182u)   /* one row a load: proves the read is live on the hardware */
        printf("CRT: REC ROOM map live: mean change %.3f, %lu%% of cells lit, read-back %s\n", (double)(dev_sum * shz_invf(3.0f * (float)(CRT_BLEED_ROWS * cols))),
               (unsigned long)(dev_lit * 100u / (CRT_BLEED_ROWS * cols)), untex_ok ? "on" : "off");
    if (f == CRT_TRAIL_GUARD && !fb_live) printf("CRT: REC ROOM front buffer read black for %u frames: trail off\n", CRT_TRAIL_GUARD);
#if defined(SERIAL_VERBOSE) && SERIAL_VERBOSE
    if (f == CRT_TRAIL_GUARD) fb_where(fb_w, fb_h, frame);   /* PARITYTEST: where the frames really are (b6: the read 0 % lit on every load) */
#endif
}

/* b6 REC ROOM at 320x240: last frame added once, CRT_TRAIL_PX right, warm (CRT_TRAIL_ARGB), the front buffer read in place as an X32 stride texture (as level.c FBPROBE;
 * the stride register is global: FBPROBE, PARITYTEST only, sets the same width). Under the mask and the corners: they stay clean. */
static void trail_draw(float x0, float w, float h) {
    const unsigned tw = trail_w <= 512u ? 512u : 1024u, th = trail_h <= 256u ? 256u : 512u;
    pvr_poly_cxt_t c;
    pvr_poly_hdr_t hdr;
    pvr_txr_set_stride(trail_w);
    pvr_poly_cxt_txr(&c, PVR_LIST_TR_POLY, PVR_TXRFMT_RGB565 | PVR_TXRFMT_NONTWIDDLED | PVR_TXRFMT_X32_STRIDE, tw, th, trail_fb, PVR_FILTER_BILINEAR);
    cxt_over(&c);
    c.blend.src = PVR_BLEND_ONE;   /* added: the vertex colour carries the 0.30 and the tint */
    c.blend.dst = PVR_BLEND_ONE;
    c.txr.env = PVR_TXRENV_MODULATE;
    pvr_poly_compile(&hdr, &c);
    static const uint32_t warm[4] = { CRT_TRAIL_ARGB, CRT_TRAIL_ARGB, CRT_TRAIL_ARGB, CRT_TRAIL_ARGB };
    const float dx = CRT_TRAIL_PX * w * shz_invf((float)trail_w);
    quad(&hdr, x0 + dx, 0.0f, x0 + w, h, 0.0f, 0.0f, ((float)trail_w - CRT_TRAIL_PX) * shz_invf((float)tw), (float)trail_h * shz_invf((float)th), warm);
#if defined(SERIAL_VERBOSE) && SERIAL_VERBOSE
    if (!trail_said) {   /* PARITYTEST: once a load, the view it reads */
        trail_said = 1;
        printf("CRT: REC ROOM trail on, front buffer %ux%u texture %p stride %u\n", (unsigned)trail_w, (unsigned)trail_h, (void *)trail_fb, (unsigned)trail_w);
    }
#endif
}

void crt_filter_early(float x0, float w, float h, unsigned fb_w, unsigned fb_h, int aa) {
    if (crt_mode != 3) return;
    if (!bleed_tried) {   /* the menus, or GRAMPA'S picked in play: no fit step there */
        if (vram_channel_free()) {   /* else the next frame tries */
            bleed_tried = 1;
            bleed_tried_in_play(bleed_try(CRT_COPY_IN_PLAY));
        }
    }
    if (bleed_copy_cols)   /* the map is not drawn until its copy is done */
        bleed_settle();
    const float x1 = x0 + w;
    quad_z = CRT_BLEED_Z;
    trail_prev = trail_on;
    trail_on = 0;
    if (bleed_cols) {
        bleed_read(fb_w, fb_h, aa);
        trail_on = h < 360.0f && fb_live && fb_w <= 1024u && fb_h <= 512u;   /* b6: 320x240 only, once the read has seen a lit pixel (a wrong view: garbage, never a crash) */
        if (trail_on) { trail_fb = (pvr_ptr_t)((PVR_GET(PVR_FB_ADDR) & (PVR_RAM_SIZE - 1u)) * 2u + PVR_RAM_BASE); trail_w = (uint16_t)fb_w; trail_h = (uint16_t)fb_h; }
        static const uint32_t neutral[4] = { 0xfff7fbf7u, 0xfff7fbf7u, 0xfff7fbf7u, 0xfff7fbf7u };   /* 0x8410's 16/31, 32/63 x these = 0.5 exactly */
        static const uint32_t dimmed[4] = { CRT_TRAIL_MAP_ARGB, CRT_TRAIL_MAP_ARGB, CRT_TRAIL_MAP_ARGB, CRT_TRAIL_MAP_ARGB };   /* the trail's frame: flats come out as they were */
        const uint32_t *bleed_col = trail_on ? dimmed : neutral;
        quad(&bleed_hdr, x0, 0.0f, x1, h, 0.0f, 0.0f, 1.0f, CRT_BLEED_V, bleed_col);
    }
    if (band_make()) {   /* the grain: the band tile one texel a pixel, faint, a new place each frame */
        const uint32_t rnd = crt_hash((uint32_t)timer_ms_gettime64() >> 4, 0x9a1du), a = CRT_GRAIN_ALPHA;
        const uint32_t col[4] = { grey(255u, a), grey(255u, a), grey(255u, a), grey(255u, a) }, off[4] = { grey(0u, 255u - a), grey(0u, 255u - a), grey(0u, 255u - a), grey(0u, 255u - a) };
        const float k = CRT_BAND_INV;
        const float u0 = (float)(rnd & 63u) * k;
        const float v0 = (float)((rnd >> 6) & 63u) * k;
        quad_o(&band_mul_hdr, x0, 0.0f, x1, h, u0, v0, u0 + w * k, v0 + h * k, 0.0f, col, off);
    }
    quad_z = CRT_Z;
}

void crt_filter_draw(float x0, float w, float h) {
    if (!crt_mode) return;
    const int dads = crt_mode >= 2;   /* GRAMPA'S TV: DAD'S TV here, its bleed and grain went in early (crt_filter_early) */
    const int low = crt_mode == 3 && h < 360.0f;   /* #199 b5 v2: REC ROOM at 320x240 (h 240): the mask a 320 pixel even under AA 2X (Gouache (b)); b6: lines 0.80 as AERIALS */
    if (!(dads ? tex_make(&t1_mem, &t1_ready, &t1_hdr, 1) : tex_make(&line_mem, &line_ready, &line_hdr, 0))) return;
    if (crt_mode == 3 && trail_on) trail_draw(x0, w, h);
    static const uint32_t white[4] = { 0xffffffffu, 0xffffffffu, 0xffffffffu, 0xffffffffu };
    const float x1 = x0 + w, s = h / 480.0f;
    const uint32_t ms = (uint32_t)timer_ms_gettime64();   /* wraps after 49 days: one odd frame */
    uint32_t flick[4];   /* #199: each corner's gains step toward this 30 Hz tick's targets */
    const uint32_t t = ms / CRT_WOBBLE_MS;
    const int step = dads || t != flat_tick;   /* #155 FLATSCREEN (Gouache 2026-11-11): one step a 33 ms tick, not a drawn frame; AERIALS / REC ROOM every frame, as they were */
    flat_tick = t;
    for (unsigned k = 0; k < 4; k++) {
        if (step)
            for (unsigned ch = 0; ch < 3; ch++) wobble[k][ch] = shz_lerpf(wobble[k][ch], crt_wobble_target(t, k, ch), CRT_WOBBLE_K);
        flick[k] = crt_wobble_argb(wobble[k]);
    }
    if (dads) {   /* T1: 4/3 texel a pixel, the crawl moves it 4 texels (3 pixels) a frame */
        crawl ^= 1u;
        const float u0 = CRT_T1_U0 + (crawl ? CRT_T1_CRAWL : 0.0f);
        const float u1 = (u0 + (low ? 320.0f : w) * CRT_T1_U_PX) * CRT_LINE_INV;
        const float v1 = h * CRT_LINE_INV;
        quad(&t1_hdr, x0, 0.0f, x1, h, u0 * CRT_LINE_INV, 0.0f, u1, v1, flick);
        dads_moments(x0, x1, h, s, ms);
    } else {   /* FLATSCREEN (Gouache 2026-11-11): the dots at T1's 4/3 texel a pixel, crawling CRT_T1_CRAWL texels on the 33 ms tick (the checker flips, the mask stays), AERIALS' flicker */
        const float u0 = CRT_T1_U0 + ((t & 1u) ? CRT_T1_CRAWL : 0.0f);
        const float u1 = (u0 + w * CRT_T1_U_PX) * CRT_LINE_INV;
        const float v1 = h * CRT_LINE_INV;
        quad(&line_hdr, x0, 0.0f, x1, h, u0 * CRT_LINE_INV, 0.0f, u1, v1, flick);
    }
    const float e = CRT_HAZE_PX * s;
    const uint32_t on = CRT_HAZE_ALPHA << 24 | CRT_HAZE_RGB, off = CRT_HAZE_RGB;
    const uint32_t top[4] = { on, on, off, off }, bottom[4] = { off, off, on, on }, left[4] = { on, off, on, off }, right[4] = { off, on, off, on };
    quad(&haze_hdr, x0, 0.0f, x1, e, 0, 0, 0, 0, top);
    quad(&haze_hdr, x0, h - e, x1, h, 0, 0, 0, 0, bottom);
    quad(&haze_hdr, x0, 0.0f, x0 + e, h, 0, 0, 0, 0, left);
    quad(&haze_hdr, x1 - e, 0.0f, x1, h, 0, 0, 0, 0, right);
    if (!dads || !corner_make()) return;
    const float r = (float)CRT_CORNER_SIDE * s;   /* the mask's top-left corner, flipped by uv for the other three */
    quad(&corner_hdr, x0, 0.0f, x0 + r, r, 0, 0, 1, 1, white);
    quad(&corner_hdr, x1 - r, 0.0f, x1, r, 1, 0, 0, 1, white);
    quad(&corner_hdr, x0, h - r, x0 + r, h, 0, 1, 1, 0, white);
    quad(&corner_hdr, x1 - r, h - r, x1, h, 1, 1, 0, 0, white);
}
