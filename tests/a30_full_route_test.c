/* Host test, mission chain (work item I): the whole a30 mission from the opening to game_won on the built data, one run, nothing woken by hand.
 *   a30_full_route_test <a30.dccp> <vehicles.bin> <vehpaths.bin> <controls.bin>
 *   gcc -std=gnu17 -O2 -ffast-math -Wall -Wextra -Werror -Wno-unused-function -Dmemalign(a,n)=malloc(n) -Isrc -Ithird_party/SH4DER-PVR/third_party/sh4zam/include tests/a30_full_route_test.c src/campaign.c \
 *       src/devices.c src/collision.c src/anim.c src/save_world.c src/savegame.c third_party/SH4DER-PVR/third_party/sh4zam/source/sw/shz_xmtrx_sw.c -lm
 * It includes tests/checkpoint_route_test.c (CHECKPOINT_ROUTE_LIBRARY: its route to the cave exit with the REAL device model src/devices.c, the bridge control pulled through
 * device_control_touch, the dropship waves with the REAL vehicle table src/vehicle.c, checkpoints) and adds what the earlier routes tested apart: the marines that WALK to the
 * vehicles they are sent to (tests/pelican_route_test.c work item E), the Pelican's cargo and player seat ops, and the part of the mission after the cave: the jeep drive, the three
 * rescues (cliff, rubble, river) and the extraction that ends the map.
 * The backend stands for a player who does what the mission asks: the host driver has no AI, so hostile units die once placed (simulate_frame), friendly ones stay and walk.
 * It does not claim collision traversal, rendering, frame time or a human playthrough. OpenCE: scenario scripts a30 (mission_a30 ... game_won), hs_runtime.c, units.c vehicle_load_magic /
 * vehicle_scripting_enter, ai_script.c ai_go_to_vehicle, devices/device_controls.c control_toggle. */
#include <stdarg.h>
#define CHECKPOINT_ROUTE_LIBRARY
#include "checkpoint_route_test.c"

enum { N_FIRST = 15 };   /* foehammer_first */

/* ---- the walking marines (pelican_route_test.c work item E) ---- */
static float walker[CAMPAIGN_MAX_SPAWNS][3];
static unsigned board_orders, board_seated, board_failed, board_erased;
static int player_in = -1, player_seat = -1;
static float camera_left;
static int win_seen;
/* mission_first, the end: the Pelican foehammer_first is created, flies recording 51 (the airlift), 52 (hover off) and 53 (leaves); script ops seen in order */
static unsigned long first_created, first_rec[3];
static unsigned long win_tick;

static int walk_actor(void *user, unsigned spawn, float pos[3]) {
    const campaign_t *c = user;
    if (spawn >= c->spawn_count || !campaign_spawn_alive(c, spawn)) return -1;
    memcpy(pos, walker[spawn], 12);
    return 1;
}
static int walk_floor(void *user, const float seat[3], float out[3]) { (void)user; out[0] = seat[0]; out[1] = seat[1]; out[2] = seat[2] - 1.0f; return 1; }
static void walk_done(void *user, unsigned spawn, int seated) { (void)user; (void)spawn; if (seated) ++board_seated; else ++board_failed; }
static const vehicle_board_ops_t walk_ops = { walk_actor, walk_floor, walk_done };
static void walk_tick(campaign_t *c) {
    vehicle_board_step(&vs, &defs, &walk_ops, c);
    uint16_t walking[VEHICLE_BOARD_MAX];
    for (int k = vehicle_board_spawns(&vs, walking, VEHICLE_BOARD_MAX); k-- > 0;) {
        float dest[3];
        if (!vehicle_board_dest(&vs, walking[k], dest)) continue;
        float dx = dest[0] - walker[walking[k]][0], dy = dest[1] - walker[walking[k]][1], d = sqrtf(dx * dx + dy * dy);
        if (d > 0.1f) { walker[walking[k]][0] += dx / d * 0.1f; walker[walking[k]][1] += dy / d * 0.1f; } else { walker[walking[k]][0] = dest[0]; walker[walking[k]][1] = dest[1]; }
    }
    for (int i = 0; i < VEHICLE_MAX; i++)   /* vehicle_riders_frame: a seated unit rides its seat */
        for (int s = 0; s < VEHICLE_MAX_SEATS; s++)
            if (vs.v[i].created && vs.v[i].rider[s] == 2 && vs.v[i].rider_spawn[s] && vs.v[i].rider_spawn[s] - 1u < CAMPAIGN_MAX_SPAWNS) {
                float p[3] = { 0, 0, 0 };
                vehicle_model_to_world(&defs, &vs.v[i], p, p);
                memcpy(walker[vs.v[i].rider_spawn[s] - 1u], p, 12);
            }
    vehicle_lost_t lost;
    while (vehicle_pop_lost(&vs, &lost))
        if (lost.spawn > 0 && (unsigned)lost.spawn - 1u < c->spawn_count) { campaign_erase_spawn(c, (unsigned)lost.spawn - 1u); ++board_erased; }
}

