"""Vehicles spec P-C2: the Pelican in the script compiler and in the level glue.

* The compiler (a module that simulates the Pelican): recording_play_and_hover / _and_delete, vehicle_hover, the cargo seat, the player's vehicle_load_magic and
  recording_time compile to CAMP_VEHICLE events and a CAMP_P_VEH_REC_TIME predicate; a module that does not simulate it keeps skipping them.
* The level glue (src/level.c vehicle_script_event, vehicle_campaign_query, vehicles_reconcile, vehicles_frame, ... regex-copied by tests/test_vehicle_scripts.py)
  runs the REAL a30 vehicles.bin and vehpaths.bin with the real src/vehicle.c and src/campaign.c: mission_first's cargo flight (the jeep follows the Pelican's
  cargo seat, recording_time counts down, the jeep leaves, the second and third recording, the delete), and an extraction (the player takes p-riderlf, the
  Pelican flies away with him).  The campaign host route with these ops is tests/pelican_route_test.c (test_pelican_route.py).
Nothing here touches a user directory: harnesses live in a temporary directory; assets_build is only read.
"""
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import types
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
sys.path.insert(0, str(ROOT / "tests"))
import convert_campaign as cc  # noqa: E402
from tests import invader_defs   # the invader schema: skipped, named, when the definitions are absent (no KeyError)
INVADER = invader_defs.present()
if INVADER:
    import test_vehicle_scripts as tvs   # noqa: E402
else:
    tvs = None

CC = shutil.which(os.environ.get("CC", "gcc"))
A30 = ROOT / "assets_build" / "a30"
MODULE = types.SimpleNamespace(threads=lambda inventory, scripts: (), SKIPPED_STATICS={}, MOVIES=(), SIMULATED_VEHICLES=("warthog", "pelican"))
JEEP, PELICAN = (tvs.JEEP, tvs.PELICAN) if INVADER else (None, None)   # module-level names need the schema; the classes skip without it
RECORDING = lambda n: ("ref", 15, n)


@unittest.skipUnless(INVADER, invader_defs.REASON)
class PelicanCompilerTests(unittest.TestCase):
    def compiler(self, *statements, strict=False, module=MODULE, expression=False):
        return tvs.CompilerTests().compiler(*statements, strict=strict, module=module, expression=expression)

    def events(self, c):
        return tvs.CompilerTests().events(c)

    def test_recordings_compile_with_their_end_action(self):
        c = self.compiler(["recording_play_and_hover", PELICAN, RECORDING(51)], ["recording_play_and_delete", PELICAN, RECORDING(53)])
        self.assertEqual(self.events(c), [(51, 9 | 1 << 8, 0.0), (53, 9 | 1 << 8, 1.0)])
        self.assertEqual(c.skips, [])

    def test_hover_cargo_and_load_magic(self):
        c = self.compiler(["vehicle_hover", PELICAN, False], ["vehicle_hover", PELICAN, True], ["unit_enter_vehicle", JEEP, PELICAN, ("text", "cargo")],
                          ["vehicle_load_magic", PELICAN, ("text", "p-riderlf"), ["player0"]])
        self.assertEqual(self.events(c), [(0, 8 | 1 << 8, 0.0), (1, 8 | 1 << 8, 0.0), (0, 11 | 1 << 8, float(cc.label_hash("cargo"))),
                                          (cc.NONE, 7 | 1 << 8, float(cc.label_hash("p-riderlf")))])
        self.assertEqual(c.skips, [])

    def test_the_second_player_does_not_exist(self):
        c = self.compiler(["vehicle_load_magic", PELICAN, ("text", "p-riderrf"), ["player1"]])
        self.assertEqual((self.events(c), c.skips), ([], []))
        self.assertEqual([a["adaptation"] for a in c.audit], ["Single player: player1 does not exist"])

    def test_recording_time_is_a_predicate_and_a_sleep_argument(self):
        c = self.compiler(["recording_time", PELICAN], expression=True)
        names = {i: n for n, i in cc.PRED.items()}
        self.assertEqual([(names[op], arg, value) for op, arg, value in c.pred], [("veh_rec_time", 1, 0.0)])
        c = self.compiler(["sleep", ["recording_time", PELICAN]])
        self.assertEqual([r[0] for r in c.code], [cc.OPS["delay"]])
        self.assertEqual(len(c.pred), 1)

    def test_a_module_that_does_not_simulate_the_pelican_skips_all_of_it(self):
        c = self.compiler(["recording_play_and_hover", PELICAN, RECORDING(51)], ["vehicle_hover", PELICAN, True], ["unit_enter_vehicle", JEEP, PELICAN, ("text", "cargo")],
                          module=tvs.MODULE)
        self.assertEqual(self.events(c), [])
        self.assertEqual(len(c.skips), 3)
        c = self.compiler(["recording_time", PELICAN], module=tvs.MODULE, expression=True)
        self.assertEqual(c.skips[0]["kind"], "predicate")

    def test_recording_play_without_an_end_action_is_not_baked(self):
        c = self.compiler(["recording_play", PELICAN, RECORDING(51)])
        self.assertEqual((self.events(c), len(c.skips)), ([], 1))
        with self.assertRaises(ValueError):
            self.compiler(["recording_play", PELICAN, RECORDING(51)], strict=True)

    def test_a10_is_untouched(self):
        c = self.compiler(["recording_play_and_hover", PELICAN, RECORDING(51)], module=tvs.NO_VEHICLES)
        self.assertEqual(self.events(c), [])


