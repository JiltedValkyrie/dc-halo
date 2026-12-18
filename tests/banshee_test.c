/* Host test for the P-C4 half of src/vehicle.c: the pilot of an AI flown Banshee (a rider in the fighter's driver seat), the end of a flight with `die`, and the
 * ballistic fall of a ship that has lost its pilot or never had one.  Real files
 * (assets_build/a30 vehicles.bin + vehpaths.bin), synthetic world (a floor and a wall).
 *   banshee_test <vehicles.bin> <vehpaths.bin>
 * vehicle.c is included, not linked. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/vehicle.c"

static int failures, checks;
#define CHECK(cond, ...) do { checks++; if (!(cond)) { failures++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static void *slurp(const char *path, size_t *size) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    *size = (size_t)ftell(f);
    fseek(f, 0, SEEK_SET);
    void *p = malloc(*size + 64);
    uintptr_t a = ((uintptr_t)p + 3) & ~(uintptr_t)3;
    if (fread((void *)a, 1, *size, f) != *size) { fclose(f); return NULL; }
    fclose(f);
    return (void *)a;
}

#define BANSHEE 1
#define PELICAN 2
static vehicle_defs_t defs;
static vehicles_t vs;

/* a world of a floor at z = floor_z and, when wall_x < 1e9, a wall whose solid side is x >= wall_x (normal -x); a sphere sweep hits the nearer one */
static float floor_z = 0.0f, wall_x = 1.0e9f;
static int world_trace_fn(void *ctx, const float a[3], const float b[3], float radius, vehicle_hit_t *out) {
    (void)ctx;
    float best = 2.0f;
    float n[3] = { 0, 0, 1 };
    const float da = a[2] - radius - floor_z, db = b[2] - radius - floor_z;   /* signed gap of the sphere to the floor */
    if (da >= 0.0f && db < 0.0f) { best = da / (da - db); n[0] = n[1] = 0.0f; n[2] = 1.0f; }
    if (wall_x < 1.0e8f) {
        const float wa = wall_x - (a[0] + radius), wb = wall_x - (b[0] + radius);
        if (wa >= 0.0f && wb < 0.0f) { const float f = wa / (wa - wb); if (f < best) { best = f; n[0] = -1.0f; n[1] = n[2] = 0.0f; } }
    }
    if (best > 1.0f) return 0;
    out->fraction = best; memcpy(out->normal, n, 12); out->material = 0;
    return 1;
}
static const vehicle_world_t world = { world_trace_fn, NULL };

static int placement_of_name(const char *want) {   /* the placement of a Banshee, by order: pass_banshee_1, _2, mid_banshee_1, _2 */
    int seen = 0;
    const int index = !strcmp(want, "pass1") ? 0 : !strcmp(want, "pass2") ? 1 : !strcmp(want, "mid1") ? 2 : 3;
    for (unsigned k = 0; k < defs.placement_count; k++)
        if (defs.placements[k].type == BANSHEE && seen++ == index) return (int)k;
    return -1;
}
static int slot_bound = 7;
static int slot_fn(void *user, unsigned spawn) { (void)user; return spawn == 41 ? slot_bound : -1; }
static int row_of(int placement, int recording) { return vehicle_path_find(&defs, defs.placements[placement].name_index, recording); }
static float dist3(const float a[3], const float b[3]) { return sqrtf((a[0]-b[0])*(a[0]-b[0]) + (a[1]-b[1])*(a[1]-b[1]) + (a[2]-b[2])*(a[2]-b[2])); }

