/* Host test for the P-C2 half of src/vehicle.c: the baked recording paths of the scripted ships (DCVQ / DCVP) and the cargo seat.
 *   vehicle_path_test <vehicles.bin> <vehpaths.bin>            run the checks
 *   vehicle_path_test <vehicles.bin> <vehpaths.bin> dump <row> print the pose of path row <row> at every tick (tests/test_vehicle_paths.py compares it
 *                                                              with tools/assets/recorded_paths.py decode_path, the reference reader)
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
    uintptr_t a = ((uintptr_t)p + 3) & ~(uintptr_t)3;       /* malloc is 8/16 aligned on the host; keep the contract explicit */
    if (fread((void *)a, 1, *size, f) != *size) { fclose(f); return NULL; }
    fclose(f);
    return (void *)a;
}

static vehicle_defs_t defs;
static vehicles_t vs;
static size_t vsize, psize;
static void *vblob, *pblob;

static float dist3(const float a[3], const float b[3]) { return sqrtf((a[0]-b[0])*(a[0]-b[0]) + (a[1]-b[1])*(a[1]-b[1]) + (a[2]-b[2])*(a[2]-b[2])); }
static int placement_of_row(int row) {
    for (unsigned k = 0; k < defs.placement_count; k++) if (defs.placements[k].name_index == (int16_t)defs.path_rows[row].name_index) return (int)k;
    return -1;
}
/* the first (or last) path row that belongs to a Pelican placement: the rows are sorted by (object name, recording) and since P-C3 hold the dropship chains too */
static int pelican_row(int last) {
    int found = -1;
    for (unsigned i = 0; i < defs.path_count; i++) {
        int pl = placement_of_row((int)i);
        if (pl >= 0 && defs.placements[pl].type == 2) { found = (int)i; if (!last) break; }
    }
    return found;
}
static int finite_ok(const vehicle_t *v) {
    const float *a[] = { v->com, v->forward, v->up, v->vel };
    for (int k = 0; k < 4; k++) for (int j = 0; j < 3; j++) if (!isfinite(a[k][j])) return 0;
    return 1;
}
static int tick_all(void) { return vehicles_update(&vs, &defs, NULL, NULL, NULL); }

static int create_at_start(int row, float dx) {
    int pl = placement_of_row(row);
    const dcvp_header_t *h = path_header(&defs, row);
    float pos[3] = { h->start[0] + dx, h->start[1], h->start[2] }, rot[3] = { 0, 0, 0 };
    int vi = vehicle_create(&vs, &defs, NULL, pl, pos, rot, 0);
    CHECK(vi >= 0, "vehicle_create of path row %d (placement %d) gave %d", row, pl, vi);
    return vi;
}

