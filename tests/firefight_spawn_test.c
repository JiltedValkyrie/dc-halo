/* SPAWN ROTATION (src/firefight_spawn.h): distribution, no repeat, out of view, the turret, the near and vehicle rules, the sight budget, the fallbacks. */
#include <stdio.h>
#include <string.h>
#include "firefight_spawn.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static float spots[24][3];
static void arena(void) {   /* 24 baked-like spots round a 15 wu ring, uneven */
    for (unsigned k = 0; k < 24; k++) {
        const shz_sincos_t sc = shz_sincosf((float)k * (6.2831853f / 24.0f) + 0.07f * (float)(k % 3));
        const float r = 14.0f + (float)(k % 4);
        spots[k][0] = r * sc.cos; spots[k][1] = r * sc.sin; spots[k][2] = 0.0f;
    }
}
static int in_cone(const ffsp_watcher_t *w, const float *s) {
    const float dx = s[0] - w->pos[0], dy = s[1] - w->pos[1], d2 = dx * dx + dy * dy, dot = dx * w->fwd[0] + dy * w->fwd[1];
    if (d2 > w->range * w->range) return 0;
    return w->all_round || (dot > 0.0f && dot * dot >= FFSP_VIEW_COS * FFSP_VIEW_COS * d2);
}
static unsigned sight_calls;
static int wall_east(void *user, const float eye[3], const float spot[3]) { (void)user; (void)eye; sight_calls++; return spot[0] < 5.0f; }   /* a wall hides everything east of x = 5 */
static int open_air(void *user, const float eye[3], const float spot[3]) { (void)user; (void)eye; (void)spot; sight_calls++; return 1; }

