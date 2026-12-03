/* SH4DER-PVR effects (src/pvr_fx.h; #303 step 2): the frame read, BLOOM, RAYS, CURVE. The calls and their order are the library demo's (cortana scratch sh4der_demo/main.c effects()):
 * read the frame on screen, take last frame's glow off it, upload the bloom map, then draw the bloom and the rays; the stamp goes last of the frame.
 * EYE, CA, TAA, FOCUS, AO (CAVITY) and VISOR (THERMAL) removed 2026-12-02 (Lead's order, removal (B)): the gain stays 1.0 (the history, unfeed, black-frame guard and fade stay). */
#include "pvr_fx.h"
#if PVR_FX_SUBSET
#include <kos.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sh4zam/shz_sh4zam.h>
#include "pvr_fx.h"
#include "sh4der_frame.h"
#include "sh4der_look.h"
#include "sh4der_glow.h"
#include "sh4der_shafts.h"
#include "sh4der_lens.h"
#include "serial_tier.h"   /* #496: SERIAL_VERBOSE (the Makefile passes it to this object: a PARITYTEST image 1) gates the evidence rows */
/* sh4der_lens.c's Dreamcast side has no prototypes in sh4der_lens.h (reported to Cortana 2026-11-11): declared here as the .c defines them. */
int sh4der_lens_init(void);
void sh4der_lens_forget(void);
int sh4der_lens_vignette_setup(float w, float h);
void sh4der_lens_vignette_draw(void);
void sh4der_lens_grain(uint32_t frame, float w, float h);

#define FX_BLOOM_Z 447.0f    /* the bloom and the rays, over the torch (432), under REC ROOM's map (450) and the HUD (1000) */
#define FX_STAMP_Z 9500.0f   /* over everything the frame draws, REC ROOM's and AERIALS' layers (CRT_Z 9000) too */
#define FX_SHAFTS_Z 425.0f   /* SH4FTS: under the glow, as the demo */
#define FX_WARM_FRAMES 45    /* #451 / #496: frames after a load / PVR reset in which the effects neither read nor draw (see sh4der_fx_forget). Was 3: the effects then switched on in the middle of the map's first long frames (her c20 log: a 494 ms hitch, then 40-67 ms frames) and she saw the screen flicker, the HUD ghosted, light effects on and off. 45 frames = 1.5 s at 30 fps, 2.3 s at 20 fps: the frame cadence has settled when the read starts */
#define FX_FADE_S 1.0f       /* #451 (Gouache) / #496: the glow, the rays, the shade map AND the vignette ease in together over this long after the plain frames, no hard step (was 0.5 s, the vignette had none); the grain follows when the fade is done */
#if SERIAL_VERBOSE   /* #496: the evidence rows (ms since boot, the per-read BRIGHT row) are PARITYTEST only (Lead 2026-12-03: release logs stay QUIET, campaign +0) */
#define FX_AT_FMT ", at %lu ms"
#define FX_AT_ARG , (unsigned long)timer_ms_gettime64()
#else
#define FX_AT_FMT ""
#define FX_AT_ARG
#endif
#define FX_ROWS 40u         /* #496: BRIGHT fx rows a load, one a read from the first read on (the stamp, the lag, the glow strength, the fade, the frame's light): her next boot shows whether the read is what flickers */
#define FX_BLACK_FRAMES 60   /* reads this dark in a row: the emulator hands the CPU a black frame (#277): the effects idle */


typedef struct {
    uint16_t raw[SH4DER_FRAME_GRID_X * SH4DER_FRAME_GRID_Y];    /* the read, one sample a cell (the black-frame guard, SH4FTS) */
    uint16_t dark[SH4DER_FRAME_GRID_X * SH4DER_FRAME_GRID_Y];   /* the darker of two samples (the glow's source) */
    sh4der_frame_hist_t hist;
    sh4der_glow_t bloom;
    uint8_t bloom_ok, bloom_tried, bloom_have, dead_said;
    unsigned black_run, dead;
    float bloom_now;
} fx_t;

static fx_t *fx;
static float fade_f;      /* #451: 0..1, the fade-in's progress (smoothstep of it scales the passes); reset by sh4der_fx_forget */
static uint64_t fade_us;   /* the last draw's timer_us (the frame read's own t0): the fade's time base */
static uint8_t warm_left;   /* #451: FX_WARM_FRAMES after every sh4der_fx_forget */
#if SERIAL_VERBOSE
static uint8_t fx_rows;     /* #496: BRIGHT fx rows left this load (FX_ROWS at sh4der_fx_forget) */
#endif
static int row_bloom, row_rays, row_curve, row_shafts;
static int row_box, row_edge, row_copies, row_halo, row_read;   /* #132: the box step, the stored-inverted ray copies and glow passes (pvr_fx.h) */
/* VIGNETTE and GRAIN: the library's overlays with its own strengths */
static int row_vig, row_grain;
static uint8_t lens_tried, lens_ok, vig_set;   /* the grain tile and the vignette (the release subset) */
static uint32_t lens_frame;
static float sun_u, sun_v, sun_share, sun_facing;
static sh4der_shafts_gpu_t shafts_gpu;   /* SH4FTS: the shade map's texture (16 KB VRAM) */
static uint16_t *shade_buf;              /* its RAM map, 128 x 64 RGB565, 32 byte aligned (16 KB, malloc while SH4FTS is on) */
static uint8_t shafts_ok, shafts_tried, shade_dirty;
static uint32_t read_us;

/* The VRAM gate (#336): a part is made only when `kb` KB + SH4DER_FX_VRAM_MARGIN_KB + the lazy uploads still to come are free (they upload on first use and nothing frees then:
 * the part never takes their bytes, so no "Texture upload failed"); otherwise its row idles until the next wake (fx_wake, #496). */
