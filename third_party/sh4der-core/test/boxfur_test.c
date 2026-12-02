/* SH4DER-PVR: host test for sh4der_boxfur.h (box animals for shell fur) and sh4der_critter.h (the cat, the mouse and their poses).
   Copyright (c) 2026 Jilted Valkyrie. See ../LICENSE.
   Needs: SH4ZAM */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <sh4zam/shz_sh4zam.h>
#include "sh4der_critter.h"

static int fails;
#define CHECK(c) do { if (!(c)) { fails++; fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

static sh4der_boxfur_t cat, mouse, one;

static void builder(void) {
    const float lo[3] = { -0.11f, -0.12f, -0.28f }, hi[3] = { 0.11f, 0.12f, 0.28f }, o[3] = { 0.0f, 0.0f, 0.0f };
    const sh4der_boxfur_paint_t flat = { SH4DER_BOXFUR_FLAT, 0u, 0x123456u, 0.0f };
    uint32_t i, j;

    sh4der_boxfur_init(&one);
    CHECK(sh4der_boxfur_add(&one, lo, hi, o, 0.12f, 1.0f, 5.0f, 1, &flat) == 0);
    CHECK(one.cells == 48u && one.furry_cells == 48u && sh4der_boxfur_verts(&one) == 192u && one.vert0[1] == 192u);
    for (i = 0; i < sh4der_boxfur_verts(&one); i++) {
        const sh4der_boxfur_vtx_t *v = &one.v[i];
        const float len = sqrtf(v->nrm[0] * v->nrm[0] + v->nrm[1] * v->nrm[1] + v->nrm[2] * v->nrm[2]);
        int on_face = 0, k;

        CHECK(fabsf(len - 1.0f) < 1.0e-4f);
        CHECK(v->reach >= 1.0f - 1.0e-5f && v->reach <= SH4DER_BOXFUR_REACH_MAX + 1.0e-5f);
        for (k = 0; k < 3; k++) on_face |= fabsf(v->pos[k] - lo[k]) < 1.0e-5f || fabsf(v->pos[k] - hi[k]) < 1.0e-5f;
        CHECK(on_face);
        CHECK(one.rgb[i >> 2] == 0x123456u);
    }
    /* the corner of the box: its three faces' vertices there share one position and one normal (no tear when it puffs) */
    for (i = 0; i < sh4der_boxfur_verts(&one); i++)
        for (j = i + 1u; j < sh4der_boxfur_verts(&one); j++) {
            const sh4der_boxfur_vtx_t *a = &one.v[i], *b = &one.v[j];

            if (fabsf(a->pos[0] - b->pos[0]) < 1.0e-6f && fabsf(a->pos[1] - b->pos[1]) < 1.0e-6f && fabsf(a->pos[2] - b->pos[2]) < 1.0e-6f) {
                CHECK(fabsf(a->nrm[0] - b->nrm[0]) < 1.0e-4f && fabsf(a->nrm[1] - b->nrm[1]) < 1.0e-4f && fabsf(a->nrm[2] - b->nrm[2]) < 1.0e-4f);
                CHECK(fabsf(a->reach - b->reach) < 1.0e-4f);
            }
        }
    {   /* round 0: the face's own normal and a reach of 1 */
        sh4der_boxfur_t flatbox;

        sh4der_boxfur_init(&flatbox);
        CHECK(sh4der_boxfur_add(&flatbox, lo, hi, o, 0.12f, 0.0f, 5.0f, 1, &flat) == 0);
        for (i = 0; i < sh4der_boxfur_verts(&flatbox); i++) {
            const sh4der_boxfur_vtx_t *v = &flatbox.v[i];

            CHECK(fabsf(fabsf(v->nrm[0]) + fabsf(v->nrm[1]) + fabsf(v->nrm[2]) - 1.0f) < 1.0e-5f);
            CHECK(fabsf(v->reach - 1.0f) < 1.0e-5f);
        }
    }
    {   /* texture coordinates are tiles a metre: across a face, u changes by density x the distance */
        const sh4der_boxfur_vtx_t *a = &one.v[0], *b = &one.v[1];
        const float dpos = sqrtf((a->pos[0] - b->pos[0]) * (a->pos[0] - b->pos[0]) + (a->pos[1] - b->pos[1]) * (a->pos[1] - b->pos[1]) + (a->pos[2] - b->pos[2]) * (a->pos[2] - b->pos[2]));

        CHECK(fabsf(fabsf(a->u - b->u) - 5.0f * dpos) < 1.0e-4f || fabsf(fabsf(a->v - b->v) - 5.0f * dpos) < 1.0e-4f);
    }
    {   /* the order and the limits */
        sh4der_boxfur_t t;
        const float bo[3] = { 0, 0, 0 };

        sh4der_boxfur_init(&t);
        CHECK(sh4der_boxfur_add(&t, lo, hi, bo, 10.0f, 1.0f, 5.0f, 0, &flat) == 0);       /* a bare part: one cell a face */
        CHECK(t.cells == 6u && t.furry_cells == 0u);
        CHECK(sh4der_boxfur_add(&t, lo, hi, bo, 0.12f, 1.0f, 5.0f, 1, &flat) < 0);        /* furry after bare: refused */
        CHECK(sh4der_boxfur_add(&t, lo, lo, bo, 0.12f, 1.0f, 5.0f, 0, &flat) < 0);        /* no volume */
        CHECK(sh4der_boxfur_add(&t, lo, hi, bo, 0.0f, 1.0f, 5.0f, 0, &flat) < 0);         /* no cell size */
        sh4der_boxfur_init(&t);
        for (i = 0; i < 8u; i++) (void)sh4der_boxfur_add(&t, lo, hi, bo, 0.12f, 1.0f, 5.0f, 1, &flat);
        CHECK(t.cells <= SH4DER_BOXFUR_CELLS_MAX && t.parts == 4u);                        /* 4 x 48 = 192: the fifth does not fit */
    }
}

