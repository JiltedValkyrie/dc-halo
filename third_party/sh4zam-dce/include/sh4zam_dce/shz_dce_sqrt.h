/* SH4ZAM-DCE: square roots and lengths

   shz_dce_sqrt.h
   Based on SH4ZAM by Falco Girgis (https://github.com/gyrovorbis/sh4zam).
   Copyright (c) 2025, 2026 Falco Girgis and SH4ZAM Contributors.
   MIT License: see ../../LICENSE.
*/

/** \file    shz_dce_sqrt.h
    \brief   Reworks of SH4ZAM's guarded square roots and lengths (Falco Girgis): the zero test
             moved into the shadow of FSRRA. Same signatures, same bits.

    SH4ZAM's guarded routines are written `x == 0 ? 0 : f(FSRRA(x))`: shz_sqrtf, shz_inv_sqrtf,
    shz_hypotf, the vector magnitudes, distances and safe normalisations. Compiled, the compare
    comes first, its branch waits two cycles for the T bit, and the SH-4 issues in order: FSRRA
    and everything after it wait behind that branch. The test costs 3 to 4 cycles a call.

    Here FSRRA is issued first and the test is taken while it runs:

        r = f(FSRRA(x));  if (x == 0) r = 0;

    FSRRA's five cycles hide the compare and the branch; the zero case leaves the fast path.
    The operations and their operands are the ones SH4ZAM executes, so every result off the zero
    path has the same bits.

    The zero path. SH4ZAM's source returns the constant 0. Built with -ffast-math the compiler
    is free to hand back the operand that compared equal to zero, and for SH4ZAM's routines it
    does (measured, -O2 and -O3): shz_sqrtf(-0) is -0, and a denormal, which the SH-4 compares
    as zero (FPSCR.DN = 1), comes back as that denormal. Here the zero is made opaque to the
    optimiser: the result is +0 in every build.

    One more difference on the zero path: FSRRA is executed on the zero (+-0 gives +-infinity,
    FPSCR flag Z) and the product 0 x infinity is discarded (flag V). Both are quiet when the
    FPU's exception enables are off, which is how KallistiOS runs. A program that enables the
    divide-by-zero or the invalid-operation exception keeps SH4ZAM's routines.

    Alignment: none (values in registers).
    Error bound: SH4ZAM's own (FSRRA's); nothing is added.
    Bit-identical to the SH4ZAM routine of the same name: YES in a strict build, for every
    input. In a -ffast-math build: YES for every input off the zero path; on it SH4ZAM's routine
    returns its operand (above) and this one +0, equal as numbers. Tests: memcmp on the SH-4 over
    sweeps with zeros of both signs, denormals, squares that underflow, negatives, infinities.
    Where the compiler can prove the operand is not zero it removes the test from both forms and
    the code is the same.

    Cycles E a call in a loop over an array, SH4ZAM -> here (-O2 / -O3): sqrtf 16 -> 14 / 12,
    inv_sqrtf 12 -> 11 / 9, hypotf 22 -> 20 / 19, vec3_magnitude 25 -> 23 / 21, vec3_magnitude_inv
    21 -> 20 / 18, vec3_distance 31 -> 29 / 28, vec3_normalize_safe 28 -> 25 / 25, vec4_magnitude
    28 -> 26 / 24.

    Use it for: any call site of the SH4ZAM routines named above. shz_dce_override.h maps the
    SH4ZAM names onto these.

    Version: v0.10
*/

#ifndef SHZ_DCE_SQRT_H
#define SHZ_DCE_SQRT_H

#include "shz_dce_cdefs.h"

