/* OpenCE camera/observer.c, the parts a scripted camera drives (see cam_observer.h). */
#include <string.h>
#include <sh4zam/shz_sh4zam.h>
#include "cam_observer.h"
#include "atan2_refined.h"
#include "dce_mem.h"

static const int value_count[CAM_OBS_PARAMETERS] = { 3, 3, 1, 1, 3 };   /* observer_parameter_derivative_real_counts :313 */
static const int value_first[CAM_OBS_PARAMETERS] = { 0, 3, 6, 7, 8 };
static const float max_acceleration[CAM_OBS_PARAMETERS] = { 1500.0f, 1500.0f, 100000.0f, 100000.0f, 100000.0f };   /* :292 */

static shz_vec3_t v3(const float p[3]) { return shz_vec3_init(p[0], p[1], p[2]); }
static void put3(float out[3], shz_vec3_t v) { out[0] = v.x; out[1] = v.y; out[2] = v.z; }

/* The angle <-> axes conversions: shz_sincosf, and atan2_refined / asin_refined (2026-11-08: approximate SH4ZAM maths allowed). Plain
 * shz_atan2f / shz_asinf would leave a camera at rest up to 0.01 rad (0.6 degrees) off its point; refined, the round trip is under one fsca step
 * (9.6e-5 rad, 0.05 px) on the SH-4. Once per frame. */
void cam_obs_axes(float yaw, float pitch, float roll, float forward[3], float up[3]) {
    shz_sincos_t y = shz_sincosf(yaw), p = shz_sincosf(pitch), r = shz_sincosf(roll);
    const float right0[3] = { y.sin, -y.cos, 0.0f }, up0[3] = { -p.sin * y.cos, -p.sin * y.sin, p.cos };
    forward[0] = p.cos * y.cos; forward[1] = p.cos * y.sin; forward[2] = p.sin;
    for (int k = 0; k < 3; k++) up[k] = up0[k] * r.cos - right0[k] * r.sin;
}

void cam_obs_angles(const float forward[3], const float up[3], float *yaw, float *pitch, float *roll) {
    *yaw = atan2_refined(forward[1], forward[0]);
    *pitch = asin_refined(forward[2]);
    shz_sincos_t y = shz_sincosf(*yaw), p = shz_sincosf(*pitch);
    const shz_vec3_t right0 = shz_vec3_init(y.sin, -y.cos, 0.0f), up0 = shz_vec3_init(-p.sin * y.cos, -p.sin * y.sin, p.cos), u = v3(up);
    *roll = atan2_refined(-shz_vec3_dot(u, right0), shz_vec3_dot(u, up0));
}

void cam_observer_relative(const float point[3], const float forward[3], float offset[3], float *distance) {
    /* camera_scripting.c :413-433: dot = point . forward (clamped to <= 0), depth = -dot, offset = point - dot x forward, turned into the heading frame */
    float dot = shz_vec3_dot(v3(point), v3(forward));
    if (dot > 0.0f) dot = 0.0f;
    *distance = -dot;
    float o[3] = { point[0] - dot * forward[0], point[1] - dot * forward[1], point[2] - dot * forward[2] };
    shz_sincos_t h = shz_sincosf(atan2_refined(forward[1], forward[0]));
    offset[0] = o[0] * h.cos + h.sin * o[1];
    offset[1] = h.sin * o[0] - h.cos * o[1];
    offset[2] = o[2];
}

void cam_observer_reset(cam_observer_t *o) { dce_memset(o, 0, sizeof(*o)); }

void cam_observer_command(cam_observer_t *o, const cam_obs_params_t *target, float seconds, int follow_focus) {
    if (!(seconds > 0.0f)) seconds = 0.0f;
    if (!o->valid) {   /* observer_set_camera :500-513: the first command jumps */
        dce_memset(o, 0, sizeof(*o));
        o->cur = o->target = *target;
        o->valid = 1;
        return;
    }
    float last_focus = o->timer[CAM_OBS_FOCUS];
    o->target = *target;
    for (int p = 0; p < CAM_OBS_PARAMETERS; p++) o->timer[p] = seconds;   /* _observer_command_force_time_bit: the command's timer */
    if (follow_focus)   /* position timer 0 with the time-valid flag: below the last one it keeps min(last, 2) (observer_update_command :729-738) */
        o->timer[CAM_OBS_FOCUS] = 0.0f < last_focus ? (last_focus < 2.0f ? last_focus : 2.0f) : 0.0f;
}

void cam_observer_retarget_focus(cam_observer_t *o, const float focus[3]) { dce_memcpy(o->target.focus, focus, sizeof(o->target.focus)); }

