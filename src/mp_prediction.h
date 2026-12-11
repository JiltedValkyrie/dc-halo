/* Guest own-position history and correction. OpenCE network_distributed.c
 * :1994-2116 notes 64 ticks, compares the echoed prediction with that tick,
 * and moves by the error while retaining movement since. Only a host-accepted
 * position earns NET_SNAP_PREDICTED; receipt of INPUT does not earn it.
 * DCE notes actual completed render/tick endpoints, never invented catch-up
 * positions. An unavailable tick follows OpenCE's direct correction fallback.
 * Storage belongs to the match's existing work union, no heap or globals. */
#ifndef DCE_MP_PREDICTION_H
#define DCE_MP_PREDICTION_H
#include "net_snap.h"
#include "dce_mem.h"

#define MP_PREDICTION_TICKS 64u
#define MP_PREDICTION_TOLERANCE 3.0f
#define MP_PREDICTION_LIFT_TOLERANCE 4.0f
typedef struct {
    uint32_t tick, life;
    float pos[3];
    int32_t elevator;
} mp_prediction_position_t;
typedef struct {
    mp_prediction_position_t own[MP_PREDICTION_TICKS];
    uint32_t life, latest;
    float round_trip;
    uint8_t valid;
} mp_prediction_t;
_Static_assert(sizeof(mp_prediction_t) == 1552, "guest position history budget");

static inline void mp_prediction_reset(mp_prediction_t *p, uint32_t life) {
    dce_memset(p, 0, sizeof *p); p->life = life;
}

/* Check storage before floating point operations, also under fast-math. */
static inline int mp_prediction_point(const float v[3]) {
    for (unsigned k = 0; k < 3; k++) {
        uint32_t bits; dce_memcpy(&bits, &v[k], sizeof bits);
        if (!net_finite_bits(bits) || shz_fabsf(v[k]) > NET_SNAP_WORLD_BOUND) return 0;
    }
    return 1;
}

static inline shz_vec3_t mp_prediction_vector(const float pos[3]) {
    shz_vec3_t v; dce_memcpy(v.e, pos, sizeof v.e); return v;
}

/* One sample per completed tick; a zero-tick render must not replace the
 * position that an earlier input/prediction could already have named. */
static inline int mp_prediction_note(mp_prediction_t *p, uint32_t tick,
        uint32_t life, const float pos[3], int32_t elevator) {
    if (!life || !mp_prediction_point(pos)) return 0;
    if (p->life != life) mp_prediction_reset(p, life);
    if (p->valid && (tick - p->latest == 0 || tick - p->latest >= 0x80000000u)) return 0;
    mp_prediction_position_t *own = &p->own[tick & (MP_PREDICTION_TICKS - 1u)];
    own->tick = tick; own->life = life; own->elevator = elevator;
    dce_memcpy(own->pos, pos, sizeof own->pos);
    p->latest = tick; p->valid = 1;
    return 1;
}

/* -1 rejects an impossible state/target, 0 keeps the local position within
 * tolerance, 1 changes pos. Caller changes mover velocity only for 1, as
 * distributed_apply_state returns before reconciliation inside tolerance.
 * Call after life reset/spawn and only with the validated match envelope.
 * No local view rotation: the player's controls own it within a life. */
static inline int mp_prediction_correct(mp_prediction_t *p, uint32_t now,
        uint32_t life, const net_snap_player_t *state, int32_t elevator, float pos[3]) {
    if (!life || life != p->life ||
            (state->flags & (NET_SNAP_ALIVE | NET_SNAP_PLACED)) != (NET_SNAP_ALIVE | NET_SNAP_PLACED) ||
            !mp_prediction_point(state->pos)) return -1;
    const int current_valid = mp_prediction_point(pos);
    const uint32_t age = (uint16_t)((uint16_t)now - state->predicted_time);
    const uint32_t time = now - age;
    const mp_prediction_position_t *own = &p->own[time & (MP_PREDICTION_TICKS - 1u)];
    const int matched = current_valid && p->valid && age < MP_PREDICTION_TICKS && (state->flags & NET_SNAP_PREDICTED) &&
        own->tick == time && own->life == life;
    shz_vec3_t target = mp_prediction_vector(state->pos), error = {.e={0,0,0}};
    if (matched) {
        error = shz_vec3_sub(target, mp_prediction_vector(own->pos));
        shz_vec3_t across = error; across.z = 0.0f;
        /* Only current support on the SAME lift cancels small phase lag.
         * Sticky lift memory after a jump is not current support. */
        if (own->elevator >= 0 && own->elevator == elevator &&
                shz_vec3_dot(across, across) <= MP_PREDICTION_TOLERANCE*MP_PREDICTION_TOLERANCE &&
                shz_fabsf(error.z) <= MP_PREDICTION_LIFT_TOLERANCE) error.z = 0.0f;
        target = shz_vec3_add(mp_prediction_vector(pos), error);
    } else if (current_valid) {
        error = shz_vec3_sub(target, mp_prediction_vector(pos));
    }
    if (!mp_prediction_point(target.e)) return -1;
    if (matched) {
        if (p->round_trip <= 0.0f) p->round_trip = (float)age;
        else p->round_trip += ((float)age - p->round_trip) * 0.125f;
    }
    if (current_valid && shz_vec3_dot(error, error) <=
            MP_PREDICTION_TOLERANCE*MP_PREDICTION_TOLERANCE) return 0;
    shz_vec3_t moved = {.e={0,0,0}};
    if (matched) moved = shz_vec3_sub(target, mp_prediction_vector(pos));
    dce_memcpy(pos, target.e, sizeof target.e);
    if (matched) {
        /* Actual applied delta moves all samples of this life, preventing
         * a later echo from applying the same displacement again. */
        for (unsigned i = 0; i < MP_PREDICTION_TICKS; i++) if (p->own[i].life == life) {
            const shz_vec3_t shifted = shz_vec3_add(mp_prediction_vector(p->own[i].pos), moved);
            dce_memcpy(p->own[i].pos, shifted.e, sizeof shifted.e);
        }
    }
    return 1;
}
#endif
