/* The c10 insertion's in-level camera (camera_set 13:0 0, 13:1 400, 13:2 400): sampled per tick through OpenCE's observer (src/cam_observer.c, as level.c script_camera_set runs it) the eye,
 * the facing and the fov must have no jump larger than the expected step, and the speed must carry across the keyframe (the old ease from rest stopped at every key).
 * gcc -std=gnu17 -Wall -Wextra -Isrc -Ithird_party/SH4DER-PVR/third_party/sh4zam/include tests/scam_continuity_test.c src/cam_observer.c -lm */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "cam_observer.h"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } } while (0)

static cam_obs_params_t point(const float p[3], float yaw, float pitch, float fov) {
    cam_obs_params_t t;
    memset(&t, 0, sizeof(t));
    memcpy(t.focus, p, 12);
    t.fov = fov;
    cam_obs_axes(yaw, pitch, 0.0f, t.forward, t.up);
    return t;
}

int main(void) {
    const float dt = 1.0f / 30.0f;
    const float k0[3] = { 0, 0, 0 }, k1[3] = { 40, 10, 5 }, k2[3] = { 60, 40, 12 };   /* three keyframes, 54 and 40 wu apart */
    cam_observer_t o;
    cam_observer_reset(&o);
    cam_obs_params_t a = point(k0, 0.2f, 0.0f, 1.0f), b = point(k1, 1.0f, -0.2f, 1.2f), c = point(k2, 2.0f, 0.1f, 0.9f);
    cam_observer_command(&o, &a, 0.0f, 0);   /* camera_set 13:0 0: a cut */
    cam_observer_command(&o, &b, 13.0f, 0);   /* 400 ticks run 390 (whole seconds) */
    float eye[3], f[3], u[3], fov, prev[3], pf[3], pfov;
    cam_observer_result(&o, prev, pf, u, &pfov);
    float max_step = 0.0f, max_turn = 0.0f, max_dfov = 0.0f, last_step = 0.0f, step_at_key = 0.0f, step_after_key = 0.0f;
    for (int tick = 0; tick < 390 + 390; tick++) {
        if (tick == 390) { cam_observer_command(&o, &c, 13.0f, 0); step_at_key = last_step; }   /* camera_set 13:2 400 at the end of the first */
        cam_observer_update(&o, dt);
        cam_observer_result(&o, eye, f, u, &fov);
        const float step = sqrtf((eye[0] - prev[0]) * (eye[0] - prev[0]) + (eye[1] - prev[1]) * (eye[1] - prev[1]) + (eye[2] - prev[2]) * (eye[2] - prev[2]));
        const float dot = f[0] * pf[0] + f[1] * pf[1] + f[2] * pf[2];
        const float turn = acosf(dot > 1.0f ? 1.0f : dot < -1.0f ? -1.0f : dot);
        if (step > max_step) max_step = step;
        if (turn > max_turn) max_turn = turn;
        if (fabsf(fov - pfov) > max_dfov) max_dfov = fabsf(fov - pfov);
        if (tick == 390) step_after_key = step;
        last_step = step;
        memcpy(prev, eye, 12); memcpy(pf, f, 12); pfov = fov;
    }
    /* the quintic's peak speed is 1.875 x the mean: 54 wu over 390 ticks is 0.138 wu a tick mean, 0.26 at the peak; nothing may jump past 0.4 wu in one tick */
    CHECK(max_step < 0.4f);
    CHECK(max_turn < 0.02f);    /* radians a tick: 0.8 rad over 390 ticks peaks near 0.004 */
    CHECK(max_dfov < 0.01f);
    /* the speed carries over the keyframe: the first step of the second leg is not a restart from rest, and not a jump either */
    CHECK(step_after_key > 0.0f && fabsf(step_after_key - step_at_key) < 0.02f);
    /* both legs end on their keyframes */
    cam_observer_result(&o, eye, f, u, &fov);
    CHECK(fabsf(eye[0] - k2[0]) < 0.05f && fabsf(eye[1] - k2[1]) < 0.05f && fabsf(fov - 0.9f) < 0.01f);
    if (fails) return 1;
    printf("scam continuity ok (max step %.3f wu, max turn %.4f rad, max fov step %.4f)\n", max_step, max_turn, max_dfov);
    return 0;
}
