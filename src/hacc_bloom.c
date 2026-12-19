/* The BLOOM row's glow on HACC's retained bloom (src/hacc_bloom.h). The passes are captured
 * once into video memory and replayed by the PowerVR after each frame's render, so the frame
 * never waits for a render-to-texture scene. */
#include "hacc_bloom.h"

#if PVR_FX_SUBSET
#include <kos.h>
#include <stdio.h>
#include <sh4zam/shz_sh4zam.h>
#include "sh4der_pvrx.h"
#include "sh4der_sqsend.h"
#include "hacc/effects/post/bloom_retained.h"
#include "hacc/effects/post/bloom_wide.h"
#include "serial_tier.h"
#include "dce_mem.h"

/* The five passes: the light discs, three blurs down, one back up. Drawn size, then the
 * texture's size (powers of two, at least 32 wide so each row is a whole render stride). */
enum {
    PASS_SOURCE,
    PASS_MID,
    PASS_LO,
    PASS_ULTRA,
    PASS_COMBINE,
    PASS_COUNT
};

typedef struct {
    uint32_t w;
    uint32_t h;
    uint32_t tw;
    uint32_t th;
} pass_size_t;

static const pass_size_t pass_size[PASS_COUNT] = {
    { 96u, 64u, 128u, 64u },
    { 48u, 32u, 64u, 32u },
    { 24u, 16u, 32u, 16u },
    { 12u, 8u, 32u, 8u },
    { 48u, 32u, 64u, 32u },
};

/* Two spare rows under each target: the renderer may write two rows past the pass. */
#define TARGET_GUARD_ROWS 2u
#define BYTES_PER_PX 2u
/* What the bloom takes from the texture pool while it runs: HACC's private block (two copies
 * of HACC_BLOOMRET_BLOCK_BYTES, as its reserve step asks for) and the five targets. */
#define TARGETS_BYTES 27392u
#define BLOCK_POOL_BYTES (2u * HACC_BLOOMRET_BLOCK_BYTES + 2u * HACC_BLOOMRET_SQ_BYTES)
#define BLOOM_VRAM_KB ((TARGETS_BYTES + BLOCK_POOL_BYTES + 1023u) / 1024u)

/* Bright things a frame: the source pass has HACC_BLOOMRET_DISC_SLOTS slots, four kept for the
 * sun's discs. */
#define DISCS_MAX HACC_BLOOMRET_DISC_SLOTS
#define LIGHTS_MAX (DISCS_MAX - 4u)
/* A far light still leaves a glow a source pixel wide. */
#define DISC_MIN_PX 1.0f
/* The added glow: over the torch (432) and the world, under the film grain and the HUD. */
#define COMPOSITE_Z 447.0f
#define COMPOSITE_TINT 0xffffffffu
/* The glow fades out over this many screen pixels at every screen edge. */
#define COMPOSITE_FEATHER_PX HACC_BLOOM_FEATHER_DEFAULT
/* The composite adds a bloom at most this many frames old; older means the replay stopped. */
#define STALE_FRAMES_MAX 1u
/* The status row prints at most this often (test images only). */
#define STATUS_ROW_MS 1000u

typedef struct {
    float world[3];
    float radius;
    float max_src_px;   /* the disc's largest radius in source pixels; 0: no cap */
    uint32_t argb;
} bloom_light_t;

static hacc_bloomret_t fx;
static pvr_ptr_t target[PASS_COUNT];
static pvr_poly_hdr_t hdr_disc;
static pvr_poly_hdr_t hdr_pass[PASS_COUNT];
static pvr_poly_hdr_t hdr_comp;

static bloom_light_t lights[LIGHTS_MAX];
static uint32_t light_count;
static hacc_bloomret_disc_t discs[DISCS_MAX];
static uint32_t disc_count;

static uint8_t row_on;
static uint8_t live;           /* captured and on the render-done chain */
static uint8_t gave_up;        /* init failed or a replay faulted: off for the rest of the run */
static uint8_t refusal_said;
static uint32_t wake_seen;     /* sh4der_fx_wake_count at the last VRAM refusal */
static uint32_t replays_seen;  /* hacc_bloomret_replays at the last composite */
static uint32_t stale_frames;  /* composites since the replay count last moved */
static float disc_sx = 1.0f;   /* source pixels per screen pixel, this frame */
static float disc_sy = 1.0f;
#if SERIAL_VERBOSE
static uint64_t status_row_ms;
#endif

/* ---- the targets and headers ---- */

