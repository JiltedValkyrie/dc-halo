/* Host test for src/vehicle.c (vehicles spec P-B2): the Warthog solver on a synthetic flat / slope / wall world.
 *   vehicle_test <vehicles.bin> [label]
 * vehicle.c is included, not linked, so the static seek rules and the rotation helper can be checked directly. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/vehicle.c"

static int failures, checks;
#define CHECK(cond, ...) do { checks++; if (!(cond)) { failures++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

/* ---- the synthetic world: a union of solid half-spaces {p . n < d}; a sphere of `radius` sweeps against each ---- */
typedef struct { float n[3], d; uint8_t material; } plane_t;
static plane_t planes[4];
static int nplanes;
static long trace_count;

static int w_trace(void *ctx, const float a[3], const float b[3], float radius, vehicle_hit_t *out) {
    (void)ctx;
    trace_count++;
    float best = 1.0f;
    int hit = 0;
    for (int i = 0; i < nplanes; i++) {
        const plane_t *p = &planes[i];
        float s0 = a[0] * p->n[0] + a[1] * p->n[1] + a[2] * p->n[2] - p->d - radius;
        float s1 = b[0] * p->n[0] + b[1] * p->n[1] + b[2] * p->n[2] - p->d - radius;
        float f;
        if (s0 < 0.0f) continue;                       /* starts inside solid: the port's coll_trace reports no hit (hull(): all_solid) */
        if (s1 < 0.0f) f = s0 / (s0 - s1);
        else continue;
        if (f < best || !hit) {
            if (f >= best && hit) continue;
            best = f; hit = 1;
            memcpy(out->normal, p->n, 12); out->material = p->material;
        }
    }
    out->fraction = hit ? best : 1.0f;
    return hit;
}
static vehicle_world_t world = { w_trace, NULL };

static void set_floor(uint8_t material) {
    nplanes = 1;
    planes[0] = (plane_t){ { 0, 0, 1 }, 0.0f, material };
}
static void add_wall(float x) { planes[nplanes++] = (plane_t){ { -1, 0, 0 }, -x, 0 }; }
static void add_ramp(float x0, float degrees) {
    float s = sinf(degrees * 3.14159265f / 180.0f), c = cosf(degrees * 3.14159265f / 180.0f);
    planes[nplanes++] = (plane_t){ { -s, 0, c }, -s * x0, 0 };
}

static vehicle_defs_t defs;
static void *blob;
static vehicles_t vs;
static vehicle_control_t ctl[VEHICLE_MAX];

static float yaw_of(const vehicle_t *v) { return atan2f(v->forward[1], v->forward[0]); }
static float speed_of(const vehicle_t *v) { return sqrtf(v->vel[0] * v->vel[0] + v->vel[1] * v->vel[1] + v->vel[2] * v->vel[2]); }
static int finite_vehicle(const vehicle_t *v) {
    const float *a[] = { v->com, v->forward, v->up, v->vel, v->ang };
    for (int k = 0; k < 5; k++) for (int j = 0; j < 3; j++) if (!isfinite(a[k][j])) return 0;
    return isfinite(v->speed) && isfinite(v->turn) && isfinite(v->steering_angle) && isfinite(v->wheel);
}

static void fresh(void) { vehicles_init(&vs); memset(ctl, 0, sizeof(ctl)); set_floor(VEHICLE_MATERIAL_NONE); }
static int warthog_placement[64], warthog_placements;   /* the placements of type 0 (the Warthog) in the file under test */
static int spawn_p(int n, float x, float y, float yaw) {
    float pos[3] = { x, y, 0.0f }, rot[3] = { yaw, 0, 0 };
    int vi = vehicle_create(&vs, &defs, &world, warthog_placement[n], pos, rot, 0);
    CHECK(vi >= 0, "vehicle_create %d", vi);
    return vi;
}
static int spawn(float x, float y, float yaw) { return spawn_p(0, x, y, yaw); }
static int tick(void) { return vehicles_update(&vs, &defs, &world, ctl, NULL); }
static void run(int ticks) { for (int i = 0; i < ticks; i++) tick(); }
static void drive(int vi, float throttle, float fx, float fy, uint32_t flags) {
    vs.v[vi].driver = 0;
    ctl[vi].throttle_i = throttle; ctl[vi].throttle_j = 0;
    ctl[vi].facing[0] = fx; ctl[vi].facing[1] = fy; ctl[vi].facing[2] = 0;
    ctl[vi].flags = flags;
}
static int settle(int vi, int max_ticks) {
    for (int i = 0; i < max_ticks; i++) { tick(); if (vs.v[vi].at_rest && vs.v[vi].stop_time == 0) return i + 1; }
    return -1;
}

static const float warthog_speed[4] = { 0.255f, 0.1f, 0.00275f, 0.011f };

/* ---- tests ---- */

static void test_loader(void) {
    CHECK(defs.type_count == 1 || defs.type_count > 1, "types");
    CHECK(vehicle_type_simulated(&defs.types[0]), "type 0 is the Warthog (jeep, new physics)");
    CHECK(defs.types[0].point_count == 15 && defs.types[0].powered_count == 2 && defs.types[0].susp_count == 4, "Warthog row counts");
    CHECK(fabsf(defs.physics[0].mass - 5000.0f) < 1.0f, "mass %f", defs.physics[0].mass);
    CHECK(defs.material_count == 32 && defs.materials[31].friction_scale == 0.125f, "ice row");
}

static size_t fsize;
static int load_mutated(size_t at, int width, uint32_t value, size_t newsize) {
    uint8_t *copy = malloc(fsize + 16);
    memcpy(copy, blob, fsize);
    if (width == 2) { uint16_t v = (uint16_t)value; memcpy(copy + at, &v, 2); }
    else if (width == 4) memcpy(copy + at, &value, 4);
    else if (width == 1) copy[at] = (uint8_t)value;
    vehicle_defs_t d;
    int r = vehicles_load(&d, copy, newsize ? newsize : fsize);
    free(copy);
    return r;
}

static void test_loader_refusals(void) {
    vehicle_defs_t d;
    CHECK(vehicles_load(&d, NULL, 100) == VEHICLE_LOAD_NULL, "null");
    CHECK(vehicles_load(&d, (const uint8_t *)blob + 1, fsize - 1) == VEHICLE_LOAD_ALIGN, "misaligned");
    CHECK(vehicles_load(&d, blob, 40) == VEHICLE_LOAD_TRUNCATED, "short header");
    CHECK(load_mutated(0, 1, 'X', 0) == VEHICLE_LOAD_MAGIC, "magic");
    CHECK(load_mutated(4, 2, 1, 0) == VEHICLE_LOAD_VERSION, "version (v1, before CE fidelity F)");
    CHECK(load_mutated(8, 2, (uint16_t)(defs.type_count + 1), 0) == VEHICLE_LOAD_TABLES, "type count vs table size");
    CHECK(load_mutated(16, 4, 0x7fffff0, 0) == VEHICLE_LOAD_OFFSETS, "offset past the end");
    CHECK(load_mutated(20, 4, 53, 0) == VEHICLE_LOAD_OFFSETS, "unaligned offset");
    CHECK(vehicles_load(&d, blob, fsize - 8) != VEHICLE_LOAD_OK, "truncated tail");
    const dcvh_header_t *h = blob;
    CHECK(load_mutated(h->off_types + offsetof(dcvh_type_t, point_count), 2, 33, 0) == VEHICLE_LOAD_RANGE, "33 points");
    CHECK(load_mutated(h->off_types + offsetof(dcvh_type_t, first_point), 2, 60000, 0) == VEHICLE_LOAD_RANGE, "first point past the table");
    CHECK(load_mutated(h->off_physics, 4, 0, 0) == VEHICLE_LOAD_PHYSICS, "zero mass on a simulated type");
    CHECK(load_mutated(h->off_points + offsetof(dcvh_point_t, powered_index), 1, 9, 0) == VEHICLE_LOAD_RANGE, "powered index past the type's rows");
    CHECK(load_mutated(h->off_placements + offsetof(dcvh_placement_t, type), 2, 99, 0) == VEHICLE_LOAD_RANGE, "placement type");
    CHECK(load_mutated(0, 1, 'D', 0) == VEHICLE_LOAD_OK, "the unmutated copy loads");
}

static void test_speed_seek(void) {
    float s = 0.0f;
    int n = 0;
    while (s < 0.2549f && n < 400) { speed_seek(&s, warthog_speed, 1.0f, 1.0f); n++; }
    CHECK(abs(n - 93) <= 3, "0 to max in %d ticks (expected ~93)", n);
    CHECK(fabsf(s - 0.255f) < 1e-6f, "top speed %f", s);
    speed_seek(&s, warthog_speed, 1.0f, 1.0f);
    CHECK(fabsf(s - 0.255f) < 1e-6f, "stays at the maximum");
    n = 0;
    while (s > 0.0f && n < 400) { speed_seek(&s, warthog_speed, 0.0f, 1.0f); n++; }
    CHECK(abs(n - 23) <= 3, "max to 0 in %d ticks (expected ~23)", n);
    CHECK(s == 0.0f, "braked to 0");
    float t[3] = { 0.1f, 0.5f, 1.0f }, expect[3] = { 0.1f, 0.255f, 0.255f };
    for (int k = 0; k < 3; k++) {
        s = 0.0f;
        for (int i = 0; i < 200; i++) speed_seek(&s, warthog_speed, t[k], 1.0f);
        CHECK(fabsf(s - expect[k]) < 1e-6f, "throttle %.1f settles at %f, wanted %f", t[k], s, expect[k]);
    }
    s = 0.0f;
    for (int i = 0; i < 200; i++) speed_seek(&s, warthog_speed, -1.0f, 1.0f);
    CHECK(fabsf(s + 0.1f) < 1e-6f, "reverse is capped at max_rev: %f", s);
    float slide = 0.0f;
    const float zero[4] = { 0, 0, 0, 0 };
    for (int i = 0; i < 50; i++) speed_seek(&slide, zero, 1.0f, 1.0f);
    CHECK(slide == 0.0f, "all-zero slide parameters never move the Warthog sideways");
    float turn = 0.0f;
    int k = 0;
    while (turn < defs.types[0].turn_left && k < 100) { position_seek(&turn, defs.types[0].turn_left, defs.types[0].turn_right, 5.0f, defs.types[0].turn_rate / 30.0f); k++; }
    CHECK(k >= 4 && k <= 6 && fabsf(turn - defs.types[0].turn_left) < 1e-6f, "turn to +30 degrees took %d ticks at 180 deg/s", k);
}

/* CE fidelity G / V2: the un-flip (players.c :4161-4168 offer, :1962-1991 action; vehicles.c :2500-2561 the upending torque). A Warthog lying on its
 * side is offered to a player whose bounding sphere touches its own, not with a driver, not while upending; the flip spins it back onto its wheels. */
static void test_markers(vehicle_marker_t m[VEHICLE_MAX_SEATS]);
static void test_flip(void) {
    fresh();
    int vi = spawn(0.0f, 0.0f, 0.0f);
    vehicle_t *v = &vs.v[vi];
    settle(vi, 600);
    const float upright_z = v->com[2];
    v->forward[0] = 1.0f; v->forward[1] = 0.0f; v->forward[2] = 0.0f;   /* on its left side: up points along +y */
    v->up[0] = 0.0f; v->up[1] = 1.0f; v->up[2] = 0.0f;
    v->com[2] = upright_z + 0.4f;
    vehicle_wake(&vs, vi);
    run(240);
    CHECK(v->up[2] < VEHICLE_FLIP_MIN_UP_Z, "left on its side it stays there (up.z %.3f)", v->up[2]);
    vehicle_marker_t mk[VEHICLE_MAX_SEATS];
    test_markers(mk);
    float bc[3], near[3], far[3];
    vehicle_bounding_centre(&defs, v, bc);
    const float r = defs.types[v->type].bounding_radius + VEHICLE_PLAYER_BOUNDING_RADIUS;
    near[0] = bc[0]; near[1] = bc[1] - (r - 0.1f); near[2] = bc[2];       /* beside the roof */
    far[0] = bc[0]; far[1] = bc[1] - (r + 0.2f); far[2] = bc[2];
    vehicle_action_t a;
    vehicle_action_reset(&a);
    CHECK(!vehicle_examine_player(&defs, v, vi, mk, far, 0.0f, &a) && a.result == VEH_ACT_RELOAD, "beyond the two bounding spheres: no flip offer");
    CHECK(vehicle_examine_player(&defs, v, vi, mk, near, 0.0f, &a) && a.result == VEH_ACT_FLIP_VEHICLE && a.object == vi, "touching: the flip is offered");
    v->driver = 1;
    vehicle_action_reset(&a);
    CHECK(!vehicle_examine_player(&defs, v, vi, mk, near, 0.0f, &a) && !vehicle_flip(&vs, &defs, vi, near), "with a driver: no flip (players.c :4162)");
    v->driver = -1;
    const float feet[3] = { near[0], near[1], v->com[2] - 1.0f };
    CHECK(vehicle_flip(&vs, &defs, vi, feet) && (v->flags & VEH_F_UPEND) && (v->upending_type == 1 || v->upending_type == 2) && vs.last_exit_vehicle == vi,
          "the flip: upending, approached from the side (type %d), the player's last vehicle", v->upending_type);
    vehicle_action_reset(&a);
    CHECK(!vehicle_examine_player(&defs, v, vi, mk, near, 0.0f, &a) && !vehicle_flip(&vs, &defs, vi, feet), "while upending: no second offer");
    int ticks = 0;
    for (; ticks < 300 && !(v->up[2] > 0.95f && !(v->flags & VEH_F_UPEND) && speed_of(v) < 0.01f); ticks++) tick();
    printf("  un-flip: upright (up.z %.3f) after %d ticks\n", v->up[2], ticks);
    CHECK(v->up[2] > 0.9f, "back on its wheels (up.z %.3f after %d ticks)", v->up[2], ticks);
    CHECK(!(v->flags & VEH_F_UPEND) && v->upending_type == 0, "the upending state ends");
}

/* CE fidelity G / V2: the run-over contact and numbers (physics.c :1059-1195) on the Warthog's 15 hull spheres. */
static void to_world(const vehicle_t *v, float x, float y, float z, float out[3]);
static void test_runover(void) {
    fresh();
    int vi = spawn(0.0f, 0.0f, 0.0f);
    vehicle_t *v = &vs.v[vi];
    settle(vi, 600);
    if (!defs.spheres || !defs.types[v->type].sphere_count) { printf("  run-over: SKIP, this blob has no hull spheres (the fixture)\n"); return; }
    float bc[3], front[3], far[3];
    vehicle_bounding_centre(&defs, v, bc);
    to_world(v, 1.2f, 0.0f, 0.3f, front);   /* just ahead of the front hull spheres (x 0.85, radius 0.3), at their height */
    far[0] = bc[0] + 10.0f; far[1] = bc[1]; far[2] = front[2];
    const float still[3] = { 0.0f, 0.0f, 0.0f };
    vehicle_runover_t r;
    CHECK(!vehicle_runover(&vs, &defs, vi, front, 0.0f, 0.2f, still, &r), "a vehicle at rest runs nobody over (its physics does not run)");
    v->at_rest = 0;
    v->vel[0] = 0.3f; v->vel[1] = 0.0f; v->vel[2] = 0.0f;   /* 9 wu/s forward */
    int hit = vehicle_runover(&vs, &defs, vi, front, 0.0f, 0.2f, still, &r);
    CHECK(hit && r.damage, "a biped in front of a fast Warthog is hit and damaged");
    CHECK(hit && r.accel[0] > 0.15f && r.accel[2] > 0.0f && fabsf(r.move[0] - 2.0f * r.accel[0]) < 1e-6f, "pushed forward and up, moved 2x the push (%.3f %.3f)", r.accel[0], r.accel[2]);
    CHECK(!vehicle_runover(&vs, &defs, vi, far, 0.0f, 0.2f, still, &r), "10 wu away: no contact");
    v->vel[0] = 0.02f;
    hit = vehicle_runover(&vs, &defs, vi, front, 0.0f, 0.2f, still, &r);
    CHECK(hit && !r.damage, "a slow Warthog (0.6 wu/s) touching a still biped pushes but does not damage");
    const float walking[3] = { -0.06f, 0.0f, 0.0f };
    hit = vehicle_runover(&vs, &defs, vi, front, 0.0f, 0.2f, walking, &r);
    CHECK(hit && r.damage, "the same Warthog and a biped walking into it: relative speed squared %.4f > 1/900: damage", (0.02f + 0.06f) * (0.02f + 0.06f));
    memset(v->vel, 0, 12);
}

static void test_equilibrium_and_rest(void) {
    fresh();
    int vi = spawn(0, 0, 0);
    vehicle_t *v = &vs.v[vi];
    /* the force law alone: never let it sleep, and it converges to the true equilibrium */
    for (int i = 0; i < 1500; i++) { tick(); vehicle_wake(&vs, vi); }
    vehicle_probe_t p;
    vehicle_probe(&defs, v, &world, &p);
    float sum = 0;
    for (int i = 0; i < p.points; i++) if (p.contact[i]) sum += p.depth[i];
    const dcvh_physics_t *ph = &defs.physics[0];
    float weight = ph->mass * VEHICLE_GRAVITY, spring = 0;
    for (int i = 0; i < p.points; i++) if (p.contact[i]) spring += ph->mass * (VEHICLE_GRAVITY / ph->ground_depth * p.depth[i]);
    float eq_z = v->com[2];
    printf("  equilibrium: com z %.4f, %d contacts, depth sum %.4f (ground_depth %.2f), spring %.3f of weight %.3f, net z %.5f, speed %.6f\n", eq_z, p.contacts, sum,
           ph->ground_depth, spring, weight, p.force[2], speed_of(v));
    CHECK(p.contacts == 4, "the four tyres carry the Warthog: %d contacts", p.contacts);
    CHECK(fabsf(sum - ph->ground_depth) < 0.1f * ph->ground_depth, "sum of depths %f vs ground_depth %f", sum, ph->ground_depth);
    CHECK(fabsf(spring - weight) < 0.1f * weight, "sum(M g / gd * depth) = %f vs M g = %f", spring, weight);
    CHECK(v->up[2] > 0.9999f, "level at equilibrium (up.z %f)", v->up[2]);
    CHECK(speed_of(v) < 1e-4f, "and still");

    /* left alone it sleeps by the OpenCE thresholds, near that height */
    fresh();
    vi = spawn(0, 0, 0);
    v = &vs.v[vi];
    int n = settle(vi, 900);
    CHECK(n > 0, "the Warthog settles and sleeps (rest after %d ticks)", n);
    printf("  sleeps after %d ticks at z %.4f (equilibrium %.4f)\n", n, v->com[2], eq_z);
    CHECK(v->com[2] > eq_z - 0.01f && v->com[2] < eq_z + 0.06f, "rest height %f is within 0.06 wu of the equilibrium %f", v->com[2], eq_z);
    float z0 = v->com[2], x0 = v->com[0];
    run(300);
    CHECK(v->at_rest && fabsf(v->com[2] - z0) < 1e-6f && fabsf(v->com[0] - x0) < 1e-6f, "a vehicle at rest stays at rest (dz %g)", v->com[2] - z0);
    CHECK(v->vel[0] == 0 && v->vel[1] == 0 && v->vel[2] == 0, "velocities cleared by the coast-down");
    CHECK(v->susp[0] > 0 && v->susp[0] < 255, "suspension byte compressed but not pinned: %d %d %d %d", v->susp[0], v->susp[1], v->susp[2], v->susp[3]);
    vehicle_wake(&vs, vi);
    run(600);
    CHECK(fabsf(v->com[2] - eq_z) < 0.01f || v->at_rest, "woken, it keeps its place (z %f)", v->com[2]);
}

