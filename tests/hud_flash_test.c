/* Exact flash boundaries from OpenCE interface/hud_draw.c:get_flash_color.
 * Link the real hud_layout.c; no game assets needed for this scalar contract. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "hud_layout.h"

static int failures, checks;
#define CHECK(x) do { ++checks; if (!(x)) { ++failures; printf("FAIL %d: %s\n", __LINE__, #x); } } while (0)

int main(void) {
    hud_color_t c;
    memset(&c, 0, sizeof c);
    c.color = 0xff000000u;
    c.flash_color = 0xffffffffu;
    c.flash_period = c.flash_length = 1.0f;
    c.number_of_flashes = 1;
    for (unsigned reverse = 0; reverse < 2; reverse++) {
        c.flash_flags = (uint16_t)reverse;
        const uint32_t start = reverse ? c.flash_color : c.color;
        const uint32_t peak = reverse ? c.color : c.flash_color;
        CHECK(hud_flash_color(&c, 100, 100) == start);
        CHECK(hud_flash_color(&c, 100, 115) == peak);
        CHECK(hud_flash_color(&c, 100, 130) == start);
        CHECK(hud_flash_color(&c, 100, 160) == start);
        CHECK(hud_flash_color(&c, 0, 100) == peak);
        /* Every color component, including alpha, starts at the exact tag
         * value. Non-extreme values expose NaN-to-pixel corruption too. */
        c.color = 0x2e4080c0u; c.flash_color = 0xdb123456u;
        CHECK(hud_flash_color(&c, 100, 100) == (reverse ? c.flash_color : c.color));
        CHECK(hud_flash_color(&c, 100, 130) == (reverse ? c.flash_color : c.color));
        c.color = 0xff000000u; c.flash_color = 0xffffffffu;
        c.flash_period = 2.0f; c.flash_delay = 1.0f;
        CHECK(hud_flash_color(&c, 100, 145) == start);
        c.flash_period = 1.0f; c.flash_delay = 0.0f;
        c.number_of_flashes = 0;
        CHECK(hud_flash_color(&c, 100, 100) == c.color);
        c.number_of_flashes = 1;
    }
    printf("hud_flash: %d failures, %d exact boundary checks\n", failures, checks);
    return failures ? 1 : 0;
}
