/* FIREFIGHT, the arena side (docs/plans/FIREFIGHT.md; piece A). Portable (no KOS), host tested by tests/firefight_test.c; level.c level_firefight hosts it.
 *
 * DEPARTURE, not OpenCE: OpenCE has no Firefight (a Halo 3: ODST idea). The user asked for it (2026-10-24); the lead approved it as an extras mode of the
 * main menu, like DREAMCAST MAGIC. It never touches a campaign save. What it reuses is the real game (actors, weapons, pickups, HUD); what it adds is only
 * this: an arena with no BSP. The world is the analytic function below (a floor plane, a barrier cylinder) plus the props (real meshes with their CE collision tags, below), swept by every
 * coll_trace through collision.c's extra hook, so the player, the actors, the projectiles and the camera all collide with it as with a level.
 *
 * PURGATORY: the arena has no end inside its barrier. Props are not placed by hand: the world is cut into FF_CELL cells and a cell's prop (or none) is a pure
 * function of (seed, cell, the host's kinds), so the same seed always builds the same arena and nothing is saved; the live ones are the nearest inside a triangle budget. Units are world units (1 wu = 3.05 m). The floor is z = 0. */
#ifndef DCE_FIREFIGHT_H
#define DCE_FIREFIGHT_H

#include <stdint.h>
#include <stddef.h>
#include <math.h>
#include "sh4zam/shz_sh4zam.h"

#define FF_RADIUS 18.0f         /* PURGATORY's barrier: nobody leaves this circle (about 55 m, ten seconds of running); the arena table below has each arena's */
#define FF_CELL 3.0f            /* the prop grid */
#define FF_CLEAR_R 3.0f         /* no prop within this of the start */
#define FF_RING_R 5.0f          /* the weapon ring */
#define FF_RING_CLEAR 0.9f      /* no prop within this of a ring item */
#define FF_RING_INNER 12        /* the inner ring: 8 weapons, frag, plasma grenade, 2 health */
#define FF_RING_OUTER 8         /* the outer ring: one ammo box per weapon kind that has a magazine (ammo for the guns on the inner ring) */
#define FF_RING_ITEMS (FF_RING_INNER + FF_RING_OUTER)
#define FF_BARRIER_FADE 3.0f    /* the barrier shows within this of its edge */

/* The arenas (user 2026-10-25): one table, the FIREFIGHT page's ARENA row. PURGATORY is the first arena (white floor, R 18); TERMINUS the second (a smaller, darker ruin). Everything an arena changes is here:
 * the barrier radius, the weapon ring and spawn circle radii, the prop mix (the cumulative thresholds out of 255 of crate, pillar, wall, the rest slab) and colours, the floor, rim and barrier tints, the gravity scale
 * (piece T2: 1.0 is the Halo constant) and whether wave 10 is MAYHEM (piece T3). DEPARTURE, not OpenCE. */
enum { FF_ARENA_PURGATORY, FF_ARENA_TERMINUS, FF_ARENAS };
typedef struct {
    const char *name;
    float radius, ring_r, spawn_r;       /* barrier; weapon ring; the circle enemies appear on (waves) */
    uint8_t mix[3];                      /* crate < mix[0] <= pillar < mix[1] <= wall < mix[2] <= slab, of the cell's byte */
    float prop_tint;                     /* x the prop colours (1 = as PURGATORY's) */
    float floor_rgb[3], rim_rgb[3], barrier_rgb[3];
    float gravity_scale;                 /* OpenCE global_gravity (physics.c:287) x this */
    uint8_t mayhem;                      /* wave 10 is MAYHEM */
} ff_arena_t;
static const ff_arena_t ff_arenas[FF_ARENAS] = {
    { "PURGATORY", 18.0f, 5.0f, 14.0f, { 90, 150, 205 }, 1.0f, { 1.00f, 1.00f, 1.00f }, { 0.86f, 0.88f, 0.92f }, { 0.30f, 0.62f, 1.00f }, 1.0f, 0 },
    { "TERMINUS", 14.0f, 4.0f, 11.0f, { 55, 120, 200 }, 0.55f, { 0.22f, 0.26f, 0.34f }, { 0.04f, 0.05f, 0.08f }, { 1.00f, 0.35f, 0.45f }, 0.5f, 1 },
};