static void test_start_solid(void) {
    fresh();
    int vi = spawn(0, 0, 0);
    vehicle_t *v = &vs.v[vi];
    /* tyre points are at model z 0.19, the COM at 0.3218: put the tyre centres 0.05 below the floor */
    v->com[2] = -0.05f + (0.3218f - 0.19f);
    memset(v->vel, 0, 12);
    vehicle_probe_t p;
    vehicle_probe(&defs, v, &world, &p);
    int deep = 0;
    for (int i = 11; i < 15; i++) if (p.contact[i] && p.depth[i] >= 0.2599f) deep++;
    CHECK(deep == 4, "all four tyres start solid with depth = radius (%d)", deep);
    CHECK(p.force[2] > 4.0f * defs.physics[0].mass * VEHICLE_GRAVITY, "restoring force is upward: %f", p.force[2]);
    tick();
    CHECK(v->vel[2] > 0.0f, "pushed up, not sideways: vz %f", v->vel[2]);
    CHECK(fabsf(v->vel[0]) < 1e-4f && fabsf(v->vel[1]) < 1e-4f, "no horizontal-only normal: vx %g vy %g", v->vel[0], v->vel[1]);
    int n = settle(vi, 1500);
    CHECK(n > 0 && v->com[2] > 0.3f && v->com[2] < 0.6f, "recovers to the floor (rest after %d, z %f)", n, v->com[2]);
}

static void test_drive_straight_and_steer(void) {
    fresh();
    int vi = spawn(0, 0, 0);
    vehicle_t *v = &vs.v[vi];
    settle(vi, 900);
    drive(vi, 1.0f, 1.0f, 0.0f, 0);
    long traces_max = 0;
    for (int i = 0; i < 400; i++) { long before = trace_count; tick(); if (trace_count - before > traces_max) traces_max = trace_count - before; }
    float ground = speed_of(v);
    printf("  full throttle after 400 ticks: speed var %.4f, ground speed %.4f, x %.2f, y %.3f, yaw %.3f deg, max traces/tick %ld\n", v->speed, ground, v->com[0],
           v->com[1], yaw_of(v) * 57.29578f, traces_max);
    CHECK(fabsf(v->speed - 0.255f) < 1e-5f, "speed variable %f", v->speed);
    CHECK(ground > 0.19f && ground < 0.27f, "ground speed %f follows the powered tyres", ground);
    CHECK(fabsf(yaw_of(v)) < 0.0175f, "driving straight keeps the heading (%f rad)", yaw_of(v));
    CHECK(fabsf(v->com[1]) < 0.3f, "lateral drift %f", v->com[1]);
    CHECK(v->up[2] > 0.99f, "stays level at speed (up.z %f)", v->up[2]);
    CHECK(traces_max <= 34, "at most 34 traces per awake Warthog tick (%ld)", traces_max);
    CHECK(!v->at_rest, "a moving vehicle is awake");

    /* look 45 degrees to the left: positive steering, the vehicle yaws left (positive yaw) */
    float s = 0.70710678f;
    float yaw0 = yaw_of(v);
    drive(vi, 1.0f, cosf(yaw0) * s - sinf(yaw0) * s, sinf(yaw0) * s + cosf(yaw0) * s, 0);
    run(6);
    CHECK(v->steering_angle > 0.0f && v->turn > 0.0f, "left look gives a positive steering angle %f and turn %f", v->steering_angle, v->turn);
    CHECK(yaw_of(v) > yaw0 + 0.05f, "steering left yaws left (%f -> %f)", yaw0, yaw_of(v));
    fresh();
    vi = spawn(0, 0, 0);
    v = &vs.v[vi];
    settle(vi, 900);
    drive(vi, 1.0f, 0.70710678f, -0.70710678f, 0);
    run(40);
    CHECK(v->turn < 0.0f && yaw_of(v) < -0.05f, "steering right yaws right (turn %f, yaw %f)", v->turn, yaw_of(v));
    /* reversing flips the sign of the turn input (vehicles.c: desired = speed < 0 ? -steering : steering) */
    fresh();
    vi = spawn(0, 0, 0);
    v = &vs.v[vi];
    settle(vi, 900);
    drive(vi, -1.0f, 1.0f, 0.0f, 0);
    run(120);
    CHECK(v->speed < -0.09f && v->com[0] < -0.5f, "reverse drives backwards: speed %f x %f", v->speed, v->com[0]);
}

static void test_brake(void) {
    fresh();
    int vi = spawn(0, 0, 0);
    vehicle_t *v = &vs.v[vi];
    settle(vi, 900);
    drive(vi, 1.0f, 1.0f, 0.0f, 0);
    run(160);
    drive(vi, 1.0f, 1.0f, 0.0f, VEHICLE_CTL_JUMP);
    int n = 0;
    while (v->speed > 0.0f && n < 200) { tick(); n++; }
    CHECK(abs(n - 24) <= 3, "handbrake: speed variable to 0 in %d ticks", n);
    run(150);
    CHECK(speed_of(v) < 0.02f, "and the vehicle follows it down: %f", speed_of(v));
    /* flag bit 4: a throttle that opposes the speed brakes too (Warthog vehicle flags 3281 carry it) */
    drive(vi, 1.0f, 1.0f, 0.0f, 0);
    run(160);
    drive(vi, -1.0f, 1.0f, 0.0f, 0);
    tick();
    CHECK(v->flags & VEH_F_BRAKE, "opposing throttle sets the brake flag");
}

static void test_wall_and_slope(void) {
    fresh();
    add_wall(20.0f);
    int vi = spawn(0, 0, 0);
    vehicle_t *v = &vs.v[vi];
    settle(vi, 900);
    drive(vi, 1.0f, 1.0f, 0.0f, 0);
    float worst = -1e9f;
    for (int i = 0; i < 700; i++) {
        tick();
        for (int p = 0; p < 15; p++) { float w[3]; vehicle_point_world(&defs, v, p, w); if (w[0] - 20.0f > worst) worst = w[0] - 20.0f; }
        CHECK(finite_vehicle(v), "finite at tick %d", i);
    }
    printf("  wall: deepest mass point past the wall %.4f, vehicle x %.3f, ground speed %.4f\n", worst, v->com[0], speed_of(v));
    CHECK(worst <= 0.0f, "no mass point passes the wall in one sweep pass (%f)", worst);
    CHECK(speed_of(v) < 0.02f, "stopped against the wall: %f", speed_of(v));

    for (int k = 0; k < 2; k++) {
        float deg = k == 0 ? 20.0f : 40.0f;
        fresh();
        add_ramp(30.0f, deg);
        vi = spawn(0, 0, 0);
        v = &vs.v[vi];
        settle(vi, 900);
        drive(vi, 1.0f, 1.0f, 0.0f, 0);
        float s = sinf(deg * 3.14159265f / 180.0f), c = cosf(deg * 3.14159265f / 180.0f), deepest = 1e9f;
        for (int i = 0; i < 800; i++) {
            tick();
            for (int p = 0; p < 15; p++) {
                float w[3];
                vehicle_point_world(&defs, v, p, w);
                float above_ramp = -s * w[0] + c * w[2] + s * 30.0f, above = fminf(above_ramp, w[2]);   /* the terrain is the higher of the two planes */
                if (above < deepest) deepest = above;
            }
            CHECK(finite_vehicle(v), "finite on the ramp at %d", i);
        }
        printf("  ramp %.0f deg: lowest point centre relative to the terrain %.4f, x %.2f z %.2f, ground speed %.3f, pass limit %d\n", deg, deepest, v->com[0],
               v->com[2], speed_of(v), VEHICLE_SWEEP_PASSES);
        CHECK(deepest > -0.05f, "ramp %.0f: no point ends up below the surface (%f), one pass is enough", deg, deepest);
        if (k == 0) CHECK(v->com[0] > 40.0f, "a 20 degree slope is climbable (x %f)", v->com[0]);
    }
}

static void test_coast_down(void) {
    fresh();
    int vi = spawn(0, 0, 0);
    settle(vi, 900);
    vehicle_t *v = &vs.v[vi];
    v->at_rest = 1; v->stop_time = VEHICLE_STOP_TIME;
    v->vel[0] = 0.05f;
    float x0 = v->com[0];
    int n = 0;
    while ((v->vel[0] != 0.0f || v->stop_time) && n < 40) { tick(); n++; }
    CHECK(n == 15, "a resting-but-moving Warthog stops in %d ticks (<= 15)", n);
    float dx = v->com[0] - x0, expect = 0;
    { float vv = 0.05f; for (int i = 0; i < 15; i++) { vv *= 0.835f; expect += vv; } }
    CHECK(fabsf(dx - expect) < 1e-5f, "coast distance %f vs %f", dx, expect);
    CHECK(v->vel[0] == 0.0f && v->at_rest, "stopped and asleep");
}

static void test_rest_rule(void) {
    CHECK(vehicle_rest_test(15, 15, 4, 0, 0, 0, 0), "everything below the limits: rest");
    CHECK(!vehicle_rest_test(14, 15, 4, 0, 0, 0, 0), "one mass point still moving: no rest (all-points rule)");
    CHECK(!vehicle_rest_test(15, 15, 2, 0, 0, 0, 0), "fewer than 3 points on the ground: no rest");
    CHECK(vehicle_rest_test(15, 15, 3, 0, 0, 0, 0), "3 points on the ground is enough");
    CHECK(!vehicle_rest_test(15, 15, 4, 0.0012f, 0, 0, 0), "linear speed over the limit");
    CHECK(!vehicle_rest_test(15, 15, 4, 0, 0.0028f, 0, 0), "angular speed over the limit");
    CHECK(!vehicle_rest_test(15, 15, 4, 0, 0, 3.1e-7f, 0), "linear acceleration over the limit");
    CHECK(!vehicle_rest_test(15, 15, 4, 0, 0, 0, 3.1e-6f), "angular acceleration over the limit");
    /* and in the solver: a body spinning fast enough that its outer points exceed the per-point limit never sleeps on the tick it spins */
    fresh();
    int vi = spawn(0, 0, 0);
    vehicle_t *v = &vs.v[vi];
    settle(vi, 900);
    v->at_rest = 0; v->stop_time = 0;
    v->ang[2] = 0.06f;
    tick();
    CHECK(!v->at_rest, "spinning body is awake");
}

static void test_ice(void) {
    float dirt_speed = 0, ice_speed = 0;
    for (int k = 0; k < 2; k++) {
        fresh();
        set_floor(k ? 31 : 0);
        int vi = spawn(0, 0, 0);
        settle(vi, 1200);
        drive(vi, 1.0f, 1.0f, 0.0f, 0);
        run(60);
        (k ? &ice_speed : &dirt_speed)[0] = speed_of(&vs.v[vi]);
    }
    printf("  ground speed after 60 ticks: dirt %.4f, ice %.4f\n", dirt_speed, ice_speed);
    CHECK(ice_speed < 0.7f * dirt_speed, "ice (friction scale 0.125) accelerates slower: %f vs %f", ice_speed, dirt_speed);
}

static void test_gating_and_create(void) {
    fresh();
    /* drop-to-ground: the focus is far away, so the new vehicle is dropped with one trace and starts asleep */
    float far_focus[3] = { 1000, 0, 0 };
    tick();
    vehicles_update(&vs, &defs, &world, ctl, far_focus);
    long before = trace_count;
    int vi = spawn(0, 0, 0);
    vehicle_t *v = &vs.v[vi];
    CHECK(trace_count - before == 1, "drop-to-ground uses ONE trace (%ld)", trace_count - before);
    CHECK(v->at_rest && v->vel[2] == 0.0f, "starts at rest");
    float dropped = v->com[2];
    fresh();
    vi = spawn(0, 0, 0);
    settle(vi, 900);
    float settled = vs.v[vi].com[2];
    printf("  drop-to-ground height %.4f vs simulated rest height %.4f\n", dropped, settled);
    CHECK(fabsf(dropped - settled) < 0.05f, "dropped height %f is the resting height %f", dropped, settled);
    CHECK(fabsf(dropped - 0.3536f) < 0.01f, "and the equilibrium height of test_equilibrium_and_rest (%f)", dropped);
    /* a sleeping vehicle outside the radius stays put, then wakes with a driver and is stable */
    fresh();
    vehicles_update(&vs, &defs, &world, ctl, far_focus);
    vi = spawn(0, 0, 0);
    v = &vs.v[vi];
    float z0 = v->com[2];
    vehicles_update(&vs, &defs, &world, ctl, far_focus);
    CHECK(v->com[2] == z0, "gated vehicle holds");
    vehicle_wake(&vs, vi);
    for (int i = 0; i < 300; i++) vehicles_update(&vs, &defs, &world, ctl, (float[3]){ 0, 0, 0 });
    CHECK(fabsf(v->com[2] - z0) < 0.03f && finite_vehicle(v), "woken near the focus it stays on the floor (z %f vs %f)", v->com[2], z0);

    /* mid-air rule: out of radius but airborne, it keeps falling until it lands or 60 ticks pass */
    fresh();
    vehicles_update(&vs, &defs, &world, ctl, far_focus);
    vi = spawn(0, 0, 0);
    v = &vs.v[vi];
    v->at_rest = 0; v->stop_time = 0; v->ground_points = 0; v->com[2] = 4.0f;
    for (int i = 0; i < 150; i++) vehicles_update(&vs, &defs, &world, ctl, far_focus);
    CHECK(v->com[2] < 1.0f && v->ground_points >= 3, "low airborne gated vehicle lands (z %f)", v->com[2]);
    fresh();
    vehicles_update(&vs, &defs, &world, ctl, far_focus);
    vi = spawn(0, 0, 0);
    v = &vs.v[vi];
    v->at_rest = 0; v->stop_time = 0; v->ground_points = 0; v->com[2] = 80.0f;
    for (int i = 0; i < 200; i++) vehicles_update(&vs, &defs, &world, ctl, far_focus);
    CHECK(v->air_ticks == VEHICLE_AIR_SETTLE_TICKS && v->com[2] > 40.0f, "the mid-air rule stops after %d ticks (z %f, air_ticks %d)", VEHICLE_AIR_SETTLE_TICKS,
          v->com[2], v->air_ticks);

    /* awake limit: three vehicles near the focus, two run */
    fresh();
    float near_focus[3] = { 0, 0, 0 };
    int ids[3];
    for (int i = 0; i < 3; i++) {
        ids[i] = spawn_p(i, 10.0f * i, 0, 0);
        vs.v[ids[i]].com[2] = 0.6f;                 /* above the resting height, on the ground (not the mid-air exemption), awake */
        vs.v[ids[i]].at_rest = 0; vs.v[ids[i]].ground_points = 4;
    }
    vehicles_update(&vs, &defs, &world, ctl, near_focus);
    int moved = 0;
    for (int i = 0; i < 3; i++) if (vs.v[ids[i]].vel[2] != 0.0f) moved++;
    CHECK(moved == VEHICLE_MAX_AWAKE, "at most %d vehicles run physics in a tick (%d did)", VEHICLE_MAX_AWAKE, moved);

    /* an occupied vehicle always runs, and first */
    fresh();
    for (int i = 0; i < 3; i++) { ids[i] = spawn_p(i, 10.0f * i, 0, 0); vs.v[ids[i]].com[2] = 0.6f; vs.v[ids[i]].at_rest = 0; vs.v[ids[i]].ground_points = 4; }
    vs.v[ids[2]].driver = 0;
    vehicles_update(&vs, &defs, &world, ctl, near_focus);
    CHECK(vs.v[ids[2]].vel[2] != 0.0f && vs.v[ids[0]].vel[2] != 0.0f && vs.v[ids[1]].vel[2] == 0.0f, "occupied first, then the nearest");

    float acc = 0;
    int traces = 0;
    fresh();
    int steps = vehicles_advance(&vs, &defs, &world, ctl, NULL, 0.1f, &acc, &traces);
    CHECK(steps == 3, "0.1 s is 3 ticks (%d)", steps);
    steps = vehicles_advance(&vs, &defs, &world, ctl, NULL, 1.0f, &acc, &traces);
    CHECK(steps == VEHICLE_MAX_STEPS, "a long frame runs %d ticks at most (%d)", VEHICLE_MAX_STEPS, steps);
}

/* CE fidelity A3: the solver's one-shot sound events (vehicles.c update_suspension :1729, create_crashing_effects :1744). A Warthog dropped from
 * 1.5 wu lands: the suspension or the crash sound fires at least once, with an impulse scale in 0..1, and a parked one fires nothing. */
static void test_sound_events(void) {
    vehicle_sound_event_t ev;
    float near_focus[3] = { 0, 0, 0 };
    fresh();
    vehicle_sound_events_clear();
    int vi = spawn(0, 0, 0);
    settle(vi, 900);
    vehicle_sound_events_clear();
    for (int i = 0; i < 60; i++) vehicles_update(&vs, &defs, &world, ctl, near_focus);
    CHECK(!vehicle_pop_sound_event(&ev), "a parked Warthog makes no impact sound");
    fresh();
    vehicle_sound_events_clear();
    vi = spawn(0, 0, 0);
    vehicle_t *v = &vs.v[vi];
    v->at_rest = 0; v->stop_time = 0; v->ground_points = 0; v->com[2] = 1.9f;
    int susp = 0, crash = 0, bad = 0;
    for (int i = 0; i < 90; i++) {
        vehicles_update(&vs, &defs, &world, ctl, near_focus);
        while (vehicle_pop_sound_event(&ev)) {
            if (ev.vehicle != vi || !(ev.scale >= 0.0f && ev.scale <= 1.0f)) bad++;
            if (ev.kind == VEHICLE_SOUND_SUSPENSION) susp++; else if (ev.kind == VEHICLE_SOUND_CRASH) crash++; else bad++;
        }
    }
    printf("  drop from 1.9 wu: %d suspension, %d crash events\n", susp, crash);
    CHECK(susp + crash > 0, "a landing Warthog makes an impact sound (suspension %d, crash %d)", susp, crash);
    CHECK(bad == 0, "events name the vehicle and carry a scale in 0..1 (%d bad)", bad);
}

