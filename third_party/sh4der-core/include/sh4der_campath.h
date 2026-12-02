/*
    ██████╗ █████╗ ███╗   ███╗██████╗  █████╗ ████████╗██╗  ██╗
   ██╔════╝██╔══██╗████╗ ████║██╔══██╗██╔══██╗╚══██╔══╝██║  ██║
   ██║     ███████║██╔████╔██║██████╔╝███████║   ██║   ███████║
   ██║     ██╔══██║██║╚██╔╝██║██╔═══╝ ██╔══██║   ██║   ██╔══██║
   ╚██████╗██║  ██║██║ ╚═╝ ██║██║     ██║  ██║   ██║   ██║  ██║
    ╚═════╝╚═╝  ╚═╝╚═╝     ╚═╝╚═╝     ╚═╝  ╚═╝   ╚═╝   ╚═╝  ╚═╝

   SH4DER-PVR: a camera's test walk as a pure function of the frame: a line out and back, a turn on the spot, a circle

   sh4der_campath.h
   Copyright (c) 2026 Jilted Valkyrie
   See ../LICENSE.
   Needs: SH4ZAM

   RECOMMENDED (nothing here is measured as this code; wiki/limits/header-recommended.md)
   Start with: SH4DER_CAMPATH_WALK 0.12 m a frame (3.6 m/s at 30 frames a second, the shadow demo's walk) and
               SH4DER_CAMPATH_TURN 0.0733 rad a frame (2.2 rad/s, its stick turn), the same in every stage of a test;
               SH4DER_CAMPATH_LEAD 15 frames held at a move's start before it is counted
   Cost:       NOT MEASURED. ESTIMATE: one FSCA sine and cosine pair and a few multiplies a call
   Status:     PROTOTYPE: host tested (test/campath_test.c); NOT RUN on a console
   Do:         give every stage the same moves at the same speeds, so their costs compare frame by frame; check a
               path with sh4der_campath_clear on the host before it runs
   Do not:     compare stages walked at different speeds (the cells that come into view a frame differ); count a
               move's lead frames (the pose jumps to the move's start on its first one)
   Maturity:   PROTOTYPE v0.1
*/

/** \file    sh4der_campath.h
    \brief   A camera's test walk on the ground as a pure function of the frame number: where it stands and which way it
             faces, so a test runs the same frames in every stage and can set any frame again.

    Three kinds of move, each from its own start pose (x, z on the ground, a heading):

    - LINE (SH4DER_CAMPATH_LINE): forward `len` metres at `speed` metres a frame, then back to the start the same way,
      facing the same way all along. 2 x ceil(len / speed) + 1 frames.
    - SPIN (SH4DER_CAMPATH_SPIN): a turn of `len` radians on the spot at `speed` radians a frame (2 pi: a full turn),
      `side` +1 to the right, -1 to the left. ceil(len / speed) + 1 frames.
    - CIRCLE (SH4DER_CAMPATH_CIRCLE): a walk round a circle of radius `len` at `speed` metres a frame, always facing the
      way it walks, the centre `side` +1 to the right of the start's heading, -1 to the left; one whole turn.
      ceil(2 pi len / speed) + 1 frames.

    Before the counted frames, `lead` frames hold the start pose (sh4der_campath_pose returns 0 on them): a move starts
    with a jump from where the last one ended, and a test leaves the jump and what it costs out of its numbers.

    The heading: forward is (sin yaw, -cos yaw) and right is (cos yaw, sin yaw) on (x, z); a rising yaw turns right (the
    shadow demo's convention).

    No allocation, no globals. This header needs SH4ZAM, through sh4der_core.h (the sine and cosine are FSCA's).
    Host test: test/campath_test.c, on SH4ZAM's software backend.

    Version and maturity: wiki/status/maturity.md
    The effect: none; a test's camera.
    Developed for: the shadow fade test (demo/psm, build.py --fade): the cells entering and leaving a fade ring round the
      camera change as it walks, which a still camera hides.
    Use it for: any cost test whose cost depends on where the camera is and which way it looks.

    \author Jilted Valkyrie
*/

#ifndef SH4DER_CAMPATH_H
#define SH4DER_CAMPATH_H

#include <stddef.h>
#include "sh4der_core.h"

