/* Host test for src/monitor_eye.h (#102 F-MONITOR-EYE): the eye sprite's steady white core (Gouache b9: no pulse), the lens flare's reflection 0 at the light scale (OpenCE
 * rasterizer_lights.c:1045-1062, object_lights.c:1068-1074) at his mouth aperture, the facing fade (the occlusion stand-in), the sprite's pixel clamp and the ARGB pack. Built by tests/test_monitor_eye.py. */
#include <assert.h>
#include <math.h>
#include <stdio.h>

#include "monitor_eye.h"

static int near_f(float a, float b, float tol) {
    if (fabsf(a - b) > tol) { printf("got %.6f, want %.6f +- %.6f\n", (double)a, (double)b, (double)tol); return 0; }
    return 1;
}

static void test_core(void) {
    float rgb[3];
    monitor_eye_rgb(rgb);
    assert(near_f(rgb[0], 1.0f, 1e-6f) && near_f(rgb[1], 1.0f, 1e-6f) && near_f(rgb[2], 1.0f, 1e-6f));   /* a steady white core (Gouache b9) */
}

static void test_flare(void) {
    monitor_flare_t f;
    monitor_flare_eval(0.0f, &f);                                 /* a silent Spark (mouth aperture 0, units.c:1159): the lower bounds */
    assert(near_f(f.radius, 0.25f, 1e-6f) && near_f(f.brightness, 1.0f, 1e-6f));
    assert(near_f(f.rgb[0], 0.0863f, 1e-6f) && near_f(f.rgb[1], 0.1255f, 1e-6f) && near_f(f.rgb[2], 0.3059f, 1e-6f));
    assert(f.rgb[2] > f.rgb[1] && f.rgb[1] > f.rgb[0]);           /* dark blue */
    monitor_flare_eval(1.0f, &f);                                 /* mouth wide open: the upper bounds */
    assert(near_f(f.radius, 0.05f, 1e-6f) && near_f(f.brightness, 0.3f, 1e-6f));
    assert(near_f(f.rgb[0], 0.1216f, 1e-6f) && near_f(f.rgb[1], 0.0235f, 1e-6f) && near_f(f.rgb[2], 1.0f, 1e-6f));
    assert(f.rgb[2] > f.rgb[0] && f.rgb[0] > f.rgb[1]);           /* violet-blue */
    monitor_flare_eval(0.5f, &f);
    assert(near_f(f.radius, 0.15f, 1e-6f) && near_f(f.brightness, 0.65f, 1e-6f));
    monitor_flare_eval(-2.0f, &f);                                /* saturated: never outside the bounds */
    assert(near_f(f.radius, 0.25f, 1e-6f));
    monitor_flare_eval(5.0f, &f);
    assert(near_f(f.radius, 0.05f, 1e-6f));
}

static void test_facing(void) {
    const float eye[3] = { 0.0f, 0.0f, 3.0f };                    /* 3 wu ahead of the camera */
    const float front[3] = { 0.0f, 0.0f, -0.088f }, back[3] = { 0.0f, 0.0f, 0.088f }, side[3] = { 0.088f, 0.0f, 0.0f };
    const float half[3] = { 0.0623f, 0.0f, -0.0623f }, edge[3] = { 0.0831f, 0.0f, -0.0290f }, zero[3] = { 0.0f, 0.0f, 0.0f };
    assert(near_f(monitor_eye_facing(front, eye), 1.0f, 1e-4f));  /* the eye looks at the camera: full */
    assert(near_f(monitor_eye_facing(side, eye), 0.0f, 1e-4f));   /* side-on: off (his shell would cut it) */
    assert(monitor_eye_facing(back, eye) == 0.0f);                /* turned away: off, no ring round his back */
    assert(near_f(monitor_eye_facing(half, eye), 1.0f, 1e-4f));   /* 45 degrees: still full (K 3) */
    const float e = monitor_eye_facing(edge, eye);                /* about 71 degrees: cos 0.33 -> about 1 */
    assert(e > 0.9f && e <= 1.0f);
    assert(monitor_eye_facing(zero, eye) == 0.0f && monitor_eye_facing(front, zero) == 0.0f);   /* degenerate: off */
}

static void test_px(void) {
    const float focal = 320.0f / 0.70020753821f;                  /* level.c's default lens */
    assert(near_f(monitor_eye_px(MONITOR_EYE_HALF_WU, focal, 1.0f / 1.1f, 1.0f, MONITOR_EYE_MIN_PX, MONITOR_EYE_MAX_PX), 14.5f, 0.5f));   /* ~14 px at 1.1 wu */
    assert(monitor_eye_px(MONITOR_EYE_HALF_WU, focal, 1.0f / 40.0f, 1.0f, MONITOR_EYE_MIN_PX, MONITOR_EYE_MAX_PX) == MONITOR_EYE_MIN_PX);     /* far: the floor */
    assert(monitor_eye_px(MONITOR_EYE_HALF_WU, focal, 1.0f / 0.2f, 1.0f, MONITOR_EYE_MIN_PX, MONITOR_EYE_MAX_PX) == MONITOR_EYE_MAX_PX);      /* close: the cap */
    assert(monitor_eye_px(MONITOR_EYE_HALF_WU, focal, 1.0f / 40.0f, 2.0f, MONITOR_EYE_MIN_PX, MONITOR_EYE_MAX_PX) == 2.0f * MONITOR_EYE_MIN_PX); /* output scale */
}

static void test_argb(void) {
    const float white[3] = { 1.0f, 1.0f, 1.0f }, over[3] = { 2.0f, -1.0f, 0.5f };
    assert(monitor_eye_argb(white, 1.0f) == 0xffffffffu);
    assert(monitor_eye_argb(white, 0.0f) == 0xff000000u);         /* additive: black adds nothing */
    assert(monitor_eye_argb(over, 1.0f) == (0xff000000u | 0xffu << 16 | 0x00u << 8 | 0x7fu));
}

int main(void) {
    test_core();
    test_flare();
    test_facing();
    test_px();
    test_argb();
    printf("monitor_eye_test: ok\n");
    return 0;
}