static void test_pilot_seat(void) {
    vehicles_init(&vs);
    const int pl = placement_of_name("pass1");
    CHECK(pl >= 0, "a Banshee placement");
    const int vi = vehicle_create(&vs, &defs, &world, pl, NULL, NULL, 0);
    CHECK(vi >= 0 && vs.v[vi].type == BANSHEE && vs.v[vi].pilot == VEH_PILOT_NONE, "created, no pilot");
    const dcvh_type_t *t = &defs.types[BANSHEE];
    CHECK(t->vehicle_type == 5 && t->seat_count == 1, "a fighter with one seat");
    const dcvh_seat_t *seat = &defs.seats[t->first_seat];
    CHECK((seat->flags & DCVH_SEAT_DRIVER) && (seat->flags & DCVH_SEAT_GUNNER), "the seat is driver and gunner in the tag (flags %x)", seat->flags);
    const uint16_t spawns[2] = { 41, 42 };
    CHECK(vehicle_ride_load(&vs, &defs, vi, 1u, spawns, 2) == 1, "one pilot for the one seat");
    const vehicle_t *v = &vs.v[vi];
    CHECK(v->pilot == VEH_PILOT_SEATED && v->pilot_seat == 0 && v->rider[0] == 2 && v->rider_spawn[0] == 42u && v->rider_actor[0] == 0, "the first unit sits, unbound");
    CHECK(v->driver == -1 && v->gunner == -1, "driver/gunner stay free: nothing here is the player");
    CHECK(vehicle_occupied(v) && vehicle_rider_count(v) == 1, "occupied");
    CHECK(vehicle_ride_load(&vs, &defs, vi, 1u, spawns, 2) == 0, "the seat is taken");
    uint16_t pinned[4];
    CHECK(vehicle_ride_spawns(&vs, pinned, 4) == 1 && pinned[0] == 41, "the level keeps the pilot resident");
    CHECK(vehicle_script_seat(&defs, v, campaign_label_hash("b-driver"), 1) < 0, "the player cannot take a filled seat");
    vehicle_ride_bind(&vs, slot_fn, NULL);
    CHECK(v->rider_actor[0] == 8, "bound to actor slot 7 (+1)");
    slot_bound = -1;
    vehicle_ride_bind(&vs, slot_fn, NULL);
    CHECK(v->rider_actor[0] == 0 && v->rider[0] == 2 && v->pilot == VEH_PILOT_SEATED, "not resident: unbound, still seated");
    slot_bound = 7;

    /* a Pelican's driver seat is never loaded (no a30 script does; P-C3 rule) */
    int pelican_pl = -1;
    for (unsigned k = 0; k < defs.placement_count && pelican_pl < 0; k++) if (defs.placements[k].type == PELICAN) pelican_pl = (int)k;
    const int pv = vehicle_create(&vs, &defs, &world, pelican_pl, NULL, NULL, 0);
    CHECK(pv >= 0, "a Pelican");
    const unsigned all_seats = (1u << defs.types[PELICAN].seat_count) - 1u;
    const int loaded = vehicle_ride_load(&vs, &defs, pv, all_seats, spawns, 1);
    CHECK(loaded == 1 && vs.v[pv].pilot == VEH_PILOT_NONE && vs.v[pv].rider[0] == 0, "a Pelican takes the unit in a passenger seat, not the driver seat (%d loaded)", loaded);

    /* the pilot leaves: no power, the path is gone */
    vehicle_exit_actor(&vs, vi, 0);
    CHECK(v->pilot == VEH_PILOT_LOST && v->rider[0] == 0 && v->path_state == VEH_PATH_NONE, "the pilot left: the ship has lost its pilot");
    vehicle_destroy(&vs, vi);
    const int again = vehicle_create(&vs, &defs, &world, pl, NULL, NULL, 0);
    CHECK(again >= 0 && vs.v[again].pilot == VEH_PILOT_NONE, "a new ship starts without a pilot");
}

static void test_fall_on_the_floor(void) {
    vehicles_init(&vs);
    floor_z = 50.0f; wall_x = 1.0e9f;
    const int vi = vehicle_create(&vs, &defs, &world, placement_of_name("mid1"), (float[3]){ 0, 0, 80 }, (float[3]){ 0, 0, 0 }, 0);
    vehicle_t *v = &vs.v[vi];
    const uint16_t spawn = 41;
    CHECK(vehicle_ride_load(&vs, &defs, vi, 1u, &spawn, 1) == 1, "pilot");
    v->vel[0] = 0.1f;
    vehicle_exit_actor(&vs, vi, 0);                                 /* the pilot died */
    int ticks = 0;
    while (!v->at_rest && ticks < 1000) { vehicles_update(&vs, &defs, &world, NULL, NULL); ticks++; }
    const float expect = sqrtf(2.0f * (80.0f - 50.0f - VEHICLE_WRECK_RADIUS) / VEHICLE_GRAVITY);
    CHECK(v->at_rest, "the wreck came to rest");
    CHECK(fabsf(v->com[2] - (50.0f + VEHICLE_WRECK_RADIUS)) < 0.01f, "it rests with its sphere on the floor: z %.3f", v->com[2]);
    CHECK(fabsf((float)ticks - expect) < 3.0f, "free fall time: %d ticks, ballistic %.1f", ticks, expect);
    CHECK(fabsf(v->com[0] - 0.1f * (float)ticks) < 0.6f, "it kept its forward velocity: x %.2f after %d ticks", v->com[0], ticks);
    const float z = v->com[2];
    for (int k = 0; k < 30; k++) vehicles_update(&vs, &defs, &world, NULL, NULL);
    CHECK(v->com[2] == z && v->vel[2] == 0.0f, "and it stays");
}

