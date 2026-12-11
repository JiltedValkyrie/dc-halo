/* Cortana hips / bob tips. Explicit owner/lead-approved cosmetic departure, 2026-10-24.
 * Existing secondary_motion.h solver is unchanged; admission/range gates are shared. Same paused clock,
 * cut/reset rules, SH4ZAM vectors. No SH4ZAM spring integrator exists: scalar Euler.
 * Five states per placement: old chest pair + hip pair + one head-driven scalar.
 * Pelvis pair: 0.8x frequency. Its WEIGHT with the AGE slider is the upper pair's, whole (2026-10-25: "keep it the same weight with the age slider"; the hips used
 * to be 50 % of the gain, 115 % of the cap and 0 / 10 % of the fore-aft and side push, so a turn moved them at 15 % of the chest): body_tuning() below is the one place
 * AGE reaches the hips and the hair, and tests/cortana_motion_age_test.c holds it to that. Head scalar: stiff, damped,
 * outward only, at most 8% of the measured 0.02881 head height (0.4% was invisible).
 */
#ifndef BODY_MOTION_H
#define BODY_MOTION_H
#include <string.h>
#include "secondary_motion.h"
#include "dce_mem.h"
#define PART_BODY_MOTION 0x2000u
#define BODY_HIP_NODE 0
#define BODY_HEAD_NODE 12
#define BODY_HIP_X (-0.014f)
#define BODY_HIP_Z 0.095f
#define BODY_HIP_FREQ 0.8f
#define BODY_HIP_GAIN 1.0f           /* times the upper pair's gain: the same weight with AGE (was 0.5, the walk peak came out a little over the upper pair's through the slower spring) */
#define BODY_HIP_LIMIT 1.0f          /* vector cap as a fraction of the upper pair's soft limit (was 1.15; 0.5 before the first boot) */
/* the hips push along the three axes by the upper pair's axis gains (fore-aft 0.55, side 0.7, vertical 1.0): they were {0, 0.10, 1.0}, a vertical bounce only */
#define BODY_HIP_AXIS_X JIG_AXIS_GAIN_X
#define BODY_HIP_AXIS_Y JIG_AXIS_GAIN_Y
#define BODY_HIP_AXIS_Z JIG_AXIS_GAIN_Z
#define BODY_HEAD_HEIGHT 0.02881f
#define BODY_HAIR_GAIN 2.0f          /* times the upper pair's gain; 0.10 stayed under the old cap */
#define BODY_HAIR_CAP (BODY_HEAD_HEIGHT * 0.08f)
#define BODY_FACE_X (-0.006f)
#define BODY_FACE_Z 0.166f
#define BODY_FACE_RADIUS 0.0094f
#define BODY_FACE_SIDE 0.005f
#define BODY_RANGE 12.0f
#define BODY_FADE_SECONDS 0.3f

/* How AGE reaches the hips and the hair: the upper pair's params (jig_age_params(age), with the viewer's scale in them when DREAMCAST MAGIC is open) in, what the
 * hip spring (body_hip_step) and the hair scalar (body_hair_step: gain, cap) take out. level.c body_prepare and tests/cortana_motion_age_test.c both call it. The hips take the
 * params unchanged; the hair's cap grows with the soft limit from nothing to BODY_HAIR_CAP at the slider's top, AGE 99 (the cap is a length: 8 % of the head height is the most the hair
 * may leave the head by). */
typedef struct { jig_params_t hip; float hair_gain, hair_cap; } body_tuning_t;
static inline body_tuning_t body_tuning(const jig_params_t *chest) {
    body_tuning_t t;
    t.hip = *chest;
    t.hip.gain *= BODY_HIP_GAIN;
    t.hip.limit *= BODY_HIP_LIMIT;
    t.hair_gain = chest->gain * BODY_HAIR_GAIN;
    const float ratio = chest->limit / JIG_L_TOP;
    t.hair_cap = BODY_HAIR_CAP * (ratio < 1.0f ? (ratio > 0.0f ? ratio : 0.0f) : 1.0f);
    return t;
}

