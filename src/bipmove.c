/* OpenCE biped movement, portable C. See bipmove.h for the map of OpenCE functions and what is and is not modelled.
 *
 * Fidelity rules: every function below is a line by line port of the OpenCE function named in its comment (file:line of the original).
 * Changes forced by the Dreamcast, each marked "DC:" where it happens:
 *   - RAM: OpenCE reads the raw sbsp collision tables (leaves, bsp2d references and nodes, surfaces, edges, vertices: 2-4 MB a BSP). Here the
 *     .dcm (bit packed, 3-490 KB) is read in place and decoded in 8 entry blocks into small direct mapped caches. The set of surfaces, feature
 *     edges and vertices a query returns is the same (tools/assets/collision_features.py proves it on all 68 BSPs; only the discovery order of a
 *     surface that lies in several bsp2d cells of one reference can differ, which reorders equal-t ties between prisms of one plane).
 *   - The 256 entry cap of OpenCE's add_feature counts every ring edge a sphere touches. The .dcm names only feature edges, so the unordered vertex
 *     pair of each touched edge is kept in a 1 KB list to count the others too; which edges survive a saturated query is then OpenCE's.
 *   - Float: SH4ZAM's sqrt / reciprocal are FSRRA based (about 2^-21 relative error), OpenCE's are x87 fsqrt / fdiv; FIPR sums in another order
 *     than the x87 expressions. Results agree to about 1e-6 (tests/test_bipmove.py compares against an independent port at 1e-4).
 *   - 32 bit floats everywhere (the x87 build uses 80 bit intermediates).
 * Math: SH4ZAM first (shz_vec3_dot / cross / magnitude_sqr / shz_vec2_cross, shz_sqrtf, shz_invf, shz_divf). Hand written because SH4ZAM
 * has no equivalent: the 3D plane intersections (line_from_planes3d, point_from_planes3d: a handful of crosses, built from shz_vec3_cross),
 * the axis projection of points (global_projection3d_mappings: index shuffles, no arithmetic), the bit stream reader, fast_vector_intersects_sphere
 * (a quadratic test with early outs, written with shz dots).
 */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "dce_mem.h"
#if defined(__SH4__) || defined(_arch_dreamcast)
#include <malloc.h>
#define BM_ALLOC(n) memalign(32, (n))
#else
#define BM_ALLOC(n) malloc(n)
#endif
#include <sh4zam/shz_sh4zam.h>
#include "bipmove.h"
#include "dev_overlays.h"   /* DEV_OVERLAYS: bipmove_decode_bench (the Mover page's row) is in a PARITYTEST / dev image only */
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-variable"   /* ksma_prefetch_gather: its index product is unused where SHZ_PREFETCH is empty (the host; lord-sh4zam is told) */
#include "../third_party/SH4DER-PVR/third_party/kosmaths/include/ksma_gather.h"   /* ksma_unpack3_gather / ksma_copy3_gather: q_test_surface's vertex reads. By path from src/, not -I: about 35 host harnesses build this file with their own flags */
#include "../third_party/SH4DER-PVR/third_party/kosmaths/include/ksma_bsp.h"      /* ksma_bsp_descend_single: FIPR single-sided BSP descent for AI-only fast collision (F-AI-FAST-COLL) */
#pragma GCC diagnostic pop

static float gravity_scale = 1.0f;   /* see bipmove.h */
void bipmove_set_gravity_scale(float scale) { gravity_scale = scale > 0.0f && scale < 16.0f ? scale : 1.0f; }
float bipmove_gravity_scale(void) { return gravity_scale; }
#include "discio_route.h"   /* last: this file's fopen / fread read the disc through discio (docs/archive/campaign/DISC_LOAD_PLAN.md D1) */

#define NONE32 0xFFFFFFFFu
#define LEAF_BIT 0x80000000u
#define REAL_EPSILON 0.0001f                 /* math/real_math.h:17 _real_epsilon */
#define MAX_TRAVERSAL_DEPTH 128              /* physics/bsp3d.h:25 MAXIMUM_BSP3D_TRAVERSAL_DEPTH */
#define PRISM_POINTS 8                       /* MAXIMUM_POINTS_PER_COLLISION_PRISM */
#define MAXF BIPMOVE_MAX_FEATURES
#define QUERY_MARGIN 0.0625f                 /* collisions.c:908 radius += 0.0625f */

bipmove_stats_t bipmove_stats;
int bipmove_surface_reject = 1;
int bipmove_gather = 1;
void bipmove_set_surface_reject(int on) { bipmove_surface_reject = on != 0; }
#ifndef BM_REJECT_MASK
#define BM_REJECT_MASK 0xFu   /* the box faces tested: 0xF = xy only (the default: the same rejects as all six on the a50 / a30_a replays, 4 compares a vertex instead of 6), 0x3F adds z */
#endif
uint64_t (*bipmove_clock)(void);
bipmove_type_stat_t bipmove_type_stats[BIPMOVE_TYPE_ROWS];
unsigned bipmove_type_stats_n;
#ifndef BIPMOVE_NO_STATS
#define BM_STAT(x) (bipmove_stats.x++)
#define BM_ADD(x, n) (bipmove_stats.x += (n))
#else
#define BM_STAT(x) ((void)0)
#define BM_ADD(x, n) ((void)(n))
#endif
#ifndef BIPMOVE_GATHER
#define BIPMOVE_GATHER 1   /* 1: q_test_surface gathers a surface's vertices with KOSMOS Maths (src/bipmove.c, bipmove_gather); 0: the byte reader only, no gather code (the rollback) */
#endif
/* Phase timing for the Mover page (level.c), off unless bipmove_clock is set. */
#define BM_T0() (bipmove_clock ? (bipmove_stats.clock_reads++, bipmove_clock()) : (uint64_t)0)
#define BM_TADD(field, t0) do { if (bipmove_clock) { bipmove_stats.clock_reads++; bipmove_stats.field += (unsigned long)(bipmove_clock() - (t0)); } } while (0)

static int scratch_acquire(void);
static void scratch_release(void);
const bipmove_plane_t bipmove_depths_of_hell = { { 0.0f, 0.0f, 1.0f }, -256.0f };

/* F-AI-FAST-COLL: AI-only fast descent state (NULL / 0 for player, MP, and default OFF -> exact scalar path). */
#define AI_ENTRY_MARGIN 0.15f
static const bipmove_bsp_t *g_fast_bsp;
static int g_fast_kernel;
static bipmove_entry_t *g_fast_entry;
static uint32_t g_probe_root;
static float g_probe_anchor[3], g_probe_clear;

void bipmove_set_ai_fast(const bipmove_bsp_t *b, int fast_kernel, bipmove_entry_t *entry,
                         uint32_t probe_root, const float probe_anchor[3], float probe_clear) {
    g_fast_bsp = b;
    g_fast_kernel = fast_kernel != 0;
    g_fast_entry = entry;
    g_probe_root = probe_root;
    if (probe_anchor) {
        g_probe_anchor[0] = probe_anchor[0]; g_probe_anchor[1] = probe_anchor[1]; g_probe_anchor[2] = probe_anchor[2];
    }
    g_probe_clear = probe_clear;
}

uint32_t bipmove_prefix_sphere(const bipmove_bsp_t *b, const float center[3], float radius, float *out_clear) {
    uint32_t ni = 0;
    int depth = 0;
    float min_c = 1.0e30f;
    while (!(ni & LEAF_BIT)) {
        if (ni >= b->node_count || depth++ >= MAX_TRAVERSAL_DEPTH) break;
        BM_STAT(node_visits);
        const uint32_t *nd = b->nodes + 3 * (size_t)ni;
        if (nd[0] >= b->plane_count) break;
        const float *pl = b->planes + 4 * (size_t)nd[0];
        float dist = shz_vec4_dot(shz_vec4_init(pl[0], pl[1], pl[2], pl[3]), shz_vec4_init(center[0], center[1], center[2], -1.0f));
        float eps = 0.001f + 2.0e-5f * (shz_fabsf(center[0]) + shz_fabsf(center[1]) + shz_fabsf(center[2]) + shz_fabsf(pl[3]));
        float ad = shz_fabsf(dist);
        if (ad < radius + eps) break;
        if (ad - eps < min_c) min_c = ad - eps;
        ni = nd[1 + (dist >= 0.0f)];
    }
    if (out_clear) *out_clear = min_c;
    return ni;
}

/* ======================================================================================================================================== */
/* small math on float[3] (SH4ZAM underneath)                                                                                               */

static inline shz_vec3_t V3(const float *a) { return shz_vec3_init(a[0], a[1], a[2]); }
static inline void put3(float *o, shz_vec3_t v) { o[0] = v.x; o[1] = v.y; o[2] = v.z; }
static inline shz_vec2_t V2(const float *a) { return shz_vec2_init(a[0], a[1]); }
static inline void put2(float *o, shz_vec2_t v) { o[0] = v.x; o[1] = v.y; }
/* m (i forward, j left) turned by the 2D facing f, OpenCE's term order: i = m0 f0 - f1 m1, j = m1 f0 + m0 f1 */
static inline float turn_i(const float *m, const float *f) { return shz_vec2_cross(V2(m), shz_vec2_init(f[1], f[0])); }
static inline float turn_j(const float *m, const float *f) { return shz_vec2_dot(shz_vec2_init(m[1], m[0]), V2(f)); }
static inline float dot3(const float *a, const float *b) { return shz_vec3_dot(V3(a), V3(b)); }
static inline float mag2(const float *a) { return shz_vec3_magnitude_sqr(V3(a)); }
static inline void cross3(const float *a, const float *b, float *o) { put3(o, shz_vec3_cross(V3(a), V3(b))); }
static inline void sub3(const float *a, const float *b, float *o) { put3(o, shz_vec3_sub(V3(a), V3(b))); }
static inline void copy3(float *o, const float *a) { o[0] = a[0]; o[1] = a[1]; o[2] = a[2]; }
/* point + vector * t (COLLISION_POINT_FROM_LINE3D / point_from_line3d) */
static inline void line3(const float *p, const float *v, float t, float *o) { put3(o, shz_vec3_add(shz_vec3_scale(V3(v), t), V3(p))); }
static inline float plane_dist(const bipmove_plane_t *pl, const float *p) { return dot3(p, pl->n) - pl->d; }   /* plane3d_distance_to_point */

/* real_math.h:1325 normalize3d: leaves the vector alone and returns 0 when its length is below _real_epsilon */
static float normalize3(float *v) {
    float m = shz_sqrtf(mag2(v));
    if (!(REAL_EPSILON > shz_fabsf(m))) {
        put3(v, shz_vec3_scale(V3(v), shz_invf(m)));
    } else {
        m = 0.0f;
    }
    return m;
}

/* global_projection3d_mappings[axis][sign] (math/real_math.c:56) */
static const uint8_t PM[3][2][2] = { { { 2, 1 }, { 1, 2 } }, { { 0, 2 }, { 2, 0 } }, { { 1, 0 }, { 0, 1 } } };
static inline int proj_axis(const float *n) {   /* real_math.h:1152 projection_from_vector3d */
    float i = shz_fabsf(n[0]), j = shz_fabsf(n[1]), k = shz_fabsf(n[2]);
    return (k >= j && k >= i) ? 2 : (j >= i ? 1 : 0);
}
static inline void project(const float *p3, int axis, int sign, float *p2) { p2[0] = p3[PM[axis][sign][0]]; p2[1] = p3[PM[axis][sign][1]]; }

/* real_math.c:408 fast_vector_intersects_sphere */
static int vector_hits_sphere(const float *point, const float *vec, const float *center, float radius) {
    float p[3];
    sub3(point, center, p);
    float c = mag2(p) - radius * radius;
    if (c < 0.0f)
        return 1;
    float b = dot3(vec, p);
    if (b >= 0.0f)
        return 0;
    float a = mag2(vec);
    float disc = b * b - a * c;
    if (disc <= 0.0f)
        return 0;
    float neg_a_minus_b = -a - b;
    if (neg_a_minus_b < 0.0f)
        return 1;
    return neg_a_minus_b * neg_a_minus_b < disc;
}

/* ======================================================================================================================================== */
/* .dcm reading                                                                                                                             */

typedef struct { const uint8_t *d; uint32_t pos; } br_t;

static inline uint32_t br_get(br_t *r, unsigned n) {   /* LSB first, n <= 24 */
    if (!n)
        return 0;
    const uint8_t *p = r->d + (r->pos >> 3);
    unsigned sh = r->pos & 7, nb = (sh + n + 7) >> 3;
    uint32_t v = p[0];
    if (nb > 1) v |= (uint32_t)p[1] << 8;
    if (nb > 2) v |= (uint32_t)p[2] << 16;
    if (nb > 3) v |= (uint32_t)p[3] << 24;
    r->pos += n;
    return (v >> sh) & ((1u << n) - 1u);
}

static inline uint32_t br_eg(br_t *r, unsigned k) {   /* Exp-Golomb order k: q ones, a zero, then q + k bits (collision_features.py BitReader.eg) */
    unsigned q = 0;
    while (br_get(r, 1) && q < 20)
        q++;
    unsigned nb = q + k;
    return ((1u << nb) | br_get(r, nb)) - (1u << k);
}

static inline uint32_t rd32(const uint8_t *p) { uint32_t v; dce_memcpy(&v, p, 4); return v; }

#define DCM_HEADER_WORDS 31
enum { H_VERSION, H_DCC_NODES, H_DCC_PLANES, H_LEAVES, H_SURFACES, H_VERTICES, H_FILE_SIZE, H_VMODE, H_NX, H_NY, H_NZ, H_BITS, H_OFF_AXIS,
       H_OFF_VERT, H_OFF_VSURF, H_OFF_SDIR, H_OFF_SBITS, H_SBIT_COUNT, H_OFF_LDIR, H_OFF_LBITS, H_LBIT_COUNT, H_OFF_BREAKABLE,
       H_BREAKABLE_COUNT, H_OFF_CLIMB, H_CLIMB_COUNT, H_OFF_PHYS, H_PHYS_BYTES, H_OFF_NEIGH, H_NEIGH_COUNT };
#define PHYS_HEAD 16
#define PHYS_PLAYER_FLOATS 18
#define PHYS_ROW_WORDS 32

static int range_ok(const bipmove_bsp_t *b, uint32_t off, size_t len) { return off <= b->dcm_size && len <= b->dcm_size - off; }

static unsigned pow2_up(unsigned n) { unsigned p = 1; while (p < n) p <<= 1; return p; }
size_t bipmove_cache_bytes(unsigned surf_slots, unsigned leaf_slots) {
    return ((sizeof(bipmove_cache_t) + 31) & ~(size_t)31) + pow2_up(surf_slots) * sizeof(bipmove_surf_slot_t) + pow2_up(leaf_slots) * sizeof(bipmove_leaf_slot_t);
}
bipmove_cache_t *bipmove_cache_new(unsigned surf_slots, unsigned leaf_slots) {
    unsigned ns = pow2_up(surf_slots), nl = pow2_up(leaf_slots);
    bipmove_cache_t *c = BM_ALLOC(bipmove_cache_bytes(surf_slots, leaf_slots));
    if (!c)
        return NULL;
    c->surf_mask = ns - 1; c->leaf_mask = nl - 1;
    c->surf = (bipmove_surf_slot_t *)((uint8_t *)c + ((sizeof *c + 31) & ~(size_t)31));
    c->leaf = (bipmove_leaf_slot_t *)(c->surf + ns);
    for (unsigned i = 0; i < ns; i++) { c->surf[i].block = -1; c->surf[i].owner = NULL; }
    for (unsigned i = 0; i < nl; i++) { c->leaf[i].block = -1; c->leaf[i].owner = NULL; }
    return c;
}
void bipmove_cache_free(bipmove_cache_t *c) { free(c); }