static void test_load(void) {
    CHECK(defs.path_count == 48, "the a30 file holds 48 paths (4 foehammer chains, 13 dropship chains, 4 Banshee flights, 5 lifepod entries and the Chief's aim row, CE fidelity A2), has %u", defs.path_count);
    CHECK(defs.kinematic_mask != 0 && vehicle_type_kinematic(&defs, 1) && vehicle_type_kinematic(&defs, 2) && vehicle_type_kinematic(&defs, 3) && vehicle_type_kinematic(&defs, 4) && !vehicle_type_kinematic(&defs, 0),
          "the Banshee (palette type 1, P-C4), the Pelican (2), the c_dropship (3) and the lifepod_entry (4, P-C5) are kinematic: mask %x", defs.kinematic_mask);
    unsigned pelican_rows = 0, dropship_rows = 0, banshee_rows = 0, pod_rows = 0;
    for (unsigned i = 0; i < defs.path_count; i++) {
        const int type = placement_of_row((int)i) >= 0 ? defs.placements[placement_of_row((int)i)].type : -1;
        pelican_rows += type == 2; dropship_rows += type == 3; banshee_rows += type == 1; pod_rows += type == 4;
        CHECK(type == 1 || type == 2 || type == 3 || type == 4, "row %u belongs to a Banshee, Pelican, dropship or lifepod placement", i);
        CHECK(vehicle_path_ticks(&defs, (int)i) >= 2, "row %u has ticks", i);
        CHECK(vehicle_path_find(&defs, defs.path_rows[i].name_index, defs.path_rows[i].recording) == (int)i, "find returns the row %u", i);
    }
    CHECK(pelican_rows == 9 && dropship_rows == 29 && banshee_rows == 4 && pod_rows == 6, "9 Pelican paths, 29 dropship paths, 4 Banshee flights and 6 pod rows (5 pod paths, 1 aim row), have %u, %u, %u and %u", pelican_rows, dropship_rows, banshee_rows, pod_rows);
    CHECK(vehicle_path_find(&defs, defs.path_rows[0].name_index, 9999) == -1, "an unknown recording has no path");
    CHECK(vehicle_path_find(&defs, 639, defs.path_rows[0].recording) == -1, "an unknown object has no path");

    /* refusals: a copy of the file mutated, each must fail with a code */
    uint8_t *copy = malloc(psize + 64);
    vehicle_defs_t d2 = defs;
    memcpy(copy, pblob, psize);
    CHECK(vehicle_paths_load(&d2, copy, 4) == VEHICLE_LOAD_TRUNCATED, "truncated header");
    copy[0] = 'X';
    CHECK(vehicle_paths_load(&d2, copy, psize) == VEHICLE_LOAD_MAGIC && d2.path_count == 0 && d2.kinematic_mask == 0, "bad magic clears the fields");
    memcpy(copy, pblob, psize);
    copy[4] = 2;
    CHECK(vehicle_paths_load(&d2, copy, psize) == VEHICLE_LOAD_VERSION, "bad version");
    memcpy(copy, pblob, psize);
    CHECK(vehicle_paths_load(&d2, copy, psize - 1) != VEHICLE_LOAD_OK, "the last blob runs past the end");
    memcpy(copy, pblob, psize);
    { uint32_t off; memcpy(&off, copy + 8 + 4, 4); off += 1; memcpy(copy + 8 + 4, &off, 4); }
    CHECK(vehicle_paths_load(&d2, copy, psize) == VEHICLE_LOAD_OFFSETS, "a misaligned offset");
    memcpy(copy, pblob, psize);
    { uint32_t off; memcpy(&off, copy + 8 + 4, 4); copy[off + 4] = 7; }
    CHECK(vehicle_paths_load(&d2, copy, psize) == VEHICLE_LOAD_TABLES, "a DCVP of another version");
    memcpy(copy, pblob, psize);
    { uint16_t name = 600; memcpy(copy + 8, &name, 2); }
    CHECK(vehicle_paths_load(&d2, copy, psize) == VEHICLE_LOAD_RANGE, "a path whose object has no placement");
    free(copy);
}

