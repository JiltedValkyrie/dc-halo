/* Host test for src/deadcam.c: gcc -std=gnu17 -O2 -Wall -Wextra -Werror -Isrc -Ithird_party/SH4DER-PVR/third_party/sh4zam/include tests/deadcam_test.c src/deadcam.c -lm -o deadcam_test */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "deadcam.h"

static int failed;
#define CHECK(test) do { if (!(test)) { fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #test); ++failed; } } while (0)
#define NEAR(a, b, eps) (fabsf((a) - (b)) < (eps))
#define DEG(r) ((r) * 57.29577951f)

static float dot3(const float a[3], const float b[3]) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
static float len3(const float a[3]) { return sqrtf(dot3(a, a)); }
static float angle3(const float a[3], const float b[3]) {
    float d = dot3(a, b) / (len3(a) * len3(b));
    return acosf(d > 1.0f ? 1.0f : (d < -1.0f ? -1.0f : d));
}
static int finite_view(const deadcam_view_t *v) {
    float all[15];                  /* eye, forward, up, focus, fov, distance, wanted: the struct is nothing but floats */
    _Static_assert(sizeof(deadcam_view_t) == sizeof all, "deadcam_view_t is 15 floats");
    memcpy(all, v, sizeof all);
    for (int i = 0; i < 15; i++) if (!isfinite(all[i])) return 0;
    return 1;
}
static void cross3(const float a[3], const float b[3], float o[3]) {
    o[0] = a[1] * b[2] - a[2] * b[1]; o[1] = a[2] * b[0] - a[0] * b[2]; o[2] = a[0] * b[1] - a[1] * b[0];
}

/* independent rotation angle between two poses given as (forward, up): R = [forward, left = up x forward, up] columns, angle = acos((tr(Ra^T Rb) - 1) / 2) */
static float pose_angle(const float fa[3], const float ua[3], const float fb[3], const float ub[3]) {
    float la[3], lb[3];
    cross3(ua, fa, la); cross3(ub, fb, lb);
    float tr = dot3(fa, fb) + dot3(la, lb) + dot3(ua, ub);
    float c = (tr - 1.0f) * 0.5f;
    return acosf(c > 1.0f ? 1.0f : (c < -1.0f ? -1.0f : c));
}

/* the same LCG written out by hand, to pin the draw order and the formula */
static float lcg(uint32_t *s, float lo, float hi) {
    *s = *s * 1664525u + 1013904223u;
    return lo + (hi - lo) * ((float)(*s >> 16) / 65535.0f);
}

static const float EYE[3] = {10.0f, 20.0f, 30.0f};
static const float FWD[3] = {0.0f, 1.0f, 0.0f};
static const float FOCUS[3] = {5.0f, -4.0f, 2.0f};

static deadcam_t start(uint32_t seed) {
    deadcam_t c;
    uint32_t s = seed;
    deadcam_start(&c, &s, EYE, FWD, DEADCAM_FOV);
    return c;
}

static void rng_and_ranges(void) {
    uint32_t seed = 12345u, ref = 12345u;
    deadcam_t c;
    deadcam_start(&c, &seed, EYE, FWD, DEADCAM_FOV);
    float d = lcg(&ref, 2.0f, 6.0f);
    float y = lcg(&ref, 0.0f, 2.0f * 3.14159265358979323846f);
    float p = -lcg(&ref, 0.47123894f, 1.0995574f);
    CHECK(c.dist == d);                 /* order: distance, yaw, pitch */
    CHECK(c.yaw == y);
    CHECK(c.pitch == p);
    CHECK(seed == ref);                 /* advanced exactly three draws */
    CHECK(deadcam_active(&c) && c.timer == DEADCAM_TIMER);
    CHECK(NEAR(c.fov1, 70.0f / 57.29577951f, 1.0e-6f));

    uint32_t s = 1;
    for (int i = 0; i < 4000; i++) {
        s = s * 2654435761u + 12345u;
        uint32_t sd = s;
        deadcam_start(&c, &sd, EYE, FWD, DEADCAM_FOV);
        CHECK(c.dist >= 2.0f && c.dist <= 6.0f);
        CHECK(c.yaw >= 0.0f && c.yaw <= 2.0f * 3.14159265f + 1.0e-5f);
        CHECK(DEG(c.pitch) >= -63.0f - 1.0e-3f && DEG(c.pitch) <= -27.0f + 1.0e-3f);
        CHECK(fabsf(c.fwd1[2] - sinf(c.pitch)) < 1.0e-3f);
        CHECK(NEAR(len3(c.fwd1), 1.0f, 1.0e-4f));
        CHECK(NEAR(atan2f(c.fwd1[1], c.fwd1[0]) , atan2f(sinf(c.yaw), cosf(c.yaw)), 1.0e-3f));
    }
    deadcam_start(&c, NULL, EYE, FWD, DEADCAM_FOV);          /* NULL seed: deterministic, still in range */
    deadcam_t c2;
    deadcam_start(&c2, NULL, EYE, FWD, DEADCAM_FOV);
    CHECK(memcmp(&c, &c2, sizeof c) == 0 && c.dist >= 2.0f && c.dist <= 6.0f);
}

