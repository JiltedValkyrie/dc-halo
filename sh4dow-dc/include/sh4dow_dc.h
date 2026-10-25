/* SH4DOW-DC. Soft limb-column self-shadow.
 * Copyright (c) 2026 Emerald May. See ../LICENSE.
 *
 * The Dreamcast math calls are SH4ZAM (Falco Girgis, MIT). There is no
 * separate .s file: the SH-4 instructions are the inline asm in SH4ZAM
 * (FIPR dots, FSRRA square root). Define SH4DOW_DC_NO_SH4ZAM to compile
 * the same steps with plain C.
 *
 * sh4dow_strength is inline in this header so a game can call it from its
 * own vertex loop (its own tint, its own colour packing) without a call per
 * vertex. sh4dow_shade is the same loop for float rgb triples.
 */
#ifndef SH4DOW_DC_H
#define SH4DOW_DC_H

#include <stddef.h>
#include <stdint.h>

#ifndef SH4DOW_DC_NO_SH4ZAM
#include <sh4zam/shz_sh4zam.h>
#else
#include <math.h>
#endif

#define SH4DOW_COLUMN_MAX 32
#define SH4DOW_BONE_NONE  0xFFu

#define SH4DOW_LIMB_HEAD  1u
#define SH4DOW_LIMB_NECK  2u

/* Shipped Foggy Hill numbers. Distances are in the same units as the vertices. */
#define SH4DOW_INNER   1.25f
#define SH4DOW_OUTER   1.35f
#define SH4DOW_LENGTH  1.8f
#define SH4DOW_HOLD    0.8f
#define SH4DOW_DARK    0.65f
#define SH4DOW_COLLAR  0.8f
#define SH4DOW_FADE_IN 0.1f

typedef struct {
    float position[3]; /* joint centre, same space as the vertices and the direction */
    float radius;      /* already scaled into that space. <= 0 is skipped */
    uint8_t bone;      /* first-bone id this column skips. SH4DOW_BONE_NONE skips nobody */
    uint8_t flags;     /* SH4DOW_LIMB_HEAD, SH4DOW_LIMB_NECK, or 0 */
} sh4dow_limb_t;

typedef struct {
    float inner_scale; /* core ends at inner_scale * radius */
    float outer_scale; /* shade ends at outer_scale * radius. Keep this above inner_scale */
    float length;      /* how far the column runs along the light */
    float hold;        /* fraction of length that stays at full strength */
    float dark;        /* rgb *= 1 - dark * strength. 0.65 leaves 35% at full strength */
    float collar;      /* neck radii past the neck centre where a head column starts */
    float fade_in;     /* radii along the light before the column is at full strength */
} sh4dow_params_t;

typedef struct {
    float lt, lu, lw;  /* joint on the light axis and the two side axes */
    float from;        /* extra distance along the light before the column starts */
    float t0;          /* lt + from: where the column starts on the light axis. sh4dow_prepare sorts the columns by it */
    float inner, outer, outer2, inner2, inv_feather, top;
    uint8_t bone;
} sh4dow_column_t;

typedef struct {
    float dir[3], u[3], w[3];
    float length, hold, dark;
    float hold_at;     /* hold * length: end fade is exactly 1 before this */
    float inv_fade;    /* 1 / (length - hold_at) when that span is positive */
    float first, last; /* the first column's start and the last one's end on the light axis: no column outside */
    int count;
    sh4dow_column_t column[SH4DOW_COLUMN_MAX];
} sh4dow_frame_t;

/* The three axes of a frame, loaded once before a vertex loop (sh4dow_axes) so they stay in registers. */
typedef struct {
#ifndef SH4DOW_DC_NO_SH4ZAM
    shz_vec3_t dir, u, w;
#else
    float dir[3], u[3], w[3];
#endif
} sh4dow_axes_t;

void sh4dow_params_default(sh4dow_params_t *params);

/* direction points the way the shadow falls (away from the light), in the same space as the joints.
 * It does not need to be normalized. A zero vector stores no columns.
 * A null frame returns 0. A non-finite length, scale, hold, dark, fade, collar, or direction
 * stores no columns. length must be > 0. inner_scale must be >= 0 and outer_scale must be
 * above it. hold is clamped to 0..1, dark to 0..1, and a negative fade_in to 0.
 * A limb flagged HEAD starts at the neck (collar) when a NECK limb is present, otherwise one head
 * radius along the light. Every other limb starts at its joint.
 * The columns are stored sorted by start along the light (t0).
 * Returns the number of columns stored, at most SH4DOW_COLUMN_MAX. */
