/* SH4DER-PVR: boxfig test

   test/boxfig_test.c
   Copyright (c) 2026 Jilted Valkyrie. See ../LICENSE.

   Host check of include/sh4der_boxfig.h, on SH4ZAM's software back end: a bad list is refused and nothing is written; the
   pose (a chain's joints land where the matrices say, a turn about x follows the right hand rule, a null turn leaves the
   parents' frames); the vertices (counts, every normal unit and outward, every point on its box, the faces' grids); the
   corners and the triangle table (twelve triangles that cover each face once); the two-bone reach (the end lands on every
   reachable target, both bends, and a target out of reach is stretched toward).
*/

#include <math.h>
#include <stdio.h>
#include <string.h>
#include "../include/sh4der_boxfig.h"

static int fails;
#define CHECK(c) do { if (!(c)) { fails++; fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)
#define NEAR_(a, b, e) (fabsf((a) - (b)) <= (e))

static sh4der_boxfig_mat_t world[4], root;

static void identity(sh4der_boxfig_mat_t *m) {
    unsigned i;

    for (i = 0; i < 16u; i++) m->elem[i] = (i % 5u == 0u) ? 1.0f : 0.0f;
}

static const sh4der_boxfig_part_t chain[3] = {
    { -1, { 1, 1, 1 }, 0xff0000u, { 0.0f, 1.0f, 0.0f }, { 0.0f, -0.2f, 0.0f }, { 0.1f, 0.2f, 0.1f } },
    {  0, { 2, 1, 2 }, 0x00ff00u, { 0.0f, -0.4f, 0.0f }, { 0.0f, -0.2f, 0.0f }, { 0.1f, 0.2f, 0.1f } },
    {  1, { 1, 3, 1 }, 0x0000ffu, { 0.0f, -0.4f, 0.0f }, { 0.1f, -0.05f, 0.0f }, { 0.2f, 0.05f, 0.1f } },
};

static void list(void) {
    sh4der_boxfig_part_t bad[3];

    CHECK(sh4der_boxfig_ok(chain, 3u));
    CHECK(!sh4der_boxfig_ok(0, 3u));
    CHECK(!sh4der_boxfig_ok(chain, 0u));
    CHECK(!sh4der_boxfig_ok(chain, SH4DER_BOXFIG_PARTS_MAX + 1u));
    memcpy(bad, chain, sizeof bad);
    bad[1].parent = 1;                       CHECK(!sh4der_boxfig_ok(bad, 3u));     /* its own index */
    bad[1].parent = 2;                       CHECK(!sh4der_boxfig_ok(bad, 3u));     /* a later part */
    bad[1].parent = 0; bad[2].div[1] = 0;    CHECK(!sh4der_boxfig_ok(bad, 3u));
    bad[2].div[1] = 5;                       CHECK(!sh4der_boxfig_ok(bad, 3u));
    bad[2].div[1] = 3; bad[0].half[2] = 0.0f; CHECK(!sh4der_boxfig_ok(bad, 3u));
    bad[0].half[2] = 0.1f; bad[0].pivot[0] = NAN; CHECK(!sh4der_boxfig_ok(bad, 3u));

    identity(&root);
    world[0].elem[0] = 7.0f;
    CHECK(!sh4der_boxfig_pose(bad, 3u, &root, 0, world));
    CHECK(world[0].elem[0] == 7.0f);         /* refused: nothing written */
}

static void pose(void) {
    float rot[3][3] = { { 0, 0, 0 }, { 0, 0, 0 }, { 0, 0, 0 } }, p[3], q[3];
    const float zero[3] = { 0, 0, 0 };

    identity(&root);
    CHECK(sh4der_boxfig_pose(chain, 3u, &root, 0, world));
    sh4der_boxfig_point(&world[0], zero, p);
    CHECK(NEAR_(p[1], 1.0f, 1e-6f) && NEAR_(p[0], 0.0f, 1e-6f));
    sh4der_boxfig_point(&world[2], zero, p);
    CHECK(NEAR_(p[1], 0.2f, 1e-6f));                 /* 1 - 0.4 - 0.4 */
    {   /* a null turn and a zero turn are the same */
        sh4der_boxfig_mat_t other[3];

        CHECK(sh4der_boxfig_pose(chain, 3u, &root, (const float (*)[3])rot, other));
        CHECK(!memcmp(other, world, sizeof other));
    }

    /* a turn about x of +90 degrees takes +y to +z (right hand): the hanging bone swings to -y -> -z */
    rot[0][0] = 3.14159265f * 0.5f;
    CHECK(sh4der_boxfig_pose(chain, 3u, &root, (const float (*)[3])rot, world));
    sh4der_boxfig_point(&world[1], zero, p);          /* pivot (0, -0.4, 0) of the turned part 0 */
    CHECK(NEAR_(p[0], 0.0f, 1e-5f) && NEAR_(p[1], 1.0f, 1e-5f) && NEAR_(p[2], -0.4f, 1e-5f));
    /* the child's own turn adds on: two quarter turns are a half turn, so its child's pivot (0, -0.4, 0) lands at (0, +0.4, 0) over it */
    rot[1][0] = 3.14159265f * 0.5f;
    CHECK(sh4der_boxfig_pose(chain, 3u, &root, (const float (*)[3])rot, world));
    sh4der_boxfig_point(&world[2], zero, p);
    CHECK(NEAR_(p[0], 0.0f, 1e-5f) && NEAR_(p[1], 1.4f, 1e-5f) && NEAR_(p[2], -0.4f, 1e-5f));
    (void)q;

    /* a root that is moved and turned carries everything */
    identity(&root);
    root.elem[12] = 5.0f; root.elem[13] = 0.0f; root.elem[14] = -2.0f;
    rot[0][0] = rot[1][0] = 0.0f;
    CHECK(sh4der_boxfig_pose(chain, 3u, &root, (const float (*)[3])rot, world));
    sh4der_boxfig_point(&world[0], zero, p);
    CHECK(NEAR_(p[0], 5.0f, 1e-5f) && NEAR_(p[1], 1.0f, 1e-5f) && NEAR_(p[2], -2.0f, 1e-5f));
}

