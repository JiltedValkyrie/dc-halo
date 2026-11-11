/* VIDEO FILTER (#155; Halo: DCE DEPARTURE, a DCE addition: OpenCE has no CRT look). Gouache's locked look (v2, 2026-11-08): OFF / CRT (FLATSCREEN): AERIALS' lines and
 * shimmering RGB dots and a soft warm haze along the edges (2026-11-11 b7) / CRT (DAD'S TV): the same and rounded corners (32 px at 640x480).
 * #199 (her ask after Finn McKenty's NTSCRT: the look studied, no code of it; Gouache PASS T1 + band, Lead b3): both multiply the frame by their line texture times a tiny colour
 * flicker (a receiver whose colour gain never settles). FLATSCREEN since Gouache's spec 2026-11-11 b7 (her words: "It should be the same as Aerials minus the static,
 * random horizontal streaks, and the rounded corners"): AERIALS' texel exactly (its lines 12/15, its 0.88 stripe mask, its crawl checker) and AERIALS' colour flicker, both
 * stepped once a 33 ms tick, + the haze; no dropout, head-switch rows, tracking band or corners. FLATSCREEN's texture: crt_flat_texel (= crt_t1_texel). DAD'S TV's texture is T1: the lines, an RGB stripe mask (each pixel's other two channels x0.88) and a dot-crawl checker that
 * moves every frame; and now and then: one thin white dropout line (rare, never two), the head-switch rows at the bottom, and a feathered tracking band that rolls slowly down
 * (its 64x64 noise tile only while VRAM keeps the gameplay reserve + 8 KB, else no band). No fringing, colour bleed (no copy of the frame: the PVR cannot read it back cheaply)
 * or vignette. PVR-native: a full-screen multiply quad, vertex-coloured strips, small textures, last in the translucent list over the game and the menus. Default OFF: nothing
 * is drawn, no VRAM.
 * GRAMPA'S TV (#199, her GO after DAD'S; Gouache PASS sheet 199d: 8 KB map, 0.6, 16 px): DAD'S TV plus a colour bleed and a film grain. The bleed is Junior's path B (notes P199_PATHB_SPEC):
 * the CPU reads a coarse grid of the last finished frame (KOS front buffer, 32-bit view), keeps each cell's brightness and moves its colour 16 px right (ntsc-rs chroma delay,
 * done as a ratio: shifted colour / own colour), into a 64 x 64 RGB565 map (60 rows used; 32 x 64 when VRAM is short) that one bilinear 2x multiply layer lays over the frame
 * under the HUD: the light stays sharp, the colour runs. The grain: the band's noise tile, faint, a multiply layer that moves every frame. Under AA 2X there is no ghost, wobble or
 * roll (they need the frame as a texture: the 1280 px AA frame is over the PVR's stride limit). VRAM: the map 8 KB (4 KB small) only while the gameplay reserve + 2 KB stays
 * free: at a level load one texture fit step may make the room (GRAMPA'S only), else the map is off and the look is DAD'S (one serial row). The portable half (this header, host tested by tests/crt_filter_test.c): the texel and vertex values. src/crt_filter.c draws it. */
#ifndef DCE_CRT_FILTER_H
#define DCE_CRT_FILTER_H

#include <stdint.h>
#include <sh4zam/shz_sh4zam.h>
#include "dce_exp.h"

#define CRT_LINE_RGB4 12u           /* the dark line, 4 bits: 12/15 = 20 % darker as a multiply (Gouache: 20-25 %); the clear rows white */
#define CRT_LINE_SIDE 8u            /* the line texture: 8x8 ARGB4444, rows alternate clear / dark, repeated: one dark row every second frame-buffer row */
#define CRT_HAZE_PX 40.0f           /* the edge haze reaches this far in at 480 lines (the mock: 40 px) */
#define CRT_HAZE_ALPHA 31u          /* its strength at the edge: 0.12 of full (the mock), additive */
#define CRT_HAZE_RGB 0xffdb9eu      /* warm: 1.0, 0.86, 0.62 (the mock's tint) */
#define CRT_CORNER_SIDE 32u         /* the corner mask: 32x32 ARGB4444, the radius at 480 lines (Gouache v2: 16 was too shy) */
#define CRT_Z 9000.0f               /* over the HUD (1000), the menus (1100) and the toasts */
#define CRT_WOBBLE_MS 33u           /* #199: a new colour target every 33 ms (30 Hz, as the c10 tape's noise) */
#define CRT_WOBBLE_K 0.3f           /* #199: a frame's step toward it: a drift, never a strobe */
static const float crt_wobble_lo[3] = { 0.97f, 0.985f, 0.985f };   /* #199: the gain's floor per channel R G B (top 1.0): a light cyan lean; Gouache: tiny */
/* #199 T1 (DAD'S TV): 8x8 ARGB4444. The mask + crawl pattern repeats every 6 pixels (the 3-stripe mask x the 2-pixel checker); 6 pixels span the 8 texels
 * (u = 4/3 a pixel, started 1/6 texel in, so every pixel centre lands inside a texel: texels 0 2 3 4 6 7 used, 1 and 5 copies of their left neighbour). */
