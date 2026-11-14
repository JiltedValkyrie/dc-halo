/* tests/dyndist_test: the DYNAMIC DRAW DISTANCE controller (src/dyndist.h): steps, dead band, floor, ceiling, monotonic lerp, back-off. */
#include <stdio.h>
#include <stdlib.h>
#include "dyndist.h"

#define CHECK(c, msg) do { if (!(c)) { printf("dyndist_test: FAIL %s (line %d)\n", msg, __LINE__); exit(1); } } while (0)
#define DT (1.0f / 30.0f)

static void run(dyndist_t *d, float ms, float seconds) { for (float t = 0; t < seconds; t += DT) dyndist_update(d, ms, DT); }

int main(void) {
    dyndist_t d;
    dyndist_reset(&d);
    CHECK(d.pct == 90.0f && d.target == 90.0f, "starts at 90%");

    run(&d, 32.0f, 20.0f);   /* dead band: 31-33 ms never moves */
    CHECK(d.pct == 90.0f && d.target == 90.0f, "dead band holds");

    float t_slow = 0;   /* over 33 ms: one step down after about half a second, lerped */
    while (d.target == 90.0f && t_slow < 3.0f) { dyndist_update(&d, 40.0f, DT); t_slow += DT; }
    CHECK(d.target == 85.0f && t_slow < 1.5f, "slow -> 85 quickly");
    float prev = d.pct;
    int walking = 0;
    for (float t = 0; t < 2.0f; t += DT) {
        dyndist_update(&d, 31.0f, DT);
        CHECK(d.pct <= prev && d.pct >= 85.0f, "lerp monotonic, no undershoot");
        if (d.pct != prev && d.pct != 85.0f) walking++;
        prev = d.pct;
    }
    CHECK(walking >= 10 && d.pct == 85.0f, "lerp takes about 0.75 s, ends exactly at the target");

    run(&d, 25.0f, 3.0f);   /* up needs a long fast stretch, and after a step down twice as long (8 s) */
    CHECK(d.target == 85.0f, "no quick step up after a step down");
    run(&d, 25.0f, 8.0f);
    CHECK(d.target == 90.0f, "step up after the long fast stretch");

    dyndist_reset(&d);   /* F-DYNAMIC-RECOVERY: a scene at 30 ms gets its range back; one in the band keeps its wait */
    run(&d, 60.0f, 3.0f);
    {
        const float low = d.target;
        CHECK(low < 90.0f, "stepped down");
        run(&d, 30.0f, 30.0f);
        CHECK(d.target > low, "30 ms recovers");
        dyndist_reset(&d);
        run(&d, 60.0f, 3.0f);
        const float held = d.target;
        for (int i = 0; i < 40; i++) { run(&d, 30.0f, 1.0f); run(&d, 32.0f, 1.0f); }
        CHECK(d.target > held, "dips into the band do not start the wait again");
        dyndist_reset(&d);
        run(&d, 60.0f, 3.0f);
        const float over = d.target;
        run(&d, 32.0f, 60.0f);
        CHECK(d.target == over, "32 ms stays");
    }

    dyndist_reset(&d);   /* never above the slider */
    run(&d, 10.0f, 200.0f);
    CHECK(d.target == 100.0f && d.pct == 100.0f, "ceiling 100%");
    run(&d, 10.0f, 50.0f);
    CHECK(d.pct == 100.0f, "never above 100%");

    dyndist_reset(&d);   /* floor */
    run(&d, 60.0f, 60.0f);
    CHECK(d.target == DYN_FLOOR_PCT && d.pct == DYN_FLOOR_PCT, "floor");
    run(&d, 60.0f, 20.0f);
    CHECK(d.pct == DYN_FLOOR_PCT, "never below the floor");

    dyndist_reset(&d);   /* alternating slow / fast frames around the band does not move it */
    for (int i = 0; i < 900; i++) dyndist_update(&d, i & 1 ? 37.0f : 27.0f, DT);
    CHECK(d.target == 90.0f, "a mean in the band does not oscillate");

    dyndist_reset(&d);   /* one hitch frame is ignored (clamped dt, smoothed ms) */
    run(&d, 31.0f, 2.0f);
    dyndist_update(&d, 200.0f, 0.2f);
    CHECK(d.target == 90.0f, "a single hitch does not step");

    dyndist_reset(&d);   /* a long frame counts as at most DYN_MAX_DT */
    dyndist_update(&d, 31.0f, 5.0f);
    CHECK(d.slow_s == 0.0f && d.pct == 90.0f, "long dt clamped");

    /* ---- S1 accessor: the FP hand armour detail pass is shed only while S1 runs and has shed ---- */
    dyndist_reset(&d);
    CHECK(!dyndist_s1_active(&d), "nothing shed at reset");
    dyndist_stages(&d, 1, 0, 0, 0); dyndist_s1_shed(&d, 0);
    CHECK(!dyndist_s1_active(&d), "S1 on, nothing shed: hands whole");
    dyndist_s1_shed(&d, 1);
    CHECK(dyndist_s1_active(&d), "S1 shed: hand detail off");
    dyndist_stages(&d, 0, 0, 0, 0);
    CHECK(!dyndist_s1_active(&d), "S1 off (fixed OBJECT DETAIL): never dropped");
    dyndist_stages(&d, 1, 0, 0, 0); dyndist_s1_shed(&d, 0);
    CHECK(!dyndist_s1_active(&d), "S1 recovered: hand detail back");

    /* ---- the three stages (her requests B/C/D) ---- */
    static const float table[7] = { 0.0f, 3.0f, 6.0f, 9.0f, 12.0f, 16.0f, 24.0f };   /* menu.c video_detail_distance */

    dyndist_reset(&d);   /* S1 first: S2 does not move while FRAME FAR still has characters to drop */
    dyndist_stages(&d, 1, 0, 0, 0);
    run(&d, 40.0f, 5.0f);
    CHECK(d.target == 90.0f, "S2 waits for S1");
    dyndist_stages(&d, 1, 1, 0, 0);   /* saturated: S2 steps after half a second of it */
    float t1 = 0;
    while (d.target == 90.0f && t1 < 3.0f) { dyndist_update(&d, 40.0f, DT); t1 += DT; }
    CHECK(d.target == 85.0f && t1 >= 0.45f && t1 < 1.5f, "S2 steps once S1 is saturated");
    CHECK(!dyndist_s1_may_recover(&d), "S1 may not recover while S2 is down");

    dyndist_reset(&d);   /* S1 off (OBJECT DETAIL not DYNAMIC): S2 steps at once, as before */
    dyndist_stages(&d, 0, 0, 0, 0);
    run(&d, 40.0f, 1.0f);
    CHECK(d.target == 85.0f, "no S1: S2 steps alone");

    dyndist_reset(&d);   /* vehicle floor 50, foot floor 30 */
    run(&d, 60.0f, 60.0f);
    CHECK(d.target == 30.0f && d.pct == 30.0f, "foot floor 30");
    dyndist_stages(&d, 0, 0, 1, 0);
    dyndist_update(&d, 60.0f, DT);
    CHECK(d.target == 50.0f && d.pct < 31.0f, "boarding: target 50, lerped, no jump");
    run(&d, 60.0f, 4.0f);
    CHECK(d.pct == 50.0f, "walks up to 50 in about 3 s");
    run(&d, 60.0f, 20.0f);
    CHECK(d.target == 50.0f && d.pct == 50.0f, "never under 50 in a vehicle");
    dyndist_stages(&d, 0, 0, 0, 0);
    dyndist_update(&d, 60.0f, DT);
    CHECK(d.target == 50.0f && d.pct == 50.0f, "dismount: no instant drop");
    run(&d, 60.0f, 1.0f);
    CHECK(d.target == 45.0f, "dismount: the normal half second rule");

    dyndist_reset(&d);   /* underground (her release ask 2026-11-01): capped at 90, S2 still walks down when slow and back up to the cap when fast */
    dyndist_stages(&d, 0, 0, 0, 1);
    run(&d, 10.0f, 60.0f);
    CHECK(d.target == 90.0f && d.pct == 90.0f, "underground: capped at 90 while fast");
    CHECK(dyndist_s1_may_recover(&d), "the cap counts as S2's top");
    run(&d, 60.0f, 30.0f);
    CHECK(d.target < 90.0f && d.target >= DYN_FLOOR_PCT, "underground: DYNAMIC steps down while slow");
    run(&d, 10.0f, 120.0f);
    CHECK(d.target == 90.0f && d.pct == 90.0f, "underground: back to the cap, never past it");

    dyndist_reset(&d);   /* S3: after S2 is at its floor, down the table to 6 wu, never OFF; the live distance slides */
    dyndist_detail(&d, table, 5);
    CHECK(d.detail_on && d.detail == 16.0f, "S3 starts at the chosen distance");
    float last = d.detail;
    int s2_floor_first = 1;
    for (float t = 0; t < 120.0f; t += DT) {
        dyndist_update(&d, 60.0f, DT);
        if (d.detail_idx < 5 && d.target > DYN_FLOOR_PCT) s2_floor_first = 0;
        CHECK(d.detail <= last && last - d.detail <= DYN_DETAIL_WU_S * DT + 1e-4f, "S3 lerp monotonic and slow");
        last = d.detail;
    }
    CHECK(s2_floor_first, "S3 moves only with S2 at its floor");
    CHECK(d.detail_idx == DYN_DETAIL_MIN_IDX && d.detail == 6.0f, "S3 floor 6 wu, never 0");
    run(&d, 10.0f, 10.0f);   /* recovery: S3 back first, S2 still at the floor */
    CHECK(d.detail_idx > DYN_DETAIL_MIN_IDX && d.target == DYN_FLOOR_PCT, "S3 recovers before S2");
    run(&d, 10.0f, 200.0f);
    CHECK(d.detail_idx == 5 && d.detail == 16.0f && d.target == 100.0f && d.pct == 100.0f, "S3 then S2 back to the top");
    CHECK(dyndist_s1_may_recover(&d), "S1 may recover at the top");

    dyndist_reset(&d);   /* underground: S2 steps first from the cap, S3 keeps its distance until S2 is at its floor */
    dyndist_detail(&d, table, 4);
    dyndist_stages(&d, 0, 0, 0, 1);
    run(&d, 60.0f, 1.0f);
    CHECK(d.target < 90.0f && d.detail_idx == 4, "underground: S2 is the next stage, as outdoors");

    dyndist_reset(&d);   /* a chosen 3 wu or OFF: no S3 */
    dyndist_detail(&d, table, 1);
    CHECK(!d.detail_on, "3 wu: nothing to step");
    dyndist_detail(&d, table, 0);
    run(&d, 60.0f, 60.0f);
    CHECK(!d.detail_on && d.detail == 0.0f, "OFF stays OFF");

    /* PER-MAP CEILING (her approval 2026-10-29): DYNAMIC starts at min(90, ceiling), never rises above it, the floor in force wins, the underground pin may exceed it */
    dyndist_reset(&d);
    dyndist_set_ceiling(&d, 80.0f);   /* an example ceiling */
    CHECK(d.max_pct == 80.0f && d.pct == 80.0f && d.target == 80.0f, "a ceiling of 80 starts at 80");
    run(&d, 10.0f, 200.0f);
    CHECK(d.target == 80.0f && d.pct == 80.0f, "never above the map's ceiling, however fast the frames");
    dyndist_reset(&d);
    dyndist_set_ceiling(&d, 100.0f);
    CHECK(d.pct == 90.0f && d.max_pct == 100.0f, "a ceiling of 100 starts at the global 90");
    run(&d, 10.0f, 200.0f);
    CHECK(d.target == 100.0f, "and rises to 100");
    dyndist_reset(&d);
    dyndist_set_ceiling(&d, 50.0f);
    run(&d, 60.0f, 60.0f);
    CHECK(d.target == 30.0f && d.pct == 30.0f, "steps down below the ceiling to the floor");
    run(&d, 10.0f, 200.0f);
    CHECK(d.target == 50.0f, "and back up only to the ceiling");
    dyndist_reset(&d);
    dyndist_set_ceiling(&d, 10.0f);
    CHECK(d.max_pct == 30.0f && d.pct == 30.0f, "a ceiling under the foot floor is the floor");
    d.vehicle = 1;
    CHECK(dyndist_top(&d) == 50.0f, "a vehicle floor above the ceiling wins");
    run(&d, 10.0f, 200.0f);
    CHECK(d.target == 50.0f, "in a vehicle S2 sits at the 50 floor, not at the lower ceiling");
    dyndist_reset(&d);
    dyndist_set_ceiling(&d, 50.0f);
    dyndist_stages(&d, 0, 0, 0, 1);
    run(&d, 10.0f, 5.0f);
    CHECK(d.target == 50.0f, "underground: the 90 cap never lifts a lower ceiling (only a30 has caves, ceiling 95)");

    {   /* #337 CUTSCENE DYNAMIC: a baked scene, 12 extras, 2 speakers, the Chief and the camera's focus; slow frames (45 ms) */
        struct { int actor, star, non_speaking, hero, focus; } cast[16];
        for (int i = 0; i < 16; i++) { cast[i].actor = 1; cast[i].star = 0; cast[i].non_speaking = 1; cast[i].hero = 0; cast[i].focus = 0; }
        cast[12].non_speaking = 0; cast[13].non_speaking = 0;   /* two speakers */
        cast[14].hero = 1; cast[14].star = 1;                   /* the Chief, a movie star */
        cast[15].focus = 1;                                     /* the shot's focus */
        int extras = 0;
        for (int i = 0; i < 16; i++) extras += dyncine_extra(cast[i].actor, cast[i].star, cast[i].non_speaking, cast[i].hero, cast[i].focus);
        CHECK(extras == 12, "only the 12 extras are stepped: speakers, the hero and the focus never");
        CHECK(!dyncine_extra(0, 0, 1, 0, 0), "a level placement (no scene actor) is never stepped");
        dyncine_t c;
        dyncine_start(&c, 100.0f, DYN_CINE_BAKED_FLOOR_PCT, 0.0f, 0);   /* baked */
        for (int f = 0; f < 300; f++) dyncine_frame(&c, 45.0f, DT);
        CHECK(c.pct == 100.0f && c.ema_ms > 44.0f, "no step without a cut, however slow the shot");
        CHECK(dyncine_cut(&c) && c.pct == 90.0f, "a slow cut: one 10 % step");
        CHECK(dyncine_cut(&c) && c.pct == 80.0f, "the next slow cut: one more");
        CHECK(!dyncine_cut(&c) && c.pct == 80.0f, "baked: never under the 80 % floor (Gouache: cutoff x 1.25 at most)");
        CHECK(c.cuts == 3, "every cut counted");
        for (int f = 0; f < 300; f++) dyncine_frame(&c, 29.0f, DT);
        CHECK(!dyncine_cut(&c) && c.pct == 80.0f, "29 ms: no room for the step back, no flip at every cut");
        for (int f = 0; f < 300; f++) dyncine_frame(&c, 20.0f, DT);
        CHECK(dyncine_cut(&c) && c.pct == 90.0f, "a fast cut: a step back");
        CHECK(dyncine_cut(&c) && c.pct == 100.0f && !dyncine_cut(&c), "never over the start");
        dyncine_start(&c, 60.0f, DYN_CINE_FLOOR_PCT, 45.0f, 1);   /* in-level, S2 already at 60 % */
        CHECK(c.floor_pct == 60.0f && !dyncine_cut(&c) && c.pct == 60.0f, "a start under the floor: the scene holds there");
        dyncine_start(&c, 90.0f, DYN_CINE_FLOOR_PCT, 45.0f, 1);
        CHECK(dyncine_cut(&c) && dyncine_cut(&c) && c.pct == 70.0f && !dyncine_cut(&c), "in-level: 90 -> 70, the far clip's floor");
        CHECK(dyncine_floor(&c, 85.0f) && c.pct == 85.0f && !dyncine_cut(&c), "an actor past the clip lifts it at once, and the floor holds");
        CHECK(!dyncine_floor(&c, 120.0f) || c.pct == 90.0f, "never over the start");
        CHECK(c.pct == 90.0f && c.floor_pct == 90.0f, "the lift stops at the start");
    }

    printf("dyndist_test: ok\n");
    return 0;
}
