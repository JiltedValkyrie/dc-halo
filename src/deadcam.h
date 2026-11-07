/* The OpenCE player dead camera (M4): after the player's unit dies the director swaps the first-person camera for this one. It snaps to the
 * corpse's bounding-sphere centre at distance 0.5, then pulls back to a random 2..6 world units over 3 seconds of REAL time while the view
 * turns from the first-person pose to a fixed random yaw and a 27..63 degree downward pitch. It never reads look input. Standalone and
 * asset-free: the level hands in the corpse centre and a ray trace, takes back a Halo Z-up eye / forward / up / fov. The struct is
 * pointer-free (checkpointable if ever needed; the level just restarts it).
 *
 * OpenCE basis (CONFIRMED, paths relative to OpenCE/source):
 *  - camera/dead_camera.c:dead_camera_new 95-130: distance = real_local_random_range(2,6), facing.yaw = (0, 2*pi), then
 *    facing.pitch = -real_local_random_range(0.47123894, 1.0995574), in that order; FOV = 70 deg; timer = dead_timer 3.0.
 *    real_local_random_range = real_seed_random_range on the LOCAL render seed (math/real_math.h:1700): lo + (hi-lo) * u16/65535 with
 *    seed = seed*1664525 + 1013904223, u16 = seed>>16 (math/random_math.c:68,198-217). Inclusive of both ends.
 *  - dead_camera.c:dead_camera_update 132-190: focus = unit bounding_sphere_center (snapped every frame: position_flags 3, timer 0), or
 *    the observer position stored at creation if the unit is gone; forward = vector3d_from_euler_angles2d(facing) (real_math.c:2493),
 *    up = observer_up_from_forward (observer.c:469); depth = distance, except on the first frame (camera->timer == 3.0 exactly) where
 *    depth = 0.5 with distance_flags 3 / distance_timer 0, i.e. a snap; result.timer = max(0, camera->timer); camera->timer -= REAL dt.
 *  - camera/director.c:director_update 976-1050: the command struct is memset per frame (so only the first frame has the snap flags),
 *    camera_change_pause 1.0 only floors command.timer and the dead timer is larger, so it has no effect.
 *  - camera/observer.c:observer_update_command 712-759, observer_update_polynomial 761-859 and observer_update_positions 861-976: every non-snapped parameter follows a
 *    quintic that reaches the target in `timer` seconds with zero end velocity and acceleration, re-fitted every frame from the current
 *    displacement, velocity and acceleration. A re-fit of the same quintic is the same quintic, so the trajectory is the closed form
 *    value(t) = start + (target - start) * S(t / T), S(u) = 10u^3 - 15u^4 + 6u^5 (minimum jerk). Orientation is applied as a rotation
 *    vector (observer_rotational_displacement, observer.c:978-1002), i.e. a geodesic: slerp(start, target, S(t/T)).
 *  - observer.c:observer_update_velocities 585-660: after the force-flagged 0.5 snap the velocity is zeroed and the acceleration
 *    cleared (observer_update_accelerations 518-583), so the distance ease starts from rest and runs over T2 = 3.0 - dt of the first
 *    frame (the pending timer of the second frame), from 0.5 to the random distance.
 *  - observer.c:observer_postcheck 1146-1261 and observer_check_penetration 1038-1144: unless ignore_obstructions (the dead camera does
 *    not set it) a ray focus -> focus - forward*(distance + 0.02) is traced, plus four side probes offset +-(distance*0.174) along up
 *    and along cross(up, forward) with a 10-step bisect; distance *= first_t when no side probe hit, else a blend toward the nearest
 *    probe. The ray tests structure, media and scenery objects, never bipeds. Final eye = focus - forward*distance.
 *  - camera/first_person_camera.c:first_person_camera_for_unit_and_vector 159-232: the pose we ease from is forward = player facing,
 *    up = observer_up_from_forward(forward), depth 0, offset 0, FOV = player's field of view (70 deg by default).
 *
 * HYPOTHESIS / DC adaptations (each also noted where it happens in deadcam.c):
 *  - The start velocity of orientation and FOV (the first-person look rate at the moment of death, observer_update_velocities
 *    "-displacement/dtime" branch) is taken as zero: a closed form needs a fixed axis, the effect is a slightly longer turn in the look
 *    direction, and only while the player was still turning when killed.
 *  - Water: observer_check_penetration ignores media when the focus is underwater and postcheck lifts the eye off the water surface
 *    (scenario_location_water_depth, 0.05). The Dreamcast level has no water query; both are skipped.
 *  - The trace callback is the level's world trace (BSP, scenery, door panels; no actors), radius 0. OpenCE's flags are the same set.
 *  - Real time: the caller must pass the frame's real dt (not the 1/30 s game tick). A paused game passes 0 and nothing advances,
 *    exactly as observer_update skips observer_pass_time when dtime == 0 (observer.c:1330).
 */
#ifndef DEADCAM_H
#define DEADCAM_H

#include <stdint.h>