static void determinism(void) {
    deadcam_t a = start(777), b = start(777), o = start(778);
    CHECK(memcmp(&a, &b, sizeof a) == 0);
    CHECK(a.dist != o.dist || a.yaw != o.yaw);
    deadcam_view_t va, vb;
    for (int i = 0; i < 200; i++) {
        float f[3] = {FOCUS[0] + 0.01f * i, FOCUS[1], FOCUS[2]};
        float dt = (i & 1) ? 1.0f / 60.0f : 1.0f / 30.0f;
        CHECK(deadcam_update(&a, dt, f, NULL, NULL, &va) && deadcam_update(&b, dt, f, NULL, NULL, &vb));
        CHECK(memcmp(&va, &vb, sizeof va) == 0);
    }
    CHECK(memcmp(&a, &b, sizeof a) == 0);
}

static void first_frame(void) {
    deadcam_t c = start(4242);
    deadcam_view_t v;
    /* before any advance (dt == 0): still the first-person pose, depth 0 */
    CHECK(deadcam_update(&c, 0.0f, FOCUS, NULL, NULL, &v));
    CHECK(NEAR(v.eye[0], EYE[0], 1.0e-5f) && NEAR(v.eye[1], EYE[1], 1.0e-5f) && NEAR(v.eye[2], EYE[2], 1.0e-5f));
    CHECK(v.distance == 0.0f && NEAR(v.forward[1], 1.0f, 1.0e-5f) && NEAR(v.fov, DEADCAM_FOV, 1.0e-5f));
    CHECK(c.timer == DEADCAM_TIMER && !c.advanced);

    CHECK(deadcam_update(&c, 1.0f / 60.0f, FOCUS, NULL, NULL, &v));
    float d[3] = {v.eye[0] - FOCUS[0], v.eye[1] - FOCUS[1], v.eye[2] - FOCUS[2]};
    CHECK(NEAR(len3(d), 0.5f, 1.0e-4f));                        /* snapped to 0.5 */
    CHECK(NEAR(v.distance, 0.5f, 1.0e-5f) && NEAR(v.wanted, 0.5f, 1.0e-5f));
    CHECK(NEAR(v.focus[0], FOCUS[0], 1.0e-6f) && NEAR(v.focus[2], FOCUS[2], 1.0e-6f));
    CHECK(NEAR(len3(v.forward), 1.0f, 1.0e-4f) && NEAR(len3(v.up), 1.0f, 1.0e-4f) && NEAR(dot3(v.forward, v.up), 0.0f, 1.0e-4f));
    /* eye = focus - forward*0.5 */
    CHECK(NEAR(d[0], -0.5f * v.forward[0], 1.0e-4f) && NEAR(d[1], -0.5f * v.forward[1], 1.0e-4f) && NEAR(d[2], -0.5f * v.forward[2], 1.0e-4f));
    CHECK(c.timer < DEADCAM_TIMER && c.advanced);
    /* the second frame must NOT snap again, it starts the ease: strictly between 0.5 and dist */
    CHECK(deadcam_update(&c, 1.0f / 60.0f, FOCUS, NULL, NULL, &v));
    CHECK(v.wanted > 0.5f && v.wanted < c.dist);
}

