/* SH4DER-PVR: the distance fade test (sh4der_distfade.h)

   test/distfade_test.c
   Copyright (c) 2026 Jilted Valkyrie. See ../LICENSE.

   Host check of the layer fade by distance from the eye: off when all zero or made with a reach that is not above 0;
   1 out to the reach less the feather, 0 at the reach and past it, a straight ramp between (a half in the middle), the
   height ignored; falling all the way out; the byte and the mesh form agree with the float; a feather of 0 is a step and
   one longer than the reach ramps over the whole reach; a cell is sent when any corner keeps some of the layer; the
   vertex colour holds k in all four channels and is white with the fade off; and the fade header's blend (k x texture x
   screen + (1 - k) x screen) is the plain multiply at k = 255 and the screen at k = 0. Over a ring-and-spoke lattice
   round the eye (the shadow demo's ground form), every cell with a corner inside the reach less a byte is sent and every
   cell wholly past the reach is not.
*/

#include <math.h>
#include <stdio.h>
#include <string.h>
#include "../include/sh4der_distfade.h"

static int fails;
#define CHECK(c) do { if (!(c)) { fails++; fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)
#define NEAR_(a, b, e) (fabsf((a) - (b)) <= (e))

static void at(float out[3], const float c[3], float d, float ang, float y) {
    out[0] = c[0] + d * cosf(ang); out[1] = y; out[2] = c[2] + d * sinf(ang);
}

static void off_forms(void) {
    sh4der_distfade_t f;
    const float c[3] = { 1.0f, 1.7f, 2.0f }, p[3] = { 900.0f, 0.0f, -900.0f };

    memset(&f, 0, sizeof f);
    CHECK(!sh4der_distfade_on(&f));
    CHECK(sh4der_distfade_k(&f, p) == 1.0f && sh4der_distfade_byte(&f, p) == 255u);
    CHECK(sh4der_distfade_argb_at(&f, 0u) == 0xffffffffu);   /* off: the plain layer's white, whatever the byte */
    CHECK(!sh4der_distfade_make(&f, c, 0.0f, 5.0f) && !sh4der_distfade_on(&f));
    CHECK(!sh4der_distfade_make(&f, c, -3.0f, 5.0f) && !sh4der_distfade_on(&f));
    CHECK(!sh4der_distfade_make(&f, c, NAN, 5.0f) && !sh4der_distfade_on(&f));
    CHECK(!sh4der_distfade_make(&f, c, INFINITY, 5.0f) && !sh4der_distfade_on(&f));
    CHECK(!sh4der_distfade_make(&f, NULL, 20.0f, 5.0f) && !sh4der_distfade_on(&f));
    CHECK(!sh4der_distfade_make(NULL, c, 20.0f, 5.0f));
    CHECK(!sh4der_distfade_on(NULL));
}

