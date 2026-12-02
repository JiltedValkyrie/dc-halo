/* SH4DER-PVR: the shadow map's uniform compare test (SH4DER_PSM_RASTER_UNIFORM)

   test/psm_raster_uniform_test.c
   Copyright (c) 2026 Jilted Valkyrie. See ../LICENSE.

   Host check of SH4DER_PSM_RASTER_UNIFORM 1: sh4der_psm_raster_lit_n over 8,000 ground points round a caster's shadow
   (with the ground's axes, a bias of a and of a + b x texel, PCF on and off; and with no axes) against the point-by-point
   compares (sh4der_psm_raster_lit_plane, sh4der_psm_raster_lit), on a uniform map, where the uniform form acts, and on a
   warped map, where it must leave the batch as it was. It counts the bytes that differ and the largest step; under
   SH4ZAM it also checks that XMTRX holds the map's matrix on return. On the plain C path the switch does nothing and the
   same checks hold (lit_n is the point loop there).
*/

#define SH4DER_PSM_RASTER_UNIFORM 1

#include <math.h>
#include <stdio.h>
#include <string.h>
#include "../include/sh4der_psm_raster.h"

static int fails;
#define CHECK(c) do { if (!(c)) { fails++; fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

#define MAP_N 256u
#define PTS   8000u

static uint16_t depth[MAP_N * MAP_N];
static float gp[PTS][3];
static uint8_t got[PTS];
static uint32_t seed = 4242u;

static float rnd(float lo, float hi) {
    seed = seed * 1664525u + 1013904223u;
    return lo + (hi - lo) * (float)(seed >> 8) * (1.0f / 16777216.0f);
}

static sh4der_psm_cam_t make_cam(void) {
    sh4der_psm_cam_t c;
    const float pitch = 0.12f;

    memset(&c, 0, sizeof c);
    c.eye[0] = 0.0f; c.eye[1] = 1.7f; c.eye[2] = 2.0f;
    c.fwd[0] = 0.0f; c.fwd[1] = -sinf(pitch); c.fwd[2] = -cosf(pitch);
    c.up[0] = 0.0f; c.up[1] = cosf(pitch); c.up[2] = -sinf(pitch);
    c.tan_half = tanf(0.5f * 1.0472f);
    c.aspect = 4.0f / 3.0f;
    c.znear = 0.3f; c.zfar = 60.0f;
    return c;
}

/* a box on the ground, 2 m a side and 2 m high, as twelve triangles */
static void draw_box(sh4der_psm_raster_t *r, float cx, float cz) {
    static const int f[12][3] = { {0,1,2},{0,2,3},{4,6,5},{4,7,6},{0,4,5},{0,5,1},{1,5,6},{1,6,2},{2,6,7},{2,7,3},{3,7,4},{3,4,0} };
    float v[8][3];
    int i;

    for (i = 0; i < 8; i++) {
        v[i][0] = cx + ((i & 1) ^ ((i >> 1) & 1) ? 1.0f : -1.0f);
        v[i][1] = i >= 4 ? 2.0f : 0.0f;
        v[i][2] = cz + ((i >> 1) & 1 ? 1.0f : -1.0f);
    }
    for (i = 0; i < 12; i++) sh4der_psm_raster_tri(r, v[f[i][0]], v[f[i][1]], v[f[i][2]]);
}

/* lit_n against the point form; returns the bytes that differ, and the largest step in *worst */
static unsigned cmp_run(const sh4der_psm_raster_t *r, int axes, float a, float b, int pcf, unsigned *worst) {
    const float ax[3] = { 1.0f, 0.0f, 0.0f }, az[3] = { 0.0f, 0.0f, 1.0f };
    unsigned i, diff = 0u;

    memset(got, 0xa5, sizeof got);
    sh4der_psm_raster_lit_n(r, &gp[0][0], 3u * sizeof(float), PTS, axes ? ax : NULL, axes ? az : NULL, a, b, pcf, got, 1u);
    {                                                         /* XMTRX holds the map's matrix on return */
        const shz_vec4_t v = shz_xmtrx_transform_vec4(shz_vec4_init(gp[7][0], gp[7][1], gp[7][2], 1.0f));
        float h[4];

        sh4der_psm_xform(r->m, gp[7], 1.0f, h);
        CHECK(fabsf(v.x - h[0]) <= 1e-4f * (1.0f + fabsf(h[0])) && fabsf(v.w - h[3]) <= 1e-4f * (1.0f + fabsf(h[3])));
        CHECK(fabsf(v.z - h[2]) <= 1e-4f * (1.0f + fabsf(h[2])));
    }
    for (i = 0; i < PTS; i++) {
        float bias = a, s;
        unsigned e, d;

        if (axes) {
            if (b != 0.0f) {                                  /* lit_n's bias: a + b x the texel's metres */
                float h[4], g1[4], g2[4], texel;

                sh4der_psm_xform(r->m, gp[i], 1.0f, h);
                sh4der_psm_xform(r->m, ax, 0.0f, g1);
                sh4der_psm_xform(r->m, az, 0.0f, g2);
                texel = sh4der_psm_raster_texel_(r, h, 1.0f / h[3], g1, g2, SH4DER_PSM_RASTER_DELTA);
                if (!(texel < SH4DER_PSM_RASTER_TEXEL_MAX)) texel = SH4DER_PSM_RASTER_TEXEL_MAX;
                bias = sh4der_psm_bias(a, b, texel);
            }
            s = sh4der_psm_raster_lit_plane(r, gp[i], ax, az, bias, pcf);
        } else {
            s = sh4der_psm_raster_lit(r, gp[i], a, pcf);
        }
        e = (unsigned)(s * 255.0f + 0.5f);
        d = got[i] > e ? got[i] - e : e - got[i];
        if (d) diff++;
        if (d > *worst) *worst = d;
    }
    return diff;
}

