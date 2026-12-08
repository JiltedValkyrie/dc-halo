/* Host test for src/detail_fade.h (detail layer fade to neutral at the VIDEO MORE detail distance).
 *   gcc -std=gnu17 -O2 -ffast-math -Wall -Wextra -Werror -Isrc -Ithird_party/SH4DER-PVR/third_party/sh4zam/include tests/detail_fade_test.c -lm
 *       -o build/detail_fade_test && build/detail_fade_test
 * The PVR side is modelled the way level.c feeds it: colour byte = trunc(colour x 255) (pack_color), MODULATE + offset
 * src = tex x colour + offset (clamped to 1), blend 2ab: out = 2 src dst, ab: out = src dst. */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include "detail_fade.h"

static int failures;
#define CHECK(cond) do { if (!(cond)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #cond); failures++; } } while (0)
#define EPS 1e-4f

/* One pixel through the detail header: tex and dst in 0..1, colour as the vertex carries it, n the layer's neutral value. */
static float blend(float tex, float dst, float colour, float n) {
    float c = (float)(uint32_t)((colour > 1 ? 1 : colour) * 255.0f) / 255.0f;
    float o = (float)(detail_fade_offset(colour, n) & 255u) / 255.0f;
    float src = tex * c + o;
    if (src > 1) src = 1;
    float out = n == DETAIL_NEUTRAL_MUL ? src * dst : 2.0f * src * dst;
    return out > 1 ? 1 : out;
}

static void test_fade_curve(void) {
    const float far = 12.0f;
    detail_fade_t p = detail_fade_init(far);
    CHECK(detail_fade_at(p, 0.0f) == 0.0f);
    CHECK(detail_fade_at(p, 0.7f * far - 0.01f) == 0.0f);          /* full detail up to 0.7 D */
    CHECK(fabsf(detail_fade_at(p, 0.85f * far) - 0.5f) < EPS);     /* halfway through the last 30% */
    CHECK(fabsf(detail_fade_at(p, far) - 1.0f) < EPS);             /* neutral at D */
    CHECK(detail_fade_at(p, far + 0.01f) == 1.0f);
    CHECK(detail_fade_at(p, 1000.0f) == 1.0f);
    float last = -1.0f;
    for (float r = 0.0f; r < 2.0f * far; r += 0.05f) {             /* monotone */
        float f = detail_fade_at(p, r);
        CHECK(f >= last);
        CHECK(f >= 0.0f && f <= 1.0f);
        last = f;
    }
    for (int i = 0; i < 7; i++) {                                  /* every slider distance but Off: same shape */
        static const float d[7] = { 3, 6, 9, 12, 16, 24, 0.5f };
        detail_fade_t q = detail_fade_init(d[i]);
        CHECK(detail_fade_at(q, 0.69f * d[i]) == 0.0f);
        CHECK(fabsf(detail_fade_at(q, d[i]) - 1.0f) < EPS);
    }
}

static void test_off(void) {
    detail_fade_t p = detail_fade_init(0.0f);   /* detail distance Off: neutral everywhere (draw_detail also returns at once) */
    CHECK(detail_fade_at(p, 0.0f) == 1.0f);
    CHECK(detail_fade_at(p, 5.0f) == 1.0f);
    p = detail_fade_init(-3.0f);
    CHECK(detail_fade_at(p, 0.0f) == 1.0f);
}

static void test_offset_bytes(void) {
    CHECK(detail_fade_offset(1.0f, DETAIL_NEUTRAL_MUL2) == 0u);            /* no fade: no offset */
    CHECK(detail_fade_offset(1.0f, DETAIL_NEUTRAL_MUL) == 0u);
    CHECK(detail_fade_offset(0.0f, DETAIL_NEUTRAL_MUL2) == 0x808080u);     /* faded 2ab: 128 per channel, alpha 0 */
    CHECK(detail_fade_offset(0.0f, DETAIL_NEUTRAL_MUL) == 0xFFFFFFu);      /* faded ab: white */
    CHECK(detail_fade_offset(-1.0f, DETAIL_NEUTRAL_MUL) == 0xFFFFFFu);     /* out-of-range colour is clamped */
    CHECK(detail_fade_offset(2.0f, DETAIL_NEUTRAL_MUL) == 0u);
    CHECK((detail_fade_offset(0.3f, DETAIL_NEUTRAL_MUL) >> 24) == 0u);
}