static void test_play(void) {
    vehicles_init(&vs);
    const int row = pelican_row(0);
    const int ticks = vehicle_path_ticks(&defs, row);
    const int recording = defs.path_rows[row].recording;
    int vi = create_at_start(row, 0.0f);
    vehicle_t *v = &vs.v[vi];
    CHECK(vehicle_recording_time(&vs, &defs, vi) == 0, "nothing plays yet: recording_time 0");
    CHECK(vehicle_record_play(&vs, &defs, vi, recording + 100, VEH_REC_HOVER) == 0 && vehicle_recording_time(&vs, &defs, vi) == 0, "no path for that recording: nothing starts");
    CHECK(vehicle_record_play(&vs, &defs, vi, recording, VEH_REC_HOVER) == ticks, "the play returns the length");
    CHECK(vehicle_recording_time(&vs, &defs, vi) == ticks, "read in the step that called it: all %d ticks are left", ticks);
    float last[3];
    memcpy(last, v->com, 12);
    float worst = 0.0f;
    for (int t = 0; t < ticks; t++) {
        tick_all();
        float step = dist3(last, v->com);
        if (t > 0 && step > worst) worst = step;
        memcpy(last, v->com, 12);
        CHECK(vehicle_recording_time(&vs, &defs, vi) == ticks - 1 - t, "recording_time after tick %d is %d, not %d", t, ticks - 1 - t, vehicle_recording_time(&vs, &defs, vi));
        if (failures > 20) return;
    }
    CHECK(worst < 0.45f, "the largest step of a tick is %f wu (the tag maximum is 0.5)", worst);
    CHECK(v->path_state == VEH_PATH_PLAY && vehicle_recording_time(&vs, &defs, vi) == 0, "the last pose is applied, the thread ends the tick after");
    float end[3];
    memcpy(end, v->com, 12);
    tick_all();
    CHECK(v->path_state == VEH_PATH_NONE && (v->flags & VEH_F_HOVER), "play_and_hover: vehicle_hover(TRUE) when the thread is cleaned up");
    CHECK(dist3(end, v->com) == 0.0f && fabsf(v->vel[0]) + fabsf(v->vel[1]) + fabsf(v->vel[2]) == 0.0f, "and the ship stands still on its last pose");
    for (int k = 0; k < 90; k++) tick_all();
    CHECK(dist3(end, v->com) == 0.0f, "held");
    CHECK(vehicle_pop_gone(&vs) == -1, "a hover end deletes nothing");
    /* vehicle_hover false then the next recording of the chain starts from the held pose (the chain was baked that way) */
    vehicle_set_hover(&vs, vi, 0);
    CHECK(!(v->flags & VEH_F_HOVER), "vehicle_hover false");
    if (defs.path_count > 1) {
        int next = -1;   /* the next recording of the chain: rows are sorted by (object, recording) and a chain's recordings rise */
        for (unsigned k = 0; k < defs.path_count; k++)
            if (defs.path_rows[k].name_index == defs.path_rows[row].name_index && defs.path_rows[k].recording > recording &&
                (next < 0 || defs.path_rows[k].recording < defs.path_rows[next].recording)) next = (int)k;
        if (next >= 0) {
            int rec2 = defs.path_rows[next].recording;
            int n2 = vehicle_record_play(&vs, &defs, vi, rec2, VEH_REC_DELETE);
            CHECK(n2 > 0, "the second recording of the chain plays");
            if (n2 > 0) {
                float s2[3];
                memcpy(s2, v->com, 12);
                tick_all();
                CHECK(dist3(s2, v->com) < 1.0f, "a chain continues from the held pose without a jump: %f wu", dist3(s2, v->com));
                CHECK(v->path_off[0] == 0.0f && v->path_off[1] == 0.0f && v->path_off[2] == 0.0f, "and needs no translation");
            }
        }
    }
}

static void test_delete(void) {
    vehicles_init(&vs);
    /* the last recording of a chain is play_and_delete in the scripts: play any path with the delete mode */
    const int row = pelican_row(1);
    int pl = placement_of_row(row);
    int vi = create_at_start(row, 0.0f);
    int ticks = vehicle_record_play(&vs, &defs, vi, defs.path_rows[row].recording, VEH_REC_DELETE);
    CHECK(ticks > 2, "delete play starts");
    for (int t = 0; t < ticks; t++) tick_all();
    CHECK(vs.v[vi].created && vehicle_recording_time(&vs, &defs, vi) == 0, "still there on the tick of the last pose");
    tick_all();
    CHECK(!vs.v[vi].created, "play_and_delete: the object is destroyed the tick after the last pose");
    CHECK(vehicle_pop_gone(&vs) == pl && vehicle_pop_gone(&vs) == -1, "and the level is told once which placement ended");
}

