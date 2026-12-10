#ifndef FIREFIGHT_SPAWN_H
#define FIREFIGHT_SPAWN_H
/* SPAWN ROTATION (hardware boot 2026-10-25, item 3: "Enemies spawn in the same spot and can easily camp them with someone in turret sometimes"; Halo: DCE DEPARTURE, FIREFIGHT / OUTPOST only: OpenCE
 * has no Firefight, and the campaign's encounters keep their own squad spawn points). The director (firefight_waves.h) says WHEN a unit comes and what it is; this says WHERE. Each unit takes one
 * candidate spot (a BSP arena: its baked spawn spots; the plane: FFSP_RING spots on the arena's spawn circle, turned by the seed every unit), the first in a hashed order that passes the rules of the
 * lowest tier any spot passes:
 *   tier 0  at least FFSP_NEAR_WU from every watcher (the player, a live bot, a manned vehicle gun) and FFSP_VEHICLE_WU from every vehicle, NOT SEEN by any watcher, and at least FFSP_SEP_WU from
 *           each of the last FFSP_RECENT spots used;
 *   tier 1  the same without the recent rule (few spots, many units);
 *   tier 2  the same without the sight rule (every spot is watched): the least recent one;
 *   tier 3  the spot farthest from the nearest watcher (everything is close).
 * Seen: inside the watcher's view cone (FFSP_VIEW_COS each side of its facing; a manned vehicle gun turns, so it sees all round) and range, and, when a sight test is given, a clear line from
 * its eye to the spot's chest height. The hashed order makes consecutive units rotate round the arena instead of reusing the spot nearest one point, so a turret aimed at one spot sees nothing come out of it.
 * Distances are in world units and scale with the arena (scale = the arena's spawn circle / PURGATORY's 14 wu, 1 on a BSP arena).
 * Dreamcast cost: at most FFSP_MAX_SPOTS x (watchers + vehicles) 2D distances and FFSP_SIGHT_MAX sight traces per unit; a wave makes a unit every second or so. Portable C (host tested,
 * tests/firefight_spawn_test.c), no Dreamcast header. */
#include <stdint.h>
#include "sh4zam/shz_sh4zam.h"

#define FFSP_MAX_SPOTS 32
#define FFSP_RING 24              /* the plane: spots on the spawn circle */
#define FFSP_MAX_WATCHERS 12
#define FFSP_NEAR_WU 10.0f        /* never closer to a watcher (FF_SPAWN_MIN_DIST) */
#define FFSP_VEHICLE_WU 3.0f      /* never on top of a vehicle */
#define FFSP_SEP_WU 2.0f          /* a recent spot's neighbourhood: the same spot (baked spots stand 3 to 4 wu apart, so 4 wu would block its neighbours too) */
#define FFSP_RECENT 12            /* the last spots used: half the baked spots of an arena */
#define FFSP_VIEW_COS 0.5f        /* 60 degrees each side of the facing: Halo's 70 degree view plus a turn of the head */
#define FFSP_VIEW_WU 40.0f        /* how far a watcher sees a unit appear (FIREFIGHT's object reach, 03 ff_fade) */
#define FFSP_SIGHT_MAX 8          /* sight traces per unit at most; a spot past the budget counts as seen when it is in a cone */
#define FFSP_EYE_WU 0.6f          /* the unit's chest over its spot */

typedef struct { float pos[3]; float fwd[2]; float range; uint8_t all_round; } ffsp_watcher_t;   /* pos: the eye; fwd: unit facing (ignored when all_round) */
typedef struct { float p[FFSP_RECENT][2]; uint8_t at, n; } ffsp_recent_t;
typedef int (*ffsp_sight_fn)(void *user, const float eye[3], const float spot[3]);   /* 1: a clear line */

static inline uint32_t ffsp_hash(uint32_t a, uint32_t b) {
    uint32_t h = a * 0x9E3779B1u ^ (b + 0x7F4A7C15u + (a << 6) + (a >> 2));
    h ^= h >> 16; h *= 0x85EBCA6Bu; h ^= h >> 13; h *= 0xC2B2AE35u; h ^= h >> 16;
    return h;
}
static inline unsigned ffsp_gcd(unsigned a, unsigned b) { while (b) { const unsigned t = a % b; a = b; b = t; } return a; }

/* The visiting order: a hashed start and a step prime to n, so every spot once. */
static inline void ffsp_order(uint32_t seed, uint32_t counter, unsigned n, unsigned *first, unsigned *step) {
    const uint32_t h = ffsp_hash(seed, counter);
    *first = n ? h % n : 0u;
    unsigned s = n > 1 ? 1u + (h >> 12) % (n - 1u) : 1u;
    while (n > 1 && ffsp_gcd(s, n) != 1u) s = s % (n - 1u) + 1u;
    *step = s;
}

static inline void ffsp_note(ffsp_recent_t *r, float x, float y) {
    r->p[r->at][0] = x; r->p[r->at][1] = y;
    r->at = (uint8_t)((r->at + 1u) % FFSP_RECENT);
    if (r->n < FFSP_RECENT) r->n++;
}

