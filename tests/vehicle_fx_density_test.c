/* tests/vehicle_fx_density_test: src/vehicle_fx_density.c (VEHICLE PARTICLES: the share of OpenCE's particle count the vehicles' effects make). The density follows the percent, never goes
 * below 25 % or above 100 %; a count is rounded half up and never drops to 0 while OpenCE's count is above 0; a smoke period is a division; nothing here is random (the same call gives the same
 * answer, in any order). */
#include <math.h>
#include <stdio.h>
#include "vehicle_fx_density.h"

static int failures;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)

int main(void) {
    CHECK(vehicle_fx_percent() == 100 && vehicle_fx_density() == 1.0f);   /* before any option: OpenCE's counts */
    static const int steps[8] = { 25, 40, 50, 60, 70, 80, 90, 100 };
    for (int i = 0; i < 8; i++) {
        vehicle_fx_set_percent(steps[i]);
        CHECK(vehicle_fx_percent() == steps[i] && fabsf(vehicle_fx_density() - (float)steps[i] / 100.0f) < 1e-6f);
    }
    vehicle_fx_set_percent(10);  CHECK(vehicle_fx_percent() == 25 && vehicle_fx_density() >= 0.25f);   /* clamped */
    vehicle_fx_set_percent(-5);  CHECK(vehicle_fx_percent() == 25);
    vehicle_fx_set_percent(400); CHECK(vehicle_fx_percent() == 100 && vehicle_fx_density() == 1.0f);

    /* counts: the presets' shares of a few typical event counts (8 dust, 3 metal sparks, 14, 1, 255) */
    CHECK(vehicle_fx_count(8, 0.50f) == 4 && vehicle_fx_count(8, 0.70f) == 6 && vehicle_fx_count(8, 0.80f) == 6 && vehicle_fx_count(8, 1.0f) == 8);
    CHECK(vehicle_fx_count(3, 0.25f) == 1 && vehicle_fx_count(3, 0.50f) == 2 && vehicle_fx_count(3, 0.70f) == 2 && vehicle_fx_count(3, 0.80f) == 2);   /* half up: 1.5 -> 2, 2.1 -> 2, 2.4 -> 2 */
    CHECK(vehicle_fx_count(14, 0.70f) == 10 && vehicle_fx_count(255, 0.25f) == 64 && vehicle_fx_count(255, 0.5f) == 128);
    /* never vanishes at the lowest step while OpenCE makes any, never exceeds OpenCE's, and 0 stays 0 */
    for (unsigned base = 1; base <= 255; base++)
        for (int i = 0; i < 8; i++) {
            const unsigned n = vehicle_fx_count(base, (float)steps[i] * 0.01f);
            CHECK(n >= 1 && n <= base);
        }
    CHECK(vehicle_fx_count(0, 0.25f) == 0 && vehicle_fx_count(0, 1.0f) == 0);
    CHECK(vehicle_fx_count(1, 0.25f) == 1 && vehicle_fx_count(1, 0.0f) == 1 && vehicle_fx_count(7, 5.0f) == 7);
    /* monotonic in the density: more share never makes fewer particles */
    for (unsigned base = 1; base <= 255; base++) {
        unsigned last = 0;
        for (int i = 0; i < 8; i++) { const unsigned n = vehicle_fx_count(base, (float)steps[i] * 0.01f); CHECK(n >= last); last = n; }
    }
    /* deterministic: the same inputs give the same answer, in any order and any number of times */
    for (int rep = 0; rep < 3; rep++) CHECK(vehicle_fx_count(37, 0.7f) == vehicle_fx_count(37, 0.7f) && vehicle_fx_count(37, 0.7f) == 26);

    /* the smoke's spacing: a puff every 0.25 s at 100 %, four times as rare at 25 % */
    CHECK(fabsf(vehicle_fx_period(0.25f, 1.0f) - 0.25f) < 1e-6f && fabsf(vehicle_fx_period(0.25f, 0.5f) - 0.5f) < 1e-6f && fabsf(vehicle_fx_period(0.25f, 0.25f) - 1.0f) < 1e-6f);
    CHECK(vehicle_fx_period(0.25f, 0.0f) > 1.0f);   /* a zero density does not divide by zero */
    float acc = 0.0f;
    int puffs = 0;
    for (int tick = 0; tick < 30 * 8; tick++) {   /* 8 s at 30 Hz with the level's own timer rule */
        acc += 1.0f / 30.0f;
        if (acc >= vehicle_fx_period(0.25f, 0.25f)) { acc = 0.0f; puffs++; }
    }
    CHECK(puffs >= 7 && puffs <= 8);   /* about 8 puffs in 8 s at 25 %, against 32 at 100 %: never none */

    if (failures) { printf("vehicle_fx_density_test: %d failures\n", failures); return 1; }
    printf("vehicle_fx_density_test: ok\n");
    return 0;
}