static void test_offset_and_hover_and_teleport(void) {
    vehicles_init(&vs);
    const int row = pelican_row(0);
    const int recording = defs.path_rows[row].recording;
    /* a ship that starts 10 wu away: the path is translated, not rotated */
    int vi = create_at_start(row, 10.0f);
    vehicle_t *v = &vs.v[vi];
    int ticks = vehicle_record_play(&vs, &defs, vi, recording, VEH_REC_HOVER);
    CHECK(fabsf(v->path_off[0] - 10.0f) < 0.01f && fabsf(v->path_off[1]) < 0.01f, "offset %f %f %f", v->path_off[0], v->path_off[1], v->path_off[2]);
    for (int t = 0; t < ticks; t++) tick_all();
    vehicles_t other;
    vehicles_init(&other);
    {
        vehicles_t keep = vs;
        vs = other;
        int v0 = create_at_start(row, 0.0f);
        vehicle_record_play(&vs, &defs, v0, recording, VEH_REC_HOVER);
        for (int t = 0; t < ticks; t++) tick_all();
        float a[3], b[3];
        memcpy(a, vs.v[v0].com, 12); memcpy(b, keep.v[vi].com, 12);
        CHECK(fabsf(b[0] - a[0] - 10.0f) < 0.02f && fabsf(b[1] - a[1]) < 0.02f && fabsf(b[2] - a[2]) < 0.02f, "the translated path ends 10 wu along x of the untranslated one");
        CHECK(dist3(vs.v[v0].forward, keep.v[vi].forward) < 1e-5f, "with the same facing (a path is never rotated)");
        vs = keep;
    }
    /* vehicle_hover true while a path plays: the ticks count, the pose stands */
    vehicles_init(&vs);
    vi = create_at_start(row, 0.0f);
    v = &vs.v[vi];
    vehicle_record_play(&vs, &defs, vi, recording, VEH_REC_HOVER);
    for (int t = 0; t < 40; t++) tick_all();
    float frozen[3];
    memcpy(frozen, v->com, 12);
    vehicle_set_hover(&vs, vi, 1);
    for (int t = 0; t < 20; t++) tick_all();
    CHECK(dist3(frozen, v->com) == 0.0f && vehicle_recording_time(&vs, &defs, vi) == ticks - 60, "hover holds the pose but the recording keeps counting (%d)", vehicle_recording_time(&vs, &defs, vi));
    /* object_teleport ends the hold and the path */
    float flag[3] = { 1.0f, 2.0f, 3.0f };
    vehicle_teleport(&vs, vi, flag, 0.5f, 0.0f);
    CHECK(v->path_state == VEH_PATH_NONE && !(v->flags & VEH_F_HOVER) && vehicle_recording_time(&vs, &defs, vi) == 0 && dist3(v->com, flag) == 0.0f, "teleport clears the path and the hold");
}