static int init_tables(bipmove_bsp_t *b, const uint32_t *nodes, uint32_t node_count, const float *planes, uint32_t plane_count,
                       const void *dcm, size_t dcm_size, bipmove_cache_t *shared, uint32_t salt) {
    dce_memset(b, 0, sizeof *b);
    if (!nodes || !planes || !dcm || dcm_size < 4 + 4 * DCM_HEADER_WORDS || ((uintptr_t)dcm & 3) || ((uintptr_t)nodes & 3) || ((uintptr_t)planes & 3))
        return -1;
    const uint8_t *f = dcm;
    if (memcmp(f, "DCMF", 4))
        return -1;
    uint32_t h[DCM_HEADER_WORDS];
    for (int i = 0; i < DCM_HEADER_WORDS; i++)
        h[i] = rd32(f + 4 + 4 * i);
    if (h[H_VERSION] != 2 || h[H_FILE_SIZE] != dcm_size || h[H_DCC_NODES] != node_count || h[H_DCC_PLANES] != plane_count ||
        plane_count > 0x8000 || h[H_SURFACES] > 0xFFFF || h[H_VERTICES] > 0x8000)
        return -1;
    b->nodes = nodes; b->planes = planes; b->node_count = node_count; b->plane_count = plane_count;
    b->dcm = f; b->dcm_size = dcm_size;
    b->leaves = h[H_LEAVES]; b->surfaces = h[H_SURFACES]; b->vertices = h[H_VERTICES];
    b->vmode = h[H_VMODE];
    b->nx = h[H_NX]; b->ny = h[H_NY]; b->nz = h[H_NZ];
    b->bx = h[H_BITS] & 255; b->by = (h[H_BITS] >> 8) & 255; b->bz = (h[H_BITS] >> 16) & 255;
    if (b->vmode > 1 || b->bx > 16 || b->by > 16 || b->bz > 16)
        return -1;
    uint32_t nv = b->vertices;
    if (b->vmode == 0) {
        if (!range_ok(b, h[H_OFF_AXIS], 4u * (b->nx + b->ny + b->nz)) || ((h[H_OFF_AXIS] | h[H_OFF_VERT]) & 3) ||
            !range_ok(b, h[H_OFF_VERT], ((size_t)nv * (b->bx + b->by + b->bz) + 7) / 8))
            return -1;
        b->axis_x = (const float *)(f + h[H_OFF_AXIS]); b->axis_y = b->axis_x + b->nx; b->axis_z = b->axis_y + b->ny;
    } else if (!range_ok(b, h[H_OFF_VERT], 12u * nv) || (h[H_OFF_VERT] & 3)) {
        return -1;
    }
    b->vert_bits = f + h[H_OFF_VERT];
    /* KOSMOS Maths gather (q_test_surface): reads the stream by 32-bit words, a WIDER access than the byte reader's, so only where proven:
     *   vgather == 1: vmode 0, 4-aligned, widths 1..16, w = 3..31 (ksma_gather_block_; 51 built BSPs)
     *   vgather == 2: vmode 0, 4-aligned, widths 1..16, w = 32..48 (ksma_gather_block_wide_; 27 built BSPs, real maps 32..39 bits)
     *   vgather == 3: vmode 1, 4-aligned float table (ksma_gather_copy3_block_; 7 built BSPs)
     * All three paths are bit-identical to bipmove_vertex (exact integer extraction and 32-bit word copies). */
    b->vgather = 0;
    if (b->vmode == 0) {
        const uint32_t w = b->bx + b->by + b->bz;
        if (!((uintptr_t)b->vert_bits & 3) && b->bx >= 1 && b->by >= 1 && b->bz >= 1 && w >= 3 && w <= 48 &&
            range_ok(b, h[H_OFF_VERT], 4u * (((size_t)nv * w + 31) / 32)))
            b->vgather = (uint16_t)(w <= 31 ? 1u : 2u);
    } else if (b->vmode == 1 && !((uintptr_t)b->vert_bits & 3) && range_ok(b, h[H_OFF_VERT], 12u * nv)) {
        b->vgather = 3u;
    }
    if (!range_ok(b, h[H_OFF_VSURF], 2u * nv) || (h[H_OFF_VSURF] & 3))
        return -1;
    b->vsurf = (const uint16_t *)(f + h[H_OFF_VSURF]);
    b->sblocks = (b->surfaces + 7) / 8; b->lblocks = (b->leaves + 7) / 8;
    uint32_t ssup = (b->sblocks + 31) / 32, lsup = (b->lblocks + 31) / 32;
    if (!range_ok(b, h[H_OFF_SDIR], 8u * ssup + 4u * b->sblocks) || !range_ok(b, h[H_OFF_LDIR], 8u * lsup + 4u * b->lblocks) ||
        ((h[H_OFF_SDIR] | h[H_OFF_LDIR] | h[H_OFF_SBITS] | h[H_OFF_LBITS]) & 3) || !range_ok(b, h[H_OFF_SBITS], (h[H_SBIT_COUNT] + 7) / 8) ||
        !range_ok(b, h[H_OFF_LBITS], (h[H_LBIT_COUNT] + 7) / 8))
        return -1;
    b->sdir_super = (const uint32_t *)(f + h[H_OFF_SDIR]); b->sdir_rel = (const uint16_t *)(b->sdir_super + 2 * ssup);
    b->ldir_super = (const uint32_t *)(f + h[H_OFF_LDIR]); b->ldir_rel = (const uint16_t *)(b->ldir_super + 2 * lsup);
    b->sbits = f + h[H_OFF_SBITS]; b->lbits = f + h[H_OFF_LBITS];
    b->breakable_count = h[H_BREAKABLE_COUNT]; b->breakable = f + h[H_OFF_BREAKABLE];
    b->climb_count = h[H_CLIMB_COUNT]; b->climb = f + h[H_OFF_CLIMB];
    b->neigh_count = h[H_NEIGH_COUNT]; b->neigh = f + h[H_OFF_NEIGH];
    if (!range_ok(b, h[H_OFF_BREAKABLE], 4u * b->breakable_count) || (b->climb_count && !range_ok(b, h[H_OFF_CLIMB], 4u * (b->climb_count + 1))) ||
        (b->neigh_count && !range_ok(b, h[H_OFF_NEIGH], 4u * (b->neigh_count + 1))))
        return -1;
    b->phys_bytes = h[H_PHYS_BYTES]; b->phys = h[H_PHYS_BYTES] ? f + h[H_OFF_PHYS] : NULL;
    if (b->phys_bytes && (!range_ok(b, h[H_OFF_PHYS], b->phys_bytes) || b->phys_bytes < PHYS_HEAD + 4 * PHYS_PLAYER_FLOATS))
        return -1;
    if (shared) {
        b->cache = shared; b->salt = salt;
    } else if ((b->cache = bipmove_cache_new(BIPMOVE_SURF_SLOTS, BIPMOVE_LEAF_SLOTS))) {
        b->own_cache = 1;
    } else {
        return -1;
    }
    if (scratch_acquire()) {
        if (b->own_cache) bipmove_cache_free(b->cache);
        b->cache = NULL; b->own_cache = 0;
        return -1;
    }
    b->has_scratch = 1;
    return 0;
}

int bipmove_init_tables(bipmove_bsp_t *b, const uint32_t *nodes, uint32_t node_count, const float *planes, uint32_t plane_count,
                        const void *dcm, size_t dcm_size) {
    return init_tables(b, nodes, node_count, planes, plane_count, dcm, dcm_size, NULL, 0);
}

int bipmove_part_init(bipmove_bsp_t *b, const void *dcc, size_t dcc_size, const void *dcm, size_t dcm_size, bipmove_cache_t *shared, uint32_t salt) {
    const uint32_t *buf = dcc;   /* collision.c coll_load layout: DCCB, version, node_count, plane_count, nodes (padded to 16), planes */
    if (!dcc || dcc_size < 32 || ((uintptr_t)dcc & 3) || memcmp(buf, "DCCB", 4) || buf[1] < 2 || buf[1] > 4 || !buf[2] || !buf[3])
        return -1;
    size_t base = 16 + (((size_t)buf[2] * 12 + 15) & ~(size_t)15) + (size_t)buf[3] * 16;
    if (base > dcc_size)
        return -1;
    return init_tables(b, buf + 4, buf[2], (const float *)((const uint8_t *)dcc + 16 + (((size_t)buf[2] * 12 + 15) & ~(size_t)15)), buf[3],
                       dcm, dcm_size, shared, salt);
}

int bipmove_init(bipmove_bsp_t *b, const void *dcc, size_t dcc_size, const void *dcm, size_t dcm_size) {
    return bipmove_part_init(b, dcc, dcc_size, dcm, dcm_size, NULL, 0);
}

int bipmove_load_files(bipmove_bsp_t *b, const char *dcc_path, const char *dcm_path) {
    FILE *f1 = fopen(dcc_path, "rb"), *f2 = fopen(dcm_path, "rb");
    uint8_t *buf = NULL;
    int rc = -1;
    if (f1 && f2) {
        fseek(f1, 0, SEEK_END); long n1 = ftell(f1); fseek(f1, 0, SEEK_SET);
        fseek(f2, 0, SEEK_END); long n2 = ftell(f2); fseek(f2, 0, SEEK_SET);
        size_t a1 = ((size_t)n1 + 31) & ~(size_t)31;
        if (n1 > 0 && n2 > 0 && (buf = BM_ALLOC(a1 + (size_t)n2)) &&
            fread(buf, 1, (size_t)n1, f1) == (size_t)n1 && fread(buf + a1, 1, (size_t)n2, f2) == (size_t)n2)
            rc = bipmove_init(b, buf, (size_t)n1, buf + a1, (size_t)n2);
    }
    if (f1) fclose(f1);
    if (f2) fclose(f2);
    if (rc) { free(buf); return rc; }
    b->owned = buf;
    return 0;
}

void bipmove_free(bipmove_bsp_t *b) {
    if (b->has_scratch)
        scratch_release();
    if (b->own_cache)
        bipmove_cache_free(b->cache);
    free(b->owned);
    dce_memset(b, 0, sizeof *b);
}

size_t bipmove_memory(const bipmove_bsp_t *b) { return b->dcm_size + sizeof *b + (b->own_cache ? bipmove_cache_bytes(b->cache->surf_mask + 1, b->cache->leaf_mask + 1) : 0); }

void bipmove_set_breakable_flags(bipmove_bsp_t *b, const uint32_t *flags, uint32_t count) { b->breakable_flags = flags; b->breakable_flag_count = count; }

/* ---- vertices ---- */
void bipmove_vertex(const bipmove_bsp_t *b, uint32_t v, float out[3]) {
    BM_STAT(vertex_decodes);
    if (b->vmode) {
        dce_memcpy(out, b->vert_bits + 12 * (size_t)v, 12);
        return;
    }
    br_t r = { b->vert_bits, v * (b->bx + b->by + b->bz) };
    uint32_t x = br_get(&r, b->bx), y = br_get(&r, b->by), z = br_get(&r, b->bz);
    out[0] = b->axis_x[x]; out[1] = b->axis_y[y]; out[2] = b->axis_z[z];
}

/* What one bipmove_vertex costs on this machine, in ns: n decodes in a row (seq: neighbouring vertices, the table stays in cache) and n spread over the whole table (scat: the table's
 * lines come in cold, as a query's do), each less an empty loop of the same index arithmetic. One clock read at each end, so a 1 us clock gives n/1000 ns of resolution. The vertex_decodes
 * counter is put back. The Mover page runs it once when the tab opens (Mover page vertex decode row). */
#if DEV_OVERLAYS   /* the Mover page's decode row: a dev screen, not in a release image (F-RAM-DEV-OVERLAYS) */
void bipmove_decode_bench(const bipmove_bsp_t *b, unsigned n, uint64_t (*clock)(void), float *seq_ns, float *scat_ns) {
    *seq_ns = *scat_ns = 0.0f;
    if (!b || !clock || !b->vertices || !n) return;
    const unsigned long saved = bipmove_stats.vertex_decodes;
    volatile float sink = 0.0f;
    float v[3], acc = 0.0f;
    uint64_t t[5];
    t[0] = clock();
    for (unsigned i = 0; i < n; i++) { const uint32_t k = i % b->vertices; acc += (float)k; }
    t[1] = clock();
    for (unsigned i = 0; i < n; i++) { bipmove_vertex(b, i % b->vertices, v); acc += v[0] + v[1] + v[2]; }
    t[2] = clock();
    for (unsigned i = 0; i < n; i++) { const uint32_t k = (uint32_t)(i * 2654435761u) % b->vertices; acc += (float)k; }
    t[3] = clock();
    for (unsigned i = 0; i < n; i++) { bipmove_vertex(b, (uint32_t)(i * 2654435761u) % b->vertices, v); acc += v[0] + v[1] + v[2]; }
    t[4] = clock();
    sink = acc; (void)sink;
    const float base_seq = (float)(t[1] - t[0]), base_scat = (float)(t[3] - t[2]);
    *seq_ns = ((float)(t[2] - t[1]) - base_seq) * 1000.0f / (float)n;
    *scat_ns = ((float)(t[4] - t[3]) - base_scat) * 1000.0f / (float)n;
    if (*seq_ns < 0.0f) *seq_ns = 0.0f;
    if (*scat_ns < 0.0f) *scat_ns = 0.0f;
    bipmove_stats.vertex_decodes = saved;
}
#endif

/* ---- surface blocks (collision_features.py Dcm._surface_block) ---- */
static void surface_block_decode(bipmove_bsp_t *b, uint32_t blk, bipmove_surf_slot_t *slot) {
    BM_STAT(surface_decodes);
    uint32_t pos = b->sdir_super[2 * (blk >> 5)] + b->sdir_rel[2 * blk];
    uint32_t top = b->sdir_super[2 * (blk >> 5) + 1] + b->sdir_rel[2 * blk + 1];
    br_t r = { b->sbits, pos };
    uint32_t count = b->surfaces - blk * 8;
    if (count > 8) count = 8;
    uint32_t prev_plane = 0, prev_fm = 0;
    int have_prev = 0;
    for (uint32_t i = 0; i < count; i++) {
        bipmove_surface_t *s = &slot->s[i];
        uint32_t sid = blk * 8 + i;
        uint32_t plane16, fm;
        if (br_get(&r, 1) && have_prev) plane16 = prev_plane; else plane16 = br_get(&r, 16);
        if (br_get(&r, 1) && have_prev) fm = prev_fm; else fm = br_get(&r, 10);
        prev_plane = plane16; prev_fm = fm; have_prev = 1;
        unsigned n = br_get(&r, 3) + 3;
        s->plane16 = (uint16_t)plane16;
        s->flags = (uint8_t)(fm & 15);
        s->material = (fm >> 4) == 63 ? -1 : (int16_t)(fm >> 4);
        s->n = (uint8_t)n;
        for (unsigned k = 0; k < n; k++) {
            if (br_get(&r, 1)) s->vertex[k] = (uint16_t)(top - 1 - br_eg(&r, 3));
            else s->vertex[k] = (uint16_t)top++;
        }
        s->valid_mask = 0;
        if (br_get(&r, 1)) {
            uint32_t mask = br_get(&r, n);
            s->valid_mask = (uint8_t)mask;
            for (unsigned k = 0; k < n; k++) {
                if (!(mask >> k & 1))
                    continue;
                if (br_get(&r, 1)) {
                    s->owner[k] = (uint16_t)sid;
                } else {
                    uint32_t above = br_get(&r, 1);
                    uint32_t delta = br_eg(&r, 2) + 1;
                    s->owner[k] = (uint16_t)(above ? sid + delta : sid - delta);
                }
            }
        }
        s->box[0] = INT16_MAX; s->box[1] = INT16_MIN;   /* no box yet: q_test_surface makes it from the vertices it reads */
    }
    slot->block = (int32_t)blk;
    slot->owner = b;
}

static inline const bipmove_surface_t *surface_get(bipmove_bsp_t *b, uint32_t id) {
    uint32_t blk = id >> 3;
    bipmove_surf_slot_t *slot = &b->cache->surf[(blk + b->salt) & b->cache->surf_mask];
    if (slot->block != (int32_t)blk || slot->owner != b)
        surface_block_decode(b, blk, slot);
    return &slot->s[id & 7];
}

void bipmove_surface(bipmove_bsp_t *b, uint32_t surface, bipmove_surface_t *out) {
    if (surface >= b->surfaces) {
        dce_memset(out, 0, sizeof *out);
        return;
    }
    *out = *surface_get(b, surface);
}

/* ---- leaf blocks (Dcm._leaf_block) ---- */
static uint16_t leaf_tmp[1024];
static int leaf_block_decode(bipmove_bsp_t *b, uint32_t blk, bipmove_leaf_slot_t *slot, uint32_t want, uint16_t *tmp, int tmp_cap) {
    /* slot != NULL: fill the whole block (returns the total item count). slot == NULL: return the item count of leaf `want` of the block, items into tmp */
    BM_STAT(leaf_decodes);
    uint32_t pos = b->ldir_super[2 * (blk >> 5)] + b->ldir_rel[2 * blk];
    uint32_t top = b->ldir_super[2 * (blk >> 5) + 1] + b->ldir_rel[2 * blk + 1];
    br_t r = { b->lbits, pos };
    uint32_t count = b->leaves - blk * 8;
    if (count > 8) count = 8;
    uint32_t total = 0;
    for (uint32_t i = 0; i < count; i++) {
        uint32_t items = br_eg(&r, 0);
        if (slot && total <= BIPMOVE_LEAF_ITEMS) slot->start[i] = (uint16_t)total;
        for (uint32_t j = 0; j < items; j++) {
            uint32_t id;
            if (br_get(&r, 1)) id = top - 1 - br_eg(&r, 3); else id = top++;
            if (slot) {
                if (total < BIPMOVE_LEAF_ITEMS) slot->items[total] = (uint16_t)id;
                total++;
            } else if (i == want) {
                if ((int)j < tmp_cap) tmp[j] = (uint16_t)id;
            }
        }
        if (!slot && i == want)
            return (int)items;
    }
    if (slot) {
        slot->start[count] = (uint16_t)(total <= BIPMOVE_LEAF_ITEMS ? total : 0xFFFF);
        slot->block = (int32_t)blk;
        slot->owner = b;
    }
    return (int)total;
}

