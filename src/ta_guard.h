/* TA submit guard (#439 / the RT audit, 2026-11-18): what pvr_prim may send. A polygon or sprite header, a vertex and a user tile clip are the commands this game sends; anything else (type 0 = end of
 * list, which is what a header nobody compiled starts with, 2 = object list set, 3 and 6 reserved) in the middle of a list stops a real tile accelerator while an emulator carries on. The link
 * wraps pvr_prim (-Wl,--wrap=pvr_prim, Makefile and mk/mp.mk): every direct submit of every file goes through ta_guard.c __wrap_pvr_prim, which refuses such a command (one serial row, the last
 * crumb stays) and sends a source that is not 8 byte aligned from an aligned copy (KOS sq_fast_cpy needs 8; PVR_DEBUG, which checks it, is off in a release build). The TA parameter types are
 * PVR_CMD_* in KOS dc/pvr.h (the top three bits of the command word). Cost: one load, a shift and a compare per call, about 4 cycles; text about 0.3 KB; RAM 0 (one 128 byte stack copy on the
 * rare unaligned path). Pure part here (host tested: tests/test_ta_guard.py). */
#ifndef TA_GUARD_H
#define TA_GUARD_H

#include <stdint.h>

static inline unsigned ta_cmd_type(uint32_t word) { return word >> 29; }
static inline int ta_cmd_ok(uint32_t word) {
    const unsigned t = ta_cmd_type(word);
    return t == 1u || t == 4u || t == 5u || t == 7u;   /* user tile clip, polygon / modifier header, sprite header, vertex */
}

#endif