/* ---- the props (P70, Halo: DCE DEPARTURE, not OpenCE: OpenCE has no Firefight) ----
 * Every prop is a real mesh of the host map (level.c firefight_load_prop_models: a table of CE scenery / device models per host, each with its OpenCE collision tag in the map's
 * objcoll.pak) and its collision is that tag (objcoll_trace, physics/collision_models.c), not a box. The kinds are slots 1 .. FF_KINDS_MAX - 1 of ff_world_t.kind (0 is "none"); a slot
 * whose model or collision tag is missing stays invalid and is never placed, so there is no primitive to draw and nothing invisible to hit. The whole arena is placed once
 * (ff_props_place: the cell hash of the seed, pruned for overlap and for the heavy kinds); ff_props_update then decides which of them are LIVE (drawn and solid): nearest first
 * inside a triangle budget, with hysteresis so a prop does not pop in and out while the player walks. */
#define FF_KINDS_MAX 16
#define FF_PROP_NONE 0
#define FF_PROP_KINDS FF_KINDS_MAX

typedef struct {
    uint8_t valid;
    uint8_t heavy;        /* at most FF_HEAVY_MAX of these in an arena (a 1000 triangle generator, the uplink) */
    uint8_t weight;       /* the share of a cell's pick, of the valid kinds' sum */
    uint16_t tris;        /* the model's triangles (models.json), what the live budget counts */
    float hx, hy, h;      /* half extents of the model's bind box (model space, x then y) and its height */
    float cx, cy, z0;     /* the box centre relative to the model origin, and the model's lowest z */
    float roll;           /* radians about the model's x axis, applied before the yaw (a wreck on its side); hx, hy, h, cx, cy, z0 are already of the rolled box */
    uint8_t box_only;     /* no OpenCE collision tag: a ray meets the box too (a vehicle wreck) */
} ff_kind_t;

typedef struct {
    uint8_t kind;         /* 0 none, else the slot in ff_world_t.kind */
    uint8_t live;         /* drawn and solid now */
    int16_t inst;         /* its objcoll instance (level.c), -1 none */
    float x, y;           /* the bind box centre */
    float yaw;            /* radians, any angle: the collision tag turns with the mesh */
    float hx, hy;         /* half extents of the turned footprint (the axis aligned bound), what clearances read */
    float h;              /* height above the floor */
} ff_prop_t;

#define FF_PROPS_ALL 128        /* every prop of the arena (R 18 holds about 60) */
#define FF_PROPS_MAX 28         /* live at once (the placement slots) */
#define FF_HEAVY_MAX 2
#define FF_LIVE_TRIS 3000       /* the triangle budget of the live props */
#define FF_LIVE_ENTER 0.85f     /* a prop becomes live while the running sum is under this share of the budget ... */
#define FF_LIVE_KEEP 1.20f      /* ... and stays live while it is under this share: the gap is the hysteresis */
#define FF_LIVE_PROTECT 4.0f    /* wu: a prop this close is always live (and solid), whatever the budget */

typedef struct {
    uint32_t seed;
    ff_kind_t kind[FF_KINDS_MAX];
    ff_prop_t prop[FF_PROPS_ALL];
    unsigned count;                 /* placed (ff_props_place) */
    unsigned live_count, live_tris;
    float centre[2];                /* where the live set was last chosen */
    int placed, chosen;
    const ff_arena_t *arena;        /* NULL: PURGATORY (a zeroed world, the host tests) */
} ff_world_t;
static inline const ff_arena_t *ff_arena_of(const ff_world_t *w) { return w->arena ? w->arena : &ff_arenas[FF_ARENA_PURGATORY]; }


/* One avalanche of (seed, cx, cy): a 32 bit hash with no state. */
static inline uint32_t ff_hash(uint32_t seed, int32_t cx, int32_t cy) {
    uint32_t h = seed ^ 0x9e3779b9u;
    h ^= (uint32_t)cx * 0x85ebca6bu; h ^= h >> 13; h *= 0xc2b2ae35u;
    h ^= (uint32_t)cy * 0x27d4eb2fu; h ^= h >> 15; h *= 0x165667b1u;
    h ^= h >> 16;
    return h;
}

/* The ring item i (0 .. FF_RING_ITEMS - 1) on the floor: x, y. Evenly spaced, the first at angle 0. */
static inline void ff_ring_pos(unsigned i, float ring_r, float out[2]) {
    const int outer = i >= FF_RING_INNER;   /* the ammo ring: 1.6 wu further out, a half step round so a box sits between two inner items */
    const float a = outer ? ((float)(i - FF_RING_INNER) + 0.5f) * (6.2831853f / (float)FF_RING_OUTER) : (float)i * (6.2831853f / (float)FF_RING_INNER);
    const float r = outer ? ring_r + 1.6f : ring_r;
    const shz_sincos_t sc = shz_sincosf(a);
    out[0] = r * sc.cos;
    out[1] = r * sc.sin;
}

