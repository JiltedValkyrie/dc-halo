/* The BLOOM row's glow on HACC (src/hacc_bloom.h). Pass layout and blur weights follow
 * HACC's 3-octave bloom_wide; the source picture is the game's own bright things. */
#include "hacc_bloom.h"

#if PVR_FX_SUBSET
#include <kos.h>
#include <dc/sq.h>
#include <stdio.h>
#include <sh4zam/shz_sh4zam.h>
#include "sh4der_pvrx.h"
#include "sh4der_tilecut.h"
#include "sh4der_sqsend.h"
#include "hacc/core/pass.h"
#include "hacc/effects/post/bloom_wide.h"
#include "serial_tier.h"

/* The five render targets: drawn size, then the texture's size (powers of two). */
#define SRC_W 96u
#define SRC_H 64u
#define SRC_TW 128u
#define SRC_TH 64u
#define MID_W 48u
#define MID_H 32u
#define MID_TW 64u
#define MID_TH 32u
#define LO_W 24u
#define LO_H 16u
#define LO_TW 32u
#define LO_TH 32u
#define ULTRA_W 12u
#define ULTRA_H 8u
#define ULTRA_TW 32u
#define ULTRA_TH 32u
#define COMB_W 48u
#define COMB_H 32u
#define COMB_TW 64u
#define COMB_TH 32u
/* HACC's pass renders two rows past the target's height (PVR-021), so each target keeps
 * two spare rows under it. */
#define TARGET_GUARD_ROWS 2u
#define TARGET_BYTES(tw, th) ((tw) * ((th) + TARGET_GUARD_ROWS) * 2u)
#define BLOOM_VRAM_KB 30u
#define TILE_PX 32u

/* Bright things a frame: past this, the rest of the frame's lights are left out. The cap also
 * bounds the source pass: 52 discs x 12 triangles = 624 one-triangle strips. */
#define LIGHTS_MAX 48u
#define DISCS_MAX (LIGHTS_MAX + 4u)
/* Rim points of a source disc, and its smallest radius in source pixels. */
#define DISC_RIM 12u
#define DISC_MIN_PX 1.0f
/* Depth keys inside the source picture: the discs over the clear (sh4der_pvrx_over). */
#define DISC_Z 8.0f
#define EXTRACT_Z 10.0f

/* The bright cut: each channel less 0x30 (about 19 %), no extra gain. */
#define EXTRACT_THRESHOLD 0xff303030u
#define EXTRACT_GAIN_SHIFTS 0u
/* Blur weights: centre and each of the four corner taps, neutral grey. */
#define BLUR_CENTRE 0x44444444u
#define BLUR_CORNER 0x2f2f2f2fu
/* How much of each octave goes into the combined picture. */
#define COMBINE_MID 0x72727272u
#define COMBINE_LO 0x94949494u
#define COMBINE_ULTRA 0xb8b8b8b8u
/* The added glow's colour at the top and the bottom of the screen. */
#define COMPOSITE_TINT 0xffffffffu
/* Over the torch (432) and the world, under the film grain and the HUD. */
#define COMPOSITE_Z 447.0f
/* The timing row prints at most this often. */
#define TIME_ROW_MS 1000u

typedef struct {
    float world[3];
    float radius;
    float max_src_px;   /* the disc's largest radius in source pixels; 0: no cap */
    uint32_t argb;
} bloom_light_t;

typedef struct {
    float x;
    float y;
    float r;
    uint32_t argb;
} bloom_disc_t;

static hacc_bloom_wide_t bloom;
static sh4der_tilecut_t cut;
static pvr_ptr_t target_src;
static pvr_ptr_t target_mid;
static pvr_ptr_t target_lo;
static pvr_ptr_t target_ultra;
static pvr_ptr_t target_comb;
static pvr_poly_hdr_t hdr_clear;
static pvr_poly_hdr_t hdr_disc;
static float rim_cos[DISC_RIM + 1u];
static float rim_sin[DISC_RIM + 1u];

static bloom_light_t lights[LIGHTS_MAX];
static uint32_t light_count;
static bloom_disc_t discs[DISCS_MAX];
static uint32_t disc_count;

