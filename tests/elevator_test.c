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
static const char *tag_names[4] = { "levels\\c10\\devices\\lift\\lift", "levels\\c10\\devices\\door\\door", "levels\\b40\\devices\\b40_lift1600\\b40_lift1600", "levels\\d40\\devices\\elevator\\elevator" };
static const char *asset_tag_name(uint32_t tag) { return tag < 4 ? tag_names[tag] : NULL; }
static int device_posable(const model_t *m) { (void)m; return 1; }
static int amove_on(void) { return 0; }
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

#include "level_elevator_block.h"

/* A platform box 4 x 4 wu, 0.4 thick, its top at z = 0 when the device position is 0 (the lift_a platform), at the origin. */
static void platform(void) {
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
    dev->valid = dev->bound = 1; dev->type = 1; dev->position = 0.0f;
    const float pos[3] = { 0, 0, 0 }, rot[9] = { 1, 0, 0, 0, 1, 0, 0, 0, 1 }, lo[3] = { -2, -2, -0.4f }, hi[3] = { 2, 2, 0.0f };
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
    if (carry) lift_contact(feet_bottom, 1);
    float step = speed * dt / travel;
    if (*position < target) { *position += step; if (*position > target) *position = target; }
    else if (*position > target) { *position -= step; if (*position < target) *position = target; }
    set_position(*position);
    devices_refresh_poses(0);
    float cam[3] = { 0.5f, 0.5f, r->z + 1.0f };
    if (carry) { lift_carry(cam); r->z = cam[2] - 1.0f; }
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

static void test_only_lifts_carry(void) {
    platform();
    CHECK(lift_dev[3] == 1);
    models[0].tag = 1;                               /* a door model */
    memset(lift_dev, 0, sizeof(lift_dev));
    devices_refresh_poses(1);
    CHECK(lift_dev[3] == 0);
    for (uint32_t tag = 2; tag < 4; tag++) { models[0].tag = tag; devices_refresh_poses(1); CHECK(lift_dev[3] == 1); }   /* b40_lift1600, d40's elevator */
    models[0].tag = 0; devices.dev[3].type = 2;      /* a gear never carries */
    devices_refresh_poses(1);
    CHECK(lift_dev[3] == 0);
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
    lift_carry(cam);
    CHECK(fabsf(a->pos[2] - top()) < 0.001f && fabsf(cam[2] - 50.0f) < 1e-6f);   /* an actor by its feet; the player not (he never touched it) */
    a->pos[0] = 9.0f;                                 /* beside the lift */
    const float z = a->pos[2];
    set_position(0.5f); devices_refresh_poses(0);
    lift_carry(cam);
    CHECK(a->pos[2] == z);
}

int main(void) {
    test_descent_without_the_carry_is_the_bug();
    test_descent_with_the_carry_is_smooth();
    test_ascent_is_smooth();
    test_a_body_not_on_the_lift_stays_put();
    test_the_ride_outlasts_a_jump();
    test_only_lifts_carry();
    test_an_actor_on_the_platform_is_carried();
    if (failed) { printf("elevator: FAILED\n"); return 1; }
    printf("elevator: ok\n");
    return 0;
}
