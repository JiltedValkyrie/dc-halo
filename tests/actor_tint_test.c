/* src/actor_tint.h on the host (tests/test_actor_tint.py runs it): the Jackal shield's tint row as the b30 weapons.bin v8 carries it, and the
 * function's other modes. OpenCE: objects.c:5456-5507, periodic_functions.c:360-404, rasterizer_xbox_transparent_geometry.c:2328-2384. */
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
    /* ---- change colours, step 1 (v9 palettes): OpenCE objects.c:3121-3175 / actors.c:2415-2437 ---- */
    float c[3];
    actor_change_colour(NULL, 0, 7, 0, c);
    CHECK(c[0] == 1.0f && c[1] == 1.0f && c[2] == 1.0f, "no rows: white (objects.c:1277)");
    const wpn_palette_t one = { 65535, { 33, 54, 255 }, { 33, 54, 255 } };
    actor_change_colour(&one, 1, 12345, 2, c);
    CHECK(NEAR(c[0], 33 / 255.0f) && NEAR(c[1], 54 / 255.0f) && NEAR(c[2], 1.0f), "equal bounds: that colour (%g %g %g)", c[0], c[1], c[2]);
    /* the crewman's uniform: six weighted permutations (a30 tags, weights x 65535) */
    const wpn_palette_t crew[6] = { { 10402, { 148, 128, 84 }, { 117, 91, 57 } }, { 20805, { 69, 139, 154 }, { 64, 114, 128 } },
                                    { 23405, { 115, 115, 115 }, { 100, 100, 100 } }, { 33808, { 63, 57, 111 }, { 47, 43, 85 } },
                                    { 44210, { 175, 35, 49 }, { 149, 28, 31 } }, { 65535, { 192, 97, 39 }, { 198, 88, 36 } } };
    unsigned hits[6] = { 0 };
    for (uint32_t id = 1; id <= 6000; id++) {
        actor_change_colour(crew, 6, id, 0, c);
        float c2[3];
        actor_change_colour(crew, 6, id, 0, c2);
        if (c2[0] != c[0] || c2[1] != c[1] || c2[2] != c[2]) { CHECK(0, "the same id gives the same colour (%u)", (unsigned)id); break; }
        int found = -1;
        for (int k = 0; k < 6 && found < 0; k++) {   /* which permutation: inside its bounds (HSV between them, so inside the rgb box here) */
            int in = 1;
            for (int ch = 0; ch < 3; ch++) {
                const float lo = (crew[k].lower[ch] < crew[k].upper[ch] ? crew[k].lower[ch] : crew[k].upper[ch]) / 255.0f - 0.01f;
                const float hi = (crew[k].lower[ch] > crew[k].upper[ch] ? crew[k].lower[ch] : crew[k].upper[ch]) / 255.0f + 0.01f;
                in &= c[ch] >= lo && c[ch] <= hi;
            }
            if (in) found = k;
        }
        CHECK(found >= 0, "id %u: a colour inside one permutation's bounds (%g %g %g)", (unsigned)id, c[0], c[1], c[2]);
        if (found >= 0) hits[found]++;
    }
    const float share[6] = { 10402 / 65535.0f, 10403 / 65535.0f, 2600 / 65535.0f, 10403 / 65535.0f, 10402 / 65535.0f, 21325 / 65535.0f };
    for (int k = 0; k < 6; k++)
        CHECK(fabsf((float)hits[k] / 6000.0f - share[k]) < 0.025f, "permutation %d drawn %u / 6000 (weight share %g)", k, hits[k], share[k]);
    float h[3], back[3];
    const float rgbs[4][3] = { { 0.8f, 0.2f, 0.1f }, { 0.1f, 0.7f, 0.3f }, { 0.2f, 0.3f, 0.9f }, { 0.5f, 0.5f, 0.5f } };
    for (int k = 0; k < 4; k++) {
        actor_rgb_to_hsv(rgbs[k], h);
        actor_hsv_to_rgb(h, back);
        CHECK(NEAR(back[0], rgbs[k][0]) && NEAR(back[1], rgbs[k][1]) && NEAR(back[2], rgbs[k][2]), "rgb -> hsv -> rgb %d", k);
    }
    const uint8_t red[3] = { 255, 0, 0 }, magenta[3] = { 255, 0, 255 };
    actor_hsv_lerp(red, magenta, 0.5f, c);   /* hue 0 and 5/6: the short way round passes 11/12, not green */
    CHECK(NEAR(c[0], 1.0f) && c[1] < 0.01f && NEAR(c[2], 0.5f), "HSV: the hue takes the short way (%g %g %g)", c[0], c[1], c[2]);
    printf(failures ? "FAILED %d\n" : "actor_tint ok\n", failures);
    return failures != 0;
}
