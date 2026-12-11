/* The lift rule (src/elevator.h, level.c lift_contact / lift_carry / devices_refresh_poses): the block of level.c is included as it is (tests/test_elevator.py extracts it) over
 * small stand-ins for the model, the placement and the pose, linked with the real devices.c. The scenario is c10's lift_a: a platform that descends faster than gravity pulls a body
 * (and rises again) with a rider who walks the same per tick physics as level.c's fallback (gravity, a sweep from the old feet to the new feet against the platform's top).
 * Without the carry the rider is left behind, lands on the platform at several wu/s and the hard landing bounces him (her report: FALL: landed at 5.3 / 8.3 wu/s, damage 81 / 155);
 * with it he rides smooth in both directions. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <math.h>

#include "dce_mem.h"
#include "devices.h"
#include "gameplay.h"
#include "elevator.h"

#define ANIM_MAX_NODES 4
typedef struct { float elem[12]; } anim_mat_t;
typedef struct { uint32_t tag; unsigned nodes; } model_t;
typedef struct { uint16_t model; int16_t cluster, device; uint8_t kind; } placement_t;
static placement_t placements[4];
static uint32_t placement_count;
static model_t models[4];
static devices_t devices;
static gameplay_t gameplay;
static int device_posable(const model_t *m) { (void)m; return 1; }
static int amove_on_flag, amove_air;
static int amove_on(void) { return amove_on_flag; }
static int amove_airborne(unsigned body) { (void)body; return amove_air; }
static void amove_moved(unsigned body, const float pos[3]) { (void)body; (void)pos; }
static float travel = 48.0f;   /* the platform's rise */
static void pose_device(const model_t *m, const device_t *dev, anim_mat_t *skin) {
    (void)m;
    memset(skin, 0, sizeof(anim_mat_t) * ANIM_MAX_NODES);
    for (int n = 0; n < ANIM_MAX_NODES; n++) { skin[n].elem[0] = skin[n].elem[4] = skin[n].elem[8] = 1.0f; }
    skin[0].elem[11] = dev->position * travel;   /* column major: position 9..11, z last */
}

static int failed;
#define CHECK(test) do { if (!(test)) { fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #test); ++failed; } } while (0)

static int top_only_dev = -1, next_top_only;   /* level.c lift_top_only: the d40 pistons (devices 0-5); here device 3 when a test asks for a piston */
static int lift_top_only(int device) { return device == top_only_dev; }
#include "level_elevator_block.h"

/* A platform box 4 x 4 wu, 0.4 thick, its top at z = 0 when the device position is 0 (the lift_a platform), at the origin. */
static float box_lo_z = -0.4f, box_half = 2.0f, box_half_y = 2.0f;
static void platform(void) {
    top_only_dev = next_top_only ? 3 : -1; next_top_only = 0;   /* a normal lift unless tall_piston asked */
    memset(&devices, 0, sizeof(devices));
    memset(&gameplay, 0, sizeof(gameplay));
    memset(placements, 0, sizeof(placements));
    memset(models, 0, sizeof(models));
    memset(lift_dev, 0, sizeof(lift_dev)); memset(lift_delta, 0, sizeof(lift_delta));
    elevator_clear(&player_lift);
    models[0].tag = 0; models[0].nodes = 1;
    placements[0].model = 0; placements[0].device = 3; placements[0].kind = 5;
    placement_count = 1;
    device_t *dev = &devices.dev[3];
    dev->valid = dev->bound = 1; dev->type = 1; dev->position = 0.0f; dev->elevator = 1;
    const float pos[3] = { 0, 0, 0 }, rot[9] = { 1, 0, 0, 0, 1, 0, 0, 0, 1 }, lo[3] = { -box_half, -box_half_y, box_lo_z }, hi[3] = { box_half, box_half_y, 0.0f };
    devices_add(&devices, 3, pos, rot, lo, hi);
    devices.boxes[0].model = (const coll_model_t *)&devices;   /* a collision node: any non NULL pointer, devices_box_pose only checks it */
    static const float ident[12] = { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0 };
    memcpy(devices.boxes[0].to_node_bind, ident, sizeof(ident)); memcpy(devices.boxes[0].to_node, ident, sizeof(ident));
    devices.boxes[0].node = 0;
    devices.count = 1;
    devices.dev[3].changed = 1;
    devices_refresh_poses(1);
}