static uint32_t fx_lazy_kb;   /* the lazy bytes at the last check, KB (the log rows) */
static int vram_fits(unsigned kb) {
    const uint32_t lazy = level_lazy_left();
    fx_lazy_kb = lazy / 1024u;
    return pvr_mem_available() >= (unsigned long)(kb + SH4DER_FX_VRAM_MARGIN_KB) * 1024ul + lazy;
}
/* #496 (her order 2026-12-03: "get rid of that retry thing"): no timer. A refused part waits for a WAKE, set where the answer can have changed (a load, a row change, a lazy texture that landed or
 * failed in play: level.c): sh4der_fx_draw lets every pending part test its VRAM gate once while the flag is up, then clears it. Nothing asks twice for the same state, and the lazy walk
 * (level_lazy_left, every texture entry) runs only on a wake. */
static uint8_t fx_wake = 1;
void sh4der_fx_wake(void) { fx_wake = 1; }

void sh4der_fx_set(int bloom, int rays, int curve, int shafts) {
    row_shafts = shafts > 0 && shafts < SH4DER_FX_SHAFTS_STEPS ? shafts : 0;
    row_bloom = bloom > 0 && bloom < SH4DER_FX_BLOOM_STEPS ? bloom : 0;
    row_rays = rays > 0 && rays < SH4DER_FX_RAYS_STEPS ? rays : 0;
    row_curve = curve == 1;
    fx_wake = 1;   /* a row changed: a part that was refused may fit now, or one just turned on asks once */
    if (fx && fx->bloom_ok) sh4der_glow_curve(fx->bloom.lut, 0.80f, row_curve);   /* her CURVE: straight 0.80 (the library's table is squared 0.62) */
}

void sh4der_fx_set_read(int one) { row_read = one == 1; }

/* FRAME READ 1 READ (#303, Senior): sh4der_frame_read's grid with one 32-bit read a cell (the front buffer read as level.c FBPROBE / crt_filter.c bleed_read: the
 * pixel and its neighbour in one word). raw is the library's pixel; dark is the darker of that word's two pixels side by side, not of the pixel and the one 3 right and
 * 3 down: half the uncached video memory reads (the library's read was 1.44 ms on her b3 logs), and a lone hot pixel still lights nothing, but a 1-pixel-tall bright
 * line now feeds the glow. */
static unsigned frame_read_pairs(uint16_t raw[SH4DER_FRAME_GRID_X * SH4DER_FRAME_GRID_Y], uint16_t *dark, unsigned fb_w, unsigned fb_h) {
    const uintptr_t frame = PVR_GET(PVR_FB_ADDR) & (PVR_RAM_SIZE - 1u);
    const volatile uint16_t *fb = (const volatile uint16_t *)((uintptr_t)PVR_RAM_BASE + frame);
    if (fb_w < 2u || fb_h < 2u) return 0;
    for (unsigned y = 0; y < SH4DER_FRAME_GRID_Y; y++) {
        const volatile uint16_t *row = fb + (fb_h * (2u * y + 1u) / (2u * SH4DER_FRAME_GRID_Y)) * fb_w;   /* fb_w is even: every row starts on a word */
        for (unsigned x = 0; x < SH4DER_FRAME_GRID_X; x++) {
            const unsigned px = fb_w * (2u * x + 1u) / (2u * SH4DER_FRAME_GRID_X);
            const uint32_t two = *(const volatile uint32_t *)(row + (px & ~1u));
            const uint16_t lo = (uint16_t)two, hi = (uint16_t)(two >> 16);   /* little end first: lo is the left pixel */
            raw[y * SH4DER_FRAME_GRID_X + x] = (px & 1u) ? hi : lo;
            dark[y * SH4DER_FRAME_GRID_X + x] = sh4der_frame_min565(lo, hi);
        }
    }
    return sh4der_frame_stamp_id(fb[fb_w + 1u]);   /* the stamp's pixel (1, 1), as the library */
}

/* #308 (the dotted glow): the map is 80 x 60 cells, each ONE point sample of the frame (one or two pixels), thresholded, in an RGB565 map that is stretched 8x and added over a dithered frame: cell-to-cell
 * noise shows as dots exactly where the glow draws. A 3 x 3 tent (1 2 1 / 2 4 2 / 1 2 1, over 16) on the source grid, before the threshold and the upload, takes the single-cell sparkle out and keeps a broad
 * bright area; the unfeed (the glow drawn last frame) is taken off first, on the same grid. RGB565 average of two pixels per 32-bit word: (a & b) + (((a ^ b) & 0xF7DEF7DE) >> 1), floor; the tent is
 * average(average(left, right), centre), the same upright. SH4ZAM has no packed RGB565 operation (its vectors are float), so this is a hand loop. 2400 words a pass, about 20 operations a word. */
#ifndef SH4DER_FX_SMOOTH
#define SH4DER_FX_SMOOTH 1   /* 0: the library's grid as it was (A / B) */
#endif
static inline uint32_t avg565x2(uint32_t a, uint32_t b) { return (a & b) + (((a ^ b) & 0xF7DEF7DEu) >> 1); }
static __attribute__((unused)) void smooth_grid(uint16_t *g) {   /* unused with SH4DER_FX_SMOOTH 0 */
    enum { WORDS = SH4DER_GLOW_GRID_X / 2, ROWS = SH4DER_GLOW_GRID_Y };
    shz_alias_uint32_t *rows = (shz_alias_uint32_t *)g;
    uint32_t above[WORDS];
    for (unsigned y = 0; y < ROWS; y++) {   /* across: each row in place, the neighbours from the row's own unmodified words */
        shz_alias_uint32_t *r = rows + y * WORDS;
        uint32_t pw = r[0] << 16;   /* pixel 0's left is itself */
        for (unsigned x = 0; x < WORDS; x++) {
            const uint32_t w = r[x], nw = x + 1 < WORDS ? r[x + 1] : (w >> 16);   /* the last pixel's right is itself */
            const uint32_t l = (w << 16) | (pw >> 16), rt = (w >> 16) | (nw << 16);
            r[x] = avg565x2(avg565x2(l, rt), w);
            pw = w;
        }
    }
    for (unsigned y = 0; y < ROWS; y++) {   /* down: the row above is kept from before it was written */
        shz_alias_uint32_t *r = rows + y * WORDS;
        const shz_alias_uint32_t *below = y + 1 < ROWS ? r + WORDS : r;
        for (unsigned x = 0; x < WORDS; x++) {
            const uint32_t w = r[x], up = y ? above[x] : w;
            above[x] = w;
            r[x] = avg565x2(avg565x2(up, below[x]), w);
        }
    }
}