/* The surface ids of leaf `li` in query order; *count may be clipped to the scratch size for a leaf bigger than 1024 (none on the 68 BSPs). */
static const uint16_t *leaf_get(bipmove_bsp_t *b, uint32_t li, int *count) {
    uint32_t blk = li >> 3, i = li & 7;
    bipmove_leaf_slot_t *slot = &b->cache->leaf[(blk + b->salt) & b->cache->leaf_mask];
    uint32_t nb = b->leaves - blk * 8;
    if (nb > 8) nb = 8;
    if (slot->block != (int32_t)blk || slot->owner != b)
        leaf_block_decode(b, blk, slot, 0, NULL, 0);
    if (slot->start[nb] != 0xFFFF) {
        *count = (int)((i + 1 < nb ? slot->start[i + 1] : slot->start[nb]) - slot->start[i]);
        return slot->items + slot->start[i];
    }
    int n = leaf_block_decode(b, blk, NULL, i, leaf_tmp, 1024);   /* a block over BIPMOVE_LEAF_ITEMS: decode the one leaf */
    *count = n > 1024 ? 1024 : n;
    return leaf_tmp;
}

int bipmove_leaf_surfaces(bipmove_bsp_t *b, uint32_t leaf, uint16_t *out, int cap) {
    if (leaf >= b->leaves)
        return 0;
    int n;
    const uint16_t *items = leaf_get(b, leaf, &n);
    for (int i = 0; i < n && i < cap; i++)
        out[i] = items[i];
    return n;
}

void bipmove_plane(const bipmove_bsp_t *b, uint16_t plane16, bipmove_plane_t *out) {   /* bsp3d_get_plane_from_designator */
    const float *p = b->planes + 4 * (size_t)(plane16 & 0x7FFF);
    float s = (plane16 & 0x8000) ? -1.0f : 1.0f;
    put3(out->n, shz_vec3_scale(V3(p), s)); out->d = p[3] * s;
}

int bipmove_point_solid(const bipmove_bsp_t *b, const float p[3]) {   /* bsp3d.c:97 bsp3d_test_point */
    uint32_t n = 0;
    int depth = 0;
    do {
        if (n >= b->node_count || depth++ >= MAX_TRAVERSAL_DEPTH)
            return 1;
        const uint32_t *nd = b->nodes + 3 * (size_t)n;
        const float *pl = b->planes + 4 * (size_t)nd[0];
        float dist = shz_vec4_dot(shz_vec4_init(pl[0], pl[1], pl[2], pl[3]), shz_vec4_init(p[0], p[1], p[2], -1.0f));
        n = nd[1 + (dist >= 0.0f)];
    } while (!(n & LEAF_BIT));
    return n == NONE32;
}

/* ======================================================================================================================================== */
/* feature lists (physics/collision_features.h)                                                                                             */

typedef struct { float c[3], r; int32_t surface; uint8_t flags, breakable; int16_t material; } sphere_t;
typedef struct { float base[3], h[3], w; int32_t surface; uint8_t flags, breakable; int16_t material; } cyl_t;
typedef struct { float n[3], d, h; int32_t surface; uint8_t flags, breakable, axis, sign, count; int16_t material; float pt[PRISM_POINTS][2]; } prism_t;
typedef struct { int ns, nc, np; sphere_t *s; cyl_t *c; prism_t *p; } flist_t;

/* Scratch of the mover: the feature lists (OpenCE's collision_feature_list, 43 KB on its stack) and the last query. One block, allocated by the first loaded BSP
 * and freed with the last: a game that never loads a BSP into bipmove pays nothing. */
typedef struct {
    int nv, ne, nsurf, nseen, nleaf;
    uint32_t seen[MAXF];
    uint16_t vid[MAXF];
    float vpos[MAXF][3];
    uint16_t eowner[MAXF], estart[MAXF];
    float ep0[MAXF][3], ep1[MAXF][3];
    uint16_t leaf[MAXF];
    uint16_t sid[MAXF];           /* an object part's query (ids_only): the surfaces found, no prism built (the prisms are made in world space from the transformed polygon) */
} query_state_t;
typedef struct {
    sphere_t sph[MAXF];
    cyl_t cyl[MAXF];
    prism_t surf_prisms[MAXF];    /* what the query found: one prism per surface (collision_features_from_surface) */
    prism_t all_prisms[MAXF];     /* with height > 0: edge prisms first, then the surface prisms (OpenCE builds vertices, edges, surfaces in that order) */
    query_state_t q;              /* the last query: vertices and feature edges in discovery order; `seen` lists every distinct ring edge the sphere touched
                                   * (feature or not, as the unordered vertex pair) because OpenCE's 256 entry edge array counts them all (add_feature, collision_bsp.c:1356) */
} scratch_t;
static scratch_t *S;
size_t bipmove_scratch_bytes(void) { return sizeof(scratch_t); }
static int s_users;
int bipmove_scratch_users(void) { return s_users; }
static int scratch_acquire(void) {
    if (!S && !(S = BM_ALLOC(sizeof *S)))
        return -1;
    s_users++;
    return 0;
}
static void scratch_release(void) {
    if (--s_users == 0) {
        free(S);
        S = NULL;
    }
}
#define g_sph (S->sph)
#define g_cyl (S->cyl)
#define g_surf_prisms (S->surf_prisms)
#define g_all_prisms (S->all_prisms)
#define Q (S->q)

static uint8_t breakable_index(const bipmove_bsp_t *b, uint32_t surface) {
    uint32_t lo = 0, hi = b->breakable_count;
    while (lo < hi) {
        uint32_t mid = (lo + hi) / 2;
        uint16_t s; dce_memcpy(&s, b->breakable + 4 * mid, 2);
        if (s == surface) return b->breakable[4 * mid + 2];
        if (s < surface) lo = mid + 1; else hi = mid;
    }
    return 0;
}

/* collision_features_from_point (collision_features.c:33) */
static void from_point(flist_t *f, const float *pt, float height, float width, int32_t surface, uint8_t flags, uint8_t brk, int16_t mat) {
    if (f->ns < MAXF) {
        sphere_t *s = &f->s[f->ns++];
        s->surface = surface; s->flags = flags; s->breakable = brk; s->material = mat; copy3(s->c, pt); s->r = width;
    }
    if (height > 0.0f) {
        float nh = pt[2] - height;
        if (f->ns < MAXF) {
            sphere_t *s = &f->s[f->ns++];
            s->surface = surface; s->flags = flags; s->breakable = brk; s->material = mat;
            s->c[0] = pt[0]; s->c[1] = pt[1]; s->c[2] = nh; s->r = width;
        }
        if (f->nc < MAXF) {
            cyl_t *c = &f->c[f->nc++];
            c->surface = surface; c->flags = flags; c->breakable = brk; c->material = mat;
            c->base[0] = pt[0]; c->base[1] = pt[1]; c->base[2] = nh; c->h[0] = 0.0f; c->h[1] = 0.0f; c->h[2] = height; c->w = width;
        }
    }
}

/* collision_features_from_line (collision_features.c:88). `prisms` receives the two vertical prisms of a pill (height > 0). */
static void from_line(flist_t *f, prism_t *prisms, int *np, const float *pt, const float *vec, float height, float width, int32_t surface,
                      uint8_t flags, uint8_t brk, int16_t mat) {
    if (f->nc < MAXF) {
        cyl_t *c = &f->c[f->nc++];
        c->surface = surface; c->flags = flags; c->breakable = brk; c->material = mat; copy3(c->base, pt); copy3(c->h, vec); c->w = width;
    }
    if (!(height > 0.0f))
        return;
    if (f->nc < MAXF) {
        cyl_t *c = &f->c[f->nc++];
        c->surface = surface; c->flags = flags; c->breakable = brk; c->material = mat;
        c->base[0] = pt[0]; c->base[1] = pt[1]; c->base[2] = pt[2] - height; copy3(c->h, vec); c->w = width;
    }
    float n[2] = { -vec[1], vec[0] };   /* perpendicular2d */
    float m = shz_vec2_magnitude(V2(n));
    if (REAL_EPSILON > shz_fabsf(m))
        return;                          /* normalize2d == 0 */
    put2(n, shz_vec2_scale(V2(n), shz_invf(m)));
    float plane_distance = shz_vec2_dot(V2(pt), V2(n));
    float pts[4][3];
    copy3(pts[0], pt);
    put3(pts[1], shz_vec3_add(V3(pt), V3(vec)));
    copy3(pts[2], pts[1]); pts[2][2] -= height;
    copy3(pts[3], pt); pts[3][2] -= height;
    for (int side = 0; side < 2; side++) {
        if (*np < MAXF) {
            prism_t *p = &prisms[(*np)++];
            float sg = side ? -1.0f : 1.0f;
            p->surface = surface; p->flags = flags; p->breakable = brk; p->material = mat;
            put2(p->n, shz_vec2_scale(V2(n), sg)); p->n[2] = 0.0f; p->d = sg * plane_distance; p->h = width;
            p->axis = (uint8_t)proj_axis(p->n); p->sign = p->n[p->axis] > 0.0f; p->count = 4;
            for (int i = 0; i < 4; i++) project(pts[i], p->axis, p->sign, p->pt[i]);
        }
        float tmp[3];
        copy3(tmp, pts[1]); copy3(pts[1], pts[3]); copy3(pts[3], tmp);
    }
}

/* ======================================================================================================================================== */
/* collision_bsp_test_sphere (collision_bsp.c:1184) over the .dcm                                                                           */

typedef struct {
    bipmove_bsp_t *b;
    const float *center;
    float radius, r2;
    float height, width;      /* for the surface prisms built as surfaces are found */
    uint16_t stack[MAX_TRAVERSAL_DEPTH];
    int depth;
    int ids_only;             /* an object part: record the surface ids only (Q.sid) */
    int ai_fast;              /* F-AI-FAST-COLL active for this query */
    int fast_kernel;          /* use ksma_bsp_descend_single (FIPR) */
    int record_entry;
    uint32_t entry_best_node;
    float entry_best_clear;
    float lo[3], hi[3];       /* the sphere's box (center -/+ radius): the early reject of q_test_surface */
    int32_t qlo[2], qhi[2];   /* its xy in the surface box units (BOX_SCALE): ceil(lo), floor(hi), clamped to int16 */
} qctx_t;

static void q_add_vertex(uint16_t id, const float *p) {   /* add_feature (collision_bsp.c:1356) */
    for (int i = 0; i < Q.nv; i++)
        if (Q.vid[i] == id) return;
    if (Q.nv < MAXF) { Q.vid[Q.nv] = id; copy3(Q.vpos[Q.nv], p); Q.nv++; }
}
/* A ring edge the sphere touches: counted toward OpenCE's 256 edge limit once per edge. A feature edge is named by (owner surface, canonical start vertex), unique
 * per BSP (the exporter checks it); another edge by its unordered vertex pair, which can name two edges only when a BSP has a double edge between two vertices.
 * `feature` edges also keep their cylinder. Vertex ids are below 0x8000 (the exporter refuses more). */
static void q_add_edge(uint16_t va, uint16_t vb, int feature, uint16_t owner, uint16_t start, const float *p0, const float *p1) {
    uint32_t key = feature ? 0x80000000u | ((uint32_t)owner << 15) | start : va < vb ? ((uint32_t)va << 15) | vb : ((uint32_t)vb << 15) | va;
    for (int i = 0; i < Q.nseen; i++)
        if (Q.seen[i] == key) return;
    if (Q.nseen >= MAXF)
        return;
    Q.seen[Q.nseen++] = key;
    if (feature && Q.ne < MAXF) { Q.eowner[Q.ne] = owner; Q.estart[Q.ne] = start; copy3(Q.ep0[Q.ne], p0); copy3(Q.ep1[Q.ne], p1); Q.ne++; }
}

/* A surface's xy box in 1/16 wu rounded OUT (floor / ceil after a power-of-two scale: exact), kept in the decoded surface; past +-2047 wu the INT16 limits, which never reject. */
#define BOX_SCALE 16.0f
static int32_t box_clamp(float v) { return v < -32768.0f ? -32768 : v > 32767.0f ? 32767 : (int32_t)v; }
static void surface_box(bipmove_surface_t *sf, float p[][3]) {
    for (int a = 0; a < 2; a++) {
        float lo = p[0][a], hi = p[0][a];
        for (unsigned k = 1; k < sf->n; k++) { lo = shz_fminf(lo, p[k][a]); hi = shz_fmaxf(hi, p[k][a]); }
        const float l = shz_floorf(lo * BOX_SCALE), h = shz_ceilf(hi * BOX_SCALE);
        const int ok = l >= -32767.0f && h <= 32766.0f;
        sf->box[2 * a] = ok ? (int16_t)l : INT16_MIN;
        sf->box[2 * a + 1] = ok ? (int16_t)h : INT16_MAX;
    }
}

/* collision_surface_test_sphere (collision_bsp.c:1378) + the polygon of collision_features_from_surface / _from_polygon (collision_features.c:196-261). sf is the decoded surface in the
 * cache slot: the first test after a decode writes its box. */
static void q_test_surface(qctx_t *c, uint32_t id, bipmove_surface_t *sf) {
    bipmove_bsp_t *b = c->b;
    BM_STAT(surface_tests);
    if ((sf->flags & BIPMOVE_SURFACE_BREAKABLE) && b->breakable_flags) {   /* collision_bsp.c:1404 */
        uint8_t bi = breakable_index(b, id);
        if (bi < b->breakable_flag_count && !(b->breakable_flags[bi >> 5] >> (bi & 31) & 1))
            return;
    }
    const int16_t *bx = sf->box;
    const int have_box = bx[0] <= bx[1];
    if (bipmove_surface_reject && have_box) {
        /* The reject below on the rounded-out box, before a vertex is read (each read a cache miss on the console, 365 ns: MOVERDEC). box x lo > floor(hi * 16) means every vertex
         * x * 16 >= box x lo > hi * 16: every vertex beyond that face. The rounding only lets a few more through to the vertex test. Same result, fewer reads. */
        if (((BM_REJECT_MASK & 1u) && bx[0] > c->qhi[0]) || ((BM_REJECT_MASK & 2u) && bx[1] < c->qlo[0]) || ((BM_REJECT_MASK & 4u) && bx[2] > c->qhi[1]) ||
            ((BM_REJECT_MASK & 8u) && bx[3] < c->qlo[1])) {
            BM_STAT(surface_rejects);
            return;
        }
    }
    unsigned n = sf->n;
    float p[PRISM_POINTS][3];
#if BIPMOVE_GATHER
    if (bipmove_gather && b->vgather) {   /* KOSMOS Maths: the polygon's vertices in one gather (bit-identical to bipmove_vertex: integer extraction and 32-bit copies; tests/bipmove_gather_test.c: all 81 BSPs) */
        uint32_t idx[PRISM_POINTS];
        for (unsigned k = 0; k < n; k++) idx[k] = sf->vertex[k];
        if (b->vgather == 1u)
            ksma_gather_block_(p, (const uint32_t *)b->vert_bits, b->bx + b->by + b->bz, b->bx, b->by, b->bz, b->axis_x, b->axis_y, b->axis_z, idx, n, 1);
        else if (b->vgather == 2u)
            ksma_gather_block_wide_(p, (const uint32_t *)b->vert_bits, b->bx + b->by + b->bz, b->bx, b->by, b->bz, b->axis_x, b->axis_y, b->axis_z, idx, n, 1);
        else
            ksma_gather_copy3_block_(p, (const float *)b->vert_bits, idx, n);
        BM_ADD(vertex_decodes, n);
    } else
#endif
    for (unsigned k = 0; k < n; k++)
        bipmove_vertex(b, sf->vertex[k], p[k]);
    if (!have_box)
        surface_box(sf, p);
    if (bipmove_surface_reject) {
        /* Exact early out (COLLISION_PLAN, junior's proof, 0 violations on a50 x4 + a30_a): when every vertex lies beyond the SAME face of the sphere's box, the polygon (their convex hull) is
         * outside the box and so outside the sphere: no vertex is inside it, no ring edge reaches it, and the centre's foot on the plane (within the radius of the centre, because the plane
         * straddles the sphere, else the leaf walk would not have found this surface) cannot lie in a polygon that is beyond a box face. Nothing below would have added anything. */
        unsigned m = BM_REJECT_MASK;
        for (unsigned k = 0; k < n && m; k++)
            m &= (p[k][0] > c->hi[0]) | (p[k][0] < c->lo[0]) << 1 | (p[k][1] > c->hi[1]) << 2 | (p[k][1] < c->lo[1]) << 3 | (p[k][2] > c->hi[2]) << 4 | (p[k][2] < c->lo[2]) << 5;
        if (m) { BM_STAT(surface_rejects); return; }
    }
    const float *raw = b->planes + 4 * (size_t)(sf->plane16 & 0x7FFF);
    int flip = (sf->plane16 & 0x8000) != 0;
    int hit = 0;
    for (unsigned k = 0; k < n; k++) {               /* vertices inside the sphere */
        float d[3];
        sub3(p[k], c->center, d);
        if (mag2(d) <= c->r2) {
            q_add_vertex(sf->vertex[k], p[k]);
            hit = 1;
        }
    }
    for (unsigned k = 0; k < n; k++) {               /* ring edges that meet the sphere */
        unsigned k1 = k + 1 == n ? 0 : k + 1;
        float ev[3];
        sub3(p[k1], p[k], ev);
        if (vector_hits_sphere(p[k], ev, c->center, c->radius)) {
            hit = 1;
            int feature = (sf->valid_mask >> k & 1) != 0;   /* a feature edge: identity (owner, canonical start vertex); the owner's ring runs v0 -> v1 */
            if (feature && sf->owner[k] == id) q_add_edge(sf->vertex[k], sf->vertex[k1], 1, sf->owner[k], sf->vertex[k], p[k], p[k1]);
            else if (feature) q_add_edge(sf->vertex[k], sf->vertex[k1], 1, sf->owner[k], sf->vertex[k1], p[k1], p[k]);
            else q_add_edge(sf->vertex[k], sf->vertex[k1], 0, 0, 0, NULL, NULL);
        }
    }
    int axis = proj_axis(raw);
    int sign = (raw[axis] > 0.0f) != flip;           /* collision_bsp.c:2106 projection_sign != flip; equals the prism's sign (oriented normal) */
    float pt2[PRISM_POINTS][2];
    for (unsigned k = 0; k < n; k++)
        project(p[k], axis, sign, pt2[k]);
    if (!hit) {                                       /* the centre projected onto the plane lies inside the polygon (:1491-1534) */
        float pd = -(dot3(c->center, raw) - raw[3]);   /* collision_bsp.c:2085 plane_distance, with the unflipped plane */
        float on[3];
        line3(c->center, raw, pd, on);
        float c2[2];
        project(on, axis, sign, c2);
        for (unsigned k = 0; k < n; k++) {
            unsigned k1 = k + 1 == n ? 0 : k + 1;
            if (shz_vec2_cross(shz_vec2_init(pt2[k][0] - c2[0], pt2[k][1] - c2[1]), shz_vec2_init(pt2[k1][0] - c2[0], pt2[k1][1] - c2[1])) < 0.0f)
                return;
        }
    }
    if (c->ids_only) {
        for (int i = 0; i < Q.nsurf; i++)
            if (Q.sid[i] == id) return;
        if (Q.nsurf < MAXF) Q.sid[Q.nsurf++] = (uint16_t)id;
        return;
    }
    for (int i = 0; i < Q.nsurf; i++)
        if (g_surf_prisms[i].surface == (int32_t)id) return;
    if (Q.nsurf >= MAXF)
        return;
    prism_t *pr = &g_surf_prisms[Q.nsurf++];
    pr->surface = (int32_t)id; pr->flags = sf->flags; pr->breakable = (sf->flags & BIPMOVE_SURFACE_BREAKABLE) ? breakable_index(b, id) : 0;
    pr->material = sf->material;
    float sg = flip ? -1.0f : 1.0f;
    put3(pr->n, shz_vec3_scale(V3(raw), sg)); pr->d = raw[3] * sg;
    pr->h = c->width; pr->axis = (uint8_t)axis; pr->sign = (uint8_t)sign; pr->count = (uint8_t)n;
    dce_memcpy(pr->pt, pt2, sizeof(float) * 2 * n);
    if (c->height > 0.0f && pr->n[2] < 0.0f) {       /* ceiling facing planes are lowered by the pill height (collision_features.c:245) */
        pr->d -= c->height * pr->n[2];
        if (pr->axis != 2) {
            int comp = PM[pr->axis][pr->sign][1] == 2;
            for (unsigned k = 0; k < n; k++)
                pr->pt[k][comp] -= c->height;
        }
    }
}

