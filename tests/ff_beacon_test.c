/* Host test for src/ff_beacon.h (FIREFIGHT's loot beacons; tests/test_ff_beacon.py builds and runs it). */
#include <stdio.h>
#include "ff_beacon.h"

static int failures;
#define CHECK(c, ...) do { if (!(c)) { failures++; printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

int main(void) {
    /* five classes, five different colours, all opaque */
    const unsigned kinds[5] = { GP_PICKUP_HEALTH, GP_PICKUP_SHIELD, GP_PICKUP_GRENADE, GP_PICKUP_WEAPON, GP_PICKUP_AMMO };
    for (int i = 0; i < 5; i++) {
        CHECK((ffl_rgb(kinds[i]) >> 24) == 0xffu, "opaque (%d)", i);
        for (int j = i + 1; j < 5; j++) CHECK(ffl_rgb(kinds[i]) != ffl_rgb(kinds[j]), "kinds %d and %d share a colour", i, j);
    }
    /* the whole range of a family: every grenade type and weapon kind and ammo kind gets its family's colour */
    for (unsigned t = 0; t < GP_GRENADE_TYPES; t++) CHECK(ffl_rgb(GP_PICKUP_GRENADE + t) == ffl_rgb(GP_PICKUP_GRENADE), "grenade type %u", t);
    for (unsigned k = 0; k < GP_WEAPON_KINDS; k++) {
        CHECK(ffl_rgb(GP_PICKUP_WEAPON + k) == ffl_rgb(GP_PICKUP_WEAPON), "weapon kind %u", k);
        CHECK(ffl_rgb(GP_PICKUP_AMMO + k) == ffl_rgb(GP_PICKUP_AMMO), "ammo kind %u", k);
    }
    CHECK(ffl_rgb(GP_PICKUP_KINDS + 5) == ffl_rgb(GP_PICKUP_AMMO), "an unknown kind falls back to the ammo colour");
    /* the scale keeps alpha and clamps */
    CHECK(ffl_scale(0xffffffffu, 0.5f) == 0xff7f7f7fu && ffl_scale(0xff102030u, 2.0f) == 0xff102030u && ffl_scale(0xff102030u, -1.0f) == 0xff000000u, "scale");
    /* sane numbers: a shaft taller than the pickup is wide, a bounded count, a vertex use well under the 30000 list: 12 beacons x 3 quads x 4 vertices = 144 */
    CHECK(FFL_SHAFT_HEIGHT > 1.0f && FFL_SHAFT_WIDTH < 0.2f && FFL_MAX * 3 * 4 < 300 && FFL_VERTS > 12 && FFL_REACH > 20.0f, "numbers");
    CHECK(FFL_MAX <= GP_MAX_PICKUPS, "no more beacons than pickups");
    /* the floor glow (her boot feedback 2026-10-25): one flat quad, 4 vertices, a bounded count; the shaft is exactly as before (every pickup, until it is taken: no clock) */
    CHECK(FFL_FLOOR_MAX * 4 <= 128 && FFL_FLOOR_HALF > 0.2f && FFL_FLOOR_HALF < 1.0f && FFL_FLOOR_LIFT > 0.0f && FFL_FLOOR_LIFT < 0.1f && FFL_FLOOR_LEVEL > 0.0f && FFL_FLOOR_LEVEL <= 1.0f, "floor glow numbers");
    CHECK(FFL_MAX == 12 && FFL_GLOW_SIZE > 0.0f, "the shaft's own numbers are as before");
    /* the worst case of the beacons: 12 shafts of 3 streaks (4 vertices each) and 32 floor glows of 4 */
    CHECK(FFL_MAX * 3 * 4 + FFL_FLOOR_MAX * 4 == 272, "worst case %d vertices", FFL_MAX * 3 * 4 + FFL_FLOOR_MAX * 4);
    printf(failures ? "FAILED (%d)\n" : "ff_beacon_test: ok\n", failures);
    return failures != 0;
}