static void painters(void) {
    float p[3];
    uint32_t seen[3] = { 0, 0, 0 }, i;
    int k, j;

    for (i = 0; i < 4000u; i++) {
        uint32_t c;

        p[0] = (float)(sh4der_fur_hash_(i * 3u) & 1023u) * (1.0f / 512.0f) - 1.0f;
        p[1] = (float)(sh4der_fur_hash_(i * 3u + 1u) & 1023u) * (1.0f / 512.0f);
        p[2] = (float)(sh4der_fur_hash_(i * 3u + 2u) & 1023u) * (1.0f / 512.0f) - 1.0f;
        c = sh4der_boxfur_calico(p, 7u);
        CHECK(c == 0x2A2522u || c == 0xD8832Au || c == 0xF2EEE4u);
        seen[c == 0x2A2522u ? 0 : c == 0xD8832Au ? 1 : 2]++;
    }
    CHECK(seen[0] > 300u && seen[1] > 300u && seen[2] > 300u && seen[2] > seen[0] && seen[2] > seen[1]);   /* all three, white the most */
    p[0] = 0.3f; p[1] = 0.2f; p[2] = -0.4f;
    CHECK(sh4der_boxfur_calico(p, 7u) == sh4der_boxfur_calico(p, 7u));
    for (k = 0; k < 40; k++) {
        const uint32_t c = sh4der_boxfur_patchy((const float[3]){ (float)k * 0.07f, 0.1f, 0.2f }, 3u, 0x7A5230u, 0.28f);
        const int r = (int)((c >> 16) & 255u), g = (int)((c >> 8) & 255u), b = (int)(c & 255u);

        CHECK(r >= (int)(0x7A * 0.7) && r <= (int)(0x7A * 1.3) + 1);
        CHECK(g >= (int)(0x52 * 0.7) && g <= (int)(0x52 * 1.3) + 1);
        CHECK(b >= (int)(0x30 * 0.7) && b <= (int)(0x30 * 1.3) + 1);
    }
    for (j = 0; j < 2; j++) CHECK(sh4der_boxfur_patchy(p, 3u, 0x7A5230u, 0.0f) == 0x7A5230u);
}

