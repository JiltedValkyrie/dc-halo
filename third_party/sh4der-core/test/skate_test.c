/* SH4DER-PVR: skate test

   test/skate_test.c
   Copyright (c) 2026 Jilted Valkyrie. See ../LICENSE.

   Host check of include/sh4der_skate.h: the defaults; bad arguments write nothing; the run is the same for the same time
   (no state) and every number is finite over ten cycles; the position moves at the speed asked for (never faster than
   the breathing allows, never back); the heading follows the ring; every number is continuous across the cycle's edges
   (small steps at 1 / 600 s); the hop and the pitch are 0 outside the air and the hop peaks at its height; the kickflip
   happens on odd cycles only and ends back at a whole turn; the crouch stays 0 .. 1; the pushes are three a share.
*/

#include <math.h>
#include <stdio.h>
#include "../include/sh4der_skate.h"

static int fails;
#define CHECK(c) do { if (!(c)) { fails++; fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)
#define NEAR_(a, b, e) (fabsf((a) - (b)) <= (e))

static void defaults(void) {
    sh4der_skate_params_t p;
    sh4der_skate_t s = { 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7 };

    sh4der_skate_init(&p);
    CHECK(sh4der_skate_ok(&p));
    CHECK(p.radius == 3.2f && p.speed == 2.6f && p.cycle_s == 6.4f && p.hop == 0.32f && p.breathe == 0.25f);
    sh4der_skate_init(0);
    CHECK(!sh4der_skate_at(0, 0.0f, &s));
    CHECK(!sh4der_skate_at(&p, 0.0f, 0));
    CHECK(!sh4der_skate_at(&p, -1.0f, &s));
    CHECK(!sh4der_skate_at(&p, NAN, &s));
    CHECK(!sh4der_skate_at(&p, INFINITY, &s));
    CHECK(s.x == 7.0f && s.phase == 7u);                      /* a refused call writes nothing */
    p.radius = 0.0f;   CHECK(!sh4der_skate_ok(&p)); p.radius = 3.2f;
    p.speed = -1.0f;   CHECK(!sh4der_skate_ok(&p)); p.speed = 2.6f;
    p.cycle_s = 0.0f;  CHECK(!sh4der_skate_ok(&p)); p.cycle_s = 6.4f;
    p.breathe = 0.6f;  CHECK(!sh4der_skate_ok(&p)); p.breathe = 0.25f;
    p.hop = NAN;       CHECK(!sh4der_skate_ok(&p));
}

static int finite_all(const sh4der_skate_t *s) {
    return sh4der_finite_(s->x) && sh4der_finite_(s->z) && sh4der_finite_(s->heading) && sh4der_finite_(s->speed) && sh4der_finite_(s->dist)
        && sh4der_finite_(s->lean) && sh4der_finite_(s->crouch) && sh4der_finite_(s->push_amt) && sh4der_finite_(s->push_phase)
        && sh4der_finite_(s->hop) && sh4der_finite_(s->pitch) && sh4der_finite_(s->flip);
}

