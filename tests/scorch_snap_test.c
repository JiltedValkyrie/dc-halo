/* src/scorch_probe.h + src/fx.c: a blast's scorch lies ON the surface its 1 wu ray meets (F-DECAL-SURFACE, OpenCE decals.c:2273-2330 decal_new), not at the blast
 * centre, and none in the open. The BSP's coll_trace is stood in by two planes (floor z = 0, wall x = 2).
 *   gcc -std=gnu17 -Wall -Wextra -Werror -Isrc -Ithird_party/SH4DER-PVR/third_party/sh4zam/include tests/scorch_snap_test.c src/fx.c -lm */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "fx.h"
#include "scorch_probe.h"

static int failures;
#define CHECK(cond, ...) do { if (!(cond)) { failures++; printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

/* coll_trace's stand-in: the nearer of the floor z = 0 (normal up) and the wall x = 2 (normal -x, facing the mover) along a -> b; fraction 1: a miss */
static float world_trace(const float a[3], const float b[3], float normal[3]) {
    float best = 1.0f;
    normal[0] = normal[1] = normal[2] = 0.0f;
    if ((a[2] > 0.0f) != (b[2] > 0.0f)) {
        const float f = (0.0f - a[2]) / (b[2] - a[2]);
        if (f < best) { best = f; normal[0] = 0.0f; normal[1] = 0.0f; normal[2] = a[2] > 0.0f ? 1.0f : -1.0f; }
    }
    if ((a[0] < 2.0f) != (b[0] < 2.0f)) {
        const float f = (2.0f - a[0]) / (b[0] - a[0]);
        if (f < best) { best = f; normal[0] = a[0] < 2.0f ? -1.0f : 1.0f; normal[1] = 0.0f; normal[2] = 0.0f; }
    }
    return best;
}

/* level.c fx_scorch_probe's world half: the probe segment, the trace, the point */
static int snap(const float pos[3], const float into[3], float reach, float at[3], float n[3]) {
    float a[3], b[3];
    scorch_probe_segment_reach(pos, into, reach, a, b);
    const float f = world_trace(a, b, n);
    return scorch_snap_point(a, b, f, at);
}

static unsigned live_decals(const fx_t *fx) {
    unsigned n = 0;
    for (unsigned i = 0; i < FX_DECAL_MAX; i++) n += fx->d[i].live;
    return n;
}

int main(void) {
    static fx_t fx;
    fx_init(&fx);
    const float down[3] = { 0.0f, 0.0f, -1.0f }, east[3] = { 1.0f, 0.0f, 0.0f };
    float at[3], n[3];

    /* a blast 0.8 wu above the floor, probing down: the decal is on the floor under it, normal up */
    const float low[3] = { 0.5f, 0.25f, 0.8f };
    CHECK(snap(low, down, SCORCH_BLAST_REACH_WU, at, n), "floor within reach");
    CHECK(fabsf(at[0] - 0.5f) < 1e-4f && fabsf(at[1] - 0.25f) < 1e-4f && fabsf(at[2]) < 1e-4f, "on the floor: %f %f %f", at[0], at[1], at[2]);
    CHECK(n[2] > 0.99f, "floor normal up: %f", n[2]);
    fx_explosion_at(&fx, low, 2.5f, at, n);
    CHECK(live_decals(&fx) == 1, "one scorch");
    unsigned k = 0; while (k < FX_DECAL_MAX && !fx.d[k].live) k++;
    CHECK(fabsf(fx.d[k].pos[2]) < 1e-4f && fx.d[k].n[2] > 0.99f, "the scorch is on the floor, not at the centre (z %f)", fx.d[k].pos[2]);

    /* beside a wall: the probe goes into the wall, the decal is on it, its normal faces the blast */
    memset(&fx, 0, sizeof fx); fx_init(&fx);
    const float beside[3] = { 1.5f, 0.0f, 5.0f };
    CHECK(snap(beside, east, SCORCH_BLAST_REACH_WU, at, n), "wall within reach");
    CHECK(fabsf(at[0] - 2.0f) < 1e-4f && fabsf(at[2] - 5.0f) < 1e-4f, "on the wall: %f %f %f", at[0], at[1], at[2]);
    CHECK(n[0] < -0.99f, "wall normal faces the blast: %f", n[0]);
    fx_explosion_at(&fx, beside, 2.5f, at, n);
    k = 0; while (k < FX_DECAL_MAX && !fx.d[k].live) k++;
    CHECK(fabsf(fx.d[k].pos[0] - 2.0f) < 1e-4f && fx.d[k].n[0] < -0.99f, "the scorch is on the wall (x %f)", fx.d[k].pos[0]);

    /* in the open: nothing within the 1 wu ray (1.5 wu above the floor, 5 wu from the wall): no decal (OpenCE: no hit, no else branch) */
    memset(&fx, 0, sizeof fx); fx_init(&fx);
    const float open[3] = { 0.0f, 0.0f, 1.5f };
    CHECK(!snap(open, down, SCORCH_BLAST_REACH_WU, at, n), "floor beyond the reach");
    CHECK(!snap(open, east, SCORCH_BLAST_REACH_WU, at, n), "wall beyond the reach");
    fx_explosion_at(&fx, open, 2.5f, NULL, n);
    CHECK(live_decals(&fx) == 0, "no scorch in the open");
    unsigned alive = 0; for (unsigned i = 0; i < FX_MAX; i++) alive += fx.p[i].life > 0.0f;   /* the flash, fire and smoke still play at the centre */
    CHECK(alive > 0, "the blast particles still play");

    /* the old entry: a scorch at the centre, lying flat, for the vehicle death blast that passes no decal and any caller that asked for one */
    memset(&fx, 0, sizeof fx); fx_init(&fx);
    fx_explosion_ex(&fx, open, 2.5f, 1);
    k = 0; while (k < FX_DECAL_MAX && !fx.d[k].live) k++;
    CHECK(live_decals(&fx) == 1 && fabsf(fx.d[k].pos[2] - 1.5f) < 1e-4f && fx.d[k].n[2] > 0.99f, "fx_explosion_ex keeps the centre scorch");
    memset(&fx, 0, sizeof fx); fx_init(&fx);
    fx_explosion_ex(&fx, open, 2.5f, 0);
    CHECK(live_decals(&fx) == 0, "fx_explosion_ex with decal 0: none");

    /* the tie: a panel flush with the world surface counts as struck at the longer reach too (0.01 wu as a fraction of THIS probe's length) */
    const float len = SCORCH_PROBE_BACK_WU + SCORCH_BLAST_REACH_WU;
    CHECK(!scorch_on_structure_tie(0.5f, 0.5f + 0.009f / len, 1.0f, 0.01f / len), "a panel 0.009 wu behind the surface still wins");
    CHECK(scorch_on_structure_tie(0.5f, 0.5f + 0.02f / len, 1.0f, 0.01f / len), "a panel 0.02 wu behind it does not");
    CHECK(scorch_on_structure(0.5f, 1.0f, 1.0f) && SCORCH_BLAST_REACH_WU == 1.0f, "the plain rule and the 1 wu reach");

    if (failures) { printf("%d failure(s)\n", failures); return 1; }
    printf("scorch snap test passed\n");
    return 0;
}
