/* Host test, vehicles spec P-C5 (lifepod_entry, in-level cutscene F3): the a30 campaign package driven through its opening and mission_first with the REAL vehicle
 * table (src/vehicle.c over the built assets_build/a30/vehicles.bin + vehpaths.bin) standing in for the level's.
 *   pod_route_test <a30.dccp> <vehicles.bin> <vehpaths.bin>
 * It includes tests/campaign_test.c (its host driver, simulate_frame, the a30 route) and adds the two hooks that file has, as tests/pelican_route_test.c does.
 * Proves, in the host route: cutscene_intro (the opening of mission_a30, `cinematic_skip_start` approximated true) creates intro_pod, puts it on cutscene flag 11 and plays
 * recording 54, follows it with camera_set_relative (CAMP_VEH_CAMERA), destroys it, creates intro_pod_2, puts it on flag 52 and plays recording 61; mission_first creates
 * lifeboat_1..3, puts them on flags 6 / 8 / 7 and plays recordings 9 / 8 / 10 with recording_play_and_delete, and each is gone after its recording. All five pods
 * move along their baked path (the pose equals the path's) and the camera events are in the order of the script. */
#include <stdarg.h>
#define main campaign_test_main
#include "campaign_test.c"
#undef main
#include "../src/vehicle.c"

#define POD_TYPE 4
#define PELICAN_TYPE 2

static vehicle_defs_t defs;
static vehicles_t vs;
static vehicle_marker_t markers[8 * VEHICLE_MAX_SEATS];
static unsigned long vticks;
static float vacc;
static int last_bsp = -1;
static float camera_left;
static int fp_calls, fp_name = -1, fp_seat = -1, fp_alive, aim_calls, aim_name = -1, aim_rec = -1, aim_row = -1;   /* CE fidelity A2 */
static unsigned long fp_at, aim_at;

typedef struct {
    int used;
    unsigned long created, teleport, rec_at, gone_at, camera_at, destroyed_at;
    int teleports, recs, rec, mode, rec_ticks, camera_calls, camera_point, flag;
    float flag_pos[3], first_pose[3], last_pose[3], moved, camera_pod_pos[3];
    int ever_played;
} pod_t;
static pod_t pod[CAMPAIGN_MAX_OBJECTS];
static unsigned long order[16];    /* the order of the script's pod events: object name * 16 + kind (0 create, 1 teleport, 2 record, 3 camera, 4 destroy) */
static unsigned norder;

