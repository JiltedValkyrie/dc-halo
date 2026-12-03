/* tests/dynfade_test: #260 F-DYN-LIGHT-FADE (src/dynfade.h): no step while frames are fine (k exactly 1), one step down a DF_DOWN_DWELL_S while the work EMA is over
 * FF_SLOW_MS (1.0 -> DF_K_MIN in about 2.5 s), the floor, back only with headroom after FF_UP_S and one a DF_UP_DWELL_S, back at level 0 k is exactly 1 and the wall
 * budget exactly the full one, frames over FF_MAX_DT skipped, the rank weight (1 inside, the fraction at the edge, 0 past it), a zero struct safe. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "dynfade.h"

#define CHECK(c, msg) do { if (!(c)) { printf("dynfade_test: FAIL %s (line %d)\n", msg, __LINE__); exit(1); } } while (0)
#define DT (1.0f / 30.0f)

static float run(dynfade_t *d, float ms, float seconds, int *down, int *up) {   /* frames of `ms` work for `seconds`: counts the steps, returns the time of the first */
    float first = -1.0f;
    for (float t = 0; t < seconds; t += DT) {
        const int s = dynfade_step(d, ms, DT);
        if (s > 0) ++*down;
        if (s < 0) ++*up;
        if (s && first < 0) first = t;
    }
    return first;
}