/* observer_rotational_displacement :986-1004: the rotation (axis x angle) that turns frame 0 into frame 1 (columns forward, left = up x forward, up) */
static shz_vec3_t rotation_between(const float f0[3], const float u0[3], const float f1[3], const float u1[3]) {
    const shz_vec3_t F0 = v3(f0), U0 = v3(u0), F1 = v3(f1), U1 = v3(u1);
    const shz_vec3_t L0 = shz_vec3_cross(U0, F0), L1 = shz_vec3_cross(U1, F1);
    shz_vec3_t v = shz_vec3_scale(shz_vec3_add(shz_vec3_add(shz_vec3_cross(F0, F1), shz_vec3_cross(L0, L1)), shz_vec3_cross(U0, U1)), 0.5f);
    float cosine = 0.5f * (shz_vec3_dot(F0, F1) + shz_vec3_dot(L0, L1) + shz_vec3_dot(U0, U1) - 1.0f);
    float sine = shz_sqrtf(shz_vec3_dot(v, v));
    if (sine > 1.0e-6f)
        return shz_vec3_scale(v, atan2_refined(sine, cosine) * shz_invf(sine));
    if (cosine > 0.0f)
        return shz_vec3_init(0.0f, 0.0f, 0.0f);
    /* a half turn: the axis is the longest column of R + I (R = F1 F0' + L1 L0' + U1 U0'); hand written, SH4ZAM has no matrix -> axis */
    float col[3][3], best = -1.0f;
    int pick = 0;
    for (int j = 0; j < 3; j++) {
        float fj = j == 0 ? F0.x : j == 1 ? F0.y : F0.z, lj = j == 0 ? L0.x : j == 1 ? L0.y : L0.z, uj = j == 0 ? U0.x : j == 1 ? U0.y : U0.z;
        shz_vec3_t c = shz_vec3_add(shz_vec3_add(shz_vec3_scale(F1, fj), shz_vec3_scale(L1, lj)), shz_vec3_scale(U1, uj));
        col[j][0] = c.x + (j == 0); col[j][1] = c.y + (j == 1); col[j][2] = c.z + (j == 2);
        float n = col[j][0] * col[j][0] + col[j][1] * col[j][1] + col[j][2] * col[j][2];
        if (n > best) { best = n; pick = j; }
    }
    shz_vec3_t axis = shz_vec3_init(col[pick][0], col[pick][1], col[pick][2]);
    float n = shz_sqrtf(shz_vec3_dot(axis, axis));
    return n > 1.0e-6f ? shz_vec3_scale(axis, 3.14159265f / n) : shz_vec3_init(0.0f, 0.0f, 3.14159265f);
}

/* observer_apply_rotational_displacement :849-859: forward and up turned about the displacement's axis by its length (Rodrigues) */
static void rotate_frame(float forward[3], float up[3], shz_vec3_t rotation) {
    float angle = shz_sqrtf(shz_vec3_dot(rotation, rotation));
    if (angle == 0.0f) return;
    shz_vec3_t k = shz_vec3_scale(rotation, shz_invf(angle));
    shz_sincos_t sc = shz_sincosf(angle);
    for (int w = 0; w < 2; w++) {
        float *t = w ? up : forward;
        shz_vec3_t v = v3(t);
        shz_vec3_t r = shz_vec3_add(shz_vec3_add(shz_vec3_scale(v, sc.cos), shz_vec3_scale(shz_vec3_cross(k, v), sc.sin)),
                                    shz_vec3_scale(k, shz_vec3_dot(k, v) * (1.0f - sc.cos)));
        put3(t, r);
    }
}

/* :974-980 the axes made orthonormal again */
static void orthonormalize(float forward[3], float up[3]) {
    shz_vec3_t f = v3(forward), u = v3(up);
    f = shz_vec3_scale(f, shz_inv_sqrtf(shz_vec3_dot(f, f)));
    shz_vec3_t left = shz_vec3_cross(u, f);
    u = shz_vec3_cross(f, left);
    u = shz_vec3_scale(u, shz_inv_sqrtf(shz_vec3_dot(u, u)));
    put3(forward, f); put3(up, u);
}

