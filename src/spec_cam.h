#ifndef SPEC_CAM_H
#define SPEC_CAM_H
/* The spectator camera of a dev image (MP_SPECTATE): it orbits one match player.
 * OpenCE basis: camera/orbiting_camera.c orbiting_camera_update :47-162 (a director debug
 * camera, director.c :589-596). The focus is the unit's camera position 0.52 wu higher, the
 * stick turns the facing with the pitch pinned to +-72 degrees, a zoom moves the distance by a
 * third of its amount down to 0.6 wu, the field of view is 50 degrees.
 * Departures (dev only): no obstruction test, the view passes through walls; the camera snaps
 * instead of the observer's 0.5 s ease; the distance stops at the observer's 5000 wu limit. */
#include <sh4zam/shz_sh4zam.h>
#include "deadcam.h"

#define SPEC_CAM_LIFT 0.52f              /* orbiting_camera_constants vertical_offset */
#define SPEC_CAM_FOV 0.87266463f         /* 50 degrees, radians */
#define SPEC_CAM_PITCH_MAX 1.25663706f   /* 72 degrees, radians */
#define SPEC_CAM_DISTANCE_MIN 0.6f
#define SPEC_CAM_DISTANCE_MAX 5000.0f
#define SPEC_CAM_ZOOM_SHARE (1.0f / 3.0f)
#define SPEC_CAM_START_DISTANCE 3.0f     /* the port's choice: OpenCE starts at the director's */

typedef struct {
    float yaw;
    float pitch;
    float distance;
} spec_cam_t;

static inline void spec_cam_reset(spec_cam_t *c, float yaw) {
    c->yaw = yaw;
    c->pitch = 0.0f;
    c->distance = SPEC_CAM_START_DISTANCE;
}

/* One frame of input: yaw and pitch deltas in radians, `zoom` in wu (positive moves in). */
static inline void spec_cam_turn(spec_cam_t *c, float yaw, float pitch, float zoom) {
    c->yaw -= yaw;
    c->pitch = shz_clampf(c->pitch - pitch, -SPEC_CAM_PITCH_MAX, SPEC_CAM_PITCH_MAX);
    const float distance = c->distance - zoom * SPEC_CAM_ZOOM_SHARE;
    c->distance = shz_clampf(distance, SPEC_CAM_DISTANCE_MIN, SPEC_CAM_DISTANCE_MAX);
}

/* The view around `eye_at`, the followed unit's camera position. */
static inline void spec_cam_view(const spec_cam_t *c, const float eye_at[3], deadcam_view_t *v) {
    const shz_sincos_t y = shz_sincosf(c->yaw);
    const shz_sincos_t p = shz_sincosf(c->pitch);
    v->forward[0] = p.cos * y.cos;
    v->forward[1] = p.cos * y.sin;
    v->forward[2] = p.sin;
    v->up[0] = -p.sin * y.cos;
    v->up[1] = -p.sin * y.sin;
    v->up[2] = p.cos;
    v->focus[0] = eye_at[0];
    v->focus[1] = eye_at[1];
    v->focus[2] = eye_at[2] + SPEC_CAM_LIFT;
    for (int k = 0; k < 3; k++)
        v->eye[k] = shz_fmaf(-c->distance, v->forward[k], v->focus[k]);
    v->fov = SPEC_CAM_FOV;
}
#endif
