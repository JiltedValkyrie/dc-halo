/* Host test for the AI ground driver (VEHICLES P4, src/vehicle_ai.c): the driver kinds, actor_move_calculate_movement against hand computed OpenCE
 * numbers, the Warthog's driver that never drives, and a Ghost (the alien scout solver of G1) driven by its AI driver to a point. HOGDRV (Halo: DCE DEPARTURE, FIREFIGHT /
 * OUTPOST only): the campaign leaves the kind hook NULL, the directional ground driver's math, its stuck recovery, the engaged goal, a Warthog slalom on the real
 * solver, circling with a gunner, the P1 eviction of a bot driver, and a bot's control replayed as the player's giving the same state (the same sound and effects).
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

static int hook(void *user, const vehicle_t *v, int kind) { (void)user; (void)v; (void)kind; return VAI_DRIVER_DEPARTURE_FIRST + 1; }   /* past the one implemented */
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

/* ---- Halo: DCE DEPARTURE, the directional ground driver (FIREFIGHT / OUTPOST only) ---- */
static void test_campaign_hook_null(void) {
    CHECK(vehicle_ai_kind_hook() == NULL, "the campaign path installs no kind hook (NULL at start)");
    vehicles_init(&vs); vehicle_ai_reset();
    int vi = spawn(hog_placement, 0.0f, 0.0f);
    seat_actor(vi, 4);
    CHECK(vehicle_ai_kind_of(&defs, &vs.v[vi]) == VAI_DRIVER_UNKNOWN, "no hook: the Warthog's driver is OpenCE's unknown (actors.c :1588-1636)");
    vehicle_ai_set_kind_hook(vehicle_ai_dce_kind_hook, &defs);
    CHECK(vehicle_ai_kind_of(&defs, &vs.v[vi]) == VAI_DRIVER_DCE_DIRECTIONAL_GROUND, "FIREFIGHT's hook: the Warthog's bot driver drives (the departure kind)");
    int gi = spawn(ghost_placement, 0.0f, 20.0f);
    CHECK(vehicle_ai_kind_of(&defs, &vs.v[gi]) == VAI_DRIVER_NONDIRECTIONAL_GROUND, "FIREFIGHT's hook keeps the Ghost's OpenCE kind");
    vehicle_ai_set_kind_hook(NULL, NULL);
    CHECK(vehicle_ai_kind_hook() == NULL && vehicle_ai_kind_of(&defs, &vs.v[vi]) == VAI_DRIVER_UNKNOWN, "the hook removed: unknown again");
}

static vehicle_ai_tag_t hog_tag(void) {
    vehicle_ai_tag_t t;
    vehicle_ai_tag_of(&defs, (unsigned)hog_type, &t);
    return t;
}
static vehicle_ai_in_t hog_at(float x, float y, float fx, float fy, float gx, float gy) {
    vehicle_ai_in_t in;
    memset(&in, 0, sizeof(in));
    in.position[0] = x; in.position[1] = y; in.position[2] = 1.0f;
    in.facing[0] = fx; in.facing[1] = fy; in.up[2] = 1.0f; in.up_k = 1.0f;
    in.has_destination = 1; in.destination[0] = gx; in.destination[1] = gy;
    return in;
}

