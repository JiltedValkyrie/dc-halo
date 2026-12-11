#include "flashlight.h"
#include <string.h>
#include <stdint.h>
#include <sh4zam/shz_sh4zam.h>
#include "dce_mem.h"

#define LOOK_DEFAULTS { FLASHLIGHT_RADIUS, 1.0f / (FLASHLIGHT_RADIUS * FLASHLIGHT_RADIUS), FLASHLIGHT_COS2_OUTER, 1.0f / (FLASHLIGHT_COS2_INNER - FLASHLIGHT_COS2_OUTER), \
                        FLASHLIGHT_STRENGTH, FLASHLIGHT_TINT_G, FLASHLIGHT_TINT_B }
flashlight_look_t flashlight_look = LOOK_DEFAULTS;

void flashlight_look_reset(void) { flashlight_look = (flashlight_look_t)LOOK_DEFAULTS; }

/* Not per frame (a row changed, a level started): the cosines through SH4ZAM. The default rows give the constants themselves (flashlight_look_steps). */
void flashlight_look_set(float core_deg, float edge_deg, float reach, float amber_pct, float power_pct) {
    flashlight_look_t *k = &flashlight_look;
    core_deg = shz_clampf(core_deg, 1.0f, 80.0f);
    edge_deg = shz_clampf(edge_deg, core_deg + 2.0f, 85.0f);
    reach = shz_clampf(reach, 0.5f, 16.0f);
    const float ci = shz_cosf_deg(core_deg), co = shz_cosf_deg(edge_deg), amber = shz_clampf(amber_pct, 0.0f, 400.0f) * 0.01f;
    k->radius = reach;
    k->inv_r2 = shz_invf(reach * reach);
    k->cos2_outer = co * co;
    k->inv_cos2 = shz_invf(ci * ci - co * co);
    k->strength = FLASHLIGHT_STRENGTH * shz_clampf(power_pct, 0.0f, 400.0f) * 0.01f;
    k->tint_g = 1.0f - (1.0f - FLASHLIGHT_TINT_G) * amber;
    k->tint_b = 1.0f - (1.0f - FLASHLIGHT_TINT_B) * amber;
}

void flashlight_look_steps(const int8_t step[FLT_ROWS]) {
    int all_default = 1;
    for (int r = 0; step && r < FLT_FLASH_ROWS; r++) all_default &= flt_index(r, step[r]) == (int)flt_rows[r].def;   /* the lamp rows (FLT_FILL, FLT_SWEEP) are level.c's */
    if (all_default) { flashlight_look_reset(); return; }   /* the constants, bit for bit: a release image and an untouched dev image draw the same */
    flashlight_look_set((float)flt_value(FLT_CORE, step[FLT_CORE]), (float)flt_value(FLT_EDGE, step[FLT_EDGE]), (float)flt_value(FLT_REACH, step[FLT_REACH]),
                        (float)flt_value(FLT_AMBER, step[FLT_AMBER]), (float)flt_value(FLT_POWER, step[FLT_POWER]));
}

void flashlight_reset(flashlight_t *f) {
    f->power = 0.0f;
    f->wanted = 0;
    f->lum_sum = 0.0f;
    f->lum_count = 0;
    f->lum_avg = 0.0f;
    f->lum_seeded = 0;
}

void flashlight_update(flashlight_t *f, float dt, int active) { flashlight_update_scaled(f, dt, active, 1.0f); }

void flashlight_update_scaled(flashlight_t *f, float dt, int active, float sensitivity) {
    { uint32_t bits; dce_memcpy(&bits, &sensitivity, sizeof bits); if ((bits & 0x7f800000u) == 0x7f800000u) sensitivity = 1.0f; }   /* NaN or infinite: 100 % (a bit test, -ffast-math may fold x != x) */
    sensitivity = shz_clampf(sensitivity, 0.25f, 4.0f);
    if (!active) {
        f->power = 0.0f;
        f->wanted = 0;
        f->lum_seeded = 0;
    } else {
        if (f->lum_count >= FLASHLIGHT_MIN_SAMPLES) {
            float lum = f->lum_sum / (float)f->lum_count;
            if (!f->lum_seeded) { f->lum_avg = lum; f->lum_seeded = 1; }
            else {
                float k = dt * FLASHLIGHT_SMOOTH_RATE;
                if (k > 1.0f) k = 1.0f;
                f->lum_avg += (lum - f->lum_avg) * k;
            }
            if (f->lum_avg < FLASHLIGHT_ON_BELOW * sensitivity) f->wanted = 1;
            else if (f->lum_avg > FLASHLIGHT_OFF_ABOVE * sensitivity) f->wanted = 0;
        }
        float ticks = dt * 30.0f;
        f->power += f->wanted ? ticks * (1.0f / 6.0f) : -ticks * (1.0f / 24.0f);
        f->power = shz_saturatef(f->power);
    }
    f->lum_sum = 0.0f;
    f->lum_count = 0;
}

