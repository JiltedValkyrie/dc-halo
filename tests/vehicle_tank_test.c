/* Host test for 9c P5b: the human tank (the b40 Scorpion) in the runtime solver (OpenCE units/vehicles.c :1877 update_human_tank_physics, vehicle_update :2600-2616 the tank turn).
 *   vehicle_tank_test <b40 vehicles.bin>   (tests/test_vehicle.py passes the built assets_build/b40/vehicles.bin; skipped without it)
 * vehicle.c is included, not linked, as tests/vehicle_test.c does. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/vehicle.c"

static int failures, checks;
#define CHECK(cond, ...) do { checks++; if (!(cond)) { failures++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static vehicle_defs_t defs;
static vehicles_t vs;
static vehicle_control_t ctl[VEHICLE_MAX];

static int w_trace(void *ctx, const float a[3], const float b[3], float radius, vehicle_hit_t *out) {   /* a flat floor at z = 0 */
    (void)ctx;
    const float s0 = a[2] - radius, s1 = b[2] - radius;
    if (s0 < 0.0f || s1 >= 0.0f) { out->fraction = 1.0f; return 0; }
    out->fraction = s0 / (s0 - s1);
    out->normal[0] = out->normal[1] = 0.0f; out->normal[2] = 1.0f; out->material = VEHICLE_MATERIAL_NONE;
    return 1;
}
static const vehicle_world_t world = { w_trace, NULL };

int main(int argc, char **argv) {
    if (argc < 2) { printf("usage: vehicle_tank_test <vehicles.bin>\n"); return 2; }
    FILE *f = fopen(argv[1], "rb");
    if (!f) { printf("cannot open %s\n", argv[1]); return 2; }
    fseek(f, 0, SEEK_END);
    const size_t size = (size_t)ftell(f);
    fseek(f, 0, SEEK_SET);
    void *blob = malloc(size + 16);
    if (!blob || fread(blob, 1, size, f) != size) return 2;
    fclose(f);
    if (vehicles_load(&defs, blob, size) != VEHICLE_LOAD_OK) { printf("load failed\n"); return 2; }
    int tank_type = -1, placement = -1;
    for (unsigned t = 0; t < defs.type_count; t++) if (defs.types[t].vehicle_type == DCVH_VEHICLE_HUMAN_TANK) tank_type = (int)t;
    CHECK(tank_type >= 0, "the b40 palette has a human tank");
    if (tank_type < 0) { printf("%d checks, %d failures\n", checks, failures); return 1; }
    const dcvh_type_t *t = &defs.types[tank_type];
    CHECK(t->powered_count == 2 && vehicle_type_simulated(t), "the Scorpion has two powered tread points and is simulated (%u)", t->powered_count);
    for (unsigned i = 0; i < defs.placement_count; i++) if (defs.placements[i].type == (unsigned)tank_type) placement = (int)i;
    CHECK(placement >= 0, "a Scorpion placement");
    vehicles_init(&vs);
    float pos[3] = { 0, 0, 0 }, rot[3] = { 0, 0, 0 };
    const int vi = vehicle_create(&vs, &defs, &world, placement, pos, rot, 0);
    CHECK(vi >= 0, "created");
    vehicle_t *v = &vs.v[vi];
    for (int i = 0; i < 120; i++) vehicles_update(&vs, &defs, &world, ctl, NULL);   /* settle */
    const float z0 = v->com[2], x0 = v->com[0];
    CHECK(isfinite(z0) && z0 > 0.0f && z0 < 4.0f, "it rests on the floor (com z %.3f)", z0);
    /* drive forward: a player in the driver seat, full throttle, facing ahead */
    v->driver = 0;
    ctl[vi].throttle_i = 1.0f; ctl[vi].facing[0] = v->forward[0]; ctl[vi].facing[1] = v->forward[1]; ctl[vi].facing[2] = 0.0f;
    for (int i = 0; i < 150; i++) vehicles_update(&vs, &defs, &world, ctl, NULL);
    const float dx = v->com[0] - x0;
    CHECK(dx > 2.0f && fabsf(v->com[1]) < 0.5f * dx, "full throttle drives it forward (%.2f wu, side %.2f)", dx, v->com[1]);
    CHECK(fabsf(v->turn) < 1e-3f, "facing ahead: no tread difference (turn %.5f)", v->turn);
    CHECK(v->speed > 0.0f && v->speed <= t->max_fwd + 1e-6f, "speed within the maximum (%.4f of %.4f)", v->speed, t->max_fwd);
    /* steer: face 90 degrees left; the turn is a tread speed, PIN(angle * 2 / pi, -1, 1) * max_fwd (vehicle_update :2611) */
    const float yaw0 = atan2f(v->forward[1], v->forward[0]);
    ctl[vi].facing[0] = -v->forward[1]; ctl[vi].facing[1] = v->forward[0];
    for (int i = 0; i < 30; i++) vehicles_update(&vs, &defs, &world, ctl, NULL);
    float dyaw = atan2f(v->forward[1], v->forward[0]) - yaw0;
    if (dyaw > 3.14159265f) dyaw -= 6.2831853f;
    if (dyaw < -3.14159265f) dyaw += 6.2831853f;
    CHECK(v->turn > 0.0f && v->turn <= t->max_fwd + 1e-6f && dyaw > 0.05f, "a left facing turns it left (turn %.4f, yaw %.3f rad)", v->turn, dyaw);
    /* standing: the turn seeks back to 0 */
    ctl[vi].throttle_i = 0.0f;
    for (int i = 0; i < 600; i++) vehicles_update(&vs, &defs, &world, ctl, NULL);
    CHECK(fabsf(v->speed) < 1e-4f && fabsf(v->turn) < 1e-3f, "no throttle: it stops and the treads stop (speed %.5f, turn %.5f)", v->speed, v->turn);
    printf("%d checks, %d failures\n", checks, failures);
    printf(failures ? "FAILED\n" : "ok\n");
    return failures ? 1 : 0;
}