static void test_dir_math(void) {
    const vehicle_ai_tag_t tag = hog_tag();
    const float max_rev = defs.types[hog_type].max_rev;
    vehicle_ai_dir_state_t st;
    vehicle_ai_out_t o;
    int traces = 0;
    memset(&st, 0, sizeof(st)); st.cand = st.traced = -1;
    vehicle_ai_in_t in = hog_at(0, 0, 1, 0, 40, 0);
    vehicle_ai_move_directional(&tag, max_rev, &in, &st, NULL, &o, &traces);
    CHECK(o.moving && o.throttle[0] > 0.0f && NEAR(o.facing[0], 1.0f, 1e-3f), "40 wu ahead: forward, no steering (%f, facing %f %f)", o.throttle[0], o.facing[0], o.facing[1]);
    CHECK(o.throttle[0] <= VAI_DIR_RISE * tag.max_fwd + 1e-6f, "from rest the throttle rises at most VAI_DIR_RISE a tick (%f)", o.throttle[0]);
    memset(&st, 0, sizeof(st)); st.cand = st.traced = -1;
    in = hog_at(0, 0, 1, 0, 0, 30);   /* 90 degrees left, far: a left arc, the steering clamped to the maximum */
    vehicle_ai_move_directional(&tag, max_rev, &in, &st, NULL, &o, &traces);
    CHECK(st.left && st.arc > 0.0f && NEAR(atan2f(o.facing[1], o.facing[0]), VAI_DIR_MAX_STEER, 0.01f), "goal to the left: a forward left arc at the steering limit (arc %f, steer %f)",
          st.arc, atan2f(o.facing[1], o.facing[0]));
    memset(&st, 0, sizeof(st)); st.cand = st.traced = -1;
    in = hog_at(0, 0, 1, 0, 0, -30);
    vehicle_ai_move_directional(&tag, max_rev, &in, &st, NULL, &o, &traces);
    CHECK(!st.left && NEAR(atan2f(o.facing[1], o.facing[0]), -VAI_DIR_MAX_STEER, 0.01f), "goal to the right: the right circle, steering right");
    /* reverse when the goal is behind and close; turn round when it is far */
    memset(&st, 0, sizeof(st)); st.cand = st.traced = -1;
    in = hog_at(0, 0, 1, 0, -7, 0);
    vehicle_ai_move_directional(&tag, max_rev, &in, &st, NULL, &o, &traces);
    CHECK(st.arc < 0.0f && o.throttle[0] < 0.0f, "7 wu behind: a reverse arc, throttle back (arc %f, throttle %f)", st.arc, o.throttle[0]);
    memset(&st, 0, sizeof(st)); st.cand = st.traced = -1;
    in = hog_at(0, 0, 1, 0, -60, 0);
    vehicle_ai_move_directional(&tag, max_rev, &in, &st, NULL, &o, &traces);
    CHECK(st.arc > 0.0f && o.throttle[0] >= 0.0f, "60 wu behind: turn round forward (arc %f, throttle %f)", st.arc, o.throttle[0]);
    /* arrival */
    in = hog_at(0, 0, 1, 0, 1.0f, 0);
    vehicle_ai_move_directional(&tag, max_rev, &in, &st, NULL, &o, &traces);
    CHECK(o.complete && !o.moving && o.throttle[0] == 0.0f, "1 wu from the goal: inside the 1.75 wu destination radius, complete");
    /* the speed loop brakes: near the goal at top speed the throttle is below zero */
    memset(&st, 0, sizeof(st)); st.cand = st.traced = -1;
    in = hog_at(0, 0, 1, 0, 4.0f, 0); in.forward_speed = tag.max_fwd; in.velocity[0] = tag.max_fwd;
    st.last_throttle = 1.0f;
    vehicle_ai_move_directional(&tag, max_rev, &in, &st, NULL, &o, &traces);
    CHECK(o.throttle[0] < 0.0f, "4 wu from the goal at top speed: the speed loop brakes (%f)", o.throttle[0]);
    in.keep_moving = 1;
    memset(&st, 0, sizeof(st)); st.cand = st.traced = -1; st.last_throttle = 1.0f;
    vehicle_ai_move_directional(&tag, max_rev, &in, &st, NULL, &o, &traces);
    CHECK(o.throttle[0] > 0.0f, "keep moving (a gunner aboard, H2 vehicle_fight): no slow down at the goal (%f)", o.throttle[0]);
    CHECK(traces == 0, "no world: no ray (%d)", traces);
}

