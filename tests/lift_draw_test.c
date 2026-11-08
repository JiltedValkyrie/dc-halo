/* Lift draw rule (level.c device_posed_bounds + draw_models moved_away): a posed machine is found by where its boxes are now, not by its rest pose.
 * tests/test_lift_draw.py extracts the helper as it is. */
#include <math.h>
#include <stdio.h>
#include <sh4zam/shz_sh4zam.h>   /* the block is level.c code: SH4ZAM math */
#include "devices.h"

typedef struct { int device; } placement_t;
static devices_t devices;

#include "lift_draw_block.h"

int main(void) {
    devices.count = 3;
    devices.boxes[0] = (device_box_t){ .id = 2, .model = (const coll_model_t *)&devices };
    devices.boxes[1] = (device_box_t){ .id = 2, .model = (const coll_model_t *)&devices };
    devices.boxes[2] = (device_box_t){ .id = 5, .model = (const coll_model_t *)&devices };
    for (int k = 0; k < 3; k++) { devices.boxes[0].world_lo[k] = 0.0f; devices.boxes[0].world_hi[k] = 2.0f; }
    for (int k = 0; k < 3; k++) { devices.boxes[1].world_lo[k] = 0.0f; devices.boxes[1].world_hi[k] = 2.0f; }
    devices.boxes[1].world_lo[2] = -40.0f; devices.boxes[1].world_hi[2] = -38.0f;   /* the platform, 40 wu down the shaft */
    for (int k = 0; k < 3; k++) { devices.boxes[2].world_lo[k] = 100.0f; devices.boxes[2].world_hi[k] = 101.0f; }
    placement_t pl = { .device = 2 };
    float c[3], r = 0.0f;
    if (!device_posed_bounds(&pl, c, &r)) { puts("lift_draw: no bounds"); return 1; }
    if (fabsf(c[2] + 19.0f) > 0.01f || r < 20.0f) { printf("lift_draw: centre z %f radius %f\n", c[2], r); return 1; }
    placement_t none = { .device = 9 };
    if (device_posed_bounds(&none, c, &r)) { puts("lift_draw: phantom bounds"); return 1; }
    puts("lift_draw: ok");
    return 0;
}
