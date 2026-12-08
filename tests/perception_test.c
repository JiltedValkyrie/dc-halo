/* Host test for src/perception.h (enemy perception stage 1, docs/archive/feature/PERCEPTION.md):
 *   gcc -std=gnu17 -O2 -Wall -Wextra -Werror -Isrc -Ithird_party/SH4DER-PVR/third_party/sh4zam/include tests/perception_test.c -lm
 * The numbers are the a10 / a30 actr block (docs/archive/feature/PERCEPTION.md): max vision 40 wu, central 0.873 rad (50 deg), max 1.222 (70), peripheral 2.094 (120), peripheral distance 6 (grunt) or 0
 * (marine). The expected values are OpenCE actor_get_vision_distances :1348 evaluated by hand. */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "perception.h"

static int failures;
#define CHECK(c, ...) do { if (!(c)) { failures++; printf("FAIL: " __VA_ARGS__); printf("\n"); } } while (0)
#define NEAR(a, b) (fabsf((a) - (b)) < 1e-3f)

static wpn_percep_t grunt(void) {
    wpn_percep_t p;
    memset(&p, 0, sizeof(p));
    p.max_vision = 40.0f; p.central_angle = 0.873f; p.max_angle = 1.222f; p.peripheral_angle = 2.094f; p.peripheral_distance = 6.0f; p.hearing_distance = 40.0f;
    return p;
}

