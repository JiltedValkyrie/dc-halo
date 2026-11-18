/* SH4ZAM-DCE: shared definitions

   shz_dce_cdefs.h
   Based on SH4ZAM by Falco Girgis (https://github.com/gyrovorbis/sh4zam).
   Copyright (c) 2025, 2026 Falco Girgis and SH4ZAM Contributors.
   MIT License: see ../../LICENSE.
*/

/** \file    shz_dce_cdefs.h
    \brief   What every SH4ZAM-DCE header shares: the SH4ZAM include, the version, the
             alignment checks.

    SH4ZAM-DCE is a sister include of SH4ZAM: batch routines and reworked single routines for the
    Dreamcast's SH-4, header only, built on SH4ZAM's types and on its two back ends. Compiled for
    the SH-4 in single-precision mode (SH4ZAM's SHZ_BACKEND is SHZ_SH4) a routine uses FTRV, FIPR
    and FSRRA; anywhere else it is plain C on SH4ZAM's software back end, with the same results
    within the bound its comment states. Nothing here copies a SH4ZAM routine: link SH4ZAM as
    its own library and keep its headers on the include path.

    Every routine's comment says four things:
    - Inputs, and what it leaves behind (XMTRX, for the routines that load it).
    - Alignment. The SH-4 stops on a 16-bit load from an odd address, a 32-bit load off a multiple
      of 4, a 64-bit load off a multiple of 8 (an address error; an emulator carries on). Every
      pointer here states the multiple it needs, and a debug build asserts it.
    - Error bound, for a routine that is approximate (FTRV, FIPR and FSRRA are: see below).
    - Bit-identical: whether the result has the same bits as the scalar expression it replaces,
      on the same machine. Code that must reproduce a result bit for bit takes only the routines
      that say yes.

    FTRV and FIPR are approximate on the SH-4. The manual's bound for one inner product of four
    terms is: maximum error = (largest of the four products) x 2^-23 + (the result) x 2^-23, for
    normalised operands (SH-4 manual, geometric operation instructions). They are also not the
    sum a compiler makes of four multiplies and three adds, so their last bits differ from the
    scalar form, and the manual does not promise the same bits on another SH core. FSRRA is an
    approximation too. The software back end is plain float arithmetic, inside the same bound.

    A cycle count in a comment is an ESTIMATE (E) from a model of the SH7750 pipeline run on the
    compiled code (tests/sh4run), every memory access a cache hit: for comparing two routines,
    not a measurement on a console.

    Version: v0.10
*/

#ifndef SHZ_DCE_CDEFS_H
#define SHZ_DCE_CDEFS_H

#include <assert.h>
#include <stddef.h>
#include <stdint.h>

#include <sh4zam/shz_sh4zam.h>

#define SHZ_DCE_VERSION_MAJOR 0    /**< \brief SH4ZAM-DCE major version. */
#define SHZ_DCE_VERSION_MINOR 10   /**< \brief SH4ZAM-DCE minor version. */
#define SHZ_DCE_VERSION_PATCH 0    /**< \brief SH4ZAM-DCE patch version. */

#if SHZ_VERSION < SHZ_VERSION_INIT(0, 10, 0)
#error "SH4ZAM-DCE needs SH4ZAM 0.10.0 or later"
#endif

#if defined(__BYTE_ORDER__) && defined(__ORDER_LITTLE_ENDIAN__) && __BYTE_ORDER__ != __ORDER_LITTLE_ENDIAN__
#error "SH4ZAM-DCE reads packed data as little-endian words (the Dreamcast's order)"
#endif

/** \brief 1 when the SH-4 paths (FTRV, FIPR, FSRRA) are compiled, 0 on the software back end. */
#if SHZ_BACKEND == SHZ_SH4
#define SHZ_DCE_SH4 1
#else
#define SHZ_DCE_SH4 0
#endif

/** \brief A value made opaque to the optimiser on the SH-4 (an empty asm statement: no
    instruction of its own). With -ffast-math the compiler regroups products and sums by its own
    rules and may replace a constant by an operand that compared equal to it; neither crosses
    this. On the software back end it is the value itself. */
SHZ_FORCE_INLINE float shz_dce_opaquef_(float value) SHZ_NOEXCEPT {
#if SHZ_DCE_SH4
    __asm__("" : "+f" (value));
#endif
    return value;
}

/** \brief True when a pointer is on a multiple of n bytes (n a power of two). */
#define SHZ_DCE_IS_ALIGNED(ptr, n) ((((uintptr_t)(ptr)) & ((uintptr_t)(n) - 1u)) == 0u)

/** \brief A debug build stops here when a pointer is not on the multiple a routine needs: on the
    host, in a test, before a console stops on it without a word. */
#define SHZ_DCE_ASSERT_ALIGNED(ptr, n) assert(SHZ_DCE_IS_ALIGNED((ptr), (n)))

#endif /* SHZ_DCE_CDEFS_H */
