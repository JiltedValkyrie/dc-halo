/* SH4DER-DC

   sh4der_dc.c
   Copyright (c) 2026 Jilted Valkyrie
   See ../LICENSE.
*/

#include "sh4der_dc.h"

#define TWO_PI 6.28318530718f

/* A bit test: under -ffast-math a float compare against NaN folds away. */
static int is_finite(float x) {
    union { float f; uint32_t u; } v;

    v.f = x;
    return (v.u & 0x7f800000u) != 0x7f800000u;
}

/* 1 / x for x > 0: every caller has checked the sign. */
static float recip_pos(float x) {
#ifndef SH4DER_DC_NO_SH4ZAM
    return shz_invf_fsrra(x);
#else
    return 1.0f / x;
#endif
}

static void sin_cos(float radians, float *s, float *c) {
#ifndef SH4DER_DC_NO_SH4ZAM
    shz_sincos_t sc = shz_sincosf(radians);

    *s = sc.sin;
    *c = sc.cos;
#else
    *s = sinf(radians);
    *c = cosf(radians);
#endif
}

#ifndef SH4DER_DC_NO_SH4ZAM
static float wrap01(float x) { return shz_fractf(x); }   /* x - floor(x): 0..1, negatives too */
static float lerp(float a, float b, float t) { return shz_lerpf(a, b, t); }
static float divide(float a, float b) { return shz_divf(a, b); }
static float sat(float x) { return shz_saturatef(x); }
#else
static float wrap01(float x) { return x - floorf(x); }
static float lerp(float a, float b, float t) { return a + (b - a) * t; }
static float divide(float a, float b) { return a / b; }
static float sat(float x) { return x < 0.0f ? 0.0f : x > 1.0f ? 1.0f : x; }
#endif

static int unit(float x) {
    return is_finite(x) && x >= 0.0f && x <= 1.0f;
}

static int soft_edge(float inner, float outer) {
    return is_finite(inner) && is_finite(outer) && inner >= 0.0f && outer > inner;
}

void sh4der_params_default(sh4der_params_t *p) {
    sh4der_tube_t *a = &p->tube[0], *b = &p->tube[1];
    sh4der_blocker_t *k = &p->blocker[0];

    p->period = SH4DER_PERIOD;
    p->pulses = SH4DER_PULSES;
    p->tube_count = 2;
    p->blocker_count = 1;
    p->axis[0] = 0.0f;
    p->axis[1] = SH4DER_AXIS_Z;
    p->glow_base = SH4DER_GLOW_BASE;
    p->glow_amp = SH4DER_GLOW_AMP;
    p->floor = SH4DER_FLOOR;
    p->light_swing = SH4DER_LIGHT_SWING;
    a->rho = SH4DER_A_RHO;
    a->inner = SH4DER_A_INNER;
    a->outer = SH4DER_A_OUTER;
    a->weight = 1.0f;
    a->phase = 0.0f;
    a->turns = 1;
    b->rho = SH4DER_B_RHO;
    b->inner = SH4DER_B_INNER;
    b->outer = SH4DER_B_OUTER;
    b->weight = SH4DER_B_WEIGHT;
    b->phase = SH4DER_B_PHASE;
    b->turns = -2;
    k->x0 = SH4DER_K_X0;
    k->x1 = SH4DER_K_X1;
    k->rho = SH4DER_K_RHO;
    k->inner = SH4DER_K_INNER;
    k->outer = SH4DER_K_OUTER;
    k->depth = SH4DER_K_DEPTH;
    k->phase = 0.0f;
    k->passes = SH4DER_K_PASSES;
    k->turns = SH4DER_K_PASSES;
    p->blocker[1] = *k;
}

int sh4der_params_valid(const sh4der_params_t *p) {
    int i;

    if (!p || p->period == 0 || p->tube_count > SH4DER_TUBE_MAX || p->blocker_count > SH4DER_BLOCKER_MAX)
        return 0;
    if (!is_finite(p->axis[0]) || !is_finite(p->axis[1]) || !unit(p->glow_base) || !unit(p->glow_amp) ||
        !unit(p->floor) || !unit(p->light_swing))
        return 0;
    for (i = 0; i < p->tube_count; i++) {
        const sh4der_tube_t *t = &p->tube[i];

        if (!soft_edge(t->inner, t->outer) || !is_finite(t->rho) || !unit(t->weight) || !is_finite(t->phase))
            return 0;
    }
    for (i = 0; i < p->blocker_count; i++) {
        const sh4der_blocker_t *k = &p->blocker[i];

        if (!soft_edge(k->inner, k->outer) || !is_finite(k->rho) || !is_finite(k->x0) || !is_finite(k->x1) ||
            !unit(k->depth) || !is_finite(k->phase) || k->passes == 0)
            return 0;
    }
    return 1;
}