void sh4der_fx_set_box(int box, int edge, int copies, int halo) {
    row_box = box > 0 && box < SH4DER_FX_BOX_STEPS ? box : 0;
    row_edge = edge > 0 && edge < SH4DER_FX_EDGE_STEPS ? edge : 0;
    row_copies = copies > 0 && copies < SH4DER_FX_COPIES_STEPS ? copies : 0;
    row_halo = halo > 0 && halo < SH4DER_FX_HALO_STEPS ? halo : 0;
}

/* #132: the bloom's quads are clipped to the box by the PVR's user tile clip (32 px tiles, no library change, no VRAM): the tiles outside never get the glow's polygons, so the fill saving is real.
 * The clip command is a 32 byte header with the tile corners (inclusive); the glow's three headers say through their cmd word (clip mode, bits 17-16) whether they obey it. Box centred, width = the size, height 0.95 x. */
static void box_clip(pvr_poly_hdr_t *const *hd, int n, float w, float h, int hard) {
    const uint32_t mode = row_box && hard ? (uint32_t)PVR_USERCLIP_INSIDE : (uint32_t)PVR_USERCLIP_DISABLE;
    for (int i = 0; i < n; i++) hd[i]->cmd = (hd[i]->cmd & ~(3u << 16)) | (mode << 16);
    if (!row_box || !hard) return;
    const float size = sh4der_fx_box_size(row_box), bw = size, bh = shz_fminf(size * 0.95f, 1.0f);
    pvr_poly_hdr_t clip;
    memset(&clip, 0, sizeof(clip));
    clip.cmd = PVR_CMD_USERCLIP;
    clip.start_x = (uint32_t)(w * (0.5f - 0.5f * bw) * (1.0f / 32.0f));
    clip.start_y = (uint32_t)(h * (0.5f - 0.5f * bh) * (1.0f / 32.0f));
    clip.end_x = (uint32_t)(w * (0.5f + 0.5f * bw) * (1.0f / 32.0f) + 0.999f) - 1u;
    clip.end_y = (uint32_t)(h * (0.5f + 0.5f * bh) * (1.0f / 32.0f) + 0.999f) - 1u;
    pvr_prim(&clip, sizeof(clip));
}

/* BOX EDGE (#132): the bloom and the rays drawn as a grid that covers only the box, each vertex's strength fading to 0 over the edge width inside the box edge (smooth, both axes). No library
 * change: the library's own draw is a full-screen quad and the PVR tile clip is 32 px hard. The grid's lines: the box edges, the edge width in from each side, and (rays only) the
 * library's uniform lines between them (its fade is per vertex). The tile clip is not needed here: the geometry is the box. */
#define FX_LINES 16
typedef struct { float lx[FX_LINES], ly[FX_LINES], a[FX_LINES][FX_LINES]; int nx, ny; float x0, x1, y0, y1, fx, fy; } fx_box_t;   /* a: the edge fade of each grid point, once per setup (Senior's ask: it is the same for every copy and pass) */

static int feather_axis(float *ln, float lo, float hi, float f, int uniform) {
    int n = 0;
    ln[n++] = lo;
    if (f > 0.0f) {
        const float a = lo + f, b = hi - f;
        ln[n++] = a;
        for (int k = 1; k < uniform && n < FX_LINES - 3; k++) {
            const float c = (float)k * (1.0f / (float)uniform);
            if (c > a + 0.01f && c < b - 0.01f) ln[n++] = c;
        }
        if (b > a + 0.0001f) ln[n++] = b;
    }
    ln[n++] = hi;
    return n;
}

static float feather_a(const fx_box_t *b, float cu, float cv) {
    const float ax = shz_fminf(cu - b->x0, b->x1 - cu), ay = shz_fminf(cv - b->y0, b->y1 - cv);
    const float rx = b->fx > 0.0f ? sh4der_glow_smooth_(shz_fminf(shz_fmaxf(ax * shz_invf(b->fx), 0.0f), 1.0f)) : 1.0f;
    const float ry = b->fy > 0.0f ? sh4der_glow_smooth_(shz_fminf(shz_fmaxf(ay * shz_invf(b->fy), 0.0f), 1.0f)) : 1.0f;
    return rx * ry;
}

static void feather_setup(fx_box_t *b, float w, float h, int uniform) {
    (void)w; (void)h;
    const float size = sh4der_fx_box_size(row_box), bw = size, bh = shz_fminf(size * 0.95f, 1.0f), e = sh4der_fx_edge_width(row_edge);
    b->x0 = 0.5f - 0.5f * bw; b->x1 = 0.5f + 0.5f * bw; b->y0 = 0.5f - 0.5f * bh; b->y1 = 0.5f + 0.5f * bh;
    b->fx = shz_fminf(e * bw, 0.5f * bw); b->fy = shz_fminf(e * bh, 0.5f * bh);
    b->nx = feather_axis(b->lx, b->x0, b->x1, b->fx, uniform ? SH4DER_GLOW_MESH_X : 0);
    b->ny = feather_axis(b->ly, b->y0, b->y1, b->fy, uniform ? SH4DER_GLOW_MESH_Y : 0);
    for (int gy = 0; gy < b->ny; gy++)
        for (int gx = 0; gx < b->nx; gx++) b->a[gy][gx] = feather_a(b, b->lx[gx], b->ly[gy]);
}

