/* SH4DER-PVR effects (src/pvr_fx.h; #303 step 2): the frame read, EYE, BLOOM, RAYS, CURVE. The calls and their order are the library demo's (cortana scratch sh4der_demo/main.c effects()):
 * read the frame on screen, take last frame's gain and glow off it, solve the eye, upload the bloom map, then draw the look layers, the bloom and the rays; the stamp goes last of the frame. */
#include "pvr_fx.h"
#if PVR_FX_LIVE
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
#include "sh4der_ca.h"
#include "sh4der_lens.h"
#include "sh4der_focus.h"
#include "sh4der_visor.h"
#include "sh4der_ao.h"
/* sh4der_lens.c's Dreamcast side has no prototypes in sh4der_lens.h (reported to Cortana 2026-11-11): declared here as the .c defines them. */
int sh4der_lens_init(void);
void sh4der_lens_forget(void);
int sh4der_lens_vignette_setup(float w, float h);
void sh4der_lens_vignette_draw(void);
void sh4der_lens_grain(uint32_t frame, float w, float h);
#include "sh4der_taa.h"

#define FX_LOOK_Z 435.0f     /* over the torch (432) and the darkening's world (440 is EYE ADAPT's own), as the demo: the look layers */
#define FX_BLOOM_Z 447.0f    /* the bloom and the rays, over EYE ADAPT (440 / 445), under REC ROOM's map (450) and the HUD (1000) */
#define FX_STAMP_Z 9500.0f   /* over everything the frame draws, REC ROOM's and AERIALS' layers (CRT_Z 9000) too */
#define FX_SHAFTS_Z 425.0f   /* SH4FTS: under the eye's layers (435) and the glow, as the demo */
#define FX_HISTORY_Z 10.0f   /* the TAA history quad: over the composite, under the screen effects */
#define FX_TAA_MOVING 0.30f  /* DYNAMIC: the old frame's share while the camera moves (her pick: still 68 %, moving 30 %) */
#define FX_TAA_WALK_FULL 1.5f   /* wu / s: from this walking speed the camera counts as moving */
#define FX_AO_Z 428.0f      /* the cavity multiply, under the grade and the glow */
#define FX_FOCUS_Z 436.0f   /* the blurred copy over the sharp frame */
#define FX_THERMAL_Z 437.0f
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
static int row_eye, row_bloom, row_rays, row_curve, row_shafts, row_ca, row_taa;
/* LENS page (step 5): the library's overlays with its own strengths; each part is allocated when its row is on and freed when it is off */
static int row_vig, row_grain, row_focus, row_ao, row_visor;
static sh4der_focus_gpu_t focus_gpu;
static uint16_t *focus_buf;                    /* the box-blurred grid, 128 x 64 RGB565, 32 byte aligned (16 KB RAM) */
static sh4der_shafts_gpu_t ao_gpu;             /* the screen cavity map is the shafts' multiply mesh at scale 1 (16 KB VRAM) */
static uint16_t *ao_map;                       /* 128 x 64 RGB565 multiply map (16 KB RAM), padded white */
static float *ao_mul;                          /* 80 x 60 multiplies (19 KB RAM) */
static uint8_t *ao_luma;                       /* 80 x 60 luma bytes (4.7 KB RAM) */
static sh4der_visor_gpu_t visor_gpu;
static uint16_t *visor_buf;                    /* the thermal map, 128 x 64 RGB565 (16 KB RAM) */
static uint16_t visor_lut[SH4DER_VISOR_LUT_BINS];
static sh4der_visor_fade_t visor_fade;
static uint8_t focus_ok, focus_tried, ao_ok, ao_tried, visor_ok, visor_tried, lens_tried, lens_ok, vig_set;
static uint32_t lens_frame;
/* CA / TAA: the frame texture(s) (VIDEO mode sized), the TAA state and what this frame does */
static sh4der_ca_gpu_t ca_gpu;
static int ca_half = -1, ca_bad_half = -1;
static unsigned ca_n, ca_bad_n, ca_w, ca_h;
static sh4der_taa_t taa;
static sh4der_taa_frame_t taa_f;
static uint8_t taa_inited, taa_have, taa_cur, diverted_now, taa_now;
static float jit_x, jit_y, ca_strength, walk_prev_x, walk_prev_y;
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

