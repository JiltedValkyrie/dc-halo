/* Host check of the plain-C path. Not part of the Dreamcast link.
 * The grid compares the fast path to the old per-vertex smoothstep. */
#include <math.h>
#include <stdio.h>
#include "../include/sh4dow_dc.h"

static int near(float a, float b, float tol) {
    float d = a - b;
    if (d < 0.0f) d = -d;
    return d <= tol;
}

static int fail(const char *msg) {
    fprintf(stderr, "FAIL %s\n", msg);
    return 1;
}

static float smooth01(float t) {
    if (t <= 0.0f) return 0.0f;
    if (t >= 1.0f) return 1.0f;
    return t * t * (3.0f - 2.0f * t);
}

static float old_smooth(float x, float edge0, float edge1) {
    float t;
    if (edge0 == edge1) return x < edge0 ? 0.0f : 1.0f;
    t = (x - edge0) / (edge1 - edge0);
    return smooth01(t);
}

/* The shade as it was before the reciprocal / early-out path. */
static float old_strength(const sh4dow_frame_t *frame, float vt, float vu, float vw, unsigned own) {
    float dark = 0.0f;
    int j;
    for (j = 0; j < frame->count; j++) {
        const sh4dow_column_t *col = &frame->column[j];
        float t = vt - col->lt - col->from;
        float du, dw, perp2, core, along, fade, s;
        if (t <= 0.0f || t >= frame->length) continue;
        if (col->bone != SH4DOW_BONE_NONE && own == col->bone) continue;
        du = vu - col->lu;
        dw = vw - col->lw;
        perp2 = du * du + dw * dw;
        if (perp2 >= col->outer2) continue;
        core = 1.0f - old_smooth(sqrtf(perp2), col->inner, col->outer);
        along = 1.0f - old_smooth(t, frame->hold * frame->length, frame->length);
        fade = t * col->top;
        if (fade < 0.0f) fade = 0.0f;
        if (fade > 1.0f) fade = 1.0f;
        s = core * fade * along;
        if (s > dark) dark = s;
    }
    return dark;
}

static int grid(const sh4dow_frame_t *frame) {
    float y, z;
    for (z = -0.2f; z <= SH4DOW_LENGTH + 0.2f; z += 0.15f) {
        for (y = 0.0f; y <= SH4DOW_OUTER + 0.15f; y += 0.05f) {
            float xyz[3], rgb[3], vt, vu, vw, got, expect;
            uint8_t bone = 1;
            xyz[0] = y; xyz[1] = 0.0f; xyz[2] = -z;
            rgb[0] = rgb[1] = rgb[2] = 1.0f;
            sh4dow_shade(frame, xyz, sizeof xyz, &bone, 1, rgb, sizeof rgb, 1);
            vt = xyz[0] * frame->dir[0] + xyz[1] * frame->dir[1] + xyz[2] * frame->dir[2];
            vu = xyz[0] * frame->u[0] + xyz[1] * frame->u[1] + xyz[2] * frame->u[2];
            vw = xyz[0] * frame->w[0] + xyz[1] * frame->w[1] + xyz[2] * frame->w[2];
            expect = 1.0f - frame->dark * old_strength(frame, vt, vu, vw, bone);
            got = rgb[0];
            if (!near(got, expect, 0.0002f)) {
                fprintf(stderr, "FAIL grid y %.3f z %.3f got %.6f expect %.6f\n", y, z, got, expect);
                return 1;
            }
        }
    }
    return 0;
}

/* Sorted columns and the early stop must give what the plain max over every column gives: 14 random limbs (a head and a neck among them),
 * a tilted light, and a cloud of random vertices with random first bones. */
static unsigned lcg_state = 12345u;
static float rnd(void) { lcg_state = lcg_state * 1664525u + 1013904223u; return (float)(lcg_state >> 8) * (1.0f / 16777216.0f); }

static int sorted_random(void) {
    sh4dow_frame_t frame;
    sh4dow_limb_t limb[14];
    float dir[3] = { 0.3f, -0.2f, -1.0f };
    int trial, i;
    for (trial = 0; trial < 50; trial++) {
        for (i = 0; i < 14; i++) {
            limb[i].position[0] = (rnd() - 0.5f) * 0.6f;
            limb[i].position[1] = (rnd() - 0.5f) * 0.6f;
            limb[i].position[2] = rnd() * 0.7f;
            limb[i].radius = 0.02f + rnd() * 0.08f;
            limb[i].bone = (uint8_t)i;
            limb[i].flags = i == 0 ? SH4DOW_LIMB_HEAD : i == 1 ? SH4DOW_LIMB_NECK : 0;
        }
        if (sh4dow_prepare(&frame, NULL, limb, 14, dir) != 14) return fail("random prepare");
        for (i = 1; i < frame.count; i++)
            if (frame.column[i - 1].t0 > frame.column[i].t0) return fail("columns not sorted by start");
        for (i = 0; i < 200; i++) {
            float xyz[3], rgb[3], vt, vu, vw, expect;
            uint8_t bone = (uint8_t)(rnd() * 16.0f);
            xyz[0] = (rnd() - 0.5f) * 0.7f; xyz[1] = (rnd() - 0.5f) * 0.7f; xyz[2] = rnd() * 0.8f;
            rgb[0] = rgb[1] = rgb[2] = 1.0f;
            sh4dow_shade(&frame, xyz, sizeof xyz, &bone, 1, rgb, sizeof rgb, 1);
            vt = xyz[0] * frame.dir[0] + xyz[1] * frame.dir[1] + xyz[2] * frame.dir[2];
            vu = xyz[0] * frame.u[0] + xyz[1] * frame.u[1] + xyz[2] * frame.u[2];
            vw = xyz[0] * frame.w[0] + xyz[1] * frame.w[1] + xyz[2] * frame.w[2];
            expect = 1.0f - frame.dark * old_strength(&frame, vt, vu, vw, bone);
            if (!near(rgb[0], expect, 0.0002f)) {
                fprintf(stderr, "FAIL random trial %d vertex %d got %.6f expect %.6f\n", trial, i, rgb[0], expect);
                return 1;
            }
        }
    }
    return 0;
}

