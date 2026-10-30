/* Host test (dc-halo-vehicles, overnight 2026-10-30): a compiled campaign package driven through ONE vehicle section with the REAL vehicle table (src/vehicle.c over the built
 * assets_build/<map>/vehicles.bin), the way src/level.c vehicles_reconcile makes and keeps the vehicles:
 *   c40_route_test <map.dccp> <vehicles.bin> <script> <volume> <name index> <bsp> <frames> [--expect-absent]
 * It includes tests/campaign_test.c (its host driver and simulate_frame) and adds a frame hook and an event hook as tests/banshee_route_test.c does. The script (a dormant
 * track, e.g. c40's e7_c) is woken, the player stands in its trigger volume, the structure BSP the game would have loaded is forced to <bsp> every frame, and the route is run for
 * <frames> 30 Hz frames. Proves: the compiled script's object_create reaches the vehicle table (CAMP_OBJECT -> vehicle_placement_alive), the placement's bsp_mask holds <bsp> so the
 * vehicle EXISTS there (the c40 platform Banshee bug: no bit, never made), and the player can then enter its driver seat (vehicle_enter) and leave it (vehicle_exit_request).
 * --expect-absent inverts the first part (a BSP the mask does not hold: nothing is made), the control of the test. */
#include <stdarg.h>
#define main campaign_test_main
#include "campaign_test.c"
#undef main
#include "../src/vehicle.c"

