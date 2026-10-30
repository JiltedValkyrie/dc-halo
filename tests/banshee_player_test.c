/* Host test (dc-halo-vehicles, 2026-10-30): the player flies the Banshee (src/vehicle.c player_fighter_pass) over the REAL c40 vehicles.bin.
 *   banshee_player_test <c40 vehicles.bin> <name index of ban_plat1_a>
 * Proves: a Banshee whose driver seat the player holds seeks the throttle's speed to the tag's maximum forward speed, turns toward the look vector and flies along its forward; with
 * zero throttle it coasts to a stop and hovers; when the player leaves it falls (VEH_PILOT_LOST, z drops). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/vehicle.c"

static int failed;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); failed = 1; } } while (0)

static int none_trace(void *ctx, const float a[3], const float b[3], float radius, vehicle_hit_t *out) { (void)ctx; (void)a; (void)b; (void)radius; (void)out; return 0; }
static const vehicle_world_t world = { none_trace, NULL };

static void *slurp(const char *path, size_t *size) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END); *size = (size_t)ftell(f); fseek(f, 0, SEEK_SET);
    void *p = malloc(*size + 64);
    if (fread(p, 1, *size, f) != *size) return NULL;
    fclose(f);
    return p;
}

int main(int argc, char **argv) {
    if (argc < 3) { fprintf(stderr, "usage: banshee_player_test <vehicles.bin> <name index>\n"); return 2; }
    size_t size;
    void *blob = slurp(argv[1], &size);
    static vehicle_defs_t defs;
    static vehicles_t vs;
    static vehicle_marker_t markers[8 * VEHICLE_MAX_SEATS];
    if (!blob || vehicles_load(&defs, blob, size) != VEHICLE_LOAD_OK) { fprintf(stderr, "cannot load vehicles.bin\n"); return 2; }
    defs.seat_markers = markers;
    vehicles_init(&vs);
    int placement = -1;
    for (unsigned pi = 0; pi < defs.placement_count; pi++) if (defs.placements[pi].name_index == atoi(argv[2])) placement = (int)pi;
    CHECK(placement >= 0, "no placement");
    if (placement < 0) return 1;
    const int vi = vehicle_create(&vs, &defs, &world, placement, NULL, NULL, 0);
    CHECK(vi >= 0, "vehicle_create %d", vi);
    if (vi < 0) return 1;
    vehicle_t *v = &vs.v[vi];
    const dcvh_type_t *t = &defs.types[v->type];
    CHECK(t->vehicle_type == 5 && !(t->type_flags & DCVH_TYPE_PHYS_OLD), "the placement is a new-law alien fighter");
    const int seat = vehicle_driver_seat(&defs, (int)v->type);
    CHECK(seat >= 0 && vehicle_enter(&vs, &defs, vi, seat, 0) != 0, "the player takes the driver seat");
    CHECK(v->driver == 0, "driver is the player");
    static vehicle_control_t ctl[VEHICLE_MAX];
    const float start[3] = { v->com[0], v->com[1], v->com[2] };
    /* 1. full throttle toward +x, 200 ticks: the ship turns, reaches the top speed and flies */
    ctl[vi].throttle_i = 1.0f; ctl[vi].facing[0] = 1.0f;
    for (int k = 0; k < 200; k++) vehicles_update(&vs, &defs, &world, ctl, NULL);
    CHECK(fabsf(v->speed - t->max_fwd) < 1.0e-4f, "speed %.4f max %.4f", (double)v->speed, (double)t->max_fwd);
    CHECK(v->forward[0] > 0.999f, "turned to the look vector: forward x %.3f", (double)v->forward[0]);
    const float dx = v->com[0] - start[0], dy = v->com[1] - start[1], dz = v->com[2] - start[2];
    CHECK(sqrtf(dx * dx + dy * dy + dz * dz) > 25.0f, "flew %.1f wu", (double)sqrtf(dx * dx + dy * dy + dz * dz));
    CHECK(!(v->flags & VEH_F_DEAD) && v->pilot == VEH_PILOT_NONE, "no AI pilot, alive");
    /* 2. look to +y: the forward follows, the ship keeps flying */
    ctl[vi].facing[0] = 0.0f; ctl[vi].facing[1] = 1.0f;
    for (int k = 0; k < 120; k++) vehicles_update(&vs, &defs, &world, ctl, NULL);
    CHECK(v->forward[1] > 0.99f, "turned to +y: forward y %.3f", (double)v->forward[1]);
    /* 3. zero throttle: it coasts to a stop and hovers (no fall while the player holds the seat) */
    ctl[vi].throttle_i = 0.0f;
    for (int k = 0; k < 200; k++) vehicles_update(&vs, &defs, &world, ctl, NULL);
    CHECK(v->speed == 0.0f, "speed %.4f", (double)v->speed);
    const float hover_z = v->com[2];
    for (int k = 0; k < 30; k++) vehicles_update(&vs, &defs, &world, ctl, NULL);
    CHECK(fabsf(v->com[2] - hover_z) < 1.0e-4f, "hovers: z %.3f -> %.3f", (double)hover_z, (double)v->com[2]);
    /* 4. the player leaves: no seat power, it falls */
    CHECK(vehicle_exit_request(&vs, vi, 0) != 0, "exit request");
    vehicle_exit_finish(&vs, vi);
    vehicles_update(&vs, &defs, &world, ctl, NULL);
    CHECK(v->driver == -1 && v->pilot == VEH_PILOT_LOST, "left: driver %d pilot %d", v->driver, v->pilot);
    const float z0 = v->com[2];
    for (int k = 0; k < 30; k++) vehicles_update(&vs, &defs, &world, ctl, NULL);
    CHECK(v->com[2] < z0 - 1.0f, "falls: z %.2f -> %.2f", (double)z0, (double)v->com[2]);
    CHECK(!(v->flags & VEH_F_PLAYER_FLOWN), "flag cleared");
    /* 5. he boards the fallen Banshee again: it flies, no fall (the pilot LOST of the exit is cleared) */
    vehicle_t *w = &vs.v[vi];
    w->at_rest = 0;
    CHECK(vehicle_enter(&vs, &defs, vi, seat, 0) != 0, "re-enter");
    ctl[vi].throttle_i = 1.0f; ctl[vi].facing[0] = 1.0f; ctl[vi].facing[1] = 0.0f;
    for (int k = 0; k < 60; k++) vehicles_update(&vs, &defs, &world, ctl, NULL);
    CHECK(w->pilot == VEH_PILOT_NONE && w->speed > 0.1f, "flies again: pilot %d speed %.3f", w->pilot, (double)w->speed);
    /* 6. it is destroyed while he flies it: he is killed and leaves, and the wreck falls */
    w->flags |= VEH_F_DEAD;
    vehicle_exit_request(&vs, vi, 0);
    vehicle_exit_finish(&vs, vi);
    vehicles_update(&vs, &defs, &world, ctl, NULL);
    CHECK(w->pilot == VEH_PILOT_LOST && !(w->flags & VEH_F_PLAYER_FLOWN), "the wreck falls: pilot %d", w->pilot);
    printf("banshee player flight: %s\n", failed ? "FAILED" : "passed");
    return failed;
}
