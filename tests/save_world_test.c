/* Host test of src/save_world.c (work item H, F11): the devices and the vehicle table through the VMU save format, on the built a30 files.
 *   gcc -std=gnu17 -Wall -Wextra -Werror -Dmemalign(a,n)=malloc(n) -Isrc -Ithird_party/SH4DER-PVR/third_party/sh4zam/include tests/save_world_test.c src/save_world.c src/savegame.c src/vehicle.c \
 *       src/devices.c src/campaign.c src/collision.c src/anim.c third_party/SH4DER-PVR/third_party/sh4zam/source/sw/shz_xmtrx_sw.c -lm -o save_world_test
 *   save_world_test assets_build/a30/campaign/a30.dccp assets_build/a30/vehicles.bin assets_build/a30/vehpaths.bin
 * Without the three files only the synthetic checks run. Proves: a device group and its machine come back from a pack / unpack (the bridge after the control was used); a ship that plays a
 * recorded path with its squad aboard, a Pelican carrying a jeep and a truck come back with their riders (by spawn id), the cargo link, the open door and the path cursor, and the restored
 * table then FLIES THE SAME PATH tick for tick as the original (so the cursor, offset and tick that the record holds are the whole path state). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "campaign.h"
#include "save_world.h"

static int failed;
#define CHECK(test) do { if (!(test)) { fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #test); ++failed; } } while (0)

static void *slurp(const char *path, size_t *size) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    *size = (size_t)ftell(f);
    fseek(f, 0, SEEK_SET);
    void *p = malloc(*size + 64);
    if (!p || fread(p, 1, *size, f) != *size) { free(p); fclose(f); return NULL; }
    fclose(f);
    return p;
}

static uint8_t packed[SAVE_MAX_BYTES * 2];

static void test_synthetic_vehicles(void) {
    /* no defs file: the rows of a table that names no placement of the defs are ignored, never trusted */
    static vehicles_t vs;
    static save_t s;
    vehicle_defs_t defs;
    memset(&defs, 0, sizeof(defs));
    memset(&s, 0, sizeof(s));
    s.vehicle_count = 1;
    s.vehicles[0].slot = 0; s.vehicles[0].placement = 3; s.vehicles[0].type = 1;
    CHECK(save_world_apply_vehicles(&vs, &s, &defs) == 0);
    for (int i = 0; i < VEHICLE_MAX; i++) CHECK(!vs.v[i].created);
}

static int near_vec(const float a[3], const float b[3], float eps) {
    return fabsf(a[0] - b[0]) <= eps && fabsf(a[1] - b[1]) <= eps && fabsf(a[2] - b[2]) <= eps;
}

static int placement_of_type(const vehicle_defs_t *d, unsigned type, int skip) {
    for (unsigned i = 0; i < d->placement_count; i++) if (d->placements[i].type == type && skip-- <= 0) return (int)i;
    return -1;
}

