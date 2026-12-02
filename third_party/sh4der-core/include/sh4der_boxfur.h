/*
   ██████╗  ██████╗ ██╗  ██╗    ███████╗██╗   ██╗██████╗
   ██╔══██╗██╔═══██╗╚██╗██╔╝    ██╔════╝██║   ██║██╔══██╗
   ██████╔╝██║   ██║ ╚███╔╝     █████╗  ██║   ██║██████╔╝
   ██╔══██╗██║   ██║ ██╔██╗     ██╔══╝  ██║   ██║██╔══██╗
   ██████╔╝╚██████╔╝██╔╝ ██╗    ██║     ╚██████╔╝██║  ██║
   ╚═════╝  ╚═════╝ ╚═╝  ╚═╝    ╚═╝      ╚═════╝ ╚═╝  ╚═╝

   SH4DER-PVR: box fur (an animal built from boxes, ready for shell fur)

   sh4der_boxfur.h
   Copyright (c) 2026 Jilted Valkyrie
   See ../LICENSE.
   Needs: SH4ZAM

   STATIC LIGHT: sh4der_boxfur_light makes a part's grey from the light and the part's pose once a frame; a still light makes
   it a part a frame, not a shell a frame

   RECOMMENDED (nothing here is measured on a console; wiki/limits/header-recommended.md)
   Start with: a cell of 0.12 m on a cat-sized part and 0.08 m on a mouse-sized one, `round` 1, a hair density of 5 tiles a
               metre of the 64 x 64 texture of sh4der_fur.h. ADVISED, NOT RUN
   Cost:       NOT MEASURED. Counts: a cell is 4 vertices and 2 triangles a shell; a block cat of about 130 cells is about 520
               vertices and 260 triangles a shell. The vertex work a shell is sh4der_fur's; the transform is one
               shz_dce_pvr_project a part
   Status:     PROTOTYPE: host tested (test/boxfur_test.c); NOT RUN on a console
   Do:         add the furry parts first and the bare ones (nose, eyes, a mouse's tail) after; project each part with its own
               matrix into one array and send every cell in one sh4der_sqsend_model_batch call a shell; lower the shell count
               with sh4der_boxfur_lod as the animal comes close
   Do not:     scale a part (the normals and the puff assume a rigid pose); add a furry part after a bare one
   See:        wiki/effects/boxfur.md (settings, human guide), README.md "The boxfur effect"
*/

/** \file    sh4der_boxfur.h
    \brief   Builds a block animal's furry mesh from boxes: every face cut into small cells, every cell with its own four
             vertices and its own colour (blocky patches, the way a block cat looks), the vertex normals smoothed so the fur
             of a box stands out like a pillow's and not only from its faces, and the texture coordinates measured in
             metres so the hair is the same size on every part.

    A part is one box in its own space with a rigid pose (a matrix) the caller sets each frame. The builder makes, once at
    load, per part: the cells (4 vertices each, in strip order, the last of each four to carry the end-of-strip flag in the
    caller's record), the vertices' positions, smoothed normals, a `reach` (how far a vertex's strand goes along its normal so
    that the face itself moves out by the shell's puff and the corners a little more), texture coordinates, and one colour a
    cell from a painter (calico patches, brown patches, or flat).

    Per frame the caller: poses the parts (sh4der_critter.h does it for a cat and a mouse), makes each part's light with
    sh4der_boxfur_light (a grey a vertex), then for each shell writes the strands and colours into its 32-byte records
    (sh4der_boxfur_strands, sh4der_boxfur_argbs), projects each part's records with the matrix that is camera x gravity's
    droop x the part's pose, and sends all cells in one batch (strip length 4, indices 0 .. 4 x cells - 1: sh4der_boxfur_idx).

    The records are the caller's (shz_dce_sqsend_rec_t in the demo): the functions write x, y, z and the colour at a stride.

    Units: metres. Normals are unit length; light directions are unit, from the surface toward the lamp.

    STATIC LIGHT: the grey of a vertex depends on the light and the part's pose; with a light that never moves only the pose
    changes, so it is one 3-vector dot a part to bring the light into the part's space and one dot a vertex. See
    wiki/methods/static-lights.md.

    No allocation, no globals. SH4ZAM through sh4der_core.h and sh4der_fur.h (vectors, floor, saturate, the matrix columns are
    read as plain floats). By hand: the integer hash and the cell loop.
    Version and maturity: wiki/status/maturity.md
    The effect: a furry block animal (a cat, a mouse) from boxes.
    Typical use: pets, toys, small creatures that are small on screen; a client with its own animals calls it with its own boxes.
    Use it for: any blocky furry thing; the cost is the PVR's fill, a pass a shell.
    \author Jilted Valkyrie
    PVR terms (TA, TR/OP list, EOL, twiddled, direct render): see the PVR glossary in README.md.
*/