int main(void) {
    sh4dow_frame_t frame;
    sh4dow_limb_t limb[2];
    sh4dow_params_t bad;
    float down[3] = { 0.0f, 0.0f, -1.0f };
    float xyz[3];
    float rgb[3];
    uint8_t bone;
    int n;

    limb[0].position[0] = limb[0].position[1] = limb[0].position[2] = 0.0f;
    limb[0].radius = 1.0f;
    limb[0].bone = 3;
    limb[0].flags = 0;
    if (sh4dow_prepare(NULL, NULL, limb, 1, down) != 0) return fail("null frame");
    n = sh4dow_prepare(&frame, NULL, limb, 1, down);
    if (n != 1) return fail("prepare");

    xyz[0] = 0.0f; xyz[1] = 0.0f; xyz[2] = -1.0f;
    rgb[0] = rgb[1] = rgb[2] = 1.0f;
    bone = 1;
    sh4dow_shade(&frame, xyz, sizeof xyz, &bone, 1, rgb, sizeof rgb, 1);
    if (!near(rgb[0], 1.0f - SH4DOW_DARK, 0.0001f)) return fail("core dark");

    xyz[0] = 1.30f; /* mid feather: inner 1.25, outer 1.35 */
    rgb[0] = rgb[1] = rgb[2] = 1.0f;
    sh4dow_shade(&frame, xyz, sizeof xyz, &bone, 1, rgb, sizeof rgb, 1);
    if (!near(rgb[0], 1.0f - SH4DOW_DARK * 0.5f, 0.0002f)) return fail("feather");

    xyz[0] = 0.0f; xyz[2] = -1.62f; /* mid end-fade: hold 1.44, length 1.8 */
    rgb[0] = rgb[1] = rgb[2] = 1.0f;
    sh4dow_shade(&frame, xyz, sizeof xyz, &bone, 1, rgb, sizeof rgb, 1);
    if (!near(rgb[0], 1.0f - SH4DOW_DARK * 0.5f, 0.0002f)) return fail("end fade");

    xyz[2] = 1.0f;
    rgb[0] = rgb[1] = rgb[2] = 1.0f;
    sh4dow_shade(&frame, xyz, sizeof xyz, &bone, 1, rgb, sizeof rgb, 1);
    if (!near(rgb[0], 1.0f, 0.0001f)) return fail("lit side");

    xyz[2] = -1.0f;
    rgb[0] = rgb[1] = rgb[2] = 1.0f;
    bone = 3;
    sh4dow_shade(&frame, xyz, sizeof xyz, &bone, 1, rgb, sizeof rgb, 1);
    if (!near(rgb[0], 1.0f, 0.0001f)) return fail("own bone");

    if (grid(&frame)) return 1;

    limb[1] = limb[0];
    limb[1].bone = 4;
    limb[1].position[0] = 0.2f;
    n = sh4dow_prepare(&frame, NULL, limb, 2, down);
    if (n != 2) return fail("two columns");
    xyz[0] = 0.0f; xyz[1] = 0.0f; xyz[2] = -1.0f;
    rgb[0] = rgb[1] = rgb[2] = 1.0f;
    bone = 3; /* skips column 0, column 1 still full */
    sh4dow_shade(&frame, xyz, sizeof xyz, &bone, 1, rgb, sizeof rgb, 1);
    if (!near(rgb[0], 1.0f - SH4DOW_DARK, 0.02f)) return fail("other column");

    sh4dow_params_default(&bad);
    bad.length = 0.0f;
    if (sh4dow_prepare(&frame, &bad, limb, 1, down) != 0) return fail("zero length");
    bad.length = SH4DOW_LENGTH;
    bad.outer_scale = bad.inner_scale;
    if (sh4dow_prepare(&frame, &bad, limb, 1, down) != 0) return fail("flat feather");
    bad.outer_scale = SH4DOW_OUTER;
    bad.dark = 2.0f;
    n = sh4dow_prepare(&frame, &bad, limb, 1, down);
    if (n != 1 || frame.dark != 1.0f) return fail("dark clamp");

    if (sorted_random()) return 1;

    printf("ok\n");
    return 0;
}