/* This driver has no collision world, so a Warthog (simulated by suspension rays) would fall and tip over under the marines who walk to it (vehicle_board_step fails below up.z 0.5,
 * action_vehicle_desirable). The ground under it is what the real level traces; here an unoccupied, uncarried Warthog is held where it was put (created, or let go by its carrier). */
static struct { float com[3], forward[3], up[3]; uint32_t serial; uint8_t parent; int valid; } held[VEHICLE_MAX];
static void hold_warthogs(void) {
    for (int i = 0; i < VEHICLE_MAX; i++) {
        vehicle_t *v = &vs.v[i];
        if (!v->created || v->type != 0) { held[i].valid = 0; continue; }
        if (!held[i].valid || held[i].serial != v->serial || (held[i].parent && !v->parent)) {   /* new, or just let go by its carrier */
            memcpy(held[i].com, v->com, 12); memcpy(held[i].forward, v->forward, 12); memcpy(held[i].up, v->up, 12);
            held[i].serial = v->serial; held[i].valid = 1;
        }
        held[i].parent = v->parent;
        if (v->parent || vehicle_player_seat(v) >= 0) { if (v->parent) held[i].valid = 1; continue; }
        memcpy(v->com, held[i].com, 12); memcpy(v->forward, held[i].forward, 12); memcpy(v->up, held[i].up, 12);
        memset(v->vel, 0, 12); memset(v->ang, 0, 12);
    }
}

/* the frame: devices (the group values the scripts read), then the vehicle ticks with the walking units */
static void auto_board(campaign_t *c);
static void note_wake(const campaign_t *c, const campaign_event_t *e);
static void full_frame(campaign_t *c, float dt) {
    route_devices_frame(c, dt);
    auto_board(c);
    route_campaign = c;
    reconcile(c);
    vacc += dt * 30.0f;
    camera_left -= dt * 30.0f;
    if (camera_left < 0.0f) camera_left = 0.0f;
    c->camera_ticks = camera_left;
    while (vacc >= 1.0f) {
        vehicles_update(&vs, &defs, NULL, NULL, NULL);
        hold_warthogs();
        ++vticks;
        vacc -= 1.0f;
        vehicle_ride_bind(&vs, ride_slot_c, c);
        walk_tick(c);
    }
    reconcile(c);
    if (player_in >= 0 && vehicle_player_seat(&vs.v[player_in]) < 0) player_in = player_seat = -1;
}

