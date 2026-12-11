#include <math.h>
#include <string.h>
#include <sh4zam/shz_sh4zam.h>
#include "deadcam.h"
#include "dce_mem.h"

#define PI_F 3.14159265358979323846f
#define WORLD_LIMIT 5000.0f             /* observer_postcheck pins every world coordinate to +-5000 */

/* -ffast-math (the DC build) folds v == v to true, so test the exponent bits instead. */
static int finite_f(float v) {
    uint32_t u;
    dce_memcpy(&u, &v, sizeof u);
    return (u & 0x7F800000u) != 0x7F800000u;
}
static int finite3(const float v[3]) { return finite_f(v[0]) && finite_f(v[1]) && finite_f(v[2]); }
static float pin(float v, float lo, float hi) { return shz_clampf(v, lo, hi); }

static shz_vec3_t load3(const float a[3]) { return shz_vec3_init(a[0], a[1], a[2]); }
static void store3(float o[3], shz_vec3_t v) { o[0] = v.x; o[1] = v.y; o[2] = v.z; }

float deadcam_ease(float u) {
    if (!finite_f(u) || u <= 0.0f) return 0.0f;
    if (u >= 1.0f) return 1.0f;
    return u * u * u * (10.0f + u * (-15.0f + 6.0f * u));   /* the quintic of observer_update_polynomial with zero end velocity/acceleration */
}

void deadcam_up_from_forward(const float forward[3], float up[3]) {
    shz_vec3_t f = load3(forward);
    shz_vec3_t right = shz_vec3_init(f.y, -f.x, 0.0f);
    float len2 = shz_vec3_dot(right, right);
    right = len2 > 1.0e-20f ? shz_vec3_normalize(right) : shz_vec3_init(1.0f, 0.0f, 0.0f);   /* normalize3d(&right) == 0 */
    store3(up, shz_vec3_cross(right, f));
}

/* The pose as a quaternion, built exactly as shz_quat_from_look_axis (SH4ZAM's source/shz_quat.c, not inline so the host test
 * would need that object) from the inline pieces: columns left = up x forward (Halo's left), up, forward. Stored (w, x, y, z). */
static void pose_quat(const float fwd[3], const float up[3], float q[4]) {
    shz_mat4x4_t m;
    dce_memset(&m, 0, sizeof m);
    m.forward = shz_vec3_vec4(shz_vec3_normalize(load3(fwd)), 0.0f);
    m.left = shz_vec3_vec4(shz_vec3_normalize(shz_vec3_cross(load3(up), m.forward.xyz)), 0.0f);
    m.up = shz_vec3_vec4(shz_vec3_normalize(shz_vec3_cross(m.forward.xyz, m.left.xyz)), 0.0f);
    shz_quat_t r = shz_mat4x4_to_quat(&m);
    q[0] = r.w; q[1] = r.x; q[2] = r.y; q[3] = r.z;
}

static shz_quat_t load_quat(const float q[4]) { return shz_quat_init(q[0], q[1], q[2], q[3]); }

/* real_seed_random_range (math/random_math.c:211-217): seed = seed*1664525 + 1013904223, r = (seed>>16)/65535 so [0, 1] inclusive. */
static float seed_range(uint32_t *seed, float lo, float hi) {
    *seed = *seed * 1664525u + 1013904223u;
    float r = (float)(*seed >> 16) / 65535.0f;
    return shz_lerpf(lo, hi, r);
}