void sh4der_fx_set(int eye, int bloom, int rays, int curve, int shafts, int ca, int taa_step) {
    row_ca = ca > 0 && ca < SH4DER_FX_CA_STEPS ? ca : 0;
    row_taa = taa_step > 0 && taa_step < SH4DER_FX_TAA_STEPS ? taa_step : 0;
    row_shafts = shafts > 0 && shafts < SH4DER_FX_SHAFTS_STEPS ? shafts : 0;
    row_eye = eye > 0 && eye < SH4DER_FX_EYE_STEPS ? eye : 0;
    row_bloom = bloom > 0 && bloom < SH4DER_FX_BLOOM_STEPS ? bloom : 0;
    row_rays = rays > 0 && rays < SH4DER_FX_RAYS_STEPS ? rays : 0;
    row_curve = curve == 1;
    if (fx && fx->bloom_ok) sh4der_glow_curve(fx->bloom.lut, 0.80f, row_curve);   /* her CURVE: straight 0.80 (the library's table is squared 0.62) */
}

void sh4der_fx_set_lens(int vignette, int grain, int focus, int ao, int visor) {
    row_vig = vignette == 1; row_grain = grain == 1; row_focus = focus > 0 && focus < SH4DER_FX_FOCUS_STEPS ? focus : 0; row_ao = ao == 1; row_visor = visor == 1;
}
int sh4der_fx_active(void) { return row_eye || row_bloom || row_rays || row_shafts || row_vig || row_grain || row_focus || row_ao || row_visor; }
uint32_t sh4der_fx_read_us(void) { return read_us; }
void sh4der_fx_sun(float su, float sv, float share, float facing) { sun_u = su; sun_v = sv; sun_share = share; sun_facing = facing; }

static void want_shafts(int on);
static void want_lens(int vig, int grain, int focus, int ao, int visor);
static void release(void) {
    want_shafts(0);
    want_lens(0, 0, 0, 0, 0);
    if (!fx) return;
    if (fx->bloom_ok) sh4der_glow_free(&fx->bloom);
    free(fx);
    fx = NULL;
}

/* The frame textures, once per request (a size and a count): setup returns 0 with short_kb when the VRAM is short, one row, not tried again until the request changes. */
static void ca_setup(int half, unsigned n) {
    if (half == ca_half && n == ca_n) return;
    if (half == ca_bad_half && n == ca_bad_n) return;
    taa_have = 0; taa_cur = 0;
    if (n == 0) {
        sh4der_ca_shutdown(&ca_gpu);
        ca_half = -1; ca_n = 0; ca_bad_half = -1; ca_bad_n = 0;
        return;
    }
    if (!sh4der_ca_setup(&ca_gpu, half, n)) {
        printf("CA: needs %u KB more VRAM (%u frame texture(s) at %s)\n", ca_gpu.short_kb, n, half ? "320x240" : "640x480");
        ca_bad_half = half; ca_bad_n = n;
        ca_half = -1; ca_n = 0;
        return;
    }
    ca_half = half; ca_n = n;
    ca_bad_half = -1; ca_bad_n = 0;
    ca_w = ca_gpu.size.w; ca_h = ca_gpu.size.h;
    printf("CA: %u frame texture(s) at %ux%u, VRAM %lu KB free\n", n, ca_w, ca_h, (unsigned long)(pvr_mem_available() / 1024u));
}

