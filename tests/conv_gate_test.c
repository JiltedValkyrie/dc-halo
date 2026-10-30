/* src/conv_gate.h: the conversation gates' decisions with a simulated player far, near and blocked, and the property that no hold outlives its limits. */
#include <stdio.h>
#include "conv_gate.h"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } } while (0)

/* one participant running to the player from `start` wu at 0.1 wu a tick (a walking marine), the player standing; visible_below: the distance under which it sees the player (blocked: 0) */
static int run(float start, float run_to, float visible_below, int *ticks_out) {
    float d = start;
    uint16_t ticks = 0;
    for (int t = 0; t < 2000; t++) {
        const int visible = d < visible_below;
        const int s = conv_run_step(1, 0, conv_in_range(d, run_to, visible), &ticks);
        if (s != CONV_RUNNING) { *ticks_out = t; return s; }
        d -= 0.1f;
        if (d < 0.0f) d = 0.0f;
    }
    *ticks_out = 2000;
    return CONV_RUNNING;
}

int main(void) {
    int t;
    /* begin hold: far holds, near does not, no participant does not, 45 s ends it */
    CHECK(conv_begin_hold(1, 15.0f, 2, 40.0f, 0, 0));
    CHECK(!conv_begin_hold(1, 15.0f, 2, 12.0f, 0, 0));
    CHECK(!conv_begin_hold(1, 15.0f, 0, 40.0f, 0, 0));
    CHECK(!conv_begin_hold(0, 15.0f, 2, 40.0f, 0, 0));      /* no keep-trying flag: begins at once */
    CHECK(!conv_begin_hold(1, 0.0f, 2, 40.0f, 0, 0));       /* no trigger distance */
    CHECK(!conv_begin_hold(1, 15.0f, 2, 40.0f, 0, 1));      /* the player is dead */
    CHECK(conv_begin_hold(1, 15.0f, 2, 40.0f, CONV_BEGIN_TICKS - 1, 0));
    CHECK(!conv_begin_hold(1, 15.0f, 2, 40.0f, CONV_BEGIN_TICKS, 0));   /* never longer than 45 s */

    /* near: in range at once; far but in sight: arrives; blocked or too far: fails after 12 s, never runs for ever */
    CHECK(run(0.5f, 4.0f, 100.0f, &t) == CONV_IN_RANGE && t == 0);
    CHECK(run(30.0f, 4.0f, 100.0f, &t) == CONV_IN_RANGE && t > 200 && t < CONV_RUN_TICKS);   /* walks 26 wu */
    CHECK(run(30.0f, 4.0f, 0.0f, &t) == CONV_IN_RANGE && t < CONV_RUN_TICKS);   /* the last 0.7 wu need no sight */
    CHECK(run(500.0f, 4.0f, 100.0f, &t) == CONV_FAILED && t == CONV_RUN_TICKS);   /* too far to get there in 12 s */
    {   /* a wall between: the unit stands at 3 wu, closer than the run distance, never seeing the player */
        uint16_t ticks = 0;
        int s = CONV_RUNNING, n = 0;
        while (s == CONV_RUNNING && n < 5000) { s = conv_run_step(1, 0, conv_in_range(3.0f, 4.0f, 0), &ticks); n++; }
        CHECK(s == CONV_FAILED && n <= CONV_RUN_TICKS + 1);
    }
    { uint16_t ticks = 0; CHECK(conv_run_step(0, 0, 0, &ticks) == CONV_FAILED); }   /* the unit died */
    { uint16_t ticks = 0; CHECK(conv_run_step(1, 1, 1, &ticks) == CONV_FAILED); }   /* the player died */

    /* the line hold */
    {
        const uint8_t st[3] = { CONV_IN_RANGE, CONV_RUNNING, CONV_FAILED }, who[3] = { 0, 1, 2 };
        CHECK(conv_line_hold(2, 0, 3, st, who));       /* everyone: participant 1 is still running */
        CHECK(!conv_line_hold(1, 0, 3, st, who));      /* the speaker 0 is in range */
        CHECK(conv_line_hold(1, 1, 3, st, who));       /* the speaker 1 runs */
        CHECK(!conv_line_hold(1, 2, 3, st, who));      /* the speaker 2 failed: speaks */
    }
    {
        const uint8_t st[2] = { CONV_IN_RANGE, CONV_FAILED }, who[2] = { 0, 1 };
        CHECK(!conv_line_hold(2, 0, 2, st, who));
    }

    /* never hang: whatever the distance, a run is over inside 12 s */
    for (float start = 0.0f; start < 400.0f; start += 7.5f) {
        int n;
        const int s = run(start, 4.0f, 0.0f, &n);
        CHECK(s != CONV_RUNNING && n <= CONV_RUN_TICKS);
    }
    if (fails) return 1;
    printf("conv_gate ok\n");
    return 0;
}
