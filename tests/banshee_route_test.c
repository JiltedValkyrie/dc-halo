/* Host test, vehicles spec P-C4: the a30 campaign package driven through its Banshee scripts with the REAL vehicle table (src/vehicle.c over the built
 * assets_build/a30/vehicles.bin + vehpaths.bin) and the REAL collision BSP of a30_a (src/collision.c) standing in for the level's.
 *   banshee_route_test <a30.dccp> <vehicles.bin> <vehpaths.bin> <a30_a.dcc> <x y z of lz_banshee_1> <x y z of lz_banshee_2>
 * It includes tests/campaign_test.c (its host driver, simulate_frame, the a30 route) and adds the two hooks that file has, as tests/dropship_route_test.c does: a frame hook that
 * ticks the vehicles by the game time the frame spans, binds the pilots to their seats and kills a pilot whose flight ended with `die` (what src/level.c vehicle_pilot_die does),
 * and an event hook that applies CAMP_OBJECT / CAMP_VEHICLE the way src/level.c does after the ack.
 * Proves, in the host route: mission_lz_banshee creates both ships, seats ONE different pilot in each (CAMP_VEH_LOAD_SQUAD with the driver seat), puts them on their flags, flies
 * lz_banshee_1 / _2 (they end within 3 wu of the command list's point), flies lz_banshee_3 (the four waypoints of the radius 2 list), the pilot dies at its end and the wreck falls
 * onto the world and stays there; mission_mid_banshee puts two piloted ships on their flags that stay put. */
#include <stdarg.h>
#define main campaign_test_main
#include "campaign_test.c"
#undef main
#include "../src/vehicle.c"
#include "../src/collision.h"

#define BANSHEE_TYPE 1

static vehicle_defs_t defs;
static vehicles_t vs;
static vehicle_marker_t markers[8 * VEHICLE_MAX_SEATS];
static unsigned long vticks;
static float vacc;
static int last_bsp = -1;
static float far_away[3] = { 10000, 10000, 10000 };
static campaign_t *route_campaign;

typedef struct {
    int used;
    unsigned long created, teleport, load;
    int enterable_calls, enterable_arg;
    int teleports, loads, pilot_spawn;
    float flag[3];
    struct { int recording, mode, ticks; unsigned long at; } play[8];
    int plays;
    struct { float pos[3]; unsigned long at; int recording; } end[8];   /* where a path ended (path_state PLAY -> NONE) */
    int ends;
    int was_playing;
    unsigned long killed_at;
    unsigned long rested_at;
    float rest[3];
    float min_z, start_z;
    int grounded;
} banshee_t;
static banshee_t ban[CAMPAIGN_MAX_OBJECTS];
static int world_ok, world_seen;
static const char *dcc_path;
static float point[2][3];   /* the point of lz_banshee_1 and lz_banshee_2 (argv, from the scenario's command lists) */

