/* Host test for src/outpost_pit.h (tests/test_outpost_pit.py builds and runs it). */
#include <stdio.h>
#include "outpost_pit.h"

static int failures;
#define CHECK(c, ...) do { if (!(c)) { failures++; printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

int main(void) {
    const float her_spot[3] = { 9.37f, -74.01f, 55.95f }, pocket_hi[3] = { 12.0f, -73.0f, 56.8f }, pocket_s[3] = { 10.0f, -77.0f, 56.4f };
    const float bank[3] = { 10.0f, -74.0f, 58.2f }, area_edge[3] = { 14.0f, -74.0f, 58.0f }, lane_spawn[3] = { 11.5f, -79.95f, 56.53f }, north[3] = { 12.4f, -68.6f, 58.9f };
    CHECK(opt_in_pocket(3, her_spot), "her spot is in the pocket");
    CHECK(opt_in_pocket(3, pocket_hi) && opt_in_pocket(3, pocket_s), "the pocket's cells are in it");
    CHECK(!opt_in_pocket(2, her_spot) && !opt_in_pocket(0, her_spot) && !opt_in_pocket(4, her_spot), "contract 3 only");
    CHECK(!opt_in_pocket(3, bank), "a body on the bank over the pocket is not in it");
    CHECK(!opt_in_pocket(3, area_edge), "the area's west edge is not in it");
    CHECK(!opt_in_pocket(3, lane_spawn), "the lane spawn is not in it");
    CHECK(!opt_in_pocket(3, north), "the wall's north end is not in it");
    if (failures) return 1;
    printf("outpost_pit_test: ok\n");
    return 0;
}
