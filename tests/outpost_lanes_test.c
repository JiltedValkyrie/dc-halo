/* outpost_lanes.h on synthetic worlds: the lane choice, the plane's ring, the timers (pinned numbers). */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "firefight.h"
#include "outpost_lanes.h"

static int failures;
#define CHECK(c, ...) do { if (!(c)) { failures++; printf("FAIL: " __VA_ARGS__); printf("\n"); } } while (0)

/* a world: flat ground at 0, except the sectors marked in `world` (by angle index): 1 a prop at the +3 ring (only the sweep from there fails), 2 no ground at all outside, 3 a cliff (ground 30 up) , 4 a step of 2 wu
 * on the way in, 5 a wall (the sweep fails) */
static unsigned char world[FFSR_ANGLES];
static float cs[FFSR_ANGLES], sn[FFSR_ANGLES];
static int sector_of(float x, float y) {
    float a = atan2f(y, x); if (a < 0) a += 6.2831853f;
    return (int)(a / (6.2831853f / FFSR_ANGLES) + 0.5f) % FFSR_ANGLES;
}
static float ground(void *user, float x, float y, float zc) {
    (void)user; (void)zc;
    const float r = sqrtf(x * x + y * y);
    const int k = sector_of(x, y), kind = world[k];
    if (kind == 7 && r >= 19.5f) return -14.0f;                   /* the foot of a cliff: 14 wu under the plateau, whose edge is one cell away from the lane's inside end */
    if (kind == 6 && r >= 18.0f) return -3.0f;                    /* a ledge 3 wu lower at the barrier, the way out at that height too */
    if (r <= 20.0f) return 0.0f;                                   /* inside the barrier (radius 22, minus 2): always ground */
    if (kind == 2) return FFSR_NO_GROUND;
    if (kind == 3) return 30.0f;
    if (kind == 4 && r < 22.0f + 0.5f) return 2.0f;                /* a 2 wu lip just outside the ring */
    return 0.0f;
}
static int sweep(void *user, const float a[3], const float b[3]) {
    (void)user; (void)b;
    const int kind = world[sector_of(a[0], a[1])];
    return kind != 5 && !(kind == 1 && sqrtf(a[0] * a[0] + a[1] * a[1]) < 27.0f);   /* 1: a prop at the +3 ring (the sweep from there fails), the +7 ring is clear */
}

