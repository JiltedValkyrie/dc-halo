/* SH4ZAM-DCE: SH4ZAM's names on the reworked routines

   shz_dce_override.h
   Based on SH4ZAM by Falco Girgis (https://github.com/gyrovorbis/sh4zam).
   Copyright (c) 2025, 2026 Falco Girgis and SH4ZAM Contributors.
   MIT License: see ../../LICENSE.
*/

/** \file    shz_dce_override.h
    \brief   One include that makes existing calls of SH4ZAM routines compile to their reworks.

    Every rework in SH4ZAM-DCE keeps the signature of the SH4ZAM routine it replaces. This header
    defines the SH4ZAM name as a macro for the rework, so a source file that includes it needs no
    other change:

        #include <sh4zam_dce/shz_dce_override.h>     (it includes SH4ZAM itself first)
        ...
        len = shz_vec3_magnitude(v);                 (compiles to shz_dce_vec3_magnitude(v))

    Two groups.
    - Always: the reworks that return SH4ZAM's bits (shz_dce_sqrt.h): shz_sqrtf, shz_inv_sqrtf,
      shz_hypotf, shz_vec2/3/4_magnitude, shz_vec2/3/4_magnitude_inv, shz_vec2/3/4_distance,
      shz_vec2/3/4_normalize_safe. One stated difference: in a -ffast-math build SH4ZAM's routines
      hand back their operand on the zero path (-0, or a denormal on the SH-4), these give +0.
    - Only with `#define SHZ_DCE_OVERRIDE_APPROX 1` before the include: the reworks whose results
      differ from SH4ZAM's. shz_asinf and shz_acosf (shz_dce_trig.h: closer to the true angle by a
      factor of 850, no NaN past +-1), shz_vec4_normalize (shz_dce_vector.h: FIPR, within 3 ulp),
      and shz_vec3_magnitude becomes the FIPR length (within 2 ulp) instead of the exact one.

    Scope: the macros act on the code that follows them. SH4ZAM's own inline routines were
    compiled before them and keep calling SH4ZAM's originals; that is why the lengths, distances
    and safe normalisations have reworks and lines of their own here. To take one routine back,
    `#undef` its name after the include. The original stays reachable in any file that does not
    include this header.

    Version: v0.10
*/

#ifndef SHZ_DCE_OVERRIDE_H
#define SHZ_DCE_OVERRIDE_H

#include "shz_dce_sqrt.h"
#include "shz_dce_trig.h"
#include "shz_dce_vector.h"

/* the reworks with SH4ZAM's bits */
#define shz_sqrtf                shz_dce_sqrtf
#define shz_inv_sqrtf            shz_dce_inv_sqrtf
#define shz_hypotf               shz_dce_hypotf
#define shz_vec2_magnitude       shz_dce_vec2_magnitude
#define shz_vec3_magnitude       shz_dce_vec3_magnitude
#define shz_vec4_magnitude       shz_dce_vec4_magnitude
#define shz_vec2_magnitude_inv   shz_dce_vec2_magnitude_inv
#define shz_vec3_magnitude_inv   shz_dce_vec3_magnitude_inv
#define shz_vec4_magnitude_inv   shz_dce_vec4_magnitude_inv
#define shz_vec2_distance        shz_dce_vec2_distance
#define shz_vec3_distance        shz_dce_vec3_distance
#define shz_vec4_distance        shz_dce_vec4_distance
#define shz_vec2_normalize_safe  shz_dce_vec2_normalize_safe
#define shz_vec3_normalize_safe  shz_dce_vec3_normalize_safe
#define shz_vec4_normalize_safe  shz_dce_vec4_normalize_safe

/* the reworks whose results differ from SH4ZAM's: asked for by name */
#if defined(SHZ_DCE_OVERRIDE_APPROX) && SHZ_DCE_OVERRIDE_APPROX
#define shz_asinf                shz_dce_asinf
#define shz_acosf                shz_dce_acosf
#define shz_vec4_normalize       shz_dce_vec4_normalize
#undef shz_vec3_magnitude
#define shz_vec3_magnitude       shz_dce_vec3_magnitude_fipr
#endif

#endif /* SHZ_DCE_OVERRIDE_H */
