/* Host timing proxy and real-BSP check for src/vehicle.c (vehicles spec D13 / P-B2): the Warthog placements of a30 settle on the real collision BSP.
 *   vehicle_timing <vehicles.bin> <bsp.dcc> <bsp bit>
 * Prints, never asserts a time: traces per tick, host ms per tick and per coll_trace, and the estimated DC cost for 1 and 2 awake vehicles
 * (host ms scaled by DC_SLOWDOWN, a rough guess the user replaces with a measurement; the Dreamcast has no profile yet).  Asserts only that
 * every placement of that BSP ends up resting on the ground it was dropped on, and stays level.  The 16 fps frame runs 2 ticks (D13). */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "collision.h"
#include "vehicle.h"

#define DC_SLOWDOWN 25.0   /* HYPOTHESIS: SH4 200 MHz vs a host core, for BSP descents; replace with a measurement */

static long traces;
static int w_trace(void *ctx, const float a[3], const float b[3], float radius, vehicle_hit_t *out) {
    (void)ctx;
    traces++;
    coll_trace_t t;
    int hit = coll_trace(a, b, radius, &t);
    out->fraction = t.fraction;
    memcpy(out->normal, t.normal, 12);
    out->material = t.material;
    return hit;
}

#ifdef _WIN32
#include <windows.h>
static double now_ms(void) {
    LARGE_INTEGER f, c;
    QueryPerformanceFrequency(&f);
    QueryPerformanceCounter(&c);
    return 1000.0 * (double)c.QuadPart / (double)f.QuadPart;
}
#else
static double now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1000.0 + ts.tv_nsec / 1.0e6;
}
#endif

/* A placement with no ground within the create drop distance is a carried one (the Pelican airlift, phase C): nothing to settle on. */
static int has_ground(const vehicle_defs_t *defs, const dcvh_placement_t *pl) {
    float a[3] = { pl->pos[0], pl->pos[1], pl->pos[2] + defs->types[pl->type].bounding_radius * 0.5f };
    float b[3] = { a[0], a[1], a[2] - VEHICLE_DROP_MAX };
    vehicle_hit_t h;
    return w_trace(NULL, a, b, 0.0f, &h) && h.fraction < 1.0f;
}

