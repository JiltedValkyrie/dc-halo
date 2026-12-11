/* One owner for the PVR-DMA channel at a time: whoever starts a copy owns it until its
   _end; nobody else calls _end. The gun HUD has priority over level textures. COPY is
   vram_copy.h: a whole texture copied at a load or a first use. */
#ifndef PVRX_OWNER_H
#define PVRX_OWNER_H
#include <stdint.h>

enum {
    PVRX_OWNER_NONE,
    PVRX_OWNER_GUNS,
    PVRX_OWNER_LEVEL,
    PVRX_OWNER_COPY
};

extern uint8_t pvrx_owner_now;

/* 1 when `who` owns the channel now (it was free or already `who`'s). */
static inline int pvrx_owner_take(uint8_t who) {
    if (pvrx_owner_now != PVRX_OWNER_NONE && pvrx_owner_now != who)
        return 0;
    pvrx_owner_now = who;
    return 1;
}

static inline int pvrx_owner_is(uint8_t who) {
    return pvrx_owner_now == who;
}

static inline void pvrx_owner_give(uint8_t who) {
    if (pvrx_owner_now == who)
        pvrx_owner_now = PVRX_OWNER_NONE;
}
#endif
