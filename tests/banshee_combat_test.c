/* Host test for CE fidelity F (item 12, docs/archive/feature/VEHICLES.md "Banshee combat and damage") in src/vehicle.c: the hull hit volume, the body and its depletion (the existing
 * pilot-kill -> fall path), and the AI pilot of a fighter (a live command list, the free flight over firing positions, the strafing charge, the fire hook).
 * Real files (assets_build/a30 vehicles.bin v2 + vehpaths.bin), synthetic world (a floor at z = 0, open sky above).
 *   banshee_combat_test <vehicles.bin> <vehpaths.bin>
 * vehicle.c is included, not linked. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/vehicle.c"

static int failures, checks;
#define CHECK(cond, ...) do { checks++; if (!(cond)) { failures++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static void *slurp(const char *path, size_t *size) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    *size = (size_t)ftell(f);
    fseek(f, 0, SEEK_SET);
    void *p = malloc(*size + 64);
    uintptr_t a = ((uintptr_t)p + 3) & ~(uintptr_t)3;
    if (fread((void *)a, 1, *size, f) != *size) { fclose(f); return NULL; }
    fclose(f);
    return (void *)a;
}

#define BANSHEE 1
#define WARTHOG 0
static vehicle_defs_t defs;
static vehicles_t vs;

static float floor_z = 0.0f;
static int world_traces;
static int world_trace_fn(void *ctx, const float a[3], const float b[3], float radius, vehicle_hit_t *out) {
    (void)ctx;
    world_traces++;
    const float da = a[2] - radius - floor_z, db = b[2] - radius - floor_z;
    if (!(da >= 0.0f && db < 0.0f)) return 0;
    out->fraction = da / (da - db); out->normal[0] = out->normal[1] = 0.0f; out->normal[2] = 1.0f; out->material = 0;
    return 1;
}
static const vehicle_world_t world = { world_trace_fn, NULL };
static float dist3(const float a[3], const float b[3]) { return sqrtf((a[0]-b[0])*(a[0]-b[0]) + (a[1]-b[1])*(a[1]-b[1]) + (a[2]-b[2])*(a[2]-b[2])); }

static int banshee_placement(int which) {
    int seen = 0;
    for (unsigned k = 0; k < defs.placement_count; k++) if (defs.placements[k].type == BANSHEE && seen++ == which) return (int)k;
    return -1;
}
static int slot_fn(void *user, unsigned spawn) { (void)user; return spawn == 41 ? 7 : spawn == 43 ? 9 : -1; }

/* a Banshee at `pos` facing +x, its pilot (spawn 41 -> actor slot 7) seated and bound */
static int make_banshee(int which, const float pos[3], unsigned spawn) {
    const int vi = vehicle_create(&vs, &defs, &world, banshee_placement(which), pos, (const float[3]){ 0, 0, 0 }, 0);
    const uint16_t sp = (uint16_t)spawn;
    vehicle_ride_load(&vs, &defs, vi, 1u, &sp, 1);
    vehicle_ride_bind(&vs, slot_fn, NULL);
    return vi;
}

static void test_tag_numbers(void) {
    const dcvh_type_t *t = &defs.types[BANSHEE];
    CHECK(t->vehicle_type == 5 && !(t->type_flags & DCVH_TYPE_PHYS_OLD) && defs.physics[BANSHEE].radius <= 0.0f,
          "the Banshee's physics radius is %.2f: the NEW fighter law (vehicles.c:2402)", defs.physics[BANSHEE].radius);
    CHECK(fabsf(t->body_vitality - 100.0f) < 1e-3f && t->coll_flags == 0x42u && t->child_damage_fraction == 0.0f, "coll 1455: body 100, flags 0x42, rider fraction 0");
    CHECK(t->hull_material == 7 && t->hull_body_mult == 1.0f && t->sphere_count == 11, "hull metal thick x1, 11 pathfinding spheres");
    CHECK(t->ai_destination_radius == 5.0f && t->ai_avoidance_distance == 8.0f && fabsf(t->ai_strafing_stop_range - 5.5f) < 1e-4f && t->ai_charge_repeat_time == 9.0f,
          "vehi ai numbers");
    CHECK(t->ai_fire_range == 35.0f && t->ai_combat_lo == 25.0f && t->ai_combat_hi == 50.0f && t->ai_melee_range == 17.0f, "banshee pilot actv: 35 / 25-50 / 17");
    CHECK(defs.types[WARTHOG].body_vitality == 0.0f, "the campaign Warthog has no body (indestructible, damage.c:1202)");
}