/* Full detail before 0.7 D, the frame unchanged at D for any texel, and no step anywhere in between. */
static void test_blend(void) {
    const float far = 9.0f, ns[2] = { DETAIL_NEUTRAL_MUL2, DETAIL_NEUTRAL_MUL };
    detail_fade_t p = detail_fade_init(far);
    for (int k = 0; k < 2; k++)
        for (float tex = 0.0f; tex <= 1.0f; tex += 0.125f)
            for (float dst = 0.0f; dst <= 1.0f; dst += 0.25f) {
                float n = ns[k];
                float full = n == DETAIL_NEUTRAL_MUL ? tex * dst : 2.0f * tex * dst;
                if (full > 1) full = 1;
                float near = blend(tex, dst, detail_fade_colour(detail_fade_at(p, 0.5f * far)), n);
                CHECK(fabsf(near - full) < 1.0f / 255.0f);
                float end = blend(tex, dst, detail_fade_colour(detail_fade_at(p, far)), n);
                CHECK(fabsf(end - dst) <= 2.5f / 255.0f);
                float prev = near;
                for (float r = 0.5f * far; r <= far + 0.5f; r += 0.02f) {
                    float out = blend(tex, dst, detail_fade_colour(detail_fade_at(p, r)), n);
                    CHECK(fabsf(out - prev) < 4.0f / 255.0f);     /* smooth: 0.02 wu never jumps */
                    prev = out;
                }
            }
}

/* clip_emit interpolates the colour; the offset is taken from the interpolated colour, so src stays the lerp of the corners. */
static void test_clip_linearity(void) {
    const float n = DETAIL_NEUTRAL_MUL2, tex = 0.8f;
    detail_fade_t p = detail_fade_init(6.0f);
    float ca = detail_fade_colour(detail_fade_at(p, 3.0f)), cb = detail_fade_colour(detail_fade_at(p, 7.0f));
    float sa = tex * ca + n * (1 - ca), sb = tex * cb + n * (1 - cb);
    for (float t = 0.0f; t <= 1.0f; t += 0.1f) {
        float c = ca + (cb - ca) * t;
        float src = tex * c + (float)(detail_fade_offset(c, n) & 255u) / 255.0f;
        CHECK(fabsf(src - (sa + (sb - sa) * t)) < 1.0f / 255.0f);
    }
}

/* draw_detail drops chunks whose nearest box point is past D: any vertex of one is at eye distance > D, so already neutral. */
static void test_dropped_chunks_are_neutral(void) {
    const float far = 12.0f;
    detail_fade_t p = detail_fade_init(far);
    for (float r = far; r < far + 20.0f; r += 0.25f)
        CHECK(fabsf(detail_fade_colour(detail_fade_at(p, r))) < EPS);
}

/* The Chief's armor (detail_mask_colour): OpenCE mixes T1 = (1 - mask) n + mask tex before the blend (rasterizer_xbox_models.c:750-780).
 * Scaling the vertex colour by the mask gives the same pixel, up to the colour byte; mask 0 leaves the frame, the inverse flips it. */
static void test_mask(void) {
    CHECK(fabsf(detail_mask_colour(0.8f, 255, 0) - 0.8f) < EPS);
    CHECK(detail_mask_colour(0.8f, 0, 0) == 0.0f);
    CHECK(fabsf(detail_mask_colour(0.8f, 0, 1) - 0.8f) < EPS);
    CHECK(detail_mask_colour(1.0f, 255, 1) == 0.0f);
    const float ns[2] = { DETAIL_NEUTRAL_MUL2, DETAIL_NEUTRAL_MUL };
    for (int k = 0; k < 2; k++)
        for (int red = 0; red <= 255; red += 15)
            for (float tex = 0.1f; tex < 1.0f; tex += 0.2f) {
                const float n = ns[k], m = (float)red / 255.0f, dst = 0.4f;
                float t1 = (1.0f - m) * n + m * tex;
                float want = n == DETAIL_NEUTRAL_MUL ? t1 * dst : 2.0f * t1 * dst;
                CHECK(fabsf(blend(tex, dst, detail_mask_colour(1.0f, (uint8_t)red, 0), n) - want) < 3.0f / 255.0f);
                CHECK(fabsf(blend(tex, dst, detail_mask_colour(1.0f, (uint8_t)(255 - red), 1), n) - want) < 3.0f / 255.0f);
            }
}

int main(void) {
    test_fade_curve();
    test_off();
    test_offset_bytes();
    test_blend();
    test_clip_linearity();
    test_dropped_chunks_are_neutral();
    test_mask();
    if (failures) {
        printf("detail_fade_test: %d failures\n", failures);
        return 1;
    }
    printf("detail_fade_test: ok\n");
    return 0;
}