static uint32_t target_bytes(const pass_size_t *s) {
    return s->tw * (s->th + TARGET_GUARD_ROWS) * BYTES_PER_PX;
}

static void free_targets(void) {
    for (unsigned i = 0u; i < PASS_COUNT; i++) {
        if (target[i])
            pvr_mem_free(target[i]);
        target[i] = NULL;
    }
}

static int alloc_targets(void) {
    for (unsigned i = 0u; i < PASS_COUNT; i++) {
        target[i] = pvr_mem_malloc(target_bytes(&pass_size[i]));
        if (!target[i]) {
            free_targets();
            return 0;
        }
    }
    return 1;
}

/* The light discs: untextured, each added with its alpha as its strength. */
static void compile_disc_hdr(void) {
    pvr_poly_cxt_t cxt;
    pvr_poly_cxt_col(&cxt, PVR_LIST_TR_POLY);
    cxt.gen.culling = PVR_CULLING_NONE;
    cxt.depth.comparison = PVR_DEPTHCMP_ALWAYS;
    cxt.depth.write = PVR_DEPTHWRITE_DISABLE;
    cxt.blend.src = PVR_BLEND_SRCALPHA;
    cxt.blend.dst = PVR_BLEND_ONE;
    pvr_poly_compile(&hdr_disc, &cxt);
}

/* A header reading pass src's target, bilinear and clamped, with the given blend. */
static void compile_tex_hdr(pvr_poly_hdr_t *hdr, unsigned src, int dst_blend) {
    const int fmt = PVR_TXRFMT_RGB565 | PVR_TXRFMT_NONTWIDDLED;
    const pass_size_t *s = &pass_size[src];
    pvr_poly_cxt_t cxt;
    pvr_poly_cxt_txr(&cxt, PVR_LIST_TR_POLY, fmt, (int)s->tw, (int)s->th, target[src],
                     PVR_FILTER_BILINEAR);
    cxt.gen.culling = PVR_CULLING_NONE;
    cxt.depth.comparison = PVR_DEPTHCMP_ALWAYS;
    cxt.depth.write = PVR_DEPTHWRITE_DISABLE;
    cxt.blend.src = PVR_BLEND_ONE;
    cxt.blend.dst = dst_blend;
    cxt.txr.uv_clamp = PVR_UVCLAMP_UV;
    cxt.txr.env = PVR_TXRENV_MODULATE;
    pvr_poly_compile(hdr, &cxt);
}

static void compile_headers(void) {
    compile_disc_hdr();
    for (unsigned i = PASS_MID; i < PASS_COUNT; i++)
        compile_tex_hdr(&hdr_pass[i], i - 1u, PVR_BLEND_ZERO);
    compile_tex_hdr(&hdr_comp, PASS_COMBINE, PVR_BLEND_ONE);
}

/* The far edge of what pass i reads from pass i - 1, inset so the bilinear taps stay inside
 * the drawn part (HACC's bloom_wide range). */
static void pass_read_end(unsigned i, float *u1, float *v1) {
    const pass_size_t *src = &pass_size[i - 1u];
    const pass_size_t *dst = &pass_size[i];
    float lo;
    hacc_bloom_wide_range((float)src->w, (float)src->tw, (float)dst->w, 0.0f, &lo, u1);
    hacc_bloom_wide_range((float)src->h, (float)src->th, (float)dst->h, 0.0f, &lo, v1);
}

static void fill_passes(hacc_bloomret_pass_t *ps) {
    for (unsigned i = 0u; i < PASS_COUNT; i++) {
        const pass_size_t *s = &pass_size[i];
        ps[i].tex = target[i];
        ps[i].tex_stride_px = s->tw;
        ps[i].tex_h = s->th;
        ps[i].w = s->w;
        ps[i].h = s->h;
        ps[i].hdr = i == PASS_SOURCE ? &hdr_disc : &hdr_pass[i];
        ps[i].u1 = 0.0f;
        ps[i].v1 = 0.0f;
        if (i != PASS_SOURCE)
            pass_read_end(i, &ps[i].u1, &ps[i].v1);
    }
}

/* ---- start and stop ---- */

static void say_init_fail(void) {
    const hacc_bloomret_diag_t *d = &fx.diag;
    printf("HACC BLOOM: init FAILED step %u a=%lu b=%lu c=%lu: off this run\n",
           (unsigned)d->fail, (unsigned long)d->a, (unsigned long)d->b, (unsigned long)d->c);
}

