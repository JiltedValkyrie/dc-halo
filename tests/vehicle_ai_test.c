/* Host test for the AI ground driver (VEHICLES P4, src/vehicle_ai.c): the driver kinds, actor_move_calculate_movement against hand computed OpenCE
 * numbers, the Warthog's driver that never drives, and a Ghost (the alien scout solver of G1) driven by its AI driver to a point.
 *   vehicle_ai_test <vehicles.bin, v3, with a Warthog and a Ghost row (tests/test_vehicle_ai.py packs one from assets_build/b30)>
 * vehicle.c and vehicle_ai.c are included, not linked; the world is the synthetic floor of tests/vehicle_ghost_test.c. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/vehicle.c"
#include "../src/vehicle_ai.c"

static int failures, checks;
#define CHECK(cond, ...) do { checks++; if (!(cond)) { failures++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)
#define NEAR(a, b, e) (fabsf((a) - (b)) <= (e))

static int w_trace(void *ctx, const float a[3], const float b[3], float radius, vehicle_hit_t *out) {
    (void)ctx;
    const float s0 = a[2] - radius, s1 = b[2] - radius;   /* the floor z = 0 */
    out->fraction = 1.0f;
    if (s0 < 0.0f || s1 >= 0.0f) return 0;
    out->fraction = s0 / (s0 - s1);
    out->normal[0] = out->normal[1] = 0.0f; out->normal[2] = 1.0f; out->material = VEHICLE_MATERIAL_NONE;
    return 1;
}
static vehicle_world_t world = { w_trace, NULL };
static vehicle_defs_t defs;
static vehicles_t vs;
static vehicle_control_t ctl[VEHICLE_MAX];
static int ghost_type = -1, ghost_placement = -1, hog_type = -1, hog_placement = -1, fighter_type = -1;

/* ---- the kinds (actors.c :1588-1636) ---- */
static void test_kinds(void) {
    dcvh_type_t t;
    memset(&t, 0, sizeof(t));
    t.vehicle_flags = 3281u;  CHECK(vehicle_ai_driver_kind(&t) == VAI_DRIVER_UNKNOWN, "Warthog 3281 (bit 11 only): unknown, a passenger");
    t.vehicle_flags = 10693u; CHECK(vehicle_ai_driver_kind(&t) == VAI_DRIVER_NONDIRECTIONAL_GROUND, "Ghost 10693 (bits 8, 11, 13): nondirectional ground");
    t.vehicle_flags = 10437u; CHECK(vehicle_ai_driver_kind(&t) == VAI_DRIVER_NONDIRECTIONAL_GROUND, "Wraith 10437 (bits 11, 13): nondirectional ground");
    t.vehicle_flags = (1u << 8) | (1u << 11) | (1u << 12); CHECK(vehicle_ai_driver_kind(&t) == VAI_DRIVER_DIRECTIONAL_FLYING, "Banshee bits 8, 11, 12: directional flying");
    t.vehicle_flags = (1u << 11) | (1u << 13) | (1u << 14); CHECK(vehicle_ai_driver_kind(&t) == VAI_DRIVER_HOVERING_GROUND, "bits 11, 13, 14: hovering ground");
    t.vehicle_flags = (1u << 13) | (1u << 14); CHECK(vehicle_ai_driver_kind(&t) == VAI_DRIVER_UNKNOWN, "no bit 11: unknown");
    CHECK(vehicle_ai_driver_kind(&defs.types[hog_type]) == VAI_DRIVER_UNKNOWN, "the built Warthog row: unknown (flags %u)", (unsigned)defs.types[hog_type].vehicle_flags);
    CHECK(vehicle_ai_driver_kind(&defs.types[ghost_type]) == VAI_DRIVER_NONDIRECTIONAL_GROUND, "the built Ghost row: nondirectional ground");
    if (fighter_type >= 0) CHECK(vehicle_ai_driver_kind(&defs.types[fighter_type]) == VAI_DRIVER_DIRECTIONAL_FLYING, "the built Banshee row: directional flying");
}

