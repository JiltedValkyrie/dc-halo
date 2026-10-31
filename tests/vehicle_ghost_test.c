/* Host test for the Ghost (OpenCE alien scout, vehicle type 4) in src/vehicle.c: CE fidelity G / V4 piece G1, docs/archive/feature/GHOST_DESIGN.md.
 *   vehicle_ghost_test <vehicles.bin with a Ghost row, e.g. assets_build/b30/vehicles.bin> [label]
 * vehicle.c is included, not linked, so scout_magic / scout_hover can be checked directly. The world is the synthetic one of tests/vehicle_test.c:
 * a union of solid half-spaces (floor z = 0, an optional ramp and wall). Numbers it prints are the measured ones the docs quote. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/vehicle.c"

static int failures, checks;
#define CHECK(cond, ...) do { checks++; if (!(cond)) { failures++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

typedef struct { float n[3], d; uint8_t material; } plane_t;
static plane_t planes[4];
static int nplanes;

static int w_trace(void *ctx, const float a[3], const float b[3], float radius, vehicle_hit_t *out) {
    (void)ctx;
    float best = 1.0f;
    int hit = 0;
    for (int i = 0; i < nplanes; i++) {
        const plane_t *p = &planes[i];
        float s0 = a[0] * p->n[0] + a[1] * p->n[1] + a[2] * p->n[2] - p->d - radius;
        float s1 = b[0] * p->n[0] + b[1] * p->n[1] + b[2] * p->n[2] - p->d - radius;
        if (s0 < 0.0f || s1 >= 0.0f) continue;          /* starts inside solid: no hit (coll_trace), or never crosses */
        float f = s0 / (s0 - s1);
        if (!hit || f < best) { best = f; hit = 1; memcpy(out->normal, p->n, 12); out->material = p->material; }
    }
    out->fraction = hit ? best : 1.0f;
    return hit;
}
static vehicle_world_t world = { w_trace, NULL };
static void set_floor(void) { nplanes = 1; planes[0] = (plane_t){ { 0, 0, 1 }, 0.0f, VEHICLE_MATERIAL_NONE }; }
static void add_wall(float x) { planes[nplanes++] = (plane_t){ { -1, 0, 0 }, -x, 0 }; }
static void add_ramp(float x0, float degrees) {
    float s = sinf(degrees * 3.14159265f / 180.0f), c = cosf(degrees * 3.14159265f / 180.0f);
    planes[nplanes++] = (plane_t){ { -s, 0, c }, -s * x0, 0 };
}

static vehicle_defs_t defs;
static vehicles_t vs;
static vehicle_control_t ctl[VEHICLE_MAX];
static int ghost_type = -1, ghost_placement = -1;

