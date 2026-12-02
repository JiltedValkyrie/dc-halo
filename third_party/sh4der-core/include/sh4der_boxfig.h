/*
   ██████╗  ██████╗ ██╗  ██╗███████╗██╗ ██████╗
   ██╔══██╗██╔═══██╗╚██╗██╔╝██╔════╝██║██╔════╝
   ██████╔╝██║   ██║ ╚███╔╝ █████╗  ██║██║  ███╗
   ██╔══██╗██║   ██║ ██╔██╗ ██╔══╝  ██║██║   ██║
   ██████╔╝╚██████╔╝██╔╝ ██╗██║     ██║╚██████╔╝
   ╚═════╝  ╚═════╝ ╚═╝  ╚═╝╚═╝     ╚═╝ ╚═════╝

   SH4DER-PVR: boxfig (a block-built character from boxes on a skeleton)

   sh4der_boxfig.h
   Copyright (c) 2026 Jilted Valkyrie
   See ../LICENSE.
   Needs: SH4ZAM

   STATIC LIGHT: not used here; the caller lights the vertices this makes. Light and shadow them once a frame.

   RECOMMENDED (nothing here is measured on a console; wiki/limits/header-recommended.md)
   Start with: boxes of 1 to 2 divisions a side (a face grid of 4 to 9 vertices); 20 to 24 parts for a whole character
   Cost:       NOT MEASURED. ESTIMATE, a part: one matrix product to pose it; a vertex: one transform of the point and one
               of the normal. A box of 2 x 2 x 2 divisions is 54 vertices and 12 caster triangles
   Status:     PROTOTYPE: host tested (test/boxfig_test.c); NOT RUN on a console
   Do:         give every part a parent that comes before it in the list; keep the boxes' turns rigid (no scale in the
               root matrix, the normals are the box's own axes through it)
   Do not:     scale a part through the root matrix (the normals stop being unit length); ask for more than
               SH4DER_BOXFIG_PARTS_MAX parts
   See:        wiki/effects/boxfig.md (settings, human guide), README.md "The boxfig effect"
*/

/** \file    sh4der_boxfig.h
    \brief   A character built from boxes: a list of parts, each a box on a joint with a parent, posed by one rotation a
             part, then written out as vertices (a grid on every face, with its normal) and as the eight corners of each
             box for a shadow caster. Plus a two-bone reach for a leg or an arm.

    The part. `parent` is the index of an earlier part, or -1 for the root frame the caller passes in. `pivot` is the joint
    in the parent's frame (the root's: in the root matrix). `centre` is the box's middle measured from the pivot, in the
    part's own frame, `half` its half sizes. `div` is how many cells a side has along x, y and z: a face is a grid of
    (div + 1) x (div + 1) vertices, so a bigger div lets a per-vertex shadow or light show detail on the box.

    The pose. `rot` is three angles a part (radians): x, then y, then z, each about the part's own axes (so the matrix is
    parent x translate(pivot) x Rz x Ry x Rx). `sh4der_boxfig_pose` writes one 4 x 4 column-major matrix a part: the part's
    own frame, origin at its pivot.

    The vertices. Face f is 0 .. 5: axis f >> 1 is the normal's axis, f & 1 chooses the + side. Its grid runs along the next
    axis (columns) and the one after (rows), the first row at the - end. The vertices of a part are its six faces one after
    another, rows then columns. Neighbouring faces repeat the vertices on their edge, so every face keeps its own normal:
    flat faces, a hard edge. Draw a face grid row pair by row pair as a strip.

    The reach. `sh4der_boxfig_ik2` gives the two angles of a two-bone limb that puts its end at a point in a plane.

    No allocation, no globals. SH4ZAM for the matrices (XMTRX), the square root, arc cosine and arc tangent.

    Version and maturity: wiki/status/maturity.md
    The effect: a cartoon character from chunky boxes that a shadow, a light and a pose all read cleanly.
    Typical use: a skater, a robot, a toy, a hen.
    Use it for: a character with a few dozen boxes that is posed by a function of time.

    \author Jilted Valkyrie

    PVR terms (TA, TR/OP list, EOL, twiddled, direct render): see the PVR glossary in README.md.
*/

#ifndef SH4DER_BOXFIG_H
#define SH4DER_BOXFIG_H

#include <stdint.h>
#include "sh4der_core.h"

