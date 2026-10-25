/* Host test for src/ff_bullets.h (FIREFIGHT's bigger bullets; tests/test_ff_bullets.py builds and runs it). gcc -std=gnu17 -Wall -Wextra -Werror -Isrc tests/ff_bullets_test.c */
#include <math.h>
#include <stdio.h>
#include "ff_bullets.h"

static int failures;
#define CHECK(c, ...) do { if (!(c)) { failures++; printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

int main(void) {
    /* the plasma bolt (0.028 wu wide), the needle (0.012), the rocket head (0.03) and the tracer-class mortar (0.14) all get wider; the enlarged look is 2 to 3 times the campaign's */
    CHECK(fabsf(ffb_size(0.028f) - 0.07f) < 1e-6f && fabsf(ffb_size(0.012f) - 0.03f) < 1e-6f, "bolt and needle widths (%f %f)", ffb_size(0.028f), ffb_size(0.012f));
    CHECK(FFB_SIZE_K >= 2.0f && FFB_SIZE_K <= 3.0f && FFB_TAIL_K >= 2.0f && FFB_TAIL_K <= 3.0f, "2 to 3 times (the lead's brief)");
    /* the tail: the campaign's min(speed * 0.6, 0.9) wu, twice that in FIREFIGHT */
    CHECK(fabsf(ffb_campaign_tail(1.0f) - 0.6f) < 1e-6f && fabsf(ffb_campaign_tail(3.3333f) - 0.9f) < 1e-6f && ffb_campaign_tail(0.0f) == 0.0f, "campaign tail");
    CHECK(fabsf(ffb_tail_scale(ffb_campaign_tail(3.3333f)) - 1.8f) < 1e-6f, "the tank shell's tail is 1.8 wu in FIREFIGHT");
    /* the core is thinner than the streak, white, and the minimum width is wider than the campaign's 0.6 */
    CHECK(ffb_core_size(0.028f) < ffb_size(0.028f) && ffb_core_size(0.028f) > 0.0f && FFB_CORE_RGB == 0xffffffffu, "the core");
    CHECK(FFB_MIN_PX > 0.6f, "the minimum on-screen width grows");
    /* a tracer: longer, wider and a bit longer lived than the campaign's (1.2 wu, 0.012 wu, 0.07 s) */
    CHECK(FFB_TRACER_SEG == 2.4f && FFB_TRACER_SIZE > 0.012f && FFB_TRACER_LIFE > 0.07f, "tracer numbers");
    /* enemy fire is orange-red, a friend's yellow, both opaque; the colours differ in the green and blue channels */
    const uint32_t enemy = ffb_color(1), friendly = ffb_color(0);
    CHECK(enemy == FFB_ENEMY_RGB && friendly == FFB_FRIEND_RGB && (enemy >> 24) == 0xffu && (friendly >> 24) == 0xffu, "colours");
    CHECK(((enemy >> 8) & 255u) < ((friendly >> 8) & 255u) && (enemy & 255u) < (friendly & 255u) && ((enemy >> 16) & 255u) >= 0xf0u, "an enemy's is redder");
    /* the vertex budget: the core is a 4 vertex quad per streak; with the 24 tracers and 64 projectiles at most 88 cores = 352 vertices, under the 30000 of the frame's list; below
     * FFB_CORE_VERTS left the core is skipped */
    CHECK(FFB_CORE_VERTS > 12 && FFB_CORE_VERTS < 30000 && (24 + 64) * 4 < 30000, "budget");
    printf(failures ? "FAILED (%d)\n" : "ff_bullets_test: ok\n", failures);
    return failures != 0;
}