/* The prop of cell (cx, cy), or kind NONE: a pure function of (seed, cell, the valid kinds). The jitter keeps a prop's centre inside its own cell; ff_props_place prunes the overlaps. */
static inline ff_prop_t ff_cell_prop(const ff_world_t *w, int32_t cx, int32_t cy) {
    ff_prop_t p;
    p.kind = FF_PROP_NONE; p.live = 0; p.inst = -1; p.x = p.y = p.yaw = p.hx = p.hy = p.h = 0.0f;
    const ff_arena_t *arena = ff_arena_of(w);
    unsigned total = 0;
    for (unsigned k = 1; k < FF_KINDS_MAX; k++) if (w->kind[k].valid) total += w->kind[k].weight;
    if (!total) return p;
    const uint32_t h = ff_hash(w->seed, cx, cy), h2 = ff_hash(w->seed ^ 0xa3c59ac3u, cx, cy);
    if ((h & 0xffu) >= 100u) return p;                     /* about 39 % of the cells hold a prop */
    unsigned pick = (((h >> 8) & 0xffu) * total) >> 8;
    unsigned kind = 0;
    for (unsigned k = 1; k < FF_KINDS_MAX; k++) {
        if (!w->kind[k].valid) continue;
        kind = k;
        if (pick < w->kind[k].weight) break;
        pick -= w->kind[k].weight;
    }
    const ff_kind_t *kd = &w->kind[kind];
    const float jx = (float)((h >> 16) & 0xffu) * (1.0f / 255.0f), jy = (float)((h >> 24) & 0xffu) * (1.0f / 255.0f);
    p.x = ((float)cx + 0.15f + 0.7f * jx) * FF_CELL;
    p.y = ((float)cy + 0.15f + 0.7f * jy) * FF_CELL;
    p.yaw = (float)(h2 & 0xffffu) * (6.2831853f / 65536.0f);
    const shz_sincos_t sc = shz_sincosf(p.yaw);
    const float ac = fabsf(sc.cos), as = fabsf(sc.sin);
    p.hx = ac * kd->hx + as * kd->hy;
    p.hy = as * kd->hx + ac * kd->hy;
    p.h = kd->h;
    p.kind = (uint8_t)kind;
    const float cl = FF_CLEAR_R + (p.hx > p.hy ? p.hx : p.hy);
    if (shz_vec2_magnitude_sqr(shz_vec2_init(p.x, p.y)) < cl * cl) { p.kind = FF_PROP_NONE; return p; }
    for (unsigned i = 0; i < FF_RING_ITEMS; i++) {
        float r[2];
        ff_ring_pos(i, arena->ring_r, r);
        const float c = FF_RING_CLEAR + (p.hx > p.hy ? p.hx : p.hy);
        if (shz_vec2_distance_sqr(shz_vec2_init(p.x, p.y), shz_vec2_init(r[0], r[1])) < c * c) { p.kind = FF_PROP_NONE; return p; }
    }
    const float edge = arena->radius - 1.0f - (p.hx > p.hy ? p.hx : p.hy);   /* the whole footprint inside the barrier, a metre to spare */
    if (edge < 0.0f || shz_vec2_magnitude_sqr(shz_vec2_init(p.x, p.y)) > edge * edge) p.kind = FF_PROP_NONE;
    return p;
}

/* Places every prop of the arena, once the kinds are known (level.c, after the models are loaded): the cells inside the barrier, row by row, so the first of two overlapping props wins
 * (their footprints' circles); at most FF_HEAVY_MAX heavy ones. Deterministic in (seed, kinds). Nothing is live yet. */
