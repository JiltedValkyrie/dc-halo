/* SH4DER-PVR effects (src/pvr_fx.h; #303 step 2): the frame read, EYE, BLOOM, RAYS, CURVE. The calls and their order are the library demo's (cortana scratch sh4der_demo/main.c effects()):
 * read the frame on screen, take last frame's gain and glow off it, solve the eye, upload the bloom map, then draw the look layers, the bloom and the rays; the stamp goes last of the frame. */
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

#define FX_LOOK_Z 435.0f     /* over the torch (432) and the darkening's world (440 is EYE ADAPT's own), as the demo: the look layers */
#define FX_BLOOM_Z 447.0f    /* the bloom and the rays, over EYE ADAPT (440 / 445), under REC ROOM's map (450) and the HUD (1000) */
#define FX_STAMP_Z 9500.0f   /* over everything the frame draws, REC ROOM's and AERIALS' layers (CRT_Z 9000) too */
#define FX_SHAFTS_Z 425.0f   /* SH4FTS: under the eye's layers (435) and the glow, as the demo */
#define FX_BLACK_FRAMES 60   /* reads this dark in a row: the emulator hands the CPU a black frame (#277): the effects idle */

#define eye_level SH4DER_FX_EYE_LEVEL
#define bloom_level SH4DER_FX_BLOOM_LEVEL
#define rays_level SH4DER_FX_RAYS_LEVEL
#define shafts_level SH4DER_FX_SHAFTS_LEVEL

typedef struct {
    uint16_t raw[SH4DER_FRAME_GRID_X * SH4DER_FRAME_GRID_Y];    /* the read, one sample a cell (the eye's histogram) */
    uint16_t dark[SH4DER_FRAME_GRID_X * SH4DER_FRAME_GRID_Y];   /* the darker of two samples (the glow's source) */
    sh4der_look_bins_t bins;
    sh4der_look_params_t params;
    sh4der_look_eye_t eye;
    sh4der_look_layer_t layers[SH4DER_LOOK_LAYERS];
    int layer_n;
    sh4der_frame_hist_t hist;
    sh4der_glow_t bloom;
    uint8_t bloom_ok, bloom_tried, bloom_have, dead_said;
    unsigned black_run, dead;
    float bloom_now;
} fx_t;

static fx_t *fx;
static int row_eye, row_bloom, row_rays, row_curve, row_shafts;
static float sun_u, sun_v, sun_share, sun_facing;
static sh4der_shafts_gpu_t shafts_gpu;   /* SH4FTS: the shade map's texture (16 KB VRAM) */
static uint16_t *shade_buf;              /* its RAM map, 128 x 64 RGB565, 32 byte aligned (16 KB, malloc while SH4FTS is on) */
static uint8_t shafts_ok, shafts_tried, shade_dirty;
static pvr_poly_hdr_t look_hdr[4];
static uint8_t hdr_ready;
static uint32_t read_us;

static void flat_header(pvr_poly_hdr_t *h, int src, int dst) {
    pvr_poly_cxt_t c;
    pvr_poly_cxt_col(&c, PVR_LIST_TR_POLY);
    c.gen.culling = PVR_CULLING_NONE;
    c.depth.comparison = PVR_DEPTHCMP_ALWAYS;
    c.depth.write = PVR_DEPTHWRITE_DISABLE;
    c.blend.src = src; c.blend.dst = dst;
    pvr_poly_compile(h, &c);
}

static void make_headers(void) {
    static const int src_of[4] = { PVR_BLEND_ZERO, PVR_BLEND_DESTCOLOR, PVR_BLEND_ONE, PVR_BLEND_INVDESTCOLOR };   /* sh4der_look.h's kinds */
    static const int dst_of[4] = { PVR_BLEND_DESTCOLOR, PVR_BLEND_ONE, PVR_BLEND_ONE, PVR_BLEND_ZERO };
    for (int k = 0; k < 4; k++) flat_header(&look_hdr[k], src_of[k], dst_of[k]);
    hdr_ready = 1;
}