static void feather_layer(const pvr_poly_hdr_t *hdr, int kind, float weight, const fx_box_t *b, float w, float h, float z) {   /* kind 0: the map, 1: its shrink */
    for (int gy = 0; gy + 1 < b->ny; gy++) {
        pvr_prim((void *)hdr, sizeof(*hdr));
        for (int gx = 0; gx < b->nx; gx++)
            for (int k = 0; k < 2; k++) {
                const float cu = b->lx[gx], cv = b->ly[gy + k];
                pvr_vertex_t *vp = pvr_dr_target();   /* KOS direct render, as sh4der_shafts_draw (Senior's ask) */
                vp->flags = gx == b->nx - 1 && k == 1 ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
                vp->x = cu * w;
                vp->y = cv * h;
                vp->z = z;
                if (kind == 0) sh4der_glow_ray_uv(1.0f, 0.5f, 0.5f, cu, cv, &vp->u, &vp->v);
                else { vp->u = sh4der_glow_tex_(cu, SH4DER_GLOW_SMALL_X, SH4DER_GLOW_SMALL_TEX_W); vp->v = sh4der_glow_tex_(cv, SH4DER_GLOW_SMALL_Y, SH4DER_GLOW_SMALL_TEX_H); }
                vp->argb = sh4der_glow_argb(weight * b->a[gy + k][gx]);
                vp->oargb = 0;
                pvr_dr_commit(vp);
            }
    }
}

/* The halo, packed (Senior, #132 / #303): the library splits each pass of at most 1.0 into the map x (1 - RADIUS) and the shrink x RADIUS, so a pass drew both at 0.5 and a strength of 3 took 6
 * full layers. The same totals in layers of at most 1.0 each: strength 2 is one map layer and one shrink layer, 3 is four (was six). ADD sums, so the frame gets the same light (the framebuffer
 * clamps at 1 either way); only the 8-bit rounding of the vertex colours differs. The library's draw with RADIUS 0 is the map alone at z + 0.25, RADIUS 1 the shrink alone at z + 0.5. */
static void halo_packed(const sh4der_glow_t *g, float w, float h, float strength, int feathered) {
    const float total[2] = { strength * (1.0f - SH4DER_GLOW_RADIUS), strength * SH4DER_GLOW_RADIUS };
    fx_box_t b;
    if (feathered) feather_setup(&b, w, h, 0);
    for (int kind = 0; kind < 2; kind++)
        for (int pass = 0; total[kind] - (float)pass > 0.001f && pass < 3; pass++) {
            const float wt = shz_fminf(total[kind] - (float)pass, 1.0f), z = FX_BLOOM_Z + 0.75f * (float)pass;
            if (feathered) feather_layer(kind ? &g->hdr_small : &g->hdr_big, kind, wt, &b, w, h, z + (kind ? 0.5f : 0.25f));
            else sh4der_glow_draw_halo(g, 0.0f, 0.0f, w, h, z, wt, kind ? 1.0f : 0.0f, 0.0f);
        }
}

/* The library's ray mesh over the whole screen (glow_copy's lines, no fade): the HARD box and no box (the tile clip cuts the HARD box). */
static void rays_grid_full(fx_box_t *b) {
    b->nx = SH4DER_GLOW_MESH_X + 1; b->ny = SH4DER_GLOW_MESH_Y + 1;
    for (int i = 0; i < b->nx; i++) b->lx[i] = (float)i * (1.0f / (float)SH4DER_GLOW_MESH_X);
    for (int i = 0; i < b->ny; i++) b->ly[i] = (float)i * (1.0f / (float)SH4DER_GLOW_MESH_Y);
    for (int gy = 0; gy < b->ny; gy++)
        for (int gx = 0; gx < b->nx; gx++) b->a[gy][gx] = 1.0f;
}

/* The rays, merged (Senior, #132 / #303): sh4der_glow_draw_rays drew every copy once a pass, each pass at most share 1.0, so rays 4 were 4 x 6 = 24 full layers of the same mesh. A copy's vertex
 * colour is WEIGHT x DECAY^(i-1) x (1 - smooth(distance)) x the sun's fade x share (sh4der_glow_ray_colour, never past 0.35 a pass): the passes sum to that with share = the whole `total`. Each copy
 * is now drawn in layers of at most 1.0 a vertex, layer k at clamp(v - k, 0, 1): the layers sum to v at every vertex and the PVR's colour is linear across a strip, so the frame gets the same
 * light; only copy 1 at rays 4 (0.35 x 4 = 1.4) takes a second layer: 7 layers, was 24. The copy-free part of the colour (distance and box fade) is worked out once per grid point, not per
 * copy and pass. A strip whose every vertex is 0 in that layer is not sent (the light's far side). */