static void full_hook(campaign_t *c, const campaign_event_t *e) {
    if (e->type == CAMP_WIN) { win_seen = 1; win_tick = vticks; }
    if (e->type == CAMP_OBJECT && e->aux == CAMP_OBJECT_CREATE && e->arg == N_FIRST && !first_created) first_created = vticks + 1;
    if (e->type == CAMP_VEHICLE && (e->aux >> 8) == N_FIRST && (e->aux & 255u) == CAMP_VEH_RECORDING && e->arg >= 51 && e->arg <= 53 && !first_rec[e->arg - 51]) first_rec[e->arg - 51] = vticks + 1;
    note_wake(c, e);
    if (e->type == CAMP_CAMERA && e->aux == CAMP_CAMERA_SET) camera_left = e->value;
    checkpoint_hook(c, e);   /* the doors, the dropship ops, the checkpoint */
    if (e->type != CAMP_VEHICLE) return;
    const unsigned op = e->aux & 255u, name = e->aux >> 8;
    int vi = name == CAMP_VEH_ANY ? -1 : slot_of_name(name);
    if (op == CAMP_VEH_GO_TO) {   /* level.c vehicle_script_event: the living units of the reference, nearest first, to the free seats of the mask */
        vehicle_board_cand_t cands[64];
        int n = 0;
        if (vi < 0) return;
        for (uint32_t i = 0; i < c->spawn_count && n < 64; i++) {
            if (!campaign_spawn_alive(c, i) || !campaign_spawn_matches(&c->spawns[i], e->arg)) continue;
            float dx = vs.v[vi].com[0] - walker[i][0], dy = vs.v[vi].com[1] - walker[i][1], dz = vs.v[vi].com[2] - walker[i][2];
            cands[n].spawn = (uint16_t)i; cands[n].dist2 = dy * dy + (dx * dx + dz * dz); n++;
        }
        board_orders += (unsigned)vehicle_board_order(&vs, &defs, vi, (unsigned)e->value & 0xffffu, cands, n, ((unsigned)e->value & 0x10000u) != 0);
    } else if (op == CAMP_VEH_ENTER && (e->arg >> 16) == (CAMP_AI_NAMED >> 16)) {   /* the named gunner: seated by spawn */
        int id = campaign_named_spawn(c, e->arg & 0xffffu);
        if (vi >= 0 && id >= 0 && campaign_spawn_alive(c, (uint32_t)id)) vehicle_ride_reserve(&vs, &defs, vi, (unsigned)e->value & 0xffffu, (unsigned)id);
    } else if (op == CAMP_VEH_CARGO) {
        int cargo = slot_of_name(e->arg);
        if (vi >= 0 && cargo >= 0) vehicle_cargo_load(&vs, &defs, vi, cargo, (unsigned)e->value & 0xffffu);
    } else if (op == CAMP_VEH_EXIT && e->arg == CAMP_VEH_UNIT_SELF) {
        if (vi >= 0) vehicle_cargo_unload(&vs, vi);
    } else if (op == CAMP_VEH_LOAD_MAGIC) {
        if (vi >= 0 && player_in < 0) {
            int seat = vehicle_script_seat(&defs, &vs.v[vi], (unsigned)e->value & 0xffffu, 1);
            if (seat >= 0 && vehicle_enter(&vs, &defs, vi, seat, 0)) { player_in = vi; player_seat = seat; }
        }
    }
}

/* ---- the objects of a30 (campaign/objects.bin) and the three extractions ---- */
enum { N_JEEP = 12, N_RUBBLE = 21, N_CLIFF = 22, N_RIVER = 23 };
enum { RESCUE_CLIFF, RESCUE_RUBBLE, RESCUE_RIVER };
static const struct { const char *mission, *extraction, *rescued; int pelican; } rescues[3] = {
    { "mission_cliff", "mission_extraction_cliff", "save_cliff_rescued", N_CLIFF },
    { "mission_rubble", "mission_extraction_rubble", "save_rubble_rescued", N_RUBBLE },
    { "mission_river", "mission_extraction_river", "save_river_rescued", N_RIVER },
};
/* the volumes the player passes in each rescue area, in the order the mission asks for them */
static const char *const area_cliff[] = { "cliff_1", "cliff_2", "cliff_arrival", "cliff_all" };
static const char *const area_rubble[] = { "rubble_1", "rubble_2", "rubble_arrival", "rubble_middle_lz", "rubble_rock_lz", "rubble_boat_lz", "rubble_defend", "rubble_attack", "rubble_all", "rubble_retreat" };
static const char *const area_river[] = { "river_1", "river_2", "river_boat_lz", "river_attack", "river_all", "river_retreat" };
static const struct { const char *const *volumes; unsigned count; } areas[3] = {
    { area_cliff, sizeof(area_cliff) / sizeof(area_cliff[0]) },
    { area_rubble, sizeof(area_rubble) / sizeof(area_rubble[0]) },
    { area_river, sizeof(area_river) / sizeof(area_river[0]) },
};

static int ext_wakes[3], ext_boarded[3];
static unsigned long ext_wake_tick[3], ext_board_tick[3];
static unsigned ext_marines[3];
static int auto_board_on;

static int seat_named(unsigned type, const char *label) {
    const dcvh_type_t *t = &defs.types[type];
    for (unsigned s = 0; s < t->seat_count; s++) if (vehicle_seat_hash(&defs.seats[t->first_seat + s]) == campaign_label_hash(label)) return (int)s;
    return -1;
}
static int track_done(const campaign_t *c, const char *name) {
    const unsigned t = a30_track(c, name);
    return t != CAMPAIGN_NONE && !a30_dormant(c, name) && c->instructions[c->state.pc[t]].op == CAMP_OP_END;
}