int main(void) {
    wpn_percep_t p = grunt(), marine = grunt();
    marine.peripheral_distance = 0.0f;
    float full, partial;
    /* F21-DIFF: the tag perception starts on EASY only (0); NORMAL..LEGENDARY keep the flat sight; the debug row forces it; never a match; off when the image has it off */
    CHECK(perception_starts_on(0, 1, 0, 0) && !perception_starts_on(0, 1, 0, 1) && !perception_starts_on(0, 1, 0, 2) && !perception_starts_on(0, 1, 0, 3), "easy only");
    CHECK(perception_starts_on(1, 1, 0, 3) && perception_starts_on(1, 0, 0, 2) && perception_starts_on(1, 0, 1, 1), "the debug row forces it");
    CHECK(!perception_starts_on(0, 1, 1, 0) && !perception_starts_on(0, 0, 0, 0), "never a match, off when the image is off");
    /* knowledge factors scale the maximum: noncombat 0.4, guard 0.6, searching 0.8, definite 1.0 */
    CHECK(NEAR(perception_max_distance(&p, PERCEPTION_NONCOMBAT), 16.0f) && NEAR(perception_max_distance(&p, PERCEPTION_GUARD), 24.0f) &&
          NEAR(perception_max_distance(&p, PERCEPTION_SEARCHING), 32.0f) && NEAR(perception_max_distance(&p, PERCEPTION_DEFINITE), 40.0f), "knowledge factors");
    wpn_percep_t mod = p;
    mod.modified_vision = 20.0f;   /* the variant's modified vision range replaces the maximum (:2411-2415) */
    CHECK(NEAR(perception_max_distance(&mod, PERCEPTION_DEFINITE), 20.0f) && NEAR(perception_max_distance(&mod, PERCEPTION_NONCOMBAT), 8.0f), "modified vision range");
    /* straight ahead: the whole maximum, full = 0.7 of it */
    perception_vision_distances(&p, 40.0f, 1.0f, 0.0f, &full, &partial);
    CHECK(NEAR(partial, 40.0f) && NEAR(full, 28.0f), "straight ahead %f %f", partial, full);
    /* inside the central angle the maximum holds */
    perception_vision_distances(&p, 40.0f, 1.0f, 0.8f, &full, &partial);
    CHECK(NEAR(partial, 40.0f), "inside the central angle %f", partial);
    /* halfway between the central and the max angle the partial distance is halfway to the peripheral distance */
    perception_vision_distances(&p, 40.0f, 1.0f, (0.873f + 1.222f) * 0.5f, &full, &partial);
    CHECK(NEAR(partial, 23.0f), "halfway %f", partial);
    /* at and past the max angle: the peripheral distance, full = 0.7 of it (cap 3.5) */
    perception_vision_distances(&p, 40.0f, 1.0f, 1.3f, &full, &partial);
    CHECK(NEAR(partial, 6.0f) && NEAR(full, 3.5f), "peripheral %f %f", partial, full);
    perception_vision_distances(&p, 40.0f, 1.0f, 2.0f, &full, &partial);
    CHECK(NEAR(partial, 6.0f), "still peripheral at 2.0 rad %f", partial);
    /* past the peripheral angle: nothing */
    perception_vision_distances(&p, 40.0f, 1.0f, 2.2f, &full, &partial);
    CHECK(partial == 0.0f && full == 0.0f, "behind: nothing");
    /* a marine (peripheral distance 0): nothing beyond the max angle */
    perception_vision_distances(&marine, 40.0f, 1.0f, 1.3f, &full, &partial);
    CHECK(partial == 0.0f, "marine peripheral %f", partial);
    /* a perception factor (stage 2: light / fog) scales both */
    perception_vision_distances(&p, 40.0f, 0.5f, 0.0f, &full, &partial);
    CHECK(NEAR(partial, 20.0f), "factor %f", partial);
    /* equal central and max angles (the gun turret gunner): no NaN */
    wpn_percep_t gun = p;
    gun.central_angle = gun.max_angle = 2.0f;
    perception_vision_distances(&gun, 25.0f, 1.0f, 2.0f, &full, &partial);
    CHECK(!isnan(partial) && !isnan(full) && partial >= 0.0f, "empty angle span");
    /* the pitch gate: +30 degrees up, -45 down */
    CHECK(perception_pitch_ok(0.5f, 1.0f) && !perception_pitch_ok(0.6f, 1.0f), "pitch up");
    CHECK(perception_pitch_ok(-0.99f, 1.0f) && !perception_pitch_ok(-1.01f, 1.0f), "pitch down");
    CHECK(perception_pitch_ok(0.0f, 0.0f) && !perception_pitch_ok(1.0f, 0.0f), "straight above");
    /* perception_sees: facing +x from the origin */
    const float eye[3] = { 0, 0, 0 };
    const float ahead[3] = { 10, 0, 0 }, behind[3] = { -10, 0, 0 }, side_near[3] = { 0, 5, 0 }, side_far[3] = { 0, 10, 0 }, far_ahead[3] = { 39, 0, 0 }, too_far[3] = { 41, 0, 0 }, high[3] = { 10, 0, 8 };
    CHECK(perception_sees(&p, PERCEPTION_DEFINITE, 0.0f, eye, ahead), "ahead");
    CHECK(!perception_sees(&p, PERCEPTION_DEFINITE, 0.0f, eye, behind), "behind");
    CHECK(perception_sees(&p, PERCEPTION_DEFINITE, 0.0f, eye, side_near), "90 degrees at 5 wu is peripheral");
    CHECK(!perception_sees(&p, PERCEPTION_DEFINITE, 0.0f, eye, side_far), "90 degrees at 10 wu is out of the peripheral distance 6");
    CHECK(perception_sees(&p, PERCEPTION_DEFINITE, 0.0f, eye, far_ahead) && !perception_sees(&p, PERCEPTION_DEFINITE, 0.0f, eye, too_far), "the maximum");
    CHECK(!perception_sees(&p, PERCEPTION_NONCOMBAT, 0.0f, eye, far_ahead) && perception_sees(&p, PERCEPTION_NONCOMBAT, 0.0f, eye, ahead), "an idle actor looks 16 wu");
    CHECK(!perception_sees(&p, PERCEPTION_DEFINITE, 0.0f, eye, high), "above the 30 degree band");
    CHECK(perception_sees(&p, PERCEPTION_DEFINITE, 3.14159265f, eye, behind), "facing -x sees what is at -x (the yaw convention)");
    CHECK(perception_sees(&p, PERCEPTION_DEFINITE, 6.2831853f, eye, ahead), "a yaw of a full turn");
    /* full or partial (actor_perception.c:2576-2590): inside the full distance (0.7 of the maximum) at once; between full and partial only after the perception time */
    const float mid[3] = { 35, 0, 0 }, idle_partial[3] = { 14, 0, 0 };
    CHECK(perception_sight(&p, PERCEPTION_DEFINITE, 0.0f, eye, ahead) == PERCEPTION_FULL, "10 wu is a full sighting");
    CHECK(perception_sight(&p, PERCEPTION_DEFINITE, 0.0f, eye, mid) == PERCEPTION_PARTIAL, "35 wu straight ahead (full 28, partial 40) is only partial");
    CHECK(perception_sight(&p, PERCEPTION_DEFINITE, 0.0f, eye, too_far) == PERCEPTION_NONE, "beyond the maximum");
    CHECK(perception_sight(&p, PERCEPTION_NONCOMBAT, 0.0f, eye, idle_partial) == PERCEPTION_PARTIAL && perception_sight(&p, PERCEPTION_NONCOMBAT, 0.0f, eye, ahead) == PERCEPTION_FULL,
          "an idle actor: full 11.2, partial 16");
    wpn_percep_t t = p;
    t.time_combat = 0.6f; t.time_guard = 1.4f; t.time_non_combat = 2.0f;
    /* stage 2a: global_acknowledgement_speeds[knowledge][perception] (actor_perception.c:1105) and the awareness a tick (1 / (time x 30), :6515-6540) */
    CHECK(perception_ack_speed(PERCEPTION_NONCOMBAT, PERCEPTION_PARTIAL) == PERCEPTION_SPEED_NEVER && perception_ack_speed(PERCEPTION_NONCOMBAT, PERCEPTION_FULL) == PERCEPTION_SPEED_NONCOMBAT &&
          perception_ack_speed(PERCEPTION_NONCOMBAT, PERCEPTION_UNMISTAKABLE) == PERCEPTION_SPEED_COMBAT, "table row noncombat");
    CHECK(perception_ack_speed(PERCEPTION_GUARD, PERCEPTION_PARTIAL) == PERCEPTION_SPEED_NONCOMBAT && perception_ack_speed(PERCEPTION_GUARD, PERCEPTION_FULL) == PERCEPTION_SPEED_GUARD &&
          perception_ack_speed(PERCEPTION_GUARD, PERCEPTION_UNMISTAKABLE) == PERCEPTION_SPEED_COMBAT, "table row guard");
    CHECK(perception_ack_speed(PERCEPTION_SEARCHING, PERCEPTION_PARTIAL) == PERCEPTION_SPEED_GUARD && perception_ack_speed(PERCEPTION_SEARCHING, PERCEPTION_FULL) == PERCEPTION_SPEED_COMBAT &&
          perception_ack_speed(PERCEPTION_SEARCHING, PERCEPTION_UNMISTAKABLE) == PERCEPTION_SPEED_INSTANT, "table row searching");
    CHECK(perception_ack_speed(PERCEPTION_DEFINITE, PERCEPTION_PARTIAL) == PERCEPTION_SPEED_COMBAT && perception_ack_speed(PERCEPTION_DEFINITE, PERCEPTION_FULL) == PERCEPTION_SPEED_INSTANT &&
          perception_ack_speed(PERCEPTION_DEFINITE, PERCEPTION_UNMISTAKABLE) == PERCEPTION_SPEED_INSTANT, "table row definite");
    for (int k = 0; k < 4; k++) CHECK(perception_ack_speed(k, PERCEPTION_NONE) == PERCEPTION_SPEED_NEVER, "nothing seen never runs (%d)", k);
    CHECK(NEAR(perception_awareness_delta(&t, PERCEPTION_SPEED_COMBAT), 1.0f / 18.0f) && NEAR(perception_awareness_delta(&t, PERCEPTION_SPEED_GUARD), 1.0f / 42.0f) &&
          NEAR(perception_awareness_delta(&t, PERCEPTION_SPEED_NONCOMBAT), 1.0f / 60.0f), "awareness a tick by speed");
    CHECK(perception_awareness_delta(&t, PERCEPTION_SPEED_INSTANT) == 1.0f && perception_awareness_delta(&t, PERCEPTION_SPEED_NEVER) == 0.0f, "instant is 1, never is 0");
    wpn_percep_t m0 = t;
    m0.time_non_combat = 0.0f;
    CHECK(perception_awareness_delta(&m0, PERCEPTION_SPEED_NONCOMBAT) == 1.0f, "a time of 0 acknowledges at once");
    /* stage 2c: unmistakable inside 6 wu and the full distance; stage 2b: the target it already fights is a sphere */
    const float five[3] = { 5, 0, 0 }, seven[3] = { 7, 0, 0 }, side_close[3] = { 0, 3, 0 }, beyond[3] = { 41, 0, 0 }, behind_idle[3] = { -12, 0, 0 };
    CHECK(perception_sight(&p, PERCEPTION_DEFINITE, 0.0f, eye, five) == PERCEPTION_UNMISTAKABLE && perception_sight(&p, PERCEPTION_DEFINITE, 0.0f, eye, seven) == PERCEPTION_FULL, "unmistakable inside 6 wu");
    CHECK(perception_sight(&p, PERCEPTION_DEFINITE, 0.0f, eye, side_near) == PERCEPTION_PARTIAL, "5 wu at 90 degrees: past the peripheral full distance 3.5, no unmistakable");
    CHECK(perception_sight(&p, PERCEPTION_DEFINITE, 0.0f, eye, side_close) == PERCEPTION_UNMISTAKABLE, "3 wu at 90 degrees is inside the full distance and 6 wu");
    CHECK(perception_sight_ack(&p, PERCEPTION_DEFINITE, 0.0f, eye, behind, 0) == PERCEPTION_NONE && perception_sight_ack(&p, PERCEPTION_DEFINITE, 0.0f, eye, behind, 1) == PERCEPTION_FULL,
          "an acknowledged target behind it is still seen (360 degrees)");
    CHECK(perception_sight_ack(&p, PERCEPTION_DEFINITE, 0.0f, eye, high, 0) == PERCEPTION_NONE && perception_sight_ack(&p, PERCEPTION_DEFINITE, 0.0f, eye, high, 1) == PERCEPTION_FULL, "no pitch gate for it");
    CHECK(perception_sight_ack(&p, PERCEPTION_DEFINITE, 0.0f, eye, mid, 0) == PERCEPTION_PARTIAL && perception_sight_ack(&p, PERCEPTION_DEFINITE, 0.0f, eye, mid, 1) == PERCEPTION_FULL,
          "partial + acknowledged = full");
    CHECK(perception_sight_ack(&p, PERCEPTION_DEFINITE, 0.0f, eye, beyond, 1) == PERCEPTION_NONE && perception_sight_ack(&p, PERCEPTION_NONCOMBAT, 0.0f, eye, far_ahead, 1) == PERCEPTION_NONE,
          "the sphere ends at the knowledge scaled maximum");
    CHECK(perception_sight_ack(&p, PERCEPTION_NONCOMBAT, 0.0f, eye, behind_idle, 1) == PERCEPTION_FULL && perception_sight_ack(&p, PERCEPTION_NONCOMBAT, 0.0f, eye, behind_idle, 0) == PERCEPTION_NONE,
          "idle actor, 12 wu behind: seen only as the target it fights");
    /* the wounded marine: its tag holds a degree value in the central angle (read as radians, kept as the tag has it): central 50 > max 1.222; no NaN, no hang, still sees straight ahead */
    wpn_percep_t wounded = grunt();
    wounded.central_angle = 50.0f;
    perception_vision_distances(&wounded, 40.0f, 1.0f, 0.0f, &full, &partial);
    CHECK(!isnan(full) && !isnan(partial) && NEAR(partial, 40.0f), "wounded marine straight ahead %f", partial);
    perception_vision_distances(&wounded, 40.0f, 1.0f, 1.0f, &full, &partial);
    CHECK(!isnan(full) && !isnan(partial) && partial >= 0.0f && partial <= 40.0f, "wounded marine off axis %f", partial);
    CHECK(perception_sight(&wounded, PERCEPTION_DEFINITE, 0.0f, eye, ahead) == PERCEPTION_FULL, "wounded marine sees 10 wu ahead");
    /* a yaw that is no heading must neither hang nor see (the wrap was a while loop) */
    const float inf = INFINITY;
    CHECK(perception_sight(&p, PERCEPTION_DEFINITE, inf, eye, ahead) == PERCEPTION_NONE && perception_sight(&p, PERCEPTION_DEFINITE, -inf, eye, ahead) == PERCEPTION_NONE, "infinite yaw");
    CHECK(perception_sight(&p, PERCEPTION_DEFINITE, 1e30f, eye, ahead) == PERCEPTION_NONE && perception_sight(&p, PERCEPTION_DEFINITE, NAN, eye, ahead) == PERCEPTION_NONE, "huge or NaN yaw");
    CHECK(perception_sight(&p, PERCEPTION_DEFINITE, 12.566370614f, eye, ahead) == PERCEPTION_FULL && perception_sight(&p, PERCEPTION_DEFINITE, -6.2831853f, eye, ahead) == PERCEPTION_FULL, "yaws of whole turns");
    /* stage 3 hearing: the range of a shot (actor_audibility_at_point, actor_perception.c:2602-2705) and the 40 wu cluster gate */
    wpn_percep_t ears = grunt();
    ears.hearing_distance = 30.0f;
    CHECK(NEAR(perception_hearing_range(&ears, 0, PERCEPTION_MODE_COMBAT, PERCEPTION_NOISE_LOUD), 30.0f), "loud, ahead, combat: the hearing distance");
    CHECK(NEAR(perception_hearing_range(&ears, 1, PERCEPTION_MODE_COMBAT, PERCEPTION_NOISE_LOUD), 24.0f), "behind x 0.8");
    CHECK(NEAR(perception_hearing_range(&ears, 0, PERCEPTION_MODE_ALERT, PERCEPTION_NOISE_LOUD), 21.0f), "alert x 0.7");
    CHECK(NEAR(perception_hearing_range(&ears, 0, PERCEPTION_MODE_ASLEEP, PERCEPTION_NOISE_LOUD), 12.0f), "asleep x 0.4");
    CHECK(NEAR(perception_hearing_range(&ears, 0, PERCEPTION_MODE_COMBAT, PERCEPTION_NOISE_QUIET), 6.0f), "quiet x 0.2");
    CHECK(NEAR(perception_hearing_range(&ears, 0, PERCEPTION_MODE_COMBAT, PERCEPTION_NOISE_MEDIUM), 13.5f), "medium x 0.45");
    CHECK(NEAR(perception_hearing_range(&ears, 0, PERCEPTION_MODE_COMBAT, PERCEPTION_NOISE_SHOUT), 21.0f), "shout x 0.7");
    CHECK(NEAR(perception_hearing_range(&ears, 1, PERCEPTION_MODE_ALERT, PERCEPTION_NOISE_MEDIUM), 7.56f), "the factors multiply: 30 x 0.8 x 0.7 x 0.45");
    CHECK(perception_hearing_range(&ears, 0, PERCEPTION_MODE_COMBAT, PERCEPTION_NOISE_SILENT) == 0.0f && perception_hearing_range(&ears, 0, PERCEPTION_MODE_COMBAT, 5) == 0.0f, "silent and an unknown volume are never heard");
    wpn_percep_t deaf = ears;
    deaf.hearing_distance = 0.0f;
    CHECK(perception_hearing_range(&deaf, 0, PERCEPTION_MODE_COMBAT, PERCEPTION_NOISE_LOUD) == 0.0f, "a row without hearing hears nothing");
    CHECK(perception_hears_shot(&ears, 29.0f * 29.0f, 0, PERCEPTION_MODE_COMBAT, PERCEPTION_NOISE_LOUD) == PERCEPTION_UNMISTAKABLE, "29 wu inside 30");
    CHECK(perception_hears_shot(&ears, 31.0f * 31.0f, 0, PERCEPTION_MODE_COMBAT, PERCEPTION_NOISE_LOUD) == PERCEPTION_NONE, "31 wu outside 30");
    CHECK(perception_hears_shot(&ears, 22.0f * 22.0f, 0, PERCEPTION_MODE_ALERT, PERCEPTION_NOISE_LOUD) == PERCEPTION_NONE, "22 wu outside an alert actor's 21");
    wpn_percep_t keen = ears;
    keen.hearing_distance = 100.0f;
    CHECK(perception_hears_shot(&keen, 39.0f * 39.0f, 0, PERCEPTION_MODE_COMBAT, PERCEPTION_NOISE_LOUD) == PERCEPTION_UNMISTAKABLE, "39 wu inside the 40 wu gate");
    CHECK(perception_hears_shot(&keen, 41.0f * 41.0f, 0, PERCEPTION_MODE_COMBAT, PERCEPTION_NOISE_LOUD) == PERCEPTION_NONE, "41 wu past the 40 wu gate whatever the hearing");
    printf("perception: %s\n", failures ? "FAILED" : "ok");
    return failures != 0;
}
