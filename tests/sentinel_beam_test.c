/* Host test for src/sentinel_beam.h (the sentinel's beam; tests/test_sentinel_beam.py builds and runs it). */
#include <math.h>
#include <stdio.h>
#include "sentinel_beam.h"

static int failures;
#define CHECK(c, ...) do { if (!(c)) { failures++; printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

int main(void) {
    sbm_pool_t p;
    const float from[3] = { 1.0f, 2.0f, 3.0f }, to[3] = { 4.0f, 2.0f, 3.0f };
    sbm_clear(&p);
    CHECK(sbm_age(&p, 0, 100) == -1, "an empty slot has no age");

    /* the contrail's life: 0.2 s = 6 ticks at 30 Hz, alive on ticks 0..5 after the shot, gone on the sixth */
    sbm_add(&p, 3, from, to, 100);
    CHECK(sbm_age(&p, 3, 100) == 0 && sbm_age(&p, 3, 105) == 5, "alive for its 6 ticks");
    CHECK(sbm_age(&p, 3, 106) == -1 && !p.b[3].live, "gone after SBM_LIFE_TICKS, and dropped");
    CHECK(SBM_LIFE_TICKS == 6, "0.2 s at 30 Hz");

    /* the latest shot replaces the burst's earlier ones: one ribbon a sentinel */
    sbm_add(&p, 3, from, to, 100);
    sbm_add(&p, 3, to, from, 102);
    CHECK(p.b[3].from[0] == 4.0f && p.b[3].to[0] == 1.0f && sbm_age(&p, 3, 102) == 0, "the latest beam wins");

    /* a tick that went backwards (a new run) drops the beam; a bad slot is ignored */
    CHECK(sbm_age(&p, 3, 50) == -1 && !p.b[3].live, "tick went backwards");
    sbm_add(&p, -1, from, to, 1);
    sbm_add(&p, SBM_SLOTS, from, to, 1);
    CHECK(sbm_age(&p, -1, 1) == -1 && sbm_age(&p, SBM_SLOTS, 1) == -1, "bad slots");

    /* OpenCE point states: 0.095 wu wide and white at the start, 0.002 wu and black at the end of the transition */
    CHECK(fabsf(sbm_width(0.0f) - 0.095f) < 1e-6f && fabsf(sbm_width(1.0f) - 0.002f) < 1e-6f, "width ends");
    CHECK(sbm_strength(0.0f) == 1.0f && sbm_strength(1.0f) == 0.0f, "strength ends");
    CHECK(sbm_width(0.5f) < sbm_width(0.0f) && sbm_width(0.5f) > sbm_width(1.0f), "width narrows");
    CHECK(sbm_progress(0, 0.0f) == 0.0f && sbm_progress(SBM_LIFE_TICKS, 0.0f) == 1.0f && sbm_progress(99, 0.0f) == 1.0f && sbm_progress(-3, 0.0f) == 0.0f, "progress clamps");
    CHECK(fabsf(sbm_progress(3, 0.0f) - 0.5f) < 1e-6f && fabsf(sbm_progress(2, 0.5f) - sbm_progress(3, 0.0f) + 1.0f / 12.0f) < 1e-6f, "progress is linear in ticks");

    /* colours: alpha kept, scaled to black, clamped */
    CHECK(sbm_scale_rgb(0xffff6a10u, 1.0f) == 0xffff6a10u && sbm_scale_rgb(0xffff6a10u, 0.0f) == 0xff000000u, "colour ends");
    CHECK(sbm_scale_rgb(0xffff6a10u, 2.0f) == 0xffff6a10u && sbm_scale_rgb(0xffff6a10u, -1.0f) == 0xff000000u, "colour clamps");
    CHECK((sbm_scale_rgb(0xffff6a10u, 0.5f) >> 24) == 0xffu && (sbm_scale_rgb(0xffff6a10u, 0.5f) >> 16 & 255u) == 127u, "colour half");
    CHECK(SBM_BODY_RGB >> 24 == 0xffu && SBM_CORE_RGB >> 24 == 0xffu, "opaque colours");
    CHECK((SBM_CORE_RGB >> 8 & 255u) > (SBM_BODY_RGB >> 8 & 255u) && (SBM_CORE_RGB & 255u) > (SBM_BODY_RGB & 255u), "the core is whiter than the body");
    CHECK((SBM_BODY_RGB >> 16 & 255u) > (SBM_BODY_RGB >> 8 & 255u) && (SBM_BODY_RGB >> 8 & 255u) > (SBM_BODY_RGB & 255u), "the body is orange");

    /* the budget: two streaks of 4 vertices a live beam; every actor slot has one; the worst case fits the list's reserve test */
    CHECK(SBM_VERTS_PER_BEAM == 8 && SBM_SLOTS >= 32, "slots and vertices");
    CHECK(SBM_CORE_SHARE > 0.0f && SBM_CORE_SHARE < 1.0f && SBM_MIN_PX >= 1.0f, "numbers");
    CHECK(SBM_SLOTS * SBM_VERTS_PER_BEAM < 30000 / 50, "even every slot at once is a small share of the vertex list");
    /* MIXED waves cap sentinels at 2 alive: 16 vertices */
    CHECK(2 * SBM_VERTS_PER_BEAM == 16, "MIXED cap of 2");

    printf(failures ? "FAILED (%d)\n" : "sentinel_beam_test: ok\n", failures);
    return failures ? 1 : 0;
}