static void fresh(void) { vehicles_init(&vs); memset(ctl, 0, sizeof(ctl)); set_floor(); }
static int spawn_at(float x, float y, float z, float yaw, float pitch, float roll) {
    float pos[3] = { x, y, z }, rot[3] = { yaw, pitch, roll };
    int vi = vehicle_create(&vs, &defs, &world, ghost_placement, pos, rot, 0);
    CHECK(vi >= 0, "vehicle_create %d", vi);
    return vi < 0 ? 0 : vi;
}
static int tick(void) { return vehicles_update(&vs, &defs, &world, ctl, NULL); }
static void run(int n) { for (int i = 0; i < n; i++) tick(); }
static void seat(int vi) { vs.v[vi].driver = 0; vehicle_wake(&vs, vi); }
static void control(int vi, float ti, float tj, float yaw, uint32_t flags) {
    ctl[vi].throttle_i = ti; ctl[vi].throttle_j = tj;
    ctl[vi].facing[0] = cosf(yaw); ctl[vi].facing[1] = sinf(yaw); ctl[vi].facing[2] = 0.0f;
    ctl[vi].flags = flags;
}
static float yaw_of(const vehicle_t *v) { return atan2f(v->forward[1], v->forward[0]); }
static float hspeed(const vehicle_t *v) { return sqrtf(v->vel[0] * v->vel[0] + v->vel[1] * v->vel[1]); }
static int finite_vehicle(const vehicle_t *v) {
    const float *a[] = { v->com, v->forward, v->up, v->vel, v->ang };
    for (int k = 0; k < 5; k++) for (int j = 0; j < 3; j++) if (!isfinite(a[k][j])) return 0;
    return isfinite(v->speed) && isfinite(v->steering_angle) && isfinite(v->hover_level) && isfinite(v->seat_power[0]);
}
static float lowest_bottom(int vi) {   /* the lowest mass point sphere bottom over the floor z = 0 */
    const dcvh_type_t *t = &defs.types[ghost_type];
    float low = 1.0e9f;
    for (unsigned i = 0; i < t->point_count; i++) {
        float p[3];
        vehicle_point_world(&defs, &vs.v[vi], (int)i, p);
        float b = p[2] - defs.points[t->first_point + i].radius;
        if (b < low) low = b;
    }
    return low;
}
static int settle(int vi, int max_ticks) {
    for (int i = 0; i < max_ticks; i++) { tick(); if (vs.v[vi].at_rest && vs.v[vi].stop_time == 0) return i + 1; }
    return -1;
}
/* a driven Ghost hovering level over the flat floor: seated, powered up and settled */
static int hovering(float yaw) {
    fresh();
    int vi = spawn_at(0, 0, 0, yaw, 0, 0);
    seat(vi);
    control(vi, 0, 0, yaw, 0);
    run(240);
    return vi;
}

/* ---- tests ---- */

static void test_row(void) {
    const dcvh_type_t *t = &defs.types[ghost_type];
    const dcvh_physics_t *ph = &defs.physics[ghost_type];
    CHECK(vehicle_type_simulated(t), "the alien scout is simulated (G1)");
    CHECK(t->point_count == 5 && t->powered_count == 2, "Ghost points %u powered %u", t->point_count, t->powered_count);
    CHECK(fabsf(ph->mass - 2000.0f) < 0.5f && fabsf(t->max_fwd - 0.225f) < 1e-6f && fabsf(t->accel - 0.005f) < 1e-6f, "Ghost mass / speed / accel");
    CHECK(fabsf(t->powered_seat_up - 2.0f) < 1e-6f && fabsf(t->powered_seat_down - 1.0f) < 1e-6f, "seat power up 2 s, down 1 s");
    CHECK(!(t->vehicle_flags & (1u << 4)), "vehi flag bit 4 clear: flag 3 is jump only");
    for (unsigned k = 0; k < t->powered_count; k++) {
        const dcvh_powered_t *p = &defs.powered[t->first_powered + k];
        CHECK(p->flags == 64u && fabsf(p->antigrav_strength - 1.5f) < 1e-6f && fabsf(p->height - 0.75f) < 1e-6f, "powered row %u: antigrav only, 1.5, 0.75", k);
    }
    /* a Warthog-only change elsewhere must not leak in: the jeep's make_drive is not the scout's */
    vehicle_t v; memset(&v, 0, sizeof(v)); v.seat_power[0] = 0.5f; v.speed = 0.2f; v.turn = 0.3f;
    drive_t d; make_drive(t, &v, &d);
    CHECK(d.n == 0 && d.antigrav == 0.5f, "scout drive: no tyres, antigrav_fraction = seat power (n %d, antigrav %f)", d.n, d.antigrav);
}

static void test_rest_unpowered(void) {
    fresh();
    int vi = spawn_at(0, 0, 0, 0.4f, 0, 0);
    int ticks = settle(vi, 600);
    const vehicle_t *v = &vs.v[vi];
    CHECK(ticks > 0, "an unpowered Ghost rests on its hull (ticks %d)", ticks);
    CHECK(v->ground_points >= 3, "at least 3 hull points on the ground (%u)", v->ground_points);
    CHECK(v->seat_power[0] == 0.0f, "no driver, no seat power");
    CHECK(fabsf(lowest_bottom(vi)) < 0.15f, "hull on the floor (lowest bottom %.3f)", lowest_bottom(vi));
    printf("  rest: %d ticks, %u ground points, lowest point bottom %.3f wu, hover %.2f\n", ticks, v->ground_points, lowest_bottom(vi), v->hover_level);
}

