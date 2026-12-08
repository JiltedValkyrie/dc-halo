/* Host test of src/firefight_tp.h (FIREFIGHT third person, TP2; Halo: DCE DEPARTURE). gcc -std=c11 -Wall -Wextra -Werror -I src -I third_party/SH4DER-PVR/third_party/sh4zam/include tests/firefight_tp_test.c -lm */
#include <stdio.h>
#include <float.h>
#include <math.h>
#include "firefight_tp.h"

static int failures;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)
#define NEAR(a, b, e) (fabsf((a) - (b)) <= (e))

int main(void) {
    float max_blend_error = 0.0f, max_blend_scaled_error = 0.0f;
    /* Compare the pre-SH4ZAM socket/blend arithmetic over signed positions,
     * non-axis-aligned directions, endpoints, intermediate blends and aliasing. */
    for (int n = -100; n <= 100; n++) {
        const float muzzle[3] = { (float)n * 1.37f, (float)n * -0.29f, 1.1f };
        const float forward[3] = { 0.36f, -0.48f, 0.8f };
        float socket[3], alias[3] = { muzzle[0], muzzle[1], muzzle[2] };
        fftp_socket_cam(muzzle, forward, FF_TP_SOCKET_BACK, socket);
        fftp_socket_cam(alias, forward, FF_TP_SOCKET_BACK, alias);
        for (int i = 0; i < 3; i++) {
            CHECK(socket[i] == muzzle[i] - forward[i] * FF_TP_SOCKET_BACK);
            CHECK(alias[i] == socket[i]);
        }
        for (int step = 0; step <= 16; step++) {
            const float k = (float)step / 16.0f;
            float pos[3] = { -2.7f, 0.13f * (float)n, 2.4f };
            const float old[3] = { pos[0], pos[1], pos[2] };
            fftp_cam_blend(pos, socket, k);
            for (int i = 0; i < 3; i++) {
                const float expected = old[i] + (socket[i] - old[i]) * k;
                const float error = fabsf(pos[i] - expected);
                const float scale = fmaxf(1.0f, fabsf(old[i]) + fabsf(socket[i]));
                if (error > max_blend_error) max_blend_error = error;
                if (error / scale > max_blend_scaled_error) max_blend_scaled_error = error / scale;
                /* Fast-math may reassociate a cancellation: bound error by the
                 * input magnitudes, rather than the possibly zero result. */
                CHECK(error <= 4.0f * FLT_EPSILON * scale);
            }
            const float blended[3] = { pos[0], pos[1], pos[2] };
            fftp_cam_blend(pos, pos, k);
            for (int i = 0; i < 3; i++) CHECK(pos[i] == blended[i]);
        }
    }
    printf("camera blend max error %.9g, scaled %.9g\n", (double)max_blend_error, (double)max_blend_scaled_error);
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
    /* the camera's response (her playtest: "extreme camera lag"; the numbers in firefight_tp.h's FF_TP_* block): at 30 and 60 fps, a 180 degree turn in 0.25 s keeps the camera on the shoulder
     * spot of each frame's aim (no rotation lag), standing still never drifts, a run trails the eye by speed x FF_TP_LAG (bounded by FF_TP_LAG_MAX), a stop settles within 0.03 wu in 0.25 s, no overshoot */
    for (int fps = 30; fps <= 60; fps += 30) {
        const float dt = 1.0f / (float)fps;
        fftp_spring_t s = { 0 };
        float eye[3] = { 0.0f, 0.0f, 0.6f }, yaw = 0.0f, worst_turn = 0.0f, drift = 0.0f, trail = 0.0f, settle = -1.0f, overshoot = 0.0f;
        float first[3] = { 0, 0, 0 };
        for (int f = 0; f < fps * 4; f++) {
            const float t = (float)f * dt;
            if (t >= 0.5f && t < 0.75f) yaw += 3.14159265f / 0.25f * dt;     /* 0.5 .. 0.75 s: the turn, standing */
            const int running = t >= 1.5f && t < 3.0f;                         /* 1.5 .. 3 s: a run at 3 wu/s along x, then a stop */
            if (running) eye[0] += 3.0f * dt;
            const shz_sincos_t y = shz_sincosf(yaw);
            const float off[3] = { -y.cos * FF_TP_BACK + y.sin * FF_TP_RIGHT, -y.sin * FF_TP_BACK - y.cos * FF_TP_RIGHT, FF_TP_UP };
            float cam[3];
            fftp_cam_follow(&s, eye, off, dt, cam);
            const float e = sqrtf((cam[0] - eye[0] - off[0]) * (cam[0] - eye[0] - off[0]) + (cam[1] - eye[1] - off[1]) * (cam[1] - eye[1] - off[1]) + (cam[2] - eye[2] - off[2]) * (cam[2] - eye[2] - off[2]));
            if (t < 1.5f) { if (e > worst_turn) worst_turn = e; }
            if (t >= 1.0f && t < 1.5f) { if (t < 1.0f + dt) for (int i = 0; i < 3; i++) first[i] = cam[i]; const float d = fabsf(cam[0] - first[0]) + fabsf(cam[1] - first[1]); if (d > drift) drift = d; }
            if (running && t > 2.5f) trail = e;
            if (t >= 3.0f) {
                if (settle < 0.0f && e < 0.03f) settle = t - 3.0f;
                if (s.pos[0] - eye[0] > overshoot) overshoot = s.pos[0] - eye[0];   /* the pivot never passes the eye */
            }
        }
        CHECK(worst_turn < 1e-4f);                                       /* rotation: none */
        CHECK(drift < 1e-4f);                                            /* standing still: steady */
        CHECK(trail > 0.35f && trail <= FF_TP_LAG_MAX + 1e-3f);          /* running at 3 wu/s: a little lag you feel (the lag is 0.2 s; the trail is held at FF_TP_LAG_MAX) */
        CHECK(settle >= 0.0f && settle <= 0.5f);                         /* stopping: catches up within half a second */
        CHECK(overshoot < 1e-3f);                                        /* no oscillation */
        printf("camera %d fps: turn %.4f wu off, still drift %.4f, run 3 wu/s trail %.2f wu, stop settles %.2f s, overshoot %.4f\n", fps, (double)worst_turn, (double)drift, (double)trail, (double)settle, (double)overshoot);
    }
    {   /* the camera is close, over the shoulder (Mass Effect 2): explore 1.7 m behind, 0.6 m beside, 0.3 m up; aim closer (1 wu = 3.048 m) */
        CHECK(FF_TP_BACK * 3.048f < 1.8f && FF_TP_RIGHT * 3.048f < 0.7f && FF_TP_UP * 3.048f < 0.35f);
        CHECK(FF_TP_AIM_BACK < FF_TP_BACK && FF_TP_AIM_RIGHT <= FF_TP_RIGHT && FF_TP_AIM_UP <= FF_TP_UP);
        CHECK(FF_TP_LAG >= 0.19f && FF_TP_LAG <= 0.25f);
    }
    {   /* zoomed, the camera sits on the weapon's firing socket: at k = 1 it is FF_TP_SOCKET_BACK behind the muzzle on the aim, so the camera's ray passes through the muzzle; at k = 0 it is the shoulder camera */
        const float muzzle[3] = { 10.0f, 4.0f, 1.1f }, f[3] = { 0.0f, 1.0f, 0.0f };   /* aiming along +y */
        float to[3], pos[3] = { 9.7f, 3.2f, 1.3f };
        fftp_socket_cam(muzzle, f, FF_TP_SOCKET_BACK, to);
        CHECK(fabsf(to[0] - 10.0f) < 1e-6f && fabsf(to[1] - (4.0f - FF_TP_SOCKET_BACK)) < 1e-6f && fabsf(to[2] - 1.1f) < 1e-6f);
        const float shoulder[3] = { pos[0], pos[1], pos[2] };
        fftp_cam_blend(pos, to, 0.0f);
        CHECK(pos[0] == shoulder[0] && pos[1] == shoulder[1] && pos[2] == shoulder[2]);
        fftp_cam_blend(pos, to, 1.0f);
        CHECK(fabsf(pos[0] - to[0]) < 1e-6f && fabsf(pos[1] - to[1]) < 1e-6f && fabsf(pos[2] - to[2]) < 1e-6f);
        const float d[3] = { muzzle[0] - pos[0], muzzle[1] - pos[1], muzzle[2] - pos[2] };   /* the muzzle lies on the camera's ray along f */
        CHECK(fabsf(d[0]) < 1e-6f && fabsf(d[2]) < 1e-6f && d[1] > 0.0f);
        float half[3] = { shoulder[0], shoulder[1], shoulder[2] };
        fftp_cam_blend(half, to, 0.5f);
        CHECK(fabsf(half[0] - 0.5f * (shoulder[0] + to[0])) < 1e-6f);
    }
    printf(failures ? "firefight_tp_test: %d FAILED\n" : "firefight_tp_test: ok\n", failures);
    return failures != 0;
}