int main(void) {
    const sh4der_psm_cam_t c = make_cam();
    const float up[3] = { 0.0f, 1.0f, 0.0f };
    float sun[3] = { 0.35f, 0.75f, 0.45f }, fit[8][3], corners[8][3], pts[32][3], lo, hi;
    unsigned w, i, k, np;

    sh4der_norm3_(sun);
    sh4der_psm_frustum(&c, 4.0f, c.zfar, corners);           /* the view's ground: what both maps are fitted to */
    np = sh4der_psm_slab_pts((const float (*)[3])corners, up, 0.0f, 1e-3f, pts);
    for (i = 0; i < 8u; i++) {                                /* the depth range: 30 m a side, 0 to 2 m up (the boxes) */
        fit[i][0] = (i & 1u) ? 15.0f : -15.0f;
        fit[i][1] = (i & 2u) ? 2.0f : 0.0f;
        fit[i][2] = (i & 4u) ? 5.0f : -25.0f;
    }
    for (i = 0; i < PTS; i++) { gp[i][0] = rnd(-8.0f, 8.0f); gp[i][1] = 0.0f; gp[i][2] = rnd(-18.0f, 0.0f); }
    for (w = 0; w < 2u; w++) {                                /* 0 uniform, 1 warped */
        sh4der_psm_t map;
        sh4der_psm_raster_t r;
        unsigned total = 0u, worst = 0u, shade = 0u;
        static const float ab[3][2] = { { 0.05f, 0.0f }, { 0.02f, 1.5f }, { 0.0f, 0.0f } };

        CHECK(np >= 3u);
        CHECK(w ? sh4der_psm_build_warp(&map, &c, 4.0f, sun, &pts[0][0], np) : sh4der_psm_build_uniform(&map, sun, &pts[0][0], np));
        CHECK(sh4der_psm_raster_key_range(map.light, &fit[0][0], 3u * sizeof(float), 8u, &lo, &hi));
        CHECK(sh4der_psm_raster_begin(&r, &map, depth, MAP_N, lo - 1.0f, hi + 1.0f));
        draw_box(&r, -2.0f, -8.0f);
        draw_box(&r, 3.0f, -12.0f);
        if (!w) {                                             /* the uniform map is what the uniform form takes */
            CHECK(r.m[3] == 0.0f && r.m[7] == 0.0f && r.m[11] == 0.0f && r.m[15] != 0.0f);
        } else {
            CHECK(!(r.m[3] == 0.0f && r.m[7] == 0.0f && r.m[11] == 0.0f));
        }
        CHECK(shz_dce_shadow_is_uniform(r.m, SH4DER_PSM_TRI_EPS) == !w);   /* the uniform form takes this map, and only this one */
        for (k = 0; k < 3u; k++) {
            int pcf;

            for (pcf = 0; pcf < 2; pcf++) {
                total += cmp_run(&r, 1, ab[k][0], ab[k][1], pcf, &worst);
                total += cmp_run(&r, 0, ab[k][0], 0.0f, pcf, &worst);
            }
        }
        for (i = 0; i < PTS; i++) shade += got[i] != 255u;
        CHECK(shade > PTS / 50u);                             /* the boxes' shadows are on the points */
        if (w) CHECK(worst <= 1u);                            /* warped: the batch as before (within the batch's one byte) */
        CHECK(total * 1000u <= 12u * PTS);                    /* uniform: a byte differs only on a texel's edge or a depth step */
        printf("psm_raster_uniform_test: %s map, %u points x 12 runs: %u bytes differ from the point compares, largest %u\n",
               w ? "warped" : "uniform", PTS, total, worst);
    }
    printf(fails ? "psm_raster_uniform_test: %d FAILED\n" : "psm_raster_uniform_test: ok\n", fails);
    return fails != 0;
}
