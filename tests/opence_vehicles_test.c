/* Native crossplay vehicles (opence_vehicles.h): placement pick, riding resolution, seat steps, host poses. Host fixtures only. */
#include "net/opence_vehicles.h"
#include <stdio.h>
#include <string.h>

static unsigned checks, failures;
#define CHECK(x) do { ++checks; if (!(x)) { ++failures; printf("FAIL line %d: %s\n", __LINE__, #x); } } while (0)

#define HOG 0x11u
#define GHOST 0x22u

/* The level's placement reader, modelled: a table and a taken mask (bit i: placement i has a vehicle). Each call is counted. */
typedef struct { const opence_vehicle_place_t *p; uint64_t taken; unsigned calls, highest; } places_t;
static int place_at(void *context, unsigned i, opence_vehicle_place_t *out) {
    places_t *t = context;
    t->calls++; if (i > t->highest) t->highest = i;
    if (t->taken >> i & 1u) return 0;
    *out = t->p[i];
    return 1;
}
static int pick(const opence_vehicle_place_t *p, unsigned n, uint64_t taken, uint32_t tag, const float pos[3]) {
    places_t t = { p, taken, 0, 0 };
    return opence_vehicle_pick(n, tag, pos, place_at, &t);
}

static void test_pick(void) {
    /* Blood Gulch's shape: two hogs per base, ghosts elsewhere */
    const opence_vehicle_place_t p[5] = {
        { HOG, { 10, 0, 0 } }, { HOG, { 90, 0, 0 } }, { GHOST, { 12, 5, 0 } }, { GHOST, { 88, 5, 0 } }, { HOG, { 11, 3, 0 } } };
    const float near_red[3] = { 10.5f, 0.2f, 0 }, near_blue[3] = { 89, 0, 0 }, far[3] = { 50, 50, 0 };
    CHECK(pick(p, 5, 0, HOG, near_red) == 0);
    CHECK(pick(p, 5, 1u, HOG, near_red) == 4);            /* the nearest is taken: the next of the tag */
    CHECK(pick(p, 5, 0, HOG, near_blue) == 1);
    CHECK(pick(p, 5, 0, GHOST, near_red) == 2);           /* only its own tag */
    CHECK(pick(p, 5, 0, HOG, far) >= 0);                  /* a vehicle driven away still binds (late join) */
    CHECK(pick(p, 5, 1u | 2u | 16u, HOG, near_red) == -1);   /* every hog taken */
    CHECK(pick(p, 5, 0, 0x99u, near_red) == -1);          /* a tag with no placement */
    CHECK(opence_vehicle_pick(5, HOG, near_red, NULL, NULL) == -1);
    /* the reader is asked once per placement, never past the 64 a taken mask covers */
    { opence_vehicle_place_t many[70]; for (unsigned i = 0; i < 70; i++) many[i] = (opence_vehicle_place_t){ HOG, { (float)i, 0, 0 } };
      const float beyond[3] = { 100, 0, 0 };   /* nearest would be 69: only 0..63 are read */
      places_t t = { many, 0, 0, 0 };
      CHECK(opence_vehicle_pick(70, HOG, beyond, place_at, &t) == 63 && t.calls == 64 && t.highest == 63); }
}

static void world_with(opence_world_t *w) {
    memset(w, 0, sizeof *w);
    w->active = 1;
    w->object[0] = (opence_world_object_t){ .native_id = 0x00050040, .definition_id = 7, .generation = 1, .local_unit = 3, .kind = OPENCE_WORLD_VEHICLE, .active = 1 };
    w->object[1] = (opence_world_object_t){ .native_id = 0x00060041, .definition_id = 8, .generation = 2, .local_unit = 9, .kind = OPENCE_WORLD_WEAPON, .active = 1 };
    w->object[2] = (opence_world_object_t){ .native_id = 0x00070042, .definition_id = 7, .generation = 3, .local_unit = 0, .kind = OPENCE_WORLD_VEHICLE, .active = 1,
                                            .dropped = OPENCE_WORLD_DROPPED };
    w->objects = 3;
}

static void test_riding(void) {
    opence_world_t w;
    world_with(&w);
    opence_unit_state_t u;
    const opence_world_object_t *b;
    int seat;
    memset(&u, 0, sizeof u); u.vehicle_id = -1; u.seat = -1; u.flags = OPENCE_UNIT_ALIVE | OPENCE_UNIT_PLACED;
    CHECK(opence_vehicle_riding(&w, &u, &b, &seat) == 0 && !b && seat == -1);   /* on foot */
    u.flags = OPENCE_UNIT_ALIVE; u.parts = OPENCE_UNIT_RIDING; u.vehicle_id = 0x00050040; u.seat = 2;
    CHECK(opence_vehicle_riding(&w, &u, &b, &seat) == 1 && b == &w.object[0] && b->local_unit == 3 && seat == 2);
    u.vehicle_id = 0x00060041;
    CHECK(opence_vehicle_riding(&w, &u, &b, &seat) == -1);   /* not a vehicle */
    u.vehicle_id = 0x00070042;
    CHECK(opence_vehicle_riding(&w, &u, &b, &seat) == -1);   /* a vehicle this client did not build */
    u.vehicle_id = 0x00080043;
    CHECK(opence_vehicle_riding(&w, &u, &b, &seat) == -1);   /* unknown */
    u.vehicle_id = 0x00050040; u.seat = -1;
    CHECK(opence_vehicle_riding(&w, &u, &b, &seat) == -1);   /* a bad seat */
    u.seat = 0; u.flags = 0;
    CHECK(opence_vehicle_riding(&w, &u, &b, &seat) == 0);    /* dead: no seat */
    w.active = 0; u.flags = OPENCE_UNIT_ALIVE;
    CHECK(opence_vehicle_riding(&w, &u, &b, &seat) == -1);   /* a closed world binds nothing */
}

