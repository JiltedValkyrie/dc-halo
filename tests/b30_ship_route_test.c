/* Host test, work item K2: the b30 package driven through its scripted ships with the REAL vehicle table (src/vehicle.c over the built assets_build/b30/vehicles.bin +
 * vehpaths.bin) standing in for the level's.
 *   b30_ship_route_test <b30.dccp> <vehicles.bin> <vehpaths.bin> name=index ...
 * The trailing arguments give the scenario object name indices the test needs (the Python wrapper reads them from campaign/inventory.json): the six Pelicans and dropships the scripts
 * create, the jeep, and the two Warthogs.
 * It includes tests/campaign_test.c (its host driver, simulate_frame) the way tests/a50_ship_route_test.c does and adds the same two hooks: a frame hook that ticks the vehicles by the
 * game time the frame spans, and an event hook that applies CAMP_OBJECT / CAMP_VEHICLE / CAMP_WIN the way src/level.c does after the ack (the level glue is the level's: this file tests
 * what the COMPILED b30 SCRIPTS do with it).
 * Proves, per script of b30 that flies a ship (cutscene_insertion, mission_beach_lz, obj_shafta_goal, flavor_lid_cship, flavor_shafta_inv_cship, flavor_shafta_entrance_cship twice):
 *   - the scripts play exactly the baked recordings of recorded_paths.B30_PLANE_CHAINS in order, every one has a path;
 *   - the ship stands at its flag when the first one starts and the path never jumps; a later recording starts where the earlier one ended (the path offset stays in the snap radius);
 *   - the squads that rode (insertion marines) were loaded and every one left its seat before the ship flew away for good; the player left the Pelican he rode in the cinematic;
 *   - the beach Pelican carries the jeep in its cargo seat, the jeep leaves it at the script's unit_exit_vehicle, the Pelican is deleted at the end of its second recording and its
 *     object is gone; the marines are sent to the jeep's gunner and passenger seats;
 *   - the extraction: switch_bsp 1 puts b30b in, the player climbs out across bsp1,0 (back to b30a), the Pelican (placed in b30a only) hovers over the pickup platform until he takes p-riderlf
 *     (the seat test waits for it), flies the cutscene recordings, and obj_shafta_goal reaches game_won.
 * Environment: B30_TRACE=1 prints every vehicle event of the scripts. */
#include <stdarg.h>
#define main campaign_test_main
#include "campaign_test.c"
#undef main
#include "../src/vehicle.c"

enum { T_WARTHOG = 0, T_PELICAN = 3, T_DROPSHIP = 4, T_BOX = 5 };   /* the palette of b30 (vehicles.json): warthog, banshee, lifepod, pelican, c_dropship, b30_falling_box, ghost */
#define MAX_NAMES 24

static vehicle_defs_t defs;
static vehicles_t vs;
static vehicle_marker_t markers[8 * VEHICLE_MAX_SEATS];
static unsigned long vticks;
static float vacc;
static int last_bsp = -1;
static float ppos[3] = { 10000, 10000, 10000 };      /* where the player stands for the volume tests: far from every volume until a stimulus moves him */
static const float far_away[3] = { 10000, 10000, 10000 };
static campaign_t *route_campaign;
static struct { char name[40]; int index; } arg_names[MAX_NAMES];
static int arg_count;
static int win_seen;
static float camera_left;
static unsigned camera_events;

/* a flat floor for the jeep once the Pelican has put it down: a vertical ray hits the plane `floor_z` (the first test of a map with no collision file; the Warthog settles on it and the marines walk to it) */
static float floor_z = -1.0e9f;
static int floor_trace(void *ctx, const float a[3], const float b[3], float radius, vehicle_hit_t *out) {
    (void)ctx; (void)radius;
    if (floor_z < -1.0e8f || a[2] < floor_z || b[2] >= floor_z) return 0;
    out->fraction = (a[2] - floor_z) / (a[2] - b[2]);
    out->normal[0] = out->normal[1] = 0.0f; out->normal[2] = 1.0f;
    out->material = VEHICLE_MATERIAL_NONE;
    return 1;
}
static vehicle_world_t floor_world = { floor_trace, NULL };

static int name_index(const char *name) {
    for (int i = 0; i < arg_count; i++) if (!strcmp(arg_names[i].name, name)) return arg_names[i].index;
    return -1;
}

/* the stand-in of the level's actor slots: a seated spawn gets a small slot number (the real table has 32); freed when the spawn is gone */
static int slot_spawn[90];
static int slot_of_spawn(unsigned spawn, int make) {
    for (int i = 0; i < 90; i++) if (slot_spawn[i] == (int)spawn + 1) return i;
    if (!make) return -1;
    for (int i = 0; i < 90; i++) if (!slot_spawn[i]) { slot_spawn[i] = (int)spawn + 1; return i; }
    return -1;
}

typedef struct {
    int name;
    unsigned created, teleports, recordings, gone, loads, loaded, unloads, exited, door_calls;
    unsigned long first_rec, gone_tick;
    int rec_index[32], rec_ticks[32], rec_mode[32], rec_riders[32], rec_n;
    float flag[3], start_err, max_step, max_offset;
    int have_flag, start_checked, fresh, hovered;
    unsigned seated_max;
} ship_t;
static ship_t ships[CAMPAIGN_MAX_OBJECTS];
static int stray_riders, bad_poses;
static unsigned boarded_total, go_to_sent, player_enters, player_exits, cargo_loads, cargo_unloads, camera_relative;
static unsigned long events_seen[32];
static int jeep_parent_at_unload = -1;
static int player_vehicle_name = -1;