/* Capture the passes and put the replay on the render-done chain. KallistiOS must be idle.
 * The capture runs with SH4DER-PVR's hook off; the replay handler goes on top after it. */
static int start_retained(void) {
    hacc_bloomret_pass_t ps[PASS_COUNT];
    compile_headers();
    fill_passes(ps);
    sh4der_pvrx_wait_hook(0);
    const bool ok = hacc_bloomret_init(&fx, ps, PASS_COUNT, false);
    sh4der_pvrx_wait_hook(1);
    if (!ok) {
        say_init_fail();
        return 0;
    }
    if (!hacc_bloomret_start(&fx)) {
        hacc_bloomret_stop(&fx);
        printf("HACC BLOOM: replay handler not added: off this run\n");
        return 0;
    }
    hacc_bloomret_set_enabled(&fx, true);
    return 1;
}

/* Take the replay off the chain and give its video memory back. */
static void stop_retained(void) {
    if (live) {
        sh4der_pvrx_wait_idle();
        hacc_bloomret_stop(&fx);
    }
    free_targets();
    live = 0;
    replays_seen = 0u;
    stale_frames = 0u;
}

/* The VRAM fit gate. A refusal asks again on the next wake (a texture freed or landed). */
static int targets_fit(unsigned long free_before) {
    if (refusal_said && wake_seen == sh4der_fx_wake_count())
        return 0;
    if (sh4der_fx_vram_fits(BLOOM_VRAM_KB) && alloc_targets()) {
        refusal_said = 0;
        return 1;
    }
    if (!refusal_said)
        printf("HACC BLOOM: needs %u KB VRAM, %lu KB free: idle, asks again\n", BLOOM_VRAM_KB,
               free_before / 1024u);
    refusal_said = 1;
    wake_seen = sh4der_fx_wake_count();
    return 0;
}

/* The fit gate, then the capture. A failed capture leaves the bloom off for the run. */
static void try_start(void) {
    const unsigned long free_before = (unsigned long)pvr_mem_available();
    if (!targets_fit(free_before))
        return;
    if (sh4der_pvrx_wait_idle() < 0 || !start_retained()) {
        free_targets();
        gave_up = 1;
        return;
    }
    live = 1;
    printf("HACC BLOOM: on, %lu KB VRAM, %lu KB free\n",
           (free_before - (unsigned long)pvr_mem_available()) / 1024u,
           (unsigned long)pvr_mem_available() / 1024u);
}

void hacc_bloom_set(int on) {
    row_on = on != 0;
    if (!row_on) {
        stop_retained();
        light_count = 0u;
        disc_count = 0u;
    }
}

void hacc_bloom_suspend(void) {
    stop_retained();
    light_count = 0u;
    disc_count = 0u;
}

void hacc_bloom_forget(unsigned tiles_x, unsigned tiles_y) {
    (void)tiles_x;
    (void)tiles_y;
    if (live)
        printf("HACC BLOOM: PowerVR restarted without hacc_bloom_suspend\n");
    for (unsigned i = 0u; i < PASS_COUNT; i++)
        target[i] = NULL;
    live = 0;
    refusal_said = 0;
    replays_seen = 0u;
    stale_frames = 0u;
    light_count = 0u;
    disc_count = 0u;
}

/* ---- the lights ---- */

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

/* A disc in screen pixels, kept in source pixels for the replay's first pass. */
void hacc_bloom_disc(float x, float y, float radius_px, uint32_t argb) {
    if (!row_on || disc_count >= DISCS_MAX || !(radius_px > 0.0f))
        return;
    hacc_bloomret_disc_t *d = &discs[disc_count++];
    d->x = x * disc_sx;
    d->y = y * disc_sy;
    d->radius = shz_fmaxf(radius_px * disc_sx, DISC_MIN_PX);
    d->argb = argb;
}

/* Last frame's lights through this frame's camera. screen_per_src: screen pixels per source
 * pixel, for the capped lights. */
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

/* ---- each frame ---- */

/* A replay that faulted: one row, then the bloom is off for the run. */
static int faulted(void) {
    if (hacc_bloomret_faults(&fx) == 0u)
        return 0;
    printf("HACC BLOOM: replay FAULT pass %lu after %lu us: off this run\n",
           (unsigned long)fx.fault_pass, (unsigned long)fx.fault_us);
    stop_retained();
    gave_up = 1;
    return 1;
}