/* The player who does what the extraction asks: once the Pelican hovers open, the marines the script sent have taken their seats and the script waits for a seat of the
 * player, he walks up and sits in p-riderlf (the script's seat test then ends, load_magic, takeoff, game_won). The script would also end by its own timeout ($delay_lost):
 * the route must prove it ended by the boarding. */
static void auto_board(campaign_t *c) {
    if (!auto_board_on || player_in >= 0) return;
    for (int k = 0; k < 3; k++) {
        const unsigned t = a30_track(c, rescues[k].extraction);
        if (t == CAMPAIGN_NONE || a30_dormant(c, rescues[k].extraction) || track_done(c, rescues[k].extraction)) continue;
        const int pel = slot_of_name(rescues[k].pelican);
        if (pel < 0 || !vs.v[pel].enterable || !(vs.v[pel].flags & VEH_F_HOVER) || !instruction_waits_on(c, t, CAMP_P_VEH_SEAT_TEST) || vehicle_board_count(&vs, pel) > 0) continue;
        const int lf = seat_named(PELICAN_TYPE, "p-riderlf");
        if (lf >= 0 && vehicle_enter(&vs, &defs, pel, lf, 0)) {
            player_in = pel; player_seat = lf;
            ext_boarded[k] = 1; ext_board_tick[k] = vticks;
            for (int s = 0; s < VEHICLE_MAX_SEATS; s++) ext_marines[k] += vs.v[pel].rider[s] == 2;
        }
    }
}

/* ---- the route: checkpoint_route_test.c's steps to the cave, with the jeep driven into the cave and left at the bridge ---- */
enum { STEP_DRIVE_IN = 10, STEP_DRIVE_OUT };
static const step_t mission_route[] = {
    { STEP_START, "start", 700, 1.0f / 30.0f },                 /* cutscene_intro: 635 ticks with the player in lz_lifeboat */
    { STEP_VISIT, "lz_bridge", 120, .25f }, { STEP_VISIT, "first_arrival", 240, .25f }, { STEP_VISIT, "first_trigger_1", 240, .25f }, { STEP_VISIT, "first_welcome", 240, .25f },
    { STEP_VISIT, "first_defend", 240, .25f }, { STEP_VISIT, "first_back_lz", 240, .25f },
    { STEP_VISIT, "cave_entrance", 240, .25f },
    { STEP_DRIVE_IN, "cave_driving", 120, 1.0f / 30.0f },       /* the player sits in the jeep's w-driver seat (objective_cave) and drives into the cave (save_cave_entrance frees its riders) */
    { STEP_DRIVE_OUT, "cave_floor_entrance", 240, .25f },       /* and gets out */
    { STEP_VISIT, "cave_gap", 240, .25f },
    { STEP_PRESS, "bridge_control", 1, 0 },                      /* the action key on the control (device_control_touch) */
    { STEP_VISIT, "cave_gap", 30, .25f }, { STEP_VISIT, "cave_floor_exit", 120, .25f }, { STEP_VISIT, "bsp0,1", 60, .25f }, { STEP_VISIT, "cave_floor_exit", 30, .25f },
    { STEP_VISIT, "cave_exit", 120, .25f },
};
#define MISSION_STEPS ((int)(sizeof(mission_route) / sizeof(mission_route[0])))
static int jeep_driven, jeep_left;
static unsigned long objective_cave_passed;