void cam_observer_update(cam_observer_t *o, float dt) {
    if (!o->valid || !(dt > 0.0f)) return;
    /* observer_update_displacements: target - current, the orientation as a rotation */
    float disp[11];
    for (int k = 0; k < 3; k++) { disp[k] = o->target.focus[k] - o->cur.focus[k]; disp[3 + k] = o->target.offset[k] - o->cur.offset[k]; }
    disp[6] = o->target.distance - o->cur.distance;
    disp[7] = o->target.fov - o->cur.fov;
    shz_vec3_t rot = rotation_between(o->cur.forward, o->cur.up, o->target.forward, o->target.up);
    disp[8] = rot.x; disp[9] = rot.y; disp[10] = rot.z;
    /* observer_update_polynomial: from the displacement, velocity and acceleration, a quintic in the time remaining that ends at the target at rest */
    for (int p = 0; p < CAM_OBS_PARAMETERS; p++) {
        float t = o->timer[p];
        if (!(t > dt)) continue;
        float i1 = shz_invf(t), i2 = i1 * i1, i3 = i2 * i1, i4 = i3 * i1, i5 = i4 * i1;
        for (int v = value_first[p]; v < value_first[p] + value_count[p]; v++) {
            o->a[v] = o->acc[v] * i3 * 0.5f - (o->vel[v] * i4 * 3.0f + disp[v] * i5 * 6.0f);
            o->b[v] = o->vel[v] * i3 * 7.0f + disp[v] * i4 * 15.0f - o->acc[v] * i2;
            o->c[v] = o->acc[v] * i1 * 0.5f - (o->vel[v] * i2 * 4.0f + disp[v] * i3 * 10.0f);
            o->f[v] = disp[v];
        }
    }
    /* observer_update_accelerations: over the maximum, that parameter (and every one on the same timer) jumps */
    for (int p = 0; p < CAM_OBS_PARAMETERS; p++) {
        float r = o->timer[p] - dt;
        for (int v = value_first[p]; v < value_first[p] + value_count[p]; v++) {
            if (r > 0.0f) {
                o->acc[v] = 20.0f * o->a[v] * r * r * r + 12.0f * o->b[v] * r * r + 6.0f * o->c[v] * r;
                if (o->acc[v] > max_acceleration[p] || o->acc[v] < -max_acceleration[p]) {
                    for (int q = 0; q < CAM_OBS_PARAMETERS; q++)
                        if (q != p && o->timer[q] == o->timer[p]) o->timer[q] = 0.0f;
                    o->timer[p] = 0.0f;
                    r = 0.0f;
                }
            } else
                o->acc[v] = 0.0f;
        }
    }
    /* observer_update_velocities (a forced command: at rest once its timer ran out) and observer_update_positions */
    for (int p = 0; p < CAM_OBS_PARAMETERS; p++) {
        float r = o->timer[p] - dt;
        float delta[3] = { 0.0f, 0.0f, 0.0f };
        for (int v = value_first[p], k = 0; v < value_first[p] + value_count[p]; v++, k++) {
            if (r > 0.0f) {
                float r2 = r * r, r3 = r2 * r, r4 = r3 * r, r5 = r4 * r;
                o->vel[v] = 5.0f * o->a[v] * r4 + 4.0f * o->b[v] * r3 + 3.0f * o->c[v] * r2;
                delta[k] = o->a[v] * r5 + o->b[v] * r4 + o->c[v] * r3 + o->f[v];
            } else
                o->vel[v] = 0.0f;
        }
        if (r > 0.0f) {
            if (p == CAM_OBS_FOCUS) for (int k = 0; k < 3; k++) o->cur.focus[k] += delta[k];
            else if (p == CAM_OBS_OFFSET) for (int k = 0; k < 3; k++) o->cur.offset[k] += delta[k];
            else if (p == CAM_OBS_DISTANCE) o->cur.distance += delta[0];
            else if (p == CAM_OBS_FOV) o->cur.fov += delta[0];
            else rotate_frame(o->cur.forward, o->cur.up, shz_vec3_init(delta[0], delta[1], delta[2]));
        } else {   /* snapped to the target */
            if (p == CAM_OBS_FOCUS) dce_memcpy(o->cur.focus, o->target.focus, sizeof(o->cur.focus));
            else if (p == CAM_OBS_OFFSET) dce_memcpy(o->cur.offset, o->target.offset, sizeof(o->cur.offset));
            else if (p == CAM_OBS_DISTANCE) o->cur.distance = o->target.distance;
            else if (p == CAM_OBS_FOV) o->cur.fov = o->target.fov;
            else { dce_memcpy(o->cur.forward, o->target.forward, sizeof(o->cur.forward)); dce_memcpy(o->cur.up, o->target.up, sizeof(o->cur.up)); }
        }
        o->timer[p] = r > 0.0f ? r : 0.0f;
    }
    orthonormalize(o->cur.forward, o->cur.up);
}

void cam_observer_result(const cam_observer_t *o, float eye[3], float forward[3], float up[3], float *fov) {
    /* observer_postcheck :1150-1165: the offset turned back by the heading, then the distance back along forward */
    shz_vec2_t h = shz_vec2_init(o->cur.forward[0], o->cur.forward[1]);
    h = shz_vec2_magnitude_sqr(h) > 1.0e-12f ? shz_vec2_normalize(h) : shz_vec2_init(1.0f, 0.0f);
    const float *off = o->cur.offset;
    const shz_vec2_t o2 = shz_vec2_init(off[0], off[1]);
    float focus[3] = { o->cur.focus[0] + shz_vec2_dot(o2, h), o->cur.focus[1] + shz_vec2_dot(o2, shz_vec2_init(h.y, -h.x)), o->cur.focus[2] + off[2] };
    float d = o->cur.distance > 0.0f ? o->cur.distance : 0.0f;
    for (int k = 0; k < 3; k++) eye[k] = focus[k] - o->cur.forward[k] * d;
    dce_memcpy(forward, o->cur.forward, 3 * sizeof(float));
    dce_memcpy(up, o->cur.up, 3 * sizeof(float));
    *fov = o->cur.fov;
}
