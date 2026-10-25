/* SH4DOW-DC foot cones against the game's own FAIRY code (host; tests/test_sh4dow_dc.py builds and runs it). The library's cone, picture, foot finder and range fade must
 * give what src/shadow.c gives: shadow_foot_quad, shadow_foot_texture, shadow_pick_feet, shadow_fairy_range_fade, and (in this file, from level.c fairy_capture) the heel and
 * width. Random sweeps of feet, lights and floors. -DPARITY_STEPS=1 allows one step of difference in the picture (the plain C build rounds a reciprocal differently). */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "shadow.h"
#include "sh4dow_dc.h"

#ifndef PARITY_STEPS
#define PARITY_STEPS 0
#endif

static int fails;
#define CHECK(c, ...) do { if(!(c)) { fails++; if(fails < 40) { printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } } while(0)

static uint32_t rng = 12345u;
static float frand(float lo, float hi) {
    rng = rng * 1664525u + 1013904223u;
    return lo + (hi - lo) * (float)(rng >> 8) * (1.0f / 16777216.0f);
}

/* level.c fairy_capture, the heel and the width (FAIRY_HEEL_BACK 0.7, FAIRY_FOOT_SCALE 0.8, FAIRY_FOOT_MIN 0.03, FAIRY_FOOT_MAX 0.12), the facing = the placement's x axis flattened. */
static void game_place(const float centre[3], float node_r_scaled, const float forward[3], float heel[3], float *radius) {
    const float fx = forward[0], fy = forward[1], fl = sqrtf(fx * fx + fy * fy);

    heel[0] = centre[0]; heel[1] = centre[1]; heel[2] = centre[2];
    if(fl > 1e-4f) {
        const float back = 0.7f * node_r_scaled / fl;

        heel[0] -= fx * back;
        heel[1] -= fy * back;
    }
    {
        const float r = node_r_scaled * 0.8f;

        *radius = r < 0.03f ? 0.03f : r > 0.12f ? 0.12f : r;
    }
}

static void constants(void) {
    CHECK(SH4DOW_FOOT_MIN_LEN == SHADOW_FOOT_MIN_LEN, "min len");
    CHECK(SH4DOW_FOOT_GAIN == SHADOW_FOOT_GAIN, "gain");
    CHECK(SH4DOW_FOOT_MAX_SLOPE == SHADOW_FOOT_MAX_SLOPE, "max slope");
    CHECK(SH4DOW_FOOT_FADE_HEIGHT == SHADOW_FOOT_LIFT, "fade height (the game calls it SHADOW_FOOT_LIFT)");
    CHECK(SH4DOW_FOOT_LIFT == SHADOW_LIFT, "lift off the plane");
    CHECK(SH4DOW_FOOT_MIN_FACING == SHADOW_MIN_FACING, "min facing");
    CHECK(SH4DOW_FOOT_APEX == SHADOW_FOOT_APEX, "apex");
    CHECK(SH4DOW_FOOT_ZONE == SHADOW_FOOT_ZONE, "zone");
    CHECK(SH4DOW_NO_FOOT == SHADOW_NO_FOOT, "no foot");
    CHECK(SH4DOW_FOOT_RANGE == SHADOW_FAIRY_RANGE, "range");
    CHECK(SH4DOW_FOOT_RANGE_FADE == SHADOW_FAIRY_FADE, "range fade");
}

static void quads(void) {
    static const float up[3] = { 0.0f, 0.0f, 1.0f };
    unsigned i, both_off = 0, both_on = 0;

    for(i = 0; i < 40000; i++) {
        shadow_foot_t g;
        sh4dow_foot_t l;
        float hint[3], point[3], normal[3], gq[4][3], lq[4][3], gf, lf, n;
        unsigned k;
        const unsigned flavour = i % 8;

        g.foot[0] = frand(-3.0f, 3.0f); g.foot[1] = frand(-3.0f, 3.0f); g.foot[2] = frand(-0.1f, 0.6f);
        g.radius = frand(0.0f, 0.15f);
        g.away[0] = frand(-1.0f, 1.0f); g.away[1] = frand(-1.0f, 1.0f); g.away[2] = frand(-1.0f, 0.1f);
        if(flavour == 1) { g.away[0] = g.away[1] = 0.0f; g.away[2] = -1.0f; }                    /* straight down */
        if(flavour == 2) { g.away[0] = g.away[1] = g.away[2] = 0.0f; }                            /* no light */
        if(flavour == 3) { g.away[0] *= 20.0f; g.away[1] *= 20.0f; g.away[2] = -0.01f; }         /* the horizon */
        hint[0] = frand(-1.0f, 1.0f); hint[1] = frand(-1.0f, 1.0f); hint[2] = frand(-0.2f, 0.2f);
        normal[0] = frand(-0.6f, 0.6f); normal[1] = frand(-0.6f, 0.6f); normal[2] = frand(0.1f, 1.0f);
        if(flavour == 4) { normal[0] = normal[1] = 0.0f; normal[2] = 1.0f; }
        if(flavour == 5) { normal[0] = frand(-1.0f, 1.0f); normal[2] = frand(-0.2f, 0.3f); }      /* walls and ceilings */
        n = sqrtf(normal[0] * normal[0] + normal[1] * normal[1] + normal[2] * normal[2]);
        if(n < 1e-3f) continue;
        point[0] = g.foot[0] + frand(-0.5f, 0.5f); point[1] = g.foot[1] + frand(-0.5f, 0.5f); point[2] = g.foot[2] - frand(-0.1f, 0.5f);
        l.heel[0] = g.foot[0]; l.heel[1] = g.foot[1]; l.heel[2] = g.foot[2];
        l.away[0] = g.away[0]; l.away[1] = g.away[1]; l.away[2] = g.away[2];
        l.radius = g.radius;

        gf = shadow_foot_quad(&g, hint, point, normal, gq);
        lf = sh4dow_foot_cone(&l, NULL, point, normal, up, hint, lq);
        CHECK((gf > 0.0f) == (lf > 0.0f), "case %u (flavour %u): game fade %g, library %g", i, flavour, gf, lf);
        if(gf > 0.0f && lf > 0.0f) {
            both_on++;
            CHECK(fabsf(gf - lf) <= 2e-5f, "case %u fade %g vs %g", i, gf, lf);
            for(k = 0; k < 4; k++) {
                int a;

                for(a = 0; a < 3; a++)
                    CHECK(fabsf(gq[k][a] - lq[k][a]) <= 2e-4f * (1.0f + fabsf(gq[k][a])), "case %u corner %u axis %d: %g vs %g", i, k, a, gq[k][a], lq[k][a]);
            }
        }
        else
            both_off++;
    }
    CHECK(both_on > 10000 && both_off > 3000, "the sweep covers both sides: %u quads, %u none", both_on, both_off);
    printf("quads: %u compared, %u refused by both\n", both_on, both_off);
}

