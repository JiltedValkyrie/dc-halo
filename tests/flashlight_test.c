/* Host test for src/flashlight.c (power ramp, auto switch, beam term, ambient floor).
 *   gcc -std=gnu17 -O2 -ffast-math -Wall -Wextra -Werror -Isrc -Ithird_party/SH4DER-PVR/third_party/sh4zam/include tests/flashlight_test.c src/flashlight.c -lm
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
    CHECK(!flashlight_meter(&f));                  /* hud_unit.c:893: meter only at power == 1 */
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

static void frame_s(flashlight_t *f, float dt, unsigned n, float lum, float sens) {
    for (unsigned i = 0; i < n; i++) flashlight_sample(f, 0.0f, 0.0f, 1.0f, lum);
    flashlight_update_scaled(f, dt, 1, sens);
}

static void test_sensitivity(void) {   /* FLASHLIGHT SENSITIVITY (user 2026-10-29): thresholds x sensitivity; 100 % = 0.12 / 0.22, default 125 % = 0.15 / 0.275 */
    CHECK(FLASHLIGHT_ON_BELOW > 0.1199f && FLASHLIGHT_ON_BELOW < 0.1201f);
    CHECK(FLASHLIGHT_OFF_ABOVE > 0.2199f && FLASHLIGHT_OFF_ABOVE < 0.2201f);
    CHECK(FLASHLIGHT_SENS_DEFAULT > 0.9999f && FLASHLIGHT_SENS_DEFAULT < 1.0001f);
    flashlight_t f; flashlight_reset(&f);
    for (int i = 0; i < 40; i++) frame_s(&f, 1.0f / 30, 16, 0.14f, 1.0f);   /* 100 %: 0.14 is above 0.12, stays off (the old behaviour) */
    CHECK(!f.wanted);
    flashlight_reset(&f);
    for (int i = 0; i < 40; i++) frame_s(&f, 1.0f / 30, 16, 0.14f, 1.25f);   /* 125 %: on below 0.15 */
    CHECK(f.wanted);
    flashlight_reset(&f);
    for (int i = 0; i < 40; i++) frame_s(&f, 1.0f / 30, 16, 0.16f, 1.25f);   /* just above the scaled threshold: stays off */
    CHECK(!f.wanted);
    flashlight_reset(&f);
    for (int i = 0; i < 30; i++) frame_s(&f, 1.0f / 30, 16, 0.02f, 1.25f);
    for (int i = 0; i < 40; i++) frame_s(&f, 1.0f / 30, 16, 0.26f, 1.25f);   /* hysteresis scales too: on stays on up to 0.275 */
    CHECK(f.wanted);
    for (int i = 0; i < 60; i++) frame_s(&f, 1.0f / 30, 16, 0.29f, 1.25f);
    CHECK(!f.wanted);
    flashlight_reset(&f);   /* 200 %: 0.30 is under 0.24? no, over: stays off; 0.20 is under 0.24: on */
    for (int i = 0; i < 40; i++) frame_s(&f, 1.0f / 30, 16, 0.30f, 2.0f);
    CHECK(!f.wanted);
    for (int i = 0; i < 40; i++) frame_s(&f, 1.0f / 30, 16, 0.20f, 2.0f);
    CHECK(f.wanted);
    flashlight_reset(&f);   /* 50 %: 0.07 is above 0.06 */
    for (int i = 0; i < 40; i++) frame_s(&f, 1.0f / 30, 16, 0.07f, 0.5f);
    CHECK(!f.wanted);
    /* the band keeps its width ratio: no flicker for a steady value between the scaled thresholds (0.15 / 0.275 at 125 %) */
    flashlight_reset(&f);
    for (int i = 0; i < 30; i++) frame_s(&f, 1.0f / 30, 16, 0.10f, 1.25f);   /* preload ON: below 0.15 */
    CHECK(f.wanted);
    int flips = 0, prev = f.wanted;
    for (int i = 0; i < 120; i++) { frame_s(&f, 1.0f / 30, 16, 0.21f, 1.25f); if (f.wanted != prev) { flips++; prev = f.wanted; } }
    CHECK(f.wanted && flips == 0);
    flashlight_reset(&f);
    for (int i = 0; i < 30; i++) frame_s(&f, 1.0f / 30, 16, 0.5f, 1.25f);    /* preload OFF: above 0.275 */
    CHECK(!f.wanted);
    flips = 0; prev = f.wanted;
    for (int i = 0; i < 120; i++) { frame_s(&f, 1.0f / 30, 16, 0.21f, 1.25f); if (f.wanted != prev) { flips++; prev = f.wanted; } }
    CHECK(!f.wanted && flips == 0);
    /* a NaN sensitivity reads as 100 % (a NaN compare would keep the state, so these must flip): preload ON, hold 0.5 -> off; preload OFF, hold 0.02 -> on */
    flashlight_reset(&f);
    for (int i = 0; i < 30; i++) frame_s(&f, 1.0f / 30, 16, 0.02f, 1.0f);
    for (int i = 0; i < 40; i++) frame_s(&f, 1.0f / 30, 16, 0.5f, NAN);
    CHECK(!f.wanted);
    flashlight_reset(&f);
    for (int i = 0; i < 30; i++) frame_s(&f, 1.0f / 30, 16, 0.5f, 1.0f);
    for (int i = 0; i < 40; i++) frame_s(&f, 1.0f / 30, 16, 0.02f, NAN);
    CHECK(f.wanted);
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
    /* #275 TORCH: the beam's term is the near add, by distance only: full strength x power at the eye, 0 at and past the reach, linear in d2, lit behind
     * the eye and to the side (the cone is gone: the screen carve shapes the beam, flashlight.h) */
    flashlight_t f; flashlight_reset(&f);
    CHECK(flashlight_term(&f, 0, 0, 1.0f) == 0.0f);   /* power 0 */
    f.power = 1.0f;
    float on_axis = flashlight_term(&f, 0, 0, 1.0f);
    CHECK(on_axis > 0.0f);
    CHECK(on_axis <= FLASHLIGHT_STRENGTH + EPS);
    CHECK(fabsf(FLASHLIGHT_STRENGTH - 0.85f) < 1e-6f);   /* SPOT C, her "Default C" 2026-11-11 (#295) */
    CHECK(fabsf(flashlight_term(&f, 0, 0, 0.0f) - FLASHLIGHT_STRENGTH) < EPS);   /* full at the eye */
    {   /* the beam's colour: red whole, green and blue a little under it (amber, only just) */
        float r = 0.10f, g = 0.20f, b = 0.30f;
        flashlight_add(0.5f, &r, &g, &b);
        CHECK(fabsf(r - 0.60f) < 1e-6f && fabsf(g - (0.20f + 0.5f * FLASHLIGHT_TINT_G)) < 1e-6f && fabsf(b - (0.30f + 0.5f * FLASHLIGHT_TINT_B)) < 1e-6f);
        CHECK(1.0f > FLASHLIGHT_TINT_G && FLASHLIGHT_TINT_G > FLASHLIGHT_TINT_B && FLASHLIGHT_TINT_B >= 0.80f);   /* warm, never orange (SPOT C: 0.82) */
        r = g = b = 0.25f;
        flashlight_add(0.0f, &r, &g, &b);
        CHECK(r == 0.25f && g == 0.25f && b == 0.25f);   /* no beam: the colour as it was */
    }
    CHECK(flashlight_term(&f, 0, 0, -1.0f) > 0.0f);                     /* behind the eye: lit (distance 1) */
    CHECK(flashlight_term(&f, 0, 0, FLASHLIGHT_RADIUS) == 0.0f);        /* at the reach */
    CHECK(flashlight_term(&f, 0, 0, FLASHLIGHT_RADIUS + 0.01f) == 0.0f); /* past the reach */
    CHECK(flashlight_term(&f, 0, 0, FLASHLIGHT_RADIUS - 0.01f) < 0.01f);
    /* no cone: a point 31 and 45 degrees off the view axis, at the same depth, is lit by its distance alone */
    const float inv = 1.0f / (FLASHLIGHT_RADIUS * FLASHLIGHT_RADIUS);
    CHECK(fabsf(flashlight_term(&f, 0.60f, 0, 1.0f) - FLASHLIGHT_STRENGTH * (1.0f - 1.36f * inv)) < 1e-5f);
    CHECK(fabsf(flashlight_term(&f, 1.0f, 0, 1.0f) - FLASHLIGHT_STRENGTH * (1.0f - 2.0f * inv)) < 1e-5f);
    CHECK(fabsf(flashlight_term(&f, 0, 3.0f, 0) - flashlight_term(&f, 0, 0, 3.0f)) < EPS && flashlight_term(&f, 0, 3.0f, 0) > 0.0f);   /* same distance, same light, any side */
    {   /* linear in d2: d2 0, 4, 16 */
        const float a0 = flashlight_term(&f, 0, 0, 0.0f), a1 = flashlight_term(&f, 0, 0, 2.0f), a2 = flashlight_term(&f, 0, 0, 4.0f);
        CHECK(fabsf((a0 - a1) * 4.0f - (a0 - a2)) < 1e-5f);
    }
    /* monotone with distance */
    CHECK(flashlight_term(&f, 0, 0, 1.0f) > flashlight_term(&f, 0, 0, 3.0f));
    {   /* honours the look: its strength and its inverse reach squared */
        flashlight_look_t saved = flashlight_look;
        flashlight_look.strength = 0.2f;
        CHECK(fabsf(flashlight_term(&f, 0, 0, 0.0f) - 0.2f) < EPS);
        flashlight_look.strength = saved.strength;
        flashlight_look.inv_r2 = 1.0f / 16.0f;   /* reach 4 */
        CHECK(flashlight_term(&f, 0, 0, 4.0f) == 0.0f && flashlight_term(&f, 0, 0, 3.0f) > 0.0f);
        flashlight_look = saved;
    }
    /* scales with power */
    f.power = 0.5f;
    CHECK(fabsf(flashlight_term(&f, 0, 0, 1.0f) - on_axis * 0.5f) < 1e-3f);
    f.power = 0.0f;
    CHECK(flashlight_term(&f, 0, 0, 0.0f) == 0.0f && flashlight_term(&f, 0.5f, 0.5f, 0.5f) == 0.0f);   /* off: no light at the eye either */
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

/* F-FLASH-TUNE: the look's defaults are the constants bit for bit, the DEBUG rows' default steps give them back, and the rows reach the spots asked for. */
static void test_look(void) {
    flashlight_t f;
    flashlight_reset(&f);
    f.power = 1.0f;
    flashlight_look_reset();
    const flashlight_look_t def = flashlight_look;
    CHECK(def.radius == FLASHLIGHT_RADIUS && def.inv_r2 == 1.0f / (FLASHLIGHT_RADIUS * FLASHLIGHT_RADIUS) && def.cos2_outer == FLASHLIGHT_COS2_OUTER);
    CHECK(def.inv_cos2 == 1.0f / (FLASHLIGHT_COS2_INNER - FLASHLIGHT_COS2_OUTER) && def.strength == FLASHLIGHT_STRENGTH && def.tint_g == FLASHLIGHT_TINT_G && def.tint_b == FLASHLIGHT_TINT_B);
    /* the tables: the default of each row is the release value */
    CHECK(flt_value(FLT_CORE, 0) == 14 && flt_value(FLT_EDGE, 0) == 22 && flt_value(FLT_REACH, 0) == 6 && flt_value(FLT_AMBER, 0) == 100 && flt_value(FLT_POWER, 0) == 100);
    for (int r = 0; r < FLT_ROWS; r++) {
        CHECK(flt_rows[r].count >= 2 && flt_rows[r].count <= FLT_STEPS_MAX && flt_rows[r].def < flt_rows[r].count);
        for (int i = 1; i < flt_rows[r].count; i++) CHECK(flt_rows[r].value[i] > flt_rows[r].value[i - 1]);
        CHECK(flt_index(r, -100) == 0 && flt_index(r, 100) == flt_rows[r].count - 1);   /* a stray step reads as an end */
        int8_t s = 0; int n = 0;
        while (flt_move(&s, r, 1)) n++;
        CHECK(n == flt_rows[r].count - 1 - flt_rows[r].def && !flt_move(&s, r, 1));
        while (flt_move(&s, r, -1)) n--;
        CHECK(n == -(int)flt_rows[r].def && flt_index(r, s) == 0);
    }
    /* untouched rows (and no rows at all): the constants themselves, not a recomputed cosine */
    const int8_t zero[FLT_ROWS] = { 0 };
    flashlight_look.strength = 9.0f;
    flashlight_look_steps(zero);
    CHECK(flashlight_look.strength == def.strength && flashlight_look.cos2_outer == def.cos2_outer && flashlight_look.inv_cos2 == def.inv_cos2 && flashlight_look.tint_b == def.tint_b);
    flashlight_look.radius = 1.0f;
    flashlight_look_steps(NULL);
    CHECK(flashlight_look.radius == def.radius && flashlight_look.inv_r2 == def.inv_r2);
    const float on_axis = flashlight_term(&f, 0, 0, 1.0f);
    /* the release values through the setter: the same look within rounding */
    flashlight_look_set(14.0f, 22.0f, 6.0f, 100.0f, 100.0f);
    CHECK(fabsf(flashlight_look.cos2_outer - def.cos2_outer) < 1e-4f && fabsf(flashlight_look.inv_cos2 - def.inv_cos2) < 2e-3f && fabsf(flashlight_look.tint_g - def.tint_g) < 1e-6f);
    CHECK(fabsf(flashlight_term(&f, 0, 0, 1.0f) - on_axis) < 1e-5f);
    /* the BEAM shapes: SPOT C is the default (her "Default C" 2026-11-11, #295), XBOX the tag's cone, SPOT A the look before, SPOT B tighter; LEFT wider, RIGHT tighter, CUSTOM goes to SPOT A */
    int8_t a[FLT_ROWS] = { 0 };
    CHECK(flt_beam_of(a) == FLT_BEAM_SPOT_C && flt_beams[FLT_BEAM_XBOX][0] == 20 && flt_beams[FLT_BEAM_XBOX][1] == 45 && flt_beams[FLT_BEAM_XBOX][2] == 6);
    CHECK((int)(5.0f * FLT_METRES_PER_WU + 0.5f) == 15);   /* the REACH row reads 15 M */
    a[FLT_POWER] = 1; CHECK(flt_beam_of(a) == FLT_BEAM_SPOT_C); a[FLT_POWER] = 0;   /* AMBER and POWER are not part of SPOT C's shape: they are the rows' 100 % */
    CHECK(flt_beam_move(a, 1) && flt_beam_of(a) == FLT_BEAM_SPOT_B && !flt_beam_move(a, 1));
    CHECK(a[FLT_AMBER] == 0 && a[FLT_POWER] == 0);   /* SPOT B leaves AMBER and POWER at their defaults */
    CHECK(flt_value(FLT_CORE, a[FLT_CORE]) == 10 && flt_value(FLT_EDGE, a[FLT_EDGE]) == 22 && flt_value(FLT_REACH, a[FLT_REACH]) == 4);
    flashlight_look_steps(a);   /* SPOT B: 10 / 22 degrees, 4 wu (12 m) */
    CHECK(flashlight_term(&f, 0, 0, 3.99f) > 0.0f && flashlight_term(&f, 0, 0, 4.01f) == 0.0f && flashlight_term(&f, 0.42f, 0, 1.0f) > 0.0f);   /* SPOT B's reach 4 wu; lit by distance, no cone */
    CHECK(flt_beam_move(a, -1) && flt_beam_of(a) == FLT_BEAM_SPOT_C);
    for (int r = 0; r < FLT_ROWS; r++) CHECK(a[r] == 0);   /* SPOT C from SPOT B: the release look, all five rows */
    CHECK(flt_beam_move(a, -1) && flt_beam_of(a) == FLT_BEAM_SPOT_A);   /* SPOT A: 14 / 30 degrees, 7 wu, AMBER 50 %, POWER 50 % (about the look before #295) */
    CHECK(flt_value(FLT_CORE, a[FLT_CORE]) == 14 && flt_value(FLT_EDGE, a[FLT_EDGE]) == 30 && flt_value(FLT_REACH, a[FLT_REACH]) == 7 && flt_value(FLT_AMBER, a[FLT_AMBER]) == 50 && flt_value(FLT_POWER, a[FLT_POWER]) == 50);
    a[FLT_POWER] += 1; CHECK(flt_beam_of(a) == -1); a[FLT_POWER] -= 1;   /* SPOT A holds all five rows: POWER moved is CUSTOM */
    flt_beam_set(a, FLT_BEAM_SPOT_C);
    /* F-LIGHT-MODES (Parity's review): the lamps' two rows ride in the same table but are no part of a beam: at their defaults or moved, BEAM reads the same shape, and
     * choosing a shape leaves them where they are */
    CHECK(sizeof(flt_beams[0]) / sizeof(flt_beams[0][0]) == FLT_FLASH_ROWS && FLT_FLASH_ROWS == FLT_FILL && FLT_ROWS == FLT_FLASH_ROWS + 2);
    CHECK(a[FLT_FILL] == 0 && a[FLT_SWEEP] == 0 && flt_beam_of(a) == FLT_BEAM_SPOT_C && flt_value(FLT_FILL, 0) == 25 && flt_value(FLT_SWEEP, 0) == 80);
    a[FLT_FILL] = 2; a[FLT_SWEEP] = -4; CHECK(flt_beam_of(a) == FLT_BEAM_SPOT_C);
    CHECK(flt_beam_move(a, 1) && flt_beam_of(a) == FLT_BEAM_SPOT_B && a[FLT_FILL] == 2 && a[FLT_SWEEP] == -4);
    CHECK(flt_beam_move(a, -1) && flt_beam_of(a) == FLT_BEAM_SPOT_C && a[FLT_FILL] == 2 && a[FLT_SWEEP] == -4);
    a[FLT_FILL] = 0; a[FLT_SWEEP] = 0;
    CHECK(flt_beam_move(a, -1) && flt_beam_of(a) == FLT_BEAM_SPOT_A && flt_beam_move(a, -1) && flt_beam_of(a) == FLT_BEAM_XBOX && !flt_beam_move(a, -1));
    CHECK(flt_value(FLT_CORE, a[FLT_CORE]) == 20 && flt_value(FLT_EDGE, a[FLT_EDGE]) == 45 && flt_value(FLT_REACH, a[FLT_REACH]) == 6);
    flashlight_look_steps(a);   /* XBOX: the tag's 20 / 45 degrees, 6 wu */
    CHECK(flashlight_term(&f, 0.9f, 0, 1.0f) > 0.0f && flashlight_term(&f, 1.05f, 0, 1.0f) > 0.0f && flashlight_term(&f, 0, 0, 5.9f) > 0.0f && flashlight_term(&f, 0, 0, 6.01f) == 0.0f);   /* XBOX's reach 6 wu; no cone */
    CHECK(fabsf(flashlight_term(&f, 0.3f, 0, 1.0f) - (1.0f - 1.09f / 36.0f) * FLASHLIGHT_STRENGTH) < 1e-3f);   /* 16.7 degrees: inside the tag's full-strength 20 */
    CHECK(flt_move(&a[FLT_EDGE], FLT_EDGE, -1) && flt_beam_of(a) == -1 && flt_beam_move(a, 1) && flt_beam_of(a) == FLT_BEAM_SPOT_A);   /* CUSTOM, then either way: SPOT A */
    a[FLT_EDGE] = 1; CHECK(flt_beam_of(a) == -1 && flt_beam_move(a, -1) && flt_beam_of(a) == FLT_BEAM_SPOT_A);
    /* AMBER and POWER: 0 % is white, percentages of the release look (SPOT C, #295: 0.85, tint 0.94 / 0.82) */
    flashlight_look_set(14.0f, 30.0f, 5.0f, 0.0f, 200.0f);
    CHECK(flashlight_look.tint_g == 1.0f && flashlight_look.tint_b == 1.0f && fabsf(flashlight_look.strength - 1.7f) < 1e-6f);
    flashlight_look_set(14.0f, 30.0f, 5.0f, 400.0f, 25.0f);
    CHECK(fabsf(flashlight_look.tint_g - 0.76f) < 1e-5f && fabsf(flashlight_look.tint_b - 0.28f) < 1e-5f && fabsf(flashlight_look.strength - 0.2125f) < 1e-6f);
    /* an edge inside the core is pushed 2 degrees outside it: the cone never inverts */
    flashlight_look_set(28.0f, 16.0f, 6.0f, 100.0f, 100.0f);
    CHECK(flashlight_look.inv_cos2 > 0.0f && flashlight_term(&f, 0, 0, 1.0f) > 0.0f && flashlight_term(&f, 0.7f, 0, 1.0f) > 0.0f);   /* the cone is gone (#275): distance only */
    flashlight_look_reset();
    CHECK(flashlight_term(&f, 0, 0, 1.0f) == on_axis);
}

/* #276 OpenCE units.c:6196-6299: a press toggles, the click comes with each switch, +1/6 a tick up and -1/24 down, the battery lasts 2 minutes on (3600 ticks) and
 * fills in 30 s off (900 ticks), at 0 it switches itself off, on needs more than 0.2, a seat or death turns it off and a seated unit cannot switch it on. */
static void test_unit_light(void) {
    flashlight_unit_t u;
    flashlight_unit_reset(&u);
    CHECK(!u.on && u.power == 0.0f && u.battery == 1.0f);
    CHECK(flashlight_unit_tick(&u, 1, 0, 0) == 1 && u.on);   /* the press: on, click */
    for (int t = 1; t < 6; t++) CHECK(!flashlight_unit_tick(&u, 0, 0, 0));
    CHECK(fabsf(u.power - 1.0f) < EPS);   /* six ticks = 0.2 s */
    CHECK(flashlight_unit_tick(&u, 1, 0, 0) == 1 && !u.on);   /* the next press: off */
    for (int t = 0; t < 24; t++) flashlight_unit_tick(&u, 0, 0, 0);
    CHECK(u.power == 0.0f);   /* 24 ticks = 0.8 s down */
    /* a full battery runs out in 3600 ticks, then the light switches itself off with a click */
    flashlight_unit_reset(&u);
    flashlight_unit_tick(&u, 1, 0, 0);
    int ticks = 1, clicks = 0;
    while (u.on && ticks < 5000) { clicks += flashlight_unit_tick(&u, 0, 0, 0); ticks++; }
    CHECK(!u.on && clicks == 1 && ticks >= 3599 && ticks <= 3602);
    CHECK(flashlight_unit_tick(&u, 1, 0, 0) == 0 && !u.on);   /* empty: a press does nothing */
    int fill = 0;
    while (u.battery <= FLASHLIGHT_BATTERY_MIN_ON && fill < 2000) { flashlight_unit_tick(&u, 0, 0, 0); fill++; }
    CHECK(fill >= 179 && fill <= 182);   /* 0.2 of the 900 ticks a full refill takes */
    CHECK(flashlight_unit_tick(&u, 1, 0, 0) == 1 && u.on);
    for (int t = 0; t < 100; t++) flashlight_unit_tick(&u, 0, 0, 0);   /* 0.2 of a battery: 720 ticks */
    CHECK(u.on);
    /* a seat turns it off and a seated unit cannot switch it on; death turns it off */
    CHECK(flashlight_unit_tick(&u, 0, 1, 0) == 0 && !u.on);
    CHECK(flashlight_unit_tick(&u, 1, 1, 0) == 0 && !u.on);
    for (int t = 0; t < 100; t++) flashlight_unit_tick(&u, 0, 0, 0);   /* off: back over 0.2 */
    CHECK(flashlight_unit_tick(&u, 1, 0, 0) == 1 && u.on);
    flashlight_unit_tick(&u, 0, 0, 1);
    CHECK(!u.on);
    /* a full battery stays at 1 + one tick's fill at most */
    flashlight_unit_reset(&u);
    for (int t = 0; t < 100; t++) flashlight_unit_tick(&u, 0, 0, 0);
    CHECK(u.battery >= 1.0f && u.battery < 1.0f + FLASHLIGHT_BATTERY_FILL + EPS);
}

int main(void) {
    test_unit_light();
    test_look();
    test_ramp(1.0f / 30, 6, 24);
    test_ramp(1.0f / 60, 12, 48);
    test_ramp(1.0f / 15, 3, 12);
    test_hysteresis();
    test_sensitivity();
    test_smoothing();
    test_inactive_reset();
    test_term();
    test_floor();
    if (failures) { printf("flashlight_test: %d failures\n", failures); return 1; }
    printf("flashlight_test: ok\n");
    return 0;
}
