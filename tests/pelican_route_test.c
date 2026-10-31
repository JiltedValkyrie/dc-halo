/* Host test, vehicles spec P-C2: the a30 campaign package driven through mission_first and one extraction with the REAL vehicle table (src/vehicle.c over the built
 * assets_build/a30/vehicles.bin + vehpaths.bin) standing in for the level's.
 *   pelican_route_test <a30.dccp> <vehicles.bin> <vehpaths.bin>
 * It includes tests/campaign_test.c (its host driver, simulate_frame, the route) and adds the two hooks that file has: a frame hook that ticks the vehicles by the
 * game time the frame spans, and an event hook that applies CAMP_OBJECT / CAMP_VEHICLE / CAMP_WIN the way src/level.c does after the ack (the level glue itself is
 * tested against the same files in tests/test_pelican_glue.py; this file tests what the COMPILED SCRIPTS do with it).
 * Proves, in the host route: mission_first brings the jeep by Pelican (cargo seat, recording 51 flight, recording_time gates objective_cave, the jeep leaves at the
 * first_drop volume, recordings 52 and 53, the delete), and an extraction ends the map (the seat test waits for the player, load_magic, takeoff, game_won).
 * Work item E (marines boarding): the host driver has no actors, so the units of the campaign spawn table WALK here: each spawn has a position (its start), the ai_go_to_vehicle events
 * of the scripts go through the real src/vehicle.c vehicle_board_order, vehicle_board_step moves them (0.1 wu per tick toward the destination the step computes) and seats them, and
 * the (= 0 (ai_going_to_vehicle ...)) waits are answered by vehicle_board_count. Proves the scripts wait for the real boarding, that it ends, and that the airlift and the extraction
 * still reach game_won with it; the units that ride the deleted Pelican are erased (vehicle_delete -> vehicle_pop_lost). */
#include <stdarg.h>
#define main campaign_test_main
#include "campaign_test.c"
#undef main
#include "../src/vehicle.c"

static vehicle_defs_t defs;
static vehicles_t vs;
static vehicle_marker_t markers[8 * VEHICLE_MAX_SEATS];
static int player_in = -1, player_seat = -1;     /* the player's vehicle slot and seat (-1 on foot) */
static unsigned long vticks;
static float vacc;
static int last_bsp = -1;
static unsigned long seen_ops[16];
static int win_seen;
static float camera_left;        /* camera_time: the ticks the scripted camera's transition has left (level.c publishes scam.timer * 30) */
/* work item E: the walking marines */
static float walker[CAMPAIGN_MAX_SPAWNS][3];
static unsigned board_orders, board_seated, board_failed, board_erased;
static int extraction_phase;
static uint32_t extraction_ref;   /* test_extraction: the units of the reference the script sends are placed (mission_cliff placed them in the game, the test starts the extraction track itself) */
static unsigned long first_order_tick, last_seat_tick;
static unsigned seated_at_rec53, going_at_rec53;   /* the Pelican of mission_first leaves (recording 53): who sat, who still walks */

/* the object names of a30 (campaign/objects.bin namespace = inventory "object names") */
enum { N_JEEP = 12, N_FIRST = 15, N_RUBBLE = 21, N_CLIFF = 22, N_RIVER = 23, N_JEEP2 = 42, N_JEEP3 = 43, PELICAN_TYPE = 2 };

/* the timeline of mission_first's airlift, in vehicle ticks (0 = not seen) */
static struct {
    unsigned long cargo, rec51, rec52, rec53, wake_cave, jeep_exit, gone;
    int jeep_after_gone;
    int jeep_parent_at_exit;
    float jeep_at_exit[3], pelican_at_exit[3];
    int rec51_ticks, rec52_ticks, rec53_ticks;
} tl;
static unsigned long rec6_tick;
/* docs/archive/campaign/CUTSCENE_CENSUS.md C1, test_extraction_skip: the skip window of an extraction. level.c answers the checkpoint request a few ticks later and clears game_reverted when the window opens or closes */
static int skip_phase, skip_after_revert, skip_have;
static int skip_saving_ticks;
static campaign_snapshot_t skip_saved;
static vehicles_t skip_vs;
static unsigned skip_camera_sets_after;

