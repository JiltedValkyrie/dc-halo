/* SH4DER-PVR: the camera test walk test (sh4der_campath.h)

   test/campath_test.c
   Copyright (c) 2026 Jilted Valkyrie. See ../LICENSE.

   Host check of the three moves: their frame counts; a lead frame holds the start and is not counted; LINE goes out the
   whole length facing one way and comes back to the start, never faster than its speed; SPIN stands still and turns the
   whole turn either way; CIRCLE keeps its radius from the centre beside the start, walks at its speed facing the way it
   walks and ends where it began, a whole turn round; past the end the end pose holds; a move that is not well formed
   gives no frames and the start pose; and the rectangle-and-circles check finds a clear walk clear and a blocked one
   blocked (a square of 18.6 x 26.9 m with two round obstacles, the shadow demo's closed square's walk area).
*/

#include <math.h>
#include <stdio.h>
#include "../include/sh4der_campath.h"

static int fails;
#define CHECK(c) do { if (!(c)) { fails++; fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)
#define NEAR_(a, b, e) (fabsf((a) - (b)) <= (e))

static const float tol = 2e-3f;

static sh4der_campath_move_t mk(unsigned kind, float x0, float z0, float yaw0, float len, float speed, int side) {
    sh4der_campath_move_t m;

    m.kind = kind; m.x0 = x0; m.z0 = z0; m.yaw0 = yaw0; m.len = len; m.speed = speed; m.side = side; m.lead = SH4DER_CAMPATH_LEAD;
    return m;
}

static float step_len(const sh4der_campath_pose_t *a, const sh4der_campath_pose_t *b) {
    return sqrtf((b->x - a->x) * (b->x - a->x) + (b->z - a->z) * (b->z - a->z));
}

static void line(void) {
    const sh4der_campath_move_t m = mk(SH4DER_CAMPATH_LINE, 0.0f, 14.0f, 0.3f, 20.0f, SH4DER_CAMPATH_WALK, 1);
    const unsigned body = sh4der_campath_body(&m), n = (body - 1u) / 2u;
    sh4der_campath_pose_t p, q;
    unsigned f;

    CHECK(body == 2u * 167u + 1u && sh4der_campath_frames(&m) == body + SH4DER_CAMPATH_LEAD);
    for (f = 0; f < SH4DER_CAMPATH_LEAD; f++) CHECK(!sh4der_campath_pose(&m, f, &p) && p.x == 0.0f && p.z == 14.0f && p.yaw == 0.3f);
    CHECK(sh4der_campath_pose(&m, m.lead, &p) && p.x == 0.0f && p.z == 14.0f);
    CHECK(sh4der_campath_pose(&m, m.lead + n, &p));
    CHECK(NEAR_(p.x, 20.0f * sinf(0.3f), tol) && NEAR_(p.z, 14.0f - 20.0f * cosf(0.3f), tol));   /* forward: (sin yaw, -cos yaw) */
    CHECK(sh4der_campath_pose(&m, m.lead + body - 1u, &p) && NEAR_(p.x, 0.0f, tol) && NEAR_(p.z, 14.0f, tol));
    for (f = m.lead; f + 1u < m.lead + body; f++) {
        (void)sh4der_campath_pose(&m, f, &p);
        (void)sh4der_campath_pose(&m, f + 1u, &q);
        CHECK(step_len(&p, &q) <= m.speed + tol && p.yaw == 0.3f);
    }
    CHECK(!sh4der_campath_pose(&m, m.lead + body + 5u, &p) && NEAR_(p.x, 0.0f, tol) && NEAR_(p.z, 14.0f, tol));   /* past the end: held */
}

static void spin(void) {
    int side;

    for (side = -1; side <= 1; side += 2) {
        const sh4der_campath_move_t m = mk(SH4DER_CAMPATH_SPIN, 2.0f, -3.0f, 1.0f, SH4DER_CAMPATH_PI2, SH4DER_CAMPATH_TURN, side);
        const unsigned body = sh4der_campath_body(&m);
        sh4der_campath_pose_t p, q;
        unsigned f;

        CHECK(body == 86u + 1u);
        for (f = m.lead; f + 1u < m.lead + body; f++) {
            (void)sh4der_campath_pose(&m, f, &p);
            (void)sh4der_campath_pose(&m, f + 1u, &q);
            CHECK(p.x == 2.0f && p.z == -3.0f && fabsf(q.yaw - p.yaw) <= m.speed + 1e-5f && (q.yaw - p.yaw) * (float)side >= 0.0f);
        }
        CHECK(sh4der_campath_pose(&m, m.lead + body - 1u, &p) && NEAR_(p.yaw, 1.0f + (float)side * SH4DER_CAMPATH_PI2, 1e-5f));
    }
}