static void mission_route_run(campaign_t *c) {
    for (int st = 0; st < MISSION_STEPS && c->state.status != CAMP_FINISHED; st++) {
        step_t s = mission_route[st];
        g_step = st; g_frame = -1;
        if (s.kind == STEP_PRESS) {
            const unsigned t = a30_track(c, "mission_cave");
            cave_wait_pc = c->state.pc[t];
            CHECK(cave_waits_on_the_control(c));                      /* nobody has pulled it yet: the cave sits on the wait for device group 1 */
            CHECK(device_control_touch(&dev, &controls.c[0]) == 1);   /* group 1 (bridge_control_position) goes to 1, once */
            ++presses; press_total = g_total;
            continue;
        }
        if (s.kind == STEP_DRIVE_IN) {
            const int jeep = slot_of_name(N_JEEP);
            float p[3];
            CHECK(jeep >= 0 && named_volume(c, s.volume, p));
            if (jeep >= 0) {
                const unsigned t = a30_track(c, "objective_cave");
                CHECK(instruction_waits_on(c, t, CAMP_P_VEH_SEAT_TEST));   /* the cave objective waits for the jeep's driver, nobody has sat in it */
                const uint32_t pc = c->state.pc[t];
                const int seat = vehicle_script_seat(&defs, &vs.v[jeep], campaign_label_hash("w-driver"), 1);
                CHECK(seat >= 0 && vehicle_enter(&vs, &defs, jeep, seat, 0));
                player_in = jeep; player_seat = seat; jeep_driven = 1;
                vehicle_teleport(&vs, jeep, p, 0, 0);
                s.kind = STEP_VISIT;
                for (int f = -1; f < (int)s.frames; f++) {
                    float pos[3];
                    CHECK(step_position(c, &s, f, pos));
                    if (f < 0) simulate_frame(c, pos, 0, movies_seen, &checkpoints_seen); else { ++sim_frames; simulate_frame(c, pos, s.dt, movies_seen, &checkpoints_seen); }
                    g_frame = f; g_total++;
                    if (!objective_cave_passed && c->state.pc[t] > pc) objective_cave_passed = vticks;
                }
                CHECK(objective_cave_passed);                          /* the seat test ended by the seat, not by the old skip constant */
                CHECK(c->state.pc[a30_track(c, "save_cave_entrance")] - c->tracks[a30_track(c, "save_cave_entrance")].start >= 3);   /* the volume cave_driving with the jeep driven in: ai_free_units (vehicle_riders @jeep), game_save; it then waits for the player to leave the volume */
                CHECK(seen_ops[CAMP_VEH_FREE_RIDERS] >= 1);
                continue;
            }
        }
        if (s.kind == STEP_DRIVE_OUT) {
            const int jeep = slot_of_name(N_JEEP);
            if (jeep >= 0) { vehicle_exit_finish(&vs, jeep); jeep_left = vehicle_player_seat(&vs.v[jeep]) < 0; }
            player_in = player_seat = -1;
            s.kind = STEP_VISIT;
        }
        for (int f = -1; f < (int)s.frames && c->state.status != CAMP_FINISHED; f++) {
            float pos[3];
            if (!step_position(c, &s, f, pos)) return;
            if (f < 0) simulate_frame(c, pos, 0, movies_seen, &checkpoints_seen); else { ++sim_frames; simulate_frame(c, pos, s.dt, movies_seen, &checkpoints_seen); }
            g_frame = f; g_total++;
        }
    }
}

/* The player stands on a volume for `frames` frames of dt seconds. */
static void stand(campaign_t *c, const char *volume, unsigned frames, float dt) {
    unsigned movies[3] = { 0 }, checkpoints = 0;
    float far[3] = { 10000, 10000, 10000 }, pos[3];
    simulate_frame(c, far, 0, movies, &checkpoints);   /* clears the BSP switch overlap latch */
    CHECK(named_volume(c, volume, pos));
    pos[2] += 0.1f;
    for (unsigned f = 0; f < frames && c->state.status != CAMP_FINISHED; ++f) { ++sim_frames; simulate_frame(c, pos, dt, movies, &checkpoints); }
}
/* One rescue: the player goes through the volumes of the area, again and again, until its mission script has run to its end. The LAST rescue of the map does not end: its mission
 * script then sleeps for good (mission_x: `(sleep_until false)` once the other two are rescued) and wakes the extraction that ends the map; done is then the extraction woken. */
static int do_rescue(campaign_t *c, int which, int last) {
    for (int round = 0; round < 12; round++) {
        if (last ? (ext_wakes[which] > 0 || win_seen) : track_done(c, rescues[which].mission)) break;
        for (unsigned k = 0; k < areas[which].count; k++) stand(c, areas[which].volumes[k], 60, .25f);
    }
    if (last) return ext_wakes[which] > 0;
    for (int round = 0; round < 3 && !track_done(c, rescues[which].rescued); round++) stand(c, areas[which].volumes[areas[which].count - 2], 60, .25f);
    return track_done(c, rescues[which].mission) && track_done(c, rescues[which].rescued);
}

