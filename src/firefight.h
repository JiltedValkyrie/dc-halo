/* FIREFIGHT, the arena side (docs/plans/FIREFIGHT.md; piece A). Portable (no KOS), host tested by tests/firefight_test.c; level.c level_firefight hosts it.
 *
 * DEPARTURE, not OpenCE: OpenCE has no Firefight (a Halo 3: ODST idea). The user asked for it (2026-10-24); the lead approved it as an extras mode of the
 * main menu, like DREAMCAST MAGIC. It never touches a campaign save. What it reuses is the real game (actors, weapons, pickups, HUD); what it adds is only
 * this: an arena with no BSP. The world is the analytic function below (a floor plane, a barrier cylinder, a streamed set of props), swept by every
 * coll_trace through collision.c's extra hook, so the player, the actors, the projectiles and the camera all collide with it as with a level.
 *
 * PURGATORY: the arena has no end inside its barrier. Props are not placed by hand: the world is cut into FF_CELL cells and a cell's prop (or none) is a pure
 * function of (seed, cell), so the same seed always builds the same arena, nothing is saved, and only the cells within FF_LIVE_R of the player exist
 * (at most FF_PROPS_MAX, the nearest first). Units are world units (1 wu = 3.05 m). The floor is z = 0. */
#ifndef DCE_FIREFIGHT_H
#define DCE_FIREFIGHT_H

#include <stdint.h>
#include <stddef.h>
#include <math.h>
#include "sh4zam/shz_sh4zam.h"

#define FF_RADIUS 18.0f         /* PURGATORY's barrier: nobody leaves this circle (about 55 m, ten seconds of running); the arena table below has each arena's */
#define FF_CELL 3.0f            /* the prop grid */
#define FF_LIVE_R 9.0f          /* props exist this far from the player */
#define FF_PROPS_MAX 24         /* the live prop budget (24 boxes or cylinders, flat shaded: no VRAM, no model) */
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

enum { FF_PROP_NONE, FF_PROP_CRATE, FF_PROP_PILLAR, FF_PROP_WALL, FF_PROP_SLAB, FF_PROP_KINDS };

typedef struct {
    uint8_t kind;
    float x, y;
    float hx, hy;     /* half extents of a box (a pillar: radius in hx) */
    float h;          /* height above the floor */
    uint32_t colour;  /* 0xRRGGBB */
    uint8_t quarter;  /* the yaw in quarter turns (0..3): a model prop is turned a whole number of quarters, so its box stays an axis aligned box */
    uint8_t mesh;     /* drawn as the host map's own model (ff_props_build sets it for the nearest FF_PROP_MODELS_MAX props of a kind that has one); else a flat primitive */
} ff_prop_t;
#define FF_PROP_MODELS_MAX 12   /* props drawn as real models at once (the triangle budget: 12 x the heaviest host prop, d40 356, b30 208) */
/* What the host's model of a prop kind measures (level.c firefight_load_prop_models, from the model's bind box): valid 0 = no model, the primitive. Half extents of the box in model space (x, y), its height, and where the box's
 * centre sits relative to the model origin. */
typedef struct { uint8_t valid; float hx, hy, h, cx, cy, z0; } ff_model_dim_t;