static void test_hull_ray(void) {
    vehicles_init(&vs);
    const int vi = make_banshee(0, (const float[3]){ 0, 0, 10 }, 41);
    const vehicle_t *v = &vs.v[vi];
    CHECK(vehicle_hittable(&defs, v), "a Banshee is hittable");
    float d = -1.0f, n[3];
    const float from[3] = { 20.0f, 0.0f, v->com[2] }, dir[3] = { -1.0f, 0.0f, 0.0f };
    CHECK(vehicle_hull_ray(&vs, &defs, from, dir, 100.0f, 0.0f, -1, &d, n) == vi && d > 17.0f && d < 20.0f && n[0] > 0.5f, "a shot from the front hits the nose (d %.2f, n.x %.2f)", d, n[0]);
    CHECK(vehicle_hull_ray(&vs, &defs, from, dir, 10.0f, 0.0f, -1, &d, n) == -1, "out of reach");
    CHECK(vehicle_hull_ray(&vs, &defs, from, dir, 100.0f, 0.0f, vi, &d, n) == -1, "the shooter's own vehicle is skipped");
    const float beside[3] = { 20.0f, 3.0f, v->com[2] };
    CHECK(vehicle_hull_ray(&vs, &defs, beside, dir, 100.0f, 0.0f, -1, &d, n) == -1, "3 wu to the side misses (wing tips at 1.15)");
    CHECK(vehicle_hull_ray(&vs, &defs, beside, dir, 100.0f, 2.0f, -1, &d, n) == vi, "a projectile of radius 2 grazes it");
    const float wing[3] = { 0.0f, 0.9f, 20.0f }, down[3] = { 0.0f, 0.0f, -1.0f };
    float wing_world[3];
    vehicle_model_to_world(&defs, v, (const float[3]){ 0.02f, 0.9f, 0.18f }, wing_world);
    const float above[3] = { wing_world[0], wing_world[1], 20.0f };
    CHECK(vehicle_hull_ray(&vs, &defs, above, down, 100.0f, 0.0f, -1, &d, n) == vi, "a shot from above on the wing tip hits");
    (void)wing;
    CHECK(vehicle_hull_distance(&vs, &defs, vi, v->com) == 0.0f, "the centre of mass is inside the hull");
    const float far[3] = { v->com[0], v->com[1], v->com[2] + 10.0f };
    const float hd = vehicle_hull_distance(&vs, &defs, vi, far);
    CHECK(hd > 8.0f && hd < 10.0f, "10 wu above the centre: %.2f to the hull", hd);
    int hog_placement = -1;
    for (unsigned k = 0; k < defs.placement_count && hog_placement < 0; k++) if (defs.placements[k].type == WARTHOG) hog_placement = (int)k;
    const int hog = vehicle_create(&vs, &defs, &world, hog_placement, (const float[3]){ 40, 0, 0.6f }, NULL, 0);
    CHECK(hog >= 0 && vehicle_hittable(&defs, &vs.v[hog]) && vehicle_hull_distance(&vs, &defs, hog, far) > 8.0f, "a Warthog has a hull (stops shots, passes its rider fraction) though its body vitality is 0 (damage.c :1588-1630)");
    CHECK(hog >= 0 && vehicle_damage(&vs, &defs, hog, 0.5f) == 0 && vs.v[hog].body >= 1.0f - 1e-6f, "and takes no body damage: maximum 0");
}