static inline void ff_props_place(ff_world_t *w) {
    const ff_arena_t *arena = ff_arena_of(w);
    const int32_t n = (int32_t)ceilf(arena->radius / FF_CELL) + 1;
    unsigned heavy = 0;
    w->count = 0; w->live_count = w->live_tris = 0; w->chosen = 0;
    for (int32_t cy = -n; cy <= n; cy++)
        for (int32_t cx = -n; cx <= n; cx++) {
            ff_prop_t p = ff_cell_prop(w, cx, cy);
            if (p.kind == FF_PROP_NONE || w->count >= FF_PROPS_ALL) continue;
            if (w->kind[p.kind].heavy && heavy >= FF_HEAVY_MAX) continue;
            const float ra = p.hx > p.hy ? p.hx : p.hy;
            int clash = 0;
            for (unsigned i = 0; i < w->count && !clash; i++) {
                const float rb = w->prop[i].hx > w->prop[i].hy ? w->prop[i].hx : w->prop[i].hy, r = ra + rb;
                clash = shz_vec2_distance_sqr(shz_vec2_init(p.x, p.y), shz_vec2_init(w->prop[i].x, w->prop[i].y)) < r * r;
            }
            if (clash) continue;
            heavy += w->kind[p.kind].heavy != 0;
            w->prop[w->count++] = p;
        }
    w->placed = 1;
}

/* Chooses the live props round (px, py): nearest first, while the running triangle sum fits (FF_LIVE_ENTER of the budget for a prop that is not live yet, FF_LIVE_KEEP for one that is, so
 * the edge of the set does not flicker as the player stands or walks on it); everything within FF_LIVE_PROTECT is live whatever the sum (solid ground for the player). Stops at the first
 * prop that does not fit (nearest first stays true). Runs when the player has moved a third of a cell since the last choice. Returns 1 when any prop changed state, so the caller
 * (level.c) shows or hides the objcoll instances. */
static inline int ff_props_update(ff_world_t *w, float px, float py) {
    if (!w->placed) return 0;
    if (w->chosen && shz_vec2_distance_sqr(shz_vec2_init(px, py), shz_vec2_init(w->centre[0], w->centre[1])) <= (FF_CELL / 3.0f) * (FF_CELL / 3.0f)) return 0;
    unsigned order[FF_PROPS_ALL];
    float dist[FF_PROPS_ALL];
    unsigned n = w->count;
    for (unsigned i = 0; i < n; i++) {
        const float d = shz_vec2_distance_sqr(shz_vec2_init(w->prop[i].x, w->prop[i].y), shz_vec2_init(px, py));
        unsigned at = i;
        while (at > 0 && dist[at - 1] > d) { dist[at] = dist[at - 1]; order[at] = order[at - 1]; at--; }
        dist[at] = d; order[at] = i;
    }
    unsigned live = 0, tris = 0;
    int changed = 0, open = 1;
    for (unsigned k = 0; k < n; k++) {
        ff_prop_t *p = &w->prop[order[k]];
        const unsigned t = w->kind[p->kind].tris;
        const float limit = (float)FF_LIVE_TRIS * (p->live ? FF_LIVE_KEEP : FF_LIVE_ENTER);
        int on = 0;
        if (dist[k] <= FF_LIVE_PROTECT * FF_LIVE_PROTECT) on = 1;
        else if (open && live < FF_PROPS_MAX && (float)(tris + t) <= limit) on = 1;
        else open = 0;
        if (on) { live++; tris += t; }
        if (on != p->live) { p->live = (uint8_t)on; changed = 1; }
    }
    w->live_count = live; w->live_tris = tris;
    w->centre[0] = px; w->centre[1] = py;
    w->chosen = 1;
    return changed;
}


/* ---- the sweep (collision.c coll_extra_fn) ---- */
typedef struct { float fraction; float normal[3]; } ff_hit_t;

/* A point a -> b against the box [lo, hi] (the slab method). Returns 1 and the entry fraction in (0, 1) with the face normal when the segment enters it
 * from outside; a segment that starts inside, or never gets in, is a miss (the body is then free to leave, as coll_trace treats a start in solid). */
static inline int ff_ray_box(const float a[3], const float b[3], const float lo[3], const float hi[3], ff_hit_t *hit) {
    float t0 = 0.0f, t1 = 1.0f, nrm[3] = { 0, 0, 0 };
    int inside = 1;
    for (int i = 0; i < 3; i++) {
        const float d = b[i] - a[i];
        if (a[i] <= lo[i] || a[i] >= hi[i]) inside = 0;
        if (fabsf(d) < 1e-9f) {
            if (a[i] <= lo[i] || a[i] >= hi[i]) return 0;
            continue;
        }
        float ta = (lo[i] - a[i]) / d, tb = (hi[i] - a[i]) / d, sign = -1.0f;
        if (ta > tb) { const float s = ta; ta = tb; tb = s; sign = 1.0f; }
        if (ta > t0) { t0 = ta; nrm[0] = nrm[1] = nrm[2] = 0.0f; nrm[i] = sign; }
        if (tb < t1) t1 = tb;
        if (t0 > t1) return 0;
    }
    if (inside || t0 <= 0.0f || t0 >= 1.0f) return 0;
    hit->fraction = t0;
    hit->normal[0] = nrm[0]; hit->normal[1] = nrm[1]; hit->normal[2] = nrm[2];
    return 1;
}