static void set_position(float v) { devices.dev[3].position = v; devices.dev[3].changed = 1; }

/* The rider: feet bottom z, fall speed (wu/s down), grounded. One tick as level.c's mover does it: gravity, then a sweep from the old bottom to the new bottom against the platform top. */
typedef struct { float z, fall; int grounded; float worst_impact; unsigned landings; float lowest_gap; } rider_t;
static float top(void) { return devices.boxes[0].world_hi[2]; }
static void rider_step(rider_t *r, float dt) {
    r->fall += 3.2087f * dt;                                         /* gravity 3.2087 wu/s^2 */
    float end = r->z - (r->fall * dt + (r->grounded ? 0.05f : 0.0f));   /* the ground-follow margin of a grounded body */
    const float platform_top = top();
    const int was = r->grounded;
    if (r->z >= platform_top - 0.001f && end <= platform_top) {      /* the sweep meets the platform's top */
        if (!was && r->fall > r->worst_impact) r->worst_impact = r->fall;
        if (!was) r->landings++;
        r->z = platform_top; r->fall = 0.0f; r->grounded = 1;
    } else { r->z = end; r->grounded = 0; }
    const float gap = r->z - platform_top;
    if (gap > r->lowest_gap) r->lowest_gap = gap;
}

/* One frame of level.c's order: the rider moves, the contact is read, the devices tick (here: the position follows `target` at `speed`/s), the poses refresh, the carry runs. */
static void frame(rider_t *r, float *position, float target, float speed, int carry, float *cam_z) {
    const float dt = 1.0f / 30.0f;
    rider_step(r, dt);
    float feet_bottom[3] = { 0.5f, 0.5f, r->z };
    if (carry) lift_contact(feet_bottom, 1, r->grounded);
    float step = speed * dt / travel;
    if (*position < target) { *position += step; if (*position > target) *position = target; }
    else if (*position > target) { *position -= step; if (*position < target) *position = target; }
    set_position(*position);
    devices_refresh_poses(0);
    float cam[3] = { 0.5f, 0.5f, r->z + 1.0f };
    if (carry) { lift_carry(cam, feet_bottom); r->z = cam[2] - 1.0f; }
    else memset(lift_delta, 0, sizeof(lift_delta));
    *cam_z = cam[2];
}

static void ride(float speed, int carry, rider_t *out) {
    platform();
    float position = 1.0f;                    /* the platform starts raised (lift_a's platform at the top) */
    set_position(position); devices_refresh_poses(1);
    rider_t r = { top(), 0.0f, 1, 0.0f, 0, 0.0f };
    float cam_z = 0;
    for (int i = 0; i < 30; i++) frame(&r, &position, 1.0f, speed, carry, &cam_z);        /* standing still for a second */
    for (int i = 0; i < 30 * 40 && position > 0.0f; i++) frame(&r, &position, 0.0f, speed, carry, &cam_z);   /* the lift goes down */
    for (int i = 0; i < 30; i++) frame(&r, &position, 0.0f, speed, carry, &cam_z);
    *out = r;
}

static void test_descent_without_the_carry_is_the_bug(void) {
    rider_t r;
    ride(6.0f, 0, &r);
    CHECK(r.worst_impact > 3.0f && r.landings > 0);   /* left behind, the rider lands on the platform fast: FALL damage, the bounce */
}

static void test_descent_with_the_carry_is_smooth(void) {
    static const float speeds[] = { 1.0f, 2.0f, 4.0f, 6.0f, 8.0f, 12.0f };
    for (unsigned i = 0; i < sizeof(speeds) / sizeof(speeds[0]); i++) {
        rider_t r;
        ride(speeds[i], 1, &r);
        CHECK(r.worst_impact < 0.2f);                 /* never a landing worth a hard-landing freeze or a point of damage (the rule starts at 1.1 wu/s) */
        CHECK(r.lowest_gap < 0.06f);                  /* never above the platform by more than the ground-follow margin */
        CHECK(r.grounded && fabsf(r.z - top()) < 0.001f);
    }
}