static void rays_merged(const sh4der_glow_t *g, float w, float h, float su, float sv, float total, int rays, int feathered) {
    const float sun_fade = sh4der_glow_sun_fade(su, sv);
    float base[FX_LINES][FX_LINES], row_max[FX_LINES];
    fx_box_t b;
    if (!(sun_fade * total > 0.0f)) return;
    if (feathered) feather_setup(&b, w, h, 1);
    else rays_grid_full(&b);
    for (int gy = 0; gy < b.ny; gy++) {
        row_max[gy] = 0.0f;
        for (int gx = 0; gx < b.nx; gx++) {
            const float dx = (b.lx[gx] - su) * SH4DER_GLOW_ASPECT, dy = b.ly[gy] - sv;
            const float t = sh4der_len2_(dx, dy) * (1.0f / (SH4DER_GLOW_RAY_REACH * SH4DER_GLOW_RAY_REACH));
            base[gy][gx] = (1.0f - sh4der_glow_smooth_(t)) * sun_fade * b.a[gy][gx];
            row_max[gy] = shz_fmaxf(row_max[gy], base[gy][gx]);
        }
    }
    for (int i = 1; i <= rays && i <= 6; i++) {
        const float wi = sh4der_glow_ray_weight(i) * total, s = sh4der_glow_ray_scale(i);
        for (int layer = 0; layer < 4 && wi - (float)layer > 1.0f / 255.0f; layer++) {
            const float z = FX_BLOOM_Z + 3.0f + 0.5f * (float)layer + 0.05f * (float)i;
            for (int gy = 0; gy + 1 < b.ny; gy++) {
                if (wi * shz_fmaxf(row_max[gy], row_max[gy + 1]) - (float)layer <= 1.0f / 255.0f) continue;   /* the whole strip 0 in this layer */
                pvr_prim((void *)&g->hdr_big, sizeof(g->hdr_big));
                for (int gx = 0; gx < b.nx; gx++)
                    for (int k = 0; k < 2; k++) {
                        const float cu = b.lx[gx], cv = b.ly[gy + k];
                        pvr_vertex_t *vp = pvr_dr_target();   /* KOS direct render */
                        vp->flags = gx == b.nx - 1 && k == 1 ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
                        vp->x = cu * w;
                        vp->y = cv * h;
                        vp->z = z;
                        sh4der_glow_ray_uv(s, su, sv, cu, cv, &vp->u, &vp->v);
                        vp->argb = sh4der_glow_argb(wi * base[gy + k][gx] - (float)layer);   /* argb saturates to 0..1 */
                        vp->oargb = 0;
                        pvr_dr_commit(vp);
                    }
            }
        }
    }
}

/* #333 PVR vignette (her b6 order; Cortana's mesh B, Gouache's pick "felt, not seen"): the library's look on fewer vertices. 16 spokes (sh4der_lens_vig_spokes on a 16 spoke
 * shape, the same rim past the corners), 3 bands, its rings at 0.60 / 0.80 / 1.00 and the rim, each ring the library's multiplier there (sh4der_lens_vig_m: 1.00, 0.84, 0.60, 0.55):
 * 102 vertices a frame for CLASSIC's 594; max 10.3 / 255 off CLASSIC (Cortana's raster, vig_mock numbers). Same fill (72 % of the screen), one TR header, pvr_prim strips. */
#define VIG_PVR_RINGS 4
static const float vig_pvr_ring[VIG_PVR_RINGS - 1] = { 0.60f, 0.80f, 1.00f };   /* metric radius (1 at the middle of a screen edge); the 4th ring is the rim */
static uint8_t vig_classic, vig_pvr_set;
static sh4der_lens_vig_t vig_pvr;
static sh4der_lens_spokes_t vig_pvr_spokes;
static float vig_pvr_lam[VIG_PVR_RINGS];   /* each ring as a share of the rim */
static uint32_t vig_pvr_argb[VIG_PVR_RINGS];
static pvr_poly_hdr_t vig_pvr_hdr;
void sh4der_fx_set_vig_classic(int classic) { vig_classic = classic == 1; }
static int vig_pvr_setup(float w, float h) {
    pvr_poly_cxt_t c;
    sh4der_lens_vig_default(&vig_pvr, w, h);
    vig_pvr.spokes = 16;
    if (!sh4der_lens_vig_spokes(&vig_pvr, &vig_pvr_spokes)) return 0;
    const float rim = 1.1f * sh4der_lens_vig_r(&vig_pvr, 0.5f * w, 0.5f * h);   /* sh4der_lens_vig_band's rim */
    for (int i = 0; i < VIG_PVR_RINGS; i++) {
        const float rho = i < VIG_PVR_RINGS - 1 ? shz_fminf(vig_pvr_ring[i], rim) : rim;
        vig_pvr_lam[i] = rho * shz_invf(rim);
        vig_pvr_argb[i] = sh4der_lens_vig_argb(&vig_pvr, sh4der_lens_vig_m(&vig_pvr, rho));
    }
    pvr_poly_cxt_col(&c, PVR_LIST_TR_POLY);   /* the library's vignette header (sh4der_lens_init): multiply, no depth, no culling, Gouraud */
    c.depth.comparison = PVR_DEPTHCMP_ALWAYS;
    c.depth.write = PVR_DEPTHWRITE_DISABLE;
    c.gen.culling = PVR_CULLING_NONE;
    c.gen.shading = PVR_SHADE_GOURAUD;
    c.blend.src = PVR_BLEND_DESTCOLOR;
    c.blend.dst = PVR_BLEND_ZERO;
    pvr_poly_compile(&vig_pvr_hdr, &c);
    return 1;
}
static uint32_t vig_fade_argb(uint32_t argb, float f) {   /* #496: a multiply colour eased from white (no vignette) to its own: each colour channel c -> c + (255 - c) (1 - f), the alpha as it is */
    uint32_t out = argb & 0xff000000u;
    for (unsigned s = 0; s < 24u; s += 8u) { const uint32_t c = argb >> s & 255u; out |= (c + (uint32_t)((float)(255u - c) * (1.0f - f) + 0.5f)) << s; }
    return out;
}
static void vig_pvr_draw(float fade) {
    const float hw = 0.5f * vig_pvr.w, hh = 0.5f * vig_pvr.h;
    uint32_t col[VIG_PVR_RINGS];
    for (int i = 0; i < VIG_PVR_RINGS; i++) col[i] = fade < 1.0f ? vig_fade_argb(vig_pvr_argb[i], fade) : vig_pvr_argb[i];
    const unsigned n = vig_pvr_spokes.n;
    pvr_vertex_t p = { 0 };
    p.z = SH4DER_LENS_Z_VIG;
    pvr_prim(&vig_pvr_hdr, sizeof(vig_pvr_hdr));
    for (int b = 0; b < VIG_PVR_RINGS - 1; b++)   /* band b: ring b to ring b + 1, one strip round the screen (spoke 0 again last) */
        for (unsigned j = 0; j <= n; j++)
            for (int k = 0; k < 2; k++) {
                p.flags = j == n && k ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
                p.x = hw + vig_pvr_spokes.px[j] * vig_pvr_lam[b + k];
                p.y = hh + vig_pvr_spokes.py[j] * vig_pvr_lam[b + k];
                p.argb = col[b + k];
                pvr_prim(&p, sizeof(p));
            }
}