static void test_power_up_and_hover(void) {
    fresh();
    int vi = spawn_at(0, 0, 0, 0.0f, 0, 0);
    settle(vi, 600);
    seat(vi);
    control(vi, 0, 0, 0.0f, 0);
    int full = -1;
    for (int i = 1; i <= 70; i++) { tick(); if (full < 0 && vs.v[vi].seat_power[0] >= 1.0f) full = i; }
    CHECK(full >= 59 && full <= 61, "seat power reaches 1 in 60 ticks (%d)", full);
    run(200);
    const vehicle_t *v = &vs.v[vi];
    vehicle_probe_t pr;
    vehicle_probe(&defs, v, &world, &pr);
    const dcvh_physics_t *ph = &defs.physics[ghost_type];
    const float mg = ph->mass * VEHICLE_GRAVITY;
    const float antigrav_sum = pr.force[2] + mg;   /* the probe's force includes gravity; nothing else pushes a still Ghost up */
    const float pitch = asinf(v->forward[2]) * 57.29578f, low = lowest_bottom(vi);
    CHECK(v->hover_level == 1.0f, "hover level 1 (%f)", v->hover_level);
    CHECK(pr.contacts == 0, "no hull contact while hovering (%d)", pr.contacts);
    CHECK(fabsf(antigrav_sum - mg) < 0.01f * mg, "antigrav carries M g within 1%% (%.3f vs %.3f)", antigrav_sum, mg);
    CHECK(low > 0.35f && low < 0.45f, "point bottoms 0.35-0.45 wu over the floor (%.3f)", low);
    CHECK(fabsf(pitch) < 5.0f, "pitch under 5 degrees (%.2f)", pitch);
    CHECK(v->airborne_ticks == 0 && v->on_ground_ticks == 0, "antigrav points reset airborne ticks, not ground ticks (%u %d)", v->airborne_ticks, v->on_ground_ticks);
    CHECK(!v->at_rest, "a hovering Ghost never rests (no ground points)");
    float bottoms[5];
    const dcvh_type_t *t = &defs.types[ghost_type];
    for (unsigned i = 0; i < t->point_count && i < 5; i++) {
        float p[3]; vehicle_point_world(&defs, v, (int)i, p); bottoms[i] = p[2] - defs.points[t->first_point + i].radius;
    }
    printf("  hover: seat power full at tick %d, antigrav %.2f / M g %.2f (%.2f%%), point bottoms %.3f %.3f %.3f %.3f %.3f wu (back seat, mid, wing R, front, wing L), pitch %.2f deg, roll %.2f deg, com z %.3f\n",
           full, antigrav_sum, mg, 100.0f * (antigrav_sum - mg) / mg, bottoms[0], bottoms[1], bottoms[2], bottoms[3], bottoms[4], pitch,
           atan2f(v->up[1], v->up[2]) * 57.29578f, v->com[2]);
}

static float top_speed(float ti, float tj, uint32_t flags, int ticks, float *forward_part, float *left_part) {
    int vi = hovering(0.0f);
    control(vi, ti, tj, 0.0f, flags);
    run(ticks);
    const vehicle_t *v = &vs.v[vi];
    float left[3] = { v->up[1] * v->forward[2] - v->up[2] * v->forward[1], v->up[2] * v->forward[0] - v->up[0] * v->forward[2], v->up[0] * v->forward[1] - v->up[1] * v->forward[0] };
    if (forward_part) *forward_part = v->vel[0] * v->forward[0] + v->vel[1] * v->forward[1] + v->vel[2] * v->forward[2];
    if (left_part) *left_part = v->vel[0] * left[0] + v->vel[1] * left[1] + v->vel[2] * left[2];
    CHECK(finite_vehicle(v), "finite");
    return hspeed(v);
}

