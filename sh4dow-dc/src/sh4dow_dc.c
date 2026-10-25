/* SH4DOW-DC. The column test from Halo: Dreamcast Evolved (level.c head_ss_prepare, head_ss_part_vertices),
 * without the floor blob, the character picker, or the World Series tint.
 * Copyright (c) 2026 Emerald May.
 */
#include "sh4dow_dc.h"

#ifndef SH4DOW_DC_NO_SH4ZAM
#include <sh4zam/shz_sh4zam.h>
#else
#include <math.h>
#endif

/* NaN and infinity. A float compare is not enough when the build uses -ffast-math. */
static int sh4dow_finite(float x) {
    union { float f; uint32_t u; } bits;
    bits.f = x;
    return (bits.u & 0x7f800000u) != 0x7f800000u;
}

static float sh4dow_clamp01(float x) {
    if (x < 0.0f) return 0.0f;
    if (x > 1.0f) return 1.0f;
    return x;
}

/* Cubic smoothstep on an already normalized 0..1 edge. Same curve as shz_smoothstepf_safe. */
static float sh4dow_smooth01(float t) {
#ifndef SH4DOW_DC_NO_SH4ZAM
    t = shz_saturatef(t);
    return t * t * shz_fmaf(t, -2.0f, 3.0f);
#else
    if (t <= 0.0f) return 0.0f;
    if (t >= 1.0f) return 1.0f;
    return t * t * (3.0f - 2.0f * t);
#endif
}

static float sh4dow_inv(float x) {
#ifndef SH4DOW_DC_NO_SH4ZAM
    return shz_invf(x);
#else
    return 1.0f / x;
#endif
}

void sh4dow_params_default(sh4dow_params_t *params) {
    params->inner_scale = SH4DOW_INNER;
    params->outer_scale = SH4DOW_OUTER;
    params->length = SH4DOW_LENGTH;
    params->hold = SH4DOW_HOLD;
    params->dark = SH4DOW_DARK;
    params->collar = SH4DOW_COLLAR;
    params->fade_in = SH4DOW_FADE_IN;
}

