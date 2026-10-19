/* Host test for src/chasecam.c: gcc -std=gnu17 -O2 -Wall -Wextra -Werror -Isrc tests/chasecam_test.c src/chasecam.c -lm -o chasecam_test
 * The reference is observer.c's own recurrence read as a continuous quintic: a fixed target and zero velocities ease by S(u) = 10u^3 - 15u^4 + 6u^5. */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "chasecam.h"

static int failed, checks;
#define CHECK(test) do { checks++; if (!(test)) { fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #test); ++failed; } } while (0)
#define NEAR(a, b, eps) (fabsf((a) - (b)) < (eps))

static float smoother(float u) { u = u < 0 ? 0 : u > 1 ? 1 : u; return u * u * u * (10.0f + u * (-15.0f + 6.0f * u)); }
static chasecam_cmd_t cmd_at(float fx, float fy, float fz, float ox, float oy, float oz, float dist) {
    chasecam_cmd_t c;
    memset(&c, 0, sizeof c);
    c.focus[0] = fx; c.focus[1] = fy; c.focus[2] = fz;
    c.offset[0] = ox; c.offset[1] = oy; c.offset[2] = oz;
    c.distance = dist;
    return c;
}
static const float DT = 1.0f / 30.0f;

/* Boarding from a first person eye at (0,0,1.6) to a chase target, fixed. */
static void test_board_fixed_target(void) {
    chasecam_t c;
    chasecam_reset(&c);
    float eye[3] = { 0, 0, 1.6f };
    chasecam_foot(&c, eye);
    chasecam_cmd_t t = cmd_at(10, -3, 2.5f, 1.2f, -0.4f, 0.9f, 3.2f), out;
    CHECK(chasecam_update(&c, DT, 1, 0, &t, &out) == 1);
    CHECK(chasecam_busy(&c));
    /* the first frame is a small step from the eye, not a cut */
    CHECK(fabsf(out.focus[0]) < 0.05f && fabsf(out.focus[2] - 1.6f) < 0.05f && out.distance < 0.01f);
    /* the whole trajectory follows the quintic: p(t) = start + (target - start) * S(t / 1 s) */
    float time = DT, worst = 0.0f;
    int frames = 1;
    while (time < 1.0f - DT * 0.5f) {
        chasecam_update(&c, DT, 1, 0, &t, &out);
        time += DT; frames++;
        float s = smoother(time);
        float want[7] = { 10 * s, -3 * s, 1.6f + 0.9f * s, 1.2f * s, -0.4f * s, 0.9f * s, 3.2f * s };
        float got[7] = { out.focus[0], out.focus[1], out.focus[2], out.offset[0], out.offset[1], out.offset[2], out.distance };
        for (int i = 0; i < 7; i++) { float e = fabsf(got[i] - want[i]); if (e > worst) worst = e; }
    }
    fprintf(stderr, "board: %d frames, worst deviation from the quintic %.2e\n", frames, worst);
    CHECK(worst < 2e-3f);
    /* the 30th frame lands on the target exactly and the pause is over */
    chasecam_update(&c, DT, 1, 0, &t, &out);
    CHECK(NEAR(out.focus[0], 10, 1e-4f) && NEAR(out.distance, 3.2f, 1e-4f) && NEAR(out.offset[1], -0.4f, 1e-4f));
    CHECK(!chasecam_busy(&c));
    for (int i = 0; i < 20; i++) chasecam_update(&c, DT, 1, 0, &t, &out);
    CHECK(out.focus[0] == 10 && out.focus[1] == -3 && out.distance == 3.2f);   /* held exactly */
}

/* An irregular frame time reaches the same place at the same moment (the recurrence is a re-fit, not a fixed step). */
static void test_irregular_dt(void) {
    chasecam_t c;
    chasecam_reset(&c);
    float eye[3] = { 5, 5, 5 };
    chasecam_foot(&c, eye);
    chasecam_cmd_t t = cmd_at(6, 9, 5, 0, 0, 0, 2.0f), out;
    float time = 0.0f;
    static const float steps[] = { 0.016f, 0.07f, 0.033f, 0.05f, 0.02f, 0.1f, 0.04f, 0.06f };
    float worst = 0.0f;
    for (int k = 0; time < 0.95f; k++) {
        float dt = steps[k % 8];
        chasecam_update(&c, dt, 1, 0, &t, &out);
        time += dt;
        float s = smoother(time);
        float e = fabsf(out.focus[1] - (5 + 4 * s)); if (e > worst) worst = e;
        e = fabsf(out.distance - 2.0f * s); if (e > worst) worst = e;
    }
    fprintf(stderr, "irregular dt: worst deviation %.2e\n", worst);
    CHECK(worst < 6e-3f);
    for (int i = 0; i < 6; i++) chasecam_update(&c, 0.05f, 1, 0, &t, &out);
    CHECK(out.focus[1] == 9 && out.distance == 2.0f);
}