static int slot_of_name(uint32_t name) {
    for (unsigned pi = 0; pi < defs.placement_count; pi++)
        if (defs.placements[pi].name_index == (int)name) return vehicle_find_placement(&vs, (int)pi);
    return -1;
}
static int alive(const campaign_t *c, unsigned pi) {
    const dcvh_placement_t *pl = &defs.placements[pi];
    return pl->name_index < 0 ? !(pl->flags & DCVH_PLACEMENT_NOT_PLACED) : campaign_object_alive(c, (uint32_t)pl->name_index, !(pl->flags & DCVH_PLACEMENT_NOT_PLACED));
}
static void reconcile(campaign_t *c) {
    if ((int)c->state.bsp != last_bsp) { vehicles_init(&vs); last_bsp = (int)c->state.bsp; player_in = player_seat = -1; }   /* a BSP load empties the table (vehicle_models_load) */
    for (int g; (g = vehicle_pop_gone(&vs)) >= 0;) {
        campaign_object_end(c, (uint32_t)defs.placements[g].name_index);
        if (defs.placements[g].name_index == N_FIRST) {
            int jeep = slot_of_name(N_JEEP);
            tl.gone = vticks;
            tl.jeep_after_gone = jeep >= 0 && vs.v[jeep].parent == 0;
        }
    }
    for (unsigned pi = 0; pi < defs.placement_count; pi++) {
        const dcvh_placement_t *pl = &defs.placements[pi];
        if (pl->type != 0 && pl->type != PELICAN_TYPE) continue;                       /* the types whose models this BSP loads */
        int in_bsp = pl->bsp_mask != 0xFFFF && (pl->bsp_mask >> c->state.bsp & 1);
        int live = vehicle_find_placement(&vs, (int)pi);
        int want = in_bsp && alive(c, pi);
        if (!want && live >= 0) vehicle_destroy(&vs, live);
        if (want && live < 0) vehicle_create(&vs, &defs, NULL, (int)pi, NULL, NULL, 0);
    }
}
static int query(void *user, uint32_t kind, uint32_t name, uint32_t code, float point[3]) {
    (void)user;
    int vi = slot_of_name(name);
    if (vi < 0) return 0;
    if (kind == CAMP_VQ_SEAT_TEST) return vehicle_test_seat_list_players(&defs, &vs.v[vi], code & 0xffffu);
    if (kind == CAMP_VQ_REC_TIME) return vehicle_recording_time(&vs, &defs, vi);
    if (kind == CAMP_VQ_GOING) return vehicle_board_count(&vs, vi);   /* ai_scripting_going_to_vehicle */
    vehicle_bounding_centre(&defs, &vs.v[vi], point);
    return 1;
}
static int walk_actor(void *user, unsigned spawn, float pos[3]) {
    const campaign_t *c = user;
    if (spawn >= c->spawn_count || !campaign_spawn_alive(c, spawn)) return -1;
    memcpy(pos, walker[spawn], 12);
    return 1;
}
static int walk_floor(void *user, const float seat[3], float out[3]) { (void)user; out[0] = seat[0]; out[1] = seat[1]; out[2] = seat[2] - 1.0f; return 1; }   /* the floor 1 wu under every seat */
static void walk_done(void *user, unsigned spawn, int seated) {
    (void)user;
    if (seated) { ++board_seated; last_seat_tick = vticks; } else ++board_failed;
    (void)spawn;
}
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
    /* vehicle_riders_frame: a seated unit rides its seat (the walker follows the vehicle) */
    for (int i = 0; i < VEHICLE_MAX; i++)
        for (int s = 0; s < VEHICLE_MAX_SEATS; s++)
            if (vs.v[i].created && vs.v[i].rider[s] == 2 && vs.v[i].rider_spawn[s] && vs.v[i].rider_spawn[s] - 1u < CAMPAIGN_MAX_SPAWNS) {
                float p[3] = { 0, 0, 0 };
                vehicle_model_to_world(&defs, &vs.v[i], p, p);
                memcpy(walker[vs.v[i].rider_spawn[s] - 1u], p, 12);
            }
    vehicle_lost_t lost;
    while (vehicle_pop_lost(&vs, &lost)) {
        if (lost.spawn > 0 && (unsigned)lost.spawn - 1u < c->spawn_count) { campaign_erase_spawn(c, (unsigned)lost.spawn - 1u); ++board_erased; }
    }
}
static void frame_hook_fn(campaign_t *c, float dt) {
    reconcile(c);
    if (skip_saving_ticks > 0 && --skip_saving_ticks == 0) {   /* main_saving_map: the write is done, the thread waits at `not game_saving` */
        c->saving = 0;
        campaign_save(c, &skip_saved);
        skip_vs = vs;
        skip_have = 1;
    }
    vacc += dt * 30.0f;
    camera_left -= dt * 30.0f;
    if (camera_left < 0.0f) camera_left = 0.0f;
    c->camera_ticks = camera_left;
    while (vacc >= 1.0f) { vehicles_update(&vs, &defs, NULL, NULL, NULL); ++vticks; vacc -= 1.0f; walk_tick(c); }
    reconcile(c);
    if (player_in >= 0 && vehicle_player_seat(&vs.v[player_in]) < 0) player_in = player_seat = -1;
}
static void event_hook_fn(campaign_t *c, const campaign_event_t *e) {
    if (e->type == CAMP_WIN) win_seen = 1;
    if (skip_phase) {
        if (e->type == CAMP_CAMERA && e->aux == CAMP_CAMERA_SKIP) c->reverted = 0;                  /* the window opening or closing ends game_reverted */
        if (e->type == CAMP_CHECKPOINT && e->aux == 2) { c->saving = 1; skip_saving_ticks = 3; skip_have = 0; }   /* game_save_totally_unsafe */
        if (skip_after_revert && e->type == CAMP_CAMERA && e->aux == CAMP_CAMERA_SET) ++skip_camera_sets_after;
    }
    if (e->type == CAMP_CAMERA && e->aux == CAMP_CAMERA_SET) camera_left = e->value;
    if (e->type == CAMP_WAKE && e->arg == a30_track(c, "objective_cave") && !tl.wake_cave) tl.wake_cave = vticks;
    if (e->type == CAMP_OBJECT) reconcile(c);
    if (e->type != CAMP_VEHICLE) return;
    reconcile(c);
    const unsigned op = e->aux & 255u, name = e->aux >> 8;
    if (op < 16) ++seen_ops[op];
    int vi = name == CAMP_VEH_ANY ? -1 : slot_of_name(name);
    if (op == CAMP_VEH_GO_TO) {   /* level.c vehicle_script_event: the living units of the reference, nearest first, to the free seats of the mask */
        vehicle_board_cand_t cands[64];
        int n = 0, placed = 0;
        if (vi < 0) return;
        if (extraction_phase) extraction_ref = e->arg;
        for (uint32_t i = 0; extraction_phase && i < c->spawn_count && placed < 6; i++)   /* at most six of the reference's units are there for the extraction */
            if (campaign_spawn_matches(&c->spawns[i], e->arg)) {
                c->state.spawn_active[i >> 5] |= 1u << (i & 31); c->state.spawn_dead[i >> 5] &= ~(1u << (i & 31));
                ++placed;
            }
        for (uint32_t i = 0; i < c->spawn_count && n < 64; i++) {
            if (!campaign_spawn_alive(c, i) || !campaign_spawn_matches(&c->spawns[i], e->arg)) continue;
            float dx = vs.v[vi].com[0] - walker[i][0], dy = vs.v[vi].com[1] - walker[i][1], dz = vs.v[vi].com[2] - walker[i][2];
            cands[n].spawn = (uint16_t)i; cands[n].dist2 = dy * dy + (dx * dx + dz * dz); n++;
        }
        int sent = vehicle_board_order(&vs, &defs, vi, (unsigned)e->value & 0xffffu, cands, n, ((unsigned)e->value & 0x10000u) != 0);
        board_orders += (unsigned)sent;
        if (!first_order_tick && sent) first_order_tick = vticks;
        return;
    }
    if (op == CAMP_VEH_ENTER && (e->arg >> 16) == (CAMP_AI_NAMED >> 16)) {   /* the named gunner: seated by spawn */
        int id = campaign_named_spawn(c, e->arg & 0xffffu);
        if (vi >= 0 && id >= 0 && campaign_spawn_alive(c, (uint32_t)id)) vehicle_ride_reserve(&vs, &defs, vi, (unsigned)e->value & 0xffffu, (unsigned)id);
        return;
    }
    if (op == CAMP_VEH_ENTERABLE) vehicle_set_enterable(&vs, vi, e->arg != 0);
    else if (op == CAMP_VEH_TELEPORT) { if (vi >= 0) vehicle_teleport(&vs, vi, c->points[e->arg].pos, c->points[e->arg].yaw, c->points[e->arg].pitch); }
    else if (op == CAMP_VEH_HOVER) vehicle_set_hover(&vs, vi, e->arg != 0);
    else if (op == CAMP_VEH_RECORDING) {
        int ticks = vi >= 0 ? vehicle_record_play(&vs, &defs, vi, (int)e->arg, (int)((uint32_t)e->value & 3u))   /* value = mode + 4 x head start (campaign.c) */ : 0;
        CHECK(vi < 0 || ticks > 0);                                                    /* every recording the scripts play has a baked path */
        if (name == N_FIRST && e->arg == 51) { tl.rec51 = vticks; tl.rec51_ticks = ticks; }
        if (name == N_FIRST && e->arg == 52) { tl.rec52 = vticks; tl.rec52_ticks = ticks; }
        if (name == N_FIRST && e->arg == 53) { tl.rec53 = vticks; tl.rec53_ticks = ticks; going_at_rec53 = (unsigned)vehicle_board_count(&vs, vi); seated_at_rec53 = board_seated; }
        if (name == N_CLIFF && e->arg == 6) rec6_tick = vticks;
    } else if (op == CAMP_VEH_CARGO) {
        int cargo = slot_of_name(e->arg);
        if (vi >= 0 && cargo >= 0 && vehicle_cargo_load(&vs, &defs, vi, cargo, (unsigned)e->value & 0xffffu) >= 0 && name == N_FIRST && e->arg == N_JEEP) tl.cargo = vticks;
    } else if (op == CAMP_VEH_EXIT && e->arg == CAMP_VEH_UNIT_SELF) {
        if (vi >= 0 && name == N_JEEP && !tl.jeep_exit) {
            int pel = slot_of_name(N_FIRST);
            tl.jeep_exit = vticks;
            tl.jeep_parent_at_exit = vs.v[vi].parent;
            memcpy(tl.jeep_at_exit, vs.v[vi].com, 12);
            if (pel >= 0) memcpy(tl.pelican_at_exit, vs.v[pel].com, 12);
        }
        if (vi >= 0) vehicle_cargo_unload(&vs, vi);
    } else if (op == CAMP_VEH_LOAD_MAGIC) {
        if (vi >= 0 && player_in < 0) {
            int seat = vehicle_script_seat(&defs, &vs.v[vi], (unsigned)e->value & 0xffffu, 1);
            if (seat >= 0 && vehicle_enter(&vs, &defs, vi, seat, 0)) { player_in = vi; player_seat = seat; }
        }
    }
}

