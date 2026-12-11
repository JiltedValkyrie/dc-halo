/* Posed node spheres for models (docs/PERF_NOTES.md "Posed node-sphere cull"): the pure part, portable (host tested by tests/model_bounds_test.c,
 * tests/test_model_bounds.py). No KOS, PVR or level.c state in here.
 *
 * What it is for. level.c draw_part transforms every vertex of a skinned model (the SH4 has no vertex shader) and only then discards a triangle whose three
 * corners share a frustum plane (the outcode test). A posed model has no usable bind-pose bound (the animated root moves), so draw_models never frustum
 * culled a cutscene actor and each off-screen crewman paid the whole vertex loop. Here every node gets a model-space sphere that contains all the vertices
 * which that node moves, built once at model load; this frame's node matrix (draw_ctx.node folds view * place * skin) carries the sphere to view space, and a
 * sphere wholly beyond one plane proves that every vertex it moves is beyond that plane. A part, or a whole placement, whose nodes share such a plane has
 * every triangle rejected by the outcode test already: skipping it changes no pixel, only the SH4 work.
 *
 * OpenCE: objects.c:3085-3086 (inside object_compute_node_matrices, which starts at 2457) puts the bounding sphere at node 0's animated matrix
 * (bounding_offset) with the tag's radius times the object scale, objects.h:532 object_get_render_bounding_sphere, structures/structure_visibility.c:725
 * structure_visibility_find_objects culls the object by that one sphere per rendered cluster, and the Xbox GPU clips the rest. OpenCE has no per node or per part test; this is exact (same pixels), so it is not a departure
 * from what is drawn. Dreamcast reason for doing it at all: the CPU transforms the vertices a GPU would clip for free.
 *
 * Contraction property (what the radius relies on). The bake has no scale channel (anim.c overlay_nodes) and rig_skin is world * rigid inverse. anim_mat_from
 * (anim.c:224) scales by 2/|q|, not 2/|q|^2, so from a quaternion that is not unit the matrix is I + |q| (R - I), which is NOT a rotation: for |q| <= 1 it
 * is a contraction (every singular value <= 1), and anim_orient_base lerps quaternions without normalising (anim.c:287), so |q| < 1 happens. skin[n] is
 * therefore a rotation or a contraction plus a translation, and view * place * skin[n] maps a model space sphere (c, r) to a set inside the view space ball
 * (node * c, |scale| r): the exact image for a rotation, a strictly smaller ellipsoid for a contraction, so the ball over-covers and the cull stays safe. A
 * path that made |q| > 1 would break this (the ellipsoid would poke out); none exists today (mouth_aperture is clamped to 1, cinematic.c:533, other overlays use
 * scale 1.0), and tests/model_bounds_test.c covers contractions (rows scaled 0.7..1.0). A negative placement scale (hs object_set_scale reaches p->scale
 * unvalidated) mirrors the model: only |scale| widens the ball. The view matrix is orthonormal except under camera shake (level.c set_camera builds the axes by
 * first order rotation of fractions of a degree and renormalises: singular values off by about yaw * pitch / 2 < 1e-4); MODEL_BOUNDS_REL (0.1%) covers up
 * to about 2.6 degrees of shake in both angles, beyond that a sliver of a few pixels at a screen edge could be lost. A two node blended vertex is a point
 * between its two node images, and both balls contain it (it is a member of both), so a half space that holds both balls holds the vertex. */
#ifndef MODEL_BOUNDS_H
#define MODEL_BOUNDS_H
#include <stdint.h>
#include <string.h>
#include <sh4zam/shz_sh4zam.h>
#include "dce_mem.h"

#define MODEL_BOUNDS_MAX_NODES 64     /* = ANIM_MAX_NODES: a part's node set is one 64 bit mask */
#define MODEL_BOUNDS_EPS 0.005f       /* wu added to every view space radius: float rounding of the vertex transform and of the sphere centre (|error| < 1e-4 at 100 wu) */
#define MODEL_BOUNDS_EPS_MAG 4e-6f    /* and per wu of magnitude: eps grows by this times (|z| (1 + k) + |x| + |y|). One float ulp is 6e-8 of the number it rounds, the side plane
                                       * terms k z reach 16000 at the cinematic far plane of 8192 (one ulp 2e-3), and the SH4 FIPR rounds coarser than IEEE: 4e-6 is about 65 ulps */
#define MODEL_BOUNDS_REL 1.001f       /* the view space radius is also widened by this factor: camera shake leaves the view matrix slightly non orthonormal (see above) */
#define MODEL_BOUNDS_BLEND 0.999f     /* a vertex is a two node blend when its weight is below this (level.c part_vertices, the same constant) */