static void quad(const pvr_poly_hdr_t *h, float x, float y, float w, float hh, float z, uint32_t argb) {
    pvr_prim((void *)h, sizeof(*h));
    for (int q = 0; q < 4; q++) {
        pvr_vertex_t v;
        v.flags = q == 3 ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
        v.x = x + ((q & 1) ? w : 0.0f); v.y = y + ((q & 2) ? hh : 0.0f); v.z = z;
        v.u = 0.0f; v.v = 0.0f;
        v.argb = argb; v.oargb = 0;
        pvr_prim(&v, sizeof(v));
    }
}

void sh4der_fx_set(int eye, int bloom, int rays, int curve, int shafts) {
    row_shafts = shafts > 0 && shafts < SH4DER_FX_SHAFTS_STEPS ? shafts : 0;
    row_eye = eye > 0 && eye < SH4DER_FX_EYE_STEPS ? eye : 0;
    row_bloom = bloom > 0 && bloom < SH4DER_FX_BLOOM_STEPS ? bloom : 0;
    row_rays = rays > 0 && rays < SH4DER_FX_RAYS_STEPS ? rays : 0;
    row_curve = curve == 1;
    if (fx && fx->bloom_ok) sh4der_glow_curve(fx->bloom.lut, 0.80f, row_curve);   /* her CURVE: straight 0.80 (the library's table is squared 0.62) */
}

int sh4der_fx_active(void) { return row_eye || row_bloom || row_rays || row_shafts; }
uint32_t sh4der_fx_read_us(void) { return read_us; }
void sh4der_fx_sun(float su, float sv, float share, float facing) { sun_u = su; sun_v = sv; sun_share = share; sun_facing = facing; }

static void want_shafts(int on);
static void release(void) {
    want_shafts(0);
    if (!fx) return;
    if (fx->bloom_ok) sh4der_glow_free(&fx->bloom);
    free(fx);
    fx = NULL;
}

void sh4der_fx_forget(void) {   /* the PVR's textures went: the map is gone, nothing to free; the state is rebuilt when a row is on */
    if (fx) { fx->bloom_ok = fx->bloom_tried = fx->bloom_have = 0; }
    shafts_ok = shafts_tried = 0;   /* the texture went with the PVR's; the RAM map stays and is cleared again */
    shade_dirty = 1;
    hdr_ready = 0;
}

static int ensure(void) {
    if (fx) return 1;
    fx = (fx_t *)calloc(1, sizeof(*fx));
    if (!fx) { printf("SH4DER FX: no RAM for the frame read (%u KB)\n", (unsigned)(sizeof(fx_t) / 1024u)); return 0; }
    sh4der_look_bins(&fx->bins);
    sh4der_look_params_default(&fx->params);
    sh4der_look_eye_reset(&fx->eye);
    sh4der_frame_hist_reset(&fx->hist);
    printf("SH4DER FX: frame read state %u KB RAM\n", (unsigned)(sizeof(fx_t) / 1024u));
    return 1;
}

/* The bloom map and its shrink, 17 KB of texture RAM, once per request (a failure is not tried again until the rows change). */
static void want_bloom(int on) {
    if (!fx) return;
    if (!on) {
        if (fx->bloom_ok) { sh4der_glow_free(&fx->bloom); fx->bloom_ok = fx->bloom_have = 0; }
        fx->bloom_tried = 0;
        return;
    }
    if (fx->bloom_ok || fx->bloom_tried) return;
    fx->bloom_tried = 1;
    if (sh4der_glow_init(&fx->bloom)) {
        fx->bloom_ok = 1;
        fx->bloom.keep = 128;   /* each upload half way to the new map: no pulse from a read that is one or two frames old (the demo's) */
        sh4der_glow_curve(fx->bloom.lut, 0.80f, row_curve);
        printf("SH4DER FX: bloom map on, VRAM %lu KB free\n", (unsigned long)(pvr_mem_available() / 1024u));
    } else {
        printf("SH4DER FX: BLOOM / RAYS need 17 KB of VRAM, %lu KB free: idle\n", (unsigned long)(pvr_mem_available() / 1024u));
    }
}