/* A segment a -> b against the box [lo, hi] for a body: like ff_ray_box, but a body that touches a face and moves into it is stopped at once (fraction 0) instead of slipping in, and a body that is
 * already inside (a prop that came up round it, a spawn on one) may only move out: motion that goes deeper along the nearest face is stopped, motion that leaves is free. Without this a mover that
 * stops a hair inside a face creeps through a solid a little each step (measured on the CE collision tags in the fallback mover: tests/firefight_props_collide_test.c). */
static inline int ff_box_sweep(const float a[3], const float b[3], const float lo[3], const float hi[3], ff_hit_t *hit) {
    const float eps = 1e-4f;
    int inside = 1;
    for (int i = 0; i < 3; i++) if (!(a[i] > lo[i] + eps && a[i] < hi[i] - eps)) inside = 0;
    if (inside) {
        float best = 1e30f, n[3] = { 0, 0, 0 };
        for (int i = 0; i < 3; i++) {
            const float dl = a[i] - lo[i], dh = hi[i] - a[i];
            if (dl < best) { best = dl; n[0] = n[1] = n[2] = 0.0f; n[i] = -1.0f; }
            if (dh < best) { best = dh; n[0] = n[1] = n[2] = 0.0f; n[i] = 1.0f; }
        }
        if ((b[0] - a[0]) * n[0] + (b[1] - a[1]) * n[1] + (b[2] - a[2]) * n[2] >= -1e-7f) return 0;   /* leaving: free */
        hit->fraction = 0.0f; hit->normal[0] = n[0]; hit->normal[1] = n[1]; hit->normal[2] = n[2];
        return 1;
    }
    float t0 = -1e9f, t1 = 1.0f, nrm[3] = { 0, 0, 0 };
    for (int i = 0; i < 3; i++) {
        const float d = b[i] - a[i];
        if (fabsf(d) < 1e-9f) {
            if (a[i] <= lo[i] + eps || a[i] >= hi[i] - eps) return 0;   /* beside the box and not moving across it */
            continue;
        }
        float ta = (lo[i] - a[i]) / d, tb = (hi[i] - a[i]) / d, sign = -1.0f;
        if (ta > tb) { const float s = ta; ta = tb; tb = s; sign = 1.0f; }
        if (ta > t0) { t0 = ta; nrm[0] = nrm[1] = nrm[2] = 0.0f; nrm[i] = sign; }
        if (tb < t1) t1 = tb;
        if (t0 > t1) return 0;
    }
    if (t1 <= 0.0f || t0 >= 1.0f) return 0;   /* behind it, or short of it */
    hit->fraction = t0 > 0.0f ? t0 : 0.0f;
    hit->normal[0] = nrm[0]; hit->normal[1] = nrm[1]; hit->normal[2] = nrm[2];
    return 1;
}

#define FF_PROP_RAY_R 0.1f   /* a trace thinner than this (a bullet, a sight line) is a ray: level.c asks the prop's CE collision tag (a box_only kind, a vehicle wreck, has none: its box); a body (the player, an actor, a grenade, the camera) hits the box below */

/* A body's sweep against one live prop: its bind box turned by the yaw (the CE tag's bounds, centred on the prop's spot), from the floor up, grown by the radius. Returns 1 and fills hit (world normal). */
static inline int ff_prop_trace(const ff_prop_t *p, const ff_kind_t *kd, const float a[3], const float b[3], float radius, ff_hit_t *hit) {
    const shz_sincos_t sc = shz_sincosf(p->yaw);
    const float ax = a[0] - p->x, ay = a[1] - p->y, bx = b[0] - p->x, by = b[1] - p->y;
    const float la[3] = { sc.cos * ax + sc.sin * ay, -sc.sin * ax + sc.cos * ay, a[2] }, lb[3] = { sc.cos * bx + sc.sin * by, -sc.sin * bx + sc.cos * by, b[2] };
    const float lo[3] = { -kd->hx - radius, -kd->hy - radius, -1e3f }, hi[3] = { kd->hx + radius, kd->hy + radius, kd->h + radius };
    ff_hit_t h;
    if (!ff_box_sweep(la, lb, lo, hi, &h)) return 0;
    hit->fraction = h.fraction;
    hit->normal[0] = sc.cos * h.normal[0] - sc.sin * h.normal[1];
    hit->normal[1] = sc.sin * h.normal[0] + sc.cos * h.normal[1];
    hit->normal[2] = h.normal[2];
    return 1;
}