#define CRT_T1_TRIAD 0.88f          /* the mask: a pixel's other two channels (Junior's study 0.85-1.0; Gouache 0.88) */
#define CRT_T1_CHECK_G 0.96f        /* the crawl checker's dim cells: G x0.96, B x0.94 (a cyan-blue lean, like a composite crawl) */
#define CRT_T1_CHECK_B 0.94f
#define CRT_T1_U_PX (4.0f / 3.0f)   /* texels a pixel */
#define CRT_T1_U0 (1.0f / 6.0f)     /* the first pixel centre at texel 0.83 */
#define CRT_T1_CRAWL 4.0f           /* texels the pattern moves each frame (3 pixels: the checker flips, the mask stays) */
/* #199 dropout: one thin white line now and then (Gouache: rare, never pink, never two). */
#define CRT_DROP_SLOT_MS 500u       /* each half second a 1 in CRT_DROP_ODDS chance (about one every 4 s) */
#define CRT_DROP_ODDS 8u
#define CRT_DROP_MS 66u             /* shown two frames */
#define CRT_DROP_ALPHA 128u         /* added white, 0.5 */
/* #199 head-switch: the bottom rows of a tape frame, darker and noisy, with a darker top edge. */
#define CRT_HEAD_ROWS 8.0f          /* at 480 lines */
#define CRT_HEAD_DARK 102u          /* black over them at 0.4 (x0.6) */
#define CRT_HEAD_EDGE 89u           /* their top row darker again (0.35) */
/* #199 tracking band: a feathered noise band that rolls down for a few seconds now and then. */
#define CRT_BAND_TILE 64u           /* the noise tile, 64x64 ARGB4444 = 8 KB VRAM */
#define CRT_BAND_RESERVE (448u * 1024u + 8u * 1024u)   /* made only while VRAM keeps the gameplay reserve (VRAM LEDGER, DOSSIER_RESERVE) + the tile; else no band */
#define CRT_BAND_ROWS 36.0f         /* its height at 480 lines, feathered to nothing at both edges */
#define CRT_BAND_PERIOD_MS 15000u   /* a chance of a roll every 15 s */
#define CRT_BAND_ON_MS 4000u        /* lasting 4 s */
#define CRT_BAND_ODDS 2u           /* 1 roll in 2 shows (Gouache: now and then; about one every 30 s) */
#define CRT_BAND_SPEED 30.0f        /* px a second down, at 480 lines (slow) */
#define CRT_BAND_SLANT 3.0f         /* texels the noise slides a row: the band's wave */

/* The line texture's texel at row y (any column): white, or CRT_LINE_RGB4 grey; opaque. The frame is multiplied by it times the flicker's vertex colour. */
static inline uint16_t crt_line_texel(unsigned y) {
    return (y & 1u) ? (uint16_t)(0xf000u | CRT_LINE_RGB4 << 8 | CRT_LINE_RGB4 << 4 | CRT_LINE_RGB4) : 0xffffu;
}

static inline unsigned crt_q4(float v) { return (unsigned)(shz_clampf(v, 0.0f, 1.0f) * 15.0f + 0.5f); }