void sh4der_fx_set_lens(int vignette, int grain) { row_vig = vignette == 1; row_grain = grain == 1; fx_wake = 1; }
int sh4der_fx_active(void) { return row_bloom || row_rays || row_shafts || row_vig || row_grain; }
uint32_t sh4der_fx_read_us(void) { return read_us; }
void sh4der_fx_sun(float su, float sv, float share, float facing) { sun_u = su; sun_v = sv; sun_share = share; sun_facing = facing; }

static void want_shafts(int on);
static void want_lens(int vig, int grain);
static void release(void) {
    want_shafts(0);
    want_lens(0, 0);
    if (!fx) return;
    if (fx->bloom_ok) sh4der_glow_free(&fx->bloom);
    free(fx);
    fx = NULL;
}

void sh4der_fx_forget(void) {
    if (fx) {
        fx->bloom_ok = fx->bloom_tried = fx->bloom_have = 0;
        /* #451 (her b13, real hardware: a dark tint with the HUD in it at the start of every load, the game laggy meanwhile): the state of the scene before the load stayed: the stamp history
         * (gain, glow strength per frame id), the dark-run count. The first frame read after a load sees the loading screen, not a game frame (its stamp id belongs to the old scene), so
         * the glow-unfeed / SH4FTS shade map were built from a stale gain and a dark picture and drawn UNDER the HUD for as long as the first (long) frames stayed on the screen. Now the
         * history starts new, and the first FX_WARM_FRAMES frames draw the plain game (no read, no pass). */
        sh4der_frame_hist_reset(&fx->hist);
        fx->black_run = 0; fx->dead = 0;
    }
    warm_left = FX_WARM_FRAMES;
#if SERIAL_VERBOSE
    fx_rows = (uint8_t)FX_ROWS;
#endif
    fade_f = 0.0f; fade_us = 0;
    shafts_ok = shafts_tried = 0;
    fx_wake = 1;   /* #336: a new load asks at once */   /* the texture went with the PVR's; the RAM map stays and is cleared again */
    lens_ok = lens_tried = vig_set = vig_pvr_set = 0;   /* the grain tile went too */
    sh4der_lens_forget();
    shade_dirty = 1;
}

static int ensure(void) {
    if (fx) return 1;
    fx = (fx_t *)calloc(1, sizeof(*fx));
    if (!fx) { printf("SH4DER FX: no RAM for the frame read (%u KB)\n", (unsigned)(sizeof(fx_t) / 1024u)); return 0; }
    sh4der_frame_hist_reset(&fx->hist);
    printf("SH4DER FX: frame read state %u KB RAM\n", (unsigned)(sizeof(fx_t) / 1024u));
    return 1;
}

/* The bloom map and its shrink, 17 KB of texture RAM, while the row is on (#336: a refusal waits for the next wake, #496; bloom_tried = the idle row was said). */
static void want_bloom(int on) {
    if (!fx) return;
    if (!on) {
        if (fx->bloom_ok) { sh4der_glow_free(&fx->bloom); fx->bloom_ok = fx->bloom_have = 0; }
        fx->bloom_tried = 0;
        return;
    }
    if (fx->bloom_ok || !fx_wake) return;
    if (vram_fits(17) && sh4der_glow_init(&fx->bloom)) {
        fx->bloom_ok = 1;
        fx->bloom.keep = 128;   /* each upload half way to the new map: no pulse from a read that is one or two frames old (the demo's) */
        sh4der_glow_curve(fx->bloom.lut, 0.80f, row_curve);
        printf("SH4DER FX: BLOOM / RAYS on, 17 KB, VRAM %lu KB free, lazy %lu KB to come" FX_AT_FMT "\n", (unsigned long)(pvr_mem_available() / 1024u), (unsigned long)fx_lazy_kb FX_AT_ARG);
    } else if (!fx->bloom_tried) {
        fx->bloom_tried = 1;
        printf("SH4DER FX: BLOOM / RAYS need 17 + %u KB over the lazy %lu KB, %lu KB free: idle, asks again\n", (unsigned)SH4DER_FX_VRAM_MARGIN_KB, (unsigned long)fx_lazy_kb, (unsigned long)(pvr_mem_available() / 1024u));
    }
}

