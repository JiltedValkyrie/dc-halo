/* src/bullet_tracer.h: the campaign bullet tracer cadence and fade (FEATURE_GAPS #172). Host test, run by tests/test_tracers.py. */
#include <math.h>
#include <stdio.h>
#include "bullet_tracer.h"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } } while (0)

int main(void) {
    unsigned seq = 0;
    int got[12];
    /* the assault rifle: rounds_between_tracers 3, a rate > 0: three plain rounds, then a tracer, every 4th round (OpenCE weapons.c:2582) */
    for (int i = 0; i < 12; i++) got[i] = bullet_tracer_round(&seq, 3u, 15.0f);
    for (int i = 0; i < 12; i++) CHECK(got[i] == ((i + 1) % 4 == 0));
    CHECK(seq == 0);                                      /* reset on each tracer */
    /* the count of tracers over 400 rounds is 100 for N = 3 */
    seq = 0; int n = 0;
    for (int i = 0; i < 400; i++) n += bullet_tracer_round(&seq, 3u, 15.0f);
    CHECK(n == 100);
    /* N = 0: 0 >= 0 in OpenCE, a tracer every round */
    seq = 0; n = 0;
    for (int i = 0; i < 50; i++) n += bullet_tracer_round(&seq, 0u, 15.0f);
    CHECK(n == 50);
    CHECK(seq == 0);
    /* N = 1: every second round */
    seq = 0; CHECK(bullet_tracer_round(&seq, 1u, 15.0f) == 0); CHECK(bullet_tracer_round(&seq, 1u, 15.0f) == 1); CHECK(bullet_tracer_round(&seq, 1u, 15.0f) == 0);
    /* N = 255: one in 256 */
    seq = 0; n = 0;
    for (int i = 0; i < 512; i++) n += bullet_tracer_round(&seq, 255u, 15.0f);
    CHECK(n == 2);
    /* a zero rate: a tracer, and the counter is not touched (OpenCE's short-circuit) */
    seq = 7; CHECK(bullet_tracer_round(&seq, 3u, 0.0f) == 1); CHECK(seq == 7);
    /* the counter carries across a burst break: the next round after a tracer starts a new gap */
    seq = 0; CHECK(bullet_tracer_round(&seq, 3u, 15.0f) == 0);
    seq = 0; for (int i = 0; i < 3; i++) bullet_tracer_round(&seq, 3u, 15.0f);
    CHECK(bullet_tracer_round(&seq, 3u, 15.0f) == 1);
    /* the fade: BT_BRIGHTNESS at birth, half at half life, 0 at the life and past it, 0 for a dead life */
    CHECK(fabsf(bullet_tracer_scale(0.0f, BT_LIFE_S) - BT_BRIGHTNESS) < 1e-6f);
    CHECK(fabsf(bullet_tracer_scale(BT_LIFE_S * 0.5f, BT_LIFE_S) - BT_BRIGHTNESS * 0.5f) < 1e-6f);
    CHECK(bullet_tracer_scale(BT_LIFE_S, BT_LIFE_S) == 0.0f);
    CHECK(bullet_tracer_scale(BT_LIFE_S + 0.1f, BT_LIFE_S) == 0.0f);
    CHECK(bullet_tracer_scale(0.1f, 0.0f) == 0.0f);
    CHECK(BT_BRIGHTNESS > 0.0f && BT_BRIGHTNESS < 1.0f);   /* faint: never full */
    /* v2 (Gouache): the muzzle end withdraws to the hit over the life */
    CHECK(bullet_tracer_retreat(0.0f, BT_LIFE_S) == 0.0f);
    CHECK(fabsf(bullet_tracer_retreat(BT_LIFE_S * 0.5f, BT_LIFE_S) - 0.5f) < 1e-6f);
    CHECK(bullet_tracer_retreat(BT_LIFE_S, BT_LIFE_S) == 1.0f);
    CHECK(BT_LIFE_S == 0.35f && BT_RGB == 0xfffff2dcu);   /* Gouache v2 2026-11-08 */
    CHECK(BT_BRIGHTNESS == 0.65f && BT_SIZE_WU == 0.016f && BT_MIN_PX == 0.8f);   /* #193 Gouache B (her b9: a little more visible) */
    for (float a = 0.0f; a < BT_LIFE_S; a += 0.01f) {
        float s = bullet_tracer_scale(a, BT_LIFE_S);
        CHECK(s >= 0.0f && s <= BT_BRIGHTNESS);
    }
    if (fails) return 1;
    printf("bullet_tracer ok\n");
    return 0;
}