HARNESS = (tvs.HARNESS.split("static int live_count(void)")[0] if INVADER else "") + r'''
static int live_count(void) { int n = 0; for (int i = 0; i < VEHICLE_MAX; i++) n += vehicles.v[i].created; return n; }
static campaign_point_t points[2];
static void bit(uint32_t *bits, unsigned i, int on) { if (on) bits[i >> 5] |= 1u << (i & 31); else bits[i >> 5] &= ~(1u << (i & 31)); }
static void create_object(unsigned name, int alive) { bit(campaign.state.object_touched, name, 1); bit(campaign.state.object_alive, name, alive); }
static void reset(void) {
    vehicles_init(&vehicles);
    memset(&campaign.state, 0, sizeof(campaign.state));
    memset(&gameplay, 0, sizeof(gameplay));
    memset(&ai_state, 0, sizeof(ai_state));
    {   /* the pointer-backed tables (gameplay.h record pool, ai.h unit tables), as campaign_begin_state sizes them; ai.c is not linked here */
        static gameplay_persistent_t pool[GP_DEFAULT_PERSISTENT]; static ai_unit_t unit_rows[CAMPAIGN_MAX_SPAWNS]; static uint8_t service_rows[CAMPAIGN_MAX_SPAWNS];
        memset(pool, 0, sizeof(pool)); memset(unit_rows, 0, sizeof(unit_rows)); memset(service_rows, 0, sizeof(service_rows));
        gameplay.persistent = pool; gameplay.persistent_cap = GP_DEFAULT_PERSISTENT;
        ai_state.unit = unit_rows; ai_state.service = service_rows; ai_state.rows = CAMPAIGN_MAX_SPAWNS;
    }
    memset(vehicle_ctl, 0, sizeof(vehicle_ctl));
    vehicle_accum = 0; vehicle_preview = vehicle_preview_placed = 0; vehicle_retry_tick = 0;
    vehicle_player_clear();
    campaign.point_count = 2; campaign.points = points;
    campaign.vehicle_query = vehicle_campaign_query;
}
static campaign_event_t ev(uint32_t type, uint32_t arg, uint32_t aux, float value) { campaign_event_t e = { 1, type, arg, aux, value }; return e; }
static void vehicle_op(unsigned op, unsigned name, uint32_t arg, float value) { campaign_event_t e = ev(CAMP_VEHICLE, arg, op | name << 8, value); vehicle_script_event(&e); }
static unsigned hash(const char *s) { return campaign_label_hash(s); }
static int seat_test(unsigned name, const char *label) { return vehicle_campaign_query(NULL, CAMP_VQ_SEAT_TEST, name, hash(label), NULL); }
static int rec_time(unsigned name) { return vehicle_campaign_query(NULL, CAMP_VQ_REC_TIME, name, 0, NULL); }
static int slot_of(unsigned name) { return vehicle_slot_of_name(name); }
static float dist3(const float a[3], const float b[3]) { return sqrtf((a[0]-b[0])*(a[0]-b[0]) + (a[1]-b[1])*(a[1]-b[1]) + (a[2]-b[2])*(a[2]-b[2])); }
static float focus_pos[3] = { 0, 0, 100 };
static void frame(void) { gameplay.tick++; vehicles_frame(1.0f / 30.0f, focus_pos); }
static int run_until_done(unsigned name, int cap) {   /* frames until recording_time is 0 */
    int n = 0;
    while (rec_time(name) > 0 && n < cap) { frame(); n++; }
    return n;
}
static int seat_named(unsigned type, const char *label) {
    const dcvh_type_t *t = &vehicle_defs.types[type];
    for (unsigned s = 0; s < t->seat_count; s++) if (vehicle_seat_hash(&vehicle_defs.seats[t->first_seat + s]) == hash(label)) return (int)s;
    return -1;
}
static void set_flag_to_path_start(unsigned name, int recording) {
    int row = vehicle_path_find(&vehicle_defs, (int)name, recording);
    assert(row >= 0);
    float s[3];
    assert(vehicle_path_start(&vehicle_defs, row, s));
    points[1].pos[0] = s[0]; points[1].pos[1] = s[1]; points[1].pos[2] = s[2]; points[1].yaw = 0.0f; points[1].pitch = 0.0f;
}
static void cargo_check(int pelican, int jeep, const float local[3]) {
    vehicle_pose_t cp;
    float want[3];
    vehicle_node_pose(&vehicle_defs, &vehicles.v[jeep], &cp);
    vehicle_model_to_world(&vehicle_defs, &vehicles.v[pelican], local, want);
    assert(dist3(cp.origin, want) < 2e-3f);
}

static void *slurp(const char *path, size_t *size) {
    FILE *f = fopen(path, "rb");
    assert(f);
    fseek(f, 0, SEEK_END);
    *size = (size_t)ftell(f);
    fseek(f, 0, SEEK_SET);
    void *p = malloc(*size + 64);
    assert(fread(p, 1, *size, f) == *size);
    fclose(f);
    return p;
}

enum { PELICAN_TYPE = 2, FIRST = 15, RUBBLE = 21, CLIFF = 22, RIVER = 23, JEEP = 12, JEEP2 = 42, JEEP3 = 43 };

int main(int argc, char **argv) {
    (void)argc;
    size_t vsize, psize;
    void *vblob = slurp(argv[1], &vsize), *pblob = slurp(argv[2], &psize);
    assert(vehicles_load(&vehicle_defs, vblob, vsize) == VEHICLE_LOAD_OK);
    assert(vehicle_paths_load(&vehicle_defs, pblob, psize) == VEHICLE_LOAD_OK);
    vehicle_defs.seat_markers = &vehicle_seat_marker[0][0];
    for (int i = 0; i < VEHICLE_TYPES_MAX; i++) vehicle_model[i] = -1;
    vehicle_model[0] = 0; vehicle_model[PELICAN_TYPE] = 0;
    strcpy(points[0].name, "__start_0");
    strcpy(points[1].name, "flag");
    const int cargo_seat = seat_named(PELICAN_TYPE, "cargo"), lf_seat = seat_named(PELICAN_TYPE, "p-riderlf");
    assert(cargo_seat >= 0 && lf_seat >= 0 && vehicle_defs.types[PELICAN_TYPE].seat_count == 12);
    memset(vehicle_seat_marker, 0, sizeof(vehicle_seat_marker));
    const float cargo_local[3] = { 0.0f, 0.0f, -1.4f }, lf_local[3] = { 1.0f, 0.6f, 0.2f };
    for (int t = 0; t < 3; t += 2) {   /* Warthog (type 0) and Pelican seats: identity axes */
        for (int s = 0; s < 3; s++) { vehicle_seat_marker[t][s].ok = 1; vehicle_seat_marker[t][s].r[0] = vehicle_seat_marker[t][s].r[4] = vehicle_seat_marker[t][s].r[8] = 1.0f; }
    }
    vehicle_seat_marker[PELICAN_TYPE][cargo_seat].ok = 1; memcpy(vehicle_seat_marker[PELICAN_TYPE][cargo_seat].pos, cargo_local, 12);
    vehicle_seat_marker[PELICAN_TYPE][cargo_seat].r[0] = vehicle_seat_marker[PELICAN_TYPE][cargo_seat].r[4] = vehicle_seat_marker[PELICAN_TYPE][cargo_seat].r[8] = 1.0f;
    vehicle_seat_marker[PELICAN_TYPE][lf_seat].ok = 1; memcpy(vehicle_seat_marker[PELICAN_TYPE][lf_seat].pos, lf_local, 12);
    vehicle_seat_marker[PELICAN_TYPE][lf_seat].r[0] = vehicle_seat_marker[PELICAN_TYPE][lf_seat].r[4] = vehicle_seat_marker[PELICAN_TYPE][lf_seat].r[8] = 1.0f;
    const unsigned h_cargo = hash("cargo");

    /* ---- mission_first (BSP 0): object_create @foehammer_first, enterable false, object_create @jeep, unit_enter_vehicle @jeep @foehammer_first "cargo",
     *      object_teleport, recording_play_and_hover 51 ---- */
    reset();
    vehicle_bsp = 0;
    create_object(FIRST, 1);
    vehicle_op(CAMP_VEH_ENTERABLE, FIRST, 0, 0);
    create_object(JEEP, 1);
    vehicle_op(CAMP_VEH_CARGO, FIRST, JEEP, (float)h_cargo);
    int pel = slot_of(FIRST), jeep = slot_of(JEEP);
    assert(pel >= 0 && jeep >= 0 && live_count() == 2);
    assert(vehicles.v[jeep].parent == pel + 1 && vehicles.v[jeep].parent_seat == cargo_seat && vehicles.v[pel].rider[cargo_seat] == 3);
    assert(!vehicles.v[pel].enterable);
    set_flag_to_path_start(FIRST, 51);
    vehicle_op(CAMP_VEH_TELEPORT, FIRST, 1, 0);
    assert(rec_time(FIRST) == 0);
    vehicle_op(CAMP_VEH_RECORDING, FIRST, 51, 0);
    const int ticks51 = vehicle_path_ticks(&vehicle_defs, vehicle_path_find(&vehicle_defs, FIRST, 51));
    assert(rec_time(FIRST) == ticks51 && ticks51 > 1000);                              /* recording_time in the step that played it: the whole recording */
    float start[3];
    memcpy(start, vehicles.v[pel].com, 12);
    int frames = 0, checked = 0;
    while (rec_time(FIRST) > 0 && frames < ticks51 + 50) {
        frame(); frames++;
        if (frames % 97 == 0) { cargo_check(pel, jeep, cargo_local); checked++; }
        assert(vehicles.v[jeep].parent == pel + 1);
    }
    assert(checked > 5 && frames >= ticks51 - 4 && frames <= ticks51 + 4);              /* the flight takes the length of the recording */
    assert(dist3(start, vehicles.v[pel].com) > 50.0f);                                  /* and covers ground (the P-C1 numbers: 140 wu) */
    frame(); frame();
    assert((vehicles.v[pel].flags & VEH_F_HOVER) && vehicles.v[pel].path_state == VEH_PATH_NONE);   /* play_and_hover ended: vehicle_hover TRUE */
    assert(campaign_object_alive(&campaign, FIRST, 0) && slot_of(FIRST) == pel);
    float hold[3];
    memcpy(hold, vehicles.v[pel].com, 12);
    for (int k = 0; k < 120; k++) frame();
    assert(dist3(hold, vehicles.v[pel].com) == 0.0f);                                   /* it hangs there */
    /* unit_exit_vehicle @jeep: it leaves the cargo seat where the Pelican hangs and physics takes it */
    vehicle_op(CAMP_VEH_EXIT, JEEP, CAMP_VEH_UNIT_SELF, 0);
    assert(vehicles.v[jeep].parent == 0 && vehicles.v[pel].rider[cargo_seat] == 0);
    /* vehicle_hover false, recording_play_and_hover 52, then play_and_delete 53 */
    vehicle_op(CAMP_VEH_HOVER, FIRST, 0, 0);
    assert(!(vehicles.v[pel].flags & VEH_F_HOVER));
    vehicle_op(CAMP_VEH_RECORDING, FIRST, 52, 0);
    assert(rec_time(FIRST) > 0);
    run_until_done(FIRST, 4000);
    frame(); frame();
    assert((vehicles.v[pel].flags & VEH_F_HOVER) && slot_of(FIRST) == pel);
    vehicle_op(CAMP_VEH_HOVER, FIRST, 0, 0);
    vehicle_op(CAMP_VEH_RECORDING, FIRST, 53, 1);
    run_until_done(FIRST, 4000);
    assert(slot_of(FIRST) == pel);                                                      /* the last pose is applied, the thread ends the tick after */
    for (int k = 0; k < 4; k++) frame();
    assert(slot_of(FIRST) < 0);                                                         /* play_and_delete: the Pelican is gone ... */
    assert(!campaign_object_alive(&campaign, FIRST, 1));                                /* ... as an object a script destroyed, so it is not created again */
    assert(live_count() == 1 && slot_of(JEEP) >= 0);
    for (int k = 0; k < 60; k++) frame();
    assert(live_count() == 1);
    assert(rec_time(FIRST) == 0);

    /* ---- a build script (BSP 1): the jeep2 airlift ---- */
    reset();
    vehicle_bsp = 1;
    create_object(CLIFF, 1);
    vehicle_op(CAMP_VEH_ENTERABLE, CLIFF, 0, 0);
    create_object(JEEP2, 1);
    vehicle_op(CAMP_VEH_CARGO, CLIFF, JEEP2, (float)h_cargo);
    pel = slot_of(CLIFF);
    int jeep2 = slot_of(JEEP2);
    assert(pel >= 0 && jeep2 >= 0 && vehicles.v[jeep2].parent == pel + 1);
    set_flag_to_path_start(CLIFF, 5);
    vehicle_op(CAMP_VEH_TELEPORT, CLIFF, 1, 0);
    vehicle_op(CAMP_VEH_RECORDING, CLIFF, 5, 0);
    run_until_done(CLIFF, 6000);
    frame(); frame();
    assert((vehicles.v[pel].flags & VEH_F_HOVER));
    vehicle_op(CAMP_VEH_EXIT, JEEP2, CAMP_VEH_UNIT_SELF, 0);
    assert(vehicles.v[jeep2].parent == 0);
    /* the build script's jeep3 on a second trip needs the seat free */
    create_object(JEEP3, 1);
    vehicle_op(CAMP_VEH_CARGO, CLIFF, JEEP3, (float)h_cargo);
    assert(vehicles.v[slot_of(JEEP3)].parent == pel + 1);
    vehicle_op(CAMP_VEH_EXIT, JEEP3, CAMP_VEH_UNIT_SELF, 0);

    /* ---- mission_extraction_cliff: enterable true, the player takes p-riderlf (vehicle_test_seat_list), vehicle_load_magic, the cutscene takeoff ---- */
    vehicle_op(CAMP_VEH_ENTERABLE, CLIFF, 1, 0);
    assert(vehicles.v[pel].enterable && !seat_test(CLIFF, "p-riderlf") && !seat_test(CLIFF, "p-riderrf"));
    vehicle_op(CAMP_VEH_LOAD_MAGIC, CLIFF, CAMP_VEH_UNIT_PLAYER, (float)hash("p-riderlf"));
    assert(player_vehicle == pel && player_seat == lf_seat && seat_test(CLIFF, "p-riderlf") && !seat_test(CLIFF, "p-riderrf"));
    assert(vehicles.v[pel].seat_phase == VEHICLE_PHASE_SEATED);                         /* magic: no enter clip */
    vehicle_op(CAMP_VEH_LOAD_MAGIC, CLIFF, CAMP_VEH_UNIT_PLAYER, (float)hash("p-riderlf"));
    assert(player_vehicle == pel && player_seat == lf_seat);                            /* the seat he holds is not free: nothing moves (vehicle_scripting_load_magic) */
    vehicle_op(CAMP_VEH_LOAD_MAGIC, CLIFF, CAMP_VEH_UNIT_PLAYER, (float)hash("no such seat"));
    assert(player_vehicle == pel && player_seat == lf_seat);
    frame();
    float seat_w[3];
    vehicle_model_to_world(&vehicle_defs, &vehicles.v[pel], lf_local, seat_w);
    assert(dist3(seat_w, cam) < 0.5f);                                                  /* the body is at the seat (the eye 0.3 above) */
    vehicle_op(CAMP_VEH_HOVER, CLIFF, 0, 0);
    vehicle_op(CAMP_VEH_RECORDING, CLIFF, 6, 1);
    float before[3];
    memcpy(before, vehicles.v[pel].com, 12);
    for (int k = 0; k < 600; k++) frame();
    assert(dist3(before, vehicles.v[pel].com) > 5.0f);                                  /* the Pelican flies away ... */
    vehicle_model_to_world(&vehicle_defs, &vehicles.v[pel], lf_local, seat_w);
    assert(player_vehicle == pel && dist3(seat_w, cam) < 0.5f);                         /* ... and takes the player with it */

    /* ---- a squad larger than the seats of a flying ship (CAMP_VEH_LOAD_SQUAD, vehicle_ride_overflow): the user's mission_first stall. 14 units for the 10 passenger seats of the Pelican
     *      (the cargo seat is not one): 10 ride, the 4 that cannot are erased (OpenCE lets them fall to the ground; the port has no gravity for actors, they would hang in the air, alive,
     *      for ai_living_count). A Warthog is not a flying ship: its units stand on the ground and keep standing (tests/test_vehicle_scripts.py). ---- */
    {
        static campaign_spawn_t squad[16];
        reset();
        vehicle_bsp = 0;
        create_object(FIRST, 1);
        vehicles_reconcile();
        const int pelican = slot_of(FIRST);
        assert(pelican >= 0);
        campaign.spawn_count = 16; campaign.spawns = squad;
        for (uint32_t k = 0; k < 16; k++) { squad[k].id = k; squad[k].encounter = 1; squad[k].bsp = 0; if (k < 14) campaign.state.spawn_active[0] |= 1u << k; }
        unsigned mask = 0xffffu & ~(1u << cargo_seat);
        vehicle_op(CAMP_VEH_LOAD_SQUAD, FIRST, 1u, (float)mask);
        uint16_t riders[VEHICLE_MAX * VEHICLE_MAX_SEATS];
        const int seated = vehicle_ride_spawns(&vehicles, riders, VEHICLE_MAX * VEHICLE_MAX_SEATS);
        int erased = 0, alive = 0;
        for (uint32_t k = 0; k < 14; k++) { erased += !campaign_spawn_alive(&campaign, k); alive += campaign_spawn_alive(&campaign, k); }
        assert(seated == 10 && erased == 4 && alive == 10);
        for (int k = 0; k < seated; k++) assert(campaign_spawn_alive(&campaign, riders[k]));    /* the riders are exactly the units left alive */
        assert(vehicle_rider_count(&vehicles.v[pelican]) == 10);
        assert(!campaign_spawn_alive(&campaign, 14) && !campaign_spawn_alive(&campaign, 15));  /* units that were never placed are not touched */
        vehicle_op(CAMP_VEH_LOAD_SQUAD, FIRST, 1u, (float)mask);                                  /* a second load of the same list: the seated ones keep their seats, nobody else dies */
        assert(vehicle_ride_spawns(&vehicles, riders, VEHICLE_MAX * VEHICLE_MAX_SEATS) == 10);
        alive = 0;
        for (uint32_t k = 0; k < 14; k++) alive += campaign_spawn_alive(&campaign, k);
        assert(alive == 10);
        campaign.spawn_count = 0; campaign.spawns = NULL;
    }
    printf("0 failures\n");
    return 0;
}
'''