static int stand_trace(void *ctx, const float a[3], const float b[3], float radius, vehicle_hit_t *out) {
    (void)ctx;
    coll_trace_t t;
    t.fraction = 1.0f; t.normal[0] = t.normal[1] = 0.0f; t.normal[2] = 1.0f;
    if (!world_ok || !coll_trace(a, b, radius, &t) || t.fraction >= 1.0f) return 0;
    out->fraction = t.fraction; memcpy(out->normal, t.normal, 12); out->material = 0;
    return 1;
}
static const vehicle_world_t world = { stand_trace, NULL };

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
    if ((int)c->state.bsp != last_bsp) {
        vehicles_init(&vs);
        last_bsp = (int)c->state.bsp;


        world_ok = last_bsp == 0 && coll_load(dcc_path) == 0;
        world_seen |= world_ok;   /* the Banshees of the route fly over a30_a (bsp 0) */
    }
    for (int g; (g = vehicle_pop_gone(&vs)) >= 0;) campaign_object_end(c, (uint32_t)defs.placements[g].name_index);
    for (unsigned pi = 0; pi < defs.placement_count; pi++) {
        const dcvh_placement_t *pl = &defs.placements[pi];
        if (pl->type != BANSHEE_TYPE) continue;
        int in_bsp = pl->bsp_mask != 0xFFFF && (pl->bsp_mask >> c->state.bsp & 1);
        int live = vehicle_find_placement(&vs, (int)pi);
        int want = in_bsp && alive(c, pi);
        if (!want && live >= 0) vehicle_destroy(&vs, live);
        if (want && live < 0) {
            vehicle_create(&vs, &defs, &world, (int)pi, NULL, NULL, 0);
            if (pl->name_index >= 0 && pl->name_index < CAMPAIGN_MAX_OBJECTS) { ban[pl->name_index].used = 1; ban[pl->name_index].created = vticks; }
        }
    }
}
static int ride_slot_c(void *user, unsigned spawn) { (void)user; return spawn < 250 && campaign_spawn_alive(route_campaign, spawn) ? (int)spawn : -2; }
static int riding_spawn(uint32_t id) {
    for (int i = 0; i < VEHICLE_MAX; i++)
        for (int s = 0; s < VEHICLE_MAX_SEATS; s++) if (vs.v[i].created && vs.v[i].rider[s] == 2 && vs.v[i].rider_spawn[s] == id + 1u) return 1;
    return 0;
}
static void watch(void) {
    for (int i = 0; i < VEHICLE_MAX; i++) {
        const vehicle_t *v = &vs.v[i];
        const int name = name_of_slot(i);
        if (!v->created || v->type != BANSHEE_TYPE || name < 0 || name >= CAMPAIGN_MAX_OBJECTS) continue;
        banshee_t *b = &ban[name];
        const int playing = v->path_state == VEH_PATH_PLAY;
        if (b->was_playing && !playing && b->ends < 8) {
            memcpy(b->end[b->ends].pos, v->com, 12);
            b->end[b->ends].at = vticks;
            b->end[b->ends].recording = b->plays ? b->play[b->plays - 1].recording : -1;
            b->ends++;
        }
        b->was_playing = playing;
        if (v->com[2] < b->min_z) b->min_z = v->com[2];
        if (v->pilot == VEH_PILOT_LOST && v->at_rest && !b->rested_at) {
            b->rested_at = vticks; memcpy(b->rest, v->com, 12);
            coll_trace_t t;
            float below[3] = { v->com[0], v->com[1], v->com[2] - 1.0f };
            t.fraction = 1.0f; t.normal[0] = t.normal[1] = t.normal[2] = 0.0f;
            b->grounded = world_ok && coll_trace(v->com, below, 0.0f, &t) && t.fraction < 1.0f;
            printf("  wreck %d rests at %.2f %.2f %.2f: ray down 1 wu: grounded %d fraction %.3f normal %.2f %.2f %.2f\n", name, v->com[0], v->com[1], v->com[2], b->grounded, t.fraction, t.normal[0], t.normal[1], t.normal[2]);
        }
    }
}
static void frame_hook_fn(campaign_t *c, float dt) {
    route_campaign = c;
    reconcile(c);
    vacc += dt * 30.0f;
    while (vacc >= 1.0f) {
        vehicles_update(&vs, &defs, &world, NULL, NULL);
        ++vticks;
        vacc -= 1.0f;
        for (int k; (k = vehicle_pop_pilot_kill(&vs)) >= 0;) {   /* level.c vehicle_pilot_die */
            const vehicle_t *v = &vs.v[k];
            CHECK(v->created && v->pilot != VEH_PILOT_NONE && v->rider[v->pilot_seat] == 2);
            const int name = name_of_slot(k);
            if (name >= 0 && name < CAMPAIGN_MAX_OBJECTS) ban[name].killed_at = vticks;
            campaign_set_dead(c, (uint32_t)v->rider_spawn[v->pilot_seat] - 1u);
        }
        vehicle_ride_bind(&vs, ride_slot_c, c);
        watch();
    }
    reconcile(c);
}
static void event_hook_fn(campaign_t *c, const campaign_event_t *e) {
    route_campaign = c;
    if (e->type == CAMP_OBJECT) reconcile(c);
    if (e->type != CAMP_VEHICLE) return;
    reconcile(c);
    const unsigned op = e->aux & 255u, name = e->aux >> 8;
    int vi = name == CAMP_VEH_ANY ? -1 : slot_of_name(name);
    if (vi < 0 || vs.v[vi].type != BANSHEE_TYPE || name >= CAMPAIGN_MAX_OBJECTS) return;
    banshee_t *b = &ban[name];
    if (op == CAMP_VEH_ENTERABLE) { vehicle_set_enterable(&vs, vi, e->arg != 0); b->enterable_calls++; b->enterable_arg = (int)e->arg; }
    else if (op == CAMP_VEH_TELEPORT) {
        vehicle_teleport(&vs, vi, c->points[e->arg].pos, c->points[e->arg].yaw, c->points[e->arg].pitch);
        if (!b->teleports) { b->teleport = vticks; memcpy(b->flag, c->points[e->arg].pos, 12); b->start_z = b->min_z = c->points[e->arg].pos[2]; }
        b->teleports++;
    } else if (op == CAMP_VEH_LOAD_SQUAD) {
        uint16_t list[64];
        int n = 0;
        for (uint32_t i = 0; i < c->spawn_count && n < 64; i++)
            if (campaign_spawn_matches(&c->spawns[i], e->arg) && campaign_spawn_alive(c, i)) list[n++] = (uint16_t)i;
        int loaded = vehicle_ride_load(&vs, &defs, vi, (unsigned)e->value, list, n);
        CHECK(loaded == 1);                                                              /* the one pilot seat takes one unit, whichever second call it is */
        b->loads++; b->load = vticks;
        b->pilot_spawn = vs.v[vi].rider_spawn[vs.v[vi].pilot_seat] - 1;
        CHECK(vs.v[vi].pilot == VEH_PILOT_SEATED && vehicle_rider_count(&vs.v[vi]) == 1);
    } else if (op == CAMP_VEH_RECORDING) {
        int ticks = vehicle_record_play(&vs, &defs, vi, (int)e->arg, (int)((uint32_t)e->value & 3u))   /* value = mode + 4 x head start (campaign.c) */;
        CHECK(ticks > 0);                                                                /* every flight the scripts start has a baked path */
        if (b->plays < 8) { b->play[b->plays].recording = (int)e->arg; b->play[b->plays].mode = (int)e->value; b->play[b->plays].ticks = ticks; b->play[b->plays].at = vticks; b->plays++; }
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
static float dist3(const float a[3], const float b[3]) { return sqrtf((a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]) + (a[2] - b[2]) * (a[2] - b[2])); }
static unsigned flown(void) { unsigned n = 0; for (unsigned k = 0; k < CAMPAIGN_MAX_OBJECTS; k++) n += ban[k].plays; return n; }
static unsigned teleported(void) { unsigned n = 0; for (unsigned k = 0; k < CAMPAIGN_MAX_OBJECTS; k++) n += ban[k].teleports > 0; return n; }

int main(int argc, char **argv) {
    if (argc < 11) { fprintf(stderr, "usage: banshee_route_test <a30.dccp> <vehicles.bin> <vehpaths.bin> <a30_a.dcc> <x y z of lz_banshee_1> <x y z of lz_banshee_2>\n"); return 2; }
    for (int k = 0; k < 6; k++) point[k / 3][k % 3] = (float)atof(argv[5 + k]);
    size_t vsize, psize;
    void *vblob = slurp(argv[2], &vsize), *pblob = slurp(argv[3], &psize);
    if (!vblob || !pblob || vehicles_load(&defs, vblob, vsize) != VEHICLE_LOAD_OK || vehicle_paths_load(&defs, pblob, psize) != VEHICLE_LOAD_OK) { fprintf(stderr, "cannot load the vehicle files\n"); return 2; }
    dcc_path = argv[4];
    defs.seat_markers = markers;
    memset(markers, 0, sizeof(markers));
    CHECK(vehicle_type_kinematic(&defs, BANSHEE_TYPE));                                  /* the type moves by its paths now */
    unsigned placements = 0, with_path = 0;
    for (unsigned pi = 0; pi < defs.placement_count; pi++) {
        if (defs.placements[pi].type != BANSHEE_TYPE) continue;
        ++placements;
        for (unsigned r = 0; r < defs.path_count; r++) with_path += defs.path_rows[r].name_index == defs.placements[pi].name_index;
    }
    CHECK(placements == 4 && with_path == 4);                                            /* the two pass banshees have two flights each, the two mid banshees none */
    vehicles_init(&vs);
    campaign_t c = { 0 };
    int result = campaign_load(&c, argv[1]);
    CHECK(result == 0);
    if (result == 0) {
        c.vehicle_query = NULL;
        frame_hook = frame_hook_fn;
        event_hook = event_hook_fn;
        protect_spawn = riding_spawn;
        skip_cave_drive = 1;
        test_a30_route(&c);
        unsigned movies[3] = { 0 }, checkpoints = 0;
        /* the two scripts the route may not have reached: wake them (a dormant bit clear) and let the game run far from every volume */
        static const char *const scripts[] = { "mission_lz_banshee", "mission_mid_banshee" };
        for (unsigned s = 0; s < 2; s++) {
            const unsigned t = a30_track(&c, scripts[s]);
            CHECK(t != CAMPAIGN_NONE);
            if (t != CAMPAIGN_NONE && (c.state.dormant[t >> 5] >> (t & 31) & 1u) && teleported() < 2 + 2 * s) c.state.dormant[t >> 5] &= ~(1u << (t & 31));
            for (unsigned f = 0; f < 2400; ++f) { ++sim_frames; simulate_frame(&c, far_away, 1.0f / 30.0f, movies, &checkpoints); }
        }
        for (unsigned f = 0; f < 3600; ++f) { ++sim_frames; simulate_frame(&c, far_away, 1.0f / 30.0f, movies, &checkpoints); }   /* the long flight and the fall */

        unsigned pass_ok = 0, mid_ok = 0;
        uint32_t pilots[8]; unsigned pilot_count = 0;
        for (unsigned k = 0; k < CAMPAIGN_MAX_OBJECTS; k++) {
            const banshee_t *b = &ban[k];
            if (!b->used) continue;
            CHECK(b->teleports >= 1 && b->loads >= 1);                                   /* a ship that is created is put on its flag and gets its pilot */
            CHECK(b->teleport >= b->load);                                               /* vehicle_load_magic comes before the teleport: the pilot rides to the flag */
            CHECK(b->enterable_calls >= 1 && b->enterable_arg == 0);                     /* unit_set_enterable_by_player false */
            for (unsigned j = 0; j < pilot_count; j++) CHECK(pilots[j] != (uint32_t)b->pilot_spawn);   /* one pilot per ship: nobody hops */
            if (pilot_count < 8) pilots[pilot_count++] = (uint32_t)b->pilot_spawn;
            if (b->plays == 0) {                                                         /* a mid_banshee: no command list, it stays where the flag put it */
                const int vi = slot_of_name(k);
                CHECK(vi >= 0 && dist3(vs.v[vi].com, b->flag) < 0.01f && vs.v[vi].pilot == VEH_PILOT_SEATED);
                ++mid_ok;
                printf("banshee %2u (mid): pilot spawn %d, flag %.1f %.1f %.1f, still there after the run\n", k, b->pilot_spawn, b->flag[0], b->flag[1], b->flag[2]);
                continue;
            }
            CHECK(b->plays >= 2 && b->ends >= 2);
            CHECK(b->play[0].mode == 0 && b->play[1].mode == 2);                         /* the first list ends at its point, lz_banshee_3 ends with die */
            CHECK((b->play[0].recording == 900 || b->play[0].recording == 901) && b->play[1].recording == 902);
            CHECK(dist3(b->end[0].pos, point[b->play[0].recording - 900]) < 3.0f);      /* lz_banshee_1 / _2: it stops at the list's point (the coast overshoots by about a wu) */
            CHECK(b->killed_at != 0 && b->killed_at > b->play[1].at);                    /* the pilot died when the flight ended, not before */
            CHECK(!campaign_spawn_alive(&c, (uint32_t)b->pilot_spawn));
            CHECK(b->rested_at != 0 && b->rested_at > b->killed_at);                     /* the wreck came to rest after the fall */
            CHECK(b->rest[2] < b->end[b->ends - 1].pos[2] - 5.0f);                       /* it fell */
            CHECK(b->grounded);                                                          /* and it rests ON the world: ground within a wu under its centre (checked when it stopped, a30_a loaded) */
            ++pass_ok;
            printf("banshee %2u (pass): pilot spawn %d, flag %.1f %.1f %.1f, %d flights (", k, b->pilot_spawn, b->flag[0], b->flag[1], b->flag[2], b->plays);
            for (int j = 0; j < b->plays; j++) printf("%srec %d mode %d %d ticks", j ? ", " : "", b->play[j].recording, b->play[j].mode, b->play[j].ticks);
            printf("), first flight ended at %.1f %.1f %.1f, pilot killed tick %lu, wreck at rest tick %lu at %.1f %.1f %.1f\n", b->end[0].pos[0], b->end[0].pos[1], b->end[0].pos[2], b->killed_at, b->rested_at,
                   b->rest[0], b->rest[1], b->rest[2]);
        }
        CHECK(pass_ok == 2 && mid_ok == 2);
        CHECK(world_seen);
        printf("banshees: %u placements, %u path rows, %u flights started, %u ships put on a flag, %u pass ships fell, %u mid ships stayed\n", placements, with_path, flown(), teleported(), pass_ok, mid_ok);
        campaign_free(&c);
    }
    printf("banshee route: %s\n", failed ? "FAILED" : "passed");
    return failed ? 1 : 0;
}
