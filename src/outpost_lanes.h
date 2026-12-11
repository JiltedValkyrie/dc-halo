#ifndef OUTPOST_LANES_H
#define OUTPOST_LANES_H
/* OUTPOST / FIREFIGHT spawn lanes (2026-10-26: "to prevent spawn camping enemies, have the enemies start outside the barrier and come in. Once in from the other side they
 * can't get back out ... if the player gets out, spawn them back inside after 5 seconds ... if an enemy stays outside for too long, kill it (except the initial spawn)").
 *
 * Halo: DCE DEPARTURE throughout: OpenCE has no FIREFIGHT. The one OpenCE rule kept is 'spawn away from the player' (firefight_spawn.h ffsp_pick, which picks among the lanes as it
 * picked among the inside spots). The barrier is the port's (ff_barrier_trace): a body INSIDE cannot go out; a body already outside may move toward the ring and in, so the same wall
 * is one way for an enemy that spawns outside.
 *
 * A LANE is a spawn point beyond the barrier whose walk in is checked: on a BSP arena (level.c firefight_lanes_ensure, once per run, on the first tick with the collision in) 24 angles x 3 rings (FFSR_RING_WU beyond the
 * barrier); a point is valid when the BSP ground is there within FFSR_Z_BAND of the arena's height, the ground follows the way in to FFSR_INSIDE_WU inside the ring with no step over
 * FFSR_STEP_MAX per wu, and a body sphere sweep along it is clear. The nearest valid ring of each angle is that angle's lane. On the plane the lane is the ring FFSR_FLAT_WU beyond
 * the barrier (the floor is the plane). With no lane at all the old inside spawn spots stay in use (level.c logs it once).
 *
 * The timers: an enemy that is outside for FFSR_WALKIN_S without ever having been inside is killed, one that was inside and is outside again for FFSR_OUT_S too (knocked out, or
 * pushed by a blast). Both through the normal death event: the wave counts the kill, no style, no score beyond the wave rule. A flyer (a sentinel) is held in by the barrier and only
 * gets the walk-in limit. The player (and a Chief bot) who is outside for FFSR_PLAYER_BACK_S is put back on his last ground inside: no damage, no death. */
#include <stdint.h>
#include <sh4zam/shz_sh4zam.h>
#include <string.h>
#include "dce_mem.h"

#define FFSR_ANGLES 24
#define FFSR_RINGS 3
#define FFSR_FLAT_WU 4.0f            /* the plane's lane: this far beyond the barrier */
#define FFSR_INSIDE_WU 2.0f          /* a lane's walk in is checked to this far inside the ring, and the goal of a walker is that point */
#define FFSR_Z_BAND 20.0f            /* the lane's ground within this of the arena's height (the cliffs round a plateau are not lanes) */
#define FFSR_STEP_MAX 0.8f           /* the ground may change this much per wu of the way in (about 38 degrees) */
#define FFSR_SWEEP_R 0.35f           /* the body sphere swept along the way in, 0.6 wu over the ground */
#define FFSR_SWEEP_LIFT 0.6f
#define FFSR_WALKIN_S 90.0f          /* never inside yet: the farthest lane is 14 wu from the inside end; the slowest walkers (gameplay.c kind_defs: carrier 0.46 wu/s, hunter 0.55) take 30 s straight, x3 for routes round props and a wave's crowd */
#define FFSR_OUT_S 10.0f             /* inside once and outside again (knocked out): long enough for a blast's push to bring it back, short enough that nothing waits outside for the wave */
#define FFSR_MIN_LANES 8            /* fewer lanes than this and the old baked spots are better: with one lane ffsp_pick returns the same point forever (camping), and a few leave the recent-spot memory (FFSP_RECENT 12) empty of choices */
#define FFSR_GRID_MAX_RADIUS 40.0f   /* the connectivity grid is (2r+3)^2 cells of 3 bytes (r 22: 6.9 KB, r 40: 20 KB), malloc'd for the build only; a wider piece keeps its baked spots */
#define FFSR_PLAYER_BACK_S 5.0f      /* the player (or a bot) outside this long is put back inside (the number) */
#define FFSR_NO_GROUND (-1.0e30f)
static const float ffsr_ring_wu[FFSR_RINGS] = { 3.0f, 7.0f, 12.0f };

typedef struct {
    uint8_t count;
    float p[FFSR_ANGLES][3];         /* the spawn point of each lane (x, y, ground z) */
    float in[FFSR_ANGLES][2];        /* where the walk in ends: FFSR_INSIDE_WU inside the ring, on the same radial */
} ffsr_lanes_t;

