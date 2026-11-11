/* #266 aim_look_square on the host: OpenCE's two look steps (input_abstraction.c:543-554 stick square stretch, player_control.c:1147-1172 look_scale). */
#include <math.h>
#include <stdio.h>
#include "aim.h"

static int fails;
#define NEAR(a, b) (fabsf((a) - (b)) < 1e-3f)
static float blend = 1.0f;   /* #266 b3: the checks below are OpenCE's two steps in full (k 1) unless a block sets it */
static void check(float y, float p, int stick, float ey, float ep) {
    float v[2] = { y, p };
    aim_look_square(v, stick, blend);
    if (!NEAR(v[0], ey) || !NEAR(v[1], ep)) { printf("FAIL (%g, %g) stick %d k %g: (%g, %g) want (%g, %g)\n", y, p, stick, blend, v[0], v[1], ey, ep); fails++; }
}

int main(void) {
    check(1.0f, 0.0f, 1, 1.0f, 0.0f);            /* a pure push is unchanged */
    check(0.0f, -0.6f, 1, 0.0f, -0.6f);
    check(0.5f, 0.0f, 0, 0.5f, 0.0f);
    check(0.7071f, 0.7071f, 1, 1.0f, 1.0f);       /* a full stick diagonal turns at (1, 1) as on CE */
    check(-0.7071f, 0.7071f, 1, -1.0f, 1.0f);
    check(1.0f, 1.0f, 0, 1.0f, 1.0f);             /* keys / D-pad diagonal: look_scale only, already the square */
    check(0.5f, 0.5f, 0, 0.7071f, 0.7071f);       /* look_scale alone on a half diagonal: x sqrt 2 */
    check(0.8f, 0.05f, 1, 0.8016f, 0.0501f);      /* one axis under 0.1: no look_scale, only the square stretch (length / max) */
    blend = 0.0f;                                  /* #266 b3 k 0: the port before #266, the input untouched */
    check(0.7071f, 0.7071f, 1, 0.7071f, 0.7071f);
    check(0.5f, 0.5f, 0, 0.5f, 0.5f);
    blend = AIM_LOOK_DIAG_K;                       /* the shipped 50 %: a full stick diagonal halfway, 0.854 an axis */
    check(0.7071f, 0.7071f, 1, 0.8536f, 0.8536f);
    check(-0.7071f, -0.7071f, 1, -0.8536f, -0.8536f);
    check(1.0f, 0.0f, 1, 1.0f, 0.0f);             /* a pure push is unchanged at any k */
    check(0.0f, 0.4f, 1, 0.0f, 0.4f);
    if (fails) return 1;
    printf("look_square_test: ok\n");
    return 0;
}