/* SH4FTS: the shade map's texture (16 KB VRAM) and its RAM map (16 KB), while the row is on (#336: woken as the bloom; shafts_tried = the idle row was said). */
static void want_shafts(int on) {
    if (!on) {
        if (shafts_ok) sh4der_shafts_shutdown(&shafts_gpu);
        shafts_ok = shafts_tried = shade_dirty = 0;
        free(shade_buf);
        shade_buf = NULL;
        return;
    }
    if (shafts_ok || !fx_wake) return;
    if (vram_fits(16)) {
        if (!shade_buf) shade_buf = (uint16_t *)memalign(32, SH4DER_GLOW_TEX_W * SH4DER_GLOW_TEX_H * 2u);
        if (shade_buf && sh4der_shafts_init(&shafts_gpu) == 0) {
            shafts_ok = 1;
            sh4der_shafts_clear(shade_buf, SH4DER_GLOW_TEX_W, SH4DER_GLOW_TEX_H);
            shade_dirty = 1;
            printf("SH4DER FX: SH4FTS on, 16 KB, VRAM %lu KB free, lazy %lu KB to come" FX_AT_FMT "\n", (unsigned long)(pvr_mem_available() / 1024u), (unsigned long)fx_lazy_kb FX_AT_ARG);
            return;
        }
    }
    if (!shafts_tried) {
        shafts_tried = 1;
        printf("SH4DER FX: SH4FTS needs 16 + %u KB over the lazy %lu KB and 16 KB of RAM, %lu KB free: idle, asks again\n", (unsigned)SH4DER_FX_VRAM_MARGIN_KB, (unsigned long)fx_lazy_kb, (unsigned long)(pvr_mem_available() / 1024u));
    }
}

/* The grain tile while its row is on; it does not fit: says so once and idles. */
static void want_lens(int vig, int grain) {
    (void)vig;
    if (grain && !lens_ok && fx_wake) {   /* #336: woken as the bloom; lens_tried = the idle row was said */
        lens_ok = vram_fits(8) ? sh4der_lens_init() : 0;
        if (lens_ok) printf("SH4DER FX: GRAIN on, 8 KB, VRAM %lu KB free, lazy %lu KB to come" FX_AT_FMT "\n", (unsigned long)(pvr_mem_available() / 1024u), (unsigned long)fx_lazy_kb FX_AT_ARG);
        else if (!lens_tried) { lens_tried = 1; printf("SH4DER FX: GRAIN needs 8 + %u KB over the lazy %lu KB, %lu KB free: idle, asks again\n", (unsigned)SH4DER_FX_VRAM_MARGIN_KB, (unsigned long)fx_lazy_kb, (unsigned long)(pvr_mem_available() / 1024u)); }
    }
}