typedef struct {
    uint32_t seed;
    ff_prop_t prop[FF_PROPS_MAX];
    unsigned count;
    float centre[2];   /* where the set was last built (the player's cell, see ff_props_update) */
    int built;
    ff_model_dim_t dim[FF_PROP_KINDS];   /* the host's models by prop kind (zeroed: none) */
    const ff_arena_t *arena;   /* NULL: PURGATORY (a zeroed world, the host tests) */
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

/* The prop of cell (cx, cy), or kind NONE. The jitter keeps a prop inside its own cell so neighbours never overlap. */
static inline ff_prop_t ff_cell_prop(const ff_arena_t *arena, uint32_t seed, int32_t cx, int32_t cy) {
    ff_prop_t p = { FF_PROP_NONE, 0, 0, 0, 0, 0, 0, 0, 0 };
    const uint32_t h = ff_hash(seed, cx, cy);
    if ((h & 0xffu) >= 115u) return p;                     /* about 45 % of the cells hold a prop */
    const uint32_t k = (h >> 8) & 0xffu;
    const float jx = (float)((h >> 16) & 0xffu) * (1.0f / 255.0f), jy = (float)((h >> 24) & 0xffu) * (1.0f / 255.0f);
    p.x = ((float)cx + 0.15f + 0.7f * jx) * FF_CELL;
    p.y = ((float)cy + 0.15f + 0.7f * jy) * FF_CELL;
    const int turned = (int)((h >> 3) & 1u);                  /* walls lie along x or along y */
    p.quarter = 0;
    if (k < arena->mix[0]) { p.kind = FF_PROP_CRATE; p.hx = p.hy = 0.25f; p.h = 0.5f; p.colour = 0x8a7a5a; }
    else if (k < arena->mix[1]) { p.kind = FF_PROP_PILLAR; p.hx = p.hy = 0.2f; p.h = 1.6f; p.colour = 0x9aa0a8; }
    else if (k < arena->mix[2]) { p.kind = FF_PROP_WALL; p.hx = turned ? 0.15f : 0.9f; p.hy = turned ? 0.9f : 0.15f; p.h = 0.5f; p.colour = 0x707880; }
    else { p.kind = FF_PROP_SLAB; p.hx = p.hy = 0.35f; p.h = 0.28f; p.colour = 0xb09060; }
    p.quarter = (uint8_t)(p.kind == FF_PROP_WALL ? (turned ? 1u : 0u) : ((h >> 5) & 3u));
    if (arena->prop_tint != 1.0f) {   /* the arena's palette: every channel scaled */
        const uint32_t r = (uint32_t)((float)(p.colour >> 16 & 255u) * arena->prop_tint), g = (uint32_t)((float)(p.colour >> 8 & 255u) * arena->prop_tint), b = (uint32_t)((float)(p.colour & 255u) * arena->prop_tint);
        p.colour = r << 16 | g << 8 | b;
    }
    const float cl = FF_CLEAR_R + (p.hx > p.hy ? p.hx : p.hy);
    if (shz_vec2_magnitude_sqr(shz_vec2_init(p.x, p.y)) < cl * cl) { p.kind = FF_PROP_NONE; return p; }
    for (unsigned i = 0; i < FF_RING_ITEMS; i++) {
        float r[2];
        ff_ring_pos(i, arena->ring_r, r);
        const float c = FF_RING_CLEAR + (p.hx > p.hy ? p.hx : p.hy);
        if (shz_vec2_distance_sqr(shz_vec2_init(p.x, p.y), shz_vec2_init(r[0], r[1])) < c * c) { p.kind = FF_PROP_NONE; return p; }
    }
    if (shz_vec2_magnitude_sqr(shz_vec2_init(p.x, p.y)) > (arena->radius - 1.0f) * (arena->radius - 1.0f)) p.kind = FF_PROP_NONE;   /* none against the barrier */
    return p;
}

/* The live set round (px, py): every cell whose prop lies within FF_LIVE_R, the nearest FF_PROPS_MAX kept. Pure of the player's past: the same
 * (seed, position) gives the same set. It is rebuilt only when the player has moved a third of a cell since the last build (ff_props_update). */
static inline void ff_props_build(ff_world_t *w, float px, float py) {
    const int32_t c0x = (int32_t)floorf((px - FF_LIVE_R) / FF_CELL), c1x = (int32_t)floorf((px + FF_LIVE_R) / FF_CELL);
    const int32_t c0y = (int32_t)floorf((py - FF_LIVE_R) / FF_CELL), c1y = (int32_t)floorf((py + FF_LIVE_R) / FF_CELL);
    float dist[FF_PROPS_MAX];
    w->count = 0;
    for (int32_t cy = c0y; cy <= c1y; cy++)
        for (int32_t cx = c0x; cx <= c1x; cx++) {
            const ff_prop_t p = ff_cell_prop(ff_arena_of(w), w->seed, cx, cy);
            if (p.kind == FF_PROP_NONE) continue;
            const float d = shz_vec2_distance_sqr(shz_vec2_init(p.x, p.y), shz_vec2_init(px, py));
            if (d > FF_LIVE_R * FF_LIVE_R) continue;
            unsigned at = w->count;
            if (w->count < FF_PROPS_MAX) w->count++;
            else if (d >= dist[FF_PROPS_MAX - 1]) continue;
            else at = FF_PROPS_MAX - 1;
            while (at > 0 && dist[at - 1] > d) { dist[at] = dist[at - 1]; w->prop[at] = w->prop[at - 1]; at--; }
            dist[at] = d;
            w->prop[at] = p;
        }
    unsigned meshes = 0;   /* the nearest props of a kind the host has a model for become models: the box of the model replaces the primitive's (the same cell, the same place) */
    for (unsigned i = 0; i < w->count && meshes < FF_PROP_MODELS_MAX; i++) {
        ff_prop_t *p = &w->prop[i];
        const ff_model_dim_t *m = &w->dim[p->kind];
        if (!m->valid) continue;
        const int odd = p->quarter & 1;
        p->hx = odd ? m->hy : m->hx; p->hy = odd ? m->hx : m->hy; p->h = m->h;
        if (p->kind == FF_PROP_PILLAR) p->hx = p->hy = p->hx > p->hy ? p->hx : p->hy;   /* a cylinder: the larger half extent */
        p->mesh = 1;
        meshes++;
    }
    w->centre[0] = px; w->centre[1] = py;
    w->built = 1;
}
static inline void ff_props_update(ff_world_t *w, float px, float py) {
    if (!w->built || shz_vec2_distance_sqr(shz_vec2_init(px, py), shz_vec2_init(w->centre[0], w->centre[1])) > (FF_CELL / 3.0f) * (FF_CELL / 3.0f)) ff_props_build(w, px, py);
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

/* The nearest hit of a sphere of `radius` swept a -> b against the world: the floor, the barrier from inside, and the live props (each grown by the radius:
 * a box by an axis aligned margin, a cylinder by its radius). Returns 1 and fills hit. The corner rounding of a swept sphere on a box is dropped (an
 * expanded box is a little generous at its corners, the right side to err on for a body that must not clip a crate). */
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
        if (p->kind == FF_PROP_PILLAR) {
            const float rr = p->hx + radius;
            const float dx = b[0] - a[0], dy = b[1] - a[1], ox = a[0] - p->x, oy = a[1] - p->y;
            const shz_vec2_t vo = shz_vec2_init(ox, oy), vd = shz_vec2_init(dx, dy);
            const float qa = shz_vec2_magnitude_sqr(vd), c = shz_vec2_magnitude_sqr(vo) - rr * rr;
            if (a[2] >= p->h + radius && b[2] >= p->h + radius) continue;   /* above it the whole way */
            if (qa < 1e-12f || c <= 0.0f) continue;        /* not moving across, or already inside */
            const float qb = 2.0f * shz_vec2_dot(vo, vd), disc = qb * qb - 4.0f * qa * c;
            if (disc <= 0.0f || qb >= 0.0f) continue;
            const float t = (-qb - shz_sqrtf(disc)) / (2.0f * qa);
            if (t <= 0.0f || t >= hit->fraction) continue;
            const float z = a[2] + (b[2] - a[2]) * t;
            if (z >= p->h + radius) continue;               /* it passes over the top */
            const float hx = ox + dx * t, hy = oy + dy * t, len = shz_sqrtf(shz_vec2_magnitude_sqr(shz_vec2_init(hx, hy)));   /* shz_sqrtf: 0 stays 0 */
            hit->fraction = t;
            hit->normal[0] = len > 1e-6f ? hx / len : 1.0f; hit->normal[1] = len > 1e-6f ? hy / len : 0.0f; hit->normal[2] = 0.0f;
            found = 1;
            continue;
        }
        const float lo[3] = { p->x - p->hx - radius, p->y - p->hy - radius, -1e3f }, hi[3] = { p->x + p->hx + radius, p->y + p->hy + radius, p->h + radius };
        if (ff_ray_box(a, b, lo, hi, &h) && h.fraction < hit->fraction) { *hit = h; found = 1; }
    }
    return found;
}