static void test_speeds(void) {
    float fw, lf;
    /* ticks to 99% of top speed */
    int vi = hovering(0.0f);
    control(vi, 1.0f, 0.0f, 0.0f, 0);
    int t99 = -1;
    for (int i = 1; i <= 300; i++) { tick(); if (t99 < 0 && hspeed(&vs.v[vi]) > 0.99f * 0.2244f) t99 = i; }
    float top = top_speed(1.0f, 0.0f, 0, 300, &fw, &lf);
    CHECK(fabsf(top - 0.2244f) < 0.002f, "top speed %.4f wu/tick (0.225 / 1.0025 = 0.2244)", top);
    CHECK(fw > 0.22f, "forward (%.4f)", fw);
    float jump = top_speed(1.0f, 0.0f, VEHICLE_CTL_JUMP, 300, &fw, &lf);
    CHECK(fabsf(jump - 0.180f) < 0.004f, "jump held top speed %.4f (0.8 x 0.225 / 1.0025 = 0.1796)", jump);
    const float jump_z = vs.v[0].com[2], jump_pitch = asinf(vs.v[0].forward[2]) * 57.29578f;
    /* strafe: the solver's throttle_j is OpenCE's (left positive, input_abstraction.c :643-651); +1 slides along +left at the same 0.2244 */
    float strafe = top_speed(0.0f, 1.0f, 0, 300, &fw, &lf);
    CHECK(lf > 0.22f && fabsf(fw) < 0.01f, "strafe +1 slides along +left (left %.4f, forward %.4f)", lf, fw);
    float strafe_r = top_speed(0.0f, -1.0f, 0, 300, &fw, &lf);
    CHECK(lf < -0.22f, "strafe -1 slides right (left %.4f)", lf);
    /* the level clamps the throttle to unit length (player_control.c :1593-1598, piece G2): a unit diagonal is 0.2244, not 0.317 */
    float diag = top_speed(0.70710678f, 0.70710678f, 0, 300, &fw, &lf);
    CHECK(fabsf(diag - 0.2244f) < 0.002f, "unit diagonal %.4f", diag);
    float rev = top_speed(-1.0f, 0.0f, 0, 300, &fw, &lf);
    CHECK(fabsf(rev - 0.2244f) < 0.002f && fw < 0.0f, "reverse uses the same 0.225 (%.4f, forward %.4f)", rev, fw);
    printf("  speeds: top %.4f wu/tick (%.2f wu/s), 99%% at tick %d; jump held %.4f (com z %.3f, pitch %.2f deg); strafe left %.4f, right %.4f; unit diagonal %.4f; reverse %.4f\n",
           top, top * 30.0f, t99, jump, jump_z, jump_pitch, strafe, strafe_r, diag, rev);
}

