/* SH4DER-PVR: host test for sh4der_chase.h (the chase paths and the camera kit).
   Copyright (c) 2026 Jilted Valkyrie. See ../LICENSE.
   Needs: SH4ZAM */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <sh4zam/shz_sh4zam.h>
#include "sh4der_chase.h"

static int fails;
#define CHECK(c) do { if (!(c)) { fails++; fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

/* A living room's furniture (x0, x1, z0, z1, top) inside walls at x = -3 and z = 3 and a floor -3 .. 3. */
static const sh4der_chase_rect_t room[7] = {
    { -2.15f, 0.75f, 1.95f, 2.90f, 1.00f }, { -1.30f, -0.10f, 0.50f, 1.20f, 0.45f }, { 0.60f, 1.20f, 0.55f, 1.15f, 0.40f },
    { -2.50f, -1.90f, 0.20f, 0.80f, 0.40f }, { -2.65f, -2.25f, 2.35f, 2.75f, 1.90f }, { 1.40f, 2.40f, 1.92f, 2.88f, 1.52f },
    { -3.00f, -2.00f, -2.68f, -1.72f, 1.52f } };

static void make(sh4der_chase_t *c) {
    static const float w[3][2] = { { 2.1f, -1.6f }, { 1.4f, 0.1f }, { -1.0f, -0.6f } };

    sh4der_chase_default(c);
    c->n = 3u;
    memcpy(c->w, w, sizeof w);
}

static float dist2(float ax, float az, float bx, float bz) { return sqrtf((ax - bx) * (ax - bx) + (az - bz) * (az - bz)); }

static void init_checks(void) {
    sh4der_chase_t c;

    make(&c);
    CHECK(sh4der_chase_init(&c));
    CHECK(fabsf(c.period - 8.0f) < 1.0e-5f);
    CHECK(fabsf(c.flee[0][0] * c.flee[0][0] + c.flee[0][1] * c.flee[0][1] - 1.0f) < 1.0e-5f);
    c.n = 1u;                                                 CHECK(!sh4der_chase_init(&c));
    make(&c); c.w[1][0] = c.w[0][0]; c.w[1][1] = c.w[0][1];   CHECK(!sh4der_chase_init(&c));
    make(&c); c.stalk = 0.0f;                                 CHECK(!sh4der_chase_init(&c));
    make(&c); c.land_off = c.stand_off;                       CHECK(!sh4der_chase_init(&c));
}

static void run(void) {
    sh4der_chase_t c;
    sh4der_chase_cat_t cat, pc;
    sh4der_chase_mouse_t m, pm;
    const float dt = 1.0f / 120.0f, end = 3.0f * 8.0f * 3.0f;
    float t, maxcat = 0.0f, maxmouse = 0.0f, maxyaw = 0.0f, mind = 100.0f, hopmax = 0.0f;
    unsigned freecat = 1, freemouse = 1, modes[5] = { 0, 0, 0, 0, 0 }, i;

    make(&c);
    CHECK(sh4der_chase_init(&c));
    sh4der_chase_at(&c, 0.0f, &pc, &pm);
    for (t = dt; t < end; t += dt) {
        float d, dm, dy;

        sh4der_chase_at(&c, t, &cat, &m);
        d = dist2(cat.x, cat.z, pc.x, pc.z); dm = dist2(m.x, m.z, pm.x, pm.z); dy = fabsf(sh4der_chase_wrap_(cat.yaw - pc.yaw));
        if (d > maxcat) maxcat = d;
        if (dm > maxmouse) maxmouse = dm;
        if (dy > maxyaw) maxyaw = dy;
        d = dist2(cat.x, cat.z, m.x, m.z);
        if (d < mind) {
            mind = d;
            if (getenv("CHASE_DEBUG")) printf("closest %.3f at t=%.2f mode %u cat %.2f,%.2f mouse %.2f,%.2f\n", d, t, cat.mode, cat.x, cat.z, m.x, m.z);
        }
        if (cat.y > hopmax) hopmax = cat.y;
        if (!sh4der_chase_free(room, 7u, -3.0f, 3.0f, -3.0f, 3.0f, cat.x, cat.z, 0.26f)) freecat = 0;
        if (!sh4der_chase_free(room, 7u, -3.0f, 3.0f, -3.0f, 3.0f, m.x, m.z, 0.15f)) freemouse = 0;
        modes[cat.mode]++;
        pc = cat; pm = m;
    }
    CHECK(maxcat < 0.02f);           /* a step of 1/120 s: the cat never jumps (its fastest is about 2 m/s) */
    CHECK(maxmouse < 0.07f);         /* the dart's start is the fastest thing: under 8 m/s */
    CHECK(maxyaw < 0.06f);
    CHECK(mind > 0.45f);                  /* the cat passes the sitting mouse about half a metre off */
    CHECK(fabsf(hopmax - c.hop) < 0.01f);
    CHECK(freecat);
    CHECK(freemouse);
    for (i = 0; i < 5u; i++) CHECK(modes[i] > 0u);
    printf("chase: max step cat %.4f m, mouse %.4f m, yaw %.4f rad (1/120 s), closest %.3f m, hop %.3f m\n", maxcat, maxmouse, maxyaw, mind, hopmax);
}