static void convergence_and_facing(void) {
    for (uint32_t seed = 1; seed < 60; seed++) {
        deadcam_t c = start(seed * 7919u);
        deadcam_view_t v;
        float t = 0.0f, prev = 0.0f;
        int i;
        for (i = 0; i < 400; i++) {
            const float dt = 1.0f / 60.0f;
            CHECK(deadcam_update(&c, dt, FOCUS, NULL, NULL, &v));
            t += dt;
            CHECK(v.wanted >= prev - 1.0e-5f);                  /* monotone pull back */
            CHECK(v.wanted <= c.dist + 1.0e-5f && v.wanted >= 0.5f - 1.0e-5f);
            prev = v.wanted;
            CHECK(finite_view(&v));
            if (t >= 3.0f + 1.0f / 30.0f) {                     /* past the 3 s timer: sits at distance, fixed pose */
                CHECK(NEAR(v.wanted, c.dist, 1.0e-5f));
                CHECK(NEAR(v.fov, DEADCAM_FOV, 1.0e-5f));
                CHECK(NEAR(v.forward[0], c.fwd1[0], 1.0e-5f) && NEAR(v.forward[1], c.fwd1[1], 1.0e-5f) && NEAR(v.forward[2], c.fwd1[2], 1.0e-5f));
                CHECK(DEG(asinf(v.forward[2])) <= -27.0f + 1.0e-2f && DEG(asinf(v.forward[2])) >= -63.0f - 1.0e-2f);
                CHECK(NEAR(atan2f(v.forward[1], v.forward[0]), atan2f(sinf(c.yaw), cosf(c.yaw)), 1.0e-3f));
                float e[3] = {v.eye[0] - v.focus[0], v.eye[1] - v.focus[1], v.eye[2] - v.focus[2]};
                CHECK(NEAR(len3(e), c.dist, 1.0e-3f) && c.dist >= 2.0f && c.dist <= 6.0f);
                CHECK(e[2] > 0.0f);                              /* above the corpse: it looks down */
            }
        }
        /* at exactly 3.0 s of real time (180 frames of 1/60) the ease has finished, give or take the 1/60 s of the snap frame */
        deadcam_t c2 = start(seed * 7919u);
        for (i = 0; i < 181; i++) deadcam_update(&c2, 1.0f / 60.0f, FOCUS, NULL, NULL, &v);
        CHECK(NEAR(v.wanted, c2.dist, 1.0e-4f));
        float yaw0 = c2.yaw, pitch0 = c2.pitch;
        for (i = 0; i < 30; i++) deadcam_update(&c2, 1.0f / 30.0f, FOCUS, NULL, NULL, &v);
        CHECK(c2.yaw == yaw0 && c2.pitch == pitch0);             /* yaw/pitch constant after creation */
    }
}

/* the first-person view already looks along the dead facing: the forward must not move at all while the distance eases */
static void forward_constant_when_equal(void) {
    deadcam_t c = start(31337);
    deadcam_start(&c, &(uint32_t){31337}, EYE, c.fwd1, DEADCAM_FOV);
    deadcam_view_t v;
    for (int i = 0; i < 200; i++) {
        deadcam_update(&c, 1.0f / 60.0f, FOCUS, NULL, NULL, &v);
        CHECK(angle3(v.forward, c.fwd1) < 2.0e-3f);
    }
}

static void orientation_geodesic(void) {
    const float fovs[3] = {60.0f, 70.0f, 20.0f};
    for (int k = 0; k < 3; k++) {
        deadcam_t c = start(100u + k * 977u);
        float fp_f[3] = {0.3f, -0.9f, 0.1f};
        uint32_t s = 100u + k * 977u;
        deadcam_start(&c, &s, EYE, fp_f, fovs[k] / 57.29577951f);
        float total = pose_angle(c.fwd0, c.up0, c.fwd1, c.up1);
        CHECK(total > 0.05f);
        deadcam_view_t v;
        float t = 0.0f, prev_to_end = 10.0f;
        for (int i = 0; i < 200; i++) {
            const float dt = 1.0f / 60.0f;
            deadcam_update(&c, dt, FOCUS, NULL, NULL, &v);
            t += dt;
            CHECK(NEAR(len3(v.forward), 1.0f, 1.0e-4f) && NEAR(len3(v.up), 1.0f, 1.0e-4f) && NEAR(dot3(v.forward, v.up), 0.0f, 1.0e-4f));
            float from_start = pose_angle(c.fwd0, c.up0, v.forward, v.up);
            float to_end = pose_angle(v.forward, v.up, c.fwd1, c.up1);
            float u = t / DEADCAM_TIMER > 1.0f ? 1.0f : t / DEADCAM_TIMER;
            float want = deadcam_ease(u) * total;                    /* geodesic eased by S: the rotation angle follows S(u) exactly */
            CHECK(NEAR(from_start, want, 4.0e-3f));
            CHECK(NEAR(from_start + to_end, total, 4.0e-3f));         /* on the geodesic: the two arcs add up */
            CHECK(to_end <= prev_to_end + 1.0e-3f);
            prev_to_end = to_end;
            float fov_want = c.fov0 + (c.fov1 - c.fov0) * deadcam_ease(u);
            CHECK(NEAR(v.fov, fov_want, 2.0e-3f));
        }
        CHECK(NEAR(prev_to_end, 0.0f, 1.0e-3f) && NEAR(v.fov, DEADCAM_FOV, 1.0e-6f));
    }
    CHECK(deadcam_ease(0.0f) == 0.0f && deadcam_ease(1.0f) == 1.0f && NEAR(deadcam_ease(0.5f), 0.5f, 1.0e-6f));
    CHECK(deadcam_ease(-3.0f) == 0.0f && deadcam_ease(9.0f) == 1.0f && deadcam_ease(NAN) == 0.0f);
    CHECK(NEAR(deadcam_ease(0.25f), 0.103515625f, 1.0e-6f));        /* 10/64 - 15/256 + 6/1024 */
}