static uint8_t row_on;
static uint8_t targets_ok;
static uint8_t refusal_said;
static uint8_t drawn;          /* this frame's passes ran: composite may add their picture */
static uint8_t tiles_said;
static uint8_t cut_ready;      /* hacc_bloom_forget gave the screen's tile layout */
static uint8_t cost_said;      /* the passes' cost row, once a load */
static uint8_t cut_broken;     /* a pass faulted: no bloom until the next load */
static uint32_t wake_seen;     /* sh4der_fx_wake_count at the last refusal */
static unsigned screen_tx = 20u;
static unsigned screen_ty = 15u;
static uint32_t last_gpu_us;
static uint32_t last_cpu_us;
static uint32_t last_src_gpu_us;
#if SERIAL_VERBOSE
static uint64_t time_row_ms;   /* when the last timing row was printed */
#endif

/* The unit circle of a source disc, once. */
static void rim_table(void) {
    const float step = (2.0f * SHZ_F_PI) / (float)DISC_RIM;
    for (unsigned i = 0u; i <= DISC_RIM; i++) {
        const shz_sincos_t sc = shz_sincosf((float)i * step);
        rim_cos[i] = sc.cos;
        rim_sin[i] = sc.sin;
    }
}

/* The source picture's headers: the clear, and the additive soft discs. */
static void compile_headers(void) {
    pvr_poly_cxt_t cxt;
    sh4der_pvrx_clear_hdr(&hdr_clear, PVR_LIST_OP_POLY);
    pvr_poly_cxt_col(&cxt, PVR_LIST_TR_POLY);
    cxt.gen.culling = PVR_CULLING_NONE;
    cxt.depth.comparison = PVR_DEPTHCMP_ALWAYS;
    cxt.depth.write = PVR_DEPTHWRITE_DISABLE;
    cxt.blend.src = PVR_BLEND_SRCALPHA;
    cxt.blend.dst = PVR_BLEND_ONE;
    pvr_poly_compile(&hdr_disc, &cxt);
}

static void free_targets(void) {
    pvr_ptr_t *const all[5] = {
        &target_src,
        &target_mid,
        &target_lo,
        &target_ultra,
        &target_comb
    };
    for (unsigned i = 0u; i < 5u; i++) {
        if (*all[i])
            pvr_mem_free(*all[i]);
        *all[i] = NULL;
    }
    targets_ok = 0;
}

static int alloc_targets(void) {
    target_src = pvr_mem_malloc(TARGET_BYTES(SRC_TW, SRC_TH));
    target_mid = pvr_mem_malloc(TARGET_BYTES(MID_TW, MID_TH));
    target_lo = pvr_mem_malloc(TARGET_BYTES(LO_TW, LO_TH));
    target_ultra = pvr_mem_malloc(TARGET_BYTES(ULTRA_TW, ULTRA_TH));
    target_comb = pvr_mem_malloc(TARGET_BYTES(COMB_TW, COMB_TH));
    if (target_src && target_mid && target_lo && target_ultra && target_comb) {
        /* Clear padding and PVR-021 guard rows so stale VRAM never leaks into edges. */
        sq_clr(target_src, (int)TARGET_BYTES(SRC_TW, SRC_TH));
        sq_clr(target_mid, (int)TARGET_BYTES(MID_TW, MID_TH));
        sq_clr(target_lo, (int)TARGET_BYTES(LO_TW, LO_TH));
        sq_clr(target_ultra, (int)TARGET_BYTES(ULTRA_TW, ULTRA_TH));
        sq_clr(target_comb, (int)TARGET_BYTES(COMB_TW, COMB_TH));
        return 1;
    }
    free_targets();
    return 0;
}

static void init_bloom(void) {
    hacc_bloom_wide_init(&bloom,
                         target_src, (int)SRC_W, (int)SRC_H, (int)SRC_TW, (int)SRC_TH,
                         target_mid, (int)MID_W, (int)MID_H, (int)MID_TW, (int)MID_TH,
                         target_lo, (int)LO_W, (int)LO_H, (int)LO_TW, (int)LO_TH,
                         target_ultra, (int)ULTRA_W, (int)ULTRA_H, (int)ULTRA_TW, (int)ULTRA_TH,
                         target_comb, (int)COMB_W, (int)COMB_H, (int)COMB_TW, (int)COMB_TH);
    /* No dark edge feather: hacc_bloom_wide_range and zeroed targets keep edges clean. */
    hacc_bloom_wide_set_feather(&bloom, 0.0f);
}

/* The render targets, under the frame effects' VRAM gate. A refusal asks again on the next
 * wake (a texture freed or landed). */