static void test_vehicles(const char *vpath, const char *ppath) {
    size_t vsize, psize;
    void *vblob = slurp(vpath, &vsize), *pblob = slurp(ppath, &psize);
    if (!vblob || !pblob) { printf("no vehicles.bin / vehpaths.bin: the vehicle table checks are skipped\n"); return; }
    static vehicle_defs_t defs;
    static vehicle_marker_t markers[8 * VEHICLE_MAX_SEATS];
    CHECK(vehicles_load(&defs, vblob, vsize) == VEHICLE_LOAD_OK && vehicle_paths_load(&defs, pblob, psize) == VEHICLE_LOAD_OK);
    defs.seat_markers = markers;
    for (unsigned t = 0; t < defs.type_count && t < 8; t++)
        for (unsigned k = 0; k < VEHICLE_MAX_SEATS; k++) { vehicle_marker_t *m = &markers[t * VEHICLE_MAX_SEATS + k]; m->ok = 1; m->pos[2] = -0.4f; m->r[0] = m->r[4] = m->r[8] = 1.0f; }

    static vehicles_t a, b, c;
    vehicles_init(&a);
    const int ship_p = placement_of_type(&defs, 3, 0), pel_p = placement_of_type(&defs, 2, 0), jeep_p = placement_of_type(&defs, 0, 0), jeep2_p = placement_of_type(&defs, 0, 1);
    CHECK(ship_p >= 0 && pel_p >= 0 && jeep_p >= 0 && jeep2_p >= 0);
    const int ship = vehicle_create(&a, &defs, NULL, ship_p, NULL, NULL, 0), pel = vehicle_create(&a, &defs, NULL, pel_p, NULL, NULL, 0);
    const int jeep = vehicle_create(&a, &defs, NULL, jeep_p, NULL, NULL, 0), jeep2 = vehicle_create(&a, &defs, NULL, jeep2_p, NULL, NULL, 0);
    CHECK(ship >= 0 && pel >= 0 && jeep >= 0 && jeep2 >= 0);
    /* the dropship: a squad of five aboard (spawn ids 40..44), its door open, one of its recordings in the air */
    const uint16_t squad[5] = { 40, 41, 42, 43, 44 };
    CHECK(vehicle_ride_load(&a, &defs, ship, 0xffffu, squad, 5) == 5);
    vehicle_door(&a, ship, 1);
    int row = -1;
    for (unsigned r = 0; r < defs.path_count; r++) if (defs.path_rows[r].name_index == defs.placements[ship_p].name_index) { row = (int)r; break; }
    CHECK(row >= 0);
    int ticks = row >= 0 ? vehicle_record_play(&a, &defs, ship, defs.path_rows[row].recording, 0) : 0;
    CHECK(ticks > 200);
    /* the Pelican carries the first jeep in its cargo seat and flies a recording */
    CHECK(vehicle_cargo_load(&a, &defs, pel, jeep, campaign_label_hash("cargo") & 0xffffu) >= 0);
    CHECK(a.v[jeep].parent == pel + 1);
    int prow = -1;
    for (unsigned r = 0; r < defs.path_count; r++) if (defs.path_rows[r].name_index == defs.placements[pel_p].name_index) { prow = (int)r; break; }
    if (prow >= 0) CHECK(vehicle_record_play(&a, &defs, pel, defs.path_rows[prow].recording, 1) > 0);
    /* a rider that only knows its actor slot (the marines of unit_enter_vehicle) and the player, who must not be saved */
    CHECK(vehicle_enter_actor(&a, &defs, jeep2, 1, 9));
    a.v[jeep2].rider[0] = 1; a.v[jeep2].driver = 0;   /* the player at the wheel of the second jeep */
    a.board[0] = (vehicle_board_t){ .spawn = 51, .vehicle = (int8_t)jeep2, .seat = 2, .age = 40, .stuck = 3, .has_dest = 1 };   /* a marine walking to the free third seat */
    a.board[1] = (vehicle_board_t){ .spawn = 52, .vehicle = 9, .seat = 0 };                                                       /* a walk to a vehicle that is not in the table: dropped */
    for (int t = 0; t < 150; t++) vehicles_update(&a, &defs, NULL, NULL, NULL);   /* the ships are well along their paths */
    CHECK(a.v[ship].path_state == VEH_PATH_PLAY && a.v[ship].path_tick == 150);

    int32_t spawn_of_slot[32];
    for (int i = 0; i < 32; i++) spawn_of_slot[i] = i == 9 ? 77 : -1;   /* actor slot 9 holds spawn 77 */
    static save_t s, back;
    memset(&s, 0, sizeof(s));
    save_world_capture_vehicles(&s, &a, spawn_of_slot, 32);
    CHECK(s.vehicle_count == 4 && s.board_count == 1 && s.board[0].spawn == 51 && s.board[0].vehicle == jeep2 && s.board[0].seat == 2);
    size_t size = save_pack(&s, packed, sizeof(packed));
    CHECK(size > 0);
    CHECK(save_unpack(&back, packed, size) == SAVE_OK && back.vehicle_count == 4 && back.board_count == 1);
    CHECK(save_world_apply_vehicles(&b, &back, &defs) == 4);

    for (int i = 0; i < VEHICLE_MAX; i++) CHECK(a.v[i].created == b.v[i].created);
    CHECK(b.v[ship].type == a.v[ship].type && b.v[ship].placement == a.v[ship].placement && b.v[ship].serial == a.v[ship].serial && b.serial_next >= a.serial_next);
    CHECK(near_vec(a.v[ship].com, b.v[ship].com, 0.0f) && near_vec(a.v[ship].forward, b.v[ship].forward, 0.0f) && b.v[ship].flags == a.v[ship].flags);
    CHECK(b.v[ship].door_state == VEH_DOOR_OPENING && b.v[ship].door_tick == a.v[ship].door_tick);
    CHECK(b.v[ship].path_state == VEH_PATH_PLAY && b.v[ship].path_index == a.v[ship].path_index && b.v[ship].path_tick == a.v[ship].path_tick && b.v[ship].path_key == a.v[ship].path_key);
    CHECK(near_vec(b.v[ship].path_kpos, a.v[ship].path_kpos, 0.0f) && near_vec(b.v[ship].path_off, a.v[ship].path_off, 0.0f));
    for (int k = 0; k < VEHICLE_MAX_SEATS; k++) CHECK(b.v[ship].rider[k] == a.v[ship].rider[k] && b.v[ship].rider_spawn[k] == a.v[ship].rider_spawn[k] && b.v[ship].rider_actor[k] == 0);   /* reserved: no actor slot until bound */
    CHECK(vehicle_rider_count(&b.v[ship]) == 5);
    CHECK(b.v[jeep].parent == pel + 1 && b.v[jeep].parent_seat == a.v[jeep].parent_seat && b.v[pel].rider[a.v[jeep].parent_seat] == 3 && b.v[pel].rider_actor[a.v[jeep].parent_seat] == jeep + 1);
    /* the jeep with the actor-slot rider: saved by the spawn id of slot 9; the player is still at the wheel (game_state_revert puts him back), seated, not climbing */
    CHECK(b.v[jeep2].rider[0] == 1 && b.v[jeep2].driver == 0 && b.v[jeep2].seat_phase == VEHICLE_PHASE_SEATED);
    {
        int slot = -1, seat = -1;
        CHECK(save_world_player_seat(&b, &slot, &seat) && slot == jeep2 && seat == 0);
        CHECK(!save_world_player_seat(&c, &slot, &seat));
    }
    /* the marine's walk to the third seat comes back, its timers start over; the walk to nowhere does not */
    CHECK(b.board[0].spawn == 51 && b.board[0].vehicle == jeep2 && b.board[0].seat == 2 && b.board[0].age == 0 && b.board[0].stuck == 0 && !b.board[0].has_dest && b.board[1].spawn == 0);
    CHECK(vehicle_board_find(&b, 50) == 0);
    int found = 0;
    for (int k = 0; k < VEHICLE_MAX_SEATS; k++) if (b.v[jeep2].rider[k] == 2) { CHECK(b.v[jeep2].rider_spawn[k] == 78 && b.v[jeep2].rider_actor[k] == 0); found++; }
    CHECK(found == 1);
    /* the player climbing out at the checkpoint (his exit clip runs) is not put back in */
    a.v[jeep2].seat_phase = VEHICLE_PHASE_EXITING;
    {
        static save_t leaving;
        static vehicles_t d;
        memset(&leaving, 0, sizeof(leaving));
        save_world_capture_vehicles(&leaving, &a, spawn_of_slot, 32);
        CHECK(save_world_apply_vehicles(&d, &leaving, &defs) == 4 && d.v[jeep2].rider[0] == 0 && d.v[jeep2].driver == -1);
        a.v[jeep2].seat_phase = VEHICLE_PHASE_SEATED;
    }

    /* the restored table flies on exactly as the original (the cursor, the offset and the tick are the whole path state) */
    for (int t = 0; t < 400; t++) {
        vehicles_update(&a, &defs, NULL, NULL, NULL);
        vehicles_update(&b, &defs, NULL, NULL, NULL);
        if (t % 50 == 0 || t == 399) {
            CHECK(near_vec(a.v[ship].com, b.v[ship].com, 1e-4f) && near_vec(a.v[ship].forward, b.v[ship].forward, 1e-4f) && near_vec(a.v[ship].up, b.v[ship].up, 1e-4f));
            CHECK(near_vec(a.v[pel].com, b.v[pel].com, 1e-4f) && a.v[pel].path_state == b.v[pel].path_state && a.v[ship].path_state == b.v[ship].path_state);
            CHECK(near_vec(a.v[jeep].com, b.v[jeep].com, 1e-4f));   /* the cargo follows its carrier */
        }
    }

    printf("vehicle table: %u vehicles saved in %zu bytes of file (the whole save file with these rows), ship on tick %d of %d with %d riders, jeep in the Pelican's cargo seat %d\n", s.vehicle_count, size, a.v[ship].path_tick,
           ticks, vehicle_rider_count(&b.v[ship]), (int)b.v[jeep].parent_seat);
    /* a path row this build's vehpaths.bin does not have: the ship stands where it was instead of reading past the table */
    {
        static save_t bad;
        static vehicles_t d;
        memcpy(&bad, &back, sizeof(bad));
        for (unsigned n = 0; n < bad.vehicle_count; n++) if (bad.vehicles[n].slot == ship) bad.vehicles[n].path_index = (uint16_t)(defs.path_count + 1);
        CHECK(save_world_apply_vehicles(&d, &bad, &defs) == 4 && d.v[ship].path_state == VEH_PATH_NONE && d.v[ship].path_index == 0);
    }
    /* a damaged record: a placement whose type is not the saved one, and a cargo whose carrier did not come back, are dropped instead of trusted */
    back.vehicles[0].type = (uint16_t)(back.vehicles[0].type + 1);
    int kept = save_world_apply_vehicles(&c, &back, &defs);
    CHECK(kept == 3);
    for (unsigned n = 0; n < back.vehicle_count; n++) if (back.vehicles[n].type == a.v[pel].type) back.vehicles[n].placement = 60000;   /* the carrier row refers to nothing */
    kept = save_world_apply_vehicles(&c, &back, &defs);
    CHECK(kept < 4);
    for (int i = 0; i < VEHICLE_MAX; i++) if (c.v[i].created) CHECK(c.v[i].parent == 0 || (c.v[c.v[i].parent - 1].created && c.v[c.v[i].parent - 1].rider[c.v[i].parent_seat] == 3));
    free(vblob); free(pblob);
}

