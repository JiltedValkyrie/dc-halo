/* F-AI-RATE-TIER (her order 2026-11-20, perf over OpenCE fidelity; Halo: DCE DEPARTURE, SH-4 frame time): the campaign enemy walk (gameplay.c move_actor) steps at a rate by distance band: NEAR 30 Hz
 * (inside AR_NEAR_WU, the aimed enemy, anything not freely walking), FAR 20 Hz (to AR_FAR_WU), SUPER FAR 10 Hz past it, the bands the draw's enemy rules use (model_tier.h MODEL_TIER_FAR_MIN_WU,
 * MODEL_TIER_SXFAR_ENEMY_WU). OpenCE (ai/actors.c:4200-4268) runs actor_update for every live actor every tick; here ONLY the mover steps slower (a step is the walk of the ticks since the last one),
 * decisions, perception, fire, melee, damage and the dormancy timers stay at 30 Hz. The drawn body is interpolated between steps so it never hops: the last AR_KEYS step states (position, yaw, tick)
 * are kept and the body is drawn at `now - lag`, the lag easing (AR_LAG_RATE a tick) to 0 / 2 / 3 ticks (the longest gap of the band), which also eases a promotion or a demotion. With lag 0 the
 * body is drawn at the simulation position exactly as before. Pure rule, host tested (tests/actor_rate_test.c); gameplay.c owns the schedule, level.c the draw. */
#ifndef DCE_ACTOR_RATE_H
#define DCE_ACTOR_RATE_H

#include <stdint.h>
#include <sh4zam/shz_sh4zam.h>   /* the draw pose: shz_mag_sqr3f and shz_lerpf (F-AI-RATE-TIER, SH4ZAM) */

#define AR_NEAR_WU 12.2f          /* MODEL_TIER_FAR_MIN_WU: inside it every enemy walks every tick */
#define AR_FAR_WU 55.0f           /* MODEL_TIER_SXFAR_ENEMY_WU: past it an enemy is its super far body and walks at 10 Hz */
#define AR_HOLD_WU 2.0f           /* a demotion needs the actor this far past the line (the draw's CHAR_FLOOR_HOLD idea) */
#define AR_DEMOTE_TICKS 15u       /* ... for this many ticks in a row (0.5 s); a promotion is at once */
#define AR_KEYS 4
#define AR_LAG_RATE 0.25f         /* ticks of lag gained or lost a tick: 3 ticks in 12 (the playback runs 25 % off, unseen) */
#define AR_MAX_ELAPSED 3u
#define AR_STALE_TICKS 6.0f       /* the newest key older than this: the body was moved by something else, draw the simulation position */
#define AR_JUMP_WU 2.0f           /* two keys farther apart: a teleport, no blend */
enum { AR_BAND_NEAR = 0, AR_BAND_FAR = 1, AR_BAND_XFAR = 2 };

typedef struct { float pos[3]; float yaw; uint32_t tick; } ar_key_t;
typedef struct {
    ar_key_t key[AR_KEYS];   /* a ring, newest at head */
    float lag;               /* ticks the drawn body trails the simulation */
    uint32_t last_step;      /* gameplay tick of the last step */
    uint8_t band, hold, head, count;
} ar_actor_t;                /* 92 bytes */

static inline unsigned ar_band_of(float d2, float extra) {   /* extra: 0 for a promotion test, AR_HOLD_WU for a demotion test */
    const float n = AR_NEAR_WU + extra, f = AR_FAR_WU + extra;
    return d2 < n * n ? AR_BAND_NEAR : d2 < f * f ? AR_BAND_FAR : AR_BAND_XFAR;
}
static inline float ar_lag_target(unsigned band) { return band == AR_BAND_NEAR ? 0.0f : band == AR_BAND_FAR ? 2.0f : 3.0f; }

/* One tick of one actor, before its step: the band (promote at once, demote after AR_DEMOTE_TICKS past the line plus the hold), the lag, and whether it steps this tick (slot staggered).
 * eligible 0 (aimed, seated, command list, melee, stuck, ...): NEAR at once. *elapsed: the ticks the step covers (1 on NEAR). d2: squared distance to the player. */
