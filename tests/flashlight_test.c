/* Host test for src/flashlight.c (power ramp, auto switch, beam term, ambient floor).
 *   gcc -std=gnu17 -O2 -ffast-math -Wall -Wextra -Werror -Isrc -Ithird_party/sh4zam/include tests/flashlight_test.c src/flashlight.c -lm
 *       -o build/flashlight_test && build/flashlight_test */
#include <math.h>
#include <stdio.h>
#include "flashlight.h"

static int failures;
#define CHECK(cond) do { if (!(cond)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #cond); failures++; } } while (0)
#define EPS 1e-4f

/* One frame with n near vertices of luminance lum. */
static void frame(flashlight_t *f, float dt, int active, unsigned n, float lum) {
    for (unsigned i = 0; i < n; i++) flashlight_sample(f, 0.0f, 0.0f, 1.0f, lum);
    flashlight_update(f, dt, active);
}

static void test_ramp(float dt, int up_steps, int down_steps) {
    flashlight_t f; flashlight_reset(&f);
    for (int i = 0; i < up_steps - 1; i++) frame(&f, dt, 1, 16, 0.0f);
    CHECK(f.power < 1.0f - 0.01f);
    CHECK(!flashlight_meter(&f));                  /* hud_unit.c:879: meter only at power == 1 */
    frame(&f, dt, 1, 16, 0.0f);
    CHECK(f.power >= 1.0f - EPS);
    frame(&f, dt, 1, 16, 0.0f);                    /* float drift may leave 0.99999 for one frame; then the clamp gives 1.0 */
    CHECK(flashlight_meter(&f));
    f.lum_avg = 1.0f;                              /* steady bright scene: the smoothed luminance is already past the off threshold */
    for (int i = 0; i < down_steps - 1; i++) frame(&f, dt, 1, 16, 1.0f);
    CHECK(f.power > 0.01f);
    CHECK(!flashlight_meter(&f));
    frame(&f, dt, 1, 16, 1.0f);
    CHECK(f.power <= EPS);
}

static void test_hysteresis(void) {
    flashlight_t f; flashlight_reset(&f);
    frame(&f, 1.0f / 30, 1, 16, 0.5f);
    CHECK(!f.wanted);
    frame(&f, 1.0f / 30, 1, 16, 0.17f);            /* between the thresholds: keeps off */
    CHECK(!f.wanted);
    flashlight_reset(&f);
    for (int i = 0; i < 30; i++) frame(&f, 1.0f / 30, 1, 16, 0.02f);
    CHECK(f.wanted);
    for (int i = 0; i < 30; i++) frame(&f, 1.0f / 30, 1, 16, 0.17f);   /* between: keeps on */
    CHECK(f.wanted);
    for (int i = 0; i < 60; i++) frame(&f, 1.0f / 30, 1, 16, 0.5f);
    CHECK(!f.wanted);
    /* fewer than MIN_SAMPLES vertices: no information, state held */
    flashlight_reset(&f);
    for (int i = 0; i < 30; i++) frame(&f, 1.0f / 30, 1, 16, 0.0f);
    CHECK(f.wanted);
    for (int i = 0; i < 30; i++) frame(&f, 1.0f / 30, 1, FLASHLIGHT_MIN_SAMPLES - 1, 1.0f);
    CHECK(f.wanted);
    /* sampling ignores vertices behind the eye and beyond FLASHLIGHT_NEAR */
    flashlight_reset(&f);
    flashlight_sample(&f, 0, 0, -1.0f, 1.0f);
    flashlight_sample(&f, 0, 0, FLASHLIGHT_NEAR + 0.1f, 1.0f);
    CHECK(f.lum_count == 0);
    flashlight_sample(&f, 0, 0, FLASHLIGHT_NEAR - 0.1f, 1.0f);
    CHECK(f.lum_count == 1);
}

static void test_smoothing(void) {
    /* a bimodal scene: alternating dark and bright frames must not flip the switch every frame */
    flashlight_t f; flashlight_reset(&f);
    int flips = 0, prev = 0;
    for (int i = 0; i < 120; i++) {
        frame(&f, 1.0f / 30, 1, 16, (i & 1) ? 0.30f : 0.05f);   /* mean 0.175: inside the band */
        if (f.wanted != prev) { flips++; prev = f.wanted; }
    }
    CHECK(flips <= 1);
    /* a one-frame bright blip while on does not switch off */
    flashlight_reset(&f);
    for (int i = 0; i < 30; i++) frame(&f, 1.0f / 30, 1, 16, 0.02f);
    CHECK(f.wanted);
    frame(&f, 1.0f / 30, 1, 16, 0.6f);
    CHECK(f.wanted);
}

