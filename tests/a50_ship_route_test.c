/* Host test, work item J2b: the a50 package driven through its scripted ships and gun turrets with the REAL vehicle table (src/vehicle.c over the built assets_build/a50/vehicles.bin +
 * vehpaths.bin) standing in for the level's.
 *   a50_ship_route_test <a50.dccp> <vehicles.bin> <vehpaths.bin> name=index ...
 * The trailing arguments give the scenario object name indices the test needs (the Python wrapper reads them from campaign/inventory.json): insertion_pelican, c_dropship_a,
 * hangar_dropship_a, hangar_dropship_b, hangar_first_floor_entr and the turrets area3_turret_b, area2_turret_a.
 * It includes tests/campaign_test.c (its host driver, simulate_frame) the way tests/dropship_route_test.c does and adds the two hooks that file has: a frame hook that ticks the vehicles
 * by the game time the frame spans, and an event hook that applies CAMP_OBJECT / CAMP_VEHICLE the way src/level.c does after the ack (the level glue is tests/test_dropship_glue.py's;
 * this file tests what the COMPILED a50 SCRIPTS do with it).
 * Proves, per ship chain of recorded_paths.A50_PLANE_CHAINS (insertion_pelican x 7 scripts, c_dropship_a x 2, hangar_dropship_b x 1): the scripts play exactly the two baked recordings in
 * order (every one has a path), the ship stands at its flag when the first one starts, the path is continuous (no jump), the last recording ends with the ship deleted and the object
 * gone, and nobody is left aboard when it flies off. And for the gun turret (vehicle_type 6, work item J2b): it settles on the floor under its placement, it is not enterable by the
 * player, ai_go_to_vehicle "gunner" sends exactly one unit to its one driver-and-gunner seat, the unit sits in it, a second order finds no free seat.
 * Environment: A50_TRACE=1 prints every vehicle event of the scripts, every load / unload result and every drop in a ship's rider count. */
#include <stdarg.h>
#define main campaign_test_main
#include "campaign_test.c"
#undef main
#include "../src/vehicle.c"

#define A50_DROPSHIP 0
#define A50_TURRET 1
#define A50_PELICAN 2
#define MAX_NAMES 16

static vehicle_defs_t defs;
static vehicles_t vs;
static vehicle_marker_t markers[8 * VEHICLE_MAX_SEATS];
static unsigned long vticks;
static float vacc;
static int last_bsp = -1;
static float far_away[3] = { 10000, 10000, 10000 };
static campaign_t *route_campaign;
static struct { char name[40]; int index; } arg_names[MAX_NAMES];
static int arg_count;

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
    int name;                               /* scenario object name index */
    unsigned created, teleports, recordings, gone, loads, loaded, unloads, exited, door_calls;   /* loaded: units seated by load events; unloads + exited: units that left their seat by a script */
    unsigned long first_rec, gone_tick;
    int rec_index[32], rec_ticks[32], rec_mode[32], rec_n;
    float flag[3], start_err, max_step;
    int have_flag, start_checked, riders_at_last, riders_at_flight, fresh;   /* fresh: a teleport or a play moved the ship between ticks: the next step is not a jump */
    unsigned seated_max;
} ship_t;
static ship_t ships[CAMPAIGN_MAX_OBJECTS];
static int stray_riders, bad_poses;
static unsigned boarded_total, turret_sent, exits;
static unsigned long events_seen[32];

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

/* a flat floor under every turret: a vertical ray hits the plane `floor_z`; a test that wants the turret to settle sets it */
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

