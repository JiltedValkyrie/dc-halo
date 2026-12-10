/* FIREFIGHT / OUTPOST vehicles (FFVEH, docs: <patches>/9c_ffveh_plan.md). Halo: DCE DEPARTURE, not OpenCE: OpenCE has no Firefight; the campaign is untouched.
 * design decision (2026-10-25, via the lead):
 *   - the friendly Warthog spawns near the player at the start of every run, and again at a wave BREAK if it was destroyed or abandoned (so it is always there);
 *   - COVENANT side only, waves 4 and 8: one Ghost, driven by an elite or a jackal (P4's ground driver); after its driver dies it is a prize anyone may board.
 *     A host without the Ghost (d40, ffmaw), or a full table, gets FFVH_GHOST_INFANTRY more units on that wave instead (no new assets);
 *   - wave 10 MAYHEM adds nothing; the FLOOD side has the Warthog only.
 * The pure rules only (spawn point, the BREAK rules, the Ghost wave); level.c firefight_vehicles_* acts on them. Host tested by tests/firefight_vehicles_test.c. */
#ifndef DCE_FIREFIGHT_VEHICLES_H
#define DCE_FIREFIGHT_VEHICLES_H

#include <stdint.h>
#include "firefight.h"
#include "firefight_waves.h"

#define FFVH_CAP 3                 /* live vehicles: the Warthog and at most two Ghosts (wave 4's prize may live on into wave 8) */
#define FFVH_RING_K 0.55f          /* the spawn candidates stand on this fraction of the barrier radius (PURGATORY 9.9 wu, TERMINUS 7.7): inside the barrier, outside the weapon ring;
                                    * a second ring at FFVH_RING_K2 when the first has no clear point */
#define FFVH_RING_K2 0.72f
#define FFVH_CANDIDATES 12
#define FFVH_CLEAR_WU 1.5f         /* no prop within this of the spawn point (the Warthog: bounding radius 1.1 wu, about 2 wu long) */
#define FFVH_OTHER_WU 6.0f         /* nor another vehicle */
#define FFVH_PLAYER_WU 6.0f        /* the Warthog: at least this far from the player (it drops in beside him, not on him) */
#define FFVH_GHOST_PLAYER_WU 10.0f /* a Ghost: at least this far */
#define FFVH_GHOST_INFANTRY 3u
#define FFVH_UPRIGHT_K 0.5f        /* up.k below this: upside down or on its side, unusable */
#define FFVH_NOTICE_S 6.0f         /* WARTHOG INBOUND: the HUD line stays this long (her first playtest, 2026-10-25: "I never saw a warthog spawn") */
#define FFVH_REMIND_LAST_WAVE 3    /* the line comes back at the start of waves 2 .. this one while nobody sits in the Warthog */

/* 1 when no placed prop of the arena (ff_props_place: every prop of the seed, so it holds wherever the player is) comes within `clear` of (x, y), by its turned footprint. */
static inline int ffvh_spot_clear(const ff_world_t *w, float x, float y, float clear) {
    for (unsigned i = 0; i < w->count; i++) {   /* the placed props (ff_props_place), live or not: they are solid whenever the player comes near */
        const ff_prop_t *p = &w->prop[i];
        const float r = clear + (p->hx > p->hy ? p->hx : p->hy);
        if (shz_vec2_distance_sqr(shz_vec2_init(p->x, p->y), shz_vec2_init(x, y)) < r * r) return 0;
    }
    return 1;
}

/* A spawn point: FFVH_CANDIDATES angles on the FFVH_RING_K ring (then FFVH_RING_K2), from an angle seeded by the arena seed and `salt` (the same run, the same points). A candidate is
 * clear of props (FFVH_CLEAR_WU), at least min_player from the player and FFVH_OTHER_WU from every other live vehicle. nearest: the clear candidate nearest the
 * player (the Warthog), else the first clear one round the ring (a Ghost). out = x, y, yaw (facing the arena centre). Returns 0 when no candidate is clear (the
 * caller tries again later); the player distance is relaxed to half before that. */
