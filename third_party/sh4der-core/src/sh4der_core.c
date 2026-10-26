/* SH4DER-CORE (an SH4DER-DC effect)

   sh4der_core.c
   Copyright (c) 2026 Jilted Valkyrie
   See ../../sh4der-dc/LICENSE.
*/

#include "sh4der_core.h"

/* A bit test: under -ffast-math a float compare against NaN folds away. */
static int is_finite(float x) {
    union { float f; uint32_t u; } v;

    v.f = x;
    return (v.u & 0x7f800000u) != 0x7f800000u;
}

static int unit(float x) {
    return is_finite(x) && x >= 0.0f && x <= 1.0f;
}

static float root(float x) {
#ifndef SH4DER_CORE_NO_SH4ZAM
    return shz_sqrtf_fsrra(x);
#else
    return sqrtf(x);
#endif
}

/* SH4DOW-DC's column feather: 1 inside the core, smoothstep down to 0 at the
   outer radius. Called only with d2 < outer2. The core test comes first:
   FSRRA's square root of 0 is 0 x infinity, NaN. */
static float falloff(float d2, float inner, float inv_feather) {
    float x;

    if (d2 <= inner * inner)
        return 1.0f;
    x = (root(d2) - inner) * inv_feather;
    return 1.0f - x * x * (3.0f - 2.0f * x);
}

static uint32_t channel(float c) {
    float x = c * 255.0f + 0.5f;

    if (!(x > 0.0f))
        return 0;
    return x >= 255.0f ? 255u : (uint32_t)x;
}

static float clamp01(float x) {
    return x < 0.0f ? 0.0f : x > 1.0f ? 1.0f : x;
}

void sh4der_core_params_default(sh4der_core_params_t *p) {
    p->glow_base = SH4DER_CORE_GLOW_BASE;
    p->glow_amp = SH4DER_CORE_GLOW_AMP;
    p->core_base = SH4DER_CORE_BASE;
    p->core_amp = SH4DER_CORE_AMP;
    p->body = SH4DER_CORE_BODY;
    p->add = SH4DER_CORE_ADD;
    p->center[0] = SH4DER_CORE_X;
    p->center[1] = SH4DER_CORE_Y;
    p->center[2] = SH4DER_CORE_Z;
    p->inner = SH4DER_CORE_INNER;
    p->outer = SH4DER_CORE_OUTER;
}

int sh4der_core_params_valid(const sh4der_core_params_t *p) {
    return p && unit(p->glow_base) && unit(p->glow_amp) && unit(p->core_base) && unit(p->core_amp) && unit(p->body) &&
           unit(p->add) && is_finite(p->center[0]) && is_finite(p->center[1]) && is_finite(p->center[2]) &&
           is_finite(p->inner) && is_finite(p->outer) && p->inner >= 0.0f && p->outer > p->inner;
}

void sh4der_core_weights(const sh4der_core_params_t *p, const float *xyz, size_t xyz_stride, uint8_t *out, unsigned count) {
    const uint8_t *v = (const uint8_t *)xyz;
    int ok = sh4der_core_params_valid(p);
    float outer2 = ok ? p->outer * p->outer : 0.0f, inv = ok ? 1.0f / (p->outer - p->inner) : 0.0f;
    unsigned i;

    for (i = 0; i < count; i++, v += xyz_stride) {
        const float *q = (const float *)v;
        float dx, dy, dz, d2;

        out[i] = 0;
        if (!ok)
            continue;
        dx = q[0] - p->center[0];
        dy = q[1] - p->center[1];
        dz = q[2] - p->center[2];
        d2 = dx * dx + dy * dy + dz * dz;
        if (d2 < outer2)
            out[i] = (uint8_t)(falloff(d2, p->inner, inv) * (float)(SH4DER_CORE_LEVELS - 1) + 0.5f);
    }
}

int sh4der_core_prepare(sh4der_core_frame_t *f, const sh4der_core_params_t *p, float breath, float fade) {
    float a, k;
    uint32_t alpha;
    int i;

    if (!sh4der_core_params_valid(p)) {
        f->breath = f->glow = f->core = f->fade = 0.0f;
        for (i = 0; i < SH4DER_CORE_LEVELS; i++)
            f->argb[i] = 0;
        return 0;
    }
    breath = is_finite(breath) ? clamp01(breath) : 0.5f;
    fade = is_finite(fade) ? clamp01(fade) : 0.0f;
    f->breath = breath;
    f->glow = p->glow_base + p->glow_amp * breath;
    f->core = p->core_base + p->core_amp * breath;
    f->fade = fade;
    alpha = channel(fade) << 24;
    a = f->glow * p->body;
    k = f->core * p->add * (1.0f / (float)(SH4DER_CORE_LEVELS - 1));
    for (i = 0; i < SH4DER_CORE_LEVELS; i++) {
        uint32_t g = channel(clamp01(a + k * (float)i));

        f->argb[i] = alpha | g << 16 | g << 8 | g;
    }
    return 1;
}

void sh4der_core_shade(const sh4der_core_frame_t *f, const uint8_t *weight, uint32_t *out, size_t out_stride, unsigned count) {
    uint8_t *o = (uint8_t *)out;
    unsigned i;

    for (i = 0; i < count; i++, o += out_stride)
        *(uint32_t *)o = sh4der_core_argb(f, weight[i]);
}

float sh4der_breath_raw(const float chest[3], const float origin[3], const float forward[3]) {
    return (chest[0] - origin[0]) * forward[0] + (chest[1] - origin[1]) * forward[1] + (chest[2] - origin[2]) * forward[2];
}

void sh4der_breath_reset(sh4der_breath_t *b) {
    b->head = b->count = 0;
}

float sh4der_breath_push(sh4der_breath_t *b, float raw) {
    float lo, hi, span;
    unsigned i;

    if (!is_finite(raw))
        return 0.5f;
    if (b->head >= SH4DER_CORE_BREATH_WINDOW || b->count > SH4DER_CORE_BREATH_WINDOW)
        b->head = b->count = 0;   /* not zeroed or reset: start again */
    b->ring[b->head] = raw;
    b->head = (uint16_t)(b->head + 1 == SH4DER_CORE_BREATH_WINDOW ? 0 : b->head + 1);
    if (b->count < SH4DER_CORE_BREATH_WINDOW)
        b->count++;
    lo = hi = raw;
    for (i = 0; i < b->count; i++) {
        float v = b->ring[i];

        if (v < lo)
            lo = v;
        if (v > hi)
            hi = v;
    }
    span = hi - lo;
    if (span < SH4DER_CORE_BREATH_SPAN)
        span = SH4DER_CORE_BREATH_SPAN;
    return clamp01((raw - 0.5f * (lo + hi)) / span + 0.5f);
}

float sh4der_glint(float depth, float fade) {
    if (!is_finite(depth) || !is_finite(fade) || depth <= 0.0f)
        return 0.0f;
    return SH4DER_GLINT_BRIGHTNESS * clamp01((depth - SH4DER_GLINT_FAR) / (SH4DER_GLINT_NEAR - SH4DER_GLINT_FAR)) * clamp01(fade);
}
