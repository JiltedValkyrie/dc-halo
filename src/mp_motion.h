/* Host-owned human motion, one 30 Hz match tick, using the real player mover.
 * Controls have already passed net_input_host_take. OpenCE bipeds.c
 * biped_update_moving/jumping: player tag speeds, ground/air acceleration,
 * crouch transition and jump recovery. Same DCE player_motion adaptations as
 * the local player; this is not a bot velocity or sphere. No globals/heap. */
#ifndef DCE_MP_MOTION_H
#define DCE_MP_MOTION_H
#include "actor_mover.h"
#include "player_motion.h"
#include "net_input.h"
#include "fall_damage.h"
#include "dce_mem.h"

typedef struct {
    float velocity[2], fall, crouch, grounded_ticks, land_freeze;
    float stun;
    uint32_t stun_tick;
    uint16_t stun_ticks;
    uint8_t grounded, air_ticks;
} mp_motion_t;
_Static_assert(sizeof(mp_motion_t) == 36, "remote motion and damage state budget");

enum { MP_MOTION_JUMP = 1, MP_MOTION_LAND = 2 };
static inline void mp_motion_reset(mp_motion_t *m) { dce_memset(m, 0, sizeof *m); }

/* Age on the gameplay clock, not once per catch-up move. Hits may arrive on
 * either side of a move; a second call at the same tick cannot age them twice. */
static inline void mp_motion_stun_tick(mp_motion_t *m, uint32_t now) {
    if (!m->stun_ticks) { m->stun_tick = now; return; }
    const uint32_t elapsed = now - m->stun_tick;
    if (elapsed >= UINT32_C(0x80000000)) return;
    m->stun_tick = now;
    if (elapsed >= m->stun_ticks) { m->stun_ticks = 0; m->stun = 0.0f; }
    else m->stun_ticks = (uint16_t)(m->stun_ticks - elapsed);
}

/* units/units.c unit_damage_aftermath: increment/cap already carry damage.scale.
 * Bounds come from matg player_information, as for the local human. */
static inline void mp_motion_stun(mp_motion_t *m, const float hit[3], float minimum, float maximum, uint32_t now) {
    mp_motion_stun_tick(m, now);
    const float increment = shz_fmaxf(hit[0], 0.0f), cap = shz_clampf(hit[1], 0.0f, 1.0f);
    if (m->stun < cap) m->stun = shz_fminf(m->stun + increment, cap);
    const unsigned lo = (unsigned)(shz_clampf(minimum, 0.0f, 10.0f) * 30.0f);
    const unsigned hi = (unsigned)(shz_clampf(maximum, 0.0f, 10.0f) * 30.0f);
    unsigned ticks = m->stun_ticks < lo ? lo : m->stun_ticks;
    ticks += (unsigned)(shz_clampf(hit[2], 0.0f, 10.0f) * 30.0f);
    m->stun_ticks = (uint16_t)(ticks > hi ? hi : ticks);
}
/* Same 0.25 s spawn/teleport grace as the local DCE human, at 30 Hz. The
 * returned damage is host collision evidence; no client impact is consumed. */
static inline float mp_motion_landing_damage(mp_motion_t *m, int events, float impact) {
    const float damage = (events & MP_MOTION_LAND) && m->air_ticks >= 8 ? fall_damage_for_map(impact) : 0.0f;
    if (m->grounded) m->air_ticks = 0;
    else if (m->air_ticks < UINT8_MAX) m->air_ticks++;
    return damage;
}

/* pos is the biped origin; the mover takes the lower sphere's centre. Host
 * supplies match speed/stun, never values claimed by the guest. Returns -1
 * without an available mover; otherwise jump/land events, impact in wu/s.
 * The caller owns damage, animation, sounds and effects for those events. */