static inline int ffvh_spawn_point_bsp(const ff_world_t *w, uint32_t salt, const float player[2], float min_player, const float (*others)[2], unsigned n_others,
                                       int nearest, float out[3]);
static inline int ffvh_spawn_point(const ff_world_t *w, uint32_t salt, const float player[2], float min_player, const float (*others)[2], unsigned n_others,
                                   int nearest, float out[3]) {
    if (w->bsp) return ffvh_spawn_point_bsp(w, salt, player, min_player, others, n_others, nearest, out);   /* 69 ARENA: the arena's baked vehicle spots */
    const ff_arena_t *arena = ff_arena_of(w);
    const float start = (float)(ff_hash(w->seed, (int32_t)salt, 0x5ee) & 0xffffu) * (6.2831853f / 65536.0f);
    for (int pass = 0; pass < 4; pass++) {
        const float ring = arena->radius * (pass & 1 ? FFVH_RING_K2 : FFVH_RING_K);
        const float need = pass >= 2 ? min_player * 0.5f : min_player;
        int best = -1;
        float best_d = 1.0e30f, bx = 0.0f, by = 0.0f;
        for (int i = 0; i < FFVH_CANDIDATES; i++) {
            const shz_sincos_t sc = shz_sincosf(start + (float)i * (6.2831853f / (float)FFVH_CANDIDATES));
            const float x = ring * sc.cos, y = ring * sc.sin;
            const float dp = shz_vec2_distance_sqr(shz_vec2_init(x, y), shz_vec2_init(player[0], player[1]));
            if (dp < need * need || !ffvh_spot_clear(w, x, y, FFVH_CLEAR_WU)) continue;
            int near_other = 0;
            for (unsigned k = 0; k < n_others && !near_other; k++)
                near_other = shz_vec2_distance_sqr(shz_vec2_init(x, y), shz_vec2_init(others[k][0], others[k][1])) < FFVH_OTHER_WU * FFVH_OTHER_WU;
            if (near_other) continue;
            if (!nearest) { best = i; bx = x; by = y; break; }
            if (dp < best_d) { best_d = dp; best = i; bx = x; by = y; }
        }
        if (best >= 0) {
            out[0] = bx; out[1] = by; out[2] = shz_atan2f(-by, -bx);
            return 1;
        }
    }
    return 0;
}

/* 69 ARENA (a piece of a real level, firefight_arenas.h): the spot is one of the arena's baked vehicle spots (on the Warthog-drivable patch, at least 6 wu from every
 * start, 10 wu apart, facing the centre), tried from a seeded first one round the list, with the same rules as the plane's rings: clear of the placed props (70's wrecks
 * included), min_player from the player (halved on the later passes), FFVH_OTHER_WU from every live vehicle; nearest as above. An arena with no spot (vehicle_count 0, a rooms-only
 * host) has no vehicle: 0 every time. out = x, y, yaw (the baked yaw). */
static inline int ffvh_spawn_point_bsp(const ff_world_t *w, uint32_t salt, const float player[2], float min_player, const float (*others)[2], unsigned n_others,
                                       int nearest, float out[3]) {
    const ff_bsp_arena_t *a = w->bsp;
    const unsigned n = a->vehicle_count;
    if (!n) return 0;
    const unsigned first = ff_hash(w->seed, (int32_t)salt, 0x5ee) % n;
    for (int pass = 0; pass < 2; pass++) {
        const float need = pass ? min_player * 0.5f : min_player;
        int best = -1;
        float best_d = 1.0e30f;
        for (unsigned k = 0; k < n; k++) {
            const unsigned i = (first + k) % n;
            const float x = a->vehicles[i][0], y = a->vehicles[i][1];
            const float dp = shz_vec2_distance_sqr(shz_vec2_init(x, y), shz_vec2_init(player[0], player[1]));
            if (dp < need * need || !ffvh_spot_clear(w, x, y, FFVH_CLEAR_WU)) continue;
            int near_other = 0;
            for (unsigned o = 0; o < n_others && !near_other; o++)
                near_other = shz_vec2_distance_sqr(shz_vec2_init(x, y), shz_vec2_init(others[o][0], others[o][1])) < FFVH_OTHER_WU * FFVH_OTHER_WU;
            if (near_other) continue;
            if (!nearest) { best = (int)i; break; }
            if (dp < best_d) { best_d = dp; best = (int)i; }
        }
        if (best >= 0) {
            out[0] = a->vehicles[best][0]; out[1] = a->vehicles[best][1]; out[2] = a->vehicles[best][3];
            return 1;
        }
    }
    return 0;
}