static void test_dir_stuck_recovery(void) {
    const vehicle_ai_tag_t tag = hog_tag();
    const float max_rev = defs.types[hog_type].max_rev;
    vehicle_ai_dir_state_t st;
    vehicle_ai_out_t o;
    int traces = 0, recover_at = -1, back = 0, after = 0;
    memset(&st, 0, sizeof(st)); st.cand = st.traced = -1;
    for (int i = 0; i < 200; i++) {   /* the hog pushes against something: it does not move, its throttle stays up */
        vehicle_ai_in_t in = hog_at(0, 0, 1, 0, 40, 10);
        vehicle_ai_move_directional(&tag, max_rev, &in, &st, NULL, &o, &traces);
        if (recover_at < 0 && st.recover_ticks) recover_at = i;
        if (recover_at >= 0 && i > recover_at && i <= recover_at + VAI_DIR_RECOVER_TICKS) back += o.throttle[0] < 0.0f;
        if (recover_at >= 0 && i == recover_at + VAI_DIR_RECOVER_TICKS + 3) after = o.throttle[0] > 0.0f;
    }
    CHECK(recover_at >= VAI_DIR_STUCK_TICKS && recover_at < VAI_DIR_STUCK_TICKS + 30, "stuck after 2 s of no movement (tick %d)", recover_at);
    CHECK(back == VAI_DIR_RECOVER_TICKS, "it reverses for the recovery (%d ticks of %d)", back, VAI_DIR_RECOVER_TICKS);
    CHECK(after, "then it drives forward again (a replan)");
    vehicle_ai_in_t in = hog_at(0, 0, 1, 0, 40, 10);
    st.recover_ticks = 10; st.recover_dir = -1;
    vehicle_ai_move_directional(&tag, max_rev, &in, &st, NULL, &o, &traces);
    CHECK(o.throttle[0] < 0.0f && atan2f(o.facing[1], o.facing[0]) < 0.0f, "reversing with the goal to the left: the facing goes right (the wheels left, vehicle.c inverts in reverse), the nose swings to the goal");
}

static void test_dir_engage_goal(void) {
    const float tgt[3] = { 0, 0, 0 }, com[3] = { 20, 0, 1 }, fwd[3] = { 0, 1, 0 };
    float g[3];
    int keep = 0;
    CHECK(vehicle_ai_dir_engage_goal(com, fwd, tgt, 1, g, &keep) == 1 && keep, "a gunner aboard: circle the target");
    const float r = sqrtf(g[0] * g[0] + g[1] * g[1]);
    CHECK(NEAR(r, 20.0f, 0.01f) && g[1] > 0.0f, "on the 20 wu ring, ahead in the sense it drives (%f %f)", g[0], g[1]);
    CHECK(vehicle_ai_dir_engage_goal(com, fwd, tgt, 0, g, &keep) == 0 && !keep, "alone at 20 wu: hold at range");
    const float far[3] = { 40, 0, 1 }, near[3] = { 5, 0, 1 };
    CHECK(vehicle_ai_dir_engage_goal(far, fwd, tgt, 0, g, &keep) == 1 && NEAR(g[0], VAI_DIR_ORBIT_MAX, 0.01f), "alone at 40 wu: close to 25 wu (%f)", g[0]);
    CHECK(vehicle_ai_dir_engage_goal(near, fwd, tgt, 0, g, &keep) == 1 && NEAR(g[0], VAI_DIR_ORBIT_MIN, 0.01f), "alone at 5 wu: back off to 12 wu (%f)", g[0]);
}