/* #199 T1's texel (x 0..7, y 0..7): the pixel phase p (0..5) it stands for, its mask stripe (p mod 3 = R G B), the checker ((p + y) odd = dim) and the line. */
static inline uint16_t crt_t1_texel(unsigned x, unsigned y) {
    static const uint8_t phase[8] = { 0, 0, 1, 2, 3, 3, 4, 5 };
    const unsigned p = phase[x & 7u];
    float g[3];
    for (unsigned c = 0; c < 3; c++) g[c] = p % 3u == c ? 1.0f : CRT_T1_TRIAD;
    if ((p + y) & 1u) { g[1] *= CRT_T1_CHECK_G; g[2] *= CRT_T1_CHECK_B; }
    const float line = (y & 1u) ? (float)CRT_LINE_RGB4 * (1.0f / 15.0f) : 1.0f;
    return (uint16_t)(0xf000u | crt_q4(g[0] * line) << 8 | crt_q4(g[1] * line) << 4 | crt_q4(g[2] * line));
}

/* FLATSCREEN (Gouache's spec 2026-11-11 b7, her words: "the same as Aerials minus the static, random horizontal streaks, and the rounded corners"): T1's stripe mask (each pixel's
 * other two channels x CRT_FLAT_TRIAD) and AERIALS' crawl checker (dim cells G x CRT_T1_CHECK_G, B x CRT_T1_CHECK_B); the dark rows at CRT_FLAT_LINE. Both AERIALS' numbers, so the
 * texel is crt_t1_texel's (tests/crt_filter_test.c checks all 64). Drawn at T1's 4/3 texel a pixel, crawling CRT_T1_CRAWL texels a 33 ms tick (crt_filter.c). Same 8x8 ARGB4444
 * size as the line texture it replaces (128 B). */
#define CRT_FLAT_TRIAD CRT_T1_TRIAD                              /* AERIALS' 0.88 (b6's softer 0.92 is gone) */
#define CRT_FLAT_LINE ((float)CRT_LINE_RGB4 * (1.0f / 15.0f))    /* AERIALS' lines: every second row 20 % darker (b6 had none) */
static inline uint16_t crt_flat_texel(unsigned x, unsigned y) {
    static const uint8_t phase[8] = { 0, 0, 1, 2, 3, 3, 4, 5 };
    const unsigned p = phase[x & 7u];
    const float line = (y & 1u) ? CRT_FLAT_LINE : 1.0f;
    float g[3];
    for (unsigned c = 0; c < 3; c++) g[c] = p % 3u == c ? 1.0f : CRT_FLAT_TRIAD;
    if ((p + y) & 1u) { g[1] *= CRT_T1_CHECK_G; g[2] *= CRT_T1_CHECK_B; }   /* AERIALS' checker: the shimmer as it crawls */
    return (uint16_t)(0xf000u | crt_q4(g[0] * line) << 8 | crt_q4(g[1] * line) << 4 | crt_q4(g[2] * line));
}

static inline uint32_t crt_hash(uint32_t a, uint32_t b) {
    uint32_t h = a * 2654435761u ^ (b + 1u) * 0x9e3779b9u;
    h ^= h >> 15; h *= 0x2c1b3c6du; h ^= h >> 12;
    return h;
}

/* #199: the flicker's target gain of channel ch (0 R, 1 G, 2 B) at screen corner c (0..3) for 30 Hz tick t: a hash, crt_wobble_lo[ch]..1.0. */
static inline float crt_wobble_target(uint32_t t, unsigned c, unsigned ch) {
    return shz_lerpf(crt_wobble_lo[ch], 1.0f, (float)(crt_hash(t, c * 3u + ch) >> 8) * (1.0f / 16777216.0f));
}

/* #199: a corner's vertex colour from its three gains (0..1): opaque, 8 bits a channel. */
static inline uint32_t crt_wobble_argb(const float g[3]) {
    return 0xff000000u | (uint32_t)(g[0] * 255.0f + 0.5f) << 16 | (uint32_t)(g[1] * 255.0f + 0.5f) << 8 | (uint32_t)(g[2] * 255.0f + 0.5f);
}

/* #199: the dropout of half-second slot s, or 0: bit 31 set = shown; the low bits pick its row and span (crt_filter.c). One a slot at most: never two. */
static inline uint32_t crt_dropout(uint32_t s) {
    const uint32_t h = crt_hash(s, 0x0d0fu);
    return (h >> 24) % CRT_DROP_ODDS == 0u ? (h | 0x80000000u) : 0u;
}