/* The nearest hit of a sphere of `radius` swept a -> b against the arena's own shapes: the floor, the barrier from inside and, for a body (radius FF_PROP_RAY_R or more), the live props' boxes.
 * Returns 1 and fills hit. A ray (a bullet) meets the props' CE collision tags instead: level.c firefight_extra_trace asks objcoll_trace for it. */
static inline int ff_trace(const ff_world_t *w, const float a[3], const float b[3], float radius, ff_hit_t *hit) {
    hit->fraction = 1.0f; hit->normal[0] = hit->normal[1] = 0.0f; hit->normal[2] = 1.0f;
    int found = 0;
    /* the floor: the sphere centre may not go below `radius`. A body already at or under it that moves down stops there at once (it cannot fall through). */
    if (b[2] < a[2] && b[2] < radius) {
        float f = a[2] <= radius + 1e-5f ? 0.0f : (a[2] - radius) / (a[2] - b[2]);
        if (f < 1.0f) { hit->fraction = f; hit->normal[0] = hit->normal[1] = 0.0f; hit->normal[2] = 1.0f; found = 1; }
    }
    /* the barrier: the centre stays within FF_RADIUS - radius of the axis; the normal faces the arena. */
    {
        const float lim = ff_arena_of(w)->radius - radius, lim2 = lim * lim;
        const float dx = b[0] - a[0], dy = b[1] - a[1];
        const shz_vec2_t va = shz_vec2_init(a[0], a[1]), vd = shz_vec2_init(dx, dy);
        const float qa = shz_vec2_magnitude_sqr(vd), c = shz_vec2_magnitude_sqr(va) - lim2;
        if (qa > 1e-12f && shz_vec2_magnitude_sqr(shz_vec2_init(b[0], b[1])) > lim2) {
            const float qb = 2.0f * shz_vec2_dot(va, vd), disc = qb * qb - 4.0f * qa * c;
            float t = 0.0f;
            if (c >= 0.0f) t = 0.0f;                       /* already outside: stop, the slide pushes along the wall */
            else if (disc > 0.0f) t = (-qb + shz_sqrtf(disc)) / (2.0f * qa);
            if (t < hit->fraction && t >= 0.0f && t < 1.0f) {
                const float px = a[0] + dx * t, py = a[1] + dy * t, len = shz_sqrtf(shz_vec2_magnitude_sqr(shz_vec2_init(px, py)));   /* shz_sqrtf: 0 stays 0 */
                hit->fraction = t;
                hit->normal[0] = len > 1e-6f ? -px / len : 0.0f; hit->normal[1] = len > 1e-6f ? -py / len : 0.0f; hit->normal[2] = 0.0f;
                found = 1;
            }
        }
    }
    for (unsigned i = 0; i < w->count; i++) {
            const ff_prop_t *p = &w->prop[i];
            ff_hit_t h;
            if (radius < FF_PROP_RAY_R && !w->kind[p->kind].box_only) continue;   /* a ray meets a tagged prop's CE collision tag instead */
            if (p->live && ff_prop_trace(p, &w->kind[p->kind], a, b, radius, &h) && h.fraction < hit->fraction) { *hit = h; found = 1; }
        }
    return found;
}

/* The floor height under (x, y): 0 (the arena floor is the plane z = 0). The props are not stood on here any more: their collision is the CE tag (objcoll), whose top the mover walks on. The draw and
 * the pickups' resting height read it. */
static inline float ff_floor_at(const ff_world_t *w, float x, float y) { (void)w; (void)x; (void)y; return 0.0f; }

/* The barrier's opacity 0..1 for a point at radius r from the axis: nothing beyond FF_BARRIER_FADE of the edge, quadratic towards it (the draw scales it). */
static inline float ff_barrier_alpha(const ff_arena_t *arena, float r) {
    const float d = arena->radius - r;
    if (d >= FF_BARRIER_FADE) return 0.0f;
    if (d <= 0.0f) return 1.0f;
    const float k = 1.0f - d * (1.0f / FF_BARRIER_FADE);
    return k * k;
}

#endif