static void per_frame(void) {
    sh4der_fur_params_t fp;
    sh4der_fur_shell_t s;
    static uint8_t grey[SH4DER_BOXFUR_CELLS_MAX * 4u];
    static float rec[SH4DER_BOXFUR_CELLS_MAX * 4u * 8u];
    static uint32_t col[SH4DER_BOXFUR_CELLS_MAX * 4u * 8u];
    static uint16_t idx[SH4DER_BOXFUR_CELLS_MAX * 4u];
    uint32_t i;
    const float up[3] = { 0.0f, 1.0f, 0.0f };

    sh4der_fur_init(&fp);
    fp.root = 0.5f;
    sh4der_boxfur_light(&one, 0u, sh4der_boxfur_verts(&one), up, 0.3f, grey);
    for (i = 0; i < sh4der_boxfur_verts(&one); i++) {
        const float dot = one.v[i].nrm[1];
        const float want = (0.3f + (dot > 0.0f ? dot : 0.0f)) > 1.0f ? 255.0f : (0.3f + (dot > 0.0f ? dot : 0.0f)) * 255.0f;

        CHECK(fabsf((float)grey[i] - want) <= 1.0f);
    }
    sh4der_boxfur_strands(&one, 0u, sh4der_boxfur_verts(&one), 0.0f, rec, 8u);
    for (i = 0; i < sh4der_boxfur_verts(&one); i++) CHECK(rec[i * 8u] == one.v[i].pos[0] && rec[i * 8u + 2u] == one.v[i].pos[2]);
    sh4der_boxfur_strands(&one, 0u, sh4der_boxfur_verts(&one), 0.05f, rec, 8u);
    for (i = 0; i < sh4der_boxfur_verts(&one); i++) {
        const float *n = one.v[i].nrm;
        const float off = (rec[i * 8u] - one.v[i].pos[0]) * n[0] + (rec[i * 8u + 1u] - one.v[i].pos[1]) * n[1] + (rec[i * 8u + 2u] - one.v[i].pos[2]) * n[2];

        CHECK(fabsf(off - 0.05f * one.v[i].reach) < 1.0e-5f);
    }
    CHECK(sh4der_fur_shell(&s, &fp, 3u));
    sh4der_boxfur_argbs(&one, 0u, sh4der_boxfur_verts(&one), &s, grey, col, 8u);
    for (i = 0; i < sh4der_boxfur_verts(&one); i++) CHECK(col[i * 8u] == sh4der_fur_argb_rgb(&s, grey[i], 0x123456u));
    sh4der_boxfur_idx(idx, 5u);
    CHECK(idx[0] == 0u && idx[19] == 19u && SH4DER_BOXFUR_EOL(3u) && SH4DER_BOXFUR_EOL(7u) && !SH4DER_BOXFUR_EOL(4u));
    CHECK(sh4der_boxfur_lod(1.0f, 1.5f, 5.0f, 8u, 16u) == 8u && sh4der_boxfur_lod(9.0f, 1.5f, 5.0f, 8u, 16u) == 16u);
    CHECK(sh4der_boxfur_lod(3.25f, 1.5f, 5.0f, 8u, 16u) == 12u && sh4der_boxfur_lod(1.0f, 1.5f, 5.0f, 0u, 16u) == 2u);
    {   /* the light in a part's space: a yaw of 90 degrees takes world +x to the part's -z */
        shz_mat4x4_t m;
        float l[3];
        const float lx[3] = { 1.0f, 0.0f, 0.0f };

        shz_xmtrx_init_rotation_y(SHZ_F_PI * 0.5f);
        shz_xmtrx_store_4x4(&m);
        sh4der_boxfur_light_local(&m, lx, l);
        CHECK(fabsf(l[0]) < 1.0e-5f && fabsf(l[1]) < 1.0e-5f && fabsf(l[2] - 1.0f) < 1.0e-5f);       /* the part's z turned to the world's +x: forward lit from the front */
    }
}

static void world_point(const shz_mat4x4_t *m, const float p[3], float out[3]) {
    out[0] = m->col[0].x * p[0] + m->col[1].x * p[1] + m->col[2].x * p[2] + m->col[3].x;
    out[1] = m->col[0].y * p[0] + m->col[1].y * p[1] + m->col[2].y * p[2] + m->col[3].y;
    out[2] = m->col[0].z * p[0] + m->col[1].z * p[1] + m->col[2].z * p[2] + m->col[3].z;
}

