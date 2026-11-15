/* Host test for src/swarm_move.h (the crowd swarm step, level.c swarm_walk): an analytic world of a floor at z 0, a wall at x 2 (a face toward -x, full height), a 0.2 wu lip at
 * y 3..4 (top at z 0.2), a drop to z -2 for x < -3 and a 60 deg ramp for y < -3. Prints PASS / FAIL rows, exit 1 on a fail. */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "swarm_move.h"

static int fails, rays;
static void check(int ok, const char *what) { printf("%s %s\n", ok ? "PASS" : "FAIL", what); if (!ok) fails++; }

static float floor_z(float x, float y) {
    if (x < -3.0f) return -2.0f;
    if (y >= 3.0f && y <= 4.0f) return 0.2f;
    if (y < -3.0f) return (-3.0f - y) * 1.7320508f;   /* 60 deg up toward -y */
    return 0.0f;
}
/* the floor (a vertical ray only), the wall x = 2 (a horizontal ray only) */
static int ray(void *ctx, const float a[3], const float b[3], float *f, float n[3]) {
    (void)ctx; rays++;
    if (a[0] == b[0] && a[1] == b[1]) {
        const float z = floor_z(a[0], a[1]);
        if (a[2] < z || b[2] > z) return 0;
        *f = (a[2] - z) / (a[2] - b[2]);
        n[0] = 0; n[1] = 0; n[2] = 1;
        if (a[1] < -3.0f && a[0] >= -3.0f) { n[1] = 0.8660254f; n[2] = 0.5f - 0.01f; }   /* the ramp's normal, a hair under SWARM_FLOOR_K */
        return 1;
    }
    if (a[0] < 2.0f && b[0] >= 2.0f) { *f = (2.0f - a[0]) / (b[0] - a[0]); n[0] = -1; n[1] = 0; n[2] = 0; return 1; }
    return 0;
}

int main(void) {
    const float r = 0.2f;
    float p[3] = { 0, 0, 0 };
    check(swarm_step(p, (const float[3]){ 0.1f, 0.0f, 0.0f }, r, ray, NULL) == 0 && fabsf(p[0] - 0.1f) < 1e-5f && fabsf(p[2]) < 1e-5f, "open floor: walks the whole step, z on the floor");
    rays = 0;
    p[0] = 1.7f; p[1] = 0.0f; p[2] = 0.0f;
    int b = swarm_step(p, (const float[3]){ 0.2f, 0.0f, 0.0f }, r, ray, NULL);
    check(b == 1 && fabsf(p[0] - 1.8f) < 1e-4f, "head on at the wall: stops a radius short (x 1.8)");
    check(rays <= 3, "a blocked head-on step costs at most 3 rays");
    p[0] = 1.75f; p[1] = 0.0f; p[2] = 0.0f;
    for (int k = 0; k < 6; k++) b = swarm_step(p, (const float[3]){ 0.1f, 0.1f, 0.0f }, r, ray, NULL);
    check(b == 1 && p[0] >= 1.8f - 1e-4f && p[0] <= 1.8f + r * (1.0f - 0.70710678f) + 1e-4f && p[1] > 0.5f,
          "into the wall at 45 deg, 6 steps: slides along it, never nearer than radius x cos 45 (0.14 wu)");
    p[0] = 0.0f; p[1] = 2.95f; p[2] = 0.0f;
    b = swarm_step(p, (const float[3]){ 0.0f, 0.1f, 0.0f }, r, ray, NULL);
    check(b == 0 && fabsf(p[2] - 0.2f) < 1e-4f, "a 0.2 wu lip under the walk ray: stepped up onto it");
    p[0] = -2.95f; p[1] = 0.0f; p[2] = 0.0f;
    float q[3]; memcpy(q, p, 12);
    check(swarm_step(p, (const float[3]){ -0.1f, 0.0f, 0.0f }, r, ray, NULL) == -1 && !memcmp(p, q, 12), "a 2 wu drop: -1, pos unchanged (the mover takes the fall)");
    p[0] = 0.0f; p[1] = -2.95f; p[2] = 0.0f; memcpy(q, p, 12);
    check(swarm_step(p, (const float[3]){ 0.0f, -0.1f, 0.0f }, r, ray, NULL) == -1 && !memcmp(p, q, 12), "a floor steeper than SWARM_FLOOR_K: -1, pos unchanged");
    p[0] = 0.0f; p[1] = 0.0f; p[2] = 0.0f;
    check(swarm_step(p, (const float[3]){ NAN, 0.0f, 0.0f }, r, ray, NULL) == 0 && p[0] == 0.0f, "a NaN step: no move");
    check(swarm_step(p, (const float[3]){ 0.0f, 0.0f, 0.0f }, r, ray, NULL) == 0 && p[0] == 0.0f, "a zero step: no move");
    printf("%d fails\n", fails);
    return fails ? 1 : 0;
}
