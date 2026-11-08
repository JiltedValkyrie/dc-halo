/* atan2 and asin on SH4ZAM, made precise again (her ruling 2026-11-08: approximate SH4ZAM maths is allowed everywhere, with bound tests).
 * shz_atan2f is a polynomial good to 0.01 rad (0.6 degrees). One Newton step with shz_sincosf takes it close to the true angle: for the
 * vector (x, y) and the estimate a, the residual angle is atan2(y cos a - x sin a, x cos a + y sin a), and the first term of its series is
 * the ratio (the next term, d^3 / 3, is under 4e-7 rad for d = 0.01). Host (libm sin / cos): about 1e-6 rad. SH-4: the game's sin / cos is
 * fsca, which reads its angle in steps of 1 / 65536 turn, so the result can sit up to one step (9.6e-5 rad) off: 0.05 px across a
 * 640 px, 70 degree view. */
#ifndef ATAN2_REFINED_H
#define ATAN2_REFINED_H
#include <sh4zam/shz_sh4zam.h>

/* noinline: inlined twice into one caller (gallery_cam_step via gallery_look_from) sh-elf gcc 15 runs out of registers around the SH4ZAM inline
 * asm (internal compiler error in gen_reg_rtx, vehicle.c path_eval's reason); every caller runs once a frame or at load, so the call costs
 * nothing. unused: not every includer calls it. */
static __attribute__((noinline, unused)) float atan2_refined(float y, float x) {
    const float a = shz_atan2f(y, x);
    const shz_sincos_t sc = shz_sincosf(a);
    const float along = x * sc.cos + y * sc.sin;
    return along > 1.0e-6f ? a + (y * sc.cos - x * sc.sin) * shz_invf(along) : a;
}

/* asin(s), s clamped to [-1, 1], as the atan2 of its two sides: shz_asinf is 5e-3 rad off, and a Newton step on it divides by the cosine. */
static inline float asin_refined(float s) {
    s = shz_clampf(s, -1.0f, 1.0f);
    return atan2_refined(s, shz_sqrtf(1.0f - s * s));
}
#endif