/* Shared admission: four slots. Retiring output fades for 0.3 s before its
 * slot admits another placement; no fifth visible jiggle during handover.
 * Selection priority is nearest-first; an incoming body waits for a retiring
 * slot rather than popping an existing displacement away. Paused clock freezes. */
/* Bit classification stays valid under the game's -ffast-math. SH4ZAM has no
 * finite predicate; do not let a floating comparison optimize this check away. */
static inline int body_finite(float value) {
    uint32_t bits; dce_memcpy(&bits,&value,sizeof(bits));
    return (bits & UINT32_C(0x7f800000)) != UINT32_C(0x7f800000);
}
#define BODY_PLACEMENTS 4
struct body_admission { int key; float mix; uint32_t generation; uint8_t wanted; };
typedef struct { struct body_admission slot[BODY_PLACEMENTS]; uint32_t ms; uint8_t seeded; } body_budget_t;
static inline void body_budget_select(body_budget_t *b, const int *keys, unsigned count, uint32_t ms) {
    if (b->seeded && b->ms == ms) return;
    if (count > BODY_PLACEMENTS) count = BODY_PLACEMENTS;
    float dt = b->seeded && ms >= b->ms ? (ms - b->ms) * 0.001f : 0.0f;
    if (b->seeded && (ms < b->ms || ms - b->ms > JIG_GAP_MS)) {
        for (unsigned i = 0; i < BODY_PLACEMENTS; i++) { b->slot[i].key = 0; b->slot[i].mix = 0; }
        dt = 0;
    }
    b->seeded = 1; b->ms = ms;
    for (unsigned i = 0; i < BODY_PLACEMENTS; i++) {
        struct body_admission *slot = &b->slot[i];
        slot->wanted = 0;
        for (unsigned k = 0; k < count; k++) if (slot->key == keys[k]) slot->wanted = 1;
        slot->mix = shz_clampf(slot->mix + (slot->wanted ? dt : -dt) / BODY_FADE_SECONDS,0.0f,1.0f);
        if (!slot->wanted && slot->mix <= 0.0f) slot->key = 0;
    }
    for (unsigned k = 0; k < count; k++) {
        int found = 0;
        for (unsigned i = 0; i < BODY_PLACEMENTS; i++) found |= b->slot[i].key == keys[k];
        if (found) continue;
        for (unsigned i = 0; i < BODY_PLACEMENTS; i++) if (!b->slot[i].key) {
            b->slot[i].key = keys[k]; b->slot[i].wanted = 1;
            b->slot[i].mix = 0; b->slot[i].generation++;
            break;
        }
    }
}

/* Sparse optional per-part channel: u16 count; u16 indices[count]; u8 weights[count].
 * Bit 7 selects hair, low 7 bits weight /127. No vertex pad byte is touched.
 * Old models and malformed channels fail closed. No pointers survive model unload. */
typedef struct { const uint16_t *index; const uint8_t *weight; unsigned count; } body_weights_t;
static inline body_weights_t body_weights(const uint8_t *data, uint32_t size, const uint8_t *part, uint32_t nv) {
    body_weights_t out = {0};
    uint16_t flags; uint32_t offset;
    dce_memcpy(&flags, part + 2, 2);
    if (!(flags & PART_BODY_MOTION)) return out;
    dce_memcpy(&offset, part + 36, 4);
    if ((offset & 1u) || offset > size || size - offset < 2) return out;
    uint16_t count;
    dce_memcpy(&count, data + offset, 2);
    if (count > nv || (uint32_t)count * 3u + 2u > size - offset) return out;
    const uint16_t *index = (const uint16_t *)(data + offset + 2);
    for (unsigned k = 0; k < count; k++)
        if (index[k] >= nv || (k && index[k] <= index[k-1])) return out;
    out.index = index; out.weight = data + offset + 2 + count * 2u; out.count = count;
    return out;
}

