/* Host test, vehicles spec P-C3: the a30 campaign package driven through its dropship waves with the REAL vehicle table (src/vehicle.c over the built
 * assets_build/a30/vehicles.bin + vehpaths.bin) standing in for the level's.
 *   dropship_route_test <a30.dccp> <vehicles.bin> <vehpaths.bin>
 * It includes tests/campaign_test.c (its host driver, simulate_frame, the a30 route) and adds the two hooks that file has: a frame hook that ticks the vehicles by the game
 * time the frame spans and binds the squads to their seats, and an event hook that applies CAMP_OBJECT / CAMP_VEHICLE the way src/level.c does after the ack (the level glue
 * is tested in tests/test_dropship_glue.py; this file tests what the COMPILED SCRIPTS do with it).
 * Proves, in the host route: every wave script creates its c_dropship, seats its squad (CAMP_VEH_LOAD_SQUAD: the passenger seats, in tag order, 8 at most), teleports it to its
 * flag, plays the baked recordings, unloads the seats one by one 5 ticks apart (CAMP_VEH_UNLOAD) and every rider has left its seat before the ship flies off. */
#include <stdarg.h>
#define main campaign_test_main
#include "campaign_test.c"
#undef main
#include "../src/vehicle.c"

#define DROPSHIP_TYPE 3
#define PELICAN_TYPE 2

static vehicle_defs_t defs;
static vehicles_t vs;
static vehicle_marker_t markers[8 * VEHICLE_MAX_SEATS];
static unsigned long vticks;
static float vacc;
static int last_bsp = -1;
static float far_away[3] = { 10000, 10000, 10000 };

/* one row per scripted dropship object name (ships[]) and one per squad it carries (visits[]: fort_cship and the others carry two squads) */
typedef struct {
    int used;
    unsigned long created, teleport, first_rec, gone;
    int recordings, recording_ticks;
    float flag[3];
    int cur;                    /* visits[] index + 1 of the squad aboard now */
} ship_t;
typedef struct {
    int name;
    unsigned long load, teleport, first_rec, unload_first, unload_last;   /* this squad's: the ship's teleport and first recording after the load */
    int units;                  /* living placed units of the reference at the load */
    int seated;                 /* vehicle_ride_load's answer */
    int unloaded;               /* seats emptied by the unloads */
    int unload_events;
    int riders_after;           /* riders aboard when the first recording after the last unload started (-1: none started yet) */
    int fine;                   /* the unloads ran at 1/30 s frames: the 5 tick spacing is measurable */
    unsigned long unload_tick[16];
    unsigned order[16];
    int spawn[16];
} visit_t;
static ship_t ships[CAMPAIGN_MAX_OBJECTS];
static visit_t visits[32];
static unsigned visit_count;
static int fine_frames;         /* drive_wave sets it: the frame size of the current phase */
static unsigned long seen_ops[16];
static int stray_riders;        /* a rider found in a vehicle that is not one of the ships */
static int bound_checks, bound_failures;
static int max_pinned;          /* the most squad units that held a seat at once (the level keeps each of them one of its 32 residents) */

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
    if ((int)c->state.bsp != last_bsp) { vehicles_init(&vs); last_bsp = (int)c->state.bsp; }   /* a BSP load empties the table */
    for (int g; (g = vehicle_pop_gone(&vs)) >= 0;) {
        const int name = defs.placements[g].name_index;
        campaign_object_end(c, (uint32_t)name);
        if (name >= 0 && name < CAMPAIGN_MAX_OBJECTS) ships[name].gone = vticks;
    }
    for (unsigned pi = 0; pi < defs.placement_count; pi++) {
        const dcvh_placement_t *pl = &defs.placements[pi];
        if (pl->type != 0 && pl->type != PELICAN_TYPE && pl->type != DROPSHIP_TYPE) continue;
        int in_bsp = pl->bsp_mask != 0xFFFF && (pl->bsp_mask >> c->state.bsp & 1);
        int live = vehicle_find_placement(&vs, (int)pi);
        int want = in_bsp && alive(c, pi);
        if (!want && live >= 0) vehicle_destroy(&vs, live);
        if (want && live < 0) {
            vehicle_create(&vs, &defs, NULL, (int)pi, NULL, NULL, 0);
            if (pl->type == DROPSHIP_TYPE && pl->name_index >= 0 && pl->name_index < CAMPAIGN_MAX_OBJECTS) { ships[pl->name_index].used = 1; ships[pl->name_index].created = vticks; }
        }
    }
}
static int query(void *user, uint32_t kind, uint32_t name, uint32_t code, float point[3]) {
    (void)user;
    int vi = slot_of_name(name);
    if (vi < 0) return 0;
    if (kind == CAMP_VQ_SEAT_TEST) return vehicle_test_seat_list_players(&defs, &vs.v[vi], code & 0xffffu);
    if (kind == CAMP_VQ_REC_TIME) return vehicle_recording_time(&vs, &defs, vi);
    if (kind == CAMP_VQ_GOING) return vehicle_board_count(&vs, vi);   /* ai_going_to_vehicle (work item E): this route has no walking marines, so it is 0 */
    vehicle_bounding_centre(&defs, &vs.v[vi], point);
    return 1;
}
/* the level's vehicle_ride_slot: every living spawn is resident here (the stand-in has no 32 actor limit; the level pins the riders, tests/test_dropship_glue.py) */
static int ride_slot(void *user, unsigned spawn) {
    (void)user;
    return spawn < CAMPAIGN_MAX_SPAWNS && campaign_spawn_alive((const campaign_t *)user, spawn) ? (int)spawn : -2;
}
static campaign_t *route_campaign;
static int ride_slot_c(void *user, unsigned spawn) { (void)user; return ride_slot(route_campaign, spawn); }
/* The units of a squad list that a flying ship had no seat for. The level erases them (level.c CAMP_VEH_LOAD_SQUAD, vehicle_ride_overflow); with ROUTE_NO_OVERFLOW_ERASE set the driver leaves them
 * where they are instead and `stuck` marks them: the port has no gravity for actors, so such a unit hangs in the air, alive, and the host driver does not kill it (nobody can reach it). That
 * is the state the user's dev image was in: mission_first waited for ever on (> 3 (ai_living_count first_wave)). tests/test_a30_full_route.py runs the route both ways. */
