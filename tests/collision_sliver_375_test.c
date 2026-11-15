/* #375 host test: hull() tests the far child at the exact crossing (OpenCE physics/collision_bsp.c collision_bsp_test_vector_recursive), so a
 * near-duplicate plane less than EPS behind a split no longer reads as a phantom wall.
 *   collision_sliver_375_test                                  synthetic trees only
 *   collision_sliver_375_test <d40f.dcc> <d40 vehicles.bin>    also her d40f tunnel spot: rays and a Warthog drive
 *   ... <d40h.dcc>                                             also the d40h trench ramp (#395): no ceiling over it, a Warthog climbs it in every lane
 * collision.c is included so the test can set the tree statics. Prints PASS / FAIL rows, exit 1 on a fail. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/collision.c"
#include "vehicle.h"

static int fails;
static void check(int ok, const char *what) { printf("%s %s\n", ok ? "PASS" : "FAIL", what); if (!ok) fails++; }

/* root: x = 10, back empty (leaf 0), front a node on x = d1 whose back is solid, front empty (leaf 1) */
static node_t syn_nodes[2];
static plane_t syn_planes[2] __attribute__((aligned(16)));
static float syn_ray(float d1, float radius) {
    syn_planes[0] = (plane_t){ 1, 0, 0, 10.0f };
    syn_planes[1] = (plane_t){ 1, 0, 0, d1 };
    syn_nodes[0] = (node_t){ 0, LEAF | 0, 1 };
    syn_nodes[1] = (node_t){ 1, NONE, LEAF | 1 };
    nodes = syn_nodes; planes = syn_planes; node_count = 2; plane_count = 2; sheet_count = 0;
    float a[3] = { 9, 0, 0 }, b[3] = { 12, 0, 0 }; coll_trace_t t;
    coll_trace(a, b, radius, &t);
    return a[0] + (b[0] - a[0]) * t.fraction;
}

static vehicle_defs_t defs;
static int bsp_trace(void *ctx, const float a[3], const float b[3], float radius, vehicle_hit_t *out) {
    (void)ctx; coll_trace_t t;
    int hit = coll_trace(a, b, radius, &t);
    out->fraction = t.fraction; memcpy(out->normal, t.normal, 12); out->material = t.material;
    return hit;
}
/* #395: the d40h trench ramp (plane 837, 31 deg; lip planes 1181 / 1308 cross 0.0004-0.0017 wu apart over it): a Warthog from the trench floor at
 * full speed climbs it and its centre of mass gets past x 921 (over the gap to the landing) */
static int ramp_drive(int wpl, float y) {
    vehicle_world_t w = { bsp_trace, NULL };
    static vehicles_t vs; vehicles_init(&vs);
    const float pos[3] = { 899.5f, y, 49.5f }, rot[3] = { 0, 0, 0 };
    int vi = vehicle_create(&vs, &defs, &w, wpl, pos, rot, 0);
    if (vi < 0) return -1;
    vehicle_t *v = &vs.v[vi];
    for (int i = 0; i < 90; i++) vehicles_update(&vs, &defs, &w, NULL, NULL);
    v->vel[0] = 0.25f; v->at_rest = 0;
    vehicle_control_t ctl[VEHICLE_MAX]; memset(ctl, 0, sizeof ctl);
    v->driver = 0; ctl[vi].facing[0] = 1.0f; ctl[vi].throttle_i = 1.0f;
    for (int i = 0; i < 300; i++) {
        vehicles_update(&vs, &defs, &w, ctl, NULL);
        if (v->com[0] > 921.0f) return 1;
    }
    return 0;
}

/* her pose (POS 249.21 -8.04 121.03, yaw 6.63 deg): start `back` wu behind it on the floor, full stick; 1 = the centre of mass gets 8 wu past */
static int drive(int wpl, float yaw, float back) {
    const float sx = 249.21f, sy = -8.04f, sz = 121.03f, fx = cosf(yaw), fy = sinf(yaw);
    float a[3] = { sx - back * fx, sy - back * fy, sz + 1.0f }, b[3] = { a[0], a[1], sz - 2.0f }; coll_trace_t t;
    if (!coll_trace(a, b, 0.0f, &t) || t.normal[2] < 0.6f) return -1;
    vehicle_world_t w = { bsp_trace, NULL };
    static vehicles_t vs; vehicles_init(&vs);
    const float pos[3] = { a[0], a[1], a[2] + (b[2] - a[2]) * t.fraction + 0.6f }, rot[3] = { yaw, 0, 0 };
    int vi = vehicle_create(&vs, &defs, &w, wpl, pos, rot, 0);
    if (vi < 0) return -1;
    vehicle_t *v = &vs.v[vi];
    for (int i = 0; i < 90; i++) vehicles_update(&vs, &defs, &w, NULL, NULL);
    vehicle_control_t ctl[VEHICLE_MAX]; memset(ctl, 0, sizeof ctl);
    v->driver = 0; ctl[vi].facing[0] = fx; ctl[vi].facing[1] = fy; ctl[vi].throttle_i = 1.0f;
    for (int i = 0; i < 600; i++) {
        vehicles_update(&vs, &defs, &w, ctl, NULL);
        if ((v->com[0] - sx) * fx + (v->com[1] - sy) * fy > 8.0f) return 1;
    }
    return 0;
}