static int seat_named(unsigned type, const char *label) {
    const dcvh_type_t *t = &defs.types[type];
    for (unsigned s = 0; s < t->seat_count; s++) if (vehicle_seat_hash(&defs.seats[t->first_seat + s]) == campaign_label_hash(label)) return (int)s;
    return -1;
}
static void *slurp(const char *path, size_t *size) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    *size = (size_t)ftell(f);
    fseek(f, 0, SEEK_SET);
    void *p = malloc(*size + 64);
    if (fread(p, 1, *size, f) != *size) return NULL;
    fclose(f);
    return p;
}

static void test_extraction(campaign_t *c) {
    unsigned movies[3] = { 0 }, checkpoints = 0;
    float far[3] = { 10000, 10000, 10000 };
    const unsigned t = a30_track(c, "mission_extraction_cliff");
    extraction_phase = 1;
    CHECK(t != CAMPAIGN_NONE);
    if (t == CAMPAIGN_NONE) return;
    CHECK(c->state.bsp == 1 && c->state.status == CAMP_PLAYING);
    CHECK(a30_dormant(c, "mission_extraction_cliff"));                                   /* woken by the end of the mission in the game; the test wakes it */
    c->state.dormant[t >> 5] &= ~(1u << (t & 31));
    campaign_object_end(c, N_CLIFF);                                                     /* a fresh start: no Pelican yet (mission_cliff's one was deleted) */
    const unsigned long start = vticks;
    int frames = 0, hovering = 0;
    for (; frames < 9000 && !hovering; ++frames) {
        simulate_frame(c, far, 1.0f / 30.0f, movies, &checkpoints);
        int pel = slot_of_name(N_CLIFF);
        hovering = pel >= 0 && vs.v[pel].enterable && (vs.v[pel].flags & VEH_F_HOVER) && instruction_waits_on(c, t, CAMP_P_VEH_SEAT_TEST);
    }
    CHECK(hovering);                                                                     /* the recording played (recording_time gated the script), the Pelican is open and the script waits for a seat */
    const unsigned long arrived = vticks;
    int pel = slot_of_name(N_CLIFF);
    CHECK(pel >= 0 && arrived - start > 600);                                            /* the arrival took real time: it is a flight, not the skip constant */
    int lf = seat_named(PELICAN_TYPE, "p-riderlf");
    CHECK(lf >= 0 && vehicle_test_seat_list_players(&defs, &vs.v[pel], campaign_label_hash("p-riderlf")) == 0);
    const uint32_t pc = c->state.pc[t];
    for (int f = 0; f < 120; ++f) simulate_frame(c, far, 1.0f / 30.0f, movies, &checkpoints);
    CHECK(c->state.pc[t] == pc && instruction_waits_on(c, t, CAMP_P_VEH_SEAT_TEST) && c->state.status == CAMP_PLAYING);   /* nobody boarded: it holds (the old skip constant ended it at once) */
    for (int f = 0; f < 400 && vehicle_board_count(&vs, pel) > 0; ++f) simulate_frame(c, far, 1.0f / 30.0f, movies, &checkpoints);   /* they walk 0.1 wu per tick from where they start; the script waits for the player or its timeout */
    {   /* work item E: the four ai_go_to_vehicle of the extraction seat the marines (riderlb / riderrb / riderlm / riderrm seats) while the script waits for the player */
        int marines = 0, rear = 0;
        const dcvh_type_t *ty = &defs.types[PELICAN_TYPE];
        for (unsigned seat = 0; seat < ty->seat_count; seat++)
            if (vs.v[pel].rider[seat] == 2) {
                ++marines;
                rear += strstr(defs.seats[ty->first_seat + seat].label, "LB") || strstr(defs.seats[ty->first_seat + seat].label, "RB") ||
                        strstr(defs.seats[ty->first_seat + seat].label, "LM") || strstr(defs.seats[ty->first_seat + seat].label, "RM");
            }
        unsigned alive_units = 0;
        for (uint32_t i = 0; i < c->spawn_count; i++) alive_units += campaign_spawn_alive(c, i) && campaign_spawn_matches(&c->spawns[i], extraction_ref);
        CHECK(alive_units >= 4 && marines == (int)alive_units && rear == marines);          /* every placed unit sat: the three seats of riderlb and the three of riderrb take up to six (riderlm and riderrm find no one left; the host driver kills the hostile ones) */
        CHECK(vehicle_board_count(&vs, pel) == 0 && board_failed == 0);                      /* and nobody is left walking: the waits for the player are not held by them */
        printf("extraction boarding: %d marines sit in the rear seats of the Pelican\n", marines);
    }
    CHECK(!win_seen);
    CHECK(vehicle_enter(&vs, &defs, pel, lf, 0));                                        /* the player walks up and takes p-riderlf */
    player_in = pel; player_seat = lf;
    for (frames = 0; frames < 6000 && c->state.status != CAMP_FINISHED; ++frames) simulate_frame(c, far, 1.0f / 30.0f, movies, &checkpoints);
    if (c->state.status != CAMP_FINISHED) { fprintf(stderr, "extraction track at %u", c->state.pc[t] - c->tracks[t].start); dump_blocked(c); }
    CHECK(c->state.status == CAMP_FINISHED && win_seen);                                 /* game_won */
    CHECK(rec6_tick > arrived && rec6_tick > 0);                                         /* the takeoff (recording 6, the cutscene) played after the player was aboard */
    CHECK(seen_ops[CAMP_VEH_LOAD_MAGIC] >= 1);
    CHECK(player_in == pel || slot_of_name(N_CLIFF) < 0);
    printf("extraction: arrived after %lu ticks, takeoff at +%lu, map ended after %d more frames\n", arrived - start, rec6_tick - arrived, frames);
}