@unittest.skipUnless(CC and (A30 / "vehicles.bin").exists() and (A30 / "vehpaths.bin").exists(), "a30 vehicles.bin / vehpaths.bin not built or no host compiler")
@unittest.skipUnless(INVADER, invader_defs.REASON)
class PelicanGlueTests(unittest.TestCase):
    def test_cargo_flight_and_extraction_in_the_level_glue(self):
        with tempfile.TemporaryDirectory() as folder:
            c = Path(folder) / "pelican.c"
            exe = Path(folder) / "pelican.exe"
            c.write_text(HARNESS)
            build = subprocess.run([CC, "-std=gnu17", "-O1", "-Wall", "-Wextra", "-Werror", "-Wno-unused-function", "-I", str(ROOT / "src"),
                                    "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), str(c), str(ROOT / "src/vehicle.c"), str(ROOT / "src/controls.c"), str(ROOT / "src/anim.c"),
                                    str(ROOT / "src/campaign.c"), str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/source/sw/shz_xmtrx_sw.c"), "-o", str(exe), "-lm"],
                                   capture_output=True, text=True)
            self.assertEqual(build.returncode, 0, build.stderr)
            run = subprocess.run([str(exe), str(A30 / "vehicles.bin"), str(A30 / "vehpaths.bin")], capture_output=True, text=True)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
            self.assertIn("0 failures", run.stdout)


@unittest.skipUnless(CC and (A30 / "vehicles.bin").exists() and (A30 / "vehpaths.bin").exists() and (A30 / "campaign/a30.dccp").exists(),
                     "a30 package / vehicles.bin / vehpaths.bin not built or no host compiler")
@unittest.skipUnless(INVADER, invader_defs.REASON)
class PelicanRouteTests(unittest.TestCase):
    """tests/pelican_route_test.c: the compiled a30 package through mission_first and an extraction, with the real vehicle table (see its header comment)."""

    def test_mission_first_airlift_and_extraction_end_the_map(self):
        with tempfile.TemporaryDirectory() as folder:
            exe = Path(folder) / "pelican_route.exe"
            build = subprocess.run([CC, "-std=gnu17", "-O2", "-ffast-math", "-Wall", "-Wextra", "-Wno-unused-function", "-I", str(ROOT / "src"),
                                    "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), str(ROOT / "tests/pelican_route_test.c"), str(ROOT / "src/campaign.c"), "-lm", "-o", str(exe)],
                                   capture_output=True, text=True)
            self.assertEqual(build.returncode, 0, build.stderr)
            run = subprocess.run([str(exe), str(A30 / "campaign/a30.dccp"), str(A30 / "vehicles.bin"), str(A30 / "vehpaths.bin")], capture_output=True, text=True)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
            self.assertIn("pelican route: passed", run.stdout)
            self.assertIn("airlift:", run.stdout)
            self.assertIn("extraction:", run.stdout)
            self.assertIn("extraction skip: window opened, saved with the player in the seat, reverted, game_won", run.stdout)   # docs/archive/campaign/CUTSCENE_CENSUS.md C1


if __name__ == "__main__":
    unittest.main()
