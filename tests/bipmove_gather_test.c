/* #441 SH4ZAM-DCE gather in the mover (src/bipmove.c q_test_surface, bipmove_gather): the polygon's vertices read by shz_dce_unpack3_gather / shz_dce_copy3_gather must be the floats
 * bipmove_vertex gives, so every query and every move gives the same bytes with the gather on and off. Over a built BSP (.dcc + .dcm): random spheres round real vertices (the ids a query finds)
 * and random pill moves (the clipped position, velocity and hits, byte for byte), each asked with bipmove_gather 1 and 0, and the surface tests must agree.
 *   bipmove_gather_test <a.dcc> <a.dcm> [queries]   prints  gather_test ok vgather <0|1> vmode <m> bits <w> queries <n> moves <n>
 * Exit 1 on the first difference. Alignment: the loader decides b->vgather (bipmove.c init_tables); this test only compares. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "bipmove.h"

static uint32_t rng = 2463534242u;
static float frand(void) { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return (float)(rng >> 8) * (1.0f / 16777216.0f); }

int main(int argc, char **argv) {
    if (argc < 3) { fprintf(stderr, "usage: bipmove_gather_test a.dcc a.dcm [queries]\n"); return 2; }
    const int queries = argc > 3 ? atoi(argv[3]) : 400;
    static bipmove_bsp_t b;
    if (bipmove_load_files(&b, argv[1], argv[2])) { fprintf(stderr, "load failed\n"); return 2; }
    int moves = 0;
    for (int q = 0; q < queries; q++) {
        float v[3];
        bipmove_vertex(&b, (uint32_t)(frand() * (float)b.vertices) % b.vertices, v);
        const float c[3] = { v[0] + (frand() - 0.5f) * 3.0f, v[1] + (frand() - 0.5f) * 3.0f, v[2] + (frand() - 0.5f) * 3.0f };
        const float radius = 0.3f + frand() * 5.0f;
        bipmove_query_t a1, a0;
        memset(&a1, 0, sizeof a1); memset(&a0, 0, sizeof a0);
        bipmove_gather = 1; memset(&bipmove_stats, 0, sizeof bipmove_stats);
        const int r1 = bipmove_query_sphere(&b, c, radius, &a1);
        const unsigned long d1 = bipmove_stats.vertex_decodes, t1 = bipmove_stats.surface_tests;   /* the decode count depends on the surface cache's state (the second query finds it warm), so only the tests are compared */
        bipmove_gather = 0; memset(&bipmove_stats, 0, sizeof bipmove_stats);
        const int r0 = bipmove_query_sphere(&b, c, radius, &a0);
        const unsigned long d0 = bipmove_stats.vertex_decodes, t0 = bipmove_stats.surface_tests;
        if (r1 != r0 || memcmp(&a1, &a0, sizeof a1) || t1 != t0) { printf("FAIL query %d: gather %d/%lu/%lu byte reader %d/%lu/%lu\n", q, r1, d1, t1, r0, d0, t0); return 1; }
        /* a pill move from the same spot: the clipped position and velocity and every hit, byte for byte */
        const float pos[3] = { c[0], c[1], c[2] }, vel[3] = { (frand() - 0.5f) * 1.2f, (frand() - 0.5f) * 1.2f, (frand() - 0.5f) * 0.6f };
        float cp1[3], cv1[3], cp0[3], cv0[3];
        bipmove_hit_t h1[BIPMOVE_MAX_HITS], h0[BIPMOVE_MAX_HITS];
        memset(h1, 0, sizeof h1); memset(h0, 0, sizeof h0);
        bipmove_gather = 1;
        const int m1 = bipmove_move_pill(&b, pos, vel, 0.7f, 0.2f, BIPMOVE_MAX_HITS, cp1, cv1, h1);
        bipmove_gather = 0;
        const int m0 = bipmove_move_pill(&b, pos, vel, 0.7f, 0.2f, BIPMOVE_MAX_HITS, cp0, cv0, h0);
        if (m1 != m0 || memcmp(cp1, cp0, sizeof cp1) || memcmp(cv1, cv0, sizeof cv1) || memcmp(h1, h0, sizeof(bipmove_hit_t) * (size_t)(m1 > 0 ? m1 : 0))) { printf("FAIL move %d: %d vs %d\n", q, m1, m0); return 1; }
        moves++;
    }
    bipmove_gather = 1;
    printf("gather_test ok vgather %d vmode %u bits %u queries %d moves %d\n", (int)b.vgather, (unsigned)b.vmode, (unsigned)(b.bx + b.by + b.bz), queries, moves);
    bipmove_free(&b);
    return 0;
}