/* The Warthog at a BREAK. Respawn when it is gone (destroyed, or not in the table), or abandoned: empty and unusable (upside down or on its side, or outside the
 * barrier: r is the distance from the arena's centre, ff_origin_x / ff_origin_y, and arena_radius ff_radius). An empty upright Warthog stays where it is; an occupied one is
 * never taken away. */
typedef struct { uint8_t exists, dead, occupied; float up_k, r; } ffvh_state_t;
static inline int ffvh_hog_respawn(const ffvh_state_t *s, float arena_radius) {
    if (!s->exists || s->dead) return 1;
    if (s->occupied) return 0;
    return s->up_k < FFVH_UPRIGHT_K || s->r > arena_radius - 0.5f;
}
/* A Ghost at a BREAK: an empty one older than one wave (it came before the wave that just ended) goes, so the next Ghost wave has a slot; a destroyed one is
 * gone already. */
static inline int ffvh_ghost_despawn(const ffvh_state_t *s, int waves_old) { return s->exists && !s->occupied && (s->dead || waves_old >= 1); }

/* The Ghost wave rule at a wave start: 1 = make one Ghost; 0 = none (*extra = FFVH_GHOST_INFANTRY when the wave would have had one: the Ghost's place goes to
 * infantry). wave counts from 1. host_ghost: the host's vehicles.bin has the Ghost and its model loaded; driver_ok: the roster has an elite or a jackal the seat takes. */
static inline int ffvh_ghost_wave(int side, int wave, int mayhem, int host_ghost, int driver_ok, unsigned live_vehicles, unsigned *extra) {
    *extra = 0;
    if (side != FF_SIDE_COVENANT || (wave != 4 && wave != 8) || mayhem) return 0;
    if (host_ghost && driver_ok && live_vehicles < FFVH_CAP) return 1;
    *extra = FFVH_GHOST_INFANTRY;
    return 0;
}

/* FFVEH2: the arena's firing positions for the vehicle drivers (vehicle_fighter_ops_t.positions: FIREFIGHT has no ai.bin). 6 on 0.45 x the barrier radius and 6 on 0.75,
 * the outer ring turned half a step; a point within FFVH_POSITION_CLEAR of a prop of the grid moves 1.5 wu along or across the ring, or is left out. The lead's ruling (2026-10-25): in the arena the drivers go
 * between these, not round HOGDRV's orbit ring. Returns the count; ids are 0..FFVH_POSITIONS-1 (stable for P4's discards). */
