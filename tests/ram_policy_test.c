/* Host test of src/ram_policy.h: the Chief's body on a map with vehicles is never declined for the 256 KB cushion. */
#include <stdio.h>

#include "../src/ram_policy.h"

static int failures, checks;
#define CHECK(cond, ...) do { checks++; if (!(cond)) { failures++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

int main(void) {
    const size_t body = 824u * 1024u, render = 300u * 1024u, cushion = 256u * 1024u;
    /* no vehicles: the cushion stays (the body is cosmetic, a tight map must not fail its whole load at the last line) */
    CHECK(player_body_reserve(0, render, cushion) == render + cushion, "cushion kept without vehicles");
    CHECK(!player_body_fits(0, body + render + cushion - 1, body, render, cushion), "no vehicles: one byte short of the cushion declines");
    CHECK(player_body_fits(0, body + render + cushion, body, render, cushion), "no vehicles: exactly the cushion loads");
    /* vehicles: the render buffers are the only reserve */
    CHECK(player_body_reserve(1, render, cushion) == render, "vehicle map reserve is the render buffers only");
    CHECK(player_body_fits(1, body + render, body, render, cushion), "vehicle map: body + render buffers loads (a30 case: the cushion would have declined it)");
    CHECK(player_body_fits(1, body + render + 1, body, render, cushion), "vehicle map: more than enough loads");
    CHECK(!player_body_fits(1, body + render - 1, body, render, cushion), "vehicle map: below body + render buffers is the only decline");
    /* the cushion never matters on a vehicle map, for any size */
    for (size_t c = 0; c <= 4u << 20; c += 65536u) {
        CHECK(player_body_fits(1, body + render, body, render, c), "vehicle map ignores a %lu KB cushion", (unsigned long)(c / 1024));
        CHECK(player_body_reserve(1, render, c) == render, "reserve %lu", (unsigned long)(c / 1024));
    }
    printf("ram_policy_test: %d checks, %d failures\n", checks, failures);
    return failures != 0;
}