/* ---- actor_move_calculate_movement, hand computed ---- */
static vehicle_ai_tag_t ghost_tag(void) {
    vehicle_ai_tag_t t;
    memset(&t, 0, sizeof(t));
    t.sideslip = 6.0f; t.destination_radius = 1.5f; t.max_fwd = 0.225f; t.accel = 0.005f;   /* the Ghost's vehi (b40, halotags) */
    return t;
}
static vehicle_ai_in_t at_origin(float dx, float dy) {
    vehicle_ai_in_t in;
    memset(&in, 0, sizeof(in));
    in.facing[0] = 1.0f; in.up[2] = 1.0f; in.up_k = 1.0f; in.hover = 1.0f;
    in.has_destination = 1; in.destination[0] = dx; in.destination[1] = dy;
    return in;
}

static void test_math(void) {
    vehicle_ai_tag_t tag = ghost_tag();
    vehicle_ai_state_t st = { 0.0f };
    vehicle_ai_out_t o;
    vehicle_ai_in_t in = at_origin(20.0f, 0.0f);
    vehicle_ai_move(VAI_DRIVER_NONDIRECTIONAL_GROUND, &tag, &in, &st, &o);
    CHECK(o.moving && !o.free_movement && NEAR(o.throttle[0], 1.0f, 1e-6f) && o.throttle[1] == 0.0f && NEAR(o.facing[0], 1.0f, 1e-6f),
          "20 wu ahead: forward, throttle 1 (%f %f)", o.throttle[0], o.throttle[1]);
    in = at_origin(20.0f, 20.0f);   /* 45 degrees off: facing_dot 0.7071 < cos 30 = 0.8660 (:2641): no throttle, face it exactly */
    vehicle_ai_move(VAI_DRIVER_NONDIRECTIONAL_GROUND, &tag, &in, &st, &o);
    CHECK(o.throttle[0] == 0.0f && o.throttle[1] == 0.0f && o.thwarted && o.face_exactly && NEAR(o.facing[0], 0.70710678f, 1e-5f) && NEAR(o.facing[1], 0.70710678f, 1e-5f),
          "45 degrees off beyond the sideslip: turn first (%f %f, facing %f %f)", o.throttle[0], o.throttle[1], o.facing[0], o.facing[1]);
    in = at_origin(0.0f, 4.0f);     /* inside ai_sideslip_distance 6: free movement, facing kept, strafe left (+j) */
    vehicle_ai_move(VAI_DRIVER_NONDIRECTIONAL_GROUND, &tag, &in, &st, &o);
    CHECK(o.free_movement && NEAR(o.throttle[0], 0.0f, 1e-6f) && NEAR(o.throttle[1], 1.0f, 1e-6f) && NEAR(o.facing[0], 1.0f, 1e-6f),
          "4 wu to the left: sidestep, throttle (0, 1) (%f %f)", o.throttle[0], o.throttle[1]);
    in = at_origin(-3.0f, 0.0f);    /* behind, inside the sideslip: free reverse */
    vehicle_ai_move(VAI_DRIVER_NONDIRECTIONAL_GROUND, &tag, &in, &st, &o);
    CHECK(NEAR(o.throttle[0], -1.0f, 1e-6f) && NEAR(o.throttle[1], 0.0f, 1e-6f), "3 wu behind: free reverse (%f %f)", o.throttle[0], o.throttle[1]);
    in = at_origin(0.0f, 4.0f);     /* aiming at a target at 45 degrees: facing = the aim, not within 30 degrees of the current facing: no throttle (:2641) */
    in.has_aim = 1; in.aim[0] = 10.0f; in.aim[1] = 10.0f;
    vehicle_ai_move(VAI_DRIVER_NONDIRECTIONAL_GROUND, &tag, &in, &st, &o);
    CHECK(o.throttle[0] == 0.0f && NEAR(o.facing[0], 0.70710678f, 1e-5f) && NEAR(o.facing[1], 0.70710678f, 1e-5f), "aim 45 degrees off: turn to it first");
    in.facing[0] = 0.70710678f; in.facing[1] = 0.70710678f;   /* already facing it: the movement in its own frame, (0.7071, 0.7071) */
    vehicle_ai_move(VAI_DRIVER_NONDIRECTIONAL_GROUND, &tag, &in, &st, &o);
    CHECK(NEAR(o.throttle[0], 0.70710678f, 1e-5f) && NEAR(o.throttle[1], 0.70710678f, 1e-5f), "facing the aim: free throttle (%f %f) = (0.7071, 0.7071)", o.throttle[0], o.throttle[1]);
    /* the stopping distances (:1110, :2650-2675): Ghost max 0.225, accel 0.005; at 0.2 wu/tick the current stop is 0.04 / 0.01 = 4 wu, the maximum
     * (0.225^2 - 0.04) / 0.01 + 0.225^2 / 0.01 = 1.0625 + 5.0625 = 6.125 wu > 4, so 3 wu ahead the throttle is 0; at 0.1 the stop is 1 wu: full throttle */
    in = at_origin(3.0f, 0.0f); in.forward_speed = 0.2f;
    vehicle_ai_move(VAI_DRIVER_NONDIRECTIONAL_GROUND, &tag, &in, &st, &o);
    CHECK(o.throttle[0] == 0.0f, "3 wu ahead at 0.2 wu/tick: inside the 4 wu stop, throttle 0 (%f)", o.throttle[0]);
    in.forward_speed = 0.1f;
    vehicle_ai_move(VAI_DRIVER_NONDIRECTIONAL_GROUND, &tag, &in, &st, &o);
    CHECK(NEAR(o.throttle[0], 1.0f, 1e-6f), "3 wu ahead at 0.1 wu/tick: 1 wu stop, full throttle (%f)", o.throttle[0]);
    in = at_origin(1.2f, 0.0f);     /* within ai_destination_radius 1.5: complete */
    vehicle_ai_move(VAI_DRIVER_NONDIRECTIONAL_GROUND, &tag, &in, &st, &o);
    CHECK(o.complete && !o.moving, "1.2 wu away: inside the 1.5 wu destination radius, complete");
    vehicle_ai_move(VAI_DRIVER_UNKNOWN, &tag, &in, &st, &o);
    CHECK(!o.moving && o.throttle[0] == 0.0f && o.throttle[1] == 0.0f, "an unknown driver never moves");
    vehicle_ai_move(VAI_DRIVER_DEPARTURE_FIRST, &tag, &in, &st, &o);
    CHECK(!o.moving && o.throttle[0] == 0.0f, "a departure kind nobody implemented: no movement");
    /* hovering ground: airborne, no movement; tipped over (hover < 0.7, up.k < 0.8): drive 3 wu along the up vector's ground direction */
    in = at_origin(20.0f, 0.0f); in.airborne_ticks = 3;
    vehicle_ai_move(VAI_DRIVER_HOVERING_GROUND, &tag, &in, &st, &o);
    CHECK(!o.moving && o.allow_jump, "hovering ground, airborne: no movement, jump allowed");
    in = at_origin(20.0f, 0.0f); in.hover = 0.5f; in.up[0] = 0.0f; in.up[1] = 0.6f; in.up[2] = 0.8f; in.up_k = 0.6f;
    vehicle_ai_move(VAI_DRIVER_HOVERING_GROUND, &tag, &in, &st, &o);
    CHECK(o.moving && !o.free_movement && NEAR(o.facing[1], 1.0f, 1e-5f) && o.throttle[0] == 0.0f, "hovering ground tipped: it turns toward its up (+y), 90 degrees: no throttle yet");

    /* the steering clamp and the oversteer hold (:2725-2826) on synthetic numbers (the Ghost and the Wraith have 0: no clamp) */
    vehicle_ai_tag_t s = tag;
    s.sideslip = 0.0f; s.steering_max = 0.5f; s.oversteer_lo = 0.1f; s.oversteer_hi = 0.3f;
    st.oversteer = 0.0f;
    in = at_origin(0.0f, 20.0f);    /* 90 degrees: thwarted (face exactly), steering PIN(pi/2, 0, 0.5) = 0.5, oversteer set to MIN(0.5, 0.3) = 0.3 */
    vehicle_ai_move(VAI_DRIVER_NONDIRECTIONAL_GROUND, &s, &in, &st, &o);
    CHECK(NEAR(o.facing[0], cosf(0.5f), 0.01f) && NEAR(o.facing[1], sinf(0.5f), 0.01f) && NEAR(st.oversteer, 0.3f, 1e-6f),
          "steering clamped to 0.5 rad (facing %f %f), oversteer 0.3 (%f)", o.facing[0], o.facing[1], st.oversteer);
    in = at_origin(20.0f * cosf(0.2f), 20.0f * sinf(0.2f));   /* 0.2 rad: below the held 0.3, above the lower bound 0.1: steer 0.3 */
    vehicle_ai_move(VAI_DRIVER_NONDIRECTIONAL_GROUND, &s, &in, &st, &o);
    /* tolerance 0.01 rad: the angle is shz_acosf, SH4ZAM's polynomial (about 0.005 rad off on the host and the SH4) */
    CHECK(NEAR(atan2f(o.facing[1], o.facing[0]), 0.3f, 0.01f) && NEAR(o.throttle[0], 1.0f, 1e-6f), "0.2 rad off with oversteer 0.3 held: steer 0.3 (%f)", atan2f(o.facing[1], o.facing[0]));
    in = at_origin(20.0f * cosf(0.05f), 20.0f * sinf(0.05f)); /* below the lower bound: the hold clears, steer the real 0.05 */
    vehicle_ai_move(VAI_DRIVER_NONDIRECTIONAL_GROUND, &s, &in, &st, &o);
    CHECK(st.oversteer == 0.0f && NEAR(atan2f(o.facing[1], o.facing[0]), 0.05f, 0.01f), "0.05 rad: oversteer cleared (%f), steer 0.05", st.oversteer);
    s.throttle_max = 0.5f;          /* ai throttle maximum (the Scorpion's 0.5) scales the throttle */
    in = at_origin(20.0f, 0.0f);
    vehicle_ai_move(VAI_DRIVER_NONDIRECTIONAL_GROUND, &s, &in, &st, &o);
    CHECK(NEAR(o.throttle[0], 0.5f, 1e-6f), "ai throttle maximum 0.5: throttle 0.5 (%f)", o.throttle[0]);
}