void sh4der_fx_frame_begin(float yaw, float pitch, float focal, float cam_x, float cam_y, float dt, unsigned fb_w, unsigned fb_h, int allowed) {
    const int half = fb_w == 320u && fb_h == 240u, full = fb_w == 640u && fb_h == 480u;
    const int taa_ok = row_taa && half && allowed;   /* TAA: locked off unless the mode is 320 x 240 (her ruling) */
    const unsigned want = !allowed || !(half || full) ? 0u : taa_ok ? 2u : row_ca ? 1u : 0u;
    diverted_now = 0; taa_now = 0; jit_x = jit_y = 0.0f;
    if (want == 0u && !ca_n && ca_bad_n == 0) return;
    ca_setup(half, want);
    diverted_now = want && ca_n == want && ca_gpu.tex[0] && (want < 2u || ca_gpu.tex[1]);
    ca_strength = SH4DER_FX_CA_LEVEL[row_ca];
    if (!diverted_now) { taa_have = 0; taa_cur = 0; return; }
    taa_now = taa_ok && ca_n == 2u;
    if (taa_now) {
        if (!taa_inited) { sh4der_taa_init(&taa); taa_inited = 1; }
        sh4der_taa_step(&taa, yaw, pitch, focal, focal, &taa_f);
        const float walked = dt > 0.0f ? shz_sqrtf((cam_x - walk_prev_x) * (cam_x - walk_prev_x) + (cam_y - walk_prev_y) * (cam_y - walk_prev_y) + 1e-12f) * shz_invf(dt) : 0.0f;   /* wu / s */
        const float lvl = SH4DER_FX_TAA_LEVEL[row_taa];
        const float still = shz_clampf(SH4DER_TAA_WEIGHT_HI * lvl, 0.0f, 0.9f), moving = shz_fminf(FX_TAA_MOVING, still);
        const float f = shz_fminf(taa_f.weight * (1.0f / SH4DER_TAA_WEIGHT_HI), 1.0f - shz_clampf(walked * (1.0f / FX_TAA_WALK_FULL), 0.0f, 1.0f));   /* 1 still, 0 moving: the slower of the two measures */
        taa_f.weight = taa_f.cut ? 0.0f : shz_lerpf(moving, still, f);
        jit_x = taa_f.jitter[0]; jit_y = taa_f.jitter[1];
    } else if (taa_inited) {
        sh4der_taa_reset(&taa);
        taa_f.weight = 0.0f;
        taa_have = 0;
    }
    walk_prev_x = cam_x; walk_prev_y = cam_y;
}

void sh4der_fx_scene_begin(void) {
    if (diverted_now && sh4der_ca_begin(&ca_gpu, taa_now ? taa_cur : 0u) == 0) return;
    diverted_now = 0;
    pvr_scene_begin();
}

float sh4der_fx_jitter_x(void) { return diverted_now && taa_now ? jit_x : 0.0f; }
float sh4der_fx_jitter_y(void) { return diverted_now && taa_now ? jit_y : 0.0f; }
int sh4der_fx_diverted(void) { return diverted_now; }

int sh4der_fx_composite(void) {
    if (!diverted_now) return 0;
    const float s = ca_gpu.size.scale;   /* 1 at 640 x 480, 0.5 at 320 x 240: the texture spans the screen in the mode's own pixels */
    const unsigned cur = taa_now ? taa_cur : 0u, prev = cur ^ 1u;
    const int blend = taa_now && taa_have && taa_f.weight > 0.0f && !taa_f.cut;
    if (blend)   /* HOLD (her preset): the history goes into the texture, so it accumulates */
        sh4der_ca_quad(&ca_gpu, prev, shz_fminf(taa_f.weight, 0.99f), (float)taa_f.copy_px[0], (float)taa_f.copy_px[1], FX_HISTORY_Z, s);
    pvr_list_finish();
    pvr_scene_finish();
    pvr_wait_ready();
    pvr_scene_begin();
    pvr_list_begin(PVR_LIST_OP_POLY);
    if (row_ca) sh4der_ca_channel(&ca_gpu, cur, SH4DER_CA_GREEN, ca_strength, (float)ca_w, (float)ca_h, 1.0f);   /* green: the base */
    else sh4der_ca_quad(&ca_gpu, cur, 1.0f, 0.0f, 0.0f, 1.0f, s);
    pvr_list_finish();
    pvr_list_begin(PVR_LIST_TR_POLY);
    if (row_ca) {
        sh4der_ca_channel(&ca_gpu, cur, SH4DER_CA_RED, ca_strength, (float)ca_w, (float)ca_h, 2.0f);
        sh4der_ca_channel(&ca_gpu, cur, SH4DER_CA_BLUE, ca_strength, (float)ca_w, (float)ca_h, 3.0f);
    }
    if (taa_now) { taa_cur ^= 1u; taa_have = 1; }
    diverted_now = 0;
    return 1;
}