#define FFVH_POSITIONS 12
#define FFVH_POSITION_CLEAR 1.2f
static inline int ffvh_positions(const ff_world_t *w, float out[][3], int16_t ids[], int max) {
    int n = 0;
    if (w->bsp) {   /* 69 ARENA: the arena's baked drive positions (open, gentle, 3 wu from walls, stable order: the id is the index), less any a placed prop covers */
        for (unsigned i = 0; i < w->bsp->drive_count && i < FFVH_POSITIONS && n < max; i++) {
            if (!ffvh_spot_clear(w, w->bsp->drive[i][0], w->bsp->drive[i][1], FFVH_POSITION_CLEAR)) continue;
            out[n][0] = w->bsp->drive[i][0]; out[n][1] = w->bsp->drive[i][1]; out[n][2] = w->bsp->drive[i][2];
            ids[n] = (int16_t)i;
            n++;
        }
        return n;
    }
    const float R = ff_arena_of(w)->radius;
    for (int i = 0; i < FFVH_POSITIONS && n < max; i++) {
        const int outer = i >= FFVH_POSITIONS / 2;
        const float r = R * (outer ? 0.75f : 0.45f), a = ((float)(i % (FFVH_POSITIONS / 2)) + (outer ? 0.5f : 0.0f)) * (6.2831853f / (float)(FFVH_POSITIONS / 2));
        const shz_sincos_t sc = shz_sincosf(a);
        float x = r * sc.cos, y = r * sc.sin;
        int ok = ffvh_spot_clear(w, x, y, FFVH_POSITION_CLEAR);
        for (int k = 0; k < 4 && !ok; k++) {   /* a prop on it: 1.5 wu along the ring either way, then in and out */
            const float t = k < 2 ? (k ? -1.5f : 1.5f) : 0.0f, q = k == 2 ? -1.5f : k == 3 ? (outer ? -3.0f : 1.5f) : 0.0f;   /* the outer ring only moves in (the barrier) */
            x = (r + q) * sc.cos - t * sc.sin; y = (r + q) * sc.sin + t * sc.cos;
            ok = ffvh_spot_clear(w, x, y, FFVH_POSITION_CLEAR);
        }
        if (!ok) continue;
        out[n][0] = x; out[n][1] = y; out[n][2] = ff_floor_at(w, x, y);
        ids[n] = (int16_t)i;
        n++;
    }
    return n;
}

/* The arena's barrier for an AI driver (hardware report 2026-10-26: "driver ally not aware of the arena border, keeps trying to drive through it"). The barrier is the port's: a circle
 * (ff_origin_x / ff_origin_y, ff_radius) that bodies cannot leave (firefight_extra_trace / ff_barrier_trace), and a vehicle is stopped by it like by a wall. The departure driver
 * (vehicle_ai.c vehicle_ai_dir_engage_goal) circles or backs off to 12..25 wu from its target, which is a goal OUTSIDE a 22 wu arena whenever the target stands near the edge, so the
 * hog drove at the wall for good (the stuck recovery backs off 1.5 s and aims at the same point again). A goal outside the ring is moved onto the circle FFVH_BARRIER_MARGIN inside
 * it (the Warthog is about 2 wu long and 1.1 wu round its centre). Halo: DCE DEPARTURE, not OpenCE (OpenCE has no barrier). Returns 1 when it moved the goal. */
#define FFVH_BARRIER_MARGIN 1.5f
static inline int ffvh_clamp_goal(const ff_world_t *w, float goal[3]) {
    const float limit = ff_radius(w) - FFVH_BARRIER_MARGIN, ox = ff_origin_x(w), oy = ff_origin_y(w);
    if (!(limit > 0.0f)) return 0;
    const shz_vec2_t rel = shz_vec2_init(goal[0] - ox, goal[1] - oy);
    const float d2 = shz_vec2_magnitude_sqr(rel);
    if (!(d2 > limit * limit)) return 0;
    const float k = limit * shz_inv_sqrtf(d2);
    goal[0] = ox + rel.x * k; goal[1] = oy + rel.y * k;
    return 1;
}

/* Where a point (dx, dy from the player) lies from the view, as a clock hour: 12 ahead, 3 right, 6 behind, 9 left. yaw: the camera's (forward = cos yaw, sin yaw;
 * level.c set_camera: right = (sin yaw, -cos yaw), so an angle to the left is positive and the hour runs the other way). */
static inline int ffvh_clock(float dx, float dy, float yaw) {
    const float rel = shz_atan2f(dy, dx) - yaw;
    int h = (int)shz_fmodf(shz_roundf(-rel * (12.0f / 6.2831853f)), 12.0f);
    if (h <= 0) h += 12;
    return h;
}

#endif