/* #199: the band tile's texel: grey 0.78..1 (a multiply: the band's noise), alpha the sparks (1 in 20 texels, 5/15 added white). */
static inline uint16_t crt_band_texel(unsigned x, unsigned y) {
    const uint32_t h = crt_hash(y * CRT_BAND_TILE + x, 0xba4du);
    const float nz = (float)(h >> 8) * (1.0f / 16777216.0f);
    const unsigned g = crt_q4(0.78f + 0.22f * nz), a = (h & 0xffu) < 13u ? 5u : 0u;
    return (uint16_t)(a << 12 | g << 8 | g << 4 | g);
}

/* #199 GRAMPA'S TV bleed (constants: Gouache's 199d pick; layout: Junior's path B spec). */
#define CRT_BLEED_COLS 64u          /* map cells across (10 px at 640); the small tier 32 */
#define CRT_BLEED_ROWS 60u          /* map rows (8 px at 480); the texture is 64 rows high, row 60 a copy of 59 for the bilinear edge */
#define CRT_BLEED_TEX_ROWS 64u
#define CRT_BLEED_STEP 30u          /* map rows read a frame: the whole map every 2 frames */
#define CRT_BLEED_SHIFT_PX 16.0f    /* the colour runs this far right, at 640 (ntsc-rs Medium VHS 6.35 px at 256, x2.5) */
#define CRT_BLEED_STRENGTH 1.0f     /* b6 (her ask: bleed on bright spots): the ratio's pull from 1; bleed_read divides last frame's map back out (no feedback swing) */
#define CRT_BLEED_STRENGTH_OLD 0.6f /* b5's: when the map cannot be read back (one serial row), so its feedback stays damped */
#define CRT_BLEED_WEIGHT_LO 0.2f    /* b6: the pull x 0.2 + 1.6 x the source cell's brightness, 0.2..1.5 (Gouache sheet_smear: bright cells throw colour, dark barely) */
#define CRT_BLEED_WEIGHT_K 1.6f
#define CRT_BLEED_WEIGHT_HI 1.5f
#define CRT_HALO_FROM 0.45f         /* b6: a cell right of one brighter than this gains x (1 + 1.2 x the step), 1.8 at most: the light spills */
#define CRT_HALO_K 1.2f
#define CRT_HALO_MAX 1.8f
#define CRT_BLEED_DARK 0.05f        /* cells darker than this stay neutral (no colour to move, a divide by ~0) */
#define CRT_BLEED_RESERVE (448u * 1024u + 2u * 1024u)   /* the map only while VRAM keeps the gameplay reserve + 2 KB after it */
#define CRT_BLEED_Z 450.0f          /* over the world and the cutscene footage look, under the HUD (1000) and the menus: they stay sharp */
#define CRT_GRAIN_ALPHA 70u         /* the grain: the frame x (a x tile + 1 - a), tile 0.78..1: 0.94..1 at a = 70/255 */

/* An RGB565 pixel's channels, 0..1. */
static inline void crt_rgb565(uint16_t p, float c[3]) {
    c[0] = (float)(p >> 11) * (1.0f / 31.0f);
    c[1] = (float)((p >> 5) & 63u) * (1.0f / 63.0f);
    c[2] = (float)(p & 31u) * (1.0f / 31.0f);
}

/* The map's texel for a multiply m (0..2 a channel): stored as m / 2 over the layer's vertex colour 247 / 251 / 247 (crt_filter.c), so 1.0 is exact: 0x8410. */
static inline uint16_t crt_bleed_texel(const float m[3]) {
    const unsigned r = (unsigned)(shz_clampf(m[0] * (0.5f * 255.0f / 247.0f * 31.0f), 0.0f, 31.0f) + 0.5f);
    const unsigned g = (unsigned)(shz_clampf(m[1] * (0.5f * 255.0f / 251.0f * 63.0f), 0.0f, 63.0f) + 0.5f);
    const unsigned b = (unsigned)(shz_clampf(m[2] * (0.5f * 255.0f / 247.0f * 31.0f), 0.0f, 31.0f) + 0.5f);
    return (uint16_t)((r > 31u ? 31u : r) << 11 | (g > 63u ? 63u : g) << 5 | (b > 31u ? 31u : b));
}

