/*
    ██████╗  ██████╗ ██████╗██╗     ██╗   ██╗███████╗██╗ ██████╗ ███╗   ██╗
   ██╔═══██╗██╔════╝██╔════╝██║     ██║   ██║██╔════╝██║██╔═══██╗████╗  ██║
   ██║   ██║██║     ██║     ██║     ██║   ██║███████╗██║██║   ██║██╔██╗ ██║
   ██║   ██║██║     ██║     ██║     ██║   ██║╚════██║██║██║   ██║██║╚██╗██║
   ╚██████╔╝╚██████╗╚██████╗███████╗╚██████╔╝███████║██║╚██████╔╝██║ ╚████║
    ╚═════╝  ╚═════╝ ╚═════╝╚══════╝ ╚═════╝ ╚══════╝╚═╝ ╚═════╝ ╚═╝  ╚═══╝
   ██╗      ██████╗  ██████╗ ██╗  ██╗
   ██║     ██╔═══██╗██╔═══██╗██║ ██╔╝
   ██║     ██║   ██║██║   ██║█████╔╝
   ██║     ██║   ██║██║   ██║██╔═██╗
   ███████╗╚██████╔╝╚██████╔╝██║  ██╗
   ╚══════╝ ╚═════╝  ╚═════╝ ╚═╝  ╚═╝

   SH4DER-PVR: how plainly baked corner darkening reads: a curve on the occlusion share

   sh4der_aolook.h
   Copyright (c) 2026 Jilted Valkyrie
   See ../LICENSE.

   RECOMMENDED (nothing here is measured as this code; wiki/limits/header-recommended.md)
   Start with: SH4DER_AOLOOK_STRONG (the share squared) for a scene lit mostly by sun, where the occlusion only darkens the ambient part
   Cost:       NOT MEASURED. ESTIMATE: 1 to 3 multiplies, once a table entry (a 256-entry table made when the light or the look changes); nothing a vertex or a frame
   Status:     PROTOTYPE: host tested (test/aolook_test.c); NOT RUN on a console
   Do:         apply it where the table of ambient parts is made (a baked byte -> a share), not to the baked bytes
   Do not:     use it to change the bake (the bytes stay the plain occlusion, so the look can change with no new bake)
   Maturity:   PROTOTYPE v0.1
*/

/** \file    sh4der_aolook.h
    \brief   A curve on a baked occlusion share (0 closed .. 1 open) that makes corner darkening read plainly.

    Baked occlusion multiplies only the ambient light, so where the sun lights a scene most of the darkening is hidden. A curve on the
    share deepens the creases and leaves open surfaces alone (the share 1 stays 1, 0 stays 0, nothing goes above the plain value):

    - SH4DER_AOLOOK_PLAIN:   the share as baked.
    - SH4DER_AOLOOK_STRONG:  the share squared.
    - SH4DER_AOLOOK_DEEP:    the share to the fourth.

    Version and maturity: wiki/status/maturity.md
    The effect: darker creases and corners from the same baked bytes.
    Developed for: the playable town (the shadow demo's AO row).
    Use it for: any scene that colours from a baked occlusion byte through a table.

    \author Jilted Valkyrie
*/

#ifndef SH4DER_AOLOOK_H
#define SH4DER_AOLOOK_H

#ifdef __cplusplus
extern "C" {
#endif

#define SH4DER_AOLOOK_PLAIN  0u
#define SH4DER_AOLOOK_STRONG 1u
#define SH4DER_AOLOOK_DEEP   2u
#define SH4DER_AOLOOK_N      3u

/** \brief The share `a` (0 .. 1) through the look (an unknown look is plain). */
static inline float sh4der_aolook_share(unsigned look, float a) {
    if (!(a > 0.0f)) return 0.0f;
    if (a > 1.0f) a = 1.0f;
    if (look == SH4DER_AOLOOK_STRONG) return a * a;
    if (look == SH4DER_AOLOOK_DEEP) { const float b = a * a; return b * b; }
    return a;
}

/** \brief The name of a look, for a panel row. */
static inline const char *sh4der_aolook_name(unsigned look) {
    return look == SH4DER_AOLOOK_STRONG ? "STRONG (share squared)" : look == SH4DER_AOLOOK_DEEP ? "DEEP (share ^4)" : "PLAIN (as baked)";
}

#ifdef __cplusplus
}
#endif

#endif /* SH4DER_AOLOOK_H */