static void verts(void) {
    static float pos[600][3], nrm[600][3];
    unsigned i, p, v = 0, total;
    float c[8][3];

    identity(&root);
    root.elem[12] = 1.0f; root.elem[13] = 2.0f; root.elem[14] = 3.0f;
    CHECK(sh4der_boxfig_pose(chain, 3u, &root, 0, world));
    total = sh4der_boxfig_count(chain, 3u);
    CHECK(sh4der_boxfig_part_verts(&chain[0]) == 6u * 4u);                 /* 1 x 1 x 1: six faces of 2 x 2 */
    CHECK(sh4der_boxfig_part_verts(&chain[1]) == 2u * (3u * 3u) + 2u * (3u * 2u) + 2u * (2u * 3u));   /* 2 x 1 x 2 */
    CHECK(total == 24u + sh4der_boxfig_part_verts(&chain[1]) + sh4der_boxfig_part_verts(&chain[2]));
    CHECK(total < 600u);
    for (p = 0; p < 3u; p++) {
        const unsigned n = sh4der_boxfig_emit(&chain[p], &world[p], &pos[v], &nrm[v]);

        CHECK(n == sh4der_boxfig_part_verts(&chain[p]));
        for (i = 0; i < n; i++) {
            float local[3], d[3], onbox = 0.0f;

            CHECK(NEAR_(sh4der_dot3_(nrm[v + i], nrm[v + i]), 1.0f, 1e-5f));
            /* inside the box (identity turns: world minus the part's origin is the part's frame) */
            sh4der_boxfig_point(&world[p], (const float[3]){ 0, 0, 0 }, local);
            d[0] = pos[v + i][0] - local[0] - chain[p].centre[0];
            d[1] = pos[v + i][1] - local[1] - chain[p].centre[1];
            d[2] = pos[v + i][2] - local[2] - chain[p].centre[2];
            CHECK(fabsf(d[0]) <= chain[p].half[0] + 1e-5f && fabsf(d[1]) <= chain[p].half[1] + 1e-5f && fabsf(d[2]) <= chain[p].half[2] + 1e-5f);
            /* on the face its normal says: the offset along the normal is the half size on that axis */
            onbox = d[0] * nrm[v + i][0] + d[1] * nrm[v + i][1] + d[2] * nrm[v + i][2];
            CHECK(NEAR_(onbox, nrm[v + i][0] != 0.0f ? chain[p].half[0] : nrm[v + i][1] != 0.0f ? chain[p].half[1] : chain[p].half[2], 1e-5f));
        }
        v += n;
    }
    CHECK(v == total);

    /* the first face of part 1 is the - x face: normal -x, 3 columns along y, 3 rows along z (div 1 gives 2 along y) */
    sh4der_boxfig_emit(&chain[1], &world[1], pos, nrm);
    CHECK(nrm[0][0] == -1.0f);
    {
        unsigned cols, rows;

        sh4der_boxfig_face_dims(&chain[1], 0u, &cols, &rows);
        CHECK(cols == 2u && rows == 3u);
        sh4der_boxfig_face_dims(&chain[1], 2u, &cols, &rows);   /* the y faces: columns along z (div 2), rows along x (div 2) */
        CHECK(cols == 3u && rows == 3u);
    }

    /* corners: eight, and the triangle table covers every face's four corners */
    sh4der_boxfig_corners(&chain[0], &world[0], c);
    CHECK(NEAR_(c[0][0], 1.0f - 0.1f, 1e-5f) && NEAR_(c[7][0], 1.0f + 0.1f, 1e-5f));
    CHECK(NEAR_(c[0][1], 2.0f + 1.0f - 0.2f - 0.2f, 1e-5f) && NEAR_(c[7][1], 2.0f + 1.0f - 0.2f + 0.2f, 1e-5f));
    {
        unsigned t, k, seen[8] = { 0 };

        for (t = 0; t < 12u; t++)
            for (k = 0; k < 3u; k++) { CHECK(sh4der_boxfig_tri[t][k] < 8u); seen[sh4der_boxfig_tri[t][k]]++; }
        for (k = 0; k < 8u; k++) CHECK(seen[k] >= 3u);
        /* every triangle's three corners share a face: one coordinate bit the same in all three */
        for (t = 0; t < 12u; t++) {
            const unsigned a = sh4der_boxfig_tri[t][0], b = sh4der_boxfig_tri[t][1], d = sh4der_boxfig_tri[t][2];

            CHECK(((a ^ b) & (a ^ d) & 7u) != 7u && (((~(a ^ b)) & (~(a ^ d))) & 7u) != 0u);
        }
    }
}