/* The plane's candidates: FFSP_RING spots on the circle of radius r round (cx, cy), turned by the hash of (seed, counter); z 0 (the caller sets the floor). */
static inline unsigned ffsp_ring(float cx, float cy, float r, uint32_t seed, uint32_t counter, float out[][3]) {
    const float turn = (float)(ffsp_hash(seed ^ 0x51u, counter) & 0xffffu) * (6.2831853f / 65536.0f);
    for (unsigned k = 0; k < FFSP_RING; k++) {
        const shz_sincos_t sc = shz_sincosf(turn + (float)k * (6.2831853f / (float)FFSP_RING));
        out[k][0] = cx + r * sc.cos; out[k][1] = cy + r * sc.sin; out[k][2] = 0.0f;
    }
    return FFSP_RING;
}

/* Is spot (x, y, z) seen by watcher w? *budget: sight traces left (a trace is spent only in the cone and range). */
static inline int ffsp_seen(const ffsp_watcher_t *w, const float s[3], ffsp_sight_fn sight, void *user, unsigned *budget) {
    const float dx = s[0] - w->pos[0], dy = s[1] - w->pos[1];
    const float d2 = shz_vec2_magnitude_sqr(shz_vec2_init(dx, dy));
    if (d2 > w->range * w->range) return 0;
    if (!w->all_round) {
        const float dot = shz_vec2_dot(shz_vec2_init(dx, dy), shz_vec2_init(w->fwd[0], w->fwd[1]));
        if (dot <= 0.0f || dot * dot < FFSP_VIEW_COS * FFSP_VIEW_COS * d2) return 0;
    }
    if (!sight) return 1;
    if (!*budget) return 1;   /* out of traces: a spot in the cone counts as seen */
    (*budget)--;
    const float chest[3] = { s[0], s[1], s[2] + FFSP_EYE_WU };
    return sight(user, w->pos, chest);   /* seen when the line is clear */
}

/* The spot for one unit: an index into spot[], -1 when n is 0. *tier_out (may be NULL): the tier that answered. The chosen spot is noted in recent. */
static inline int ffsp_pick(const float (*spot)[3], unsigned n, const ffsp_watcher_t *w, unsigned nw, const float (*veh)[2], unsigned nv, ffsp_recent_t *recent,
                            uint32_t seed, uint32_t counter, float scale, ffsp_sight_fn sight, void *user, unsigned *tier_out) {
    if (!n) return -1;
    if (n > FFSP_MAX_SPOTS) n = FFSP_MAX_SPOTS;
    if (nw > FFSP_MAX_WATCHERS) nw = FFSP_MAX_WATCHERS;
    const float near2 = (FFSP_NEAR_WU * scale) * (FFSP_NEAR_WU * scale), veh2 = FFSP_VEHICLE_WU * FFSP_VEHICLE_WU, sep2 = (FFSP_SEP_WU * scale) * (FFSP_SEP_WU * scale);
    uint8_t blocked[FFSP_MAX_SPOTS], recent_hit[FFSP_MAX_SPOTS];
    int8_t seen[FFSP_MAX_SPOTS];
    float far2[FFSP_MAX_SPOTS], rec2[FFSP_MAX_SPOTS];
    for (unsigned i = 0; i < n; i++) {
        float m = 1e30f;
        for (unsigned k = 0; k < nw; k++) {
            const float d = shz_vec2_distance_sqr(shz_vec2_init(spot[i][0], spot[i][1]), shz_vec2_init(w[k].pos[0], w[k].pos[1]));
            if (d < m) m = d;
        }
        far2[i] = m;
        int b = m < near2;
        for (unsigned k = 0; k < nv && !b; k++) b = shz_vec2_distance_sqr(shz_vec2_init(spot[i][0], spot[i][1]), shz_vec2_init(veh[k][0], veh[k][1])) < veh2;
        blocked[i] = (uint8_t)b;
        float r = 1e30f;
        for (unsigned k = 0; recent && k < recent->n; k++) {
            const float d = shz_vec2_distance_sqr(shz_vec2_init(spot[i][0], spot[i][1]), shz_vec2_init(recent->p[k][0], recent->p[k][1]));
            if (d < r) r = d;
        }
        rec2[i] = r;
        recent_hit[i] = (uint8_t)(r < sep2);
        seen[i] = -1;
    }
    unsigned first, step, budget = FFSP_SIGHT_MAX;
    ffsp_order(seed, counter, n, &first, &step);
    int pick = -1;
    unsigned tier = 0;
    for (unsigned t = 0; t < 2 && pick < 0; t++)
        for (unsigned j = 0; j < n && pick < 0; j++) {
            const unsigned i = (first + j * step) % n;
            if (blocked[i] || (t == 0 && recent_hit[i])) continue;
            if (seen[i] < 0) {
                int s = 0;
                for (unsigned k = 0; k < nw && !s; k++) s = ffsp_seen(&w[k], spot[i], sight, user, &budget);
                seen[i] = (int8_t)s;
            }
            if (!seen[i]) { pick = (int)i; tier = t; }
        }
    if (pick < 0) {   /* tier 2: watched everywhere: the least recent unblocked spot (the hashed order breaks ties) */
        tier = 2;
        float best = -1.0f;
        for (unsigned j = 0; j < n; j++) {
            const unsigned i = (first + j * step) % n;
            if (!blocked[i] && rec2[i] > best) { best = rec2[i]; pick = (int)i; }
        }
    }
    if (pick < 0) {   /* tier 3: every spot is near someone: the farthest from the nearest watcher */
        tier = 3;
        float best = -1.0f;
        for (unsigned i = 0; i < n; i++) if (far2[i] > best) { best = far2[i]; pick = (int)i; }
    }
    if (recent) ffsp_note(recent, spot[pick][0], spot[pick][1]);
    if (tier_out) *tier_out = tier;
    return pick;
}
#endif