static void test_devices(const char *dccp) {
    static campaign_t c;
    if (!dccp || campaign_load(&c, dccp)) { printf("no a30.dccp: the device checks are skipped\n"); return; }
    static devices_t scenario, now, fresh;
    devices_init(&scenario); devices_load_scenario(&scenario, c.doors, c.door_count, c.groups, c.group_count);
    devices_init(&now); devices_load_scenario(&now, c.doors, c.door_count, c.groups, c.group_count);
    CHECK(now.group_count == scenario.group_count && c.group_count >= 2);
    /* the bridge control used: group 1 (bridge_control_position) at 1 and spent, the bridge machine out */
    unsigned bridge = 0;
    for (uint32_t i = 0; i < c.door_count; i++) if (c.doors[i].type == 1 && c.doors[i].position_group == 1) bridge = c.doors[i].object_name;
    CHECK(bridge != 0);
    now.groups[1].value = 1.0f; now.groups[1].flags |= DEVICE_GROUP_CHANGED;
    now.dev[bridge].position = 0.6f; now.dev[bridge].position_velocity = 0.02f;
    static save_t s, back;
    memset(&s, 0, sizeof(s));
    save_world_capture_devices(&s, &now, &scenario);
    CHECK(s.group_count == 1 && s.groups[0].index == 1 && s.device_count >= 1);
    size_t size = save_pack(&s, packed, sizeof(packed));
    CHECK(size > 0 && save_unpack(&back, packed, size) == SAVE_OK);
    devices_init(&fresh); devices_load_scenario(&fresh, c.doors, c.door_count, c.groups, c.group_count);
    save_world_apply_devices(&fresh, &back);
    CHECK(fresh.groups[1].value == 1.0f && (fresh.groups[1].flags & DEVICE_GROUP_CHANGED) && devices_group_get(&fresh, 1) == 1.0f);
    CHECK(fresh.dev[bridge].position == 0.6f && fresh.dev[bridge].position_velocity == 0.0f);   /* the machine stands where it was; it keeps following the group */
    for (unsigned k = 0; k < DEVICE_NAMES; k++) if (k != bridge) CHECK(fresh.dev[k].position == scenario.dev[k].position && fresh.dev[k].power == scenario.dev[k].power);
    for (int t = 0; t < 700; t++) devices_update(&fresh, DEVICE_TICK, NULL, 0);
    CHECK(fresh.dev[bridge].position == 1.0f);   /* the bridge slides out the rest of the way after Continue */
    campaign_free(&c);
}

int main(int argc, char **argv) {
    test_synthetic_vehicles();
    test_devices(argc > 1 ? argv[1] : NULL);
    if (argc > 3) test_vehicles(argv[2], argv[3]);
    printf("save_world: %s\n", failed ? "FAILED" : "passed");
    return failed != 0;
}