static void reconcile(campaign_t *c) {
    if ((int)c->state.bsp != last_bsp) { vehicles_init(&vs); last_bsp = (int)c->state.bsp; }   /* a BSP load empties the table */
    for (int g; (g = vehicle_pop_gone(&vs)) >= 0;) {
        const int name = defs.placements[g].name_index;
        campaign_object_end(c, (uint32_t)name);
        if (name >= 0 && name < CAMPAIGN_MAX_OBJECTS) { ships[name].gone++; ships[name].gone_tick = vticks; }
    }
    for (unsigned pi = 0; pi < defs.placement_count; pi++) {
        const dcvh_placement_t *pl = &defs.placements[pi];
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
    return vehicle_board_find(&vs, id) >= 0;   /* a unit walking to a turret seat is kept alive too (the backend kills the covenant) */
}

/* vehicle_board_step's world: the unit is at its seat as soon as it is ordered (the walk itself is src/ai.c's, tested in tests/ai_test.c) */
static const float *board_seat_pos(unsigned spawn, float out[3]) {
    int r = vehicle_board_find(&vs, spawn);
    if (r < 0) return NULL;
    seat_world(&defs, &vs.v[vs.board[r].vehicle], vs.board[r].seat, out);
    return out;
}
static int board_actor(void *user, unsigned spawn, float pos[3]) {
    (void)user;
    return board_seat_pos(spawn, pos) ? 1 : -1;
}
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
        else if (prev_serial[i] == v->serial && v->path_state == VEH_PATH_PLAY && !(v->flags & VEH_F_HOVER)) {
            float d[3] = { v->com[0] - prev[i][0], v->com[1] - prev[i][1], v->com[2] - prev[i][2] };
            float step = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
            if (step > ships[name].max_step) ships[name].max_step = step;
            if (step > 2.0f) printf("  jump of %.2f wu at tick %lu: object %d path row %d tick %d of %d; from %.2f %.2f %.2f to %.2f %.2f %.2f off %.2f %.2f %.2f\n", step, vticks, name, (int)v->path_index - 1, (int)v->path_tick, v->path_index ? (int)vehicle_path_ticks(&defs, v->path_index - 1) : 0,
                                                   prev[i][0], prev[i][1], prev[i][2], v->com[0], v->com[1], v->com[2], v->path_off[0], v->path_off[1], v->path_off[2]);
        }
        memcpy(prev[i], v->com, 12); prev_serial[i] = v->serial;
        unsigned riders = (unsigned)vehicle_rider_count(v);
        if (riders > ships[name].seated_max) ships[name].seated_max = riders;
    }
}

static void frame_hook_fn(campaign_t *c, float dt) {
    route_campaign = c;
    reconcile(c);
    vacc += dt * 30.0f;
    while (vacc >= 1.0f) {
        vehicles_update(&vs, &defs, &floor_world, NULL, NULL);
        vehicle_board_step(&vs, &defs, &board_ops, c);
        ++vticks;
        vacc -= 1.0f;
        vehicle_ride_bind(&vs, ride_slot, c);
        track_motion();
    }
    reconcile(c);
    if (getenv("A50_TRACE")) {
        static int last_riders[VEHICLE_MAX];
        for (int i = 0; i < VEHICLE_MAX; i++) {
            const int n = vs.v[i].created ? vehicle_rider_count(&vs.v[i]) : 0;
            if (n < last_riders[i]) printf("      t%lu riders of slot %d (object %d) %d -> %d; alive:", vticks, i, name_of_slot(i), last_riders[i], n);
            if (n < last_riders[i]) { for (uint32_t k = 0; k < c->spawn_count; k++) if (campaign_spawn_placed(c, k) && !campaign_spawn_alive(c, k)) printf(" %u", (unsigned)k); printf(" dead\n"); }
            last_riders[i] = n;
        }
    }
    for (int i = 0; i < VEHICLE_MAX; i++) {   /* a seated unit that is not a ship passenger of a known ship: nobody rides what the test does not know */
        if (!vs.v[i].created) continue;
        const int name = name_of_slot(i);
        for (int s = 0; s < VEHICLE_MAX_SEATS; s++) if (vs.v[i].rider[s] == 2 && (name < 0 || name >= CAMPAIGN_MAX_OBJECTS)) ++stray_riders;
    }
}

