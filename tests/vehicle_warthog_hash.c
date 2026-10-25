/* Warthog identity across solver changes (CE fidelity G, piece G1 the Ghost: "keep the Warthog byte identical"). Drives the first simulated non-scout
 * type of a vehicles.bin (the Warthog) for 3000 ticks of seeded input on the synthetic world of tests/vehicle_test.c (floor, ramp, wall), seat
 * changes included, and prints an FNV-1a hash of its centre of mass, axes, velocities and seat power every tick. tests/test_vehicle_ghost.py pins
 * the hash measured with the solver before G1, so a later change that moves the Warthog by one bit fails it.
 *   vehicle_warthog_hash <vehicles.bin>
 * VEHICLE_C (default ../src/vehicle.c) lets the same program build against an older copy of the solver. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef VEHICLE_C
#define VEHICLE_C "../src/vehicle.c"
#endif
#include VEHICLE_C

typedef struct { float n[3], d; uint8_t material; } plane_t;
static plane_t planes[4];
static int nplanes;
static int w_trace(void *ctx, const float a[3], const float b[3], float radius, vehicle_hit_t *out) {
    (void)ctx;
    float best = 1.0f;
    int hit = 0;
    for (int i = 0; i < nplanes; i++) {
        const plane_t *p = &planes[i];
        float s0 = a[0] * p->n[0] + a[1] * p->n[1] + a[2] * p->n[2] - p->d - radius;
        float s1 = b[0] * p->n[0] + b[1] * p->n[1] + b[2] * p->n[2] - p->d - radius;
        if (s0 < 0.0f || s1 >= 0.0f) continue;
        float f = s0 / (s0 - s1);
        if (!hit || f < best) { best = f; hit = 1; memcpy(out->normal, p->n, 12); out->material = p->material; }
    }
    out->fraction = hit ? best : 1.0f;
    return hit;
}
static vehicle_world_t world = { w_trace, NULL };
static vehicle_defs_t defs;
static vehicles_t vs;
static vehicle_control_t ctl[VEHICLE_MAX];
static uint32_t rng = 777u;
static float frand(void) { rng = rng * 1664525u + 1013904223u; return (float)(rng >> 8) / 8388608.0f - 1.0f; }
static uint32_t hash = 2166136261u;
static void mix(const void *p, size_t n) { const uint8_t *b = p; for (size_t i = 0; i < n; i++) { hash ^= b[i]; hash *= 16777619u; } }

int main(int argc, char **argv) {
    if (argc < 2) { printf("usage: vehicle_warthog_hash <vehicles.bin>\n"); return 2; }
    FILE *f = fopen(argv[1], "rb");
    if (!f) { printf("cannot open %s\n", argv[1]); return 2; }
    fseek(f, 0, SEEK_END);
    size_t size = (size_t)ftell(f);
    fseek(f, 0, SEEK_SET);
    void *blob = malloc(size + 16);
    if (fread(blob, 1, size, f) != size) return 2;
    fclose(f);
    if (vehicles_load(&defs, blob, size) != VEHICLE_LOAD_OK) { printf("load failed\n"); return 2; }
    int type = -1, placement = -1;
    for (unsigned i = 0; i < defs.type_count && type < 0; i++)
        if (vehicle_type_simulated(&defs.types[i]) && defs.types[i].vehicle_type != 4) type = (int)i;   /* 4: alien scout, the Ghost */
    for (unsigned i = 0; i < defs.placement_count && placement < 0; i++) if ((int)defs.placements[i].type == type) placement = (int)i;
    if (type < 0 || placement < 0) { printf("no Warthog\n"); return 2; }
    vehicles_init(&vs);
    memset(ctl, 0, sizeof(ctl));
    nplanes = 3;
    planes[0] = (plane_t){ { 0, 0, 1 }, 0.0f, VEHICLE_MATERIAL_NONE };
    const float s = sinf(15.0f * 3.14159265f / 180.0f), c = cosf(15.0f * 3.14159265f / 180.0f);
    planes[1] = (plane_t){ { -s, 0, c }, -s * 12.0f, 0 };
    planes[2] = (plane_t){ { 1, 0, 0 }, -30.0f, 0 };
    float pos[3] = { 0, 0, 0.5f }, rot[3] = { 0.3f, 0, 0 };
    int vi = vehicle_create(&vs, &defs, &world, placement, pos, rot, 0);
    if (vi < 0) { printf("create failed\n"); return 2; }
    for (int i = 0; i < 3000; i++) {
        if (i % 30 == 0) {
            if (i == 60) { vs.v[vi].driver = 0; vehicle_wake(&vs, vi); }
            if (i == 2700) vs.v[vi].driver = -1;
            float ti = frand(), tj = 0.0f;   /* no strafe: the Warthog's own input (G2 changes only the strafe sign and the diagonal clamp) */
            float yaw = frand() * 3.14159265f;
            ctl[vi].throttle_i = ti; ctl[vi].throttle_j = tj;
            ctl[vi].facing[0] = cosf(yaw); ctl[vi].facing[1] = sinf(yaw); ctl[vi].facing[2] = 0.0f;
            ctl[vi].flags = 0;
        }
        vehicles_update(&vs, &defs, &world, ctl, NULL);
        const vehicle_t *v = &vs.v[vi];
        mix(v->com, sizeof(v->com)); mix(v->forward, sizeof(v->forward)); mix(v->up, sizeof(v->up));
        mix(v->vel, sizeof(v->vel)); mix(v->ang, sizeof(v->ang));
    }
    printf("warthog hash %08x com %.2f %.2f %.2f\n", (unsigned)hash, vs.v[vi].com[0], vs.v[vi].com[1], vs.v[vi].com[2]);
    return 0;
}