/* A target that moves 6 wu/s: the ease ends AT the moving target, with the target's own velocity, no lurch at the join. */
static void test_moving_target(void) {
    chasecam_t c;
    chasecam_reset(&c);
    float eye[3] = { 0, 0, 1.6f };
    chasecam_foot(&c, eye);
    chasecam_cmd_t t, out;
    float x = 20.0f, prev = 0.0f, last_step = 0.0f, biggest_late = 0.0f;
    for (int f = 0; f < 90; f++) {
        t = cmd_at(x, 0, 2.0f, 0.5f, 0, 1.0f, 3.0f);
        t.velocity[0] = 0.2f;                            /* wu per tick = 6 wu/s */
        chasecam_update(&c, DT, 1, 0, &t, &out);
        if (f > 0) { last_step = out.focus[0] - prev; if (f > 35 && last_step > biggest_late) biggest_late = last_step; }
        if (f > 35) CHECK(NEAR(out.focus[0], x, 1e-4f));
        prev = out.focus[0];
        x += 0.2f;
    }
    CHECK(biggest_late < 0.2f + 1e-3f && last_step > 0.2f - 1e-3f);
    /* inside the ease it never jumps backwards and the step stays bounded */
    chasecam_reset(&c);
    chasecam_foot(&c, eye);
    x = 20.0f; prev = 0.0f;
    float max_step = 0.0f;
    int backwards = 0;
    for (int f = 0; f < 31; f++) {
        t = cmd_at(x, 0, 2.0f, 0, 0, 0, 3.0f);
        t.velocity[0] = 0.2f;
        chasecam_update(&c, DT, 1, 0, &t, &out);
        float step = out.focus[0] - prev;
        if (f > 0 && step < -1e-4f) backwards++;
        if (step > max_step) max_step = step;
        prev = out.focus[0]; x += 0.2f;
    }
    CHECK(backwards == 0);
    fprintf(stderr, "moving target: biggest ease step %.3f wu\n", max_step);
    CHECK(max_step < 1.8f);   /* ease over a 20 wu gap that is itself moving 6 wu/s: about 1.875 * 26 / 30 = 1.6 wu a frame at the quintic middle */
}

/* Leaving: the chase pose eases to the eye; focus position and distance snap in the pause's last 0.2 s, the offset eases to the end. */
static void test_exit(void) {
    chasecam_t c;
    chasecam_reset(&c);
    float eye[3] = { 0, 0, 1.6f };
    chasecam_foot(&c, eye);
    chasecam_cmd_t chase = cmd_at(10, 0, 2.5f, 1.0f, 0.5f, 0.8f, 3.0f), out;
    for (int i = 0; i < 60; i++) chasecam_update(&c, DT, 1, 0, &chase, &out);
    CHECK(out.focus[0] == 10 && out.distance == 3.0f);
    chasecam_cmd_t foot = cmd_at(11, 2, 1.6f, 0, 0, 0, 0);
    int frames = 0, snapped_at = -1, ended = -1;
    for (int i = 0; i < 40; i++) {
        int on = chasecam_update(&c, DT, 0, 0, &foot, &out);
        frames++;
        if (!on) { ended = frames; break; }
        if (snapped_at < 0 && out.focus[0] == 11 && out.distance == 0.0f) snapped_at = frames;
        CHECK(isfinite(out.focus[0]));
    }
    fprintf(stderr, "exit: focus and distance snap at frame %d, the ease ends at frame %d (%.2f s)\n", snapped_at, ended, ended * DT);
    /* pause 1.0 falls 1/30 a frame: it is under 0.2 on the 25th frame (0.8 s) */
    CHECK(snapped_at >= 24 && snapped_at <= 27);
    CHECK(ended >= 29 && ended <= 33);
    CHECK(!chasecam_busy(&c));
    CHECK(chasecam_update(&c, DT, 0, 0, &foot, &out) == 0 && out.focus[0] == 11);   /* plain first person view again */
    /* the viewmodel stays hidden while the pause runs, not after */
    chasecam_reset(&c);
    chasecam_foot(&c, eye);
    chasecam_update(&c, DT, 1, 0, &chase, &out);
    CHECK(chasecam_busy(&c));
}

/* No foot pose known (a level that starts seated, a load): the camera cuts, as before the smoothing. */
static void test_no_foot_pose(void) {
    chasecam_t c;
    chasecam_reset(&c);
    chasecam_cmd_t t = cmd_at(10, 0, 2.5f, 1.0f, 0.5f, 0.8f, 3.0f), out;
    CHECK(chasecam_update(&c, DT, 1, 0, &t, &out) == 1);
    CHECK(out.focus[0] == 10 && out.distance == 3.0f && !chasecam_busy(&c));
}

/* observer_update_accelerations: an ease that would need more than 1500 wu/s^2 is cancelled and snaps. */
static void test_acceleration_limit(void) {
    chasecam_t c;
    chasecam_reset(&c);
    float eye[3] = { 0, 0, 0 };
    chasecam_foot(&c, eye);
    chasecam_cmd_t t = cmd_at(1000, 0, 0, 0, 0, 0, 0), out;   /* peak acceleration 5.77 * 1000 / 1 s^2 */
    chasecam_update(&c, DT, 1, 0, &t, &out);
    CHECK(chasecam_update(&c, DT, 1, 0, &t, &out) == 1);
    CHECK(out.focus[0] == 1000);   /* cancelled: snapped */
    chasecam_reset(&c);
    chasecam_foot(&c, eye);
    t = cmd_at(100, 0, 0, 0, 0, 0, 0);                         /* 577 wu/s^2: well inside the limit */
    chasecam_update(&c, DT, 1, 0, &t, &out);
    chasecam_update(&c, DT, 1, 0, &t, &out);
    CHECK(out.focus[0] < 5.0f);
}