int main(int argc, char **argv) {
    if (argc < 4) { printf("usage: vehicle_timing <vehicles.bin> <bsp.dcc> <bsp bit>\n"); return 2; }
    FILE *f = fopen(argv[1], "rb");
    if (!f) return 2;
    fseek(f, 0, SEEK_END);
    size_t size = (size_t)ftell(f);
    fseek(f, 0, SEEK_SET);
    void *blob = malloc(size + 16);
    if (fread(blob, 1, size, f) != size) return 2;
    fclose(f);
    vehicle_defs_t defs;
    if (vehicles_load(&defs, blob, size) != VEHICLE_LOAD_OK) { printf("vehicles_load failed\n"); return 2; }
    if (coll_load(argv[2])) { printf("coll_load %s failed\n", argv[2]); return 2; }
    unsigned bit = (unsigned)atoi(argv[3]);
    vehicle_world_t world = { w_trace, NULL };
    int failures = 0, tested = 0, carried = 0;   /* carried: no ground (2026-10-30: a30_b has no grounded Warthog left, test_jeep_2 is never created; jeep2 / jeep3 hang under a Pelican) */
    double ms_per_trace_sum = 0, traces_per_tick_max = 0, ms_per_tick_max = 0;
    for (unsigned pi = 0; pi < defs.placement_count; pi++) {
        const dcvh_placement_t *pl = &defs.placements[pi];
        if (defs.types[pl->type].vehicle_type != 1 || !(pl->bsp_mask & bit) || (pl->bsp_mask == 0xFFFF)) continue;
        if (!has_ground(&defs, pl)) {
            printf("placement %2u (name %3d): no ground within %.0f wu below %.2f %.2f %.2f, skipped (a carried vehicle)\n", pi, pl->name_index, VEHICLE_DROP_MAX,
                   pl->pos[0], pl->pos[1], pl->pos[2]);
            carried++; continue;
        }
        vehicles_t vs;
        vehicles_init(&vs);
        int vi = vehicle_create(&vs, &defs, &world, (int)pi, NULL, NULL, 0);
        vehicle_t *v = &vs.v[vi];
        float start[3] = { v->com[0], v->com[1], v->com[2] };
        traces = 0;
        double t0 = now_ms();
        int rest_tick = -1, ticks = 900;
        for (int i = 0; i < ticks; i++) {
            vehicles_update(&vs, &defs, &world, NULL, NULL);
            if (v->at_rest && v->stop_time == 0 && rest_tick < 0) { rest_tick = i + 1; break; }
        }
        double ms = now_ms() - t0;
        int ran = rest_tick > 0 ? rest_tick : ticks;
        double per_tick_traces = (double)traces / ran;
        printf("placement %2u (name %3d): start com %.2f %.2f %.2f -> %.2f %.2f %.2f, rest after %d ticks, up.z %.4f, %.1f traces/tick, %.4f ms/tick host\n", pi,
               pl->name_index, start[0], start[1], start[2], v->com[0], v->com[1], v->com[2], rest_tick, v->up[2], per_tick_traces, ms / ran);
        tested++;
        if (rest_tick < 0) { printf("  FAIL: never came to rest\n"); failures++; }
        if (fabsf(v->com[2] - start[2]) > 1.5f) { printf("  FAIL: moved %.2f in z (fell through or was thrown)\n", v->com[2] - start[2]); failures++; }
        if (v->up[2] < 0.7f) { printf("  FAIL: not upright\n"); failures++; }
        if (rest_tick > 0 && v->ground_points < 3) { printf("  FAIL: rest with %d ground points\n", v->ground_points); failures++; }
        if (per_tick_traces > traces_per_tick_max) traces_per_tick_max = per_tick_traces;
        if (ms / ran > ms_per_tick_max) ms_per_tick_max = ms / ran;
    }
    /* a driven Warthog, for the steady cost: the first placement of this BSP, full throttle straight ahead for 5 s */
    for (unsigned pi = 0; pi < defs.placement_count; pi++) {
        const dcvh_placement_t *pl = &defs.placements[pi];
        if (defs.types[pl->type].vehicle_type != 1 || !(pl->bsp_mask & bit) || (pl->bsp_mask == 0xFFFF) || !has_ground(&defs, pl)) continue;
        vehicles_t vs;
        vehicles_init(&vs);
        int vi = vehicle_create(&vs, &defs, &world, (int)pi, NULL, NULL, 0);
        vehicle_t *v = &vs.v[vi];
        vehicle_control_t ctl[VEHICLE_MAX];
        memset(ctl, 0, sizeof(ctl));
        for (int i = 0; i < 300; i++) vehicles_update(&vs, &defs, &world, NULL, NULL);
        v->driver = 0;
        ctl[vi].throttle_i = 1.0f;
        ctl[vi].facing[0] = v->forward[0]; ctl[vi].facing[1] = v->forward[1];
        traces = 0;
        double t0 = now_ms();
        int bad = 0;
        long worst = 0;
        for (int i = 0; i < 150; i++) {
            long before = traces;
            vehicles_update(&vs, &defs, &world, ctl, NULL);
            if (traces - before > worst) worst = traces - before;
            if (!isfinite(v->com[0]) || !isfinite(v->com[2])) bad = 1;
        }
        double ms = now_ms() - t0;
        double per_trace = traces ? ms / traces : 0;
        printf("driven (placement %u): %.1f traces/tick (max %ld), %.4f ms/tick host, %.5f ms per coll_trace host, moved %.1f wu\n", pi, (double)traces / 150, worst,
               ms / 150, per_trace, sqrt(pow(v->com[0] - pl->pos[0], 2) + pow(v->com[1] - pl->pos[1], 2)));
        printf("  estimate on the Dreamcast (x%.0f HYPOTHESIS): %.2f ms per tick, so %.1f ms per 16 fps frame (2 ticks) for ONE awake vehicle, %.1f ms for two\n",
               DC_SLOWDOWN, ms / 150 * DC_SLOWDOWN, 2 * ms / 150 * DC_SLOWDOWN, 4 * ms / 150 * DC_SLOWDOWN);
        /* P-B6 gate proxy (D13): one 16 fps frame is 2 ticks; the budget covers the driven vehicle plus one other at their worst tick */
        printf("  trace budget %d per frame: driven %ld/tick x 2 ticks = %ld, two awake at the worst tick %ld x 4 = %ld -> %s\n", VEHICLE_TRACE_BUDGET, worst, 2 * worst,
               worst, 4 * worst, 4 * worst <= VEHICLE_TRACE_BUDGET ? "both fit whole" : "the unoccupied one holds its pose when the frame is over budget");
        ms_per_trace_sum = per_trace;
        if (bad) { printf("  FAIL: non-finite state\n"); failures++; }
        if (worst > 34) { printf("  FAIL: %ld traces in one tick\n", worst); failures++; }
        break;
    }
    (void)ms_per_trace_sum; (void)traces_per_tick_max; (void)ms_per_tick_max;
    printf("%d placements tested on %s, %d failures\n", tested, argv[2], failures);
    printf(failures || (!tested && !carried) ? "FAILED\n" : "ok\n");
    return failures || (!tested && !carried);
}