static inline void body_hip_step(jig_state_t *s, const float anchor[3], const float rot[9], float scale, uint32_t ms, const jig_params_t *params) {
    int ok = body_finite(scale) && scale > 1e-6f;
    for (int i = 0; i < 3 && ok; i++) ok = body_finite(anchor[i]);
    for (int i = 0; i < 9 && ok; i++) ok = body_finite(rot[i]);
    if (!ok) { jig_reset(s); return; }
    const jig_params_t prm = *params;
    s->limit = prm.limit * JIG_CHEST_W;
    const float inv_s = shz_invf(scale);
    if (s->seeded) {
        if (ms == s->ms) return;   /* no time passed (paused): frozen where it is */
        if (ms < s->ms || ms - s->ms > JIG_GAP_MS) s->seeded = 0;
    }
    if (s->seeded) {   /* a cut: the anchor jumped, or the chest turned round in one update */
        const shz_vec3_t d = shz_vec3_init(anchor[0] - s->p[0], anchor[1] - s->p[1], anchor[2] - s->p[2]);
        const float height = JIG_HEIGHT * scale;
        float tr = 0.0f;
        for (int k = 0; k < 3; k++) tr += shz_vec3_dot(shz_vec3_init(rot[k*3],rot[k*3+1],rot[k*3+2]),
                                                     shz_vec3_init(s->r[k*3],s->r[k*3+1],s->r[k*3+2]));   /* trace of R * Rprev^T */
        if (shz_vec3_dot(d, d) > JIG_CUT_H * JIG_CUT_H * height * height || (tr - 1.0f) * 0.5f < JIG_CUT_COS) s->seeded = 0;
    }
    if (!s->seeded) {   /* the first sample, or a reseed: remember where she is, no push */
        jig_reset(s);
        s->limit = prm.limit * JIG_CHEST_W;
        for (int i = 0; i < 3; i++) s->p[i] = anchor[i];
        for (int i = 0; i < 9; i++) s->r[i] = rot[i];
        s->ms = ms;
        s->seeded = 1;
        return;
    }
    const float dt = (float)(ms - s->ms) * 0.001f, inv_dt = shz_invf(dt);
    const shz_vec3_t u = shz_vec3_scale(shz_vec3_init(anchor[0] - s->p[0], anchor[1] - s->p[1], anchor[2] - s->p[2]), inv_s * inv_dt);   /* model units / s */
    /* the chest's angular velocity: the skew part of R * Rprev^T (its sine times the axis), scaled up by theta / sin(theta) */
    float q[9];   /* R * Rprev^T */
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 3; j++)
            q[i * 3 + j] = shz_vec3_dot(shz_vec3_init(rot[i*3],rot[i*3+1],rot[i*3+2]),
                                            shz_vec3_init(s->r[j*3],s->r[j*3+1],s->r[j*3+2]));
    shz_vec3_t axis = shz_vec3_init(0.5f * (q[7] - q[5]), 0.5f * (q[2] - q[6]), 0.5f * (q[3] - q[1]));   /* sin(theta) * axis */
    const float sin_t = shz_sqrtf(shz_vec3_dot(axis, axis));
    const float cos_t = 0.5f * (q[0] + q[4] + q[8] - 1.0f);
    shz_vec3_t w = shz_vec3_init(0.0f, 0.0f, 0.0f);
    if (sin_t > 1e-7f) w = shz_vec3_scale(axis, shz_divf(shz_atan2f(sin_t, cos_t),sin_t) * inv_dt);
    shz_vec3_t acc = shz_vec3_init(0.0f, 0.0f, 0.0f), alpha = acc;
    if (s->have_motion) {   /* the chest's accelerations over this frame, in the chest frame */
        acc = jig_to_chest(rot, shz_vec3_scale(shz_vec3_sub(u, shz_vec3_init(s->u[0], s->u[1], s->u[2])), inv_dt));
        alpha = jig_to_chest(rot, shz_vec3_scale(shz_vec3_sub(w, shz_vec3_init(s->w[0], s->w[1], s->w[2])), inv_dt));
    }
    const shz_vec3_t wc = jig_to_chest(rot, w);
    const float gain = prm.gain, turn = prm.turn, lim = s->limit;
    static const float axis_gain[3] = { BODY_HIP_AXIS_X, BODY_HIP_AXIS_Y, BODY_HIP_AXIS_Z };
    static const float freq[2][3] = { { JIG_FREQ_LX * BODY_HIP_FREQ, JIG_FREQ_LY * BODY_HIP_FREQ, JIG_FREQ_LZ * BODY_HIP_FREQ }, { JIG_FREQ_RX * BODY_HIP_FREQ, JIG_FREQ_RY * BODY_HIP_FREQ, JIG_FREQ_RZ * BODY_HIP_FREQ } };
    static const float zeta[2] = { JIG_ZETA_L, JIG_ZETA_R };
    int n = (int)(dt / JIG_STEP_S + 0.999f);
    n = n < 1 ? 1 : n > JIG_MAX_SUBSTEPS ? JIG_MAX_SUBSTEPS : n;
    const float h = shz_divf(dt, (float)n);
    for (int b = 0; b < 2; b++) {
        const shz_vec3_t arm = shz_vec3_init(-JIG_ARM_X, b ? -JIG_ARM_Y : JIG_ARM_Y, JIG_ARM_Z);
        const shz_vec3_t a = shz_vec3_add(acc, shz_vec3_scale(shz_vec3_add(shz_vec3_cross(alpha, arm), shz_vec3_cross(wc, shz_vec3_cross(wc, arm))), turn));
        const float drive[3] = { -gain * axis_gain[0] * a.x, -gain * axis_gain[1] * a.y * (b ? -1.0f : 1.0f), -gain * axis_gain[2] * a.z };   /* the breast lags the body */
        for (int i = 0; i < 3; i++) {
            const float wn = 6.2831853f * freq[b][i], k = wn * wn, c = 2.0f * zeta[b] * wn;
            float x = s->x[b][i], v = s->v[b][i];
            for (int step = 0; step < n; step++) {   /* semi-implicit Euler */
                v += (drive[i] - k * x - c * v) * h;
                x += v * h;
            }
            if (x > JIG_BOUND * lim) { x = JIG_BOUND * lim; if (v > 0.0f) v = 0.0f; }
            if (x < -JIG_BOUND * lim) { x = -JIG_BOUND * lim; if (v < 0.0f) v = 0.0f; }
            s->x[b][i] = x;
            s->v[b][i] = v;
        }
    }
    for (int i = 0; i < 3; i++) s->p[i] = anchor[i];
    for (int i = 0; i < 9; i++) s->r[i] = rot[i];
    s->u[0] = u.x; s->u[1] = u.y; s->u[2] = u.z;
    s->w[0] = w.x; s->w[1] = w.y; s->w[2] = w.z;
    s->ms = ms;
    s->have_motion = 1;
}

