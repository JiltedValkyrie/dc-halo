#ifndef CHASECAM_H
#define CHASECAM_H
#include <stdint.h>

/* Observer smoothing between the first person view and the chase view (P-B4 open item 1, docs/archive/feature/VEHICLES.md "Driver mode").
 *
 * OpenCE (CONFIRMED by reading the source):
 *  - camera/director.c director_choose_game_perspective :621-651: when the player's perspective changes (a unit in a driver seat that asks for a
 *    third person camera, and back) director_set_camera(..., interpolate = !force) sets camera_change_pause = 1.0 s (:424).
 *  - camera/director.c director_update :1017-1043: while the pause is non-zero the observer command's timer is MAX(timer, pause) and the pause falls by
 *    the frame's time. When the new camera is the first person one and the pause is under 0.2 s, the pause is cleared and the focus position
 *    (parameter 0) and focus distance (parameter 2) get timer 0 with the valid and force bits: they snap for the last 0.2 s; the offset keeps easing.
 *  - camera/following_camera.c following_camera_update :191-322: the command is position = the unit's camera position (the vehicle's, or the seat's
 *    camera marker), offset / depth from the camera track at the facing pitch, velocity = the unit's velocity; a change of the crouch modifier or jump
 *    control raises parameter 1 (offset) with a 0.5 s timer; a change of unit or seat sets command.timer = 1.0 once initialized.
 *  - camera/first_person_camera.c first_person_camera_for_unit_and_vector :159-: offset 0, depth 0, position = the unit's camera position.
 *  - camera/observer.c observer_update :1304-1345, observer_update_command :712-759, observer_pass_time :1276-1302 (observer_update_displacements,
 *    observer_update_polynomial :761-839, observer_update_accelerations :518-583, observer_update_velocities :585-650, observer_update_positions
 *    :861-976) and observer_postcheck :1146-1261: every command parameter follows a quintic that reaches the target in its timer with zero end velocity
 *    and acceleration (the target's own velocity for the focus position), RE-FITTED EVERY FRAME from the current displacement, velocity and acceleration.
 *    The target moves each frame in a vehicle, so the recurrence is ported as written, not collapsed to a closed form.
 * Ported: parameters 0 (focus position), 1 (focus offset), 2 (focus distance), all the per-parameter timer rules, the acceleration limit (1500 / 1500 /
 * 100000 wu/s^2: a violation cancels the ease), the snap at the end. observer_postcheck (heading rotated offset, penetration, back off along the
 * facing) stays in vehicle_camera_place.
 * NOT ported, both identical in the two views here so their displacement is zero: parameter 3 (field of view; the port's chase and on-foot views are both
 * the unzoomed 70 degrees, and a zoom is cleared on boarding) and parameter 4 (orientation; both views look along the player's facing, free look
 * around the vehicle does not exist). Dreamcast adaptation: none for the maths. The frame time is the REAL seconds of the frame (clamped to 0.25 s),
 * OpenCE's is the game tick time; the observer's own timers are seconds either way. */

#define CHASECAM_REALS 7                 /* focus position 0-2, focus offset 3-5, focus distance 6 */
#define CHASECAM_PARAMS 3
#define CHASECAM_PAUSE 1.0f              /* director_set_camera camera_change_pause */
#define CHASECAM_RELEASE 0.2f            /* first person: focus position and distance snap in the pause's last 0.2 s */
#define CHASECAM_CROUCH_TIME 0.5f        /* following_camera_update parameter 1 timer */
#define CHASECAM_TICKS_PER_SECOND 30.0f  /* observer_update_polynomial: focus_velocity * 30 */
#define CHASECAM_MAX_DT 0.25f

typedef struct {
    float focus[3];       /* world: the unit's camera position */
    float offset[3];      /* heading relative: i along the facing's heading, j to its right, k up (following_camera_update command->offset) */
    float distance;       /* observer focus_distance: the camera backs off this far along the facing */
    float velocity[3];    /* the unit's velocity, wu per tick (command.focus_velocity) */
} chasecam_cmd_t;

typedef struct {
    int active;                       /* the smoother holds a pose (a transition or the chase view); 0: the plain first person view */
    int following;                    /* the director's last perspective: 1 chase, 0 first person */
    int crouched;                     /* following_camera.crouched */
    int have_foot;
    float pause;                      /* director camera_change_pause */
    float foot[CHASECAM_REALS];       /* the first person pose of the last frame on foot: where a transition starts */
    float p[CHASECAM_REALS];          /* observer->parameters */
    float target[CHASECAM_REALS];     /* observer->last_command.parameters */
    float focus_velocity[3];          /* last_command.focus_velocity */
    float timer[CHASECAM_PARAMS];     /* last_command.parameter_timers */
    uint8_t force[CHASECAM_PARAMS];   /* last_command.parameter_flags force bit */
    float vel[CHASECAM_REALS], acc[CHASECAM_REALS];                     /* observer->velocities / accelerations */
    float a[CHASECAM_REALS], b[CHASECAM_REALS], c[CHASECAM_REALS], d[CHASECAM_REALS], e[CHASECAM_REALS], f[CHASECAM_REALS];
} chasecam_t;

void chasecam_reset(chasecam_t *c);

/* A frame on foot with no transition running: remember the first person pose (the eye) as the place a boarding starts from. */
void chasecam_foot(chasecam_t *c, const float eye[3]);

/* One frame. following: 1 when the camera is the chase view this frame (seated), 0 for the first person view; crouched: the unit's crouch modifier or
 * jump control; cmd: this frame's target for that view (the first person target is focus = eye, offset 0, distance 0). Returns 1 and the smoothed command
 * in *out while the smoother is in charge (always while following; after the player left, until the ease has ended), 0 when the caller should use
 * the plain first person view (out is then cmd). dt is real seconds; dt <= 0 or not a number advances nothing (observer_update skips pass_time at 0). */
int chasecam_update(chasecam_t *c, float dt, int following, int crouched, const chasecam_cmd_t *cmd, chasecam_cmd_t *out);

/* 1 while a transition is easing (the pause or a parameter timer is running): the first person viewmodel stays hidden, as OpenCE's
 * director_get_perspective keeps perspective 1 (following) until the pause is over. */
int chasecam_busy(const chasecam_t *c);

#endif
