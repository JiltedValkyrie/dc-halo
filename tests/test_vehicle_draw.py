"""Vehicles spec P-B3: placement and drawing of the gameplay vehicles (docs/archive/feature/VEHICLES.md "Placement and drawing").

* The create / destroy / preview logic of src/level.c (vehicles_reconcile, vehicle_placement_alive, vehicle_placement_grounded, vehicle_preview_pose,
  vehicles_frame, vehicle_trace) and the driver mode glue of P-B4 (vehicle_offer_update, vehicle_player_enter, vehicle_seated_input, vehicle_player_frame,
  vehicle_player_leave, vehicle_exit_fit, vehicle_checkpoint_eye, vehicle_view_position) is regex-copied into a host harness that links the real
  src/vehicle.c, src/controls.c and src/anim.c over a fixture DCVH blob and a one-plane world.
* The pose values and the LOD rule are tested in tests/vehicle_test.c (run by tests/test_vehicle.py).
* The draw wiring of level.c is checked as source rules (the file cannot be built on the host): vehicles have no card rule of their own (Card only on request), a gameplay
  vehicle is never a card, the order of the frame.
* The a30 triangle gate (Warthog near + the seated Chief + two far Warthogs against the object vertex share) is computed from the built models.json.
Nothing here touches a user directory: the harness lives in a temporary directory, assets_build is only read, staging goes to a temporary disc.
"""
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile
import unittest
import unittest.mock

ROOT = Path(__file__).resolve().parents[1]
A30 = ROOT / "assets_build" / "a30"
sys.path.insert(0, str(ROOT / "tools" / "assets"))
sys.path.insert(0, str(ROOT / "tests"))
import mover_fixture  # noqa: E402  (K2-C3: staging a fake map needs a valid .dcc / .dcm pair)
import build_map as bm  # noqa: E402
from tests import invader_defs   # the invader schema: skipped, named, when the definitions are absent (no KeyError)
INVADER = invader_defs.present()
if INVADER:
    import export_vehicles as ev   # noqa: E402
else:
    ev = None

CC = shutil.which(os.environ.get("CC", "gcc"))
LEVEL = (ROOT / "src/level.c").read_text()
FIXTURE = ROOT / "tests/fixtures/vehicles_warthog_model.json"

# level.c: LIST_VERTEX_BUDGET 30000, OBJECT_VERTEX_BUDGET = LIST_VERTEX_BUDGET * 2 / 5 (3 vertices per submitted triangle)
OBJECT_VERTEX_BUDGET = 30000 * 2 // 5
# The P-B3 gate (SPEC D9, re-derived): the player's Warthog near + the seated Chief + two other Warthogs far.  It may spend this much of the object share.
GATE_DRIVING_TRIANGLES = 3000
GATE_PARKED_TRIANGLES = 1820           # three Warthogs, nobody seated: Halo's own low, whose super low is the same geometry (user ruling 2026-10-21): 588 + 2 x 588 = 1764 (decimated: 558 + 2 x 508); Lead 2026-11-09: 1820 for the #176 low-LOD glass (+18 tris a Warthog, 1818 with the seated Chief)


def function(name):
    """the definition of a level.c function (not its forward declaration): signature line ending in `{`, up to the closing brace in column 0"""
    return re.search(rf"^(?:static )?[^\n(]*\b{name}\([^\n]*\)\s*\{{[ \t]*\n.*?^\}}", LEVEL, re.S | re.M).group()


