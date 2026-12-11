/* TA submit guard: the pvr_prim wrapper (ta_guard.h). Dreamcast only; the host build has no pvr_prim. */
#include "dce_mem.h"
#ifdef _arch_dreamcast
#include <kos.h>
#include <stdio.h>
#include <string.h>
#include "ta_guard.h"
#include "crash_screen.h"

int __real_pvr_prim(const void *data, size_t size);

static uint8_t ta_guard_logged;

int __wrap_pvr_prim(const void *data, size_t size) {
    uint32_t word;
    dce_memcpy(&word, data, sizeof(word));   /* an unaligned source reads without a fault (a header or vertex is 4 byte aligned at least) */
    if (!ta_cmd_ok(word)) {
        if (ta_guard_logged < 4u) {
            ta_guard_logged++;
            printf("TA GUARD: a prim with command word %08lx (type %u), %lu B, not sent\n", (unsigned long)word, ta_cmd_type(word), (unsigned long)size);
            crash_crumb("TA GUARD BAD COMMAND", 0, 0);
        }
        return -1;
    }
    if ((uintptr_t)data & 7u) {   /* sq_fast_cpy reads 8 byte units: from an aligned copy, a size over 128 B in pieces (ta_guard_send_copy: 4 mod 8 and 160 B was an address error, #439) */
        uint8_t tmp[TA_GUARD_PIECE] __attribute__((aligned(32)));
        if (ta_guard_logged < 4u) { ta_guard_logged++; printf("TA GUARD: a prim source at %08lx is not 8 byte aligned (%lu B): sent from a copy\n", (unsigned long)(uintptr_t)data, (unsigned long)size); }
        return ta_guard_send_copy(data, size, __real_pvr_prim, tmp);
    }
    return __real_pvr_prim(data, size);
}
#endif