int sh4dow_prepare(sh4dow_frame_t *frame, const sh4dow_params_t *params,
                   const sh4dow_limb_t *limbs, unsigned limb_count,
                   const float direction[3]) {
    sh4dow_params_t local;
    unsigned i, n;
    int head_i, neck_i;
    float head_r, neck_r, span;
#ifndef SH4DOW_DC_NO_SH4ZAM
    shz_vec3_t dn, un, wn, helper;
    float ex, ey, ez;
#else
    float dx, dy, dz, len, ex, ey, ez, hx, hy, hz, ulen, cx, cy, cz;
#endif

    if (!frame) return 0;
    frame->count = 0;
    if (!params) {
        sh4dow_params_default(&local);
        params = &local;
    }
    if (!sh4dow_finite(params->length) || !(params->length > 0.0f)) return 0;
    if (!sh4dow_finite(params->inner_scale) || !sh4dow_finite(params->outer_scale)) return 0;
    if (!(params->inner_scale >= 0.0f) || !(params->outer_scale > params->inner_scale)) return 0;
    if (!sh4dow_finite(params->hold) || !sh4dow_finite(params->dark)) return 0;
    if (!sh4dow_finite(params->collar) || !sh4dow_finite(params->fade_in)) return 0;
    if (!limbs || !limb_count || !direction) return 0;
    if (!sh4dow_finite(direction[0]) || !sh4dow_finite(direction[1]) || !sh4dow_finite(direction[2])) return 0;

#ifndef SH4DOW_DC_NO_SH4ZAM
    dn = shz_vec3_normalize_safe(shz_vec3_init(direction[0], direction[1], direction[2]));
    if (dn.x == 0.0f && dn.y == 0.0f && dn.z == 0.0f) return 0;
    ex = shz_fabsf(dn.x);
    ey = shz_fabsf(dn.y);
    ez = shz_fabsf(dn.z);
    helper = (ex <= ey && ex <= ez) ? shz_vec3_init(1.0f, 0.0f, 0.0f)
           : (ey <= ez) ? shz_vec3_init(0.0f, 1.0f, 0.0f)
           : shz_vec3_init(0.0f, 0.0f, 1.0f);
    un = shz_vec3_normalize_safe(shz_vec3_cross(dn, helper));
    wn = shz_vec3_cross(dn, un);
    frame->dir[0] = dn.x; frame->dir[1] = dn.y; frame->dir[2] = dn.z;
    frame->u[0] = un.x; frame->u[1] = un.y; frame->u[2] = un.z;
    frame->w[0] = wn.x; frame->w[1] = wn.y; frame->w[2] = wn.z;
#else
    dx = direction[0]; dy = direction[1]; dz = direction[2];
    len = sqrtf(dx * dx + dy * dy + dz * dz);
    if (!(len > 0.0f)) return 0;
    dx /= len; dy /= len; dz /= len;
    ex = fabsf(dx); ey = fabsf(dy); ez = fabsf(dz);
    if (ex <= ey && ex <= ez) { hx = 1.0f; hy = 0.0f; hz = 0.0f; }
    else if (ey <= ez) { hx = 0.0f; hy = 1.0f; hz = 0.0f; }
    else { hx = 0.0f; hy = 0.0f; hz = 1.0f; }
    cx = dy * hz - dz * hy;
    cy = dz * hx - dx * hz;
    cz = dx * hy - dy * hx;
    ulen = sqrtf(cx * cx + cy * cy + cz * cz);
    if (!(ulen > 0.0f)) return 0;
    cx /= ulen; cy /= ulen; cz /= ulen;
    frame->dir[0] = dx; frame->dir[1] = dy; frame->dir[2] = dz;
    frame->u[0] = cx; frame->u[1] = cy; frame->u[2] = cz;
    frame->w[0] = dy * cz - dz * cy;
    frame->w[1] = dz * cx - dx * cz;
    frame->w[2] = dx * cy - dy * cx;
#endif

    frame->length = params->length;
    frame->hold = sh4dow_clamp01(params->hold);
    frame->dark = sh4dow_clamp01(params->dark);
    frame->hold_at = frame->hold * frame->length;
    span = frame->length - frame->hold_at;
    frame->inv_fade = span > 0.0f ? sh4dow_inv(span) : 0.0f;
    n = limb_count > SH4DOW_COLUMN_MAX ? SH4DOW_COLUMN_MAX : limb_count;
    head_i = neck_i = -1;
    head_r = neck_r = 0.0f;

    for (i = 0; i < n; i++) {
        const sh4dow_limb_t *in = &limbs[i];
        sh4dow_column_t *col;
        float r, fade;
#ifndef SH4DOW_DC_NO_SH4ZAM
        shz_vec3_t proj;
#endif
        if (!(in->radius > 0.0f)) continue;
        if (!sh4dow_finite(in->position[0]) || !sh4dow_finite(in->position[1]) || !sh4dow_finite(in->position[2])) continue;
        if (frame->count >= SH4DOW_COLUMN_MAX) break;
        col = &frame->column[frame->count];
        r = in->radius;
#ifndef SH4DOW_DC_NO_SH4ZAM
        proj = shz_vec3_dot3(shz_vec3_init(in->position[0], in->position[1], in->position[2]), dn, un, wn);
        col->lt = proj.x; col->lu = proj.y; col->lw = proj.z;
#else
        col->lt = in->position[0] * frame->dir[0] + in->position[1] * frame->dir[1] + in->position[2] * frame->dir[2];
        col->lu = in->position[0] * frame->u[0] + in->position[1] * frame->u[1] + in->position[2] * frame->u[2];
        col->lw = in->position[0] * frame->w[0] + in->position[1] * frame->w[1] + in->position[2] * frame->w[2];
#endif
        col->from = 0.0f;
        col->inner = params->inner_scale * r;
        col->outer = params->outer_scale * r;
        col->outer2 = col->outer * col->outer;
        col->inner2 = col->inner * col->inner;
        fade = col->outer - col->inner;
        col->inv_feather = fade > 0.0f ? sh4dow_inv(fade) : 0.0f;
        fade = params->fade_in > 0.0f ? params->fade_in * r : 0.0f;
        col->top = fade > 0.0f ? sh4dow_inv(fade) : 1.0e8f;
        col->bone = in->bone;
        if ((in->flags & SH4DOW_LIMB_HEAD) && head_i < 0) { head_i = frame->count; head_r = r; }
        if ((in->flags & SH4DOW_LIMB_NECK) && neck_i < 0) { neck_i = frame->count; neck_r = r; }
        frame->count++;
    }

    if (head_i >= 0) {
        sh4dow_column_t *head = &frame->column[head_i];
        float from = head_r;
        if (neck_i >= 0) {
            const sh4dow_column_t *neck = &frame->column[neck_i];
            from = neck->lt + params->collar * neck_r - head->lt;
            if (!(from > 0.0f)) from = head_r;
        }
        head->from = from;
    }
    /* Start on the light axis, then ascending: sh4dow_shade stops at the first column that starts at or past the vertex
     * (every later one starts further along), so a vertex only visits the columns above it. Insertion sort, 32 at most. */
    for (i = 0; i < (unsigned)frame->count; i++) {
        sh4dow_column_t key;
        int j = (int)i - 1;
        frame->column[i].t0 = frame->column[i].lt + frame->column[i].from;
        key = frame->column[i];
        while (j >= 0 && frame->column[j].t0 > key.t0) { frame->column[j + 1] = frame->column[j]; j--; }
        frame->column[j + 1] = key;
    }
    return frame->count;
}