HARNESS = r'''
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sh4zam/shz_sh4zam.h>
#include "dce_mem.h"
#include "vehicle.h"
#include "vehicle_ai.h"
#include "collision.h"
#include "controls.h"
#include "anim.h"

static float walk_vel[2];   /* E2: vehicle_player_leave */
static int vehicle_exit_root_step(unsigned t, int s, float o[3]) { (void)t; (void)s; (void)o; return 0; }

/* ---- stubs for what the copied level.c functions touch ---- */
#define VEHICLE_PREVIEW_FAR_X (-3.4f)
#define VEHICLE_PREVIEW_FAR_Y (-92.1f)
#define VEHICLE_PREVIEW_FAR_Z 59.5f
#define VEHICLE_PREVIEW_FAR_YAW 1.1938052f
typedef struct { uint8_t touched[64], alive[64]; } campaign_t;
typedef struct { float pos[3], yaw; unsigned bsp; } campaign_point_t;
static campaign_t campaign;
static struct { uint32_t tick; struct { int dead, crouched; } player; } gameplay;
static int g_floor_enabled = 1;
static float g_floor_z = 91.0f;
static campaign_point_t g_start = { { 0.0f, 0.0f, 91.0f }, 0.0f, 0 };
static long g_traces;
static int campaign_object_alive(const campaign_t *c, uint32_t name, int initially) {
    if (name >= 64 || !c->touched[name]) return initially;
    return c->alive[name] != 0;
}
static void campaign_object_end(campaign_t *c, uint32_t name) { if (name < 64) { c->touched[name] = 1; c->alive[name] = 0; } }   /* P-C2: a recording_play_and_delete ended */
static const campaign_point_t *campaign_start_point(const campaign_t *c, unsigned bsp) { (void)c; (void)bsp; return &g_start; }
int coll_loaded(void) { return 1; }
int coll_ground(float pos[3], float max_drop) {   /* the one plane: drop the sphere centre onto it (collision.c: COLL_RADIUS above the floor) */
    float top = g_floor_z + COLL_RADIUS;
    if (!g_floor_enabled || pos[2] < top - 0.001f || pos[2] - max_drop > top) return 0;
    pos[2] = top;
    return 1;
}
int coll_trace_body(const float a[3], const float b[3], coll_trace_t *t) { (void)a; (void)b; t->fraction = 1.0f; return 0; }   /* open ground */
float coll_eye_offset(float head) { return 0.62f - (COLL_HEAD - head); }
int coll_trace(const float a[3], const float b[3], float radius, coll_trace_t *t) {
    (void)radius;
    g_traces++;
    t->fraction = 1.0f; t->normal[0] = t->normal[1] = 0.0f; t->normal[2] = 1.0f; t->push[0] = t->push[1] = 0.0f; t->material = COLL_MATERIAL_NONE;
    if (!g_floor_enabled || a[2] < g_floor_z || b[2] >= g_floor_z) return 0;
    t->fraction = (a[2] - g_floor_z) / (a[2] - b[2]);
    return 1;
}
#define VEHICLE_TYPES_MAX 8
static vehicle_defs_t vehicle_defs;
static int vehicle_ready = 1, vehicle_preview, vehicle_preview_placed, vehicle_bsp, mp_mode;
#include "seat_view.h"
static struct { int on, have; } scam;
#include "vehsound.h"   /* vehicle_horn_gate (Halo: DCE DEPARTURE horn), the one rule vehicle_seated_input copies */
static int vehicle_horn_want;   /* level.c: the horn's hold this frame (vehicle_seated_input) */
static float vehicle_horn_at[3];   /* level.c: where it sounds */
static int cinema_mode;   /* level.c: a scripted cutscene holds the camera (0 here) */
static int firefight_mode;   /* level.c: FIREFIGHT (FFVEH: vehicles_reconcile leaves a FIREFIGHT run's vehicles alone); 0 here, the campaign */
#define MP_VEH_OK(pi) 1   /* level.c: the campaign build's value (F15.v: only the MP ELF filters a match's placements, tests/mp_vehicles_test.c) */
enum { OV_VEHICLE = 0 };   /* outpost_voice.h: the player's "getting in" line; vehicle_player_action says it only in FIREFIGHT */
static void ff_say(unsigned who, unsigned what) { (void)who; (void)what; }
static unsigned char actor_vehicle[32];   /* level.c: the vehicle each seated AI rider is in (OBJECT DISTANCE); vehicles_frame clears it */
static vehicles_t vehicles;
static float vehicle_accum;
static int16_t vehicle_model[VEHICLE_TYPES_MAX];
static uint32_t vehicle_traces_frame, vehicle_retry_tick;
static uint64_t vehicle_row_warned, vehicle_drawn_rows;   /* R2 / R6 serial rows (level.c) */
static int campaign_mode = 1;   /* level.c: vehicle_trace adds the machines' collision in campaign mode (doors spec F1; the a30 bridge) */
typedef struct { int unused; } devices_t;
static devices_t devices;       /* the harness has no machines: a miss, so the BSP stand-in decides as before */
static float devices_trace(const devices_t *d, const float a[3], const float b[3], float radius, float normal[3]) { (void)d; (void)a; (void)b; (void)radius; (void)normal; return 1.0f; }

/* ---- the player's side: the statics of level.c the driver mode glue reads and writes ---- */
#define VEHICLE_SEATS_DRAWN 8
#define MOUSE_RADIANS_PER_PIXEL 0.0022f
#define VEHICLE_SEAT_EYE 0.30f        /* level.c: the same values, asserted by WiringSourceRules.test_driver_mode_wiring */
#define VEHICLE_OFFER_RADIUS 10.0f
typedef struct { uint8_t ok; uint16_t node; int16_t idle, enter, exit; uint32_t enter_snd, exit_snd; anim_mat_t local; } vehicle_seat_draw_t;   /* level.c: the seat clips' sound tags (#4) */
static void world_sound(const float pos[3], uint32_t sound, int volume) { (void)pos; (void)sound; (void)volume; }
static int dmgt_has(uint32_t name) { (void)name; return 0; }   /* src/dmgtarget.h: d40's damage detectors, none in the harness */
static int dmgt_health_milli(uint32_t name) { (void)name; return 1000; }
static vehicle_seat_draw_t vehicle_seat_draw[VEHICLE_TYPES_MAX][VEHICLE_SEATS_DRAWN];
static int player_vehicle = -1, player_seat = -1, player_body = -1;
static vehicle_marker_t vehicle_seat_marker[VEHICLE_TYPES_MAX][VEHICLE_MAX_SEATS], vehicle_cam_marker[VEHICLE_TYPES_MAX][VEHICLE_MAX_SEATS];
static vehicle_control_t vehicle_ctl[VEHICLE_MAX];
static const vehicle_fighter_ops_t *vehicle_ai_view;   /* VEHICLES P4: the AI ground drivers; tests/test_vehicle_ai.py runs the real vehicle_ai.c */
int vehicle_ai_frame(const vehicles_t *vs, const vehicle_defs_t *defs, const vehicle_fighter_ops_t *ops, const vehicle_world_t *world, vehicle_control_t ctl[VEHICLE_MAX]) {
    (void)vs; (void)defs; (void)ops; (void)world; (void)ctl; return 0;
}
static unsigned vehicle_gun_player_held;   /* CE fidelity G / V1: the seated player's triggers and facing (vehicle_seated_input) */
static float vehicle_gun_player_aim[3];
static void vehicle_guns_frame(float dt) { (void)dt; }   /* the vehicle weapons: tests/vehweapon_test.c (test_weapons.py VehicleWeaponTests) */
static void vehicle_runover_frame(void) {}   /* the run-over: tests/vehicle_test.c test_runover */
static void seat_pose_invalidate(void) {}   /* RIDERPOSE: the cached seat frames after the vehicles step; no seat pose in this harness */
static void unload_watch_add(int slot) { (void)slot; }   /* AIPOST: the unit that left a vehicle is watched; none here */
static void vehicle_pilot_reset_all(void) {}   /* the pilots' fire state: tests/test_banshee_pilot_fire.py */
static void vehicle_movie_keep_drop(void) {}   /* the table kept across a baked scene: tests/test_level_regressions.py pins its order */
static void vehicle_switch_clear(void) {}      /* the kept seat of a gameplay BSP switch (level.c vehicle_switch_*): tests/test_level_regressions.py pins it */
static void objpvs_refresh(void) {}            /* OBJPVS: every vehicle steps here, none is out of a PVS */
static uint8_t vehicle_carried[VEHICLE_MAX];   /* 1: a row the BSP switch carried into this BSP (vehicle_switch_rows); the reconcile reads it */
static int loading_bsp;                        /* level.c: the BSP being loaded */
static int firefight_mode;                     /* level.c: 0 in campaign */
static int mp_mode;                            /* level.c: 0 in campaign */
static int g_cluster_split;   /* 5b only: x > 0 is inside the new BSP; else every point is in a cluster (#377: vehicle_exit_fit takes a spot only in one) */
static int cluster_at(const float p[3]) { return !g_cluster_split || p[0] > 0.0f ? 1 : -1; }   /* level.c: the new BSP's cluster of a point; this harness has no structure */
static void vehicle_table_put_back(const vehicles_t *table, int slot, int seat);
typedef struct { float seat[3]; int vi; int relaxed; float centre[3]; } vehicle_exit_ctx_t;   /* level.c */
static struct { uint32_t type_count; float *reach; } vehicle_coll;   /* level.c vehcoll_t: no hulls in this harness */
static int vehicle_hull_solid(unsigned type) { (void)type; return 0; }   /* VEHICLES B: no hulls in this harness (tests/test_vehcoll.py) */
static int vehicle_hull_inside(int vi, const float p[3]) { (void)vi; (void)p; return 0; }
static int vehicle_hull_pill(int vi, const float base[3]) { (void)vi; (void)base; return 0; }   /* #284: no hulls here (tests/exit_spot_test.c runs the real one) */
static int vehcoll_trace(const void *vc, const vehicles_t *vs, const vehicle_defs_t *defs, const float a[3], const float b[3], float radius, int ignore, uint64_t skip, coll_trace_t *t) {
    (void)vc; (void)vs; (void)defs; (void)a; (void)b; (void)radius; (void)ignore; (void)skip; t->fraction = 1.0f; return 0; }   /* #284: no hulls (vehicle_hull_solid 0 returns first) */
static uint8_t vehicle_left_now;   /* #284: level.c's, beside vehicle_player_leave */
static uint32_t vehicle_armed_types(void) { return 0; }   /* no weapons.bin here: no type is armed */
static vehicle_action_t vehicle_offer;
static float vehicle_player_last[3];
static int vehicle_player_last_valid;
static int vehicle_enter_instant;   /* P-C2: vehicle_load_magic enters without the enter clip */
static struct { struct { anim_set_t set; } *graph; } models[1];
static float cam[3], yaw, pitch, fwd_axis[3], aim_fwd[3], player_head = COLL_HEAD, player_fall, aim_yaw_held, aim_pitch_held, throttle_forward, throttle_left;
static float reload_hold;
static int player_grounded, player_input_off, cinematic_on, zoom_level = -1, aim_has, swap_slot = -1, viewmodel_inits;
static uint8_t swap_latched;
static uint8_t skull_held;   /* #33: a held skull is put down on entering a seat */
static int skull_drops;
static void skull_drop(const float feet[3]) { (void)feet; skull_held = 0; skull_drops++; }
static int skull_head_start(void) { return 0; }   /* #473: level.c's HEAD START test; off here, so a seat still puts the skull down (#33) */
static struct { uint8_t trigger_state; int16_t melee_ticks; } weapon;   /* weapon.c: the trigger state is read, the melee swing is cleared on entering a seat */
enum { WPN_TRIGGER_IDLE, WPN_TRIGGER_CHARGING, WPN_TRIGGER_CHARGED };
static int last_prompt_kind = -1, last_prompt_a0, last_prompt_a1, last_swap_prompt = -2;
static void hud_game_vehicle_prompt(int kind, int a0, int a1) { last_prompt_kind = kind; last_prompt_a0 = a0; last_prompt_a1 = a1; }
static void hud_game_swap_prompt(int item) { last_swap_prompt = item; }
static void viewmodel_init(void) { viewmodel_inits++; }
static void set_camera(void) {
    shz_sincos_t y = shz_sincosf(yaw), p = shz_sincosf(pitch);
    fwd_axis[0] = p.cos * y.cos; fwd_axis[1] = p.cos * y.sin; fwd_axis[2] = p.sin;
    aim_fwd[0] = fwd_axis[0]; aim_fwd[1] = fwd_axis[1]; aim_fwd[2] = fwd_axis[2];   /* level.c keeps the unshaken camera in aim_fwd (F-VIEW-SHAKE); the stub has no shake */
}
typedef struct { int unused; } aim_control_t;
static int aim_tags_load(void) { return -1; }   /* no aim tags: the plain rates of vehicle_seated_input */
static const aim_control_t *aim_tags_control(void) { return NULL; }
static float aim_look_function(const aim_control_t *c, float input) { (void)c; return input; }
static float aim_look_rate(const aim_control_t *c, int axis, float input, float *accel, float dt) { (void)c; (void)axis; (void)accel; (void)dt; return input; }
static float aim_pitch_input(float held) { float v = 0.3f + 1.4f * held; return v > 1.0f ? 1.0f : v; }
static struct { vehicles_t vehicles; int vehicles_valid, vehicles_bsp, vehicle_seat, vehicle_seat_slot; } checkpoint;   /* the P-B6 fields of level.c checkpoint_t */
static int vehicle_checkpoint_pending;
static void vehicle_player_frame(float feet[3]);
static void vehicle_riders_frame(void) {}   /* P-B5: tests/test_vehicle_scripts.py runs the real one against real actors */
static void vehicle_lost_riders(void) {}    /* work item E: the units of a deleted vehicle (vehicles_reconcile ends with it); tests/test_vehicle_scripts.py runs the real one */
static void vehicle_player_rule(int vi, vehicle_entrant_t *rule) { (void)vi; memset(rule, 0, sizeof(*rule)); }   /* 9c P1: no actors here; tests/test_vehicle_scripts.py runs the real one */
''' + "\n".join(function(n) for n in ("vehicle_trace", "vehicle_placement_alive", "vehicle_placement_grounded", "vehicle_preview_far_pose", "vehicle_preview_pose", "vehicles_reconcile",
          "vehicle_reconnect_row", "vehicle_switch_rows", "vehicle_player_clear", "vehicle_clip_ticks", "vehicle_body_centre", "vehicle_offer_update", "vehicle_player_enter", "vehicle_player_action", "vehicle_exit_hint",
          "vehicle_exit_sphere_touches", "vehicle_exit_fit", "vehicle_exit_spot_of", "vehicle_player_exit_point", "vehicle_player_leave", "vehicle_checkpoint_eye", "vehicle_checkpoint_save", "vehicle_checkpoint_restore", "vehicle_checkpoint_apply", "vehicle_carried_mark", "vehicle_table_put_back", "vehicle_player_frame", "vehicle_player_request_exit", "vehicle_seated_input",
          "vehicle_view_position", "vehicles_frame")) + r'''

static int live_count(void) { int n = 0; for (int i = 0; i < VEHICLE_MAX; i++) n += vehicles.v[i].created; return n; }
static void reset(void) { vehicles_init(&vehicles); memset(&campaign, 0, sizeof(campaign)); vehicle_accum = 0; vehicle_preview = vehicle_preview_placed = 0; gameplay.tick = 0; vehicle_retry_tick = 0; }
static void create_object(unsigned name, int alive) { campaign.touched[name] = 1; campaign.alive[name] = (uint8_t)alive; }
static int placement_named(int name) {
    for (unsigned i = 0; i < vehicle_defs.placement_count; i++) if (vehicle_defs.placements[i].name_index == name) return (int)i;
    return -1;
}

int main(int argc, char **argv) {
    (void)argc;
    FILE *f = fopen(argv[1], "rb");
    assert(f);
    fseek(f, 0, SEEK_END);
    size_t size = (size_t)ftell(f);
    fseek(f, 0, SEEK_SET);
    void *blob = malloc(size + 32);
    assert(fread(blob, 1, size, f) == size);
    fclose(f);
    assert(vehicles_load(&vehicle_defs, blob, size) == VEHICLE_LOAD_OK);
    for (int i = 0; i < VEHICLE_TYPES_MAX; i++) vehicle_model[i] = -1;
    vehicle_model[0] = 0;   /* the Warthog's model is loaded */
    vehicle_bsp = 0;
    int jeep = placement_named(12);   /* BSP 0, not placed */
    assert(jeep >= 0 && (vehicle_defs.placements[jeep].flags & DCVH_PLACEMENT_NOT_PLACED));

    /* 1. a `not placed` scenario vehicle does not exist until a script creates it (object_new_from_scenario) */
    reset();
    vehicles_reconcile();
    assert(live_count() == 0);

    /* 2. object_create (CAMP_OBJECT, the object-name bit) creates it at its placement, once; a second reconcile and a second object_create are no-ops */
    create_object(12, 1);
    vehicles_reconcile();
    assert(live_count() == 1);
    int slot = vehicle_find_placement(&vehicles, jeep);
    assert(slot >= 0);
    const vehicle_t *v = &vehicles.v[slot];
    assert(fabsf(v->com[0] - vehicle_defs.placements[jeep].pos[0]) < 1e-3f && fabsf(v->com[1] - vehicle_defs.placements[jeep].pos[1]) < 1e-3f);
    assert(fabsf(v->com[2] - (vehicle_defs.placements[jeep].pos[2] + vehicle_defs.types[0].bounding_radius * 0.5f)) < 1e-3f);   /* vehicle_new */
    vehicles_reconcile(); create_object(12, 1); vehicles_reconcile();
    assert(live_count() == 1 && vehicle_find_placement(&vehicles, jeep) == slot);

    /* 3. the frame runs the solver: physics settles it on the floor (the first Warthog is created at its placement and physics settles it) */
    for (int i = 0; i < 90; i++) { float focus[3] = { v->com[0], v->com[1], v->com[2] }; gameplay.tick++; vehicles_frame(1.0f / 30.0f, focus); }
    assert(vehicles.v[slot].created && vehicles.v[slot].com[2] < vehicle_defs.placements[jeep].pos[2] - 0.2f);
    assert(fabsf(vehicles.v[slot].com[2] - (g_floor_z + 0.354f)) < 0.1f && vehicles.v[slot].at_rest);
    assert(vehicle_traces_frame <= 34 * VEHICLE_MAX_STEPS);

    /* 4. object_destroy removes it */
    create_object(12, 0);
    vehicles_reconcile();
    assert(live_count() == 0);

    /* 5. the BSP: a placement of the other BSP is not created in this one, and is in its own */
    int other = placement_named(42);   /* bsp_mask 2 */
    assert(other >= 0 && vehicle_defs.placements[other].bsp_mask == 2);
    create_object(42, 1);
    vehicles_reconcile();
    assert(live_count() == 0);
    vehicle_bsp = 1;
    vehicles_reconcile();
    assert(live_count() == 1 && vehicle_find_placement(&vehicles, other) >= 0);
    vehicle_bsp = 0;
    vehicles_reconcile();
    assert(live_count() == 0);   /* leaving the BSP removes it */

    /* 5b. a BSP switch (vehicle_switch_rows, level.c): a vehicle whose placement is in the old BSP stays alive while its centre is inside the new one,
     * and stays alive parked (VEH_F_OUTSIDE_BSP) when outside every cluster (OpenCE objects.c:2446 / :2079) */
    g_cluster_split = 1;
    reset();
    create_object(12, 1);
    vehicle_bsp = 0; loading_bsp = 0;
    vehicles_reconcile();
    slot = vehicle_find_placement(&vehicles, jeep);
    assert(slot >= 0);
    vehicles.v[slot].com[0] = 5.0f;   /* driven across the switch: inside the new BSP */
    vehicle_bsp = 1; loading_bsp = 1;
    vehicle_switch_rows();
    assert(vehicle_carried[slot] == 1 && vehicles.v[slot].created && !vehicle_outside_bsp(&vehicles.v[slot]));
    vehicles_reconcile();
    assert(vehicles.v[slot].created && vehicle_find_placement(&vehicles, jeep) == slot && vehicle_carried[slot] == 1 && !vehicle_outside_bsp(&vehicles.v[slot]));
    {   /* #406 (her v0.86 b1 d40 run): a revert to a checkpoint taken after the switch keeps the carried jeep (it was destroyed as "another BSP") */
        const int ready = vehicle_ready;
        vehicle_ready = 1;
        vehicle_checkpoint_save();
        vehicle_checkpoint_restore();
        memset(vehicle_carried, 0, sizeof(vehicle_carried));   /* vehicle_models_load clears the flags before the table comes back */
        vehicle_checkpoint_apply();
        assert(vehicles.v[slot].created && vehicle_carried[slot] == 1 && !vehicle_outside_bsp(&vehicles.v[slot]));
        vehicles_reconcile();
        assert(vehicles.v[slot].created && vehicle_find_placement(&vehicles, jeep) == slot && live_count() == 1);
        vehicle_ready = ready;
    }
    reset();
    create_object(12, 1);
    vehicle_bsp = 0; loading_bsp = 0;
    vehicles_reconcile();
    slot = vehicle_find_placement(&vehicles, jeep);
    vehicles.v[slot].com[0] = -5.0f;   /* outside the new BSP: stays alive, parked */
    vehicle_bsp = 1; loading_bsp = 1;
    vehicle_switch_rows();
    assert(vehicles.v[slot].created && live_count() == 1 && vehicle_carried[slot] == 1 && vehicle_outside_bsp(&vehicles.v[slot]));
    vehicles_reconcile();
    assert(vehicles.v[slot].created && live_count() == 1 && vehicle_outside_bsp(&vehicles.v[slot]));
    {   /* checkpoint revert while parked in BSP 1 keeps it parked */
        const int ready = vehicle_ready;
        vehicle_ready = 1;
        vehicle_checkpoint_save();
        vehicle_checkpoint_restore();
        memset(vehicle_carried, 0, sizeof(vehicle_carried));
        vehicle_checkpoint_apply();
        assert(vehicles.v[slot].created && vehicle_carried[slot] == 1 && vehicle_outside_bsp(&vehicles.v[slot]));
        vehicle_ready = ready;
    }
    /* returning to BSP 0 (where com[0] == -5.0f is in a cluster) clears VEH_F_OUTSIDE_BSP and vehicle_carried, keeping parked position */
    g_cluster_split = 0;
    vehicle_bsp = 0; loading_bsp = 0;
    vehicle_switch_rows();
    assert(vehicles.v[slot].created && !vehicle_outside_bsp(&vehicles.v[slot]) && vehicle_carried[slot] == 0);
    assert(vehicles.v[slot].com[0] == -5.0f);
    /* object_destroy while parked in BSP 1 (even with model unloaded) deletes it */
    g_cluster_split = 1;
    vehicle_bsp = 1; loading_bsp = 1;
    vehicle_switch_rows();
    assert(vehicle_outside_bsp(&vehicles.v[slot]));
    vehicle_model[0] = -1;
    create_object(12, 0);
    vehicles_reconcile();
    assert(live_count() == 0);
    vehicle_model[0] = 0;
    /* creating a vehicle whose bsp_mask holds the loaded BSP but com is outside every cluster starts parked */
    reset();
    create_object(12, 1);
    vehicle_bsp = 0; loading_bsp = 0;
    {
        dcvh_placement_t *rows = (dcvh_placement_t *)vehicle_defs.placements;
        const float old_x = rows[jeep].pos[0];
        rows[jeep].pos[0] = -5.0f;
        vehicles_reconcile();
        slot = vehicle_find_placement(&vehicles, jeep);
        assert(slot >= 0 && vehicle_outside_bsp(&vehicles.v[slot]));
        rows[jeep].pos[0] = old_x;
    }
    vehicle_bsp = 0; loading_bsp = 0;
    g_cluster_split = 0;

    /* 6. a type whose model is not loaded (phase C types, or no model in this BSP) is not created, whatever the script says */
    reset();
    create_object(12, 1);
    vehicle_model[0] = -1;
    vehicles_reconcile();
    assert(live_count() == 0);
    vehicle_model[0] = 0;

    /* 7. a placed (not `not placed`) vehicle exists from the start: patch the row's flag in a copy of the table */
    reset();
    {
        dcvh_placement_t *rows = (dcvh_placement_t *)vehicle_defs.placements;
        rows[jeep].flags = 0;
        vehicles_reconcile();
        assert(live_count() == 1);
        create_object(12, 0);   /* object_destroy of a placed one */
        vehicles_reconcile();
        assert(live_count() == 0);
        rows[jeep].flags = DCVH_PLACEMENT_NOT_PLACED;
    }

    /* 8. the dev preview: the grounded Warthogs of the BSP exist from the start, the first beside the player's start, empty (P-B4: the player boards it) */
    reset();
    vehicle_preview = 1;
    vehicles_reconcile();
    int bsp0 = 0;
    for (unsigned i = 0; i < vehicle_defs.placement_count; i++) bsp0 += vehicle_defs.placements[i].bsp_mask == 1;
    assert(bsp0 >= 3 && live_count() == bsp0);
    assert(vehicle_preview_placed);
    int first = vehicle_find_placement(&vehicles, jeep);
    assert(first >= 0 && fabsf(vehicles.v[first].com[0] - 9.0f) < 0.01f && fabsf(vehicles.v[first].com[1]) < 0.01f);   /* start + 9 along yaw 0 */
    assert(vehicle_driver_seat(&vehicle_defs, 0) >= 0 && !vehicle_occupied(&vehicles.v[first]));
    assert(fabsf(vehicles.v[first].forward[1] - 1.0f) < 1e-3f);   /* yaw + 90 degrees: side on to the player */
    int riders = 0;
    for (int i = 0; i < VEHICLE_MAX; i++) for (int s = 0; s < VEHICLE_MAX_SEATS; s++) riders += vehicles.v[i].rider[s] != 0;
    assert(riders == 0);   /* nobody is seated by the preview any more */
    vehicles_reconcile();
    assert(live_count() == bsp0);

    /* 9. the preview skips a placement with no ground under it (the Pelican airlift jeeps) */
    reset();
    vehicle_preview = 1;
    g_floor_enabled = 0;
    vehicles_reconcile();
    assert(live_count() == 0);
    g_floor_enabled = 1;

    /* 10. a preview vehicle is not destroyed when it is not "alive" in the campaign state */
    reset();
    vehicle_preview = 1;
    vehicles_reconcile();
    gameplay.tick++;
    vehicles_reconcile();
    assert(live_count() == bsp0);

    /* 11. driver mode (SPEC D8, D10): walk to a parked Warthog, the prompt, the action button, drive, exit.  The plane world, synthetic seat markers
     * (the real ones come from the model), no Chief clips: the enter and exit are instant here (vehicle_clip_ticks 0). */
    reset();
    vehicle_player_clear();
    create_object(12, 1);
    vehicles_reconcile();
    slot = vehicle_find_placement(&vehicles, jeep);
    assert(slot >= 0);
    v = &vehicles.v[slot];
    memset(vehicle_seat_marker, 0, sizeof(vehicle_seat_marker));
    {
        const float mp[3][3] = { { 0.0f, 0.35f, 0.45f }, { 0.0f, -0.35f, 0.45f }, { -1.1f, 0.0f, 0.7f } };
        for (int s = 0; s < 3; s++) { vehicle_seat_marker[0][s].ok = 1; memcpy(vehicle_seat_marker[0][s].pos, mp[s], 12); vehicle_seat_marker[0][s].r[0] = vehicle_seat_marker[0][s].r[4] = vehicle_seat_marker[0][s].r[8] = 1.0f; }
    }
    float focus[3] = { v->com[0], v->com[1], g_floor_z };   /* the player is at the vehicle: inside the simulation radius */
    for (int i = 0; i < 120; i++) { gameplay.tick++; vehicles_frame(1.0f / 30.0f, focus); }
    assert(v->at_rest);
    /* the player stands beside the driver door: the body centre 0.5 wu out from the entry point */
    {
        const float *eo = vehicle_defs.seats[vehicle_defs.types[0].first_seat].enter_offset;
        float local[3] = { eo[0], 0.35f + eo[1] + 0.5f, 0.45f + eo[2] }, centre[3];
        vehicle_model_to_world(&vehicle_defs, v, local, centre);
        cam[0] = centre[0]; cam[1] = centre[1]; cam[2] = centre[2] + coll_eye_offset(player_head) - 0.5f * player_head;
    }
    float feet[3] = { cam[0], cam[1], cam[2] - coll_eye_offset(player_head) - COLL_RADIUS };
    vehicle_offer_update(1.0f / 30.0f, feet);
    vehicle_offer_update(1.0f / 30.0f, feet);
    assert(vehicle_offer.result == VEH_ACT_ENTER_VEHICLE && vehicle_offer.object == slot && vehicle_offer.seat == 0);
    assert(last_prompt_kind == 1 && last_swap_prompt == -1);
    weapon.trigger_state = WPN_TRIGGER_CHARGED;   /* unit_overcharged: a held charged shot blocks the seat */
    vehicle_offer_update(1.0f / 30.0f, feet);
    assert(vehicle_offer.result == VEH_ACT_RELOAD);
    weapon.trigger_state = WPN_TRIGGER_IDLE;
    vehicle_offer_update(1.0f / 30.0f, feet);
    assert(vehicle_offer.result == VEH_ACT_ENTER_VEHICLE);
    assert(last_prompt_a0 == vehicle_defs.seats[vehicle_defs.types[0].first_seat].icon_text && last_prompt_a1 == vehicle_defs.types[0].icon_text);
    /* walking away takes the prompt back; too fast to board */
    {
        float away[3] = { feet[0] + 20.0f, feet[1], feet[2] };
        float saved[3] = { cam[0], cam[1], cam[2] };
        cam[0] += 20.0f;
        vehicle_offer_update(1.0f / 30.0f, away);
        assert(vehicle_offer.result == VEH_ACT_RELOAD && last_prompt_kind == 0);
        memcpy(cam, saved, 12);
        float fast[3] = { feet[0] + 3.0f, feet[1], feet[2] };   /* 3 wu in one tick: far over the 0.1 wu/tick limit */
        vehicle_offer_update(1.0f / 30.0f, fast);
        assert(vehicle_offer.result == VEH_ACT_RELOAD);
        vehicle_offer_update(1.0f / 30.0f, feet);
        vehicle_offer_update(1.0f / 30.0f, feet);
        assert(vehicle_offer.result == VEH_ACT_ENTER_VEHICLE);
    }
    float yaw0 = shz_atan2f(v->forward[1], v->forward[0]);
    yaw = yaw0; pitch = 0.0f;
    vehicle_player_enter(vehicle_offer.object, vehicle_offer.seat);
    assert(player_vehicle == slot && player_seat == 0 && v->driver == 0 && v->rider[0] == 1 && vehicle_offer.result == VEH_ACT_RELOAD && last_prompt_kind == 0);
    assert(v->seat_phase == VEHICLE_PHASE_SEATED);   /* no Chief clips in the harness: the seat is taken at once */
    {   /* the body follows the seat; the exit prompt shows */
        vehicles_frame(1.0f / 30.0f, feet);
        float seat_w[3];
        vehicle_model_to_world(&vehicle_defs, v, vehicle_seat_marker[0][0].pos, seat_w);
        assert(fabsf(cam[2] - (seat_w[2] + v->up[2] * VEHICLE_SEAT_EYE)) < 1e-3f && fabsf(cam[0] - seat_w[0]) < 0.05f);
        assert(fabsf(feet[2] - (cam[2] - coll_eye_offset(player_head) - COLL_RADIUS)) < 1e-4f);
        assert(last_prompt_kind == 2 && last_prompt_a0 == vehicle_defs.types[0].icon_text);
    }
    /* full throttle forward for three seconds, looking along the truck: it gathers speed along its heading */
    controls_out_t co;
    memset(&co, 0, sizeof(co));
    co.value[ACT_FORWARD] = 1.0f;
    float x0 = v->com[0], y0 = v->com[1];
    for (int i = 0; i < 90; i++) { gameplay.tick++; vehicle_seated_input(&co, 1.0f / 30.0f, 1.0f, 1.0f, 0); vehicles_frame(1.0f / 30.0f, feet); }
    assert(player_vehicle == slot && v->speed > 0.2f);
    float travelled = (v->com[0] - x0) * v->forward[0] + (v->com[1] - y0) * v->forward[1];
    assert(travelled > 5.0f);
    assert(fabsf(cam[0] - v->com[0]) < 3.0f);   /* the body is in the truck */
    /* steering by looking: the look right turns the facing right and the truck follows */
    co.value[ACT_LOOK_RIGHT] = 1.0f;
    float h0 = shz_atan2f(v->forward[1], v->forward[0]);
    for (int i = 0; i < 60; i++) { gameplay.tick++; vehicle_seated_input(&co, 1.0f / 30.0f, 1.0f, 1.0f, 0); vehicles_frame(1.0f / 30.0f, feet); }
    float h1 = shz_atan2f(v->forward[1], v->forward[0]);
    assert(h1 < h0 - 0.2f);   /* yaw falls turning right (set_camera: right = (sin yaw, -cos yaw)) */
    assert(yaw < yaw0 - 0.2f);
    assert(fabsf(pitch) <= 0.5236f + 1e-4f);
    co.value[ACT_LOOK_RIGHT] = 0.0f;
    /* the chase camera is behind and above, looking along the facing */
    {
        float cp[3] = { 0, 0, 0 };
        assert(vehicle_view_position(cp));
        float dx = cp[0] - v->com[0], dy = cp[1] - v->com[1];
        float along = dx * cosf(yaw) + dy * sinf(yaw);
        assert(along < -1.0f && cp[2] > v->com[2] - 1.0f);
    }
    /* the handbrake (jump held) and no throttle bring it to a stop */
    co.value[ACT_FORWARD] = 0.0f;
    co.held |= 1u << ACT_JUMP;
    for (int i = 0; i < 240; i++) { gameplay.tick++; vehicle_seated_input(&co, 1.0f / 30.0f, 1.0f, 1.0f, 0); vehicles_frame(1.0f / 30.0f, feet); }
    assert(fabsf(v->speed) < 0.001f);
    co.held = 0;
    /* a checkpoint taken now saves the spot outside the seat, not the seat */
    {
        float eye[3];
        vehicle_checkpoint_eye(eye);
        float left[3] = { v->up[1] * v->forward[2] - v->up[2] * v->forward[1], v->up[2] * v->forward[0] - v->up[0] * v->forward[2], v->up[0] * v->forward[1] - v->up[1] * v->forward[0] };
        float lateral = (eye[0] - v->com[0]) * left[0] + (eye[1] - v->com[1]) * left[1];
        assert(fabsf(lateral) > 0.35f);
        assert(fabsf(eye[2] - (g_floor_z + COLL_RADIUS + coll_eye_offset(player_head))) < 1e-3f);
    }
    /* the action button: one press exits (an instant exit here), the body lands outside beside the seat on the floor, the weapon is readied */
    co.pressed = 1u << ACT_RELOAD;
    int inits = viewmodel_inits;
    gameplay.tick++;
    walk_vel[0] = walk_vel[1] = 77.0f; player_fall = 77.0f;   /* poison: the leave must overwrite all three */
    vehicle_seated_input(&co, 1.0f / 30.0f, 1.0f, 1.0f, 0);
    co.pressed = 0;
    assert(v->seat_phase == VEHICLE_PHASE_EXIT_DONE);
    vehicles_frame(1.0f / 30.0f, feet);
    assert(walk_vel[0] != 77.0f && walk_vel[1] != 77.0f && player_fall != 77.0f && isfinite(walk_vel[0]) && isfinite(walk_vel[1]) && isfinite(player_fall));   /* E2: fly[] carried into walk_vel and player_fall = -fly[2] (units.c:3287-3293) */
    assert(player_vehicle == -1 && v->driver == -1 && v->rider[0] == 0 && viewmodel_inits == inits + 1);
    {
        float left[3] = { v->up[1] * v->forward[2] - v->up[2] * v->forward[1], v->up[2] * v->forward[0] - v->up[0] * v->forward[2], v->up[0] * v->forward[1] - v->up[1] * v->forward[0] };
        float lateral = (cam[0] - v->com[0]) * left[0] + (cam[1] - v->com[1]) * left[1];
        assert(fabsf(lateral) > 0.35f);                                     /* outside the seat's side of the hull */
        assert(fabsf(cam[2] - (g_floor_z + COLL_RADIUS + coll_eye_offset(player_head))) < 1e-3f && !player_grounded);   /* E2: leaves airborne, units.c:3287-3293 */
        assert(last_prompt_kind == 0);
    }
    assert(vehicles.last_exit_vehicle == slot);
    /* 12. a death throws the player out of the seat */
    vehicle_player_clear();
    {
        const float *eo = vehicle_defs.seats[vehicle_defs.types[0].first_seat].enter_offset;
        float local[3] = { eo[0], 0.35f + eo[1] + 0.5f, 0.45f + eo[2] }, centre[3];
        vehicle_model_to_world(&vehicle_defs, v, local, centre);
        cam[0] = centre[0]; cam[1] = centre[1]; cam[2] = centre[2] + coll_eye_offset(player_head) - 0.5f * player_head;
        feet[0] = cam[0]; feet[1] = cam[1]; feet[2] = cam[2] - coll_eye_offset(player_head) - COLL_RADIUS;
    }
    vehicles.v[slot].ang[0] = vehicles.v[slot].ang[1] = vehicles.v[slot].ang[2] = 0.0f;
    vehicle_offer_update(1.0f / 30.0f, feet);
    vehicle_offer_update(1.0f / 30.0f, feet);
    assert(vehicle_offer.result == VEH_ACT_ENTER_VEHICLE);
    vehicle_player_enter(vehicle_offer.object, vehicle_offer.seat);
    assert(player_vehicle == slot);
    gameplay.player.dead = 1;
    vehicles_frame(1.0f / 30.0f, feet);
    assert(player_vehicle == -1 && v->driver == -1 && v->rider[0] == 0);
    gameplay.player.dead = 0;
    /* 13. the vehicle goes away under the player (a script object_destroy): he is on foot where he was */
    vehicle_player_clear();
    vehicle_offer_update(1.0f / 30.0f, feet);
    vehicle_offer_update(1.0f / 30.0f, feet);
    vehicle_player_enter(vehicle_offer.object, vehicle_offer.seat);
    assert(player_vehicle == slot);
    vehicle_destroy(&vehicles, slot);
    vehicles_frame(1.0f / 30.0f, feet);
    assert(player_vehicle == -1);

    /* 14. P-B6 (SPEC D11): the checkpoint keeps the table bit for bit and the seat; a revert, a saved game and another BSP */
    reset();
    vehicle_player_clear();
    create_object(12, 1);
    vehicles_reconcile();
    slot = vehicle_find_placement(&vehicles, jeep);
    assert(slot >= 0);
    v = &vehicles.v[slot];
    for (int i = 0; i < 120; i++) { gameplay.tick++; vehicles_frame(1.0f / 30.0f, focus); }
    yaw = shz_atan2f(v->forward[1], v->forward[0]); pitch = 0.0f;
    vehicle_player_enter(slot, 0);
    assert(player_vehicle == slot && v->driver == 0 && v->rider[0] == 1);
    memset(&co, 0, sizeof(co));
    co.value[ACT_FORWARD] = 1.0f;
    for (int i = 0; i < 90; i++) { gameplay.tick++; vehicle_seated_input(&co, 1.0f / 30.0f, 1.0f, 1.0f, 0); vehicles_frame(1.0f / 30.0f, feet); }
    assert(v->speed > 0.2f);
    vehicle_ready = 1; vehicle_bsp = 0;
    vehicle_checkpoint_save();
    assert(checkpoint.vehicles_valid == 1 && checkpoint.vehicles_bsp == 0 && checkpoint.vehicle_seat_slot == slot && checkpoint.vehicle_seat == 0);
    vehicles_t saved = vehicles;
    for (int i = 0; i < 90; i++) { gameplay.tick++; vehicle_seated_input(&co, 1.0f / 30.0f, 1.0f, 1.0f, 0); vehicles_frame(1.0f / 30.0f, feet); }   /* drive on: the live table moves away */
    assert(memcmp(&vehicles, &saved, sizeof(saved)) != 0);
    vehicle_checkpoint_restore();                                                    /* restore_checkpoint: the revert empties everything ... */
    assert(live_count() == 0 && player_vehicle == -1 && vehicle_checkpoint_pending == 1);
    vehicle_checkpoint_apply();                                                      /* ... and the BSP load that follows puts the table back */
    assert(memcmp(&vehicles, &saved, sizeof(saved)) == 0);                           /* bit for bit: pose, speed, seats, riders, serials */
    assert(player_vehicle == slot && player_seat == 0 && vehicle_checkpoint_pending == 0);
    {
        const vehicle_t *r = &vehicles.v[slot];
        float seat_w[3];
        vehicle_model_to_world(&vehicle_defs, r, vehicle_seat_marker[0][0].pos, seat_w);
        assert(fabsf(cam[2] - (seat_w[2] + r->up[2] * VEHICLE_SEAT_EYE)) < 1e-3f);   /* the player is back at the wheel at once */
    }
    vehicle_checkpoint_apply();
    assert(memcmp(&vehicles, &saved, sizeof(saved)) == 0);                           /* applied once: a second call changes nothing */
    /* the checkpoint was taken on foot: no seat comes back */
    vehicle_player_leave();
    vehicles.v[slot].rider[0] = 0; vehicles.v[slot].driver = -1;
    vehicle_checkpoint_save();
    assert(checkpoint.vehicle_seat_slot == -1 && checkpoint.vehicle_seat == -1);
    vehicle_checkpoint_restore();
    vehicle_checkpoint_apply();
    assert(live_count() == 1 && player_vehicle == -1 && vehicles.v[slot].driver == -1);
    /* a table that names the player in a seat he does not have (a stale slot) frees the seat rather than driving an empty truck */
    vehicle_checkpoint_save();
    checkpoint.vehicle_seat_slot = 3; checkpoint.vehicle_seat = 0;
    checkpoint.vehicles.v[slot].rider[1] = 1; checkpoint.vehicles.v[slot].driver = 0;
    vehicle_checkpoint_restore();
    vehicle_checkpoint_apply();
    assert(player_vehicle == -1 && vehicles.v[slot].rider[1] == 0 && vehicles.v[slot].driver == -1);
    /* a saved game (Continue) has no table: the vehicles come from the object bits at their placements, the player on foot */
    checkpoint.vehicles_valid = 0; checkpoint.vehicle_seat = checkpoint.vehicle_seat_slot = -1;
    vehicle_checkpoint_restore();
    vehicle_checkpoint_apply();
    assert(live_count() == 0 && player_vehicle == -1);
    vehicles_reconcile();
    assert(live_count() == 1 && fabsf(vehicles.v[vehicle_find_placement(&vehicles, jeep)].com[0] - vehicle_defs.placements[jeep].pos[0]) < 1e-3f);
    /* the table belongs to its BSP: a load of another one starts empty */
    reset();
    vehicle_player_clear();
    create_object(12, 1);
    vehicles_reconcile();
    vehicle_checkpoint_save();
    vehicle_checkpoint_restore();
    vehicle_bsp = 1;
    vehicle_checkpoint_apply();
    assert(live_count() == 0 && vehicle_checkpoint_pending == 0);
    vehicle_bsp = 0;
    printf("0 failures\n");
    return 0;
}
'''