/* One map row from n (<= CRT_BLEED_COLS) cells' colours (0..1, changed in place to their colour per unit of brightness): each cell's multiply is the colour shift
 * cells to its left over its own (lerped toward 1 by strength x the source's brightness weight); a dark cell keeps 1. Grey next to grey: 1; grey right of red:
 * redder; red's own left edge: greyer. Then the halo right of a bright cell and fx (the smear; NULL: none). Returns the row's summed |m - 1| (the load row). */
static inline float crt_bleed_row(float (*c)[3], unsigned n, float shift, float strength, const float (*fx)[3], uint16_t *out) {
    float y[CRT_BLEED_COLS];
    for (unsigned x = 0; x < n; x++) {
        y[x] = shz_dot8f(c[x][0], c[x][1], c[x][2], 0.0f, 0.299f, 0.587f, 0.114f, 0.0f);
        const float iy = shz_invf(y[x] + 0.02f);
        for (unsigned ch = 0; ch < 3; ch++) c[x][ch] *= iy;
    }
    const float k = shz_floorf(shift), f = shift - k;
    const int k0 = (int)k;
    float dev = 0.0f;
    for (int x = 0; x < (int)n; x++) {
        float m[3] = { 1.0f, 1.0f, 1.0f };
        const int a = x - k0 < 0 ? 0 : x - k0, b = x - k0 - 1 < 0 ? 0 : x - k0 - 1;
        const float ys = shz_lerpf(y[a], y[b], f);
        if (y[x] >= CRT_BLEED_DARK) {
            const float se = strength * shz_clampf(shz_fmaf(CRT_BLEED_WEIGHT_K, ys, CRT_BLEED_WEIGHT_LO), CRT_BLEED_WEIGHT_LO, CRT_BLEED_WEIGHT_HI);
            for (unsigned ch = 0; ch < 3; ch++) {
                const float cs = shz_lerpf(c[a][ch], c[b][ch], f);
                m[ch] = shz_clampf(shz_lerpf(1.0f, (cs + 0.02f) * shz_invf(c[x][ch] + 0.02f), se), 0.0f, 2.0f);   /* the same colour: exactly 1 */
            }
        }
        const float halo = ys > CRT_HALO_FROM && ys > y[x] ? shz_clampf(shz_fmaf(CRT_HALO_K, ys - y[x], 1.0f), 1.0f, CRT_HALO_MAX) : 1.0f;
        for (unsigned ch = 0; ch < 3; ch++) {
            m[ch] = shz_clampf(m[ch] * halo * (fx ? fx[x][ch] : 1.0f), 0.0f, 2.0f);
            dev += shz_fabsf(m[ch] - 1.0f);
        }
        out[x] = crt_bleed_texel(m);
    }
    return dev;
}

/* The multiply a map texel stands for (crt_bleed_texel back): bleed_read divides last frame's map out of the front buffer before the ratio. */
static inline void crt_bleed_untexel(uint16_t t, float m[3]) {
    m[0] = (float)(t >> 11) * (2.0f * 247.0f / 255.0f / 31.0f);
    m[1] = (float)((t >> 5) & 63u) * (2.0f * 251.0f / 255.0f / 63.0f);
    m[2] = (float)(t & 31u) * (2.0f * 247.0f / 255.0f / 31.0f);
}

/* b6: the new map texel half way from the one the last frame drew (the PVR's own clip and the trail are not divided out exactly: a damped step, never a swing). */
static inline uint16_t crt_bleed_ease(uint16_t now, uint16_t was) {
    float a[3], b[3];
    crt_bleed_untexel(now, a);
    crt_bleed_untexel(was, b);
    for (unsigned ch = 0; ch < 3; ch++) a[ch] = (a[ch] + b[ch]) * 0.5f;
    return crt_bleed_texel(a);
}

/* b6 REC ROOM smear (her ask: "move or fade like a real CRT"; Gouache sheet_smear PASS, density x1.5, lower third + edges, 2-4 blobs, the reticle clear) and degauss
 * (strong at 0.1 s, purple / green rims wobbling, faint by 2 s; a small bump every 60-120 s). All in the colour map: a factor a cell, CPU only. Spots in map cells
 * (64 x 60; the 32 tier scales): each multiplies its cells by 1 + (g - 1) x a x exp(-(ax dx^2 + ay dy^2)), cut where the exponent passes 4. */