#if SERIAL_VERBOSE
static void status_row(void) {
    const uint64_t now = timer_ms_gettime64();
    if (status_row_ms && now - status_row_ms < STATUS_ROW_MS)
        return;
    status_row_ms = now;
    printf("HACC BLOOM: replays %lu, faults %lu, %lu discs\n",
           (unsigned long)hacc_bloomret_replays(&fx), (unsigned long)hacc_bloomret_faults(&fx),
           (unsigned long)disc_count);
}
#endif

void hacc_bloom_render(hacc_bloom_project_fn project, float w, float h) {
    const pass_size_t *src = &pass_size[PASS_SOURCE];
    const int usable = row_on && !gave_up && w > 0.0f && h > 0.0f;
    if (usable && !live)
        try_start();
    if (!usable || !live || faulted()) {
        disc_count = 0u;
        light_count = 0u;
        return;
    }
    disc_sx = (float)src->w * shz_invf(w);
    disc_sy = (float)src->h * shz_invf(h);
    project_lights(project, w * shz_invf((float)src->w));
    hacc_bloomret_set_discs(&fx, discs, disc_count);
#if SERIAL_VERBOSE
    status_row();
#endif
    disc_count = 0u;
}

/* 1 when the last finished replay is at most STALE_FRAMES_MAX frames old. */
static int bloom_fresh(void) {
    const uint32_t replays = hacc_bloomret_replays(&fx);
    if (replays == 0u)
        return 0;
    if (replays == replays_seen)
        stale_frames++;
    else
        stale_frames = 0u;
    replays_seen = replays;
    return stale_frames <= STALE_FRAMES_MAX;
}

/* The glow as a 3 x 3 grid whose screen-edge vertices are black, so it fades out across the
 * border (HACC's bloom_wide feather). */
static void composite_feathered(float w, float h, float ulo, float vlo, float uhi, float vhi) {
    float xs[HACC_BLOOM_FEATHER_LINES];
    float ys[HACC_BLOOM_FEATHER_LINES];
    float down[HACC_BLOOM_FEATHER_LINES];
    float us[HACC_BLOOM_FEATHER_LINES];
    float vs[HACC_BLOOM_FEATHER_LINES];
    const float inv_w = shz_invf(w);
    hacc_bloom_wide_feather_grid(w, h, COMPOSITE_FEATHER_PX, xs, ys, down);
    for (unsigned i = 0u; i < HACC_BLOOM_FEATHER_LINES; i++) {
        us[i] = shz_lerpf(ulo, uhi, xs[i] * inv_w);
        vs[i] = shz_lerpf(vlo, vhi, down[i]);
    }
    uint32_t sq = sh4der_sqsend_begin();
    sq = sh4der_sqsend_hdr(sq, &hdr_comp);
    for (unsigned row = 0u; row + 1u < HACC_BLOOM_FEATHER_LINES; row++) {
        for (unsigned i = 0u; i < HACC_BLOOM_FEATHER_LINES; i++) {
            const bool inner_x = hacc_bloom_wide_feather_inner(i);
            const bool inner_a = inner_x && hacc_bloom_wide_feather_inner(row);
            const bool inner_b = inner_x && hacc_bloom_wide_feather_inner(row + 1u);
            const bool last = i + 1u == HACC_BLOOM_FEATHER_LINES;
            const uint32_t flags_b = last ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
            const uint32_t argb_a = inner_a ? COMPOSITE_TINT : 0u;
            const uint32_t argb_b = inner_b ? COMPOSITE_TINT : 0u;
            sq = sh4der_sqsend_vtx(sq, PVR_CMD_VERTEX, xs[i], ys[row], COMPOSITE_Z, us[i],
                                   vs[row], argb_a);
            sq = sh4der_sqsend_vtx(sq, flags_b, xs[i], ys[row + 1u], COMPOSITE_Z, us[i],
                                   vs[row + 1u], argb_b);
        }
    }
    sh4der_sqsend_end(sq);
}

void hacc_bloom_composite(float w, float h) {
    if (!live || hacc_bloomret_faults(&fx) != 0u || !bloom_fresh())
        return;
    const pass_size_t *comb = &pass_size[PASS_COMBINE];
    float ulo;
    float uhi;
    float vlo;
    float vhi;
    hacc_bloom_wide_range((float)comb->w, (float)comb->tw, w, 0.0f, &ulo, &uhi);
    hacc_bloom_wide_range((float)comb->h, (float)comb->th, h, 0.0f, &vlo, &vhi);
    composite_feathered(w, h, ulo, vlo, uhi, vhi);
}

#endif /* PVR_FX_SUBSET */