/* The observer's per-frame quintic re-fit (observer_update_polynomial/accelerations/velocities/positions) run literally in double, against
 * the closed form of deadcam.c, with steady and jittery frame times. */
typedef struct { double pos, vel, acc; } track_t;
static void observer_step(track_t *t, double target, double timer, double dt) {
    double disp = target - t->pos, rem = timer - dt;
    if (timer > dt) {
        double i1 = 1.0 / timer, i2 = i1 * i1, i3 = i2 * i1, i4 = i3 * i1, i5 = i4 * i1;
        double a = t->acc * i3 * 0.5 - (t->vel * i4 * 3.0 + disp * i5 * 6.0);
        double b = t->vel * i3 * 7.0 + disp * i4 * 15.0 - t->acc * i2;
        double c = t->acc * i1 * 0.5 - (t->vel * i2 * 4.0 + disp * i3 * 10.0);
        double f = disp;
        t->pos += a * pow(rem, 5) + b * pow(rem, 4) + c * pow(rem, 3) + f;
        t->acc = 20.0 * a * pow(rem, 3) + 12.0 * b * pow(rem, 2) + 6.0 * c * rem;
        t->vel = 5.0 * a * pow(rem, 4) + 4.0 * b * pow(rem, 3) + 3.0 * c * pow(rem, 2);
    } else {
        t->pos = target; t->vel = 0.0; t->acc = 0.0;
    }
}

static void matches_observer_refit(void) {
    for (int pattern = 0; pattern < 4; pattern++) {
        deadcam_t c = start(9000u + pattern);
        deadcam_view_t v;
        track_t dist = {0.5, 0.0, 0.0}, orient = {0.0, 0.0, 0.0};
        double cam_timer = 3.0;
        float maxerr = 0.0f;
        uint32_t jitter = 99;
        for (int i = 0; i < 260 && cam_timer > -0.5; i++) {
            float dt = pattern == 0 ? 1.0f / 60.0f : pattern == 1 ? 1.0f / 30.0f : pattern == 2 ? 1.0f / 20.0f : 0.004f + 0.05f * ((jitter = jitter * 1103515245u + 12345u) >> 16 & 255) / 255.0f;
            deadcam_update(&c, dt, FOCUS, NULL, NULL, &v);
            double timer = cam_timer > 0.0 ? cam_timer : 0.0;
            if (i == 0) { dist.pos = 0.5; dist.vel = dist.acc = 0.0; }     /* force-flagged snap */
            else observer_step(&dist, c.dist, timer, dt);
            observer_step(&orient, 1.0, timer, dt);
            cam_timer -= dt;
            float e1 = fabsf(v.wanted - (float)dist.pos), e2 = fabsf(deadcam_ease(c.orient_u) - (float)orient.pos);
            if (e1 > maxerr) maxerr = e1;
            if (e2 > maxerr) maxerr = e2;
        }
        fprintf(stderr, "refit pattern %d max error vs observer %.2e\n", pattern, (double)maxerr);
        CHECK(maxerr < 5.0e-4f);
    }
}