/* the hog drives a slalom of goals on the real Warthog solver and stops at the radius of the last */
static void test_hog_slalom(void) {
    vehicles_init(&vs); vehicle_ai_reset(); memset(ctl, 0, sizeof(ctl));
    vehicle_ai_set_kind_hook(vehicle_ai_dce_kind_hook, &defs);
    int vi = spawn(hog_placement, 0.0f, 0.0f);
    CHECK(seat_actor(vi, 4), "a bot in the Warthog's driver seat");
    const float goals[5][3] = { { 30, 8, 0 }, { 55, -8, 0 }, { 80, 8, 0 }, { 80, 40, 0 }, { 50, 40, 0 } };
    int worst_ai = 0, total_ticks = 0, ok = 1;
    for (int k = 0; k < 5; k++) {
        vehicle_ai_go_to(&vs, vi, goals[k]);
        int reached = -1;
        for (int i = 0; i < 1200 && reached < 0; i++) {
            memset(ctl, 0, sizeof(ctl));
            const int n = vehicle_ai_frame(&vs, &defs, NULL, &world, ctl);
            if (n > worst_ai) worst_ai = n;
            vehicles_update(&vs, &defs, &world, ctl, NULL);
            total_ticks++;
            if (vehicle_ai_driver(vi)->arrived) reached = i;
        }
        const float dx = vs.v[vi].com[0] - goals[k][0], dy = vs.v[vi].com[1] - goals[k][1];
        printf("  slalom goal %d (%.0f, %.0f): reached at tick %d, %.2f wu off, speed %.3f\n", k, goals[k][0], goals[k][1], reached, sqrtf(dx * dx + dy * dy),
               sqrtf(vs.v[vi].vel[0] * vs.v[vi].vel[0] + vs.v[vi].vel[1] * vs.v[vi].vel[1]));
        if (reached < 0) ok = 0;
        CHECK(reached >= 0, "slalom goal %d reached", k);
    }
    for (int i = 0; i < 240; i++) { memset(ctl, 0, sizeof(ctl)); vehicle_ai_frame(&vs, &defs, NULL, &world, ctl); vehicles_update(&vs, &defs, &world, ctl, NULL); }
    const vehicle_t *v = &vs.v[vi];
    const float dx = v->com[0] - goals[4][0], dy = v->com[1] - goals[4][1], d = sqrtf(dx * dx + dy * dy), speed = sqrtf(v->vel[0] * v->vel[0] + v->vel[1] * v->vel[1]);
    CHECK(ok && d < defs.types[hog_type].ai_destination_radius + 1.5f, "it stops near the last goal's radius: %.2f wu (radius %.2f)", d, defs.types[hog_type].ai_destination_radius);
    CHECK(speed < 0.01f, "and stays (speed %.4f)", speed);
    CHECK(v->up[2] > 0.9f, "upright (up.k %.3f)", v->up[2]);
    CHECK(worst_ai <= 1, "the driver casts at most one ray a tick (%d)", worst_ai);
    printf("  slalom: %d ticks for 5 goals, the end %.2f wu from the last, speed %.4f\n", total_ticks, d, speed);
    vehicle_ai_set_kind_hook(NULL, NULL);
}

/* a gunner aboard and a target, no firing positions (the FIREFIGHT arena): the driver keeps circling */
static int ops_target(void *user, int slot, float pos[3]) { (void)user; (void)slot; pos[0] = 60.0f; pos[1] = 0.0f; pos[2] = 1.0f; return 1; }
static void test_hog_circles_with_gunner(void) {
    vehicles_init(&vs); vehicle_ai_reset(); memset(ctl, 0, sizeof(ctl));
    vehicle_ai_set_kind_hook(vehicle_ai_dce_kind_hook, &defs);
    int vi = spawn(hog_placement, 0.0f, 0.0f);
    seat_actor(vi, 4);
    int gunner_seat = -1;
    const dcvh_type_t *t = &defs.types[hog_type];
    for (int s = 0; s < t->seat_count; s++) if (defs.seats[t->first_seat + s].flags & DCVH_SEAT_GUNNER) gunner_seat = s;
    CHECK(gunner_seat >= 0 && vehicle_enter_actor(&vs, &defs, vi, gunner_seat, 6), "a bot in the gunner seat");
    vehicle_fighter_ops_t ops = { NULL, ops_target, NULL, NULL, NULL };
    float min_r = 1e9f, max_r = 0.0f, path = 0.0f;
    for (int i = 0; i < 1500; i++) {
        memset(ctl, 0, sizeof(ctl));
        vehicle_ai_frame(&vs, &defs, &ops, &world, ctl);
        const float x0 = vs.v[vi].com[0], y0 = vs.v[vi].com[1];
        vehicles_update(&vs, &defs, &world, ctl, NULL);
        path += sqrtf((vs.v[vi].com[0] - x0) * (vs.v[vi].com[0] - x0) + (vs.v[vi].com[1] - y0) * (vs.v[vi].com[1] - y0));
        if (i > 600) {
            const float r = sqrtf((vs.v[vi].com[0] - 60.0f) * (vs.v[vi].com[0] - 60.0f) + vs.v[vi].com[1] * vs.v[vi].com[1]);
            if (r < min_r) min_r = r;
            if (r > max_r) max_r = r;
        }
    }
    CHECK(min_r > VAI_DIR_ORBIT_MIN - 6.0f && max_r < VAI_DIR_ORBIT_MAX + 25.0f, "it circles the target at range (%.1f .. %.1f wu)", min_r, max_r);
    CHECK(path > 100.0f, "and keeps moving (%.0f wu in 50 s)", path);
    printf("  circling with a gunner: %.1f .. %.1f wu from the target, %.0f wu driven\n", min_r, max_r, path);
    /* the player evicts the bot driver to drive (9c P1): the eviction stimulus reaches the bot's seat */
    const int ds = vehicle_driver_seat(&defs, hog_type);
    CHECK(vehicle_evict_request(&vs, vi, ds) && (vs.v[vi].evict & (1u << ds)), "P1: the player can evict the bot driver of the departure kind");
    vehicle_ai_set_kind_hook(NULL, NULL);
}

