/* Destructible props of a hosted arena (the fusion coils of Waterworks).
 *
 * Disc files, next to the arena's other files:
 *   props_<arena>.bin   'DCPR', u32 version 1, u32 row count, then one 36 byte row per prop model:
 *                       model tag, maximum body, hull material, blast falloff / cutoff / lower /
 *                       lo / hi, blast flags (tools/assets/convert_h2bsp.py prop_row).
 *   objcoll_<arena>.pak, objfeat_<arena>.pak
 *                       the same props' solids as placed-scenery collision.
 *
 * Prop n is the n-th object collision instance of any prop model, rows in file order and
 * instances in placement order. The host and every guest build the same table, so n names the
 * same prop on both sides. Health and state are the host's; a guest only learns which are gone. */
#ifndef DCE_MP_PROPS_H
#define DCE_MP_PROPS_H

#include <stdint.h>
#include <sh4zam/shz_sh4zam.h>
#include "objcoll.h"

#define MP_PROPS_MAX 55u
#define MP_PROP_ROWS_MAX 4u
#define MP_PROP_MAGIC 0x52504344u   /* 'DCPR', little endian */
#define MP_PROP_VERSION 1u
#define MP_PROP_NONE (-1)
#define MP_PROP_REACH_MARGIN 0.01f   /* the world trace stopped here: look a hair past */
#define MP_PROP_NEARER_MARGIN 1.0e-3f

typedef struct {
    uint32_t magic;
    uint32_t version;
    uint32_t count;
} mp_prop_header_t;

typedef struct {
    uint32_t tag;
    float max_body;
    uint32_t material;
    float falloff;
    float cutoff;
    float lower;
    float lo;
    float hi;
    uint32_t flags;
} mp_prop_row_t;

typedef struct {
    float health;   /* fraction of the maximum body left */
    int16_t instance;
    int16_t placement;
    uint8_t row;
    uint8_t gone;
    uint8_t pad[2];
} mp_prop_t;

typedef struct {
    mp_prop_row_t rows[MP_PROP_ROWS_MAX];
    mp_prop_t props[MP_PROPS_MAX];
    uint32_t row_count;
    uint32_t count;
} mp_props_t;

static inline void mp_props_clear(mp_props_t *t) {
    t->row_count = 0;
    t->count = 0;
}

/* After objcoll_build: every instance of a prop model becomes a prop, whole. */
static inline void mp_props_bind(mp_props_t *t) {
    t->count = 0;
    for (uint32_t r = 0; r < t->row_count; r++) {
        const int entry = objcoll_find_model(t->rows[r].tag);
        if (entry < 0)
            continue;
        for (unsigned i = 0; i < objcoll_count() && t->count < MP_PROPS_MAX; i++) {
            const objcoll_instance_t *o = objcoll_instance(i);
            if (o->entry != (uint32_t)entry)
                continue;
            mp_prop_t *p = &t->props[t->count++];
            p->health = 1.0f;
            p->instance = (int16_t)i;
            p->placement = (int16_t)o->placement;
            p->row = (uint8_t)r;
            p->gone = 0;
        }
    }
}

static inline void mp_prop_centre(const mp_props_t *t, unsigned n, float out[3]) {
    const objcoll_instance_t *o = objcoll_instance((unsigned)t->props[n].instance);
    for (int k = 0; k < 3; k++)
        out[k] = (o->lo[k] + o->hi[k]) * 0.5f;
}

/* 1 when the segment from + dir * [0, reach] meets the box lo..hi grown by radius. */
static inline int mp_prop_segment_in_box(const float from[3], const float dir[3], float reach,
                                         float radius, const float lo[3], const float hi[3]) {
    float t_in = 0.0f;
    float t_out = reach;
    for (int k = 0; k < 3; k++) {
        const float l = lo[k] - radius;
        const float h = hi[k] + radius;
        if (shz_fabsf(dir[k]) < 1.0e-6f) {
            if (from[k] < l || from[k] > h)
                return 0;
            continue;
        }
        const float inv = shz_invf(dir[k]);
        const float t0 = (l - from[k]) * inv;
        const float t1 = (h - from[k]) * inv;
        t_in = shz_fmaxf(t_in, shz_fminf(t0, t1));
        t_out = shz_fminf(t_out, shz_fmaxf(t0, t1));
    }
    return t_in <= t_out;
}

/* The nearest standing prop a shot (from + dir * [0, max_dist], dir unit) meets no farther than
 * the world surface at max_dist; its distance and the prop, MP_PROP_NONE for none. */
static inline int mp_props_ray(const mp_props_t *t, const float from[3], const float dir[3],
                               float max_dist, float radius, float *dist) {
    const float reach = max_dist + MP_PROP_REACH_MARGIN;
    const float end[3] = { from[0] + dir[0] * reach, from[1] + dir[1] * reach,
                           from[2] + dir[2] * reach };
    int best = MP_PROP_NONE;
    float best_d = max_dist;
    for (unsigned n = 0; n < t->count; n++) {
        const mp_prop_t *p = &t->props[n];
        const objcoll_instance_t *o = objcoll_instance((unsigned)p->instance);
        if (p->gone || o->hidden)
            continue;
        if (!mp_prop_segment_in_box(from, dir, reach, radius, o->lo, o->hi))
            continue;
        const float d = objcoll_trace_entry(p->instance, (int)o->entry, from, end, radius) * reach;
        if (d >= reach || d > best_d + MP_PROP_REACH_MARGIN)
            continue;
        best = (int)n;
        best_d = d;
    }
    if (best == MP_PROP_NONE)
        return MP_PROP_NONE;
    *dist = shz_fmaxf(0.0f, shz_fminf(best_d, max_dist - MP_PROP_NEARER_MARGIN));
    return best;
}

/* A blast's distance to a standing prop: its box, -1 when it is gone. */
static inline float mp_props_distance(const mp_props_t *t, unsigned n, const float p[3]) {
    if (n >= t->count || t->props[n].gone)
        return -1.0f;
    const objcoll_instance_t *o = objcoll_instance((unsigned)t->props[n].instance);
    if (o->hidden)
        return -1.0f;
    return shz_vec3_magnitude(shz_vec3_init(
        shz_fmaxf(shz_fmaxf(o->lo[0] - p[0], p[0] - o->hi[0]), 0.0f),
        shz_fmaxf(shz_fmaxf(o->lo[1] - p[1], p[1] - o->hi[1]), 0.0f),
        shz_fmaxf(shz_fmaxf(o->lo[2] - p[2], p[2] - o->hi[2]), 0.0f)));
}

#endif
