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
    /* F-SKY-PARALLAX: which parts move (the census of every sky, nearest vertex in tag units) */
    CHECK(sky_part_is_near(113.0f) && sky_part_is_near(116.0f) && sky_part_is_near(3207.0f), "a30 water, ground and clouds move");
    CHECK(sky_part_is_near(1200.0f) && sky_part_is_near(1372.0f) && sky_part_is_near(1656.0f) && sky_part_is_near(13.0f), "b30 sky water, d40 clouds, the a50 fog band, a land sheet move");
    CHECK(!sky_part_is_near(6417.0f) && !sky_part_is_near(7666.0f) && !sky_part_is_near(8235.0f) && !sky_part_is_near(31329.0f), "the clear afternoon clouds, every ring and every dome stay rotation only");
    /* a near part keeps the band: its farthest vertex sits at 1 / w = 1 / (1 + |C| k) with the eye up to 1,000 wu from the sky origin on the largest near part (a30 ground, |P| 4,157; the
     * a50 / d40 lands are 55,611 wide: |C| k is smaller still), and a near part is never the first one (rank >= 2: gsky_load) */
    for (float eye_wu = 0.0f; eye_wu <= 1000.0f; eye_wu += 50.0f) {
        const float inv_lo = sky_near_inv_floor(eye_wu / 4157.0f);
        for (unsigned rank = 2; rank <= 48; rank++) {
            const float zlo = sky_rank_z(rank, inv_lo), zhi = sky_rank_z(rank, sky_inv_cap(48u));
            CHECK(zlo > FLT_EPSILON * 1.5f, "a near vertex stays over the background polygon");
            CHECK(zhi < world_min, "a near vertex at the near cap stays under the world");
        }
    }
    CHECK(sky_rank_z(2, sky_near_inv_floor(1000.0f / 4157.0f)) > FLT_EPSILON * 1.5f && sky_rank_z(1, sky_near_inv_floor(1000.0f / 4157.0f)) < FLT_EPSILON * 1.5f * 1.2f,
          "rank 1 would be on the edge of the band with an eye 1,000 wu out: a near part is never the first part");
    /* a uniform scale of w changes no perspective-correct uv (the per-part k): random triangles and scales */
    {
        unsigned seed = 12345u;
        float worst = 0.0f;
        for (int i = 0; i < 2000; i++) {
            float w[3], u[3], l[3], sum = 0.0f;
            for (int k = 0; k < 3; k++) {
                seed = seed * 1664525u + 1013904223u; w[k] = 0.02f + (float)(seed >> 8) / 16777216.0f * 2.0f;
                seed = seed * 1664525u + 1013904223u; u[k] = (float)(seed >> 8) / 16777216.0f * 8.0f;
                seed = seed * 1664525u + 1013904223u; l[k] = 0.01f + (float)(seed >> 8) / 16777216.0f; sum += l[k];
            }
            seed = seed * 1664525u + 1013904223u;
            const float scale = 0.001f + (float)(seed >> 8) / 16777216.0f * 1000.0f;
            const float d = sky_near_uv_invariant(w, u, l[0] / sum, l[1] / sum, l[2] / sum, scale);
            if (d > worst) worst = d;
        }
        CHECK(worst < 1e-3f, "uv through a uniform scale of w");
    }
    /* order of two near parts where they overlap (a30 with the ocean off: the ground, rank 3, over the water, rank 2): the ground is farther by the plane's depth, the later rank wins while
     * its distance is under 1.5 x the water's (eye heights 59 to 280 wu over the planes -65 and -81) */
    for (float eye_z = 59.0f; eye_z <= 280.0f; eye_z += 21.0f) {
        const float d_water = eye_z + 65.0f, d_ground = eye_z + 81.0f;
        CHECK(sky_rank_z(3, 1.0f / d_ground) > sky_rank_z(2, 1.0f / d_water), "the ground wins over the water at a30 eye heights");
    }
    CHECK(sky_rank_z(3, 1.0f / 21.0f) < sky_rank_z(2, 1.0f / 5.0f), "known limit: an eye 5 wu over the water plane (21 over the ground) puts the water over the ground");
    printf(fails ? "sky_depth_test: %d FAILED\n" : "sky_depth_test: ok\n", fails);
    return fails != 0;
}
