/* F-CORTANA-CHEST-LIGHT (2026-11-05, look yes 2026-11-05 on the mock: tint B, radius 1.25 wu): a soft violet omni light from inside Cortana's chest that lights the
 * surfaces near her. The Halo 2 Cortana only (no light in a match). Pure: the light, its colour and the chest point, host tested (tests/chest_light_test.c); the carrier is
 * src/level.c (chest_light_capture, chest_chunk).
 * OpenCE: her ligh `he light` (tag 488, marker `body` = node 6, bind (-0.0064, 0, 0.1348)) is radius 1.25 wu, white, flags 0 = NOT dynamic: it drives her lens flare and lights
 * nothing. DEPARTURE / ADDITION: the port makes it a dynamic omni light of the colour below. The colour is the tint maintainers picked (B), a constant: the package holds no
 * colour for it (export_dynamic_lights.py exports no `he light`; the model's sh4der_rgb is the blade group's, cyan when missing). */
#ifndef CHEST_LIGHT_H
#define CHEST_LIGHT_H

#include <stdint.h>
#include <string.h>

#include <sh4zam/shz_sh4zam.h>

#include "dynlight.h"
#include "dce_mem.h"

#define CHEST_LIGHT_RADIUS 1.25f          /* wu: OpenCE's ligh 488 radius */
#define CHEST_LIGHT_LEVEL 0.5f            /* "not too bright": the tint times this */
#define CHEST_LIGHT_BREATH_BASE 0.8f      /* the light follows her breath (cortana2_breath_of, 0 out .. 1 in): 0.8 .. 1.0, never off */
#define CHEST_LIGHT_BREATH_AMP 0.2f
#define CHEST_WORLD_BUDGET 800u           /* BSP vertices the chest light may touch a frame, at every quality preset and OBJECT LIGHTING value (counted per whole chunk) */
static const float chest_light_tint[3] = { 0.35f, 0.15f, 1.00f };   /* pick B (tint A 0.41, 0.06, 1.00 not taken) */

/* p' = a . p for an anim_mat_t's twelve floats: three columns (the images of the x, y, z axes), then the position. */
static inline void chest_light_apply(const float a[12], const float p[3], float out[3]) {
    out[0] = shz_fmaf(a[0], p[0], shz_fmaf(a[3], p[1], shz_fmaf(a[6], p[2], a[9])));
    out[1] = shz_fmaf(a[1], p[0], shz_fmaf(a[4], p[1], shz_fmaf(a[7], p[2], a[10])));
    out[2] = shz_fmaf(a[2], p[0], shz_fmaf(a[5], p[1], shz_fmaf(a[8], p[2], a[11])));
}

/* The world point of the chest core: core (the bind model space centre) through the pose of node 6 (skin: its twelve floats, NULL = not posed) and the placement. */
static inline void chest_light_point(const float place[12], const float *skin, const float core[3], float out[3]) {
    float model[3] = { core[0], core[1], core[2] };
    if (skin) chest_light_apply(skin, core, model);
    chest_light_apply(place, model, out);
}

/* The frame light: omni (fscale 0), dynamic, no specular, held-style (never the main cone of an object). breath 0..1 (out of range is clamped). */
static inline void chest_light_make(dynlight_frame_light_t *l, const float pos[3], float breath) {
    dce_memset(l, 0, sizeof(*l));
    const float k = CHEST_LIGHT_LEVEL * shz_fmaf(CHEST_LIGHT_BREATH_AMP, shz_saturatef(breath), CHEST_LIGHT_BREATH_BASE);
    for (int a = 0; a < 3; a++) {
        l->pos[a] = pos[a];
        l->colour[a] = chest_light_tint[a] * k;
    }
    l->fwd[0] = 1.0f;
    l->radius = CHEST_LIGHT_RADIUS;
    l->inv_r2 = 1.0f / (CHEST_LIGHT_RADIUS * CHEST_LIGHT_RADIUS);
    l->brightness = shz_dot6f(l->colour[0], l->colour[1], l->colour[2], 0.299f, 0.587f, 0.114f);   /* dynlight.c light_eval's luma */
    l->fscale = 0.0f;
    l->foffset = 1.0f;
    l->object = -1;
    l->gel = -1;
    l->flags = DYNLIGHT_F_DYNAMIC | DYNLIGHT_F_NO_SPECULAR | DYNLIGHT_F_PORT_HELD;
}

/* The chunk box test of level.c dyn_chunk: the light's sphere (centre pos, radius CHEST_LIGHT_RADIUS) meets the box [lo, hi]. */
static inline int chest_light_reaches(const float pos[3], const float lo[3], const float hi[3]) {
    float dd = 0.0f;
    for (int a = 0; a < 3; a++) {
        const float v = pos[a] < lo[a] ? lo[a] - pos[a] : pos[a] > hi[a] ? pos[a] - hi[a] : 0.0f;
        dd += v * v;
    }
    return dd < CHEST_LIGHT_RADIUS * CHEST_LIGHT_RADIUS;
}

/* Does the chest light touch this chunk: budget left for its vertices, not a self-illuminated material (the a10 nav wall screens of F82 and every glowing material take nothing),
 * and the light's sphere meets the chunk's box. */
static inline int chest_light_wants(uint32_t left, uint32_t vertex_count, int self_lit, const float pos[3], const float lo[3], const float hi[3]) {
    return left >= vertex_count && !self_lit && chest_light_reaches(pos, lo, hi);
}

#endif