#define CRT_SMEAR_DOTS 21u          /* confetti slots at rest (Gouache: x1.5 of the mock's 14) */
#define CRT_SMEAR_DOTS_DEGAUSS 27u  /* more at the degauss peak */
#define CRT_SMEAR_BLOBS 4u          /* dark haze, 2-4 */
#define CRT_SMEAR_MAX (CRT_SMEAR_DOTS + CRT_SMEAR_DOTS_DEGAUSS + CRT_SMEAR_BLOBS)
#define CRT_DEGAUSS_TAU 0.6f        /* s: the surge's fall (exp(-2 / 0.6) = 0.04 at 2 s) */
#define CRT_DEGAUSS_WOB_TAU 0.4f
#define CRT_DEGAUSS_END 3.0f        /* s: nothing after */
#define CRT_DEGAUSS_BUMP 0.4f       /* the rare bump's peak */
#define CRT_DEGAUSS_GAP_MS 60000u   /* the bump: 60 s + up to 60 s */
#define CRT_SMEAR_SPEED 0.15f       /* b7 (her b6 verdict: "they pulsate too fast ... slowed down to like 15 %"): the smear's and the rims' clock x this: dots live x6.7,
                                     * drift, pulsing and wobble x0.15; strength, placement and the degauss surge's own fall (real seconds) as they were */
#define CRT_PI 3.14159265f
typedef struct { float x, y, ax, ay, a, g[3]; } crt_spot_t;
static const float crt_smear_tint[5][3] = { { 1.75f, 0.45f, 1.65f }, { 0.45f, 1.7f, 0.55f }, { 0.5f, 1.35f, 1.7f }, { 1.75f, 0.95f, 0.4f }, { 1.7f, 0.5f, 0.45f } };   /* magenta green cyan orange red */
static inline float crt_u(uint32_t a, uint32_t b) { return (float)(crt_hash(a, b) >> 8) * (1.0f / 16777216.0f); }

/* A spot's cell for id: the lower third and the edges likelier, never within 0.14 / 0.16 of the screen centre (the reticle). */
static inline void crt_smear_place(uint32_t id, float *x, float *y) {
    for (uint32_t k = 0; k < 8u; k++) {
        const float u = crt_u(id, 10u + k), v = crt_u(id, 30u + k);
        float fx = u, fy = 1.0f - (1.0f - v) * (1.0f - v);
        if (crt_u(id, 50u + k) < 0.35f) { fx = crt_u(id, 60u + k) < 0.5f ? 0.06f * u : 1.0f - 0.06f * u; fy = v; }
        if (shz_fabsf(fx - 0.5f) > 0.14f || shz_fabsf(fy - 0.5f) > 0.16f) { *x = fx * 64.0f; *y = fy * 60.0f; return; }
    }
    *x = 4.0f; *y = 56.0f;
}

