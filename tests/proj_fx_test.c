/* Host test for fx_frame_from_forward (src/fx.c): the marker frame a projectile's effect is placed in (level.c proj_att_update). tests/test_proj_fx.py builds and runs it.
 * gcc -std=gnu11 -Wall -Wextra -DDCE_MULTIPLAYER=1 -Isrc -Ithird_party/SH4DER-PVR/third_party/sh4zam/include tests/proj_fx_test.c src/fx.c -lm */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "fx.h"

static int failures;
#define CHECK(c, ...) do { if (!(c)) { failures++; printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

#define NEAR(a, b) (fabsf((a) - (b)) < 1e-5f)

/* r is row-major: local axis j is the column (r[j], r[3 + j], r[6 + j]); world = pos + sum_j q_j * column_j, as level.c att_first_point. */
static void column(const float r[9], int j, float out[3]) {
    out[0] = r[j]; out[1] = r[3 + j]; out[2] = r[6 + j];
}

static float dot(const float a[3], const float b[3]) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }

static void cross(const float a[3], const float b[3], float out[3]) {
    out[0] = a[1] * b[2] - a[2] * b[1];
    out[1] = a[2] * b[0] - a[0] * b[2];
    out[2] = a[0] * b[1] - a[1] * b[0];
}

/* the frame is orthonormal and right-handed (forward x left = up), and its forward column is the flight direction */
static void check_frame(const float fwd[3], const char *what) {
    float r[9], f[3], l[3], u[3], fx3[3];
    float m = sqrtf(dot(fwd, fwd));
    for (int k = 0; k < 3; k++) fx3[k] = fwd[k] / m;
    fx_frame_from_forward(fwd, r);
    column(r, 0, f); column(r, 1, l); column(r, 2, u);
    for (int k = 0; k < 3; k++) CHECK(NEAR(f[k], fx3[k]), "%s: forward column %d is %f, flight %f", what, k, f[k], fx3[k]);
    CHECK(NEAR(dot(f, f), 1.0f) && NEAR(dot(l, l), 1.0f) && NEAR(dot(u, u), 1.0f), "%s: columns not unit", what);
    CHECK(NEAR(dot(f, l), 0.0f) && NEAR(dot(f, u), 0.0f) && NEAR(dot(l, u), 0.0f), "%s: columns not orthogonal", what);
    float fl[3];
    cross(f, l, fl);
    for (int k = 0; k < 3; k++) CHECK(NEAR(fl[k], u[k]), "%s: forward x left is not up (component %d)", what, k);
}

int main(void) {
    /* identity for the X axis, the frame of an ordinary flight */
    float r[9];
    const float x[3] = { 1.0f, 0.0f, 0.0f };
    fx_frame_from_forward(x, r);
    const float id[9] = { 1, 0, 0, 0, 1, 0, 0, 0, 1 };
    for (int k = 0; k < 9; k++) CHECK(NEAR(r[k], id[k]), "+X: element %d is %f", k, r[k]);

    /* zero, and not a number: the identity */
    const float zero[3] = { 0.0f, 0.0f, 0.0f }, nan3[3] = { NAN, 0.0f, 0.0f };
    fx_frame_from_forward(zero, r);
    for (int k = 0; k < 9; k++) CHECK(NEAR(r[k], id[k]), "zero: element %d is %f", k, r[k]);
    fx_frame_from_forward(nan3, r);
    for (int k = 0; k < 9; k++) CHECK(NEAR(r[k], id[k]), "NaN: element %d is %f", k, r[k]);

    /* length does not matter: (2, 0, 0) is the identity too */
    const float x2[3] = { 2.0f, 0.0f, 0.0f };
    fx_frame_from_forward(x2, r);
    for (int k = 0; k < 9; k++) CHECK(NEAR(r[k], id[k]), "2X: element %d is %f", k, r[k]);

    /* straight up: left from X (the rule in fx.h), so left = -Y and up = +X */
    const float up[3] = { 0.0f, 0.0f, 5.0f };
    fx_frame_from_forward(up, r);
    float c[3];
    column(r, 1, c); CHECK(NEAR(c[0], 0.0f) && NEAR(c[1], -1.0f) && NEAR(c[2], 0.0f), "up: left (%f %f %f)", c[0], c[1], c[2]);
    column(r, 2, c); CHECK(NEAR(c[0], 1.0f) && NEAR(c[1], 0.0f) && NEAR(c[2], 0.0f), "up: up (%f %f %f)", c[0], c[1], c[2]);
    check_frame(up, "up");
    const float down[3] = { 0.0f, 0.0f, -0.3f };
    check_frame(down, "down");

    /* flight along -Y: left = +X, up = +Z; a local point (1, 0, 0) is the flight direction in the world */
    const float ny[3] = { 0.0f, -1.0f, 0.0f };
    fx_frame_from_forward(ny, r);
    const float q0[3] = { 1.0f, 0.0f, 0.0f };
    float w[3];
    for (int k = 0; k < 3; k++) w[k] = r[3 * k] * q0[0];
    CHECK(NEAR(w[0], 0.0f) && NEAR(w[1], -1.0f) && NEAR(w[2], 0.0f), "-Y: local x maps to (%f %f %f)", w[0], w[1], w[2]);
    column(r, 1, c); CHECK(NEAR(c[0], 1.0f) && NEAR(c[1], 0.0f) && NEAR(c[2], 0.0f), "-Y: left (%f %f %f)", c[0], c[1], c[2]);
    column(r, 2, c); CHECK(NEAR(c[0], 0.0f) && NEAR(c[1], 0.0f) && NEAR(c[2], 1.0f), "-Y: up (%f %f %f)", c[0], c[1], c[2]);

    /* a sweep of flight directions, including the near-vertical ones on both sides of the switch (|z| 0.9) */
    unsigned seed = 12345u;
    for (int n = 0; n < 2000; n++) {
        float v[3];
        for (int k = 0; k < 3; k++) {
            seed = seed * 1664525u + 1013904223u;
            v[k] = (float)(seed >> 8) / (float)(1u << 24) * 2.0f - 1.0f;
        }
        if (n < 8) { v[0] = v[1] = 0.0f; v[2] = (n & 1) ? 1.0f : -1.0f; }   /* exact vertical */
        if (n >= 8 && n < 16) { v[2] = (n & 1) ? 0.9f : -0.9f; }             /* on the switch */
        if (dot(v, v) < 1e-4f) continue;
        check_frame(v, "sweep");
    }

    printf(failures ? "proj_fx_test: %d failures\n" : "proj_fx_test: ok\n", failures);
    return failures ? 1 : 0;
}
