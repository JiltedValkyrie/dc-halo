#include "flashlight.h"
#include <string.h>
#include <stdint.h>
#include <sh4zam/shz_sh4zam.h>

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
    { uint32_t bits; memcpy(&bits, &sensitivity, sizeof bits); if ((bits & 0x7f800000u) == 0x7f800000u) sensitivity = 1.0f; }   /* NaN or infinite: 100 % (a bit test, -ffast-math may fold x != x) */
    sensitivity = sensitivity < 0.25f ? 0.25f : sensitivity > 4.0f ? 4.0f : sensitivity;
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
        f->power = f->power < 0.0f ? 0.0f : f->power > 1.0f ? 1.0f : f->power;
    }
    f->lum_sum = 0.0f;
    f->lum_count = 0;
}

