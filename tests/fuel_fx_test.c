/* Host test for the fuel rod ball, the Hunter charge glow and the Banshee wingtip ribbon numbers in src/energy_glow.h (her order 2026-11-04; tests/test_fuel_fx.py builds and runs it).
 * gcc -std=gnu17 -Wall -Wextra -Werror -Isrc -Ithird_party/SH4DER-PVR/third_party/sh4zam/include tests/fuel_fx_test.c -lm */
#include <math.h>
#include <stdio.h>
#include "energy_glow.h"

static int failures;
#define CHECK(c, ...) do { if (!(c)) { failures++; printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

#define FOCAL_PX 457.0f          /* level.c: focal = 320 / tan(35 deg), rscale 1, the 640x480 frame */
#define BOLT_HALF_WU 0.0096f     /* level.c draw_projectiles: 0.035 * PLASMA_BOLT_SIZE_K (0.275) */

/* a head flying along +X at one wu a tick for `ticks` ticks, sampled by the form `s` every tick like level.c does once a frame; checks every drawn vertex is a real past position */
static int fly(const energy_trail_spec_t *s, uint32_t ticks) {
    float pt[ENERGY_TRAIL_MAX_SEGS + 1][3] = { { 0 } };
    uint32_t last = 0;
    int bad = 0;
    for (uint32_t tick = 1; tick <= ticks; tick++) {
        const float head[3] = { (float)tick, 0.0f, 0.0f };
        energy_trail_sample_spec(s, pt, &last, tick, head);
        float out[ENERGY_TRAIL_MAX_SEGS + 1][3], age[ENERGY_TRAIL_MAX_SEGS + 1];
        energy_trail_polyline_spec(s, head, pt, tick - last, out, age);
        if (tick < s->span) continue;   /* the history is the spawn's head until span ticks have gone */
        for (int k = 0; k <= s->segs; k++) if (fabsf(out[k][0] - ((float)tick - age[k])) > 1e-4f) bad++;
        if (fabsf(age[s->segs] - (float)s->span) > 1e-6f) bad++;
    }
    return bad;
}