static void test_ascent_is_smooth(void) {
    platform();
    float position = 0.0f;
    set_position(position); devices_refresh_poses(1);
    rider_t r = { top(), 0.0f, 1, 0.0f, 0, 0.0f };
    float cam_z = 0;
    for (int i = 0; i < 30; i++) frame(&r, &position, 0.0f, 5.0f, 1, &cam_z);
    for (int i = 0; i < 30 * 40 && position < 1.0f; i++) frame(&r, &position, 1.0f, 5.0f, 1, &cam_z);
    CHECK(position == 1.0f && r.worst_impact < 0.2f && fabsf(r.z - top()) < 0.001f && top() > 47.0f);
}

static void test_a_body_not_on_the_lift_stays_put(void) {
    platform();
    float position = 1.0f;
    set_position(position); devices_refresh_poses(1);
    rider_t r = { top() + 5.0f, 0.0f, 0, 0.0f, 0, 0.0f };   /* five wu above: never touched it */
    float cam_z = 0;
    const float start = r.z;
    for (int i = 0; i < 20; i++) { r.fall = 0.0f; r.z = start; frame(&r, &position, 0.0f, 6.0f, 1, &cam_z); }
    CHECK(!elevator_carries(&player_lift, 3) && fabsf(r.z - start) < 1e-4f + 3.2087f / 30.0f / 30.0f);
}

static void test_the_ride_outlasts_a_jump(void) {
    platform();
    float position = 1.0f;
    set_position(position); devices_refresh_poses(1);
    rider_t r = { top(), 0.0f, 1, 0.0f, 0, 0.0f };
    float cam_z = 0;
    frame(&r, &position, 0.0f, 6.0f, 1, &cam_z);
    CHECK(elevator_carries(&player_lift, 3));
    r.z += 0.5f; r.fall = -2.0f; r.grounded = 0;     /* a jump: off the platform for a while */
    for (int i = 0; i < 20; i++) frame(&r, &position, 0.0f, 6.0f, 1, &cam_z);
    CHECK(elevator_carries(&player_lift, 3) || r.grounded);   /* the memory lasts 60 ticks after the last contact */
    elevator_rider_t e = { 3, 1 };
    elevator_update(&e, -1);
    CHECK(e.device == 3 && e.ticks == 0);           /* counting down (bipeds.c :4000-4006) */
    elevator_update(&e, -1);
    CHECK(e.device == -1);                           /* forgotten at the first tick with nothing left */
    elevator_update(&e, 5);
    CHECK(e.device == 5 && e.ticks == ELEVATOR_STICKY_TICKS);
}

static void test_only_elevators_carry(void) {
    platform();
    CHECK(lift_dev[3] == 1);                         /* the tag's is-elevator flag (c10 lift, b40_lift1600, d40 elevator) */
    devices.dev[3].elevator = 0;                     /* a door panel, b40_towerlift: machine flags 0 */
    devices_refresh_poses(1);
    CHECK(lift_dev[3] == 0);
    devices.dev[3].elevator = 1; devices_refresh_poses(1);
    CHECK(lift_dev[3] == 1);
}

static void test_an_actor_on_the_platform_is_carried(void) {
    platform();
    float position = 1.0f;
    set_position(position); devices_refresh_poses(1);
    gameplay_actor_t *a = &gameplay.actors[0];
    a->occupied = 1; a->state = GP_IDLE;
    a->pos[0] = 0.5f; a->pos[1] = 0.5f; a->pos[2] = top();
    set_position(0.8f); devices_refresh_poses(0);
    float cam[3] = { 50, 50, 50 };
    const float far_feet[3] = { 50, 50, 50 };
    lift_carry(cam, far_feet);
    CHECK(fabsf(a->pos[2] - top()) < 0.001f && fabsf(cam[2] - 50.0f) < 1e-6f);   /* an actor by its feet; the player not (he never touched it) */
    a->pos[0] = 9.0f;                                 /* beside the lift */
    const float z = a->pos[2];
    set_position(0.5f); devices_refresh_poses(0);
    lift_carry(cam, far_feet);
    CHECK(a->pos[2] == z);
}

