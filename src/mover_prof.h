/* The Mover page of the VERBOSE perf overlay (level.c perf_draw_mover): what ONE walk step and ONE AI probe of the OpenCE mover (src/bipmove.c) really cost, in time per phase and in
 * work done, average and worst over 120 frames. Diagnostics only: nothing here feeds gameplay. Portable (no KOS includes) so tests/mover_prof_test.c links it with the host gcc.
 *
 * A "call" is one player move (player_walk_bip, all the pieces of a long frame), one bip_step (a walking step of an actor or a corpse, with the door panel clip) or one bip_probe (a steering probe: up to 72 mover calls inside). The caller takes
 * bipmove_stats before and after (mp_mark / mp_end); the difference is that call's work, the clock the caller reads gives its time. bipmove.c fills the per phase times (us_struct
 * structure query, us_gather object gather, us_parts object parts, us_move move_point) only while bipmove_clock is set, which level.c does only while the Mover tab is counting. */
#ifndef MOVER_PROF_H
#define MOVER_PROF_H
#include <stdint.h>
#include <string.h>
#include "bipmove.h"
#include "dce_mem.h"

#define MP_WINDOW 120u
enum mp_kind { MK_STEP, MK_PROBE, MK_PLAYER, MK_KINDS };   /* an actor walk step, a steering probe, the player's move of a frame (player_walk_bip: up to 4 mover calls and the clip) */
enum mp_field {
    MPF_US,          /* the whole call (the caller's clock) */
    MPF_US_CLIP,     /* the door panel / barrier clip inside it (the caller's clock) */
    MPF_US_STRUCT, MPF_US_GATHER, MPF_US_PARTS, MPF_US_MOVE,   /* bipmove.c phases */
    MPF_CALLS,       /* bipmove_move_pill calls inside the call: 1 for a step, up to 72 for a probe */
    MPF_NODES, MPF_LEAVES, MPF_ITEMS, MPF_TESTS, MPF_SDEC, MPF_LDEC, MPF_VDEC,   /* the structure's share: totals minus the objects' */
    MPF_FEATS, MPF_FTESTS, MPF_ITERS,                                          /* features built (spheres + cylinders + prisms), feature tests, move_point iterations */
    MPF_OGATH, MPF_OPARTS, MPF_ONODES, MPF_OTESTS, MPF_ODEC, MPF_OVDEC,        /* placed objects: gather calls, parts returned, nodes, surface tests, block decodes (surface + leaf), vertex decodes */
    MPF_FAR,         /* 100 when the call was far (the actor out of the player's PVS, or more than 20 wu from the player), else 0: the average is the percent of calls (COLLISION_PLAN phase 0) */
    MPF_FREE,        /* 100 when the call built no feature (nothing within reach: the free step the plan counts), else 0 */
    MPF_REJECTS, MPF_OREJECTS,   /* surface tests turned away after the vertex decode by the sphere box (the structure's share, the objects') */
    MPF_XFORMS,      /* matrix4x3 moves of a point or vector into / out of placed objects' space (bipmove.c xf_point / xf_vec): what a batched FTRV could take */
    MPF_CLOCKS,      /* clock reads the phase timing made (the page's own cost) */
    MPF_N
};
typedef struct { uint32_t v[MPF_N]; } mp_vec_t;

