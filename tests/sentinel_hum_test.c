/* Host test for src/sentinel_hum.h (the sentinel's hum inputs; tests/test_sentinel_hum.py builds and runs it). */
#include <math.h>
#include <stdio.h>
#include "sentinel_hum.h"

static int failures;
#define CHECK(c, ...) do { if (!(c)) { failures++; printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)
static int near_f(float a, float b, float tol) { return fabsf(a - b) <= tol; }

int main(void) {
    /* flying speed: |v| per tick against flying_velocity / 30 (bipeds.c :982), 0..1, and 0 for a still body (shz_vec3_magnitude would be NaN) */
    const float still[3] = { 0, 0, 0 }, full[3] = { 0.075f, 0, 0 }, half[3] = { 0, 0.0375f, 0 }, diag[3] = { 0.03f, 0.04f, 0.0f }, fast[3] = { 0, 0, 1.0f };
    CHECK(sh_fly_speed(still) == 0.0f, "still body reads 0 (not NaN)");
    CHECK(near_f(sh_fly_speed(full), 1.0f, 1e-5f), "2.25 wu/s is 1");
    CHECK(near_f(sh_fly_speed(half), 0.5f, 1e-5f), "half speed");
    CHECK(near_f(sh_fly_speed(diag), 0.05f * 30.0f / 2.25f, 1e-5f), "|v| of a 3-4-5 velocity");
    CHECK(sh_fly_speed(fast) == 1.0f, "clamped");

    /* aiming change: the turn of a tick against aiming_velocity_maximum / 30 (units.c :5883), 0..1, either way */
    const float full_turn = SH_AIMING_VELOCITY_MAX / SH_TICKS_PER_SECOND;
    CHECK(sh_aim_change(0.0f) == 0.0f && near_f(sh_aim_change(full_turn), 1.0f, 1e-5f) && near_f(sh_aim_change(-full_turn), 1.0f, 1e-5f), "the turn limit is 1");
    CHECK(near_f(sh_aim_change(0.5f * full_turn), 0.5f, 1e-5f) && sh_aim_change(10.0f) == 1.0f, "half, clamp");

    /* the history: first sight 0, then the turn since the last tick; a frame inside the same tick gives the same value */
    sh_track_t t;
    t.live = 0;
    CHECK(sh_track(&t, 3, 0.5f, 100) == 0.0f, "first sight");
    const float a1 = sh_track(&t, 3, 0.5f + 0.5f * full_turn, 101);
    CHECK(near_f(a1, 0.5f, 1e-4f), "half the limit in one tick: %f", a1);
    CHECK(sh_track(&t, 3, 0.5f + 0.5f * full_turn, 101) == a1 && sh_track(&t, 3, 0.9f, 101) == a1, "same tick, same value");
    const float a2 = sh_track(&t, 3, 0.5f + 0.5f * full_turn + 1.0f * full_turn, 103);   /* a full-limit turn over two ticks = half the limit a tick */
    CHECK(near_f(a2, 0.5f, 1e-4f), "a gap of two ticks averages: %f", a2);
    CHECK(sh_track(&t, 3, t.yaw, 104) == 0.0f, "no turn");
    sh_track(&t, 3, 3.1f, 110);
    CHECK(near_f(sh_track(&t, 3, -3.1f, 111), sh_aim_change(6.2831853f - 6.2f), 1e-4f), "wraps across +-pi: the short way round");
    sh_track(&t, 5, 0.0f, 200);
    { const float huge = sh_track(&t, 5, 1.0e9f, 201); CHECK(huge >= 0.0f && huge <= 1.0f, "a huge yaw is bounded, not a spin: %f", huge); }
    CHECK(sh_track(&t, 4, 2.0f, 112) == 0.0f && t.id == 4, "another actor in the slot restarts");
    sh_track(&t, 4, 2.0f, 120);
    CHECK(sh_track(&t, 4, 1.0f, 50) == 0.0f && t.tick == 50, "a tick that went backwards (a new run) restarts");

    /* the nearest N sentinels */
    const float d2[6] = { 9.0f, 1.0f, 4.0f, 1.0f, 100.0f, 16.0f };
    int out[4];
    int n = sh_nearest(d2, 6, 1.0e30f, out, 3);
    CHECK(n == 3 && out[0] == 1 && out[1] == 3 && out[2] == 2, "three nearest, ties by index: %d %d %d", out[0], out[1], out[2]);
    n = sh_nearest(d2, 6, 1.0e30f, out, 4);
    CHECK(n == 4 && out[3] == 0, "four nearest");
    n = sh_nearest(d2, 6, 5.0f, out, 4);
    CHECK(n == 3 && out[0] == 1 && out[1] == 3 && out[2] == 2, "only those under the limit");
    n = sh_nearest(d2, 0, 1.0e30f, out, 4);
    CHECK(n == 0, "none");
    const float e2[5] = { 5.0f, 4.0f, 3.0f, 2.0f, 1.0f };   /* strictly decreasing: every one beats the last */
    n = sh_nearest(e2, 5, 1.0e30f, out, 2);
    CHECK(n == 2 && out[0] == 4 && out[1] == 3, "descending input keeps the two nearest");

    CHECK(SH_MAX_SOURCES == 4 && SH_FLYING_VELOCITY == 2.25f, "numbers");
    printf(failures ? "FAILED (%d)\n" : "sentinel_hum_test: ok\n", failures);
    return failures ? 1 : 0;
}