static void reach(void) {
    float l1 = 0.4f, l2 = 0.38f, a1, a2, x, y;
    int bend, i, j;

    for (bend = -1; bend <= 1; bend += 2)
        for (i = -6; i <= 6; i++)
            for (j = 2; j <= 7; j++) {
                const float du = (float)i * 0.1f, dv = -(float)j * 0.1f;
                const int ok = sh4der_boxfig_ik2(l1, l2, du, dv, (float)bend, &a1, &a2);
                float d = sqrtf(du * du + dv * dv);

                x = l1 * sinf(a1) + l2 * sinf(a1 + a2);
                y = -l1 * cosf(a1) - l2 * cosf(a1 + a2);
                if (d < l1 + l2 - 2e-3f && d > fabsf(l1 - l2) + 2e-3f) {
                    CHECK(ok);
                    CHECK(NEAR_(x, du, 2e-3f) && NEAR_(y, dv, 2e-3f));
                    /* the middle joint is on the chosen side of the line from the root to the end */
                    {
                        const float jx = l1 * sinf(a1), jy = -l1 * cosf(a1);
                        const float side = jx * dv - jy * du;        /* cross of the joint with the target: sign says the side */

                        CHECK((bend > 0 && side <= 1e-4f) || (bend < 0 && side >= -1e-4f));
                    }
                }
            }
    CHECK(!sh4der_boxfig_ik2(l1, l2, 0.0f, -2.0f, 1.0f, &a1, &a2));        /* too far: stretched straight down */
    CHECK(NEAR_(a1, 0.0f, 0.1f) && NEAR_(a2, 0.0f, 0.2f));   /* 1 mm short of straight: a small bend */
    CHECK(!sh4der_boxfig_ik2(l1, l2, 0.0f, 0.0f, 1.0f, &a1, &a2));         /* on the root: folded */
    CHECK(sh4der_finite_(a1) && sh4der_finite_(a2));

    /* the leg's mapping: the joints' rotation about x is -a; the pose puts the foot where the reach said */
    {
        static const sh4der_boxfig_part_t leg[3] = {
            { -1, { 1, 1, 1 }, 0, { 0.0f, 0.0f, 0.0f }, { 0.0f, -0.2f, 0.0f }, { 0.05f, 0.2f, 0.05f } },
            {  0, { 1, 1, 1 }, 0, { 0.0f, -0.4f, 0.0f }, { 0.0f, -0.19f, 0.0f }, { 0.05f, 0.19f, 0.05f } },
            {  1, { 1, 1, 1 }, 0, { 0.0f, -0.38f, 0.0f }, { 0.0f, 0.0f, 0.0f }, { 0.05f, 0.05f, 0.05f } },
        };
        float rot[3][3] = { { 0 } }, foot[3];
        const float zero[3] = { 0, 0, 0 };

        identity(&root);
        sh4der_boxfig_ik2(0.4f, 0.38f, 0.25f, -0.6f, 1.0f, &a1, &a2);
        rot[0][0] = -a1; rot[1][0] = -a2;
        CHECK(sh4der_boxfig_pose(leg, 3u, &root, (const float (*)[3])rot, world));
        sh4der_boxfig_point(&world[2], zero, foot);
        CHECK(NEAR_(foot[2], 0.25f, 3e-3f) && NEAR_(foot[1], -0.6f, 3e-3f) && NEAR_(foot[0], 0.0f, 1e-5f));
    }
}

int main(void) {
    list();
    pose();
    verts();
    reach();
    if (fails) { fprintf(stderr, "boxfig_test: %d FAILED\n", fails); return 1; }
    printf("boxfig_test: all passed\n");
    return 0;
}