/* P-B6, D13: the per-frame trace budget.  A Dreamcast CPU adaptation: the player's vehicle always runs, the others hold their pose once a tick would not fit. */
static void awake_pair(int ids[3], int n) {
    for (int i = 0; i < n; i++) {
        ids[i] = spawn_p(i, 10.0f * i, 0, 0);
        vs.v[ids[i]].com[2] = 0.6f;                 /* above the resting height, on the ground, awake */
        vs.v[ids[i]].at_rest = 0; vs.v[ids[i]].ground_points = 4;
    }
}
static void test_trace_budget(void) {
    float focus[3] = { 0, 0, 0 };
    int ids[3];
    CHECK(VEHICLE_TRACE_BUDGET == 140 && VEHICLE_TICK_TRACES == 34, "the documented budget numbers");
    /* budget spent: the occupied vehicle runs, the other holds its pose and is counted */
    fresh();
    awake_pair(ids, 2);
    vs.v[ids[0]].driver = 0;
    int zero = 0;
    float z1 = vs.v[ids[1]].com[2];
    int made = vehicles_update_budget(&vs, &defs, &world, ctl, focus, &zero);
    CHECK(vs.v[ids[0]].vel[2] != 0.0f && made > 0, "the player's vehicle ignores the budget");
    CHECK(vs.v[ids[1]].vel[2] == 0.0f && vs.v[ids[1]].com[2] == z1 && vs.v[ids[1]].at_rest == 0, "the other vehicle holds its pose, still awake");
    CHECK(vs.budget_skips == 1, "one skip counted (%u)", (unsigned)vs.budget_skips);
    CHECK(zero == -made, "the occupied vehicle is charged (%d for %d traces)", zero, made);
    /* the charge order: occupied first even when it has the higher slot */
    fresh();
    awake_pair(ids, 2);
    vs.v[ids[1]].driver = 0;
    int left = VEHICLE_TICK_TRACES;
    vehicles_update_budget(&vs, &defs, &world, ctl, focus, &left);
    CHECK(vs.v[ids[1]].vel[2] != 0.0f && vs.v[ids[0]].vel[2] == 0.0f && vs.budget_skips == 1, "the occupied vehicle is charged before the others, whatever its slot");
    /* no budget (NULL): the plain tick runs both, and a vehicle at rest is never counted as a skip */
    fresh();
    awake_pair(ids, 2);
    vehicles_update(&vs, &defs, &world, ctl, focus);
    CHECK(vs.v[ids[0]].vel[2] != 0.0f && vs.v[ids[1]].vel[2] != 0.0f && vs.budget_skips == 0, "unlimited: both run, no skip");
    fresh();
    awake_pair(ids, 2);
    vs.v[ids[1]].at_rest = 1;
    vs.v[ids[0]].driver = 0;
    vehicles_update_budget(&vs, &defs, &world, ctl, focus, &zero);
    CHECK(vs.budget_skips == 0, "a vehicle at rest is not a skip");
    /* one frame (4 ticks) with two awake unoccupied vehicles: never more than the budget, and some ticks are held */
    fresh();
    awake_pair(ids, 2);
    float acc = 0;
    int traces = 0;
    int steps = vehicles_advance(&vs, &defs, &world, ctl, focus, 4.0f / 30.0f, &acc, &traces);
    CHECK(steps == 4 && traces <= VEHICLE_TRACE_BUDGET && vs.budget_skips > 0, "4 ticks, %d traces of %d, %u held", traces, VEHICLE_TRACE_BUDGET, (unsigned)vs.budget_skips);
    CHECK(vs.v[ids[0]].vel[2] != 0.0f, "the nearest vehicle still ran");
    /* the budget is per frame: the next frame starts again at VEHICLE_TRACE_BUDGET */
    unsigned skips = vs.budget_skips;
    traces = 0;
    vehicles_advance(&vs, &defs, &world, ctl, focus, 1.0f / 30.0f, &acc, &traces);
    CHECK(traces > 0 && vs.budget_skips == skips, "one tick fits the budget (%d traces, %u new skips)", traces, (unsigned)(vs.budget_skips - skips));
    /* the typical 16 fps frame, 2 ticks: the driven vehicle plus one other fits the budget whole */
    fresh();
    awake_pair(ids, 2);
    vs.v[ids[0]].driver = 0;
    acc = 0; traces = 0;
    vehicles_advance(&vs, &defs, &world, ctl, focus, 2.0f / 30.0f, &acc, &traces);
    CHECK(vs.budget_skips == 0 && traces <= VEHICLE_TRACE_BUDGET, "two awake vehicles at 2 ticks per frame all run (%d traces, %u held)", traces, (unsigned)vs.budget_skips);
    printf("  trace budget: %d traces for the driven vehicle plus one other at 2 ticks\n", traces);
}

static void test_table(void) {
    fresh();
    int ids[VEHICLE_MAX + 2];
    /* CE fidelity G0: VEHICLE_MAX (36) is more than a30's 31 placements; the table rule runs over VEHICLE_MAX + 2 copies of placement 0 */
    static dcvh_placement_t rows[VEHICLE_MAX + 2];
    for (int i = 0; i < VEHICLE_MAX + 2; i++) rows[i] = defs.placements[0];
    const vehicle_defs_t saved = defs;
    defs.placements = rows; defs.placement_count = VEHICLE_MAX + 2;
    for (int i = 0; i < VEHICLE_MAX; i++) {
        float pos[3] = { 5.0f * i, 0, 0 };
        ids[i] = vehicle_create(&vs, &defs, &world, i, pos, NULL, 0);
        CHECK(ids[i] == i, "slot %d", ids[i]);
    }
    float p0[3] = { 0, 0, 0 };
    CHECK(vehicle_create(&vs, &defs, &world, 0, p0, NULL, 0) == -2, "a live placement is a no-op (-2)");
    /* occupy slot 0, protect slot 1, make slot 2 a carrier: the oldest evictable is slot 3 */
    vs.v[0].driver = 0;
    vs.v[4].parent = 3;                              /* slot 2 (index 2) is the carrier of slot 4 */
    int r = vehicle_create(&vs, &defs, &world, VEHICLE_MAX, p0, NULL, 1u << 1);
    CHECK(r == 3 && vs.last_evicted_placement == 3 && vs.evictions == 1, "table full: oldest free unprotected non-carrier is evicted (slot %d, placement %d)", r,
          vs.last_evicted_placement);
    CHECK(vs.v[3].placement == VEHICLE_MAX && vs.v[0].driver == 0 && vs.v[1].created && vs.v[2].created, "the occupant, the protected one and the carrier survive");
    for (int i = 0; i < VEHICLE_MAX; i++) { vs.v[i].driver = 0; }
    r = vehicle_create(&vs, &defs, &world, VEHICLE_MAX + 1, p0, NULL, 0);
    CHECK(r == -1 && vs.create_refused == 1, "nothing evictable: refused and counted (%d)", r);
    vehicle_destroy(&vs, 5);
    CHECK(vs.v[5].created == 0 && vehicle_find_placement(&vs, 5) == -1, "destroy frees the slot");
    CHECK(sizeof(vehicles_t) <= VEHICLES_T_MAX_BYTES, "vehicles_t is %zu bytes", sizeof(vehicles_t));
    printf("  sizeof(vehicle_t) %zu, sizeof(vehicles_t) %zu\n", sizeof(vehicle_t), sizeof(vehicles_t));
    defs = saved;
    fresh();
}

static uint32_t rng = 12345u;
static float frand(void) { rng = rng * 1664525u + 1013904223u; return (float)(rng >> 8) / 8388608.0f - 1.0f; }

static void test_random_input(void) {
    fresh();
    add_wall(60.0f);
    add_ramp(25.0f, 25.0f);
    int vi = spawn(0, 0, 0);
    vehicle_t *v = &vs.v[vi];
    settle(vi, 900);
    long worst = 0;
    int bad = 0;
    for (int i = 0; i < 300; i++) {
        if (i % 20 == 0) {
            float a = frand() * 3.14159f;
            drive(vi, frand(), cosf(a), sinf(a), frand() > 0.7f ? VEHICLE_CTL_JUMP : 0);
        }
        long before = trace_count;
        tick();
        if (trace_count - before > worst) worst = trace_count - before;
        if (!finite_vehicle(v) || fabsf(v->com[0]) > 1000 || fabsf(v->com[2]) > 100) bad = i + 1;
    }
    CHECK(!bad, "no NaN or blow-up in 10 s of random input (bad tick %d)", bad);
    float fl = sqrtf(v->forward[0] * v->forward[0] + v->forward[1] * v->forward[1] + v->forward[2] * v->forward[2]);
    CHECK(fabsf(fl - 1.0f) < 1e-3f && fabsf(v->forward[0] * v->up[0] + v->forward[1] * v->up[1] + v->forward[2] * v->up[2]) < 1e-3f, "frame stays orthonormal");
    CHECK(worst <= 34, "trace budget under random input: %ld", worst);
}

static void test_rotation_helper(void) {
    float maxd = 0;
    for (int i = 0; i < 2000; i++) {
        float f[3] = { frand(), frand(), frand() }, tmp[3] = { frand(), frand(), frand() };
        float fl = sqrtf(f[0] * f[0] + f[1] * f[1] + f[2] * f[2]);
        for (int k = 0; k < 3; k++) f[k] /= fl;
        /* u = tmp orthogonalised against f */
        float d = f[0] * tmp[0] + f[1] * tmp[1] + f[2] * tmp[2];
        float u[3] = { tmp[0] - d * f[0], tmp[1] - d * f[1], tmp[2] - d * f[2] };
        float ul = sqrtf(u[0] * u[0] + u[1] * u[1] + u[2] * u[2]);
        for (int k = 0; k < 3; k++) u[k] /= ul;
        float w[3] = { frand() * 0.2f, frand() * 0.2f, frand() * 0.2f };
        float fo[3], uo[3];
        rotate_by_angular_velocity(f, u, w, fo, uo);
        /* Rodrigues: v' = v cos + (k x v) sin + k (k.v)(1 - cos) */
        float m = sqrtf(w[0] * w[0] + w[1] * w[1] + w[2] * w[2]), k[3] = { w[0] / m, w[1] / m, w[2] / m }, c = cosf(m), s = sinf(m);
        float rf[3], ru[3];
        for (int pass = 0; pass < 2; pass++) {
            const float *x = pass ? u : f;
            float *r = pass ? ru : rf;
            float cr[3] = { k[1] * x[2] - k[2] * x[1], k[2] * x[0] - k[0] * x[2], k[0] * x[1] - k[1] * x[0] };
            float kd = k[0] * x[0] + k[1] * x[1] + k[2] * x[2];
            for (int j = 0; j < 3; j++) r[j] = x[j] * c + cr[j] * s + k[j] * kd * (1 - c);
        }
        for (int j = 0; j < 3; j++) { float e = fabsf(fo[j] - rf[j]); if (e > maxd) maxd = e; e = fabsf(uo[j] - ru[j]); if (e > maxd) maxd = e; }
    }
    printf("  quaternion pair vs Rodrigues: max component difference %g\n", maxd);
    CHECK(maxd < 1e-5f, "the SH4ZAM quaternion pair equals the axis-angle matrix: %g", maxd);
    float f[3] = { 1, 0, 0 }, u[3] = { 0, 0, 1 }, w[3] = { 0, 0, 0.1f }, fo[3], uo[3];
    rotate_by_angular_velocity(f, u, w, fo, uo);
    CHECK(fo[1] > 0.09f && fabsf(uo[2] - 1.0f) < 1e-6f, "spin about +z turns forward toward +y (left)");
}

static void test_placement_axes(void) {
    float fwd[3], up[3], rot[3] = { 0.5f, 0, 0 };
    euler_axes(rot, fwd, up);
    CHECK(fabsf(fwd[0] - cosf(0.5f)) < 1e-5f && fabsf(fwd[1] - sinf(0.5f)) < 1e-5f && up[2] == 1.0f, "yaw rotates forward counter-clockwise, up stays");
    rot[0] = 0; rot[1] = 0.3f; rot[2] = 0.2f;
    euler_axes(rot, fwd, up);
    CHECK(fabsf(fwd[0] * up[0] + fwd[1] * up[1] + fwd[2] * up[2]) < 1e-5f, "forward and up are orthogonal");
}


/* P-B3: the pose of a created vehicle, the model origin, the animation values and the LOD rule. */
static void test_pose_and_lod(void) {
    fresh();
    int vi = spawn(10.0f, 5.0f, 0.7f);
    vehicle_t *v = &vs.v[vi];
    const dcvh_type_t *t = &defs.types[v->type];
    const dcvh_physics_t *ph = &defs.physics[v->type];
    vehicle_pose_t p;
    /* a level, resting Warthog: origin = com - R * center_of_mass, R is the yaw rotation */
    settle(vi, 400);
    vehicle_node_pose(&defs, v, &p);
    float cy = cosf(0.7f), sy = sinf(0.7f);
    float local[3] = { cy * ph->com[0] - sy * ph->com[1], sy * ph->com[0] + cy * ph->com[1], ph->com[2] };
    for (int k = 0; k < 3; k++) CHECK(fabsf(p.origin[k] - (v->com[k] - local[k])) < 2e-3f, "origin axis %d: %f vs %f", k, p.origin[k], v->com[k] - local[k]);
    CHECK(fabsf(p.r[0] - cy) < 2e-3f && fabsf(p.r[3] - sy) < 2e-3f && fabsf(p.r[1] + sy) < 2e-3f && fabsf(p.r[4] - cy) < 2e-3f && fabsf(p.r[8] - 1.0f) < 2e-3f,
          "row major basis: forward column (cos, sin), left column (-sin, cos), up z");
    /* the model's COM point lands on the vehicle's COM: R * com_local + origin == com */
    float back[3] = { p.r[0] * ph->com[0] + p.r[1] * ph->com[1] + p.r[2] * ph->com[2] + p.origin[0],
                      p.r[3] * ph->com[0] + p.r[4] * ph->com[1] + p.r[5] * ph->com[2] + p.origin[1],
                      p.r[6] * ph->com[0] + p.r[7] * ph->com[1] + p.r[8] * ph->com[2] + p.origin[2] };
    for (int k = 0; k < 3; k++) CHECK(fabsf(back[k] - v->com[k]) < 1e-4f, "com round trip axis %d", k);
    CHECK(p.steer_clip == t->steering_clip && p.speed_clip == t->ground_speed_clip, "clip indices come from the type row");
    CHECK(t->steer_frames == 3 && fabsf(p.steer_frame - 1.0f) < 1e-5f, "straight wheels: the centre cell of the grid (%f)", p.steer_frame);
    CHECK(p.susp_count == t->susp_count && p.susp_count == 4, "four suspension overlays");
    for (unsigned s = 0; s < p.susp_count; s++) CHECK(p.susp_value[s] >= 0.0f && p.susp_value[s] <= 1.0f && p.susp_clip[s] == defs.suspension[t->first_susp + s].clip, "suspension %u", s);
    /* steering: turn / yaw_delta, clamped to the outer cells, left positive (aiming_screen_apply) */
    v->turn = 0.5235988f;
    vehicle_node_pose(&defs, v, &p);
    CHECK(fabsf(p.steer_frame - (1.0f + 0.5235988f / t->steer_yaw_bound)) < 1e-5f, "30 degrees of turn is cell %f", p.steer_frame);
    v->turn = 2.0f;
    vehicle_node_pose(&defs, v, &p);
    CHECK(p.steer_frame == 2.0f, "clamped to the last cell");
    v->turn = -2.0f;
    vehicle_node_pose(&defs, v, &p);
    CHECK(p.steer_frame == 0.0f, "clamped to the first cell");
    /* the ground-speed overlay is wheel / circumference; the suspension byte 0xff is 1.0 */
    v->turn = 0.0f; v->wheel = 0.5f * t->wheel_circumference; v->susp[0] = 255; v->susp[1] = 0; v->susp[2] = 51;
    vehicle_node_pose(&defs, v, &p);
    CHECK(fabsf(p.speed_value - 0.5f) < 1e-5f && p.susp_value[0] == 1.0f && p.susp_value[1] == 0.0f && fabsf(p.susp_value[2] - 0.2f) < 1e-5f, "wheel and suspension values");
    /* a tilted vehicle: the basis stays orthonormal and the COM round trip holds */
    v->forward[0] = 0.8f; v->forward[1] = 0.0f; v->forward[2] = 0.6f; v->up[0] = -0.6f; v->up[1] = 0.0f; v->up[2] = 0.8f;
    vehicle_node_pose(&defs, v, &p);
    float dot_fu = p.r[0] * p.r[2] + p.r[3] * p.r[5] + p.r[6] * p.r[8];
    CHECK(fabsf(dot_fu) < 1e-5f, "forward and up columns are orthogonal");
    /* level of detail (OpenCE render_model cutoffs by index 0 / 50 / 80 / 120 / 250 on the Warthog) */
    dcvh_type_t lt = *t;
    lt.lod_cutoff[0] = 10.0f; lt.lod_cutoff[1] = 50.0f;
    CHECK(vehicle_lod(&lt, 9.9f, 0, 0) == VEHICLE_LOD_NONE, "below cutoff[0] nothing is drawn");
    CHECK(vehicle_lod(&lt, 10.0f, 0, 0) == VEHICLE_LOD_FAR && vehicle_lod(&lt, 49.9f, 0, 0) == VEHICLE_LOD_FAR, "between cutoff[0] and the near slot: far");
    CHECK(vehicle_lod(&lt, 50.0f, 0, 0) == VEHICLE_LOD_NEAR && vehicle_lod(&lt, 4000.0f, 0, 0) == VEHICLE_LOD_NEAR, "from the near slot cutoff up: near");
    CHECK(vehicle_lod(&lt, 4000.0f, 0, 1) == VEHICLE_LOD_FAR && vehicle_lod(&lt, 9.0f, 0, 1) == VEHICLE_LOD_NONE, "list pressure: far for an unoccupied vehicle, the cutoff still culls");
    CHECK(vehicle_lod(&lt, 1.0f, 1, 1) == VEHICLE_LOD_NEAR, "an occupied vehicle is never culled and always near");
    CHECK(t->lod_cutoff[0] == 0.0f, "the Warthog's cutoff[0] is 0: it is never culled (render_model)");
    CHECK(vehicle_driver_seat(&defs, v->type) >= 0 && (defs.seats[t->first_seat + vehicle_driver_seat(&defs, v->type)].flags & DCVH_SEAT_DRIVER), "the driver seat is found");
    /* vehicle_aim_pose must leave fire_clip / fire_frame untouched (Shade Turret recoil overlay) */
    vehicle_node_pose(&defs, v, &p);
    CHECK(p.fire_clip == -1 && p.fire_frame == 0.0f, "vehicle_node_pose initializes fire_clip / fire_frame");
    p.fire_clip = 2; p.fire_frame = 6.5f;
    (void)vehicle_aim_pose(&defs, v, 0.2f, -0.1f, &p);
    CHECK(p.fire_clip == 2 && p.fire_frame == 6.5f, "vehicle_aim_pose without aims preserves fire_clip / fire_frame");
    dcvh_aim_t synth_aims[16];
    memset(synth_aims, 0, sizeof(synth_aims));
    for (unsigned i = 0; i < 16; i++) synth_aims[i].clip = -1;
    if (v->type < 16) {
        synth_aims[v->type] = (dcvh_aim_t){ .clip = 1, .yaw_neg = 1, .yaw_pos = 1, .pitch_neg = 1, .pitch_pos = 1,
                                            .yaw_neg_delta = 0.5f, .yaw_pos_delta = 0.5f, .pitch_neg_delta = 0.5f, .pitch_pos_delta = 0.5f };
        vehicle_defs_t dcopy = defs;
        dcopy.aims = synth_aims;
        int aimed = vehicle_aim_pose(&dcopy, v, 0.2f, -0.1f, &p);
        CHECK(aimed == 1 && p.aim_clip == 1 && p.fire_clip == 2 && p.fire_frame == 6.5f,
              "vehicle_aim_pose with aiming screen preserves fire_clip (%d) and fire_frame (%.1f)", p.fire_clip, p.fire_frame);
    }
}


/* ---------------------------------------------------------------------------------------------------------------------------------------------
 * P-B4: driver mode */

/* Seat markers for the tests, in the model frame (x forward, y left, z up), identity axes: driver left, passenger right, gunner behind.  The real
 * markers come from the model's DCMD table at run time (level.c vehicle_seats_setup); these only give the seats somewhere to be. */
static void test_markers(vehicle_marker_t m[VEHICLE_MAX_SEATS]) {
    memset(m, 0, sizeof(vehicle_marker_t) * VEHICLE_MAX_SEATS);
    const float pos[3][3] = { { 0.0f, 0.35f, 0.45f }, { 0.0f, -0.35f, 0.45f }, { -1.1f, 0.0f, 0.7f } };   /* the fixture's seat order: driver, passenger, gunner */
    for (int s = 0; s < 3; s++) {
        m[s].ok = 1;
        memcpy(m[s].pos, pos[s], 12);
        m[s].r[0] = m[s].r[4] = m[s].r[8] = 1.0f;
    }
}
static void to_world(const vehicle_t *v, float x, float y, float z, float out[3]) {
    float local[3] = { x, y, z };
    vehicle_model_to_world(&defs, v, local, out);
}
static float dist3(const float a[3], const float b[3]) { return sqrtf((a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]) + (a[2] - b[2]) * (a[2] - b[2])); }