static int slot_of_name(uint32_t name) {
    for (unsigned pi = 0; pi < defs.placement_count; pi++)
        if (defs.placements[pi].name_index == (int)name) return vehicle_find_placement(&vs, (int)pi);
    return -1;
}
static int alive(const campaign_t *c, unsigned pi) {
    const dcvh_placement_t *pl = &defs.placements[pi];
    return pl->name_index < 0 ? !(pl->flags & DCVH_PLACEMENT_NOT_PLACED) : campaign_object_alive(c, (uint32_t)pl->name_index, !(pl->flags & DCVH_PLACEMENT_NOT_PLACED));
}
static void note(unsigned name, unsigned kind) { if (norder < 16) order[norder++] = name * 16ul + kind; }
static void reconcile(campaign_t *c) {
    if ((int)c->state.bsp != last_bsp) { vehicles_init(&vs); last_bsp = (int)c->state.bsp; }
    for (int g; (g = vehicle_pop_gone(&vs)) >= 0;) {
        const int n = defs.placements[g].name_index;
        campaign_object_end(c, (uint32_t)n);
        if (n >= 0 && n < CAMPAIGN_MAX_OBJECTS && defs.placements[g].type == POD_TYPE) pod[n].gone_at = vticks;
    }
    for (unsigned pi = 0; pi < defs.placement_count; pi++) {
        const dcvh_placement_t *pl = &defs.placements[pi];
        if (pl->type != 0 && pl->type != PELICAN_TYPE && pl->type != POD_TYPE) continue;
        int in_bsp = pl->bsp_mask != 0xFFFF && (pl->bsp_mask >> c->state.bsp & 1);
        int live = vehicle_find_placement(&vs, (int)pi);
        int want = in_bsp && alive(c, pi);
        if (!want && live >= 0) {
            if (pl->type == POD_TYPE && pl->name_index >= 0 && pl->name_index < CAMPAIGN_MAX_OBJECTS && !pod[pl->name_index].destroyed_at) { pod[pl->name_index].destroyed_at = vticks; note((unsigned)pl->name_index, 4); }
            vehicle_destroy(&vs, live);
        }
        if (want && live < 0) {
            vehicle_create(&vs, &defs, NULL, (int)pi, NULL, NULL, 0);
            if (pl->type == POD_TYPE && pl->name_index >= 0 && pl->name_index < CAMPAIGN_MAX_OBJECTS) {
                pod_t *p = &pod[pl->name_index];
                if (!p->used) { p->used = 1; p->created = vticks; note((unsigned)pl->name_index, 0); }
                p->destroyed_at = 0;
            }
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
static void watch(void) {
    for (int i = 0; i < VEHICLE_MAX; i++) {
        const vehicle_t *v = &vs.v[i];
        if (!v->created || v->type != POD_TYPE) continue;
        const int name = defs.placements[v->placement].name_index;
        if (name < 0 || name >= CAMPAIGN_MAX_OBJECTS || !pod[name].ever_played) continue;
        pod_t *p = &pod[name];
        memcpy(p->last_pose, v->com, 12);
        const float dx = v->com[0] - p->first_pose[0], dy = v->com[1] - p->first_pose[1], dz = v->com[2] - p->first_pose[2];
        const float d = sqrtf(dx * dx + dy * dy + dz * dz);
        if (d > p->moved) p->moved = d;
    }
}
static void frame_hook_fn(campaign_t *c, float dt) {
    reconcile(c);
    vacc += dt * 30.0f;
    camera_left -= dt * 30.0f;
    if (camera_left < 0.0f) camera_left = 0.0f;
    c->camera_ticks = camera_left;
    while (vacc >= 1.0f) { vehicles_update(&vs, &defs, NULL, NULL, NULL); ++vticks; vacc -= 1.0f; watch(); }
    reconcile(c);
}
static void event_hook_fn(campaign_t *c, const campaign_event_t *e) {
    if (e->type == CAMP_CAMERA && e->aux == CAMP_CAMERA_SET) camera_left = e->value;
    if (e->type == CAMP_OBJECT) reconcile(c);
    if (e->type != CAMP_VEHICLE) return;
    reconcile(c);
    const unsigned op = e->aux & 255u, name = e->aux >> 8;
    int vi = name == CAMP_VEH_ANY ? -1 : slot_of_name(name);
    if (op == CAMP_VEH_ENTERABLE) vehicle_set_enterable(&vs, vi, e->arg != 0);
    else if (op == CAMP_VEH_TELEPORT) {
        if (vi >= 0) vehicle_teleport(&vs, vi, c->points[e->arg].pos, c->points[e->arg].yaw, c->points[e->arg].pitch);
        if (vi >= 0 && vs.v[vi].type == POD_TYPE && name < CAMPAIGN_MAX_OBJECTS) {
            pod_t *p = &pod[name];
            p->teleports++; p->teleport = vticks; p->flag = (int)e->arg; memcpy(p->flag_pos, c->points[e->arg].pos, 12);
            note(name, 1);
        }
    } else if (op == CAMP_VEH_HOVER) vehicle_set_hover(&vs, vi, e->arg != 0);
    else if (op == CAMP_VEH_RECORDING) {
        int ticks = vi >= 0 ? vehicle_record_play(&vs, &defs, vi, (int)e->arg, (int)((uint32_t)e->value & 3u))   /* value = mode + 4 x head start (campaign.c) */ : 0;
        CHECK(vi < 0 || ticks > 0);
        if (vi >= 0 && vs.v[vi].type == POD_TYPE && name < CAMPAIGN_MAX_OBJECTS) {
            pod_t *p = &pod[name];
            p->recs++; p->rec = (int)e->arg; p->mode = (int)e->value; p->rec_ticks = ticks; p->rec_at = vticks; p->ever_played = 1;
            memcpy(p->first_pose, vs.v[vi].com, 12);
            note(name, 2);
        }
    } else if (op == CAMP_VEH_CARGO) {
        int cargo = slot_of_name(e->arg);
        if (vi >= 0 && cargo >= 0) vehicle_cargo_load(&vs, &defs, vi, cargo, (unsigned)e->value & 0xffffu);
    } else if (op == CAMP_VEH_EXIT && e->arg == CAMP_VEH_UNIT_SELF) {
        if (vi >= 0) vehicle_cargo_unload(&vs, vi);
    } else if (op == CAMP_VEH_FIRST_PERSON) {   /* CE fidelity A2: camera_set_first_person @chief, seated in intro_pod_2's "stand" seat */
        fp_calls++; fp_name = (int)name; fp_seat = (int)e->arg; fp_at = vticks; fp_alive = vi >= 0;
    } else if (op == CAMP_VEH_AIM) {            /* recording_play @chief chief_intro_cam: the aim row of (intro_pod_2, 60) */
        aim_calls++; aim_name = (int)name; aim_rec = (int)e->arg; aim_at = vticks; aim_row = vehicle_path_find(&defs, (int)name, (int)e->arg);
    } else if (op == CAMP_VEH_CAMERA) {
        if (vi >= 0 && vs.v[vi].type == POD_TYPE && name < CAMPAIGN_MAX_OBJECTS) {
            pod_t *p = &pod[name];
            p->camera_calls++; p->camera_at = vticks; p->camera_point = (int)e->arg; memcpy(p->camera_pod_pos, vs.v[vi].com, 12);
            note(name, 3);
        }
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
static int named(const campaign_t *c, const char *name) { (void)c; (void)name; return -1; }

int main(int argc, char **argv) {
    (void)named;
    if (argc < 4) { fprintf(stderr, "usage: pod_route_test <a30.dccp> <vehicles.bin> <vehpaths.bin> [lifeboat_1 lifeboat_2 lifeboat_3 intro_pod intro_pod_2 object name indices]\n"); return 2; }
    size_t vsize, psize;
    void *vblob = slurp(argv[2], &vsize), *pblob = slurp(argv[3], &psize);
    if (!vblob || !pblob || vehicles_load(&defs, vblob, vsize) != VEHICLE_LOAD_OK || vehicle_paths_load(&defs, pblob, psize) != VEHICLE_LOAD_OK) { fprintf(stderr, "cannot load the vehicle files\n"); return 2; }
    defs.seat_markers = markers;
    memset(markers, 0, sizeof(markers));
    {   /* the Pelican's cargo seat marker for mission_first's airlift (as tests/pelican_route_test.c) */
        const dcvh_type_t *t = &defs.types[PELICAN_TYPE];
        for (unsigned s = 0; s < t->seat_count; s++)
            if (vehicle_seat_hash(&defs.seats[t->first_seat + s]) == campaign_label_hash("cargo")) {
                vehicle_marker_t *m = &markers[PELICAN_TYPE * VEHICLE_MAX_SEATS + s];
                m->ok = 1; m->pos[2] = -1.2f; m->r[0] = m->r[4] = m->r[8] = 1.0f;
            }
    }
    CHECK(vehicle_type_kinematic(&defs, POD_TYPE));                                         /* the lifepod_entry moves by its paths */
    unsigned placements = 0, with_path = 0;
    for (unsigned pi = 0; pi < defs.placement_count; pi++) {
        if (defs.placements[pi].type != POD_TYPE) continue;
        ++placements;
        for (unsigned r = 0; r < defs.path_count; r++) with_path += defs.path_rows[r].name_index == defs.placements[pi].name_index;
    }
    CHECK(placements == 5 && with_path == 6);                                               /* one recording each, plus intro_pod_2's aim row of the Chief (recording 60, CE fidelity A2) */
    vehicles_init(&vs);
    campaign_t c = { 0 };
    int result = campaign_load(&c, argv[1]);
    CHECK(result == 0);
    if (result == 0) {
        c.vehicle_query = query;
        frame_hook = frame_hook_fn;
        event_hook = event_hook_fn;
        skip_cave_drive = 1;
        test_a30_route(&c);                                                                  /* the opening (cutscene_intro), then mission_first's airlift */
        /* let the airlift script run on, so every lifeboat recording ends */
        unsigned movies[3] = { 0 }, checkpoints = 0;
        float far_away[3] = { 10000, 10000, 10000 };
        for (unsigned f = 0; f < 1800; ++f) simulate_frame(&c, far_away, 1.0f / 30.0f, movies, &checkpoints);

        unsigned intro = 0, boats = 0;
        for (unsigned k = 0; k < CAMPAIGN_MAX_OBJECTS; k++) {
            const pod_t *p = &pod[k];
            if (!p->used) continue;
            CHECK(p->teleports == 1 && p->recs == 1);                                       /* the intro pods end holding (mode 0), the lifeboats delete (mode 1), checked below */
            CHECK(p->teleport <= p->rec_at);                                                 /* teleported to its flag, then the recording */
            CHECK(p->rec_ticks > 0 && p->moved > 15.0f);                                     /* and it flew: the pose left the start */
            const int is_boat = p->rec == 9 || p->rec == 8 || p->rec == 10;
            if (is_boat) {
                ++boats;
                CHECK(p->mode == 1 && p->gone_at >= p->rec_at + (unsigned long)p->rec_ticks - 4);   /* recording_play_and_delete: gone only after its recording */
                CHECK(!campaign_object_alive(&c, k, 1));
                printf("lifeboat %2u: flag %d, recording %d, %d ticks, created %lu, recording %lu, gone %lu, moved %.1f wu\n", k, p->flag, p->rec, p->rec_ticks, p->created, p->rec_at, p->gone_at, p->moved);
            } else {
                ++intro;
                CHECK(p->mode == 0 && (p->rec == 54 || p->rec == 61));
                printf("intro pod %2u: flag %d, recording %d, %d ticks, created %lu, recording %lu, moved %.1f wu, camera calls %d at %lu\n", k, p->flag, p->rec, p->rec_ticks, p->created, p->rec_at, p->moved, p->camera_calls, p->camera_at);
            }
        }
        CHECK(intro == 2 && boats == 3);
        /* the flags of the scripts: lifeboat_1 6, _3 8, _2 7; intro_pod 11, intro_pod_2 52; recordings 9, 8, 10 / 54, 61 */
        unsigned seen_flags = 0;
        for (unsigned k = 0; k < CAMPAIGN_MAX_OBJECTS; k++) {
            if (!pod[k].used) continue;
            const int f = pod[k].flag, r = pod[k].rec;
            seen_flags += (f == 6 && r == 9) + (f == 8 && r == 8) + (f == 7 && r == 10) + (f == 11 && r == 54) + (f == 52 && r == 61);
            CHECK(dist3(pod[k].first_pose, pod[k].flag_pos) < 1.0f);                         /* the path starts at the flag it was teleported to */
        }
        CHECK(seen_flags == 5);
        /* cutscene_intro: pod 1 is created, put on flag 11, plays 54, the camera follows it, it is destroyed, then pod 2 starts. Exactly the order of the script. */
        int first_intro = -1, second_intro = -1;
        for (unsigned k = 0; k < CAMPAIGN_MAX_OBJECTS; k++) { if (pod[k].used && pod[k].rec == 54) first_intro = (int)k; if (pod[k].used && pod[k].rec == 61) second_intro = (int)k; }
        CHECK(first_intro >= 0 && second_intro >= 0);
        if (first_intro >= 0 && second_intro >= 0) {
            const pod_t *a = &pod[first_intro], *b = &pod[second_intro];
            CHECK(a->camera_calls == 1 && b->camera_calls == 0);                             /* camera_set_relative names intro_pod only */
            CHECK(a->camera_at > a->rec_at + 100 && a->camera_at < a->rec_at + 328);       /* ~160 ticks after the recording starts, inside it */
            CHECK(dist3(a->camera_pod_pos, a->first_pose) > 10.0f);                          /* the pod it follows is already on its way */
            CHECK(b->created > a->rec_at && b->rec_at >= b->created);                        /* pod 2 comes after pod 1 (created and put on its flag in one script step) */
            CHECK(a->destroyed_at > a->camera_at && a->destroyed_at <= b->created);          /* intro_pod is destroyed before intro_pod_2 is made */
            CHECK(b->rec_at >= a->destroyed_at);
            printf("cutscene_intro: pod 1 recording %lu, camera on it %lu (%d ticks into its flight), destroyed %lu, pod 2 recording %lu\n", a->rec_at, a->camera_at, (int)(a->camera_at - a->rec_at), a->destroyed_at, b->rec_at);
            /* CE fidelity A2: the Chief's first person camera on intro_pod_2 seat 1 ("stand"), then his aim recording 60, both in the tick pod 2 starts its recording */
            CHECK(fp_calls == 1 && fp_name == second_intro && fp_seat == 1 && fp_alive && fp_at == b->rec_at);
            CHECK(aim_calls == 1 && aim_name == second_intro && aim_rec == 60 && aim_at == b->rec_at);
            CHECK(aim_row >= 0 && vehicle_path_ticks(&defs, aim_row) == 176);                /* chief_intro_cam: 176 ticks */
            printf("cutscene_intro: first person on pod %d seat %d at %lu, aim recording %d (path row %d)\n", fp_name, fp_seat, fp_at, aim_rec, aim_row);
        }
        campaign_free(&c);
    }
    printf("pod route: %s\n", failed ? "FAILED" : "passed");
    return failed ? 1 : 0;
}