/* The real lifts: v_pos / a_pos from the machine tags (the c10 / b40 / d40 packages' door tables, tools: position transition time 15 s for c10 lift_a = 0.002222 a tick, acceleration time 30 ticks), the
 * device ticked by the real devices.c (devices_update, the group toggled the way a control does), the platform's travel from the antr of each machine (c10 lift 40.06, falling lift 79.2, b40_lift1600 16, b40_lift4800 48, d40 elevator 101.09 wu: tests/test_elevator_bsps.py
 * pins them against the tags) and gravity AMOVE_PLAYER_GRAVITY 3.2087. c10 lift_a descends at 2.67 wu/s; a rider left behind lands at twice that. */
static void real_ride(float v_pos, float a_pos, float travel_wu, int carry, int down_first, rider_t *out, float *top_after_down) {
    platform();
    travel = travel_wu;
    devices.dev[3].v_pos = v_pos; devices.dev[3].a_pos = a_pos; devices.dev[3].power = 1.0f; devices.dev[3].power_group = -1; devices.dev[3].position_group = 0;
    devices.group_count = 1;
    devices.groups[0].value = down_first ? 1.0f : 0.0f;
    devices.dev[3].position = devices.groups[0].value; devices.dev[3].changed = 1; devices_refresh_poses(1);
    rider_t r = { top(), 0.0f, 1, 0.0f, 0, 0.0f };
    const float dt = 1.0f / 30.0f;
    float lowest_top = top();
    for (int i = 0; i < 40; i++) {                    /* standing on the resting platform */
        rider_step(&r, dt);
        lift_contact((const float[3]){ 0.5f, 0.5f, r.z }, 1, r.grounded);
        devices_update(&devices, dt, NULL, 0); devices_refresh_poses(0);
        float cam[3] = { 0, 0, r.z + 1.0f }; if (carry) { lift_carry(cam, (const float[3]){ 0.5f, 0.5f, r.z }); r.z = cam[2] - 1.0f; } else memset(lift_delta, 0, sizeof(lift_delta));
    }
    devices_group_set(&devices, 0, down_first ? 0.0f : 1.0f);   /* the control is pressed */
    for (int i = 0; i < 30 * 60; i++) {
        rider_step(&r, dt);
        lift_contact((const float[3]){ 0.5f, 0.5f, r.z }, 1, r.grounded);
        devices_update(&devices, dt, NULL, 0); devices_refresh_poses(0);
        float cam[3] = { 0, 0, r.z + 1.0f }; if (carry) { lift_carry(cam, (const float[3]){ 0.5f, 0.5f, r.z }); r.z = cam[2] - 1.0f; } else memset(lift_delta, 0, sizeof(lift_delta));
        if (top() < lowest_top) lowest_top = top();
    }
    *out = r;
    *top_after_down = lowest_top;
}

static void test_real_lift_speeds(void) {
    static const struct { const char *name; float v_pos, travel; } lifts[] = {
        { "c10 lift_a / lift_b / lift_d", 0.002222f, 40.06f }, { "c10 lift_a_falling", 0.006667f, 79.2f }, { "b40 lift_a / lift_c (lift1600), c40", 0.001852f, 16.0f },
        { "b40 lift_b / lift_d (lift4800)", 0.005556f, 48.0f }, { "d40 elevator", 0.001111f, 101.09f },
    };
    for (unsigned i = 0; i < sizeof(lifts) / sizeof(lifts[0]); i++) {
        rider_t r;
        float lowest;
        real_ride(lifts[i].v_pos, 0.033333f, lifts[i].travel, 1, 1, &r, &lowest);   /* down */
        CHECK(lowest < 0.5f);                                                         /* it did go all the way down */
        CHECK(r.worst_impact < 0.2f && r.lowest_gap < 0.06f && r.grounded && fabsf(r.z - top()) < 0.001f);
        real_ride(lifts[i].v_pos, 0.033333f, lifts[i].travel, 1, 0, &r, &lowest);   /* up: from the bottom of the travel */
        CHECK(r.worst_impact < 0.2f && r.grounded && fabsf(r.z - top()) < 0.001f);
        printf("%s: v %.4f/tick = %.2f wu/s: carried down and up, worst landing %.3f, highest gap %.3f\n", lifts[i].name, lifts[i].v_pos, lifts[i].v_pos * 30.0f * lifts[i].travel, r.worst_impact, r.lowest_gap);
    }
    rider_t r;
    float lowest;
    real_ride(0.002222f, 0.033333f, 40.06f, 0, 1, &r, &lowest);                        /* lift_a without the carry: her log */
    CHECK(r.worst_impact > 3.0f && r.landings > 0);
    printf("lift_a without the carry: landed at %.1f wu/s (her log: 5.3 and 8.3)\n", r.worst_impact);
}