static void test_action_priority(void) {
    vehicle_action_t a;
    /* players.h order: swap_for_weapon 6 < enter_vehicle 8 < touch_device 10 < flip 11 */
    CHECK(VEH_ACT_PICKUP_WEAPON == 2 && VEH_ACT_EXIT_VEHICLE == 3 && VEH_ACT_SWAP_WEAPON == 6 && VEH_ACT_ADD_WEAPON == 7 && VEH_ACT_ENTER_VEHICLE == 8 &&
          VEH_ACT_TOUCH_DEVICE == 10 && VEH_ACT_FLIP_VEHICLE == 11, "the OpenCE action result order");
    vehicle_action_reset(&a);
    CHECK(vehicle_action_offer(&a, VEH_ACT_SWAP_WEAPON, 7, -1, 0.3f) && a.result == VEH_ACT_SWAP_WEAPON, "a weapon lying next to the player is offered");
    CHECK(vehicle_action_offer(&a, VEH_ACT_ENTER_VEHICLE, 2, 0, 1.4f) && a.result == VEH_ACT_ENTER_VEHICLE && a.object == 2 && a.seat == 0,
          "weapon first, then the seat: enter_vehicle wins although the weapon is nearer");
    vehicle_action_reset(&a);
    vehicle_action_offer(&a, VEH_ACT_ENTER_VEHICLE, 2, 0, 1.4f);
    CHECK(!vehicle_action_offer(&a, VEH_ACT_SWAP_WEAPON, 7, -1, 0.1f) && a.result == VEH_ACT_ENTER_VEHICLE, "seat first, then the weapon: the seat stays");
    CHECK(!vehicle_action_offer(&a, VEH_ACT_ADD_WEAPON, 7, -1, 0.1f) && !vehicle_action_offer(&a, VEH_ACT_PICKUP_WEAPON, 7, -1, 0.1f), "lower results never take it");
    CHECK(vehicle_action_offer(&a, VEH_ACT_ENTER_VEHICLE, 3, 1, 0.9f) && a.object == 3, "an equal result wins when it is nearer");
    CHECK(!vehicle_action_offer(&a, VEH_ACT_ENTER_VEHICLE, 4, 1, 0.9f) && !vehicle_action_offer(&a, VEH_ACT_ENTER_VEHICLE, 4, 1, 1.5f) && a.object == 3, "and not when it is as far or farther");
    CHECK(vehicle_action_offer(&a, VEH_ACT_TOUCH_DEVICE, 9, -1, 5.0f), "a device outranks a seat");
    CHECK(vehicle_action_offer(&a, VEH_ACT_FLIP_VEHICLE, 5, -1, 50.0f), "flip always wins");
}

static void test_seat_selection(void) {
    fresh();
    vehicle_marker_t mk[VEHICLE_MAX_SEATS];
    test_markers(mk);
    int vi = spawn(10.0f, 5.0f, 0.7f);
    vehicle_t *v = &vs.v[vi];
    settle(vi, 600);
    const dcvh_type_t *t = &defs.types[v->type];
    CHECK(t->seat_count == 3, "three Warthog seats");
    float entry[3], seat[3], c[3];
    CHECK(vehicle_seat_points(&defs, v, 0, &mk[0], entry, seat), "the driver seat has entry and seat points");
    float want_seat[3];
    to_world(v, 0.0f, 0.35f, 0.45f, want_seat);
    CHECK(dist3(seat, want_seat) < 1e-4f, "the exit / seat point is the marker");
    const float *eo = defs.seats[t->first_seat].enter_offset;
    float want_entry[3];
    to_world(v, eo[0], 0.35f + eo[1], 0.45f + eo[2], want_entry);
    CHECK(dist3(entry, want_entry) < 1e-4f, "the entry point is the marker times the baked enter_offset (identity axes)");
    /* a body centre beside the driver door: 0.6 wu out from the entry point passes the 1.0 wu test, 1.3 fails (SPEC D5) */
    int s = -1;
    float d = 0;
    to_world(v, eo[0], 0.35f + eo[1] + 0.6f, 0.45f + eo[2], c);
    CHECK(vehicle_find_seat(&defs, v, mk, c, &s, &d) == VEHICLE_SEAT_AVAILABLE && s == 0 && fabsf(d - 0.6f) < 0.01f, "0.6 wu beside the door: the driver seat (%d, %f)", s, d);
    to_world(v, eo[0], 0.35f + eo[1] + 1.3f, 0.45f + eo[2], c);
    CHECK(vehicle_find_seat(&defs, v, mk, c, &s, NULL) == VEHICLE_SEAT_NONE && s == -1, "1.3 wu out: no seat");
    to_world(v, eo[0], 0.35f + eo[1] + 0.99f, 0.45f + eo[2], c);
    CHECK(vehicle_find_seat(&defs, v, mk, c, &s, NULL) == VEHICLE_SEAT_AVAILABLE, "0.99 wu is inside the test");
    to_world(v, eo[0], 0.35f + eo[1] + 1.01f, 0.45f + eo[2], c);
    CHECK(vehicle_find_seat(&defs, v, mk, c, &s, NULL) == VEHICLE_SEAT_NONE, "1.01 wu is outside it");
    /* standing exactly on the entry point: distance 0 (the fsrra magnitude of a zero vector is NaN, shz_sqrtf is not) */
    to_world(v, eo[0], 0.35f + eo[1], 0.45f + eo[2], c);
    CHECK(vehicle_find_seat(&defs, v, mk, c, &s, &d) == VEHICLE_SEAT_AVAILABLE && s == 0 && d < 1e-3f && isfinite(d), "distance 0 is a seat (%f)", d);
    /* the seat itself counts too */
    to_world(v, 0.95f, 0.35f, 0.45f, c);
    CHECK(vehicle_find_seat(&defs, v, mk, c, &s, &d) == VEHICLE_SEAT_AVAILABLE && s == 0 && fabsf(d - 0.95f) < 0.01f, "min(entry, seat) distance: 0.95 from the marker, 1.008 from the entry: the seat alone is enough (%f)", d);
    /* not enterable, no marker, no label, requires_driver, enterable flag */
    dcvh_seat_t *rows = (dcvh_seat_t *)defs.seats + t->first_seat;
    uint32_t f0 = rows[0].flags;
    rows[0].flags |= DCVH_SEAT_NOT_ENTERABLE;
    CHECK(vehicle_find_seat(&defs, v, mk, c, &s, NULL) == VEHICLE_SEAT_NONE, "a seat the Chief cannot enter is never offered");
    rows[0].flags = f0;
    mk[0].ok = 0;
    CHECK(vehicle_find_seat(&defs, v, mk, c, &s, NULL) == VEHICLE_SEAT_NONE, "no marker, no seat");
    mk[0].ok = 1;
    char l0 = rows[0].label[0];
    rows[0].label[0] = 0;
    CHECK(vehicle_find_seat(&defs, v, mk, c, &s, NULL) == VEHICLE_SEAT_NONE, "an empty label is never offered");
    rows[0].label[0] = l0;
    rows[0].flags |= DCVH_SEAT_REQUIRES_DRIVER;
    CHECK(vehicle_find_seat(&defs, v, mk, c, &s, NULL) == VEHICLE_SEAT_NONE, "requires_driver: unusable while the vehicle has no driver");
    v->driver = 5;
    CHECK(vehicle_find_seat(&defs, v, mk, c, &s, NULL) == VEHICLE_SEAT_NONE, "... and the driver seat is taken by that driver anyway");
    v->driver = -1;
    rows[0].flags = f0;
    /* a taken seat is not offered (no eviction in the port) */
    v->rider[0] = 2;
    CHECK(vehicle_find_seat(&defs, v, mk, c, &s, NULL) == VEHICLE_SEAT_NONE, "an occupied seat is never offered");
    v->rider[0] = 0;
    v->enterable = 0;
    CHECK(vehicle_find_seat(&defs, v, mk, c, &s, NULL) == VEHICLE_SEAT_NONE, "unit_set_enterable_by_player 0: nothing is offered");
    v->enterable = 1;
    CHECK(vehicle_find_seat(&defs, v, NULL, c, &s, NULL) == VEHICLE_SEAT_NONE, "no marker table");

    /* the 1.5 scale: a non-driver seat after a driver seat is measured 1.5 times as far.  Two seats 0.5 and dp from the centre c0. */
    float c0[3];
    to_world(v, 3.0f, 0.0f, 0.5f, c0);
    for (int k = 0; k < 2; k++) {
        float dp = k == 0 ? 0.4f : 0.3f;                   /* 0.4 * 1.5 = 0.6 > 0.5 : the driver stays; 0.3 * 1.5 = 0.45 < 0.5 : the passenger wins */
        test_markers(mk);
        mk[0].pos[0] = 3.0f + 0.5f; mk[0].pos[1] = 0.0f; mk[0].pos[2] = 0.5f;
        mk[1].pos[0] = 3.0f - dp;   mk[1].pos[1] = 0.0f; mk[1].pos[2] = 0.5f;
        mk[2].pos[0] = 50.0f;
        CHECK(vehicle_find_seat(&defs, v, mk, c0, &s, &d) == VEHICLE_SEAT_AVAILABLE, "two seats in reach");
        CHECK(s == (k == 0 ? 0 : 1), "x1.5 rule at dp %.1f: seat %d", dp, s);
    }
    /* a non-driver seat BEFORE a driver seat is not scaled (the scale only applies once the best so far is a driver seat) */
    test_markers(mk);
    mk[0].pos[0] = 3.0f - 0.45f; mk[0].pos[1] = 0.0f; mk[0].pos[2] = 0.5f;   /* the driver, farther */
    mk[1].pos[0] = 3.0f + 0.4f;  mk[1].pos[1] = 0.0f; mk[1].pos[2] = 0.5f;
    mk[2].pos[0] = 50.0f;
    /* index order is driver (0) first, so the driver is evaluated first and the passenger carries the scale: 0.4 * 1.5 > 0.45 */
    CHECK(vehicle_find_seat(&defs, v, mk, c0, &s, NULL) == VEHICLE_SEAT_AVAILABLE && s == 0, "the driver seat keeps a closer-looking passenger seat away");
}

static void test_examine_preconditions(void) {
    fresh();
    vehicle_marker_t mk[VEHICLE_MAX_SEATS];
    test_markers(mk);
    int vi = spawn(10.0f, 5.0f, 0.7f);
    vehicle_t *v = &vs.v[vi];
    settle(vi, 600);
    float c[3];
    to_world(v, 0.0f, 0.35f + 0.38f, 0.45f, c);
    vehicle_action_t a;
    vehicle_action_reset(&a);
    CHECK(vehicle_examine_player(&defs, v, vi, mk, c, 0.0f, &a) && a.result == VEH_ACT_ENTER_VEHICLE && a.object == vi && a.seat == 0, "a resting Warthog with the player beside the door: enter offered");
    CHECK(a.distance > 0.0f, "the distance is to the vehicle");
    /* the player walking: 1.6 wu/s is 0.053 wu/tick, squared 0.0028 < 0.01 */
    vehicle_action_reset(&a);
    CHECK(vehicle_examine_player(&defs, v, vi, mk, c, 0.053f * 0.053f, &a), "walking pace still enters");
    vehicle_action_reset(&a);
    CHECK(!vehicle_examine_player(&defs, v, vi, mk, c, 0.0101f, &a) && a.result == VEH_ACT_RELOAD, "a player faster than sqrt(0.01) wu/tick cannot");
    float ang[3] = { 0.0f, 0.0f, 0.0f };
    memcpy(ang, v->ang, 12);
    v->ang[2] = 0.11f;
    CHECK(!vehicle_examine_player(&defs, v, vi, mk, c, 0.0f, &a), "a vehicle turning faster than 0.1 rad/tick cannot be entered");
    memcpy(v->ang, ang, 12);
    float up2 = v->up[2];
    v->up[2] = 0.6f;
    vehicle_action_reset(&a);
    CHECK(vehicle_examine_player(&defs, v, vi, mk, c, 0.0f, &a) && a.result == VEH_ACT_FLIP_VEHICLE && a.seat == -1,
          "a tipped vehicle (up.z <= 0.7071) is not entered: the player beside it is offered the flip (players.c :4161, CE fidelity G / V2)");
    vehicle_action_reset(&a);
    v->up[2] = 0.72f;
    CHECK(vehicle_examine_player(&defs, v, vi, mk, c, 0.0f, &a), "up.z 0.72 is upright enough");
    v->up[2] = up2;
    v->enterable = 0;
    CHECK(!vehicle_examine_player(&defs, v, vi, mk, c, 0.0f, &a), "not enterable by the player");
    v->enterable = 1;
    /* with a weapon on offer first, in both orders, the vehicle wins and the loser does not matter */
    vehicle_action_reset(&a);
    vehicle_action_offer(&a, VEH_ACT_SWAP_WEAPON, 11, -1, 0.1f);
    CHECK(vehicle_examine_player(&defs, v, vi, mk, c, 0.0f, &a) && a.result == VEH_ACT_ENTER_VEHICLE, "weapon nearby, then the vehicle: the vehicle wins");
    vehicle_action_reset(&a);
    vehicle_action_offer(&a, VEH_ACT_ENTER_VEHICLE, vi, 0, 0.5f);
    CHECK(!vehicle_action_offer(&a, VEH_ACT_SWAP_WEAPON, 11, -1, 0.1f) && a.result == VEH_ACT_ENTER_VEHICLE, "vehicle first, then the weapon: the vehicle stays");
}

/* 9c P1, riders get out: units.c:5168 unit_find_nearby_seat (an occupied seat whose AI occupant ai_try_vehicle_eviction accepts is _unit_nearby_seat_occupied), units.c:2993
 * unit_can_enter_seat (an enemy rider refuses the player every seat), players.c :4117-4155 (EVICT_VEHICLE 9 outranks ENTER_VEHICLE 8), players.c:1961 / ai.c:896 the stimulus,
 * units/bipeds.c:4245 rider_ejection, ai/actions.c:4232 / :3778 the 180 tick ignore window. */
static void test_eviction(void) {
    fresh();
    vehicle_marker_t mk[VEHICLE_MAX_SEATS];
    test_markers(mk);
    int vi = spawn(10.0f, 5.0f, 0.7f), vj = spawn_p(1, 30.0f, 5.0f, 0.0f);
    vehicle_t *v = &vs.v[vi];
    settle(vi, 600);
    const float *eo = defs.seats[defs.types[v->type].first_seat].enter_offset;
    float c[3];
    to_world(v, eo[0], 0.35f + eo[1] + 0.5f, 0.45f + eo[2], c);   /* beside the driver door */
    int s = -1;
    float d = 0.0f;
    CHECK(vehicle_enter_actor(&vs, &defs, vi, 0, 4) && v->driver == 5, "a marine drives (actor slot 4)");
    const vehicle_entrant_t none = { 0, 0 }, friendly = { 1u, 0 }, enemy = { 0, 1 };
    CHECK(vehicle_find_seat(&defs, v, mk, c, &s, NULL) != VEHICLE_SEAT_OCCUPIED && s != 0, "no entrant rule: the driver's seat is not offered (%d)", s);
    CHECK(vehicle_find_seat_for(&defs, v, mk, c, &none, &s, NULL) != VEHICLE_SEAT_OCCUPIED && s != 0, "an occupant that ai_try_vehicle_eviction refuses: not offered");
    CHECK(vehicle_find_seat_for(&defs, v, mk, c, &friendly, &s, &d) == VEHICLE_SEAT_OCCUPIED && s == 0 && d < 1.0f, "a friendly AI driver: the driver's seat is _occupied (%d %f)", s, d);
    vehicle_action_t a;
    vehicle_action_reset(&a);
    CHECK(vehicle_examine_player_for(&defs, v, vi, mk, c, 0.0f, &friendly, &a) && a.result == VEH_ACT_EVICT_VEHICLE && a.object == vi && a.seat == 0, "the offer is EVICT_VEHICLE for that seat");
    vehicle_action_reset(&a);
    vehicle_action_offer(&a, VEH_ACT_ENTER_VEHICLE, vj, 1, 0.1f);
    CHECK(vehicle_examine_player_for(&defs, v, vi, mk, c, 0.0f, &friendly, &a) && a.result == VEH_ACT_EVICT_VEHICLE, "evict (9) outranks a nearer enter (8) of another vehicle");
    CHECK(vehicle_seat_state(&defs, v, 0, &friendly) == VEHICLE_SEAT_OCCUPIED && vehicle_seat_state(&defs, v, 1, &friendly) == VEHICLE_SEAT_AVAILABLE, "seat states");
    /* the press: the stimulus, no swap; a seat with no actor (empty, reserved squad unit, the player) takes none */
    CHECK(vehicle_evict_request(&vs, vi, 0) && v->evict == 1u && v->rider[0] == 2, "the press gives the driver the stimulus; it still sits");
    CHECK(!vehicle_evict_request(&vs, vi, 1) && !vehicle_evict_request(&vs, vi, 99) && v->evict == 1u, "an empty seat has nobody to evict");
    vehicle_exit_actor(&vs, vi, 0);
    CHECK(v->evict == 0 && v->driver == -1 && vehicle_seat_state(&defs, v, 0, &friendly) == VEHICLE_SEAT_AVAILABLE, "the rider got out: the seat is free, the stimulus gone with it");
    /* OpenCE's `||`: a nearer occupied passenger seat wins over a farther free driver seat; a farther occupied one does not */
    {
        float c0[3];
        to_world(v, 3.0f, 0.0f, 0.5f, c0);
        test_markers(mk);
        mk[0].pos[0] = 3.0f + 0.6f; mk[0].pos[1] = 0.0f; mk[0].pos[2] = 0.5f;   /* the free driver seat, 0.6 */
        mk[1].pos[0] = 3.0f - 0.3f; mk[1].pos[1] = 0.0f; mk[1].pos[2] = 0.5f;   /* the passenger, 0.3: 0.3 * 1.5 < 0.6 */
        mk[2].pos[0] = 50.0f;
        CHECK(vehicle_enter_actor(&vs, &defs, vi, 1, 6), "a marine in the passenger seat");
        const vehicle_entrant_t p1 = { 2u, 0 };
        CHECK(vehicle_find_seat_for(&defs, v, mk, c0, &p1, &s, NULL) == VEHICLE_SEAT_OCCUPIED && s == 1, "the nearer occupied seat (%d)", s);
        mk[1].pos[0] = 3.0f - 0.5f;   /* 0.5 * 1.5 > 0.6: the free driver seat stays */
        CHECK(vehicle_find_seat_for(&defs, v, mk, c0, &p1, &s, NULL) == VEHICLE_SEAT_AVAILABLE && s == 0, "the farther occupied seat loses to the free one (%d)", s);
        vehicle_exit_actor(&vs, vi, 1);
        test_markers(mk);
    }
    /* unit_can_enter_seat: an enemy rider refuses the player every free seat; a friendly AI rider's seat may still be evicted (the occupant is reported) */
    CHECK(vehicle_find_seat_for(&defs, v, mk, c, &enemy, &s, NULL) == VEHICLE_SEAT_NONE && s == -1, "an enemy aboard: nothing is offered");
    CHECK(vehicle_seat_state(&defs, v, 0, &enemy) == VEHICLE_SEAT_NONE && vehicle_seat_state(&defs, v, 1, &enemy) == VEHICLE_SEAT_NONE, "every free seat refused");
    CHECK(vehicle_enter_actor(&vs, &defs, vi, 0, 4), "the friendly driver again");
    const vehicle_entrant_t both = { 1u, 1 };
    CHECK(vehicle_seat_state(&defs, v, 0, &both) == VEHICLE_SEAT_OCCUPIED, "an enemy aboard does not hide the friendly occupant (units.c :5205 occupant_unit_index)");
    vehicle_exit_actor(&vs, vi, 0);
    /* rider_ejection: upside down AND on the ground */
    float up0[3];
    memcpy(up0, v->up, 12);
    const uint8_t g0 = v->ground_points;
    CHECK(!vehicle_ejects_riders(v), "upright: nobody is thrown out");
    v->up[0] = v->up[1] = 0.0f; v->up[2] = -1.0f;
    v->ground_points = 0;
    CHECK(!vehicle_ejects_riders(v), "upside down in the air: not yet");
    v->ground_points = 1;
    CHECK(vehicle_ejects_riders(v), "upside down on the ground: the riders leave");
    v->up[2] = 0.0f;
    CHECK(!vehicle_ejects_riders(v), "on its side (up.k 0): not thrown out (the test is up.k < 0)");
    memcpy(v->up, up0, 12); v->ground_points = g0;
    /* the ignore window: 180 ticks, that vehicle only, that unit only; a vehicle made later in the same slot is another vehicle */
    vehicle_ignore_set(&vs, 7, vi);
    CHECK(vehicle_ignored(&vs, 7, vi) && !vehicle_ignored(&vs, 7, vj) && !vehicle_ignored(&vs, 8, vi), "unit 7 ignores vehicle %d only", vi);
    vs.tick += VEHICLE_IGNORE_TICKS - 1;
    CHECK(vehicle_ignored(&vs, 7, vi), "tick 179: still");
    vs.tick += 1;
    CHECK(!vehicle_ignored(&vs, 7, vi), "tick 180: game_time < vehicle_ignore_time is false");
    vehicle_ignore_set(&vs, 7, vi);
    vs.v[vi].serial += 1000;
    CHECK(!vehicle_ignored(&vs, 7, vi), "another vehicle in the slot is not ignored");
    vs.v[vi].serial -= 1000;
    for (unsigned k = 0; k < VEHICLE_IGNORE_MAX + 4; k++) { vs.tick++; vehicle_ignore_set(&vs, 100 + k, vi); }
    CHECK(vehicle_ignored(&vs, 100 + VEHICLE_IGNORE_MAX + 3, vi) && !vehicle_ignored(&vs, 100, vi), "a full table drops the row that ends first");
    /* physics.c:1136-1139: a unit is not run over by the vehicle it left less than 90 ticks ago (every unit, by spawn id and the vehicle's serial) */
    vs.tick = 1000;
    vehicle_exit_note(&vs, 7, vi);
    CHECK(vehicle_exit_graced(&vs, 7, vi) && !vehicle_exit_graced(&vs, 8, vi) && !vehicle_exit_graced(&vs, 7, vj), "unit 7 is graced for vehicle %d only", vi);
    vs.tick = 1000 + VEHICLE_RUNOVER_GRACE;
    CHECK(vehicle_exit_graced(&vs, 7, vi), "tick exit + 90: still graced (damage only when game_time > exit + 90)");
    vs.tick = 1000 + VEHICLE_RUNOVER_GRACE + 1;
    CHECK(!vehicle_exit_graced(&vs, 7, vi), "tick exit + 91: over");
    vs.tick = 1000; vehicle_exit_note(&vs, 7, vi);
    vs.v[vi].serial += 1000;
    CHECK(!vehicle_exit_graced(&vs, 7, vi), "another vehicle in the slot (new serial) never inherits the grace");
    vs.v[vi].serial -= 1000;
    vs.tick = 0xfffffff0u; vehicle_exit_note(&vs, 9, vi); vs.tick += 60;   /* the tick counter wraps: a signed compare */
    CHECK(vehicle_exit_graced(&vs, 9, vi), "across the 32 bit wrap: still graced");
    vs.tick = 0xfffffff0u + 95u; CHECK(!vehicle_exit_graced(&vs, 9, vi), "and over 95 ticks after it, across the wrap");
    /* the rows hold 16 bit ticks: a row must be freed when its window ends, or it reads as graced again 32768 ticks later (and every 65536) */
    vs.tick = 5000; vehicle_exit_note(&vs, 31, vi);
    int graced_after = 0, graced_at_90 = 0;
    for (unsigned k = 1; k <= 70000u; k++) {   /* 38.9 minutes of ticks, the update runs vehicle_exit_expire after every vs->tick++ */
        vs.tick = 5000 + k; vehicle_exit_expire(&vs);
        if (k <= VEHICLE_RUNOVER_GRACE) graced_at_90 += vehicle_exit_graced(&vs, 31, vi);
        else graced_after += vehicle_exit_graced(&vs, 31, vi);
    }
    CHECK(graced_at_90 == VEHICLE_RUNOVER_GRACE && graced_after == 0, "one exit, then 70000 ticks: graced for the 90 ticks of the window, never again (%d, %d); +32768 and +65536 included", graced_at_90, graced_after);
    for (unsigned k = 0; k < VEHICLE_EXIT_MAX + 3; k++) { vs.tick = 2000 + k; vehicle_exit_note(&vs, 200 + k, vi); }
    CHECK(!vehicle_exit_graced(&vs, 200, vi) && vehicle_exit_graced(&vs, 200 + VEHICLE_EXIT_MAX + 2, vi), "a full table drops the row that ends first");
    vs.tick = 1000; vehicle_exit_note(&vs, 7, vi);
    const vehicles_t copy = vs;
    vehicles_init(&vs);
    CHECK(!vehicle_exit_graced(&vs, 7, vi), "vehicles_init (a new run, a map, a revert) clears the grace");
    CHECK(vehicle_exit_graced(&copy, 7, vi), "the checkpoint copy keeps it (vehicles_t is copied whole)");
}