int main(void) {
    for (unsigned k = 0; k < FFSR_ANGLES; k++) { cs[k] = cosf((float)k * (6.2831853f / FFSR_ANGLES)); sn[k] = sinf((float)k * (6.2831853f / FFSR_ANGLES)); }
    ffsr_lanes_t l;
    CHECK(ffsr_build(&l, 0, 0, 0, 22.0f, ground, sweep, NULL, NULL, cs, sn) == 24 && l.count == 24, "an open world: 24 lanes");
    for (unsigned k = 0; k < l.count; k++) {
        const float r = sqrtf(l.p[k][0] * l.p[k][0] + l.p[k][1] * l.p[k][1]), ri = sqrtf(l.in[k][0] * l.in[k][0] + l.in[k][1] * l.in[k][1]);
        CHECK(fabsf(r - 25.0f) < 1e-3f && fabsf(ri - 20.0f) < 1e-3f, "lane %u: spawn at 25 (%g), walk in to 20 (%g)", k, r, ri);
    }
    world[1] = 1; world[2] = 2; world[3] = 3; world[4] = 4; world[5] = 5;
    CHECK(ffsr_build(&l, 0, 0, 0, 22.0f, ground, sweep, NULL, NULL, cs, sn) == 20, "sectors: +7 ring for 1, none for 2 (no ground), 3 (cliff), 4 (lip) and 5 (wall): 20 lanes (%u)", l.count);
    int found1 = 0;
    for (unsigned k = 0; k < l.count; k++) {
        const float r = sqrtf(l.p[k][0] * l.p[k][0] + l.p[k][1] * l.p[k][1]);
        if (sector_of(l.p[k][0], l.p[k][1]) == 1) { found1 = 1; CHECK(fabsf(r - 29.0f) < 1e-3f, "sector 1 falls to the +7 ring (r %g)", r); }
        CHECK(sector_of(l.p[k][0], l.p[k][1]) != 2 && sector_of(l.p[k][0], l.p[k][1]) != 3 && sector_of(l.p[k][0], l.p[k][1]) != 5, "no lane in a dead sector");
    }
    CHECK(found1, "sector 1 has its lane");
    memset(world, 2, sizeof(world));
    CHECK(ffsr_build(&l, 0, 0, 0, 22.0f, ground, sweep, NULL, NULL, cs, sn) == 0, "no ground outside anywhere: 0 lanes (the old inside spots)");
    ffsr_lanes_t flat;
    CHECK(ffsr_build_flat(&flat, 5.0f, -3.0f, 0.0f, 10.0f, cs, sn) == 24 && fabsf(flat.p[0][0] - 19.0f) < 1e-4f && fabsf(flat.in[0][0] - 13.0f) < 1e-4f, "the plane: 24 lanes at radius+4, walk in to radius-2");
    CHECK(ffsr_lane_at(&flat, flat.p[7][0], flat.p[7][1]) == 7 && ffsr_lane_at(&flat, 1.0f, 1.0f) == -1, "lane_at finds the chosen point");

    /* the barrier is one way for a body that starts outside (ff_barrier_trace, the wall every body meets): in is free, further out and out from inside are stopped */
    {
        ff_world_t w;
        memset(&w, 0, sizeof(w)); w.arena = &ff_arenas[0];
        const float R = ff_radius(&w), r = 0.3f;
        float n[3];
        const float out_a[3] = { R + 3.0f, 0, 0 }, out_in[3] = { R - 2.0f, 0, 0 }, out_far[3] = { R + 4.0f, 0, 0 };
        CHECK(ff_barrier_trace(&w, out_a, out_in, r, n) == 1.0f, "from outside to 2 wu inside: free (the walk in)");
        CHECK(ff_barrier_trace(&w, out_a, out_far, r, n) == 0.0f, "from outside further out: stopped");
        const float in_a[3] = { R - 3.0f, 0, 0 }, in_out[3] = { R + 3.0f, 0, 0 };
        const float f = ff_barrier_trace(&w, in_a, in_out, r, n);
        CHECK(f > 0.0f && f < 0.5f && n[0] < 0.0f, "from inside to outside: stopped at the wall (fraction %g), the normal faces the arena", f);
        CHECK(ff_barrier_trace(&w, out_a, out_a, r, n) == 1.0f, "standing still outside: nothing to stop");
    }
    /* ffsr_plan: the connectivity check, the room rule, the minimum. World: flat 0 plateau inside the barrier; sector 3 has a ledge 3 wu lower at r 18..22 (a cliff to the plateau) with its way out
     * at the same low height: the lane on it is valid by walk and sweep but cut off from the start. */
    {
        static int16_t zc[47 * 47];
        static uint8_t reach[47 * 47];
        memset(world, 0, sizeof(world)); world[3] = 6;
        const float starts[1][4] = { { 0.0f, 0.0f, 0.0f, 0.0f } };
        int why = -1;
        ffsr_lanes_t p;
        const unsigned n = ffsr_plan(&p, 0, 0, 0, 22.0f, 1, starts, 1, ground, sweep, NULL, cs, sn, zc, reach, &why);
        CHECK(n == 23 && why == 0 && p.count == 23, "a ledge cut off by a cliff: its lane is refused, 23 left (%u, why %d)", n, why);
        for (unsigned k = 0; k < p.count; k++) CHECK(sector_of(p.p[k][0], p.p[k][1]) != 3, "no lane on the ledge (lane %u)", k);
        CHECK(ffsr_plan(&p, 0, 0, 0, 22.0f, 0, starts, 1, ground, sweep, NULL, cs, sn, zc, reach, &why) == 0 && why == 1 && p.count == 0, "a room (no barrier): no lanes, why 1");
        CHECK(ffsr_plan(&p, 0, 0, 0, 22.0f, 1, starts, 1, ground, sweep, NULL, cs, sn, NULL, NULL, &why) == 0 && why == 2, "no memory: no lanes, why 2");
        CHECK(ffsr_plan(&p, 0, 0, 0, 60.0f, 1, starts, 1, ground, sweep, NULL, cs, sn, zc, reach, &why) == 0 && why == 2, "a barrier wider than the grid allows: why 2");
        /* the cliff foot: a neighbour cell on the plateau edge IS reached but 14 wu higher than the lane's end: refused (it was accepted by the 3x3 rule, the enemy walked to the foot and stayed) */
        memset(world, 0, sizeof(world)); world[7] = 7;
        CHECK(ffsr_plan(&p, 0, 0, 0, 22.0f, 1, starts, 1, ground, sweep, NULL, cs, sn, zc, reach, &why) == 23 && why == 0, "a cliff foot: its lane is refused, 23 left (%u)", p.count);
        for (unsigned k = 0; k < p.count; k++) CHECK(sector_of(p.p[k][0], p.p[k][1]) != 7, "no lane at the cliff foot (lane %u)", k);
        CHECK(ffsr_reached(zc, reach, 22.0f, 0, 0, 0.0f, 20.0f * cs[7], 20.0f * sn[7], -14.0f) == 0, "reached(): the foot's end at -14 has only plateau neighbours 14 wu higher");
        CHECK(ffsr_reached(zc, reach, 22.0f, 0, 0, 0.0f, 20.0f * cs[7], 20.0f * sn[7], 0.0f) == 1, "and the same cell asked at the plateau's height is joined");
        memset(world, 2, sizeof(world));
        for (unsigned k = 0; k < 7; k++) world[k] = 0;   /* only 7 open sectors */
        CHECK(ffsr_plan(&p, 0, 0, 0, 22.0f, 1, starts, 1, ground, sweep, NULL, cs, sn, zc, reach, &why) == 0 && why == 3 && p.count == 0, "7 lanes are fewer than FFSR_MIN_LANES (8): the baked spots stay, why 3");
        world[7] = 0;
        CHECK(ffsr_plan(&p, 0, 0, 0, 22.0f, 1, starts, 1, ground, sweep, NULL, cs, sn, zc, reach, &why) == 8 && why == 0, "8 lanes: in use");
        const int reached_in = ffsr_reached(zc, reach, 22.0f, 0, 0, 0.0f, 10.0f, 0.0f, 0.0f), cut_off = ffsr_reached(zc, reach, 22.0f, 0, 0, 0.0f, 100.0f, 0.0f, 0.0f);
        CHECK(reached_in == 1 && cut_off == 0, "reached(): a cell of the plateau yes, a point off the grid no");
    }
    /* the enemy clock: a new unit outside walks in; 40 s without ever being in kills it */
    ffsr_timer_t t = { 0, 0, 0, 0 };
    int dead_at = -1;
    for (int tick = 1; tick <= 3000 && dead_at < 0; tick++) if (ffsr_enemy_step(&t, 7, 1, 0, 1.0f / 30.0f)) dead_at = tick;
    CHECK(dead_at >= 2700 && dead_at <= 2701, "never inside: killed at 90 s (tick %d)", dead_at);
    ffsr_timer_t u = { 0, 0, 0, 0 };
    for (int tick = 0; tick < 1800; tick++) CHECK(!ffsr_enemy_step(&u, 8, 1, 0, 1.0f / 30.0f), "60 s of walking in is allowed (a carrier at 0.46 wu/s needs 30 s for 14 wu)");
    CHECK(!ffsr_enemy_step(&u, 8, 0, 0, 1.0f / 30.0f) && u.entered && u.out_s == 0.0f, "inside: entered, the clock restarts");
    dead_at = -1;
    for (int tick = 1; tick <= 600 && dead_at < 0; tick++) if (ffsr_enemy_step(&u, 8, 1, 0, 1.0f / 30.0f)) dead_at = tick;
    CHECK(dead_at >= 300 && dead_at <= 301, "inside once and out again: killed at 10 s (tick %d)", dead_at);
    ffsr_timer_t f = { 0, 0, 0, 0 };
    ffsr_enemy_step(&f, 9, 0, 1, 1.0f / 30.0f);
    int flyer_dead = 0;
    for (int tick = 0; tick < 3000; tick++) flyer_dead |= ffsr_enemy_step(&f, 9, 1, 1, 1.0f / 30.0f);
    CHECK(!flyer_dead, "a flyer that was inside is not killed for being out (the barrier holds it in)");
    ffsr_timer_t g = { 0, 0, 0, 0 };
    flyer_dead = 0;
    for (int tick = 0; tick < 2800; tick++) flyer_dead |= ffsr_enemy_step(&g, 10, 1, 1, 1.0f / 30.0f);
    CHECK(flyer_dead, "a flyer that never gets in is killed at the 90 s walk-in limit (the wave must be able to end)");
    ffsr_enemy_step(&t, 99, 1, 0, 1.0f / 30.0f);
    CHECK(t.id == 99 && t.out_s < 0.04f && !t.entered, "a new unit in the slot starts fresh");

    /* the friend clock: 5 s outside, once */
    float out = 0.0f;
    int back_at = -1;
    for (int tick = 1; tick <= 300 && back_at < 0; tick++) if (ffsr_friend_step(&out, 1, 1.0f / 30.0f)) back_at = tick;
    CHECK(back_at >= 150 && back_at <= 151, "the player outside 5 s is put back (tick %d)", back_at);
    CHECK(out == 0.0f, "and the clock restarts");
    out = 4.0f;
    CHECK(!ffsr_friend_step(&out, 0, 1.0f) && out == 0.0f, "back inside: reset");
    printf("%d failures\n", failures);
    return failures != 0;
}
