/* src/contrail_tail.h: the campaign contrail streak lengths (FEATURE_GAPS F6 TRAILS A and B). */
#include <math.h>
#include <stdio.h>
#include "contrail_tail.h"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } } while (0)

int main(void) {
    CHECK(contrail_tail_wu(0.0f, CT_BOLT_TICKS, CT_BOLT_MAX_WU) == CT_FLOOR_WU);                 /* still: the old streak */
    CHECK(contrail_tail_wu(0.05f, CT_BOLT_TICKS, CT_BOLT_MAX_WU) == CT_FLOOR_WU);                /* 0.5 wu: under the floor */
    CHECK(fabsf(contrail_tail_wu(0.4f, CT_BOLT_TICKS, CT_BOLT_MAX_WU) - 4.0f) < 1e-5f);          /* speed x ticks */
    CHECK(contrail_tail_wu(5.0f, CT_BOLT_TICKS, CT_BOLT_MAX_WU) == CT_BOLT_MAX_WU);              /* capped */
    CHECK(fabsf(contrail_tail_wu(3.33f, CT_SHELL_TICKS, CT_SHELL_MAX_WU) - 49.95f) > 1.0f);      /* the Scorpion shell (100 wu/s) is capped... */
    CHECK(contrail_tail_wu(3.33f, CT_SHELL_TICKS, CT_SHELL_MAX_WU) == CT_SHELL_MAX_WU);          /* ... at 30 wu */
    CHECK(contrail_tail_wu(1.0f, CT_SHELL_TICKS, CT_SHELL_MAX_WU) == 15.0f);
    for (float s = 0.0f; s < 20.0f; s += 0.1f) {
        float t = contrail_tail_wu(s, CT_BOLT_TICKS, CT_BOLT_MAX_WU);
        CHECK(t >= CT_FLOOR_WU && t <= CT_BOLT_MAX_WU);
    }
    if (fails) return 1;
    printf("contrail_tail ok\n");
    return 0;
}
