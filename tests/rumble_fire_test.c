/* Host test of src/rumble_fire.h (tests/test_rumble_fire.py builds and runs it): the gunfire kicks of Halo 2 and OpenCE and their Dreamcast mapping. */
#include <math.h>
#include <stdio.h>
#define RF_SQRTF(x) sqrtf(x)
#define RF_COSF(a) cosf(a)
#include "rumble_fire.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)
static int near_(float a, float b) { return fabsf(a - b) < 1e-4f; }

int main(void) {
    static const char *names[RF_CLASSES] = { "pistol", "rifle", "plasma_pistol", "plasma_pistol_charged", "plasma_rifle", "sniper", "shotgun", "rocket", "needler",
                                              "hog_gun", "tank_gun", "ghost", "banshee", "banshee_fuel_rod" };
    /* the curves: OpenCE periodic_functions.c's transition set */
    CHECK(near_(rf_curve(RF_CURVE_LINEAR, 0.25f), 0.25f) && near_(rf_curve(RF_CURVE_EARLY, 0.25f), 0.5f) && near_(rf_curve(RF_CURVE_VERY_EARLY, 0.0625f), 0.5f), "early curves");
    CHECK(near_(rf_curve(RF_CURVE_LATE, 0.5f), 0.25f) && near_(rf_curve(RF_CURVE_VERY_LATE, 0.5f), 0.0625f) && near_(rf_curve(RF_CURVE_COSINE, 0.5f), 0.5f), "late curves");
    for (int c = 0; c < RF_CURVES; c++) CHECK(near_(rf_curve(c, 0.0f), 0.0f) && near_(rf_curve(c, 1.0f), 1.0f) && near_(rf_curve(c, 2.0f), 1.0f) && near_(rf_curve(c, -1.0f), 0.0f), "curve %d ends", c);
    for (int c = 0; c < RF_CURVES; c++) { float prev = -1; for (int i = 0; i <= 100; i++) { const float v = rf_curve(c, i / 100.0f); CHECK(v >= prev - 1e-6f, "curve %d monotone", c); prev = v; } }

    /* none of the kicks oscillates: every motor value is monotone from start to end in time (Halo 2 transition functions, OpenCE decays) */
    for (int p = 0; p < RF_PROFILES; p++)
        for (int c = 0; c < RF_CLASSES; c++) {
            const rf_kick_t *k = &(p == RF_H2 ? rf_h2 : rf_ce)[c];
            const rf_motor_t *m[2] = { &k->low, &k->high };
            for (int i = 0; i < 2; i++) {
                const float d = rf_duration(m[i]->duration);
                float prev = rf_motor_value(p, m[i], 0.0f);
                int turns = 0, dir = 0;
                for (int s = 1; s < 200 && d > 0; s++) {
                    const float v = rf_motor_value(p, m[i], d * s / 200.0f);
                    const int dd = v > prev + 1e-6f ? 1 : v < prev - 1e-6f ? -1 : 0;
                    if (dd && dir && dd != dir) turns++;
                    if (dd) dir = dd;
                    prev = v;
                }
                CHECK(turns == 0, "%s %s motor %d changes direction %d times", p == RF_H2 ? "h2" : "ce", names[c], i, turns);
                CHECK(rf_motor_value(p, m[i], d + 0.001f) == 0.0f && rf_motor_value(p, m[i], -0.01f) == 0.0f, "%s motor %d is silent outside its duration", names[c], i);
                CHECK(m[i]->start >= 0.0f && m[i]->start <= 1.0f && m[i]->end >= 0.0f && m[i]->end <= 1.0f, "%s range", names[c]);
            }
        }

    /* Halo 2's numbers, pinned (retail jpt! tags, docs/dce_notes/h2_rumble.md): the rifle (smg_trigger) and the pistol (magnum_trigger) */
    CHECK(near_(rf_h2[RF_RIFLE].low.start, 0.5f) && near_(rf_h2[RF_RIFLE].low.end, 0.2f) && near_(rf_h2[RF_RIFLE].low.duration, 0.034f) && rf_h2[RF_RIFLE].low.curve == RF_CURVE_EARLY, "smg low");
    CHECK(near_(rf_h2[RF_RIFLE].high.start, 0.6f) && rf_h2[RF_RIFLE].high.curve == RF_CURVE_VERY_EARLY, "smg high");
    CHECK(near_(rf_h2[RF_PISTOL].low.start, 0.8f) && near_(rf_h2[RF_PISTOL].high.end, 0.7f) && near_(rf_h2[RF_PISTOL].low.duration, 0.067f), "magnum");
    CHECK(near_(rf_h2[RF_HOG_GUN].low.start, rf_h2[RF_RIFLE].low.start) && near_(rf_h2[RF_HOG_GUN].high.duration, 0.034f), "the hog's chaingun is the smg's trigger");
    CHECK(near_(rf_h2[RF_SHOTGUN].low.start, 1.0f) && near_(rf_h2[RF_SNIPER].low.start, 0.95f) && near_(rf_h2[RF_TANK_GUN].low.duration, 0.1f), "heavy kicks");
    /* OpenCE's pinned: the assault rifle trigger is the high motor only (0.75 for 0.1 s) */
    CHECK(near_(rf_ce[RF_RIFLE].low.start, 0.0f) && near_(rf_ce[RF_RIFLE].high.start, 0.75f) && near_(rf_ce[RF_RIFLE].high.duration, 0.1f), "ce assault rifle");
    CHECK(near_(rf_ce[RF_PISTOL].high.start, 1.0f) && near_(rf_ce[RF_PISTOL].low.duration, 0.4f), "ce pistol");

    /* the Dreamcast mapping: a 34 ms kick lasts the pack's floor; the envelope stretches with it */
    CHECK(near_(rf_duration(0.034f), RF_MIN_SECONDS) && near_(rf_duration(0.5f), 0.5f) && rf_duration(0.0f) == 0.0f, "duration floor");
    {
        const rf_motor_t *m = &rf_h2[RF_RIFLE].low;   /* 0.5 -> 0.2, early */
        CHECK(near_(rf_motor_value(RF_H2, m, 0.0f), 0.5f), "kick starts at its start");
        CHECK(rf_motor_value(RF_H2, m, RF_MIN_SECONDS * 0.99f) < 0.21f, "and ends near its end");
        CHECK(rf_motor_value(RF_H2, m, RF_MIN_SECONDS * 0.25f) < 0.5f && rf_motor_value(RF_H2, m, RF_MIN_SECONDS * 0.25f) > 0.2f, "in between");
    }
    /* subtle: the loudest instant of any kick, both motors summed and scaled, stays at power step 4 of 7 or under; a rifle round at 3 */
    for (int c = 0; c < RF_CLASSES; c++) {
        const float peak = (rf_h2[c].low.start + rf_h2[c].high.start) * RF_SCALE;
        CHECK(rf_power_step(peak) <= 4, "%s peaks at step %u", names[c], rf_power_step(peak));
    }
    CHECK(rf_power_step((rf_h2[RF_RIFLE].low.start + rf_h2[RF_RIFLE].high.start) * RF_SCALE) == 2, "a rifle round is step 2");
    CHECK(rf_power_step(0.0f) == 0 && rf_power_step(0.01f) == 1 && rf_power_step(5.0f) == 7 && rf_power_step(0.5f) == 4, "power steps");

    /* RUMBLE STRENGTH: 100 % is exactly the tuned steps, OFF is silent, 25 / 50 / 75 / 125 / 150 % scale the summed level then step, never past 7, never 0 for a live level above OFF */
    for (int i = 0; i <= 200; i++) {
        const float level = (float)i / 200.0f;
        CHECK(rf_power_step_scaled(level, 100) == rf_power_step(level), "100%% is the tuned level at %d", i);
        CHECK(rf_power_step_scaled(level, 0) == 0 && rf_power_step_scaled(level, -5) == 0, "OFF is silent at %d", i);
        CHECK(rf_power_step_scaled(level, 150) >= rf_power_step_scaled(level, 125) && rf_power_step_scaled(level, 125) >= rf_power_step_scaled(level, 100) &&
              rf_power_step_scaled(level, 100) >= rf_power_step_scaled(level, 75) && rf_power_step_scaled(level, 75) >= rf_power_step_scaled(level, 50) &&
              rf_power_step_scaled(level, 50) >= rf_power_step_scaled(level, 25), "steps never fall as the strength rises at %d", i);
        CHECK(rf_power_step_scaled(level, 150) <= 7 && (level <= 0.0f || rf_power_step_scaled(level, 25) >= 1), "bounds at %d", i);
    }
    CHECK(rf_power_step_scaled(0.30f, 100) == 2 && rf_power_step_scaled(0.30f, 50) == 1 && rf_power_step_scaled(0.30f, 150) == 3 && rf_power_step_scaled(1.0f, 125) == 7, "pinned steps");

    /* vehicle guns */
    CHECK(rf_vehicle_class(1, 0) == RF_HOG_GUN && rf_vehicle_class(0, 0) == RF_TANK_GUN && rf_vehicle_class(4, 0) == RF_GHOST, "vehicle classes");
    CHECK(rf_vehicle_class(5, 0) == RF_BANSHEE && rf_vehicle_class(5, 1) == RF_BANSHEE_FUEL_ROD && rf_vehicle_class(6, 0) == -1 && rf_vehicle_class(3, 0) == -1, "banshee and none");
    if (fails) { printf("rumble_fire_test: %d FAILED\n", fails); return 1; }
    printf("rumble_fire_test: ok\n");
    return 0;
}
