/* Host test for src/needle_shape.h (the needler's CE shape; tests/test_needle_shape.py builds and runs it).
 * gcc -std=gnu17 -Wall -Wextra -Werror -Isrc -Ithird_party/SH4DER-PVR/third_party/sh4zam/include tests/needle_shape_test.c -lm */
#include <math.h>
#include <stdio.h>
#include "needle_shape.h"
#include "energy_glow.h"

static int failures;
#define CHECK(c, ...) do { if (!(c)) { failures++; printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

#define FOCAL_PX 457.0f   /* level.c: focal = 320 / tan(35 deg), rscale 1, the 640x480 frame */
#define GP_MAX_PROJECTILES_HOST 64   /* gameplay.h GP_MAX_PROJECTILES */

/* screen position of a camera-space point (xsq 1, scr_off 0, rscale 1: the 640x480 frame) */
static void project(const float w[3], float *x, float *y, float *z) { *z = w[2]; *x = 320.0f + w[0] * FOCAL_PX / w[2]; *y = 240.0f - w[1] * FOCAL_PX / w[2]; }

/* the gate sim of level.c's needle (the shared shot, energy_glow.h): the core while more than 12 are left, then the halo and the tip while more than 400, then,
 * flying, the three contrail quads while more than 400 each */
static void needle_gate_sim(uint32_t left, int needles, int flying, int *bodies, int *tips, int *trails, uint32_t *left_out) {
    *bodies = 0; *tips = 0; *trails = 0;
    for (int n = 0; n < needles; n++) {
        if (!energy_core_wanted(left)) continue;
        left = left > ENERGY_QUAD_VERTS ? left - ENERGY_QUAD_VERTS : 0; (*bodies)++;
        if (energy_halo_wanted(left)) left = left > ENERGY_QUAD_VERTS ? left - ENERGY_QUAD_VERTS : 0;
        if (energy_halo_wanted(left)) { left = left > ENERGY_QUAD_VERTS ? left - ENERGY_QUAD_VERTS : 0; (*tips)++; }
        if (flying) {
            for (int k = 0; k < ENERGY_TRAIL_SEGS; k++) {
                if (energy_halo_wanted(left)) { left = left > ENERGY_QUAD_VERTS ? left - ENERGY_QUAD_VERTS : 0; (*trails)++; }
            }
        }
    }
    *left_out = left;
}