/* Work item H (checkpoint audit): the player dies in the extraction, seated in the Pelican with the marines aboard, and the game reverts to the last checkpoint (save_cliff_rescued
 * in the game; the state this test starts the extraction from stands in for it). OpenCE game_state_revert puts the whole object state back: the Pelican that was flying is not there,
 * the marines stand where they stood, the player is on foot. Proves the extraction is NOT spent by the attempt: test_extraction, run right after, plays it through to game_won. */
static void test_extraction_revert(campaign_t *c) {
    unsigned movies[3] = { 0 }, checkpoints = 0;
    float far[3] = { 10000, 10000, 10000 };
    const unsigned t = a30_track(c, "mission_extraction_cliff");
    CHECK(t != CAMPAIGN_NONE);
    if (t == CAMPAIGN_NONE) return;
    static vehicles_t vs0;
    static campaign_snapshot_t s0;
    static float walker0[CAMPAIGN_MAX_SPAWNS][3];
    campaign_save(c, &s0);
    vs0 = vs;
    memcpy(walker0, walker, sizeof(walker));
    const int player0 = player_in, seat0 = player_seat, bsp0 = last_bsp;
    const unsigned long vticks0 = vticks;
    const float vacc0 = vacc, camera0 = camera_left;
    c->state.dormant[t >> 5] &= ~(1u << (t & 31));
    campaign_object_end(c, N_CLIFF);
    extraction_phase = 1;
    int frames = 0, hovering = 0;
    for (; frames < 9000 && !hovering; ++frames) {
        simulate_frame(c, far, 1.0f / 30.0f, movies, &checkpoints);
        int pel = slot_of_name(N_CLIFF);
        hovering = pel >= 0 && vs.v[pel].enterable && (vs.v[pel].flags & VEH_F_HOVER) && instruction_waits_on(c, t, CAMP_P_VEH_SEAT_TEST);
    }
    CHECK(hovering);
    int pel = slot_of_name(N_CLIFF);
    for (int f = 0; f < 400 && pel >= 0 && vehicle_board_count(&vs, pel) > 0; ++f) simulate_frame(c, far, 1.0f / 30.0f, movies, &checkpoints);
    int lf = seat_named(PELICAN_TYPE, "p-riderlf");
    unsigned marines = 0;
    if (pel >= 0 && lf >= 0) {
        for (int s = 0; s < VEHICLE_MAX_SEATS; s++) marines += vs.v[pel].rider[s] == 2;
        CHECK(vehicle_enter(&vs, &defs, pel, lf, 0));
        player_in = pel; player_seat = lf;
        for (int f = 0; f < 120; ++f) simulate_frame(c, far, 1.0f / 30.0f, movies, &checkpoints);   /* the load_magic ran, the takeoff has begun */
        CHECK(vehicle_player_seat(&vs.v[pel]) == lf && marines >= 4 && !win_seen);
    }
    /* the death: restore_checkpoint (the script) and the BSP load that puts the saved vehicle table back */
    CHECK(campaign_restore(c, &s0) == 0);
    vs = vs0;
    memcpy(walker, walker0, sizeof(walker));
    player_in = player0; player_seat = seat0;
    vticks = vticks0; vacc = vacc0; camera_left = camera0; last_bsp = bsp0;
    extraction_phase = 0;
    CHECK(!memcmp(&vs, &vs0, sizeof(vs)));                                              /* the table is the checkpoint's, bit for bit */
    CHECK(slot_of_name(N_CLIFF) < 0);                                                    /* the Pelican that carried the player is gone: it does not exist before its script creates it */
    CHECK(player_in == player0 && a30_dormant(c, "mission_extraction_cliff"));          /* on foot, and the extraction script asleep again */
    for (uint32_t i = 0; i < c->spawn_count; i++) CHECK(!memcmp(walker[i], walker0[i], 12));   /* the marines stand where they stood */
    printf("extraction death: %u marines and the player were aboard after %d frames; the revert brought back the table of the checkpoint\n", marines, frames);
}