/* ---- the frame on the real rows ---- */
static int spawn(int placement, float x, float y) {
    float pos[3] = { x, y, 0.0f }, rot[3] = { 0.0f, 0.0f, 0.0f };
    int vi = vehicle_create(&vs, &defs, &world, placement, pos, rot, 0);
    CHECK(vi >= 0, "vehicle_create %d", vi);
    return vi < 0 ? 0 : vi;
}
static int seat_actor(int vi, int slot) {
    const int seat = vehicle_driver_seat(&defs, vs.v[vi].type);
    return seat >= 0 && vehicle_enter_actor(&vs, &defs, vi, seat, slot);
}

static void test_warthog_never_driven(void) {
    vehicles_init(&vs); vehicle_ai_reset(); memset(ctl, 0, sizeof(ctl));
    int vi = spawn(hog_placement, 0.0f, 0.0f);
    CHECK(seat_actor(vi, 4), "a marine in the Warthog's driver seat");
    CHECK(vehicle_driver_actor(&vs.v[vi]) == 4, "the driver is actor 4");
    float far[3] = { 30.0f, 0.0f, 0.0f };
    vehicle_ai_go_to(&vs, vi, far);
    vehicle_ai_frame(&vs, &defs, NULL, &world, ctl);
    const vehicle_control_t *c = &ctl[vi];
    CHECK(c->throttle_i == 0.0f && c->throttle_j == 0.0f && c->facing[0] == 0.0f && c->facing[1] == 0.0f && c->facing[2] == 0.0f && c->flags == 0,
          "the Warthog's AI driver writes no control (OpenCE: unknown kind, a passenger)");
}