/* ---- trace worlds: a list of half-spaces, a hit is the first crossing from the open side */
typedef struct { float p[3], n[3]; } plane_t;
typedef struct { const plane_t *pl; int n; int calls; } world_t;
static float plane_trace(void *user, const float a[3], const float b[3], float radius) {
    world_t *w = user;
    (void)radius;
    w->calls++;
    float best = 1.0f;
    for (int i = 0; i < w->n; i++) {
        float da = (a[0] - w->pl[i].p[0]) * w->pl[i].n[0] + (a[1] - w->pl[i].p[1]) * w->pl[i].n[1] + (a[2] - w->pl[i].p[2]) * w->pl[i].n[2];
        float db = (b[0] - w->pl[i].p[0]) * w->pl[i].n[0] + (b[1] - w->pl[i].p[1]) * w->pl[i].n[1] + (b[2] - w->pl[i].p[2]) * w->pl[i].n[2];
        if (da >= 0.0f && db < 0.0f) { float t = da / (da - db); if (t < best) best = t; }
    }
    return best;
}
static float side_of(const plane_t *p, const float x[3]) {
    return (x[0] - p->p[0]) * p->n[0] + (x[1] - p->p[1]) * p->n[1] + (x[2] - p->p[2]) * p->n[2];
}

static void ray_clamp(void) {
    /* exact: a wall perpendicular to the view axis. Every probe sees the same t, so distance = D * t = D * w / (D + 0.02) */
    deadcam_t c = start(555);
    deadcam_view_t v;
    for (int i = 0; i < 300; i++) deadcam_update(&c, 1.0f / 60.0f, FOCUS, NULL, NULL, &v);
    float D = c.dist;
    float w = D * 0.5f;
    plane_t wall = {{FOCUS[0] - c.fwd1[0] * w, FOCUS[1] - c.fwd1[1] * w, FOCUS[2] - c.fwd1[2] * w}, {c.fwd1[0], c.fwd1[1], c.fwd1[2]}};
    world_t world = {&wall, 1, 0};
    deadcam_update(&c, 1.0f / 60.0f, FOCUS, plane_trace, &world, &v);
    CHECK(world.calls >= 5);                                     /* centre ray plus four side probes */
    CHECK(NEAR(v.wanted, D, 1.0e-5f));
    CHECK(NEAR(v.distance, D * w / (D + 0.02f), 2.0e-3f));
    CHECK(v.distance < w && side_of(&wall, v.eye) > 0.0f);       /* shortened, and on the open side */
    /* a wall beyond the ray (w > D + 0.02): no clamp at all */
    plane_t far_wall = {{FOCUS[0] - c.fwd1[0] * (D + 0.5f), FOCUS[1] - c.fwd1[1] * (D + 0.5f), FOCUS[2] - c.fwd1[2] * (D + 0.5f)}, {c.fwd1[0], c.fwd1[1], c.fwd1[2]}};
    world_t far_world = {&far_wall, 1, 0};
    deadcam_update(&c, 1.0f / 60.0f, FOCUS, plane_trace, &far_world, &v);
    CHECK(NEAR(v.distance, D, 1.0e-5f));
    /* a wall closer than the safe margin inside the 0.02: ray is hit at t, camera sits at D*t, still before the wall */
    plane_t near_wall = {{FOCUS[0] - c.fwd1[0] * (D + 0.01f), FOCUS[1] - c.fwd1[1] * (D + 0.01f), FOCUS[2] - c.fwd1[2] * (D + 0.01f)}, {c.fwd1[0], c.fwd1[1], c.fwd1[2]}};
    world_t near_world = {&near_wall, 1, 0};
    deadcam_update(&c, 1.0f / 60.0f, FOCUS, plane_trace, &near_world, &v);
    CHECK(v.distance < D && side_of(&near_wall, v.eye) > 0.0f);

    /* a wall tilted about the up axis / the side axis: one side probe (the bisect path) hits before the centre ray, for either sign */
    {
        float side[3];
        cross3(c.up1, c.fwd1, side);
        for (int axis = 0; axis < 2; axis++) for (int sgn = -1; sgn <= 1; sgn += 2) {
            const float *tilt = axis ? c.up1 : side;
            float n[3] = {c.fwd1[0] + 0.5f * (float)sgn * tilt[0], c.fwd1[1] + 0.5f * (float)sgn * tilt[1], c.fwd1[2] + 0.5f * (float)sgn * tilt[2]};
            float nl = len3(n);
            plane_t tw = {{FOCUS[0] - c.fwd1[0] * D * 0.6f, FOCUS[1] - c.fwd1[1] * D * 0.6f, FOCUS[2] - c.fwd1[2] * D * 0.6f}, {n[0] / nl, n[1] / nl, n[2] / nl}};
            world_t tworld = {&tw, 1, 0};
            float desired[3] = {FOCUS[0] - c.fwd1[0] * (D + 0.02f), FOCUS[1] - c.fwd1[1] * (D + 0.02f), FOCUS[2] - c.fwd1[2] * (D + 0.02f)};
            float centre = plane_trace(&tworld, FOCUS, desired, 0.0f);     /* what the centre ray alone would give */
            tworld.calls = 0;
            deadcam_update(&c, 1.0f / 60.0f, FOCUS, plane_trace, &tworld, &v);
            CHECK(tworld.calls == 5 + 10);                                  /* centre + 4 probes + 10 bisect steps */
            CHECK(v.distance < D * centre - 1.0e-3f && v.distance > 0.0f);   /* the nearest probe pulled the camera in further */
            CHECK(side_of(&tw, v.eye) > 0.0f);
        }
    }

    /* a ceiling above the corpse and a tilted wall: the eye never ends up past any plane at any frame, the distance only ever shrinks */
    int shortened = 0;
    for (uint32_t seed = 1; seed <= 80; seed++) {
        deadcam_t k = start(seed * 104729u);
        float up_gap = 0.4f + 0.05f * (float)(seed % 17);
        plane_t room[3] = {
            {{0.0f, 0.0f, FOCUS[2] + up_gap}, {0.0f, 0.0f, -1.0f}},                               /* ceiling */
            {{FOCUS[0] + 3.0f, 0.0f, 0.0f}, {-0.8f, 0.6f, 0.0f}},                                  /* a slanted wall */
            {{FOCUS[0] - 2.5f, FOCUS[1], 0.0f}, {0.6f, -0.8f, 0.0f}},
        };
        world_t room_world = {room, 3, 0};
        for (int i = 0; i < 260; i++) {
            deadcam_update(&k, 1.0f / 60.0f, FOCUS, plane_trace, &room_world, &v);
            CHECK(finite_view(&v));
            CHECK(v.distance <= v.wanted + 1.0e-5f && v.distance >= 0.0f);
            for (int p = 0; p < 3; p++) CHECK(side_of(&room[p], v.eye) > -1.0e-4f || side_of(&room[p], FOCUS) < 0.0f);
            if (v.distance < v.wanted - 1.0e-3f) shortened++;
        }
        CHECK(v.eye[2] < FOCUS[2] + up_gap);                     /* below the ceiling after settling */
    }
    CHECK(shortened > 100);

    deadcam_t b = start(808);
    for (int i = 0; i < 200; i++) deadcam_update(&b, 1.0f / 60.0f, FOCUS, NULL, NULL, &v);
    CHECK(NEAR(v.distance, b.dist, 1.0e-5f));                    /* NULL trace: no clamp */
}

