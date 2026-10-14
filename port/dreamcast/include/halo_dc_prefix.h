/*
HALO_DC_PREFIX.H

Force-included ahead of every game translation unit in the Dreamcast build
(gcc -include). Dreamcast counterpart of OpenCE's halo_linux_prefix.h: it
reproduces the MSVC/XDK environment the decompiled source assumes, on SH4 with
KallistiOS newlib (ILP32, little endian: like the 32-bit x86 the game expects).
*/

#ifndef HALO_DC_PREFIX_H
#define HALO_DC_PREFIX_H

/* system headers first, so the MSVC-flavoured macros below cannot hit newlib's */
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <wchar.h>

/* ---------- XDK architecture selection (MSVC predefines these) */

#define _X86_ 1
#define _M_IX86 600
#define _STDCALL_SUPPORTED 1
#define _INTEGRAL_MAX_BITS 64
#define _USE_MATH_DEFINES
#define __export

/* ---------- MSVC built-in types and calling conventions */

#define __int64 long long
#define __int32 int
#define __int16 short
#define __int8 char
#define __cdecl
#define __stdcall
#define __fastcall
#define __declspec(x)

/* ---------- MSVC inline semantics (every TU gets a private copy) */

/* plain inline gets weak (COMDAT-like) linkage from the generated halo_msvc_semantics.h */
#define __inline __inline__
#define _inline __inline__
#define __forceinline __inline__ __attribute__((always_inline))

#define DECLSPEC_SELECTANY __attribute__((weak))

/* ---------- structured exception handling: only main()'s crash handler uses it */

#define __try if (1)
#define __except(filter) else if (0)
#define __finally
#define __leave

/* ---------- multiplayer limits (network code is not part of the DC build) */

#include "halo_port_limits.h"

#endif /* HALO_DC_PREFIX_H */
