/* PINATA glow colour (src/pinata_glow.h): hue endpoints, the blend between them, wrap, slot phase. */
#include <stdio.h>
#include <stdint.h>
#include "pinata_glow.h"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } } while (0)

static int near(uint32_t rgb, uint32_t want, int tol) {
    for (int s = 0; s < 24; s += 8) {
        const int d = (int)((rgb >> s) & 255u) - (int)((want >> s) & 255u);
        if (d > tol || d < -tol) return 0;
    }
    return 1;
}

int main(void) {
    /* every hue is hit exactly on its step */
    for (uint32_t h = 0; h < PINATA_HUES; h++) {
        const uint32_t want = (uint32_t)pinata_hue[h][0] << 16 | (uint32_t)pinata_hue[h][1] << 8 | pinata_hue[h][2];
        CHECK(pinata_rgb(h * PINATA_STEP_TICKS, 0) == want);
    }
    CHECK(pinata_rgb(0, 0) == 0xff4a4a);
    CHECK(pinata_rgb(PINATA_CYCLE_TICKS, 0) == pinata_rgb(0, 0));              /* 1.6 s wraps */
    CHECK(pinata_rgb(PINATA_CYCLE_TICKS * 7u + 5u, 0) == pinata_rgb(5, 0));
    /* halfway between red and orange is between them */
    CHECK(near(pinata_rgb(3, 0), 0xff6f41, 2));
    /* the last hue blends back to the first */
    CHECK(near(pinata_rgb(7 * PINATA_STEP_TICKS + 3, 0), 0xff4e87, 2));
    /* slot phase: slot 1 is one step ahead, slot 8 (48 ticks of phase) is slot 0 again */
    CHECK(pinata_rgb(0, 1) == pinata_rgb(PINATA_SLOT_PHASE, 0));
    CHECK(pinata_rgb(0, 1) == 0xff9438);
    CHECK(pinata_rgb(10, 8) == pinata_rgb(10, 0));
    /* two slots are not the same colour */
    CHECK(pinata_rgb(0, 0) != pinata_rgb(0, 1));
    if (fails) return 1;
    printf("pinata_glow: ok\n");
    return 0;
}
