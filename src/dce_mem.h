/* Copy, move and fill for game code, on SH4ZAM.
 *
 * Game code calls dce_memcpy, dce_memmove and dce_memset. On the console they are the
 * compiler's own built-ins, so it still inlines small constant copies and knows a copy only
 * touches its two buffers. Every memcpy, memmove or memset call the compiler then emits goes
 * to the SH4ZAM bodies in dce_mem.c, through an assembler name on the standard declaration.
 * One exception: in a file built at -O2 or -O3, a fixed-size struct assignment of 64 bytes
 * or more is copied by libgcc's word loop (__movmem), not by memcpy.
 * Not shz_memcpy at each call: it is force-inlined, and its alignment dispatch grew weapon.c
 * by 14,202 bytes of code. Not a plain function either: the compiler then assumes any memory
 * may change across the call, and level.c grew by 52 KB.
 * A host build (the tests) uses the compiler's own copies, so no test needs SH4ZAM. */
#ifndef DCE_MEM_H
#define DCE_MEM_H

#include <stddef.h>
#include <string.h>

#if defined(_arch_dreamcast) && defined(__sh__) && !defined(DCE_MEM_BODY)

#define DCE_MEM_STRING(text) #text
#define DCE_MEM_EXPAND(text) DCE_MEM_STRING(text)
#define DCE_MEM_LABEL(name) DCE_MEM_EXPAND(__USER_LABEL_PREFIX__) #name

extern __typeof__(memcpy) memcpy __asm__(DCE_MEM_LABEL(dce_memcpy_out));
extern __typeof__(memmove) memmove __asm__(DCE_MEM_LABEL(dce_memmove_out));
extern __typeof__(memset) memset __asm__(DCE_MEM_LABEL(dce_memset_out));

#endif

#define dce_memcpy(dst, src, bytes) __builtin_memcpy((dst), (src), (bytes))
#define dce_memmove(dst, src, bytes) __builtin_memmove((dst), (src), (bytes))
#define dce_memset(dst, value, bytes) __builtin_memset((dst), (value), (bytes))

#endif
