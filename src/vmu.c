#include <kos.h>
#include <string.h>
#include "vmu.h"
#include "vmu_icon.h"

static void draw_all(const void *bitmap) {
    maple_device_t *dev;
    for (int i = 0; (dev = maple_enum_type(i, MAPLE_FUNC_LCD)) != NULL; ++i)
        vmu_draw_lcd_rotated(dev, bitmap);   /* byte 0 = top-left; needs 4-byte alignment */
}

void vmu_icon_show(void) {
    draw_all(vmu_icon_halo);
}

void vmu_icon_clear(void) {
    static uint8_t blank[192] __attribute__((aligned(4)));
    draw_all(blank);
}