static uint8_t stuck[CAMPAIGN_MAX_SPAWNS];
static unsigned overflow_erased, overflow_stuck;
static int riding_spawn(uint32_t id) {
    if (id < CAMPAIGN_MAX_SPAWNS && stuck[id]) return 1;
    for (int i = 0; i < VEHICLE_MAX; i++)
        for (int s = 0; s < VEHICLE_MAX_SEATS; s++) if (vs.v[i].created && vs.v[i].rider[s] == 2 && vs.v[i].rider_spawn[s] == id + 1u) return 1;
    return 0;
}
static void frame_hook_fn(campaign_t *c, float dt) {
    route_campaign = c;
    reconcile(c);
    vacc += dt * 30.0f;
    while (vacc >= 1.0f) {
        vehicles_update(&vs, &defs, NULL, NULL, NULL);
        ++vticks;
        vacc -= 1.0f;
        vehicle_ride_bind(&vs, ride_slot_c, c);
    }
    reconcile(c);
    { uint16_t pinned[VEHICLE_MAX * VEHICLE_MAX_SEATS]; int n = vehicle_ride_spawns(&vs, pinned, VEHICLE_MAX * VEHICLE_MAX_SEATS); if (n > max_pinned) max_pinned = n; }
    for (int i = 0; i < VEHICLE_MAX; i++) {   /* a seated squad unit rides the ship: reserved seats stay reserved while the unit lives */
        if (!vs.v[i].created) continue;
        const int name = name_of_slot(i);
        for (int s = 0; s < VEHICLE_MAX_SEATS; s++) {
            if (vs.v[i].rider[s] != 2) continue;
            if (name < 0 || name >= CAMPAIGN_MAX_OBJECTS || !ships[name].used) { ++stray_riders; continue; }
            ++bound_checks;
            if (vs.v[i].rider_actor[s] != vs.v[i].rider_spawn[s]) ++bound_failures;   /* actor slot + 1 == spawn id + 1 in this stand-in */
        }
    }
}
static int cmp_u(const void *a, const void *b) { unsigned x = *(const unsigned *)a, y = *(const unsigned *)b; return x < y ? -1 : x > y; }
static void event_hook_fn(campaign_t *c, const campaign_event_t *e) {
    route_campaign = c;
    if (e->type == CAMP_OBJECT) reconcile(c);
    if (e->type != CAMP_VEHICLE) return;
    reconcile(c);
    const unsigned op = e->aux & 255u, name = e->aux >> 8;
    for (unsigned pi = 0; pi < defs.placement_count; pi++)   /* P-C4: the Banshees' ops (their pilots ride the route too) are tests/banshee_route_test.c's */
        if (defs.placements[pi].name_index == (int)name && defs.placements[pi].type == 1) return;
    if (op < 16) ++seen_ops[op];
    int vi = name == CAMP_VEH_ANY ? -1 : slot_of_name(name);
    ship_t *sh = name < CAMPAIGN_MAX_OBJECTS ? &ships[name] : NULL;
    const int is_ship = vi >= 0 && vs.v[vi].type == DROPSHIP_TYPE;
    visit_t *vis = sh && sh->cur ? &visits[sh->cur - 1] : NULL;
    if (op == CAMP_VEH_ENTERABLE) vehicle_set_enterable(&vs, vi, e->arg != 0);
    else if (op == CAMP_VEH_TELEPORT) {
        if (vi >= 0) vehicle_teleport(&vs, vi, c->points[e->arg].pos, c->points[e->arg].yaw, c->points[e->arg].pitch);
        if (is_ship && sh && !sh->teleport) { sh->teleport = vticks; memcpy(sh->flag, c->points[e->arg].pos, 12); }
        if (is_ship && vis && !vis->teleport) vis->teleport = vticks;
    } else if (op == CAMP_VEH_HOVER) vehicle_set_hover(&vs, vi, e->arg != 0);
    else if (op == CAMP_VEH_RECORDING) {
        int ticks = vi >= 0 ? vehicle_record_play(&vs, &defs, vi, (int)e->arg, (int)((uint32_t)e->value & 3u))   /* value = mode + 4 x head start (campaign.c) */ : 0;
        CHECK(vi < 0 || ticks > 0);                                                    /* every recording the scripts play has a baked path */
        if (is_ship && sh) {
            if (!sh->first_rec) sh->first_rec = vticks;
            if (vis && !vis->first_rec) vis->first_rec = vticks;
            ++sh->recordings;
            sh->recording_ticks += ticks;
            if (vis && vis->unload_events >= 8 && vis->riders_after < 0) vis->riders_after = vehicle_rider_count(&vs.v[vi]);   /* the ship flies off: nobody may still be aboard */
        }
    } else if (op == CAMP_VEH_LOAD_SQUAD) {
        uint16_t list[64];
        int n = 0;
        for (uint32_t i = 0; i < c->spawn_count && n < 64; i++)
            if (campaign_spawn_matches(&c->spawns[i], e->arg) && campaign_spawn_alive(c, i)) list[n++] = (uint16_t)i;
        CHECK(is_ship);
        if (!is_ship || !sh || visit_count >= 32) return;
        int loaded = vehicle_ride_load(&vs, &defs, vi, (unsigned)e->value, list, n);
        {
            uint16_t over[64];
            const int over_count = vehicle_ride_overflow(&vs, &defs, vi, list, n, over, 64);
            CHECK(over_count == n - loaded);                                           /* a dropship: every unit without a seat is reported */
            for (int k = 0; k < over_count; k++) {
                if (getenv("ROUTE_NO_OVERFLOW_ERASE")) { if (over[k] < CAMPAIGN_MAX_SPAWNS) stuck[over[k]] = 1; ++overflow_stuck; }
                else { campaign_erase_spawn(c, over[k]); ++overflow_erased; }
            }
        }
        vis = &visits[visit_count++];
        memset(vis, 0, sizeof(*vis));
        sh->cur = (int)visit_count;
        vis->name = (int)name; vis->load = vticks; vis->units = n; vis->seated = loaded; vis->riders_after = -1; vis->fine = fine_frames;
        for (int k = 0; k < n && k < 16; k++) vis->spawn[k] = list[k];
        CHECK(loaded == (n < 8 ? n : 8));                                              /* the 8 passenger seats, no more */
        CHECK(vehicle_rider_count(&vs.v[vi]) == loaded);
    } else if (op == CAMP_VEH_UNLOAD) {
        vehicle_unloaded_t out[VEHICLE_MAX_SEATS];
        CHECK(is_ship && vis);
        if (!is_ship || !vis) return;
        int n = vehicle_ride_unload(&vs, vi, (unsigned)e->value, out, VEHICLE_MAX_SEATS);
        CHECK(n <= 1);                                                                 /* one seat per script call (cd-passengerl01 ...) */
        if (!vis->unload_events) vis->unload_first = vticks;
        vis->unload_last = vticks;
        if (vis->unload_events < 16) { vis->unload_tick[vis->unload_events] = vticks; if (n) vis->order[vis->unload_events] = (unsigned)out[0].seat + 1u; }
        vis->unload_events++;
        vis->unloaded += n;
        for (int k = 0; k < n; k++) CHECK(out[k].spawn >= 0 && out[k].slot == out[k].spawn);   /* a squad unit, bound to its actor */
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

/* the player on a volume's middle for `frames` fine ticks (the route's a30_visit steps a quarter second: too coarse for the 5 tick spacing) */
static void fine_visit(campaign_t *c, const char *volume, unsigned frames, unsigned movies[3], unsigned *checkpoints) {
    float pos[3];
    if (!named_volume(c, volume, pos)) return;
    pos[2] += 0.1f;
    for (unsigned f = 0; f < frames && c->state.status != CAMP_FINISHED; ++f) { ++sim_frames; simulate_frame(c, pos, 1.0f / 30.0f, movies, checkpoints); }
}
static unsigned all_unloaded(void) {
    unsigned n = 0;
    for (unsigned k = 0; k < visit_count; k++) n += visits[k].unload_events >= 8;
    return n;
}
static unsigned ships_gone(void) {
    unsigned n = 0;
    for (unsigned k = 0; k < CAMPAIGN_MAX_OBJECTS; k++) n += ships[k].gone != 0;
    return n;
}
/* Wake a script (clear its dormant bit) and run it with the player away from every volume, then visiting the volumes one after the other, until `progress()` moves. */
static void drive_script(campaign_t *c, const char *script, unsigned (*progress)(void), unsigned movies[3], unsigned *checkpoints) {
    const unsigned t = a30_track(c, script);
    CHECK(t != CAMPAIGN_NONE);
    if (t == CAMPAIGN_NONE) return;
    if (c->state.dormant[t >> 5] >> (t & 31) & 1u) c->state.dormant[t >> 5] &= ~(1u << (t & 31));
    const unsigned before = progress();
    for (unsigned round = 0; round < 3 && progress() == before; ++round) {
        for (unsigned f = 0; f < 900 && progress() == before; ++f) { ++sim_frames; simulate_frame(c, far_away, 1.0f / 30.0f, movies, checkpoints); }
        for (unsigned v = 0; v < c->volume_count && progress() == before; ++v) fine_visit(c, c->volumes[v].name, 40, movies, checkpoints);
    }
    for (unsigned f = 0; f < 600; ++f) { ++sim_frames; simulate_frame(c, far_away, 1.0f / 30.0f, movies, checkpoints); }   /* the ship leaves, the squad is released */
}

#ifndef DROPSHIP_ROUTE_LIBRARY   /* tests/checkpoint_route_test.c includes this file for its hooks and runs its own main */
int main(int argc, char **argv) {
    if (argc < 4) { fprintf(stderr, "usage: dropship_route_test <a30.dccp> <vehicles.bin> <vehpaths.bin>\n"); return 2; }
    size_t vsize, psize;
    void *vblob = slurp(argv[2], &vsize), *pblob = slurp(argv[3], &psize);
    if (!vblob || !pblob || vehicles_load(&defs, vblob, vsize) != VEHICLE_LOAD_OK || vehicle_paths_load(&defs, pblob, psize) != VEHICLE_LOAD_OK) { fprintf(stderr, "cannot load the vehicle files\n"); return 2; }
    defs.seat_markers = markers;
    memset(markers, 0, sizeof(markers));
    {   /* the passenger seat markers of the c_dropship: 0.4 wu under the model origin, identity axes (the real markers are the model's, level.c) */
        const dcvh_type_t *t = &defs.types[DROPSHIP_TYPE];
        CHECK(t->seat_count == 14);
        for (unsigned s = 0; s < t->seat_count; s++) {
            vehicle_marker_t *m = &markers[DROPSHIP_TYPE * VEHICLE_MAX_SEATS + s];
            m->ok = 1; m->pos[2] = -0.4f; m->r[0] = m->r[4] = m->r[8] = 1.0f;
        }
    }
    /* every c_dropship placement of the scenario has a name and a baked path chain */
    unsigned placements = 0, with_path = 0;
    for (unsigned pi = 0; pi < defs.placement_count; pi++) {
        if (defs.placements[pi].type != DROPSHIP_TYPE) continue;
        ++placements;
        for (unsigned r = 0; r < defs.path_count; r++) with_path += defs.path_rows[r].name_index == defs.placements[pi].name_index;
    }
    CHECK(placements == 14);
    CHECK(vehicle_type_kinematic(&defs, DROPSHIP_TYPE));                              /* the type moves by its paths now */
    vehicles_init(&vs);
    campaign_t c = { 0 };
    int result = campaign_load(&c, argv[1]);
    CHECK(result == 0);
    if (result == 0) {
        c.vehicle_query = query;
        frame_hook = frame_hook_fn;
        event_hook = event_hook_fn;
        protect_spawn = riding_spawn;
        skip_cave_drive = 1;
        test_a30_route(&c);
        printf("route: %u squads loaded, %u unloaded\n", (unsigned)seen_ops[CAMP_VEH_LOAD_SQUAD], (unsigned)seen_ops[CAMP_VEH_UNLOAD]);

        /* the bsp 1 waves the route did not reach (it ends at the cave exit): wake their scripts and drive them with 1/30 s frames */
        unsigned movies[3] = { 0 }, checkpoints = 0;
        const unsigned route_squads = (unsigned)seen_ops[CAMP_VEH_LOAD_SQUAD];
        static const char *const waves[] = { "mission_rubble_wave_2", "mission_rubble_wave_3", "mission_rubble_wave_4", "mission_rubble_wave_5", "mission_river_wave_3" };
        fine_frames = 1;
        for (unsigned w = 0; w < sizeof(waves) / sizeof(waves[0]); w++) drive_script(&c, waves[w], all_unloaded, movies, &checkpoints);
        /* the four fly-by ships (mission_mid_*): no riders, a hover at the flag, then one recording and the delete */
        unsigned mid_gone = 0;
        static const char *const mids[] = { "mission_mid_cliff_1", "mission_mid_cliff_2", "mission_mid_rubble_1", "mission_mid_river_1" };
        for (unsigned w = 0; w < sizeof(mids) / sizeof(mids[0]); w++) {
            const unsigned gone_before = ships_gone();
            drive_script(&c, mids[w], ships_gone, movies, &checkpoints);
            CHECK(ships_gone() >= gone_before + 1);                                    /* recording_play_and_delete ended: a ship is gone */
        }
        for (unsigned k = 0; k < CAMPAIGN_MAX_OBJECTS; k++) {                          /* the ships no squad rode are the four fly-bys: each hovered at its flag, flew one recording and was deleted */
            unsigned rides = 0;
            for (unsigned j = 0; j < visit_count; j++) rides += visits[j].name == (int)k;
            if (!ships[k].used || rides) continue;
            CHECK(ships[k].teleport && ships[k].recordings == 1 && ships[k].gone > ships[k].first_rec);
            mid_gone += ships[k].gone != 0;
        }
        printf("waves: %u squads loaded (%u in the route), %u unload calls\n", (unsigned)seen_ops[CAMP_VEH_LOAD_SQUAD], route_squads, (unsigned)seen_ops[CAMP_VEH_UNLOAD]);

        unsigned emptied = 0, fine_spaced = 0, fine_visits = 0, units = 0, seated = 0, ships_seen = 0, ships_flown = 0;
        CHECK(visit_count == 12);                                                      /* the 12 vehicle_load_magic of ai_actors into a c_dropship */
        for (unsigned k = 0; k < CAMPAIGN_MAX_OBJECTS; k++) if (ships[k].used) { ++ships_seen; ships_flown += ships[k].teleport && ships[k].recordings > 0; }
        CHECK(ships_seen == 13 && ships_flown == 13);                                  /* 13 of the 14 placements are scripted (river_pipe_cship has no script and no recording, SPEC P-C1) */
        for (unsigned k = 0; k < visit_count; k++) {
            const visit_t *v = &visits[k];
            const ship_t *s = &ships[v->name];
            CHECK(v->teleport && v->load <= v->teleport);                              /* vehicle_load_magic comes before the teleport: the riders ride to the flag */
            CHECK(v->seated >= 1 && v->seated <= 8);
            CHECK(v->unload_events == 8);                                              /* the eight unloads of the script */
            CHECK(v->unloaded == v->seated);                                           /* every seated rider left its seat */
            CHECK(v->unload_first >= v->teleport);                                     /* the ship is at its flag (parked: hover, or a landing recording) before it unloads */
            CHECK(s->first_rec != 0);                                                  /* and it flies a baked recording sooner or later */
            CHECK(v->riders_after == 0);                                               /* nobody is left aboard when it flies off */
            emptied += v->unloaded == v->seated;
            units += (unsigned)v->units; seated += (unsigned)v->seated;
            unsigned order[16];
            memcpy(order, v->order, sizeof(order));
            qsort(order, 8, sizeof(unsigned), cmp_u);
            int distinct = 1, nonzero = 0;
            for (int j = 0; j < 8; j++) nonzero += order[j] != 0;
            for (int j = 1; j < 8; j++) distinct &= order[j] == 0 || order[j] != order[j - 1];
            CHECK(distinct);                                                           /* each call empties a different seat */
            CHECK(nonzero == v->seated);
            int spaced = 1;
            for (int j = 1; j < v->unload_events && j < 16; j++) {
                long d = (long)(v->unload_tick[j] - v->unload_tick[j - 1]);
                if (v->fine) { if (d != 5) spaced = 0; } else if (d < 4 || d > 16) spaced = 0;   /* the route's frames are a quarter second */
            }
            CHECK(spaced);
            fine_spaced += v->fine && spaced; fine_visits += v->fine;
            printf("squad %2u on ship %3d: %2d units, %d seated, loaded %lu, ship at its flag %lu, unloads %lu..%lu (%d seats, %s), first recording %lu, aboard when it flew off %d\n", k, v->name, v->units, v->seated,
                   v->load, v->teleport, v->unload_first, v->unload_last, v->unloaded, v->fine ? "5 ticks apart" : "route frames", v->first_rec, v->riders_after);
        }
        CHECK(max_pinned >= 8 && max_pinned <= 16);                                    /* a squad at a time, 16 of the 32 actor slots at the very worst */
        printf("most riders at once: %d\n", max_pinned);
        CHECK(stray_riders == 0);
        CHECK(bound_checks > 0 && bound_failures == 0);
        CHECK(fine_visits >= 5 && fine_spaced == fine_visits);
        for (int i = 0; i < VEHICLE_MAX; i++) if (vs.v[i].created && vs.v[i].type == DROPSHIP_TYPE) CHECK(vehicle_rider_count(&vs.v[i]) == 0);   /* nothing rides a dropship at the end */
        CHECK(mid_gone == 4);
        printf("fly-bys: %u ships played their recording and were deleted\n", mid_gone);
        printf("dropships: %u placements, %u path rows, %u ships created by the scripts, %u flown; %u squads (%u units, %u seated) emptied %u, %u of %u fine-frame squads unloaded exactly 5 ticks apart\n", placements,
               with_path, ships_seen, ships_flown, visit_count, units, seated, emptied, fine_spaced, fine_visits);
        campaign_free(&c);
    }
    printf("dropship route: %s\n", failed ? "FAILED" : "passed");
    return failed ? 1 : 0;
}
#endif