static void test_turn(void) {
    int vi = hovering(0.0f);
    const float goal = 1.5707963f;
    control(vi, 0, 0, goal, 0);
    float max_rate = 0.0f, overshoot = 0.0f, max_acc = 0.0f, prev = vs.v[vi].ang[2];
    int settled = -1, peak_tick = 0;
    for (int i = 1; i <= 300; i++) {
        tick();
        const vehicle_t *v = &vs.v[vi];
        float rate = v->ang[2];
        if (rate > max_rate) { max_rate = rate; peak_tick = i; }
        if (fabsf(rate - prev) > max_acc) max_acc = fabsf(rate - prev);
        prev = rate;
        float err = yaw_of(v) - goal;
        if (err > overshoot) overshoot = err;
        if (settled < 0 && fabsf(err) < 0.0175f && fabsf(rate) < 0.002f) settled = i;
    }
    /* :2187-2206: the desired rate at 90 degrees is sqrt(pi/2 x 0.0069813) = 0.1047 rad/tick and falls as the error closes; the rate moves by at most
     * 0.0034907 rad/tick^2 (the torque clamp over zz, the inertia is near diagonal), so a 90 degree turn peaks below the cap */
    CHECK(max_rate > 0.05f && max_rate < 0.1047f, "yaw rate under the desired-rate cap 0.1047 rad/tick (%.4f)", max_rate);
    CHECK(max_acc < 0.0038f, "yaw acceleration clamped near 0.2 deg/tick^2 (%.5f; the clamp is on the magic torque, the point forces and the xz product of inertia add a little)", max_acc);
    CHECK(settled > 0, "turns to the look and settles (%d ticks)", settled);
    CHECK(overshoot < 0.035f, "no oscillation past 2 degrees (overshoot %.4f rad)", overshoot);
    CHECK(fabsf(yaw_of(&vs.v[vi]) - goal) < 0.0175f, "final yaw %.4f", yaw_of(&vs.v[vi]));
    printf("  turn 90 deg left: peak %.4f rad/tick (%.1f deg/s) at tick %d, largest rate change %.5f rad/tick^2, within 1 deg and still after %d ticks, overshoot %.2f deg\n",
           max_rate, max_rate * 30.0f * 57.29578f, peak_tick, max_acc, settled, overshoot * 57.29578f);
}

static void test_magic_rules(void) {
    const dcvh_type_t *t = &defs.types[ghost_type];
    const dcvh_physics_t *ph = &defs.physics[ghost_type];
    vehicle_t v; memset(&v, 0, sizeof(v));
    v.type = (uint16_t)ghost_type;
    v.forward[0] = 1; v.up[2] = 1; v.seat_power[0] = 1.0f; v.hover_level = 1.0f;
    v.throttle_i = 1.0f; v.steering_angle = 1.0f;
    shz_vec3_t f = shz_vec3_fill(0.0f), tq = shz_vec3_fill(0.0f);
    scout_magic(t, ph, &v, &f, &tq);
    const float free_drive = f.x;
    v.on_ground_ticks = 10;
    f = shz_vec3_fill(0.0f); tq = shz_vec3_fill(0.0f);
    scout_magic(t, ph, &v, &f, &tq);
    CHECK(fabsf(free_drive - ph->mass * 0.005f) < 0.01f, "drive force = M x 0.005 (%.3f)", free_drive);
    CHECK(fabsf(f.x - free_drive * 0.5f) < 0.01f, "hull contact + |steering| > 45 deg: acceleration cut by 1 - min(10 x 0.05, 0.98) (%.3f)", f.x);
    v.steering_angle = 0.5f;
    f = shz_vec3_fill(0.0f); tq = shz_vec3_fill(0.0f);
    scout_magic(t, ph, &v, &f, &tq);
    CHECK(fabsf(f.x - free_drive) < 0.01f, "|steering| under 45 deg: no cut (%.3f)", f.x);
    /* upside down (:2142 up.k > -0.2): nothing */
    v.up[2] = -1.0f; v.hover_level = 0.0f;
    f = shz_vec3_fill(0.0f); tq = shz_vec3_fill(0.0f);
    scout_magic(t, ph, &v, &f, &tq);
    CHECK(f.x == 0 && f.y == 0 && f.z == 0 && tq.x == 0 && tq.y == 0 && tq.z == 0, "upside down: no magic force or torque");
    /* no seat power: nothing (:2346-2352) */
    v.up[2] = 1.0f; v.seat_power[0] = 0.0f; v.hover_level = 0.5f;
    f = shz_vec3_fill(0.0f); tq = shz_vec3_fill(0.0f);
    scout_magic(t, ph, &v, &f, &tq);
    CHECK(f.x == 0 && f.y == 0 && f.z == 0 && tq.x == 0 && tq.y == 0 && tq.z == 0, "no seat power: no magic");
    /* hover seek: at most 0.1 a tick, ratio x max(up.k, 0.4) */
    v.hover_level = 0.0f; v.up[2] = 1.0f;
    scout_hover(&v, 3, 3);
    CHECK(fabsf(v.hover_level - 0.1f) < 1e-6f, "hover rises 0.1 a tick (%f)", v.hover_level);
    v.hover_level = 0.9f; v.up[2] = 0.2f;
    scout_hover(&v, 3, 3);
    CHECK(fabsf(v.hover_level - 0.8f) < 1e-6f, "hover falls 0.1 a tick toward 0.4 (%f)", v.hover_level);
    v.hover_level = 0.5f; v.up[2] = 1.0f;
    scout_hover(&v, 3, 2);
    CHECK(fabsf(v.hover_level - 0.6f) < 1e-6f, "2 of 3 antigraving: target 0.667, step 0.1 (%f)", v.hover_level);
}

