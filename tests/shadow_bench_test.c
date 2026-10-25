/* The shadow bench's cost model (D:/tmp/patches/69_shadow_bench_plan.md): the floor area of one ITALIAN blob and one FAIRY cone from the production
 * shadow_quad / shadow_foot_quad, for the a10 bipeds' measured sizes (blob rho 0.146 wu, foot radius 0.061 wu), light overhead and at 45 degrees. */
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include "shadow.h"

static float quad_area(const float q[4][3]) {   /* TL TR BL BR: two triangles TL-TR-BL, TR-BR-BL */
    float a = 0.0f;
    const int tri[2][3] = { { 0, 1, 2 }, { 1, 3, 2 } };
    for (int t = 0; t < 2; t++) {
        const float *p0 = q[tri[t][0]], *p1 = q[tri[t][1]], *p2 = q[tri[t][2]];
        const float ux = p1[0] - p0[0], uy = p1[1] - p0[1], vx = p2[0] - p0[0], vy = p2[1] - p0[1];
        a += 0.5f * fabsf(ux * vy - uy * vx);
    }
    return a;
}

int main(void) {
    const float floor_pt[3] = { 0, 0, 0 }, up[3] = { 0, 0, 1 }, hint[3] = { 1, 0, 0 };
    /* the blob: a round caster 0.32 wu above the floor, straight down */
    shadow_caster_t c = { 0 };
    const float rho = 0.146f;
    c.centre[2] = 0.32f; c.axis_x[0] = rho; c.axis_y[1] = rho; c.dir[2] = -1.0f; c.radius = 0.4f;
    float q[4][3];
    const float fraction = 0.32f / (SHADOW_REACH * c.radius);
    assert(shadow_quad(&c, floor_pt, up, fraction, q) > 0.0f);
    const float blob = quad_area(q);
    printf("blob %.4f wu2 (side %.3f)\n", blob, 2 * rho);
    assert(fabsf(blob - 4 * rho * rho) < 1e-4f);
    /* the cone: overhead (shortest, 3 radii) and at 45 degrees (slope 1: 6 radii), the 2 x radius width */
    shadow_foot_t f = { { 0, 0, 0.01f }, { 0, 0, -1 }, 0.061f };
    assert(shadow_foot_quad(&f, hint, floor_pt, up, q) > 0.0f);
    const float over = quad_area(q);
    f.away[0] = 0.7071f; f.away[2] = -0.7071f;
    assert(shadow_foot_quad(&f, hint, floor_pt, up, q) > 0.0f);
    const float slant = quad_area(q);
    f.away[0] = 1.0f; f.away[2] = -0.2f;   /* low light: capped at SHADOW_FOOT_MAX_SLOPE, 9 radii */
    assert(shadow_foot_quad(&f, hint, floor_pt, up, q) > 0.0f);
    const float low = quad_area(q);
    printf("cone %.4f / %.4f / %.4f wu2 (overhead / 45 deg / low)\n", over, slant, low);
    const float r = 0.061f;
    assert(fabsf(over - 2 * r * SHADOW_FOOT_MIN_LEN * r) < 1e-4f);
    assert(fabsf(slant - 2 * r * (SHADOW_FOOT_MIN_LEN + SHADOW_FOOT_GAIN) * r) < 1e-4f);
    assert(fabsf(low - 2 * r * (SHADOW_FOOT_MIN_LEN + SHADOW_FOOT_GAIN * SHADOW_FOOT_MAX_SLOPE) * r) < 1e-4f);
    puts("shadow_bench_test: ok");
    return 0;
}