int main(void) {
    /* a stuck needle keeps its last flight direction (its velocity is zeroed at the hit); the body's tail is NEEDLE_LEN_WU behind the head */
    const float head[3] = { 0.0f, 0.0f, 10.0f };
    const float last[3] = { 1.0f, 0.0f, 0.0f }, zero[3] = { 0.0f, 0.0f, 0.0f };
    float dir[3], tail[3];
    needle_pick_dir(zero, 1, last, 1, dir);
    CHECK(dir[0] == 1.0f && dir[1] == 0.0f && dir[2] == 0.0f, "a stuck needle takes its last direction (%f %f %f)", dir[0], dir[1], dir[2]);
    needle_tail(head, dir, tail);
    const float len = sqrtf((head[0] - tail[0]) * (head[0] - tail[0]) + (head[1] - tail[1]) * (head[1] - tail[1]) + (head[2] - tail[2]) * (head[2] - tail[2]));
    CHECK(fabsf(len - 0.18f) < 1e-5f && fabsf(len - NEEDLE_LEN_WU) < 1e-5f, "body length 0.18 wu (%f)", len);
    CHECK(fabsf(tail[0] - (-0.18f)) < 1e-5f && tail[2] == head[2], "the stuck body points back along -X (%f)", tail[0]);

    /* on the screen: the stuck body is 8.2 px long at 10 wu, not end-on, and its core is at least the minimum wide */
    float hx, hy, hz, tx, ty, tz;
    project(head, &hx, &hy, &hz);
    project(tail, &tx, &ty, &tz);
    CHECK(!energy_end_on(tx - hx, ty - hy) && fabsf((tx - hx) - (-8.226f)) < 0.01f, "the stuck body is 8.2 px long at 10 wu (%f)", tx - hx);
    CHECK(energy_clamp_px(energy_px(NEEDLE_HALF_WU, FOCAL_PX, 0.1f), ENERGY_CORE_MIN_PX) == ENERGY_CORE_MIN_PX, "its core is at least the minimum");
    /* a needle whose head and tail project to one point (it flies straight at the camera) is end-on: a round glow, not a stick */
    CHECK(energy_end_on(0.0f, 0.0f), "a body that projects to a point is end-on");

    /* the direction pick: in flight along the velocity (unit), stuck with a record, stuck with none, in flight at rest keeps the record */
    const float flying[3] = { 3.0f, 0.0f, 4.0f };
    needle_pick_dir(flying, 0, last, 1, dir);
    CHECK(fabsf(dir[0] - 0.6f) < 1e-5f && fabsf(dir[2] - 0.8f) < 1e-5f && dir[1] == 0.0f, "in flight: the unit velocity (%f %f %f)", dir[0], dir[1], dir[2]);
    needle_pick_dir(zero, 1, NULL, 0, dir);
    CHECK(dir[0] == 1.0f && dir[1] == 0.0f && dir[2] == 0.0f, "stuck with no record: world +X");
    const float up[3] = { 0.0f, 1.0f, 0.0f };
    needle_pick_dir(zero, 0, up, 1, dir);
    CHECK(dir[1] == 1.0f, "in flight at rest keeps the record");

    /* the CE section: 0.0136 wu across, 0.62 px at 10 wu (the departure's reason; energy_glow.h holds the pixel minimum) */
    CHECK(fabsf(NEEDLE_HALF_WU * 2.0f - 0.0136f) < 1e-6f, "the CE section is 0.0136 wu across");
    const float full10 = 2.0f * energy_px(NEEDLE_HALF_WU, FOCAL_PX, 0.1f);
    CHECK(full10 > 0.6f && full10 < 0.65f, "CE full width at 10 wu is about 0.62 px (%f)", full10);

    /* the candidates: a model projectile that does not explode is a needle (the rocket is a model with an area; the bolt, bullet, grenade and tracer are their own classes) */
    CHECK(needle_candidate(WPN_RENDER_MODEL, 0.0f) == 1, "needle: model, no area");
    CHECK(needle_candidate(WPN_RENDER_MODEL, 4.0f) == 0, "a rocket (model with an area) is not a needle");
    CHECK(needle_candidate(WPN_RENDER_BOLT, 0.0f) == 0 && needle_candidate(WPN_RENDER_BULLET, 0.0f) == 0, "bolt and bullet are not needles");
    CHECK(needle_candidate(WPN_RENDER_GRENADE, 0.0f) == 0 && needle_candidate(WPN_RENDER_TRACER, 0.0f) == 0, "grenade and tracer are not needles");

    /* the vertex cost: a needle is one energy shot, 8 vertices (core + halo), 12 with the tip, and a flying one adds its contrail (12): 24, so 64 flying
     * needles = 1536, under the 1800 reserve */
    CHECK(energy_shot_cost(1, 1, 0) == 8, "8 vertices a needle");
    CHECK(energy_shot_cost(1, 1, 1) == 12, "12 with the tip");
    CHECK(energy_shot_cost(1, 1, 1) + ENERGY_TRAIL_VERTS == 24, "24 flying");
    CHECK(GP_MAX_PROJECTILES_HOST * (energy_shot_cost(1, 1, 1) + ENERGY_TRAIL_VERTS) == 1536, "64 flying needles = 1536 vertices");
    /* the cap: a frame with room for everything draws every body; a crowded list (450 left) keeps every body and drops the halo, tip and trail first */
    int bodies, tips, trails;
    uint32_t left;
    needle_gate_sim(1800u, GP_MAX_PROJECTILES_HOST, 1, &bodies, &tips, &trails, &left);
    CHECK(bodies == 64 && tips == 58 && trails == 174 && left == 380u, "from 1800: %d bodies %d tips %d trail quads %u left", bodies, tips, trails,
          (unsigned)left);
    needle_gate_sim(450u, GP_MAX_PROJECTILES_HOST, 1, &bodies, &tips, &trails, &left);
    CHECK(tips == 2 && trails == 6 && bodies == 64 && left == 154u, "crowded, flying: %d bodies %d tips %d trail quads %u left", bodies, tips, trails, (unsigned)left);
    needle_gate_sim(450u, GP_MAX_PROJECTILES_HOST, 0, &bodies, &tips, &trails, &left);
    CHECK(tips == 4 && bodies == 64 && trails == 0 && left == 162u, "crowded, stuck: %d bodies %d tips %d left", bodies, tips, (unsigned)left);
    /* the body's own gate: with 12 or fewer left a needle draws nothing */
    needle_gate_sim(12u, 4, 1, &bodies, &tips, &trails, &left);
    CHECK(bodies == 0 && tips == 0 && trails == 0 && left == 12u, "at the body gate nothing is drawn");

    printf(failures ? "FAILED (%d)\n" : "needle_shape_test: ok\n", failures);
    return failures != 0;
}