static void test_fall_along_a_wall(void) {
    vehicles_init(&vs);
    floor_z = 0.0f; wall_x = 10.0f;
    const int vi = vehicle_create(&vs, &defs, &world, placement_of_name("mid2"), (float[3]){ 0, 0, 40 }, (float[3]){ 0, 0, 0 }, 0);
    vehicle_t *v = &vs.v[vi];
    const uint16_t spawn = 41;
    vehicle_ride_load(&vs, &defs, vi, 1u, &spawn, 1);
    v->vel[0] = 0.5f;                                               /* flies into the wall */
    vehicle_exit_actor(&vs, vi, 0);
    int ticks = 0;
    while (!v->at_rest && ticks < 3000) { vehicles_update(&vs, &defs, &world, NULL, NULL); ticks++; }
    CHECK(v->at_rest, "it came to rest");
    CHECK(v->com[0] < wall_x - VEHICLE_WRECK_RADIUS + 0.05f && v->com[0] > wall_x - VEHICLE_WRECK_RADIUS - 0.05f, "it slid down the wall, not through it or stuck in the air: x %.3f", v->com[0]);
    CHECK(fabsf(v->com[2] - VEHICLE_WRECK_RADIUS) < 0.05f, "and landed on the floor at the foot of the wall: z %.3f", v->com[2]);
}

static void test_flights(void) {
    vehicles_init(&vs);
    floor_z = -1000.0f; wall_x = 1.0e9f;
    const int pl = placement_of_name("pass1");
    int vi = vehicle_create(&vs, &defs, &world, pl, NULL, NULL, 0);
    vehicle_t *v = &vs.v[vi];
    const uint16_t spawn = 41;
    CHECK(vehicle_ride_load(&vs, &defs, vi, 1u, &spawn, 1) == 1, "pilot");
    const int r900 = row_of(pl, 900), r902 = row_of(pl, 902);
    CHECK(r900 >= 0 && r902 >= 0, "pass_banshee_1 has the flights of lz_banshee_1 and _3");
    float first[3];
    vehicle_path_start(&defs, r900, first);
    vehicle_teleport(&vs, vi, first, 0.0f, 0.0f);
    const int n900 = vehicle_record_play(&vs, &defs, vi, 900, VEH_REC_HOVER);
    CHECK(n900 == vehicle_path_ticks(&defs, r900) && n900 > 300, "the first flight: %d ticks", n900);
    for (int k = 0; k < n900 - 1; k++) vehicles_update(&vs, &defs, &world, NULL, NULL);
    CHECK(vs.v[vi].path_state == VEH_PATH_PLAY, "still flying one tick before the end");
    vehicles_update(&vs, &defs, &world, NULL, NULL);
    vehicles_update(&vs, &defs, &world, NULL, NULL);
    CHECK(v->path_state == VEH_PATH_NONE && (v->flags & VEH_F_HOVER) && v->pilot == VEH_PILOT_SEATED && vehicle_pop_pilot_kill(&vs) < 0, "a hover end keeps the pilot and kills nobody");
    CHECK(fabsf(v->vel[0]) + fabsf(v->vel[1]) + fabsf(v->vel[2]) == 0.0f, "and the ship stands");
    float hold[3];
    memcpy(hold, v->com, 12);
    for (int k = 0; k < 90; k++) vehicles_update(&vs, &defs, &world, NULL, NULL);
    CHECK(dist3(hold, v->com) == 0.0f, "it hovers where the list ended");

    /* the second flight starts from there (lz_banshee_3, ends with die) */
    vehicle_set_hover(&vs, vi, 0);
    const int n902 = vehicle_record_play(&vs, &defs, vi, 902, VEH_REC_PILOT_DIES);
    CHECK(n902 == vehicle_path_ticks(&defs, r902) && n902 > 500, "the third list: %d ticks", n902);
    CHECK(v->path_mode == VEH_REC_PILOT_DIES, "mode kept");
    int popped = -1, tick = 0;
    float last[3], second_last[3];
    for (; tick < n902 + 3; tick++) {
        memcpy(second_last, last, 12);
        vehicles_update(&vs, &defs, &world, NULL, NULL);
        memcpy(last, v->com, 12);
        if (v->pilot == VEH_PILOT_LOST) break;
    }
    CHECK(v->pilot == VEH_PILOT_LOST && tick >= n902 - 1 && tick <= n902 + 1, "the pilot is lost when the path is over (tick %d of %d)", tick, n902);
    popped = vehicle_pop_pilot_kill(&vs);
    CHECK(popped == vi && vehicle_pop_pilot_kill(&vs) < 0, "the level is told once");
    CHECK(v->path_state == VEH_PATH_NONE && !(v->flags & VEH_F_HOVER), "no path, no hover");
    const float speed = sqrtf(v->vel[0]*v->vel[0] + v->vel[1]*v->vel[1] + v->vel[2]*v->vel[2]);
    CHECK(speed > 0.15f && speed < 0.25f, "it still has the speed of the last tick: %.3f wu/tick", speed);
    const float z0 = v->com[2];
    for (int k = 0; k < 60; k++) vehicles_update(&vs, &defs, &world, NULL, NULL);
    CHECK(v->com[2] < z0 - 5.0f && !v->at_rest, "and falls");
    (void)second_last;
    /* the level kills the actor of the seat: the seat empties without a second fall */
    vehicle_exit_actor(&vs, vi, 0);
    CHECK(v->pilot == VEH_PILOT_LOST && vehicle_pop_pilot_kill(&vs) < 0, "an exit after the end changes nothing");

    /* the mid banshee has no flight: a play asks for one it does not have */
    const int mid = vehicle_create(&vs, &defs, &world, placement_of_name("mid1"), NULL, NULL, 0);
    CHECK(vehicle_record_play(&vs, &defs, mid, 902, VEH_REC_PILOT_DIES) == 0 && vs.v[mid].path_state == VEH_PATH_NONE, "no flight for a mid banshee");
}