/* ground(user, x, y, zc): the height of the first BSP surface under (x, y) from over zc, or FFSR_NO_GROUND. sweep(user, a, b): 1 when a body sphere can go a -> b. */
typedef float (*ffsr_ground_fn)(void *user, float x, float y, float zc);
typedef int (*ffsr_sweep_fn)(void *user, const float a[3], const float b[3]);

static inline float ffsr_absf(float v) { return shz_fabsf(v); }

/* The play area: which cells of a 1 wu grid over the barrier's circle can be walked to from the baked starts (4-connected, ground within FFSR_STEP_MAX between neighbours). A lane whose
 * inside end is not in it leads to ground cut off from the fight (the foot of a plateau's cliff, a rock above the arena, the floor under it): the enemy would walk in and never meet anybody,
 * and nothing would ever kill it. zc: n x n int16 ground in 1/100 wu (INT16_MIN none), reach: n x n flags; n = ffsr_grid_n(radius), the cell (ix, iy) is at (cx + ix - h, cy + iy - h). */
typedef int (*ffsr_joined_fn)(void *user, float x, float y, float z);   /* z: the ground height at the lane's inside end */
static inline int ffsr_grid_h(float radius) { return (int)(radius + 1.0f); }
static inline int ffsr_grid_n(float radius) { return 2 * ffsr_grid_h(radius) + 1; }
static inline unsigned ffsr_flood(int16_t *zc, uint8_t *reach, float cx, float cy, float cz, float radius, ffsr_ground_fn ground, void *user, const float (*seed)[2], unsigned seeds) {
    const int h = ffsr_grid_h(radius), n = 2 * h + 1;
    dce_memset(reach, 0, (size_t)n * (size_t)n);
    for (int iy = 0; iy < n; iy++)
        for (int ix = 0; ix < n; ix++) {
            const float dx = (float)(ix - h), dy = (float)(iy - h);
            int16_t v = (int16_t)(-32768);
            if (shz_vec2_magnitude_sqr(shz_vec2_init(dx, dy)) <= radius * radius) {
                const float z = ground(user, cx + dx, cy + dy, cz);
                if (z > FFSR_NO_GROUND * 0.5f && z - cz < 300.0f && z - cz > -300.0f) v = (int16_t)((z - cz) * 100.0f);
            }
            zc[iy * n + ix] = v;
        }
    unsigned count = 0;
    for (unsigned k = 0; k < seeds; k++) {
        int ix = h + (int)(seed[k][0] - cx + (seed[k][0] >= cx ? 0.5f : -0.5f)), iy = h + (int)(seed[k][1] - cy + (seed[k][1] >= cy ? 0.5f : -0.5f));
        if (ix < 0 || iy < 0 || ix >= n || iy >= n || zc[iy * n + ix] == (int16_t)(-32768) || reach[iy * n + ix]) continue;
        reach[iy * n + ix] = 1; count++;
    }
    const int step = (int)(FFSR_STEP_MAX * 100.0f);
    for (int pass = 0, changed = 1; changed && pass < 4 * n; pass++) {   /* sweeps until nothing new joins (a spiral ramp needs a few) */
        changed = 0;
        for (int iy = 0; iy < n; iy++)
            for (int ix = 0; ix < n; ix++) {
                const int i = iy * n + ix;
                if (reach[i] || zc[i] == (int16_t)(-32768)) continue;
                const int nb[4] = { ix > 0 ? i - 1 : -1, ix + 1 < n ? i + 1 : -1, iy > 0 ? i - n : -1, iy + 1 < n ? i + n : -1 };
                for (int q = 0; q < 4; q++) {
                    const int j = nb[q];
                    if (j < 0 || !reach[j]) continue;
                    const int d = zc[i] - zc[j];
                    if (d <= step && d >= -step) { reach[i] = 1; count++; changed = 1; break; }
                }
            }
    }
    return count;
}
/* 1 when the lane's inside end (x, y at ground height z) is in a reached cell, or next to one at the SAME height (a neighbour whose ground differs from z by more than a step is a cliff or a
 * ledge: the enemy would walk to its foot and never reach anybody, while the kill floor is far under it: the wave could not end). zc: the grid's ground in 1/100 wu relative to cz. */
