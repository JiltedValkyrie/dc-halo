/* VIDEO FILTER (#155): the PVR half. src/crt_filter.h has the look, the departure and the numbers.
 * VRAM, made on the first draw after a PVR start, none at OFF: FLATSCREEN 128 B (line texture); DAD'S TV 128 B (T1) + 2,048 B (corner mask) + 8,192 B (band tile, only while
 * VRAM keeps CRT_BAND_RESERVE). A failed allocation leaves that part out.
 * TA a frame: FLATSCREEN 5 quads (20 vertices); DAD'S TV 9 + the head-switch 3, the dropout 1 (two frames now and then), the band 4 (4 s, about one roll in 30 s) = up to 17 quads, 68 vertices.
 * Fill: one full-screen multiply layer (both, as the old line quad), the band 2 x 36 rows, the head-switch 2 x 8 rows. */
#include <kos.h>
#include <string.h>
#include "crt_filter.h"

static int crt_mode;
static pvr_ptr_t line_mem, t1_mem, corner_mem, band_mem;
static pvr_poly_hdr_t line_hdr, t1_hdr, haze_hdr, dark_hdr, corner_hdr, band_mul_hdr, band_add_hdr;
static float wobble[4][3];   /* #199: each corner's R G B gain now (from 0: the first frames fade in) */
static uint8_t line_ready, t1_ready, corner_ready, band_ready;   /* 1 made, 2 no VRAM: not tried again until the next PVR start */
static uint8_t crawl;   /* #199: the T1 pattern's phase, flips each frame */

void crt_filter_forget(void) { line_mem = t1_mem = corner_mem = band_mem = NULL; line_ready = t1_ready = corner_ready = band_ready = 0; }
void crt_filter_set(int mode) { crt_mode = mode == 1 || mode == 2 ? mode : 0; }
int crt_filter_mode(void) { return crt_mode; }

static void cxt_over(pvr_poly_cxt_t *c) {
    c->gen.culling = PVR_CULLING_NONE;
    c->depth.comparison = PVR_DEPTHCMP_ALWAYS;
    c->depth.write = PVR_DEPTHWRITE_DISABLE;
}

/* The frame x the texel x the corners' flicker (#199): FLATSCREEN's line texture or DAD'S TV's T1. Also the colour-only headers (no VRAM). */
static int tex_make(pvr_ptr_t *mem, uint8_t *ready, pvr_poly_hdr_t *hdr, int t1) {
    if (*ready) return *ready == 1;
    *ready = 2;
    uint16_t px[CRT_LINE_SIDE * CRT_LINE_SIDE] __attribute__((aligned(32)));
    for (unsigned y = 0; y < CRT_LINE_SIDE; y++)
        for (unsigned x = 0; x < CRT_LINE_SIDE; x++) px[y * CRT_LINE_SIDE + x] = t1 ? crt_t1_texel(x, y) : crt_line_texel(y);
    if (!(*mem = pvr_mem_malloc(sizeof(px)))) return 0;
    pvr_txr_load(px, *mem, sizeof(px));
    pvr_poly_cxt_t c;
    pvr_poly_cxt_txr(&c, PVR_LIST_TR_POLY, PVR_TXRFMT_ARGB4444 | PVR_TXRFMT_NONTWIDDLED, CRT_LINE_SIDE, CRT_LINE_SIDE, *mem, PVR_FILTER_NONE);   /* point: each row exact */
    cxt_over(&c);
    c.gen.shading = PVR_SHADE_GOURAUD;
    c.blend.src = PVR_BLEND_DESTCOLOR;
    c.blend.dst = PVR_BLEND_ZERO;
    c.txr.env = PVR_TXRENV_MODULATE;
    pvr_poly_compile(hdr, &c);
    pvr_poly_cxt_col(&c, PVR_LIST_TR_POLY);   /* the haze, the dropout: vertex colour only, added */
    cxt_over(&c);
    c.gen.shading = PVR_SHADE_GOURAUD;
    c.blend.src = PVR_BLEND_SRCALPHA;
    c.blend.dst = PVR_BLEND_ONE;
    pvr_poly_compile(&haze_hdr, &c);
    c.blend.dst = PVR_BLEND_INVSRCALPHA;   /* #199 the head-switch: black over */
    pvr_poly_compile(&dark_hdr, &c);
    *ready = 1;
    return 1;
}