#ifndef SH4DER_BOXFUR_H
#define SH4DER_BOXFUR_H

#include "sh4der_core.h"
#include "sh4der_fur.h"

#ifdef __cplusplus
extern "C" {
#endif

/** \name Limits
    @{ */
#define SH4DER_BOXFUR_PARTS_MAX 24u    /**< \brief Most parts (boxes) in one animal. */
#define SH4DER_BOXFUR_CELLS_MAX 192u   /**< \brief Most cells in one animal (4 vertices each). */
#define SH4DER_BOXFUR_REACH_MAX 2.0f   /**< \brief A vertex's strand is never more than this times the puff. */
/** @} */

/** \brief How a cell gets its colour. */
enum { SH4DER_BOXFUR_FLAT = 0, SH4DER_BOXFUR_CALICO = 1, SH4DER_BOXFUR_PATCHY = 2 };

/** \brief A painter: the cell's colour from the cell's place in the animal's rest pose. */
typedef struct {
    uint32_t kind;     /**< \brief SH4DER_BOXFUR_FLAT, _CALICO or _PATCHY. */
    uint32_t seed;     /**< \brief Changes the pattern. */
    uint32_t rgb;      /**< \brief FLAT and PATCHY: the colour 0xRRGGBB. CALICO ignores it. */
    float    spread;   /**< \brief PATCHY: how far a patch's brightness strays from the colour, 0 .. 1. */
} sh4der_boxfur_paint_t;

/** \brief One vertex of a part, in the part's own space. */
typedef struct {
    float pos[3];
    float nrm[3];     /**< \brief Smoothed, unit. */
    float reach;      /**< \brief 1 .. SH4DER_BOXFUR_REACH_MAX: the strand's length in puffs. */
    float u, v;       /**< \brief Texture coordinates, in tiles. */
} sh4der_boxfur_vtx_t;

/** \brief An animal: parts, cells, vertices. Filled by sh4der_boxfur_add. About 29 KB. */
typedef struct {
    sh4der_boxfur_vtx_t v[SH4DER_BOXFUR_CELLS_MAX * 4u];
    uint32_t            rgb[SH4DER_BOXFUR_CELLS_MAX];            /**< \brief A cell's colour, 0xRRGGBB. */
    uint16_t            vert0[SH4DER_BOXFUR_PARTS_MAX + 1u];     /**< \brief Part p's vertices are vert0[p] .. vert0[p + 1] - 1. */
    uint8_t             furry[SH4DER_BOXFUR_PARTS_MAX];
    uint32_t            parts, cells, furry_cells;               /**< \brief The furry cells come first: cells 0 .. furry_cells - 1. */
} sh4der_boxfur_t;

/** \brief An empty animal. */
static inline void sh4der_boxfur_init(sh4der_boxfur_t *a) {
    uint32_t i;

    a->parts = a->cells = a->furry_cells = 0u;
    for (i = 0; i <= SH4DER_BOXFUR_PARTS_MAX; i++) a->vert0[i] = 0u;
}

/** \brief The vertex count: 4 a cell. */
static inline uint32_t sh4der_boxfur_verts(const sh4der_boxfur_t *a) { return a->cells * 4u; }

/** \brief hand: a lattice value 0 .. 1 from three integers and a seed. */
static inline float sh4der_boxfur_lattice_(int32_t x, int32_t y, int32_t z, uint32_t seed) {
    const uint32_t h = sh4der_fur_hash_((uint32_t)x * 0x9E3779B1u ^ (uint32_t)y * 0x85EBCA77u ^ (uint32_t)z * 0xC2B2AE3Du ^ seed);
    return (float)(h >> 8) * (1.0f / 16777216.0f);
}

/** \brief Smooth value noise 0 .. 1 at a point, one lattice step a metre times `freq` (trilinear on a smoothstep). */
static inline float sh4der_boxfur_noise(const float p[3], float freq, uint32_t seed) {
    const float x = p[0] * freq, y = p[1] * freq, z = p[2] * freq;
    const float fx = sh4der_floor_(x), fy = sh4der_floor_(y), fz = sh4der_floor_(z);
    const int32_t ix = (int32_t)fx, iy = (int32_t)fy, iz = (int32_t)fz;
    float tx = x - fx, ty = y - fy, tz = z - fz, c[2][2];
    int i, j;

    tx = tx * tx * (3.0f - 2.0f * tx); ty = ty * ty * (3.0f - 2.0f * ty); tz = tz * tz * (3.0f - 2.0f * tz);
    for (i = 0; i < 2; i++)
        for (j = 0; j < 2; j++)
            c[i][j] = sh4der_lerp_(sh4der_boxfur_lattice_(ix + i, iy + j, iz, seed), sh4der_boxfur_lattice_(ix + i, iy + j, iz + 1, seed), tz);
    return sh4der_lerp_(sh4der_lerp_(c[0][0], c[0][1], ty), sh4der_lerp_(c[1][0], c[1][1], ty), tx);
}

/** \brief A calico cat's colour at a point of its rest pose: three colours, white most, then orange, then black, in blobs
    about 0.3 m across. */
static inline uint32_t sh4der_boxfur_calico(const float p[3], uint32_t seed) {
    const float n = sh4der_boxfur_noise(p, 3.2f, seed);

    if (n < 0.24f) return 0x2A2522u;          /* black */
    if (n < 0.50f) return 0xD8832Au;          /* orange */
    return 0xF2EEE4u;                         /* white */
}

/** \brief `rgb` made lighter or darker by up to `spread` (0 .. 1) in patches about 0.15 m across. */
static inline uint32_t sh4der_boxfur_patchy(const float p[3], uint32_t seed, uint32_t rgb, float spread) {
    const float k = 1.0f + spread * (sh4der_boxfur_noise(p, 6.5f, seed) * 2.0f - 1.0f);
    const float r = sh4der_sat_((float)((rgb >> 16) & 0xFFu) * (1.0f / 255.0f) * k), g = sh4der_sat_((float)((rgb >> 8) & 0xFFu) * (1.0f / 255.0f) * k),
                b = sh4der_sat_((float)(rgb & 0xFFu) * (1.0f / 255.0f) * k);

    return ((uint32_t)(r * 255.0f + 0.5f) << 16) | ((uint32_t)(g * 255.0f + 0.5f) << 8) | (uint32_t)(b * 255.0f + 0.5f);
}

/** \brief A painter's colour at a point. */
static inline uint32_t sh4der_boxfur_paint(const sh4der_boxfur_paint_t *pt, const float p[3]) {
    if (pt->kind == SH4DER_BOXFUR_CALICO) return sh4der_boxfur_calico(p, pt->seed);
    if (pt->kind == SH4DER_BOXFUR_PATCHY) return sh4der_boxfur_patchy(p, pt->seed, pt->rgb, pt->spread);
    return pt->rgb;
}

/** \brief Adds a box as the next part. `lo` and `hi` are its corners in the part's own space; `origin` is where that space's
    origin sits in the animal's rest pose (only the painter reads it). Each face is cut into cells of about `cell` metres
    (at least 1 a side). `round` 0 .. 1 is how pillow-like the normals are (0: the face's own normal, 1: from the box's centre
    out). `density` is hair texture tiles a metre. Furry parts must come before bare ones: a furry part added after a bare one
    is refused. Returns the part's number, or -1 (no room, a bad box, or the order).

    For a bare part (`furry` 0) use cells of the box's own size (`cell` large): one cell a face. */
static inline int sh4der_boxfur_add(sh4der_boxfur_t *a, const float lo[3], const float hi[3], const float origin[3], float cell, float round,
                                    float density, int furry, const sh4der_boxfur_paint_t *paint) {
    float size[3], half[3], mid[3];
    uint32_t axis, side, cells = 0u, n[3];

    if (!a || !lo || !hi || !origin || !paint || !(cell > 0.0f) || a->parts >= SH4DER_BOXFUR_PARTS_MAX) return -1;
    if (furry && a->furry_cells != a->cells) return -1;
    for (axis = 0; axis < 3u; axis++) {
        size[axis] = hi[axis] - lo[axis];
        if (!(size[axis] > 0.0f)) return -1;
        half[axis] = 0.5f * size[axis];
        mid[axis] = 0.5f * (hi[axis] + lo[axis]);
        n[axis] = (uint32_t)sh4der_floor_(size[axis] / cell - 0.001f) + 1u;
    }
    for (axis = 0; axis < 3u; axis++) cells += 2u * n[(axis + 1u) % 3u] * n[(axis + 2u) % 3u];
    if (a->cells + cells > SH4DER_BOXFUR_CELLS_MAX) return -1;

    for (axis = 0; axis < 3u; axis++) {
        const uint32_t t1 = (axis + 1u) % 3u, t2 = (axis + 2u) % 3u;

        for (side = 0; side < 2u; side++) {
            const float sgn = side ? 1.0f : -1.0f;
            const float faceoff = (float)(axis * 2u + side) * 0.371f;       /* the face's tiles start at their own place */
            uint32_t i, j, c;

            for (j = 0; j < n[t2]; j++)
                for (i = 0; i < n[t1]; i++) {
                    float centre[3] = { 0.0f, 0.0f, 0.0f };
                    const uint32_t cell_no = a->cells;

                    for (c = 0; c < 4u; c++) {
                        const uint32_t ci = c & 1u, cj = c >> 1;
                        sh4der_boxfur_vtx_t *w = &a->v[cell_no * 4u + c];
                        float p[3], d[3], fn[3] = { 0.0f, 0.0f, 0.0f }, len, dot;
                        uint32_t k;

                        p[axis] = side ? hi[axis] : lo[axis];
                        p[t1] = lo[t1] + size[t1] * (float)(i + ci) / (float)n[t1];
                        p[t2] = lo[t2] + size[t2] * (float)(j + cj) / (float)n[t2];
                        fn[axis] = sgn;
                        for (k = 0; k < 3u; k++) { d[k] = (p[k] - mid[k]) / half[k]; centre[k] += 0.25f * (p[k] + origin[k]); }
                        len = sh4der_sqrt_(sh4der_len3_(d[0], d[1], d[2]));
                        if (len > 1.0e-6f) { const float inv = sh4der_recip_pos_(len); d[0] *= inv; d[1] *= inv; d[2] *= inv; }
                        else { d[0] = fn[0]; d[1] = fn[1]; d[2] = fn[2]; }
                        for (k = 0; k < 3u; k++) w->nrm[k] = sh4der_lerp_(fn[k], d[k], round);
                        len = sh4der_sqrt_(sh4der_len3_(w->nrm[0], w->nrm[1], w->nrm[2]));
                        { const float inv = sh4der_recip_pos_(len > 1.0e-6f ? len : 1.0f); w->nrm[0] *= inv; w->nrm[1] *= inv; w->nrm[2] *= inv; }
                        dot = sh4der_dot3_(w->nrm, fn);
                        w->reach = dot > 1.0f / SH4DER_BOXFUR_REACH_MAX ? sh4der_recip_pos_(dot) : SH4DER_BOXFUR_REACH_MAX;
                        for (k = 0; k < 3u; k++) w->pos[k] = p[k];
                        w->u = (p[t1] - lo[t1]) * density + faceoff;
                        w->v = (p[t2] - lo[t2]) * density + faceoff * 1.7f;
                    }
                    a->rgb[cell_no] = sh4der_boxfur_paint(paint, centre);
                    a->cells++;
                }
        }
    }
    a->parts++;
    a->vert0[a->parts] = (uint16_t)(a->cells * 4u);
    if (furry) a->furry_cells = a->cells;
    a->furry[a->parts - 1u] = (uint8_t)(furry != 0);
    return (int)a->parts - 1;
}

/** \brief The strip indices of `cells` cells: 0 .. 4 x cells - 1 (every cell is its own strip of 4). `idx` has room for 4 x cells. */
static inline void sh4der_boxfur_idx(uint16_t *idx, uint32_t cells) {
    uint32_t i;

    for (i = 0; i < cells * 4u; i++) idx[i] = (uint16_t)i;
}

/** \brief Which of a cell's four records ends the strip: the last (3). The caller's records for vertices with (index & 3) == 3
    hold the end-of-strip command, the others the plain vertex command. */
#define SH4DER_BOXFUR_EOL(index) (((index) & 3u) == 3u)

/** \brief The light in a part's space: the light direction (world, unit) through the transpose of the pose's rotation. The pose
    is rigid, so the transpose is the inverse. */
static inline void sh4der_boxfur_light_local(const shz_mat4x4_t *pose, const float light[3], float out[3]) {
    uint32_t i;

    for (i = 0; i < 3u; i++) out[i] = pose->col[i].x * light[0] + pose->col[i].y * light[1] + pose->col[i].z * light[2];
}

/** \brief The grey 0 .. 255 of vertices first .. first + count - 1, for the light in the part's space (sh4der_fur_grey). */
static inline void sh4der_boxfur_light(const sh4der_boxfur_t *a, uint32_t first, uint32_t count, const float light_local[3], float ambient, uint8_t *grey) {
    const shz_vec3_t l = shz_vec3_init(light_local[0], light_local[1], light_local[2]);
    uint32_t i;

    for (i = first; i < first + count; i++)
        grey[i] = (uint8_t)sh4der_fur_grey(l, shz_vec3_init(a->v[i].nrm[0], a->v[i].nrm[1], a->v[i].nrm[2]), ambient);
}

/** \brief Writes vertices first .. first + count - 1 on a shell: x, y, z of `out[i * stride .. + 2]` (stride in floats, 8 for a
    32-byte record whose x is the second word: pass the record's address plus one float). The strand is position + normal x
    puff x reach. */
static inline void sh4der_boxfur_strands(const sh4der_boxfur_t *a, uint32_t first, uint32_t count, float puff, float *out, uint32_t stride) {
    uint32_t i;

    for (i = first; i < first + count; i++) {
        const sh4der_boxfur_vtx_t *v = &a->v[i];
        const float k = puff * v->reach;

        out[i * stride + 0u] = v->pos[0] + v->nrm[0] * k;
        out[i * stride + 1u] = v->pos[1] + v->nrm[1] * k;
        out[i * stride + 2u] = v->pos[2] + v->nrm[2] * k;
    }
}

/** \brief Writes the colour of vertices first .. first + count - 1 on a shell (sh4der_fur_argb_rgb of the vertex's grey and its
    cell's colour) into `out[i * stride]` (stride in 32-bit words, 8 for a record; pass the record's address plus its colour word). */
static inline void sh4der_boxfur_argbs(const sh4der_boxfur_t *a, uint32_t first, uint32_t count, const sh4der_fur_shell_t *shell, const uint8_t *grey,
                                       uint32_t *out, uint32_t stride) {
    uint32_t i;

    for (i = first; i < first + count; i++) out[i * stride] = sh4der_fur_argb_rgb(shell, grey[i], a->rgb[i >> 2]);
}

/** \brief Shells to draw for an animal `dist` metres from the eye: `max_shells` at `far_d` and beyond, `min_shells` at `near_d`
    and closer, a straight line between (rounded). Close fur fills more of the screen, so fewer, longer-spaced shells keep the
    fill in check. At least 2 (the skin and one shell). */
static inline uint32_t sh4der_boxfur_lod(float dist, float near_d, float far_d, uint32_t min_shells, uint32_t max_shells) {
    const float t = far_d > near_d ? sh4der_sat_((dist - near_d) / (far_d - near_d)) : 1.0f;
    uint32_t n = (uint32_t)((float)min_shells + t * (float)(max_shells - min_shells) + 0.5f);

    if (n > max_shells) n = max_shells;
    return n < 2u ? 2u : n;
}

#ifdef __cplusplus
}
#endif

#endif /* SH4DER_BOXFUR_H */