/* The six frustum planes in draw_part's outcode_k order: bit 0 near, 1 far, 2 left, 3 right, 4 bottom, 5 top. */
#define MB_NEAR 1u
#define MB_FAR 2u
#define MB_PLANES 63u

/* Per frame frustum numbers: kx, ky the side slopes (frustum_x, frustum_y), nx, ny their plane normal lengths sqrt(1 + k^2), nz the near plane, fz the far, km
 * the larger slope (for the magnitude term of the radius guard). */
typedef struct { float kx, ky, nx, ny, nz, fz, km; } mb_frustum_t;

static inline mb_frustum_t mb_frustum(float kx, float ky, float nz, float fz) {
    mb_frustum_t f = { kx, ky, shz_sqrtf(1.0f + kx * kx), shz_sqrtf(1.0f + ky * ky), nz, fz, kx > ky ? kx : ky };
    return f;
}

/* The planes (outcode_k bits) a view space sphere is wholly beyond: every point of the ball has that outcode bit set. (x, y, z) is the centre, r already
 * carries MODEL_BOUNDS_REL and the guard (mb_nodes_classify). The side planes are x + kx z < 0 (left), kx z - x < 0 (right), and the same with y; the ball's largest value of such a linear form is
 * its centre value plus r times the normal's length. */
static inline unsigned mb_sphere_out(const mb_frustum_t *f, float x, float y, float z, float r) {
    const float rx = r * f->nx, ry = r * f->ny, ax = f->kx * z, ay = f->ky * z;
    return (unsigned)((z + r < f->nz) | ((z - r > f->fz) << 1) | ((x + ax + rx < 0.0f) << 2) | ((ax - x + rx < 0.0f) << 3) |
                      ((y + ay + ry < 0.0f) << 4) | ((ay - y + ry < 0.0f) << 5));
}

/* True when the ball is inside all six planes with room to spare, so no vertex in it has any outcode bit, the guard band bit included (inside the frustum
 * on the near side of z is inside the wider guard band). The "fully inside" fast path (skip outcode and guard test per vertex) would apply; level.c only counts it. */
static inline int mb_sphere_in(const mb_frustum_t *f, float x, float y, float z, float r) {
    const float rx = r * f->nx, ry = r * f->ny, ax = f->kx * z, ay = f->ky * z;
    return z - r >= f->nz && z + r <= f->fz && x + ax >= rx && ax - x >= rx && y + ay >= ry && ay - y >= ry;
}

/* Load time. Per node a model space sphere over the vertices the node moves: those with it as node 0, and those it blends in as node 1 (weight below
 * MODEL_BOUNDS_BLEND and node 1 != node 0, node indices clamped as part_vertices does). The centre is the middle of their bounding box, the radius the
 * farthest vertex from it. Per part the 64 bit set of the nodes its vertices touch (node 0 of each, plus node 1 of the blended ones).
 *   vertices: the DCMD vertex array, 24 bytes each (floats 0..2 position, byte 20 node 0, byte 21 node 1, uint16 at 22 the weight)
 *   parts:    the DCMD part table, 40 bytes each (uint32 first vertex at 4, count at 8)
 * centre[3 * nodes] and radius[nodes] are filled (radius -1: no vertex uses the node); part_nodes[nparts]. Returns the union of all part sets, 0 when the
 * model cannot be bounded (more nodes than a mask holds): the caller then never culls it. */
