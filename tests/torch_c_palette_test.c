/* F-TORCH-C: the inverted map read through the one palette P equals the retired second palette Q (src/torch_c_palette.h; Lead's ruling 2026-11-30, Option A). Host test, no hardware.
 * The PVR looks the palette up before it filters, so a bilinear sample is the weighted mean of the looked-up colours of the four texels: Q(k) of the texels and P(255 - k) of the inverted texels. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include "../src/torch_c_palette.h"

static int failures;
#define CHECK(c) do { if (!(c)) { printf("FAIL %d: %s\n", __LINE__, #c); failures++; } } while (0)

int main(void) {
    /* every entry: the negative half through the inverted byte is the old Q entry, bit for bit */
    for (unsigned k = 0; k < 256u; k++) CHECK(torch_c_pal_q(k) == torch_c_pal_p(255u - k));
    /* the old float ramps (level.c before this change) round to the same bytes as the integer ones */
    for (unsigned q = 0; q < 256u; q++) {
        const float x = (float)q * (2.0f / 255.0f);
        const float sp = x - 1.0f < 0.0f ? 0.0f : x - 1.0f > 1.0f ? 1.0f : x - 1.0f, sq = 1.0f - x < 0.0f ? 0.0f : 1.0f - x > 1.0f ? 1.0f : 1.0f - x;
        CHECK(torch_c_pal_p(q) == (0xff000000u | (unsigned)(sp * 255.0f + 0.5f) * 0x010101u));
        CHECK(torch_c_pal_q(q) == (0xff000000u | (unsigned)(sq * 255.0f + 0.5f) * 0x010101u));
    }
    /* the inverted byte of the bake (255 - k) and a bilinear sample over random texel pairs and weights (8 bit fixed point): the same colour */
    srand(7);
    for (unsigned n = 0; n < 200000u; n++) {
        const unsigned k0 = (unsigned)rand() & 255u, k1 = (unsigned)rand() & 255u, w = (unsigned)rand() & 255u;
        const unsigned gq0 = torch_c_pal_q(k0) & 255u, gq1 = torch_c_pal_q(k1) & 255u;
        const unsigned gi0 = torch_c_pal_p(255u - k0) & 255u, gi1 = torch_c_pal_p(255u - k1) & 255u;
        CHECK(((gq0 * (256u - w) + gq1 * w) >> 8) == ((gi0 * (256u - w) + gi1 * w) >> 8));
    }
    /* a square is never negative: its byte is 0.5 + 0.5 v / m >= 0.5, so k >= 127 and Q is 0 there but for the byte 127 (the unused half) */
    CHECK(torch_c_pal_q(128u) == 0xff000000u && torch_c_pal_p(127u) == 0xff000000u);
    printf("torch_c_palette: %d failures\n", failures);
    return failures ? 1 : 0;
}