/* The structure BSP switches while the platform is at the bottom of its travel (c10: the ride down ends in the next area). devices_clear_area drops the collision boxes only; the device state
 * stays, the next BSP's .pl has the same placement (convert_placements.py elevator_travels), the box is added again and the pose refresh puts it where the state says. */
static void test_the_lift_survives_a_bsp_switch(void) {
    platform();
    travel = 40.06f;
    set_position(1.0f); devices_refresh_poses(1);
    const float bottom = top();
    devices_clear_area(&devices);
    CHECK(devices.count == 0 && devices.dev[3].valid && devices.dev[3].position == 1.0f && devices.dev[3].elevator == 1);   /* the state persists, only the boxes go */
    const float pos[3] = { 0, 0, 0 }, rot[9] = { 1, 0, 0, 0, 1, 0, 0, 0, 1 }, lo[3] = { -2, -2, -0.4f }, hi[3] = { 2, 2, 0.0f };
    static const float ident[12] = { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0 };
    CHECK(!devices.dev[3].bound);                    /* devices_clear_area unbinds every device: the new BSP's .pl placements bind again (level.c) */
    devices_bind(&devices, 3, pos, rot);
    devices_add(&devices, 3, pos, rot, lo, hi);
    devices.boxes[0].model = (const coll_model_t *)&devices; devices.boxes[0].node = 0;
    memcpy(devices.boxes[0].to_node_bind, ident, sizeof(ident)); memcpy(devices.boxes[0].to_node, ident, sizeof(ident));
    devices_refresh_poses(1);                        /* the BSP load: boxes at the restored state, not the bind pose */
    CHECK(fabsf(top() - bottom) < 1e-4f && lift_dev[3] == 1 && fabsf(lift_delta[3][2]) < 1e-6f);   /* nobody rides the jump from the bind pose to the state */
    devices_group_set(&devices, 0, 0.0f);            /* the lift is called back up: it must still move */
    devices.groups[0].value = 0.0f; devices.dev[3].position_group = 0; devices.group_count = 1; devices.dev[3].v_pos = 0.01f; devices.dev[3].a_pos = 0.033f; devices.dev[3].power = 1.0f; devices.dev[3].power_group = -1;
    for (int i = 0; i < 200; i++) { devices_update(&devices, 1.0f / 30.0f, NULL, 0); devices_refresh_poses(0); memset(lift_delta, 0, sizeof(lift_delta)); }
    CHECK(devices.dev[3].position == 0.0f && top() < bottom - 39.0f);   /* back across the whole travel (the harness pose raises the platform with the position) */
}


/* THE MAW (her report 2026-11-06): d40's six engine pistons (enc5_1_pistons1-3, pistonn1-3, elevator bit) retract to uncover the reactor cores; their collision box is as tall as the travel, and the old bounds
 * test carried every unit beside, above or inside it. A unit is carried ONLY while it STANDS on the top (Halo: DCE DEPARTURE, stricter than OpenCE bipeds.c :3003-3030). The box here: d40's padded
 * piston box, 1.65 x 9.77 wu (the head floor +-0.5 x +-4.7 inside it), 10 wu tall, its top at z = travel * position; the piston retracts (position 1 -> 0.9, 4.8 wu down). */