static vehicle_defs_t defs;
static vehicles_t vs;
static vehicle_marker_t markers[8 * VEHICLE_MAX_SEATS];
static int force_bsp, target_name;
static float fixed_pos[3], run_pos[3];   /* where the player stands; a CAMP_TELEPORT of the opening moves run_pos, the frame hook puts it back */
static unsigned long vticks, created_at;
static float vacc;
static int world_none(void *ctx, const float a[3], const float b[3], float radius, vehicle_hit_t *out) { (void)ctx; (void)a; (void)b; (void)radius; (void)out; return 0; }
static const vehicle_world_t world = { world_none, NULL };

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
    c->state.bsp = (uint32_t)force_bsp;
    for (unsigned pi = 0; pi < defs.placement_count; pi++) {
        const dcvh_placement_t *pl = &defs.placements[pi];
        if (pl->name_index != target_name) continue;   /* the route watches one vehicle; the rest of the table is the real one but not created here */
        const int in_bsp = pl->bsp_mask != 0xFFFF && (pl->bsp_mask >> force_bsp & 1);
        const int live = vehicle_find_placement(&vs, (int)pi);
        const int want = in_bsp && alive(c, pi);
        if (!want && live >= 0) vehicle_destroy(&vs, live);
        if (want && live < 0 && vehicle_create(&vs, &defs, &world, (int)pi, NULL, NULL, 0) >= 0 && !created_at) created_at = vticks + 1;
    }
}
static void frame_hook_fn(campaign_t *c, float dt) {
    memcpy(run_pos, fixed_pos, sizeof(run_pos));
    reconcile(c);
    vacc += dt * 30.0f;
    while (vacc >= 1.0f) { ++vticks; vacc -= 1.0f; }
}
static void event_hook_fn(campaign_t *c, const campaign_event_t *e) {
    if (e->type == CAMP_OBJECT) { if (getenv("C40_DEBUG")) printf("CAMP_OBJECT arg %u aux %u value %g\n", (unsigned)e->arg, (unsigned)e->aux, (double)e->value); reconcile(c); }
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

int main(int argc, char **argv) {
    if (argc < 8) { fprintf(stderr, "usage: c40_route_test <map.dccp> <vehicles.bin> <script> <volume> <name index> <bsp> <frames> [--expect-absent]\n"); return 2; }
    const int expect_absent = argc > 8 && !strcmp(argv[8], "--expect-absent");
    target_name = atoi(argv[5]); force_bsp = atoi(argv[6]);
    const unsigned frames = (unsigned)atoi(argv[7]);
    size_t vsize;
    void *vblob = slurp(argv[2], &vsize);
    if (!vblob || vehicles_load(&defs, vblob, vsize) != VEHICLE_LOAD_OK) { fprintf(stderr, "cannot load vehicles.bin\n"); return 2; }
    defs.seat_markers = markers;
    memset(markers, 0, sizeof(markers));
    vehicles_init(&vs);
    campaign_t c = { 0 };
    int result = campaign_load(&c, argv[1]);
    CHECK(result == 0);
    if (result == 0) {
        c.vehicle_query = NULL;
        frame_hook = frame_hook_fn;
        event_hook = event_hook_fn;
        const unsigned t = a30_track(&c, argv[3]);
        CHECK(t != CAMPAIGN_NONE);
        if (t != CAMPAIGN_NONE) {
            c.state.dormant[t >> 5] &= ~(1u << (t & 31));                              /* wake the dormant script */
            if ((c.tracks[t].gate & CAMPAIGN_TRACK_GATE_MASK) > c.state.stage) c.state.stage = c.tracks[t].gate & CAMPAIGN_TRACK_GATE_MASK;   /* and reach its stage gate (the mission progress the earlier route would have made) */
        }
        float *pos = fixed_pos;
        unsigned found = 0;
        for (unsigned k = 0; k < c.volume_count; k++) {
            if (strncmp(c.volumes[k].name, argv[4], 32)) continue;
            found = 1;
            const campaign_volume_t *v = &c.volumes[k];
            for (int a = 0; a < 3; a++) pos[a] = v->origin[a] + v->basis[a] * v->extent[0] * 0.5f + v->basis[3 + a] * v->extent[1] * 0.5f + v->basis[6 + a] * v->extent[2] * 0.5f;
        }
        CHECK(found);
        if (getenv("C40_DEBUG")) for (unsigned k = 0; k < c.volume_count; k++) if (!strncmp(c.volumes[k].name, argv[4], 32)) printf("volume %s origin %.1f %.1f %.1f ext %.1f %.1f %.1f pos %.1f %.1f %.1f contains %d\n", c.volumes[k].name, (double)c.volumes[k].origin[0], (double)c.volumes[k].origin[1], (double)c.volumes[k].origin[2], (double)c.volumes[k].extent[0], (double)c.volumes[k].extent[1], (double)c.volumes[k].extent[2], (double)pos[0], (double)pos[1], (double)pos[2], campaign_contains(&c.volumes[k], pos));
        if (getenv("C40_DEBUG") && t != CAMPAIGN_NONE) for (unsigned k = 0; k < 4; k++) { const campaign_instruction_t *in = &c.instructions[c.tracks[t].start + k]; printf("ins %u: op %u a %u b %u c %u value %g\n", k, in->op, in->a, in->b, in->c, (double)in->value); }
        if (getenv("C40_DEBUG") && t != CAMPAIGN_NONE) for (unsigned k = 0; k < 3; k++) { const campaign_predicate_t *pr = &c.predicates[c.instructions[c.tracks[t].start].a + k]; printf("pred %u: op %u arg %u value %g\n", k, pr->op, pr->arg, (double)pr->value); }
        unsigned movies[3] = { 0 }, checkpoints = 0;
        for (unsigned f = 0; f < frames; ++f) {
            ++sim_frames; simulate_frame(&c, run_pos, 1.0f / 30.0f, movies, &checkpoints);
            if (getenv("C40_DEBUG") && t != CAMPAIGN_NONE && f % 100 == 0) printf("absent %d vol73 %d pos %.1f %.1f %.1f; ", c.player_absent, campaign_contains(c.volumes + 73, c.position), (double)c.position[0], (double)c.position[1], (double)c.position[2]);
            if (getenv("C40_DEBUG") && t != CAMPAIGN_NONE && f % 100 == 0) printf("frame %u: track %u pc %u (start %u count %u) wait %.1f dormant %u stage %u gate %u status %u\n", f, t, (unsigned)c.state.pc[t], (unsigned)c.tracks[t].start, (unsigned)c.tracks[t].count, (double)c.state.wait[t], (unsigned)(c.state.dormant[t >> 5] >> (t & 31) & 1u), (unsigned)c.state.stage, (unsigned)(c.tracks[t].gate & CAMPAIGN_TRACK_GATE_MASK), (unsigned)c.state.status);
        }
        const int vi = slot_of_name((uint32_t)target_name);
        if (expect_absent) {
            CHECK(vi < 0);
            printf("c40 route (control): name %d absent in bsp %d after %u frames\n", target_name, force_bsp, frames);
        } else {
            CHECK(vi >= 0);
            if (vi >= 0) {
                const vehicle_t *veh = &vs.v[vi];
                const dcvh_type_t *ty = &defs.types[veh->type];
                const int seat = vehicle_driver_seat(&defs, (int)veh->type);
                CHECK(seat >= 0 && seat < (int)ty->seat_count);
                if (seat < 0 || seat >= (int)ty->seat_count) { campaign_free(&c); printf("c40 route: FAILED\n"); return 1; }
                const dcvh_seat_t *st = &defs.seats[ty->first_seat + (unsigned)seat];
                CHECK(created_at > 0);                                                  /* made by a script event, not before (the python runner checks the script's own delay) */
                CHECK(!(st->flags & DCVH_SEAT_NOT_ENTERABLE));                         /* the Chief has the enter clip */
                CHECK(vehicle_player_seat(veh) < 0);
                CHECK(vehicle_enter(&vs, &defs, vi, seat, 10) != 0);                    /* unit_enter_seat for the player */
                CHECK(vehicle_player_seat(&vs.v[vi]) == seat);
                CHECK(vehicle_enter(&vs, &defs, vi, seat, 10) == 0);                    /* a second entry is refused: the player is seated */
                for (int k = 0; k < 12; k++) vehicles_update(&vs, &defs, &world, NULL, NULL);   /* the enter clip runs out (10 ticks) */
                CHECK(vehicle_exit_request(&vs, vi, 0) != 0);                           /* unit_try_and_exit_seat */
                printf("c40 route: name %d made at tick %lu in bsp %d (type %u, seat %d '%s'), entered and left by the player\n", target_name, created_at, force_bsp, veh->type, seat, st->label);
            }
        }
        campaign_free(&c);
    }
    printf("c40 route: %s\n", failed ? "FAILED" : "passed");
    return failed ? 1 : 0;
}
