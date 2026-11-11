/* #272 host test: a squad loaded into a Wraith / Ghost (CAMP_VEH_LOAD_SQUAD, the compiler's vehicle_load_magic branch) is seated as OpenCE seats it
 * (units.c vehicle_scripting_load_magic -> unit_enter_seat -> unit_update_driver_and_gunner): the Wraith's one seat `wraith-driver` (flags driver + gunner) holds the
 * driver AND the gunner slot (the gun is the driver's), a Ghost's driver seat the driver slot.
 *   wraith_load_test <c40 vehicles.bin> */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/vehicle.c"

static int failures, checks;
#define CHECK(cond, ...) do { checks++; if (!(cond)) { failures++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static int w_trace(void *ctx, const float a[3], const float b[3], float radius, vehicle_hit_t *out) {
    (void)ctx; (void)b;
    const float s0 = a[2] - radius;   /* a floor at z 0 */
    out->fraction = 1.0f;
    if (s0 < 0.0f) return 0;
    out->normal[0] = out->normal[1] = 0.0f; out->normal[2] = 1.0f; out->material = 0;
    return 0;
}
static vehicle_world_t world = { w_trace, NULL };
static vehicle_defs_t defs;
static vehicles_t vs;

static int first_of_type(unsigned vehicle_type, const char *seat) {   /* the first placement whose type has a seat of this label */
    for (unsigned i = 0; i < defs.placement_count; i++) {
        const dcvh_type_t *t = &defs.types[defs.placements[i].type];
        if (t->vehicle_type != vehicle_type) continue;
        for (unsigned s = 0; s < t->seat_count; s++)
            if (!strcmp(defs.seats[t->first_seat + s].label, seat)) return (int)i;
    }
    return -1;
}

int main(int argc, char **argv) {
    if (argc < 2) { printf("usage: wraith_load_test <vehicles.bin>\n"); return 2; }
    FILE *f = fopen(argv[1], "rb");
    if (!f) { printf("cannot open %s\n", argv[1]); return 2; }
    fseek(f, 0, SEEK_END);
    const size_t size = (size_t)ftell(f);
    fseek(f, 0, SEEK_SET);
    void *blob = malloc(size + 16);
    if (fread(blob, 1, size, f) != size) return 2;
    fclose(f);
    if (vehicles_load(&defs, blob, size) != VEHICLE_LOAD_OK) { printf("load failed\n"); return 2; }

    const int wraith = first_of_type(DCVH_VEHICLE_ALIEN_SCOUT, "wraith-driver"), ghost = first_of_type(DCVH_VEHICLE_ALIEN_SCOUT, "G-driver");
    CHECK(wraith >= 0 && ghost >= 0, "c40 has a Wraith and a Ghost placement (%d %d)", wraith, ghost);
    if (wraith < 0 || ghost < 0) { printf("%d checks, %d failures\n", checks, failures); return 1; }

    vehicles_init(&vs);
    float pos[3] = { 0.0f, 0.0f, 1.0f }, rot[3] = { 0.0f, 0.0f, 0.0f };
    const int w = vehicle_create(&vs, &defs, &world, wraith, pos, rot, 0);
    CHECK(w >= 0, "vehicle_create Wraith %d", w);
    uint16_t squad[2] = { 5, 6 };
    /* the compiler's mask for "driver" over SEAT_LABELS wraith ("wraith-driver",): 1 */
    CHECK(vehicle_ride_load(&vs, &defs, w, 1u, squad, 2) == 1, "one unit takes the Wraith's one seat");
    CHECK(vs.v[w].rider[0] == 2 && vs.v[w].rider_spawn[0] == 6, "spawn 5 holds wraith-driver");
    CHECK(vs.v[w].driver == VEHICLE_RESERVED_SLOT && vs.v[w].gunner == VEHICLE_RESERVED_SLOT, "the Wraith's driver and gunner slots are its rider's (%d %d)", vs.v[w].driver, vs.v[w].gunner);

    pos[0] = 20.0f;
    const int g = vehicle_create(&vs, &defs, &world, ghost, pos, rot, 0);
    CHECK(g >= 0, "vehicle_create Ghost %d", g);
    uint16_t pilot[1] = { 9 };
    /* "driver" over SEAT_LABELS ghost ("G-driver", "G-driver elite"): 3 */
    CHECK(vehicle_ride_load(&vs, &defs, g, 3u, pilot, 1) == 1, "the Ghost's pilot boards");
    CHECK(vs.v[g].driver == VEHICLE_RESERVED_SLOT, "the Ghost's driver slot is the pilot's (%d)", vs.v[g].driver);
    printf("%d checks, %d failures\n", checks, failures);
    return failures != 0;
}