static void test_enter_exit_state(void) {
    fresh();
    int vi = spawn(10.0f, 5.0f, 0.7f), vj = spawn_p(1, 30.0f, 5.0f, 0.0f);
    vehicle_t *v = &vs.v[vi];
    settle(vi, 600);
    CHECK(vehicle_player_seat(v) == -1, "nobody seated");
    CHECK(!vehicle_enter(&vs, &defs, vi, 5, 10) && !vehicle_enter(&vs, &defs, -1, 0, 10) && !vehicle_enter(&vs, &defs, VEHICLE_MAX - 1, 0, 10), "bad seat and bad vehicle are refused");
    CHECK(vehicle_enter(&vs, &defs, vi, 0, 6), "enter the driver seat");
    CHECK(v->rider[0] == 1 && v->driver == 0 && v->gunner == -1 && vehicle_player_seat(v) == 0 && vehicle_occupied(v), "seated: rider, driver slot");
    CHECK(v->seat_phase == VEHICLE_PHASE_ENTERING && v->seat_ticks == 6 && !v->at_rest, "the enter clip runs, the vehicle is awake");
    CHECK(!vehicle_enter(&vs, &defs, vi, 1, 6) && !vehicle_enter(&vs, &defs, vj, 0, 6), "the player cannot take a second seat anywhere");
    CHECK(!vehicle_exit_request(&vs, vi, 4), "exit while entering: the unit is busy");
    /* the player drives from the first tick even while the enter clip plays (units.c unit_update: a player driver's control is copied in any state) */
    ctl[vi].throttle_i = 1.0f; ctl[vi].facing[0] = cosf(0.7f); ctl[vi].facing[1] = sinf(0.7f);
    tick();
    CHECK(v->throttle_i == 1.0f && v->seat_phase == VEHICLE_PHASE_ENTERING && v->seat_ticks == 5, "controls apply while entering (throttle %f, %d ticks left)", v->throttle_i, v->seat_ticks);
    run(5);
    CHECK(v->seat_phase == VEHICLE_PHASE_SEATED && v->seat_ticks == 0, "seated after the clip");
    CHECK(v->speed > 0.0f, "and the vehicle is moving");
    CHECK(v->door_state == VEH_DOOR_IDLE, "a door that never opened is not closed by a driver's entry (nothing to close)");
    CHECK(vehicle_exit_request(&vs, vi, 3) && v->seat_phase == VEHICLE_PHASE_EXITING, "exit begins");
    CHECK(v->door_state == VEH_DOOR_OPENING, "the driver's exit opens the vehicle (units.c :4885 unit_try_and_exit_seat: unit_open)");
    CHECK(!vehicle_exit_request(&vs, vi, 3), "a second request while exiting does nothing");
    tick();
    CHECK(v->throttle_i == 1.0f && v->driver == 0, "the driver keeps the controls during the exit clip");
    run(2);
    CHECK(v->seat_phase == VEHICLE_PHASE_EXIT_DONE && v->rider[0] == 1, "the clip is over, the exit not yet done");
    vs.tick = 1234;
    vehicle_exit_finish(&vs, vi);
    CHECK(v->rider[0] == 0 && v->driver == -1 && v->seat_phase == VEHICLE_PHASE_SEATED && !vehicle_occupied(v), "left: seat and driver slot clear");
    CHECK(vehicle_enter(&vs, &defs, vi, 0, 0) && v->door_state == VEH_DOOR_CLOSING, "the driver's entry closes the open vehicle (units.c :10437 unit_close)");
    CHECK(vehicle_exit_request(&vs, vi, 0) && v->door_state == VEH_DOOR_OPENING, "and its next exit opens it again");
    vehicle_exit_finish(&vs, vi);
    CHECK(vs.last_exit_vehicle == vi && vs.last_exit_tick == 1234, "last vehicle and exit time are recorded");
    tick();
    CHECK(v->throttle_i == 0.0f, "no driver, no throttle");
    /* the passenger and gunner seats do not take the driver slot */
    CHECK(vehicle_enter(&vs, &defs, vi, 1, 0) && v->driver == -1 && v->gunner == -1 && v->seat_phase == VEHICLE_PHASE_SEATED, "passenger: no slot, no clip");
    vehicle_exit_finish(&vs, vi);
    CHECK(vehicle_enter(&vs, &defs, vi, 2, 0) && v->gunner == 0 && v->driver == -1, "gunner takes the gunner slot");
    CHECK(vehicle_exit_request(&vs, vi, 0) && v->seat_phase == VEHICLE_PHASE_EXIT_DONE, "a zero tick exit is done at once");
    vehicle_exit_finish(&vs, vi);
    CHECK(v->gunner == -1, "gunner slot cleared");
    /* E1 (fa3a159, units.c :10424-10438): the driver's door closes at the END of the enter clip (seat_tick), at once only when there is no clip (vehicle_enter) */
    CHECK(v->door_state == VEH_DOOR_OPENING, "the door is still open after the last exit");
    CHECK(vehicle_enter(&vs, &defs, vi, 0, 3) && v->door_state == VEH_DOOR_OPENING && v->seat_phase == VEHICLE_PHASE_ENTERING, "enter with a clip: the door stays OPENING at the enter");
    run(2);
    CHECK(v->seat_phase == VEHICLE_PHASE_ENTERING && v->seat_ticks == 1 && v->door_state == VEH_DOOR_OPENING, "still entering, door still OPENING (%d ticks left)", v->seat_ticks);
    run(1);
    CHECK(v->seat_phase == VEHICLE_PHASE_SEATED && v->door_state == VEH_DOOR_CLOSING, "the clip ends: seated and the door CLOSING");
    CHECK(vehicle_exit_request(&vs, vi, 0) && v->door_state == VEH_DOOR_OPENING, "the exit opens it again");
    vehicle_exit_finish(&vs, vi);
    CHECK(vehicle_enter(&vs, &defs, vi, 0, 0) && v->door_state == VEH_DOOR_CLOSING && v->seat_phase == VEHICLE_PHASE_SEATED, "enter with no clip: closed at once");
    CHECK(vehicle_exit_request(&vs, vi, 0) && v->door_state == VEH_DOOR_OPENING, "re-open for the cases below");
    vehicle_exit_finish(&vs, vi);
    CHECK(vehicle_enter(&vs, &defs, vi, 1, 3) && v->door_state == VEH_DOOR_OPENING, "a passenger enter with a clip never closes the driver door");
    run(3);
    CHECK(v->seat_phase == VEHICLE_PHASE_SEATED && v->door_state == VEH_DOOR_OPENING, "and the passenger clip end leaves it OPENING");
    vehicle_exit_finish(&vs, vi);
    /* a driver that is an actor, a taken seat, a seat the Chief cannot enter */
    v->driver = 3;
    CHECK(!vehicle_enter(&vs, &defs, vi, 0, 0), "a driver slot held by an actor is never stolen");
    v->driver = -1; v->rider[1] = 2;
    CHECK(!vehicle_enter(&vs, &defs, vi, 1, 0), "a seat taken by an actor is refused");
    v->rider[1] = 0;
    dcvh_seat_t *rows = (dcvh_seat_t *)defs.seats + defs.types[v->type].first_seat;
    rows[1].flags |= DCVH_SEAT_NOT_ENTERABLE;
    CHECK(!vehicle_enter(&vs, &defs, vi, 1, 0), "not_enterable is refused");
    rows[1].flags &= ~DCVH_SEAT_NOT_ENTERABLE;
    /* leaving a destroyed vehicle: nothing to finish */
    vehicle_enter(&vs, &defs, vi, 0, 0);
    vehicle_destroy(&vs, vi);
    CHECK(vehicle_player_seat(&vs.v[vi]) == -1, "a destroyed vehicle holds nobody");
    vehicle_exit_finish(&vs, vi);   /* harmless */
    CHECK(vehicle_enter(&vs, &defs, vj, 0, 0), "and the player is free to take another");
}

typedef struct { int accept_mask, calls; float seen[5][3]; } fit_ctx_t;
static int fit_cb(void *ctx, const float p[3], float feet[3]) {
    fit_ctx_t *f = ctx;
    int n = f->calls++;
    if (n < 5) memcpy(f->seen[n], p, 12);
    if (!((f->accept_mask >> n) & 1)) return 0;
    feet[0] = p[0]; feet[1] = p[1]; feet[2] = p[2] - 0.5f;
    return 1;
}
static void model_of(const vehicle_t *v, const float world_p[3], float out[3]) {
    /* the inverse of vehicle_model_to_world: F^T * (p - origin) */
    float origin[3], zero[3] = { 0, 0, 0 };
    vehicle_model_to_world(&defs, v, zero, origin);
    float d[3] = { world_p[0] - origin[0], world_p[1] - origin[1], world_p[2] - origin[2] };
    out[0] = d[0] * v->forward[0] + d[1] * v->forward[1] + d[2] * v->forward[2];
    float left[3] = { v->up[1] * v->forward[2] - v->up[2] * v->forward[1], v->up[2] * v->forward[0] - v->up[0] * v->forward[2], v->up[0] * v->forward[1] - v->up[1] * v->forward[0] };
    out[1] = d[0] * left[0] + d[1] * left[1] + d[2] * left[2];
    out[2] = d[0] * v->up[0] + d[1] * v->up[1] + d[2] * v->up[2];
}

static void test_exit_position(void) {
    fresh();
    vehicle_marker_t mk[VEHICLE_MAX_SEATS];
    test_markers(mk);
    int vi = spawn(10.0f, 5.0f, 0.7f);
    vehicle_t *v = &vs.v[vi];
    settle(vi, 600);
    const float radius = 0.2f;
    fit_ctx_t fc = { 0x1f, 0, { { 0 } } };
    vehicle_body_t body = { fit_cb, &fc, radius, 0 };
    float out[3], local[3];
    CHECK(vehicle_exit_position(&defs, v, 0, &mk[0], NULL, &body, out) && fc.calls == 1, "the first candidate fits");
    model_of(v, fc.seen[0], local);
    CHECK(fabsf(local[1] - (0.35f + radius + 0.1f)) < 1e-3f && fabsf(local[0]) < 1e-3f && fabsf(local[2] - 0.45f) < 1e-3f, "left: |lateral| + radius + 0.1 from the centre line (%f %f %f)", local[0], local[1], local[2]);
    CHECK(fabsf(local[1]) >= fabsf(mk[0].pos[1]) + radius, "outside the seat's side of the hull by the body radius");
    CHECK(fabsf(out[2] - (fc.seen[0][2] - 0.5f)) < 1e-5f, "the feet position is what fit returned");
    fc = (fit_ctx_t){ 0x1e, 0, { { 0 } } };
    CHECK(vehicle_exit_position(&defs, v, 0, &mk[0], NULL, &body, out) && fc.calls == 2, "left blocked: right");
    model_of(v, fc.seen[1], local);
    CHECK(local[1] < -(0.35f + radius), "the right candidate is on the other side (%f)", local[1]);
    fc = (fit_ctx_t){ 0x1c, 0, { { 0 } } };
    CHECK(vehicle_exit_position(&defs, v, 0, &mk[0], NULL, &body, out) && fc.calls == 3, "both sides blocked: above the seat");
    model_of(v, fc.seen[2], local);
    CHECK(local[2] > 0.45f + 0.5f && fabsf(local[1] - 0.35f) < 1e-3f, "above (%f)", local[2]);
    fc = (fit_ctx_t){ 0x18, 0, { { 0 } } };
    CHECK(vehicle_exit_position(&defs, v, 0, &mk[0], NULL, &body, out) && fc.calls == 4, "else the seat itself");
    fc = (fit_ctx_t){ 0, 0, { { 0 } } };
    CHECK(!vehicle_exit_position(&defs, v, 0, &mk[0], NULL, &body, out) && fc.calls == 4, "nothing fits: refused after all four candidates (%d)", fc.calls);
    /* the exit clip's hint: tried first when it lands beside the seat, rejected when it would put the body over the hull */
    float hint_out[3] = { 0.0f, 0.5f, 0.0f }, hint_in[3] = { 0.0f, -0.3f, 0.0f };
    fc = (fit_ctx_t){ 0x1f, 0, { { 0 } } };
    CHECK(vehicle_exit_position(&defs, v, 0, &mk[0], hint_out, &body, out) && fc.calls == 1, "a hint beside the seat is the first candidate");
    model_of(v, fc.seen[0], local);
    CHECK(fabsf(local[1] - 0.85f) < 1e-3f, "at the seat marker plus the hint (%f)", local[1]);
    fc = (fit_ctx_t){ 0x1f, 0, { { 0 } } };
    vehicle_exit_position(&defs, v, 0, &mk[0], hint_in, &body, out);
    model_of(v, fc.seen[0], local);
    CHECK(fc.calls == 1 && fabsf(local[1] - (0.35f + radius + 0.1f)) < 1e-3f, "a hint over the hull is dropped: the left candidate is the first");
    /* the lateral candidates never put the body centre inside the hull, whatever seat: passenger on the right, gunner on the centre line */
    for (int s = 1; s < 3; s++) {
        fc = (fit_ctx_t){ 0x1f, 0, { { 0 } } };
        CHECK(vehicle_exit_position(&defs, v, s, &mk[s], NULL, &body, out), "seat %d exits", s);
        model_of(v, fc.seen[0], local);
        CHECK(fabsf(local[1]) >= fabsf(mk[s].pos[1]) + radius, "seat %d lateral %f", s, local[1]);
    }
    mk[0].ok = 0;
    CHECK(!vehicle_exit_position(&defs, v, 0, &mk[0], NULL, &body, out) && !vehicle_exit_position(&defs, v, 9, &mk[0], NULL, &body, out), "no marker or a bad seat: refused");
}

/* OpenCE math/real_math.h uniform_cubic_spline, verbatim, and the window choice of camera_track_splut: the reference of the Hermite form */
static float newton_spline(float f0, float f1, float f2, float f3, float t0, float h, float t) {
    f3 -= f2; f2 -= f1; f1 -= f0; f3 -= f2; f2 -= f1;
    return f0 + (t - t0) / h * (f1 + (t - (t0 + h)) * (f2 + (t - (t0 + 2.0f * h)) * (f3 - f2) / (3.0f * h)) / (2.0f * h));
}
static void opence_track_offset(const float *pts, float pitch, float out[3]) {
    float t = (pitch + 3.14159265f * 0.5f) * (1.0f / 3.14159265f);
    int count = 9, frame = (int)((count - 1) * t), index = frame;
    float h = 1.0f / (count - 1);
    while (index > 0 && (index + 4 > count || index > frame - 1)) index--;
    for (int k = 0; k < 3; k++)
        out[k] = newton_spline(pts[index * 3 + k], pts[(index + 1) * 3 + k], pts[(index + 2) * 3 + k], pts[(index + 3) * 3 + k], index * h, h, t);
}