void deadcam_start(deadcam_t *cam, uint32_t *rng_seed, const float eye[3], const float forward[3], float fov) {
    if (!cam) return;
    uint32_t local = 0;
    uint32_t *seed = rng_seed ? rng_seed : &local;
    float eye_in[3] = {0.0f, 0.0f, 0.0f}, fwd_in[3] = {1.0f, 0.0f, 0.0f};   /* copied first: the inputs may live inside *cam */
    if (eye && finite3(eye)) dce_memcpy(eye_in, eye, sizeof eye_in);
    if (forward && finite3(forward) && shz_vec3_dot(load3(forward), load3(forward)) > 1.0e-12f)
        store3(fwd_in, shz_vec3_normalize(load3(forward)));
    dce_memset(cam, 0, sizeof *cam);

    /* dead_camera_new, draw order is the statement order: distance, yaw, pitch (dead_camera.c:106-110) */
    cam->dist = seed_range(seed, DEADCAM_DIST_MIN, DEADCAM_DIST_MAX);
    cam->yaw = seed_range(seed, 0.0f, 2.0f * PI_F);
    cam->pitch = -seed_range(seed, DEADCAM_PITCH_MIN, DEADCAM_PITCH_MAX);
    cam->timer = DEADCAM_TIMER;
    cam->fov1 = DEADCAM_FOV;
    cam->orient_u = 0.0f;

    for (int i = 0; i < 3; i++) cam->eye0[i] = pin(eye_in[i], -WORLD_LIMIT, WORLD_LIMIT);
    dce_memcpy(cam->focus, cam->eye0, sizeof cam->focus);     /* the first-person camera: depth 0, so the eye IS the focus */
    cam->fov0 = finite_f(fov) && fov >= 0.001f && fov <= PI_F * 0.5f ? fov : DEADCAM_FOV;

    dce_memcpy(cam->fwd0, fwd_in, sizeof fwd_in);
    deadcam_up_from_forward(cam->fwd0, cam->up0);

    /* vector3d_from_euler_angles2d (real_math.c:2493): (cos yaw cos pitch, sin yaw cos pitch, sin pitch); negative pitch looks down */
    shz_sincos_t sy = shz_sincosf(cam->yaw), sp = shz_sincosf(cam->pitch);
    cam->fwd1[0] = sy.cos * sp.cos; cam->fwd1[1] = sy.sin * sp.cos; cam->fwd1[2] = sp.sin;
    deadcam_up_from_forward(cam->fwd1, cam->up1);
    pose_quat(cam->fwd0, cam->up0, cam->q0);
    pose_quat(cam->fwd1, cam->up1, cam->q1);
    cam->active = 1;
}

void deadcam_done(deadcam_t *cam) { if (cam) dce_memset(cam, 0, sizeof *cam); }
int deadcam_active(const deadcam_t *cam) { return cam && cam->active; }

/* observer_collision_test_with_t: a hit reports its fraction t, a miss leaves t alone. The level trace returns 1.0 for clear. */
static int ray_hit(deadcam_trace_fn trace, void *user, shz_vec3_t a, shz_vec3_t b, float *t) {
    float A[3], B[3];
    store3(A, a); store3(B, b);
    float f = trace(user, A, B, 0.0f);
    if (!finite_f(f) || !(f < 1.0f)) return 0;
    *t = f < 0.0f ? 0.0f : f;
    return 1;
}

/* observer_check_penetration (observer.c:1038-1144) with safe_distance 0.02; returns the new distance. The media/underwater skip is
 * left out (no water query on the Dreamcast level). */
static float check_penetration(deadcam_trace_fn trace, void *user, shz_vec3_t focus, shz_vec3_t fwd, shz_vec3_t up, float distance) {
    float first_t = 1.0f;
    shz_vec3_t desired = shz_vec3_sub(focus, shz_vec3_scale(fwd, distance + DEADCAM_SAFE_DISTANCE));
    float t;
    if (ray_hit(trace, user, focus, desired, &t)) first_t = t;

    float best_t = first_t, best_sign = 0.0f;
    int best = -1;
    float step = distance * DEADCAM_PROBE_ANGLE;
    shz_vec3_t pert[2] = {shz_vec3_scale(up, step), shz_vec3_scale(shz_vec3_cross(up, fwd), step)};
    for (int probe = 0; probe < 4; probe++) {   /* TEST_FLAG(probe, 1) tests bit 1 (probe & 2): the probes are (up,-) (side,-) (up,+) (side,+) */
        float sign = (probe & 2) ? 1.0f : -1.0f;
        shz_vec3_t dest = shz_vec3_add(desired, shz_vec3_scale(pert[probe & 1], sign));
        if (ray_hit(trace, user, focus, dest, &t) && t < best_t) { best_t = t; best = probe & 1; best_sign = sign; }
    }
    if (best < 0) return distance * first_t;

    float lower = 0.0f, upper = best_sign, last_miss_t = first_t, last_hit_t = best_t;
    for (int i = 0; i < 10; i++) {
        float middle = (upper + lower) * 0.5f;
        shz_vec3_t dest = shz_vec3_add(desired, shz_vec3_scale(pert[best], middle));
        int hit = ray_hit(trace, user, focus, dest, &t);
        if (hit && shz_fabsf(t - last_hit_t) < 0.1f) { upper = middle; last_hit_t = t; }
        else { lower = middle; last_miss_t = hit ? t : 1.0f; }
    }
    float scale = shz_fabsf(last_miss_t < last_hit_t ? lower : upper);
    return distance * shz_lerpf(best_t, first_t, scale);
}

/* One advancing frame: dead_camera_update's command, then observer_update_command / observer_pass_time collapsed into closed forms.
 * Requires dt > 0 and finite. */