/* the arena's barrier for the driver (vehicle_fighter_ops_t.clamp_goal): a target near the edge puts the orbit goal (12..25 wu from it) outside a ring, and the hog drove at the wall for good */
#define BORDER_R 20.0f
static int border_target(void *user, int slot, float pos[3]) { (void)user; (void)slot; pos[0] = 17.0f; pos[1] = 0.0f; pos[2] = 1.0f; return 1; }
static int border_clamped;
static void border_clamp(void *user, float goal[3]) {
    (void)user;
    const float d = sqrtf(goal[0] * goal[0] + goal[1] * goal[1]);
    if (d > BORDER_R) { goal[0] *= BORDER_R / d; goal[1] *= BORDER_R / d; border_clamped++; }
}
static float border_run(int clamp, int *goal_outside) {
    vehicles_init(&vs); vehicle_ai_reset(); memset(ctl, 0, sizeof(ctl)); border_clamped = 0; *goal_outside = 0;
    vehicle_ai_set_kind_hook(vehicle_ai_dce_kind_hook, &defs);
    int vi = spawn(hog_placement, 0.0f, 0.0f);
    seat_actor(vi, 4);
    int gunner_seat = -1;
    const dcvh_type_t *t = &defs.types[hog_type];
    for (int s = 0; s < t->seat_count; s++) if (defs.seats[t->first_seat + s].flags & DCVH_SEAT_GUNNER) gunner_seat = s;
    vehicle_enter_actor(&vs, &defs, vi, gunner_seat, 6);
    vehicle_fighter_ops_t ops = { NULL, border_target, NULL, NULL, NULL };
    vehicle_ai_set_goal_clamp(clamp ? border_clamp : NULL, NULL);
    float far = 0.0f;
    for (int i = 0; i < 1500; i++) {
        memset(ctl, 0, sizeof(ctl));
        vehicle_ai_frame(&vs, &defs, &ops, &world, ctl);
        const vehicle_ai_driver_t *d = vehicle_ai_driver(vi);
        if (d->has_goal && sqrtf(d->goal[0] * d->goal[0] + d->goal[1] * d->goal[1]) > BORDER_R + 0.01f) (*goal_outside)++;
        vehicles_update(&vs, &defs, &world, ctl, NULL);
        const float r = sqrtf(vs.v[vi].com[0] * vs.v[vi].com[0] + vs.v[vi].com[1] * vs.v[vi].com[1]);
        if (r > far) far = r;
    }
    vehicle_ai_set_kind_hook(NULL, NULL);
    vehicle_ai_set_goal_clamp(NULL, NULL);
    return far;
}
static void test_driver_goal_stays_inside_the_border(void) {
    int outside_free = 0, outside_clamped = 0;
    const float far_free = border_run(0, &outside_free);
    const float far_clamped = border_run(1, &outside_clamped);
    printf("  border: without the hook %d ticks with a goal outside (hog out to %.1f wu); with it %d (out to %.1f wu, %d goals moved)\n", outside_free, far_free, outside_clamped, far_clamped, border_clamped);
    CHECK(outside_free > 100, "without the hook the orbit goal is outside the ring for most of the run (%d ticks): the bug", outside_free);
    CHECK(outside_clamped == 0 && border_clamped > 100, "with the hook the driver's goal is never outside (%d ticks outside, %d goals moved)", outside_clamped, border_clamped);
    CHECK(far_clamped < BORDER_R + 3.0f, "and the hog stays inside the ring plus its own length (%.1f wu)", far_clamped);
}