/* Hard vector cap, in addition to the existing soft per-axis limit. */
static inline shz_vec3_t body_hip_offset(const jig_state_t *s, unsigned side) {
    float q[3]; jig_offset_model(s, side, q);
    shz_vec3_t v = shz_vec3_init(q[0], q[1], q[2]);
    const float d2 = shz_vec3_dot(v, v);
    if (d2 > s->limit * s->limit && d2 > 0.0f)
        v = shz_vec3_scale(v, shz_divf(s->limit, shz_sqrtf(d2)));
    return v;
}

typedef struct {
    float x, v, p[3], u[3], r[9], omega;
    uint32_t ms;
    uint8_t seeded, have_motion;
} body_hair_t;
static inline void body_hair_reset(body_hair_t *s) { dce_memset(s, 0, sizeof(*s)); }
static inline void body_hair_step(body_hair_t *s, const float p[3], const float r[9], float scale, uint32_t ms, float gain, float cap) {
    int valid = body_finite(scale) && scale > 1e-6f && body_finite(cap) && cap >= 0.0f;
    for (int k = 0; k < 3; k++) valid &= body_finite(p[k]);
    for (int k = 0; k < 9; k++) valid &= body_finite(r[k]);
    if (!valid) { body_hair_reset(s); return; }
    if (s->seeded && s->ms == ms) return;
    if (s->seeded) {
        const shz_vec3_t d = shz_vec3_sub(shz_vec3_init(p[0],p[1],p[2]), shz_vec3_init(s->p[0],s->p[1],s->p[2]));
        float trace = 0.0f;
        for (int k = 0; k < 3; k++) trace += shz_vec3_dot(shz_vec3_init(r[k*3],r[k*3+1],r[k*3+2]),
                                                        shz_vec3_init(s->r[k*3],s->r[k*3+1],s->r[k*3+2]));
        if (ms < s->ms || ms - s->ms > JIG_GAP_MS ||
            shz_vec3_dot(d,d) > JIG_CUT_H*JIG_CUT_H*JIG_HEIGHT*JIG_HEIGHT*scale*scale ||
            0.5f*(trace-1.0f) < JIG_CUT_COS) s->seeded = 0;
    }
    if (!s->seeded) {
        body_hair_reset(s); s->seeded = 1; s->ms = ms;
        dce_memcpy(s->p,p,sizeof(s->p)); dce_memcpy(s->r,r,sizeof(s->r)); return;
    }
    const float dt = (ms - s->ms) * 0.001f, invdt = shz_invf(dt);
    shz_vec3_t u = shz_vec3_scale(shz_vec3_sub(shz_vec3_init(p[0],p[1],p[2]), shz_vec3_init(s->p[0],s->p[1],s->p[2])), invdt * shz_invf(scale));
    shz_vec3_t ax = shz_vec3_init(0,0,0);
    for (int k = 0; k < 3; k++) ax = shz_vec3_add(ax, shz_vec3_cross(jig_col(s->r,k),jig_col(r,k)));
    const float omega = shz_sqrtf(shz_vec3_dot(ax,ax)) * 0.5f * invdt;
    float drive = 0.0f;
    if (s->have_motion) {
        const shz_vec3_t a = shz_vec3_scale(shz_vec3_sub(u,shz_vec3_init(s->u[0],s->u[1],s->u[2])),invdt);
        drive = gain * (shz_fabsf(shz_vec3_dot(a,jig_col(r,1))) + 0.15f*shz_fabsf(shz_vec3_dot(a,jig_col(r,2))) + shz_fabsf(omega-s->omega)*invdt*0.006f);
    }
    int n = (int)(dt / JIG_STEP_S + 0.999f);
    n = n < 1 ? 1 : n > JIG_MAX_SUBSTEPS ? JIG_MAX_SUBSTEPS : n;
    const float h = shz_divf(dt,(float)n), wn = 6.2831853f * (2.0f * JIG_FREQ_LZ);
    for (int k = 0; k < n; k++) {
        s->v += (drive - wn*wn*s->x - 2.0f*0.7f*wn*s->v)*h;
        s->x += s->v*h;
    }
    if (!body_finite(s->x) || !body_finite(s->v)) { body_hair_reset(s); return; }
    if (s->x > cap) { s->x = cap; if (s->v > 0) s->v = 0; }
    if (s->x < 0) { s->x = 0; if (s->v < 0) s->v = 0; }
    dce_memcpy(s->p,p,sizeof(s->p)); dce_memcpy(s->r,r,sizeof(s->r));
    s->u[0]=u.x; s->u[1]=u.y; s->u[2]=u.z; s->omega=omega;
    s->ms=ms; s->have_motion=1;
}
/* Soft groups (lead spec F1, fixed tuning, no setting): up to BODY_SOFT_GROUPS scalar springs per placement, one per sac
 * group of a model whose parts carry PART_BODY_SOFT. Each group's anchor is its sac node's posed origin in world space;
 * the spring is driven by that anchor's acceleration along world up (the root motion and the clip, no other physics)
 * and moves the weighted vertices along world up. Size-relative: the state is in model heights (`size`, the bind
 * z extent), so a small and a large form respond alike. 0.6x the upper pair's vertical frequency, a quarter less
 * damping, walk peak and cap 0.6x the upper pair's at its default (test pinned). Same paused clock, cut and gap rules.
 * Weight byte of a PART_BODY_SOFT part: bits 6..7 the group, bits 0..5 the weight / 63. */
