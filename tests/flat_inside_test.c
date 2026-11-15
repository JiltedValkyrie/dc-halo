/* F-FLAT-INSIDE (her perf order 2026-11-15): an UNSKINNED model is node 0's matrix alone, so one sphere about the model origin with the radius of its farthest vertex holds
 * every vertex (level.c pose_cull_setup, load_model m->radius). When mb_nodes_classify calls that sphere wholly inside the view, part_vertices skips the per vertex outcode: every
 * vertex must then have outcode 0 in the real outcode_k, the guard band bit included.
 * Pose modes as model_bounds_test.c: rigid at scales 0.4..2.5, a negative scale (mirrored), a contraction (rows 0.7..1.0), a huge scale, a tiny scale, a slightly stretched / off
 * orthonormal view (camera shake). Vertices fill the ball (random directions and radii, a quarter exactly at the radius); jig_pad growth is checked as the larger radius.
 * Usage: flat_inside_test [shrink]  shrink scales the sphere radius (a mutation: below 1 the test must find a vertex with an outcode, and it exits 0 only if it does). */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "level_outcode.h"
#include "model_bounds.h"

static uint32_t rng_state = 987654321u;
static float frand(void) {
    rng_state = rng_state * 1664525u + 1013904223u;
    return (float)(rng_state >> 8) * (1.0f / 16777216.0f);
}
static float frange(float lo, float hi) { return lo + (hi - lo) * frand(); }

static void random_rotation(float r[9]) {
    float q[4], n2 = 0;
    do { n2 = 0; for (int k = 0; k < 4; k++) { q[k] = frange(-1, 1); n2 += q[k] * q[k]; } } while (n2 < 0.1f || n2 > 1.0f);
    const float s = 1.0f / sqrtf(n2), x = q[0] * s, y = q[1] * s, z = q[2] * s, w = q[3] * s;
    r[0] = 1 - 2 * (y * y + z * z); r[1] = 2 * (x * y - w * z);     r[2] = 2 * (x * z + w * y);
    r[3] = 2 * (x * y + w * z);     r[4] = 1 - 2 * (x * x + z * z); r[5] = 2 * (y * z - w * x);
    r[6] = 2 * (x * z - w * y);     r[7] = 2 * (y * z + w * x);     r[8] = 1 - 2 * (x * x + y * y);
}

int main(int argc, char **argv) {
    const float shrink = argc > 1 ? (float)atof(argv[1]) : 1.0f;
    const int mutate = shrink < 1.0f;
    long trials = 0, inside_trials = 0, vertices = 0, bad = 0;
    for (int t = 0; t < 40000; t++) {
        const int mode = t % 6;
        float scale = frange(0.4f, 2.5f);
        if (mode == 1) scale = -frange(0.4f, 2.5f);
        if (mode == 3) scale = frange(5.0f, 60.0f);
        if (mode == 5) scale = frange(0.001f, 0.2f);
        float far_lo = 30.0f, far_hi = 200.0f, spread = 40.0f;
        if (mode == 3) { far_lo = 1000.0f; far_hi = 4000.0f; spread = 400.0f; }
        float rot[9];
        random_rotation(rot);
        shz_vec4_t rows[1][3];
        for (int a = 0; a < 3; a++) {
            float row_scale = 1.0f, m[3] = { rot[a * 3], rot[a * 3 + 1], rot[a * 3 + 2] };
            if (mode == 2) row_scale = frange(0.7f, 1.0f);
            if (mode == 4) { row_scale = frange(1.0f, 1.0008f); for (int k = 0; k < 3; k++) m[k] += frange(-5e-4f, 5e-4f); }
            const float trans = a == 2 ? frange(-5.0f, spread * 1.5f) : frange(-spread, spread);
            rows[0][a] = shz_vec4_init(scale * row_scale * m[0], scale * row_scale * m[1], scale * row_scale * m[2], trans);
        }
        const float kx = frange(0.4f, 2.0f), ky = frange(0.3f, 1.5f), nz = frange(0.05f, 0.5f), fz = frange(far_lo, far_hi);
        const float gkx = GUARD * kx, gky = GUARD * ky;
        const mb_frustum_t fr = mb_frustum(kx, ky, nz, fz);
        /* a model: the farthest vertex defines m->radius; a pad (jig_pad) widens the sphere and the vertices may then move by up to that pad */
        const float R = frange(0.05f, 3.0f), pad = (t & 3) == 0 ? frange(0.0f, 0.5f) : 0.0f;
        const float centre[3] = { 0.0f, 0.0f, 0.0f }, radius = (R + pad) * shrink;
        uint8_t out1;
        const int inside = mb_nodes_classify(&fr, centre, &radius, 1, 1, scale, (const shz_vec4_t (*)[3])rows, &out1, 1);
        trials++;
        if (!inside) continue;
        inside_trials++;
        for (int i = 0; i < 64; i++) {
            float d[3];
            float len;
            do { d[0] = frange(-1, 1); d[1] = frange(-1, 1); d[2] = frange(-1, 1); len = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]); } while (len < 0.05f || len > 1.0f);
            const float r = (i & 3) == 0 ? R + pad : frange(0.0f, R + pad);   /* a quarter on the sphere itself */
            const float v[3] = { d[0] / len * r, d[1] / len * r, d[2] / len * r };
            const shz_vec3_t p = shz_vec3_init(rows[0][0].x * v[0] + rows[0][0].y * v[1] + rows[0][0].z * v[2] + rows[0][0].w,
                                               rows[0][1].x * v[0] + rows[0][1].y * v[1] + rows[0][1].z * v[2] + rows[0][1].w,
                                               rows[0][2].x * v[0] + rows[0][2].y * v[1] + rows[0][2].z * v[2] + rows[0][2].w);
            vertices++;
            if (outcode_k(p.x, p.y, p.z, kx, ky, gkx, gky, nz, fz) & (OUT_PLANES | OUT_GUARD)) bad++;
        }
    }
    printf("trials %ld inside %ld vertices %ld outcode_bad %ld\n", trials, inside_trials, vertices, bad);
    if (mutate) { if (!bad) { printf("FAIL: the mutant found nothing\n"); return 1; } return 0; }
    if (bad) return 1;
    if (inside_trials < 2000 || vertices < 100000) { printf("FAIL: vacuous run\n"); return 1; }
    return 0;
}