static float blocked_trace(void *user, const float a[3], const float b[3], float r) { (void)user; (void)a; (void)b; (void)r; return 0.0f; }
static float nan_trace(void *user, const float a[3], const float b[3], float r) { (void)user; (void)a; (void)b; (void)r; return NAN; }

static void trace_extremes(void) {
    deadcam_t c = start(808);
    deadcam_view_t v;
    deadcam_update(&c, 1.0f / 60.0f, FOCUS, blocked_trace, NULL, &v);
    CHECK(v.distance == 0.0f && NEAR(v.eye[0], FOCUS[0], 1.0e-6f) && finite_view(&v));
    deadcam_update(&c, 1.0f / 60.0f, FOCUS, nan_trace, NULL, &v);
    CHECK(finite_view(&v) && NEAR(v.distance, v.wanted, 1.0e-6f));   /* a NaN fraction is no hit */
}

static void dt_safety(void) {
    deadcam_t c = start(2024);
    deadcam_view_t v, v0;
    deadcam_update(&c, 1.0f / 60.0f, FOCUS, NULL, NULL, &v0);
    deadcam_t snap = c;
    const float bad[] = {0.0f, -0.5f, -1.0e30f, NAN, INFINITY, -INFINITY};
    for (unsigned i = 0; i < sizeof bad / sizeof bad[0]; i++) {
        CHECK(deadcam_update(&c, bad[i], FOCUS, NULL, NULL, &v));
        CHECK(memcmp(&c, &snap, sizeof c) == 0);                  /* nothing advanced */
        CHECK(finite_view(&v) && memcmp(&v, &v0, sizeof v) == 0);   /* paused: the same view again */
    }
    /* a dt == 0 call with a moved focus: the observer is not updated, so the view keeps the old focus (observer_update skips pass_time) */
    float moved[3] = {100.0f, 100.0f, 100.0f};
    deadcam_update(&c, 0.0f, moved, NULL, NULL, &v);
    CHECK(memcmp(&v, &v0, sizeof v) == 0);

    /* first frame with dt 0 stays "first": the 0.5 snap happens on the first dt > 0 */
    deadcam_t d = start(2024);
    deadcam_update(&d, 0.0f, FOCUS, NULL, NULL, &v);
    deadcam_update(&d, NAN, FOCUS, NULL, NULL, &v);
    CHECK(d.timer == DEADCAM_TIMER);
    deadcam_update(&d, 0.02f, FOCUS, NULL, NULL, &v);
    CHECK(NEAR(v.wanted, 0.5f, 1.0e-6f));

    /* a huge frame (hitch or a long pause that still reports dt): first frame snaps 0.5 and the pose, the next lands on the target */
    deadcam_t h = start(2024);
    deadcam_update(&h, 100.0f, FOCUS, NULL, NULL, &v);
    CHECK(NEAR(v.wanted, 0.5f, 1.0e-6f) && NEAR(v.forward[2], h.fwd1[2], 1.0e-5f) && NEAR(v.fov, DEADCAM_FOV, 1.0e-6f));
    deadcam_update(&h, 0.01f, FOCUS, NULL, NULL, &v);
    CHECK(NEAR(v.wanted, h.dist, 1.0e-6f));
    deadcam_update(&h, 1.0e30f, FOCUS, NULL, NULL, &v);
    CHECK(finite_view(&v) && NEAR(v.wanted, h.dist, 1.0e-6f));
}

