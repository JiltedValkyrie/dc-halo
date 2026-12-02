/*
    ██████╗██████╗ ██╗████████╗████████╗███████╗██████╗
   ██╔════╝██╔══██╗██║╚══██╔══╝╚══██╔══╝██╔════╝██╔══██╗
   ██║     ██████╔╝██║   ██║      ██║   █████╗  ██████╔╝
   ██║     ██╔══██╗██║   ██║      ██║   ██╔══╝  ██╔══██╗
   ╚██████╗██║  ██║██║   ██║      ██║   ███████╗██║  ██║
    ╚═════╝╚═╝  ╚═╝╚═╝   ╚═╝      ╚═╝   ╚══════╝╚═╝  ╚═╝

   SH4DER-PVR: critter (a block cat and a block mouse: their boxes and their poses)

   sh4der_critter.h
   Copyright (c) 2026 Jilted Valkyrie
   See ../LICENSE.
   Needs: SH4ZAM

   STATIC LIGHT: not used; the poses move parts, the light is the caller's (sh4der_boxfur_light)

   RECOMMENDED (nothing here is measured on a console; wiki/limits/header-recommended.md)
   Start with: the cat and the mouse as built here (a calico cat about 0.56 m long, a brown mouse 0.2 m, both larger than life
               so they read on a 640 x 480 screen), driven by sh4der_chase_at. ADVISED, NOT RUN
   Cost:       NOT MEASURED. Counts: a pose is 15 matrices for the cat and 14 for the mouse, once a frame, a few dozen
               matrix products each
   Status:     PROTOTYPE: host tested (test/critter_test.c); NOT RUN on a console
   Do:         add the parts in the order of the SH4DER_CRITTER_* names (the pose arrays follow it); reload XMTRX after a pose
   Do not:     scale a pose (the light and the normals assume a rigid one); call a pose between XMTRX loads you still need
   See:        wiki/effects/boxfur.md (settings, human guide), README.md "The boxfur effect"
*/

/** \file    sh4der_critter.h
    \brief   Two block animals built from boxes with sh4der_boxfur.h: a calico cat (body, head, ears, four legs, a four-part
             tail, a nose and two eyes) and a brown mouse (body, head, four feet, ears, a nose, two eyes and a three-part
             tail), and a pose for each from the chase's state (sh4der_chase.h): a rigid matrix a part.

    Fur and bare parts: the cat's nose and eyes are bare (an opaque pink and dark), everything else furry. The mouse's ears and
    tail are bare and pink (a mouse's ears and tail have almost no hair), its body, head and feet furry, its nose and eyes bare.

    The rest pose: +z forward, +y up, x to the left, the feet on y = 0. The cat is 0.56 m long and 0.45 m to the top of its
    head; the mouse 0.2 m long.

    The poses use XMTRX (SH4ZAM's matrix stack); they leave it changed. Units: metres, radians.

    No allocation, no globals. SH4ZAM through sh4der_core.h and its matrix stack.
    Version and maturity: wiki/status/maturity.md
    The effect: a cat and a mouse made of boxes, ready for shell fur.
    Typical use: a pet and a toy for a room scene.
    Use it for: a client that wants animals now; one with its own animals uses sh4der_boxfur.h with its own boxes.
    \author Jilted Valkyrie
*/

#ifndef SH4DER_CRITTER_H
#define SH4DER_CRITTER_H

#include "sh4der_boxfur.h"
#include "sh4der_chase.h"