@unittest.skipUnless(CC, "host compiler unavailable")
@unittest.skipUnless(INVADER, invader_defs.REASON)
class ReconcileHarnessTests(unittest.TestCase):
    def test_create_destroy_bsp_and_preview_logic_of_level_c(self):
        with tempfile.TemporaryDirectory() as folder:
            blob = Path(folder) / "warthog.bin"
            blob.write_bytes(ev.pack(json.loads(FIXTURE.read_text())))
            c = Path(folder) / "reconcile.c"
            exe = Path(folder) / "reconcile.exe"
            c.write_text(HARNESS)
            build = subprocess.run([CC, "-std=gnu17", "-O1", "-Wall", "-Wextra", "-Werror", "-Wno-unused-function", "-I", str(ROOT / "src"),
                                    "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), str(c), str(ROOT / "src/vehicle.c"), str(ROOT / "src/controls.c"), str(ROOT / "src/anim.c"),
                                    str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/source/sw/shz_xmtrx_sw.c"),
                                    "-o", str(exe), "-lm"],
                                   capture_output=True, text=True)
            self.assertEqual(build.returncode, 0, build.stderr)
            run = subprocess.run([str(exe), str(blob)], capture_output=True, text=True)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
            self.assertIn("0 failures", run.stdout)


@unittest.skipUnless(INVADER, invader_defs.REASON)
class WiringSourceRules(unittest.TestCase):
    """level.c cannot be built on the host: these are the rules the draw wiring must keep."""

    def test_vehicles_have_no_card_rule_of_their_own(self):
        self.assertIn("if(campaign_mode && (r[28]==1 || (r[28]==2 && !cryo_unit))) continue;", LEVEL)    # .pl vehicle rows (kinds 1 and 2) stay skipped: gameplay vehicles come from vehicles.bin; only a cryo tube unit of kind 2 is kept (the cryo work changed the text)
        # the "vehicles are cards by default" rule is gone: no name classifier, no per-model vehicle / card_required flags
        for gone in ("prop_requires_card", "vehicle_card(", "card_required", ".vehicle :", "IMPOSTOR_CARD_HIDE"):
            self.assertNotIn(gone, LEVEL, gone)
        self.assertNotRegex(LEVEL, r"m->vehicle")   # the old per-model vehicle flag (mm->vehicles, the match's own vehicles table of #52, is another field)
        self.assertIn("return pl->representation == 2;", function("placement_may_card"))   # Card is the explicit request only (and only in a cutscene: if (!cinema_mode) return 0 above it, her ruling 2026-10-29)
        load = function("vehicle_models_load")
        self.assertIn("m->card_tried = 1;", load)   # a gameplay vehicle never loads an impostor atlas, an enemy ship neither (her ruling 2026-10-29) ...
        self.assertIn("m->motion_tried = 1;", load)
        # ... but an enemy ship its far card (user ruling 2026-10-21): only under ENEMY_CARD_PIXELS (or a full list), never the player's own
        models = function("draw_models")
        self.assertIn("const int ship = m->enemy_ship && !cinema_mode && (int)pl->vehicle - 1 != player_vehicle;", models)
        self.assertIn("(pixels < ENEMY_CARD_PIXELS || mode == IMPOSTOR_DRAW_NONE)", models)
        self.assertIn("int ship = 0;", function("load_cards"))   # no enemy ship far card: the far mesh (her ruling 2026-10-29, supersedes 2026-10-21)
        load_models = function("load_models")
        block, call, end = (load_models.index(x) for x in ("if(campaign_mode && !cinema_mode) {", "vehicle_models_load(pakf,table,mcount,loaded_as);",
                                                          "placement_visibility(&placements[i]);"))
        self.assertLess(block, call)
        self.assertLess(call, end)                                                           # inside the campaign gameplay block, never in a cutscene load
        self.assertEqual(LEVEL.count("vehicle_models_load(pakf,table,mcount,loaded_as);"), 1)

    def test_models_are_cleared_for_a_load_that_is_not_gameplay(self):
        load_models = function("load_models")
        self.assertIn("for (int i = 0; i < VEHICLE_TYPES_MAX; i++) vehicle_model[i] = -1;", load_models)
        self.assertIn("if (campaign_mode && !cinema_mode) vehicle_seats_setup();", load_models)
        self.assertLess(load_models.index("player_body_load(pakf, table, mcount)"), load_models.index("vehicle_seats_setup()"))
        self.assertIn("1 + 2 * VEHICLE_MAX", load_models)    # room for the vehicles and one seated rider each

    def test_draw_models_uses_the_vehicle_rules(self):
        draw = function("draw_models")
        self.assertIn("vehicle_lod(&vehicle_defs.types[vv->type], pixels, occupied, lod_pressure)", draw)
        self.assertIn("2.0f * size * shz_inv_sqrtf(dist2)", draw)                         # the projected diameter in pixels of a 640 wide frame
        self.assertIn("vehicle_pose_with_aim(pl->vehicle - 1, &vp)", draw)                  # 9c AIM: vehicle_node_pose plus the turret's aiming screen cell
        self.assertIn("pose_vehicle(m, &vp, skin)", draw)
        self.assertIn("pl->corpse || pl->seated ||", draw)                                  # the seated Chief is posed at any range, never the bind pose
        self.assertIn("} else mode = impostor_choose(&choice);", draw)                      # every other placement keeps the card / mesh policy
        reach = function("placement_reach")
        self.assertLess(reach.index("object_reach_rule(m, pl, &fades)"), reach.index("pl->cull"))   # OBJECT DISTANCE first, then the .pl cull, then MODEL_FAR / CARD_FAR
        rule = function("object_reach_rule")
        self.assertLess(rule.index("pl->vehicle"), rule.index("pl->actor >= 0"))                    # a vehicle first (its placement has no actor)
        self.assertLess(rule.index("pl->vehicle"), rule.index("far_scenery(pl)"))
        self.assertIn("return far_gameplay;", rule)                                                 # the exempt vehicle, the seated Chief and an exempt crew: the far clip, no fade

    def test_checkpoint_carries_the_vehicles(self):
        """P-B6 (SPEC D11): save_checkpoint keeps the table and the seat, a revert puts them back after the BSP load; a saved game (work item H, save_world.c) rebuilds the table in save_apply."""
        self.assertIn("vehicle_checkpoint_save();", function("save_checkpoint"))
        self.assertIn("vehicle_checkpoint_restore();", function("restore_checkpoint"))
        self.assertIn("checkpoint.vehicles_valid=0;checkpoint.vehicle_seat=checkpoint.vehicle_seat_slot=-1;", function("save_apply"))
        load = function("vehicle_models_load")
        self.assertIn("vehicle_checkpoint_apply();", load)
        self.assertLess(load.rindex("vehicle_markers_setup(t);"), load.index("vehicle_checkpoint_apply();"))   # the seat markers exist before the player is put back in the seat
        self.assertIn("if (!vehicle_ready) { vehicle_checkpoint_pending = 0; vehicle_switch_clear(); return; }", load)
        self.assertLess(load.index("vehicles_init(&vehicles);"), load.index("vehicle_checkpoint_apply();"))    # the BSP load empties the table first
        self.assertRegex(LEVEL, r"vehicles_t vehicles;\s+/\* P-B6")
        self.assertIn("checkpoint.vehicles_bsp != vehicle_bsp", function("vehicle_checkpoint_apply"))          # a table belongs to the BSP it was saved in
        self.assertIn("checkpoint.vehicles = vehicles;", function("vehicle_checkpoint_save"))
        self.assertTrue(re.search(r"_Static_assert\(sizeof\(vehicles_t\) <= VEHICLES_T_MAX_BYTES", (ROOT / "src/vehicle.c").read_text()), "vehicles_t stays under the checkpoint limit")

    def test_frame_order_and_checkpoint_hooks(self):
        order = [LEVEL.index(s) for s in ("devices_refresh_poses(0);", "vehicles_frame(dt,feet)", "gameplay_update(&gameplay,dt,feet,&combat_world)")]
        self.assertEqual(order, sorted(order))                                                # SPEC D11: after the devices, before gameplay_update
        self.assertIn("sync_vehicle_placements();", function("sync_actor_models"))
        self.assertIn("vehicle_checkpoint_restore();", function("restore_checkpoint"))
        self.assertIn("vehicles_init(&vehicles);vehicle_accum=0;vehicle_retry_tick=0;", function("vehicle_checkpoint_restore"))
        self.assertIn("vehicles_init(&vehicles);vehicle_accum=0;vehicle_retry_tick=0;", function("campaign_begin_state"))
        self.assertIn('vehicle_defs_load(VEHICLES_FILE(),map_file("vehicle_preview.flag"),map_file("vehpaths.bin"))', LEVEL)   # VEHICLES_FILE(): the folder's vehicles.bin, or a hosted match's own table (#52)
        self.assertIn("vehicle_defs_free();", function("level_set_map_folder"))   # level_set_map(map) = level_set_map_folder(map, NULL)

    def test_only_simulated_and_path_driven_types_are_loaded_and_created(self):
        load = function("vehicle_models_load")
        self.assertIn("if (!(vehicle_runs_over(ty) && (vehicle_type_simulated(ty) || map_current() != MAP_B40)) && !vehicle_type_kinematic(&vehicle_defs, t) && !vehicle_type_fixed(ty)) continue;", load)   # #267: the flyable Banshee without a path too (c40)
        self.assertNotIn("if (!vehicle_type_simulated(ty) && !vehicle_type_kinematic(&vehicle_defs, t)", load)   # P-C2: the Pelican has paths; dropship, Banshee and pods wait for their phase; J2b: a50's gun turret is fixed
        rec = function("vehicles_reconcile")
        self.assertIn("vehicle_model[pl->type] < 0", rec)
        self.assertIn("pl->bsp_mask != 0xFFFF", rec)

    def test_math_in_the_vehicle_code_is_sh4zam(self):
        """AGENTS.md: SH4ZAM first for math.  The level.c vehicle functions use shz_* for the vector, trigonometry and square root work."""
        for name in ("vehicle_preview_pose", "vehicles_reconcile", "pose_vehicle", "vehicle_world_matrix", "sync_vehicle_placements", "vehicle_seats_setup"):
            body = function(name)
            self.assertIsNone(re.search(r"\b(sinf|cosf|sqrtf|atan2f|fmodf|powf)\(", body), name)
        self.assertIn("shz_sincosf(p->yaw)", function("vehicle_preview_pose"))
        self.assertIn("shz_mat3x3_transpose", function("sync_vehicle_placements"))

    def test_driver_mode_wiring(self):
        """P-B4: where the driver mode hooks into the frame (level.c cannot be built on the host)."""
        view = function("level_view")
        # the harness constants are the level.c ones
        self.assertIn("#define VEHICLE_SEAT_EYE 0.30f", LEVEL)
        self.assertIn("#define VEHICLE_OFFER_RADIUS 10.0f", LEVEL)
        # the action button enters on the PRESS edge, the seated branch comes before the walking block, and the weapon block stands down
        enter = view.index("vehicle_player_action();")   # 9c P1: enter or evict (players.c :1932-1959); vehicle_player_action calls vehicle_player_enter
        self.assertIn("vehicle_player_enter(vi, seat)", function("vehicle_player_action"))
        press = view.rindex("(co.pressed>>ACT_RELOAD)&1", 0, enter)
        seated = view.index("vehicle_seated_input(&co,dt,look_scale,pitch_sign,entered_now);")
        walk = view.index("if (walk_mode && coll_loaded()) {")
        self.assertLess(press, enter)
        self.assertLess(enter, seated)
        self.assertLess(seated, walk)
        self.assertIn("goto after_input;", view[seated:walk])
        self.assertIn("if (walk_mode && (player_vehicle<0 || player_seat_fire) && (!campaign_mode || (campaign_armed && !gameplay.player.dead))) {", view)   # no weapon update seated, but in a seat that can use it (9c_hog_passenger_fire, tests/test_seat_fire.py)
        self.assertIn("if(campaign_mode && player_vehicle<0) {\n", view.replace("\r\n", "\n"))                                         # no crouch or swap tap seated
        self.assertIn("campaign_armed && player_vehicle<0 && gameplay_collect_inventory", view)                                      # no pickups seated
        self.assertIn("foot.grounded=walk_mode && grounded && player_vehicle<0;", view)                                              # no footsteps seated
        # the reload command is held back while the seat is on offer, and the offer is made before the weapon swap looks
        self.assertIn("reload_command(((co.held >> ACT_RELOAD) & 1) && !gthrow_busy(&player_throw) && vehicle_offer.result<VEH_ACT_ENTER_VEHICLE && control_offer<0 && !control_latch && !seated_fire && !(firefight_mode && ff_term.offer), dt)", view)   # G / V2: the flip offer (11) outranks reload too
        self.assertLess(view.index("vehicle_offer_update(dt,feet);"), view.index("update_weapon_swap(feet);"))
        self.assertIn("if(vehicle_offer.result>=VEH_ACT_ENTER_VEHICLE || control_offer>=0 || (firefight_mode && ff_term.offer)) { reload_hold=0;return 1; }", function("update_weapon_swap_weapons"))   # touch_device (10) and flip (11, G / V2) outrank enter_vehicle (8) and swap (6): doors spec F1
        self.assertLess(view.index("vehicle_offer_update(dt,feet);"), view.index("control_offer_update();"))   # a control on offer is examined after the seat and clears it
        self.assertLess(view.index("control_offer_update();"), view.index("update_weapon_swap(feet);"))
        self.assertIn("control_offer<0 && (vehicle_offer.result==VEH_ACT_ENTER_VEHICLE || vehicle_offer.result==VEH_ACT_EVICT_VEHICLE) && ((co.pressed>>ACT_RELOAD)&1)", view)   # the seat is not entered by the press that used a control
        # the vehicles run with the driver control, then the player follows his seat (inside vehicles_frame, before gameplay_update sees the feet)
        frame = function("vehicles_frame")
        self.assertIn("&world, vehicle_ctl, focus", frame)
        self.assertLess(frame.index("vehicles_advance"), frame.index("vehicle_player_frame(focus)"))
        # the picture: the chase camera is swapped in for the frame, first, and the first person weapon is not drawn
        render = function("render")
        self.assertLess(render.index("chase_view_on"), render.index("dead_view_on"))   # P-B4 smoothing: chase_camera_frame (tests/test_chasecam.py) fills it
        self.assertRegex(function("draw_viewmodel").replace("\r\n", "\n"), r"\|\| player_vehicle >= 0 \|\| chasecam_busy\(&chase_cam\) \|\| \(firefight_mode && chase_view_on\) \|\| zoom_level >= 0\)[^\n]*\n\s+return;")
        self.assertIn("(!campaign_armed || player_vehicle >= 0 || skull_hand_view()) && !player_seat_fire ? -1", LEVEL)                               # the driver has the empty weapon HUD (a seat that can use the weapon shows it: 9c_hog_passenger_fire)
        # a revert and a save: the player is on foot, the saved eye is the spot outside the seat
        self.assertIn("vehicle_checkpoint_eye(checkpoint.eye);", function("save_checkpoint"))
        self.assertIn("vehicle_player_clear();", function("vehicle_checkpoint_restore"))
        self.assertIn("vehicle_player_clear();", function("campaign_begin_state"))
        self.assertIn("vehicle_player_clear();", function("vehicle_defs_free"))
        self.assertIn("vehicle_markers_setup(t);", function("vehicle_models_load"))
        # the Chief plays the enter clip, the idle loop and the exit clip by the seat phase
        sync = function("sync_vehicle_placements")
        self.assertIn("VEHICLE_PHASE_ENTERING", sync)
        self.assertIn("VEHICLE_PHASE_EXITING", sync)

    def test_exit_tests_the_body_sphere_284(self):
        """#284 (her b5 serial, b40: a driver exit left the Chief in the Warthog's open cab, blocked every way): vehicle_exit_fit also sweeps the feet and head spheres from
        outside the vehicle's reach to the spot against that vehicle's hull only (OpenCE biped_exit_seat_end -> biped_fix_position fixes the BODY); a frame after a leave
        takes no enter or flip (exited_now, as entered_now)."""
        fit = function("vehicle_exit_fit")
        self.assertIn("if (vehicle_exit_sphere_touches(c, pos) || vehicle_exit_sphere_touches(c, head)) return 0;", fit)
        self.assertLess(fit.index("vehicle_hull_inside(c->vi, pos)"), fit.index("vehicle_exit_sphere_touches(c, pos)"))
        touch = function("vehicle_exit_sphere_touches")
        self.assertIn("if (!vehicle_hull_solid(v->type)) return 0;", touch)
        self.assertIn("const uint64_t skip = ~(1ull << c->vi);", touch)   # only the vehicle it leaves
        self.assertIn("vehcoll_trace(&vehicle_coll, &vehicles, &vehicle_defs, from, p, COLL_RADIUS, -1, skip, &t) && t.fraction < 1.0f", touch)
        self.assertIn("const float back = reach + COLL_RADIUS + 0.2f + shz_sqrtf(d2);", touch)   # the start is past every part: never inside
        self.assertIn("d2 > 1e-6f ? shz_vec3_scale(out, shz_inv_sqrtf(d2))", touch)   # zero-safe: a spot on the centre takes +x
        self.assertIsNone(re.search(r"\b(sinf|cosf|sqrtf|atan2f|fabsf|fmaxf|fminf)\(", touch))
        self.assertLess(LEVEL.index("static int vehicle_exit_sphere_touches("), LEVEL.index("static int vehicle_exit_fit("))
        leave = function("vehicle_player_leave")
        self.assertIn("    if (player_vehicle < 0) return;\n    vehicle_left_now = 1;", leave)
        level = LEVEL
        self.assertIn("const int exited_now=vehicle_left_now; vehicle_left_now=0;", level)
        self.assertIn("if(campaign_mode && player_vehicle<0 && !exited_now && !gameplay.player.dead && control_offer<0 && (vehicle_offer.result==VEH_ACT_ENTER_VEHICLE", level)
        self.assertIn("if(campaign_mode && player_vehicle<0 && !exited_now && !gameplay.player.dead && control_offer<0 && vehicle_offer.result==VEH_ACT_FLIP_VEHICLE", level)
        self.assertLess(level.index("const int exited_now=vehicle_left_now;"), level.index("vehicle_player_action();   /* players.c player_handle_action"))

    def test_math_in_the_driver_code_is_sh4zam(self):
        """AGENTS.md: SH4ZAM first for math.  No libm trigonometry, square roots or fabs in the driver mode glue; and no _fsrra / _inv magnitude, whose fsrra
        square root is NaN for zero (the zero step of a standing player, a player on the entry point). shz_vec3_magnitude / shz_vec3_distance are shz_sqrtf
        of the squared form, zero-safe (tests/test_zero_vector.py pins SH4ZAM's guard)."""
        for name in ("vehicle_offer_update", "vehicle_player_enter", "vehicle_exit_hint", "vehicle_exit_fit", "vehicle_exit_spot_of", "vehicle_player_exit_point", "vehicle_player_leave",
                     "vehicle_checkpoint_eye", "vehicle_player_frame", "vehicle_seated_input", "vehicle_view_position", "vehicle_body_centre"):
            body = function(name)
            self.assertIsNone(re.search(r"\b(sinf|cosf|sqrtf|atan2f|asinf|fmodf|powf|fabsf|fmaxf|fminf)\(", body), name)
            self.assertIsNone(re.search(r"\bshz_vec3_magnitude_(inv|fsrra|inv_fsrra)\(", body), name)
        src = (ROOT / "src/vehicle.c").read_text()
        self.assertIsNone(re.search(r"\bshz_vec3_magnitude_(inv|fsrra|inv_fsrra)\(", src))
        self.assertIn("shz_vec3_cubic_hermite", src)

    def test_seated_chief_uses_the_baked_clips(self):
        setup = function("vehicle_seats_setup")
        self.assertIn("ANIM_DEVICE_KEY | body->graph->tag", setup)                          # DCVS: 0x20000000 | antr (the DCDV prefix, told apart by the magic)
        self.assertIn('memcmp(rows, "DCVS", 4)', setup)
        self.assertIn("seat->marker_index", setup)
        sync = function("sync_vehicle_placements")
        self.assertIn("v->rider[s] != 1", sync)
        self.assertIn("c->seated = 1", sync)