static void loop_and_boundaries(void) {
    sh4der_chase_t c;
    sh4der_chase_cat_t a, b;
    sh4der_chase_mouse_t ma, mb;
    uint32_t k;

    make(&c);
    CHECK(sh4der_chase_init(&c));
    for (k = 0; k < 7u; k++) {                         /* each cycle's boundary, and the loop's wrap */
        const float t = (float)(k + 1u) * c.period;

        sh4der_chase_at(&c, t - 1.0e-3f, &a, &ma);
        sh4der_chase_at(&c, t + 1.0e-3f, &b, &mb);
        CHECK(dist2(a.x, a.z, b.x, b.z) < 0.01f);
        CHECK(dist2(ma.x, ma.z, mb.x, mb.z) < 0.01f);
    }
    sh4der_chase_at(&c, 5.3f, &a, &ma);
    sh4der_chase_at(&c, 5.3f + 3.0f * c.period, &b, &mb);                  /* one trip round the waypoints */
    CHECK(dist2(a.x, a.z, b.x, b.z) < 1.0e-3f && dist2(ma.x, ma.z, mb.x, mb.z) < 1.0e-3f);
    sh4der_chase_at(&c, -2.0f, &a, &ma);                                    /* before the start: still a cycle */
    CHECK(a.x == a.x && ma.x == ma.x);
}

