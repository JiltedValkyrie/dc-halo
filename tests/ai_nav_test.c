/* Host test for src/ai_nav.c: gcc -std=gnu17 -O2 -Wall -Wextra -Werror -Isrc -Ithird_party/SH4DER-PVR/third_party/sh4zam/include tests/ai_nav_test.c src/ai_nav.c -lm */
#include <stdio.h>
#include <string.h>
#include "ai_nav.h"

static int failed;
#define CHECK(test) do { if (!(test)) { fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #test); ++failed; } } while (0)

/* A corridor of clusters laid along x, cluster k covering x in [10k, 10k+10): a straight chain 0-1-2-3, and a detour 1-4-5-2 far off
 * to the side that is longer than the direct portal. Cluster 6 is not connected to anything. */
static const ai_nav_portal_t portals[] = {
    { 0, 1, { 10, 0, 0 } }, { 1, 2, { 20, 0, 0 } }, { 2, 3, { 30, 0, 0 } },
    { 1, 4, { 15, 40, 0 } }, { 4, 5, { 25, 60, 0 } }, { 5, 2, { 25, 40, 0 } },
};

static int cluster_at(void *user, const float p[3]) {
    (void)user;
    if (p[0] < 0 || p[0] >= 40 || p[1] < -5 || p[1] > 5) return p[1] > 30 ? 4 : p[0] > 99 ? 6 : -1;
    return (int)(p[0] / 10);
}

int main(void) {
    ai_nav_t nav = { portals, 6, 7, cluster_at, NULL, NULL };
    float out[8][3];
    const float a[3] = { 2, 0, 0 }, b[3] = { 38, 0, 0 }, c[3] = { 6, 1, 0 }, far[3] = { 120, 0, 0 }, outside[3] = { -30, 0, 0 };
    CHECK(ai_nav_path(&nav, a, c, out, 8) == 0);                       /* same cluster: straight */
    int n = ai_nav_path(&nav, a, b, out, 8);
    CHECK(n == 3 && out[0][0] == 10 && out[1][0] == 20 && out[2][0] == 30);   /* the direct chain, not the long detour */
    CHECK(ai_nav_path(&nav, a, b, out, 2) == 2 && out[1][0] == 20);    /* truncated to what fits */
    CHECK(ai_nav_path(&nav, a, far, out, 8) == -1);                    /* a cluster nothing leads to */
    CHECK(ai_nav_path(&nav, a, outside, out, 8) == -1);                /* outside every cluster */
    CHECK(ai_nav_path(&nav, b, a, out, 8) == 3 && out[0][0] == 30 && out[2][0] == 10);   /* and back */
    printf("ai_nav checks: %s\n", failed ? "FAILED" : "passed");
    return failed != 0;
}