/* SH4FTS: the shade map's texture (16 KB VRAM) and its RAM map (16 KB), once per request. */
static void want_shafts(int on) {
    if (!on) {
        if (shafts_ok) sh4der_shafts_shutdown(&shafts_gpu);
        shafts_ok = shafts_tried = shade_dirty = 0;
        free(shade_buf);
        shade_buf = NULL;
        return;
    }
    if (shafts_ok || shafts_tried) return;
    shafts_tried = 1;
    if (!shade_buf) shade_buf = (uint16_t *)memalign(32, SH4DER_GLOW_TEX_W * SH4DER_GLOW_TEX_H * 2u);
    if (shade_buf && sh4der_shafts_init(&shafts_gpu) == 0) {
        shafts_ok = 1;
        sh4der_shafts_clear(shade_buf, SH4DER_GLOW_TEX_W, SH4DER_GLOW_TEX_H);
        shade_dirty = 1;
        printf("SH4DER FX: SH4FTS map on, VRAM %lu KB free\n", (unsigned long)(pvr_mem_available() / 1024u));
    } else {
        printf("SH4DER FX: SH4FTS needs 16 KB of VRAM and 16 KB of RAM, %lu KB VRAM free: idle\n", (unsigned long)(pvr_mem_available() / 1024u));
    }
}

