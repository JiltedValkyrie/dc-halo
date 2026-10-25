/* Host test of src/grenade_throw.h: the player's grenade throw on OpenCE's schedule (units.c). gcc -std=c11 -Wall -Wextra -Werror -I src tests/grenade_throw_test.c */
#include <stdio.h>
#include "grenade_throw.h"

static int failures;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)

int main(void) {
    gthrow_t t = { 0 };
    const uint32_t press = 1000;
    CHECK(gthrow_begin(&t, press) && gthrow_busy(&t));
    CHECK(!gthrow_begin(&t, press + 1));   /* one at a time: a held or pressed button does not start another */
    CHECK(gthrow_release_tick(&t) == press + GTHROW_KEY_FRAME - 1u);   /* the key frame K on tick T + K - 1 */
    int released_at = -1;
    for (uint32_t tick = press; tick < press + 40; tick++) {
        const int ev = gthrow_step(&t, tick);
        if (tick == press + 1) CHECK(t.state == GTHROW_WIND_UP);
        if (tick == press + GTHROW_HAND_FRAME && ev == GTHROW_EV_NONE) CHECK(t.state == GTHROW_IN_HAND);   /* frame 2: in the hand */
        if (ev == GTHROW_EV_RELEASE) { CHECK(released_at < 0); released_at = (int)(tick - press); }
    }
    CHECK(released_at == (int)GTHROW_KEY_FRAME - 1 && !gthrow_busy(&t));   /* once, at the key frame */
    CHECK(GTHROW_KEY_FRAME == 8u && (GTHROW_KEY_FRAME - 1u) * 1000u / 30u == 233u);   /* 0.23 s after the press (the clip's 8th frame at 30 Hz) */
    /* a long frame that skips the key frame still releases once */
    gthrow_begin(&t, 50);
    CHECK(gthrow_step(&t, 50) == GTHROW_EV_NONE && gthrow_step(&t, 60) == GTHROW_EV_RELEASE && gthrow_step(&t, 61) == GTHROW_EV_NONE);
    /* left early: before the hand nothing is thrown; in the hand at in-hand ticks / (K + 1) */
    gthrow_begin(&t, 200);
    gthrow_step(&t, 201);
    CHECK(gthrow_interrupt(&t, 201) < 0.0f && !gthrow_busy(&t));
    gthrow_begin(&t, 300);
    gthrow_step(&t, 302);
    const float p = gthrow_interrupt(&t, 305);
    CHECK(p > 3.0f / 9.0f - 1e-5f && p < 3.0f / 9.0f + 1e-5f && !gthrow_busy(&t));
    CHECK(gthrow_interrupt(&t, 400) < 0.0f);   /* nothing under way */
    printf(failures ? "grenade_throw_test: %d FAILED\n" : "grenade_throw_test: ok\n", failures);
    return failures != 0;
}