int main(void) {
    /* the forms: segs steps of step ticks make exactly span ticks */
    CHECK(ENERGY_SPEC_FUEL.segs * ENERGY_SPEC_FUEL.step == ENERGY_SPEC_FUEL.span && ENERGY_SPEC_FUEL.span == 36, "fuel rod trail: 3 x 12 = 36 ticks (1.2 s)");
    CHECK(ENERGY_SPEC_WING.segs * ENERGY_SPEC_WING.step == ENERGY_SPEC_WING.span && ENERGY_SPEC_WING.span == 64, "wingtip ribbon: 8 x 8 = 64 ticks (2.1 s)");
    CHECK(ENERGY_SPEC_NEEDLE.segs == ENERGY_TRAIL_SEGS && ENERGY_SPEC_NEEDLE.step == ENERGY_TRAIL_TICKS && ENERGY_SPEC_NEEDLE.span == ENERGY_TRAIL_SPAN_TICKS, "the needle form is the old constants");
    CHECK(ENERGY_SPEC_FUEL.segs <= ENERGY_TRAIL_SEGS, "the fuel rod trail fits the per slot history of the needle (4 points)");
    CHECK(ENERGY_SPEC_WING.segs <= ENERGY_TRAIL_MAX_SEGS, "the wingtip ribbon fits its history");
    CHECK(ENERGY_SPEC_NEEDLE.min_px == 0.0f && ENERGY_SPEC_FUEL.min_px == 2.0f && ENERGY_SPEC_WING.min_px == 2.0f, "the needle has no own floor (its draw is unchanged), the fuel rod and wing ribbons 2 px");
    CHECK(energy_clamp_px(energy_px(energy_trail_spec_width_wu(&ENERGY_SPEC_WING, 0.0f) * 0.5f, FOCAL_PX, 1.0f / 40.0f), ENERGY_WING_MIN_PX) == ENERGY_WING_MIN_PX, "at 40 wu the wing ribbon sits on its floor");
    CHECK(fabsf(energy_trail_spec_width_wu(&ENERGY_SPEC_NEEDLE, 6.0f) - energy_trail_width_wu(6.0f)) < 1e-9f, "the needle's width is unchanged");
    CHECK(fabsf(energy_trail_spec_width_wu(&ENERGY_SPEC_FUEL, 0.0f) - 0.050f) < 1e-6f && fabsf(energy_trail_spec_width_wu(&ENERGY_SPEC_FUEL, 36.0f) - 0.0125f) < 1e-6f, "fuel rod trail 0.050 -> 0.0125 wu");
    CHECK(fabsf(energy_trail_spec_width_wu(&ENERGY_SPEC_WING, 0.0f) - 0.080f) < 1e-6f && fabsf(energy_trail_spec_width_wu(&ENERGY_SPEC_WING, 64.0f) - 0.175f) < 1e-6f, "wingtip smoke widens 0.08 -> 0.175 wu");

    /* sampling: every form, every phase, the vertices are past head positions and the trail is exactly span long */
    CHECK(fly(&ENERGY_SPEC_NEEDLE, 200) == 0, "needle form real positions");
    CHECK(fly(&ENERGY_SPEC_FUEL, 400) == 0, "fuel rod form real positions");
    CHECK(fly(&ENERGY_SPEC_WING, 600) == 0, "wingtip form real positions");
    {   /* a gap of span ticks or more refills the history with the head (the slot was not drawn) */
        float pt[ENERGY_TRAIL_MAX_SEGS + 1][3] = { { 0 } };
        uint32_t last = 0;
        const float head[3] = { 500.0f, 1.0f, 2.0f };
        CHECK(energy_trail_sample_spec(&ENERGY_SPEC_WING, pt, &last, 500, head) == 1 && last == 500, "a sample after a long gap");
        int same = 1;
        for (int k = 0; k <= ENERGY_SPEC_WING.segs; k++) same &= pt[k][0] == 500.0f && pt[k][1] == 1.0f && pt[k][2] == 2.0f;
        CHECK(same, "the wingtip history refills with the head");
        CHECK(!energy_trail_sample_spec(&ENERGY_SPEC_WING, pt, &last, 507, head) && energy_trail_sample_spec(&ENERGY_SPEC_WING, pt, &last, 508, head), "a point every 8 ticks");
    }

    /* the ball: 2.5 x the world size, floors 2.5 x (core 5 px, halo 11 px). The floor wins beyond 2.2 wu: that is the whole look at the ranges the Hunter fires over. */
    CHECK(ENERGY_FUEL_BALL_K == 2.5f && ENERGY_FUEL_CORE_MIN_PX == ENERGY_CORE_MIN_PX * 2.5f, "the core floor is 2.5 x 2 px");
    CHECK(fabsf(ENERGY_FUEL_HALO_MIN_PX - ENERGY_HALO_MIN_PX * 2.5f) < 0.3f, "the halo floor is about 2.5 x 4.5 px (11)");
    {
        const float dists[] = { 6.0f, 15.0f, 30.0f, 60.0f, 120.0f };
        for (unsigned i = 0; i < sizeof(dists) / sizeof(dists[0]); i++) {
            const float inv = 1.0f / dists[i];
            const float now = energy_clamp_px(energy_px(BOLT_HALF_WU, FOCAL_PX, inv), ENERGY_CORE_MIN_PX);
            const float big = energy_clamp_px(energy_px(BOLT_HALF_WU * ENERGY_FUEL_BALL_K, FOCAL_PX, inv), ENERGY_FUEL_CORE_MIN_PX);
            const float halo = energy_halo_px_min(big, ENERGY_FUEL_HALO_MIN_PX);
            CHECK(big >= 2.5f * now - 1e-4f && big >= ENERGY_FUEL_CORE_MIN_PX && halo >= ENERGY_FUEL_HALO_MIN_PX, "at %g wu: core %g -> %g px, halo %g", dists[i], now, big, halo);
        }
        CHECK(energy_halo_px(1.0f) == ENERGY_HALO_MIN_PX && energy_halo_px(3.0f) == energy_halo_px_min(3.0f, ENERGY_HALO_MIN_PX), "the default floor is unchanged: energy_halo_px == energy_halo_px_min(.., ENERGY_HALO_MIN_PX)");
    }

    /* vertex cost: ball core + halo + tip 12, trail 12 (24 a ball); the glow 8; a wing ribbon 8 quads (32), both wings 64 */
    CHECK(energy_shot_cost(1, 1, 1) + ENERGY_QUAD_VERTS * ENERGY_SPEC_FUEL.segs == 24u, "a flying ball is 24 vertices");
    CHECK(ENERGY_CHARGE_VERTS == 8u && ENERGY_QUAD_VERTS * ENERGY_SPEC_WING.segs * 2u == 64u, "a charging Hunter 8, a Banshee's wings 64");

    /* the charge glow: grows with the charge, a floor on the screen, culled at 150 wu */
    CHECK(energy_charge_frac(0, 37) == 0.0f && energy_charge_frac(37, 37) == 1.0f && energy_charge_frac(90, 37) == 1.0f && energy_charge_frac(5, 0) == 0.0f, "charge fraction saturates, no divide by zero");
    {
        const float far0 = energy_charge_core_px(0.0f, FOCAL_PX / 120.0f), far1 = energy_charge_core_px(1.0f, FOCAL_PX / 120.0f);
        CHECK(far0 == ENERGY_CHARGE_PX_MIN && far1 == ENERGY_CHARGE_PX_MIN + ENERGY_CHARGE_PX_GAIN, "at 120 wu the floor shows: 3 px idle, 14 px charged (%g %g)", far0, far1);
        const float near1 = energy_charge_core_px(1.0f, FOCAL_PX / 4.0f);
        CHECK(near1 > far1, "close up the world size takes over (%g px)", near1);
        CHECK(energy_charge_core_k(0.0f) < energy_charge_core_k(1.0f) && energy_charge_halo_k(0.0f) < energy_charge_halo_k(1.0f) && energy_charge_core_k(1.0f) <= 1.0f && energy_charge_halo_k(1.0f) <= 1.0f, "brighter with charge, never above full");
    }
    CHECK(energy_charge_near(149.0f, 0.0f, 0.0f) && !energy_charge_near(151.0f, 0.0f, 0.0f) && energy_charge_near(0.0f, 100.0f, 100.0f) && !energy_charge_near(0.0f, 110.0f, 110.0f), "the 150 wu cull is a sphere");

    printf(failures ? "FAILED (%d)\n" : "fuel_fx_test: ok\n", failures);
    return failures != 0;
}