static void circle(void) {
    int side;

    for (side = -1; side <= 1; side += 2) {
        const float yaw0 = -1.5707963f, r = 5.0f;
        const sh4der_campath_move_t m = mk(SH4DER_CAMPATH_CIRCLE, 0.0f, 14.0f, yaw0, r, SH4DER_CAMPATH_WALK, side);
        const unsigned body = sh4der_campath_body(&m);
        const float cx = 0.0f + (float)side * r * cosf(yaw0), cz = 14.0f + (float)side * r * sinf(yaw0);   /* right: (cos yaw, sin yaw) */
        sh4der_campath_pose_t p, q;
        unsigned f;

        CHECK(body == 262u + 1u);
        for (f = m.lead; f + 1u < m.lead + body; f++) {
            float sl, fx, fz;

            (void)sh4der_campath_pose(&m, f, &p);
            (void)sh4der_campath_pose(&m, f + 1u, &q);
            CHECK(NEAR_(sqrtf((p.x - cx) * (p.x - cx) + (p.z - cz) * (p.z - cz)), r, tol));
            sl = step_len(&p, &q);
            CHECK(sl <= m.speed + tol);
            if (f + 2u < m.lead + body) CHECK(sl >= m.speed - tol);   /* the last step is the clamp to a whole turn */
            fx = sinf(p.yaw); fz = -cosf(p.yaw);
            CHECK(sl < 1e-6f || ((q.x - p.x) * fx + (q.z - p.z) * fz) >= 0.99f * sl);   /* facing the way it walks */
        }
        CHECK(sh4der_campath_pose(&m, m.lead + body - 1u, &p));
        CHECK(NEAR_(p.x, 0.0f, tol) && NEAR_(p.z, 14.0f, tol) && NEAR_(p.yaw, yaw0 + (float)side * SH4DER_CAMPATH_PI2, 1e-5f));
    }
}

static void bad_moves(void) {
    sh4der_campath_move_t m[5];
    sh4der_campath_pose_t p;
    unsigned i;

    m[0] = mk(SH4DER_CAMPATH_LINE, 1.0f, 2.0f, 0.5f, 0.0f, 0.12f, 1);
    m[1] = mk(SH4DER_CAMPATH_LINE, 1.0f, 2.0f, 0.5f, 20.0f, 0.0f, 1);
    m[2] = mk(SH4DER_CAMPATH_CIRCLE, 1.0f, 2.0f, 0.5f, NAN, 0.12f, 1);
    m[3] = mk(7u, 1.0f, 2.0f, 0.5f, 5.0f, 0.12f, 1);
    m[4] = mk(SH4DER_CAMPATH_SPIN, 1.0f, 2.0f, 0.5f, 3.0f, -1.0f, 1);
    for (i = 0; i < 5u; i++) {
        CHECK(sh4der_campath_body(&m[i]) == 0u && sh4der_campath_frames(&m[i]) == 0u);
        CHECK(!sh4der_campath_pose(&m[i], 40u, &p) && p.x == 1.0f && p.z == 2.0f && p.yaw == 0.5f);
        CHECK(sh4der_campath_clear(&m[i], -50.0f, 50.0f, -50.0f, 50.0f, NULL, 0u) == 1u);
    }
    CHECK(sh4der_campath_body(NULL) == 0u);
}

static void clear(void) {
    static const float circ[2][3] = { { -2.0f, 7.0f, 1.5f }, { 4.0f, 0.0f, 1.92f } };
    const sh4der_campath_move_t walk[3] = {
        mk(SH4DER_CAMPATH_LINE, 0.0f, 14.0f, 0.0f, 20.0f, SH4DER_CAMPATH_WALK, 1),
        mk(SH4DER_CAMPATH_SPIN, 0.0f, 14.0f, 0.0f, SH4DER_CAMPATH_PI2, SH4DER_CAMPATH_TURN, 1),
        mk(SH4DER_CAMPATH_CIRCLE, 0.0f, 14.0f, -1.5707963f, 5.0f, SH4DER_CAMPATH_WALK, 1),   /* facing -x, the centre (0, 9) on its right */
    };
    const sh4der_campath_move_t blocked = mk(SH4DER_CAMPATH_LINE, 4.0f, 14.0f, 0.0f, 20.0f, SH4DER_CAMPATH_WALK, 1);   /* through (4, 0) */
    const sh4der_campath_move_t back = mk(SH4DER_CAMPATH_LINE, 0.0f, 14.0f, 3.1415927f, 20.0f, SH4DER_CAMPATH_WALK, 1);   /* back from the start: through the south wall */
    unsigned i;

    for (i = 0; i < 3u; i++) CHECK(sh4der_campath_clear(&walk[i], -11.4f, 7.2f, -11.4f, 15.5f, circ, 2u) == 0u);
    CHECK(sh4der_campath_clear(&blocked, -11.4f, 7.2f, -11.4f, 15.5f, circ, 2u) > 0u);
    CHECK(sh4der_campath_clear(&back, -11.4f, 7.2f, -11.4f, 15.5f, circ, 2u) > 0u);
}

int main(void) {
    line();
    spin();
    circle();
    bad_moves();
    clear();
    printf(fails ? "campath_test: %d FAILED\n" : "campath_test: ok\n", fails);
    return fails != 0;
}
