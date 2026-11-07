/* Which serial rows a QUIET image sends (F-SERIAL-TIER). The UART takes 87 us a byte at 115200 (KOS scif.c scif_write waits on the FIFO), so a map load's 40 KB of rows costs about
 * 3.5 s, a row a frame shows in the frame time. FULL (SERIAL_VERBOSE=1 images, or DEBUG SERIAL LOG) sends every row. QUIET leaves out the rows that start with a prefix below; any other
 * row is sent, so a new row and every error stay on the cable by default. Only the send: the in-game MEMORY LOG / LOG ON SCREEN read every row either way. docs/BUILD.md. */
#ifndef SERIAL_TIER_H
#define SERIAL_TIER_H
#include <string.h>

#ifndef SERIAL_VERBOSE
#define SERIAL_VERBOSE 0
#endif

static const char *const SERIAL_VERBOSE_PREFIX[] = { "DYNSTEP ",
    "LOADRAM", "HEAPCENSUS", "HEAPWALK", "HEAPFRAG", "HEAP menu buffers", "LOADTIME", "AUDIO: sfx clip", "SFX block", "CAMDIAG", "VEH EVT", "VEH DEL", "SCRIPT WAKE", "AIFIRE", "BOTTAKE", "BOT stuck", "AIGREN", "DOORSET", "ACTORSVOL", "DEVFX",
    "TEXANIM DEV", "VOICE start", "MUSIC start", "MSG item", "ANIM damage", "LOADING", "Dynamic lights", "HUD: message tags", "Change colour maps", "CINE WATCH", "DECALDIST", "UPDSPLIT", "SPAWNACT", "DIFFCTL" };

/* 1: QUIET leaves this row out. The load's one total row and a sound block that did not load stay, whatever their prefix (the review gate reads them). */
static inline int serial_row_verbose(const char *row) {
    if (strncmp(row, "LOADTIME files =", 16) == 0 || strstr(row, "NOT loaded")) return 0;
    for (size_t i = 0; i < sizeof(SERIAL_VERBOSE_PREFIX) / sizeof(SERIAL_VERBOSE_PREFIX[0]); i++)
        if (strncmp(row, SERIAL_VERBOSE_PREFIX[i], strlen(SERIAL_VERBOSE_PREFIX[i])) == 0) return 1;
    return 0;
}
#endif