static int ensure_targets(void) {
    if (targets_ok)
        return 1;
    if (refusal_said && wake_seen == sh4der_fx_wake_count())
        return 0;
    if (sh4der_fx_vram_fits(BLOOM_VRAM_KB) && alloc_targets()) {
        init_bloom();
        compile_headers();
        targets_ok = 1;
        refusal_said = 0;
        printf("HACC BLOOM: on, %u KB VRAM, %lu KB free\n", BLOOM_VRAM_KB,
               (unsigned long)(pvr_mem_available() / 1024u));
        return 1;
    }
    if (!refusal_said)
        printf("HACC BLOOM: needs %u KB VRAM, %lu KB free: idle, asks again\n", BLOOM_VRAM_KB,
               (unsigned long)(pvr_mem_available() / 1024u));
    refusal_said = 1;
    wake_seen = sh4der_fx_wake_count();
    return 0;
}

void hacc_bloom_set(int on) {
    row_on = on != 0;
    if (!row_on && targets_ok) {
        sh4der_pvrx_wait_idle();
        free_targets();
        drawn = 0;
    }
    if (!row_on) {
        light_count = 0u;
        disc_count = 0u;
    }
}

void hacc_bloom_suspend(void) {
    if (targets_ok) {
        sh4der_pvrx_wait_idle();
        free_targets();
    }
    drawn = 0;
    light_count = 0u;
    disc_count = 0u;
}

void hacc_bloom_forget(unsigned tiles_x, unsigned tiles_y) {
    target_src = NULL;
    target_mid = NULL;
    target_lo = NULL;
    target_ultra = NULL;
    target_comb = NULL;
    targets_ok = 0;
    refusal_said = 0;
    drawn = 0;
    light_count = 0u;
    disc_count = 0u;
    screen_tx = tiles_x;
    screen_ty = tiles_y;
    sh4der_tilecut_init(&cut, tiles_x, tiles_y);
    cut_ready = 1;
    cut_broken = 0;
    tiles_said = 0;
    cost_said = 0;
    rim_table();
}

void hacc_bloom_light_capped(const float world[3], float radius, uint32_t argb,
                             float max_src_px) {
    if (!row_on || light_count >= LIGHTS_MAX || !(radius > 0.0f))
        return;
    bloom_light_t *l = &lights[light_count++];
    l->world[0] = world[0];
    l->world[1] = world[1];
    l->world[2] = world[2];
    l->radius = radius;
    l->max_src_px = max_src_px;
    l->argb = argb;
}

void hacc_bloom_light(const float world[3], float radius, uint32_t argb) {
    hacc_bloom_light_capped(world, radius, argb, 0.0f);
}

void hacc_bloom_disc(float x, float y, float radius_px, uint32_t argb) {
    if (!row_on || disc_count >= DISCS_MAX || !(radius_px > 0.0f))
        return;
    bloom_disc_t *d = &discs[disc_count++];
    d->x = x;
    d->y = y;
    d->r = radius_px;
    d->argb = argb;
}

/* Last frame's lights through this frame's camera, into source pixels. */
static void project_lights(hacc_bloom_project_fn project, float screen_per_src) {
    for (uint32_t i = 0u; i < light_count && disc_count < DISCS_MAX; i++) {
        const bloom_light_t *l = &lights[i];
        float x;
        float y;
        float r;
        if (!project(l->world, l->radius, &x, &y, &r))
            continue;
        if (l->max_src_px > 0.0f)
            r = shz_fminf(r, l->max_src_px * screen_per_src);
        hacc_bloom_disc(x, y, r, l->argb);
    }
    light_count = 0u;
}

/* One soft disc: a fan from its full colour at the centre to nothing at the rim. */
static uint32_t send_disc(uint32_t sq, const bloom_disc_t *d, float sx, float sy) {
    const float cx = d->x * sx;
    const float cy = d->y * sy;
    const float r = shz_fmaxf(d->r * sx, DISC_MIN_PX);
    const uint32_t rim = d->argb & 0x00ffffffu;
    for (unsigned i = 0u; i < DISC_RIM; i++) {
        sq = sh4der_sqsend_vtx(sq, PVR_CMD_VERTEX, cx + r * rim_cos[i], cy + r * rim_sin[i],
                               DISC_Z, 0.0f, 0.0f, rim);
        sq = sh4der_sqsend_vtx(sq, PVR_CMD_VERTEX, cx, cy, DISC_Z, 0.0f, 0.0f, d->argb);
        sq = sh4der_sqsend_vtx(sq, PVR_CMD_VERTEX_EOL, cx + r * rim_cos[i + 1u],
                               cy + r * rim_sin[i + 1u], DISC_Z, 0.0f, 0.0f, rim);
    }
    return sq;
}