static int slot_of_name(uint32_t name) {
    for (unsigned pi = 0; pi < defs.placement_count; pi++)
        if (defs.placements[pi].name_index == (int)name) return vehicle_find_placement(&vs, (int)pi);
    return -1;
}
static int name_of_slot(int vi) { return vi >= 0 ? defs.placements[vs.v[vi].placement].name_index : -1; }
static int alive(const campaign_t *c, unsigned pi) {
    const dcvh_placement_t *pl = &defs.placements[pi];
    return pl->name_index < 0 ? !(pl->flags & DCVH_PLACEMENT_NOT_PLACED) : campaign_object_alive(c, (uint32_t)pl->name_index, !(pl->flags & DCVH_PLACEMENT_NOT_PLACED));
}

static void reconcile(campaign_t *c) {
    if ((int)c->state.bsp != last_bsp) { vehicles_init(&vs); last_bsp = (int)c->state.bsp; }   /* a BSP load empties the table (vehicle_models_load) */
    for (int g; (g = vehicle_pop_gone(&vs)) >= 0;) {
        const int name = defs.placements[g].name_index;
        campaign_object_end(c, (uint32_t)name);
        if (name >= 0 && name < CAMPAIGN_MAX_OBJECTS) { ships[name].gone++; ships[name].gone_tick = vticks; }
    }
    for (unsigned pi = 0; pi < defs.placement_count; pi++) {
        const dcvh_placement_t *pl = &defs.placements[pi];
        if (pl->type != T_WARTHOG && pl->type != T_PELICAN && pl->type != T_DROPSHIP) continue;   /* the types a script ever creates; the Banshees, Ghosts and boxes have no model in the test */
        int in_bsp = pl->bsp_mask != 0xFFFF && (pl->bsp_mask >> c->state.bsp & 1);
        int live = vehicle_find_placement(&vs, (int)pi);
        int want = in_bsp && alive(c, pi);
        if (!want && live >= 0) vehicle_destroy(&vs, live);
        if (want && live < 0) {
            vehicle_create(&vs, &defs, &floor_world, (int)pi, NULL, NULL, 0);
            if (pl->name_index >= 0 && pl->name_index < CAMPAIGN_MAX_OBJECTS) { ships[pl->name_index].name = pl->name_index; ships[pl->name_index].created++; }
        }
    }
}
static int query(void *user, uint32_t kind, uint32_t name, uint32_t code, float point[3]) {
    (void)user;
    int vi = slot_of_name(name);
    if (vi < 0) return 0;
    if (kind == CAMP_VQ_SEAT_TEST) return vehicle_test_seat_list_players(&defs, &vs.v[vi], code & 0xffffu);
    if (kind == CAMP_VQ_REC_TIME) return vehicle_recording_time(&vs, &defs, vi);
    if (kind == CAMP_VQ_GOING) return vehicle_board_count(&vs, vi);
    vehicle_bounding_centre(&defs, &vs.v[vi], point);
    return 1;
}
static int ride_slot(void *user, unsigned spawn) {
    const campaign_t *c = user;
    if (!campaign_spawn_alive(c, spawn)) { int s = slot_of_spawn(spawn, 0); if (s >= 0) slot_spawn[s] = 0; return -2; }
    return slot_of_spawn(spawn, 1);
}
static int riding_spawn(uint32_t id) {
    for (int i = 0; i < VEHICLE_MAX; i++)
        for (int s = 0; s < VEHICLE_MAX_SEATS; s++) if (vs.v[i].created && vs.v[i].rider[s] == 2 && vs.v[i].rider_spawn[s] == id + 1u) return 1;
    return vehicle_board_find(&vs, id) >= 0;
}

/* vehicle_board_step's world: the unit is at its seat as soon as it is ordered (the walk itself is src/ai.c's, tested in tests/ai_test.c) */
static const float *board_seat_pos(unsigned spawn, float out[3]) {
    int r = vehicle_board_find(&vs, spawn);
    if (r < 0) return NULL;
    seat_world(&defs, &vs.v[vs.board[r].vehicle], vs.board[r].seat, out);
    return out;
}
static int board_actor(void *user, unsigned spawn, float pos[3]) { (void)user; return board_seat_pos(spawn, pos) ? 1 : -1; }
static int board_floor(void *user, const float point[3], float out[3]) { (void)user; memcpy(out, point, 12); return 1; }
static void board_done(void *user, unsigned spawn, int seated) { (void)user; (void)spawn; if (seated) ++boarded_total; }
static const vehicle_board_ops_t board_ops = { board_actor, board_floor, board_done };

static void track_motion(void) {
    for (int i = 0; i < VEHICLE_MAX; i++) {
        vehicle_t *v = &vs.v[i];
        static float prev[VEHICLE_MAX][3];
        static unsigned prev_serial[VEHICLE_MAX];
        const int name = name_of_slot(i);
        if (!v->created) { prev_serial[i] = 0; continue; }
        if (name < 0 || name >= CAMPAIGN_MAX_OBJECTS) continue;
        if (!(v->com[0] == v->com[0] && v->com[1] == v->com[1] && v->com[2] == v->com[2])) ++bad_poses;
        if (ships[name].fresh) ships[name].fresh = 0;
        else if (prev_serial[i] == v->serial && v->path_state == VEH_PATH_PLAY && !(v->flags & VEH_F_HOVER) && defs.placements[v->placement].type != T_WARTHOG) {
            float d[3] = { v->com[0] - prev[i][0], v->com[1] - prev[i][1], v->com[2] - prev[i][2] };
            float step = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
            if (step > ships[name].max_step) ships[name].max_step = step;
            if (step > 2.0f) printf("  jump of %.2f wu at tick %lu: object %d path row %d tick %d\n", step, vticks, name, (int)v->path_index - 1, (int)v->path_tick);
        }
        memcpy(prev[i], v->com, 12); prev_serial[i] = v->serial;
        unsigned riders = (unsigned)vehicle_rider_count(v);
        if (riders > ships[name].seated_max) ships[name].seated_max = riders;
    }
}