/* A Banshee that nobody flies drops (seat power: units/units.c:6094-6124; the law:
 * update_alien_fighter_physics_new). A parked one, and one whose flight ends with the seat
 * empty. A pilot in the seat holds it. */
static void test_unflown_ship_falls(void) {
    vehicles_init(&vs);
    wall_x = 1.0e9f;
    const float zero[3] = { 0.0f, 0.0f, 0.0f };
    const float high[3] = { 0.0f, 0.0f, 80.0f };
    const int pl = placement_of_name("pass1");

    /* parked, nobody in it: it drops onto a floor at z 20 */
    floor_z = 20.0f;
    const int parked = vehicle_create(&vs, &defs, &world, pl, high, zero, 0);
    vehicle_t *p = &vs.v[parked];
    int ticks = 0;
    while (!p->at_rest && ticks < 1000) {
        vehicles_update(&vs, &defs, &world, NULL, NULL);
        ticks++;
    }
    CHECK(p->at_rest && fabsf(p->com[2] - (floor_z + VEHICLE_WRECK_RADIUS)) < 0.01f,
          "a parked Banshee nobody flies drops to the floor: z %.3f, %d ticks", p->com[2], ticks);

    /* a pilot in the seat holds it where it is */
    const uint16_t spawn = 41;
    const int held = vehicle_create(&vs, &defs, &world, placement_of_name("pass2"), high, zero, 0);
    CHECK(vehicle_ride_load(&vs, &defs, held, 1u, &spawn, 1) == 1, "pilot for the held ship");
    const float held_z = vs.v[held].com[2];
    for (int k = 0; k < 200; k++) vehicles_update(&vs, &defs, &world, NULL, NULL);
    CHECK(vs.v[held].com[2] == held_z && vs.v[held].pilot == VEH_PILOT_SEATED,
          "with a pilot in the seat it holds: z %.3f", vs.v[held].com[2]);

    /* a flight for an empty ship ends in a hold, then the ship drops */
    vehicle_destroy(&vs, parked);                        /* one live ship per placement */
    const int flown = vehicle_create(&vs, &defs, &world, pl, NULL, NULL, 0);
    vehicle_t *f = &vs.v[flown];
    float first[3];
    vehicle_path_start(&defs, row_of(pl, 900), first);
    vehicle_teleport(&vs, flown, first, 0.0f, 0.0f);
    CHECK(vehicle_record_play(&vs, &defs, flown, 900, VEH_REC_HOVER) > 0,
          "a flight for the empty ship");
    for (ticks = 0; f->path_state == VEH_PATH_PLAY && ticks < 5000; ticks++) {
        vehicles_update(&vs, &defs, &world, NULL, NULL);
    }
    CHECK(f->path_state == VEH_PATH_NONE && (f->flags & VEH_F_HOVER), "the flight ends in a hold");
    floor_z = f->com[2] - 30.0f;
    for (ticks = 0; !f->at_rest && ticks < 5000; ticks++) {
        vehicles_update(&vs, &defs, &world, NULL, NULL);
    }
    CHECK(f->at_rest && fabsf(f->com[2] - (floor_z + VEHICLE_WRECK_RADIUS)) < 0.01f,
          "the hold ends with nobody in the seat: z %.3f, %d ticks", f->com[2], ticks);

    /* a landed Banshee that flies a hold path drops again when the path ends */
    vehicle_destroy(&vs, flown);
    vehicle_destroy(&vs, held);
    floor_z = 20.0f;
    const int landed =
        vehicle_create(&vs, &defs, &world, placement_of_name("pass2"), high, zero, 0);
    vehicle_t *l = &vs.v[landed];
    for (ticks = 0; !l->at_rest && ticks < 1000; ticks++) {
        vehicles_update(&vs, &defs, &world, NULL, NULL);
    }
    CHECK(l->at_rest, "the second empty ship lands first");
    CHECK(vehicle_record_play(&vs, &defs, landed, 901, VEH_REC_HOVER) > 0,
          "a hold flight from the floor");
    for (ticks = 0; l->path_state == VEH_PATH_PLAY && ticks < 5000; ticks++) {
        vehicles_update(&vs, &defs, &world, NULL, NULL);
    }
    for (ticks = 0; !l->at_rest && ticks < 5000; ticks++) {
        vehicles_update(&vs, &defs, &world, NULL, NULL);
    }
    CHECK(l->at_rest && fabsf(l->com[2] - (floor_z + VEHICLE_WRECK_RADIUS)) < 0.01f,
          "after its hold it drops again: z %.3f", l->com[2]);

    /* the path end resets the landing of a Banshee only: a Pelican keeps its at_rest */
    int pelican_pl = -1;
    for (unsigned k = 0; k < defs.placement_count && pelican_pl < 0; k++) {
        if (defs.placements[k].type == PELICAN) pelican_pl = (int)k;
    }
    const int pv = vehicle_create(&vs, &defs, &world, pelican_pl, NULL, NULL, 0);
    CHECK(pv >= 0, "a Pelican placement");
    if (pv < 0) return;
    vs.v[pv].at_rest = 1;
    CHECK(vehicle_record_play(&vs, &defs, pv, 51, VEH_REC_HOVER) > 0, "a Pelican flight");
    for (ticks = 0; vs.v[pv].path_state == VEH_PATH_PLAY && ticks < 5000; ticks++) {
        vehicles_update(&vs, &defs, &world, NULL, NULL);
    }
    CHECK(vs.v[pv].at_rest == 1, "a Pelican keeps its landing when its path ends");
}

int main(int argc, char **argv) {
    if (argc < 3) { printf("usage: banshee_test <vehicles.bin> <vehpaths.bin>\n"); return 2; }
    size_t vsize, psize;
    void *vblob = slurp(argv[1], &vsize), *pblob = slurp(argv[2], &psize);
    if (!vblob || !pblob || vehicles_load(&defs, vblob, vsize) != VEHICLE_LOAD_OK || vehicle_paths_load(&defs, pblob, psize) != VEHICLE_LOAD_OK) { printf("cannot load the inputs\n"); return 2; }
    test_pilot_seat();
    test_fall_on_the_floor();
    test_fall_along_a_wall();
    test_flights();
    test_unflown_ship_falls();
    CHECK(sizeof(vehicles_t) <= VEHICLES_T_MAX_BYTES, "vehicles_t %zu bytes", sizeof(vehicles_t));
    printf("sizeof(vehicle_t) %zu, sizeof(vehicles_t) %zu\n", sizeof(vehicle_t), sizeof(vehicles_t));
    printf("%d checks, %d failures\n", checks, failures);
    printf(failures ? "FAILED\n" : "ok\n");
    return failures ? 1 : 0;
}