/* Pass 0: black, the discs, then HACC's bright cut. */
static void draw_source(float sx, float sy) {
    pvr_list_begin(PVR_LIST_OP_POLY);
    sh4der_pvrx_clear(&hdr_clear, 0.0f, 0.0f, (float)SRC_W, (float)SRC_H, 0xff000000u);
    pvr_list_finish();
    pvr_list_begin(PVR_LIST_TR_POLY);
    uint32_t sq = sh4der_sqsend_begin();
    sq = sh4der_sqsend_hdr(sq, &hdr_disc);
    for (uint32_t i = 0u; i < disc_count; i++)
        sq = send_disc(sq, &discs[i], sx, sy);
    sh4der_sqsend_end(sq);
    hacc_bloom_wide_extract(&bloom, (float)SRC_W, (float)SRC_H, EXTRACT_Z, EXTRACT_THRESHOLD,
                            EXTRACT_GAIN_SHIFTS);
    pvr_list_finish();
}

/* 1 when sh4der_tilecut_begin will take a cw x ch cut: the same checks it makes, so
 * a pass never renders uncut past its target. */
static int cut_will_take(unsigned cw, unsigned ch) {
    if (cut.on || cut.n < cut.need || cw > cut.tw || ch > cut.th)
        return 0;
    if (cw * ch > SH4DER_TILECUT_MAX)
        return 0;
    for (unsigned k = 0u; k < cut.n; k++) {
        if (!sh4der_tilecut_ends_ok_(&cut, k))
            return 0;
    }
    return 1;
}

/* After a pass: both tables must read back as taken. If not, the bloom stops for this load
 * and the full check says whether the screen's tables are whole. */
static int cut_came_back(void) {
    for (unsigned k = 0u; k < cut.n; k++) {
        if (!sh4der_tilecut_ends_ok_(&cut, k)) {
            cut_broken = 1;
            printf("HACC BLOOM: tile table %u not restored (full check %s): off this load\n", k,
                   sh4der_tilecut_check(&cut) ? "ok" : "FAILED");
            return 0;
        }
    }
    return 1;
}

/* The five passes, in order: the source, three blurs, the combine. */
enum {
    PASS_SOURCE,
    PASS_BLUR_MID,
    PASS_BLUR_LO,
    PASS_BLUR_ULTRA,
    PASS_COMBINE,
    PASS_COUNT
};

typedef struct {
    pvr_ptr_t *target;
    uint32_t w;
    uint32_t h;
    uint32_t tw;
    uint32_t th;
} pass_target_t;

static const pass_target_t pass_targets[PASS_COUNT] = {
    { &target_src, SRC_W, SRC_H, SRC_TW, SRC_TH },
    { &target_mid, MID_W, MID_H, MID_TW, MID_TH },
    { &target_lo, LO_W, LO_H, LO_TW, LO_TH },
    { &target_ultra, ULTRA_W, ULTRA_H, ULTRA_TW, ULTRA_TH },
    { &target_comb, COMB_W, COMB_H, COMB_TW, COMB_TH },
};

/* What one pass draws into its target. */
static void draw_pass_body(unsigned i, float sx, float sy) {
    switch (i) {
        case PASS_SOURCE:
            draw_source(sx, sy);
            break;
        case PASS_BLUR_MID:
            hacc_bloom_wide_blur1(&bloom, (float)MID_W, (float)MID_H, BLUR_CENTRE, BLUR_CORNER);
            break;
        case PASS_BLUR_LO:
            hacc_bloom_wide_blur2(&bloom, (float)LO_W, (float)LO_H, BLUR_CENTRE, BLUR_CORNER);
            break;
        case PASS_BLUR_ULTRA:
            hacc_bloom_wide_blur3(&bloom, (float)ULTRA_W, (float)ULTRA_H, BLUR_CENTRE,
                                  BLUR_CORNER);
            break;
        default:
            hacc_bloom_wide_combine(&bloom, (float)COMB_W, (float)COMB_H, COMBINE_MID,
                                    COMBINE_LO, COMBINE_ULTRA);
            break;
    }
}

