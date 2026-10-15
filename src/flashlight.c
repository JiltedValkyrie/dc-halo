#include "flashlight.h"
#include <sh4zam/shz_sh4zam.h>

void flashlight_reset(flashlight_t *f) {
    f->power = 0.0f;
    f->wanted = 0;
    f->lum_sum = 0.0f;
    f->lum_count = 0;
    f->lum_avg = 0.0f;
    f->lum_seeded = 0;
}

void flashlight_sample(flashlight_t *f, float x, float y, float z, float lum) {
    if (z > 0.0f && x * x + y * y + z * z < FLASHLIGHT_NEAR * FLASHLIGHT_NEAR) {
        f->lum_sum += lum;
        f->lum_count++;
    }
}

void flashlight_update(flashlight_t *f, float dt, int active) {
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
            if (f->lum_avg < FLASHLIGHT_ON_BELOW) f->wanted = 1;
            else if (f->lum_avg > FLASHLIGHT_OFF_ABOVE) f->wanted = 0;
        }
        float ticks = dt * 30.0f;
        f->power += f->wanted ? ticks * (1.0f / 6.0f) : -ticks * (1.0f / 24.0f);
        f->power = f->power < 0.0f ? 0.0f : f->power > 1.0f ? 1.0f : f->power;
    }
    f->lum_sum = 0.0f;
    f->lum_count = 0;
}

float flashlight_term(const flashlight_t *f, float x, float y, float z) {
    if (z <= 0.0f || f->power <= 0.0f) return 0.0f;
    float d2 = x * x + y * y + z * z;
    float atten = 1.0f - d2 * (1.0f / (FLASHLIGHT_RADIUS * FLASHLIGHT_RADIUS));
    if (atten <= 0.0f) return 0.0f;
    float spot = (shz_divf_fsrra(z * z, d2) - FLASHLIGHT_COS2_OUTER) * (1.0f / (FLASHLIGHT_COS2_INNER - FLASHLIGHT_COS2_OUTER));
    if (spot <= 0.0f) return 0.0f;
    if (spot > 1.0f) spot = 1.0f;
    return spot * spot * (3.0f - 2.0f * spot) * atten * f->power * FLASHLIGHT_STRENGTH;
}

void flashlight_floor(float *r, float *g, float *b) {
    float m = *r > *g ? (*r > *b ? *r : *b) : (*g > *b ? *g : *b);
    if (m >= FLASHLIGHT_FLOOR) return;
    if (m < 0.01f) { *r = *g = *b = FLASHLIGHT_FLOOR * 0.5f; return; }
    float k = FLASHLIGHT_FLOOR / m;
    if (k > 6.0f) k = 6.0f;
    *r *= k; *g *= k; *b *= k;
}