/* docs/archive/campaign/CUTSCENE_CENSUS.md C1: the player presses accept while the extraction's skip window is open. The script has loaded the player into the Pelican, opened the window (CAMP_CAMERA_SKIP)
 * and asked for the totally unsafe save; the level writes it and, on accept, restores it and sets game_reverted. OpenCE (cinematics.c:163, player_control.c:1804, main.c:2013): the script
 * resumes after the save with game_reverted true, so the takeoff cutscene (camera shots, recording 6) is not run, cinematic_skip_stop closes the window and game_won ends the map. */
static void test_extraction_skip(campaign_t *c) {
    unsigned movies[3] = { 0 }, checkpoints = 0;
    float far[3] = { 10000, 10000, 10000 };
    const unsigned t = a30_track(c, "mission_extraction_cliff");
    CHECK(t != CAMPAIGN_NONE);
    if (t == CAMPAIGN_NONE) return;
    static vehicles_t vs0;
    static campaign_snapshot_t s0;
    static float walker0[CAMPAIGN_MAX_SPAWNS][3];
    campaign_save(c, &s0);
    vs0 = vs;
    memcpy(walker0, walker, sizeof(walker));
    const int player0 = player_in, seat0 = player_seat, bsp0 = last_bsp;
    const unsigned long vticks0 = vticks;
    const float vacc0 = vacc, camera0 = camera_left;
    c->state.dormant[t >> 5] &= ~(1u << (t & 31));
    campaign_object_end(c, N_CLIFF);
    extraction_phase = 1;
    skip_phase = 1; skip_after_revert = 0; skip_have = 0; skip_saving_ticks = 0; skip_camera_sets_after = 0;
    int frames = 0, hovering = 0;
    for (; frames < 9000 && !hovering; ++frames) {
        simulate_frame(c, far, 1.0f / 30.0f, movies, &checkpoints);
        int pel = slot_of_name(N_CLIFF);
        hovering = pel >= 0 && vs.v[pel].enterable && (vs.v[pel].flags & VEH_F_HOVER) && instruction_waits_on(c, t, CAMP_P_VEH_SEAT_TEST);
    }
    CHECK(hovering);
    int pel = slot_of_name(N_CLIFF);
    for (int f = 0; f < 400 && pel >= 0 && vehicle_board_count(&vs, pel) > 0; ++f) simulate_frame(c, far, 1.0f / 30.0f, movies, &checkpoints);
    int lf = seat_named(PELICAN_TYPE, "p-riderlf");
    CHECK(pel >= 0 && lf >= 0);
    if (pel < 0 || lf < 0) return;
    CHECK(vehicle_enter(&vs, &defs, pel, lf, 0));
    player_in = pel; player_seat = lf;
    for (frames = 0; frames < 600 && !skip_have; ++frames) simulate_frame(c, far, 1.0f / 30.0f, movies, &checkpoints);
    CHECK(skip_have);                                                                    /* the window opened and the game saved: the thread waits for the write */
    CHECK(vehicle_player_seat(&vs.v[pel]) == lf && !win_seen);                           /* the player sits in the Pelican at the save, as vehicle_load_magic left him */
    const unsigned long rec6_before = rec6_tick;
    /* accept: level_campaign restore_checkpoint (the script) and the BSP load that puts the saved vehicle table back */
    CHECK(campaign_restore(c, &skip_saved) == 0);
    vs = skip_vs;
    c->reverted = 1;
    c->saving = 0;
    skip_after_revert = 1;
    for (frames = 0; frames < 600 && c->state.status != CAMP_FINISHED; ++frames) simulate_frame(c, far, 1.0f / 30.0f, movies, &checkpoints);
    if (c->state.status != CAMP_FINISHED) { fprintf(stderr, "skipped extraction track at %u", c->state.pc[t] - c->tracks[t].start); dump_blocked(c); }
    CHECK(c->state.status == CAMP_FINISHED && win_seen);                                 /* game_won, without the cutscene */
    CHECK(skip_camera_sets_after == 0);                                                  /* no camera shot of the takeoff scene after the revert */
    CHECK(rec6_tick == rec6_before);                                                     /* and the Pelican's takeoff recording (6) was not played */
    CHECK(c->reverted == 0);                                                             /* cinematic_skip_stop ended game_reverted */
    printf("extraction skip: window opened, saved with the player in the seat, reverted, game_won %d frames later with no camera shot played\n", frames);
    /* back to the state of the checkpoint for the next test */
    CHECK(campaign_restore(c, &s0) == 0);
    vs = vs0;
    memcpy(walker, walker0, sizeof(walker));
    player_in = player0; player_seat = seat0;
    vticks = vticks0; vacc = vacc0; camera_left = camera0; last_bsp = bsp0;
    extraction_phase = 0; skip_phase = 0; skip_after_revert = 0; win_seen = 0; c->reverted = 0; c->saving = 0;
    CHECK(a30_dormant(c, "mission_extraction_cliff"));
}

