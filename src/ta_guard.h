/* TA submit guard (#439 / the RT audit, 2026-11-18): what pvr_prim may send. A polygon or sprite header, a vertex and a user tile clip are the commands this game sends; anything else (type 0 = end of
 * list, which is what a header nobody compiled starts with, 2 = object list set, 3 and 6 reserved) in the middle of a list stops a real tile accelerator while an emulator carries on. The link
 * wraps pvr_prim (-Wl,--wrap=pvr_prim, Makefile and mk/mp.mk): every direct submit of every file goes through ta_guard.c __wrap_pvr_prim, which refuses such a command (one serial row, the last
 * crumb stays) and sends a source that is not 8 byte aligned from an aligned copy, in pieces of at most 128 B (KOS sq_fast_cpy needs 8; PVR_DEBUG, which checks it, is off in a release build). The TA parameter types are
 * PVR_CMD_* in KOS dc/pvr.h (the top three bits of the command word). Cost: one load, a shift and a compare per call, about 4 cycles; text about 0.3 KB; RAM 0 (one 128 byte stack copy on the
 * rare unaligned path). Pure part here (host tested: tests/test_ta_guard.py). */
#ifndef TA_GUARD_H
#define TA_GUARD_H

#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include "dce_mem.h"

static inline unsigned ta_cmd_type(uint32_t word) { return word >> 29; }
static inline int ta_cmd_ok(uint32_t word) {
    const unsigned t = ta_cmd_type(word);
    return t == 1u || t == 4u || t == 5u || t == 7u;   /* user tile clip, polygon / modifier header, sprite header, vertex */
}

/* A source not on a multiple of 8 is sent from an aligned copy, in pieces of at most TA_GUARD_PIECE bytes (a multiple of 32: the TA takes 32 byte parameters, so a piece boundary is a parameter boundary).
 * KOS sq_fast_cpy reads 8 byte units (fmov.d): an unaligned source is an ADDRESS ERROR on the console, found by running the real wrapper under sh4run (#439, 2026-11-18: 4 mod 8, 160 and 256 B went
 * straight to it, only <= 128 B was copied). tmp: a buffer of TA_GUARD_PIECE bytes on a multiple of 32 (the caller's stack); send: the real pvr_prim. Returns the first nonzero return of send, else 0. Host
 * tested (tests/test_ta_guard.py): every piece <= 128 B from tmp, the pieces in order are the source's bytes. */
#define TA_GUARD_PIECE 128u
typedef int (*ta_guard_send_fn)(const void *data, size_t size);
static inline int ta_guard_send_copy(const void *data, size_t size, ta_guard_send_fn send, void *tmp) {
    const uint8_t *src = (const uint8_t *)data;
    while (size) {
        const size_t n = size > TA_GUARD_PIECE ? TA_GUARD_PIECE : size;
        dce_memcpy(tmp, src, n);
        const int rc = send(tmp, n);
        if (rc) return rc;
        src += n; size -= n;
    }
    return 0;
}

#endif