static inline int ffsr_reached(const int16_t *zc, const uint8_t *reach, float radius, float cx, float cy, float cz, float x, float y, float z) {
    const int h = ffsr_grid_h(radius), n = 2 * h + 1;
    const int ix = h + (int)(x - cx + (x >= cx ? 0.5f : -0.5f)), iy = h + (int)(y - cy + (y >= cy ? 0.5f : -0.5f));
    for (int dy = -1; dy <= 1; dy++)
        for (int dx = -1; dx <= 1; dx++) {
            const int jx = ix + dx, jy = iy + dy;
            if (jx < 0 || jy < 0 || jx >= n || jy >= n || !reach[jy * n + jx]) continue;
            const float dz = cz + (float)zc[jy * n + jx] * 0.01f - z;
            if (dz <= FFSR_STEP_MAX && dz >= -FFSR_STEP_MAX) return 1;
        }
    return 0;
}

/* A BSP arena: the lanes round (cx, cy) at height cz, barrier radius `radius`. Returns the lane count (also lanes->count). cos / sin come from the caller's table-free evaluation. */
static inline unsigned ffsr_build(ffsr_lanes_t *lanes, float cx, float cy, float cz, float radius, ffsr_ground_fn ground, ffsr_sweep_fn sweep, ffsr_joined_fn joined, void *user,
                                  const float cos_t[FFSR_ANGLES], const float sin_t[FFSR_ANGLES]) {
    dce_memset(lanes, 0, sizeof(*lanes));
    for (unsigned k = 0; k < FFSR_ANGLES; k++) {
        const float c = cos_t[k], s = sin_t[k];
        for (unsigned r = 0; r < FFSR_RINGS; r++) {
            const float beyond = ffsr_ring_wu[r], R = radius + beyond;
            const float x = cx + R * c, y = cy + R * s, z = ground(user, x, y, cz);
            if (z <= FFSR_NO_GROUND * 0.5f || ffsr_absf(z - cz) > FFSR_Z_BAND) continue;
            int ok = 1;
            float prev = z, end_z = z;
            for (float d = 1.0f; d <= beyond + FFSR_INSIDE_WU + 0.001f && ok; d += 1.0f) {   /* the way in, a wu at a time */
                const float g = ground(user, cx + (R - d) * c, cy + (R - d) * s, cz);
                if (g <= FFSR_NO_GROUND * 0.5f || ffsr_absf(g - prev) > FFSR_STEP_MAX) ok = 0;
                else { prev = g; end_z = g; }
            }
            if (!ok) continue;
            const float a[3] = { x, y, z + FFSR_SWEEP_LIFT }, b[3] = { cx + (radius - FFSR_INSIDE_WU) * c, cy + (radius - FFSR_INSIDE_WU) * s, end_z + FFSR_SWEEP_LIFT };
            if (!sweep(user, a, b)) continue;
            if (joined && !joined(user, b[0], b[1], end_z)) continue;   /* the inside end must be part of the play area */
            lanes->p[lanes->count][0] = x; lanes->p[lanes->count][1] = y; lanes->p[lanes->count][2] = z;
            lanes->in[lanes->count][0] = b[0]; lanes->in[lanes->count][1] = b[1];
            lanes->count++;
            break;                                             /* the nearest valid ring of this angle */
        }
    }
    return lanes->count;
}

/* The whole decision for a BSP arena piece (level.c firefight_lanes_ensure and the host tests call this one): no lanes for a room (barrier 0: the walls contain the fight, there is no
 * outside to come from), lanes only on ground joined to the play area (ffsr_flood from the baked starts), and none at all below FFSR_MIN_LANES (the old baked spots then stay).
 * zc / reach: ffsr_grid_n(radius)^2 int16 and bytes of the caller's (NULL: no lanes). *why: 0 lanes in use, 1 room, 2 no memory (or too wide a piece), 3 too few lanes. Returns the lane count in use. */