static void test_air_levelling(void) {
    /* dropped from 3 wu with a 30 degree roll and 20 degree pitch, powered: no antigrav ray reaches the floor, hover falls to 0 and the air attitude
     * (:2208-2294) levels it */
    fresh();
    int vi = spawn_at(0, 0, 3.0f, 0.0f, 0.35f, 0.52f);
    seat(vi);
    vs.v[vi].seat_power[0] = 1.0f;
    control(vi, 0, 0, 0.0f, 0);
    const float up0 = vs.v[vi].up[2];
    float up_land = up0;
    int land = -1;
    for (int i = 1; i <= 120 && land < 0; i++) { tick(); if (vs.v[vi].hover_level > 0.0f && i > 5) { land = i; up_land = vs.v[vi].up[2]; } }
    CHECK(land > 0, "it reaches antigrav range");
    CHECK(up_land > up0 + 0.02f, "the air attitude levels it before the floor (up.z %.3f -> %.3f)", up0, up_land);
    run(300);
    const float up_end = vs.v[vi].up[2], hover_end = vs.v[vi].hover_level;
    CHECK(up_end > 0.995f && hover_end > 0.99f, "then settles hovering level (up.z %.4f, hover %.3f)", up_end, hover_end);
    /* the same drop unpowered: no magic, the attitude stays until the floor */
    fresh();
    int vu = spawn_at(0, 0, 3.0f, 0.0f, 0.35f, 0.52f);
    const float u0 = vs.v[vu].up[2];
    run(land > 10 ? land - 5 : 25);
    const float u1 = vs.v[vu].up[2];
    CHECK(fabsf(u1 - u0) < 0.01f, "unpowered: no levelling (%.3f -> %.3f)", u0, u1);
    printf("  air levelling: up.z %.3f at the drop -> %.3f when antigrav catches it (tick %d), %.4f (hover %.3f) 300 ticks later; unpowered %.3f -> %.3f\n",
           up0, up_land, land, up_end, hover_end, u0, u1);
}

static void test_driver_leaves_and_dead(void) {
    int vi = hovering(0.0f);
    vs.v[vi].driver = -1;
    int down = -1;
    for (int i = 1; i <= 40 && down < 0; i++) { tick(); if (vs.v[vi].seat_power[0] == 0.0f) down = i; }
    int rest = settle(vi, 600);
    CHECK(down >= 29 && down <= 31, "seat power falls to 0 in 30 ticks (%d)", down);
    CHECK(rest > 0 && rest < 150, "then settles on the hull and coasts down (%d more ticks)", rest);
    CHECK(vs.v[vi].ground_points >= 3, "on the hull (%u)", vs.v[vi].ground_points);
    printf("  driver leaves: seat power 0 after %d ticks, at rest %d ticks later, %u ground points\n", down, rest, vs.v[vi].ground_points);
    /* units.c :6079: a dead vehicle powers down with its driver still in */
    vi = hovering(0.0f);
    vs.v[vi].flags |= VEH_F_DEAD;
    run(31);
    CHECK(vs.v[vi].seat_power[0] == 0.0f, "dead: powered down with a driver (%f)", vs.v[vi].seat_power[0]);
}