static void test_ghost_drives_to_a_point(void) {
    vehicles_init(&vs); vehicle_ai_reset(); memset(ctl, 0, sizeof(ctl));
    int vi = spawn(ghost_placement, 0.0f, 0.0f);
    CHECK(seat_actor(vi, 2), "an elite in the Ghost's driver seat");
    CHECK(vs.v[vi].driver == 3 && vs.v[vi].gunner == 3, "the Ghost's driver seat makes it the gunner too (units.c :8348-8395)");
    const float goal[3] = { 25.0f, 12.0f, 0.0f };
    vehicle_ai_go_to(&vs, vi, goal);
    int reached = -1, worst = 0;
    float closest = 1.0e9f;
    for (int i = 0; i < 900; i++) {
        memset(ctl, 0, sizeof(ctl));
        vehicle_ai_frame(&vs, &defs, NULL, &world, ctl);
        int n = vehicles_update(&vs, &defs, &world, ctl, NULL);
        if (n > worst) worst = n;
        const float dx = vs.v[vi].com[0] - goal[0], dy = vs.v[vi].com[1] - goal[1], d = sqrtf(dx * dx + dy * dy);
        if (d < closest) closest = d;
        if (reached < 0 && vehicle_ai_driver(vi)->arrived) reached = i;
    }
    const vehicle_t *v = &vs.v[vi];
    const float dx = v->com[0] - goal[0], dy = v->com[1] - goal[1], d = sqrtf(dx * dx + dy * dy), speed = sqrtf(v->vel[0] * v->vel[0] + v->vel[1] * v->vel[1]);
    CHECK(reached > 0, "the driver arrives (tick %d)", reached);
    CHECK(d < 1.5f + 1.0f, "it stops near the destination radius: %.2f wu from the point at the end (closest %.2f)", d, closest);
    CHECK(speed < 0.01f, "and stays (speed %.4f)", speed);
    CHECK(worst <= 10, "the Ghost still makes at most 10 traces a tick (%d)", worst);
    printf("  drive to (25, 12): arrived at tick %d, end %.2f wu from the point (closest %.2f), speed %.4f, worst %d traces a tick\n", reached, d, closest, speed, worst);

    /* a point inside the sideslip (6 wu), to the left: the Ghost slides without turning */
    vehicles_init(&vs); vehicle_ai_reset();
    vi = spawn(ghost_placement, 0.0f, 0.0f);
    seat_actor(vi, 2);
    for (int i = 0; i < 90; i++) { memset(ctl, 0, sizeof(ctl)); vehicles_update(&vs, &defs, &world, ctl, NULL); }   /* power up (2 s) at rest */
    const float side[3] = { 0.0f, 5.0f, 0.0f };
    vehicle_ai_go_to(&vs, vi, side);
    float max_yaw = 0.0f;
    for (int i = 0; i < 240; i++) {
        memset(ctl, 0, sizeof(ctl));
        vehicle_ai_frame(&vs, &defs, NULL, &world, ctl);
        vehicles_update(&vs, &defs, &world, ctl, NULL);
        const float yaw = fabsf(atan2f(vs.v[vi].forward[1], vs.v[vi].forward[0]));
        if (yaw > max_yaw) max_yaw = yaw;
    }
    CHECK(vehicle_ai_driver(vi)->arrived, "the sidestep arrives");
    CHECK(max_yaw < 0.1f, "without turning (largest yaw %.3f rad)", max_yaw);
    /* actor_get_stopping_distances reads the FORWARD speed only (:1130-1133), so a sidestep gets no stopping throttle: it slides at full throttle to the
     * 1.5 wu radius and coasts on from there (the scout's drive brakes at 0.005 wu/tick^2): it ends past the point, never as far as v^2 / 2a = 5 wu */
    CHECK(vs.v[vi].com[1] > 3.5f && vs.v[vi].com[1] < 5.0f + 5.0f, "at y %.2f", vs.v[vi].com[1]);
    printf("  sidestep to (0, 5): y %.2f, largest yaw %.3f rad\n", vs.v[vi].com[1], max_yaw);
}