static void test_cargo(void) {
    vehicles_init(&vs);
    const int row = pelican_row(0);
    int pel = create_at_start(row, 0.0f);
    int warthog_pl = -1;
    for (unsigned k = 0; k < defs.placement_count; k++) if (defs.placements[k].type == 0) { warthog_pl = (int)k; break; }
    float wpos[3] = { 500, 500, 500 }, wrot[3] = { 0, 0, 0 };
    int jeep = vehicle_create(&vs, &defs, NULL, warthog_pl, wpos, wrot, 0);
    CHECK(pel >= 0 && jeep >= 0, "both exist");
    const unsigned h_cargo = campaign_label_hash("cargo");
    int seat = vehicle_script_seat(&defs, &vs.v[pel], h_cargo, 0);
    CHECK(seat >= 0 && vehicle_script_seat(&defs, &vs.v[pel], h_cargo, 1) < 0, "the cargo seat is free for a script and not enterable by the player");
    /* a synthetic marker table: the cargo marker 1.5 wu under the origin, turned 90 degrees about up (its x axis is the model's y) */
    static vehicle_marker_t markers[8 * VEHICLE_MAX_SEATS];
    memset(markers, 0, sizeof(markers));
    vehicle_marker_t *m = &markers[vs.v[pel].type * VEHICLE_MAX_SEATS + seat];
    m->ok = 1; m->pos[0] = 0.5f; m->pos[1] = 0.0f; m->pos[2] = -1.5f;
    m->r[0] = 0; m->r[1] = 1; m->r[2] = 0;  m->r[3] = -1; m->r[4] = 0; m->r[5] = 0;  m->r[6] = 0; m->r[7] = 0; m->r[8] = 1;   /* columns: x = model y, y = -model x, z = up */
    defs.seat_markers = markers;
    CHECK(vehicle_cargo_load(&vs, &defs, pel, jeep, h_cargo) == seat, "the jeep boards the cargo seat");
    CHECK(vs.v[jeep].parent == pel + 1 && vs.v[jeep].parent_seat == seat && vs.v[pel].rider[seat] == 3 && vs.v[pel].rider_actor[seat] == jeep + 1, "parent link and the carrier's seat");
    CHECK(vehicle_occupied(&vs.v[pel]), "a carrier with cargo is occupied");
    CHECK(vehicle_cargo_load(&vs, &defs, pel, jeep, h_cargo) == seat && vs.v[pel].rider[seat] == 3, "boarding again leaves the seat and takes it (unit_scripting_enter_vehicle exits a seated unit first)");
    int warthog_pl2 = -1;
    for (unsigned k = (unsigned)warthog_pl + 1; k < defs.placement_count; k++) if (defs.placements[k].type == 0) { warthog_pl2 = (int)k; break; }
    int jeep_b = vehicle_create(&vs, &defs, NULL, warthog_pl2, wpos, wrot, 0);
    CHECK(jeep_b >= 0 && vehicle_cargo_load(&vs, &defs, pel, jeep_b, h_cargo) == -1 && vs.v[jeep_b].parent == 0, "a second jeep finds the one cargo seat filled");
    {   /* work item E: mission_first lifts the jeep with its gunner in it; the player's vehicle is never lifted */
        const unsigned h_gunner = campaign_label_hash("w-gunner");
        vehicle_cargo_unload(&vs, jeep);
        CHECK(vehicle_ride_reserve(&vs, &defs, jeep_b, h_gunner, 5) >= 0 && vehicle_cargo_load(&vs, &defs, pel, jeep_b, h_cargo) == seat && vs.v[jeep_b].parent == pel + 1,
              "a Warthog with a unit of the AI in its gunner seat is cargo, too (objects.c moves the children with the parent)");
        vehicle_cargo_unload(&vs, jeep_b);
        vs.v[jeep_b].rider[0] = 1;
        CHECK(vehicle_cargo_load(&vs, &defs, pel, jeep_b, h_cargo) == -1 && vs.v[jeep_b].parent == 0, "with the player in a seat it is not");
        vs.v[jeep_b].rider[0] = 0;
        CHECK(vehicle_cargo_load(&vs, &defs, pel, jeep, h_cargo) == seat, "the first jeep boards again");
    }
    vehicle_destroy(&vs, jeep_b);
    CHECK(vehicle_cargo_load(&vs, &defs, jeep, pel, h_cargo) == -1 && vehicle_cargo_load(&vs, &defs, pel, pel, h_cargo) == -1, "no loops, not itself");
    vehicle_pose_t pp, cp;
    float want[3];
    for (int round = 0; round < 3; round++) {
        if (round) { vehicle_record_play(&vs, &defs, pel, defs.path_rows[row].recording, VEH_REC_HOVER); for (int k = 0; k < 120 * round; k++) tick_all(); }
        else tick_all();
        vehicle_node_pose(&defs, &vs.v[pel], &pp);
        vehicle_node_pose(&defs, &vs.v[jeep], &cp);
        vehicle_model_to_world(&defs, &vs.v[pel], m->pos, want);
        CHECK(dist3(cp.origin, want) < 1e-3f, "round %d: the jeep's model origin sits on the cargo marker: %f %f %f against %f %f %f", round, cp.origin[0], cp.origin[1], cp.origin[2], want[0], want[1], want[2]);
        /* the marker x axis is the carrier's model y (its left), so the jeep's forward is the carrier's left */
        float left[3] = { vs.v[pel].up[1] * vs.v[pel].forward[2] - vs.v[pel].up[2] * vs.v[pel].forward[1],
                          vs.v[pel].up[2] * vs.v[pel].forward[0] - vs.v[pel].up[0] * vs.v[pel].forward[2],
                          vs.v[pel].up[0] * vs.v[pel].forward[1] - vs.v[pel].up[1] * vs.v[pel].forward[0] };
        CHECK(dist3(vs.v[jeep].forward, left) < 1e-4f && dist3(vs.v[jeep].up, vs.v[pel].up) < 1e-4f, "round %d: the jeep follows the marker's axes", round);
        CHECK(vs.v[jeep].vel[0] == 0.0f && vs.v[jeep].vel[1] == 0.0f && vs.v[jeep].vel[2] == 0.0f, "a parented vehicle skips its physics (velocities zero)");
        CHECK(finite_ok(&vs.v[jeep]), "finite");
    }
    (void)pp;
    /* unit_exit_vehicle @jeep */
    float hang[3];
    memcpy(hang, vs.v[jeep].com, 12);
    vehicle_cargo_unload(&vs, jeep);
    CHECK(vs.v[jeep].parent == 0 && vs.v[pel].rider[seat] == 0 && !vehicle_occupied(&vs.v[pel]) && !vs.v[jeep].at_rest, "the exit frees the seat and wakes the jeep");
    CHECK(dist3(vs.v[jeep].com, hang) == 0.0f, "where the seat left it");
    CHECK(vehicle_cargo_load(&vs, &defs, pel, jeep, h_cargo) == seat, "and it can board again");
    /* the carrier going away lets the cargo go; the cargo going away frees the seat */
    vehicle_destroy(&vs, pel);
    CHECK(vs.v[jeep].created && vs.v[jeep].parent == 0 && vs.v[jeep].parent_seat == -1, "destroying the carrier detaches the cargo");
    int pel2 = create_at_start(row, 0.0f);
    CHECK(vehicle_cargo_load(&vs, &defs, pel2, jeep, h_cargo) >= 0, "boards the new carrier");
    vehicle_destroy(&vs, jeep);
    CHECK(!vehicle_occupied(&vs.v[pel2]), "destroying the cargo frees the carrier's seat");
    /* object_teleport of the cargo detaches it */
    int jeep2 = vehicle_create(&vs, &defs, NULL, warthog_pl, wpos, wrot, 0);
    CHECK(jeep2 >= 0 && vehicle_cargo_load(&vs, &defs, pel2, jeep2, h_cargo) >= 0, "a second jeep boards");
    vehicle_teleport(&vs, jeep2, wpos, 0.0f, 0.0f);
    CHECK(vs.v[jeep2].parent == 0 && !vehicle_occupied(&vs.v[pel2]), "a teleport lets the cargo go and frees the seat");
    /* the eviction rule does not pick a carrier or its cargo */
    defs.seat_markers = NULL;
}