static void q_leaf(qctx_t *c, uint32_t li) {
    bipmove_bsp_t *b = c->b;
    if (li >= b->leaves)
        return;
    if (c->ai_fast && c->depth == 0)
        return;
    BM_STAT(leaves);
    if (Q.nleaf < MAXF)
        Q.leaf[Q.nleaf++] = (uint16_t)li;
    int count;
    const uint16_t *items = leaf_get(b, li, &count);
    for (int i = 0; i < count; i++) {
        uint32_t id = items[i];
        BM_STAT(leaf_items);
        if (id >= b->surfaces)
            continue;
        bipmove_surface_t *sf = (bipmove_surface_t *)surface_get(b, id);   /* the cache slot itself: q_test_surface keeps the box in it */
        int on_stack = 0;
        for (int s = 0; s < c->depth; s++)
            if (c->stack[s] == sf->plane16) { on_stack = 1; break; }
        if (!on_stack)
            continue;
        BM_STAT(plane_matches);
        q_test_surface(c, id, sf);                   /* decodes vertices only: the surface slot is not evicted under it */
    }
}

/* bsp3d_test_sphere_recursive (collision_bsp.c:1990) */
static void q_descend(qctx_t *c, uint32_t ni, int depth) {
    bipmove_bsp_t *b = c->b;
    if (c->fast_kernel && !c->record_entry && !(ni & LEAF_BIT)) {
        uint32_t vis = 0u;
        ni = ksma_bsp_descend_single(b->nodes, b->node_count, b->planes, b->plane_count,
                                        ni, c->center, c->radius, MAX_TRAVERSAL_DEPTH - depth, &vis);
        BM_ADD(node_visits, vis);
        depth += (int)vis;
        if (!(ni & LEAF_BIT)) {
            const uint32_t *nd = b->nodes + 3 * (size_t)ni;
            if (c->depth >= MAX_TRAVERSAL_DEPTH - 1)
                return;
            c->stack[c->depth++] = (uint16_t)(nd[0] | 0x8000u);
            q_descend(c, nd[1], depth);
            c->depth--;
            c->stack[c->depth++] = (uint16_t)(nd[0] & 0x7FFFu);
            q_descend(c, nd[2], depth);
            c->depth--;
            return;
        }
        if (ni != NONE32)
            q_leaf(c, ni & ~LEAF_BIT);
        return;
    }
    while (!(ni & LEAF_BIT)) {
        if (ni >= b->node_count || depth++ >= MAX_TRAVERSAL_DEPTH)
            return;
        BM_STAT(node_visits);
        const uint32_t *nd = b->nodes + 3 * (size_t)ni;
        if (nd[0] >= b->plane_count)
            return;
        const float *pl = b->planes + 4 * (size_t)nd[0];
        float dist = shz_vec4_dot(shz_vec4_init(pl[0], pl[1], pl[2], pl[3]), shz_vec4_init(c->center[0], c->center[1], c->center[2], -1.0f));
        int reaches_second = dist < c->radius, child = dist > -c->radius;
        if (child && reaches_second) {
            c->record_entry = 0;
            if (c->depth >= MAX_TRAVERSAL_DEPTH - 1)
                return;
            c->stack[c->depth++] = (uint16_t)(nd[0] | 0x8000u);   /* designator with LONG_MIN: the back branch */
            q_descend(c, nd[1], depth);
            c->depth--;
            c->stack[c->depth++] = (uint16_t)(nd[0] & 0x7FFFu);
            q_descend(c, nd[2], depth);
            c->depth--;
            return;
        }
        if (c->record_entry && c->depth == 0) {
            float eps = 0.001f + 2.0e-5f * (shz_fabsf(c->center[0]) + shz_fabsf(c->center[1]) + shz_fabsf(c->center[2]) + shz_fabsf(pl[3]));
            float ad = shz_fabsf(dist);
            if (ad >= c->radius + AI_ENTRY_MARGIN + eps) {
                if (ad - eps < c->entry_best_clear) c->entry_best_clear = ad - eps;
                c->entry_best_node = nd[1 + child];
            } else {
                c->record_entry = 0;
            }
        }
        ni = nd[1 + child];                           /* children[0] back, children[1] front */
    }
    if (ni != NONE32)
        q_leaf(c, ni & ~LEAF_BIT);
}

static void run_query_mode_ex(bipmove_bsp_t *b, const float *center, float radius, float height, float width, int ids_only, int allow_fast) {
    qctx_t c;
    const int ai_fast = allow_fast && !ids_only && g_fast_bsp == b;
    c.b = b; c.center = center; c.radius = radius; c.r2 = radius * radius; c.height = height; c.width = width; c.depth = 0; c.ids_only = ids_only;
    c.ai_fast = ai_fast; c.fast_kernel = ai_fast && g_fast_kernel; c.record_entry = 0;
    c.entry_best_node = 0; c.entry_best_clear = 1.0e30f;
    for (int k = 0; k < 3; k++) { c.lo[k] = center[k] - radius; c.hi[k] = center[k] + radius; }
    for (int k = 0; k < 2; k++) { c.qlo[k] = box_clamp(shz_ceilf(c.lo[k] * BOX_SCALE)); c.qhi[k] = box_clamp(shz_floorf(c.hi[k] * BOX_SCALE)); }
    Q.nv = Q.ne = Q.nsurf = Q.nleaf = Q.nseen = 0;
    uint32_t start_ni = 0;
    int used_entry = 0;
    if (ai_fast && g_fast_entry) {
        if (g_fast_entry->valid && radius < g_fast_entry->clear) {
            float dx = center[0] - g_fast_entry->anchor[0], dy = center[1] - g_fast_entry->anchor[1], dz = center[2] - g_fast_entry->anchor[2];
            float slack = g_fast_entry->clear - radius;
            if (dx * dx + dy * dy + dz * dz < slack * slack) {
                start_ni = g_fast_entry->node;
                used_entry = 1;
            }
        }
    }
    if (ai_fast && !used_entry && g_probe_root != 0 && radius < g_probe_clear) {
        float dx = center[0] - g_probe_anchor[0], dy = center[1] - g_probe_anchor[1], dz = center[2] - g_probe_anchor[2];
        float slack = g_probe_clear - radius;
        if (dx * dx + dy * dy + dz * dz < slack * slack) {
            start_ni = g_probe_root;
            c.entry_best_node = start_ni;
            c.entry_best_clear = g_probe_clear - shz_sqrtf(dx * dx + dy * dy + dz * dz);
        }
    }
    if (ai_fast && !used_entry && g_fast_entry)
        c.record_entry = 1;
    q_descend(&c, start_ni, 0);
    if (ai_fast && !used_entry && g_fast_entry) {
        if (c.entry_best_node != 0 && c.entry_best_clear < 1.0e29f) {
            g_fast_entry->node = c.entry_best_node;
            g_fast_entry->anchor[0] = center[0]; g_fast_entry->anchor[1] = center[1]; g_fast_entry->anchor[2] = center[2];
            g_fast_entry->clear = c.entry_best_clear;
            g_fast_entry->valid = 1;
        } else {
            g_fast_entry->valid = 0;
        }
    }
}
static void run_query_mode(bipmove_bsp_t *b, const float *center, float radius, float height, float width, int ids_only) {
    run_query_mode_ex(b, center, radius, height, width, ids_only, 0);
}
static void run_query(bipmove_bsp_t *b, const float *center, float radius, float height, float width) { run_query_mode(b, center, radius, height, width, 0); }

int bipmove_query_sphere(bipmove_bsp_t *b, const float center[3], float radius, bipmove_query_t *out) {
    run_query(b, center, radius, 0.0f, 0.0f);
    out->surface_count = Q.nsurf; out->edge_count = Q.ne; out->vertex_count = Q.nv; out->leaf_count = Q.nleaf;
    for (int i = 0; i < Q.nsurf; i++) out->surface[i] = (uint16_t)g_surf_prisms[i].surface;
    for (int i = 0; i < Q.nv; i++) out->vertex[i] = Q.vid[i];
    for (int i = 0; i < Q.ne; i++) { out->edge_owner[i] = Q.eowner[i]; out->edge_start[i] = Q.estart[i]; }
    for (int i = 0; i < Q.nleaf; i++) out->leaf[i] = Q.leaf[i];
    return Q.nsurf > 0 || Q.ne > 0;
}

/* collision_bsp_get_features_in_sphere (collision_features.c:473) over the last query: vertices, then edges, then surfaces */
static void build_features(bipmove_bsp_t *b, float height, float width, flist_t *f) {
    f->ns = f->nc = f->np = 0; f->s = g_sph; f->c = g_cyl;
    for (int i = 0; i < Q.nv; i++) {                  /* collision_features_from_vertex (:263): the surface of vertex->first_edge->surface_indices[0] */
        uint32_t s = b->vsurf[Q.vid[i]];
        const bipmove_surface_t *sf = surface_get(b, s);
        from_point(f, Q.vpos[i], height, width, (int32_t)s, sf->flags, (sf->flags & BIPMOVE_SURFACE_BREAKABLE) ? breakable_index(b, s) : 0, sf->material);
    }
    prism_t *prisms = height > 0.0f ? g_all_prisms : g_surf_prisms;
    int np = 0;
    if (height > 0.0f) {
        for (int i = 0; i < Q.ne; i++) {              /* collision_features_from_edge (:321): the edge is valid by construction (exporter) */
            uint32_t s = Q.eowner[i];
            const bipmove_surface_t *sf = surface_get(b, s);
            float vec[3];
            sub3(Q.ep1[i], Q.ep0[i], vec);
            from_line(f, prisms, &np, Q.ep0[i], vec, height, width, (int32_t)s, sf->flags,
                      (sf->flags & BIPMOVE_SURFACE_BREAKABLE) ? breakable_index(b, s) : 0, sf->material);
        }
        for (int i = 0; i < Q.nsurf && np < MAXF; i++)
            prisms[np++] = g_surf_prisms[i];
    } else {
        for (int i = 0; i < Q.ne; i++) {
            uint32_t s = Q.eowner[i];
            const bipmove_surface_t *sf = surface_get(b, s);
            float vec[3];
            sub3(Q.ep1[i], Q.ep0[i], vec);
            int dummy = 0;
            from_line(f, NULL, &dummy, Q.ep0[i], vec, 0.0f, width, (int32_t)s, sf->flags,
                      (sf->flags & BIPMOVE_SURFACE_BREAKABLE) ? breakable_index(b, s) : 0, sf->material);
        }
        np = Q.nsurf;
    }
    f->p = prisms; f->np = np;
}

/* ---- placed objects: the parts of static scenery are feature sources of the same list (collisions.c:935-967 object_get_features_in_sphere ->
 * collision_models.c:295 collision_model_get_features_in_sphere -> collision_features.c:473 collision_bsp_get_features_in_sphere with the node matrix) ---- */
static bipmove_objects_fn g_obj_fn;
static void *g_obj_user;
static int g_obj_ignore = -1;
void bipmove_set_objects(bipmove_objects_fn fn, void *user) { g_obj_fn = fn; g_obj_user = user; }
void bipmove_set_ignore_object(int object) { g_obj_ignore = object; }

static inline void xf_point(const float *m, const float *p, float *o) {      /* matrix4x3_transform_point: row . (x y z 1), a FIPR each */
    BM_STAT(xf_points);
    shz_vec4_t v = shz_vec4_init(p[0], p[1], p[2], 1.0f);
    o[0] = shz_vec4_dot(shz_vec4_init(m[0], m[1], m[2], m[3]), v);
    o[1] = shz_vec4_dot(shz_vec4_init(m[4], m[5], m[6], m[7]), v);
    o[2] = shz_vec4_dot(shz_vec4_init(m[8], m[9], m[10], m[11]), v);
}
static inline void xf_vec(const float *m, const float *d, float *o) {
    BM_STAT(xf_vecs);        /* matrix4x3_transform_vector: the linear part (the scale is in it) */
    shz_vec3_t v = V3(d);
    o[0] = shz_vec3_dot(shz_vec3_init(m[0], m[1], m[2]), v);
    o[1] = shz_vec3_dot(shz_vec3_init(m[4], m[5], m[6]), v);
    o[2] = shz_vec3_dot(shz_vec3_init(m[8], m[9], m[10]), v);
}

/* The features of ONE object part found by a sphere (center, radius) in WORLD space, appended to f (and the prism array it points to): collision_bsp_test_sphere in the part's
 * space (the centre through the inverse node matrix, the radius divided by the matrix scale), then collision_bsp_get_features_in_sphere with the node matrix: vertices, then
 * feature edges, then surfaces, each built from the points ALREADY in world space (collision_features_from_vertex / _edge / _surface with a matrix: the polygon's points and plane
 * are transformed first, so the prism's projection axis, the lowering of a ceiling facing plane by the pill height and the cylinders are all world space). An object's feature has
 * surface_index NONE (collision_features.c: surface_index = object_index != NONE ? NONE : ...), so the hit's surface is -1. */
