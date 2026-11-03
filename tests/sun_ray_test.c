/* A sun ray from the a30 start on the baked BSP hits the sky box, and the sky box reads as sky (F-SUN-OCCLUSION; argv[1] a30_a.dcc). test_sun_glow.py. */
#include <malloc.h>
static void *memalign(size_t a, size_t n) { (void)a; return malloc(n); }
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include "../src/collision.c"
#include "sun_glow.h"

int main(int argc, char **argv) {
    if (argc < 2 || coll_load(argv[1]))
        return 1;
    const float eye[3] = { 31.6f, -103.4f, 59.3f };
    for (int sky = 0; sky < 2; sky++) {
        float d[3], to[3];
        if (!sun_glow_direction(1, sky, d))
            return 2;
        for (int k = 0; k < 3; k++)
            to[k] = eye[k] + d[k] * SUN_OCC_RAY_LEN;
        coll_trace_t t;
        if (!coll_trace_vision(eye, to, &t) || !sun_ray_hit_is_sky(t.material, t.normal))
            return 3;
    }
    /* the ground under the start is a surface */
    const float down[3] = { eye[0], eye[1], eye[2] - 50.0f };
    coll_trace_t t;
    if (!coll_trace_vision(eye, down, &t) || sun_ray_hit_is_sky(t.material, t.normal))
        return 4;
    puts("sun_ray_test: ok");
    return 0;
}