static void frame_hook_fn(campaign_t *c, float dt) {
    route_campaign = c;
    c->unsafe_save = 1;   /* no checkpoint: the save_* scripts wait, the host driver's save / restore would refuse a state whose automatic scripts wake() put to sleep */
    reconcile(c);
    vacc += dt * 30.0f;
    camera_left -= dt * 30.0f;
    if (camera_left < 0.0f) camera_left = 0.0f;
    c->camera_ticks = camera_left;
    while (vacc >= 1.0f) {
        vehicles_update(&vs, &defs, &floor_world, NULL, NULL);
        vehicle_board_step(&vs, &defs, &board_ops, c);
        ++vticks;
        vacc -= 1.0f;
        vehicle_ride_bind(&vs, ride_slot, c);
        track_motion();
    }
    reconcile(c);
    for (int i = 0; i < VEHICLE_MAX; i++) {   /* a seated unit that is not a rider of a known ship: nobody rides what the test does not know */
        if (!vs.v[i].created) continue;
        const int name = name_of_slot(i);
        for (int s = 0; s < VEHICLE_MAX_SEATS; s++) if (vs.v[i].rider[s] == 2 && (name < 0 || name >= CAMPAIGN_MAX_OBJECTS)) ++stray_riders;
    }
}

static int player_vehicle_slot(void) {
    for (int i = 0; i < VEHICLE_MAX; i++) if (vs.v[i].created && vehicle_player_seat(&vs.v[i]) >= 0) return i;
    return -1;
}

