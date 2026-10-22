/* The camera observer of OpenCE (camera/observer.c): every camera parameter moves toward its command's target along a quintic re-planned each update
 * from where it is, how fast it moves and how fast that changes (observer_update_polynomial :761-846), so a new command never restarts the motion from
 * rest. Portable C (no KOS / PVR), host tested by tests/cam_observer_test.c. Used by the baked cutscenes (level.c), the in-level scripted cameras
 * (level.c script_camera_*) and the title screen (scene.c).
 *
 *   OpenCE (D:/Workspace-Claude/game-decomps/xbox/OpenCE/source)
 *     camera/observer.c   observer_set_camera :488-516 (the first command jumps), observer_update_command :712-759 (a parameter timer below the last
 *                         one keeps min(last, 2) unless forced), observer_pass_time :1274-1302 (displacements, polynomial, accelerations, velocities,
 *                         positions, timers), observer_update_accelerations :518-583 (over the parameter's maximum acceleration the parameter, and
 *                         every one on the same timer, jumps), observer_update_velocities :585-646 (a forced command ends at rest),
 *                         observer_update_positions :861-981 (orientation as a rotation about the displacement's axis), observer_find_displacement
 *                         :1006-1034, observer_postcheck :1144-1261 (focus + offset in the heading frame, eye = focus - forward x distance)
 *     camera/camera_scripting.c scripted_camera_update :380-433 (the valid and force-time flags; a relative point: focus = the object's centre on a
 *                         position timer of 0, offset in the heading frame, depth along forward)
 * DEPARTURES: observer_check_penetration (the camera pulled in front of a wall on a relative point) and the water skin nudge are the caller's; the
 * focus velocity term of the focus position (always 0 for a scripted camera) is not kept. */
#ifndef CAM_OBSERVER_H
#define CAM_OBSERVER_H

enum { CAM_OBS_FOCUS, CAM_OBS_OFFSET, CAM_OBS_DISTANCE, CAM_OBS_FOV, CAM_OBS_ORIENTATION, CAM_OBS_PARAMETERS };

typedef struct {
    float focus[3];      /* focus position, world */
    float offset[3];     /* focus offset in the heading frame (x along the heading, y left of it, z up) */
    float distance;      /* eye = focus' - forward x distance */
    float fov;           /* radians */
    float forward[3], up[3];   /* unit, orthogonal */
} cam_obs_params_t;

typedef struct {
    cam_obs_params_t cur, target;
    float timer[CAM_OBS_PARAMETERS];
    float vel[11], acc[11], a[11], b[11], c[11], f[11];
    int valid;
} cam_observer_t;

void cam_observer_reset(cam_observer_t *o);   /* the next command jumps (observer_set_camera's first command) */
/* A scripted camera command (force-time): every parameter heads for `target` over `seconds`; 0 (or the first command) jumps. follow_focus: a relative
 * point, whose focus position has a timer of 0 that keeps min(remaining, 2) of a transition still under way (observer_update_command). */
void cam_observer_command(cam_observer_t *o, const cam_obs_params_t *target, float seconds, int follow_focus);
/* The focus target moved (a relative point follows its object every tick); its timer is unchanged. */
void cam_observer_retarget_focus(cam_observer_t *o, const float focus[3]);
/* observer_pass_time over dt seconds (nothing for dt <= 0). */
void cam_observer_update(cam_observer_t *o, float dt);
/* observer_postcheck: the eye, its axes and field of view. */
void cam_observer_result(const cam_observer_t *o, float eye[3], float forward[3], float up[3], float *fov);
/* A camera point relative to an object (camera_scripting.c :413-433): its offset in the heading frame and depth for a point `point` (world offset from
 * the focus) seen along `forward`. */
void cam_observer_relative(const float point[3], const float forward[3], float offset[3], float *distance);
/* level.c set_camera's angles <-> axes (forward (cp cy, cp sy, sp); up = cos roll x up0 - sin roll x right0, right0 (sy, -cy, 0)). */
void cam_obs_axes(float yaw, float pitch, float roll, float forward[3], float up[3]);
void cam_obs_angles(const float forward[3], const float up[3], float *yaw, float *pitch, float *roll);

#endif