static void test_body(void) {
    vehicles_init(&vs);
    const int vi = make_banshee(0, (const float[3]){ 0, 0, 10 }, 41);
    vehicle_t *v = &vs.v[vi];
    CHECK(v->body == 1.0f && !(v->flags & VEH_F_DAMAGED), "a new vehicle is whole");
    CHECK(vehicle_driven(v) && vehicle_driver_actor(v) == 7, "the bound pilot drives it (actor slot 7)");
    CHECK(vehicle_damage(&vs, &defs, vi, 0.0f) == 0 && v->body == 1.0f, "no damage, no change");
    CHECK(vehicle_damage(&vs, &defs, vi, 0.4f) == 0 && fabsf(v->body - 0.6f) < 1e-6f && (v->flags & VEH_F_DAMAGED), "40 percent off");
    CHECK(vehicle_damage(&vs, &defs, vi, 0.6f) == 0 && fabsf(v->body) < 1e-6f && !(v->flags & VEH_F_DEAD), "at 0 it is not dead yet (damage.c:1362 < 0)");
    CHECK(vehicle_damage(&vs, &defs, vi, 0.01f) == 1 && (v->flags & VEH_F_DEAD), "below 0: depleted");
    CHECK(v->pilot == VEH_PILOT_LOST && vehicle_pop_pilot_kill(&vs) == vi && vehicle_pop_pilot_kill(&vs) < 0, "the pilot is lost and queued for the level to kill (unit_kill)");
    /* 53 VF1: object_deplete_body kills EVERY seated biped (damage.c:583-601), so the level is told once and asks who sits in it */
    int seated[VEHICLE_MAX_SEATS + 2], player = -1;
    CHECK(vehicle_pop_rider_kill(&vs) == vi && vehicle_pop_rider_kill(&vs) < 0, "the depleted body queues its riders' deaths once");
    CHECK(vehicle_seated(v, seated, &player) == 1 && seated[0] == 7 && player == 0, "the bound pilot (actor slot 7) is seated, the player is not");
    vehicle_t crew = *v;   /* a driver, a gunner and riders: the player at the wheel, an AI gunner, two actor riders (one twice), a cargo seat that is no actor */
    memset(crew.rider, 0, sizeof(crew.rider)); memset(crew.rider_actor, 0, sizeof(crew.rider_actor));
    crew.driver = 0; crew.gunner = 4; crew.rider[1] = 2; crew.rider_actor[1] = 6; crew.rider[2] = 2; crew.rider_actor[2] = 6; crew.rider[3] = 2; crew.rider_actor[3] = 9; crew.rider[4] = 3; crew.rider_actor[4] = 2;
    const int crew_n = vehicle_seated(&crew, seated, &player);
    CHECK(crew_n == 3 && player == 1 && seated[0] == 3 && seated[1] == 5 && seated[2] == 8, "the player, the gunner (slot 3), riders 5 and 8 once, the cargo seat skipped: %d seated %d %d %d", crew_n, seated[0], seated[1], seated[2]);
    crew.driver = VEHICLE_RESERVED_SLOT; crew.gunner = -1; memset(crew.rider, 0, sizeof(crew.rider));
    CHECK(vehicle_seated(&crew, seated, &player) == 0 && player == 0, "a reserved (not resident) driver is not an actor slot");
    CHECK(!vehicle_hittable(&defs, v) && vehicle_damage(&vs, &defs, vi, 0.5f) == 0, "a dead vehicle takes no more damage");
    float d, n[3];
    CHECK(vehicle_hull_ray(&vs, &defs, (const float[3]){ 20, 0, 10 }, (const float[3]){ -1, 0, 0 }, 100.0f, 0.0f, -1, &d, n) == -1, "nor stops shots (the wreck's hull is not modelled)");
    const float z0 = v->com[2];
    for (int k = 0; k < 120 && !v->at_rest; k++) vehicles_update(&vs, &defs, &world, NULL, NULL);
    CHECK(v->at_rest && v->com[2] < z0 - 5.0f && v->com[2] > -0.1f, "the wreck falls to the floor (fall_tick): z %.2f", v->com[2]);
    /* a row that was not made by vehicle_create (body 0, no flag) starts whole */
    vehicles_init(&vs);
    const int vj = make_banshee(1, (const float[3]){ 0, 0, 10 }, 41);
    vs.v[vj].body = 0.0f; vs.v[vj].flags &= ~VEH_F_DAMAGED;
    CHECK(vehicle_damage(&vs, &defs, vj, 0.25f) == 0 && fabsf(vs.v[vj].body - 0.75f) < 1e-6f, "an unflagged row counts from 1");
    /* #297: a scripted ship with no seated pilot (a map-start flyer on its baked path, or a hover hold) that is shot down ends the path / the hold and falls, it no longer flies on */
    for (int mode = 0; mode < 2; mode++) {
        vehicles_init(&vs);
        const int vk = make_banshee(2, (const float[3]){ 0, 0, 10 }, 41);
        vehicle_t *w = &vs.v[vk];
        w->pilot = VEH_PILOT_NONE; w->driver = -1;
        if (mode == 0) { w->path_state = VEH_PATH_PLAY; w->path_index = 1; } else w->flags |= VEH_F_HOVER;
        CHECK(vehicle_damage(&vs, &defs, vk, 1.5f) == 1 && (w->flags & VEH_F_DEAD), "a pilotless scripted ship %d is shot down", mode);
        CHECK(w->path_state == VEH_PATH_NONE && !(w->flags & VEH_F_HOVER) && w->pilot == VEH_PILOT_LOST, "its path and hold end, it is a wreck: mode %d", mode);
    }
}