typedef struct { ffsr_ground_fn ground; ffsr_sweep_fn sweep; const int16_t *zc; const uint8_t *reach; float radius, cx, cy, cz; void *user; } ffsr_plan_ctx_t;
static inline float ffsr_plan_ground(void *u, float x, float y, float zc) { const ffsr_plan_ctx_t *c = (const ffsr_plan_ctx_t *)u; return c->ground(c->user, x, y, zc); }
static inline int ffsr_plan_sweep(void *u, const float a[3], const float b[3]) { const ffsr_plan_ctx_t *c = (const ffsr_plan_ctx_t *)u; return c->sweep(c->user, a, b); }
static inline int ffsr_plan_joined(void *u, float x, float y, float z) { const ffsr_plan_ctx_t *c = (const ffsr_plan_ctx_t *)u; return ffsr_reached(c->zc, c->reach, c->radius, c->cx, c->cy, c->cz, x, y, z); }
static inline unsigned ffsr_plan(ffsr_lanes_t *lanes, float cx, float cy, float cz, float radius, int barrier, const float (*starts)[4], unsigned start_count,
                                 ffsr_ground_fn ground, ffsr_sweep_fn sweep, void *user, const float cos_t[FFSR_ANGLES], const float sin_t[FFSR_ANGLES],
                                 int16_t *zc, uint8_t *reach, int *why) {
    dce_memset(lanes, 0, sizeof(*lanes));
    *why = 0;
    if (!barrier) { *why = 1; return 0; }
    if (!zc || !reach || !start_count || radius > FFSR_GRID_MAX_RADIUS) { *why = 2; return 0; }
    float seed[4][2];
    unsigned ns = 0;
    for (; ns < start_count && ns < 4; ns++) { seed[ns][0] = starts[ns][0]; seed[ns][1] = starts[ns][1]; }
    ffsr_flood(zc, reach, cx, cy, cz, radius, ground, user, (const float (*)[2])seed, ns);
    const ffsr_plan_ctx_t ctx = { ground, sweep, zc, reach, radius, cx, cy, cz, user };
    ffsr_lanes_t tmp;
    const unsigned n = ffsr_build(&tmp, cx, cy, cz, radius, ffsr_plan_ground, ffsr_plan_sweep, ffsr_plan_joined, (void *)&ctx, cos_t, sin_t);
    if (n < FFSR_MIN_LANES) { *why = 3; return 0; }
    *lanes = tmp;
    return n;
}

/* The plane: the ring FFSR_FLAT_WU beyond the barrier at floor height `floor_z`. */
static inline unsigned ffsr_build_flat(ffsr_lanes_t *lanes, float cx, float cy, float floor_z, float radius, const float cos_t[FFSR_ANGLES], const float sin_t[FFSR_ANGLES]) {
    dce_memset(lanes, 0, sizeof(*lanes));
    for (unsigned k = 0; k < FFSR_ANGLES; k++) {
        lanes->p[k][0] = cx + (radius + FFSR_FLAT_WU) * cos_t[k]; lanes->p[k][1] = cy + (radius + FFSR_FLAT_WU) * sin_t[k]; lanes->p[k][2] = floor_z;
        lanes->in[k][0] = cx + (radius - FFSR_INSIDE_WU) * cos_t[k]; lanes->in[k][1] = cy + (radius - FFSR_INSIDE_WU) * sin_t[k];
    }
    lanes->count = FFSR_ANGLES;
    return lanes->count;
}

/* The lane whose spawn point is (x, y): its index, -1 none (the spawn z and the walk's goal are looked up by the point the picker chose). */
static inline int ffsr_lane_at(const ffsr_lanes_t *lanes, float x, float y) {
    for (unsigned k = 0; k < lanes->count; k++) if (lanes->p[k][0] == x && lanes->p[k][1] == y) return (int)k;
    return -1;
}

/* One enemy's timer. id: the unit's identity (a new unit in the slot starts fresh); outside: beyond the barrier line; flyer: held in by the barrier, walk-in limit only.
 * Returns 1 when the unit must die. */
typedef struct { uint32_t id; float out_s; uint8_t entered, live; } ffsr_timer_t;
static inline int ffsr_enemy_step(ffsr_timer_t *t, uint32_t id, int outside, int flyer, float dt) {
    if (!t->live || t->id != id) { t->live = 1; t->id = id; t->out_s = 0.0f; t->entered = 0; }
    if (!outside) { t->entered = 1; t->out_s = 0.0f; return 0; }
    t->out_s += dt;
    if (!t->entered) return t->out_s > FFSR_WALKIN_S;
    return !flyer && t->out_s > FFSR_OUT_S;
}

/* The player's (or a bot's) clock: returns 1 once, when he has been outside FFSR_PLAYER_BACK_S, and restarts. */
static inline int ffsr_friend_step(float *out_s, int outside, float dt) {
    if (!outside) { *out_s = 0.0f; return 0; }
    *out_s += dt;
    if (*out_s < FFSR_PLAYER_BACK_S) return 0;
    *out_s = 0.0f;
    return 1;
}
#endif
