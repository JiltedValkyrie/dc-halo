/* SH4DER-PVR: vertex colours from a palette test (include/sh4der_colour.h)

   test/colour_test.c
   Copyright (c) 2026 Jilted Valkyrie. See ../LICENSE.

   Host check of the forward: sh4der_colour_ground gives every vertex the plain table add (a run on a line and a run off
   one, every length 0 .. 40); sh4der_colour_models gives every vertex within 2 of 255 a channel of the float form
   albedo x (ambient x a + sun x d), held at 255, over every pair of bytes in steps of 3 for 64 palette entries, and the
   same bytes as sh4der_colour_eval_one; an entry past the palette takes entry 0; no palette writes nothing. The plain C
   path and (make test-shz) SH4ZAM-DCE's.
*/

#include <stdio.h>
#include <string.h>
#include "../include/sh4der_colour.h"

static int fails;
#define CHECK(c) do { if (!(c)) { fails++; fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

#define PAL_N 64u
#define RUN_N 7744u                   /* 88 x 88 pairs of bytes in steps of 3 */

static uint32_t lut_a[256] __attribute__((aligned(32))), lut_s[256] __attribute__((aligned(32)));
static uint32_t out[RUN_N + 8u] __attribute__((aligned(32)));
static uint8_t ao[RUN_N], lit[RUN_N], kind[RUN_N];
static sh4der_colour_pal_t pal[PAL_N] __attribute__((aligned(32)));
static float alb[PAL_N][3];

static unsigned chan(uint32_t c, unsigned k) { return (c >> (16u - 8u * k)) & 255u; }

static uint32_t plain_add(uint32_t a, uint32_t b) {
    uint32_t o = 0xff000000u;
    unsigned k;

    for (k = 0; k < 3u; k++) {
        unsigned s = chan(a, k) + chan(b, k);

        o |= (uint32_t)(s > 255u ? 255u : s) << (16u - 8u * k);
    }
    return o;
}

static void ground(void) {
    unsigned i, n, off;

    for (i = 0; i < 256u; i++) {
        lut_a[i] = 0xff000000u | ((i * 7u) & 255u) << 16 | ((i * 3u) & 255u) << 8 | (255u - i);
        lut_s[i] = 0xff000000u | (i << 16) | ((i * 5u) & 255u) << 8 | ((i * 11u) & 255u);
    }
    for (i = 0; i < RUN_N; i++) { ao[i] = (uint8_t)(i * 13u + 7u); lit[i] = (uint8_t)(i * 29u + 3u); }
    for (off = 0; off < 2u; off++)                          /* on a line, and one vertex off it */
        for (n = 0; n <= 40u; n++) {
            memset(out, 0, sizeof out);
            sh4der_colour_ground(out + off, ao, lit, lut_a, lut_s, n);
            for (i = 0; i < n; i++) CHECK(out[off + i] == plain_add(lut_a[ao[i]], lut_s[lit[i]]));
            CHECK(out[off + n] == 0u);                     /* nothing past the run */
        }
    sh4der_colour_ground(out, ao, lit, lut_a, lut_s, RUN_N);
    for (n = 0, i = 0; i < RUN_N; i++) n += out[i] != plain_add(lut_a[ao[i]], lut_s[lit[i]]);
    CHECK(n == 0u);
    printf("colour_test: ground %u vertices, %u differ from the table add\n", RUN_N, n);
}

static void models(void) {
    const float amb[3] = { 0.45f, 0.50f, 0.62f }, sun[3] = { 0.95f, 0.88f, 0.70f };
    unsigned i, k, worst = 0u, over = 0u;

    for (k = 0; k < PAL_N; k++) {
        alb[k][0] = (float)((k * 37u) % 64u) / 63.0f;
        alb[k][1] = (float)((k * 11u + 5u) % 64u) / 63.0f;
        alb[k][2] = (float)((k * 23u + 9u) % 64u) / 63.0f;
    }
    sh4der_colour_pal_build(pal, (const float (*)[3])alb, PAL_N, amb, sun);
    for (i = 0; i < RUN_N; i++) {
        ao[i] = (uint8_t)((i % 88u) * 3u);
        lit[i] = (uint8_t)((i / 88u) * 3u);
        kind[i] = (uint8_t)((i * 7u) % PAL_N);
    }
    kind[5] = (uint8_t)(PAL_N + 3u);                        /* past the palette: entry 0 */
    sh4der_colour_models(out, kind, ao, lit, pal, PAL_N, RUN_N);
    for (i = 0; i < RUN_N; i++) {
        const unsigned e = kind[i] < PAL_N ? kind[i] : 0u;
        const float a = (float)ao[i] * (1.0f / 255.0f), d = (float)lit[i] * (1.0f / 255.0f);

        CHECK(out[i] == sh4der_colour_eval_one(&pal[e], ao[i], lit[i]));
        CHECK((out[i] >> 24) == 255u);
        for (k = 0; k < 3u; k++) {
            float f = alb[e][k] * (amb[k] * a + sun[k] * d) * 255.0f;
            int want, got = (int)chan(out[i], k), diff;

            if (f > 255.0f) f = 255.0f;
            want = (int)(f + 0.5f);
            diff = got > want ? got - want : want - got;
            if ((unsigned)diff > worst) worst = (unsigned)diff;
            if (diff > 2) over++;
        }
    }
    CHECK(over == 0u);
    CHECK(out[5] == sh4der_colour_eval_one(&pal[0], ao[5], lit[5]));
    memset(out, 0, sizeof out);
    sh4der_colour_models(out, kind, ao, lit, pal, 0u, RUN_N);   /* no palette: nothing written */
    for (k = 0, i = 0; i < RUN_N; i++) k += out[i] != 0u;
    CHECK(k == 0u);
    printf("colour_test: models %u vertices, %u palette entries, worst %u of 255 a channel from the float form\n", RUN_N, PAL_N, worst);
}

int main(void) {
    ground();
    models();
    if (fails) { fprintf(stderr, "colour_test: %d failure(s)\n", fails); return 1; }
    printf("colour_test: ok\n");
    return 0;
}