static void ends_and_ramp(void) {
    const float c[3] = { 3.0f, 1.7f, -4.0f }, tol = 2e-3f;
    sh4der_distfade_t f;
    float p[3], last = 2.0f;
    unsigned i, a;

    CHECK(sh4der_distfade_make(&f, c, 20.0f, SH4DER_DISTFADE_FEATHER) && sh4der_distfade_on(&f));
    for (a = 0; a < 16u; a++) {
        const float ang = 0.39269908f * (float)a;

        at(p, c, 0.0f, ang, 0.0f);   CHECK(sh4der_distfade_k(&f, p) == 1.0f);
        at(p, c, 14.9f, ang, 50.0f); CHECK(sh4der_distfade_k(&f, p) == 1.0f);   /* the height does not count */
        at(p, c, 14.999f, ang, 0.0f); CHECK(NEAR_(sh4der_distfade_k(&f, p), 1.0f, tol));
        at(p, c, 17.5f, ang, -9.0f); CHECK(NEAR_(sh4der_distfade_k(&f, p), 0.5f, tol));
        at(p, c, 16.25f, ang, 0.0f); CHECK(NEAR_(sh4der_distfade_k(&f, p), 0.75f, tol));
        at(p, c, 20.001f, ang, 0.0f); CHECK(sh4der_distfade_k(&f, p) == 0.0f);
        at(p, c, 25.0f, ang, 0.0f);  CHECK(sh4der_distfade_k(&f, p) == 0.0f && sh4der_distfade_byte(&f, p) == 0u);
        at(p, c, 1e6f, ang, 0.0f);   CHECK(sh4der_distfade_k(&f, p) == 0.0f);
    }
    for (i = 0; i <= 3000u; i++) {                          /* falling all the way out, inside 0 .. 1 */
        float k;

        at(p, c, 0.01f * (float)i, 0.7f, 0.0f);
        k = sh4der_distfade_k(&f, p);
        CHECK(k >= 0.0f && k <= 1.0f && k <= last + 1e-6f);
        last = k;
    }
    p[0] = NAN; p[1] = 0.0f; p[2] = 0.0f;
    CHECK(sh4der_distfade_k(&f, p) == 0.0f);                /* not a number: nothing */

    CHECK(sh4der_distfade_make(&f, c, 20.0f, 0.0f));         /* no feather: a step at the reach */
    at(p, c, 19.99f, 1.0f, 0.0f); CHECK(sh4der_distfade_k(&f, p) == 1.0f);
    at(p, c, 20.01f, 1.0f, 0.0f); CHECK(sh4der_distfade_k(&f, p) == 0.0f);
    CHECK(sh4der_distfade_make(&f, c, 20.0f, -2.0f));        /* a feather under 0 is none */
    at(p, c, 19.99f, 1.0f, 0.0f); CHECK(sh4der_distfade_k(&f, p) == 1.0f);
    CHECK(sh4der_distfade_make(&f, c, 20.0f, 50.0f));        /* longer than the reach: the whole reach */
    at(p, c, 0.0f, 1.0f, 0.0f);  CHECK(sh4der_distfade_k(&f, p) == 1.0f);
    at(p, c, 10.0f, 1.0f, 0.0f); CHECK(NEAR_(sh4der_distfade_k(&f, p), 0.5f, tol));
}

static void bytes_and_colour(void) {
    const float c[3] = { -2.0f, 1.7f, 5.0f };
    static float pos[600][4];                               /* a stride of 16 bytes */
    static uint8_t out[600][2];
    sh4der_distfade_t f;
    unsigned i, kept = 0u, got;

    CHECK(sh4der_distfade_make(&f, c, 12.0f, 5.0f));
    for (i = 0; i < 600u; i++) at(pos[i], c, 0.025f * (float)i, 0.3f * (float)i, 0.0f);   /* 0 .. 15 m */
    memset(out, 0xa5, sizeof out);
    got = sh4der_distfade_bytes(&f, &pos[0][0], sizeof pos[0], 600u, &out[0][0], 2u);
    for (i = 0; i < 600u; i++) {
        const uint8_t b = sh4der_distfade_byte(&f, pos[i]);
        const unsigned e = (unsigned)(sh4der_distfade_k(&f, pos[i]) * 255.0f + 0.5f);

        CHECK(out[i][0] == b && b == e);
        CHECK(out[i][1] == 0xa5u);                          /* the stride's other byte untouched */
        kept += b != 0u;
    }
    CHECK(got == kept && kept > 400u && kept < 600u);
    memset(&f, 0, sizeof f);                                 /* off: every byte 255 */
    CHECK(sh4der_distfade_bytes(&f, &pos[0][0], sizeof pos[0], 600u, &out[0][0], 2u) == 600u);
    for (i = 0; i < 600u; i++) CHECK(out[i][0] == 255u);

    CHECK(sh4der_distfade_quad(0u, 0u, 0u, 0u) == 0);
    CHECK(sh4der_distfade_quad(0u, 0u, 1u, 0u) == 1 && sh4der_distfade_quad(255u, 0u, 0u, 0u) == 1);
    CHECK(sh4der_distfade_tri(0u, 0u, 0u) == 0 && sh4der_distfade_tri(0u, 3u, 0u) == 1);
    CHECK(sh4der_distfade_argb(255u) == 0xffffffffu && sh4der_distfade_argb(0u) == 0u);
    CHECK(sh4der_distfade_argb(0x80u) == 0x80808080u);
    CHECK(sh4der_distfade_make(&f, c, 12.0f, 5.0f) && sh4der_distfade_argb_at(&f, 0x40u) == 0x40404040u);
}