static void test_camera(void) {
    fresh();
    CHECK(defs.camera_track_count >= 1, "camera tracks in the file");
    /* the driver seat's track: warthog_driver_loose, first and last control points CONFIRMED (SPEC evidence table) */
    int track = defs.seats[defs.types[0].first_seat].camera_track;
    CHECK(track >= 0, "the driver seat has a track");
    const float *pts = defs.camera_tracks[track];
    CHECK(fabsf(pts[0] - 0.597417f) < 1e-4f && fabsf(pts[2] - 3.543103f) < 1e-4f && fabsf(pts[24] - (-1.020858f)) < 1e-4f && fabsf(pts[26] - (-0.180858f)) < 1e-4f,
          "first (0.597, 3.543) and last (-1.021, -0.181) control points of warthog_driver_loose, all three components stored");
    /* pitch k/8 of the way through -90..+90 degrees lands on control point k, exactly */
    for (int k = 0; k <= 8; k++) {
        float pitch = -1.57079633f + 3.14159265f * (float)k / 8.0f, o[3];
        vehicle_camera_offset(&defs, track, pitch, o);
        CHECK(fabsf(o[0] - pts[k * 3]) < 2e-4f && fabsf(o[1] - pts[k * 3 + 1]) < 2e-4f && fabsf(o[2] - pts[k * 3 + 2]) < 2e-4f, "control point %d: (%f %f %f) vs (%f %f %f)", k, o[0], o[1], o[2],
              pts[k * 3], pts[k * 3 + 1], pts[k * 3 + 2]);
    }
    /* shz_vec3_cubic_hermite on the interpolating cubic's tangents equals OpenCE's uniform_cubic_spline: every track, 2001 pitches */
    float worst = 0.0f;
    for (int tr = 0; tr < defs.camera_track_count; tr++) {
        for (int i = 0; i <= 2000; i++) {
            float pitch = -1.57079633f + 3.14159265f * (float)i / 2000.0f, a[3], b[3];
            vehicle_camera_offset(&defs, tr, pitch, a);
            opence_track_offset(defs.camera_tracks[tr], pitch, b);
            for (int k = 0; k < 3; k++) if (fabsf(a[k] - b[k]) > worst) worst = fabsf(a[k] - b[k]);
        }
    }
    printf("  camera spline: worst difference to the OpenCE Newton form over %u tracks: %g\n", (unsigned)defs.camera_track_count, worst);
    CHECK(worst < 1e-4f, "hermite form agrees with uniform_cubic_spline to 1e-4 (%g)", worst);
    float o[3];
    vehicle_camera_offset(&defs, -1, 0.0f, o);
    CHECK(o[0] == 0 && o[1] == 0 && o[2] == 0, "no track: no offset");
    vehicle_camera_offset(&defs, 99, 0.0f, o);
    CHECK(o[0] == 0 && o[2] == 0, "a track past the table: no offset");
    vehicle_camera_offset(&defs, track, 5.0f, o);
    CHECK(fabsf(o[0] - pts[24]) < 2e-4f, "pitch is pinned to +90 degrees");

    /* the camera: at the track offset turned by the facing's heading, looking along the facing */
    int vi = spawn(10.0f, 5.0f, 0.7f);
    vehicle_t *v = &vs.v[vi];
    settle(vi, 600);
    const dcvh_seat_t *seat = &defs.seats[defs.types[v->type].first_seat];
    for (int k = 0; k < 6; k++) {
        float yaw = -3.0f + 1.1f * (float)k, pitch = -0.5f + 0.15f * (float)k;
        vehicle_cam_t c;
        vehicle_camera(&defs, v, 0, NULL, yaw, pitch, NULL, &c);
        float tr[3];
        vehicle_camera_offset(&defs, seat->camera_track, pitch, tr);
        float depth = sqrtf(tr[0] * tr[0] + tr[1] * tr[1] + tr[2] * tr[2]);
        float want[3];
        /* camera = com + heading * i + right * (-j) + z * k, right = (sin yaw, -cos yaw) */
        want[0] = v->com[0] + tr[0] * cosf(yaw) + (-tr[1]) * sinf(yaw);
        want[1] = v->com[1] + tr[0] * sinf(yaw) - (-tr[1]) * cosf(yaw);
        want[2] = v->com[2] + tr[2];
        CHECK(dist3(c.position, want) < 2e-3f, "yaw %.2f pitch %.2f: camera (%f %f %f) vs (%f %f %f)", yaw, pitch, c.position[0], c.position[1], c.position[2], want[0], want[1], want[2]);
        CHECK(fabsf(c.forward[0] - cosf(pitch) * cosf(yaw)) < 1e-5f && fabsf(c.forward[1] - cosf(pitch) * sinf(yaw)) < 1e-5f && fabsf(c.forward[2] - sinf(pitch)) < 1e-5f,
              "it looks along the facing");
        CHECK(fabsf(c.distance - (depth > 0.6f ? depth : 0.6f)) < 1e-4f, "back-off distance max(|track|, 0.6) (%f)", c.distance);
    }
    /* a seat with no camera track: the camera sits at the focus 0.6 back, and nothing is NaN */
    {
        dcvh_seat_t *row0 = (dcvh_seat_t *)defs.seats + defs.types[v->type].first_seat;
        int saved_track = row0->camera_track;
        vehicle_cam_t c2;
        row0->camera_track = -1;
        vehicle_camera(&defs, v, 0, NULL, 0.4f, -0.1f, NULL, &c2);
        CHECK(isfinite(c2.position[0]) && isfinite(c2.position[2]) && fabsf(c2.distance - 0.6f) < 1e-6f, "no track: distance %f", c2.distance);
        row0->camera_track = saved_track;
    }
    /* a camera marker moves the focus base from the centre of mass to the marker */
    vehicle_marker_t cm;
    memset(&cm, 0, sizeof(cm));
    cm.ok = 1; cm.pos[0] = 0.5f; cm.pos[1] = 0.0f; cm.pos[2] = 1.0f;
    cm.r[0] = cm.r[4] = cm.r[8] = 1.0f;
    vehicle_cam_t c0, c1;
    vehicle_camera(&defs, v, 1, NULL, 0.3f, -0.2f, NULL, &c0);
    vehicle_camera(&defs, v, 1, &cm, 0.3f, -0.2f, NULL, &c1);
    float marker_w[3], shift[3];
    to_world(v, 0.5f, 0.0f, 1.0f, marker_w);
    for (int k = 0; k < 3; k++) shift[k] = c1.position[k] - c0.position[k];
    float want_shift[3] = { marker_w[0] - v->com[0], marker_w[1] - v->com[1], marker_w[2] - v->com[2] };
    CHECK(dist3(shift, want_shift) < 1e-3f, "the seat's camera marker is the base instead of the centre of mass");

    /* the one collision trace: a wall right behind the focus pulls the camera in along the facing */
    set_floor(VEHICLE_MATERIAL_NONE);
    vehicle_cam_t free_cam, near_cam;
    vehicle_camera(&defs, v, 0, NULL, 0.0f, 0.0f, &world, &free_cam);
    planes[nplanes++] = (plane_t){ { 1, 0, 0 }, free_cam.focus[0] - 0.4f * free_cam.distance, 0 };   /* solid for x < focus - 0.4 distance */
    vehicle_camera(&defs, v, 0, NULL, 0.0f, 0.0f, &world, &near_cam);
    CHECK(near_cam.distance < free_cam.distance * 0.5f && near_cam.distance > 0.0f, "a wall behind pulls the distance in (%f of %f)", near_cam.distance, free_cam.distance);
    CHECK(near_cam.position[0] > free_cam.position[0], "and the camera comes forward");
    set_floor(VEHICLE_MATERIAL_NONE);

    /* P-B4 smoothing: the camera is the command (following_camera_update) and the placement (observer_postcheck) in a row, and the placement of the same
     * numbers is the same camera; the command carries the vehicle's velocity (wu/tick) */
    {
        chasecam_cmd_t cmd;
        vehicle_cam_t pl, whole;
        vehicle_camera_command(&defs, v, 0, NULL, -0.3f, &cmd);
        vehicle_camera_place(cmd.focus, cmd.offset, cmd.distance, 1.2f, -0.3f, &world, &pl);
        vehicle_camera(&defs, v, 0, NULL, 1.2f, -0.3f, &world, &whole);
        CHECK(dist3(pl.position, whole.position) == 0.0f && pl.distance == whole.distance, "command + place is vehicle_camera");
        CHECK(cmd.velocity[0] == v->vel[0] && cmd.velocity[1] == v->vel[1] && cmd.velocity[2] == v->vel[2], "the command carries the vehicle velocity");
        /* a distance of 0 (the first person end of the ease) makes no trace and sits at the focus moved by the offset along the heading */
        int traces_before = trace_count;
        float zero[3] = { 0, 0, 0 }, off[3] = { 1.0f, 0.0f, 0.5f }, base[3] = { 3.0f, 4.0f, 5.0f };
        vehicle_cam_t at;
        vehicle_camera_place(base, off, 0.0f, 1.5707963f, 0.0f, &world, &at);
        CHECK(trace_count == traces_before, "distance 0: no penetration trace");
        CHECK(fabsf(at.position[0] - 3.0f) < 1e-4f && fabsf(at.position[1] - 5.0f) < 1e-4f && fabsf(at.position[2] - 5.5f) < 1e-4f,
              "offset.i runs along the heading (yaw 90 = +y): (%f %f %f)", at.position[0], at.position[1], at.position[2]);
        vehicle_camera_place(base, zero, 0.0f, 0.3f, 0.2f, &world, &at);
        CHECK(dist3(at.position, base) < 1e-5f, "no offset, no distance: the camera is the focus");
    }
}

/* ---- P-B5: script ops ---- */
static int seat_of(int type, const char *label) {
    const dcvh_type_t *t = &defs.types[type];
    for (unsigned s = 0; s < t->seat_count; s++) if (campaign_label_hash(defs.seats[t->first_seat + s].label) == campaign_label_hash(label)) return (int)s;   /* _stricmp: the tag says W-driver, the scripts w-driver */
    return -1;
}

/* P-C3: encounter squads in the seats of a vehicle (vehicle_scripting_load_magic / vehicle_scripting_unload), reserved by spawn id */
static int ride_slot_of(void *user, unsigned spawn) {
    const int *table = user;       /* spawn id -> actor slot, -1 not resident, -2 gone */
    return table[spawn];
}
static void test_squad_rides(void) {
    fresh();
    int a = spawn_p(0, 0.0f, 0.0f, 0.0f), b = spawn_p(1, 30.0f, 0.0f, 0.0f);
    vehicle_t *v = &vs.v[a];
    const int driver = seat_of(0, "w-driver"), gunner = seat_of(0, "w-gunner"), passenger = seat_of(0, "w-passenger");
    CHECK(driver == 0 && passenger == 1 && gunner == 2, "the Warthog's seat order is the order the compiler's masks assume: driver, passenger, gunner");
    const unsigned all = 1u << passenger, pass = 1u << passenger, every = 7u;   /* `all`: the passenger seat these blocks are about (a squad load by the label of the passenger seats); `every`: no label, all three seats */
    uint16_t squad[3] = { 10, 11, 12 };
    vehicle_unloaded_t out[VEHICLE_MAX_SEATS];

    /* an unlabelled load takes every free seat of a simulated vehicle in tag order, the driver and gunner too (units.c :5329 vehicle_scripting_load_magic: any seat the label matches) */
    CHECK(vehicle_ride_load(&vs, &defs, a, every, squad, 3) == 3 && v->driver == VEHICLE_RESERVED_SLOT && v->gunner == VEHICLE_RESERVED_SLOT, "every seat: three units board, driver and gunner slots reserved");
    fresh();
    a = spawn_p(0, 0.0f, 0.0f, 0.0f); b = spawn_p(1, 30.0f, 0.0f, 0.0f);
    v = &vs.v[a];

    /* the mask picks the seats in tag order */
    CHECK(vehicle_ride_load(&vs, &defs, a, all, squad, 3) == 1, "one passenger seat: one of three units boards");
    CHECK(v->rider[passenger] == 2 && v->rider_actor[passenger] == 0 && v->rider_spawn[passenger] == 11 && v->rider[driver] == 0 && v->rider[gunner] == 0 && v->driver == -1 && v->gunner == -1,
          "spawn 10 holds the passenger seat, not yet bound");
    CHECK(vehicle_rider_count(v) == 1 && vehicle_occupied(v), "a reserved seat counts as a rider");
    CHECK(vehicle_ride_load(&vs, &defs, a, all, squad + 1, 2) == 0, "the seat is filled: nobody else boards");
    CHECK(vehicle_ride_load(&vs, &defs, a, 0u, squad, 3) == 0 && vehicle_ride_load(&vs, &defs, a, all, NULL, 3) == 0 && vehicle_ride_load(&vs, &defs, 9, all, squad, 3) == 0 &&
          vehicle_ride_load(&vs, &defs, -1, all, squad, 3) == 0, "an empty mask, no list, a dead or a bad vehicle load nobody");
    uint16_t pinned[8];
    CHECK(vehicle_ride_spawns(&vs, pinned, 8) == 1 && pinned[0] == 10, "the level keeps spawn 10 resident");

    /* binding: the slot of a resident unit, nothing for one that is not resident yet, a freed seat for a unit that is gone */
    int table[16];
    for (int i = 0; i < 16; i++) table[i] = -1;
    vehicle_ride_bind(&vs, ride_slot_of, table);
    CHECK(v->rider[passenger] == 2 && v->rider_actor[passenger] == 0 && vehicle_actor_seat(v, 0) == -1, "not resident: stays reserved, no slot");
    table[10] = 4;
    vehicle_ride_bind(&vs, ride_slot_of, table);
    CHECK(v->rider_actor[passenger] == 5 && vehicle_actor_seat(v, 4) == passenger && v->driver == -1, "resident in slot 4: the seat holds slot + 1");
    table[10] = -1;
    vehicle_ride_bind(&vs, ride_slot_of, table);
    CHECK(v->rider[passenger] == 2 && v->rider_actor[passenger] == 0, "suspended again: the binding is dropped, the seat is kept");
    table[10] = 6;
    vehicle_ride_bind(&vs, ride_slot_of, table);
    CHECK(v->rider_actor[passenger] == 7, "and bound to the new slot");
    table[10] = -2;
    vehicle_ride_bind(&vs, ride_slot_of, table);
    CHECK(v->rider[passenger] == 0 && v->rider_spawn[passenger] == 0 && v->rider_actor[passenger] == 0 && vehicle_rider_count(v) == 0, "a dead unit frees its seat");
    CHECK(vehicle_ride_spawns(&vs, pinned, 8) == 0, "and is no longer kept resident");

    /* the driver slot 0 belongs to the PLAYER: an unbound squad rider's exit must not free it */
    CHECK(vehicle_enter(&vs, &defs, a, driver, 0) && v->driver == 0, "the player drives");
    CHECK(vehicle_ride_load(&vs, &defs, a, all, squad, 1) == 1, "a unit takes the passenger seat beside him");
    vehicle_exit_actor(&vs, a, passenger);
    CHECK(v->driver == 0 && v->rider[driver] == 1 && v->rider[passenger] == 0, "freeing an unbound squad seat leaves the player at the wheel");
    vehicle_exit_finish(&vs, a);

    /* one seat per unit: loading the same spawn into another vehicle takes it out of the first (unit_exit_seat_end before unit_enter_seat) */
    CHECK(vehicle_ride_load(&vs, &defs, a, pass, squad, 1) == 1 && vehicle_ride_load(&vs, &defs, b, pass, squad, 1) == 1, "spawn 10 boards a, then b");
    CHECK(vs.v[a].rider[passenger] == 0 && vs.v[b].rider[passenger] == 2 && vs.v[b].rider_spawn[passenger] == 11, "it left the first vehicle's seat");

    /* unload: the seats of the mask, in tag order, are emptied and reported (squad units bound or not, an actor with no spawn too) */
    table[10] = 3;
    vehicle_ride_bind(&vs, ride_slot_of, table);
    CHECK(vehicle_enter_actor(&vs, &defs, b, gunner, 9) && vs.v[b].gunner == 10, "a plain actor (not a squad unit) sits in the gunner seat");
    CHECK(vehicle_ride_unload(&vs, b, 1u << driver, out, VEHICLE_MAX_SEATS) == 0 && vs.v[b].rider[passenger] == 2, "no rider in the driver seat: nothing leaves");
    CHECK(vehicle_ride_unload(&vs, b, every, out, VEHICLE_MAX_SEATS) == 2, "unload with a full mask empties the passenger and the gunner seat");
    CHECK(out[0].seat == passenger && out[0].spawn == 10 && out[0].slot == 3, "the squad unit: its spawn and its actor slot");
    CHECK(out[1].seat == gunner && out[1].spawn == -1 && out[1].slot == 9, "the plain actor: no spawn");
    CHECK(vehicle_rider_count(&vs.v[b]) == 0 && vs.v[b].gunner == -1 && vs.v[b].rider_spawn[passenger] == 0 && vs.v[b].rider_spawn[gunner] == 0, "seats, gunner slot and reservations are clear");
    CHECK(vehicle_ride_unload(&vs, b, every, out, VEHICLE_MAX_SEATS) == 0 && vehicle_ride_unload(&vs, 9, every, out, VEHICLE_MAX_SEATS) == 0 && vehicle_ride_unload(&vs, -1, every, out, 4) == 0, "nothing left, a dead or a bad vehicle");
    CHECK(vehicle_ride_load(&vs, &defs, b, pass, squad, 1) == 1 && vehicle_ride_unload(&vs, b, pass, NULL, 0) == 1, "a NULL list still unloads");

    /* a vehicle that is destroyed takes its reservations with it */
    CHECK(vehicle_ride_load(&vs, &defs, b, pass, squad, 1) == 1, "reserve again");
    vehicle_destroy(&vs, b);
    CHECK(vehicle_ride_spawns(&vs, pinned, 8) == 0, "a destroyed ship pins nobody");
}

/* ---- work item E: marines walking to a seat (ai_go_to_vehicle) ---- */
static struct { float pos[3]; int state; } tb_actor_row[64];   /* state 1 resident and alive, 0 not resident, -1 gone */
static int tb_floor_ok, tb_seated_calls, tb_failed_calls, tb_last_spawn, tb_last_seated;
static int tb_actor(void *user, unsigned spawn, float pos[3]) {
    (void)user;
    memcpy(pos, tb_actor_row[spawn].pos, 12);
    return tb_actor_row[spawn].state;
}
static int tb_floor(void *user, const float p[3], float out[3]) {
    (void)user;
    if (!tb_floor_ok) return 0;
    out[0] = p[0]; out[1] = p[1]; out[2] = 0.0f;
    return 1;
}
static void tb_done(void *user, unsigned spawn, int seated) {
    (void)user;
    tb_last_spawn = (int)spawn; tb_last_seated = seated;
    if (seated) tb_seated_calls++; else tb_failed_calls++;
}
static const vehicle_board_ops_t tb_ops = { tb_actor, tb_floor, tb_done };
static void tb_reset(void) {
    memset(tb_actor_row, 0, sizeof(tb_actor_row));
    for (int i = 0; i < 64; i++) { tb_actor_row[i].state = 1; tb_actor_row[i].pos[0] = 5.0f + (float)i; }
    tb_floor_ok = 1; tb_seated_calls = tb_failed_calls = 0; tb_last_spawn = -1; tb_last_seated = -1;
}
static void tb_walk_to_seat(const vehicle_t *v, unsigned spawn) {
    float seat[3];
    to_world(v, 0.0f, 0.0f, 0.0f, seat);       /* no seat markers in the test defs: the model origin, as vehicle.c seat_world */
    tb_actor_row[spawn].pos[0] = seat[0] + 0.3f; tb_actor_row[spawn].pos[1] = seat[1]; tb_actor_row[spawn].pos[2] = seat[2];
}
static void tb_steps(int n) { for (int t = 0; t < n; t++) vehicle_board_step(&vs, &defs, &tb_ops, NULL); }