static int hook(void *user, const vehicle_t *v, int kind) { (void)user; (void)v; (void)kind; return VAI_DRIVER_DEPARTURE_FIRST; }
static void test_kind_hook(void) {
    vehicles_init(&vs); vehicle_ai_reset(); memset(ctl, 0, sizeof(ctl));
    int vi = spawn(ghost_placement, 0.0f, 0.0f);
    seat_actor(vi, 2);
    CHECK(vehicle_ai_kind_of(&defs, &vs.v[vi]) == VAI_DRIVER_NONDIRECTIONAL_GROUND, "no hook: the OpenCE kind");
    vehicle_ai_set_kind_hook(hook, NULL);
    const float goal[3] = { 20.0f, 0.0f, 0.0f };
    vehicle_ai_go_to(&vs, vi, goal);
    vehicle_ai_frame(&vs, &defs, NULL, &world, ctl);
    CHECK(ctl[vi].throttle_i == 0.0f && ctl[vi].facing[0] == 0.0f, "a hook's departure kind with no driver behind it leaves the control alone");
    vehicle_ai_set_kind_hook(NULL, NULL);
    CHECK(defs.drivers != NULL && NEAR(defs.drivers[ghost_type].sideslip, 6.0f, 1e-6f), "the v3 driver row of the Ghost: sideslip 6 wu");
}

