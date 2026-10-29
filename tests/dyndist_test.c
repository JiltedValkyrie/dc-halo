/* tests/dyndist_test: the DYNAMIC DRAW DISTANCE controller (src/dyndist.h): steps, dead band, floor, ceiling, monotonic lerp, back-off. */
#include <stdio.h>
#include <stdlib.h>
#include "dyndist.h"

#define CHECK(c, msg) do { if (!(c)) { printf("dyndist_test: FAIL %s (line %d)\n", msg, __LINE__); exit(1); } } while (0)
#define DT (1.0f / 30.0f)

static void run(dyndist_t *d, float ms, float seconds) { for (float t = 0; t < seconds; t += DT) dyndist_update(d, ms, DT); }

int main(void) {
    dyndist_t d;
    dyndist_reset(&d);
    CHECK(d.pct == 90.0f && d.target == 90.0f, "starts at 90%");

    run(&d, 31.0f, 20.0f);   /* dead band: 29-33 ms never moves */
    CHECK(d.pct == 90.0f && d.target == 90.0f, "dead band holds");

    float t_slow = 0;   /* over 33 ms: one step down after about half a second, lerped */
    while (d.target == 90.0f && t_slow < 3.0f) { dyndist_update(&d, 40.0f, DT); t_slow += DT; }
    CHECK(d.target == 85.0f && t_slow < 1.5f, "slow -> 85 quickly");
    float prev = d.pct;
    int walking = 0;
    for (float t = 0; t < 2.0f; t += DT) {
        dyndist_update(&d, 31.0f, DT);
        CHECK(d.pct <= prev && d.pct >= 85.0f, "lerp monotonic, no undershoot");
        if (d.pct != prev && d.pct != 85.0f) walking++;
        prev = d.pct;
    }
    CHECK(walking >= 10 && d.pct == 85.0f, "lerp takes about 0.75 s, ends exactly at the target");

    run(&d, 25.0f, 3.0f);   /* up needs a long fast stretch, and after a step down twice as long (8 s) */
    CHECK(d.target == 85.0f, "no quick step up after a step down");
    run(&d, 25.0f, 8.0f);
    CHECK(d.target == 90.0f, "step up after the long fast stretch");

    dyndist_reset(&d);   /* never above the slider */
    run(&d, 10.0f, 200.0f);
    CHECK(d.target == 100.0f && d.pct == 100.0f, "ceiling 100%");
    run(&d, 10.0f, 50.0f);
    CHECK(d.pct == 100.0f, "never above 100%");

    dyndist_reset(&d);   /* floor */
    run(&d, 60.0f, 60.0f);
    CHECK(d.target == DYN_FLOOR_PCT && d.pct == DYN_FLOOR_PCT, "floor");
    run(&d, 60.0f, 20.0f);
    CHECK(d.pct == DYN_FLOOR_PCT, "never below the floor");

    dyndist_reset(&d);   /* alternating slow / fast frames around the band does not move it */
    for (int i = 0; i < 900; i++) dyndist_update(&d, i & 1 ? 36.0f : 26.0f, DT);
    CHECK(d.target == 90.0f, "a mean in the band does not oscillate");

    dyndist_reset(&d);   /* one hitch frame is ignored (clamped dt, smoothed ms) */
    run(&d, 31.0f, 2.0f);
    dyndist_update(&d, 200.0f, 0.2f);
    CHECK(d.target == 90.0f, "a single hitch does not step");

    dyndist_reset(&d);   /* a long frame counts as at most DYN_MAX_DT */
    dyndist_update(&d, 31.0f, 5.0f);
    CHECK(d.slow_s == 0.0f && d.pct == 90.0f, "long dt clamped");

    printf("dyndist_test: ok\n");
    return 0;
}
