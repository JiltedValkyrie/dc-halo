/* The spawn lanes on the real collision: ffsr_plan (the decision level.c firefight_lanes_build makes) for every BSP arena row and every OUTPOST contract piece whose .dcc is built.
 *   outpost_lanes_real_test <assets_build dir> <tools/assets/outpost_arenas dir>
 * Prints the table (lanes of 24, or why the old baked spots stay); pins the four free play arenas. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "firefight.h"
#include "firefight_arenas.h"
#include "firefight_arena_file.h"
#include "collision.h"
#include "outpost_lanes.h"

static int failures;
#define CHECK(c, ...) do { if (!(c)) { failures++; printf("FAIL: " __VA_ARGS__); printf("\n"); } } while (0)

static float ground(void *user, float x, float y, float zc) {
    (void)user;
    const float a[3] = { x, y, zc + 25.0f }, b[3] = { x, y, zc - 40.0f };
    coll_trace_t t;
    if (!coll_trace_vision(a, b, &t) || t.fraction <= 0.0f) return FFSR_NO_GROUND;
    return a[2] + (b[2] - a[2]) * t.fraction;
}
static int sweep(void *user, const float a[3], const float b[3]) {
    (void)user;
    coll_trace_t t;
    return !(coll_trace(a, b, FFSR_SWEEP_R, &t) && t.fraction < 1.0f);
}
static float cs[FFSR_ANGLES], sn[FFSR_ANGLES];
static const char *why_text[4] = { "lanes", "room: no barrier", "no memory", "too few lanes" };

/* returns the lane count in use, -1 when the collision is not built */
static int run(const char *root, const ff_bsp_arena_t *a, const char *label, unsigned *joined_total) {
    char path[512];
    snprintf(path, sizeof(path), "%s/%s/bsp/%s.dcc", root, a->map, a->bsp);
    if (coll_load(path) != 0) return -1;
    const int n = a->barrier && a->radius <= FFSR_GRID_MAX_RADIUS ? ffsr_grid_n(a->radius) : 0;   /* level.c: no grid for a room or an arena too wide for one */
    int16_t *zc = n ? malloc((size_t)n * (size_t)n * sizeof(int16_t)) : NULL;
    uint8_t *reach = n ? malloc((size_t)n * (size_t)n) : NULL;
    ffsr_lanes_t lanes;
    int why = 0;
    const unsigned count = ffsr_plan(&lanes, a->centre[0], a->centre[1], a->centre[2], a->radius, a->barrier, a->starts, a->start_count, ground, sweep, NULL, cs, sn, zc, reach, &why);
    unsigned reached = 0;
    if (reach && why != 1) for (int i = 0; i < n * n; i++) reached += reach[i];
    float zmin = 1e30f, zmax = -1e30f;
    for (unsigned k = 0; k < count; k++) { if (lanes.p[k][2] < zmin) zmin = lanes.p[k][2]; if (lanes.p[k][2] > zmax) zmax = lanes.p[k][2]; }
    printf("%-14s %-4s %-24s barrier %d: %2u of %d lanes (%s)%s; play area %u cells", label, a->map, a->bsp, a->barrier, count, FFSR_ANGLES, why_text[why],
           why == 3 ? " -> baked spots" : "", reached);
    if (count) printf(", lane ground %.1f .. %.1f (arena %.1f)", zmin, zmax, a->centre[2]);
    printf("\n");
    for (unsigned k = 0; k < count; k++) CHECK(fabsf(lanes.p[k][2] - a->centre[2]) <= FFSR_Z_BAND, "%s lane %u ground", label, k);
    free(zc); free(reach);
    coll_free();
    if (joined_total) *joined_total += count;
    return (int)count;
}

int main(int argc, char **argv) {
    const char *root = argc > 1 ? argv[1] : "assets_build", *pieces = argc > 2 ? argv[2] : "tools/assets/outpost_arenas";
    for (unsigned k = 0; k < FFSR_ANGLES; k++) { cs[k] = cosf((float)k * (6.2831853f / FFSR_ANGLES)); sn[k] = sinf((float)k * (6.2831853f / FFSR_ANGLES)); }
    static const int pinned[4] = { 17, 11, 13, 15 };   /* BEACHHEAD, HIGH GROUND, ICEFALL, WHITEOUT */   /* measured with the connectivity check (lanes of 24, the number printed in the table) */
    int ran = 0;
    for (unsigned ai = 0; ai < 4; ai++) {
        const ff_bsp_arena_t *a = &ff_bsp_arenas[ai];
        const int count = run(root, a, a->name, NULL);
        if (count < 0) { printf("skip %s %s: collision not built\n", a->map, a->name); continue; }
        ran++;
        CHECK(count == pinned[ai], "%s: %d lanes, pinned %d", a->name, count, pinned[ai]);
    }
    for (unsigned ai = 4; ai < FF_BSP_ARENA_COUNT; ai++) {   /* the rest of the table (the Halo 2 stand-ins): printed, not pinned */
        const ff_bsp_arena_t *a = &ff_bsp_arenas[ai];
        if (run(root, a, a->name, NULL) < 0) printf("skip %s %s: collision not built\n", a->map, a->name);
    }
    static const char *const maps[] = { "a10", "a30", "a50", "b30", "b40", "c10", "c20", "c40", "d20", "d40" };
    static ffaf_piece_t piece;
    for (unsigned m = 0; m < sizeof(maps) / sizeof(maps[0]); m++) {
        char file[512];
        snprintf(file, sizeof(file), "%s/%s.bin", pieces, maps[m]);
        for (int contract = 1; contract <= FFAF_CONTRACTS; contract++) {
            if (ffaf_load(file, contract, &piece) != FFAF_OK) continue;
            char label[40];
            snprintf(label, sizeof(label), "contract %d", contract);
            if (run(root, &piece.arena, label, NULL) < 0) printf("skip %s %s: collision not built\n", maps[m], label);
        }
    }
    printf("%d free play arenas run, %d failures\n", ran, failures);
    return failures != 0;
}