@unittest.skipUnless(INVADER, invader_defs.REASON)
class StagingMarkerTests(unittest.TestCase):
    def test_preview_marker_is_written_only_when_asked_and_every_restage_removes_it(self):
        with tempfile.TemporaryDirectory() as folder:
            built, disc = Path(folder) / "assets_build", Path(folder) / "disc"
            (built / "a30").mkdir(parents=True)
            mover_fixture.write_pair(built / "a30" / "bsp", "a30_a")   # K2-C3: staging refuses a map without its OpenCE mover files
            (built / "a30" / "vehicles.bin").write_bytes(b"DCVH")
            (built / "a30" / "map.bin").write_bytes(b"map")
            old = bm.B
            bm.B = built
            try:
                with unittest.mock.patch.dict(os.environ, {}, clear=False):
                    os.environ.pop("DC_VEHICLE_PREVIEW", None)
                    bm.stage_map("a30", disc)
                    self.assertTrue((disc / "a30" / "vehicles.bin").exists())
                    self.assertFalse((disc / "a30" / bm.PREVIEW_MARKER).exists())
                    os.environ["DC_VEHICLE_PREVIEW"] = "1"
                    bm.stage_map("a30", disc)
                    self.assertTrue((disc / "a30" / bm.PREVIEW_MARKER).exists())
                    os.environ.pop("DC_VEHICLE_PREVIEW")
                    bm.stage_map("a30", disc)
                    self.assertFalse((disc / "a30" / bm.PREVIEW_MARKER).exists())
                # a map without vehicles never gets it, whatever the environment says (c20; b30 has vehicles since K2, b40 / c40 since 9c P5a, d20 since 2026-10-29)
                (built / "c20").mkdir()
                mover_fixture.write_pair(built / "c20" / "bsp", "c20_start")
                (built / "c20" / "map.bin").write_bytes(b"map")
                with unittest.mock.patch.dict(os.environ, {"DC_VEHICLE_PREVIEW": "1"}):
                    bm.stage_map("c20", disc)
                self.assertFalse((disc / "c20" / bm.PREVIEW_MARKER).exists())
            finally:
                bm.B = old

    def test_the_marker_is_a_runtime_file_the_disc_accepts(self):
        self.assertTrue(bm.disc_file(Path("assets_build/a30") / bm.PREVIEW_MARKER))


