/* #273 (Cortana's finding on #218, measured): an e^x for what depends on TIME (an ease a frame, a decay since an event, a constant-drag flight).
 * SH4ZAM's shz_expf is shz_pow2f(x / ln 2), the fasterpow2 bit trick (third_party/sh4zam include/sh4zam/inline/shz_scalar.inl.h, no SH-4 backend
 * branch: the Dreamcast runs the same code as the host). Its error is up to 3.9 % relative over 0..5 and it reads 0.971 at x = 0, so a step
 * 1 - e^-x at a frame's x of 0.01 comes out 3.6x too big (0.0359 for 0.00995; 2.2x at 0.02, 1.6x at 0.033): eases ran several times too fast and
 * a drag flight did not start at its origin. Shapes (the gaussians of matcap, crt_filter's smear, eye_light's glow) keep shz_expf: no clock there.
 *
 * No SH4ZAM function is accurate here, so this is a hand formula (said, per the SH4ZAM rule): x / 32, the (2,2) Pade approximant
 * (1 + r/2 + r^2/12) / (1 - r/2 + r^2/12), squared 5 times. Within |x| <= 16: relative error under 1.5e-3 (5e-5 within |x| 8); beyond, e^-16 is 1.1e-7
 * and shz_expf's few % of it do not show, so it is used there. Cost: one shz_divf and 9 multiplies: for per-frame and per-event values, never per pixel. */
#ifndef DCE_EXP_H
#define DCE_EXP_H

#include <sh4zam/shz_sh4zam.h>

static inline float dce_expf(float x) {
    if (!(shz_fabsf(x) <= 16.0f)) return shz_expf(x);
    const float r = x * (1.0f / 32.0f), r2 = r * r * (1.0f / 12.0f);
    float e = shz_divf(1.0f + 0.5f * r + r2, 1.0f - 0.5f * r + r2);
    e *= e; e *= e; e *= e; e *= e; e *= e;   /* ^32 */
    return e;
}

#endif