/* This moment's spots (t seconds, amp the degauss surge 0..1, wob its sideways wobble in cells) into s (CRT_SMEAR_MAX); the count. */
static inline unsigned crt_smear_spots(float t, float amp, float wob, crt_spot_t *s) {
    unsigned n = 0;
    const unsigned dots = CRT_SMEAR_DOTS + (unsigned)(CRT_SMEAR_DOTS_DEGAUSS * amp);
    for (uint32_t slot = 0; slot < dots; slot++) {   /* each slot respawns: a life of 0.5-1.5 s, a new place each */
        const float life = 0.5f + crt_u(slot, 1u), ph = (t + crt_u(slot, 2u) * life) * shz_invf(life), g = shz_floorf(ph), age = ph - g;
        const uint32_t id = slot * 1000u + (uint32_t)g;
        crt_spot_t *p = &s[n++];
        crt_smear_place(id, &p->x, &p->y);
        p->x += (crt_u(id, 3u) - 0.5f) * 4.4f * age * life + wob * shz_sinf(t * (2.0f * CRT_PI * 5.0f) + p->y * 0.6f);   /* drift ~10-20 px/s at 640 */
        p->ax = 1.0f / (1.8f * 1.8f * 1.1f);   /* wider than tall: the sideways smear */
        p->ay = 1.0f / 1.1f;
        p->a = shz_sinf(CRT_PI * age) * (0.8f + 0.2f * amp);
        const float *tint = crt_smear_tint[crt_hash(id, 4u) % 5u];
        for (unsigned ch = 0; ch < 3; ch++) p->g[ch] = tint[ch];
    }
    const float t7 = t - 7.0f * shz_floorf(t * (1.0f / 7.0f));
    const unsigned blobs = 2u + (unsigned)(2.0f * amp) + (t7 > 3.5f ? 1u : 0u);
    for (uint32_t b = 0; b < blobs && b < CRT_SMEAR_BLOBS; b++) {   /* dark haze: soft, slow */
        crt_spot_t *p = &s[n++];
        crt_smear_place(5000u + b, &p->x, &p->y);
        p->x += 2.5f * shz_sinf(t * 0.35f + (float)b * 1.7f) + wob * shz_sinf(t * (2.0f * CRT_PI * 4.0f) + (float)b);
        p->y += 1.5f * shz_cosf(t * 0.27f + (float)b);
        const float r = 3.0f + 2.0f * crt_u(b, 7u) + 3.0f * amp, ir2 = shz_invf(r * r);
        p->ax = ir2 * (1.0f / (1.3f * 1.3f));
        p->ay = ir2;
        p->a = 1.0f;
        for (unsigned ch = 0; ch < 3; ch++) p->g[ch] = 0.55f - 0.15f * amp;
    }
    return n;
}

/* Map row r's smear factors for n cells into fx (from the spots; amp > 0: the degauss rims too, t for their wobble). */
static inline void crt_smear_row(unsigned r, unsigned n, const crt_spot_t *s, unsigned ns, float t, float amp, float (*fx)[3]) {
    const float scale = 64.0f * shz_invf((float)n), iscale = (float)n * (1.0f / 64.0f), gy = (float)r;
    for (unsigned x = 0; x < n; x++) fx[x][0] = fx[x][1] = fx[x][2] = 1.0f;
    for (unsigned i = 0; i < ns; i++) {
        const float dy = gy - s[i].y, ey = s[i].ay * dy * dy;
        if (ey >= 4.0f || s[i].a <= 0.0f) continue;
        const float reach = shz_sqrtf((4.0f - ey) * shz_invf(s[i].ax));
        const float fa = (s[i].x - reach) * iscale, fb = (s[i].x + reach) * iscale + 1.0f;
        const int xa = fa < 0.0f ? 0 : (int)fa, xb = fb > (float)n ? (int)n : (int)fb;
        for (int x = xa; x < xb; x++) {
            const float dx = ((float)x + 0.5f) * scale - 0.5f - s[i].x, w = s[i].a * shz_expf(-(s[i].ax * dx * dx + ey));
            for (unsigned ch = 0; ch < 3; ch++) fx[x][ch] *= shz_fmaf(s[i].g[ch] - 1.0f, w, 1.0f);
        }
    }
    if (amp <= 0.0f) return;
    const shz_sincos_t turn = shz_sincosf(t * 4.0f);
    const float ring_r = 0.85f + 0.08f * shz_sinf(t * (2.0f * CRT_PI * 3.0f)), dyc = gy - 30.0f, ry = dyc * (1.0f / 30.0f);
    for (unsigned x = 0; x < n; x++) {   /* the rims: purple / green rings round the screen, three lobes turning */
        const float cx = ((float)x + 0.5f) * scale - 0.5f - 32.0f, rx = cx * (1.0f / 32.0f);
        const float d = (shz_vec2_magnitude(shz_vec2_init(rx, ry)) - ring_r) * (1.0f / 0.12f);
        if (d * d >= 6.0f) continue;
        const float il = shz_invf(shz_vec2_magnitude(shz_vec2_init(cx, dyc)) + 1e-6f), s1 = dyc * il, c1 = cx * il;
        const float s3 = s1 * (3.0f - 4.0f * s1 * s1), c3 = c1 * (4.0f * c1 * c1 - 3.0f);   /* sin / cos of 3 x the angle */
        const float *tint = s3 * turn.cos + c3 * turn.sin > 0.0f ? crt_smear_tint[0] : crt_smear_tint[1];
        const float w = shz_expf(-d * d) * amp * 0.8f;
        for (unsigned ch = 0; ch < 3; ch++) fx[x][ch] *= shz_fmaf(tint[ch] - 1.0f, w, 1.0f);
    }
}