int main(int argc, char **argv) {
    setvbuf(stdout, NULL, _IONBF, 0);
    check(syn_ray(9.9996f, 0.0f) > 11.99f, "sliver 0.0004 behind the split: the ray goes through (was a hit at x 10)");
    check(syn_ray(9.9996f, 0.5f) > 11.99f, "sliver, sphere 0.5: goes through");
    check(fabsf(syn_ray(10.5f, 0.0f) - 10.0f) < 0.01f, "a real 0.5 wu slab behind the split: still hit at x 10");
    check(fabsf(syn_ray(10.001f, 0.0f) - 10.0f) < 0.01f, "a real 0.001 wu slab (thinner than EPS): still hit at x 10");
    check(fabsf(syn_ray(10.5f, 0.5f) - 9.5f) < 0.01f, "real slab, sphere 0.5: stops a radius short");
    check(syn_ray(9.999f, 0.0f) > 11.99f, "#395: near-duplicate 0.001 behind the split (d40h 1181 / 1308 class): the ray goes through");
    check(syn_ray(9.9985f, 0.0f) > 11.99f, "#395: near-duplicate 0.0015 behind the split: the ray goes through");
    if (argc > 2) {
        if (coll_load(argv[1])) { check(0, "load d40f.dcc"); return 1; }
        for (float y = -7.0f; y <= -2.0f; y += 1.0f) {
            float a[3] = { 250.5f, y, 120.0f }, b[3] = { 254.0f, y, 120.0f }; coll_trace_t t; char what[96];
            snprintf(what, sizeof what, "d40f tunnel ray at y %.0f z 120: no wall at x 251-252.5", y);
            check(!coll_trace_vision(a, b, &t), what);
        }
        FILE *f = fopen(argv[2], "rb"); if (!f) { check(0, "open vehicles.bin"); return 1; }
        fseek(f, 0, SEEK_END); size_t n = (size_t)ftell(f); fseek(f, 0, SEEK_SET);
        void *buf = malloc(n); if (fread(buf, 1, n, f) != n) { check(0, "read vehicles.bin"); return 1; } fclose(f);
        if (vehicles_load(&defs, buf, n) != VEHICLE_LOAD_OK) { check(0, "load vehicles.bin"); return 1; }
        int wpl = -1;
        for (unsigned i = 0; i < defs.placement_count && wpl < 0; i++) if (defs.types[defs.placements[i].type].vehicle_type == 1) wpl = (int)i;
        check(wpl >= 0, "a Warthog placement in d40");
        const float yaws[] = { 0.2f, 0.347f, 0.5f, 0.7f }, backs[] = { 4.0f, 8.0f };
        for (unsigned y = 0; y < 4 && wpl >= 0; y++) for (unsigned k = 0; k < 2; k++) {
            char what[96]; snprintf(what, sizeof what, "Warthog at her d40f pose, yaw %.3f, %.0f wu run-up: drives through", yaws[y], backs[k]);
            check(drive(wpl, yaws[y], backs[k]) == 1, what);
        }
    }
    if (argc > 3 && argv[3][0]) {   /* #395: the d40h trench ramp (needs the vehicles of argv[2], loaded above) */
        if (coll_load(argv[3])) { check(0, "load d40h.dcc"); return 1; }
        for (float y = -5.4f; y <= -2.59f; y += 0.4f) {
            int clear = 1;
            for (float x = 915.0f; x <= 916.21f; x += 0.1f) {
                const float zf = 48.048f + (x - 915.0f) * 0.6035f;   /* plane 837 */
                float a[3] = { x, y, zf + 0.02f }, b[3] = { x, y, zf + 0.6f }; coll_trace_t t;
                if (coll_trace(a, b, 0.0f, &t) && t.fraction < 1.0f) clear = 0;
            }
            char what[96]; snprintf(what, sizeof what, "d40h ramp, lane y %.1f: no ceiling within 0.6 wu over x 915-916.2", y);
            check(clear, what);
        }
        int wpl = -1;
        for (unsigned i = 0; i < defs.placement_count && wpl < 0; i++) if (defs.types[defs.placements[i].type].vehicle_type == 1) wpl = (int)i;
        for (float y = -5.0f; y <= -2.99f; y += 0.5f) {
            char what[96]; snprintf(what, sizeof what, "Warthog up the d40h ramp, lane y %.1f: over the lip and the gap", y);
            check(wpl >= 0 && ramp_drive(wpl, y) == 1, what);
        }
    }
    printf("%d fails\n", fails);
    return fails ? 1 : 0;
}
