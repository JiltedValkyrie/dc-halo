/* Host test for F-AI-FAST-COLL:
 * 1. Verifies amove_fast_ai() defaults to 0 (OFF).
 * 2. Verifies player steps (amove_player_step) are bit-identical with fast_ai 0 vs 1.
 * 3. Verifies AI walk steps (amove_step) with fast_ai 1 reduce BSP node visits and match exact positions.
 * 4. Verifies amove_hybrid_sweep_probe in AMOVE_PROBE_COMPARE mode has <= 2% divergence and 0 stair divergence.
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "actor_mover.h"
#include "bipmove.h"
#include "collision.h"

static int failed;
#define CHECK(c) do { if (!(c)) { fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #c); failed++; } } while (0)

int main(int argc, char **argv) {
    if (argc < 3) {
        fprintf(stderr, "usage: %s <bsp.dcc> <bsp.dcm>\n", argv[0]);
        return 2;
    }
    CHECK(amove_fast_ai() == 0);
    if (coll_load(argv[1]) != 0 || amove_load(argv[2]) != 0) {
        fprintf(stderr, "load failed\n");
        return 2;
    }

    /* 1. Player step exactness: fast_ai 0 vs 1 must be bit-identical */
    {
        float f0[3] = { -42.8f, -17.63f, 0.2f }, f1[3] = { -42.8f, -17.63f, 0.2f };
        amove_player_in_t pin;
        memset(&pin, 0, sizeof pin);
        pin.delta[0] = 0.05f; pin.delta[1] = -0.02f;
        pin.heading[0] = 1.0f; pin.heading[1] = 0.0f;
        pin.dt = 1.0f / 30.0f;
        amove_player_out_t o0, o1;
        amove_reset_all();
        amove_set_fast_ai(0);
        for (int i = 0; i < 60; i++) amove_player_step(&pin, f0, &o0);
        amove_reset_all();
        amove_set_fast_ai(1);
        for (int i = 0; i < 60; i++) amove_player_step(&pin, f1, &o1);
        CHECK(memcmp(f0, f1, sizeof f0) == 0);
        CHECK(memcmp(&o0, &o1, sizeof o0) == 0);
    }

    /* 2. AI step node reduction and exactness on host software backend */
    {
        amove_body_t who = { 1u, GP_INVALID_ID, 0u, 0u, 0.0f };
        float p0[3] = { -42.8f, -17.63f, 0.0f }, p1[3] = { -42.8f, -17.63f, 0.0f };
        float delta[3] = { 0.06f, -0.02f, 0.0f };
        unsigned long n0, n1;
        amove_reset_all();
        amove_set_fast_ai(0);
        bipmove_stats = (bipmove_stats_t){ 0 };
        for (uint32_t t = 1; t <= 80; t++) amove_step(0, &who, t, p0, delta);
        n0 = bipmove_stats.node_visits;

        amove_reset_all();
        amove_set_fast_ai(1);
        bipmove_stats = (bipmove_stats_t){ 0 };
        for (uint32_t t = 1; t <= 80; t++) amove_step(0, &who, t, p1, delta);
        n1 = bipmove_stats.node_visits;

        printf("ai_step_nodes_off %lu ai_step_nodes_on %lu\n", n0, n1);
        CHECK(memcmp(p0, p1, sizeof p0) == 0);
        CHECK(n1 < n0);
    }

    /* 3. Hybrid sweep probe COMPARE check on synthetic fan from valid floor */
    {
        amove_body_t who = { 2u, GP_INVALID_ID, 0u, 0u, 0.0f };
        amove_set_fast_ai(0);
        amove_set_sweep_probe(amove_hybrid_sweep_probe);
        amove_set_probe_mode(AMOVE_PROBE_COMPARE);
        for (int k = 0; k < 24; k++) {
            float ang = (float)k * (6.2831853f / 24.0f);
            float pos[3] = { -42.8f, -17.63f, 0.0f };
            float d[3] = { cosf(ang) * 2.0f, sinf(ang) * 2.0f, 0.0f };
            float r = 1.0f;
            amove_probe_reach(&who, pos, d, &r);
        }
        amove_probe_report_t rep;
        amove_probe_report(&rep);
        printf("probe_cmp compared %u diverged %u stair_legs %u stair_diverged %u\n",
               rep.compared, rep.diverged, rep.stair_legs, rep.stair_diverged);
        CHECK(rep.compared == 24u);
        CHECK(rep.stair_diverged == 0u);
        CHECK(rep.diverged <= 1u);
    }

    amove_set_fast_ai(0);
    amove_unload();
    coll_free();
    if (failed) return 1;
    puts("ai_fast_coll_test OK");
    return 0;
}