#ifdef __cplusplus
extern "C" {
#endif

/** \brief Rework of SH4ZAM's shz_sqrtf (Falco Girgis): `x == 0 ? 0 : FSRRA(x) * x`, the test
    taken in FSRRA's shadow. Same special cases: 0 for a zero of either sign and for a denormal
    on the SH-4; NaN for a negative. Bit-identical to shz_sqrtf: YES (the zero path under
    -ffast-math: see the file comment). Cycles E: 16 -> 14 (-O2), 12 (-O3). */
SHZ_FORCE_INLINE float shz_dce_sqrtf(float x) SHZ_NOEXCEPT {
#ifdef SHZ_GNUC
    if (__builtin_constant_p(x))
        return shz_sqrtf(x);
#endif
    const float r = shz_inv_sqrtf_fsrra(x) * x;
    return SHZ_UNLIKELY(x == 0.0f) ? shz_dce_opaquef_(0.0f) : r;
}

/** \brief Rework of SH4ZAM's shz_inv_sqrtf (Falco Girgis): `x == 0 ? 0 : FSRRA(x)`, the test
    taken in FSRRA's shadow. Bit-identical to shz_inv_sqrtf: YES (as shz_dce_sqrtf). Cycles E:
    12 -> 11 (-O2), 9 (-O3). */
SHZ_FORCE_INLINE float shz_dce_inv_sqrtf(float x) SHZ_NOEXCEPT {
#ifdef SHZ_GNUC
    if (__builtin_constant_p(x))
        return shz_inv_sqrtf(x);
#endif
    const float r = shz_inv_sqrtf_fsrra(x);
    return SHZ_UNLIKELY(x == 0.0f) ? shz_dce_opaquef_(0.0f) : r;
}

/** \brief Rework of SH4ZAM's shz_hypotf: shz_dce_sqrtf(x x + y y). Bit-identical to shz_hypotf:
    YES (as shz_dce_sqrtf). Cycles E: 22 -> 20 (-O2), 23 -> 19 (-O3). */
SHZ_FORCE_INLINE float shz_dce_hypotf(float x, float y) SHZ_NOEXCEPT {
#ifdef SHZ_GNUC
    if (__builtin_constant_p(x) && __builtin_constant_p(y))
        return shz_hypotf(x, y);
#endif
    return shz_dce_sqrtf((x * x) + (y * y));
}

/** \brief Reworks of SH4ZAM's shz_vec2_magnitude / shz_vec3_magnitude / shz_vec4_magnitude: the
    length, 0 for a vector whose squared length is zero. Bit-identical: YES. Cycles E (vec3):
    25 -> 23 (-O2), 21 (-O3). */
SHZ_FORCE_INLINE float shz_dce_vec2_magnitude(shz_vec2_t vec) SHZ_NOEXCEPT {
    return shz_dce_sqrtf(shz_vec2_magnitude_sqr(vec));
}

/** \brief See shz_dce_vec2_magnitude. */
SHZ_FORCE_INLINE float shz_dce_vec3_magnitude(shz_vec3_t vec) SHZ_NOEXCEPT {
    return shz_dce_sqrtf(shz_vec3_magnitude_sqr(vec));
}

/** \brief See shz_dce_vec2_magnitude. */
SHZ_FORCE_INLINE float shz_dce_vec4_magnitude(shz_vec4_t vec) SHZ_NOEXCEPT {
    return shz_dce_sqrtf(shz_vec4_magnitude_sqr(vec));
}

/** \brief Reworks of SH4ZAM's shz_vec2_magnitude_inv / shz_vec3_magnitude_inv /
    shz_vec4_magnitude_inv: one over the length, 0 for a vector whose squared length is zero.
    Bit-identical: YES. Cycles E (vec3): 21 -> 20 (-O2), 18 (-O3). */
SHZ_FORCE_INLINE float shz_dce_vec2_magnitude_inv(shz_vec2_t vec) SHZ_NOEXCEPT {
    return shz_dce_inv_sqrtf(shz_vec2_magnitude_sqr(vec));
}

/** \brief See shz_dce_vec2_magnitude_inv. */
SHZ_FORCE_INLINE float shz_dce_vec3_magnitude_inv(shz_vec3_t vec) SHZ_NOEXCEPT {
    return shz_dce_inv_sqrtf(shz_vec3_magnitude_sqr(vec));
}

/** \brief See shz_dce_vec2_magnitude_inv. */
SHZ_FORCE_INLINE float shz_dce_vec4_magnitude_inv(shz_vec4_t vec) SHZ_NOEXCEPT {
    return shz_dce_inv_sqrtf(shz_vec4_magnitude_sqr(vec));
}

/** \brief Reworks of SH4ZAM's shz_vec2_distance / shz_vec3_distance / shz_vec4_distance: the
    length of the difference. Bit-identical: YES. Cycles E (vec3): 31 -> 29 (-O2), 28 (-O3). */
SHZ_FORCE_INLINE float shz_dce_vec2_distance(shz_vec2_t vec1, shz_vec2_t vec2) SHZ_NOEXCEPT {
    return shz_dce_sqrtf(shz_vec2_magnitude_sqr(shz_vec2_sub(vec1, vec2)));
}

/** \brief See shz_dce_vec2_distance. */
SHZ_FORCE_INLINE float shz_dce_vec3_distance(shz_vec3_t vec1, shz_vec3_t vec2) SHZ_NOEXCEPT {
    return shz_dce_sqrtf(shz_vec3_magnitude_sqr(shz_vec3_sub(vec1, vec2)));
}

/** \brief See shz_dce_vec2_distance. */
SHZ_FORCE_INLINE float shz_dce_vec4_distance(shz_vec4_t vec1, shz_vec4_t vec2) SHZ_NOEXCEPT {
    return shz_dce_sqrtf(shz_vec4_magnitude_sqr(shz_vec4_sub(vec1, vec2)));
}

/** \brief Reworks of SH4ZAM's shz_vec2_normalize_safe / shz_vec3_normalize_safe /
    shz_vec4_normalize_safe: the unit vector, the zero vector for a vector whose squared length
    is zero. The scaling is done while the test resolves. Bit-identical: YES. Cycles E (vec3):
    28 -> 25 (-O2), 27 -> 25 (-O3). */
SHZ_FORCE_INLINE shz_vec2_t shz_dce_vec2_normalize_safe(shz_vec2_t vec) SHZ_NOEXCEPT {
    const float sqr_mag = shz_vec2_magnitude_sqr(vec);
    const shz_vec2_t unit = shz_vec2_scale(vec, shz_inv_sqrtf_fsrra(sqr_mag));
    return SHZ_UNLIKELY(sqr_mag == 0.0f) ? shz_vec2_fill(shz_dce_opaquef_(0.0f)) : unit;
}

/** \brief See shz_dce_vec2_normalize_safe. */
SHZ_FORCE_INLINE shz_vec3_t shz_dce_vec3_normalize_safe(shz_vec3_t vec) SHZ_NOEXCEPT {
    const float sqr_mag = shz_vec3_magnitude_sqr(vec);
    const shz_vec3_t unit = shz_vec3_scale(vec, shz_inv_sqrtf_fsrra(sqr_mag));
    return SHZ_UNLIKELY(sqr_mag == 0.0f) ? shz_vec3_fill(shz_dce_opaquef_(0.0f)) : unit;
}

/** \brief See shz_dce_vec2_normalize_safe. */
SHZ_FORCE_INLINE shz_vec4_t shz_dce_vec4_normalize_safe(shz_vec4_t vec) SHZ_NOEXCEPT {
    const float sqr_mag = shz_vec4_magnitude_sqr(vec);
    const shz_vec4_t unit = shz_vec4_scale(vec, shz_inv_sqrtf_fsrra(sqr_mag));
    return SHZ_UNLIKELY(sqr_mag == 0.0f) ? shz_vec4_fill(shz_dce_opaquef_(0.0f)) : unit;
}

#ifdef __cplusplus
}
#endif

#endif /* SHZ_DCE_SQRT_H */