void sh4der_fx_draw(float w, float h, unsigned fb_w, unsigned fb_h, int paused) {
    if (!sh4der_fx_active()) {
        if (fx) release();
        return;
    }
    if (paused || !ensure()) return;
    if (warm_left) {   /* #451: the first frames of a load are the plain game; the next real frame reads a game frame carrying the new stamp */
        if (--warm_left == 0) printf("SH4DER FX: warm-up over (%d frames without a read or a pass after the load)" FX_AT_FMT "\n", FX_WARM_FRAMES FX_AT_ARG);
        return;
    }
    want_bloom(row_bloom || row_rays);
    want_shafts(row_shafts);
    want_lens(row_vig, row_grain);
    fx_wake = 0;   /* every pending part has asked once for this state */
    fx_t *s = fx;
    const uint64_t t0 = timer_us_gettime64();
    if (fade_f < 1.0f) {   /* #451: dt from the read's own timer, clamped to 0.1 s (a long first frame counts 0.1 s, never the whole fade) */
        const float dt = fade_us && t0 > fade_us ? shz_fminf((float)(t0 - fade_us) * 1e-6f, 0.1f) : 1.0f / 30.0f;
        fade_f = shz_fminf(fade_f + dt * (1.0f / FX_FADE_S), 1.0f);
    }
    fade_us = t0;
    const float fade = fade_f * fade_f * (3.0f - 2.0f * fade_f);   /* smoothstep: no step at either end */
    const int glow_read = (row_bloom || row_rays) && s->bloom_ok;   /* the second sample a cell is the glow's source only: SH4FTS reads raw (half the reads, Senior #303) */
    const unsigned id = glow_read && row_read ? frame_read_pairs(s->raw, s->dark, fb_w, fb_h) : sh4der_frame_read(s->raw, glow_read ? s->dark : NULL, fb_w, fb_h);
    read_us = (uint32_t)(timer_us_gettime64() - t0);
    static uint16_t read_frames;   /* once per boot of the rows and once per read mode: what the frame read cost (the rest of the effects is the frame profile's) */
    static int read_mode = -1;
    const int mode = glow_read ? 1 + row_read : 0;   /* 0: raw only, 1: two pixels 3 apart, 2: one word */
    if (mode != read_mode) { read_mode = mode; read_frames = 0; }
    if (++read_frames == 120u) printf("SH4DER FX: frame read %lu us (80 x 60 grid, %s)\n", (unsigned long)read_us, mode == 0 ? "one sample a cell" : mode == 1 ? "two samples a cell" : "one word a cell");
    unsigned sum = 0;
    for (unsigned i = 0; i < SH4DER_FRAME_GRID_X * SH4DER_FRAME_GRID_Y; i++) sum += sh4der_look_luma565(s->raw[i]);
#if SERIAL_VERBOSE
    if (fx_rows) { fx_rows--; printf("BRIGHT fx id %u last %u gl %.2f fade %.2f light %u blk %u read %lu us at %lu ms\n", id, s->hist.id, (double)s->hist.glow[id], (double)fade, sum * 100u / (SH4DER_FRAME_GRID_X * SH4DER_FRAME_GRID_Y), s->black_run, (unsigned long)read_us, (unsigned long)timer_ms_gettime64()); }   /* #496: id = the stamp this read saw, last = the newest frame's: last - id (mod 8) is how old the picture is; gl = what the glow was drawn with on it */
#endif
    if (sum < (SH4DER_FRAME_GRID_X * SH4DER_FRAME_GRID_Y) / 8u) {   /* black: a lit frame has a mean luma well above 1/8 of a bin (Flycast reads zeros: issue #277) */
        if (++s->black_run >= FX_BLACK_FRAMES && !s->dead) {
            s->dead = 1;
            if (!s->dead_said) { s->dead_said = 1; printf("SH4DER FX: the frame read is black (an emulator?): BLOOM / RAYS idle until it shows light\n"); }
        }
    } else {
        s->black_run = 0;
        s->dead = 0;
    }
    const int map_on = (row_bloom || row_rays) && s->bloom_ok && !s->dead;
    if (map_on) {
        uint16_t *grid = s->dark;
        const float gl = s->hist.glow[id];
        if (s->bloom_have && gl > 0.0f) {
            float big, small;
            sh4der_glow_halo(gl, SH4DER_GLOW_RADIUS, &big, &small);   /* the strength the read frame was drawn with, all passes */
            sh4der_glow_unfeed(grid, SH4DER_GLOW_GRID_X, SH4DER_GLOW_GRID_Y, s->bloom.stage, SH4DER_GLOW_TEX_W, s->bloom.stage_small, SH4DER_GLOW_SMALL_TEX_W, big, small);
        }
        sh4der_frame_degain(grid, SH4DER_GLOW_GRID_X * SH4DER_GLOW_GRID_Y, s->hist.gain[id]);   /* the stored gain off the bloom's source (always 1 since EYE left: a no-op, kept for the library's order) */
#if SH4DER_FX_SMOOTH
        smooth_grid(grid);   /* #308: after the unfeed and the degain, before the threshold */
#endif
        sh4der_glow_upload(&s->bloom, grid);
        s->bloom_have = 1;
    } else {
        s->bloom_have = 0;
    }
    if (row_shafts && shafts_ok && shade_buf) {   /* the read's dark cells cast away from the light (the demo's order: under the glow) */
        const float toward = sun_share > 0.0f && !s->dead ? sh4der_shafts_toward(sun_facing) : 0.0f;
        if (toward * fade > 0.01f) {
            sh4der_shafts_map(shade_buf, SH4DER_GLOW_TEX_W, s->raw, sun_u, sun_v, sh4der_shafts_depth(sh4der_fx_shafts_value(row_shafts), toward * fade));
            sh4der_shafts_upload(&shafts_gpu, shade_buf);
            shade_dirty = 1;
            pvr_poly_hdr_t *const sh[1] = { &shafts_gpu.hdr };
            box_clip(sh, 1, w, h, 1);   /* #132 SH4FTS: the box too, always the hard tile edge (a multiply layer cannot fade to neutral by vertex colour) */
            sh4der_shafts_draw(&shafts_gpu, sun_u, sun_v, sh4der_shafts_scale(sh4der_fx_shafts_value(row_shafts)), w, h, FX_SHAFTS_Z);
        } else if (shade_dirty) {
            sh4der_shafts_clear(shade_buf, SH4DER_GLOW_TEX_W, SH4DER_GLOW_TEX_H);   /* no light in view: the map starts clean next time (once) */
            shade_dirty = 0;
        }
    }
    float drawn = 0.0f;
    if (map_on && s->bloom_have) {
        /* A draw adds at most the map x 1: a strength past that is more passes. */
        s->bloom_now = SH4DER_GLOW_STRENGTH * sh4der_fx_bloom_value(row_bloom);   /* the eye's factor was 1 with EYE OFF (removed 2026-12-02) */
        float left = row_bloom ? s->bloom_now * fade : 0.0f;
        drawn = shz_fminf(left, (float)sh4der_fx_halo_passes(row_halo));   /* #132: what the passes below can draw (a pass adds at most 1.0), the strength the next read unfeeds; outside the box nothing is drawn and the cells are never seen */
        const int feathered = row_box && row_edge;   /* #132 BOX EDGE: the grid covers only the box, no tile clip */
        pvr_poly_hdr_t *const bh[3] = { &s->bloom.hdr_big, &s->bloom.hdr_small, &s->bloom.hdr_darken };
        box_clip(bh, 3, w, h, !feathered);   /* #132 the box (HARD edge: the PVR tile clip) */
        if (drawn > 0.001f) halo_packed(&s->bloom, w, h, drawn, feathered);
        left = row_rays && sun_share > 0.0f ? sun_share * sh4der_fx_rays_value(row_rays) * fade : 0.0f;
        rays_merged(&s->bloom, w, h, sun_u, sun_v, shz_fminf(left, 4.0f), sh4der_fx_copies(row_copies), feathered);   /* the old four passes' cap; 6 copies (RAY COPIES, #132): a longer, smoother streak than the default 4 */
    }
    if (row_vig && vig_classic) { if (!vig_set) vig_set = (uint8_t)sh4der_lens_vignette_setup(w, h); if (vig_set) sh4der_lens_vignette_draw(); }   /* #333 CLASSIC: DEBUG > LENS */
    else if (row_vig) { if (!vig_pvr_set) { vig_pvr_set = (uint8_t)vig_pvr_setup(w, h); 
#if SERIAL_VERBOSE
        if (vig_pvr_set) printf("SH4DER FX: VIGNETTE on, at %lu ms\n", (unsigned long)timer_ms_gettime64());
#endif
    } if (vig_pvr_set) vig_pvr_draw(fade); }   /* #333 PVR: the release vignette, eased in with the glow (#496) */
    if (row_grain && lens_ok && fade_f >= 1.0f) sh4der_lens_grain(lens_frame++, w, h);   /* #496: the grain follows once the rest has faded in */
    sh4der_frame_next(&s->hist, 1.0f, 0.0f, drawn);   /* this frame's stamp, and what it is drawn with (gain 1: no EYE) */
}

void sh4der_fx_stamp(void) {
    if (fx) sh4der_frame_stamp_draw(fx->hist.id, FX_STAMP_Z);
}
#endif /* PVR_FX_SUBSET */