#ifdef __cplusplus
extern "C" {
#endif

/** \brief The cat's parts, in the order they are added. The first 12 are furry. */
enum {
    SH4DER_CRITTER_CAT_BODY = 0, SH4DER_CRITTER_CAT_HEAD, SH4DER_CRITTER_CAT_EAR_L, SH4DER_CRITTER_CAT_EAR_R,
    SH4DER_CRITTER_CAT_LEG_FL, SH4DER_CRITTER_CAT_LEG_FR, SH4DER_CRITTER_CAT_LEG_BL, SH4DER_CRITTER_CAT_LEG_BR,
    SH4DER_CRITTER_CAT_TAIL0, SH4DER_CRITTER_CAT_TAIL1, SH4DER_CRITTER_CAT_TAIL2, SH4DER_CRITTER_CAT_TAIL3,
    SH4DER_CRITTER_CAT_NOSE, SH4DER_CRITTER_CAT_EYE_L, SH4DER_CRITTER_CAT_EYE_R,
    SH4DER_CRITTER_CAT_PARTS
};

/** \brief The mouse's parts, in the order they are added. The first 6 are furry. */
enum {
    SH4DER_CRITTER_MOUSE_BODY = 0, SH4DER_CRITTER_MOUSE_HEAD,
    SH4DER_CRITTER_MOUSE_FOOT_FL, SH4DER_CRITTER_MOUSE_FOOT_FR, SH4DER_CRITTER_MOUSE_FOOT_BL, SH4DER_CRITTER_MOUSE_FOOT_BR,
    SH4DER_CRITTER_MOUSE_EAR_L, SH4DER_CRITTER_MOUSE_EAR_R, SH4DER_CRITTER_MOUSE_NOSE, SH4DER_CRITTER_MOUSE_EYE_L, SH4DER_CRITTER_MOUSE_EYE_R,
    SH4DER_CRITTER_MOUSE_TAIL0, SH4DER_CRITTER_MOUSE_TAIL1, SH4DER_CRITTER_MOUSE_TAIL2,
    SH4DER_CRITTER_MOUSE_PARTS
};

#define SH4DER_CRITTER_PINK 0xD9A0A0u
#define SH4DER_CRITTER_DARK 0x151515u

/** \brief hand: one box part from a half size and a centre offset in the part's space; the part's rest origin is `origin`. */
static inline int sh4der_critter_box_(sh4der_boxfur_t *a, const float lo[3], const float hi[3], const float origin[3], float cell, int furry, const sh4der_boxfur_paint_t *p) {
    return sh4der_boxfur_add(a, lo, hi, origin, cell, 1.0f, 5.0f, furry, p) >= 0;
}

/** \brief Builds the calico cat into `a` (an initialised animal). `seed` changes the coat. Returns 1, or 0 when it did not fit. */
static inline int sh4der_critter_cat_build(sh4der_boxfur_t *a, uint32_t seed) {
    const sh4der_boxfur_paint_t coat = { SH4DER_BOXFUR_CALICO, seed, 0u, 0.0f }, pink = { SH4DER_BOXFUR_FLAT, 0u, SH4DER_CRITTER_PINK, 0.0f }, dark = { SH4DER_BOXFUR_FLAT, 0u, SH4DER_CRITTER_DARK, 0.0f };
    const float c = 0.12f, big = 1.0f;
    const float body_lo[3] = { -0.11f, -0.12f, -0.28f }, body_hi[3] = { 0.11f, 0.12f, 0.28f }, body_o[3] = { 0.0f, 0.26f, 0.0f };
    const float head_lo[3] = { -0.095f, -0.09f, 0.0f }, head_hi[3] = { 0.095f, 0.09f, 0.17f }, head_o[3] = { 0.0f, 0.32f, 0.27f };
    const float ear_lo[3] = { -0.03f, 0.0f, -0.02f }, ear_hi[3] = { 0.03f, 0.06f, 0.02f };
    const float leg_lo[3] = { -0.035f, -0.16f, -0.035f }, leg_hi[3] = { 0.035f, 0.0f, 0.035f };
    const float tail_lo[3] = { -0.03f, -0.03f, -0.10f }, tail_hi[3] = { 0.03f, 0.03f, 0.0f };
    const float nose_lo[3] = { -0.02f, -0.015f, 0.0f }, nose_hi[3] = { 0.02f, 0.015f, 0.02f };
    const float eye_lo[3] = { -0.015f, -0.015f, 0.0f }, eye_hi[3] = { 0.015f, 0.015f, 0.02f };
    float o[3];
    uint32_t i;

    if (!sh4der_critter_box_(a, body_lo, body_hi, body_o, c, 1, &coat)) return 0;
    if (!sh4der_critter_box_(a, head_lo, head_hi, head_o, c, 1, &coat)) return 0;
    for (i = 0; i < 2u; i++) {                                           /* ears */
        o[0] = i ? -0.06f : 0.06f; o[1] = 0.41f; o[2] = 0.32f;
        if (!sh4der_critter_box_(a, ear_lo, ear_hi, o, c, 1, &coat)) return 0;
    }
    for (i = 0; i < 4u; i++) {                                           /* legs: FL FR BL BR */
        o[0] = (i & 1u) ? -0.075f : 0.075f; o[1] = 0.16f; o[2] = (i & 2u) ? -0.20f : 0.20f;
        if (!sh4der_critter_box_(a, leg_lo, leg_hi, o, c, 1, &coat)) return 0;
    }
    for (i = 0; i < 4u; i++) {                                           /* tail */
        o[0] = 0.0f; o[1] = 0.30f; o[2] = -0.28f - 0.10f * (float)i;
        if (!sh4der_critter_box_(a, tail_lo, tail_hi, o, c, 1, &coat)) return 0;
    }
    o[0] = 0.0f; o[1] = 0.30f; o[2] = 0.44f;
    if (!sh4der_critter_box_(a, nose_lo, nose_hi, o, big, 0, &pink)) return 0;
    for (i = 0; i < 2u; i++) {
        o[0] = i ? -0.05f : 0.05f; o[1] = 0.35f; o[2] = 0.44f;
        if (!sh4der_critter_box_(a, eye_lo, eye_hi, o, big, 0, &dark)) return 0;
    }
    return a->parts == SH4DER_CRITTER_CAT_PARTS;
}

/** \brief Builds the brown mouse into `a`. `seed` changes the patches. Returns 1, or 0 when it did not fit. */
static inline int sh4der_critter_mouse_build(sh4der_boxfur_t *a, uint32_t seed) {
    const sh4der_boxfur_paint_t coat = { SH4DER_BOXFUR_PATCHY, seed, 0x7A5230u, 0.28f }, pink = { SH4DER_BOXFUR_FLAT, 0u, SH4DER_CRITTER_PINK, 0.0f }, dark = { SH4DER_BOXFUR_FLAT, 0u, SH4DER_CRITTER_DARK, 0.0f };
    const float c = 0.08f, big = 1.0f;
    const float body_lo[3] = { -0.045f, -0.04f, -0.10f }, body_hi[3] = { 0.045f, 0.04f, 0.10f }, body_o[3] = { 0.0f, 0.055f, 0.0f };
    const float head_lo[3] = { -0.033f, -0.03f, 0.0f }, head_hi[3] = { 0.033f, 0.03f, 0.085f }, head_o[3] = { 0.0f, 0.065f, 0.09f };
    const float foot_lo[3] = { -0.014f, -0.025f, -0.016f }, foot_hi[3] = { 0.014f, 0.0f, 0.016f };
    const float ear_lo[3] = { -0.02f, 0.0f, -0.006f }, ear_hi[3] = { 0.02f, 0.04f, 0.006f };
    const float nose_lo[3] = { -0.008f, -0.008f, 0.0f }, nose_hi[3] = { 0.008f, 0.008f, 0.01f };
    const float eye_lo[3] = { -0.005f, -0.005f, -0.005f }, eye_hi[3] = { 0.005f, 0.005f, 0.005f };
    const float tail_lo[3] = { -0.006f, -0.006f, -0.06f }, tail_hi[3] = { 0.006f, 0.006f, 0.0f };
    float o[3];
    uint32_t i;

    if (!sh4der_critter_box_(a, body_lo, body_hi, body_o, c, 1, &coat)) return 0;
    if (!sh4der_critter_box_(a, head_lo, head_hi, head_o, c, 1, &coat)) return 0;
    for (i = 0; i < 4u; i++) {
        o[0] = (i & 1u) ? -0.032f : 0.032f; o[1] = 0.025f; o[2] = (i & 2u) ? -0.06f : 0.06f;
        if (!sh4der_critter_box_(a, foot_lo, foot_hi, o, c, 1, &coat)) return 0;
    }
    for (i = 0; i < 2u; i++) {
        o[0] = i ? -0.025f : 0.025f; o[1] = 0.095f; o[2] = 0.11f;
        if (!sh4der_critter_box_(a, ear_lo, ear_hi, o, big, 0, &pink)) return 0;
    }
    o[0] = 0.0f; o[1] = 0.065f; o[2] = 0.175f;
    if (!sh4der_critter_box_(a, nose_lo, nose_hi, o, big, 0, &pink)) return 0;
    for (i = 0; i < 2u; i++) {
        o[0] = i ? -0.03f : 0.03f; o[1] = 0.077f; o[2] = 0.15f;
        if (!sh4der_critter_box_(a, eye_lo, eye_hi, o, big, 0, &dark)) return 0;
    }
    for (i = 0; i < 3u; i++) {
        o[0] = 0.0f; o[1] = 0.055f; o[2] = -0.10f - 0.06f * (float)i;
        if (!sh4der_critter_box_(a, tail_lo, tail_hi, o, big, 0, &pink)) return 0;
    }
    return a->parts == SH4DER_CRITTER_MOUSE_PARTS;
}

/** \brief hand: XMTRX = parent x translate(x, y, z) x rotate_y(yaw) x rotate_x(pitch), stored. `parent` null: the identity. */
static inline void sh4der_critter_joint_(shz_mat4x4_t *out, const shz_mat4x4_t *parent, float x, float y, float z, float yaw, float pitch) {
    if (parent) shz_xmtrx_load_4x4(parent); else shz_xmtrx_init_identity();
    shz_xmtrx_translate(x, y, z);
    if (yaw != 0.0f) shz_xmtrx_rotate_y(yaw);
    if (pitch != 0.0f) shz_xmtrx_rotate_x(pitch);
    shz_xmtrx_store_4x4(out);
}

/** \brief The cat's 15 matrices (part space to world) from the chase's state. */
static inline void sh4der_critter_cat_pose(const sh4der_chase_cat_t *st, shz_mat4x4_t pose[SH4DER_CRITTER_CAT_PARTS]) {
    const float lean = 1.1f * st->crouch;                                   /* the legs splay and the body sinks by what keeps the feet down */
    float sn, cs, drop, swing;
    shz_mat4x4_t root, *B = &pose[SH4DER_CRITTER_CAT_BODY], *H = &pose[SH4DER_CRITTER_CAT_HEAD];
    uint32_t i;

    sh4der_sincos_(lean, &sn, &cs);
    drop = 0.16f * (1.0f - cs) - 0.035f * sn;                   /* the leg box's corner swings down by its half width too */
    sh4der_critter_joint_(&root, 0, st->x, st->y + 0.34f * shz_fabsf(shz_sinf(st->pitch)), st->z, st->yaw, -st->pitch);   /* a tilted body is lifted so the low end clears the floor */
    sh4der_critter_joint_(B, &root, 0.0f, 0.26f - drop, 0.0f, st->wiggle, 0.0f);
    sh4der_critter_joint_(H, B, 0.0f, 0.06f, 0.27f, st->head_yaw, st->head_pitch);
    for (i = 0; i < 2u; i++) {
        const float side = i ? -1.0f : 1.0f;

        sh4der_critter_joint_(&pose[SH4DER_CRITTER_CAT_EAR_L + i], H, 0.06f * side, 0.09f, 0.05f, 0.0f, 0.0f);
    }
    for (i = 0; i < 4u; i++) {
        const float side = (i & 1u) ? -1.0f : 1.0f, front = (i & 2u) ? -1.0f : 1.0f;     /* i: FL FR BL BR; bit 1 set is the back */
        const float ph = (i == 0u || i == 3u) ? 0.0f : SHZ_F_PI;
        const float swing_a = 0.55f * st->stride * shz_sinf(st->gait + ph);

        swing = swing_a;
        sh4der_critter_joint_(&pose[SH4DER_CRITTER_CAT_LEG_FL + i], B, 0.075f * side, -0.10f, 0.20f * front, 0.0f, (front > 0.0f ? -lean : lean) + swing);
    }
    {
        shz_mat4x4_t *T = &pose[SH4DER_CRITTER_CAT_TAIL0];
        const float up = 1.3f * st->tail_up * 0.45f, base = -0.15f + up;

        sh4der_critter_joint_(&T[0], B, 0.0f, 0.04f, -0.28f, 0.35f * shz_sinf(st->tail_phase) * 0.4f, base);
        for (i = 1; i < 4u; i++)
            sh4der_critter_joint_(&T[i], &T[i - 1u], 0.0f, 0.0f, -0.10f, 0.35f * shz_sinf(st->tail_phase - 0.8f * (float)i) * ((float)i * 0.3f + 0.4f), up * 0.7f);
    }
    sh4der_critter_joint_(&pose[SH4DER_CRITTER_CAT_NOSE], H, 0.0f, -0.02f, 0.17f, 0.0f, 0.0f);
    for (i = 0; i < 2u; i++) sh4der_critter_joint_(&pose[SH4DER_CRITTER_CAT_EYE_L + i], H, i ? -0.05f : 0.05f, 0.03f, 0.17f, 0.0f, 0.0f);
}

/** \brief The mouse's 14 matrices. */
static inline void sh4der_critter_mouse_pose(const sh4der_chase_mouse_t *st, shz_mat4x4_t pose[SH4DER_CRITTER_MOUSE_PARTS]) {
    shz_mat4x4_t root, *B = &pose[SH4DER_CRITTER_MOUSE_BODY], *H = &pose[SH4DER_CRITTER_MOUSE_HEAD];
    const float bob = 0.012f * st->run * shz_fabsf(shz_sinf(st->gait));
    uint32_t i;

    sh4der_critter_joint_(&root, 0, st->x, 0.0f, st->z, st->yaw, 0.0f);
    sh4der_critter_joint_(B, &root, 0.0f, 0.055f + bob, 0.0f, 0.0f, 0.06f * st->run * shz_sinf(st->gait));
    sh4der_critter_joint_(H, B, 0.0f, 0.01f, 0.09f, 0.0f, st->nibble);
    for (i = 0; i < 4u; i++) {
        const float side = (i & 1u) ? -1.0f : 1.0f, front = (i & 2u) ? -1.0f : 1.0f;
        const float ph = (i == 0u || i == 3u) ? 0.0f : SHZ_F_PI;

        sh4der_critter_joint_(&pose[SH4DER_CRITTER_MOUSE_FOOT_FL + i], B, 0.032f * side, -0.03f, 0.06f * front, 0.0f, 0.8f * st->run * shz_sinf(st->gait * 1.0f + ph));
    }
    for (i = 0; i < 2u; i++) {
        const float side = i ? -1.0f : 1.0f;

        sh4der_critter_joint_(&pose[SH4DER_CRITTER_MOUSE_EAR_L + i], H, 0.025f * side, 0.03f, 0.02f, 0.0f, 0.0f);
        sh4der_critter_joint_(&pose[SH4DER_CRITTER_MOUSE_EYE_L + i], H, 0.03f * side, 0.012f, 0.06f, 0.0f, 0.0f);
    }
    sh4der_critter_joint_(&pose[SH4DER_CRITTER_MOUSE_NOSE], H, 0.0f, 0.0f, 0.085f, 0.0f, 0.0f);
    {
        shz_mat4x4_t *T = &pose[SH4DER_CRITTER_MOUSE_TAIL0];
        const float sway = 0.3f + 0.4f * st->run;

        sh4der_critter_joint_(&T[0], B, 0.0f, 0.0f, -0.10f, sway * shz_sinf(st->gait * 0.5f), 0.1f);
        for (i = 1; i < 3u; i++)
            sh4der_critter_joint_(&T[i], &T[i - 1u], 0.0f, 0.0f, -0.06f, sway * shz_sinf(st->gait * 0.5f - 0.9f * (float)i), 0.05f);
    }
}

#ifdef __cplusplus
}
#endif

#endif /* SH4DER_CRITTER_H */