static void dump_row(int row) {
    vehicles_init(&vs);
    int vi = create_at_start(row, 0.0f);
    vehicle_t *v = &vs.v[vi];
    int ticks = vehicle_record_play(&vs, &defs, vi, defs.path_rows[row].recording, VEH_REC_HOVER);
    memset(v->path_off, 0, 12);
    for (int t = 0; t < ticks; t++) {
        tick_all();
        printf("POSE %d %.6f %.6f %.6f %.6f %.6f %.6f %.6f %.6f %.6f\n", t, v->com[0], v->com[1], v->com[2], v->forward[0], v->forward[1], v->forward[2], v->up[0], v->up[1], v->up[2]);
    }
}

int main(int argc, char **argv) {
    if (argc < 3) { printf("usage: vehicle_path_test <vehicles.bin> <vehpaths.bin> [dump <row>]\n"); return 2; }
    vblob = slurp(argv[1], &vsize);
    pblob = slurp(argv[2], &psize);
    if (!vblob || !pblob) { printf("cannot read the inputs\n"); return 2; }
    int r = vehicles_load(&defs, vblob, vsize);
    if (r != VEHICLE_LOAD_OK) { printf("vehicles.bin load failed %d\n", r); return 2; }
    r = vehicle_paths_load(&defs, pblob, psize);
    if (r != VEHICLE_LOAD_OK) { printf("vehpaths.bin load failed %d\n", r); return 2; }
    if (argc >= 5 && !strcmp(argv[3], "dump")) { dump_row(atoi(argv[4])); return 0; }
    printf("vehicle_path_test: %u paths\n", defs.path_count);
    test_load();
    test_play();
    test_delete();
    test_offset_and_hover_and_teleport();
    test_cargo();
    printf("%d checks, %d failures\n", checks, failures);
    printf(failures ? "FAILED\n" : "ok\n");
    return failures ? 1 : 0;
}