static int corner_make(void) {
    if (corner_ready) return corner_ready == 1;
    corner_ready = 2;
    uint16_t px[CRT_CORNER_SIDE * CRT_CORNER_SIDE] __attribute__((aligned(32)));
    for (unsigned y = 0; y < CRT_CORNER_SIDE; y++)
        for (unsigned x = 0; x < CRT_CORNER_SIDE; x++) px[y * CRT_CORNER_SIDE + x] = crt_corner_texel(x, y);
    if (!(corner_mem = pvr_mem_malloc(sizeof(px)))) return 0;
    pvr_txr_load(px, corner_mem, sizeof(px));
    pvr_poly_cxt_t c;
    pvr_poly_cxt_txr(&c, PVR_LIST_TR_POLY, PVR_TXRFMT_ARGB4444 | PVR_TXRFMT_NONTWIDDLED, CRT_CORNER_SIDE, CRT_CORNER_SIDE, corner_mem, PVR_FILTER_BILINEAR);
    cxt_over(&c);
    c.blend.src = PVR_BLEND_SRCALPHA;
    c.blend.dst = PVR_BLEND_INVSRCALPHA;
    c.txr.env = PVR_TXRENV_MODULATEALPHA;
    c.txr.uv_clamp = PVR_UVCLAMP_UV;
    pvr_poly_compile(&corner_hdr, &c);
    corner_ready = 1;
    return 1;
}

/* #199: the band's noise tile, only while VRAM keeps the reserve + the tile (said once a PVR start when it does not). The multiply header lerps the frame toward the
 * noise by the vertex grey a, its offset colour adding back 1 - a (frame x (a x noise + 1 - a)); the add header puts the sparks on by the vertex alpha. */
static int band_make(void) {
    if (band_ready) return band_ready == 1;
    band_ready = 2;
    const size_t bytes = CRT_BAND_TILE * CRT_BAND_TILE * 2u;
    if (pvr_mem_available() < CRT_BAND_RESERVE || !(band_mem = pvr_mem_malloc(bytes))) {
        printf("CRT: tracking band off, VRAM %lu KB free\n", (unsigned long)(pvr_mem_available() / 1024u));
        return 0;
    }
    uint16_t row[CRT_BAND_TILE] __attribute__((aligned(32)));
    for (unsigned y = 0; y < CRT_BAND_TILE; y++) {
        for (unsigned x = 0; x < CRT_BAND_TILE; x++) row[x] = crt_band_texel(x, y);
        pvr_txr_load(row, (uint8_t *)band_mem + y * sizeof(row), sizeof(row));
    }
    pvr_poly_cxt_t c;
    pvr_poly_cxt_txr(&c, PVR_LIST_TR_POLY, PVR_TXRFMT_ARGB4444 | PVR_TXRFMT_NONTWIDDLED, CRT_BAND_TILE, CRT_BAND_TILE, band_mem, PVR_FILTER_NONE);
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
    band_ready = 1;
    return 1;
}

/* One quad: corners (x0, y0) (x1, y1), uv (u0, v0) (u1, v1) (the bottom row's u moved by du: the band's slant), a colour and an offset colour a corner
 * (top-left, top-right, bottom-left, bottom-right; off NULL: none). */
static void quad_o(const pvr_poly_hdr_t *h, float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1, float du, const uint32_t argb[4], const uint32_t *off) {
    pvr_prim((void *)h, sizeof(*h));
    pvr_vertex_t v = { 0 };
    v.z = CRT_Z;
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
    const float k = 1.0f / (float)CRT_BAND_TILE;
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

void crt_filter_draw(float x0, float w, float h) {
    if (!crt_mode) return;
    const int dads = crt_mode == 2;
    if (!(dads ? tex_make(&t1_mem, &t1_ready, &t1_hdr, 1) : tex_make(&line_mem, &line_ready, &line_hdr, 0))) return;
    static const uint32_t white[4] = { 0xffffffffu, 0xffffffffu, 0xffffffffu, 0xffffffffu };
    const float x1 = x0 + w, s = h / 480.0f;
    const uint32_t ms = (uint32_t)timer_ms_gettime64();   /* wraps after 49 days: one odd frame */
    uint32_t flick[4];   /* #199: each corner's gains step toward this 30 Hz tick's targets */
    const uint32_t t = ms / CRT_WOBBLE_MS;
    for (unsigned k = 0; k < 4; k++) {
        for (unsigned ch = 0; ch < 3; ch++) wobble[k][ch] = shz_lerpf(wobble[k][ch], crt_wobble_target(t, k, ch), CRT_WOBBLE_K);
        flick[k] = crt_wobble_argb(wobble[k]);
    }
    if (dads) {   /* T1: 4/3 texel a pixel, the crawl moves it 4 texels (3 pixels) a frame */
        crawl ^= 1u;
        const float u0 = CRT_T1_U0 + (crawl ? CRT_T1_CRAWL : 0.0f);
        quad(&t1_hdr, x0, 0.0f, x1, h, u0 / (float)CRT_LINE_SIDE, 0.0f, (u0 + w * CRT_T1_U_PX) / (float)CRT_LINE_SIDE, h / (float)CRT_LINE_SIDE, flick);
        dads_moments(x0, x1, h, s, ms);
    } else
        quad(&line_hdr, x0, 0.0f, x1, h, 0.0f, 0.0f, w / (float)CRT_LINE_SIDE, h / (float)CRT_LINE_SIDE, flick);   /* one texel a pixel: a dark row every second row */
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
