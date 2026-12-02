/* SH4DER-PVR: the shadow map's short path test (SH4DER_PSM_RASTER_SPLIT)

   test/psm_raster_split_test.c
   Copyright (c) 2026 Jilted Valkyrie. See ../LICENSE.

   Host check that SH4DER_PSM_RASTER_SPLIT 1 draws the same map: 20,000 triangles in the map's homogeneous form (wholly
   inside, across an edge, wholly outside, behind the light, across W = 0, W at the edge of SH4DER_PSM_TRI_EPS, no area,
   not a number) each drawn by sh4der_psm_raster_tri_h (the short path where it can) and by the long way alone (the two
   parts, as the header always drew them), into its own map and into one map they all share; every byte and the drawn
   count the same. It also counts how many took the short path.
*/

#define SH4DER_PSM_RASTER_SPLIT 1

#include <stdio.h>
#include <string.h>
#include "../include/sh4der_psm_raster.h"

static int fails;
#define CHECK(c) do { if (!(c)) { fails++; fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

#define MAP_N 128u
#define TRIS  20000u

static uint16_t map_a[MAP_N * MAP_N], map_b[MAP_N * MAP_N], all_a[MAP_N * MAP_N], all_b[MAP_N * MAP_N];
static uint32_t seed = 12345u;

static float rnd(float lo, float hi) {
    seed = seed * 1664525u + 1013904223u;
    return lo + (hi - lo) * (float)(seed >> 8) * (1.0f / 16777216.0f);
}

/* the long way alone: sh4der_psm_raster_tri_h's body before the short path */
static void long_way(sh4der_psm_raster_t *r, const float h0[4], const float h1[4], const float h2[4]) {
    const int pos = h0[3] > 0.0f || h1[3] > 0.0f || h2[3] > 0.0f;
    const int neg = h0[3] < 0.0f || h1[3] < 0.0f || h2[3] < 0.0f;
    int hit = 0;

    r->tris++;
    if (pos) hit |= sh4der_psm_raster_part_(r, h0, h1, h2, 1.0f);
    if (neg) hit |= sh4der_psm_raster_part_(r, h0, h1, h2, -1.0f);
    if (hit) r->drawn++;
}

static void make_tri(unsigned i, float h[3][4]) {
    const unsigned kind = i % 8u;
    unsigned v;

    for (v = 0; v < 3u; v++) {
        float w = rnd(0.5f, 3.0f), s = 0.95f;

        if (kind == 1u) s = 1.6f;                                   /* across an edge, or outside */
        if (kind == 2u) w = -w;                                     /* behind the light */
        if (kind == 3u) w = rnd(-1.0f, 1.0f);                       /* across W = 0 */
        if (kind == 4u) w = SH4DER_PSM_TRI_EPS * rnd(0.5f, 2.0f);   /* at the epsilon */
        h[v][0] = rnd(-s, s) * w;
        h[v][1] = rnd(-s, s) * w;
        h[v][2] = rnd(1.0f, 65535.0f) * w;
        h[v][3] = w;
    }
    if (kind == 5u) { h[2][0] = h[0][0]; h[2][1] = h[0][1]; h[2][3] = h[0][3]; }   /* no area */
    if (kind == 6u && (i & 8u)) { const uint32_t q = 0x7fc00000u; memcpy(&h[1][0], &q, sizeof q); }   /* not a number */
    if (kind == 7u) { h[1][0] = h[1][3]; h[2][1] = -h[2][3]; }                     /* on the square's edge */
}

int main(void) {
    sh4der_psm_raster_t a, b, ta, tb;
    unsigned i, inside = 0u, differ = 0u;

    memset(&a, 0, sizeof a); memset(&b, 0, sizeof b);
    a.depth = map_a; b.depth = map_b; a.size = b.size = MAP_N;
    ta = a; tb = b; ta.depth = all_a; tb.depth = all_b;
    memset(all_a, 0, sizeof all_a); memset(all_b, 0, sizeof all_b);
    for (i = 0; i < TRIS; i++) {
        float h[3][4];
        sh4der_psm_raster_t c = a;

        make_tri(i, h);
        memset(map_a, 0, sizeof map_a); memset(map_b, 0, sizeof map_b);
        sh4der_psm_raster_tri_h(&a, h[0], h[1], h[2]);
        long_way(&b, h[0], h[1], h[2]);
        if (memcmp(map_a, map_b, sizeof map_a) != 0) differ++;
        sh4der_psm_raster_tri_h(&ta, h[0], h[1], h[2]);
        long_way(&tb, h[0], h[1], h[2]);
        c.depth = map_b;                                           /* map_b is spent: the short path's own answer */
        inside += (unsigned)sh4der_psm_raster_inside_(&c, h[0], h[1], h[2]);
    }
    CHECK(differ == 0u);
    CHECK(memcmp(all_a, all_b, sizeof all_a) == 0);
    CHECK(a.tris == b.tris && a.drawn == b.drawn);
    CHECK(ta.tris == tb.tris && ta.drawn == tb.drawn);
    CHECK(inside > TRIS / 8u && inside < TRIS);                   /* the short path is taken, and not for everything */
    printf("psm_raster_split_test: %u triangles, %u the short way, %u drawn, %u maps differ\n", TRIS, inside, a.drawn, differ);
    if (fails) { fprintf(stderr, "psm_raster_split_test: %d failure(s)\n", fails); return 1; }
    printf("psm_raster_split_test: ok\n");
    return 0;
}