int main(int argc, char **argv) {
    if (argc < 2) { printf("usage: vehicle_ai_test <vehicles.bin v3>\n"); return 2; }
    FILE *f = fopen(argv[1], "rb");
    if (!f) { printf("cannot open %s\n", argv[1]); return 2; }
    fseek(f, 0, SEEK_END);
    size_t size = (size_t)ftell(f);
    fseek(f, 0, SEEK_SET);
    void *blob = malloc(size + 16);
    if (fread(blob, 1, size, f) != size) return 2;
    fclose(f);
    int r = vehicles_load(&defs, blob, size);
    if (r != VEHICLE_LOAD_OK) { printf("load failed %d\n", r); return 2; }
    for (unsigned i = 0; i < defs.type_count; i++) {
        if (defs.types[i].vehicle_type == DCVH_VEHICLE_ALIEN_SCOUT && ghost_type < 0) ghost_type = (int)i;
        if (defs.types[i].vehicle_type == DCVH_VEHICLE_HUMAN_JEEP && hog_type < 0 && vehicle_type_simulated(&defs.types[i])) hog_type = (int)i;
        if (defs.types[i].vehicle_type == DCVH_VEHICLE_ALIEN_FIGHTER && fighter_type < 0 && (defs.types[i].vehicle_flags & VAI_FLAG_DRIVER_ENABLE)) fighter_type = (int)i;
    }
    for (unsigned i = 0; i < defs.placement_count; i++) {
        if ((int)defs.placements[i].type == ghost_type && ghost_placement < 0) ghost_placement = (int)i;
        if ((int)defs.placements[i].type == hog_type && hog_placement < 0) hog_placement = (int)i;
    }
    if (ghost_placement < 0 || hog_placement < 0) { printf("need a Ghost and a Warthog placement\n"); return 2; }
    printf("vehicle_ai_test on %s: Ghost type %d, Warthog type %d, Banshee type %d\n", argv[1], ghost_type, hog_type, fighter_type);
    vehicle_ai_reset();
    test_kinds();
    test_math();
    test_warthog_never_driven();
    test_ghost_drives_to_a_point();
    test_kind_hook();
    printf("%d checks, %d failures\n", checks, failures);
    printf(failures ? "FAILED\n" : "ok\n");
    return failures ? 1 : 0;
}
