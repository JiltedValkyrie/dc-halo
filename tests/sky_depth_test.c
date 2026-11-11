/* The sky's depth band (src/sky_depth.h): real hardware showed no sky because its 1/w sat below the PVR background plane.
 * gcc -std=c11 -Wall -Wextra -Werror -I src tests/sky_depth_test.c */
#include <float.h>
#include <math.h>
#include <stdio.h>
#include "sky_depth.h"

static int fails;
#define CHECK(c, msg) do { if (!(c)) { printf("FAIL: %s\n", msg); fails++; } } while (0)

int main(void) {
    /* the old values stay as they were in legacy mode */
    CHECK(sky_depth(1e-12f, 1) == 1e-12f && sky_depth(1e-9f, 1) == 1e-9f, "legacy depths unchanged");
    CHECK(sky_zclip(1) == 0.0001f, "legacy zclip is the KOS default");

    /* every depth the callers pass: above the background plane (register and the bg polygon's FLT_EPSILON) at the smallest inv,
     * below the world's smallest 1/w (the a10 exterior cinematic's far clip 8192 wu) at the largest inv a sky vertex has */
    const float world_min = 1.0f / 8192.0f;
    float prev = 0.0f;
    for (int p = 0; p < 48; p++) {   /* GSKY_MAX_PARTS parts, a sheen at p + 0.5 */
        for (int s = 1; s >= 0; s--) {   /* a sheen (p + 0.5, never part 0: it follows its ring) lies just under part p + 1 */
            if (s && !p) continue;
            const float legacy = ((float)p + 1.0f - (s ? 0.5f : 0.0f)) * 1e-12f;
            const float z = sky_depth(legacy, 0);
            CHECK(z > sky_zclip(0) * 100.0f, "sky part above the safe zclip");
            CHECK(z > FLT_EPSILON * 1.5f, "sky part above the background polygon's vertex z");
            CHECK(z * SKY_INV_MAX < world_min, "sky part below the world");
            CHECK(z > prev, "later parts in front (same inv)");
            prev = z;
        }
    }
    const float stars = sky_depth(2e-12f, 0), galaxy = sky_depth(3e-12f, 0), sun = sky_depth(1e-10f, 0), planet = sky_depth(1e-9f, 0);
    CHECK(stars < galaxy && galaxy < prev * 1.01f, "a10 star and galaxy layers in the part band");
    CHECK(prev < sun && sun < planet, "parts < sun glow < planets");
    CHECK(sun >= 1.5f * prev && planet >= 1.5f * sun, "ordering margin of at least 1.5x between bands");
    CHECK(sun > FLT_EPSILON * 1.5f && planet * SKY_INV_MAX < world_min, "sun and planets in the band");
    /* the gameplay world: far clip 90 wu = 0.011 */
    CHECK(planet * SKY_INV_MAX * 1.6f < 1.0f / 90.0f / 10.0f, "even a clamped planet vertex stays far behind a gameplay wall");
    CHECK(sky_zclip(0) < sky_depth(1e-12f, 0), "bg plane behind the first part");
    /* #296: the sky's own inv cap: every part up to GSKY_MAX_PARTS, at the cap, stays under the world's smallest 1/w and over the background polygon, and the unit part's 1/w is never clamped */
    for (unsigned parts = 1; parts <= 48; parts++) {
        const float cap = sky_inv_cap(parts), top = sky_depth((float)parts * 1e-12f, 0) * cap;
        CHECK(cap >= 4.0f && cap <= SKY_INV_CAP_MAX, "cap between the old clamp and the maximum");
        CHECK(top < world_min, "the deepest part at the cap is under the world");
        CHECK(sky_depth(1e-12f, 0) * 1.0f > FLT_EPSILON * 1.5f, "the nearest sky pixel (inv 1) over the background polygon");
    }
    CHECK(sky_inv_cap(9) == SKY_INV_CAP_MAX && sky_inv_cap(1) == SKY_INV_CAP_MAX, "a30 / most skies: 9 parts or fewer reach 50 (view z 0.02)");
    CHECK(sky_inv_cap(48) < SKY_INV_CAP_MAX && sky_inv_cap(48) > 10.0f, "48 parts: a smaller cap, still past the old clamp");
    printf(fails ? "sky_depth_test: %d FAILED\n" : "sky_depth_test: ok\n", fails);
    return fails != 0;
}