/* ---- the AI pilot through a synthetic level ---- */
typedef struct { int count; vehicle_fly_atom_t atoms[8]; } list_t;
static list_t lists[8];
static int think = 1;
static float target[3];
static vehicle_fly_cand_t ring[16];
static int ring_n;
static int op_atom(void *user, int list, int index, vehicle_fly_atom_t *out) {
    (void)user;
    if (list < 0 || list > 7 || index < 0 || index >= lists[list].count) return 0;
    *out = lists[list].atoms[index];
    return 1;
}
static int op_target(void *user, int slot, float pos[3]) { (void)user; (void)slot; if (think != 1) return think; memcpy(pos, target, 12); return 1; }
static int op_positions(void *user, int slot, int engaged, vehicle_fly_cand_t *out, int max) {
    (void)user; (void)slot; (void)engaged;
    int n = ring_n < max ? ring_n : max;
    memcpy(out, ring, sizeof(ring[0]) * (size_t)n);
    return n;
}
static float op_sight(void *user, const float a[3], const float b[3]) { (void)user; (void)a; (void)b; return 1.0f; }
static const vehicle_fighter_ops_t ops = { op_atom, op_target, op_positions, op_sight, NULL };

static void go_to(list_t *l, float x, float y, float z) { vehicle_fly_atom_t a = { VEH_ATOM_GO_TO, 0, { 0, 0 }, { x, y, z }, 0 }; l->atoms[l->count++] = a; }