static void critters(void) {
    shz_mat4x4_t cp[SH4DER_CRITTER_CAT_PARTS], mp[SH4DER_CRITTER_MOUSE_PARTS];
    sh4der_chase_t c;
    sh4der_chase_cat_t cs;
    sh4der_chase_mouse_t ms;
    float t, miny = 100.0f, minm = 100.0f;
    static const float w[3][2] = { { 2.1f, -1.6f }, { 1.4f, 0.1f }, { -1.0f, -0.6f } };
    uint32_t i, p;

    sh4der_boxfur_init(&cat);
    sh4der_boxfur_init(&mouse);
    CHECK(sh4der_critter_cat_build(&cat, 5u));
    CHECK(sh4der_critter_mouse_build(&mouse, 9u));
    CHECK(cat.parts == SH4DER_CRITTER_CAT_PARTS && cat.furry[SH4DER_CRITTER_CAT_TAIL3] && !cat.furry[SH4DER_CRITTER_CAT_NOSE]);
    CHECK(mouse.parts == SH4DER_CRITTER_MOUSE_PARTS && mouse.furry[SH4DER_CRITTER_MOUSE_FOOT_BR] && !mouse.furry[SH4DER_CRITTER_MOUSE_EAR_L]);
    CHECK(cat.furry_cells == cat.vert0[SH4DER_CRITTER_CAT_NOSE] / 4u && mouse.furry_cells == mouse.vert0[SH4DER_CRITTER_MOUSE_EAR_L] / 4u);
    printf("cat: %u parts, %u cells (%u furry), %u vertices, %u furry triangles a shell\n", cat.parts, cat.cells, cat.furry_cells, sh4der_boxfur_verts(&cat), cat.furry_cells * 2u);
    printf("mouse: %u parts, %u cells (%u furry), %u vertices, %u furry triangles a shell\n", mouse.parts, mouse.cells, mouse.furry_cells, sh4der_boxfur_verts(&mouse), mouse.furry_cells * 2u);
    printf("animal struct: %u bytes\n", (unsigned)sizeof(sh4der_boxfur_t));

    sh4der_chase_default(&c);
    c.n = 3u;
    memcpy(c.w, w, sizeof w);
    CHECK(sh4der_chase_init(&c));
    for (t = 0.0f; t < 40.0f; t += 0.05f) {
        sh4der_chase_at(&c, t, &cs, &ms);
        sh4der_critter_cat_pose(&cs, cp);
        sh4der_critter_mouse_pose(&ms, mp);
        for (p = 0; p < cat.parts; p++)
            for (i = cat.vert0[p]; i < cat.vert0[p + 1u]; i++) {
                float q[3];

                world_point(&cp[p], cat.v[i].pos, q);
                if (q[1] < miny) { miny = q[1]; if (getenv("BOX_DEBUG")) printf("low %.3f part %u t=%.2f mode %u crouch %.2f pitch %.2f\n", miny, p, t, cs.mode, cs.crouch, cs.pitch); }
            }
        for (p = 0; p < mouse.parts; p++)
            for (i = mouse.vert0[p]; i < mouse.vert0[p + 1u]; i++) {
                float q[3];

                world_point(&mp[p], mouse.v[i].pos, q);
                if (q[1] < minm) minm = q[1];
            }
    }
    printf("lowest point over 40 s: cat %.4f m, mouse %.4f m\n", miny, minm);
    CHECK(miny > -0.02f && minm > -0.01f);
    {   /* a standing cat facing +x (bearing 90 degrees) at (1, 2): its head is on +x of its body, 0.26 m up and 0.27 m ahead */
        sh4der_chase_cat_t st;
        float q[3];
        const float origin[3] = { 0.0f, 0.0f, 0.0f };

        memset(&st, 0, sizeof st);
        st.x = 1.0f; st.z = 2.0f; st.yaw = SHZ_F_PI * 0.5f;
        sh4der_critter_cat_pose(&st, cp);
        world_point(&cp[SH4DER_CRITTER_CAT_HEAD], origin, q);
        CHECK(fabsf(q[0] - 1.27f) < 1.0e-3f && fabsf(q[1] - 0.32f) < 1.0e-3f && fabsf(q[2] - 2.0f) < 1.0e-3f);
        world_point(&cp[SH4DER_CRITTER_CAT_LEG_FL], (const float[3]){ 0.0f, -0.16f, 0.0f }, q);       /* a front-left foot on the floor, 0.075 to the left of the body */
        CHECK(fabsf(q[1]) < 1.0e-3f);
    }
}

int main(void) {
    builder();
    painters();
    per_frame();
    critters();
    if (fails) { fprintf(stderr, "%d checks failed\n", fails); return 1; }
    printf("boxfur_test: ok\n");
    return 0;
}