/* After hacc_rtt_end: 0 when its wait for the GPU timed out or tile tables failed. */
static int pass_end_ok(unsigned pass_idx, bool end_ok, hacc_rtt_fault_t fault,
                       unsigned long timeouts_before) {
    if (end_ok && sh4der_pvrx_wait_timeouts() == timeouts_before)
        return 1;
    cut_broken = 1;
    printf("HACC BLOOM: pass %u fault %d: off this load\n", pass_idx, (int)fault);
    return 0;
}

/* Every pass, each inside its own tile cut. 0 when a cut would be refused, a GPU wait times
 * out, or a table did not come back: remaining passes are skipped and composite adds nothing. */
static int draw_all_passes(float sx, float sy, uint32_t *cpu, uint32_t *gpu) {
    hacc_rtt_pass_t pass;
    for (unsigned i = 0u; i < PASS_COUNT; i++) {
        const pass_target_t *t = &pass_targets[i];
        const unsigned cw = t->tw / TILE_PX;
        const unsigned ch = t->th / TILE_PX;
        if (!cut_will_take(cw, ch))
            return 0;
        uint32_t c = 0u;
        uint32_t g = 0u;
        const unsigned long timeouts = sh4der_pvrx_wait_timeouts();
        if (!hacc_rtt_begin(&cut, &pass, *t->target, t->w, t->h, t->tw, cw, ch))
            return 0;
        draw_pass_body(i, sx, sy);
        const bool end_ok = hacc_rtt_end(&cut, &pass, &c, &g);
        if (!pass_end_ok(i, end_ok, pass.fault, timeouts) || !cut_came_back())
            return 0;
        if (i == PASS_SOURCE)
            last_src_gpu_us = g;
        *cpu += c;
        *gpu += g;
    }
    return 1;
}

/* The tile tables come from the game's own frames: one each render until both are known. The
 * passes never run without them (a cut keeps the passes to their few tiles). */
static int tables_known(void) {
    if (cut.n >= SH4DER_TILECUT_TABLES)
        return 1;
    sh4der_tilecut_find(&cut);
    if (cut.n >= SH4DER_TILECUT_TABLES && !tiles_said) {
        tiles_said = 1;
        printf("HACC BLOOM: tile tables found (%u x %u tiles)\n", screen_tx, screen_ty);
    }
    return 0;
}

#if SERIAL_VERBOSE
/* The source pass and the whole bloom's GPU time, once a second at most. Test images
 * (SERIAL_VERBOSE 1) only. */
static void time_row(void) {
    const uint64_t now = timer_ms_gettime64();
    if (time_row_ms && now - time_row_ms < TIME_ROW_MS)
        return;
    time_row_ms = now;
    printf("HACC BLOOM TIME: source %lu us, all passes %lu us GPU\n",
           (unsigned long)last_src_gpu_us, (unsigned long)last_gpu_us);
}
#endif

void hacc_bloom_render(hacc_bloom_project_fn project, float w, float h) {
    drawn = 0;
    if (!row_on || !cut_ready || cut_broken || !(w > 0.0f) || !(h > 0.0f)) {
        disc_count = 0u;
        light_count = 0u;
        return;
    }
    const float sx = (float)SRC_W * shz_invf(w);
    const float sy = (float)SRC_H * shz_invf(h);
    project_lights(project, w * shz_invf((float)SRC_W));
    if (sh4der_pvrx_wait_idle() < 0) {
        cut_broken = 1;
        printf("HACC BLOOM: GPU wait timed out before passes: off this load\n");
        disc_count = 0u;
        return;
    }
    if (!tables_known() || !ensure_targets()) {
        disc_count = 0u;
        return;
    }
    uint32_t cpu = 0u;
    uint32_t gpu = 0u;
    const int done = draw_all_passes(sx, sy, &cpu, &gpu);
    last_cpu_us = cpu;
    last_gpu_us = gpu;
#if SERIAL_VERBOSE
    if (done)
        time_row();
#endif
    if (done && !cost_said) {
        cost_said = 1;
        printf("HACC BLOOM: %u passes GPU %lu us, CPU %lu us, %lu discs\n", (unsigned)PASS_COUNT,
               (unsigned long)gpu, (unsigned long)cpu, (unsigned long)disc_count);
    }
    disc_count = 0u;
    drawn = (uint8_t)done;
}

void hacc_bloom_composite(float w, float h) {
    if (!drawn)
        return;
    hacc_bloom_wide_composite(&bloom, w, h, COMPOSITE_Z, COMPOSITE_TINT, COMPOSITE_TINT);
}

#endif /* PVR_FX_SUBSET */