static void test_live_list(void) {
    vehicles_init(&vs);
    vehicle_set_fighter_ops(&ops);
    think = 0;
    memset(lists, 0, sizeof(lists));
    vehicle_fly_atom_t radius = { VEH_ATOM_SET_RADIUS, 0, { 0, 0 }, { 0, 0, 0 }, 2.0f };
    lists[0].atoms[lists[0].count++] = radius;
    go_to(&lists[0], 40, 0, 20);
    go_to(&lists[0], 40, 40, 30);
    vehicle_fly_atom_t die = { VEH_ATOM_DIE, 0, { 0, 0 }, { 0, 0, 0 }, 0 };
    lists[0].atoms[lists[0].count++] = die;
    const int vi = make_banshee(0, (const float[3]){ 0, 0, 20 }, 41);
    vehicle_t *v = &vs.v[vi];
    CHECK(vehicle_record_play(&vs, &defs, vi, VEHICLE_FIGHTER_LIST_BASE + 0, VEH_REC_PILOT_DIES) > 0 && (v->flags & VEH_F_FLY_LIST) && v->fly_mode == VEH_FLY_LIST &&
          v->path_state == VEH_PATH_NONE, "an ai_command_list of the pilot flies live, no baked path");
    float closest1 = 1e9f, closest2 = 1e9f;
    int ticks = 0;
    for (; ticks < 3000 && v->pilot == VEH_PILOT_SEATED; ticks++) {
        vehicles_update(&vs, &defs, &world, NULL, NULL);
        const float d1 = dist3(v->com, (const float[3]){ 40, 0, 20 }), d2 = dist3(v->com, (const float[3]){ 40, 40, 30 });
        if (d1 < closest1) closest1 = d1;
        if (d2 < closest2) closest2 = d2;
    }
    CHECK(closest1 <= 2.0f + 1e-3f && closest2 <= 2.0f + 1e-3f, "both points within the set radius 2 (%.2f, %.2f)", closest1, closest2);
    CHECK(v->pilot == VEH_PILOT_LOST && vehicle_pop_pilot_kill(&vs) == vi && !(v->flags & VEH_F_FLY_LIST), "`die`: the pilot dies after %d ticks", ticks);
    const float speed = sqrtf(v->vel[0] * v->vel[0] + v->vel[1] * v->vel[1] + v->vel[2] * v->vel[2]);
    CHECK(speed > 0.15f, "the ship keeps its speed (%.3f wu/tick) and falls", speed);
    /* a list with no die: at its end the pilot fights (action none -> fight / search), the ship keeps flying */
    vehicles_init(&vs);
    lists[1].count = 0;
    go_to(&lists[1], 30, 0, 20);
    const int vj = make_banshee(1, (const float[3]){ 0, 0, 20 }, 41);
    vehicle_t *w = &vs.v[vj];
    vehicle_record_play(&vs, &defs, vj, VEHICLE_FIGHTER_LIST_BASE + 1, VEH_REC_HOVER);
    for (int k = 0; k < 600 && (w->flags & VEH_F_FLY_LIST); k++) vehicles_update(&vs, &defs, &world, NULL, NULL);
    CHECK(!(w->flags & VEH_F_FLY_LIST) && w->fly_mode == VEH_FLY_FIGHT && !(w->flags & VEH_F_HOVER), "the list ended: fight mode, no hover");
    const float p0[3] = { w->com[0], w->com[1], w->com[2] };
    for (int k = 0; k < 90; k++) vehicles_update(&vs, &defs, &world, NULL, NULL);
    CHECK(dist3(p0, w->com) > 10.0f && w->speed > 0.2f, "no positions, no target: it flies on 3 wu ahead (actor_moving.c:2214), %.1f wu in 3 s", dist3(p0, w->com));
    /* no ops: the P-C4 behaviour, a baked path */
    vehicle_set_fighter_ops(NULL);
    CHECK(vehicle_fighter_command(&vs, &defs, vj, 1) == 0, "no ops, no live list");
    vehicle_set_fighter_ops(&ops);
}

static void test_baked_end_becomes_fight(void) {
    vehicles_init(&vs);
    vehicle_set_fighter_ops(NULL);
    const int vi = make_banshee(0, NULL, 41);
    vehicle_t *v = &vs.v[vi];
    const int ticks = vehicle_record_play(&vs, &defs, vi, 900, VEH_REC_HOVER);
    CHECK(ticks > 0 && v->path_state == VEH_PATH_PLAY, "the baked flight 900 plays without ops");
    vehicle_set_fighter_ops(&ops);   /* the ops arrive mid-flight: the baked path still ends it, then the pilot fights instead of hovering */
    think = 0;
    for (int k = 0; k <= ticks + 2; k++) vehicles_update(&vs, &defs, &world, NULL, NULL);
    CHECK(!(v->flags & VEH_F_HOVER) && v->fly_mode == VEH_FLY_FIGHT, "the end of a hover path of a piloted fighter is fight, not hover (was the frozen pass Banshee)");
}