#define PART_BODY_SOFT 0x1000u
#define BODY_SOFT_GROUPS 3
#define BODY_SOFT_RANGE 8.0f
#define BODY_SOFT_FREQ (0.6f * JIG_FREQ_LZ)
#define BODY_SOFT_ZETA (0.75f * JIG_ZETA_L)
#define BODY_SOFT_DEF_K 0.5463044f   /* the upper pair's gain and soft limit at slider JIG_AGE_ANCHOR (30, curve AGE 25: jig_age_params(JIG_AGE_ANCHOR)) over their AGE 30 anchor values (gain and limit share the ratio); fixed tuning, no setting: it stays on the anchor when the slider default moves (35 since 2026-11-10); body_motion_test pins it to the function */
#define BODY_SOFT_GAIN (0.33f * BODY_SOFT_DEF_K)                  /* calibrated: walk peak 0.6x the upper pair's at the anchor (body_motion_test) */
#define BODY_SOFT_CAP (0.6f * JIG_L30 * BODY_SOFT_DEF_K * JIG_CHEST_W / JIG_HEIGHT) /* model heights: 0.6x the upper pair's soft limit at the anchor */
#define BODY_SOFT_REST 0.0004f                                   /* model heights: below this the vertex pass is skipped */
typedef struct {
    float x[BODY_SOFT_GROUPS], v[BODY_SOFT_GROUPS];   /* model heights, model heights / s */
    float p[BODY_SOFT_GROUPS][3], u[BODY_SOFT_GROUPS];   /* anchor (world), its up velocity (model heights / s) */
    uint32_t ms;
    uint8_t seeded, have_motion;
} body_soft_t;
static inline void body_soft_reset(body_soft_t *s) { dce_memset(s, 0, sizeof(*s)); }
/* anchor: groups x world position; scale: the placement scale; size: the model's bind height (model units). */
static inline void body_soft_step(body_soft_t *s, const float anchor[][3], unsigned groups, float scale, float size, uint32_t ms) {
    int ok = groups <= BODY_SOFT_GROUPS && body_finite(scale) && scale > 1e-6f && body_finite(size) && size > 1e-6f;
    for (unsigned g = 0; g < groups && ok; g++) for (int i = 0; i < 3; i++) ok &= body_finite(anchor[g][i]);
    if (!ok) { body_soft_reset(s); return; }
    if (s->seeded) {
        if (ms == s->ms) return;   /* no time passed (paused): frozen where it is */
        if (ms < s->ms || ms - s->ms > JIG_GAP_MS) s->seeded = 0;
        for (unsigned g = 0; g < groups && s->seeded; g++) {   /* a cut: an anchor jumped */
            const shz_vec3_t d = shz_vec3_sub(shz_vec3_init(anchor[g][0],anchor[g][1],anchor[g][2]), shz_vec3_init(s->p[g][0],s->p[g][1],s->p[g][2]));
            if (shz_vec3_dot(d,d) > JIG_CUT_H*JIG_CUT_H*size*size*scale*scale) s->seeded = 0;
        }
    }
    if (!s->seeded) {
        body_soft_reset(s); s->seeded = 1; s->ms = ms;
        for (unsigned g = 0; g < groups; g++) dce_memcpy(s->p[g], anchor[g], sizeof(s->p[g]));
        return;
    }
    const float dt = (ms - s->ms) * 0.001f, invdt = shz_invf(dt), inv_h = shz_invf(scale * size);
    int n = (int)(dt / JIG_STEP_S + 0.999f);
    n = n < 1 ? 1 : n > JIG_MAX_SUBSTEPS ? JIG_MAX_SUBSTEPS : n;
    const float h = shz_divf(dt,(float)n), wn = 6.2831853f * BODY_SOFT_FREQ, k = wn * wn, c = 2.0f * BODY_SOFT_ZETA * wn;
    for (unsigned g = 0; g < groups; g++) {
        const float u = (anchor[g][2] - s->p[g][2]) * invdt * inv_h;   /* world up, model heights / s */
        const float drive = s->have_motion ? -BODY_SOFT_GAIN * (u - s->u[g]) * invdt : 0.0f;   /* the sac lags the body */
        float x = s->x[g], v = s->v[g];
        for (int step = 0; step < n; step++) {   /* semi-implicit Euler, as the upper pair */
            v += (drive - k * x - c * v) * h;
            x += v * h;
        }
        if (x > JIG_BOUND * BODY_SOFT_CAP) { x = JIG_BOUND * BODY_SOFT_CAP; if (v > 0.0f) v = 0.0f; }
        if (x < -JIG_BOUND * BODY_SOFT_CAP) { x = -JIG_BOUND * BODY_SOFT_CAP; if (v < 0.0f) v = 0.0f; }
        if (!body_finite(x) || !body_finite(v)) { body_soft_reset(s); return; }
        s->x[g] = x; s->v[g] = v; s->u[g] = u;
        dce_memcpy(s->p[g], anchor[g], sizeof(s->p[g]));
    }
    s->ms = ms; s->have_motion = 1;
}
/* Group g's shown offset along world up, model heights (soft limit at BODY_SOFT_CAP). */
static inline float body_soft_offset(const body_soft_t *s, unsigned g) {
    return BODY_SOFT_CAP * jig_soft(s->x[g] * (1.0f / BODY_SOFT_CAP));
}
static inline float body_soft_amount(const body_soft_t *s, unsigned groups) {
    float a = 0.0f;
    for (unsigned g = 0; g < groups; g++) a += shz_fabsf(s->x[g]) + 0.05f * shz_fabsf(s->v[g]);
    return a;
}