static void append_part(const bipmove_object_t *o, const float *center, float radius, float height, float width, flist_t *f) {
    bipmove_bsp_t *pb = o->part;
    float nc[3];
    if (!(o->scale > 1.0e-6f))
        return;
    xf_point(o->to_node, center, nc);
    run_query_mode(pb, nc, radius * shz_invf(o->scale), 0.0f, 0.0f, 1);
    for (int i = 0; i < Q.nv; i++) {                  /* collision_features_from_vertex */
        float wp[3];
        uint32_t s = pb->vsurf[Q.vid[i]];
        const bipmove_surface_t *sf = surface_get(pb, s);
        xf_point(o->to_world, Q.vpos[i], wp);
        from_point(f, wp, height, width, -1, sf->flags, (sf->flags & BIPMOVE_SURFACE_BREAKABLE) ? breakable_index(pb, s) : 0, sf->material);
    }
    int np = f->np;
    prism_t *prisms = f->p;
    for (int i = 0; i < Q.ne; i++) {                  /* collision_features_from_edge: the edge is valid by construction (exporter), its owner supplies flags and material */
        float wp[3], d[3], vec[3];
        uint32_t s = Q.eowner[i];
        const bipmove_surface_t *sf = surface_get(pb, s);
        sub3(Q.ep1[i], Q.ep0[i], d);
        xf_point(o->to_world, Q.ep0[i], wp);
        xf_vec(o->to_world, d, vec);
        from_line(f, prisms, &np, wp, vec, height, width, -1, sf->flags, (sf->flags & BIPMOVE_SURFACE_BREAKABLE) ? breakable_index(pb, s) : 0, sf->material);
    }
    float inv_scale = shz_invf(o->scale);
    for (int i = 0; i < Q.nsurf && np < MAXF; i++) {  /* collision_features_from_surface: collision_surface_polygon + the plane, both transformed, then collision_features_from_polygon */
        uint32_t id = Q.sid[i];
        const bipmove_surface_t *sf = surface_get(pb, id);
        unsigned n = sf->n;
        prism_t *pr = &prisms[np++];
        float pw[PRISM_POINTS][3];
        for (unsigned k = 0; k < n; k++) {
            float p[3];
            bipmove_vertex(pb, sf->vertex[k], p);
            xf_point(o->to_world, p, pw[k]);
        }
        const float *raw = pb->planes + 4 * (size_t)(sf->plane16 & 0x7FFF);
        float sg = (sf->plane16 & 0x8000) ? -1.0f : 1.0f, pn[3], wn[3];
        put3(pn, shz_vec3_scale(V3(raw), sg));
        xf_vec(o->to_world, pn, wn);                  /* matrix4x3_transform_plane: n' = R n (the matrix's scale divided out), d' = d * scale + position . n' */
        put3(wn, shz_vec3_scale(V3(wn), inv_scale));
        pr->surface = -1; pr->flags = sf->flags; pr->breakable = (sf->flags & BIPMOVE_SURFACE_BREAKABLE) ? breakable_index(pb, id) : 0; pr->material = sf->material;
        copy3(pr->n, wn);
        pr->d = raw[3] * sg * o->scale + shz_dot6f(o->to_world[3], o->to_world[7], o->to_world[11], wn[0], wn[1], wn[2]);
        pr->h = width; pr->axis = (uint8_t)proj_axis(wn); pr->sign = wn[pr->axis] > 0.0f; pr->count = (uint8_t)n;
        for (unsigned k = 0; k < n; k++)
            project(pw[k], pr->axis, pr->sign, pr->pt[k]);
        if (height > 0.0f && wn[2] < 0.0f) {          /* collision_features_from_polygon :279 */
            pr->d -= height * wn[2];
            if (pr->axis != 2) {
                int comp = PM[pr->axis][pr->sign][1] == 2;
                for (unsigned k = 0; k < n; k++)
                    pr->pt[k][comp] -= height;
            }
        }
    }
    f->np = np;
}

static void add_objects(const float *center, float radius, float height, float width, flist_t *f) {
    bipmove_object_t objs[BIPMOVE_MAX_OBJECT_PARTS];
    uint64_t t0 = BM_T0();
    int n = g_obj_fn(g_obj_user, center, radius, g_obj_ignore, objs, BIPMOVE_MAX_OBJECT_PARTS);
    BM_TADD(us_gather, t0);
#ifndef BIPMOVE_NO_STATS
    const unsigned long b_nodes = bipmove_stats.node_visits, b_items = bipmove_stats.leaf_items, b_tests = bipmove_stats.surface_tests, b_rej = bipmove_stats.surface_rejects,
                        b_sdec = bipmove_stats.surface_decodes, b_ldec = bipmove_stats.leaf_decodes, b_vdec = bipmove_stats.vertex_decodes;
    bipmove_stats.obj_gathers++; bipmove_stats.obj_parts += (unsigned long)n;
#endif
    t0 = BM_T0();
    for (int i = 0; i < n; i++) {
#ifndef BIPMOVE_NO_STATS
        const unsigned long p_tests = bipmove_stats.surface_tests, p_vdec = bipmove_stats.vertex_decodes;
#endif
        append_part(&objs[i], center, radius, height, width, f);
#ifndef BIPMOVE_NO_STATS
        if (bipmove_clock) {   /* the Mover page is counting: this part's type pays the tests and decodes it just cost */
            const uint32_t tag = objs[i].part->tag;
            unsigned k = 0;
            while (k < bipmove_type_stats_n && bipmove_type_stats[k].tag != tag) k++;
            if (k == bipmove_type_stats_n && k < BIPMOVE_TYPE_ROWS) { bipmove_type_stats[k] = (bipmove_type_stat_t){ tag, 0, 0, 0 }; bipmove_type_stats_n++; }
            if (k < bipmove_type_stats_n) {
                bipmove_type_stats[k].parts++;
                bipmove_type_stats[k].tests += bipmove_stats.surface_tests - p_tests;
                bipmove_type_stats[k].vdec += bipmove_stats.vertex_decodes - p_vdec;
            }
        }
#endif
    }
    BM_TADD(us_parts, t0);
#ifndef BIPMOVE_NO_STATS
    bipmove_stats.obj_nodes += bipmove_stats.node_visits - b_nodes;
    bipmove_stats.obj_leaf_items += bipmove_stats.leaf_items - b_items;
    bipmove_stats.obj_surface_tests += bipmove_stats.surface_tests - b_tests;
    bipmove_stats.obj_surface_rejects += bipmove_stats.surface_rejects - b_rej;
    bipmove_stats.obj_surface_decodes += bipmove_stats.surface_decodes - b_sdec;
    bipmove_stats.obj_leaf_decodes += bipmove_stats.leaf_decodes - b_ldec;
    bipmove_stats.obj_vertex_decodes += bipmove_stats.vertex_decodes - b_vdec;
#endif
}

int bipmove_objects_point_solid(const float point[3]) {
    bipmove_object_t objs[BIPMOVE_MAX_OBJECT_PARTS];
    if (!g_obj_fn)
        return 0;
    int n = g_obj_fn(g_obj_user, point, 0.001f, g_obj_ignore, objs, BIPMOVE_MAX_OBJECT_PARTS);
    for (int i = 0; i < n; i++) {
        float p[3];
        xf_point(objs[i].to_node, point, p);
        if (bipmove_point_solid(objs[i].part, p))
            return 1;
    }
    return 0;
}
static int point_solid_all(const bipmove_bsp_t *b, const float *p) { return bipmove_point_solid(b, p) || bipmove_objects_point_solid(p); }

/* collision_get_features_in_sphere (collisions.c:880): the structure, then the objects near the sphere, one list */
static int get_features(bipmove_bsp_t *b, const float *center, float radius, float height, float width, flist_t *f) {
    uint64_t t0 = BM_T0();
    run_query_mode_ex(b, center, radius + QUERY_MARGIN, height, width, 0, 1);
    build_features(b, height, width, f);
    BM_TADD(us_struct, t0);
    if (g_obj_fn)
        add_objects(center, radius + QUERY_MARGIN, height, width, f);
#ifndef BIPMOVE_NO_STATS
    bipmove_stats.f_spheres += (unsigned long)f->ns; bipmove_stats.f_cylinders += (unsigned long)f->nc; bipmove_stats.f_prisms += (unsigned long)f->np;
#endif
    return f->ns || f->nc || f->np;
}

/* ======================================================================================================================================== */
/* feature tests (collision_features.c:702-1106)                                                                                            */

static int sphere_test_point(const sphere_t *s, const float *pt, float *depth, bipmove_plane_t *pl) {
    float w[3];
    sub3(pt, s->c, w);
    float d2 = mag2(w);
    if (d2 < s->r * s->r) {
        float dist = shz_sqrtf(d2);
        if (dist > 0.0f) { float inv = shz_invf(dist); pl->n[0] = w[0] * inv; pl->n[1] = w[1] * inv; pl->n[2] = w[2] * inv; }
        else { pl->n[0] = 0.0f; pl->n[1] = 0.0f; pl->n[2] = 1.0f; }
        pl->d = dot3(s->c, pl->n) + s->r;
        *depth = s->r - dist;
        return 1;
    }
    return 0;
}

static int cylinder_test_point(const cyl_t *c, const float *pt, float *depth, bipmove_plane_t *pl) {
    float w[3];
    sub3(pt, c->base, w);
    float hd = dot3(w, c->h);
    if (hd >= 0.0f) {
        float hs = mag2(c->h);
        if (hd <= hs && mag2(w) * hs - hd * hd < c->w * c->w * hs) {
            if (hs > 0.0f) { float k = shz_divf(hd, hs); for (int i = 0; i < 3; i++) pl->n[i] = w[i] - c->h[i] * k; }
            else copy3(pl->n, w);
            float rd = normalize3(pl->n);
            if (rd == 0.0f) { pl->n[0] = 0.0f; pl->n[1] = 0.0f; pl->n[2] = 1.0f; }
            pl->d = dot3(c->base, pl->n) + c->w;
            *depth = c->w - rd;
            return 1;
        }
    }
    return 0;
}

static int prism_test_point(const prism_t *p, const float *pt, float *depth, bipmove_plane_t *pl) {
    float d = dot3(pt, p->n) - p->d;
    if (d >= 0.0f && d < p->h) {
        float on[3], p2[2];
        put3(on, shz_vec3_sub(V3(pt), shz_vec3_scale(V3(p->n), d)));
        project(on, p->axis, p->sign, p2);
        for (int i = 0; i < p->count; i++) {
            int ni = i + 1 < p->count ? i + 1 : 0;
            if (shz_vec2_cross(shz_vec2_init(p->pt[i][0] - p2[0], p->pt[i][1] - p2[1]), shz_vec2_init(p->pt[ni][0] - p2[0], p->pt[ni][1] - p2[1])) < 0.0f)
                return 0;
        }
        copy3(pl->n, p->n);
        pl->d = p->d + p->h;
        *depth = p->h - d;
        return 1;
    }
    return 0;
}

static int sphere_test_vector(const sphere_t *s, const float *pt, const float *vec, float *t, bipmove_plane_t *pl) {
    float w[3];
    sub3(s->c, pt, w);
    float distance = mag2(w) - s->r * s->r;
    int result = 0;
    if (distance <= 0.0f) {
        *t = 0.0f;
        result = 1;
    } else {
        float projection = dot3(w, vec);
        if (projection > 0.0f) {
            float vs = mag2(vec);
            if (vs > 1.0e-12f) {
                float disc = projection * projection - vs * distance;
                if (disc >= 0.0f) {
                    projection -= shz_sqrtf(disc);
                    if (projection <= vs) {
                        *t = shz_divf(projection, vs);
                        result = 1;
                    }
                }
            }
        }
    }
    if (result) {
        float on[3] = { vec[0] * *t - w[0], vec[1] * *t - w[1], vec[2] * *t - w[2] };
        if (normalize3(on) == 0.0f) { on[0] = 0.0f; on[1] = 0.0f; on[2] = 1.0f; }
        copy3(pl->n, on);
        pl->d = dot3(s->c, on) + s->r;
    }
    return result;
}

static int cylinder_test_vector(const cyl_t *c, const float *pt, const float *vec, float *t, bipmove_plane_t *pl) {
    float hs = mag2(c->h), hv = dot3(c->h, vec), vs = mag2(vec);
    float qa = hs * vs - hv * hv;
    if (!(qa > 1.0e-12f) || !(hs > 1.0e-12f))
        return 0;
    float w[3];
    sub3(pt, c->base, w);
    float vw = dot3(vec, w), hw = dot3(c->h, w), ws = mag2(w), wsq = c->w * c->w;
    float qb = hw * hv - hs * vw, qc = (ws - wsq) * hs - hw * hw;
    float disc = qb * qb - qa * qc;
    if (disc < 0.0f)
        return 0;
    disc = shz_sqrtf(disc);
    float inv = shz_invf(qa), mn = (qb - disc) * inv, mx = (qb + disc) * inv;
    if (mn > 1.0f || mx < 0.0f)
        return 0;
    if (mn < 0.0f) mn = 0.0f;
    if (mx > 1.0f) mx = 1.0f;
    if (shz_fabsf(hv) > 1.0e-12f) {
        float bottom = shz_divf(-hw, hv), top = shz_divf(hs - hw, hv);
        if (hv > 0.0f) { if (mn < bottom) mn = bottom; mx = mx < top ? mx : top; }
        else { if (mn < top) mn = top; mx = mx < bottom ? mx : bottom; }
        if (mn > mx)
            return 0;
    } else if (hw < 0.0f || hw > hs) {
        return 0;
    }
    *t = mn;
    float pov[3];
    put3(pov, shz_vec3_add(V3(w), shz_vec3_scale(V3(vec), mn)));
    float ht = -shz_divf(dot3(pov, c->h), hs);
    float n[3];
    put3(n, shz_vec3_add(V3(pov), shz_vec3_scale(V3(c->h), ht)));
    if (normalize3(n) == 0.0f) { n[0] = 1.0f; n[1] = 0.0f; n[2] = 0.0f; }
    copy3(pl->n, n);
    pl->d = dot3(c->base, n) + c->w;
    return 1;
}

static int prism_test_vector(const prism_t *p, const float *pt, const float *vec, float *t, bipmove_plane_t *pl) {
    float t_out = 0.0f, t_in = 1.0f;
    float d = dot3(pt, p->n) - p->d;
    float vn = dot3(p->n, vec);
    if (shz_fabsf(vn) > 1.0e-12f) {
        float oovn = shz_invf(vn), t0 = -oovn * d, t1 = -oovn * (d - p->h);
        if (vn > 0.0f) { if (t_out < t0) t_out = t0; t_in = t_in < t1 ? t_in : t1; }
        else { if (t_out < t1) t_out = t1; t_in = t_in < t0 ? t_in : t0; }
        if (t_out > t_in)
            return 0;
    } else if (d < 0.0f || d >= p->h) {
        return 0;
    }
    float p3[3], v3[3];
    put3(p3, shz_vec3_sub(V3(pt), shz_vec3_scale(V3(p->n), d)));
    put3(v3, shz_vec3_sub(V3(vec), shz_vec3_scale(V3(p->n), vn)));
    float p2[2], v2[2];
    project(p3, p->axis, p->sign, p2);
    project(v3, p->axis, p->sign, v2);
    for (int i = 0; i < p->count; i++) {
        int ni = i + 1 >= p->count ? 0 : i + 1;
        const float *a = p->pt[i], *e = p->pt[ni];
        shz_vec2_t w = shz_vec2_init(e[0] - a[0], e[1] - a[1]), x = shz_vec2_init(p2[0] - a[0], p2[1] - a[1]);
        float vw = shz_vec2_cross(shz_vec2_init(v2[0], v2[1]), w), wx = shz_vec2_cross(w, x);
        if (shz_fabsf(vw) > 1.0e-12f) {
            float te = shz_divf(wx, vw);
            if (vw < 0.0f) { if (t_out < te) t_out = te; } else { if (t_in > te) t_in = te; }
            if (t_out > t_in)
                return 0;
        } else if (wx < 0.0f) {
            return 0;
        }
    }
    *t = t_out;
    copy3(pl->n, p->n);
    pl->d = p->d + p->h;
    return 1;
}

/* collision_features_test_vector (collision_features.c:596) */
static int features_test_vector(const flist_t *f, const float *pt, const float *vec, bipmove_hit_t *c) {
    float best = BIPMOVE_REAL_MAX, t = 0.0f;
    bipmove_plane_t pl, bp = { { 0, 0, 0 }, 0 };
    int bt = -1, bi = -1;
    for (int ty = 0; ty < 3; ty++) {
        int n = ty == 0 ? f->ns : ty == 1 ? f->nc : f->np;
        for (int i = 0; i < n; i++) {
            BM_STAT(feature_tests);
            int hit = ty == 0 ? sphere_test_vector(&f->s[i], pt, vec, &t, &pl) : ty == 1 ? cylinder_test_vector(&f->c[i], pt, vec, &t, &pl)
                                                                                         : prism_test_vector(&f->p[i], pt, vec, &t, &pl);
            if (hit && best > t && dot3(vec, pl.n) < -REAL_EPSILON) {
                best = t; bt = ty; bi = i; bp = pl;
            }
        }
    }
    if (bt >= 0) {
        c->t = best;
        line3(pt, vec, best, c->point);
        c->plane = bp;
        if (bt == 0) { c->surface = f->s[bi].surface; c->flags = f->s[bi].flags; c->breakable = f->s[bi].breakable; c->material = f->s[bi].material; }
        else if (bt == 1) { c->surface = f->c[bi].surface; c->flags = f->c[bi].flags; c->breakable = f->c[bi].breakable; c->material = f->c[bi].material; }
        else { c->surface = f->p[bi].surface; c->flags = f->p[bi].flags; c->breakable = f->p[bi].breakable; c->material = f->p[bi].material; }
        return 1;
    }
    c->t = 1.0f;
    put3(c->point, shz_vec3_add(V3(pt), V3(vec)));
    return 0;
}