static unsigned mission_ticks_at_exit;
static void reset_run(campaign_t *c) {
    run_reset(c);
    for (uint32_t i = 0; i < CAMPAIGN_MAX_SPAWNS; i++) { if (i < c->spawn_count) memcpy(walker[i], c->spawns[i].pos, 12); else memset(walker[i], 0, 12); }
    board_orders = board_seated = board_failed = board_erased = 0;
    player_in = player_seat = -1; camera_left = 0.0f; win_seen = 0; win_tick = 0;
    memset(ext_wakes, 0, sizeof(ext_wakes)); memset(ext_boarded, 0, sizeof(ext_boarded)); memset(ext_wake_tick, 0, sizeof(ext_wake_tick)); memset(ext_board_tick, 0, sizeof(ext_board_tick));
    memset(ext_marines, 0, sizeof(ext_marines)); memset(seen_ops, 0, sizeof(seen_ops));
    auto_board_on = 0; jeep_driven = jeep_left = 0; objective_cave_passed = 0; first_created = 0; memset(first_rec, 0, sizeof(first_rec));
}

/* The whole mission with the three rescues in `order`; the last one wakes its extraction (each mission_x wakes its own only when the other two are done). */
static void play(campaign_t *c, const int order[3]) {
    static const char *const names[3] = { "cliff", "rubble", "river" };
    char label[64];
    snprintf(label, sizeof(label), "%s, %s, %s", names[order[0]], names[order[1]], names[order[2]]);
    reset_run(c);
    mission_route_run(c);   /* the opening, the first area, the cave, the jeep, the bridge control (device_control_touch), the BSP switch, the cave exit */
    CHECK(presses == 1 && c->state.bsp == 1 && c->state.status == CAMP_PLAYING && !c->error[0]);
    CHECK(jeep_driven && jeep_left);
    /* The end of mission_first (the stall this test pins: `ai_living_count first_wave` never fell below 4, `sleep_until (> 3 ...) 15` has no timeout, so the Pelican of the six waves never came).
     * OpenCE: after wave 6 the script creates foehammer_first and the jeep, loads it as cargo, flies recording 51, hovers off 52 and leaves by 53, then ends. */
    printf("  mission_first: Pelican created at %ld (-1 never), recordings 51/52/53 at %ld / %ld / %ld, track %s, %u unit(s) a flying ship had no seat for: %u erased, %u left hanging\n", first_created - 1, first_rec[0] - 1, first_rec[1] - 1,
           (long)first_rec[2] - 1, track_done(c, "mission_first") ? "ended" : "NOT ended", overflow_erased + overflow_stuck, overflow_erased, overflow_stuck);
    CHECK(first_created && first_rec[0] >= first_created && first_rec[1] > first_rec[0] && first_rec[2] > first_rec[1]);
    CHECK(track_done(c, "mission_first") && overflow_stuck == 0);
    CHECK(!a30_dormant(c, "mission_cliff") && !a30_dormant(c, "mission_rubble") && !a30_dormant(c, "mission_river"));   /* mission_a30 woke the three missions at the cave exit */
    mission_ticks_at_exit = (unsigned)vticks;
    unsigned long done_tick[3] = { 0 };
    auto_board_on = 1;
    for (int k = 0; k < 3; k++) {
        const int which = order[k];
        CHECK(k == 2 || !win_seen);                                    /* the map is not won while a rescue is still to do */
        CHECK(do_rescue(c, which, k == 2));
        done_tick[k] = vticks;
    }
    /* the extraction of the last rescue: the Pelican arrives, the marines board, the player sits, takeoff, game_won */
    for (int f = 0; f < 6000 && c->state.status != CAMP_FINISHED; f++) stand(c, areas[order[2]].volumes[areas[order[2]].count - 2], 1, .25f);
    if (c->state.status != CAMP_FINISHED) dump_blocked(c);
    CHECK(c->state.status == CAMP_FINISHED && win_seen);               /* game_won */
    CHECK(!c->error[0]);
    for (int k = 0; k < 3; k++) {
        const int last = k == order[2];
        CHECK(last ? !track_done(c, rescues[k].mission) : track_done(c, rescues[k].mission) && track_done(c, rescues[k].rescued));   /* the first two rescues ran to their end; the last one sleeps on, its extraction ended the map */
        CHECK(ext_wakes[k] == last);                                   /* only the last rescue wakes its extraction */
        CHECK(ext_boarded[k] == last);                                 /* and the player boarded it */
        CHECK(track_done(c, rescues[k].extraction) == last);
    }
    const int last = order[2];
    CHECK(ext_boarded[last] && win_tick > ext_board_tick[last] + 60);  /* game_won came after the boarding, after the takeoff began (recording 6) */
    CHECK(ext_marines[last] >= 3);                                     /* the rescued marines sat in the Pelican's rear seats before the player did */
    CHECK(board_seated > 0 && board_failed == 0);
    CHECK(seen_ops[CAMP_VEH_LOAD_MAGIC] >= 1);
    printf("a30 full route (%s): %lu game ticks (%.1f min), %u checkpoints, cave passed at tick %u, rescues done at %lu / %lu / %lu, extraction %s woken at %lu, player aboard at %lu with %u marines, game_won at %lu, "
           "%u boarding orders (%u seated, %u failed, %u erased with the Pelican)\n",
           label, vticks, vticks / 1800.0, ck_count, mission_ticks_at_exit, done_tick[0], done_tick[1], done_tick[2], names[last], ext_wake_tick[last], ext_board_tick[last], ext_marines[last], win_tick,
           board_orders, board_seated, board_failed, board_erased);
}