/* F2: a combat form's actor rolls the soft motion on (BODY_SOFT_ON_SHARE of them) or off, and a strength in
 * BODY_SOFT_STRENGTH_LO .. HI x the tuning, from a per-actor seed (the spawn row, so a reloaded save rolls the same): no
 * rand(), no state. An integer hash (lowbias32); the low 16 bits pick on / off, the high 16 the strength. */
#define BODY_SOFT_ON_SHARE 0.7f
#define BODY_SOFT_STRENGTH_LO 0.6f
#define BODY_SOFT_STRENGTH_HI 1.4f
static inline uint32_t body_soft_hash(uint32_t x) {
    x ^= x >> 16; x *= 0x7feb352dU; x ^= x >> 15; x *= 0x846ca68bU; x ^= x >> 16;
    return x;
}
static inline int body_soft_pick(uint32_t seed, float *strength) {
    const uint32_t h = body_soft_hash(seed);
    *strength = BODY_SOFT_STRENGTH_LO + (BODY_SOFT_STRENGTH_HI - BODY_SOFT_STRENGTH_LO) * (float)(h >> 16) * (1.0f / 65535.0f);
    return (float)(h & 0xFFFFu) < BODY_SOFT_ON_SHARE * 65536.0f;
}

/* Runtime guard in posed head coordinates. Roots/crown have no weights. Reject
 * hair already in the face slab/sphere, and never add a face-facing component. */
static inline float body_hair_guard(shz_vec3_t head, float side, float offset) {
    if (offset <= 0.0f || head.y * side < BODY_FACE_SIDE) return 0.0f;
    shz_vec3_t d = shz_vec3_sub(head,shz_vec3_init(BODY_FACE_X,0,BODY_FACE_Z));
    if (shz_vec3_dot(d,d) < BODY_FACE_RADIUS*BODY_FACE_RADIUS) return 0.0f;
    return shz_fminf(offset,BODY_HAIR_CAP);
}
#endif