static void tall_piston(void) {
    box_lo_z = -10.0f; box_half = 0.825f; box_half_y = 4.885f;
    next_top_only = 1;   /* F-LIFT-TOP-ONLY: the piston rule (lift_top) */
    platform();
    box_lo_z = -0.4f; box_half = 2.0f; box_half_y = 2.0f;
    set_position(1.0f); devices_refresh_poses(1);
}
/* 1 when a player at (x, y) with his sole at `sole` is pulled down with the retracting piston; `remember` starts with the 60 tick memory already set (he stood on it a moment ago) */
static int player_pulled(float x, float y, float sole_dz, int grounded, int remember) {
    tall_piston();
    elevator_clear(&player_lift);
    if (remember) { player_lift.device = 3; player_lift.ticks = ELEVATOR_STICKY_TICKS; }
    const float feet[3] = { x, y, top() + sole_dz };
    lift_contact(feet, 1, grounded);
    set_position(0.9f); devices_refresh_poses(0);
    CHECK(lift_delta[3][2] < -4.0f);
    float cam[3] = { x, y, feet[2] + 1.0f };
    lift_carry(cam, feet);
    return cam[2] < feet[2] + 1.0f - 4.0f;
}
static int actor_pulled(float x, float y, float sole_dz, int airborne) {
    tall_piston();
    gameplay_actor_t *a = &gameplay.actors[0];
    memset(a, 0, sizeof(*a));
    a->occupied = 1; a->state = GP_IDLE;
    a->pos[0] = x; a->pos[1] = y; a->pos[2] = top() + sole_dz;
    amove_on_flag = airborne; amove_air = airborne;
    const float z = a->pos[2];
    set_position(0.9f); devices_refresh_poses(0);
    float cam[3] = { 90, 90, 90 }, far_feet[3] = { 90, 90, 90 };
    lift_carry(cam, far_feet);
    amove_on_flag = 0; amove_air = 0;
    return a->pos[2] < z - 4.0f;
}
static void test_only_the_top_carries(void) {
    /* the player */
    CHECK(player_pulled(0.0f, 0.0f, 0.0f, 1, 0));            /* standing on it: carried */
    CHECK(player_pulled(0.0f, 0.0f, 0.03f, 1, 0));           /* a hair above the top (the ground-follow margin) */
    CHECK(player_pulled(0.95f, 0.0f, 0.0f, 1, 0));           /* a foot on the edge (centre within the radius of the top) */
    CHECK(!player_pulled(0.0f, 0.0f, 3.0f, 1, 0));           /* ABOVE it, on a floor three wu up over the shaft */
    CHECK(!player_pulled(0.0f, 0.0f, -6.0f, 1, 0));          /* BELOW its top, inside the tall box's lower part */
    CHECK(!player_pulled(0.0f, 0.0f, -60.0f, 1, 0));         /* far below the box */
    CHECK(!player_pulled(0.0f, 0.0f, -0.4f, 1, 0));          /* under the top by more than the band */
    CHECK(!player_pulled(3.0f, 0.0f, 0.0f, 1, 0));           /* BESIDE it, on the floor next to the shaft, level with its top */
    CHECK(!player_pulled(0.0f, 6.0f, 0.0f, 1, 0));
    CHECK(!player_pulled(0.0f, 0.0f, 0.0f, 0, 0));           /* in the air at the top: not a contact (a fresh touch needs him standing) */
    /* the 60 tick memory (a jump or a fall off the platform keeps the ride) carries him only while he is still over the top and not below it */
    CHECK(player_pulled(0.0f, 0.0f, 1.0f, 0, 1));            /* jumped: still over it, above its top: carried (bipeds.c :4008) */
    CHECK(!player_pulled(3.0f, 0.0f, 0.0f, 1, 1));           /* stepped off beside it: the memory does not drag him */
    CHECK(!player_pulled(0.0f, 0.0f, -3.0f, 1, 1));          /* below its top: never */
    CHECK(player_pulled(0.0f, 0.0f, 0.0f, 1, 1));            /* on it with the memory: carried */
    /* the actors */
    CHECK(actor_pulled(0.0f, 0.0f, 0.0f, 0));                /* standing on it: carried */
    CHECK(!actor_pulled(0.0f, 0.0f, 3.0f, 0));               /* above */
    CHECK(!actor_pulled(0.0f, 0.0f, -6.0f, 0));              /* below its top, inside the box */
    CHECK(!actor_pulled(0.0f, 0.0f, -60.0f, 0));             /* far below */
    CHECK(!actor_pulled(3.0f, 0.0f, 0.0f, 0));               /* beside */
    CHECK(!actor_pulled(0.0f, 0.0f, 0.0f, 1));               /* in the air */
    CHECK(!actor_pulled(0.7f, 0.0f, -0.23f, 0));             /* the strip (inside the padded box, past the head's side, walkway 0.23 under) */
    /* a NORMAL lift (#36, her order: the pistons are the special case): the touch every build before d57637e4 ran, byte for byte (elevator_touching, the feet a radius under the sole) */
    platform();
    set_position(1.0f); devices_refresh_poses(1);
    CHECK(!LIFT_TOP(3));
    elevator_clear(&player_lift);
    const float on[3] = { 1.9f, -1.9f, top() };               /* a foot near the platform's corner */
    lift_contact(on, 1, 1);
    CHECK(elevator_carries(&player_lift, 3));
    const float aired[3] = { 0.0f, 0.0f, top() + 0.1f };      /* a fresh touch of a lift needs no grounded flag (OpenCE: any contact) */
    elevator_clear(&player_lift);
    lift_contact(aired, 1, 0);
    CHECK(elevator_carries(&player_lift, 3));
    const float beside[3] = { 3.0f, 0.0f, top() };            /* beside the 4 x 4 slab, past the radius */
    elevator_clear(&player_lift);
    lift_contact(beside, 1, 1);
    CHECK(!elevator_carries(&player_lift, 3));
    /* c10 lift_a (her death 2026-11-06, Junior log 2210): the floor 0.20 under the box top (a rim) is seen and rides the descent down */
    const float floor_sole[3] = { 0.0f, 0.0f, top() - 0.20f };
    elevator_clear(&player_lift);
    lift_contact(floor_sole, 1, 1);
    CHECK(elevator_carries(&player_lift, 3));
    set_position(0.9f); devices_refresh_poses(0);
    float cam[3] = { 0.0f, 0.0f, floor_sole[2] + 1.0f };
    lift_carry(cam, floor_sole);
    CHECK(cam[2] < floor_sole[2] + 1.0f - 4.0f);               /* carried with the platform, no fall */
    /* the piston: over the head floor ELEVATOR_PISTON_BELOW 0.30 (Junior's table: the head's own floor 0.25 under the padded top), the rest of the box and the ring TOP_BELOW 0.05 (d40e scans: walkway 0.06-0.24 under) */
    CHECK(player_pulled(0.0f, 0.0f, -0.25f, 1, 0));             /* standing on the head's floor: carried */
    CHECK(player_pulled(0.45f, 4.6f, -0.25f, 1, 1));            /* on the head near its corner, remembered: still riding */
    CHECK(!player_pulled(0.0f, 0.0f, -0.40f, 1, 0));            /* deeper than the band: not */
    CHECK(!player_pulled(0.7f, 0.0f, -0.23f, 1, 0));            /* the strip: inside the padded box, past the head's side, walkway 0.23 under: not */
    CHECK(!player_pulled(0.7f, 0.0f, -0.23f, 1, 1));            /* with the memory: still not */
    CHECK(!player_pulled(0.0f, 4.8f, -0.11f, 1, 0));            /* the strip past the head's end, floor 0.11 under */
    CHECK(!player_pulled(0.0f, 5.03f, -0.25f, 1, 0));           /* beside the box (the ring) at the head floor's height: not */
    CHECK(!player_pulled(0.0f, 5.03f, -0.10f, 1, 0));           /* 0.145 past the end, floor 0.10 under */
    CHECK(!player_pulled(0.0f, 5.03f, -0.10f, 1, 1));           /* with the memory: still not */
    CHECK(player_pulled(0.0f, 5.03f, -0.03f, 1, 0));            /* the ring, level with the top: a foot on the edge */
    CHECK(player_pulled(0.7f, 0.0f, -0.03f, 1, 0));             /* the strip level with the top: a foot on the head's rim */
}

int main(void) {
    test_descent_without_the_carry_is_the_bug();
    test_descent_with_the_carry_is_smooth();
    test_ascent_is_smooth();
    test_a_body_not_on_the_lift_stays_put();
    test_the_ride_outlasts_a_jump();
    test_only_elevators_carry();
    test_real_lift_speeds();
    test_the_lift_survives_a_bsp_switch();
    test_an_actor_on_the_platform_is_carried();
    test_only_the_top_carries();
    if (failed) { printf("elevator: FAILED\n"); return 1; }
    printf("elevator: ok\n");
    return 0;
}
