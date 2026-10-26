/* SH4DER-CORE

   sh4der_core.c
   Copyright (c) 2026 Jilted Valkyrie
   See ../LICENSE.

   The shared non-inline parts: the breath tracker and the glint.
*/

#include "sh4der_core.h"

float sh4der_breath_raw(const float chest[3], const float origin[3], const float forward[3]) {
    return (chest[0] - origin[0]) * forward[0] + (chest[1] - origin[1]) * forward[1] + (chest[2] - origin[2]) * forward[2];
}

void sh4der_breath_reset(sh4der_breath_t *b) {
    b->head = b->count = 0;
}

float sh4der_breath_push(sh4der_breath_t *b, float raw) {
    float lo, hi, span;
    unsigned i;

    if (!sh4der_finite_(raw))
        return 0.5f;
    if (b->head >= SH4DER_BREATH_WINDOW || b->count > SH4DER_BREATH_WINDOW)
        b->head = b->count = 0;   /* not zeroed or reset: start again */
    b->ring[b->head] = raw;
    b->head = (uint16_t)(b->head + 1 == SH4DER_BREATH_WINDOW ? 0 : b->head + 1);
    if (b->count < SH4DER_BREATH_WINDOW)
        b->count++;
    lo = hi = raw;
    for (i = 0; i < b->count; i++) {
        float v = b->ring[i];

        if (v < lo)
            lo = v;
        if (v > hi)
            hi = v;
    }
    span = hi - lo;
    if (span < SH4DER_BREATH_SPAN)
        span = SH4DER_BREATH_SPAN;
    return sh4der_sat_(sh4der_div_(raw - 0.5f * (lo + hi), span) + 0.5f);
}

float sh4der_glint(float depth, float fade) {
    if (!sh4der_finite_(depth) || !sh4der_finite_(fade) || depth <= 0.0f)
        return 0.0f;
    return SH4DER_GLINT_BRIGHTNESS * sh4der_sat_((depth - SH4DER_GLINT_FAR) * (1.0f / (SH4DER_GLINT_NEAR - SH4DER_GLINT_FAR))) * sh4der_sat_(fade);
}