/* collision_features_test_point (collision_features.c:513) */
static int features_test_point(const flist_t *f, const float *pt, bipmove_hit_t *c) {
    float best = -BIPMOVE_REAL_MAX, depth = 0.0f;
    bipmove_plane_t pl, bp = { { 0, 0, 0 }, 0 };
    int bt = -1, bi = -1;
    for (int ty = 0; ty < 3; ty++) {
        int n = ty == 0 ? f->ns : ty == 1 ? f->nc : f->np;
        for (int i = 0; i < n; i++) {
            int hit = ty == 0 ? sphere_test_point(&f->s[i], pt, &depth, &pl) : ty == 1 ? cylinder_test_point(&f->c[i], pt, &depth, &pl)
                                                                                      : prism_test_point(&f->p[i], pt, &depth, &pl);
            if (hit && best < depth) { best = depth; bt = ty; bi = i; bp = pl; }
        }
    }
    if (bt < 0)
        return 0;
    c->t = best; c->plane = bp; copy3(c->point, pt);
    if (bt == 0) { c->surface = f->s[bi].surface; c->flags = f->s[bi].flags; c->breakable = f->s[bi].breakable; c->material = f->s[bi].material; }
    else if (bt == 1) { c->surface = f->c[bi].surface; c->flags = f->c[bi].flags; c->breakable = f->c[bi].breakable; c->material = f->c[bi].material; }
    else { c->surface = f->p[bi].surface; c->flags = f->p[bi].flags; c->breakable = f->p[bi].breakable; c->material = f->p[bi].material; }
    return 1;
}

/* ======================================================================================================================================== */
/* collision_move_point / collision_move_pill (collisions.c:1220-1614)                                                                      */

static void clip_velocity_to_plane(const float *v, const bipmove_plane_t *pl, float *out) {   /* :1227 */
    float distance = -dot3(v, pl->n);
    line3(v, pl->n, distance, out);
}
static void clip_position_to_plane(const float *p, const bipmove_plane_t *pl, float *out) {   /* :1213 */
    line3(p, pl->n, -plane_dist(pl, p), out);
}
static void clip_position_to_line(const float *pos, const float *pt, const float *vec, float *out) {   /* :1241 */
    float off[3];
    sub3(pos, pt, off);
    line3(pt, vec, shz_divf(dot3(off, vec), mag2(vec)), out);
}
static void clip_velocity_to_line(const float *v, const float *vec, float *out) {   /* :1259 */
    float s = shz_divf(dot3(v, vec), mag2(vec));
    put3(out, shz_vec3_scale(V3(vec), s));
}

/* math/real_math.c:2848 line_from_planes3d. DC: no SH4ZAM equivalent; written with shz crosses. */
static int line_from_planes(const bipmove_plane_t *p0, const bipmove_plane_t *p1, float *point, float *dir) {
    float ld[3];
    cross3(p0->n, p1->n, dir);
    float det = mag2(dir);
    if (shz_fabsf(det) < REAL_EPSILON)
        return 0;
    cross3(p1->n, dir, ld);
    float dist = p0->d;
    put3(point, shz_vec3_scale(V3(ld), dist));
    cross3(dir, p0->n, ld);
    dist = p1->d;
    float inv = shz_divf(1.0f, det);
    put3(point, shz_vec3_scale(shz_vec3_add(shz_vec3_scale(V3(ld), dist), V3(point)), inv));
    return 1;
}
/* math/real_math.c:2808 point_from_planes3d */
static int point_from_planes(const bipmove_plane_t *p0, const bipmove_plane_t *p1, const bipmove_plane_t *p2, float *point) {
    float cr[3];
    cross3(p0->n, p1->n, cr);
    float det = dot3(cr, p2->n);
    if (shz_fabsf(det) < REAL_EPSILON)
        return 0;
    cross3(p1->n, p2->n, cr);
    float dist = p0->d;
    put3(point, shz_vec3_scale(V3(cr), dist));
    cross3(p2->n, p0->n, cr);
    dist = p1->d;
    line3(point, cr, dist, point);
    cross3(p0->n, p1->n, cr);
    dist = p2->d;
    det = shz_divf(1.0f, det);
    put3(point, shz_vec3_scale(shz_vec3_add(shz_vec3_scale(V3(cr), dist), V3(point)), det));
    return 1;
}

int bipmove_line_from_planes(const bipmove_plane_t *p0, const bipmove_plane_t *p1, float point[3], float dir[3]) { return line_from_planes(p0, p1, point, dir); }
int bipmove_point_from_planes(const bipmove_plane_t *p0, const bipmove_plane_t *p1, const bipmove_plane_t *p2, float point[3]) { return point_from_planes(p0, p1, p2, point); }

static int move_point(const float *old_position, const float *old_velocity, const flist_t *features, float *new_position, float *new_velocity,
                      int maximum_collision_count, bipmove_hit_t *collisions) {
    int collision_count = 0;
    float position[3], velocity[3] = { old_velocity[0], old_velocity[1], old_velocity[2] };
    float clipped_position[3] = { old_position[0], old_position[1], old_position[2] };
    float clipped_velocity[3] = { old_velocity[0], old_velocity[1], old_velocity[2] };
    int clip_count = 0, clip_indices[3] = { 0, 0, 0 };
    bipmove_plane_t clip_plane = { { 0, 0, 0 }, 0 };
    float clip_line_point[3] = { 0, 0, 0 }, clip_line_vector[3] = { 0, 0, 0 }, clip_point[3] = { 0, 0, 0 };

    while (!(shz_fabsf(clipped_velocity[0]) < REAL_EPSILON && shz_fabsf(clipped_velocity[1]) < REAL_EPSILON && shz_fabsf(clipped_velocity[2]) < REAL_EPSILON)) {
        bipmove_hit_t *collision = &collisions[collision_count];
        BM_STAT(move_iterations);
        if (features_test_vector(features, clipped_position, clipped_velocity, collision)) {
            int new_clip_indices[3], new_clip_count;
            collision_count++;
            copy3(position, collision->point);
            float scale = 1.0f - collision->t;
            put3(velocity, shz_vec3_scale(V3(velocity), scale));
            new_clip_count = 1;
            new_clip_indices[0] = collision_count - 1;
            clip_plane = collisions[new_clip_indices[0]].plane;
            clip_velocity_to_plane(velocity, &clip_plane, clipped_velocity);
            clip_position_to_plane(position, &clip_plane, clipped_position);
            if (clip_count > 0) {
                if (dot3(clipped_velocity, collisions[clip_indices[0]].plane.n) < -REAL_EPSILON &&
                    line_from_planes(&collisions[new_clip_indices[0]].plane, &collisions[clip_indices[0]].plane, clip_line_point, clip_line_vector)) {
                    new_clip_count = 2;
                    new_clip_indices[1] = clip_indices[0];
                    clip_velocity_to_line(velocity, clip_line_vector, clipped_velocity);
                    clip_position_to_line(position, clip_line_point, clip_line_vector, clipped_position);
                    if (clip_count > 1) {
                        if (dot3(clipped_velocity, collisions[clip_indices[1]].plane.n) < -REAL_EPSILON &&
                            point_from_planes(&collisions[new_clip_indices[0]].plane, &collisions[new_clip_indices[1]].plane,
                                              &collisions[clip_indices[1]].plane, clip_point)) {
                            new_clip_count = 3;
                            new_clip_indices[2] = clip_indices[1];
                            clipped_velocity[0] = clipped_velocity[1] = clipped_velocity[2] = 0.0f;
                            copy3(clipped_position, clip_point);
                        }
                    }
                } else if (clip_count > 1 && dot3(clipped_velocity, collisions[clip_indices[1]].plane.n) < -REAL_EPSILON &&
                           line_from_planes(&collisions[new_clip_indices[0]].plane, &collisions[clip_indices[1]].plane, clip_line_point, clip_line_vector)) {
                    new_clip_count = 2;
                    new_clip_indices[1] = clip_indices[1];
                    clip_velocity_to_line(velocity, clip_line_vector, clipped_velocity);
                    clip_position_to_line(position, clip_line_point, clip_line_vector, clipped_position);
                }
            }
            clip_count = new_clip_count;
            for (int i = 0; i < clip_count; i++) clip_indices[i] = new_clip_indices[i];
        } else {
            copy3(clipped_position, collision->point);
            break;
        }
        if (collision_count >= maximum_collision_count)
            break;
    }

    copy3(new_position, clipped_position);
    switch (clip_count) {
    case 0: copy3(new_velocity, old_velocity); break;
    case 1: clip_velocity_to_plane(old_velocity, &clip_plane, new_velocity); break;
    case 2: clip_velocity_to_line(old_velocity, clip_line_vector, new_velocity); break;
    default: new_velocity[0] = new_velocity[1] = new_velocity[2] = 0.0f; break;
    }

    if (clip_count > 1 && collision_count < maximum_collision_count) {   /* the extra plane after 2 or 3 clips (:1458) */
        bipmove_hit_t *collision = &collisions[collision_count++];
        float minimum_k = 0.0f;
        int steepest = -1;
        collision->t = collisions[clip_indices[clip_count - 1]].t;
        copy3(collision->point, collisions[clip_indices[clip_count - 1]].point);
        collision->surface = -1; collision->flags = 0; collision->breakable = 0; collision->material = -1;
        for (int i = 0; i < clip_count; i++) {
            const bipmove_hit_t *cc = &collisions[clip_indices[i]];
            if (cc->plane.n[2] < minimum_k) { minimum_k = cc->plane.n[2]; steepest = i; }
        }
        if (clip_count == 2) {
            if (steepest != -1) {
                const bipmove_hit_t *st = &collisions[clip_indices[steepest]];
                if (steepest == 0) cross3(clip_line_vector, st->plane.n, collision->plane.n);
                else cross3(st->plane.n, clip_line_vector, collision->plane.n);
            } else {
                float s = -shz_divf(clip_line_vector[2], mag2(clip_line_vector));
                collision->plane.n[0] = clip_line_vector[0] * s; collision->plane.n[1] = clip_line_vector[1] * s;
                collision->plane.n[2] = clip_line_vector[2] * s + 1.0f;   /* kept by hand: the shz_vec3 form loses this fmac (GCC turns z into 1 - c * q, fmul + fsub) */
            }
            if (normalize3(collision->plane.n) != 0.0f) collision->plane.d = dot3(clip_line_point, collision->plane.n);
            else collision_count--;
        } else {
            if (steepest != -1) {
                const bipmove_hit_t *st = &collisions[clip_indices[steepest]];
                float s = -st->plane.n[2];
                collision->plane.n[0] = st->plane.n[0] * s; collision->plane.n[1] = st->plane.n[1] * s; collision->plane.n[2] = st->plane.n[2] * s + 1.0f;   /* kept by hand, as above */
                if (normalize3(collision->plane.n) != 0.0f) collision->plane.d = dot3(clip_point, collision->plane.n);
                else collision_count--;
            } else {
                collision->plane.n[0] = 0.0f; collision->plane.n[1] = 0.0f; collision->plane.n[2] = 1.0f;
                collision->plane.d = dot3(clip_point, collision->plane.n);
            }
        }
    }
    return collision_count;
}

int bipmove_move_pill(bipmove_bsp_t *b, const float position[3], const float velocity[3], float height, float radius, int max_hits,
                      float clipped_position[3], float clipped_velocity[3], bipmove_hit_t *hits) {
    if (max_hits > BIPMOVE_MAX_HITS) max_hits = BIPMOVE_MAX_HITS;
    BM_STAT(calls);
    float center[3];
    put3(center, shz_vec3_add(V3(position), shz_vec3_scale(V3(velocity), 0.5f)));
    center[2] = height * 0.5f + center[2];
    flist_t f;
    if (get_features(b, center, shz_sqrtf(mag2(velocity)) * 0.5f + height * 0.5f + radius, height, radius, &f)) {
        uint64_t t0 = BM_T0();
        int r = move_point(position, velocity, &f, clipped_position, clipped_velocity, max_hits, hits);
        BM_TADD(us_move, t0);
        return r;
    }
    put3(clipped_position, shz_vec3_add(V3(position), V3(velocity)));
    copy3(clipped_velocity, velocity);
    return 0;
}

int bipmove_test_point(bipmove_bsp_t *b, const float point[3], float height, float width, float query_distance, bipmove_hit_t *deepest) {
    float center[3] = { point[0], point[1], height * 0.5f + point[2] };
    flist_t f;
    get_features(b, center, height * 0.5f + query_distance + width, height, width, &f);
    return features_test_point(&f, point, deepest);
}

int bipmove_parts_test_point(const bipmove_object_t *objs, int count, const float point[3], float height, float width, bipmove_hit_t *deepest) {
    const float center[3] = { point[0], point[1], height * 0.5f + point[2] };
    flist_t f = { 0, 0, 0, g_sph, g_cyl, height > 0.0f ? g_all_prisms : g_surf_prisms };   /* build_features' arrays, empty: no structure feature */
    for (int i = 0; i < count; i++) append_part(&objs[i], center, height * 0.5f + width + QUERY_MARGIN, height, width, &f);
    return features_test_point(&f, point, deepest);
}

/* collisions.c:1915 collision_fix_pill_nudge_collision (structure only) */
static void fix_pill_nudge(const bipmove_bsp_t *b, const float *point, const float *vector, bipmove_hit_t *collision) {
    if (collision->t > 0.0f) {
        float *contact = collision->point;
        do {
            if (!point_solid_all(b, contact))
                break;
            float t = collision->t - 0.03125f;
            collision->t = t;
            line3(point, vector, t, contact);
        } while (collision->t > 0.0f);
    }
    if (collision->t <= 0.0f)
        copy3(collision->point, point);
}

int bipmove_fix_pill(bipmove_bsp_t *b, const float old_position[3], float distance, float height, float width, float new_position[3]) {
    static const float offsets[17][3] = {   /* collisions.c:1006 */
        { -1.0f, 0.0f, 0.0f }, { 1.0f, 0.0f, 0.0f }, { 0.0f, -1.0f, 0.0f }, { 0.0f, 1.0f, 0.0f },
        { -0.70710677f, -0.70710677f, 0.0f }, { 0.70710677f, 0.70710677f, 0.0f }, { 0.70710677f, -0.70710677f, 0.0f }, { -0.70710677f, 0.70710677f, 0.0f },
        { 0.0f, 0.0f, 1.0f }, { -0.70710677f, 0.0f, 0.70710677f }, { 0.70710677f, 0.0f, 0.70710677f }, { 0.0f, -0.70710677f, 0.70710677f },
        { 0.0f, 0.70710677f, 0.70710677f }, { -0.57735026f, -0.57735026f, 0.57735026f }, { 0.57735026f, 0.57735026f, 0.57735026f },
        { 0.57735026f, -0.57735026f, 0.57735026f }, { -0.57735026f, 0.57735026f, 0.57735026f } };
    flist_t f;
    float center[3] = { old_position[0], old_position[1], height * 0.5f + old_position[2] };
    get_features(b, center, height * 0.5f + distance + width, height, width, &f);
    bipmove_hit_t first, collision;
    if (!features_test_point(&f, old_position, &first) && !point_solid_all(b, old_position)) {
        copy3(new_position, old_position);
        return 1;
    }
    float fallback[3] = { 0, 0, 0 };
    int have_fallback = 0;
    for (int i = 0; i < 17; i++) {
        float candidate[3] = { offsets[i][0] * distance + old_position[0], offsets[i][1] * distance + old_position[1], offsets[i][2] * distance + old_position[2] };
        if (!features_test_point(&f, candidate, &collision) && !point_solid_all(b, candidate)) {
            float ground[3] = { 0.0f, 0.0f, -distance };   /* global_down3d * distance */
            if (features_test_vector(&f, candidate, ground, &collision) && collision.plane.n[2] > 0.76604444f) {
                fix_pill_nudge(b, candidate, ground, &collision);
                copy3(new_position, collision.point);
                return 1;
            }
            if (!have_fallback) { copy3(fallback, candidate); have_fallback = 1; }
        }
    }
    if (have_fallback) {
        float ground[3];
        sub3(old_position, fallback, ground);
        features_test_vector(&f, fallback, ground, &collision);
        fix_pill_nudge(b, fallback, ground, &collision);
        copy3(new_position, collision.point);
        return 1;
    }
    return 0;
}

/* ======================================================================================================================================== */
/* kinds                                                                                                                                    */

int bipmove_kind_count(const bipmove_bsp_t *b) { return b->phys ? (int)rd32(b->phys) : 0; }