static void advance(deadcam_t *c, float dt, const float focus_pos[3]) {
    if (!focus_pos) dce_memcpy(c->focus, c->eye0, sizeof c->focus);    /* object_try_and_get failed: camera->position (dead_camera.c:140) */
    else if (finite3(focus_pos)) dce_memcpy(c->focus, focus_pos, sizeof c->focus);   /* else keep the last one rather than jump */

    float before = c->timer;
    int first = before == DEADCAM_TIMER;                 /* the exact-equality first-frame test (dead_camera.c:~165) */
    float rem = (before > 0.0f ? before : 0.0f) - dt;    /* parameter timer after this dtime (observer_update_positions remaining_time) */
    c->timer = before - dt;                              /* camera->timer -= seconds_elapsed */

    if (first) {
        c->dist_now = DEADCAM_FIRST_DISTANCE;            /* depth 0.5, distance_flags 3, timer 0: a snap with zero velocity and acceleration */
        c->dist_span = c->timer;                         /* the second frame's pending timer: T2 */
    } else if (rem > 0.0f && c->dist_span > 0.0f) {
        float u = 1.0f - rem / c->dist_span;
        c->dist_now = shz_lerpf(DEADCAM_FIRST_DISTANCE, c->dist, deadcam_ease(u));
    } else {
        c->dist_now = c->dist;                           /* remaining_time <= 0: snapped to the target */
    }

    /* orientation and FOV: pending timer 3.0 on the first frame, the quintic is the same one every later frame (see the header) */
    float u = rem > 0.0f ? 1.0f - rem / DEADCAM_TIMER : 1.0f;
    if (u < c->orient_u) u = c->orient_u;                /* never run backwards on float noise */
    c->orient_u = pin(u, 0.0f, 1.0f);
    c->advanced = 1;
}

int deadcam_update(deadcam_t *c, float real_dt, const float focus_pos[3], deadcam_trace_fn trace, void *user, deadcam_view_t *out) {
    if (!c || !c->active || !out) return 0;
    if (finite_f(real_dt) && real_dt > 0.0f) advance(c, real_dt, focus_pos);

    /* observer_postcheck: pose from the eased orientation */
    float s = deadcam_ease(c->orient_u);
    shz_vec3_t fwd, up;
    if (!c->advanced || c->orient_u <= 0.0f) { fwd = load3(c->fwd0); up = load3(c->up0); }
    else if (c->orient_u >= 1.0f) { fwd = load3(c->fwd1); up = load3(c->up1); }
    else {
        /* geodesic from the first-person pose to the dead pose, eased by S: the rotation-vector application of the observer */
        shz_quat_t q = shz_quat_normalize(shz_quat_slerp(load_quat(c->q0), load_quat(c->q1), s));
        fwd = shz_vec3_normalize_safe(shz_quat_transform_vec3(q, shz_vec3_init(0.0f, 0.0f, 1.0f)));
        up = shz_quat_transform_vec3(q, shz_vec3_init(0.0f, 1.0f, 0.0f));
        up = shz_vec3_normalize_safe(shz_vec3_sub(up, shz_vec3_scale(fwd, shz_vec3_dot(up, fwd))));   /* keep (forward, up) orthonormal */
    }

    shz_vec3_t focus = load3(c->focus);
    focus = shz_vec3_init(pin(focus.x, -WORLD_LIMIT, WORLD_LIMIT), pin(focus.y, -WORLD_LIMIT, WORLD_LIMIT), pin(focus.z, -WORLD_LIMIT, WORLD_LIMIT));
    float wanted = pin(c->dist_now, 0.0f, WORLD_LIMIT);
    float dist = wanted;
    if (dist != 0.0f && trace) dist = check_penetration(trace, user, focus, fwd, up, dist);   /* ignore_obstructions is not set */
    if (!finite_f(dist) || dist < 0.0f) dist = 0.0f;

    shz_vec3_t eye = shz_vec3_sub(focus, shz_vec3_scale(fwd, dist));
    store3(out->eye, shz_vec3_init(pin(eye.x, -WORLD_LIMIT, WORLD_LIMIT), pin(eye.y, -WORLD_LIMIT, WORLD_LIMIT), pin(eye.z, -WORLD_LIMIT, WORLD_LIMIT)));
    store3(out->forward, fwd);
    store3(out->up, up);
    store3(out->focus, focus);
    out->fov = pin(c->orient_u >= 1.0f ? c->fov1 : shz_lerpf(c->fov0, c->fov1, s), 0.001f, PI_F * 0.5f);
    out->distance = dist;
    out->wanted = wanted;
    return 1;
}