static void placement(void) {
    static const float up[3] = { 0.0f, 0.0f, 1.0f };
    unsigned i;

    for(i = 0; i < 20000; i++) {
        float centre[3], fwd[3], r, heel[3], radius;
        sh4dow_foot_t f;

        centre[0] = frand(-5.0f, 5.0f); centre[1] = frand(-5.0f, 5.0f); centre[2] = frand(0.0f, 0.3f);
        fwd[0] = frand(-1.0f, 1.0f); fwd[1] = frand(-1.0f, 1.0f); fwd[2] = frand(-0.5f, 0.5f);
        if(i % 11 == 0) fwd[0] = fwd[1] = 0.0f;                               /* facing straight up: no heel shift */
        r = frand(0.005f, 0.3f);
        game_place(centre, r, fwd, heel, &radius);
        sh4dow_foot_place(&f, NULL, centre, r, fwd, up);
        CHECK(fabsf(f.heel[0] - heel[0]) <= 1e-5f && fabsf(f.heel[1] - heel[1]) <= 1e-5f && fabsf(f.heel[2] - heel[2]) <= 1e-6f, "heel %u: (%g %g %g) vs (%g %g %g)", i,
              f.heel[0], f.heel[1], f.heel[2], heel[0], heel[1], heel[2]);
        CHECK(fabsf(f.radius - radius) <= 1e-6f, "width %u: %g vs %g", i, f.radius, radius);
    }
}

static void picture(void) {
    uint16_t g[32 * 32], l[32 * 32];
    unsigned i, off = 0;

    shadow_foot_texture(g, 32);
    sh4dow_foot_texture565(l, 32);
    for(i = 0; i < 32 * 32; i++) {
        const int d5 = (int)(g[i] >> 11) - (int)(l[i] >> 11), d6 = (int)((g[i] >> 5) & 63u) - (int)((l[i] >> 5) & 63u);

        if(g[i] != l[i]) off++;
        CHECK(abs(d5) <= PARITY_STEPS && abs(d6) <= PARITY_STEPS, "texel %u: %04x vs %04x", i, g[i], l[i]);
    }
    if(!PARITY_STEPS)
        CHECK(off == 0, "%u texels differ", off);
    printf("picture: %u of 1024 texels differ by a step\n", off);
}

static void feet_and_range(void) {
    unsigned i;
    float d;

    for(i = 0; i < 20000; i++) {
        float c[24][3], r[24], lo = frand(-1.0f, 0.5f), hi = lo + frand(0.2f, 3.0f);
        uint8_t g[2], l[2];
        unsigned n = 1 + i % 24, k, ng, nl;

        for(k = 0; k < n; k++) {
            c[k][0] = frand(-0.5f, 0.5f); c[k][1] = frand(-0.5f, 0.5f); c[k][2] = frand(lo - 0.1f, hi);
            r[k] = (rng & 7u) ? frand(0.01f, 0.1f) : 0.0f;
        }
        ng = shadow_pick_feet(&c[0][0], r, n, lo, hi, g);
        nl = sh4dow_pick_feet(&c[0][0], r, n, 2, 1, lo, hi, l);
        CHECK(ng == nl && g[0] == l[0] && g[1] == l[1], "feet %u: game %u (%u %u), library %u (%u %u)", i, ng, g[0], g[1], nl, l[0], l[1]);
    }
    for(i = 0; i < 4; i++) {
        const float zoom = i == 0 ? 1.0f : i == 1 ? 2.0f : i == 2 ? 0.5f : 5.0f;

        for(d = 0.0f; d < 120.0f; d += 0.037f)
            CHECK(fabsf(shadow_fairy_range_fade(d, zoom) - sh4dow_foot_range_fade(NULL, d, zoom)) <= 1e-6f, "range fade at %g zoom %g", d, zoom);
    }
}

int main(void) {
    constants();
    quads();
    placement();
    picture();
    feet_and_range();
    if(fails) {
        printf("sh4dow_foot_parity: %d FAILED\n", fails);
        return 1;
    }
    printf("sh4dow_foot_parity: ok\n");
    return 0;
}