/* The floor height under (x, y): the top of a prop the point is over, else 0. Used by nothing in A that collides (the traces above do it); the draw and the
 * pickups' resting height read it. */
static inline float ff_floor_at(const ff_world_t *w, float x, float y) {
    float z = 0.0f;
    for (unsigned i = 0; i < w->count; i++) {
        const ff_prop_t *p = &w->prop[i];
        if (p->kind == FF_PROP_PILLAR) {
            if (shz_vec2_distance_sqr(shz_vec2_init(x, y), shz_vec2_init(p->x, p->y)) < p->hx * p->hx && p->h > z) z = p->h;
        } else if (fabsf(x - p->x) < p->hx && fabsf(y - p->y) < p->hy && p->h > z) z = p->h;
    }
    return z;
}

/* The barrier's opacity 0..1 for a point at radius r from the axis: nothing beyond FF_BARRIER_FADE of the edge, quadratic towards it (the draw scales it). */
static inline float ff_barrier_alpha(const ff_arena_t *arena, float r) {
    const float d = arena->radius - r;
    if (d >= FF_BARRIER_FADE) return 0.0f;
    if (d <= 0.0f) return 1.0f;
    const float k = 1.0f - d * (1.0f / FF_BARRIER_FADE);
    return k * k;
}

#endif
