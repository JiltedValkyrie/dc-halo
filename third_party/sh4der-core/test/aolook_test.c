/* SH4DER-PVR: the AO look test (sh4der_aolook.h)

   test/aolook_test.c
   Copyright (c) 2026 Jilted Valkyrie. See ../LICENSE.

   Host check: every look keeps 0 at 0 and 1 at 1, never goes above the plain share, is non-decreasing, PLAIN is the identity,
   STRONG is the square, DEEP the fourth power; out-of-range and not-a-number shares are held in 0 .. 1; an unknown look is plain.
*/
#include <math.h>
#include <stdio.h>
#include "../include/sh4der_aolook.h"

static int fails;
#define CHECK(c) do { if (!(c)) { fails++; fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

int main(void) {
    unsigned l, i;

    for (l = 0; l < SH4DER_AOLOOK_N; l++) {
        float last = 0.0f;

        CHECK(sh4der_aolook_share(l, 0.0f) == 0.0f && sh4der_aolook_share(l, 1.0f) == 1.0f);
        for (i = 0; i <= 255u; i++) {
            const float a = (float)i / 255.0f, v = sh4der_aolook_share(l, a);

            CHECK(v <= a + 1e-6f && v >= last);
            last = v;
        }
        CHECK(sh4der_aolook_share(l, -3.0f) == 0.0f && sh4der_aolook_share(l, 7.0f) == 1.0f && sh4der_aolook_share(l, NAN) == 0.0f);
        CHECK(sh4der_aolook_name(l)[0] != 0);
    }
    CHECK(sh4der_aolook_share(SH4DER_AOLOOK_PLAIN, 0.3f) == 0.3f);
    CHECK(fabsf(sh4der_aolook_share(SH4DER_AOLOOK_STRONG, 0.5f) - 0.25f) < 1e-6f);
    CHECK(fabsf(sh4der_aolook_share(SH4DER_AOLOOK_DEEP, 0.5f) - 0.0625f) < 1e-6f);
    CHECK(sh4der_aolook_share(9u, 0.4f) == 0.4f);
    printf(fails ? "aolook_test: %d FAILED\n" : "aolook_test: ok\n", fails);
    return fails != 0;
}