/* The degauss surge and wobble dt seconds after it started (peak 1 at a load, CRT_DEGAUSS_BUMP for the bump). */
static inline void crt_degauss(float dt, float peak, float *amp, float *wob) {
    if (dt < 0.0f || dt >= CRT_DEGAUSS_END) { *amp = *wob = 0.0f; return; }
    *amp = peak * dce_expf(-dt * (1.0f / CRT_DEGAUSS_TAU));   /* #273: shz_expf read 0.971 at the start and up to 3.9 % off on the way */
    *wob = peak * 1.2f * dce_expf(-dt * (1.0f / CRT_DEGAUSS_WOB_TAU));
}

/* b6 REC ROOM warm trail (her BONUS SCORE reference; Gouache: 4 px at 320, additive, 0.30, warm; compensated YES): last frame added once, CRT_TRAIL_PX right, x 0.30 x
 * the tint; the map layer's vertex colour x (1 - 0.30 x tint) the same frame, so a flat area comes out as it was and only edges trail. 320x240 only. */
#define CRT_TRAIL_PX 4.0f
#define CRT_TRAIL_ARGB 0xff4d3d2au       /* 0.30 x (1, 0.8, 0.55): 77 61 42 */
#define CRT_TRAIL_MAP_ARGB 0xffadbfceu   /* 247 251 247 x (0.70 0.76 0.835): 173 191 206 */
#define CRT_TRAIL_GUARD 300u             /* frames: the front buffer read never saw a lit pixel in this many: trail off, one row */

/* The top-left corner mask's texel (x, y): black outside the quarter circle of radius CRT_CORNER_SIDE centred at (side, side), clear inside, one texel of soft edge. */
static inline uint16_t crt_corner_texel(unsigned x, unsigned y) {
    const float dx = (float)CRT_CORNER_SIDE - ((float)x + 0.5f), dy = (float)CRT_CORNER_SIDE - ((float)y + 0.5f);
    const float d2 = shz_vec2_magnitude_sqr(shz_vec2_init(dx, dy)), r = (float)CRT_CORNER_SIDE;
    if (d2 <= (r - 0.5f) * (r - 0.5f)) return 0u;
    if (d2 >= (r + 0.5f) * (r + 0.5f)) return 0xf000u;
    /* the edge texel: alpha by how far past the arc its centre lies, linear across one texel (d ~ r + t, t in -0.5..0.5) */
    const float t = (d2 - r * r) / (2.0f * r) + 0.5f;
    const unsigned a = (unsigned)(t * 15.0f + 0.5f);
    return (uint16_t)((a > 15u ? 15u : a) << 12);
}

#if defined(_arch_dreamcast)
/* The PVR re-initialised (level_pvr_start, menu_pvr_start, main.c): the textures went with it; made again on the next draw. */
void crt_filter_forget(void);
/* The player's FILTER value (menu.h VIDEO_CRT_*): video_apply_options and the front end set it. */
void crt_filter_set(int mode);
int crt_filter_mode(void);
/* Into the open translucent list, last: the whole frame of w x h pixels (h 480 or 240), its top-left at (x0, 0). Nothing at OFF. */
void crt_filter_draw(float x0, float w, float h);
/* #199 GRAMPA'S TV: at a level load (after its fit pass), the bleed map while VRAM keeps CRT_BLEED_RESERVE; `fit` (NULL in a cutscene) shrinks the world one texture step
 * and returns the bytes it saved (0: nothing more to shrink); called at most once. One serial row. Nothing unless GRAMPA'S TV. */
void crt_filter_load(uint32_t (*fit)(void));
/* #199 GRAMPA'S TV: early in the open translucent list (a full TA bin drops the late polygons): the bleed (this frame's strip of the map read from the front buffer of
 * fb_w x fb_h pixels, aa: 2 pixels a screen pixel) and the grain, over the frame of w x h at (x0, 0). Nothing unless GRAMPA'S TV. */
void crt_filter_early(float x0, float w, float h, unsigned fb_w, unsigned fb_h, int aa);
#endif

#endif
