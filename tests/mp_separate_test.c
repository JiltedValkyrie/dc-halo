/* tests/mp_separate_test.c (issue #18): src/mp_separate.h, match bots keep apart from each other and from the human. Run by tests/test_mp_engine.py MpSeparate.
 * A wall stopping the push is level.c's own probe (bip_probe, as firefight_separate); checked by a source rule in the python wrapper, here the pure math. */
#include <stdio.h>
#include <math.h>
#include <time.h>
#include "mp_separate.h"

static int failures;
#define CHECK(c) do { if (!(c)) { failures++; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)

static mp_sep_body_t body(float x, float y, float z, int fixed) {
    mp_sep_body_t b = { { x, y, z }, 0.4f, 1, (uint8_t)fixed };
    return b;
}

int main(void) {
    float push[MP_SEP_MAX][2];

    /* two bots on one point: both move, opposite ways, at most one step each; run the frames and they end apart */
    mp_sep_body_t two[2] = { body(5, 5, 0, 0), body(5, 5, 0, 0) };
    mp_separate_push(two, 2, push);
    CHECK(fabsf(push[0][0] + push[1][0]) < 1.0e-6f && fabsf(push[0][1] + push[1][1]) < 1.0e-6f);
    CHECK(push[0][0] * push[0][0] + push[0][1] * push[0][1] > 0.0f);
    int frames = 0;
    for (; frames < 200; frames++) {
        mp_separate_push(two, 2, push);
        const float l = sqrtf(push[0][0] * push[0][0] + push[0][1] * push[0][1]);
        CHECK(l <= MP_SEP_STEP + 1.0e-6f);
        if (l == 0.0f) break;
        for (int i = 0; i < 2; i++) { two[i].pos[0] += push[i][0]; two[i].pos[1] += push[i][1]; }
    }
    const float dx = two[0].pos[0] - two[1].pos[0], dy = two[0].pos[1] - two[1].pos[1];
    CHECK(frames < 200 && sqrtf(dx * dx + dy * dy) >= 0.8f - 1.0e-4f);   /* the two radii apart, and it settled */

    /* the human is never moved; the bot takes the whole overlap (capped), away from him */
    mp_sep_body_t hb[2] = { body(0, 0, 0, 1), body(0.2f, 0, 0, 0) };
    mp_separate_push(hb, 2, push);
    CHECK(push[0][0] == 0.0f && push[0][1] == 0.0f);
    CHECK(fabsf(push[1][0] - MP_SEP_STEP) < 1.0e-6f && push[1][1] == 0.0f);   /* overlap 0.6 > step: the step, +x */
    hb[1] = body(0.75f, 0, 0, 0);
    mp_separate_push(hb, 2, push);
    CHECK(fabsf(push[1][0] - 0.05f) < 1.0e-6f);                                /* overlap 0.05: exactly it, no overshoot */
    hb[1] = body(0.79f, 0, 0, 0);
    mp_separate_push(hb, 2, push);
    CHECK(push[1][0] > 0.0f && push[1][0] < 0.011f);                            /* overlap 0.01: that much */
    hb[1] = body(0.8f, 0, 0, 0);
    mp_separate_push(hb, 2, push);
    CHECK(push[1][0] == 0.0f);                                                  /* touching: nothing */

    /* two fixed bodies: nothing; a body on another floor, a dead one: nothing */
    mp_sep_body_t ff[2] = { body(0, 0, 0, 1), body(0.1f, 0, 0, 1) };
    mp_separate_push(ff, 2, push);
    CHECK(push[0][0] == 0.0f && push[1][0] == 0.0f);
    mp_sep_body_t fl[2] = { body(0, 0, 0, 0), body(0.1f, 0, 1.5f, 0) };
    mp_separate_push(fl, 2, push);
    CHECK(push[0][0] == 0.0f && push[1][0] == 0.0f && push[0][1] == 0.0f);
    fl[1] = body(0.1f, 0, 0.5f, 0);
    fl[1].live = 0;
    mp_separate_push(fl, 2, push);
    CHECK(push[0][0] == 0.0f && push[1][0] == 0.0f);

    /* a heap of 8 bots on one spot plus the human beside: each push stays within one step, the human's is 0 */
    mp_sep_body_t heap[9];
    heap[0] = body(0.3f, 0, 0, 1);
    for (int i = 1; i < 9; i++) heap[i] = body(0, 0, 0, 0);
    mp_separate_push(heap, 9, push);
    CHECK(push[0][0] == 0.0f && push[0][1] == 0.0f);
    for (int i = 1; i < 9; i++) CHECK(sqrtf(push[i][0] * push[i][0] + push[i][1] * push[i][1]) <= MP_SEP_STEP + 1.0e-6f);

    /* cost: the human and 7 bots in one spread-out knot, per frame, host (the SH-4 number is the kos-cc size, the pair count is the same) */
    mp_sep_body_t m[8];
    m[0] = body(0, 0, 0, 1);
    for (int i = 1; i < 8; i++) m[i] = body(0.1f * (float)i, 0.05f * (float)i, 0, 0);
    const int reps = 200000;
    const clock_t t0 = clock();
    float sink = 0.0f;
    for (int r = 0; r < reps; r++) { m[1].pos[0] = 0.1f + (float)(r & 3) * 0.01f; mp_separate_push(m, 8, push); sink += push[3][0]; }
    const double us = (double)(clock() - t0) * 1.0e6 / CLOCKS_PER_SEC / reps;
    printf("mp_separate: 7 bots + human, %.3f us a frame on the host (sink %g)\n", us, (double)sink);

    printf("mp_separate: %d failures\n", failures);
    return failures != 0;
}