static void run(void) {
    sh4der_skate_params_t p;
    sh4der_skate_t a, b, prev;
    const float dt = 1.0f / 600.0f;
    float t, max_hop = 0.0f, max_step = 0.0f, max_jump = 0.0f;
    unsigned have_prev = 0, flips_even = 0, flips_odd = 0, pushes_seen = 0, last_phase = 99u;
    float last_pp = 0.0f;

    sh4der_skate_init(&p);
    CHECK(sh4der_skate_at(&p, 0.0f, &a));
    CHECK(NEAR_(a.x, 0.0f, 1e-6f) && NEAR_(a.z, 0.0f, 1e-6f) && NEAR_(a.heading, 0.0f, 1e-6f) && a.cycle == 0u && a.phase == 0u);
    CHECK(sh4der_skate_at(&p, 3.7f, &a) && sh4der_skate_at(&p, 3.7f, &b));
    CHECK(a.x == b.x && a.z == b.z && a.hop == b.hop && a.crouch == b.crouch);        /* no state */

    for (t = 0.0f; t < 10.0f * p.cycle_s; t += dt) {
        sh4der_skate_t s;
        float u, step, jump;

        CHECK(sh4der_skate_at(&p, t, &s));
        CHECK(finite_all(&s));
        CHECK(s.crouch >= -1e-6f && s.crouch <= 1.0f + 1e-6f);
        CHECK(s.push_amt >= -1e-6f && s.push_amt <= 1.0f + 1e-6f && s.push_phase >= 0.0f && s.push_phase < 1.0f);
        CHECK(s.hop >= -1e-6f && s.hop <= p.hop + 1e-5f);
        CHECK(s.speed > 0.0f && s.speed <= p.speed * (1.0f + p.breathe) + 1e-4f && s.speed >= p.speed * (1.0f - p.breathe) - 1e-4f);
        CHECK(s.flip >= 0.0f && s.flip <= 6.2831853f + 1e-4f);
        /* on the ring: the point is at the radius from its middle (R, 0) */
        CHECK(NEAR_(sqrtf((s.x - p.radius) * (s.x - p.radius) + s.z * s.z), p.radius, 2e-4f));
        if (s.phase != 3u) CHECK(s.hop == 0.0f && s.pitch == 0.0f && s.flip == 0.0f);
        if (s.phase == 3u) { if (s.hop > max_hop) max_hop = s.hop; CHECK(s.pitch >= -1e-6f && s.pitch <= 0.5f); }
        u = sh4der_frac_(t / p.cycle_s);
        CHECK((u < SH4DER_SKATE_PUSH_END) == (s.phase == 0u));
        CHECK(s.cycle == (unsigned)(t / p.cycle_s));
        if (s.flip > 0.0f) { if (s.cycle & 1u) flips_odd++; else flips_even++; }
        if (s.phase == 0u && last_phase == 0u && s.push_phase < last_pp - 0.5f) pushes_seen++;      /* the phase wrapped: a push ended */
        last_phase = s.phase; last_pp = s.push_phase;
        if (have_prev) {
            step = sqrtf((s.x - prev.x) * (s.x - prev.x) + (s.z - prev.z) * (s.z - prev.z));
            if (step > max_step) max_step = step;
            CHECK(s.dist >= prev.dist - 1e-6f);                                       /* never rolls back */
            CHECK(step <= p.speed * (1.0f + p.breathe) * dt * 1.01f + 1e-5f);
            /* continuous across every edge: no number jumps in a sixhundredth of a second */
            jump = fabsf(s.crouch - prev.crouch); if (jump > max_jump) max_jump = jump;
            CHECK(jump < 0.02f);
            CHECK(fabsf(s.hop - prev.hop) < 0.01f && fabsf(s.pitch - prev.pitch) < 0.02f && fabsf(s.push_amt - prev.push_amt) < 0.1f);
            /* the flip is continuous as an angle (modulo a whole turn) */
            {
                float df = fabsf(s.flip - prev.flip);

                if (df > 3.0f) df = fabsf(df - 6.2831853f);
                CHECK(df < 0.1f);
            }
        }
        prev = s; have_prev = 1;
    }
    CHECK(NEAR_(max_hop, p.hop, 0.01f * p.hop));
    CHECK(flips_odd > 0u && flips_even == 0u);
    CHECK(pushes_seen == 20u);    /* three pushes a cycle: two wraps of the push phase inside the share, ten cycles */
    CHECK(max_step > 0.0f);

    /* the flip ends at a whole turn and the heading turns once round the ring in 2 pi R of rolling */
    {
        sh4der_skate_t s;
        const float t_land = (1.0f + SH4DER_SKATE_LAND - 1e-4f) * p.cycle_s;   /* just before the landing of cycle 1 */

        CHECK(sh4der_skate_at(&p, t_land, &s));
        CHECK(NEAR_(s.flip, 6.2831853f, 0.05f));
        CHECK(sh4der_skate_at(&p, 0.0f, &a));
        CHECK(sh4der_skate_at(&p, 2.0f * 6.2831853f * p.radius / p.speed, &b));
        CHECK(b.dist > 2.0f * 6.2831853f * p.radius * 0.9f && b.heading > 6.2831853f);
    }
}

int main(void) {
    defaults();
    run();
    if (fails) { fprintf(stderr, "skate_test: %d FAILED\n", fails); return 1; }
    printf("skate_test: all passed\n");
    return 0;
}