int main(void) {
    arena();
    const ffsp_watcher_t player = { { 0, 0, 0.6f }, { 1, 0 }, FFSP_VIEW_WU, 0 };   /* in the middle, facing east */

    {   /* out of view, no repeat, every hidden spot used */
        ffsp_recent_t rec; memset(&rec, 0, sizeof(rec));
        unsigned used[24] = { 0 }, eligible = 0, tier, last[FFSP_RECENT];
        for (unsigned k = 0; k < 24; k++) eligible += !in_cone(&player, spots[k]);
        for (unsigned c = 0; c < 240; c++) {
            const int i = ffsp_pick((const float (*)[3])spots, 24, &player, 1, NULL, 0, &rec, 77u, c, 1.0f, NULL, NULL, &tier);
            CHECK(i >= 0 && !in_cone(&player, spots[i]), "pick %u: spot %d is in view", c, i);
            CHECK(tier <= 1, "pick %u: tier %u with hidden spots left", c, tier);
            used[i]++;
            for (unsigned r = 0; r < FFSP_RECENT && c > r; r++) CHECK(last[(c - 1 - r) % FFSP_RECENT] != (unsigned)i || eligible <= FFSP_RECENT, "pick %u repeats spot %d within %d", c, i, FFSP_RECENT);
            last[c % FFSP_RECENT] = (unsigned)i;
        }
        unsigned lo = 1000, hi = 0, hit = 0;
        for (unsigned k = 0; k < 24; k++) if (!in_cone(&player, spots[k])) { hit += used[k] > 0; if (used[k] < lo) lo = used[k]; if (used[k] > hi) hi = used[k]; }
        printf("hidden %u, used %u, per spot %u..%u\n", eligible, hit, lo, hi);
        CHECK(hit == eligible, "every hidden spot used (%u of %u)", hit, eligible);
        CHECK(hi <= 3 * lo, "even spread %u..%u", lo, hi);
    }
    {   /* the turret: a manned gun sees all round to 18 wu; the spots it covers are never used while others are hidden */
        const ffsp_watcher_t w[2] = { player, { { 14.0f, 0.0f, 1.5f }, { 0, 0 }, 18.0f, 1 } };
        ffsp_recent_t rec; memset(&rec, 0, sizeof(rec));
        for (unsigned c = 0; c < 120; c++) {
            unsigned tier;
            const int i = ffsp_pick((const float (*)[3])spots, 24, w, 2, NULL, 0, &rec, 9u, c, 1.0f, NULL, NULL, &tier);
            CHECK(!in_cone(&w[1], spots[i]) && !in_cone(&w[0], spots[i]), "turret: spot %d is covered (tier %u)", i, tier);
        }
    }
    {   /* near and vehicle rules: a bot standing on a spot, a Warthog parked on another */
        const ffsp_watcher_t w[2] = { player, { { spots[12][0], spots[12][1], 0.6f }, { -1, 0 }, FFSP_VIEW_WU, 0 } };
        const float veh[1][2] = { { spots[6][0], spots[6][1] } };
        ffsp_recent_t rec; memset(&rec, 0, sizeof(rec));
        for (unsigned c = 0; c < 120; c++) {
            const int i = ffsp_pick((const float (*)[3])spots, 24, w, 2, veh, 1, &rec, 5u, c, 1.0f, NULL, NULL, NULL);
            const float dx = spots[i][0] - spots[12][0], dy = spots[i][1] - spots[12][1];
            CHECK(dx * dx + dy * dy >= FFSP_NEAR_WU * FFSP_NEAR_WU, "spot %d near the bot", i);
            CHECK(i != 6, "spot on the Warthog");
        }
    }
    {   /* sight: behind a wall a spot in the cone is hidden and usable; the traces stay within the budget */
        ffsp_recent_t rec; memset(&rec, 0, sizeof(rec));
        unsigned behind = 0, max_calls = 0;
        for (unsigned c = 0; c < 120; c++) {
            sight_calls = 0;
            const int i = ffsp_pick((const float (*)[3])spots, 24, &player, 1, NULL, 0, &rec, 3u, c, 1.0f, wall_east, NULL, NULL);
            if (sight_calls > max_calls) max_calls = sight_calls;
            behind += in_cone(&player, spots[i]);
            CHECK(!in_cone(&player, spots[i]) || spots[i][0] >= 5.0f, "a seen spot was used");
        }
        printf("behind the wall %u of 120, at most %u traces\n", behind, max_calls);
        CHECK(behind > 0, "the wall's hidden spots are used");
        CHECK(max_calls <= FFSP_SIGHT_MAX, "traces %u", max_calls);
        sight_calls = 0;
        (void)ffsp_pick((const float (*)[3])spots, 24, &player, 1, NULL, 0, &rec, 3u, 999u, 1.0f, open_air, NULL, NULL);
        CHECK(sight_calls <= FFSP_SIGHT_MAX, "open air traces %u", sight_calls);
    }
    {   /* watched everywhere (an all round gun over the middle): tier 2 still rotates, no immediate repeat */
        const ffsp_watcher_t gun = { { 0, 0, 1.5f }, { 0, 0 }, 100.0f, 1 };
        ffsp_recent_t rec; memset(&rec, 0, sizeof(rec));
        int prev = -1;
        for (unsigned c = 0; c < 48; c++) {
            unsigned tier;
            const int i = ffsp_pick((const float (*)[3])spots, 24, &gun, 1, NULL, 0, &rec, 11u, c, 1.0f, NULL, NULL, &tier);
            CHECK(tier == 2 && i != prev, "watched: tier %u spot %d after %d", tier, i, prev);
            prev = i;
        }
    }
    {   /* fallbacks: no spot, one spot, every spot near */
        ffsp_recent_t rec; memset(&rec, 0, sizeof(rec));
        CHECK(ffsp_pick((const float (*)[3])spots, 0, &player, 1, NULL, 0, &rec, 1u, 0u, 1.0f, NULL, NULL, NULL) == -1, "no spot");
        CHECK(ffsp_pick((const float (*)[3])spots, 1, &player, 1, NULL, 0, &rec, 1u, 0u, 1.0f, NULL, NULL, NULL) == 0, "one spot");
        const float close[3][3] = { { 1, 0, 0 }, { 3, 0, 0 }, { 2, 0, 0 } };
        unsigned tier;
        CHECK(ffsp_pick(close, 3, &player, 1, NULL, 0, &rec, 1u, 0u, 1.0f, NULL, NULL, &tier) == 1 && tier == 3, "all near: the farthest");
    }
    {   /* the plane's ring: FFSP_RING spots on the circle, turned per unit */
        float a[FFSP_RING][3], b[FFSP_RING][3];
        CHECK(ffsp_ring(0, 0, 14.0f, 4u, 0u, a) == FFSP_RING && ffsp_ring(0, 0, 14.0f, 4u, 1u, b) == FFSP_RING, "ring size");
        for (unsigned k = 0; k < FFSP_RING; k++) {
            const float r2 = a[k][0] * a[k][0] + a[k][1] * a[k][1];
            CHECK(r2 > 13.9f * 13.9f && r2 < 14.1f * 14.1f, "ring radius");
        }
        CHECK(a[0][0] != b[0][0] || a[0][1] != b[0][1], "turned per unit");
    }
    {   /* the order visits every spot once for any n */
        for (unsigned n = 1; n <= FFSP_MAX_SPOTS; n++)
            for (uint32_t c = 0; c < 50; c++) {
                unsigned first, step, seen[FFSP_MAX_SPOTS] = { 0 }, all = 1;
                ffsp_order(123u, c, n, &first, &step);
                for (unsigned j = 0; j < n; j++) seen[(first + j * step) % n]++;
                for (unsigned i = 0; i < n; i++) all &= seen[i] == 1;
                CHECK(all, "order n %u counter %u", n, (unsigned)c);
            }
    }
    printf(fails ? "firefight_spawn_test: %d FAILED\n" : "firefight_spawn_test: ok\n", fails);
    return fails != 0;
}