static void test_boarding(void) {
    fresh();
    tb_reset();
    int a = spawn_p(0, 0.0f, 0.0f, 0.0f), b = spawn_p(1, 30.0f, 0.0f, 0.0f);
    vehicle_t *v = &vs.v[a];
    const int driver = seat_of(0, "w-driver"), gunner = seat_of(0, "w-gunner"), passenger = seat_of(0, "w-passenger");
    const unsigned pg = (1u << passenger) | (1u << gunner), all = 7u;
    vehicle_board_cand_t c3[3] = { { 20, 9.0f }, { 21, 1.0f }, { 22, 4.0f } };

    /* the nearest unit takes the first free seat of the mask in tag order, the next the following one; a seat has one unit (ai_script.c :4556-4573) */
    CHECK(vehicle_board_order(&vs, &defs, a, pg, c3, 3, 0) == 2, "two seats in the mask: two of three units are sent");
    int r21 = vehicle_board_find(&vs, 21), r22 = vehicle_board_find(&vs, 22);
    CHECK(vehicle_board_find(&vs, 20) == -1 && r21 >= 0 && r22 >= 0 && vs.board[r21].seat == passenger && vs.board[r22].seat == gunner && vs.board[r21].vehicle == a,
          "the nearest (21) goes to the passenger seat, the next (22) to the gunner seat, the farthest (20) stays");
    CHECK(vehicle_board_count(&vs, a) == 2 && vehicle_board_count(&vs, b) == 0 && vehicle_board_count(&vs, -1) == 0, "ai_going_to_vehicle counts the units that walk to this vehicle");
    uint16_t pins[VEHICLE_BOARD_MAX];
    CHECK(vehicle_board_spawns(&vs, pins, VEHICLE_BOARD_MAX) == 2, "the level keeps both resident");
    CHECK(vehicle_board_order(&vs, &defs, a, pg, c3, 3, 0) == 0, "a second order for the same seats: nobody walks to a seat that is walked to");
    CHECK(vehicle_board_order(&vs, &defs, a, 1u << driver, c3, 3, 0) == 1 && vehicle_board_find(&vs, 20) >= 0,
          "the units already going sort last and stop the loop: only the unit that was left behind takes the driver seat");
    vehicle_board_cancel(&vs, 20);

    /* override: a unit that is going to one seat is sent to another (ai_go_to_vehicle_override) */
    vehicle_board_cand_t one[1] = { { 21, 1.0f } };
    CHECK(vehicle_board_order(&vs, &defs, a, 1u << driver, one, 1, 0) == 0 && vs.board[vehicle_board_find(&vs, 21)].seat == passenger, "without override a unit that is going is left alone");
    CHECK(vehicle_board_order(&vs, &defs, a, 1u << driver, one, 1, 1) == 1 && vs.board[vehicle_board_find(&vs, 21)].seat == driver && vehicle_board_count(&vs, a) == 2,
          "with override it walks to the new seat and the old row is replaced");
    vehicle_board_cancel(&vs, 21);
    CHECK(vehicle_board_find(&vs, 21) == -1 && vehicle_board_count(&vs, a) == 1, "cancel ends one walk");

    /* a walk: the destination is the floor under the seat marker; far away the unit keeps walking, within 0.7 wu it takes the seat */
    float dest[3];
    CHECK(!vehicle_board_dest(&vs, 22, dest), "no destination before the first step");
    tb_steps(1);
    float seat_w[3];
    to_world(v, 0.0f, 0.0f, 0.0f, seat_w);
    CHECK(vehicle_board_dest(&vs, 22, dest) && fabsf(dest[0] - seat_w[0]) < 1e-4f && dest[2] == 0.0f && tb_seated_calls == 0, "the destination is the floor under the seat");
    /* a seat marker that drifts a little (a landing Pelican) does not move the walk destination (the steering keys its path on the exact point); a real move does */
    { float before[3], after[3]; memcpy(before, dest, 12);
      v->com[0] += 0.1f; tb_steps(1);
      CHECK(vehicle_board_dest(&vs, 22, after) && memcmp(before, after, 12) == 0, "a drift under VEHICLE_BOARD_DEST_SLACK keeps the destination");
      v->com[0] += 2.0f; tb_steps(1);
      CHECK(vehicle_board_dest(&vs, 22, after) && fabsf(after[0] - before[0]) > 1.0f, "a real move of the seat moves the destination");
      to_world(v, 0.0f, 0.0f, 0.0f, seat_w); }
    tb_walk_to_seat(v, 22);
    tb_steps(1);
    CHECK(tb_seated_calls == 1 && tb_last_spawn == 22 && tb_last_seated == 1 && vehicle_board_find(&vs, 22) == -1 && vehicle_board_count(&vs, a) == 0, "within range: the unit takes the seat and the walk ends");
    CHECK(v->rider[gunner] == 2 && v->rider_spawn[gunner] == 23 && v->rider_actor[gunner] == 0 && v->gunner == VEHICLE_RESERVED_SLOT && v->gunner_seat == gunner + 1,
          "it holds the gunner seat as a reserved rider; the gunner slot is taken");
    CHECK(vehicle_ride_spawns(&vs, pins, VEHICLE_BOARD_MAX) == 1 && pins[0] == 22, "and the level keeps it resident as a seated unit");
    int table[64];
    for (int i = 0; i < 64; i++) table[i] = -1;
    table[22] = 5;
    vehicle_ride_bind(&vs, ride_slot_of, table);
    CHECK(v->rider_actor[gunner] == 6 && v->gunner == 6, "bound: the gunner slot follows the actor slot");
    table[22] = -1;
    vehicle_ride_bind(&vs, ride_slot_of, table);
    CHECK(v->rider_actor[gunner] == 0 && v->gunner == VEHICLE_RESERVED_SLOT, "suspended: reserved again");
    CHECK(vehicle_board_order(&vs, &defs, a, 1u << gunner, one, 1, 0) == 0, "the gunner seat is filled: nobody is sent to it");
    vehicle_exit_actor(&vs, a, gunner);
    CHECK(v->rider[gunner] == 0 && v->gunner == -1 && v->gunner_seat == 0, "leaving frees the seat and the gunner slot");
    CHECK(!vehicle_occupied(v), "the vehicle is empty again");

    /* the player in the driver seat is not disturbed by a reserved unit that leaves */
    CHECK(vehicle_enter(&vs, &defs, a, driver, 0) && v->driver == 0, "the player drives");
    one[0].spawn = 23;
    CHECK(vehicle_board_order(&vs, &defs, a, all, one, 1, 0) == 1 && vs.board[vehicle_board_find(&vs, 23)].seat == passenger, "the free seats are the passenger and the gunner: the passenger seat comes first");
    tb_walk_to_seat(v, 23);
    tb_steps(1);
    vehicle_exit_actor(&vs, a, passenger);
    CHECK(v->driver == 0 && v->rider[driver] == 1, "the player keeps the wheel");
    vehicle_exit_finish(&vs, a);

    /* stuck: the unit has not moved 5 wu in eight windows of 150 ticks (action_vehicle_perform :813-830) */
    tb_reset();
    CHECK(vehicle_board_order(&vs, &defs, a, 1u << passenger, one, 1, 0) == 1, "walk to the passenger seat");
    tb_steps(VEHICLE_BOARD_STUCK_WINDOW * VEHICLE_BOARD_STUCK_LIMIT - 1);
    CHECK(tb_failed_calls == 0 && vehicle_board_count(&vs, a) == 1, "just under eight windows: still walking");
    tb_steps(1);
    CHECK(tb_failed_calls == 1 && tb_last_seated == 0 && vehicle_board_count(&vs, a) == 0, "eight windows without progress: vehicle_entry_failed, the walk ends");
    CHECK(v->rider[passenger] == 0, "and nobody sits");
    /* a unit that keeps getting somewhere never counts as stuck, until the backstop */
    tb_reset();
    vehicle_board_order(&vs, &defs, a, 1u << passenger, one, 1, 0);
    for (int t = 0; t < VEHICLE_BOARD_MAX_TICKS - 1; t++) {
        tb_actor_row[23].pos[0] = 6.0f + (float)(t / 20) * 6.0f; tb_actor_row[23].pos[1] = ((t / 20) & 1) ? 6.0f : -6.0f;
        tb_steps(1);
    }
    CHECK(tb_failed_calls == 0, "a unit that covers 5 wu in every window is never stuck");
    tb_steps(2);
    CHECK(tb_failed_calls == 1 && vehicle_board_count(&vs, a) == 0, "but the Dreamcast backstop ends a walk after VEHICLE_BOARD_MAX_TICKS");

    /* a unit that is not resident is waited for, a unit that is gone ends its walk, no floor under the seat ends it after 50 failed steps */
    tb_reset();
    tb_actor_row[23].state = 0;
    vehicle_board_order(&vs, &defs, a, 1u << passenger, one, 1, 0);
    tb_steps(300);
    CHECK(tb_failed_calls == 0 && vehicle_board_count(&vs, a) == 1, "not resident: the walk waits");
    tb_actor_row[23].state = -1;
    tb_steps(1);
    CHECK(tb_failed_calls == 1 && vehicle_board_count(&vs, a) == 0, "gone: the walk ends");
    tb_reset();
    tb_floor_ok = 0;
    vehicle_board_order(&vs, &defs, a, 1u << passenger, one, 1, 0);
    tb_steps(VEHICLE_BOARD_FAILURE_LIMIT);
    CHECK(tb_failed_calls == 0, "50 steps without a floor are tolerated");
    tb_steps(1);
    CHECK(tb_failed_calls == 1, "the 51st ends the walk (pathfinding_failures > 50)");

    /* the seat is taken by the player while the unit walks: evaluate_seat fails, the walk ends */
    tb_reset();
    vehicle_board_order(&vs, &defs, a, 1u << driver, one, 1, 0);
    CHECK(vehicle_enter(&vs, &defs, a, driver, 0), "the player takes the driver seat first");
    tb_steps(1);
    CHECK(tb_failed_calls == 1 && v->rider[driver] == 1, "the unit's walk ends and the player stays");
    vehicle_exit_finish(&vs, a);

    /* a vehicle on its side takes nobody, and a walk to it ends (action_vehicle_desirable) */
    tb_reset();
    CHECK(vehicle_board_order(&vs, &defs, a, pg, one, 1, 0) == 1, "upright: sent");
    v->up[0] = 1.0f; v->up[1] = 0.0f; v->up[2] = 0.2f;
    tb_steps(1);
    CHECK(tb_failed_calls == 1 && vehicle_board_order(&vs, &defs, a, pg, one, 1, 0) == 0, "on its side: the walk ends and nobody is sent");
    v->up[0] = 0.0f; v->up[2] = 1.0f;

    /* a unit that sits somewhere is not sent (setup_specific needs vehicle_index NONE); a dead, bad or missing vehicle and an empty mask send nobody */
    tb_reset();
    const uint16_t seated_unit[1] = { 23 };
    CHECK(vehicle_ride_load(&vs, &defs, b, 1u << passenger, seated_unit, 1) == 1 && vehicle_board_order(&vs, &defs, a, pg, one, 1, 0) == 0, "a seated unit stays seated");
    vehicle_destroy(&vs, b);
    b = spawn_p(1, 30.0f, 0.0f, 0.0f);
    CHECK(vehicle_board_order(&vs, &defs, a, 0u, one, 1, 0) == 0 && vehicle_board_order(&vs, &defs, 9, pg, one, 1, 0) == 0 && vehicle_board_order(&vs, &defs, -1, pg, one, 1, 0) == 0 &&
          vehicle_board_order(&vs, &defs, a, pg, NULL, 1, 0) == 0 && vehicle_board_order(&vs, &defs, a, pg, one, 0, 0) == 0, "an empty mask, a missing vehicle or list send nobody");

    /* a destroyed vehicle ends the walks to it, and a vehicle that takes its slot does not inherit them */
    tb_reset();
    CHECK(vehicle_board_order(&vs, &defs, b, pg, one, 1, 0) == 1, "walk to b");
    vehicle_destroy(&vs, b);
    CHECK(vehicle_board_count(&vs, b) == 0 && vehicle_board_find(&vs, 23) == -1, "destroying b ends the walk");

    /* object_delete deletes the children: the riders of a deleted vehicle are queued, bound or not (objects.c object_delete_recursive) */
    tb_reset();
    b = spawn_p(1, 30.0f, 0.0f, 0.0f);
    vehicle_board_order(&vs, &defs, b, pg, c3, 3, 0);
    tb_walk_to_seat(&vs.v[b], 21); tb_walk_to_seat(&vs.v[b], 22);
    tb_steps(1);
    CHECK(tb_seated_calls == 2 && vs.v[b].rider[passenger] == 2 && vs.v[b].rider[gunner] == 2, "two units sit in b");
    for (int i = 0; i < 64; i++) table[i] = -1;
    table[21] = 7;
    vehicle_ride_bind(&vs, ride_slot_of, table);
    vehicle_lost_t lost;
    CHECK(vehicle_delete(&vs, b) == 2 && !vs.v[b].created, "deleting b queues its two riders");
    int got = 0, spawn_sum = 0, slot_sum = 0;
    while (vehicle_pop_lost(&vs, &lost)) { got++; spawn_sum += lost.spawn; slot_sum += lost.slot; }
    CHECK(got == 2 && spawn_sum == 22 + 23 && slot_sum == 8, "the units are 21 and 22 (ids + 1), one of them in actor slot 7 (+ 1)");
    CHECK(!vehicle_pop_lost(&vs, &lost) && vehicle_delete(&vs, 9) == 0 && vehicle_delete(&vs, -1) == 0, "the queue is empty; a bad vehicle deletes nothing");

    /* unit_scripting_enter_vehicle of a named unit: the seat is reserved by spawn at once, a taken seat refuses */
    b = spawn_p(1, 30.0f, 0.0f, 0.0f);
    CHECK(vehicle_ride_reserve(&vs, &defs, b, campaign_label_hash("w-gunner"), 40) == gunner && vs.v[b].rider_spawn[gunner] == 41 && vs.v[b].gunner == VEHICLE_RESERVED_SLOT, "the gunner takes w-gunner");
    CHECK(vehicle_ride_reserve(&vs, &defs, b, campaign_label_hash("w-gunner"), 41) == -1 && vehicle_ride_reserve(&vs, &defs, 9, campaign_label_hash("w-gunner"), 41) == -1 &&
          vehicle_ride_reserve(&vs, &defs, b, campaign_label_hash("nonsense"), 41) == -1, "the seat is taken; no vehicle; no such seat");
    CHECK(vehicle_ride_reserve(&vs, &defs, a, campaign_label_hash("w-gunner"), 40) == gunner && vs.v[b].rider[gunner] == 0 && vs.v[b].gunner == -1 && vs.v[a].rider_spawn[gunner] == 41,
          "one seat per unit: reserving the same unit elsewhere frees the first seat");
    one[0].spawn = 23;
    vehicle_board_order(&vs, &defs, b, 1u << passenger, one, 1, 0);
    CHECK(vehicle_ride_reserve(&vs, &defs, b, campaign_label_hash("w-passenger"), 41) == -1, "a seat that somebody walks to is not given away");
    CHECK(vehicle_ride_reserve(&vs, &defs, b, campaign_label_hash("w-passenger"), 23) == passenger && vehicle_board_find(&vs, 23) == -1 && vs.v[b].rider_spawn[passenger] == 24,
          "the unit that walks to it may take it by script: its walk ends");
}

static void test_script_ops(void) {
    fresh();
    int a = spawn(0.0f, 0.0f, 0.0f);
    vehicle_t *v = &vs.v[a];
    const int driver = seat_of(0, "w-driver"), gunner = seat_of(0, "w-gunner"), passenger = seat_of(0, "w-passenger");
    CHECK(driver >= 0 && gunner >= 0 && passenger >= 0, "the Warthog's three seats");
    const unsigned h_driver = campaign_label_hash("w-driver"), h_short = campaign_label_hash("driver");

    /* the label hash is the package's: case blind, whole text, and the three labels of the type differ */
    CHECK(campaign_label_hash("W-Driver") == h_driver && campaign_label_hash("W-DRIVER") == h_driver, "hash ignores case");
    CHECK(h_short != h_driver && h_driver != campaign_label_hash("w-gunner") && h_driver != campaign_label_hash("w-passenger") &&
          campaign_label_hash("w-gunner") != campaign_label_hash("w-passenger"), "hash tells the labels apart");
    CHECK(vehicle_seat_hash(&defs.seats[defs.types[0].first_seat + driver]) == h_driver, "the seat row hashes as its label");

    /* unit_scripting_vehicle_test_seat_list (spec D8): exact label (w-driver matches, driver does not), occupant must be in the list (the players) */
    CHECK(!vehicle_test_seat_list_players(&defs, v, h_driver), "an empty truck has nobody in w-driver");
    CHECK(vehicle_enter(&vs, &defs, a, driver, 0), "the player boards the driver seat");
    CHECK(vehicle_test_seat_list_players(&defs, v, h_driver), "w-driver holds the player");
    CHECK(!vehicle_test_seat_list_players(&defs, v, h_short), "'driver' is not the label w-driver (the substring rule is only for unload / load_magic)");
    CHECK(!vehicle_test_seat_list_players(&defs, v, campaign_label_hash("w-gunner")) && !vehicle_test_seat_list_players(&defs, v, campaign_label_hash("w-passenger")),
          "the other seats are empty");
    vehicle_exit_finish(&vs, a);
    CHECK(!vehicle_test_seat_list_players(&defs, v, h_driver), "after the exit nobody sits");
    /* an actor in the seat is not in the players list */
    CHECK(vehicle_enter_actor(&vs, &defs, a, driver, 3), "an actor boards the driver seat");
    CHECK(!vehicle_test_seat_list_players(&defs, v, h_driver), "an occupant that is not in the list gives FALSE");
    CHECK(v->rider[driver] == 2 && v->driver == 4 && vehicle_actor_seat(v, 3) == driver && vehicle_actor_seat(v, 4) == -1 && vehicle_rider_count(v) == 1,
          "the actor slot + 1 is the driver");
    CHECK(!vehicle_enter(&vs, &defs, a, driver, 0), "the player cannot take a filled seat");
    CHECK(vehicle_script_seat(&defs, v, h_driver, 1) == -1 && vehicle_script_seat(&defs, v, h_driver, 0) == -1, "unit_seat_filled: the filled seat is not chosen");
    CHECK(!vehicle_enter_actor(&vs, &defs, a, passenger, 3), "an actor sits in one seat only");
    CHECK(vehicle_enter_actor(&vs, &defs, a, gunner, 5) && v->gunner == 6 && vehicle_rider_count(v) == 2, "a second actor takes the gunner seat");
    vehicle_exit_actor(&vs, a, driver);
    CHECK(v->rider[driver] == 0 && v->driver == -1 && v->gunner == 6 && vehicle_actor_seat(v, 3) == -1, "unit_exit_seat_end frees the seat and the driver slot");
    vehicle_exit_actor(&vs, a, gunner);
    CHECK(vehicle_rider_count(v) == 0 && v->gunner == -1, "and the gunner slot");
    CHECK(vehicle_enter_actor(&vs, &defs, a, passenger, 200) == 0, "an actor slot that does not fit a byte is refused");

    /* unit_scripting_enter_vehicle's seat choice: the first empty seat of that label; a seat the Chief has no clip for is skipped for the player only */
    CHECK(vehicle_script_seat(&defs, v, h_driver, 1) == driver, "the driver seat for the player");
    CHECK(vehicle_script_seat(&defs, v, campaign_label_hash("w-passenger"), 0) == passenger, "the passenger seat for an actor");
    CHECK(vehicle_script_seat(&defs, v, campaign_label_hash("nothing"), 1) == -1, "an unknown label chooses nothing");
    {
        dcvh_seat_t *row = (dcvh_seat_t *)&defs.seats[defs.types[0].first_seat + passenger];
        uint32_t saved = row->flags;
        row->flags |= DCVH_SEAT_NOT_ENTERABLE;
        CHECK(vehicle_script_seat(&defs, v, campaign_label_hash("w-passenger"), 1) == -1 && vehicle_script_seat(&defs, v, campaign_label_hash("w-passenger"), 0) == passenger,
              "NOT_ENTERABLE blocks the Chief, not an actor");
        row->flags = saved;
    }
    {   /* a slot that holds no vehicle */
        vehicle_t dead;
        memset(&dead, 0, sizeof(dead));
        CHECK(vehicle_script_seat(&defs, &dead, h_driver, 1) == -1 && !vehicle_test_seat_list_players(&defs, &dead, h_driver), "a vehicle that does not exist has no seats");
    }

    /* unit_set_enterable_by_player */
    vehicle_set_enterable(&vs, a, 0);
    CHECK(!v->enterable, "not enterable by the player");
    vehicle_set_enterable(&vs, a, 1);
    CHECK(v->enterable, "enterable again");
    vehicle_set_enterable(&vs, -1, 1); vehicle_set_enterable(&vs, VEHICLE_MAX, 1);   /* NONE: nothing happens */

    /* hs_object_teleport -> hs_object_orient: position, facing, velocities zero, awake */
    for (int i = 0; i < 90; i++) tick();
    CHECK(v->at_rest, "settled before the teleport");
    v->vel[0] = 0.2f; v->ang[2] = 0.05f; v->speed = 0.2f;
    {
        const float pos[3] = { 40.0f, -12.0f, 3.0f };
        vehicle_teleport(&vs, a, pos, 1.5707963f, 0.0f);
        CHECK(v->com[0] == 40.0f && v->com[1] == -12.0f && v->com[2] == 3.0f, "the centre of mass is the flag");
        CHECK(fabsf(v->forward[0]) < 1e-5f && fabsf(v->forward[1] - 1.0f) < 1e-5f && fabsf(v->up[2] - 1.0f) < 1e-5f, "facing the flag's yaw, upright");
        CHECK(v->vel[0] == 0.0f && v->ang[2] == 0.0f && v->speed == 0.0f && !v->at_rest, "object_reset: velocities zero, not at rest");
        vehicle_teleport(&vs, a, pos, 0.0f, 0.5f);
        CHECK(fabsf(v->forward[2] - sinf(0.5f)) < 1e-5f && v->forward[0] > 0.8f, "a flag's pitch is up");
        v->parent = 3; v->parent_seat = 2;
        vehicle_teleport(&vs, a, pos, 0.0f, 0.0f);
        CHECK(v->parent == 0 && v->parent_seat == -1, "a carried vehicle is let go (object_detach)");
        vehicle_teleport(&vs, -1, pos, 0.0f, 0.0f);   /* NONE */
        for (int i = 0; i < 120; i++) tick();
        CHECK(v->at_rest && v->com[2] < 0.6f && finite_vehicle(v), "and physics settles it on the floor again");
    }
}

