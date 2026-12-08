/* Host: gcc -std=gnu17 -O2 -Wall -Wextra -Werror -ffast-math -Isrc -Ithird_party/SH4DER-PVR/third_party/sh4zam/include tests/firefight_revive_test.c -lm
 * The downed state and the revive circle (src/firefight_revive.h): the countdown, the crouch and the circle, the decay, the result, the geometry. */
#include <math.h>
#include <stdio.h>
#include "firefight_revive.h"

static int failures;
#define CHECK(c, ...) do { if (!(c)) { failures++; printf("FAIL: " __VA_ARGS__); puts(""); } } while (0)
static const float DT = 1.0f / 30.0f;

static int run(ffv_t *v, float seconds, int reviver, int crouched, int *when) {
    int ev = FFV_EV_NONE;
    for (int i = 0; i < (int)(seconds * 30.0f + 0.5f); i++) {
        const int e = ffv_step(v, DT, reviver, crouched);
        if (e != FFV_EV_NONE) { ev = e; if (when) *when = i + 1; break; }
    }
    return ev;
}

int main(void) {
    const float body[3] = { 3, 4, 1 };
    ffv_t v;
    int when = 0;
    /* nobody comes: dead after 30 s (to the tick) */
    ffv_start(&v, body);
    CHECK(v.state == FFV_DOWNED && v.downed_left == FFV_DOWNED_SECONDS, "start");
    CHECK(run(&v, 29.9f, 0, 0, &when) == FFV_EV_NONE && v.state == FFV_DOWNED, "alive at 29.9 s");
    CHECK(run(&v, 0.3f, 0, 0, &when) == FFV_EV_EXPIRED && v.state == FFV_NONE, "expired at 30 s");
    /* a standing friend does not revive: it has to crouch */
    ffv_start(&v, body);
    run(&v, 10.0f, 1, 0, &when);
    CHECK(v.progress == 0.0f && v.state == FFV_DOWNED, "standing in the circle does nothing (%f)", v.progress);
    /* a crouching friend: 5 s, then the body is up, invulnerable 2 s */
    ffv_start(&v, body);
    CHECK(run(&v, 4.9f, 1, 1, &when) == FFV_EV_NONE && v.progress > 0.97f && v.progress < 1.0f, "4.9 s is not enough (%f)", v.progress);
    CHECK(run(&v, 0.3f, 1, 1, &when) == FFV_EV_REVIVED && v.state == FFV_NONE && v.invuln == FFV_INVULN_SECONDS, "revived at 5 s");
    run(&v, 1.0f, 0, 0, &when);
    CHECK(v.invuln > 0.9f && v.invuln < 1.1f, "1 s of invulnerability left after 1 s (%f)", v.invuln);
    run(&v, 1.5f, 0, 0, &when);
    CHECK(v.invuln == 0.0f, "and none after 2.5 s");
    /* the progress decays, it does not reset: 3 s in, 5 s out = 3/5 - 5/10 = 0.1 */
    ffv_start(&v, body);
    run(&v, 3.0f, 1, 1, &when);
    run(&v, 5.0f, 0, 0, &when);
    CHECK(fabsf(v.progress - 0.1f) < 0.02f, "decay (%f)", v.progress);
    run(&v, 20.0f, 0, 0, &when);
    CHECK(v.progress == 0.0f, "never below zero");
    /* the countdown is paused while a friend works (her playtest 2): begun at 24 s a revive makes it; begun at 26 s it makes it too, the clock held at 4 s; with nobody in the circle it runs on */
    ffv_start(&v, body);
    run(&v, 24.0f, 0, 0, &when);
    CHECK(run(&v, 5.2f, 1, 1, &when) == FFV_EV_REVIVED, "begun at 24 s it makes it (progress %f)", v.progress);
    ffv_start(&v, body);
    run(&v, 26.0f, 0, 0, &when);
    run(&v, 2.0f, 1, 1, &when);
    CHECK(fabsf(v.downed_left - 4.0f) < 0.05f && v.progress > 0.35f, "reviving: the countdown is held at 4 s (%f, progress %f)", v.downed_left, v.progress);
    CHECK(run(&v, 3.4f, 1, 1, &when) == FFV_EV_REVIVED, "begun at 26 s it still makes it (progress %f)", v.progress);
    ffv_start(&v, body);
    run(&v, 26.0f, 0, 0, &when);
    run(&v, 1.0f, 1, 1, &when);
    CHECK(run(&v, 4.5f, 0, 0, &when) == FFV_EV_EXPIRED, "the friend leaves: the clock runs on and it ends");
    /* nothing happens to an idle record, bad dt */
    ffv_reset(&v);
    CHECK(ffv_step(&v, DT, 1, 1) == FFV_EV_NONE && v.state == FFV_NONE, "idle");
    ffv_start(&v, body);
    CHECK(ffv_step(&v, 0.0f, 1, 1) == FFV_EV_NONE && ffv_step(&v, -1.0f, 1, 1) == FFV_EV_NONE && v.downed_left == FFV_DOWNED_SECONDS, "dt <= 0 is no time");
    /* the circle: on the ground, z ignored; the edge */
    ffv_start(&v, body);
    const float in[3] = { 3.0f + 1.39f, 4.0f, 50.0f }, out[3] = { 3.0f + 1.41f, 4.0f, 1.0f }, on[3] = { 3, 4, 1 };
    CHECK(ffv_inside(&v, in) && !ffv_inside(&v, out) && ffv_inside(&v, on), "inside the circle: 1.39 yes, 1.41 no, the centre yes (no NaN at zero)");
    /* the geometry: counts, finite, inside the ring and the fill, the lit arc follows the progress, the pulse breathes */
    ffv_geo_t g;
    ffv_start(&v, body);
    for (int step = 0; step < 4; step++) {
        v.progress = 0.25f * (float)step;
        v.clock = 0.0f;
        ffv_build(&v, &g);
        CHECK(g.count == FFV_MAX_TRIS, "triangles %u", g.count);
        unsigned white = 0;
        for (unsigned i = 0; i < g.count; i++) {
            for (int k = 0; k < 3; k++) {
                const float r = sqrtf(g.tri[i].x[k] * g.tri[i].x[k] + g.tri[i].y[k] * g.tri[i].y[k]);
                CHECK(isfinite(g.tri[i].x[k]) && isfinite(g.tri[i].y[k]) && r <= FFV_RING_OUT + 1e-3f, "vertex %u.%d at r %f", i, k, r);
            }
            if (i < 2 * FFV_SEGMENTS && ((g.tri[i].argb[0] >> 8) & 0xff) > 0xd0) white++;
        }
        const unsigned expect = (unsigned)(v.progress * FFV_SEGMENTS + 0.5f) * 2u;
        CHECK(white == expect, "progress %.2f: %u white-hot ring triangles, expected %u", v.progress, white, expect);
    }
    ffv_build(&v, &g);
    const uint32_t a0 = g.tri[2 * FFV_SEGMENTS].argb[0] >> 24;
    v.clock = 1.0f / 6.0f;   /* a quarter of a pulse at 1.5 Hz: the top of the sine */
    ffv_build(&v, &g);
    const uint32_t a1 = g.tri[2 * FFV_SEGMENTS].argb[0] >> 24;
    CHECK(a0 != a1, "the fill pulses (%u vs %u)", a0, a1);
    printf("firefight_revive_test: %s\n", failures ? "FAILED" : "ok");
    return failures != 0;
}