/* The fade header's blend, in the PVR's 0 .. 255 per channel: source = texture x colour (k), its alpha the colour's (k),
   times the destination; destination times 1 - alpha. */
static void blend_form(void) {
    unsigned k, t, s, worst = 0u;

    for (k = 0; k <= 255u; k += 15u)
        for (t = 0; t <= 255u; t += 51u)
            for (s = 0; s <= 255u; s += 51u) {
                const float kf = (float)k / 255.0f, tf = (float)t / 255.0f, sf = (float)s / 255.0f;
                const float out = (tf * kf) * sf + sf * (1.0f - kf), mix = kf * (tf * sf) + (1.0f - kf) * sf;
                const unsigned d = (unsigned)(fabsf(out - mix) * 255.0f + 0.5f);

                if (d > worst) worst = d;
                if (k == 255u) CHECK(NEAR_(out, tf * sf, 1e-6f));   /* the plain multiply layer */
                if (k == 0u) CHECK(NEAR_(out, sf, 1e-6f));          /* nothing drawn */
            }
    CHECK(worst == 0u);
}

/* Rings round the eye, spokes between: cell (r, c) has corners (r, c), (r, c + 1), (r + 1, c), (r + 1, c + 1). */
#define RINGS 40u
#define SPOKES 48u
static void lattice(void) {
    static float g[RINGS + 1u][SPOKES + 1u][3];
    static uint8_t b[RINGS + 1u][SPOKES + 1u];
    const float c[3] = { 0.5f, 1.7f, 14.0f }, reach = 20.0f;
    sh4der_distfade_t f;
    unsigned r, s, sent = 0u, near_missed = 0u, far_sent = 0u;

    for (r = 0; r <= RINGS; r++)
        for (s = 0; s <= SPOKES; s++) at(g[r][s], c, 0.5f + 0.9f * (float)r * (1.0f + 0.03f * (float)r), 0.13f * (float)s, 0.0f);
    CHECK(sh4der_distfade_make(&f, c, reach, 5.0f));
    sh4der_distfade_bytes(&f, &g[0][0][0], 3u * sizeof(float), (RINGS + 1u) * (SPOKES + 1u), &b[0][0], 1u);
    for (r = 0; r < RINGS; r++)
        for (s = 0; s < SPOKES; s++) {
            const int send = sh4der_distfade_quad(b[r][s], b[r][s + 1u], b[r + 1u][s], b[r + 1u][s + 1u]);
            float dmin = 1e9f, dmax = 0.0f;
            unsigned q;

            for (q = 0; q < 4u; q++) {
                const float *p = g[r + (q >> 1)][s + (q & 1u)];
                const float d = sqrtf((p[0] - c[0]) * (p[0] - c[0]) + (p[2] - c[2]) * (p[2] - c[2]));

                if (d < dmin) dmin = d;
                if (d > dmax) dmax = d;
            }
            sent += send != 0;
            if (dmin < reach - 0.02f && !send) near_missed++;   /* a corner keeps more than half a byte: sent */
            if (dmin >= reach && send) far_sent++;              /* wholly past the reach: never sent */
        }
    CHECK(near_missed == 0u && far_sent == 0u);
    CHECK(sent > 0u && sent < RINGS * SPOKES);
    printf("distfade_test: lattice %u cells, %u sent inside a reach of %.0f m\n", RINGS * SPOKES, sent, (double)reach);
}

int main(void) {
    off_forms();
    ends_and_ramp();
    bytes_and_colour();
    blend_form();
    lattice();
    printf(fails ? "distfade_test: %d FAILED\n" : "distfade_test: ok\n", fails);
    return fails != 0;
}