@unittest.skipUnless((A30 / "vehicles.bin").exists() and (A30 / "models.json").exists(), "a30 not built")
@unittest.skipUnless(INVADER, invader_defs.REASON)
class A30BudgetTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.models = {m["name"]: m for m in json.loads((A30 / "models.json").read_text())}
        cls.report = json.loads((A30 / "vehicles.json").read_text())["report"]

    def test_triangle_gate_with_the_seated_chief(self):
        warthog = self.models["vehicles\\warthog\\warthog"]["vehicle_lod"]
        # Performance: models.json "triangles" is near + far together (Halo's low 653 + super low 313), an over-count of the drawn near. OBJECT
        # DETAIL Balanced / Fidelity / Xtreme draw the seated Chief's Halo medium / high / super high instead (stats "tiers", test_model_tier):
        # over this gate by the user's rulings 2026-10-20 / 2026-10-21.
        chief = self.models["characters\\cyborg\\cyborg"]["triangles"]
        near, far = warthog["near_tris"], warthog["far_tris"]
        driving = near + chief + 2 * far
        parked = near + 2 * far
        print(f"\nvehicle gate (triangles): player's Warthog {near} + seated Chief {chief} + 2 far Warthogs {2 * far} = {driving} "
              f"({driving * 3} of {OBJECT_VERTEX_BUDGET} object vertices, {100 * driving * 3 // OBJECT_VERTEX_BUDGET}%); parked trio {parked} "
              f"({100 * parked * 3 // OBJECT_VERTEX_BUDGET}%)")
        self.assertLessEqual(driving, GATE_DRIVING_TRIANGLES)
        self.assertLessEqual(parked, GATE_PARKED_TRIANGLES)
        self.assertLessEqual(driving * 3, OBJECT_VERTEX_BUDGET * 3 // 4)
        self.assertLessEqual(near, 610)   # Lead 2026-11-09: 588 + the #176 low-LOD glass (18) = 606

    def test_a_script_name_resolves_to_a_vehicle_placement(self):
        """object_create jeep (CAMP_OBJECT, the objects.bin namespace) must reach the placement that carries the same name index."""
        inv = json.loads((A30 / "campaign/inventory.json").read_text())
        names = inv["object names"]
        data = ev.unpack((A30 / "vehicles.bin").read_bytes())
        by_name = {names[p["name_index"]]["name"]: (p, names[p["name_index"]]) for p in data["placements"] if p["name_index"] >= 0}
        self.assertIn("jeep", by_name)
        jeep, entry = by_name["jeep"]
        self.assertEqual((entry["object type"], entry["object index"]), ("vehicle", jeep["block_index"]))   # the name table points at this very placement
        self.assertEqual(jeep["type"], 0)                         # palette 0 is the Warthog (the only type the runtime creates)
        self.assertTrue(jeep["flags"] & 1)                        # not placed: a script creates it
        self.assertEqual(jeep["bsp_mask"], 1)                     # a30_a, where mission_first runs

    def test_the_warthog_model_can_be_posed(self):
        """vehicle_posable: the model's graph has exactly its nodes, and the overlay clips the pose names exist in it."""
        data = ev.unpack((A30 / "vehicles.bin").read_bytes())
        t = data["types"][0]
        self.assertEqual((t["steer_frames"], t["steering_clip"] >= 0, t["ground_speed_clip"] >= 0, t["susp_count"]), (3, True, True, 4))
        warthog = self.models["vehicles\\warthog\\warthog"]
        self.assertEqual(warthog["nodes"], 18)
        self.assertEqual(t["lod_cutoff"][0], 0.0)                # never culled (render_model)


FAR_HARNESS = r'''
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sh4zam/shz_sh4zam.h>
#include "collision.h"
typedef struct { float pos[3], yaw; unsigned bsp; } campaign_point_t;
static campaign_point_t g_start = { { 31.6467f, -103.456f, 58.7115f }, 1.6545f, 0 };
#define VEHICLE_PREVIEW_FAR_X (-3.4f)
#define VEHICLE_PREVIEW_FAR_Y (-92.1f)
#define VEHICLE_PREVIEW_FAR_Z 59.5f
#define VEHICLE_PREVIEW_FAR_YAW 1.1938052f
''' + function("vehicle_preview_far_pose") + r'''
static float ground(float x, float y) {
    float a[3] = { x, y, 75.0f }, b[3] = { x, y, 40.0f };
    coll_trace_t t;
    return coll_trace(a, b, 0.0f, &t) ? a[2] + (b[2] - a[2]) * t.fraction : -999.0f;
}
int main(int argc, char **argv) {
    (void)argc;
    if (coll_load(argv[1])) { puts("load failed"); return 1; }
    float pos[3], rot[3];
    if (!vehicle_preview_far_pose(&g_start, pos, rot)) { puts("far pose refused on the a30 BSP"); return 1; }
    printf("pos %.2f %.2f %.2f yaw %.4f\n", pos[0], pos[1], pos[2], rot[0]);
    if (fabsf(pos[0] + 3.4f) > 1e-3f || fabsf(pos[1] + 92.1f) > 1e-3f) { puts("x y"); return 1; }
    if (fabsf(pos[2] - 59.5f) > 2.7f) { puts("ground z"); return 1; }
    if (fabsf(rot[0] - 1.1938052f) > 1e-4f || rot[1] != 0.0f || rot[2] != 0.0f) { puts("yaw"); return 1; }
    /* the spot is on the skinny bridge near the start: ground under the centre and 1.5 wu along the heading either way (a Warthog is 3.9 long;
     * the bridge is too narrow for a side patch, so only the line along the heading is asserted) */
    for (int i = -1; i <= 1; i++) {
        float g = ground(pos[0] + i * 1.5f * cosf(rot[0]), pos[1] + i * 1.5f * sinf(rot[0]));
        if (fabsf(g - (pos[2] - 0.6f)) > 1.5f) { printf("no ground at %d: %.2f\n", i, g); return 1; }
    }
    /* another start falls back (returns 0) */
    campaign_point_t other = g_start; other.pos[0] = 0.0f;
    if (vehicle_preview_far_pose(&other, pos, rot)) { puts("accepted another start"); return 1; }
    puts("0 failures");
    return 0;
}
'''


@unittest.skipUnless(CC and (A30 / "bsp" / "a30_a.dcc").exists(), "host compiler or a30 collision unavailable")
@unittest.skipUnless(INVADER, invader_defs.REASON)
class PreviewFarSideTests(unittest.TestCase):
    """The first preview Warthog stands at the skinny bridge near the a30 start (the user's coordinates), on the real a30_a collision BSP."""
    def test_preview_pose_has_ground_at_the_requested_spot(self):
        with tempfile.TemporaryDirectory() as folder:
            c = Path(folder) / "far.c"
            exe = Path(folder) / "far.exe"
            c.write_text(FAR_HARNESS)
            build = subprocess.run([CC, "-std=gnu17", "-O1", "-Wall", "-Wextra", "-Werror", "-Wno-unused-function", "-Dmemalign(a,n)=malloc(n)",
                                    "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), str(c), str(ROOT / "src/collision.c"),
                                    "-o", str(exe), "-lm"], capture_output=True, text=True)
            self.assertEqual(build.returncode, 0, build.stdout + build.stderr)
            run = subprocess.run([str(exe), str(A30 / "bsp" / "a30_a.dcc")], capture_output=True, text=True)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
            self.assertIn("0 failures", run.stdout)

    def test_the_wiring_in_level_c(self):
        pose = function("vehicle_preview_pose")
        self.assertIn("vehicle_preview_far_pose(p, pos, rot)", pose)
        self.assertLess(pose.index("vehicle_preview_far_pose"), pose.index("shz_sincosf(p->yaw)"))   # the 9 wu rule stays as the fallback


if __name__ == "__main__":
    unittest.main()