int bipmove_kind_row(const bipmove_bsp_t *b, int row, bipmove_kind_t *out) {
    if (!b->phys || row < 0 || row >= bipmove_kind_count(b))
        return -1;
    uint32_t row_size = rd32(b->phys + 4);
    size_t off = PHYS_HEAD + 4 * PHYS_PLAYER_FLOATS + (size_t)row * row_size;
    if (row_size < 4 * PHYS_ROW_WORDS || off + row_size > b->phys_bytes)
        return -1;
    const uint8_t *r = b->phys + off;
    float f[PHYS_ROW_WORDS];
    dce_memcpy(f, r, sizeof f);
    out->tag_index = rd32(r); out->gp_kind = rd32(r + 4); out->biped_flags = rd32(r + 8);
    out->collision_radius = f[4]; out->height_standing = f[5]; out->height_crouching = f[6];
    out->maximum_slope_angle = f[7]; out->minimum_normal_k = f[8];
    out->downhill_k0 = f[9]; out->downhill_k1 = f[10]; out->downhill_velocity_scale = f[11];
    out->uphill_k0 = f[12]; out->uphill_k1 = f[13]; out->uphill_velocity_scale = f[14];
    out->jump_velocity = f[15]; out->crouch_transition_velocity = f[16];
    out->crouch_transition_time = f[17]; out->max_soft_landing_time = f[18]; out->max_hard_landing_time = f[19];
    out->min_soft_landing_velocity = f[20]; out->min_hard_landing_velocity = f[21]; out->max_hard_landing_velocity = f[22];
    out->standing_camera_height = f[30]; out->crouching_camera_height = f[31];
    return 0;
}

int bipmove_kind_by_tag(const bipmove_bsp_t *b, uint32_t tag_index, bipmove_kind_t *out) {
    for (int i = 0; i < bipmove_kind_count(b); i++)
        if (bipmove_kind_row(b, i, out) == 0 && out->tag_index == tag_index)
            return 0;
    return -1;
}

int bipmove_player_info(const bipmove_bsp_t *b, bipmove_player_info_t *out) {
    if (!b->phys)
        return -1;
    dce_memcpy(out, b->phys + PHYS_HEAD, sizeof *out);
    return 0;
}

void bipmove_kind_default(bipmove_kind_t *k, float radius) {
    dce_memset(k, 0, sizeof *k);
    k->collision_radius = radius;
    k->height_standing = 0.70f; k->height_crouching = 0.50f;
    k->maximum_slope_angle = 0.7853982f; k->minimum_normal_k = 0.70710677f;   /* cyborg / marine tags: cos 45 degrees */
    k->downhill_k0 = -0.0f; k->downhill_k1 = -1.0f; k->downhill_velocity_scale = 1.0f;
    k->uphill_k0 = 1.0f; k->uphill_k1 = 2.0f; k->uphill_velocity_scale = 1.0f;
}

/* ======================================================================================================================================== */
/* biped_update_physics (bipeds.c:2349-3075)                                                                                                */

static void flying_axes(const float *forward, float *left, float *up) {   /* biped_build_flying_axes :1436 */
    up[0] = 0.0f; up[1] = 0.0f; up[2] = 1.0f;
    cross3(up, forward, left);
    if (normalize3(left) == 0.0f) {
        up[0] = 1.0f; up[1] = 0.0f; up[2] = 0.0f;
        cross3(up, forward, left);
        normalize3(left);
    }
    cross3(forward, left, up);
    normalize3(up);
}

/* squared distance from `point` to the segment v0 -> v1, written like bipeds.c:2733 (t along vertex0 -> vertex1, clamped to the end points) */
static float edge_distance2(const float *point, const float *v0, const float *v1) {
    float edge_vector[3], closest[3], dd[3];
    sub3(v1, v0, edge_vector);
    float t = shz_divf((point[0] - v0[0]) * edge_vector[0] + (point[1] - v0[1]) * edge_vector[1] + (point[2] - v0[2]) * edge_vector[2], mag2(edge_vector));
    if (t < 0.0f) copy3(closest, v0);
    else if (t > 1.0f) copy3(closest, v1);
    else line3(v0, edge_vector, t, closest);
    sub3(point, closest, dd);
    return mag2(dd);
}

/* The surface across ring edge k of surface `es` (bipeds.c:2691 edge->surface_indices[!reverse]) without a baked adjacency of every edge.
 *   1. The .dcm "neigh" table lists the ring edges where the rule below is not exact (about 2.4% of the ring edges: 4 surfaces on one vertex pair, an open edge,
 *      a neighbour that no leaf reaches): neighbour and `reverse` (es is the edge's surface_indices[1]) come from there.
 *   2. Any other ring edge: the one other surface whose ring runs end -> start over the same two vertices (vertex ids are the edge's own: the .dcm numbers each
 *      bsp vertex once). Found with a tiny sphere query at the edge middle (the middle lies on both polygons, the radius only covers float error): the surfaces
 *      and the owners of the feature edges it returns are the candidates. collision_surface_test_sphere does not report a surface whose marked edge is hit, and
 *      the polygons of large surfaces (sky boxes, edges 300 wu long at coordinates of 260 wu) are off the shared edge's plane by up to ~0.05, so the rare miss
 *      (0.15% of the ring edges of a30_a) is resolved by scanning the surface lists of the leaves around the middle.
 * Returns the .dcm surface id or -1 (open edge); *reverse is 0 when the table does not say. */
#define NEIGHBOUR_RADIUS 0.004f
#define NEIGHBOUR_LEAF_RADIUS 0.25f   /* tools/assets/collision_features.py NEIGH_LEAF_RADIUS: the writer lists every edge this scan would miss */
static int ring_runs_backwards(bipmove_bsp_t *b, uint32_t s, uint16_t a, uint16_t c) {
    bipmove_surface_t ns;
    bipmove_surface(b, s, &ns);
    for (unsigned j = 0; j < ns.n; j++) {
        unsigned j1 = j + 1 == ns.n ? 0 : j + 1;
        if (ns.vertex[j] == c && ns.vertex[j1] == a)
            return 1;
    }
    return 0;
}

static int32_t neighbour_across(bipmove_bsp_t *b, uint32_t es, const bipmove_surface_t *sf, unsigned k, unsigned *reverse) {
    *reverse = 0;
    if (b->neigh_count) {                                              /* binary search of the sorted rows */
        const uint8_t *rows = b->neigh;
        uint32_t lo = 0, hi = b->neigh_count;
        while (lo < hi) {
            uint32_t mid = (lo + hi) / 2;
            uint16_t rs; dce_memcpy(&rs, rows + 4 * mid, 2);
            if (rs < es) lo = mid + 1; else hi = mid;
        }
        uint16_t rs;
        if (lo < b->neigh_count && (dce_memcpy(&rs, rows + 4 * lo, 2), rs == es)) {
            uint16_t first, next_first;
            dce_memcpy(&first, rows + 4 * lo + 2, 2); dce_memcpy(&next_first,
                rows + 4 * (lo + 1) + 2, 2);
            for (uint32_t e = first; e < next_first; e++) {
                const uint8_t *ent = rows + 4 * (b->neigh_count + 1) + 4 * e;
                if (ent[2] == k) {
                    uint16_t nb; dce_memcpy(&nb, ent, 2);
                    *reverse = ent[3];
                    return nb == 0xFFFF ? -1 : (int32_t)nb;
                }
            }
        }
    }
    unsigned k1 = k + 1 == sf->n ? 0 : k + 1;
    uint16_t a = sf->vertex[k], c = sf->vertex[k1];
    float pa[3], pc[3], mid[3];
    bipmove_vertex(b, a, pa); bipmove_vertex(b, c, pc);
    for (int i = 0; i < 3; i++) mid[i] = (pa[i] + pc[i]) * 0.5f;
    run_query(b, mid, NEIGHBOUR_RADIUS, 0.0f, 0.0f);
    for (int i = 0; i < Q.nsurf; i++) {
        uint32_t s = g_surf_prisms[i].surface;
        if (s != es && ring_runs_backwards(b, s, a, c))
            return (int32_t)s;
    }
    for (int i = 0; i < Q.ne; i++) {
        uint32_t s = Q.eowner[i];
        if (s != es && ring_runs_backwards(b, s, a, c))
            return (int32_t)s;
    }
    run_query(b, mid, NEIGHBOUR_LEAF_RADIUS, 0.0f, 0.0f);              /* the rare miss: every surface of the leaves around the middle */
    for (int li = 0; li < Q.nleaf; li++) {
        int n;
        const uint16_t *items = leaf_get(b, Q.leaf[li], &n);
        for (int i = 0; i < n; i++) {
            uint32_t s = items[i];
            if (s != es && ring_runs_backwards(b, s, a, c))
                return (int32_t)s;
        }
    }
    return -1;
}

int32_t bipmove_surface_neighbour(bipmove_bsp_t *b, uint32_t surface, unsigned ring_edge) {
    bipmove_surface_t sf;
    unsigned reverse;
    if (surface >= b->surfaces)
        return -1;
    bipmove_surface(b, surface, &sf);
    if (ring_edge >= sf.n)
        return -1;
    return neighbour_across(b, surface, &sf, ring_edge, &reverse);
}