int main(void) {
    dynfade_t d;
    memset(&d, 0, sizeof(d));   /* a zero struct is a reset one */
    CHECK(dynfade_k(&d) == 1.0f && dynfade_budget(&d, 1500u) == 1500u, "zero struct: k 1, the full budget");
    int down = 0, up = 0;
    run(&d, 25.0f, 60.0f, &down, &up);
    CHECK(down == 0 && up == 0 && d.level == 0 && dynfade_k(&d) == 1.0f, "frames fine: no step, k exactly 1");
    run(&d, 30.5f, 20.0f, &down, &up);
    CHECK(down == 0 && up == 0, "between the give-back line and the slow line: nothing moves");

    {   /* #496: the first DF_LOAD_GRACE_S of a level never step (the map-start frames are slow for the load's sake), whatever the work; then the controller is as before */
        dynfade_t g; dynfade_reset(&g);
        int gd = 0, gu = 0;
        run(&g, 60.0f, DF_LOAD_GRACE_S - 0.5f, &gd, &gu);
        CHECK(gd == 0 && gu == 0 && g.level == 0 && dynfade_k(&g) == 1.0f && g.cut == 0.0f, "slow frames inside the load grace: no step, k exactly 1");
        const float after = run(&g, 60.0f, 3.0f, &gd, &gu);
        CHECK(gd >= 1 && after > 0.4f && after < 1.5f, "slow past the grace: the first step follows within a second or so");
        dynfade_t z; memset(&z, 0, sizeof(z));
        gd = gu = 0;
        run(&z, 60.0f, DF_LOAD_GRACE_S - 0.5f, &gd, &gu);
        CHECK(gd == 0, "a zero struct gets the same grace (a reset one)");
        dynfade_reset(&z); gd = gu = 0;
        for (int i = 0; i < 100; i++) dynfade_step(&z, 60.0f, 0.5f);   /* load hitches, over FF_MAX_DT: no frame, the grace has not started */
        run(&z, 60.0f, DF_LOAD_GRACE_S - 0.5f, &gd, &gu);
        CHECK(gd == 0, "hitch frames do not start the grace clock");
    }
    float first = run(&d, 36.0f, 1.0f, &down, &up);
    CHECK(first > 0.2f && first < 0.6f, "slow: the first step after the EMA passes FF_SLOW_MS for FF_DOWN_S");
    run(&d, 36.0f, 4.0f, &down, &up);
    CHECK(d.level == DF_LEVELS && down == (int)DF_LEVELS, "slow 5 s: at the floor, one level a step");
    CHECK(dynfade_k(&d) > DF_K_MIN - 1e-6f && dynfade_k(&d) < DF_K_MIN + 1e-6f, "the floor is DF_K_MIN");
    CHECK(dynfade_budget(&d, 1500u) == 750u, "the wall budget at the floor: 750");
    run(&d, 36.0f, 5.0f, &down, &up);
    CHECK(d.level == DF_LEVELS && down == (int)DF_LEVELS, "never past the floor");
    {   /* Gouache: k glides between the decisions, at most one step a DF_DOWN_DWELL_S, and lands exactly */
        dynfade_t g; dynfade_reset(&g);
        float last = dynfade_k(&g), worst = 0.0f;
        for (int i = 0; i < 240 + (int)(DF_LOAD_GRACE_S * 30.0f); i++) { dynfade_step(&g, 36.0f, DT); const float k = dynfade_k(&g); if (last - k > worst) worst = last - k; CHECK(k <= last + 1e-6f, "slow: k never rises"); last = k; }
        CHECK(worst < DF_STEP * 0.2f, "no frame jumps a whole step: the glide");
        CHECK(g.cut == (float)DF_LEVELS * DF_STEP, "the glide lands on the floor exactly");
    }

    down = up = 0;
    first = run(&d, 20.0f, 3.0f, &down, &up);
    CHECK(up == 0, "headroom: nothing back before FF_UP_S");
    run(&d, 20.0f, 3.0f, &down, &up);
    CHECK(up >= 1 && up <= 3, "then one back a DF_UP_DWELL_S");
    run(&d, 20.0f, 30.0f, &down, &up);
    CHECK(d.level == 0 && up == (int)DF_LEVELS && down == 0, "all the way back");
    CHECK(dynfade_k(&d) == 1.0f && dynfade_budget(&d, 1500u) == 1500u, "back at level 0: k exactly 1 and the full budget (byte for byte as before)");

    {   /* #496: a cycle (slow, headroom, one step back, slow again) backs the give-back off: the next step back waits FF_UP_S x DF_BACKOFF; a plain descent does not */
        dynfade_t g; dynfade_reset(&g);
        int gd = 0, gu = 0;
        run(&g, 36.0f, DF_LOAD_GRACE_S + 5.0f, &gd, &gu);   /* down to the floor */
        CHECK(g.back == 0, "a plain descent: no backoff");
        run(&g, 20.0f, FF_UP_S + 3.0f, &gd, &gu);   /* headroom: some steps back */
        CHECK(gu >= 1 && g.back == 1, "a step back: marked");
        run(&g, 36.0f, 4.0f, &gd, &gu);              /* slow again: a step down follows the step back */
        CHECK(g.back == 2, "a step down after a step back: the cycle is marked");
        gu = 0;
        run(&g, 20.0f, FF_UP_S * 1.5f, &gd, &gu);
        CHECK(gu == 0, "after a cycle: no step back after 1.5 x FF_UP_S of headroom");
        run(&g, 20.0f, FF_UP_S * (DF_BACKOFF - 1.5f) + 1.5f, &gd, &gu);
        CHECK(gu >= 1, "after a cycle: a step back after FF_UP_S x DF_BACKOFF of headroom");
        CHECK(FF_UP_S * DF_BACKOFF <= 8.0f + 1e-6f, "the backed-off wait is at most 8 s (Lead 2026-12-03)");
        CHECK(g.back == 2, "still marked inside the decay time");
        run(&g, 20.0f, DF_BACKOFF_DECAY_S, &gd, &gu);   /* unbroken headroom: forgotten */
        CHECK(g.back == 0, "30 s of unbroken headroom: the cycle is forgotten");
        run(&g, 36.0f, 4.0f, &gd, &gu);
        CHECK(g.back == 0, "a later slow spell is a fresh descent (no backoff marked)");
        dynfade_reset(&g);
        CHECK(g.back == 0, "a level start clears it");
    }

    dynfade_reset(&d);
    down = up = 0;
    for (int i = 0; i < 300; i++) if (dynfade_step(&d, 60.0f, 0.5f)) down++;   /* a load hitch every frame */
    CHECK(down == 0 && !d.primed, "frames over FF_MAX_DT are skipped");
    CHECK(dynfade_step(&d, 40.0f, 0.0f) == 0, "dt 0 (a pause) is no frame");

    CHECK(dynfade_weight(16.0f, 0) == 1.0f && dynfade_weight(16.0f, 15) == 1.0f, "k 1, 16 places: every lamp at full weight");
    CHECK(dynfade_weight(7.4f, 6) == 1.0f, "inside the cap: 1");
    const float w = dynfade_weight(7.4f, 7);
    CHECK(w > 0.39f && w < 0.41f, "the edge lamp: the fraction");
    CHECK(dynfade_weight(7.4f, 8) == 0.0f && dynfade_weight(-2.0f, 0) == 0.0f, "past the cap: 0");

    printf("dynfade_test: ok\n");
    return 0;
}