static void test_fight(void) {
    vehicles_init(&vs);
    vehicle_set_fighter_ops(&ops);
    floor_z = 0.0f;
    ring_n = 12;
    for (int i = 0; i < ring_n; i++) {   /* firing positions on a circle of 30 wu around the origin, 25 wu up */
        const float a = 6.2831853f * (float)i / (float)ring_n;
        ring[i].pos[0] = 30.0f * cosf(a); ring[i].pos[1] = 30.0f * sinf(a); ring[i].pos[2] = 25.0f; ring[i].id = (int16_t)(100 + i); ring[i].pad = 0;
    }
    target[0] = target[1] = 0.0f; target[2] = 1.0f;
    think = 1;
    const int vi = make_banshee(0, (const float[3]){ -60, 0, 25 }, 41);
    vehicle_t *v = &vs.v[vi];
    float lo = 1e9f, hi = 0.0f, travelled = 0.0f, prev[3] = { v->com[0], v->com[1], v->com[2] };
    int strafes = 0, fire = 0, positions = 0, last_pos = -2, stopped = 0;
    uint8_t was_strafe = 0;
    world_traces = 0;
    for (int k = 0; k < 1800; k++) {   /* one minute */
        vehicles_update(&vs, &defs, &world, NULL, NULL);
        const float d = dist3(v->com, target);
        if (k > 300) { if (d < lo) lo = d; if (d > hi) hi = d; }
        travelled += dist3(prev, v->com); memcpy(prev, v->com, 12);
        if (v->fly_mode == VEH_FLY_STRAFE && !was_strafe) strafes++;
        was_strafe = v->fly_mode == VEH_FLY_STRAFE;
        if (v->fly_pos != last_pos && v->fly_pos >= 0) positions++;
        last_pos = v->fly_pos;
        float tp[3], dot;
        if (vehicle_fighter_wants_fire(&vs, &defs, vi, tp, &dot)) fire++;
        if (sqrtf(v->vel[0] * v->vel[0] + v->vel[1] * v->vel[1] + v->vel[2] * v->vel[2]) < 0.05f && k > 60) stopped++;
    }
    CHECK(v->fly_mode == VEH_FLY_FIGHT || v->fly_mode == VEH_FLY_STRAFE, "AI flown");
    CHECK(travelled > 300.0f && stopped == 0, "it never hovers: %.0f wu in a minute, %d slow ticks", travelled, stopped);
    CHECK(positions >= 3, "it moves between firing positions (%d choices)", positions);
    CHECK(strafes >= 2, "strafing runs every ai_charge_repeat_time (%d in a minute)", strafes);
    /* actions.c:2468-2474: a run ends at the weapon's range (35 wu, the accept radius of action_charge.c:773), never at the 5.5 wu stop range: no ram (her b18 report) */
    CHECK(lo > 20.0f && hi < 80.0f, "runs break off at weapon range, never ram, within the 80 wu driver range (%.1f .. %.1f)", lo, hi);
    CHECK(fire > 300, "the fire hook says yes while the target is within 35 wu (%d ticks)", fire);
    CHECK(v->com[2] > 0.5f, "never through the floor (z %.2f)", v->com[2]);
    printf("  fight: %.0f wu travelled, %d positions, %d strafes, %d fire ticks, %.1f world traces a tick\n", travelled, positions, strafes, fire, world_traces / 1800.0f);
    CHECK(world_traces < 1800 * 3, "trace cost: %d world traces in 1800 ticks", world_traces);
    /* the pilot does not think (dormant): no input, the ship slows to a hover */
    think = -1;
    for (int k = 0; k < 120; k++) vehicles_update(&vs, &defs, &world, NULL, NULL);
    CHECK(v->speed == 0.0f && fabsf(v->vel[0]) + fabsf(v->vel[1]) + fabsf(v->vel[2]) < 1e-4f, "a pilot who does not think gives no input: it slows to a stop");
    float tp[3], dot;
    CHECK(!vehicle_fighter_wants_fire(&vs, &defs, vi, tp, &dot), "and does not fire");
    /* out of range: no fire */
    think = 1;
    target[0] = 500.0f;
    CHECK(!vehicle_fighter_wants_fire(&vs, &defs, vi, tp, &dot), "a target 500 wu away is out of the 35 wu firing range");
    /* vehicle_hover holds it */
    vehicle_set_hover(&vs, vi, 1);
    const float h[3] = { v->com[0], v->com[1], v->com[2] };
    for (int k = 0; k < 30; k++) vehicles_update(&vs, &defs, &world, NULL, NULL);
    CHECK(dist3(h, v->com) == 0.0f, "vehicle_hover: flag 1 holds the ship");
    vehicle_set_hover(&vs, vi, 0);
    /* two fighters never take the same position */
    vehicles_init(&vs);
    target[0] = 0.0f;
    const int a = make_banshee(0, (const float[3]){ -60, 0, 25 }, 41), b = make_banshee(1, (const float[3]){ -60, 5, 25 }, 43);
    int same = 0;
    for (int k = 0; k < 600; k++) { vehicles_update(&vs, &defs, &world, NULL, NULL); if (vs.v[a].fly_pos >= 0 && vs.v[a].fly_pos == vs.v[b].fly_pos && vs.v[a].fly_mode == VEH_FLY_FIGHT && vs.v[b].fly_mode == VEH_FLY_FIGHT) same++; }
    CHECK(same == 0, "two pilots of an encounter never share a position (%d ticks)", same);
    vehicle_set_fighter_ops(NULL);
}