#define DEADCAM_TIMER 3.0f                      /* dead_camera_constants.dead_timer: seconds of smoothing, also the first-frame test */
#define DEADCAM_FIRST_DISTANCE 0.5f             /* depth snapped to on the first frame */
#define DEADCAM_SAFE_DISTANCE 0.02f             /* observer_check_penetration safe_distance */
#define DEADCAM_PROBE_ANGLE 0.174f              /* observer.c sine_region_angle: side probes sit distance*0.174 off the ray */
#define DEADCAM_DIST_MIN 2.0f
#define DEADCAM_DIST_MAX 6.0f
#define DEADCAM_PITCH_MIN 0.47123894f           /* 27 deg; the camera looks DOWN, facing.pitch = -pitch */
#define DEADCAM_PITCH_MAX 1.0995574f            /* 63 deg */
#define DEADCAM_FOV 1.2217305f                  /* 70 deg, radians (OpenCE field_of_view is horizontal) */

typedef struct {
    float dist;             /* the random end distance, 2..6 */
    float yaw, pitch;       /* fixed facing, radians; pitch is negative (down) */
    float timer;            /* camera->timer: 3.0 at creation, minus every real dt, may go negative */
    float dist_span;        /* T2: camera->timer after the first advancing frame, the duration of the 0.5 -> dist ease */
    float dist_now;         /* focus distance after the last advance, before the ray clamp (0 until the first advance) */
    float orient_u;         /* 0..1 progress of the orientation / FOV ease along the 3 s curve */
    float fov0, fov1;       /* first-person FOV and the dead camera's 70 deg */
    float eye0[3];          /* observer position at creation: the focus when the unit is gone, and the pose before the first advance */
    float focus[3];         /* last focus the observer has seen (stale across a dt == 0 call, like the observer) */
    float fwd0[3], up0[3];  /* first-person pose we ease from */
    float fwd1[3], up1[3];  /* the fixed dead pose we ease to */
    float q0[4], q1[4];     /* the same two poses as quaternions, (w, x, y, z) */
    uint8_t active, advanced, pad[2];   /* advanced: at least one dt > 0 frame has run (the 0.5 snap happened) */
} deadcam_t;

/* What the renderer uses. Halo world space, Z up. */
typedef struct {
    float eye[3];           /* camera position, after the ray clamp */
    float forward[3];       /* unit */
    float up[3];            /* unit, perpendicular to forward */
    float focus[3];         /* the corpse centre the camera orbits (hangs off) */
    float fov;              /* radians, horizontal, pinned to [0.001, pi/2] like observer_postcheck */
    float distance;         /* eye distance from the focus after the clamp */
    float wanted;           /* distance before the clamp (the eased 0.5 -> 2..6 value) */
} deadcam_view_t;

/* trace: world ray from -> to, radius 0; returns the unobstructed fraction in [0, 1], 1 = clear (matches gameplay_world_t.trace). */
typedef float (*deadcam_trace_fn)(void *user, const float from[3], const float to[3], float radius);

/* observer_up_from_forward (observer.c): right = (f.y, -f.x, 0) normalised (+X if degenerate), up = cross(right, forward). */
void deadcam_up_from_forward(const float forward[3], float up[3]);

/* The minimum-jerk curve S(u) = 10u^3 - 15u^4 + 6u^5, u clamped to [0, 1]. */
float deadcam_ease(float u);

/* dead_camera_new. rng_seed is the LOCAL (render only, never the gameplay) random seed; it is advanced three times, in OpenCE order:
 * distance, yaw, pitch. NULL uses a throwaway seed of 0 (deterministic). eye/forward/fov are the first-person camera at the moment
 * of death (eye = the observer position, forward = the player's facing, fov = the player's current FOV); a NULL, non-finite or zero
 * forward falls back to +X, a non-finite or out of range fov to 70 deg, a non-finite eye to the origin. Replaces whatever cam held. */
void deadcam_start(deadcam_t *cam, uint32_t *rng_seed, const float eye[3], const float forward[3], float fov);

/* dead_camera_update + observer_update + observer_postcheck for one frame. real_dt is the frame's REAL seconds. focus_pos is the
 * unit's bounding-sphere centre (pelvis node 0 matrix * (-0.02, 0, 0), objects.c:3085), or NULL when the corpse is gone, in which case
 * the creation eye is used. A non-finite focus keeps the previous one. dt <= 0, NaN or inf does not advance the camera (the view
 * of the current state is still produced). trace may be NULL (no world). Returns 1 and fills *out when the camera is active, 0
 * (out untouched) if deadcam_start was never called or deadcam_done ran. */
int deadcam_update(deadcam_t *cam, float real_dt, const float focus_pos[3], deadcam_trace_fn trace, void *user, deadcam_view_t *out);

/* Leave the dead camera (the unit exists again: director_choose_game_perspective(TRUE) rebuilds the first-person camera). */
void deadcam_done(deadcam_t *cam);

int deadcam_active(const deadcam_t *cam);

#endif