static inline int ar_tick(ar_actor_t *r, int eligible, float d2, uint32_t tick, unsigned slot, unsigned *elapsed) {
    if (!eligible) { r->band = AR_BAND_NEAR; r->hold = 0; }
    else {
        const unsigned raw = ar_band_of(d2, 0.0f);
        if (raw < r->band) { r->band = (uint8_t)raw; r->hold = 0; }
        else if (raw > r->band) {
            const unsigned dem = ar_band_of(d2, AR_HOLD_WU);
            if (dem > r->band) { if (++r->hold >= AR_DEMOTE_TICKS) { r->band = (uint8_t)dem; r->hold = 0; } }
            else r->hold = 0;
        } else r->hold = 0;
    }
    const float want = ar_lag_target(r->band);
    if (r->lag < want) { r->lag += AR_LAG_RATE; if (r->lag > want) r->lag = want; }
    else if (r->lag > want) { r->lag -= AR_LAG_RATE; if (r->lag < want) r->lag = want; }
    const unsigned phase = (unsigned)((tick + slot) % 3u);
    const int due = r->band == AR_BAND_NEAR ? 1 : r->band == AR_BAND_FAR ? phase != 1u : phase == 0u;   /* FAR steps at residues 0 and 2: gaps 2, 1 (20 Hz); SUPER FAR every third tick */
    unsigned e = 1;
    if (r->band != AR_BAND_NEAR) { const uint32_t gap = tick - r->last_step; e = gap < 1u ? 1u : gap > AR_MAX_ELAPSED ? AR_MAX_ELAPSED : (unsigned)gap; }
    *elapsed = e;
    if (due) r->last_step = tick;
    return due;
}

/* A step's state after the actor's tick (position and yaw at the end of it). Kept while the actor is off NEAR or its lag has not run out. */
static inline void ar_key(ar_actor_t *r, const float pos[3], float yaw, uint32_t tick) {
    if (r->band == AR_BAND_NEAR && r->lag <= 0.0f) { r->count = 0; return; }
    r->head = (uint8_t)((r->head + 1u) % AR_KEYS);
    ar_key_t *k = &r->key[r->head];
    k->pos[0] = pos[0]; k->pos[1] = pos[1]; k->pos[2] = pos[2]; k->yaw = yaw; k->tick = tick;
    if (r->count < AR_KEYS) r->count++;
}

static inline float ar_yaw_lerp(float a, float b, float t) {
    float d = b - a;
    while (d > 3.14159265f) d -= 6.2831853f;
    while (d < -3.14159265f) d += 6.2831853f;
    return a + d * t;
}

/* The drawn pose at `tick` + frac (0..1, the accumulator in ticks), `pos` the simulation position. 1: blended into out / *yaw_out; 0: draw the simulation pose (lag 0, no keys, stale keys, the body
 * was moved by something else, a teleport). */
static inline int ar_draw_pose(const ar_actor_t *r, const float pos[3], uint32_t tick, float frac, float out[3], float *yaw_out) {
    if (r->lag <= 0.0f || !r->count) return 0;
    const ar_key_t *newest = &r->key[r->head];
    const float dx = pos[0] - newest->pos[0], dy = pos[1] - newest->pos[1], dz = pos[2] - newest->pos[2];
    if (shz_mag_sqr3f(dx, dy, dz) > 1.0e-6f) return 0;
    if ((float)(tick - newest->tick) + frac > AR_STALE_TICKS) return 0;
    const ar_key_t *older = NULL, *newer = NULL;   /* the newest key with age >= lag, and the key after it */
    for (unsigned i = 0; i < r->count; i++) {
        const ar_key_t *k = &r->key[(r->head + AR_KEYS - i) % AR_KEYS];
        const float age = (float)(tick - k->tick) + frac;
        if (age >= r->lag) { older = k; break; }
        newer = k;
    }
    if (!older) older = newer;   /* every key is newer than the lag: the oldest one */
    if (!older) return 0;
    const ar_key_t *use = older;
    float t = 0.0f;
    if (newer && newer != older) {
        const float a0 = (float)(tick - older->tick) + frac, a1 = (float)(tick - newer->tick) + frac;
        t = a0 > a1 ? (a0 - r->lag) / (a0 - a1) : 1.0f;
        if (t < 0.0f) t = 0.0f; else if (t > 1.0f) t = 1.0f;
        const float jx = newer->pos[0] - older->pos[0], jy = newer->pos[1] - older->pos[1];
        if (shz_mag_sqr3f(jx, jy, 0.0f) > AR_JUMP_WU * AR_JUMP_WU) return 0;
    }
    const ar_key_t *to = newer && newer != older ? newer : use;
    for (int c = 0; c < 3; c++) out[c] = shz_lerpf(use->pos[c], to->pos[c], t);
    *yaw_out = ar_yaw_lerp(use->yaw, to->yaw, t);
    return 1;
}

#endif