int sh4der_prepare(sh4der_frame_t *f, const sh4der_params_t *p, uint32_t tick, float fade) {
    float u, s, c;
    int i;

    if (!sh4der_params_valid(p)) {
        f->pulse = f->glow = f->light = f->fade = f->lo = f->hi = 0.0f;
        f->tube_count = f->blocker_count = 0;
        return 0;
    }
    fade = is_finite(fade) ? sat(fade) : 0.0f;   /* the bit test first: -ffast-math folds a NaN compare away */
    u = divide((float)(tick % p->period), (float)p->period);

    sin_cos(TWO_PI * wrap01((float)p->pulses * u), &s, &c);
    f->pulse = 0.5f * (1.0f - c);
    f->glow = p->glow_base + p->glow_amp * f->pulse;
    f->light = (1.0f - p->light_swing * (1.0f - f->pulse)) * fade;
    f->fade = fade;
    f->lo = f->glow * p->floor;
    f->hi = f->glow * (1.0f - p->floor);

    f->tube_count = p->tube_count;
    for (i = 0; i < p->tube_count; i++) {
        const sh4der_tube_t *t = &p->tube[i];

        sin_cos(TWO_PI * wrap01((float)t->turns * u + t->phase), &s, &c);
        f->tube_y[i] = p->axis[0] + t->rho * c;
        f->tube_z[i] = p->axis[1] + t->rho * s;
        f->tube_inner[i] = t->inner;
        f->tube_outer2[i] = t->outer * t->outer;
        f->tube_inv_feather[i] = recip_pos(t->outer - t->inner);
        f->tube_weight[i] = t->weight;
    }
    f->blocker_count = p->blocker_count;
    for (i = 0; i < p->blocker_count; i++) {
        const sh4der_blocker_t *k = &p->blocker[i];

        f->blk_x[i] = lerp(k->x0, k->x1, wrap01((float)k->passes * u + k->phase));
        sin_cos(TWO_PI * wrap01((float)k->turns * u), &s, &c);
        f->blk_y[i] = p->axis[0] + k->rho * c;
        f->blk_z[i] = p->axis[1] + k->rho * s;
        f->blk_inner[i] = k->inner;
        f->blk_outer2[i] = k->outer * k->outer;
        f->blk_inv_feather[i] = recip_pos(k->outer - k->inner);
        f->blk_depth[i] = k->depth;
    }
    return 1;
}

void sh4der_shade(const sh4der_frame_t *f, const float *xyz, size_t xyz_stride, float *out, unsigned count) {
    const uint8_t *v = (const uint8_t *)xyz;
    unsigned i;

    for (i = 0; i < count; i++, v += xyz_stride) {
        const float *p = (const float *)v;

        out[i] = sh4der_intensity(f, p[0], p[1], p[2]);
    }
}

static uint32_t channel(float c, float k) {
    return (uint32_t)(sat(c * k) * 255.0f + 0.5f);   /* c and k are 0..1 (k from sh4der_intensity, c the caller's colour) */
}

void sh4der_argb(const sh4der_frame_t *f, const float rgb[3], uint8_t a, const float *xyz, size_t xyz_stride,
                 uint32_t *out, size_t out_stride, unsigned count) {
    const uint8_t *v = (const uint8_t *)xyz;
    uint8_t *o = (uint8_t *)out;
    unsigned i;

    for (i = 0; i < count; i++, v += xyz_stride, o += out_stride) {
        const float *p = (const float *)v;
        float k = sh4der_intensity(f, p[0], p[1], p[2]);

        *(uint32_t *)o = (uint32_t)a << 24 | channel(rgb[0], k) << 16 | channel(rgb[1], k) << 8 | channel(rgb[2], k);
    }
}
