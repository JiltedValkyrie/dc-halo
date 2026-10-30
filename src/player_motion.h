/* The player's walking velocity model from OpenCE's tags (portable, host tested by tests/player_motion_test.c).
 *
 * OpenCE (<OpenCE checkout>/source):
 *   units/bipeds.c :3775-3864 biped_update_moving, the player branch: forward speed = run_forward (throttle.i > 0) or run_backward, blended with sneak_forward / sneak_backward by the
 *     biped's crouch; sideways = run_sideways blended with sneak_sideways; acceleration = run_acceleration blended with sneak_acceleration; movement_desired = throttle * speed / 30 a tick;
 *     airborne_acceleration_maximum = airborne_acceleration / 30. :3583-3589 a hard landing (landing == 1) zeroes the desired movement.
 *   units/bipeds.c :2540-2575 (ground) and :2447-2460 (air): the velocity change per tick is clamped to the acceleration maximum.
 *   units/bipeds.c :893-940 biped_start_landing, :2225-2250 biped_update_jumping (the jump needs jump_recovery_timer > 5 grounded ticks and landing != 1), :1879-1907 biped_jump (the biped
 *     tag's jump_velocity, wu a tick).
 *   game/player_control.c :1593-1598 the throttle is scaled to a magnitude of 1 at most.
 * The tags give speeds in wu/s and accelerations as the speed change per tick in wu/s, so one second of acceleration is 30 times the tag value (run 0.32 -> 9.6 wu/s^2,
 * airborne 0.035 -> 1.05 wu/s^2). Everything is a function of its inputs; level.c keeps the state (the velocity, the grounded ticks, the landing freeze). */
#ifndef HALO_PLAYER_MOTION_H
#define HALO_PLAYER_MOTION_H

#include <math.h>
#include "bipmove.h"

#define PM_TICKS 30.0f

/* player_control.c :1593-1598: a throttle longer than 1 is scaled back to 1. */
static inline void pm_normalise_throttle(float *forward, float *side) {
    const float l2 = *forward * *forward + *side * *side;
    if (l2 > 1.0f) {
        const float inv = 1.0f / sqrtf(l2);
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

/* One frame of dt seconds: the velocity moves toward the desired one by at most accel * dt (the velocity change is clamped as a vector). */
static inline void pm_velocity_step(float vel[2], const float desired[2], float accel, float dt) {
    float dx = desired[0] - vel[0], dy = desired[1] - vel[1];
    const float l2 = dx * dx + dy * dy, limit = accel * dt;
    if (l2 > limit * limit && l2 > 0.0f) {
        const float k = limit / sqrtf(l2);
        dx *= k; dy *= k;
    }
    vel[0] += dx; vel[1] += dy;
}

/* The jump: an upward speed in wu/s from the biped tag's jump_velocity (wu a tick). */
static inline float pm_jump_speed(const bipmove_kind_t *kind) { return kind->jump_velocity * PM_TICKS; }

/* biped_update_jumping: jump_recovery_timer counts the grounded ticks that are not a hard landing; a jump needs more than 5. */
static inline int pm_can_jump(float grounded_ticks, int hard_landing) { return !hard_landing && grounded_ticks > 5.0f; }

/* biped_start_landing: the seconds a landing at `impact` (wu/s downward) freezes the biped; only a hard landing (landing == 1) does. The tag velocities are wu/s;
 * OpenCE divides the FULL landing velocity (not the part over the minimum) by the range max_hard - min_hard, so any landing at or over the minimum is clamped to 1 when
 * the range is smaller than the minimum (the cyborg: 5 / (8 - 5) -> 1) and its freeze is maximum_hard_landing_time. The counter is a char of ticks. */
static inline float pm_landing_seconds(const bipmove_kind_t *kind, float impact) {
    if (impact < kind->min_hard_landing_velocity) return 0.0f;
    const float range = kind->max_hard_landing_velocity - kind->min_hard_landing_velocity;
    if (!(range > 0.0f)) return 0.0f;
    float k = impact / range;
    k = k < 0.0f ? 0.0f : k > 1.0f ? 1.0f : k;
    const float ticks = floorf(kind->max_hard_landing_time * PM_TICKS * k);
    return ticks / PM_TICKS;
}

#endif