void bipmove_update_physics(bipmove_bsp_t *b, bipmove_physics_t *p) {
    float facing[2] = { 0.0f, 0.0f };
    int climbing = (p->in_flags & BIPMOVE_IN_CLIMB_ANYTHING) != 0;
    uint16_t in_flags = p->in_flags;
    p->out_flags = 0;

    if (in_flags & BIPMOVE_IN_FLYING) {                                  /* :2390 */
        float up[3], left[3], desired[3], acc[3], dir[3], change[3];
        flying_axes(p->forward, left, up);
        for (int i = 0; i < 3; i++)
            desired[i] = shz_dot6f(p->forward[i], left[i], up[i], p->movement_desired[0], p->movement_desired[1], p->movement_desired[2]) * (1.0f - p->movement_penalty);
        for (int i = 0; i < 3; i++) acc[i] = desired[i] - p->velocity[i];
        copy3(dir, acc);
        if (normalize3(dir) > p->acceleration_maximum) { for (int i = 0; i < 3; i++) change[i] = dir[i] * p->acceleration_maximum; }
        else copy3(change, acc);
        for (int i = 0; i < 3; i++) p->new_velocity[i] = change[i] + p->velocity[i];
        p->out_flags |= BIPMOVE_OUT_AIRBORNE;
        p->out_flags &= (uint16_t)~BIPMOVE_OUT_SLIPPING;
    } else if (in_flags & BIPMOVE_IN_ABSOLUTE_MOVEMENT) {                /* :2422 */
        p->new_velocity[2] = p->movement_desired[2];
        facing[0] = p->new_velocity[0] = turn_i(p->movement_desired, p->forward);
        facing[1] = p->new_velocity[1] = turn_j(p->movement_desired, p->forward);
    } else if (in_flags & BIPMOVE_IN_AIRBORNE) {                         /* :2432 */
        float desired[2], acc[2], dir[2], change[2];
        desired[0] = turn_i(p->movement_desired, p->forward);
        desired[1] = turn_j(p->movement_desired, p->forward);
        put2(desired, shz_vec2_scale(V2(desired), 1.0f - p->movement_penalty));
        put2(acc, shz_vec2_sub(V2(desired), V2(p->velocity)));
        dir[0] = acc[0]; dir[1] = acc[1];
        float m = shz_vec2_magnitude(V2(dir));                         /* normalize2d */
        if (!(REAL_EPSILON > shz_fabsf(m))) put2(dir, shz_vec2_scale(V2(dir), shz_invf(m))); else m = 0.0f;
        if (m > p->airborne_acceleration_maximum) put2(change, shz_vec2_scale(V2(dir), p->airborne_acceleration_maximum));
        else { change[0] = acc[0]; change[1] = acc[1]; }
        put2(p->new_velocity, shz_vec2_add(V2(change), V2(p->velocity)));
        p->new_velocity[2] = p->velocity[2] - BIPMOVE_G;
        p->out_flags = (in_flags & BIPMOVE_IN_SLIPPING) ? BIPMOVE_OUT_SLIPPING : 0;
    } else {                                                             /* the ground branch :2457 */
        float speed = shz_sqrtf(mag2(p->movement_desired));
        const float *ground_normal = p->ground_plane.n;
        float move_direction[3];
        if (in_flags & BIPMOVE_IN_CLIMB_ANYTHING) {                      /* :2463 */
            float forward[3], left[3];
            copy3(forward, p->aiming);
            cross3(ground_normal, forward, left);
            if (normalize3(left) == 0.0f) {
                static const float up[3] = { 0, 0, 1 }, fwd[3] = { 1, 0, 0 };
                cross3(ground_normal, up, left);
                if (normalize3(left) == 0.0f) { cross3(ground_normal, fwd, left); normalize3(left); }
            }
            cross3(left, ground_normal, forward);
            normalize3(forward);
            move_direction[0] = shz_vec2_dot(shz_vec2_init(forward[0], left[0]), V2(p->movement_desired));
            move_direction[1] = shz_vec2_dot(shz_vec2_init(forward[1], left[1]), V2(p->movement_desired));
            move_direction[2] = shz_vec2_dot(shz_vec2_init(forward[2], left[2]), V2(p->movement_desired)) + p->movement_desired[2];
            normalize3(move_direction);
        } else if (ground_normal[2] > REAL_EPSILON) {                    /* :2490 */
            move_direction[0] = facing[0] = turn_i(p->movement_desired, p->forward);
            move_direction[1] = facing[1] = turn_j(p->movement_desired, p->forward);
            move_direction[2] = p->movement_desired[2] - shz_divf(shz_vec2_dot(shz_vec2_init(move_direction[1], move_direction[0]), shz_vec2_init(ground_normal[1], ground_normal[0])), ground_normal[2]);
            normalize3(move_direction);
        } else {                                                         /* :2503 a wall: slide along it */
            float forward[3], left[3], up[3] = { 0, 0, 1 };
            copy3(forward, p->aiming);
            cross3(up, p->aiming, left);
            normalize3(left);
            line3(forward, ground_normal, -dot3(forward, ground_normal), forward);
            line3(left, ground_normal, -dot3(left, ground_normal), left);
            facing[0] = turn_i(p->movement_desired, p->forward);
            facing[1] = turn_j(p->movement_desired, p->forward);
            move_direction[0] = shz_vec2_dot(shz_vec2_init(forward[0], left[0]), V2(p->movement_desired));
            move_direction[1] = shz_vec2_dot(shz_vec2_init(forward[1], left[1]), V2(p->movement_desired));
            move_direction[2] = shz_vec2_dot(shz_vec2_init(forward[2], left[2]), V2(p->movement_desired)) + p->movement_desired[2];
            if (!climbing)
                move_direction[2] *= 5.0f;
            normalize3(move_direction);
        }
        if (!(in_flags & BIPMOVE_IN_CLIMB_ANYTHING)) {                   /* :2536 uphill / downhill speed scale */
            if (move_direction[2] <= p->downhill_k1) speed *= p->downhill_velocity_scale;
            else if (move_direction[2] < p->downhill_k0)
                speed *= shz_divf((move_direction[2] - p->downhill_k0) * (p->downhill_velocity_scale - 1.0f), p->downhill_k1 - p->downhill_k0) + 1.0f;
            else if (move_direction[2] >= p->uphill_k1) speed *= p->uphill_velocity_scale;
            else if (move_direction[2] > p->uphill_k0)
                speed *= shz_divf((move_direction[2] - p->uphill_k0) * (p->uphill_velocity_scale - 1.0f), p->uphill_k1 - p->uphill_k0) + 1.0f;
        }
        float desired[3], acc[3], dir[3], change[3];
        int slipping = 0;
        float sc = speed * (1.0f - p->movement_penalty);
        for (int i = 0; i < 3; i++) desired[i] = move_direction[i] * sc;
        for (int i = 0; i < 3; i++) acc[i] = desired[i] - p->velocity[i];
        copy3(dir, acc);
        if (normalize3(dir) > p->acceleration_maximum) {
            if (!(in_flags & BIPMOVE_IN_CLIMB_ANYTHING))
                slipping = (in_flags & BIPMOVE_IN_SLIPPING) != 0;
            for (int i = 0; i < 3; i++) change[i] = dir[i] * p->acceleration_maximum;
        } else {
            copy3(change, acc);
        }
        for (int i = 0; i < 3; i++) change[i] -= ground_normal[i] * (1.0f / 128.0f);   /* :2583 press into the floor */
        p->out_flags = slipping ? BIPMOVE_OUT_SLIPPING : 0;
        for (int i = 0; i < 3; i++) p->new_velocity[i] = change[i] + p->velocity[i];
        if (p->out_flags & BIPMOVE_OUT_SLIPPING)
            p->new_velocity[2] -= BIPMOVE_G;
    }

    float position[3], velocity[3], clipped_position[3], clipped_velocity[3];
    bipmove_hit_t *collisions = p->hits;
    int collision_count;
    copy3(position, p->position);
    copy3(velocity, p->new_velocity);
    velocity[2] += p->crouch_velocity;                                   /* :2612 */
    if (in_flags & BIPMOVE_IN_NO_COLLISION) {                            /* collision_flags 0: collision_get_features_in_sphere finds nothing */
        for (int i = 0; i < 3; i++) clipped_position[i] = position[i] + velocity[i];
        copy3(clipped_velocity, velocity);
        collision_count = 0;
    } else {
        collision_count = bipmove_move_pill(b, position, velocity, p->height, p->width, BIPMOVE_MAX_HITS, clipped_position, clipped_velocity, collisions);   /* :2633 */
    }
    if (collision_count >= 16)
        p->out_flags |= BIPMOVE_OUT_SPLATTER;
    p->stick_surface = -1;

    if (!collision_count && p->existing_support_surface != -1) {         /* :2659 stick to a climbable neighbour of the support surface */
        long best_surface = -1;
        float best_d2 = BIPMOVE_REAL_MAX, best_velocity_dot = 0.0f;
        bipmove_plane_t best_plane = { { 0, 0, 0 }, 0 };
        uint32_t es = (uint32_t)p->existing_support_surface;
        if (es < b->surfaces) {
            bipmove_surface_t sf;
            bipmove_surface(b, es, &sf);
            bipmove_plane_t plane;
            bipmove_plane(b, sf.plane16, &plane);
            float distance = -plane_dist(&plane, clipped_position);
            float point[3] = { plane.n[0] * distance + clipped_position[0], plane.n[1] * distance + clipped_position[1], plane.n[2] * distance + clipped_position[2] };
            /* DC: bipeds.c:2709 walks every ring edge of the support surface. The .dcm keeps the neighbours across edges only for the climbable ones
             * (about 1 B per ring entry more would cost 60 KB per BSP): a normal biped (neighbour must be climbable) reads that baked list,
             * a climbs_anything biped (flood forms) finds the neighbour across each ring edge at run time (neighbour_across). */
            if (climbing) {
                float w2 = (p->width * 2.0f) * (p->width * 2.0f);
                for (unsigned k = 0; k < sf.n; k++) {
                    unsigned k1 = k + 1 == sf.n ? 0 : k + 1;
                    float v0[3], v1[3];
                    bipmove_vertex(b, sf.vertex[k], v0); bipmove_vertex(b, sf.vertex[k1], v1);
                    float d2 = edge_distance2(point, v0, v1);
                    /* Pruning (no neighbour search for an edge that cannot win): only a candidate nearer than the best so far and inside the final 2 * width test
                     * can become the winner. The slack covers the end point order of the OpenCE edge record, which is only known after the lookup. */
                    if (d2 > best_d2 * 1.0001f || d2 > w2 * 1.0001f)
                        continue;
                    unsigned reverse;
                    int32_t nb = neighbour_across(b, es, &sf, k, &reverse);
                    if (nb < 0)
                        continue;
                    if (reverse)
                        d2 = edge_distance2(point, v1, v0);            /* the record runs vertex0 = this ring edge's end (bipeds.c:2720) */
                    if (!(d2 < best_d2))
                        continue;
                    bipmove_surface_t ns;
                    bipmove_surface(b, (uint32_t)nb, &ns);
                    bipmove_plane_t nplane;
                    bipmove_plane(b, ns.plane16, &nplane);
                    float velocity_dot = dot3(nplane.n, clipped_velocity);
                    if (velocity_dot > 0.0f && dot3(nplane.n, clipped_position) - nplane.d > p->width * -0.5f) {
                        best_d2 = d2; best_surface = nb; best_plane = nplane; best_velocity_dot = velocity_dot;
                    }
                }
            } else {
                const uint8_t *rows = b->climb;
                for (uint32_t r = 0; r < b->climb_count; r++) {
                    uint16_t rs, first, next_first;
                    dce_memcpy(&rs, rows + 4 * r, 2); dce_memcpy(&first, rows + 4 * r + 2, 2); dce_memcpy(&next_first, rows + 4 * (r + 1) + 2, 2);
                    if (rs != es)
                        continue;
                    for (uint32_t e = first; e < next_first; e++) {
                        const uint8_t *ent = rows + 4 * (b->climb_count + 1) + 4 * e;
                        uint16_t nb; dce_memcpy(&nb, ent, 2);
                        unsigned k = ent[2];
                        bipmove_surface_t ns;
                        bipmove_surface(b, nb, &ns);
                        bipmove_plane_t nplane;
                        bipmove_plane(b, ns.plane16, &nplane);
                        float velocity_dot = dot3(nplane.n, clipped_velocity);
                        if (velocity_dot > 0.0f && dot3(nplane.n, clipped_position) - nplane.d > p->width * -0.5f) {
                            unsigned k1 = k + 1 == sf.n ? 0 : k + 1;
                            float a[3], c[3];   /* the ring edge k of the support surface: vertex k -> k+1; vertex0 / vertex1 of the edge record */
                            bipmove_vertex(b, sf.vertex[k], a); bipmove_vertex(b, sf.vertex[k1], c);
                            float d2 = ent[3] ? edge_distance2(point, c, a) : edge_distance2(point, a, c);
                            if (d2 < best_d2) { best_d2 = d2; best_surface = nb; best_plane = nplane; best_velocity_dot = velocity_dot; }
                        }
                    }
                }
            }
            if (best_surface != -1 && best_d2 <= (p->width * 2.0f) * (p->width * 2.0f) && best_velocity_dot <= 1.6f / BIPMOVE_TICKS_PER_SECOND) {
                distance = dot3(best_plane.n, clipped_position) - (best_plane.d + p->width);
                if (!(shz_fabsf(distance) > p->width * 0.5f)) {
                    float new_velocity_dot = dot3(best_plane.n, clipped_velocity);
                    line3(clipped_position, best_plane.n, -distance, clipped_position);
                    if (new_velocity_dot > -1.0f / BIPMOVE_TICKS_PER_SECOND)
                        line3(clipped_velocity, best_plane.n, -(new_velocity_dot + 1.0f / BIPMOVE_TICKS_PER_SECOND), clipped_velocity);
                    collisions[0].t = 0.0f;
                    line3(clipped_position, best_plane.n, -p->width, collisions[0].point);
                    collisions[0].plane = best_plane;
                    collisions[0].surface = (int32_t)best_surface; collisions[0].flags = 0; collisions[0].breakable = 0; collisions[0].material = -1;
                    collision_count = 1;
                    p->stick_surface = (int32_t)best_surface;
                }
            }
        }
    }

    {                                                                    /* :2829 facing */
        float ms = shz_vec2_magnitude_sqr(shz_vec2_init(facing[1], facing[0]));   /* OpenCE sum order: j first */
        if (ms > REAL_EPSILON * REAL_EPSILON)
            put2(facing, shz_vec2_scale(V2(facing), shz_invf(shz_sqrtf(ms))));
    }

    {                                                                    /* :2841 the support rule */
        int best_index = -1, best_walkable = 0, best_stuck = 0;
        float best_normal_k = -BIPMOVE_REAL_MAX, best_velocity_dot = -BIPMOVE_REAL_MAX;
        if (!(in_flags & BIPMOVE_IN_FLYING)) {
            for (int ci = 0; ci < collision_count; ci++) {
                const bipmove_hit_t *c = &collisions[ci];
                int walkable = !(in_flags & BIPMOVE_IN_DEAD) && (climbing || (c->flags & BIPMOVE_SURFACE_CLIMBABLE));
                int stuck = p->stick_surface != -1 && best_index != -1 && collisions[best_index].surface == p->stick_surface;
                float velocity_dot = -dot3(c->plane.n, p->new_velocity);
                int better;
                if (walkable) {
                    if (!climbing && shz_vec2_dot(V2(c->plane.n), V2(facing)) > 0.5f) better = 0;
                    else if (!best_walkable || stuck) better = 1;
                    else if (best_stuck) better = 0;
                    else better = velocity_dot > best_velocity_dot;
                } else {
                    better = !best_walkable && c->plane.n[2] > best_normal_k;
                }
                if (better) { best_velocity_dot = velocity_dot; best_walkable = walkable; best_index = ci; best_stuck = stuck; best_normal_k = c->plane.n[2]; }
                if (!(p->out_flags & BIPMOVE_OUT_VOLATILE_COLLISION) && (c->flags & BIPMOVE_SURFACE_BREAKABLE))
                    p->out_flags |= BIPMOVE_OUT_VOLATILE_COLLISION;
            }
        }
        if (best_index != -1) {
            const bipmove_hit_t *c = &collisions[best_index];
            int supported = 1;
            float vdot = -dot3(c->plane.n, velocity);
            if (!best_walkable && !best_stuck) {
                if (best_normal_k < p->minimum_normal_k) {
                    supported = 0;
                } else if ((in_flags & BIPMOVE_IN_AIRBORNE) && p->ground_tangential_velocity_max < BIPMOVE_REAL_MAX) {
                    float tangential[3], maximum = p->ground_tangential_velocity_max;
                    line3(velocity, c->plane.n, vdot, tangential);
                    if (mag2(tangential) > maximum * maximum && shz_divf(vdot, shz_sqrtf(mag2(velocity))) < p->ground_tangential_angle)
                        supported = 0;
                }
            }
            if (supported) {
                p->out_flags &= (uint16_t)~BIPMOVE_OUT_AIRBORNE;
                p->ground_plane = c->plane;
                p->support_surface = c->surface;
                if (p->support_surface == -1 || p->support_surface != p->stick_surface)
                    p->landing_velocity = -dot3(velocity, p->ground_plane.n);
                else
                    p->landing_velocity = 0.0f;
            } else {
                p->out_flags |= BIPMOVE_OUT_AIRBORNE;
                p->ground_plane = bipmove_depths_of_hell;
                p->support_surface = -1;
                p->landing_velocity = 0.0f;
            }
        } else {
            p->out_flags |= BIPMOVE_OUT_AIRBORNE;
            p->ground_plane = bipmove_depths_of_hell;
            p->support_surface = -1;
            p->landing_velocity = 0.0f;
        }
    }

    copy3(p->new_position, clipped_position);                            /* :3032 */
    copy3(p->new_velocity, clipped_velocity);
    {
        float dv[3];
        sub3(clipped_velocity, velocity, dv);
        p->collision_velocity = shz_sqrtf(mag2(dv));
    }
    p->new_velocity[2] -= p->crouch_velocity;
    p->hit_count = collision_count;

    if ((in_flags & BIPMOVE_IN_CROUCHED) && (in_flags & BIPMOVE_IN_TRYING_TO_STAND) && p->check_stand) {   /* :3044 cannot stand up here */
        if (bipmove_cannot_stand(b, p->new_position, p->standing_height, p->collision_radius))
            p->out_flags |= BIPMOVE_OUT_CANNOT_STAND;
    }
}

/* bipeds.c:3030-3065, the test itself: the features of a sphere of half the standing height around the middle of the standing pill, with the biped's own radius as the width,
 * and the line the pill's lower sphere centre would travel standing up (height - 2 radius) against them. */
int bipmove_cannot_stand(bipmove_bsp_t *b, const float base[3], float standing_height, float collision_radius) {
    float radius = standing_height * 0.5f;
    float center[3] = { base[0], base[1], base[2] + radius };
    flist_t f;
    if (!get_features(b, center, radius, 0.0f, collision_radius, &f))
        return 0;
    float standing[3] = { 0.0f, 0.0f, standing_height - 2.0f * collision_radius };
    bipmove_hit_t hit;
    return features_test_vector(&f, base, standing, &hit) != 0;
}

/* ======================================================================================================================================== */
/* per actor wrappers                                                                                                                       */

void bipmove_input_default(bipmove_input_t *in) {
    dce_memset(in, 0, sizeof *in);
    in->forward[0] = 1.0f;
    in->aiming[0] = 1.0f;
    in->acceleration_maximum = 0.0053333333f;   /* bipeds.c:3554 */
    in->ground_tangential_velocity_max = BIPMOVE_REAL_MAX;
}

void bipmove_actor_init(bipmove_actor_t *a) {
    dce_memset(a, 0, sizeof *a);
    a->ground_plane = bipmove_depths_of_hell;   /* bipeds.c:4164 biped_new, :645 biped_reset */
    a->support_surface = -1;
}

void bipmove_pill(const bipmove_kind_t *k, const bipmove_input_t *in, const float origin[3], float base[3], float *height, float *width) {
    copy3(base, origin);
    if (!(k->biped_flags & BIPMOVE_KIND_PILL_CENTERED))
        base[2] += k->collision_radius;
    if (!(k->biped_flags & BIPMOVE_KIND_SPHERICAL) && in->player)
        *height = shz_lerpf(k->height_standing, k->height_crouching, in->crouch) - 2.0f * k->collision_radius;
    else
        *height = 0.0f;
    *width = k->collision_radius;
}

int bipmove_actor_find_support(bipmove_bsp_t *b, bipmove_actor_t *a, const bipmove_kind_t *k, const float origin[3]) {   /* bipeds.c:2285 */
    bipmove_input_t in;
    bipmove_input_default(&in);
    float base[3], height, width;
    bipmove_pill(k, &in, origin, base, &height, &width);
    bipmove_query_t qbuf, *q = &qbuf;
    int found = 0;
    if (bipmove_query_sphere(b, base, width + 0.05f, q)) {
        long support = -1;
        float closest = BIPMOVE_REAL_MAX;
        bipmove_plane_t support_plane = { { 0, 0, 0 }, 0 };
        for (int i = 0; i < q->surface_count; i++) {
            bipmove_surface_t sf;
            bipmove_surface(b, q->surface[i], &sf);
            bipmove_plane_t pl;
            bipmove_plane(b, sf.plane16, &pl);
            float distance = plane_dist(&pl, base);
            if (distance < closest) { closest = distance; support = q->surface[i]; support_plane = pl; }
        }
        if (support != -1) {
            a->support_surface = (int32_t)support;
            a->ground_plane = support_plane;
            found = 1;
        }
    }
    return found;
}

static int actor_tick(bipmove_bsp_t *b, bipmove_actor_t *a, const bipmove_kind_t *k, const bipmove_input_t *in, const float origin[3], bipmove_physics_t *p) {
    dce_memset(p, 0, sizeof *p);
    float base[3];
    bipmove_pill(k, in, origin, base, &p->height, &p->width);
    uint16_t fl = (uint16_t)(in->flags & (BIPMOVE_IN_DEAD | BIPMOVE_IN_NO_COLLISION | BIPMOVE_IN_PASS_THROUGH_BIPEDS | BIPMOVE_IN_ABSOLUTE_MOVEMENT));
    if (in->crouch != 0.0f) {                       /* bipeds.c:3956: crouched whenever biped.crouch != 0, trying to stand when the animation is not crouching */
        fl |= BIPMOVE_IN_CROUCHED;
        fl |= (uint16_t)(in->flags & BIPMOVE_IN_TRYING_TO_STAND);
    }
    if (a->airborne) fl |= BIPMOVE_IN_AIRBORNE;
    if (a->slipping) fl |= BIPMOVE_IN_SLIPPING;
    if ((k->biped_flags & BIPMOVE_KIND_FLYING) && !(fl & BIPMOVE_IN_DEAD)) fl |= BIPMOVE_IN_FLYING;
    if ((k->biped_flags & BIPMOVE_KIND_CLIMBS_ANYTHING) && !(fl & BIPMOVE_IN_DEAD)) fl |= BIPMOVE_IN_CLIMB_ANYTHING;
    p->in_flags = fl;
    copy3(p->position, base);
    copy3(p->forward, in->forward); copy3(p->aiming, in->aiming); copy3(p->velocity, a->velocity);
    p->crouch_velocity = in->crouch_velocity;
    copy3(p->movement_desired, in->movement_desired);
    p->movement_penalty = in->movement_penalty;
    p->acceleration_maximum = in->acceleration_maximum;
    p->airborne_acceleration_maximum = in->airborne_acceleration_maximum;
    p->ground_tangential_velocity_max = in->ground_tangential_velocity_max;
    p->ground_tangential_angle = in->ground_tangential_angle;
    p->minimum_normal_k = k->minimum_normal_k;
    p->downhill_k0 = k->downhill_k0; p->downhill_k1 = k->downhill_k1; p->downhill_velocity_scale = k->downhill_velocity_scale;
    p->uphill_k0 = k->uphill_k0; p->uphill_k1 = k->uphill_k1; p->uphill_velocity_scale = k->uphill_velocity_scale;
    p->ground_plane = a->ground_plane;
    p->existing_support_surface = a->support_surface;
    p->standing_height = k->height_standing; p->collision_radius = k->collision_radius;
    p->check_stand = in->player && !(k->biped_flags & (BIPMOVE_KIND_PILL_CENTERED | BIPMOVE_KIND_SPHERICAL));
    p->support_surface = a->support_surface;
    bipmove_update_physics(b, p);
    return p->out_flags;
}

int bipmove_actor_step(bipmove_bsp_t *b, bipmove_actor_t *a, const bipmove_kind_t *k, const bipmove_input_t *in, float origin[3], bipmove_physics_t *step) {
    bipmove_physics_t local;
    bipmove_physics_t *p = step ? step : &local;
    int out = actor_tick(b, a, k, in, origin, p);
    copy3(a->velocity, p->new_velocity);
    a->ground_plane = p->ground_plane;
    a->support_surface = p->support_surface;
    a->airborne = (out & BIPMOVE_OUT_AIRBORNE) != 0;
    a->slipping = (out & BIPMOVE_OUT_SLIPPING) != 0;
    copy3(origin, p->new_position);
    if (!(k->biped_flags & BIPMOVE_KIND_PILL_CENTERED))
        origin[2] -= p->width;                  /* bipeds.c:4019 */
    return out;
}

int bipmove_actor_probe(bipmove_bsp_t *b, const bipmove_actor_t *a, const bipmove_kind_t *k, const bipmove_input_t *in, const float origin[3],
                        float new_origin[3], bipmove_physics_t *step) {
    bipmove_actor_t copy = *a;
    copy3(new_origin, origin);
    return bipmove_actor_step(b, &copy, k, in, new_origin, step);
}
