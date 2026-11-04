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

typedef struct {
    float velocity[2], fall, crouch, grounded_ticks, land_freeze;
    uint8_t grounded;
} mp_motion_t;
_Static_assert(sizeof(mp_motion_t) == 28, "remote motion state budget");

enum { MP_MOTION_JUMP = 1, MP_MOTION_LAND = 2 };
static inline void mp_motion_reset(mp_motion_t *m) { memset(m, 0, sizeof *m); }

/* pos is the biped origin; the mover takes the lower sphere's centre. Host
 * supplies match speed/stun, never values claimed by the guest. Returns -1
 * without an available mover; otherwise jump/land events, impact in wu/s.
 * The caller owns damage, animation, sounds and effects for those events. */
static inline int mp_motion_step(mp_motion_t *m, unsigned body, uint32_t id,
        const net_action_t *a, const bipmove_player_info_t *pi, const bipmove_kind_t *kind,
        float speed, float stun, float pos[3], amove_sweep_fn clip, void *user, float *impact) {
    const float dt = 1.0f / PM_TICKS;
    *impact = 0.0f;
    if (!amove_on() || body >= GP_MAX_ACTORS || id == GP_INVALID_ID) return -1;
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
    int events = 0;
    if (!cannot_stand && (a->flags & NET_INPUT_JUMP) && m->grounded && pm_can_jump(m->grounded_ticks, m->land_freeze > 0.0f)) {
        m->fall = -pm_jump_speed(kind) * (1.0f - pi->stun_turning_penalty * stun);
        m->grounded = 0; m->grounded_ticks = 0.0f; events |= MP_MOTION_JUMP;
    }
    const int was_grounded = m->grounded;
    const amove_player_in_t in = {{m->velocity[0] * dt, m->velocity[1] * dt},
        {yaw.cos, yaw.sin}, dt, m->crouch, m->fall, !m->grounded};
    const float aim[3] = {pitch.cos * yaw.cos, pitch.cos * yaw.sin, pitch.sin};
    amove_player_out_t out;
    if (amove_human_step(body, id, &in, aim, feet, &out) < 0) return -1;
    m->fall = out.fall_speed; m->grounded = (uint8_t)out.grounded; *impact = out.impact;
    if (clip) {
        amove_clip_t contact;
        amove_human_clip(body, id, out.start, feet, m->crouch, clip, user, &contact);
        if (contact.on_floor) {
            if (!out.grounded && m->fall > 0.0f) *impact = m->fall;
            m->fall = 0.0f; m->grounded = 1;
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
#endif
