/* Host test of src/firefight_tp.h (FIREFIGHT third person, TP2; Halo: DCE DEPARTURE). gcc -std=c11 -Wall -Wextra -Werror -I src -I third_party/sh4zam/include tests/firefight_tp_test.c -lm */
#include <stdio.h>
#include <math.h>
#include "firefight_tp.h"

static int failures;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)
#define NEAR(a, b, e) (fabsf((a) - (b)) <= (e))

int main(void) {
    /* the spring: the first step snaps; after a 1 wu jump it gets there in a few lags, never past it (critically damped), at any frame rate */
    for (int rate = 30; rate <= 60; rate += 30) {
        fftp_spring_t s = { 0 };
        const float a[3] = { 0, 0, 0 }, b[3] = { 1, 0, 0 };
        fftp_spring_step(&s, a, 0.12f, 1.0f / (float)rate);
        CHECK(s.valid && s.pos[0] == 0.0f);
        float peak = 0.0f, at_lag2 = 0.0f;
        for (int f = 0; f < rate; f++) {   /* one second */
            fftp_spring_step(&s, b, 0.12f, 1.0f / (float)rate);
            if (s.pos[0] > peak) peak = s.pos[0];
            if (f == (int)(0.24f * (float)rate) - 1) at_lag2 = s.pos[0];
        }
        CHECK(peak <= 1.0005f);              /* no overshoot */
        CHECK(at_lag2 > 0.85f && at_lag2 < 1.0f);   /* about 90 % after two lags */
        CHECK(NEAR(s.pos[0], 1.0f, 0.002f));
    }
    {   /* the clamp */
        fftp_spring_t s = { { 0, 0, 0 }, { 0, 0, 0 }, 1 };
        const float t[3] = { 3, 4, 0 };
        fftp_spring_clamp(&s, t, 0.6f);
        CHECK(NEAR(s.pos[0], 3.0f - 0.36f, 1e-3f) && NEAR(s.pos[1], 4.0f - 0.48f, 1e-3f));
    }
    /* the aim: the camera 1.6 back, 0.45 right, 0.22 up of the eye, looking +x; what the camera ray hits at 3, 10 and 60 wu is what the shot from the eye hits */
    const float eye[3] = { 0, 0, 0 }, fwd[3] = { 1, 0, 0 };
    const float camp[3] = { -1.6f, -0.45f, 0.22f };
    for (int i = 0; i < 3; i++) {
        const float dist = i == 0 ? 3.0f : i == 1 ? 10.0f : 60.0f;
        const float p[3] = { camp[0] + dist, camp[1], camp[2] };   /* on the camera ray */
        float d[3];
        CHECK(fftp_converge(eye, fwd, p, 0.6f, 0.906f, d) == 1);
        const float l = sqrtf((p[0] - eye[0]) * (p[0] - eye[0]) + (p[1] - eye[1]) * (p[1] - eye[1]) + (p[2] - eye[2]) * (p[2] - eye[2]));
        CHECK(NEAR(d[0] * l, p[0], 1e-3f) && NEAR(d[1] * l, p[1], 1e-3f) && NEAR(d[2] * l, p[2], 1e-3f));   /* the eye's ray passes through P */
        CHECK(NEAR(d[0] * d[0] + d[1] * d[1] + d[2] * d[2], 1.0f, 1e-4f));
    }
    {   /* a point behind or at the eye: the eye's forward; a wide bend is limited to 25 degrees */
        float d[3];
        const float behind[3] = { -0.5f, -0.45f, 0.2f };
        CHECK(fftp_converge(eye, fwd, behind, 0.6f, 0.906f, d) == 0 && d[0] == 1.0f && d[1] == 0.0f);
        const float close[3] = { 0.3f, -0.45f, 0.0f };
        CHECK(fftp_converge(eye, fwd, close, 0.6f, 0.906f, d) == 0 && d[0] == 1.0f);
        const float wide[3] = { 1.0f, -3.0f, 0.0f };
        CHECK(fftp_converge(eye, fwd, wide, 0.6f, 0.906f, d) == 1 && NEAR(d[0], 0.906f, 1e-3f) && d[1] < 0.0f && NEAR(d[0] * d[0] + d[1] * d[1] + d[2] * d[2], 1.0f, 1e-4f));
    }
    {   /* the legs: a fast standing turn steps left or right, a slow one does not, moving never; the step may finish briefly after the turn stops */
        fftp_turn_t t = { 0 };
        CHECK(fftp_turn_step(&t, 0.0f, 0, 1.0f / 30.0f) == 0);
        CHECK(fftp_turn_step(&t, 0.1f, 0, 1.0f / 30.0f) == 1);    /* 3 rad/s to the left */
        CHECK(fftp_turn_step(&t, 0.0f, 0, 1.0f / 30.0f) == -1);   /* back the other way */
        CHECK(fftp_turn_step(&t, 0.0f, 0, 1.0f / 30.0f) == -1);   /* stopped: the step finishes ... */
        for (int i = 0; i < 6; i++) fftp_turn_step(&t, 0.0f, 0, 1.0f / 30.0f);
        CHECK(fftp_turn_step(&t, 0.0f, 0, 1.0f / 30.0f) == 0);    /* ... then idle */
        CHECK(fftp_turn_step(&t, 0.02f, 0, 1.0f / 30.0f) == 0);   /* 0.6 rad/s: no step */
        CHECK(fftp_turn_step(&t, 0.3f, 1, 1.0f / 30.0f) == 0);    /* moving: never */
        fftp_turn_t w = { 0 };
        fftp_turn_step(&w, 3.1f, 0, 1.0f / 30.0f);
        CHECK(fftp_turn_step(&w, -3.1f, 0, 1.0f / 30.0f) == 1);   /* across the +-pi seam: the short way, left */
    }
    /* the directional clip of the stick */
    CHECK(fftp_move_slot(0.0f, 0.1f) == -2 && fftp_move_slot(1.0f, 0.3f) == -1 && fftp_move_slot(-0.8f, 0.0f) == 0 && fftp_move_slot(0.2f, -0.9f) == 1 && fftp_move_slot(0.0f, 0.5f) == 2);
    {   /* the pose (OpenCE biped_update_* order): the stick alone moves, a crouch keeps its seat, the air and the landing beat the legs */
        const fftp_seat_t stand = { 10, 11, 12, 13, 14, 15, 16, 17, 18, 19 }, crouch = { 20, 21, 22, 23, 24, 25, 26, -1, -1, -1 };
        const fftp_seat_t bare_crouch = { 20, -1, -1, -1, -1, -1, -1, -1, -1, -1 }, bare_stand = { 10, 11, -1, -1, -1, -1, -1, -1, -1, -1 };
        int shot;
        fftp_pose_in_t in = { &stand, &crouch, 0, 1, FFTP_LAND_NONE, 0, 0.0f, 0.0f };
        CHECK(fftp_pose(&in, &shot) == 10 && !shot);                                    /* standing still: idle */
        in.fwd = 1.0f; CHECK(fftp_pose(&in, &shot) == 11);                              /* the front move */
        in.fwd = -0.3f; CHECK(fftp_pose(&in, &shot) == 12);
        in.fwd = 0.0f; in.right = 0.1f; CHECK(fftp_pose(&in, &shot) == 14);             /* a slow strafe right: the move clip, not nothing (the 0.2 dead zone of the bots is not this one) */
        in.right = -0.08f; CHECK(fftp_pose(&in, &shot) == 13);
        in.right = 0.03f; CHECK(fftp_pose(&in, &shot) == 10);                           /* under the dead zone: idle */
        in.right = 0.0f; in.turn = 1; CHECK(fftp_pose(&in, &shot) == 15);
        in.turn = -1; CHECK(fftp_pose(&in, &shot) == 16);
        in.fwd = 1.0f; CHECK(fftp_pose(&in, &shot) == 11);                              /* moving: never a turn step */
        in.fwd = 0.0f; in.turn = 0;
        in.crouched = 1; CHECK(fftp_pose(&in, &shot) == 20);                            /* crouched and still: the crouch idle */
        in.fwd = 1.0f; CHECK(fftp_pose(&in, &shot) == 21);                              /* crouched move front */
        in.fwd = 0.0f; in.right = -1.0f; CHECK(fftp_pose(&in, &shot) == 23);
        in.crouch = &bare_crouch; in.right = 0.0f; in.fwd = 1.0f;
        CHECK(fftp_pose(&in, &shot) == 20);                                             /* no crouch move clip: the pose stays low, the run does not stand him up */
        in.crouch = NULL; CHECK(fftp_pose(&in, &shot) == 11);                           /* no crouch seat at all: standing */
        in.crouch = &crouch; in.crouched = 0; in.fwd = 1.0f; in.grounded = 0;
        CHECK(fftp_pose(&in, &shot) == 17 && !shot);                                    /* a jump while running: airborne, not the run */
        in.fwd = 0.0f; CHECK(fftp_pose(&in, &shot) == 17);
        in.stand = &bare_stand; in.fwd = 1.0f; CHECK(fftp_pose(&in, &shot) == 10);      /* no airborne clip: idle, never the run */
        in.stand = &stand; in.grounded = 1; in.landing = FFTP_LAND_SOFT; in.fwd = 1.0f;
        CHECK(fftp_pose(&in, &shot) == 18 && shot);                                     /* the landing beats the legs, a one shot */
        in.landing = FFTP_LAND_HARD; CHECK(fftp_pose(&in, &shot) == 19 && shot);
        in.crouched = 1; CHECK(fftp_pose(&in, &shot) == 19 && shot);                    /* the crouch seat has none: the stand's */
        in.stand = &bare_stand; CHECK(fftp_pose(&in, &shot) == 21 && !shot);            /* no landing clip anywhere: the legs go on */
        in.stand = &stand; in.crouched = 0; in.landing = FFTP_LAND_NONE; in.grounded = 1;
        in.turn = 1; in.fwd = 0.0f;
        const fftp_seat_t no_turn = { 10, 11, 12, 13, 14, -1, -1, 17, 18, 19 };
        in.stand = &no_turn; CHECK(fftp_pose(&in, &shot) == 11);                        /* no turn clip: the walk steps it (the lead's fallback) */
    }
    printf(failures ? "firefight_tp_test: %d FAILED\n" : "firefight_tp_test: ok\n", failures);
    return failures != 0;
}