int main(int argc, char **argv) {
    if (argc < 4) { fprintf(stderr, "usage: pelican_route_test <a30.dccp> <vehicles.bin> <vehpaths.bin>\n"); return 2; }
    size_t vsize, psize;
    void *vblob = slurp(argv[2], &vsize), *pblob = slurp(argv[3], &psize);
    if (!vblob || !pblob || vehicles_load(&defs, vblob, vsize) != VEHICLE_LOAD_OK || vehicle_paths_load(&defs, pblob, psize) != VEHICLE_LOAD_OK) { fprintf(stderr, "cannot load the vehicle files\n"); return 2; }
    defs.seat_markers = markers;
    memset(markers, 0, sizeof(markers));
    {   /* the cargo seat marker 1.2 wu under the model origin, the passenger seats beside it: identity axes (the real markers are the model's, level.c) */
        const int cargo = seat_named(PELICAN_TYPE, "cargo");
        CHECK(cargo >= 0);
        markers[PELICAN_TYPE * VEHICLE_MAX_SEATS + cargo].ok = 1;
        markers[PELICAN_TYPE * VEHICLE_MAX_SEATS + cargo].pos[2] = -1.2f;
        markers[PELICAN_TYPE * VEHICLE_MAX_SEATS + cargo].r[0] = markers[PELICAN_TYPE * VEHICLE_MAX_SEATS + cargo].r[4] = markers[PELICAN_TYPE * VEHICLE_MAX_SEATS + cargo].r[8] = 1.0f;
    }
    vehicles_init(&vs);
    campaign_t c = { 0 };
    int result = campaign_load(&c, argv[1]);
    CHECK(result == 0);
    if (result == 0) {
        for (uint32_t i = 0; i < c.spawn_count && i < CAMPAIGN_MAX_SPAWNS; i++) memcpy(walker[i], c.spawns[i].pos, 12);   /* the units stand where they start */
        c.vehicle_query = query;
        frame_hook = frame_hook_fn;
        event_hook = event_hook_fn;
        skip_cave_drive = 1;                                                              /* the real table answers the jeep's seat; nobody drives it here */
        test_a30_route(&c);

        /* mission_first: the airlift of the first jeep */
        CHECK(tl.cargo > 0 && tl.rec51 >= tl.cargo);                                      /* unit_enter_vehicle @jeep @foehammer_first "cargo", then the flight */
        CHECK(tl.rec51_ticks > 1000);
        CHECK(tl.wake_cave >= tl.rec51 + (unsigned long)tl.rec51_ticks - 4);              /* objective_cave is woken only after sleep (recording_time): the whole flight */
        CHECK(tl.jeep_exit >= tl.wake_cave);                                               /* unit_exit_vehicle @jeep comes after the conversation and the first_drop wait */
        CHECK(tl.jeep_parent_at_exit != 0);                                               /* the jeep rode in the cargo seat to the very end */
        {   /* where it was let go: over the first_drop volume (the P-C1 check: the Pelican origin ends 0.41 wu above its top) */
            campaign_volume_t v;
            float centre[3];
            CHECK(named_volume(&c, "first_drop", centre));
            v = c.volumes[0];
            for (unsigned i = 0; i < c.volume_count; ++i) if (!strncmp(c.volumes[i].name, "first_drop", 32)) v = c.volumes[i];
            float dx = tl.jeep_at_exit[0] - centre[0], dy = tl.jeep_at_exit[1] - centre[1], dz = tl.jeep_at_exit[2] - centre[2];
            CHECK(sqrtf(dx * dx + dy * dy) < 6.0f);                                       /* within a few wu of the drop spot (the volume is 2.2 x 3.1) */
            CHECK(fabsf(dz) < 8.0f);
            float px = tl.pelican_at_exit[0] - centre[0], py = tl.pelican_at_exit[1] - centre[1];
            CHECK(sqrtf(px * px + py * py) < 6.0f);
            printf("airlift: cargo %lu, flight %lu..%lu, objective_cave woken %lu, jeep let go %lu at (%.2f %.2f %.2f), drop volume centre (%.2f %.2f %.2f)\n", tl.cargo, tl.rec51,
                   tl.rec51 + (unsigned long)tl.rec51_ticks, tl.wake_cave, tl.jeep_exit, tl.jeep_at_exit[0], tl.jeep_at_exit[1], tl.jeep_at_exit[2], centre[0], centre[1], centre[2]);
            (void)v;
        }
        CHECK(tl.rec52 > tl.jeep_exit && tl.rec53 > tl.rec52 + (unsigned long)tl.rec52_ticks - 4);   /* the Pelican leaves in two legs, each after the previous one ended */
        CHECK(tl.gone > tl.rec53 + (unsigned long)tl.rec53_ticks - 4);                    /* play_and_delete: gone only after its recording */
        CHECK(!campaign_object_alive(&c, N_FIRST, 1));                                    /* and the scripted object is dead for good */
        CHECK(tl.jeep_after_gone == 1);                                                   /* the jeep stayed where it was dropped when the Pelican left */
        CHECK(seen_ops[CAMP_VEH_CARGO] >= 1 && seen_ops[CAMP_VEH_RECORDING] >= 3 && seen_ops[CAMP_VEH_HOVER] >= 2);
        /* work item E: the marines of first_marine board (the ai_go_to_vehicle of the scripts) before the Pelican leaves, and leave with it */
        CHECK(seen_ops[CAMP_VEH_GO_TO] >= 3);                                             /* gunner, passenger and rider */
        CHECK(board_orders > 0 && board_seated > 0);
        CHECK(seated_at_rec53 > 0 && going_at_rec53 == 0);                                /* the departure waited for the boarding: units sat and none still walked */
        CHECK(board_erased > 0);                                                          /* recording 53 is play_and_delete: the units that sat in the Pelican went with it */
        printf("boarding after mission_first: %u sent, %u seated (%u at the departure, %u still walking then), %u failed, %u erased with the Pelican, first order tick %lu, last seat tick %lu, departure %lu\n",
               board_orders, board_seated, seated_at_rec53, going_at_rec53, board_failed, board_erased, first_order_tick, last_seat_tick, tl.rec53);

        test_extraction_revert(&c);                                                      /* dies in an extraction ... */
        test_extraction_skip(&c);                                                        /* skips one (C1) ... */
        test_extraction(&c);                                                             /* ... and plays it again from the checkpoint to game_won */
        campaign_free(&c);
    }
    printf("pelican route: %s\n", failed ? "FAILED" : "passed");
    return failed ? 1 : 0;
}
