/* gcc -std=gnu17 -O2 -Wall -Wextra -Werror -Isrc -Ithird_party/sh4zam/include tests/sun_glow_test.c src/sun_glow.c -lm -o build/sun_glow_test */
#include "sun_glow.h"
#include <stdio.h>
#include <math.h>

static int near(float a, float b) { return fabsf(a - b) < 1e-4f; }

int main(void) {
    float d[3];
    if (sun_glow_has(5, 0) || sun_glow_has(6, 0) || sun_glow_has(8, 1) || sun_glow_direction(1, -1, d))
        return 1;
    if (!sun_glow_direction(1, 0, d))
        return 2;
    if (!near(d[0], -0.6679569f) || !near(d[1], -0.6013759f) || !near(d[2], 0.4383841f))
        return 3;
    float len = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    if (!near(len, 1.0f))
        return 4;
    if (sun_glow_strength(1.0f, 1.1f) < 0.99f)
        return 5;
    if (sun_glow_strength(cosf(SUN_GLOW_CUTOFF), 1.0f) != 0.0f)
        return 6;
    if (sun_glow_strength(1.0f, 0.4f) < 0.39f || sun_glow_strength(1.0f, 0.4f) > 0.41f)
        return 7;
    if (sun_glow_strength(-1.0f, 1.0f) != 0.0f)
        return 8;

    /* Look straight at the a10 exterior sun. Right and up only place the card. */
    float aim[3];
    if (!sun_glow_direction(0, 1, aim))
        return 9;
    float right[3] = { 0, 1, 0 }, up[3] = { 0, 0, 1 }, fwd[3] = { aim[0], aim[1], aim[2] };
    float corner[4][5], rgb[3], alpha;
    if (!sun_glow_eval(0, 1, right, up, fwd, corner, rgb, &alpha))
        return 9;
    if (!(alpha > 0.5f) || !near(rgb[0], 0.984f))
        return 10;
    if (!near(corner[0][2], corner[3][2]) || !(corner[0][2] > 0.9f))
        return 11;
    if (!near(corner[1][0] - corner[0][0], 2.0f * SUN_GLOW_HALF))
        return 12;
    if (!near(corner[0][3], 0.0f) || !near(corner[1][3], 1.0f) || !near(corner[2][4], 1.0f))
        return 13;

    /* Same camera, a30 dusk sun is not in front of +X: outside the 20 degree cutoff. */
    if (sun_glow_eval(1, 0, right, up, fwd, corner, rgb, &alpha))
        return 14;
    /* Look along the a30 sun. */
    float f2[3] = { d[0], d[1], d[2] };
    float r2[3] = { 0, 1, 0 }, u2[3] = { 0, 0, 1 };
    /* Rebuild a right axis roughly perpendicular so the card still has width. The test only checks that it draws. */
    if (!sun_glow_eval(1, 0, r2, u2, f2, corner, rgb, &alpha) || !(alpha > 0.9f))
        return 15;

    unsigned short tex[8 * 8];
    sun_glow_texture(tex, 8);
    if ((tex[3 * 8 + 3] >> 12) < 14)
        return 16;
    if ((tex[0] >> 12) != 0 || (tex[7] & 0x0fff) != 0x0fff)
        return 17;
    printf("sun_glow_test: ok\n");
    return 0;
}
