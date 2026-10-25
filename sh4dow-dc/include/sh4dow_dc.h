/* SH4DOW-DC. Soft limb-column self-shadow.
 * Copyright (c) 2026 Emerald May. See ../README.md for the license.
 *
 * The Dreamcast math calls are SH4ZAM (Falco Girgis, MIT). There is no
 * separate .s file: the SH-4 instructions are the inline asm in SH4ZAM
 * (FIPR dots, FSRRA square root). Define SH4DOW_DC_NO_SH4ZAM to compile
 * the same steps with plain C.
 *
 * This folder is a package. Halo: Dreamcast Evolved still runs the copy
 * in src/level.c until that game is switched over on purpose.
 */
#ifndef SH4DOW_DC_H
#define SH4DOW_DC_H

#include <stddef.h>
#include <stdint.h>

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
    int count;
    sh4dow_column_t column[SH4DOW_COLUMN_MAX];
} sh4dow_frame_t;

void sh4dow_params_default(sh4dow_params_t *params);

/* direction points the way the shadow falls (away from the light), in the same space as the joints.
 * It does not need to be normalized. A zero vector stores no columns.
 * A null frame returns 0. A non-finite length, scale, hold, dark, fade, collar, or direction
 * stores no columns. length must be > 0. inner_scale must be >= 0 and outer_scale must be
 * above it. hold is clamped to 0..1, dark to 0..1, and a negative fade_in to 0.
 * A limb flagged HEAD starts at the neck (collar) when a NECK limb is present, otherwise one head
 * radius along the light. Every other limb starts at its joint.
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

#endif