void sh4der_fx_draw(float w, float h, unsigned fb_w, unsigned fb_h, int torch_lit, int paused) {
    if (!sh4der_fx_active()) {
        if (fx) release();
        return;
    }
    if (paused || !ensure()) return;
    if (!hdr_ready) make_headers();
    want_bloom(row_bloom || row_rays);
    want_shafts(row_shafts);
    fx_t *s = fx;
    const uint64_t t0 = timer_us_gettime64();
    const unsigned id = sh4der_frame_read(s->raw, s->dark, fb_w, fb_h);
    read_us = (uint32_t)(timer_us_gettime64() - t0);
    static uint16_t read_frames;   /* once per boot of the rows: what the frame read cost (the rest of the effects is the frame profile's) */
    if (++read_frames == 120u) printf("SH4DER FX: frame read %lu us (80 x 60 grid, two samples a cell)\n", (unsigned long)read_us);
    unsigned sum = 0;
    uint16_t hist[SH4DER_LOOK_BINS] = { 0 };
    for (unsigned i = 0; i < SH4DER_FRAME_GRID_X * SH4DER_FRAME_GRID_Y; i++) {
        const unsigned l = sh4der_look_luma565(s->raw[i]);
        hist[l]++;
        sum += l;
    }
    if (sum < (SH4DER_FRAME_GRID_X * SH4DER_FRAME_GRID_Y) / 8u) {   /* black: a lit frame has a mean luma well above 1/8 of a bin (Flycast reads zeros: issue #277) */
        if (++s->black_run >= FX_BLACK_FRAMES && !s->dead) {
            s->dead = 1;
            if (!s->dead_said) { s->dead_said = 1; printf("SH4DER FX: the frame read is black (an emulator?): EYE / BLOOM / RAYS idle until it shows light\n"); }
        }
    } else {
        s->black_run = 0;
        s->dead = 0;
    }
    float read_ln = 0.0f;
    if (!s->dead) read_ln = sh4der_look_log_average(&s->bins, hist, SH4DER_FRAME_GRID_X * SH4DER_FRAME_GRID_Y);
    const int eye_on = row_eye && !s->dead && !torch_lit;   /* the torch lit: the eye holds (the demo) */
    s->layer_n = 0;
    if (eye_on) {
        const float e = eye_level[row_eye];   /* the eye's strength: how far it over-shoots and how far it opens */
        s->params.transient = SH4DER_LOOK_TRANSIENT * e;
        s->params.open = SH4DER_LOOK_OPEN * e;
        s->params.gain_hi = shz_fminf(1.0f + (SH4DER_LOOK_GAIN_HI - 1.0f) * e, 2.0f);
        s->params.gain_lo = shz_fmaxf(1.0f - (1.0f - SH4DER_LOOK_GAIN_LO) * e, 0.4f);
        static uint64_t last_us;
        const uint64_t now_us = timer_us_gettime64();
        const float dt = last_us && now_us > last_us ? shz_fminf((float)(now_us - last_us) * 1e-6f, 0.1f) : 1.0f / 30.0f;   /* seconds since the last eye step (the demo's dt) */
        last_us = now_us;
        const sh4der_look_grade_t gr = { { 1.0f, 1.0f, 1.0f }, { 0.0f, 0.0f, 0.0f }, 1.0f,
                                         sh4der_look_eye_step(&s->eye, &s->params, read_ln - s->hist.gain_ln[id] + s->eye.gain_ln, dt) };   /* the read carried that frame's gain: handed as the last one */
        s->layer_n = sh4der_look_solve(&gr, s->layers);
    } else if (s->eye.ready) {
        sh4der_look_eye_reset(&s->eye);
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
        sh4der_frame_degain(grid, SH4DER_GLOW_GRID_X * SH4DER_GLOW_GRID_Y, s->hist.gain[id]);   /* the eye's gain off the bloom's source */
        sh4der_glow_upload(&s->bloom, grid);
        s->bloom_have = 1;
    } else {
        s->bloom_have = 0;
    }
    if (row_shafts && shafts_ok && shade_buf) {   /* the read's dark cells cast away from the light (the demo's order: under the eye's layers and the glow) */
        const float toward = sun_share > 0.0f && !s->dead ? sh4der_shafts_toward(sun_facing) : 0.0f;
        if (toward > 0.01f) {
            sh4der_shafts_map(shade_buf, SH4DER_GLOW_TEX_W, s->raw, sun_u, sun_v, sh4der_shafts_depth(shafts_level[row_shafts], toward));
            sh4der_shafts_upload(&shafts_gpu, shade_buf);
            shade_dirty = 1;
            sh4der_shafts_draw(&shafts_gpu, sun_u, sun_v, sh4der_shafts_scale(shafts_level[row_shafts]), w, h, FX_SHAFTS_Z);
        } else if (shade_dirty) {
            sh4der_shafts_clear(shade_buf, SH4DER_GLOW_TEX_W, SH4DER_GLOW_TEX_H);   /* no light in view: the map starts clean next time (once) */
            shade_dirty = 0;
        }
    }
    for (int i = 0; i < s->layer_n; i++) quad(&look_hdr[s->layers[i].kind], 0.0f, 0.0f, w, h, FX_LOOK_Z + 0.25f * (float)i, sh4der_look_argb(&s->layers[i]));
    float drawn = 0.0f;
    if (map_on && s->bloom_have) {
        /* A draw adds at most the map x 1: a strength past that is more passes. */
        s->bloom_now = SH4DER_GLOW_STRENGTH * bloom_level[row_bloom] * (s->layer_n && s->eye.gain < 1.0f ? shz_invf(s->eye.gain) : 1.0f);   /* the eye closed down: the glare grows */
        float left = row_bloom ? s->bloom_now : 0.0f;
        drawn = left;
        for (int pass = 0; left > 0.001f && pass < 3; pass++, left -= 1.0f)
            sh4der_glow_draw_halo(&s->bloom, 0.0f, 0.0f, w, h, FX_BLOOM_Z + 0.75f * (float)pass, shz_fminf(left, 1.0f), SH4DER_GLOW_RADIUS, 0.0f);
        left = row_rays && sun_share > 0.0f ? sun_share * rays_level[row_rays] : 0.0f;
        for (int pass = 0; left > 0.001f && pass < 4; pass++, left -= 1.0f)
            sh4der_glow_draw_rays(&s->bloom, 0.0f, 0.0f, w, h, FX_BLOOM_Z + 3.0f + 0.5f * (float)pass, sun_u, sun_v, shz_fminf(left, 1.0f), 6);   /* 6 copies: a longer, smoother streak than the default 4 */
    }
    sh4der_frame_next(&s->hist, s->layer_n ? s->eye.gain : 1.0f, s->layer_n ? s->eye.gain_ln : 0.0f, drawn);   /* this frame's stamp, and what it is drawn with */
}

void sh4der_fx_stamp(void) {
    if (fx) sh4der_frame_stamp_draw(fx->hist.id, FX_STAMP_Z);
}