#ifdef __cplusplus
extern "C" {
#endif

/** \name Default tuning
    @{ */
#define SH4DER_CAMPATH_WALK 0.12f      /**< \brief Metres a frame: 3.6 m/s at 30 frames a second (the shadow demo's PSM_WALK_SPEED). */
#define SH4DER_CAMPATH_TURN 0.0733f    /**< \brief Radians a frame: 2.2 rad/s at 30 frames a second (its PSM_LOOK_SPEED). */
#define SH4DER_CAMPATH_LEAD 15u        /**< \brief Frames held at a move's start before it is counted. */
/** @} */

/** \name Kinds of move
    @{ */
#define SH4DER_CAMPATH_LINE   0u       /**< \brief Forward and back again. */
#define SH4DER_CAMPATH_SPIN   1u       /**< \brief A turn on the spot. */
#define SH4DER_CAMPATH_CIRCLE 2u       /**< \brief A walk round a circle, facing the way it walks. */
/** @} */

#define SH4DER_CAMPATH_PI2 6.28318531f

/** \brief A pose on the ground. */
typedef struct sh4der_campath_pose {
    float x, z, yaw;
} sh4der_campath_pose_t;

/** \brief One move: its kind, its start and its size. */
typedef struct sh4der_campath_move {
    unsigned kind;                     /**< \brief SH4DER_CAMPATH_LINE, _SPIN or _CIRCLE. */
    float x0, z0, yaw0;                /**< \brief The start pose. */
    float len;                         /**< \brief LINE: metres out; SPIN: radians; CIRCLE: the radius in metres. */
    float speed;                       /**< \brief Metres a frame (LINE, CIRCLE) or radians a frame (SPIN); above 0. */
    int side;                          /**< \brief SPIN: +1 turns right, -1 left; CIRCLE: the centre +1 right, -1 left. */
    unsigned lead;                     /**< \brief Frames held at the start before the counted ones. */
} sh4der_campath_move_t;

/** \brief The counted frames of a move (its lead not included): 0 for a move that is not well formed (a size or a speed
    not above 0 or not a number, or an unknown kind). */
static inline unsigned sh4der_campath_body(const sh4der_campath_move_t *m) {
    float span;

    if (!m || !sh4der_finite_(m->len) || !(m->len > 0.0f) || !sh4der_finite_(m->speed) || !(m->speed > 0.0f)) return 0u;
    if (m->kind == SH4DER_CAMPATH_LINE) span = m->len;
    else if (m->kind == SH4DER_CAMPATH_SPIN) span = m->len;
    else if (m->kind == SH4DER_CAMPATH_CIRCLE) span = SH4DER_CAMPATH_PI2 * m->len;
    else return 0u;
    {
        const float q = span * sh4der_recip_pos_(m->speed);
        unsigned n = (unsigned)q;

        if ((float)n < q - 1e-4f) n++;                      /* ceil, with a little slack for the reciprocal */
        if (n == 0u) n = 1u;
        return m->kind == SH4DER_CAMPATH_LINE ? 2u * n + 1u : n + 1u;
    }
}

/** \brief Every frame of a move: its lead and its counted frames. */
static inline unsigned sh4der_campath_frames(const sh4der_campath_move_t *m) {
    const unsigned b = sh4der_campath_body(m);

    return b ? m->lead + b : 0u;
}

/** \brief The pose at frame `f` of the move (0 is its first lead frame). Returns 1 on a counted frame, 0 on a lead frame
    or past the end (the start pose, or the end pose held), and 0 with the start pose for a move that is not well formed. */
static inline int sh4der_campath_pose(const sh4der_campath_move_t *m, unsigned f, sh4der_campath_pose_t *p) {
    const unsigned body = sh4der_campath_body(m);
    unsigned i;
    int counted;

    p->x = m->x0; p->z = m->z0; p->yaw = m->yaw0;
    if (!body || f < m->lead) return 0;
    i = f - m->lead;
    counted = i < body;
    if (!counted) i = body - 1u;
    if (m->kind == SH4DER_CAMPATH_LINE) {
        const unsigned half = (body - 1u) / 2u;
        float d = m->speed * (float)(i <= half ? i : 2u * half - i), s, c;

        if (d > m->len) d = m->len;
        sh4der_sincos_(m->yaw0, &s, &c);
        p->x = m->x0 + d * s;
        p->z = m->z0 - d * c;
    } else if (m->kind == SH4DER_CAMPATH_SPIN) {
        float a = m->speed * (float)i;

        if (a > m->len) a = m->len;
        p->yaw = m->yaw0 + (m->side < 0 ? -a : a);
    } else {
        const float sd = m->side < 0 ? -1.0f : 1.0f;
        float th = m->speed * (float)i * sh4der_recip_pos_(m->len), s0, c0, s, c;

        if (th > SH4DER_CAMPATH_PI2) th = SH4DER_CAMPATH_PI2;
        sh4der_sincos_(m->yaw0, &s0, &c0);
        p->yaw = m->yaw0 + sd * th;
        sh4der_sincos_(p->yaw, &s, &c);
        /* the centre: the start plus side x radius x right(yaw0); the walker: the centre less side x radius x right(yaw) */
        p->x = m->x0 + sd * m->len * (c0 - c);
        p->z = m->z0 + sd * m->len * (s0 - s);
    }
    return counted;
}

/** \brief A host check of a move's ground: every frame's place inside the rectangle x0 .. x1, z0 .. z1 and outside each
    of the `n` circles (x, z, radius). Returns the frames that are not (0: the move is clear), or the move's frames plus
    one for a move that is not well formed. */
static inline unsigned sh4der_campath_clear(const sh4der_campath_move_t *m, float x0, float x1, float z0, float z1,
                                            const float (*circle)[3], unsigned n) {
    const unsigned frames = sh4der_campath_frames(m);
    unsigned f, k, bad = 0u;

    if (!frames) return 1u;
    for (f = 0; f < frames; f++) {
        sh4der_campath_pose_t p;
        int out;

        (void)sh4der_campath_pose(m, f, &p);
        out = !(p.x >= x0 && p.x <= x1 && p.z >= z0 && p.z <= z1);
        for (k = 0; k < n && !out; k++) {
            const float dx = p.x - circle[k][0], dz = p.z - circle[k][1];

            out = sh4der_len2_(dx, dz) < circle[k][2] * circle[k][2];
        }
        bad += out != 0;
    }
    return bad;
}

#ifdef __cplusplus
}
#endif

#endif /* SH4DER_CAMPATH_H */