void sh4dow_shade(const sh4dow_frame_t *frame,
                  const float *xyz, size_t xyz_stride,
                  const uint8_t *bone0, size_t bone_stride,
                  float *rgb, size_t rgb_stride,
                  unsigned count) {
    unsigned i;
    float length, hold_at, inv_fade, shade;
#ifndef SH4DOW_DC_NO_SH4ZAM
    shz_vec3_t dir, side_u, side_w;
#endif
    if (!frame || frame->count <= 0 || !xyz || !rgb || !count) return;
    length = frame->length;
    hold_at = frame->hold_at;
    inv_fade = frame->inv_fade;
    shade = frame->dark;
#ifndef SH4DOW_DC_NO_SH4ZAM
    dir = shz_vec3_init(frame->dir[0], frame->dir[1], frame->dir[2]);
    side_u = shz_vec3_init(frame->u[0], frame->u[1], frame->u[2]);
    side_w = shz_vec3_init(frame->w[0], frame->w[1], frame->w[2]);
#endif
    for (i = 0; i < count; i++) {
        const float *p = (const float *)((const char *)xyz + (size_t)i * xyz_stride);
        float *c = (float *)((char *)rgb + (size_t)i * rgb_stride);
        unsigned own = bone0 ? *(const uint8_t *)((const char *)bone0 + (size_t)i * bone_stride) : SH4DOW_BONE_NONE;
        float vt, vu, vw, dark;
        int j;
#ifndef SH4DOW_DC_NO_SH4ZAM
        shz_vec3_t proj = shz_vec3_dot3(shz_vec3_init(p[0], p[1], p[2]), dir, side_u, side_w);
        vt = proj.x; vu = proj.y; vw = proj.z;
#else
        vt = p[0] * frame->dir[0] + p[1] * frame->dir[1] + p[2] * frame->dir[2];
        vu = p[0] * frame->u[0] + p[1] * frame->u[1] + p[2] * frame->u[2];
        vw = p[0] * frame->w[0] + p[1] * frame->w[1] + p[2] * frame->w[2];
#endif
        dark = 0.0f;
        for (j = 0; j < frame->count; j++) {
            const sh4dow_column_t *col = &frame->column[j];
            float t = vt - col->t0;
            float du, dw, perp2, core, s, along, fade;
            if (t <= 0.0f) break;   /* sorted by t0: every later column starts further along the light */
            if (t >= length) continue;
            if (bone0 && col->bone != SH4DOW_BONE_NONE && own == col->bone) continue;
            du = vu - col->lu;
            dw = vw - col->lw;
            perp2 = du * du + dw * dw;
            if (perp2 >= col->outer2) continue;
            if (perp2 <= col->inner2) core = 1.0f;
            else {
#ifndef SH4DOW_DC_NO_SH4ZAM
                core = 1.0f - sh4dow_smooth01((shz_sqrtf(perp2) - col->inner) * col->inv_feather);
#else
                core = 1.0f - sh4dow_smooth01((sqrtf(perp2) - col->inner) * col->inv_feather);
#endif
            }
            /* End fade is exactly 1 until the hold. The square root is skipped inside the core. */
            along = 1.0f;
            if (t > hold_at) along = 1.0f - sh4dow_smooth01((t - hold_at) * inv_fade);
#ifndef SH4DOW_DC_NO_SH4ZAM
            fade = shz_saturatef(t * col->top);
#else
            fade = t * col->top;
            if (fade < 0.0f) fade = 0.0f;
            if (fade > 1.0f) fade = 1.0f;
#endif
            s = core * fade * along;
            if (s > dark) dark = s;
            if (dark >= 1.0f) break;
        }
        if (dark > 0.0f) {
            float k = 1.0f - shade * dark;
            c[0] *= k; c[1] *= k; c[2] *= k;
        }
    }
}