static void test_moving_near(void) {
    /* vehicles.c vehicle_moving_near_any_player: bounding sphere centre closer than 10 wu AND speed >= 1/30 wu per tick; game_safe_to_save defers on it */
    fresh();
    int a = spawn(0.0f, 0.0f, 0.0f);
    vehicle_t *v = &vs.v[a];
    for (int i = 0; i < 120; i++) tick();
    float bc[3];
    vehicle_bounding_centre(&defs, v, bc);
    CHECK(fabsf(bc[0] - v->com[0]) < 3.0f && fabsf(bc[1] - v->com[1]) < 3.0f && fabsf(bc[2] - v->com[2]) < 3.0f, "the bounding centre is by the vehicle");
    const float near_by[3] = { bc[0] + 5.0f, bc[1], bc[2] }, far_off[3] = { bc[0] + 10.5f, bc[1], bc[2] }, edge[3] = { bc[0] + 9.99f, bc[1], bc[2] };
    CHECK(!vehicle_moving_near(&vs, &defs, near_by), "a parked vehicle is no reason to defer a save");
    v->vel[0] = 0.04f;
    CHECK(vehicle_moving_near(&vs, &defs, near_by), "moving 0.04 wu per tick within 10 wu defers");
    CHECK(vehicle_moving_near(&vs, &defs, edge) && !vehicle_moving_near(&vs, &defs, far_off), "the distance rule is < 10 wu");
    v->vel[0] = 1.0f / 30.0f;
    CHECK(vehicle_moving_near(&vs, &defs, near_by), "1/30 wu per tick is moving (>=)");
    v->vel[0] = 1.0f / 30.0f - 0.0005f;
    CHECK(!vehicle_moving_near(&vs, &defs, near_by), "slower than 1/30 is not");
    v->vel[0] = 0.0f; v->vel[1] = 0.03f; v->vel[2] = 0.03f;
    CHECK(vehicle_moving_near(&vs, &defs, near_by), "the speed is the vector's length, not one axis");
    v->created = 0;
    CHECK(!vehicle_moving_near(&vs, &defs, near_by), "a destroyed vehicle does not count");
}

/* FEATURE_GAPS Vehicles 12 (Ghost G5): a scripted load fills the driver seat of a Ghost (vehicle_type 4, the alien scout class) as OpenCE does (units.c
 * vehicle_scripting_load_magic has no driver exclusion; unit_enter_seat -> unit_update_driver_and_gunner). The blob's only type is the Warthog, so the Ghost class is the
 * Warthog relabelled for these checks: the type and the driver seat's gunner flag are put back at the end. Type 5 and the Warthog keep their rules. */
static void test_ghost_driver_load(void) {
    fresh();
    int a = spawn_p(0, 0.0f, 0.0f, 0.0f);
    vehicle_t *v = &vs.v[a];
    const int driver = seat_of(0, "w-driver"), passenger = seat_of(0, "w-passenger"), gunner = seat_of(0, "w-gunner");
    CHECK(driver >= 0 && passenger >= 0 && gunner >= 0, "the Warthog's three seats");
    dcvh_type_t *type_rw = (dcvh_type_t *)defs.types;   /* the blob is this test's heap copy: its type and seat rows are edited in place and put back */
    dcvh_seat_t *drow = (dcvh_seat_t *)&defs.seats[defs.types[0].first_seat + driver];
    const uint8_t type_was = defs.types[0].vehicle_type;
    const uint32_t flags_was = drow->flags;
    const unsigned mask_driver = 1u << driver, mask_pass = 1u << passenger, mask_gunner = 1u << gunner;
    uint16_t one[1] = { 7 }, two[1] = { 8 };
    int table[16];
    for (int i = 0; i < 16; i++) table[i] = -1;

    /* the Warthog (vehicle_type 1, simulated): its driver and gunner seats take a scripted unit as OpenCE's vehicle_scripting_load_magic does (units.c :4950-5010); the slots are reserved until bind */
    CHECK(vehicle_ride_load(&vs, &defs, a, mask_driver, one, 1) == 1 && v->rider[driver] == 2 && v->driver == VEHICLE_RESERVED_SLOT && v->driver_seat == driver + 1, "Warthog: a scripted load takes the driver seat");
    CHECK(vehicle_ride_load(&vs, &defs, a, mask_gunner, two, 1) == 1 && v->rider[gunner] == 2 && v->gunner == VEHICLE_RESERVED_SLOT && v->gunner_seat == gunner + 1, "Warthog: and the gunner seat");
    CHECK(vehicle_ride_load(&vs, &defs, a, mask_driver, two, 1) == 0, "the driver seat is filled");
    fresh();
    a = spawn_p(0, 0.0f, 0.0f, 0.0f);
    v = &vs.v[a];

    /* the Ghost class: the driver seat takes the unit; its driver and gunner slots are reserved until bind (the Ghost's driver seat is its gunner seat too) */
    type_rw[0].vehicle_type = DCVH_VEHICLE_ALIEN_SCOUT;
    drow->flags |= DCVH_SEAT_GUNNER;
    CHECK(vehicle_ride_load(&vs, &defs, a, mask_driver, one, 1) == 1, "Ghost: one unit takes the driver seat");
    CHECK(v->rider[driver] == 2 && v->rider_actor[driver] == 0 && v->rider_spawn[driver] == 8, "the seat holds spawn 7, not yet bound");
    CHECK(v->driver == VEHICLE_RESERVED_SLOT && v->driver_seat == driver + 1, "driver slot reserved, driver_seat is the seat + 1");
    CHECK(v->gunner == VEHICLE_RESERVED_SLOT && v->gunner_seat == driver + 1, "gunner slot reserved too (the driver seat has the gunner flag)");
    CHECK(vehicle_occupied(v) && vehicle_driver_actor(v) == -1, "occupied, but no actor drives until bind");
    CHECK(vehicle_ride_load(&vs, &defs, a, mask_driver, two, 1) == 0, "the driver seat is filled: a second unit is refused");
    CHECK(vehicle_ride_load(&vs, &defs, a, mask_pass, two, 1) == 1 && v->rider[passenger] == 2, "the passenger seat still takes a unit beside the driver");

    /* bind: resident in slot 3 -> the driver and gunner slots hold slot + 1; the passenger (spawn 8) is not resident and keeps no slot */
    table[7] = 3;
    vehicle_ride_bind(&vs, ride_slot_of, table);
    CHECK(v->rider_actor[driver] == 4 && v->driver == 4 && v->gunner == 4 && vehicle_actor_seat(v, 3) == driver, "bound: the driver slot is the unit's actor slot + 1");
    CHECK(vehicle_driver_actor(v) == 3, "the driver is the actor in slot 3");
    CHECK(v->rider[passenger] == 2 && v->rider_actor[passenger] == 0, "the passenger stays reserved until resident");

    /* the unit dies: the driver and gunner slots are freed with its seat */
    table[7] = -2;
    vehicle_ride_bind(&vs, ride_slot_of, table);
    CHECK(v->rider[driver] == 0 && v->driver == -1 && v->gunner == -1 && v->driver_seat == 0 && v->gunner_seat == 0, "a dead driver frees the Ghost's driver seat");
    CHECK(vehicle_ride_load(&vs, &defs, a, mask_driver, one, 1) == 1 && v->driver == VEHICLE_RESERVED_SLOT, "and a new unit can take it");
    vehicle_exit_actor(&vs, a, driver);
    CHECK(v->driver == -1 && v->gunner == -1 && v->rider[driver] == 0, "a scripted exit frees it too");

    /* type 5: the driver seat takes its pilot, as before (the pilot path) and the driver slot is not touched */
    fresh();
    a = spawn_p(0, 0.0f, 0.0f, 0.0f);
    v = &vs.v[a];
    type_rw[0].vehicle_type = 5;
    CHECK(vehicle_ride_load(&vs, &defs, a, mask_driver, one, 1) == 1 && v->pilot == VEH_PILOT_SEATED && v->pilot_seat == driver, "fighter: the driver seat takes its pilot");
    CHECK(v->driver == -1 && v->gunner == -1 && v->driver_seat == 0, "fighter: no driver or gunner slot is reserved");

    /* put the blob back: the Warthog's type and driver seat flags */
    type_rw[0].vehicle_type = type_was;
    drow->flags = flags_was;
    fresh();
    a = spawn_p(0, 0.0f, 0.0f, 0.0f);
    v = &vs.v[a];
    CHECK(vehicle_ride_load(&vs, &defs, a, mask_driver, one, 1) == 1 && v->rider[driver] == 2, "Warthog again: the driver seat takes the unit after the restore");
    fresh();
}

/* damage.c :1085-1113 -> units/vehicles.c :447 vehicle_accelerate: the knock of a damage effect's instantaneous acceleration */
static void test_accelerate(void) {
    fresh();
    int a = spawn_p(0, 0.0f, 0.0f, 0.0f);
    vehicle_t *v = &vs.v[a];
    const float push[3] = { 0.03f, -0.02f, 0.01f };
    const float v0[3] = { v->vel[0], v->vel[1], v->vel[2] }, w0[3] = { v->ang[0], v->ang[1], v->ang[2] };
    v->at_rest = 1;
    CHECK(vehicle_accelerate(&vs, &defs, a, push) == 1, "a simulated vehicle takes the acceleration");
    CHECK(fabsf(v->vel[0] - v0[0] - 0.03f) < 1e-6f && fabsf(v->vel[1] - v0[1] + 0.02f) < 1e-6f && fabsf(v->vel[2] - v0[2] - 0.01f) < 1e-6f, "translational velocity += acceleration");
    CHECK(fabsf(v->ang[0] - w0[0] - 3.14159265f * 0.02f) < 1e-5f && fabsf(v->ang[1] - w0[1] - 3.14159265f * 0.03f) < 1e-5f && v->ang[2] == w0[2], "angular velocity += pi x (up x acceleration)");
    CHECK(!v->at_rest, "it wakes");
    CHECK(vehicle_accelerate(&vs, &defs, -1, push) == 0 && vehicle_accelerate(&vs, &defs, a, NULL) == 0 && vehicle_accelerate(&vs, &defs, 9, push) == 0, "a bad slot or no vector does nothing");
    v->flags |= VEH_F_DEAD;
    CHECK(vehicle_accelerate(&vs, &defs, a, push) == 0, "a dead vehicle is not shoved");
    fresh();
}

/* E2: objects.c:2205-2206 the vehicle's velocity, units.c:10450-10463 plus the clip's root step, turned by marker and vehicle */
static void test_exit_velocity(void) {
    fresh();
    vehicle_t *pv = &vs.v[spawn(10.0f, 5.0f, 0.7f)];
#define v (*pv)
    memset(v.vel, 0, sizeof(v.vel)); v.forward[0] = 0.0f; v.forward[1] = 1.0f; v.forward[2] = 0.0f; v.up[0] = 0.0f; v.up[1] = 0.0f; v.up[2] = 1.0f;   /* faces +y: model x -> world y, model y (left) -> world -x */
    v.vel[0] = 0.5f; v.vel[2] = -0.1f;
    vehicle_marker_t mk;
    memset(&mk, 0, sizeof(mk));
    mk.ok = 1; mk.r[1] = 1.0f; mk.r[3] = -1.0f; mk.r[8] = 1.0f;   /* marker x -> model y, marker y -> model -x */
    float out[3];
    vehicle_exit_velocity(&defs, &v, &mk, NULL, out);
    CHECK(fabsf(out[0] - 15.0f) < 1e-3f && fabsf(out[1]) < 1e-3f && fabsf(out[2] + 3.0f) < 1e-3f, "no clip: the vehicle's speed alone, wu/s (%f %f %f)", out[0], out[1], out[2]);
    const float step[3] = { 0.1f, 0.0f, 0.0f };   /* marker x -> model y -> world -x */
    vehicle_exit_velocity(&defs, &v, &mk, step, out);
    CHECK(fabsf(out[0] - 12.0f) < 1e-3f && fabsf(out[1]) < 1e-3f && fabsf(out[2] + 3.0f) < 1e-3f, "clip: the root step turned by marker and vehicle (%f %f %f)", out[0], out[1], out[2]);
#undef v
}

/* action_vehicle.c:463-609: three starts (front, far side, behind) reach the entrance range by the destination alone; the walker stops at the destination as ai.c steer does, so a destination held by the slack would show */
static void hull_walk(const char *what, float radius, const float offset[3], int seat) {
    static const float starts[3][2] = { { 14.0f, 0.2f }, { 0.2f, -14.0f }, { -14.0f, -0.2f } };
    vehicle_marker_t mk[VEHICLE_MAX_SEATS * 8];
    memset(mk, 0, sizeof(mk));
    test_markers(mk);
    for (int k = 0; k < 3; k++) {
        fresh();
        tb_reset();
        const vehicle_marker_t *old_mk = defs.seat_markers;
        dcvh_type_t *ty = (dcvh_type_t *)&defs.types[0];
        dcvh_seat_t *row = (dcvh_seat_t *)&defs.seats[ty->first_seat + seat];
        const float old_r = ty->bounding_radius;
        float old_off[3];
        memcpy(old_off, row->enter_offset, 12);
        defs.seat_markers = mk; ty->bounding_radius = radius; memcpy(row->enter_offset, offset, 12);
        int vi = spawn_p(0, 0.0f, 0.0f, 0.0f);
        vehicle_board_cand_t one[1] = { { 30, 1.0f } };
        CHECK(vehicle_board_order(&vs, &defs, vi, 1u << seat, one, 1, 0) == 1, "%s: sent", what);
        tb_actor_row[30].pos[0] = vs.v[vi].com[0] + starts[k][0]; tb_actor_row[30].pos[1] = vs.v[vi].com[1] + starts[k][1];
        float centre[3], worst = 1e9f;
        vehicle_model_to_world(&defs, &vs.v[vi], ty->bounding_offset, centre);
        int t = 0;
        for (; t < 1200 && !tb_seated_calls && !tb_failed_calls; t++) {
            tb_steps(1);
            float dest[3];
            if (tb_seated_calls || !vehicle_board_dest(&vs, 30, dest)) continue;
            float *p = tb_actor_row[30].pos;
            const float dx = dest[0] - p[0], dy = dest[1] - p[1], d = sqrtf(dx * dx + dy * dy);
            if (d > 0.15f) { p[0] += dx / d * 0.075f; p[1] += dy / d * 0.075f; }
            const float c = sqrtf((p[0] - centre[0]) * (p[0] - centre[0]) + (p[1] - centre[1]) * (p[1] - centre[1]));
            if (c < worst) worst = c;
        }
        CHECK(tb_seated_calls == 1 && tb_failed_calls == 0, "%s start %d: reaches range in budget (%d ticks, %d failed)", what, k, t, tb_failed_calls);
        CHECK(worst > radius * 0.7f, "%s start %d: goes round, closest %.2f wu to the centre", what, k, worst);
        defs.seat_markers = old_mk; ty->bounding_radius = old_r; memcpy(row->enter_offset, old_off, 12);
    }
}
static void test_board_hull(void) {
    const float warthog[3] = { 0.0f, 1.0f, 0.0f }, pelican[3] = { 0.0f, 5.5f, 0.0f };
    hull_walk("Warthog", 1.1f, warthog, 0);
    hull_walk("Pelican", 5.6f, pelican, 0);
}

int main(int argc, char **argv) {
    if (argc < 2) { printf("usage: vehicle_test <vehicles.bin> [label]\n"); return 2; }
    FILE *f = fopen(argv[1], "rb");
    if (!f) { printf("cannot open %s\n", argv[1]); return 2; }
    fseek(f, 0, SEEK_END);
    fsize = (size_t)ftell(f);
    fseek(f, 0, SEEK_SET);
    blob = malloc(fsize + 16);
    if (fread(blob, 1, fsize, f) != fsize) return 2;
    fclose(f);
    int r = vehicles_load(&defs, blob, fsize);
    if (r != VEHICLE_LOAD_OK) { printf("load failed %d\n", r); return 2; }
    printf("vehicle_test on %s (%s)\n", argv[1], argc > 2 ? argv[2] : "");
    for (unsigned i = 0; i < defs.placement_count && warthog_placements < 64; i++)
        if (defs.placements[i].type == 0) warthog_placement[warthog_placements++] = (int)i;
    if (warthog_placements < 3) { printf("need three Warthog placements\n"); return 2; }
    test_loader();
    test_loader_refusals();
    test_speed_seek();
    test_rotation_helper();
    test_placement_axes();
    test_rest_rule();
    test_equilibrium_and_rest();
    test_flip();
    test_runover();
    test_start_solid();
    test_drive_straight_and_steer();
    test_brake();
    test_coast_down();
    test_wall_and_slope();
    test_ice();
    test_gating_and_create();
    test_sound_events();
    test_table();
    test_trace_budget();
    test_random_input();
    test_pose_and_lod();
    test_action_priority();
    test_seat_selection();
    test_examine_preconditions();
    test_eviction();
    test_enter_exit_state();
    test_exit_position();
    test_exit_velocity();
    test_camera();
    test_script_ops();
    test_squad_rides();
    test_accelerate();
    test_boarding();
    test_board_hull();
    test_moving_near();
    test_ghost_driver_load();
    printf("%d checks, %d failures\n", checks, failures);
    printf(failures ? "FAILED\n" : "ok\n");
    return failures ? 1 : 0;
}
