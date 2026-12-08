/* gcc -std=gnu17 -Wall -Wextra -Isrc -Ithird_party/SH4DER-PVR/third_party/sh4zam/include tests/cam_observer_test.c src/cam_observer.c -lm */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "cam_observer.h"

static int failures;
#define CHECK(cond, ...) do { if (!(cond)) { failures++; printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static cam_obs_params_t point(float x, float yaw, float pitch, float fov) {
    cam_obs_params_t p;
    memset(&p, 0, sizeof(p));
    p.focus[0] = x;
    p.fov = fov;
    cam_obs_axes(yaw, pitch, 0.0f, p.forward, p.up);
    return p;
}

static float eye_x(const cam_observer_t *o) { float e[3], f[3], u[3], fov; cam_observer_result(o, e, f, u, &fov); return e[0]; }

int main(void) {
    const float dt = 1.0f / 30.0f;
    cam_observer_t o;
    cam_observer_reset(&o);
    /* the first command jumps (observer_set_camera) */
    cam_obs_params_t a = point(0.0f, 0.0f, 0.0f, 1.2f), b = point(10.0f, 0.0f, 0.0f, 1.2f), c = point(20.0f, 0.0f, 0.0f, 1.2f);
    cam_observer_command(&o, &a, 3.0f, 0);
    CHECK(eye_x(&o) == 0.0f, "first command jumps: %f", eye_x(&o));
    /* from rest over 2 s: OpenCE's quintic from rest is 10t^3 - 15t^4 + 6t^5: half way at t = 1 s, the target at rest at 2 s */
    cam_observer_command(&o, &b, 2.0f, 0);
    for (int i = 0; i < 15; i++) cam_observer_update(&o, dt);
    /* hand value at u = 0.25: 10(.25)^3 - 15(.25)^4 + 6(.25)^5 = 0.103516, x 10 wu */
    CHECK(fabsf(eye_x(&o) - 1.03516f) < 0.05f, "quarter way at 0.5 s: %f", eye_x(&o));
    for (int i = 0; i < 15; i++) cam_observer_update(&o, dt);
    CHECK(fabsf(eye_x(&o) - 5.0f) < 0.05f, "half way at 1 s: %f", eye_x(&o));
    float before = eye_x(&o);
    cam_observer_update(&o, dt);
    float v_before = (eye_x(&o) - before) / dt;
    /* a new command half way (the next keyframe): the motion carries on, it does not restart from rest */
    cam_observer_command(&o, &c, 2.0f, 0);
    float x0 = eye_x(&o);
    cam_observer_update(&o, dt);
    float v_after = (eye_x(&o) - x0) / dt;
    CHECK(v_after > 0.8f * v_before && v_after < 1.25f * v_before, "velocity across the new command: %f -> %f wu/s", v_before, v_after);
    float last = eye_x(&o), worst_jerk = 0.0f, last_v = v_after;
    for (int i = 0; i < 70; i++) {
        cam_observer_update(&o, dt);
        float v = (eye_x(&o) - last) / dt;
        CHECK(v >= -1.0e-3f, "never moves back: %f", v);
        float jerk = fabsf(v - last_v);
        if (jerk > worst_jerk) worst_jerk = jerk;
        last = eye_x(&o); last_v = v;
    }
    CHECK(fabsf(eye_x(&o) - 20.0f) < 1.0e-3f, "the target at the end: %f", eye_x(&o));
    CHECK(worst_jerk < 1.0f, "no step in the speed between frames: %f wu/s", worst_jerk);
    /* a cut (0 s) jumps and ends at rest */
    cam_observer_command(&o, &a, 0.0f, 0);
    cam_observer_update(&o, dt);
    CHECK(eye_x(&o) == 0.0f && o.vel[0] == 0.0f, "a cut jumps: %f", eye_x(&o));
    /* orientation: a quarter turn of yaw over 1 s turns about the vertical, the pitch stays 0, the roll 0 */
    cam_obs_params_t yawed = point(0.0f, 1.5707963f, 0.0f, 1.2f);
    cam_observer_command(&o, &yawed, 1.0f, 0);
    float prev_yaw = 0.0f;
    for (int i = 0; i < 32; i++) {
        cam_observer_update(&o, dt);
        float e[3], f[3], u[3], fov, y, p, r;
        cam_observer_result(&o, e, f, u, &fov);
        cam_obs_angles(f, u, &y, &p, &r);
        CHECK(y >= prev_yaw - 1.0e-4f && fabsf(p) < 1.0e-3f && fabsf(r) < 1.0e-3f, "turn %d: yaw %f pitch %f roll %f", i, y, p, r);
        prev_yaw = y;
    }
    CHECK(fabsf(prev_yaw - 1.5707963f) < 1.0e-3f, "quarter turn reached: %f", prev_yaw);
    /* a half turn takes an axis too */
    cam_obs_params_t back = point(0.0f, 1.5707963f + 3.14159265f, 0.0f, 1.2f);
    cam_observer_command(&o, &back, 1.0f, 0);
    for (int i = 0; i < 40; i++) cam_observer_update(&o, dt);
    {
        float e[3], f[3], u[3], fov;
        cam_observer_result(&o, e, f, u, &fov);
        CHECK(fabsf(f[1] + 1.0f) < 1.0e-3f && fabsf(u[2] - 1.0f) < 1.0e-3f, "half turn: forward %f %f %f up %f %f %f", f[0], f[1], f[2], u[0], u[1], u[2]);
    }
    /* angles round trip (set_camera's convention) */
    for (int i = 0; i < 20; i++) {
        float y = -3.0f + 0.3f * i, p = -1.2f + 0.12f * i, r = -0.8f + 0.08f * i, f[3], u[3], y2, p2, r2;
        cam_obs_axes(y, p, r, f, u);
        cam_obs_angles(f, u, &y2, &p2, &r2);
        CHECK(fabsf(y - y2) < 1.0e-4f && fabsf(p - p2) < 1.0e-4f && fabsf(r - r2) < 1.0e-4f, "round trip %f %f %f -> %f %f %f", y, p, r, y2, p2, r2);
    }
    /* a relative point: focus + offset in the heading frame - forward x distance = focus + point */
    {
        float fwd[3], up[3], dist, pt[3] = { -3.0f, -4.6f, -5.4f };
        cam_obs_axes(0.7f, -0.3f, 0.0f, fwd, up);
        cam_obs_params_t rel;
        memset(&rel, 0, sizeof(rel));
        rel.focus[0] = 100.0f; rel.focus[1] = -50.0f; rel.focus[2] = 7.0f; rel.fov = 1.0f;
        memcpy(rel.forward, fwd, sizeof(fwd)); memcpy(rel.up, up, sizeof(up));
        cam_observer_relative(pt, fwd, rel.offset, &dist);
        rel.distance = dist;
        cam_observer_reset(&o);
        cam_observer_command(&o, &rel, 0.0f, 1);
        float e[3], f[3], u[3], fov;
        cam_observer_result(&o, e, f, u, &fov);
        CHECK(fabsf(e[0] - 97.0f) < 1.0e-3f && fabsf(e[1] + 54.6f) < 1.0e-3f && fabsf(e[2] - 1.6f) < 1.0e-3f, "relative eye %f %f %f", e[0], e[1], e[2]);
    }
    {   /* a shot's cut and its drift on one tick (retail `camera_set a 0` then `camera_set b N`; level.c issues both): the drift eases from a, not from the last shot's end */
        cam_obs_params_t last = point(500.0f, 0.0f, 0.0f, 1.2f), shot_a = point(0.0f, 0.0f, 0.0f, 1.2f), shot_b = point(30.0f, 0.0f, 0.0f, 1.2f);
        cam_observer_t o2, o3;
        cam_observer_reset(&o2); cam_observer_command(&o2, &last, 0.0f, 0);
        o3 = o2;
        cam_observer_reset(&o2); cam_observer_command(&o2, &shot_a, 0.0f, 0); cam_observer_command(&o2, &shot_b, 3.0f, 0);   /* cut (level.c: reset + command jumps), then drift */
        cam_observer_command(&o3, &shot_b, 3.0f, 0);                                                  /* the drift alone: the old glide in from x = 500 */
        cam_observer_update(&o2, dt); cam_observer_update(&o3, dt);
        float e2[3], e3[3], f[3], u[3], fov;
        cam_observer_result(&o2, e2, f, u, &fov); cam_observer_result(&o3, e3, f, u, &fov);
        CHECK(e2[0] >= -0.01f && e2[0] < 1.0f, "cut + drift starts at the shot: x %f", e2[0]);
        CHECK(e3[0] > 100.0f, "the drift alone glides in from the last shot: x %f", e3[0]);
    }
    printf(failures ? "FAILED\n" : "ok\n");
    return failures != 0;
}