/* following_camera_update: the crouch or jump control changing raises the offset's timer to 0.5 s; the ease of a moving offset runs for that long. */
static void test_crouch_timer(void) {
    chasecam_t c;
    chasecam_reset(&c);
    float eye[3] = { 0, 0, 0 };
    chasecam_foot(&c, eye);
    chasecam_cmd_t t = cmd_at(0, 0, 0, 1.0f, 0, 0, 3.0f), out;
    for (int i = 0; i < 40; i++) chasecam_update(&c, DT, 1, 0, &t, &out);
    CHECK(out.offset[0] == 1.0f);
    t.offset[0] = 2.0f;                        /* the target moves with the crouch flag changing: eased over 0.5 s */
    chasecam_update(&c, DT, 1, 1, &t, &out);
    CHECK(out.offset[0] > 1.0f && out.offset[0] < 1.1f);
    int frames = 1;
    while (out.offset[0] != 2.0f && frames < 40) { chasecam_update(&c, DT, 1, 1, &t, &out); frames++; }
    fprintf(stderr, "crouch ease: %d frames (%.2f s)\n", frames, frames * DT);
    CHECK(frames >= 14 && frames <= 16);
    /* without the flag change the same target jump is a cut (timer 0) */
    t.offset[0] = 3.0f;
    chasecam_update(&c, DT, 1, 1, &t, &out);
    CHECK(out.offset[0] == 3.0f);
}

/* Boarding and leaving again inside the second: the pose is continuous (no jump at the reversal) and a new second starts. */
static void test_reversal(void) {
    chasecam_t c;
    chasecam_reset(&c);
    float eye[3] = { 0, 0, 1.6f };
    chasecam_foot(&c, eye);
    chasecam_cmd_t chase = cmd_at(10, 0, 2.5f, 1.0f, 0, 0.5f, 3.0f), foot = cmd_at(0, 0, 1.6f, 0, 0, 0, 0), out;
    for (int i = 0; i < 12; i++) chasecam_update(&c, DT, 1, 0, &chase, &out);
    float before = out.focus[0];
    chasecam_update(&c, DT, 0, 0, &foot, &out);   /* the director sets a new 1 s pause */
    CHECK(fabsf(out.focus[0] - before) < 1.0f);
    CHECK(chasecam_busy(&c));
    int frames = 1;
    while (chasecam_update(&c, DT, 0, 0, &foot, &out) && frames < 60) frames++;
    CHECK(frames >= 29 && frames <= 33 && out.focus[0] == 0);
}

/* Bad input: NaN or infinite commands move nothing; dt 0, negative and NaN advance nothing; a huge dt is clamped. */
static void test_bad_input(void) {
    chasecam_t c;
    chasecam_reset(&c);
    float eye[3] = { 0, 0, 1.6f };
    chasecam_foot(&c, eye);
    chasecam_cmd_t t = cmd_at(10, 0, 2.5f, 1.0f, 0, 0.5f, 3.0f), out;
    chasecam_update(&c, DT, 1, 0, &t, &out);
    chasecam_cmd_t snap = out;
    chasecam_cmd_t bad = t;
    bad.focus[1] = INFINITY;
    chasecam_update(&c, DT, 1, 0, &bad, &out);
    bad.focus[1] = 0;
    bad.offset[0] = NAN;
    chasecam_update(&c, DT, 1, 0, &bad, &out);
    chasecam_update(&c, 0.0f, 1, 0, &t, &out);
    chasecam_update(&c, -1.0f, 1, 0, &t, &out);
    chasecam_update(&c, NAN, 1, 0, &t, &out);
    CHECK(NEAR(out.focus[0], snap.focus[0], 1e-6f) && NEAR(out.distance, snap.distance, 1e-6f));
    chasecam_update(&c, 100.0f, 1, 0, &t, &out);   /* clamped to 0.25 s: still easing, finite */
    CHECK(isfinite(out.focus[0]) && out.focus[0] <= 10.0f);
    chasecam_t d;
    chasecam_reset(&d);
    float badeye[3] = { NAN, 0, 0 };
    chasecam_foot(&d, badeye);
    CHECK(!d.have_foot);
}

int main(void) {
    test_board_fixed_target();
    test_irregular_dt();
    test_moving_target();
    test_exit();
    test_no_foot_pose();
    test_acceleration_limit();
    test_crouch_timer();
    test_reversal();
    test_bad_input();
    printf("%d checks, %d failures\n", checks, failed);
    printf(failed ? "FAILED\n" : "ok\n");
    return failed ? 1 : 0;
}