static void frame_rate_independent(void) {
    /* the same total time lands on the same place, whatever the frame rate: 30 Hz vs 60 Hz at 3.5 s (the snap frame shifts the anchor, so compare after the ease) */
    deadcam_t a = start(61), b = start(61);
    deadcam_view_t va, vb;
    for (int i = 0; i < 105; i++) deadcam_update(&a, 1.0f / 30.0f, FOCUS, NULL, NULL, &va);
    for (int i = 0; i < 210; i++) deadcam_update(&b, 1.0f / 60.0f, FOCUS, NULL, NULL, &vb);
    CHECK(NEAR(va.wanted, vb.wanted, 1.0e-4f) && NEAR(va.eye[0], vb.eye[0], 1.0e-3f) && NEAR(va.eye[2], vb.eye[2], 1.0e-3f));
    /* mid-ease: at 1.5 s the 30 Hz and 60 Hz paths differ by the snap-frame anchor only (<= 1/30 s of S slope) */
    deadcam_t m = start(61), n = start(61);
    for (int i = 0; i < 45; i++) deadcam_update(&m, 1.0f / 30.0f, FOCUS, NULL, NULL, &va);
    for (int i = 0; i < 90; i++) deadcam_update(&n, 1.0f / 60.0f, FOCUS, NULL, NULL, &vb);
    CHECK(NEAR(va.wanted, vb.wanted, 0.12f));
}