static void test_traces(void) {
    fresh();
    add_ramp(6.0f, 15.0f);
    add_wall(30.0f);
    int vi = spawn_at(0, 0, 0, 0.0f, 0, 0);
    seat(vi);
    control(vi, 1.0f, 0.3f, 0.0f, 0);
    int worst = 0;
    long total = 0;
    for (int i = 0; i < 400; i++) { int n = tick(); if (n > worst) worst = n; total += n; }
    CHECK(worst <= 10, "at most 10 traces a tick (%d)", worst);
    CHECK(worst <= VEHICLE_TICK_TRACES, "inside VEHICLE_TICK_TRACES");
    CHECK(finite_vehicle(&vs.v[vi]), "finite after the ramp and the wall");
    printf("  traces: worst %d a tick, mean %.1f (5 rays + at most 5 sweeps), up the 15 deg ramp into the wall; com %.2f %.2f %.2f\n",
           worst, total / 400.0f, vs.v[vi].com[0], vs.v[vi].com[1], vs.v[vi].com[2]);
}

static uint32_t rng = 4242u;
static float frand(void) { rng = rng * 1664525u + 1013904223u; return (float)(rng >> 8) / 8388608.0f - 1.0f; }
static void test_soak(void) {
    fresh();
    add_ramp(10.0f, 20.0f);
    add_wall(-25.0f);
    planes[nplanes - 1] = (plane_t){ { 1, 0, 0 }, -25.0f, 0 };
    int vi = spawn_at(0, 0, 0, 0.0f, 0, 0);
    int bad = 0, worst = 0;
    for (int i = 0; i < 6000; i++) {
        if (i % 25 == 0) {
            if (i % 700 == 0) { if (vs.v[vi].driver >= 0) vs.v[vi].driver = -1; else seat(vi); }
            float ti = frand(), tj = frand(), m = sqrtf(ti * ti + tj * tj);
            if (m > 1.0f) { ti /= m; tj /= m; }
            control(vi, ti, tj, frand() * 3.14159265f, frand() > 0.5f ? VEHICLE_CTL_JUMP : 0);
        }
        int n = tick();
        if (n > worst) worst = n;
        if (!finite_vehicle(&vs.v[vi])) { bad = 1; break; }
    }
    CHECK(!bad, "random input soak: no NaN / inf");
    CHECK(worst <= 10, "soak traces %d", worst);
    CHECK(vs.v[vi].com[2] > -1.0f, "never through the floor (com z %.3f)", vs.v[vi].com[2]);
    printf("  soak: 6000 ticks of random input, finite, worst %d traces, com %.2f %.2f %.2f\n", worst, vs.v[vi].com[0], vs.v[vi].com[1], vs.v[vi].com[2]);
}

int main(int argc, char **argv) {
    if (argc < 2) { printf("usage: vehicle_ghost_test <vehicles.bin> [label]\n"); return 2; }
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
    for (unsigned i = 0; i < defs.type_count && ghost_type < 0; i++) if (defs.types[i].vehicle_type == DCVH_VEHICLE_ALIEN_SCOUT) ghost_type = (int)i;
    for (unsigned i = 0; i < defs.placement_count && ghost_placement < 0; i++) if ((int)defs.placements[i].type == ghost_type) ghost_placement = (int)i;
    if (ghost_type < 0 || ghost_placement < 0) { printf("no Ghost type with a placement in %s\n", argv[1]); return 2; }
    printf("vehicle_ghost_test on %s (%s): Ghost = type %d, placement %d\n", argv[1], argc > 2 ? argv[2] : "", ghost_type, ghost_placement);
    test_row();
    test_rest_unpowered();
    test_power_up_and_hover();
    test_speeds();
    test_turn();
    test_magic_rules();
    test_air_levelling();
    test_driver_leaves_and_dead();
    test_traces();
    test_soak();
    printf("%d checks, %d failures\n", checks, failures);
    printf(failures ? "FAILED\n" : "ok\n");
    return failures ? 1 : 0;
}
