/* Host test for src/ff_loot.h (the loot table; tests/test_ff_loot.py builds and runs it). */
#include <stdio.h>
#include "ff_loot.h"

static int failures;
#define CHECK(c, ...) do { if (!(c)) { failures++; printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

int main(void) {
    CHECK(FFLT_W_TOTAL == 100, "weights are percents (%d)", FFLT_W_TOTAL);
    CHECK(FFLT_W_TOTAL - FFLT_W_NOTHING == 15, "tester report b8: 15 %% of kills drop");
    CHECK(FFLT_W_GRENADE < FFLT_W_WEAPON && FFLT_W_GRENADE < FFLT_W_AMMO && FFLT_W_GRENADE < FFLT_W_SUPPLY, "grenades are the rarest drop");
    unsigned n[5] = { 0, 0, 0, 0, 0 };
    for (int i = 0; i < 1000; i++) {
        const unsigned k = fflt_roll((float)i / 1000.0f);
        CHECK(k <= FFLT_SUPPLY, "roll %d out of range", i);
        if (k <= FFLT_SUPPLY) n[k]++;
    }
    CHECK(n[FFLT_NOTHING] == 850 && n[FFLT_WEAPON] == 40 && n[FFLT_GRENADE] == 20 && n[FFLT_AMMO] == 50 && n[FFLT_SUPPLY] == 40,
          "even sweep: %u %u %u %u %u", n[0], n[1], n[2], n[3], n[4]);
    CHECK(fflt_roll(0.0f) == FFLT_NOTHING && fflt_roll(0.9999f) == FFLT_SUPPLY, "edges");
    printf(failures ? "FAILED (%d)\n" : "ff_loot_test: ok\n", failures);
    return failures != 0;
}