int sh4dow_prepare(sh4dow_frame_t *frame, const sh4dow_params_t *params,
                   const sh4dow_limb_t *limbs, unsigned limb_count,
                   const float direction[3]);

/* After lighting. xyz and rgb are float triples with a byte stride (sizeof the vertex, or 12 when packed).
 * bone0 is the first bone of each vertex, or NULL to turn the skip off. bone_stride is the byte step
 * between bones (sizeof the vertex when the bone sits inside it).
 * Multiplies rgb by 1 - dark * strength. The darkest column wins. Does not pack a GPU color. */
void sh4dow_shade(const sh4dow_frame_t *frame,
                  const float *xyz, size_t xyz_stride,
                  const uint8_t *bone0, size_t bone_stride,
                  float *rgb, size_t rgb_stride,
                  unsigned count);

/* ---- per vertex, inline ---- */

static inline float sh4dow_smooth01(float t) {
#ifndef SH4DOW_DC_NO_SH4ZAM
    t = shz_saturatef(t);
    return t * t * shz_fmaf(t, -2.0f, 3.0f);
#else
    if (t <= 0.0f) return 0.0f;
    if (t >= 1.0f) return 1.0f;
    return t * t * (3.0f - 2.0f * t);
#endif
}

static inline sh4dow_axes_t sh4dow_axes(const sh4dow_frame_t *frame) {
    sh4dow_axes_t a;
#ifndef SH4DOW_DC_NO_SH4ZAM
    a.dir = shz_vec3_init(frame->dir[0], frame->dir[1], frame->dir[2]);
    a.u = shz_vec3_init(frame->u[0], frame->u[1], frame->u[2]);
    a.w = shz_vec3_init(frame->w[0], frame->w[1], frame->w[2]);
#else
    int k;
    for (k = 0; k < 3; k++) { a.dir[k] = frame->dir[k]; a.u[k] = frame->u[k]; a.w[k] = frame->w[k]; }
#endif
    return a;
}

/* The shadow strength 0..1 at one vertex (x, y, z) whose first bone is own (SH4DOW_BONE_NONE: no skip).
 * frame must hold at least one column (sh4dow_prepare returned > 0). The darkest column wins.
 * Two stages: the light axis first; a vertex outside first .. last is in no column and skips the side axes
 * and the column loop. Then the sorted columns, stopping at the first that starts at or past the vertex. */
static inline float sh4dow_strength(const sh4dow_frame_t *frame, const sh4dow_axes_t *axes,
                                    float x, float y, float z, unsigned own) {
    float vt, vu, vw, dark = 0.0f;
    int j;
#ifndef SH4DOW_DC_NO_SH4ZAM
    const shz_vec3_t v = shz_vec3_init(x, y, z);
    shz_vec2_t side;
    vt = shz_vec3_dot(v, axes->dir);
    if (vt <= frame->first || vt >= frame->last) return 0.0f;
    side = shz_vec3_dot2(v, axes->u, axes->w);
    vu = side.x; vw = side.y;
#else
    vt = x * axes->dir[0] + y * axes->dir[1] + z * axes->dir[2];
    if (vt <= frame->first || vt >= frame->last) return 0.0f;
    vu = x * axes->u[0] + y * axes->u[1] + z * axes->u[2];
    vw = x * axes->w[0] + y * axes->w[1] + z * axes->w[2];
#endif
    for (j = 0; j < frame->count; j++) {
        const sh4dow_column_t *col = &frame->column[j];
        const float t = vt - col->t0;
        float du, dw, perp2, core, along, fade, s;
        if (t <= 0.0f) break;   /* sorted by t0: every later column starts further along the light */
        if (t >= frame->length) continue;
        if (own == col->bone && own != SH4DOW_BONE_NONE) continue;
        du = vu - col->lu;
        dw = vw - col->lw;
        perp2 = du * du + dw * dw;
        if (perp2 >= col->outer2) continue;
        if (perp2 <= col->inner2) core = 1.0f;   /* solid core: no square root */
        else {
#ifndef SH4DOW_DC_NO_SH4ZAM
            core = 1.0f - sh4dow_smooth01((shz_sqrtf(perp2) - col->inner) * col->inv_feather);
#else
            core = 1.0f - sh4dow_smooth01((sqrtf(perp2) - col->inner) * col->inv_feather);
#endif
        }
        along = t > frame->hold_at ? 1.0f - sh4dow_smooth01((t - frame->hold_at) * frame->inv_fade) : 1.0f;   /* exactly 1 before the hold */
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
    return dark;
}

#endif