/* the same control from a bot or from the player gives the same vehicle state, so the same sound (vehsound_sample reads only the type and vehicle_t: speed,
 * seat power, velocity, forward, flags, airborne ticks) and the same tyre slip / suspension events (matfx, footstep_vehicle, vehsound_play_shot) */
#define REPLAY_TICKS 600
static vehicle_control_t replay[REPLAY_TICKS];
static void test_bot_and_player_same_state(void) {
    vehicles_init(&vs); vehicle_ai_reset(); memset(ctl, 0, sizeof(ctl));
    vehicle_ai_set_kind_hook(vehicle_ai_dce_kind_hook, &defs);
    vehicle_slip_event_t se; vehicle_sound_event_t so;
    while (vehicle_pop_slip_event(&se)) {}
    while (vehicle_pop_sound_event(&so)) {}
    int vi = spawn(hog_placement, 0.0f, 0.0f);
    seat_actor(vi, 4);
    const float goal[3] = { 25.0f, 20.0f, 0.0f };
    vehicle_ai_go_to(&vs, vi, goal);
    static vehicle_t bot_state[REPLAY_TICKS];
    int bot_slips = 0, bot_sounds = 0;
    for (int i = 0; i < REPLAY_TICKS; i++) {
        memset(ctl, 0, sizeof(ctl));
        vehicle_ai_frame(&vs, &defs, NULL, &world, ctl);
        replay[i] = ctl[vi];
        vehicles_update(&vs, &defs, &world, ctl, NULL);
        bot_state[i] = vs.v[vi];
        while (vehicle_pop_slip_event(&se)) bot_slips++;
        while (vehicle_pop_sound_event(&so)) bot_sounds++;
    }
    vehicle_ai_set_kind_hook(NULL, NULL);
    vehicles_init(&vs); vehicle_ai_reset();
    vi = spawn(hog_placement, 0.0f, 0.0f);
    const int ds = vehicle_driver_seat(&defs, hog_type);
    vs.v[vi].rider[ds] = 1; vs.v[vi].driver = 0; vehicle_wake(&vs, vi);   /* the player at the wheel (vehicle_enter's end state) */
    int same = 1, player_slips = 0, player_sounds = 0, first_diff = -1;
    for (int i = 0; i < REPLAY_TICKS; i++) {
        memset(ctl, 0, sizeof(ctl));
        ctl[vi] = replay[i];
        vehicles_update(&vs, &defs, &world, ctl, NULL);
        const vehicle_t *a = &bot_state[i], *b = &vs.v[vi];
        if (memcmp(a->com, b->com, 12) || memcmp(a->vel, b->vel, 12) || memcmp(a->forward, b->forward, 12) || a->speed != b->speed || a->slide != b->slide ||
            a->seat_power[0] != b->seat_power[0] || a->flags != b->flags || a->airborne_ticks != b->airborne_ticks) { if (first_diff < 0) first_diff = i; same = 0; }
        while (vehicle_pop_slip_event(&se)) player_slips++;
        while (vehicle_pop_sound_event(&so)) player_sounds++;
    }
    CHECK(same, "a bot's control replayed as the player's gives the same vehicle state every tick (first difference at tick %d)", first_diff);
    CHECK(bot_slips == player_slips && bot_sounds == player_sounds, "and the same slip (%d / %d) and sound (%d / %d) events", bot_slips, player_slips, bot_sounds, player_sounds);
    printf("  bot vs player replay: %d ticks identical, %d slip and %d sound events each\n", REPLAY_TICKS, bot_slips, bot_sounds);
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
    test_campaign_hook_null();   /* first: nothing has installed a hook yet */
    test_kinds();
    test_math();
    test_warthog_never_driven();
    test_ghost_drives_to_a_point();
    test_kind_hook();
    test_dir_math();
    test_dir_stuck_recovery();
    test_dir_engage_goal();
    test_hog_slalom();
    test_hog_circles_with_gunner();
    test_driver_goal_stays_inside_the_border();
    test_bot_and_player_same_state();
    printf("%d checks, %d failures\n", checks, failures);
    printf(failures ? "FAILED\n" : "ok\n");
    return failures ? 1 : 0;
}