static void test_seat_steps(void) {
    CHECK(opence_vehicle_seat_step(-1, -1, 0, 0) == OPENCE_VEHICLE_KEEP);
    CHECK(opence_vehicle_seat_step(-1, 0, 0, 0) == OPENCE_VEHICLE_ENTER);
    CHECK(opence_vehicle_seat_step(0, 0, 0, 0) == OPENCE_VEHICLE_KEEP);
    CHECK(opence_vehicle_seat_step(0, 2, 0, 0) == OPENCE_VEHICLE_LEAVE);   /* a seat change: leave first */
    CHECK(opence_vehicle_seat_step(0, -1, 0, 0) == OPENCE_VEHICLE_LEAVE);
    CHECK(opence_vehicle_seat_step(-1, 1, 1, 0) == OPENCE_VEHICLE_KEEP);   /* still in another vehicle: that one's leave comes first */
    CHECK(opence_vehicle_seat_step(-1, 1, 0, 1) == OPENCE_VEHICLE_KEEP);   /* dead */
}

static void test_poses(void) {
    opence_object_state_t s;
    opence_vehicle_pose_t p;
    memset(&s, 0, sizeof s);
    s.position[0] = 10; s.position[1] = -4; s.position[2] = 1.5f;
    s.forward[0] = 32767; s.up[2] = 32767; s.velocity[0] = 512; s.flags = 2;
    CHECK(opence_vehicle_pose_of_state(&s, &p) == 1);
    CHECK(p.com[0] == 10 && p.com[2] == 1.5f && p.forward[0] == 1.0f && p.up[2] == 1.0f && p.vel[0] == 0.5f && p.at_rest && !p.dead);
    s.flags = 4;
    CHECK(opence_vehicle_pose_of_state(&s, &p) == 1 && p.dead && !p.at_rest);
    s.up[2] = 0; s.up[0] = 32767;   /* up along forward: degenerate */
    CHECK(opence_vehicle_pose_of_state(&s, &p) == 0);
    memset(&s, 0, sizeof s);
    CHECK(opence_vehicle_pose_of_state(&s, &p) == 0);   /* zero axes */
    opence_object_change_t c;
    memset(&c, 0, sizeof c);
    c.position[0] = 3; c.forward[1] = 1; c.up[2] = 1; c.velocity[2] = -0.1f;
    CHECK(opence_vehicle_pose_of_change(&c, &p) == 1 && p.com[0] == 3 && p.forward[1] == 1 && p.vel[2] == -0.1f);
    c.up[2] = 0;
    CHECK(opence_vehicle_pose_of_change(&c, &p) == 0);
    /* a create's velocity is a host float (finite only): past the state range it is refused, never dead reckoned */
    c.up[2] = 1; c.velocity[0] = 31.5f;
    CHECK(opence_vehicle_pose_of_change(&c, &p) == 1 && p.vel[0] == 31.5f);
    c.velocity[0] = 1.0e30f;
    CHECK(opence_vehicle_pose_of_change(&c, &p) == 0);
    c.velocity[0] = 0; c.velocity[2] = -40.0f;
    CHECK(opence_vehicle_pose_of_change(&c, &p) == 0);
}

static void test_exit_snap(void) {
    opence_vehicle_exit_t e = { 0, 0 };
    CHECK(!opence_vehicle_exit_hold(&e, 10) && !opence_vehicle_exit_take(&e, 1));   /* never seated: nothing held or snapped */
    opence_vehicle_exit_begin(&e, 100);                                           /* out of a flipped Warthog */
    CHECK(opence_vehicle_exit_hold(&e, 101));                                     /* still: the seat's pose is not a place to stand */
    CHECK(!opence_vehicle_exit_take(&e, 0) && opence_vehicle_exit_hold(&e, 102)); /* a state with no placed pose (still riding at the host) keeps waiting */
    CHECK(opence_vehicle_exit_take(&e, 1));                                       /* the host's placed position: taken whole */
    CHECK(!opence_vehicle_exit_hold(&e, 103) && !opence_vehicle_exit_take(&e, 1)); /* once */
    opence_vehicle_exit_begin(&e, 200);
    CHECK(opence_vehicle_exit_hold(&e, 200 + OPENCE_VEHICLE_EXIT_TICKS));
    CHECK(!opence_vehicle_exit_hold(&e, 201 + OPENCE_VEHICLE_EXIT_TICKS));        /* a silent host lets it go after 2 s */
}

static void test_log_budget(void) {
    /* a host that creates and deletes vehicles in a loop: the first rows print, one "not shown" row, then silence for the match */
    opence_vehicle_log_t l = { 0 };
    unsigned printed = 0, capped = 0;
    for (unsigned i = 0; i < 10000; i++) { const int k = opence_vehicle_log(&l); printed += k == 1; capped += k == 2; }
    CHECK(printed == OPENCE_VEHICLE_LOG_ROWS && capped == 1);
    l = (opence_vehicle_log_t){ 0 };   /* a new match (mp_native_t is calloc'd each match): rows again */
    CHECK(opence_vehicle_log(&l) == 1);
}

int main(void) {
    test_log_budget();
    test_exit_snap();
    test_pick();
    test_riding();
    test_seat_steps();
    test_poses();
    printf("opence_vehicles: %u checks, %u failures\n", checks, failures);
    return failures != 0;
}