/* The real a30 lists (tests/test_banshee.py writes them from campaign/inventory.json): pass_banshee_1 from its flag (the start of baked flight 900) flies lz_banshee_1 live,
 * flies on freely, then lz_banshee_3 live from wherever it is: every point within the list's radius, the pilot dies at the end. Lines: L index | R radius | G x y z | D. */
static void test_real_lists(const char *path) {
    FILE *f = fopen(path, "r");
    if (!f) { printf("  no lists file: real flight skipped\n"); return; }
    memset(lists, 0, sizeof(lists));
    char kind[4];
    int cur = -1;
    float x, y, z;
    while (fscanf(f, "%3s", kind) == 1) {
        if (kind[0] == 'L') { if (fscanf(f, "%d", &cur) != 1 || cur < 0 || cur > 7) cur = -1; }
        else if (kind[0] == 'R' && fscanf(f, "%f", &x) == 1 && cur >= 0) { vehicle_fly_atom_t a = { VEH_ATOM_SET_RADIUS, 0, { 0, 0 }, { 0, 0, 0 }, x }; lists[cur].atoms[lists[cur].count++] = a; }
        else if (kind[0] == 'G' && fscanf(f, "%f %f %f", &x, &y, &z) == 3 && cur >= 0) go_to(&lists[cur], x, y, z);
        else if (kind[0] == 'D' && cur >= 0) { vehicle_fly_atom_t a = { VEH_ATOM_DIE, 0, { 0, 0 }, { 0, 0, 0 }, 0 }; lists[cur].atoms[lists[cur].count++] = a; }
    }
    fclose(f);
    vehicles_init(&vs);
    vehicle_set_fighter_ops(&ops);
    think = 0; ring_n = 0; floor_z = -1000.0f;
    const int pl = banshee_placement(0);
    const int row = vehicle_path_find(&defs, defs.placements[pl].name_index, 900);
    CHECK(row >= 0 && lists[0].count == 1 && lists[2].count == 6, "the inputs (row %d, lists %d / %d atoms)", row, lists[0].count, lists[2].count);
    if (row < 0) return;
    float start[3];
    vehicle_path_start(&defs, row, start);
    const int vi = make_banshee(0, start, 41);
    vehicle_t *v = &vs.v[vi];
    CHECK(vehicle_record_play(&vs, &defs, vi, 900, VEH_REC_HOVER) > 0 && v->fly_mode == VEH_FLY_LIST, "lz_banshee_1 flies live");
    int ticks = 0;
    for (; ticks < 3600 && (v->flags & VEH_F_FLY_LIST); ticks++) vehicles_update(&vs, &defs, &world, NULL, NULL);
    const float *p1 = lists[0].atoms[0].point;
    CHECK(!(v->flags & VEH_F_FLY_LIST) && dist3(v->com, p1) < 1.0f, "lz_banshee_1 reached in %d ticks (%.2f wu off; the P-C4 bake took about 390)", ticks, dist3(v->com, p1));
    for (int k = 0; k < 300; k++) vehicles_update(&vs, &defs, &world, NULL, NULL);
    CHECK(v->fly_mode == VEH_FLY_FIGHT && dist3(v->com, p1) > 20.0f, "then it keeps flying (%.1f wu on), no hover", dist3(v->com, p1));
    CHECK(vehicle_record_play(&vs, &defs, vi, 902, VEH_REC_PILOT_DIES) > 0 && v->fly_mode == VEH_FLY_LIST, "lz_banshee_3 from wherever it is, live");
    float closest[4] = { 1e9f, 1e9f, 1e9f, 1e9f };
    for (ticks = 0; ticks < 7200 && v->pilot == VEH_PILOT_SEATED; ticks++) {
        vehicles_update(&vs, &defs, &world, NULL, NULL);
        for (int k = 0; k < 4; k++) { const float d = dist3(v->com, lists[2].atoms[1 + k].point); if (d < closest[k]) closest[k] = d; }
    }
    CHECK(closest[0] <= 2.01f && closest[1] <= 2.01f && closest[2] <= 2.01f && closest[3] <= 2.01f, "the four waypoints within radius 2 (%.2f %.2f %.2f %.2f)",
          closest[0], closest[1], closest[2], closest[3]);
    CHECK(v->pilot == VEH_PILOT_LOST && vehicle_pop_pilot_kill(&vs) == vi, "the pilot dies at the end (%d ticks)", ticks);
    /* #297 (her a30 boot 2026-11-13: "shot down they crash then fly away like nothing happened"): an lz Banshee flying lz_banshee_1 is shot down; the script's next
     * (ai_command_list lz_banshee/pilot_1 lz_banshee_3) finds no live pilot (fighter_ai_flown: dead / LOST) and fell through to the BAKED path of list 902, which replays
     * kinematically: the wreck flew on. A dead ship takes no recording (damage.c:1362 object_deplete_body: no seat power), it keeps falling. */
    {
        floor_z = -1000.0f;
        vehicle_delete(&vs, vi);   /* the same placement again (one vehicle a placement) */
        const int wi = make_banshee(0, start, 41);
        vehicle_t *w = &vs.v[wi];
        CHECK(vehicle_record_play(&vs, &defs, wi, 900, VEH_REC_HOVER) > 0, "a second lz Banshee flies lz_banshee_1");
        for (int k = 0; k < 120; k++) vehicles_update(&vs, &defs, &world, NULL, NULL);
        CHECK(vehicle_damage(&vs, &defs, wi, 1.5f) == 1 && (w->flags & VEH_F_DEAD) && w->pilot == VEH_PILOT_LOST, "shot down: dead, pilot lost");
        const float shot_z = w->com[2];
        const int played = vehicle_record_play(&vs, &defs, wi, 902, VEH_REC_PILOT_DIES);
        CHECK(played == 0 && w->path_state == VEH_PATH_NONE && !(w->flags & (VEH_F_FLY_LIST | VEH_F_HOVER)), "the wreck takes no lz_banshee_3 (played %d, path %d)", played, w->path_state);
        vehicle_set_hover(&vs, wi, 1);
        CHECK(!(w->flags & VEH_F_HOVER), "nor a hover hold");
        for (int k = 0; k < 90; k++) vehicles_update(&vs, &defs, &world, NULL, NULL);
        CHECK(w->com[2] < shot_z - 1.0f && w->pilot == VEH_PILOT_LOST && w->path_state == VEH_PATH_NONE, "it falls (%.1f -> %.1f wu)", shot_z, w->com[2]);
    }
    floor_z = 0.0f;
    vehicle_set_fighter_ops(NULL);
}

int main(int argc, char **argv) {
    if (argc < 3) { printf("usage: banshee_combat_test <vehicles.bin> <vehpaths.bin> [lists.txt]\n"); return 2; }
    size_t vsize, psize;
    void *vblob = slurp(argv[1], &vsize), *pblob = slurp(argv[2], &psize);
    if (!vblob || !pblob || vehicles_load(&defs, vblob, vsize) != VEHICLE_LOAD_OK || vehicle_paths_load(&defs, pblob, psize) != VEHICLE_LOAD_OK) { printf("cannot load the inputs\n"); return 2; }
    test_tag_numbers();
    test_hull_ray();
    test_body();
    test_live_list();
    test_baked_end_becomes_fight();
    test_fight();
    if (argc > 3) test_real_lists(argv[3]);
    printf("%d checks, %d failures\n", checks, failures);
    printf(failures ? "FAILED\n" : "ok\n");
    return failures ? 1 : 0;
}