static inline uint64_t model_bounds_build(const uint8_t *vertices, uint32_t vcount, const uint8_t *parts, unsigned nparts, unsigned nodes,
                                          float *centre, float *radius, uint64_t *part_nodes) {
    if (!nodes || nodes > MODEL_BOUNDS_MAX_NODES) return 0;
    float lo[MODEL_BOUNDS_MAX_NODES][3], hi[MODEL_BOUNDS_MAX_NODES][3];
    for (unsigned n = 0; n < nodes; n++) {
        for (int k = 0; k < 3; k++) { lo[n][k] = 1e30f; hi[n][k] = -1e30f; }
        radius[n] = -1.0f;
        centre[n * 3 + 0] = centre[n * 3 + 1] = centre[n * 3 + 2] = 0.0f;
    }
    uint64_t all = 0;
    for (int pass = 0; pass < 2; pass++) {   /* pass 0: boxes and part sets, pass 1: radii about the box centres */
        for (unsigned p = 0; p < nparts; p++) {
            uint32_t first, count;
            dce_memcpy(&first, parts + p * 40 + 4, 4);
            dce_memcpy(&count, parts + p * 40 + 8, 4);
            uint64_t set = 0;
            if (first > vcount || count > vcount - first) { part_nodes[p] = 0; continue; }   /* a part that is not inside the array is never culled */
            for (uint32_t i = first; i < first + count; i++) {
                const uint8_t *vb = vertices + (size_t)i * 24;
                float v[3];
                uint16_t wq;
                dce_memcpy(v, vb, 12);
                dce_memcpy(&wq, vb + 22, 2);
                unsigned n0 = vb[20], n1 = vb[21];
                if (n0 >= nodes) n0 = 0;
                if (n1 >= nodes) n1 = n0;
                const float w = wq * (1.0f / 32767.0f);
                const int blended = w < MODEL_BOUNDS_BLEND && n1 != n0;
                const unsigned member[2] = { n0, n1 };
                for (int s = 0; s < 1 + blended; s++) {
                    const unsigned n = member[s];
                    set |= 1ull << n;
                    if (pass == 0) {
                        for (int k = 0; k < 3; k++) { if (v[k] < lo[n][k]) lo[n][k] = v[k]; if (v[k] > hi[n][k]) hi[n][k] = v[k]; }
                    } else {
                        const float dx = v[0] - centre[n * 3], dy = v[1] - centre[n * 3 + 1], dz = v[2] - centre[n * 3 + 2];
                        const float d = shz_sqrtf(shz_mag_sqr3f(dx, dy, dz));
                        if (d > radius[n]) radius[n] = d;
                    }
                }
            }
            if (pass == 0) { part_nodes[p] = set; all |= set; }
        }
        if (pass == 0)
            for (unsigned n = 0; n < nodes; n++)
                if (lo[n][0] <= hi[n][0]) {
                    for (int k = 0; k < 3; k++) centre[n * 3 + k] = 0.5f * (lo[n][k] + hi[n][k]);
                    radius[n] = 0.0f;   /* used: the second pass raises it (a single vertex stays 0) */
                }
    }
    return all;
}

/* This frame, per node of one placement: the plane bits its sphere is beyond (out[n]); rows is draw_ctx.row (the node matrix by rows: x y z translation),
 * scale the placement's uniform scale (already inside the matrices, so only its magnitude widens the radius: a negative scale mirrors the model, it does not
 * shrink it). The view radius is radius * |scale| * MODEL_BOUNDS_REL + MODEL_BOUNDS_EPS + MODEL_BOUNDS_EPS_MAG * (|z| (1 + k) + |x| + |y|). Only the nodes in
 * `used` are looked at. want_inside: also return whether every one of them is wholly inside the view (mb_sphere_in; level.c uses this to skip a proven-zero
 * skinned-vertex outcode). SH4ZAM: the sphere centre is shz_vec4_dot per axis. */
static inline int mb_nodes_classify(const mb_frustum_t *f, const float *centre, const float *radius, uint64_t used, unsigned nodes, float scale,
                                    const shz_vec4_t (*rows)[3], uint8_t *out, int want_inside) {
    int inside = want_inside;
    const float wide = shz_fabsf(scale) * MODEL_BOUNDS_REL, mag = 1.0f + f->km;
    for (unsigned n = 0; n < nodes; n++) {
        if (!((used >> n) & 1)) continue;
        const shz_vec4_t c = shz_vec4_init(centre[n * 3], centre[n * 3 + 1], centre[n * 3 + 2], 1.0f);
        const float x = shz_vec4_dot(rows[n][0], c), y = shz_vec4_dot(rows[n][1], c), z = shz_vec4_dot(rows[n][2], c);
        const float r = radius[n] * wide + MODEL_BOUNDS_EPS + MODEL_BOUNDS_EPS_MAG * (shz_fabsf(z) * mag + shz_fabsf(x) + shz_fabsf(y));
        out[n] = (uint8_t)mb_sphere_out(f, x, y, z, r);
        if (want_inside) inside &= mb_sphere_in(f, x, y, z, r);
    }
    return inside;
}

/* Index of the lowest set bit of a non zero 32 bit word by the de Bruijn multiply: no libgcc __ctzdi2 call (the SH4 has no count trailing zeros). */
static inline unsigned mb_ctz32(uint32_t v) {
    static const uint8_t table[32] = { 0, 1, 28, 2, 29, 14, 24, 3, 30, 22, 20, 15, 25, 17, 4, 8, 31, 27, 13, 23, 21, 19, 16, 7, 26, 12, 18, 6, 11, 5, 10, 9 };
    return table[((v & (0u - v)) * 0x077CB531u) >> 27];
}

/* The planes every node of `set` is beyond: AND of out[] over the set. 0 for an empty set (nothing proves a part outside). */
static inline unsigned mb_set_out(const uint8_t *out, uint64_t set) {
    unsigned bits = set ? MB_PLANES : 0;
    uint32_t half = (uint32_t)set;
    while (half && bits) {
        bits &= out[mb_ctz32(half)];
        half &= half - 1;
    }
    half = (uint32_t)(set >> 32);
    while (half && bits) {
        bits &= out[32 + mb_ctz32(half)];
        half &= half - 1;
    }
    return bits;
}
#endif