static void note_wake(const campaign_t *c, const campaign_event_t *e) {
    for (int k = 0; k < 3; k++) if (e->type == CAMP_WAKE && e->arg == a30_track(c, rescues[k].extraction)) { ++ext_wakes[k]; ext_wake_tick[k] = vticks; }
}

int main(int argc, char **argv) {
    if (argc < 5) { fprintf(stderr, "usage: a30_full_route_test <a30.dccp> <vehicles.bin> <vehpaths.bin> <controls.bin>\n"); return 2; }
    size_t vsize, psize, csize;
    void *vblob = slurp(argv[2], &vsize), *pblob = slurp(argv[3], &psize), *cblob = slurp(argv[4], &csize);
    if (!vblob || !pblob || !cblob || vehicles_load(&defs, vblob, vsize) != VEHICLE_LOAD_OK || vehicle_paths_load(&defs, pblob, psize) != VEHICLE_LOAD_OK ||
        device_controls_parse(&controls, cblob, csize) != 0) { printf("no built a30 files, skipped\n"); return 0; }
    defs.seat_markers = markers;
    memset(markers, 0, sizeof(markers));
    for (unsigned s = 0; s < defs.types[DROPSHIP_TYPE].seat_count; s++) {
        vehicle_marker_t *m = &markers[DROPSHIP_TYPE * VEHICLE_MAX_SEATS + s];
        m->ok = 1; m->pos[2] = -0.4f; m->r[0] = m->r[4] = m->r[8] = 1.0f;
    }
    {   /* the Pelican's cargo seat marker 1.2 wu under the model origin, identity axes (the real markers are the model's, level.c) */
        const int cargo = seat_named(PELICAN_TYPE, "cargo");
        CHECK(cargo >= 0);
        vehicle_marker_t *m = &markers[PELICAN_TYPE * VEHICLE_MAX_SEATS + cargo];
        m->ok = 1; m->pos[2] = -1.2f; m->r[0] = m->r[4] = m->r[8] = 1.0f;
    }
    static campaign_t c;
    if (campaign_load(&c, argv[1]) != 0) { printf("no built a30 package, skipped\n"); return 0; }
    for (uint32_t i = 0; i < c.door_count; i++) if (c.doors[i].type == 1 && c.doors[i].position_group == 1) bridge_name = c.doors[i].object_name;
    CHECK(bridge_name != 0);
    c.vehicle_query = query;
    frame_hook = full_frame;
    event_hook = full_hook;
    protect_spawn = riding_spawn;

    static const int orders[][3] = { { RESCUE_CLIFF, RESCUE_RUBBLE, RESCUE_RIVER }, { RESCUE_RIVER, RESCUE_CLIFF, RESCUE_RUBBLE }, { RESCUE_RUBBLE, RESCUE_RIVER, RESCUE_CLIFF } };
    for (unsigned o = 0; o < sizeof(orders) / sizeof(orders[0]); o++) play(&c, orders[o]);
    campaign_free(&c);
    printf("a30 full route: %s\n", failed ? "FAILED" : "passed");
    return failed ? 1 : 0;
}