void sh4der_fx_forget(void) {
    memset(&ca_gpu, 0, sizeof(ca_gpu));   /* the PVR's textures (the frame textures too) went: nothing to free */
    ca_half = -1; ca_n = 0; ca_bad_half = -1; ca_bad_n = 0;
    taa_have = taa_cur = diverted_now = 0;   /* the PVR's textures went: the map is gone, nothing to free; the state is rebuilt when a row is on */
    if (fx) { fx->bloom_ok = fx->bloom_tried = fx->bloom_have = 0; }
    shafts_ok = shafts_tried = 0;   /* the texture went with the PVR's; the RAM map stays and is cleared again */
    focus_ok = focus_tried = ao_ok = ao_tried = visor_ok = visor_tried = lens_ok = lens_tried = vig_set = 0;   /* the lens, focus, cavity and visor textures went too; the RAM stays */
    sh4der_lens_forget();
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

/* The LENS page's parts: each one's texture and RAM when its row is on, given back when it is off; a part that does not fit says so once and idles. */
static void lens_free_ram(void **p) { free(*p); *p = NULL; }
static void want_lens(int vig, int grain, int focus, int ao, int visor) {
    (void)vig;
    if (grain && !lens_tried) { lens_tried = 1; lens_ok = sh4der_lens_init(); if (!lens_ok) printf("SH4DER FX: GRAIN needs 8 KB of VRAM, %lu KB free: idle\n", (unsigned long)(pvr_mem_available() / 1024u)); }
    if (!focus) { if (focus_ok) { pvr_mem_free(focus_gpu.tex); focus_ok = 0; } focus_tried = 0; lens_free_ram((void **)&focus_buf); }
    else if (!focus_ok && !focus_tried) {
        focus_tried = 1;
        if (!focus_buf) focus_buf = (uint16_t *)memalign(32, SH4DER_FOCUS_TEX_BYTES);
        if (focus_buf && sh4der_focus_init(&focus_gpu) == 0) { focus_ok = 1; printf("SH4DER FX: FOCUS on, VRAM %lu KB free\n", (unsigned long)(pvr_mem_available() / 1024u)); }
        else printf("SH4DER FX: FOCUS needs 16 KB of VRAM and 16 KB of RAM, %lu KB VRAM free: idle\n", (unsigned long)(pvr_mem_available() / 1024u));
    }
    if (!ao) {
        if (ao_ok) sh4der_shafts_shutdown(&ao_gpu);
        ao_ok = ao_tried = 0;
        lens_free_ram((void **)&ao_map); lens_free_ram((void **)&ao_mul); lens_free_ram((void **)&ao_luma);
    } else if (!ao_ok && !ao_tried) {
        ao_tried = 1;
        if (!ao_map) ao_map = (uint16_t *)memalign(32, SH4DER_GLOW_TEX_W * SH4DER_GLOW_TEX_H * 2u);
        if (!ao_mul) ao_mul = (float *)malloc(SH4DER_AO_SCR_GRID_X * SH4DER_AO_SCR_GRID_Y * sizeof(float));
        if (!ao_luma) ao_luma = (uint8_t *)malloc(SH4DER_AO_SCR_GRID_X * SH4DER_AO_SCR_GRID_Y);
        if (ao_map && ao_mul && ao_luma && sh4der_shafts_init(&ao_gpu) == 0) {
            ao_ok = 1;
            sh4der_shafts_clear(ao_map, SH4DER_GLOW_TEX_W, SH4DER_GLOW_TEX_H);   /* white: no change; the padding stays so */
            printf("SH4DER FX: AO on, VRAM %lu KB free\n", (unsigned long)(pvr_mem_available() / 1024u));
        } else printf("SH4DER FX: AO needs 16 KB of VRAM and 40 KB of RAM, %lu KB VRAM free: idle\n", (unsigned long)(pvr_mem_available() / 1024u));
    }
    if (!visor) {
        if (visor_ok) { pvr_mem_free(visor_gpu.thermal.tex); pvr_mem_free(visor_gpu.grain_tex); pvr_mem_free(visor_gpu.scan_tex); visor_ok = 0; }
        visor_tried = 0; visor_fade.t = 0.0f;
        lens_free_ram((void **)&visor_buf);
    } else if (!visor_ok && !visor_tried) {
        visor_tried = 1;
        if (!visor_buf) visor_buf = (uint16_t *)memalign(32, SH4DER_FOCUS_TEX_BYTES);
        if (visor_buf && sh4der_visor_init(&visor_gpu) == 0) { visor_ok = 1; sh4der_visor_lut(visor_lut); printf("SH4DER FX: VISOR (thermal) on, VRAM %lu KB free\n", (unsigned long)(pvr_mem_available() / 1024u)); }
        else printf("SH4DER FX: VISOR needs about 20 KB of VRAM and 16 KB of RAM, %lu KB VRAM free: idle\n", (unsigned long)(pvr_mem_available() / 1024u));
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
    const int full_mode = fb_w == 640u && fb_h == 480u;   /* FOCUS and VISOR draw in the library's 640 x 480 pixels: no other mode */
    want_lens(row_vig, row_grain, row_focus && full_mode, row_ao, row_visor && full_mode);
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
    /* the LENS page: the read's grid through the library's own passes, under the HUD, over the glow */
    if (!s->dead) {
        if (row_ao && ao_ok) {
            for (unsigned i = 0; i < SH4DER_AO_SCR_GRID_X * SH4DER_AO_SCR_GRID_Y; i++) ao_luma[i] = (uint8_t)sh4der_glow_luma8_(s->raw[i]);
            sh4der_ao_grid(ao_luma, SH4DER_AO_SCR_GRID_X, SH4DER_AO_SCR_GRID_Y, ao_mul);
            for (unsigned y = 0; y < SH4DER_AO_SCR_GRID_Y; y++)
                for (unsigned x = 0; x < SH4DER_AO_SCR_GRID_X; x++) ao_map[y * SH4DER_GLOW_TEX_W + x] = sh4der_ao_texel565(ao_mul[y * SH4DER_AO_SCR_GRID_X + x]);
            sh4der_shafts_upload(&ao_gpu, ao_map);
            sh4der_shafts_draw(&ao_gpu, 0.5f, 0.5f, 1.0f, w, h, FX_AO_Z);   /* scale 1: the multiply map as it is */
        }
        if (row_focus && full_mode && focus_ok) {
            sh4der_focus_mask_t mask;
            sh4der_focus_box565(s->raw, focus_buf);
            sh4der_focus_upload(&focus_gpu, focus_buf);
            sh4der_focus_mask_default(&mask, row_focus == 1 ? SH4DER_FOCUS_DISC : row_focus == 2 ? SH4DER_FOCUS_BAND : SH4DER_FOCUS_RECT);
            sh4der_focus_submit(&focus_gpu, &mask, FX_FOCUS_Z);
        }
        {   /* VISOR: thermal, faded in and out; at fade 0 nothing is drawn */
            static uint64_t visor_last;
            const uint64_t t_us = timer_us_gettime64();
            const float amount = sh4der_visor_fade(&visor_fade, row_visor && full_mode && visor_ok, visor_last && t_us > visor_last ? shz_fminf((float)(t_us - visor_last) * 1e-6f, 0.1f) : 0.033f);
            visor_last = t_us;
            if (amount > 0.0f && visor_ok) {
                sh4der_visor_thermal_grid(visor_lut, s->raw, visor_buf);
                sh4der_focus_upload(&visor_gpu.thermal, visor_buf);
                sh4der_visor_draw_thermal(&visor_gpu, amount);
            }
        }
    }
    if (row_vig) { if (!vig_set) vig_set = (uint8_t)sh4der_lens_vignette_setup(w, h); if (vig_set) sh4der_lens_vignette_draw(); }
    if (row_grain && lens_ok) sh4der_lens_grain(lens_frame++, w, h);
    sh4der_frame_next(&s->hist, s->layer_n ? s->eye.gain : 1.0f, s->layer_n ? s->eye.gain_ln : 0.0f, drawn);   /* this frame's stamp, and what it is drawn with */
}

void sh4der_fx_stamp(void) {
    if (fx) sh4der_frame_stamp_draw(fx->hist.id, FX_STAMP_Z);
}
#endif /* PVR_FX_LIVE */