#ifdef __cplusplus
extern "C" {
#endif

/** \name Limits
    @{ */
#define SH4DER_BOXFIG_PARTS_MAX 32u    /**< \brief Most parts in one figure. */
#define SH4DER_BOXFIG_DIV_MAX   4u     /**< \brief Most cells a side of a box. */
/** @} */

/** \brief One box on a joint. */
typedef struct {
    int8_t   parent;        /**< \brief Index of an earlier part, or -1 for the root frame. */
    uint8_t  div[3];        /**< \brief Cells along the part's x, y and z, 1 .. SH4DER_BOXFIG_DIV_MAX. */
    uint32_t rgb;           /**< \brief The box's colour, 0xRRGGBB. */
    float    pivot[3];      /**< \brief The joint, in the parent's frame. */
    float    centre[3];     /**< \brief The box's middle from the pivot, in the part's frame. */
    float    half[3];       /**< \brief The box's half sizes. */
} sh4der_boxfig_part_t;

/** \brief A part's frame in the world: a 4 x 4 column-major matrix, aligned to 8 as SH4ZAM wants. */
typedef shz_mat4x4_t sh4der_boxfig_mat_t;

/** \brief The triangles of a box's eight corners (corner bit 0 is + x, bit 1 + y, bit 2 + z): twelve, two a face. */
static const uint8_t sh4der_boxfig_tri[12][3] = {
    { 0, 2, 6 }, { 0, 6, 4 },   /* - x */  { 1, 5, 7 }, { 1, 7, 3 },   /* + x */
    { 0, 4, 5 }, { 0, 5, 1 },   /* - y */  { 2, 3, 7 }, { 2, 7, 6 },   /* + y */
    { 0, 1, 3 }, { 0, 3, 2 },   /* - z */  { 4, 6, 7 }, { 4, 7, 5 },   /* + z */
};

/** \brief 1 when the part list is usable: `n` parts (1 .. SH4DER_BOXFIG_PARTS_MAX), every parent an earlier part or -1,
    every div 1 .. SH4DER_BOXFIG_DIV_MAX, every half size over 0. */
static inline int sh4der_boxfig_ok(const sh4der_boxfig_part_t *part, unsigned n) {
    unsigned i, k;

    if (!part || n < 1u || n > SH4DER_BOXFIG_PARTS_MAX) return 0;
    for (i = 0; i < n; i++) {
        if (part[i].parent < -1 || part[i].parent >= (int)i) return 0;
        for (k = 0; k < 3u; k++) {
            if (part[i].div[k] < 1u || part[i].div[k] > SH4DER_BOXFIG_DIV_MAX) return 0;
            if (!(part[i].half[k] > 0.0f) || !sh4der_finite_(part[i].pivot[k]) || !sh4der_finite_(part[i].centre[k])) return 0;
        }
    }
    return 1;
}

/** \brief The grid of face `f` of a part: `cols` x `rows` vertices. */
static inline void sh4der_boxfig_face_dims(const sh4der_boxfig_part_t *part, unsigned f, unsigned *cols, unsigned *rows) {
    const unsigned a = f >> 1, b = (a + 1u) % 3u, c = (a + 2u) % 3u;

    *cols = (unsigned)part->div[b] + 1u;
    *rows = (unsigned)part->div[c] + 1u;
}

/** \brief The vertices a part writes: its six faces' grids. */
static inline unsigned sh4der_boxfig_part_verts(const sh4der_boxfig_part_t *part) {
    unsigned f, c, r, n = 0;

    for (f = 0; f < 6u; f++) { sh4der_boxfig_face_dims(part, f, &c, &r); n += c * r; }
    return n;
}

/** \brief The vertices of the whole list. */
static inline unsigned sh4der_boxfig_count(const sh4der_boxfig_part_t *part, unsigned n) {
    unsigned i, v = 0;

    for (i = 0; i < n; i++) v += sh4der_boxfig_part_verts(&part[i]);
    return v;
}

/** \brief Pose the parts: `world[i]` becomes part i's frame. `root` is the frame of parent -1; `rot[i]` is part i's angles
    (x, y, z radians; null for no turn at all). Returns 0 and writes nothing for a bad list. Leaves XMTRX changed. */
static inline int sh4der_boxfig_pose(const sh4der_boxfig_part_t *part, unsigned n, const sh4der_boxfig_mat_t *root,
                                     const float (*rot)[3], sh4der_boxfig_mat_t *world) {
    unsigned i;

    if (!sh4der_boxfig_ok(part, n) || !root || !world) return 0;
    for (i = 0; i < n; i++) {
        shz_xmtrx_load_4x4(part[i].parent < 0 ? root : &world[part[i].parent]);
        shz_xmtrx_translate(part[i].pivot[0], part[i].pivot[1], part[i].pivot[2]);
        if (rot) {
            shz_xmtrx_rotate_z(rot[i][2]);
            shz_xmtrx_rotate_y(rot[i][1]);
            shz_xmtrx_rotate_x(rot[i][0]);
        }
        shz_xmtrx_store_4x4(&world[i]);
    }
    return 1;
}

/** \brief A point of a part's frame (x, y, z, 1) in the world. */
static inline void sh4der_boxfig_point(const sh4der_boxfig_mat_t *w, const float p[3], float out[3]) {
    const float *m = w->elem;

    out[0] = m[0] * p[0] + m[4] * p[1] + m[8]  * p[2] + m[12];
    out[1] = m[1] * p[0] + m[5] * p[1] + m[9]  * p[2] + m[13];
    out[2] = m[2] * p[0] + m[6] * p[1] + m[10] * p[2] + m[14];
}

/** \brief Axis `k` (0 x, 1 y, 2 z) of a part's frame in the world: a unit vector while the root is a rotation and a move. */
static inline void sh4der_boxfig_axis(const sh4der_boxfig_mat_t *w, unsigned k, float out[3]) {
    out[0] = w->elem[k * 4u]; out[1] = w->elem[k * 4u + 1u]; out[2] = w->elem[k * 4u + 2u];
}

/** \brief The vertices of part i: positions and unit normals in the world, `sh4der_boxfig_part_verts` of each. The faces are
    in order (see the file comment). Returns the count written. */
static inline unsigned sh4der_boxfig_emit(const sh4der_boxfig_part_t *part, const sh4der_boxfig_mat_t *w, float (*pos)[3], float (*nrm)[3]) {
    unsigned f, i, j, n = 0;

    for (f = 0; f < 6u; f++) {
        const unsigned a = f >> 1, b = (a + 1u) % 3u, c = (a + 2u) % 3u;
        const float sgn = (f & 1u) ? 1.0f : -1.0f;
        const float ib = 2.0f * sh4der_recip_pos_((float)part->div[b]), ic = 2.0f * sh4der_recip_pos_((float)part->div[c]);
        float nw[3];

        sh4der_boxfig_axis(w, a, nw);
        nw[0] *= sgn; nw[1] *= sgn; nw[2] *= sgn;
        for (j = 0; j <= part->div[c]; j++)
            for (i = 0; i <= part->div[b]; i++) {
                float p[3];

                p[a] = part->centre[a] + sgn * part->half[a];
                p[b] = part->centre[b] + part->half[b] * ((float)i * ib - 1.0f);
                p[c] = part->centre[c] + part->half[c] * ((float)j * ic - 1.0f);
                sh4der_boxfig_point(w, p, pos[n]);
                nrm[n][0] = nw[0]; nrm[n][1] = nw[1]; nrm[n][2] = nw[2];
                n++;
            }
    }
    return n;
}

/** \brief The eight corners of part i's box in the world (corner bit 0 is + x, bit 1 + y, bit 2 + z). */
static inline void sh4der_boxfig_corners(const sh4der_boxfig_part_t *part, const sh4der_boxfig_mat_t *w, float out[8][3]) {
    unsigned c;

    for (c = 0; c < 8u; c++) {
        float p[3];

        p[0] = part->centre[0] + ((c & 1u) ? part->half[0] : -part->half[0]);
        p[1] = part->centre[1] + ((c & 2u) ? part->half[1] : -part->half[1]);
        p[2] = part->centre[2] + ((c & 4u) ? part->half[2] : -part->half[2]);
        sh4der_boxfig_point(w, p, out[c]);
    }
}

/** \brief The reach of a two-bone limb in a plane with axes u and v. The first bone (length `l1`) hangs from the origin,
    the second (`l2`) from its end. A bone's direction is (sin a, -cos a) in (u, v): angle 0 is straight down (-v), a
    positive angle turns it toward +u. `a1` is the first bone's angle, `a2` the second's relative to the first (what a
    joint's rotation is). The end goes to (du, dv); a target farther than l1 + l2 is reached as far as it goes, and a
    closer one than |l1 - l2| likewise. `bend` is +1 when the middle joint swings toward +u, -1 toward -u.
    On the leg about the x axis (u = z, v = y) the joint's rotation about +x is the angle with its sign turned: -a.
    Returns 1 when the target was in reach, else 0 (the limb is then stretched or folded toward it). */
static inline int sh4der_boxfig_ik2(float l1, float l2, float du, float dv, float bend, float *a1, float *a2) {
    const float lo = shz_fabsf(l1 - l2) + 1.0e-3f, hi = l1 + l2 - 1.0e-3f;
    float d = sh4der_sqrt_(du * du + dv * dv), phi, cb, cd, beta, delta;
    int ok = 1;

    phi = shz_atan2f(du, -dv);
    if (d > hi) { d = hi; ok = 0; }
    if (d < lo) { d = lo; ok = 0; }
    cb = sh4der_div_(l1 * l1 + d * d - l2 * l2, 2.0f * l1 * d);
    cd = sh4der_div_(l2 * l2 + d * d - l1 * l1, 2.0f * l2 * d);
    beta = shz_acosf(sh4der_clamp_(cb, -1.0f, 1.0f));
    delta = shz_acosf(sh4der_clamp_(cd, -1.0f, 1.0f));
    *a1 = phi + bend * beta;
    *a2 = -bend * (beta + delta);
    return ok;
}

#ifdef __cplusplus
}
#endif

#endif /* SH4DER_BOXFIG_H */