static void event_hook_fn(campaign_t *c, const campaign_event_t *e) {
    route_campaign = c;
    if (e->type == CAMP_WIN) win_seen = 1;
    if (e->type == CAMP_CAMERA && e->aux == CAMP_CAMERA_SET) { camera_left = e->value; ++camera_events; }
    if (e->type == CAMP_OBJECT) reconcile(c);
    if (e->type != CAMP_VEHICLE) return;
    reconcile(c);
    const unsigned op = e->aux & 255u, name = e->aux >> 8;
    if (op < 32) ++events_seen[op];
    if (getenv("B30_TRACE")) printf("    t%lu event op %u object %u arg %u value %g\n", vticks, op, name, (unsigned)e->arg, (double)e->value);
    int vi = name == CAMP_VEH_ANY ? -1 : slot_of_name(name);
    ship_t *sh = name < CAMPAIGN_MAX_OBJECTS ? &ships[name] : NULL;
    if (op == CAMP_VEH_ENTERABLE) vehicle_set_enterable(&vs, vi, e->arg != 0);
    else if (op == CAMP_VEH_DOOR) { vehicle_door(&vs, vi, e->arg != 0); if (sh) ++sh->door_calls; }
    else if (op == CAMP_VEH_COLLIDEABLE) vehicle_set_collideable(&vs, vi, e->arg != 0);
    else if (op == CAMP_VEH_CAMERA) ++camera_relative;
    else if (op == CAMP_VEH_FREE_RIDERS) { /* no actors here */ }
    else if (op == CAMP_VEH_TELEPORT) {
        if (vi >= 0) {
            vehicle_teleport(&vs, vi, c->points[e->arg].pos, c->points[e->arg].yaw, c->points[e->arg].pitch);
            if (sh) { sh->fresh = 1; ++sh->teleports; memcpy(sh->flag, c->points[e->arg].pos, 12); sh->have_flag = 1; sh->start_checked = 0; }
        }
    } else if (op == CAMP_VEH_HOVER) { vehicle_set_hover(&vs, vi, e->arg != 0); if (sh && e->arg) sh->hovered = 1; }
    else if (op == CAMP_VEH_RECORDING) {
        int ticks = vi >= 0 ? vehicle_record_play(&vs, &defs, vi, (int)e->arg, (int)((uint32_t)e->value & 3u))   /* value = mode + 4 x head start (campaign.c) */ : 0;
        if (sh) sh->fresh = 1;
        CHECK(vi < 0 || ticks > 0);                                                    /* every recording the scripts play has a baked path */
        if (vi >= 0 && sh) {
            if (sh->rec_n < 32) {
                sh->rec_index[sh->rec_n] = (int)e->arg; sh->rec_ticks[sh->rec_n] = ticks; sh->rec_mode[sh->rec_n] = (int)e->value;
                sh->rec_riders[sh->rec_n] = vehicle_rider_count(&vs.v[vi]);            /* who is aboard as it flies off */
                sh->rec_n++;
            }
            if (!sh->first_rec) sh->first_rec = vticks;
            ++sh->recordings;
            const float off = sqrtf(vs.v[vi].path_off[0] * vs.v[vi].path_off[0] + vs.v[vi].path_off[1] * vs.v[vi].path_off[1] + vs.v[vi].path_off[2] * vs.v[vi].path_off[2]);
            if (off > sh->max_offset) sh->max_offset = off;                            /* a later recording of a chain starts where the earlier one ended */
            if (sh->have_flag && !sh->start_checked) {                                 /* the first recording after a teleport starts at the flag */
                float start[3];
                int row = vehicle_path_find(&defs, (int)name, (int)e->arg);
                if (row >= 0 && vehicle_path_start(&defs, row, start)) {
                    float d[3] = { start[0] - sh->flag[0], start[1] - sh->flag[1], start[2] - sh->flag[2] };
                    sh->start_err = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
                }
                sh->start_checked = 1;
            }
        }
    } else if (op == CAMP_VEH_LOAD_SQUAD) {
        uint16_t list[64];
        int n = 0;
        for (uint32_t i = 0; i < c->spawn_count && n < 64; i++)
            if (campaign_spawn_matches(&c->spawns[i], e->arg) && campaign_spawn_alive(c, i)) list[n++] = (uint16_t)i;
        if (vi < 0) return;
        const int loaded = vehicle_ride_load(&vs, &defs, vi, (unsigned)e->value, list, n);
        {   /* level.c: the units a flying ship has no seat for are erased (vehicle_ride_overflow) */
            uint16_t over[64];
            const int over_count = vehicle_ride_overflow(&vs, &defs, vi, list, n, over, 64);
            for (int k = 0; k < over_count; k++) campaign_erase_spawn(c, over[k]);
        }
        if (getenv("B30_TRACE")) printf("      load: %d of %d seated (mask %u)\n", loaded, n, (unsigned)e->value);
        if (sh) { ++sh->loads; sh->loaded += (unsigned)loaded; }
    } else if (op == CAMP_VEH_UNLOAD) {
        vehicle_unloaded_t out[VEHICLE_MAX_SEATS];
        if (vi < 0) return;
        int n = vehicle_ride_unload(&vs, vi, (unsigned)e->value, out, VEHICLE_MAX_SEATS);
        for (int k = 0; k < n && k < VEHICLE_MAX_SEATS; k++) {   /* level.c: the unit stands beside the ship and the AI has it again: its stand-in actor slot is not a seat slot any more */
            const int s = out[k].spawn >= 0 ? slot_of_spawn((unsigned)out[k].spawn, 0) : -1;
            if (s >= 0) slot_spawn[s] = 0;
        }
        if (sh) sh->unloads += (unsigned)n;
        if (getenv("B30_TRACE")) printf("      unload: %d (mask %u), riders now %d\n", n, (unsigned)e->value, vehicle_rider_count(&vs.v[vi]));
    } else if (op == CAMP_VEH_ENTER) {
        if (e->arg == CAMP_VEH_UNIT_PLAYER && vi >= 0) {   /* level.c: the player takes the first free seat of that label (unit_scripting_enter_vehicle) */
            int pv = player_vehicle_slot();
            if (pv >= 0) { vehicle_exit_request(&vs, pv, 0); vehicle_exit_finish(&vs, pv); }
            int seat = vehicle_script_seat(&defs, &vs.v[vi], (unsigned)e->value & 0xffffu, 1);
            if (seat >= 0 && vehicle_enter(&vs, &defs, vi, seat, 0)) { ++player_enters; player_vehicle_name = (int)name; }
        }
    } else if (op == CAMP_VEH_LOAD_MAGIC) {
        if (vi >= 0 && player_vehicle_slot() < 0) {
            int seat = vehicle_script_seat(&defs, &vs.v[vi], (unsigned)e->value & 0xffffu, 1);
            if (seat >= 0 && vehicle_enter(&vs, &defs, vi, seat, 0)) { ++player_enters; player_vehicle_name = (int)name; }
        }
    } else if (op == CAMP_VEH_CARGO) {
        int cargo = slot_of_name(e->arg);
        if (vi >= 0 && cargo >= 0 && vehicle_cargo_load(&vs, &defs, vi, cargo, (unsigned)e->value & 0xffffu) >= 0) ++cargo_loads;
    } else if (op == CAMP_VEH_EXIT && e->arg == CAMP_VEH_UNIT_SELF) {
        if (vi >= 0) {
            jeep_parent_at_unload = vs.v[vi].parent;
            if (vs.v[vi].parent) { ++cargo_unloads; floor_z = vs.v[vi].com[2] - 1.5f; }   /* the Pelican puts the jeep down: a floor 1.5 wu under it */
            vehicle_cargo_unload(&vs, vi);
        }
    } else if (op == CAMP_VEH_EXIT && e->arg == CAMP_VEH_UNIT_PLAYER) {
        int pv = player_vehicle_slot();
        if (pv >= 0) { vehicle_exit_request(&vs, pv, 0); vehicle_exit_finish(&vs, pv); ++player_exits; }
    } else if (op == CAMP_VEH_EXIT) {   /* unit_exit_vehicle of an AI unit: the first living unit of the reference leaves its seat */
        for (uint32_t i = 0; i < c->spawn_count; i++) {
            if (!campaign_spawn_matches(&c->spawns[i], e->arg) || !campaign_spawn_alive(c, i)) continue;
            for (int k = 0; k < VEHICLE_MAX; k++)
                for (int s = 0; s < VEHICLE_MAX_SEATS; s++)
                    if (vs.v[k].created && vs.v[k].rider[s] == 2 && vs.v[k].rider_spawn[s] == i + 1u) { vehicle_exit_actor(&vs, k, s); if (name_of_slot(k) >= 0 && name_of_slot(k) < CAMPAIGN_MAX_OBJECTS) ++ships[name_of_slot(k)].exited; }
            break;
        }
    } else if (op == CAMP_VEH_GO_TO) {   /* level.c vehicle_script_event: the living units of the reference, nearest first, take the free seats of the mask */
        if (vi < 0) return;
        vehicle_board_cand_t cands[64];
        int n = 0;
        const vehicle_t *vv = &vs.v[vi];
        for (uint32_t i = 0; i < c->spawn_count && n < 64; i++) {
            const campaign_spawn_t *s = &c->spawns[i];
            if (!campaign_spawn_matches(s, e->arg) || !campaign_spawn_alive(c, i) || slot_of_spawn(i, 0) >= 0 || vehicle_board_find(&vs, i) >= 0) continue;
            float p[3];
            campaign_spawn_start_pos(c, i, p);
            const float dx = vv->com[0] - p[0], dy = vv->com[1] - p[1], dz = vv->com[2] - p[2];
            cands[n].spawn = (uint16_t)i; cands[n].dist2 = dy * dy + (dx * dx + dz * dz); n++;
        }
        go_to_sent += (unsigned)vehicle_board_order(&vs, &defs, vi, (unsigned)e->value & 0xffffu, cands, n, ((unsigned)e->value & 0x10000u) != 0);
    }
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

static void frames(campaign_t *c, unsigned n) {
    unsigned movies[3] = { 0 }, checkpoints = 0;
    for (unsigned f = 0; f < n; f++) { ++sim_frames; simulate_frame(c, ppos, 1.0f / 30.0f, movies, &checkpoints); }
}

/* Wake a script (clear its dormant bit) and run it with every other track asleep, so that a cleanup script cannot kill the squads a chain carries (what is measured is the chain's own script). */
static void wake(campaign_t *c, const char *script) {
    for (unsigned k = 0; k < c->track_count; k++) {
        if (c->tracks[k].gate & CAMPAIGN_TRACK_DORMANT) c->state.dormant[k >> 5] |= 1u << (k & 31);
        else c->state.pc[k] = c->tracks[k].start + c->tracks[k].count - 1;   /* an automatic script is finished (its END): campaign_restore refuses a dormant bit on a script that is not dormant by design */
    }
    const unsigned t = a30_track(c, script);
    CHECK(t != CAMPAIGN_NONE);
    if (t != CAMPAIGN_NONE && (c->state.dormant[t >> 5] >> (t & 31) & 1u)) c->state.dormant[t >> 5] &= ~(1u << (t & 31));
}
static unsigned deleted_of(int name) { return name >= 0 ? ships[name].gone : 0; }
static void run_until_deleted(campaign_t *c, int name, unsigned limit) {
    const unsigned before = deleted_of(name);
    for (unsigned f = 0; f < limit && deleted_of(name) == before; f += 30) frames(c, 30);
    frames(c, 60);
}
static int at_volume(const campaign_t *c, const char *volume) {
    float p[3];
    if (!named_volume(c, volume, p)) return 0;
    memcpy(ppos, p, 12);
    ppos[2] += 0.1f;
    return 1;
}
static void away(void) { memcpy(ppos, far_away, 12); }

/* one chain: `count` recordings of `name` appeared since `before`, in the given order and modes (mode 0 hover, 1 delete) */
static void check_chain(const char *label, const ship_t *before, const ship_t *now, const int *rec, const int *mode, int count, int deleted, int flag_start) {
    const unsigned recs = (unsigned)(now->rec_n - before->rec_n);
    printf("%-34s %u recordings", label, recs);
    CHECK(recs == (unsigned)count);
    if (recs == (unsigned)count) {
        const int k = before->rec_n;
        for (int j = 0; j < count; j++) {
            CHECK(now->rec_index[k + j] == rec[j] && now->rec_mode[k + j] == mode[j]);
            CHECK(now->rec_ticks[k + j] > 30);
            printf(" %d:%d ticks", now->rec_index[k + j], now->rec_ticks[k + j]);
        }
    }
    if (deleted) {
        CHECK(now->gone == before->gone + 1);                                          /* recording_play_and_delete ended: the ship is gone */
        CHECK(!campaign_object_alive(route_campaign, (uint32_t)now->name, 0));         /* and the object with it */
    }
    if (flag_start) CHECK(now->start_err < 1.0f);                                      /* the first recording starts at the flag the script teleported the ship to */
    CHECK(now->max_step < 2.0f && now->max_offset < VEHICLE_PATH_SNAP);                /* no jump along a path, and a recording starts where the one before ended */
    printf(", start %.3f wu from the flag, max step %.3f wu/tick, next-start offset %.3f wu\n", now->start_err, now->max_step, now->max_offset);
}

static void reset_ship_stats(int name) {
    ships[name].start_err = ships[name].max_step = ships[name].max_offset = 0.0f;
    ships[name].have_flag = 0;
}

static int fresh(campaign_t *c, const char *package) {
    campaign_free(c);
    memset(c, 0, sizeof(*c));
    memset(slot_spawn, 0, sizeof(slot_spawn));
    vehicles_init(&vs);
    last_bsp = -1;
    away();
    if (campaign_load(c, package) != 0) return 0;
    c->vehicle_query = query;
    route_campaign = c;
    campaign_start(c, 1);
    unsigned movies[3] = { 0 }, checkpoints = 0;
    simulate_frame(c, ppos, 0, movies, &checkpoints);
    return 1;
}

int main(int argc, char **argv) {
    if (argc < 4) { fprintf(stderr, "usage: b30_ship_route_test <b30.dccp> <vehicles.bin> <vehpaths.bin> name=index ...\n"); return 2; }
    for (int i = 4; i < argc && arg_count < MAX_NAMES; i++) {
        char *eq = strchr(argv[i], '=');
        if (!eq) continue;
        *eq = 0;
        snprintf(arg_names[arg_count].name, sizeof(arg_names[0].name), "%s", argv[i]);
        arg_names[arg_count++].index = atoi(eq + 1);
    }
    size_t vsize, psize;
    void *vblob = slurp(argv[2], &vsize), *pblob = slurp(argv[3], &psize);
    if (!vblob || !pblob || vehicles_load(&defs, vblob, vsize) != VEHICLE_LOAD_OK || vehicle_paths_load(&defs, pblob, psize) != VEHICLE_LOAD_OK) { fprintf(stderr, "cannot load the vehicle files\n"); return 2; }
    defs.seat_markers = markers;
    memset(markers, 0, sizeof(markers));
    const int p1 = name_index("insertion_pelican_1"), p2 = name_index("insertion_pelican_2"), hog = name_index("hog_pelican"), jeep = name_index("jeep");
    const int ext = name_index("extraction_pelican"), ext2 = name_index("extraction_pelican_2"), lid = name_index("lid_cship"), cship = name_index("shafta_cship");
    const int inv = name_index("shafta_inv_cship");
    CHECK(p1 >= 0 && p2 >= 0 && hog >= 0 && jeep >= 0 && ext >= 0 && ext2 >= 0 && lid >= 0 && cship >= 0 && inv >= 0);
    CHECK(defs.type_count == 7);
    CHECK(defs.types[T_WARTHOG].vehicle_type == 1 && defs.types[T_WARTHOG].seat_count == 3 && vehicle_type_simulated(&defs.types[T_WARTHOG]));
    CHECK(defs.types[T_PELICAN].vehicle_type == 3 && defs.types[T_PELICAN].seat_count == 12);
    CHECK(defs.types[T_DROPSHIP].vehicle_type == 3 && defs.types[T_DROPSHIP].seat_count == 14);
    CHECK(vehicle_type_kinematic(&defs, T_PELICAN) && vehicle_type_kinematic(&defs, T_DROPSHIP) && !vehicle_type_kinematic(&defs, T_WARTHOG));
    for (int t = 0; t < 7; t++)
        for (unsigned s = 0; s < defs.types[t].seat_count && s < VEHICLE_MAX_SEATS; s++) {
            vehicle_marker_t *m = &markers[t * VEHICLE_MAX_SEATS + s];
            m->ok = 1; m->pos[2] = -0.4f; m->r[0] = m->r[4] = m->r[8] = 1.0f;
        }
    {   /* the Pelican's cargo seat (the jeep rides in it) 1.2 wu under the model origin, as tests/pelican_route_test.c */
        const dcvh_type_t *pt = &defs.types[T_PELICAN];
        for (unsigned s = 0; s < pt->seat_count; s++)
            if (vehicle_seat_hash(&defs.seats[pt->first_seat + s]) == campaign_label_hash("cargo")) markers[T_PELICAN * VEHICLE_MAX_SEATS + s].pos[2] = -1.2f;
    }
    /* b30a is BSP 0 and b30b BSP 1. Every ship flies while b30a is loaded (the player crosses bsp1,0 on the shaft A walkway before obj_shafta_goal goes on, see below), so every ship placement
     * is in b30a only; the falling boxes are never created by a script and have no BSP at all (0xFFFF: no model loaded, never made) */
    for (unsigned pi = 0; pi < defs.placement_count; pi++) {
        const dcvh_placement_t *pl = &defs.placements[pi];
        const int n = pl->name_index;
        const int in1 = (pl->bsp_mask >> 1 & 1) != 0 && pl->bsp_mask != 0xFFFF, in0 = (pl->bsp_mask & 1) != 0 && pl->bsp_mask != 0xFFFF;
        if (n == ext || n == ext2 || n == inv || n == p1 || n == p2 || n == hog || n == lid || n == cship || n == jeep) CHECK(in0 && !in1);
        if (pl->type == T_BOX) CHECK(pl->bsp_mask == 0xFFFF && (pl->flags & DCVH_PLACEMENT_NOT_PLACED));
    }

    const char *package = argv[1];
    campaign_t c = { 0 };
    int result = campaign_load(&c, package);
    CHECK(result == 0);
    if (result != 0) { printf("b30 ship route: FAILED\n"); return 1; }
    c.vehicle_query = query;
    frame_hook = frame_hook_fn;
    event_hook = event_hook_fn;
    protect_spawn = riding_spawn;
    route_campaign = &c;
    campaign_start(&c, 1);
    unsigned movies[3] = { 0 }, checkpoints = 0;
    simulate_frame(&c, ppos, 0, movies, &checkpoints);

    /* ---- cutscene_insertion (automatic at the start): two Pelicans, each rec hover then rec delete; the player rides the first, the beach marines the two ---- */
    {
        for (unsigned f = 0; f < 12000 && !(ships[p1].gone && ships[p2].gone); f++) { ++sim_frames; simulate_frame(&c, ppos, 1.0f / 30.0f, movies, &checkpoints); }
        printf("cutscene_insertion: created %u+%u, teleports %u+%u, player entered %u left %u, camera_relative %u\n", ships[p1].created, ships[p2].created, ships[p1].teleports, ships[p2].teleports,
               player_enters, player_exits, camera_relative);
        const int rec1[] = { 15, 18 }, rec2[] = { 16, 17 }, mode[] = { 0, 1 };
        ship_t zero = { 0 };
        check_chain("  insertion_pelican_1 (flag 4)", &zero, &ships[p1], rec1, mode, 2, 1, 1);
        check_chain("  insertion_pelican_2 (flag 5)", &zero, &ships[p2], rec2, mode, 2, 1, 1);
        CHECK(ships[p1].created >= 1 && ships[p2].created >= 1 && ships[p1].teleports == 1 && ships[p2].teleports == 1);
        CHECK(player_enters == 1 && player_exits == 1 && player_vehicle_name == p1 && player_vehicle_slot() < 0);   /* he rode pelican 1 and got out before it left */
        CHECK(ships[p1].rec_riders[0] >= 1 && ships[p1].rec_riders[1] == 0 && ships[p2].rec_riders[1] == 0);        /* he was aboard when it flew in, nobody when it flew off */
        const unsigned loaded = ships[p1].loaded + ships[p2].loaded, left = ships[p1].unloads + ships[p2].unloads;
        printf("  marines: %u seated in pelican 1, %u in pelican 2; %u left their seats by vehicle_unload\n", ships[p1].loaded, ships[p2].loaded, left);
        CHECK(ships[p1].loaded >= 1 && ships[p2].loaded >= 1 && left == loaded);
        CHECK(ships[p1].unloads == ships[p1].loaded && ships[p2].unloads == ships[p2].loaded);   /* each ship gave back exactly the squad it carried */
        CHECK(camera_relative >= 1);                                                              /* camera_set_relative 13:17 @insertion_pelican_1 */
        CHECK(win_seen == 0);
    }

    /* ---- mission_beach_lz: hog_pelican brings the jeep (cargo seat), the jeep leaves it, the Pelican flies off; the marines go to the jeep's seats ---- */
    {
        const ship_t before = ships[hog];
        reset_ship_stats(hog);
        c.state.bsp = 0;
        away();
        const unsigned go_before = go_to_sent, cargo_before = cargo_loads, unload_before = cargo_unloads;
        wake(&c, "mission_beach_lz");
        run_until_deleted(&c, hog, 12000);
        const int rec[] = { 28, 29 }, mode[] = { 0, 1 };
        check_chain("mission_beach_lz hog_pelican (flag 23)", &before, &ships[hog], rec, mode, 2, 1, 1);
        printf("  jeep: created %u, cargo loads %u, cargo unloads %u (parent at unload %d); marines sent to the jeep %u\n", ships[jeep].created, cargo_loads - cargo_before,
               cargo_unloads - unload_before, jeep_parent_at_unload, go_to_sent - go_before);
        CHECK(ships[jeep].created >= 1 && cargo_loads - cargo_before == 1 && cargo_unloads - unload_before == 1 && jeep_parent_at_unload != 0);   /* it rode in the cargo seat to the unload */
        {   /* ai_go_to_vehicle 17:22 @jeep "gunner" and "passenger": the beach marines take the two seats (the host walkers are at their seats at once), the wait on ai_going_to_vehicle ends */
            frames(&c, 300);                                                                   /* the conversation and the order come after the Pelican left */
            const int jv = slot_of_name((uint32_t)jeep);
            if (getenv("B30_TRACE")) printf("  jeep slot %d, boarded %u, board_count %d\n", jv, boarded_total, jv >= 0 ? vehicle_board_count(&vs, jv) : -1);
            CHECK(go_to_sent - go_before == 2 && boarded_total >= 2 && jv >= 0 && vehicle_board_count(&vs, jv) == 0);
            int seated = 0;
            if (jv >= 0) for (int s = 0; s < VEHICLE_MAX_SEATS; s++) seated += vs.v[jv].rider[s] == 2;
            CHECK(seated == 2);
            printf("  marines on the jeep: %d seated (gunner + passenger)\n", seated);
        }
        CHECK(ships[hog].rec_riders[before.rec_n] == 1 && ships[hog].rec_riders[before.rec_n + 1] == 0);                                    /* the jeep is the cargo of the first flight, gone for the second */
        const unsigned t = a30_track(&c, "mission_beach_lz");
        CHECK(t != CAMPAIGN_NONE && c.instructions[c.state.pc[t]].op != CAMP_OP_END);   /* the script ends waiting for $global_shafta_switched, which only obj_shafta_goal sets */
        CHECK(c.state.status == CAMP_PLAYING);
    }

    /* ---- obj_shafta_goal: switch_bsp 1, the player climbs out into b30a, the extraction Pelican hovers until the player takes p-riderlf, the cutscene flies it and the second Pelican, game_won ---- */
    {
        const ship_t before = ships[ext], before2 = ships[ext2];
        reset_ship_stats(ext); reset_ship_stats(ext2);
        c.state.bsp = 0;
        c.group_value[0] = 1.0f;                                                                   /* device_group_get 16:0 = 1: the shaft A control is operated */
        wake(&c, "obj_shafta_goal");
        away();
        frames(&c, 30);
        CHECK(c.state.bsp == 1);                                                                    /* switch_bsp 1 ran: the player is in the control room, in b30b */
        { float tmp[3]; CHECK(named_volume(&c, "bsp1,0", tmp) && named_volume(&c, "shaftA_entrance", tmp)); }
        /* players.c :5072-5114: the player climbs out of shaft A along the walkway, stands in the bsp1,0 switch volume (source BSP 1, destination BSP 0) and b30a is loaded; only then can he reach
         * vol:shaftA_entrance (b30b has no floor past y -18 there), which obj_shafta_goal waits for before it creates the extraction Pelican and wakes flavor_shafta_inv_cship */
        CHECK(at_volume(&c, "bsp1,0"));
        frames(&c, 2);
        CHECK(c.state.bsp == 0);
        CHECK(at_volume(&c, "shaftA_entrance"));                                                    /* the player stays at the shaft A entrance: cutscene_map, the conversation and the waits for it pass */
        /* the script creates the extraction Pelican, teleports it to flag 10, plays rec 19 and waits for a seat */
        const unsigned t = a30_track(&c, "obj_shafta_goal");
        int hovering = 0;
        for (unsigned f = 0; f < 9000 && !hovering; f += 15) {
            if (c.state.bsp == 1) {                                                                 /* cutscene_map's own switch_bsp 1 (and its teleport to flag 34, in the control room): he climbs out again */
                away(); frames(&c, 1);                                                              /* leaving every switch volume clears the transition latch of the script's switch */
                at_volume(&c, "bsp1,0"); frames(&c, 2);
            }
            at_volume(&c, "shaftA_entrance");                                                       /* cutscene_map teleports him to flag 34 at its end: he walks back to the entrance */
            frames(&c, 15);
            const int pel = slot_of_name((uint32_t)ext);
            hovering = pel >= 0 && instruction_waits_on(&c, t, CAMP_P_VEH_SEAT_TEST) && (vs.v[pel].flags & VEH_F_HOVER) && vs.v[pel].enterable;
        }
        if (!hovering) { fprintf(stderr, "player %.2f %.2f %.2f in shaftA_entrance %d\n", ppos[0], ppos[1], ppos[2], campaign_contains(&c.volumes[9], ppos)); }
        if (!hovering) { fprintf(stderr, "obj_shafta_goal stuck: track %u pc %u status %d bsp %u\n", t, c.state.pc[t] - c.tracks[t].start, (int)c.state.status, (unsigned)c.state.bsp); dump_blocked(&c); }
        CHECK(hovering);                                                                            /* rec 19 played (recording_time gated the script), the Pelican is open and the script waits for a seat */
        const int pel = slot_of_name((uint32_t)ext);
        printf("obj_shafta_goal: extraction Pelican %s, win %d, recordings so far %u\n", hovering ? "hovers and waits for the player" : "NOT READY", win_seen, ships[ext].rec_n - before.rec_n);
        CHECK(ships[ext].rec_n - before.rec_n == 1 && ships[ext].rec_index[before.rec_n] == 19 && ships[ext].rec_mode[before.rec_n] == 0);
        frames(&c, 120);
        CHECK(c.state.status == CAMP_PLAYING && win_seen == 0 && instruction_waits_on(&c, t, CAMP_P_VEH_SEAT_TEST));   /* nobody boarded: it holds (the old skip took the player as seated) */
        int lf = -1;
        if (pel >= 0) {
            const dcvh_type_t *ty = &defs.types[T_PELICAN];
            for (unsigned s = 0; s < ty->seat_count; s++) if (vehicle_seat_hash(&defs.seats[ty->first_seat + s]) == campaign_label_hash("p-riderlf")) lf = (int)s;
            CHECK(lf >= 0 && vehicle_test_seat_list_players(&defs, &vs.v[pel], campaign_label_hash("p-riderlf")) == 0);
            CHECK(vehicle_enter(&vs, &defs, pel, lf, 0));                                           /* the player walks up and takes p-riderlf */
        }
        for (unsigned f = 0; f < 6000 && !win_seen; f += 30) frames(&c, 30);
        const int rec[] = { 19, 20 }, mode[] = { 0, 0 }, rec2[] = { 22 }, mode2[] = { 0 };
        check_chain("  extraction_pelican (flag 10)", &before, &ships[ext], rec, mode, 2, 0, 1);
        check_chain("  extraction_pelican_2 (flag 21)", &before2, &ships[ext2], rec2, mode2, 1, 0, 1);
        CHECK(win_seen);                                                                            /* game_won */
        CHECK(ships[ext].rec_riders[before.rec_n + 1] >= 1);                                       /* the player was aboard when the Pelican took off */
        CHECK(camera_relative >= 2);                                                                /* camera_set_relative @extraction_pelican: 13:19 at once, 13:20 over 240 ticks (jumps, see CAMERA_RELATIVE_JUMP) */
        printf("  game_won %d after the cutscene; player seat %d; camera_set_relative events %u\n", win_seen, pel >= 0 ? vehicle_player_seat(&vs.v[pel]) : -9, camera_relative);
    }

    /* ---- the flavor ships, each from a fresh campaign (a finished track does not run again) ---- */
    struct { const char *script; const char *ship; int bsp; const char *volume; int rec; const char *label; } flavors[] = {
        { "flavor_lid_cship", "lid_cship", 0, "valley_mouth", 9, "flavor_lid_cship (flag 2)" },
        { "flavor_shafta_inv_cship", "shafta_inv_cship", 0, "shaftA_entrance", 33, "flavor_shafta_inv_cship (flag 22)" },   /* woken once the player is at shaftA_entrance: b30a is loaded */
        { "flavor_shafta_entrance_cship", "shafta_cship", 0, "beach_5", 27, "flavor_shafta_entrance_cship beach_5 (flag 24)" },
        { "flavor_shafta_entrance_cship", "shafta_cship", 0, "beach_3", 26, "flavor_shafta_entrance_cship beach_3 (flag 24)" },
    };
    for (unsigned k = 0; k < sizeof(flavors) / sizeof(flavors[0]); k++) {
        const int name = name_index(flavors[k].ship);
        CHECK(name >= 0);
        CHECK(fresh(&c, package));
        const ship_t before = ships[name];
        reset_ship_stats(name);
        c.state.bsp = (uint32_t)flavors[k].bsp;
        wake(&c, flavors[k].script);
        away();
        frames(&c, 90);
        const int vi = slot_of_name((uint32_t)name);
        CHECK(vi >= 0 && (vs.v[vi].flags & VEH_F_HOVER) && vs.v[vi].path_state == VEH_PATH_NONE);   /* created, teleported to its flag and held: nothing flies before the player is at the volume */
        CHECK(ships[name].rec_n == before.rec_n);
        CHECK(at_volume(&c, flavors[k].volume));
        run_until_deleted(&c, name, 6000);
        const int rec[] = { flavors[k].rec }, mode[] = { 1 };
        check_chain(flavors[k].label, &before, &ships[name], rec, mode, 1, 1, 1);
        CHECK(ships[name].door_calls >= 1);                                                         /* unit_close @ship after the flight: the door clip is requested */
    }

    CHECK(stray_riders == 0 && bad_poses == 0);
    printf("route: %lu load_squad, %lu unload, %lu recording, %lu teleport, %lu go_to, %lu cargo, %lu enter, %lu exit events\n", events_seen[CAMP_VEH_LOAD_SQUAD], events_seen[CAMP_VEH_UNLOAD],
           events_seen[CAMP_VEH_RECORDING], events_seen[CAMP_VEH_TELEPORT], events_seen[CAMP_VEH_GO_TO], events_seen[CAMP_VEH_CARGO], events_seen[CAMP_VEH_ENTER], events_seen[CAMP_VEH_EXIT]);
    campaign_free(&c);
    printf("b30 ship route: %s\n", failed ? "FAILED" : "passed");
    return failed ? 1 : 0;
}
