/* src/actor_tint.h on the host (tests/test_actor_tint.py runs it): the Jackal shield's tint row as the b30 weapons.bin v8 carries it, and the
 * function's other modes. OpenCE: objects.c:5154-5289, periodic_functions.c:356-400, rasterizer_xbox_transparent_geometry.c:2328-2378. */
#include "actor_tint.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static int failures;
#define CHECK(c, ...) do { if (!(c)) { failures++; printf("FAIL %s:%d ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)
#define NEAR(a, b) (fabsf((a) - (b)) < 2e-3f)

static wpn_tint_t jackal(void) {
    wpn_tint_t t;
    memset(&t, 0, sizeof(t));
    t.shader = 6; t.source = 2; t.input = WPN_TINT_IN_SHIELD_DAMAGE; t.map = 2; t.bounds = WPN_TINT_BOUNDS_NORMALIZE;
    const float lower[4] = { 0, 1, 1, 1 }, upper[4] = { 1, 1, 1, 1 }, color1[4] = { 0, 1, 0, 0 };
    memcpy(t.lower, lower, sizeof(lower)); memcpy(t.upper, upper, sizeof(upper)); memcpy(t.color1, color1, sizeof(color1));
    t.fn_lower = 0.5f; t.fn_upper = 1.0f;
    return t;
}

int main(void) {
    const wpn_tint_t t = jackal();
    const uint8_t minor[3] = { 33, 54, 255 }, major[3] = { 255, 173, 26 };
    float rgb[3];
    /* no recent shield damage: A out = 0 (very early 0 -> 0, under the lower bound 0.5 -> 0.5, normalised -> 0): the change colour */
    actor_tint_colour(&t, minor, 0.0f, rgb);
    CHECK(NEAR(rgb[0], 33 / 255.0f) && NEAR(rgb[1], 54 / 255.0f) && NEAR(rgb[2], 1.0f), "minor at rest: blue (%g %g %g)", rgb[0], rgb[1], rgb[2]);
    actor_tint_colour(&t, major, 0.0f, rgb);
    CHECK(NEAR(rgb[0], 1.0f) && NEAR(rgb[1], 173 / 255.0f) && NEAR(rgb[2], 26 / 255.0f), "major at rest: gold");
    /* the hit: damage 1 -> A out 1: color1, red */
    actor_tint_colour(&t, minor, 1.0f, rgb);
    CHECK(NEAR(rgb[0], 1.0f) && NEAR(rgb[1], 0.0f) && NEAR(rgb[2], 0.0f), "just hit: red (%g %g %g)", rgb[0], rgb[1], rgb[2]);
    /* damage 0.3164 -> 0.3164^0.25 = 0.75 -> (0.75 - 0.5) / 0.5 = 0.5: half way */
    CHECK(NEAR(actor_tint_function(&t, 0.31640625f), 0.5f), "half way (%g)", actor_tint_function(&t, 0.31640625f));
    actor_tint_colour(&t, minor, 0.31640625f, rgb);
    CHECK(NEAR(rgb[0], 0.5f * 33 / 255.0f + 0.5f) && NEAR(rgb[2], 0.5f), "half way: (1 - a) x blue + a x red");
    /* the flash ends where the damage falls to 0.0625 (0.5 after very early): 56 ticks of the 60 at 1/60 a tick */
    CHECK(actor_tint_function(&t, 0.0626f) > 0.0f && actor_tint_function(&t, 0.0624f) == 0.0f, "the flash ends at damage 1/16");
    CHECK(actor_tint_function(&t, -1.0f) == 0.0f && NEAR(actor_tint_function(&t, 2.0f), 1.0f), "inputs are clamped to 0..1");
    /* the other modes */
    wpn_tint_t u = t;
    u.input = WPN_TINT_IN_CONSTANT;
    CHECK(actor_tint_function(&u, 0.0f) == 1.0f, "no function: the stage's own 'one'");
    u = t; u.map = 0; u.bounds = WPN_TINT_BOUNDS_CLIP;
    CHECK(NEAR(actor_tint_function(&u, 0.7f), 0.7f) && actor_tint_function(&u, 0.2f) == 0.5f, "clip: the lower bound below it");
    u.bounds = WPN_TINT_BOUNDS_FIT;
    CHECK(NEAR(actor_tint_function(&u, 0.5f), 0.75f), "scale to fit: 0.5 -> 0.75 in 0.5..1");
    u.bounds = WPN_TINT_BOUNDS_CLIP; u.fn_lower = 0.0f; u.fn_scale = 0.5f;
    CHECK(NEAR(actor_tint_function(&u, 0.8f), 0.4f), "scale by");
    u.fn_scale = 0.0f;
    const float x = 0.36f, want[6] = { 0.36f, 0.6f, 0.7745967f, 0.1296f, 0.01679616f, 0.2871103f };   /* cosine: (1 - cos 64.8 deg) / 2 */
    for (unsigned k = 0; k < 6; k++) {
        u.map = (uint8_t)k;
        CHECK(NEAR(actor_tint_function(&u, x), want[k]), "transition %u (%g, want %g)", k, actor_tint_function(&u, x), want[k]);
    }
    printf(failures ? "FAILED %d\n" : "actor_tint ok\n", failures);
    return failures != 0;
}