static void event_hook_fn(campaign_t *c, const campaign_event_t *e) {
    route_campaign = c;
    if (e->type == CAMP_OBJECT) reconcile(c);
    if (e->type != CAMP_VEHICLE) return;
    reconcile(c);
    const unsigned op = e->aux & 255u, name = e->aux >> 8;
    if (op < 32) ++events_seen[op];
    if (getenv("A50_TRACE")) printf("    t%lu event op %u object %u arg %u value %g\n", vticks, op, name, (unsigned)e->arg, (double)e->value);
    int vi = name == CAMP_VEH_ANY ? -1 : slot_of_name(name);
    if (getenv("A50_TRACE") && vi < 0) printf("      (no vehicle for object %u: alive %d)\n", name, name < CAMPAIGN_MAX_OBJECTS ? campaign_object_alive(c, name, 0) : -1);
    ship_t *sh = name < CAMPAIGN_MAX_OBJECTS ? &ships[name] : NULL;
    if (op == CAMP_VEH_ENTERABLE) vehicle_set_enterable(&vs, vi, e->arg != 0);
    else if (op == CAMP_VEH_DOOR) { vehicle_door(&vs, vi, e->arg != 0); if (sh) ++sh->door_calls; }
    else if (op == CAMP_VEH_COLLIDEABLE) vehicle_set_collideable(&vs, vi, e->arg != 0);
    else if (op == CAMP_VEH_TELEPORT) {
        if (vi >= 0) {
            vehicle_teleport(&vs, vi, c->points[e->arg].pos, c->points[e->arg].yaw, c->points[e->arg].pitch);
            if (sh) sh->fresh = 1;
            if (sh) { ++sh->teleports; memcpy(sh->flag, c->points[e->arg].pos, 12); sh->have_flag = 1; sh->start_checked = 0; }
        }
    } else if (op == CAMP_VEH_HOVER) vehicle_set_hover(&vs, vi, e->arg != 0);
    else if (op == CAMP_VEH_RECORDING) {
        int ticks = vi >= 0 ? vehicle_record_play(&vs, &defs, vi, (int)e->arg, (int)((uint32_t)e->value & 3u))   /* value = mode + 4 x head start (campaign.c) */ : 0;
        if (sh) sh->fresh = 1;
        CHECK(vi < 0 || ticks > 0);                                                    /* every recording the scripts play has a baked path */
        if (vi >= 0 && sh) {
            if (sh->rec_n < 32) { sh->rec_index[sh->rec_n] = (int)e->arg; sh->rec_ticks[sh->rec_n] = ticks; sh->rec_mode[sh->rec_n] = (int)e->value; sh->rec_n++; }
            if (!sh->first_rec) sh->first_rec = vticks;
            ++sh->recordings;
            sh->riders_at_flight = vehicle_rider_count(&vs.v[vi]);                     /* the ship flies off: nobody may still be aboard */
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
        if (getenv("A50_TRACE")) printf("      load: %d of %d seated (mask %u)\n", loaded, n, (unsigned)e->value);
        if (sh) { ++sh->loads; sh->loaded += (unsigned)loaded; }
    } else if (op == CAMP_VEH_UNLOAD) {
        vehicle_unloaded_t out[VEHICLE_MAX_SEATS];
        if (vi < 0) return;
        int n = vehicle_ride_unload(&vs, vi, (unsigned)e->value, out, VEHICLE_MAX_SEATS);
        if (sh) sh->unloads += (unsigned)n;
        if (getenv("A50_TRACE")) {
            printf("      unload: %d (mask %u), riders now %d:", n, (unsigned)e->value, vehicle_rider_count(&vs.v[vi]));
            for (int s = 0; s < VEHICLE_MAX_SEATS; s++) if (vs.v[vi].rider[s]) printf(" seat%d=%d/spawn%d", s, vs.v[vi].rider[s], (int)vs.v[vi].rider_spawn[s] - 1);
            printf("\n");
        }
    } else if (op == CAMP_VEH_EXIT && e->arg != CAMP_VEH_UNIT_PLAYER && e->arg != CAMP_VEH_UNIT_SELF) {   /* unit_exit_vehicle of an AI unit: the first living unit of the reference leaves its seat */
        for (uint32_t i = 0; i < c->spawn_count; i++) {
            if (!campaign_spawn_matches(&c->spawns[i], e->arg) || !campaign_spawn_alive(c, i)) continue;
            for (int k = 0; k < VEHICLE_MAX; k++)
                for (int s = 0; s < VEHICLE_MAX_SEATS; s++)
                    if (vs.v[k].created && vs.v[k].rider[s] == 2 && vs.v[k].rider_spawn[s] == i + 1u) { vehicle_exit_actor(&vs, k, s); ++exits; if (name_of_slot(k) >= 0 && name_of_slot(k) < CAMPAIGN_MAX_OBJECTS) ++ships[name_of_slot(k)].exited; }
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
        int sent = vehicle_board_order(&vs, &defs, vi, (unsigned)e->value & 0xffffu, cands, n, ((unsigned)e->value & 0x10000u) != 0);
        if (defs.placements[vs.v[vi].placement].type == A50_TURRET) turret_sent += (unsigned)sent;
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

static void frames(campaign_t *c, unsigned n, float pos[3]) {
    unsigned movies[3] = { 0 }, checkpoints = 0;
    for (unsigned f = 0; f < n; f++) { ++sim_frames; simulate_frame(c, pos, 1.0f / 30.0f, movies, &checkpoints); }
}

/* Wake a script (clear its dormant bit) and run it with the player away from every volume until `done()` or `limit` frames. */
static void wake(campaign_t *c, const char *script) {
    /* the other automatic scripts (encounter cleanups, migrations, the mission scripts) would kill or erase the squads this chain carries as soon as the player is far from them: they are put
     * to sleep, so that what is measured is the chain's own script (a script the chain wakes clears its own bit) */
    for (unsigned k = 0; k < c->track_count; k++) c->state.dormant[k >> 5] |= 1u << (k & 31);
    const unsigned t = a30_track(c, script);
    CHECK(t != CAMPAIGN_NONE);
    if (t != CAMPAIGN_NONE && (c->state.dormant[t >> 5] >> (t & 31) & 1u)) c->state.dormant[t >> 5] &= ~(1u << (t & 31));
}
static unsigned deleted_of(int name) { return name >= 0 ? ships[name].gone : 0; }
static void run_until_deleted(campaign_t *c, int name, unsigned limit) {
    const unsigned before = deleted_of(name);
    for (unsigned f = 0; f < limit && deleted_of(name) == before; f += 30) frames(c, 30, far_away);
    frames(c, 90, far_away);   /* the squad is released */
}

typedef struct { const char *script; const char *ship; int bsp; int hold, del; int carries; } chain_t;   /* carries: the script seats a squad that every seat must give back before the ship flies off */
static const chain_t chains[] = {
    { "pelican_area4_a", "insertion_pelican", 0, 10, 11, 1 }, { "pelican_area4_b", "insertion_pelican", 0, 12, 13, 1 },
    { "pelican_area5_a", "insertion_pelican", 0, 21, 3, 1 }, { "pelican_area5_b", "insertion_pelican", 0, 16, 17, 1 },
    { "pelican_hangar_a", "insertion_pelican", 2, 5, 6, 1 }, { "pelican_hangar_b", "insertion_pelican", 2, 8, 9, 1 },
    { "c_dropship_area4", "c_dropship_a", 0, 14, 15, 1 }, { "c_dropship_area5", "c_dropship_a", 0, 19, 20, 1 },
    { "hangar_dropship_b", "hangar_dropship_b", 2, -1, 7, 0 },
};

static void check_chain(const chain_t *ch, const ship_t *before, ship_t *now) {
    const int hold = ch->hold >= 0;
    const unsigned recs = now->rec_n - before->rec_n;
    printf("chain %-22s %-18s: %u recordings", ch->script, ch->ship, recs);
    CHECK(recs == (hold ? 2u : 1u));
    if (recs == (hold ? 2u : 1u)) {
        const int k = before->rec_n;
        if (hold) { CHECK(now->rec_index[k] == ch->hold && now->rec_mode[k] == 0); CHECK(now->rec_index[k + 1] == ch->del && now->rec_mode[k + 1] == 1); }
        else CHECK(now->rec_index[k] == ch->del && now->rec_mode[k] == 1);
        for (unsigned j = 0; j < recs; j++) { CHECK(now->rec_ticks[k + j] > 30); printf(" %d:%d ticks", now->rec_index[k + j], now->rec_ticks[k + j]); }
    }
    CHECK(now->gone == before->gone + 1);                                              /* recording_play_and_delete ended: the ship is gone */
    CHECK(!campaign_object_alive(route_campaign, (uint32_t)now->name, 0));            /* and the object with it */
    CHECK(now->riders_at_flight == 0);                                                 /* nobody is left aboard when it flies off */
    const unsigned loaded = now->loaded - before->loaded, left = (now->unloads - before->unloads) + (now->exited - before->exited);
    if (ch->carries) { CHECK(loaded >= 1); CHECK(left == loaded); }                    /* a squad rode, and every unit of it left its seat (vehicle_unload, or unit_exit_vehicle of the named marines) */
    else CHECK(loaded == 0);
    printf(", start %.2f wu from the flag, max step %.3f wu/tick, %u seated, %u left\n", now->start_err, now->max_step, loaded, left);
}

int main(int argc, char **argv) {
    if (argc < 4) { fprintf(stderr, "usage: a50_ship_route_test <a50.dccp> <vehicles.bin> <vehpaths.bin> name=index ...\n"); return 2; }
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
    const int pelican = name_index("insertion_pelican"), cdrop = name_index("c_dropship_a"), hdrop_a = name_index("hangar_dropship_a"), hdrop_b = name_index("hangar_dropship_b");
    const int turret_b = name_index("area3_turret_b"), turret_a = name_index("area2_turret_a");
    CHECK(pelican >= 0 && cdrop >= 0 && hdrop_a >= 0 && hdrop_b >= 0 && turret_b >= 0 && turret_a >= 0);
    /* the palette: c_dropship 0, gun turret 1, pelican 2 (vehicles.json); the seat markers the walkers aim at stand 0.4 wu under the model origin (the real ones are the model's, level.c) */
    CHECK(defs.type_count >= 3);
    CHECK(defs.types[A50_DROPSHIP].vehicle_type == 3 && defs.types[A50_DROPSHIP].seat_count == 14);
    CHECK(defs.types[A50_TURRET].vehicle_type == DCVH_VEHICLE_TURRET && defs.types[A50_TURRET].seat_count == 1);
    CHECK(defs.types[A50_PELICAN].vehicle_type == 3 && defs.types[A50_PELICAN].seat_count == 12);
    CHECK(vehicle_type_fixed(&defs.types[A50_TURRET]) && !vehicle_type_fixed(&defs.types[A50_PELICAN]) && !vehicle_type_simulated(&defs.types[A50_TURRET]));
    for (int t = 0; t < 3; t++)
        for (unsigned s = 0; s < defs.types[t].seat_count; s++) {
            vehicle_marker_t *m = &markers[t * VEHICLE_MAX_SEATS + s];
            m->ok = 1; m->pos[2] = t == A50_TURRET ? 0.5f : -0.4f; m->r[0] = m->r[4] = m->r[8] = 1.0f;
        }
    CHECK(vehicle_type_kinematic(&defs, A50_PELICAN) && vehicle_type_kinematic(&defs, A50_DROPSHIP));
    CHECK(!vehicle_type_kinematic(&defs, A50_TURRET));

    /* ---- the gun turret on its own: settle, no player seat, one gunner seat ---- */
    {
        int placement = -1;
        for (unsigned pi = 0; pi < defs.placement_count; pi++) if (defs.placements[pi].name_index == turret_a) placement = (int)pi;
        CHECK(placement >= 0 && defs.placements[placement].type == A50_TURRET);
        vehicles_t solo;
        vehicles_init(&solo);
        const dcvh_placement_t *pl = &defs.placements[placement];
        floor_z = pl->pos[2] - 1.0f;                                                   /* the floor is a metre under the placement: the turret must come down onto it */
        int vi = vehicle_create(&solo, &defs, &floor_world, placement, NULL, NULL, 0);
        CHECK(vi >= 0);
        if (vi >= 0) {
            const vehicle_t *v = &solo.v[vi];
            const dcvh_type_t *t = &defs.types[A50_TURRET];
            const dcvh_physics_t *ph = &defs.physics[A50_TURRET];
            float low = 1.0e9f;                                                        /* the lowest mass point bottom in the settled frame (vehicle.c drop_to_ground) */
            shz_mat3x3_t F = frame_of(vget(v->forward), vget(v->up));
            int lowest = 0;
            float bottom[VEHICLE_MAX_POINTS];
            for (unsigned i = 0; i < t->point_count; i++) {
                shz_vec3_t r = shz_mat3x3_transform_vec3(&F, shz_vec3_sub(vget(defs.points[t->first_point + i].position), vget(ph->com)));
                bottom[i] = r.z - defs.points[t->first_point + i].radius;
                if (bottom[i] < low) low = bottom[i];
            }
            for (unsigned i = 0; i < t->point_count; i++) lowest += bottom[i] < low + 0.02f;
            const float want = floor_z - low - ph->ground_depth / (float)(lowest > 0 ? lowest : 1);
            CHECK(fabsf(v->com[2] - want) < 0.001f);                                   /* it rests on its mass points, as physics_update settles it */
            CHECK(v->com[2] < pl->pos[2]);                                             /* and it came down, not up */
            CHECK(v->at_rest && v->enterable && v->driver < 0 && v->gunner < 0);   /* units.c :2984 unit_can_enter_seat has no unarmed-turret rule: a free turret seat is the player's (2026-10-30; it used to be refused here) */
            const float where = v->com[2];
            for (int k = 0; k < 90; k++) vehicles_update(&solo, &defs, &floor_world, NULL, NULL);
            CHECK(solo.v[vi].com[2] == where && solo.v[vi].com[0] == pl->pos[0]);      /* fixed: ticks do not move it */
            /* the player: the free turret seat in reach IS offered (unit_find_nearby_seat, units.c :2984 unit_can_enter_seat: nothing refuses an unarmed turret) */
            vehicle_set_enterable(&solo, vi, 1);
            float centre[3] = { v->com[0], v->com[1], v->com[2] }, ent[3], spos[3];
            int seat = -1;
            CHECK(vehicle_find_seat(&defs, v, markers + A50_TURRET * VEHICLE_MAX_SEATS, centre, &seat, NULL) != VEHICLE_SEAT_NONE && seat >= 0);
            (void)ent; (void)spos;
            /* ai_go_to_vehicle "gunner" (mask 1): the nearest of three units takes the seat, the others find none; the unit sits in it with the driver and gunner slots held */
            vehicle_board_cand_t cands[3] = { { 7, 9.0f }, { 3, 4.0f }, { 5, 25.0f } };
            CHECK(vehicle_board_order(&solo, &defs, vi, 1u, cands, 3, 0) == 1);
            CHECK(vehicle_board_count(&solo, vi) == 1 && vehicle_board_find(&solo, 3) >= 0 && vehicle_board_find(&solo, 7) < 0);
            CHECK(vehicle_board_order(&solo, &defs, vi, 1u, cands, 3, 1) == 0);        /* the seat is walked to: a second order finds none */
            vs = solo;
            vehicle_board_step(&vs, &defs, &board_ops, NULL);
            CHECK(vs.v[vi].rider[0] == 2 && vs.v[vi].rider_spawn[0] == 4 && vs.v[vi].driver >= 0 && vs.v[vi].gunner >= 0);
            CHECK(vehicle_board_count(&vs, vi) == 0 && vehicle_rider_count(&vs.v[vi]) == 1);
            CHECK(vehicle_board_order(&vs, &defs, vi, 1u, cands, 3, 0) == 0);          /* the seat is held: nobody else can board it */
            CHECK(vehicle_ride_load(&vs, &defs, vi, 1u, (const uint16_t[]){ 9 }, 1) == 0);   /* a dropship-style load does not take a driver / gunner seat either */
            vehicle_exit_actor(&vs, vi, 0);                                            /* the gunner dies / is erased: the seat is free again */
            CHECK(vs.v[vi].rider[0] == 0 && vs.v[vi].driver < 0 && vs.v[vi].gunner < 0);
        }
        {   /* the table-size rule: a turret exists within 80 wu of the player, goes beyond 110 (hysteresis between), every other type always */
            vehicles_t f;
            vehicles_init(&f);
            CHECK(vehicle_fixed_wanted(&f, &defs, pl, 0) && vehicle_fixed_wanted(&f, &defs, pl, 1));          /* no focus yet: wanted */
            f.has_focus = 1;
            f.focus[0] = pl->pos[0] + 79.0f; f.focus[1] = pl->pos[1]; f.focus[2] = pl->pos[2];
            CHECK(vehicle_fixed_wanted(&f, &defs, pl, 0) && vehicle_fixed_wanted(&f, &defs, pl, 1));
            f.focus[0] = pl->pos[0] + 95.0f;
            CHECK(!vehicle_fixed_wanted(&f, &defs, pl, 0) && vehicle_fixed_wanted(&f, &defs, pl, 1));          /* not created yet / kept while it exists */
            f.focus[0] = pl->pos[0] + 115.0f;
            CHECK(!vehicle_fixed_wanted(&f, &defs, pl, 0) && !vehicle_fixed_wanted(&f, &defs, pl, 1));
            for (unsigned pi = 0; pi < defs.placement_count; pi++)
                if (defs.placements[pi].type != A50_TURRET) CHECK(vehicle_fixed_wanted(&f, &defs, &defs.placements[pi], 0));   /* ships do not depend on the distance */
        }
        floor_z = -1.0e9f;
        vehicles_init(&vs);
        last_bsp = -1;
        memset(slot_spawn, 0, sizeof(slot_spawn));
    }

    campaign_t c = { 0 };
    int result = campaign_load(&c, argv[1]);
    CHECK(result == 0);
    if (result == 0) {
        c.vehicle_query = query;
        frame_hook = frame_hook_fn;
        event_hook = event_hook_fn;
        protect_spawn = riding_spawn;
        route_campaign = &c;
        campaign_start(&c, 2);
        unsigned movies[3] = { 0 }, checkpoints = 0;
        float pos[3] = { 0, 0, 0 };
        simulate_frame(&c, pos, 0, movies, &checkpoints);

        /* ---- the opening: cutscene_insertion flies the Pelican once (recording 0, then 1 and the delete) ---- */
        {
            const campaign_point_t *start = campaign_start_point(&c, 0);
            CHECK(start != NULL);
            if (start) memcpy(pos, start->pos, 12);
            for (unsigned f = 0; f < 9000 && !ships[pelican].gone; f++) { ++sim_frames; simulate_frame(&c, pos, 1.0f / 30.0f, movies, &checkpoints); }
            ship_t *p = &ships[pelican];
            printf("cutscene_insertion: ship created %u, teleports %u, recordings %u, gone %u, max step %.3f\n", p->created, p->teleports, p->recordings, p->gone, p->max_step);
            CHECK(p->created >= 1 && p->teleports >= 1 && p->gone >= 1);
            CHECK(p->rec_n >= 2 && p->rec_index[0] == 0 && p->rec_mode[0] == 0 && p->rec_index[1] == 1 && p->rec_mode[1] == 1);
            CHECK(p->start_err < 3.0f);
        }

        /* ---- the wave ships ---- */
        for (unsigned k = 0; k < sizeof(chains) / sizeof(chains[0]); k++) {
            const chain_t *ch = &chains[k];
            const int name = name_index(ch->ship);
            ship_t before = ships[name];
            c.state.bsp = (uint32_t)ch->bsp;
            ships[name].start_err = ships[name].max_step = 0.0f;
            ships[name].have_flag = 0;
            ships[name].riders_at_flight = -1;
            if (!strcmp(ch->ship, "hangar_dropship_b")) {   /* the script waits for the hangar's first floor entrance to open (device_get_position > 0): the backend opens it */
                const int door = name_index("hangar_first_floor_entr");
                CHECK(door >= 0);
                if (door >= 0) c.state.door_position[door] = 1;
            }
            wake(&c, ch->script);
            run_until_deleted(&c, name, 9000);
            check_chain(ch, &before, &ships[name]);
        }

        /* the second hangar dropship only hovers (ini_hover_hangar_dropships): created, held, no recording */
        {
            c.state.bsp = 2;
            wake(&c, "ini_hover_hangar_dropships");
            frames(&c, 120, far_away);
            const int vi = slot_of_name((uint32_t)hdrop_a);
            CHECK(vi >= 0);
            if (vi >= 0) CHECK((vs.v[vi].flags & VEH_F_HOVER) && vs.v[vi].path_state == VEH_PATH_NONE && ships[hdrop_a].recordings == 0);
            printf("hangar_dropship_a: created %u, hovering, %u recordings\n", ships[hdrop_a].created, ships[hdrop_a].recordings);
        }

        /* ---- a turret squad: ini_area3_turrets_leg places 17:19, creates area3_turret_b and sends the squad to "gunner" ---- */
        {
            c.state.bsp = 0;
            const unsigned sent_before = turret_sent, boarded_before = boarded_total;
            wake(&c, "ini_area3_turrets_leg");
            frames(&c, 90, far_away);
            const int vi = slot_of_name((uint32_t)turret_b);
            CHECK(vi >= 0 && ships[turret_b].created >= 1);
            if (vi >= 0) {
                const vehicle_t *v = &vs.v[vi];
                CHECK(v->enterable);   /* free for the player until the squad boards it */
                printf("area3_turret_b: sent %u, boarded %u, rider kind %d, gunner slot %d\n", turret_sent - sent_before, boarded_total - boarded_before, v->rider[0], (int)v->gunner);
                CHECK(turret_sent - sent_before == 1 && boarded_total - boarded_before == 1);   /* one seat: one unit */
                CHECK(v->rider[0] == 2 && v->gunner >= 0 && v->driver >= 0);
            }
        }
        CHECK(events_seen[CAMP_VEH_GO_TO] >= 1);
        CHECK(stray_riders == 0 && bad_poses == 0);
        printf("route: %lu go_to, %lu load_squad, %lu unload, %lu recording, %lu teleport events\n", events_seen[CAMP_VEH_GO_TO], events_seen[CAMP_VEH_LOAD_SQUAD], events_seen[CAMP_VEH_UNLOAD],
               events_seen[CAMP_VEH_RECORDING], events_seen[CAMP_VEH_TELEPORT]);
        campaign_free(&c);
    }
    printf("a50 ship route: %s\n", failed ? "FAILED" : "passed");
    return failed ? 1 : 0;
}
