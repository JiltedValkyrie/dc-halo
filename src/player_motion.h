/* The player's walking velocity model from OpenCE's tags (portable, host tested by tests/player_motion_test.c).
 *
 * OpenCE (<OpenCE checkout>/source):
 *   units/bipeds.c :3775-3864 biped_update_moving, the player branch: forward speed = run_forward (throttle.i > 0) or run_backward, blended with sneak_forward / sneak_backward by the
 *     biped's crouch; sideways = run_sideways blended with sneak_sideways; acceleration = run_acceleration blended with sneak_acceleration; movement_desired = throttle * speed / 30 a tick;
 *     :3848-3849 airborne_acceleration_maximum = airborne_acceleration / 30 (game/game_globals.h :158; the AI keeps 0, :3565). :3583-3589 a hard landing (landing == 1): movement_desired 0, penalty 1.
 *   units/bipeds.c :2557-2580 (ground, 3D) and :2432-2456 (air, xy, cap :2447-2448): the change of the body's own velocity (:3562, the last tick's clipped one, :3033) per tick is clamped to the
 *     acceleration maximum. #50: the mover does that clamp itself (actor_mover.c amove_player_step_aim, exact); level.c passes these limits and keeps the velocity it reads back.
 *   units/bipeds.c :893-940 biped_start_landing, :2225-2250 biped_update_jumping (the jump needs jump_recovery_timer > 5 grounded ticks and landing != 1), :1879-1907 biped_jump (the biped
 *     tag's jump_velocity, wu a tick).
 *   game/player_control.c :1593-1598 the throttle is scaled to a magnitude of 1 at most.
 * The tags give speeds in wu/s and accelerations as the speed change per tick in wu/s, so one second of acceleration is 30 times the tag value (run 0.32 -> 9.6 wu/s^2,
 * airborne 0.035 -> 1.05 wu/s^2). Everything is a function of its inputs; level.c keeps the state (the velocity, the grounded ticks, the landing freeze). */
#ifndef HALO_PLAYER_MOTION_H
#define HALO_PLAYER_MOTION_H

#include <math.h>
#include <sh4zam/shz_sh4zam.h>
#include "bipmove.h"

#define PM_TICKS 30.0f

/* player_control.c :1593-1598: a throttle longer than 1 is scaled back to 1. */
static inline void pm_normalise_throttle(float *forward, float *side) {
    const float l2 = *forward * *forward + *side * *side;
    if (l2 > 1.0f) {
        const float inv = shz_inv_sqrtf(l2);
        *forward *= inv; *side *= inv;
    }
}

/* The desired velocity (wu/s) along the facing and across it, and the acceleration limit (wu/s^2). crouch 0..1 is the biped's crouch blend. */
static inline void pm_desired(const bipmove_player_info_t *pi, float throttle_f, float throttle_s, float crouch, float *forward, float *side, float *accel_ground) {
    const float uncrouch = 1.0f - crouch;
    float f = throttle_f <= 0.0f ? pi->sneak_backward_speed : pi->sneak_forward_speed;
    float s = throttle_f <= 0.0f ? pi->run_backward_speed : pi->run_forward_speed;
    f = s * uncrouch + f * crouch;
    s = pi->run_sideways_speed * uncrouch + pi->sneak_sideways_speed * crouch;
    *forward = throttle_f * f;
    *side = throttle_s * s;
    *accel_ground = (pi->run_acceleration * uncrouch + pi->sneak_acceleration * crouch) * PM_TICKS;
}

static inline float pm_accel_air(const bipmove_player_info_t *pi) { return pi->airborne_acceleration * PM_TICKS; }

/* One frame of dt seconds: the velocity moves toward the desired one by at most accel * dt (the velocity change is clamped as a vector). The player's path no longer uses it (#50: the mover
 * clamps the body's own clipped velocity); host tests keep it as the reference of the same rule. */
static inline void pm_velocity_step(float vel[2], const float desired[2], float accel, float dt) {
    float dx = desired[0] - vel[0], dy = desired[1] - vel[1];
    const float l2 = shz_vec2_magnitude_sqr(shz_vec2_init(dx, dy)), limit = accel * dt;
    if (l2 > limit * limit && l2 > 0.0f) {
        const float k = limit * shz_inv_sqrtf(l2);
        dx *= k; dy *= k;
    }
    vel[0] += dx; vel[1] += dy;
}

/* The jump: an upward speed in wu/s from the biped tag's jump_velocity (wu a tick). */
static inline float pm_jump_speed(const bipmove_kind_t *kind) { return kind->jump_velocity * PM_TICKS; }

/* biped_update_jumping (bipeds.c :2234-2242): jump_recovery_timer counts the ticks not airborne and not a hard landing (to SCHAR_MAX); a jump needs more than 5. It is reset ONLY by the jump
 * (:1931) and starts at 127 (biped_new :4175): a landing does not reset it. */
#define PM_JUMP_TIMER_MAX 127.0f
static inline int pm_can_jump(float grounded_ticks, int hard_landing) { return !hard_landing && grounded_ticks > 5.0f; }

/* biped_start_landing: the seconds a landing at `impact` (wu/s downward) freezes the biped; only a hard landing (landing == 1) does. The tag velocities are wu/s;
 * OpenCE divides the FULL landing velocity (not the part over the minimum) by the range max_hard - min_hard, so any landing at or over the minimum is clamped to 1 when
 * the range is smaller than the minimum (the cyborg: 5 / (8 - 5) -> 1) and its freeze is maximum_hard_landing_time. The counter is a char of ticks. */
static inline float pm_landing_seconds(const bipmove_kind_t *kind, float impact) {
    if (impact < kind->min_hard_landing_velocity) return 0.0f;
    const float range = kind->max_hard_landing_velocity - kind->min_hard_landing_velocity;
    if (!(range > 0.0f)) return 0.0f;
    float k = impact / range;
    k = shz_saturatef(k);
    const float ticks = shz_floorf(kind->max_hard_landing_time * PM_TICKS * k);
    return ticks / PM_TICKS;
}

#endif