static void robustness(void) {
    deadcam_view_t v;
    deadcam_t c;
    const float nanv[3] = {NAN, 0.0f, INFINITY};
    uint32_t s = 5;
    deadcam_start(&c, &s, nanv, nanv, NAN);                      /* garbage first-person pose: falls back, stays usable */
    for (int i = 0; i < 100; i++) {
        deadcam_update(&c, 1.0f / 60.0f, FOCUS, NULL, NULL, &v);
        CHECK(finite_view(&v));
    }
    float zero[3] = {0.0f, 0.0f, 0.0f};
    deadcam_start(&c, &s, EYE, zero, 5.0f);                      /* zero forward, FOV out of range */
    deadcam_update(&c, 1.0f / 60.0f, FOCUS, NULL, NULL, &v);
    CHECK(finite_view(&v) && NEAR(v.fov, DEADCAM_FOV, 1.0e-5f));
    float vertical[3] = {0.0f, 0.0f, 1.0f};
    deadcam_start(&c, &s, EYE, vertical, DEADCAM_FOV);           /* straight up: observer_up_from_forward degenerates to +X as OpenCE */
    for (int i = 0; i < 100; i++) { deadcam_update(&c, 1.0f / 60.0f, FOCUS, NULL, NULL, &v); CHECK(finite_view(&v) && NEAR(len3(v.forward), 1.0f, 1.0e-3f)); }
    float up[3];
    deadcam_up_from_forward(vertical, up);
    CHECK(NEAR(up[0], 0.0f, 1e-6f) && NEAR(up[1], -1.0f, 1e-6f) && NEAR(up[2], 0.0f, 1e-6f));   /* right = +X, up = cross(X, Z) = -Y */
    float flat[3] = {1.0f, 0.0f, 0.0f};
    deadcam_up_from_forward(flat, up);
    CHECK(NEAR(up[0], 0.0f, 1e-6f) && NEAR(up[1], 0.0f, 1e-6f) && NEAR(up[2], 1.0f, 1e-6f));   /* level view: up = +Z */

    /* NaN focus keeps the previous focus; NULL focus uses the creation eye */
    deadcam_start(&c, &s, EYE, FWD, DEADCAM_FOV);
    deadcam_update(&c, 1.0f / 60.0f, FOCUS, NULL, NULL, &v);
    deadcam_update(&c, 1.0f / 60.0f, nanv, NULL, NULL, &v);
    CHECK(finite_view(&v) && NEAR(v.focus[0], FOCUS[0], 1.0e-6f) && NEAR(v.focus[2], FOCUS[2], 1.0e-6f));
    deadcam_update(&c, 1.0f / 60.0f, NULL, NULL, NULL, &v);
    CHECK(NEAR(v.focus[0], EYE[0], 1.0e-6f) && NEAR(v.focus[1], EYE[1], 1.0e-6f) && NEAR(v.focus[2], EYE[2], 1.0e-6f));
    float tracking[3] = {1.0f, 2.0f, 3.0f};                      /* the focus follows the body every frame */
    for (int i = 0; i < 20; i++) { tracking[2] -= 0.1f; deadcam_update(&c, 1.0f / 60.0f, tracking, NULL, NULL, &v); CHECK(NEAR(v.focus[2], tracking[2], 1.0e-6f)); }

    /* fuzz: random dt including garbage, random focus, never a non-finite view */
    uint32_t r = 1;
    for (int k = 0; k < 20; k++) {
        deadcam_start(&c, &r, EYE, FWD, DEADCAM_FOV);
        world_t none = {NULL, 0, 0};
        for (int i = 0; i < 400; i++) {
            r = r * 1664525u + 1013904223u;
            float dt = (r >> 16 & 7) == 0 ? 0.0f : (float)(r >> 8 & 0xFFF) / 40960.0f;
            float f[3] = {(float)(r & 255) - 128.0f, (float)(r >> 3 & 255) - 128.0f, (float)(r >> 5 & 255) - 128.0f};
            CHECK(deadcam_update(&c, dt, f, plane_trace, &none, &v) && finite_view(&v));
        }
    }

    /* lifecycle */
    CHECK(!deadcam_update(NULL, 0.1f, FOCUS, NULL, NULL, &v));
    deadcam_t z;
    memset(&z, 0, sizeof z);
    CHECK(!deadcam_active(&z) && !deadcam_update(&z, 0.1f, FOCUS, NULL, NULL, &v));
    deadcam_start(&c, &r, EYE, FWD, DEADCAM_FOV);
    CHECK(deadcam_active(&c) && !deadcam_update(&c, 0.1f, FOCUS, NULL, NULL, NULL));
    deadcam_done(&c);
    CHECK(!deadcam_active(&c) && !deadcam_update(&c, 0.1f, FOCUS, NULL, NULL, &v));
    deadcam_done(NULL); deadcam_start(NULL, &r, EYE, FWD, 1.0f);
    CHECK(deadcam_active(NULL) == 0);
    _Static_assert(sizeof(deadcam_t) % 4 == 0, "no hidden tail padding of pointers");
}

int main(void) {
    rng_and_ranges();
    determinism();
    first_frame();
    convergence_and_facing();
    forward_constant_when_equal();
    orientation_geodesic();
    matches_observer_refit();
    ray_clamp();
    trace_extremes();
    dt_safety();
    frame_rate_independent();
    robustness();
    if (failed) { fprintf(stderr, "%d check(s) failed\n", failed); return 1; }
    printf("sizeof(deadcam_t)=%zu sizeof(deadcam_view_t)=%zu\n", sizeof(deadcam_t), sizeof(deadcam_view_t));
    printf("ok\n");
    return 0;
}