static void test_inactive_reset(void) {
    flashlight_t f; flashlight_reset(&f);
    for (int i = 0; i < 30; i++) frame(&f, 1.0f / 30, 1, 16, 0.0f);
    CHECK(f.power >= 1.0f - EPS && f.wanted);
    frame(&f, 1.0f / 30, 0, 16, 0.0f);
    CHECK(f.power == 0.0f && !f.wanted && f.lum_count == 0);
    /* dt 0 (first frame after load or pause) does not move power */
    for (int i = 0; i < 3; i++) frame(&f, 1.0f / 30, 1, 16, 0.0f);
    float p = f.power;
    frame(&f, 0.0f, 1, 16, 0.0f);
    CHECK(fabsf(f.power - p) < 1e-6f);
    flashlight_reset(&f);
    CHECK(f.power == 0.0f && !f.wanted && !f.lum_seeded && f.lum_count == 0);
}

static void test_term(void) {
    flashlight_t f; flashlight_reset(&f);
    CHECK(flashlight_term(&f, 0, 0, 1.0f) == 0.0f);   /* power 0 */
    f.power = 1.0f;
    float on_axis = flashlight_term(&f, 0, 0, 1.0f);
    CHECK(on_axis > 0.0f);
    CHECK(on_axis <= FLASHLIGHT_STRENGTH + EPS);
    CHECK(flashlight_term(&f, 0, 0, -1.0f) == 0.0f);                    /* behind the eye */
    CHECK(flashlight_term(&f, 0, 0, 0.0f) == 0.0f);
    CHECK(flashlight_term(&f, 0, 0, FLASHLIGHT_RADIUS + 0.01f) == 0.0f); /* past the radius */
    CHECK(flashlight_term(&f, 0, 0, FLASHLIGHT_RADIUS - 0.01f) < 0.01f);
    CHECK(flashlight_term(&f, 1.0f, 0, 1.0f) == 0.0f);                  /* exactly 45 degrees: the light ends */
    CHECK(flashlight_term(&f, 1.2f, 0, 1.0f) == 0.0f);                  /* outside 45 degrees */
    CHECK(flashlight_term(&f, 0.9f, 0, 1.0f) > 0.0f);                   /* just inside */
    /* inside 20 degrees: full spot (only distance falls off) */
    float inner = flashlight_term(&f, 0.3f, 0, 1.0f);                   /* ~16.7 degrees */
    float atten = 1.0f - (0.09f + 1.0f) / (FLASHLIGHT_RADIUS * FLASHLIGHT_RADIUS);
    CHECK(fabsf(inner - atten * FLASHLIGHT_STRENGTH) < 1e-3f);
    /* monotone out of the cone */
    CHECK(flashlight_term(&f, 0.5f, 0, 1.0f) > flashlight_term(&f, 0.7f, 0, 1.0f));
    CHECK(flashlight_term(&f, 0, 0, 1.0f) > flashlight_term(&f, 0, 0, 3.0f));
    /* scales with power */
    f.power = 0.5f;
    CHECK(fabsf(flashlight_term(&f, 0, 0, 1.0f) - on_axis * 0.5f) < 1e-3f);
}

static void test_floor(void) {
    float r = 0, g = 0, b = 0;
    flashlight_floor(&r, &g, &b);
    CHECK(fabsf(r - FLASHLIGHT_FLOOR * 0.5f) < EPS && r == g && g == b);   /* near black becomes grey */
    r = 0.5f; g = 0.2f; b = 0.1f;
    flashlight_floor(&r, &g, &b);                                            /* bright enough: untouched */
    CHECK(r == 0.5f && g == 0.2f && b == 0.1f);
    r = 0.05f; g = 0.025f; b = 0.0125f;                                      /* k = 2, hue kept */
    flashlight_floor(&r, &g, &b);
    CHECK(fabsf(r - 0.10f) < EPS && fabsf(g - 0.05f) < EPS && fabsf(b - 0.025f) < EPS);
    r = 0.02f; g = 0.01f; b = 0.0f;                                          /* k = 5 */
    flashlight_floor(&r, &g, &b);
    CHECK(fabsf(r - 0.10f) < EPS && fabsf(g - 0.05f) < EPS);
    r = 0.012f; g = 0.006f; b = 0.0f;                                        /* k would be 8.3: capped at 6 */
    flashlight_floor(&r, &g, &b);
    CHECK(fabsf(r - 0.072f) < EPS && fabsf(g - 0.036f) < EPS && b == 0.0f);
}

int main(void) {
    test_ramp(1.0f / 30, 6, 24);
    test_ramp(1.0f / 60, 12, 48);
    test_ramp(1.0f / 15, 3, 12);
    test_hysteresis();
    test_smoothing();
    test_inactive_reset();
    test_term();
    test_floor();
    if (failures) { printf("flashlight_test: %d failures\n", failures); return 1; }
    printf("flashlight_test: ok\n");
    return 0;
}