static inline int mp_motion_step_body(mp_motion_t *m, unsigned body, uint32_t id, int local,
        const net_action_t *a, const bipmove_player_info_t *pi, const bipmove_kind_t *kind,
        float speed, float stun, const float *carry, float pos[3], amove_sweep_fn clip,
        void *user, float *impact) {
    const float dt = 1.0f / PM_TICKS;
    *impact = 0.0f;
    if (!amove_on() || (!local && (body >= GP_MAX_ACTORS || id == GP_INVALID_ID))) return -1;
    float feet[3] = {pos[0], pos[1], pos[2] + kind->collision_radius};
    const int cannot_stand = m->crouch > 0.0f && amove_player_cannot_stand(feet);
    const int crouch = cannot_stand || (a->flags & NET_INPUT_CROUCH) != 0;
    const float transition = kind->crouch_transition_time > 0.0f ? shz_divf(dt, kind->crouch_transition_time) : 1.0f;
    m->crouch = shz_clampf(m->crouch + (crouch ? transition : -transition), 0.0f, 1.0f);
    if (m->land_freeze > 0.0f) m->land_freeze -= dt;
    if (m->grounded && m->land_freeze <= 0.0f) m->grounded_ticks += 1.0f;
    float forward = a->throttle_i, left = a->throttle_j, des_f, des_l, accel;
    pm_normalise_throttle(&forward, &left);
    pm_desired(pi, forward, left, m->crouch, &des_f, &des_l, &accel);
    const float scale = speed * (1.0f - pi->stun_movement_penalty * stun);
    des_f *= scale; des_l *= scale;
    if (m->land_freeze > 0.0f) des_f = des_l = 0.0f;
    const shz_sincos_t yaw = shz_sincosf(a->yaw);
    const shz_sincos_t pitch = shz_sincosf(shz_clampf(a->pitch, -1.4922565f, 1.4922565f));
    const float desired[2] = {yaw.cos * des_f - yaw.sin * des_l, yaw.sin * des_f + yaw.cos * des_l};
    pm_velocity_step(m->velocity, desired, m->grounded ? accel : pm_accel_air(pi), dt);
    if (carry) {   /* a sword lunge's carry replaces the walk this tick (wu/s) */
        m->velocity[0] = carry[0];
        m->velocity[1] = carry[1];
    }
    int events = 0;
    if (!cannot_stand && (a->flags & NET_INPUT_JUMP) && m->grounded && pm_can_jump(m->grounded_ticks, m->land_freeze > 0.0f)) {
        m->fall = -pm_jump_speed(kind) * (1.0f - pi->stun_turning_penalty * stun);
        m->grounded = 0; m->grounded_ticks = 0.0f; events |= MP_MOTION_JUMP;
    }
    const int was_grounded = m->grounded;
    const amove_player_in_t in = {
        .delta = {m->velocity[0] * dt, m->velocity[1] * dt},
        .heading = {yaw.cos, yaw.sin}, .dt = dt, .crouch = m->crouch,
        .fall_speed = m->fall, .airborne = !m->grounded,
        .exact = 0   /* velocity already advanced by pm_velocity_step above */
    };
    const float aim[3] = {pitch.cos * yaw.cos, pitch.cos * yaw.sin, pitch.sin};
    amove_player_out_t out;
    #if DCE_OPENCE_WORLD_PROBE
    if (local) {
        if (amove_player_step_aim(&in, aim, feet, &out) < 0) return -1;
    } else
#endif
    if (amove_human_step(body, id, &in, aim, feet, &out) < 0) return -1;
    m->fall = out.fall_speed; m->grounded = (uint8_t)out.grounded; *impact = out.impact;
    if (clip) {
        amove_clip_t contact;
        #if DCE_OPENCE_WORLD_PROBE
        if (local) amove_player_clip(out.start, feet, m->crouch, clip, user, &contact);
        else
#endif
        amove_human_clip(body, id, out.start, feet, m->crouch, clip, user, &contact);
        if (contact.on_floor) {
            if (!out.grounded && m->fall > 0.0f) *impact = m->fall;
            m->fall = 0.0f; m->grounded = 1;
            #if DCE_OPENCE_WORLD_PROBE
            if (local) amove_player_on_floor(contact.floor_normal);
            else
#endif
            amove_human_on_floor(body, id, contact.floor_normal);
        } else if (contact.ceiling && m->fall < 0.0f) m->fall = 0.0f;
    }
    if (!was_grounded && m->grounded) {
        m->land_freeze = pm_landing_seconds(kind, *impact);
        m->grounded_ticks = 0.0f; events |= MP_MOTION_LAND;
    }
    pos[0] = feet[0]; pos[1] = feet[1]; pos[2] = feet[2] - kind->collision_radius;
    return events;
}
/* Existing host path: the constant selector eliminates all native-only dispatch. */
static inline int mp_motion_step(mp_motion_t *m, unsigned body, uint32_t id,
        const net_action_t *a, const bipmove_player_info_t *pi, const bipmove_kind_t *kind,
        float speed, float stun, float pos[3], amove_sweep_fn clip, void *user, float *impact) {
    return mp_motion_step_body(m, body, id, 0, a, pi, kind, speed, stun, NULL, pos, clip, user,
                               impact);
}
/* The host path with a sword lunge's flat carry `carry` (wu/s) in place of the walk. */
static inline int mp_motion_step_carried(mp_motion_t *m, unsigned body, uint32_t id,
        const net_action_t *a, const bipmove_player_info_t *pi, const bipmove_kind_t *kind,
        float speed, float stun, const float carry[2], float pos[3], amove_sweep_fn clip,
        void *user, float *impact) {
    return mp_motion_step_body(m, body, id, 0, a, pi, kind, speed, stun, carry, pos, clip, user,
                               impact);
}
#if DCE_OPENCE_WORLD_PROBE
/* Native local movement bridge: one actual 30Hz collision step, using the
 * existing local player body (never an actor slot or guest presentation tick).
 * Caller must reset mover + motion on life/clock discontinuity. This alone is
 * not a whole gameplay tick, does not send input and grants no readiness.
 * OpenCE899219cc bipeds.c:3775-3864, player_control.c:1609.
 * No additional state: the caller's36B motion fits the existing match union. */
static inline int mp_motion_local_step(mp_motion_t *m, const net_action_t *a,
        const bipmove_player_info_t *pi, const bipmove_kind_t *kind,
        float speed, float stun, float pos[3], amove_sweep_fn clip, void *user, float *impact) {
    return mp_motion_step_body(m, 0, 0, 1, a, pi, kind, speed, stun, NULL, pos, clip, user,
                               impact);
}
#endif
#endif