/* bipmove_stats counters to the page's fields (the structure's share = total less the objects'). */
static inline void mp_from_stats(const bipmove_stats_t *s, mp_vec_t *o) {
    dce_memset(o, 0, sizeof(*o));
    o->v[MPF_US_STRUCT] = (uint32_t)s->us_struct; o->v[MPF_US_GATHER] = (uint32_t)s->us_gather; o->v[MPF_US_PARTS] = (uint32_t)s->us_parts; o->v[MPF_US_MOVE] = (uint32_t)s->us_move;
    o->v[MPF_CALLS] = (uint32_t)s->calls;
    o->v[MPF_NODES] = (uint32_t)(s->node_visits - s->obj_nodes); o->v[MPF_LEAVES] = (uint32_t)s->leaves;
    o->v[MPF_ITEMS] = (uint32_t)(s->leaf_items - s->obj_leaf_items); o->v[MPF_TESTS] = (uint32_t)(s->surface_tests - s->obj_surface_tests);
    o->v[MPF_SDEC] = (uint32_t)(s->surface_decodes - s->obj_surface_decodes); o->v[MPF_LDEC] = (uint32_t)(s->leaf_decodes - s->obj_leaf_decodes);
    o->v[MPF_VDEC] = (uint32_t)(s->vertex_decodes - s->obj_vertex_decodes);
    o->v[MPF_FEATS] = (uint32_t)(s->f_spheres + s->f_cylinders + s->f_prisms); o->v[MPF_FTESTS] = (uint32_t)s->feature_tests; o->v[MPF_ITERS] = (uint32_t)s->move_iterations;
    o->v[MPF_OGATH] = (uint32_t)s->obj_gathers; o->v[MPF_OPARTS] = (uint32_t)s->obj_parts; o->v[MPF_ONODES] = (uint32_t)s->obj_nodes; o->v[MPF_OTESTS] = (uint32_t)s->obj_surface_tests;
    o->v[MPF_ODEC] = (uint32_t)(s->obj_surface_decodes + s->obj_leaf_decodes); o->v[MPF_OVDEC] = (uint32_t)s->obj_vertex_decodes;
    o->v[MPF_REJECTS] = (uint32_t)(s->surface_rejects - s->obj_surface_rejects); o->v[MPF_OREJECTS] = (uint32_t)s->obj_surface_rejects;
    o->v[MPF_XFORMS] = (uint32_t)(s->xf_points + s->xf_vecs);
    o->v[MPF_CLOCKS] = (uint32_t)s->clock_reads;
}
/* after - before, every counter (the struct is unsigned longs only). */
static inline void mp_delta(const bipmove_stats_t *after, const bipmove_stats_t *before, bipmove_stats_t *d) {
    const unsigned long *a = (const unsigned long *)after, *b = (const unsigned long *)before;
    unsigned long *o = (unsigned long *)d;
    for (unsigned i = 0; i < sizeof(*d) / sizeof(unsigned long); i++) o[i] = a[i] - b[i];
}

typedef struct { uint32_t n; uint32_t sum[MPF_N]; mp_vec_t worst; } mp_kind_t;
typedef struct {
    uint32_t n_x10[MK_KINDS];                  /* calls a frame, tenths */
    uint32_t avg_x10[MK_KINDS][MPF_N];         /* per call, tenths (times in us, counts as counts) */
    mp_vec_t worst[MK_KINDS];                  /* the slowest call of the window: all its fields */
    uint16_t frames;
} mp_out_t;
typedef struct {
    mp_kind_t k[MK_KINDS];
    uint16_t frames;
    mp_out_t out;
    uint8_t valid;
} mp_t;

/* One call finished: d has MPF_US and MPF_US_CLIP set by the caller and the rest from mp_from_stats. */
static inline void mp_add(mp_t *m, unsigned kind, const mp_vec_t *d) {
    if (kind >= MK_KINDS) return;
    mp_kind_t *k = &m->k[kind];
    k->n++;
    for (unsigned i = 0; i < MPF_N; i++) k->sum[i] += d->v[i];
    if (d->v[MPF_US] >= k->worst.v[MPF_US]) k->worst = *d;
}
static inline void mp_publish(mp_t *m) {
    const uint32_t frames = m->frames ? m->frames : 1u;
    m->out.frames = (uint16_t)frames;
    for (unsigned c = 0; c < MK_KINDS; c++) {
        const mp_kind_t *k = &m->k[c];
        const uint32_t n = k->n ? k->n : 1u;
        m->out.n_x10[c] = k->n * 10u / frames;
        for (unsigned i = 0; i < MPF_N; i++) m->out.avg_x10[c][i] = k->sum[i] * 10u / n;
        m->out.worst[c] = k->worst;
    }
    m->valid = 1;
    dce_memset(m->k, 0, sizeof(m->k));
    m->frames = 0;
}
static inline void mp_frame_end(mp_t *m) {
    if (++m->frames >= MP_WINDOW) mp_publish(m);
}
/* The time none of the phases account for (support finding, the physics math, the vehicle ignore lookup ...): the call's time less the clip and the four phases. */
static inline uint32_t mp_other_us(const uint32_t us, const uint32_t clip, const uint32_t st, const uint32_t ga, const uint32_t pa, const uint32_t mo) {
    const uint32_t used = clip + st + ga + pa + mo;
    return us > used ? us - used : 0u;
}

#endif