static void cameras(void) {
    sh4der_chase_cam_t cam;
    const float eye[3] = { 4.0f, 3.0f, -4.0f }, target[3] = { 0.0f, 1.0f, 0.0f }, p[3] = { 1.0f, 0.5f, 0.7f };
    shz_mat4x4_t m;
    float s[3], depth;
    shz_vec4_t q;

    sh4der_chase_cam_look(&cam, eye, target, 640.0f);
    CHECK(fabsf(sh4der_dot3_(cam.f, cam.r)) < 1.0e-5f && fabsf(sh4der_dot3_(cam.f, cam.u)) < 1.0e-5f && fabsf(sh4der_dot3_(cam.r, cam.u)) < 1.0e-5f);
    depth = sh4der_chase_cam_point(&cam, target, s);
    CHECK(fabsf(s[0] - 320.0f) < 0.01f && fabsf(s[1] - 240.0f) < 0.01f && depth > 0.0f && fabsf(s[2] * depth - 1.0f) < 1.0e-5f);
    sh4der_chase_cam_matrix(&cam, &m);
    shz_xmtrx_load_4x4(&m);
    q = shz_xmtrx_transform_vec4(shz_vec4_init(p[0], p[1], p[2], 1.0f));
    depth = sh4der_chase_cam_point(&cam, p, s);
    CHECK(fabsf(q.w - depth) < 1.0e-4f && fabsf(q.x / q.w - s[0]) < 0.01f && fabsf(q.y / q.w - s[1]) < 0.01f);
    {   /* looking along -z with +x to the right: a point to the +x of the target is right of the centre */
        const float e2[3] = { 0.0f, 1.0f, 5.0f }, t2[3] = { 0.0f, 1.0f, 0.0f }, px[3] = { 1.0f, 1.0f, 0.0f }, py[3] = { 0.0f, 2.0f, 0.0f };

        sh4der_chase_cam_look(&cam, e2, t2, 640.0f);
        sh4der_chase_cam_point(&cam, px, s);
        CHECK(s[0] > 320.0f);
        sh4der_chase_cam_point(&cam, py, s);
        CHECK(s[1] < 240.0f);                                              /* up is up the screen */
    }
    {   /* the clip */
        sh4der_chase_vert_t in[4], out[SH4DER_CHASE_CLIP_MAX];
        uint32_t i, n;
        const float e3[3] = { 0.0f, 1.0f, 0.0f }, t3[3] = { 0.0f, 1.0f, -1.0f };
        static const float xs[4] = { -2.0f, 2.0f, 2.0f, -2.0f }, zs[4] = { -6.0f, -6.0f, 6.0f, 6.0f }, us[4] = { 0.0f, 1.0f, 1.0f, 0.0f }, vs[4] = { 0.0f, 0.0f, 1.0f, 1.0f };

        sh4der_chase_cam_look(&cam, e3, t3, 640.0f);
        for (i = 0; i < 4u; i++) { in[i].p[0] = xs[i]; in[i].p[1] = 0.0f; in[i].p[2] = zs[i]; in[i].u = us[i]; in[i].v = vs[i]; in[i].argb = (i < 2u) ? 0xFF000000u : 0xFFFFFF00u; }
        n = sh4der_chase_cam_clip(&cam, 0.3f, in, 4u, out);               /* the floor strides the eye: z from -6 to 6 */
        CHECK(n >= 3u && n <= 5u);
        for (i = 0; i < n; i++) CHECK(-out[i].p[2] >= 0.3f - 1.0e-4f);
        for (i = 0; i < n; i++) {                                       /* the colour follows the cut too: the v of 0 is black, of 1 yellow */
            const uint32_t y = (out[i].argb >> 8) & 0xFFu;

            CHECK((out[i].argb >> 24) == 0xFFu && fabsf((float)y - 255.0f * out[i].v) <= 1.0f);
        }
        for (i = 0; i < n; i++) CHECK(fabsf(out[i].v - (out[i].p[2] + 6.0f) * (1.0f / 12.0f)) < 1.0e-4f);   /* uv follows the cut */
        for (i = 0; i < 4u; i++) in[i].p[2] = (i < 2u) ? -6.0f : -3.0f;   /* wholly in front: unchanged */
        CHECK(sh4der_chase_cam_clip(&cam, 0.3f, in, 4u, out) == 4u);
        for (i = 0; i < 4u; i++) in[i].p[2] = 3.0f;                       /* wholly behind */
        CHECK(sh4der_chase_cam_clip(&cam, 0.3f, in, 4u, out) == 0u);
    }
    {   /* follow */
        const float tg[3] = { 1.0f, 0.3f, -2.0f };
        float d;

        sh4der_chase_follow(&cam, tg, -0.785398f, 1.5f, 0.75f, 640.0f);
        d = dist2(cam.e[0], cam.e[2], tg[0], tg[2]);
        CHECK(fabsf(d - 1.5f) < 1.0e-4f && fabsf(cam.e[1] - 0.75f) < 1.0e-6f);
        CHECK(cam.e[0] > tg[0] && cam.e[2] < tg[2]);
    }
}

int main(void) {
    init_checks();
    run();
    loop_and_boundaries();
    cameras();
    if (fails) { fprintf(stderr, "%d checks failed\n", fails); return 1; }
    printf("chase_test: ok\n");
    return 0;
}
