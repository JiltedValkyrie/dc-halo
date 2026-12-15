/* Which serial rows a QUIET image sends (F-SERIAL-TIER). The UART takes 87 us a byte at 115200 (KOS scif.c scif_write waits on the FIFO), so a map load's 40 KB of rows costs about
 * 3.5 s, a row a frame shows in the frame time. FULL (SERIAL_VERBOSE=1 images, or DEBUG SERIAL LOG) sends every row. QUIET leaves out the rows that start with a prefix below; any other
 * row is sent, so a new row and every error stay on the cable by default. Only the send: the in-game MEMORY LOG / LOG ON SCREEN read every row either way. docs/BUILD.md. */
#ifndef SERIAL_TIER_H
#define SERIAL_TIER_H
#include <string.h>

#ifndef SERIAL_VERBOSE
#define SERIAL_VERBOSE 0
#endif

static const char *const SERIAL_VERBOSE_PREFIX[] = {
    "DYNSTEP ",
    "OCEAN GALLERY",
    "OCEAN VALUES",
    "AMBIENT: init",
    "SUN OCCL",
    "VRAM LEDGER: ocean",
    "SUN FLARE",
    "NMAP base",
    "LOADRAM",
    "ENV PROBES",
    "HEAPCENSUS",
    "HEAPWALK",
    "HEAPFRAG",
    "HEAP menu buffers",
    "LOADTIME",
    "AUDIO: sfx clip",
    "SFX block",
    "CAMDIAG",
    "VEH EVT",
    "VEH DEL",
    "SCRIPT WAKE",
    "AIFIRE",
    "BOTTAKE",
    "BOT stuck",
    "BOT NOFIRE",
    "BOT SIGHT",
    "AIGREN",
    "DOORSET",
    "ACTORSVOL",
    "DEVFX",
    "TEXANIM DEV",
    "VOICE start",
    "MUSIC start",
    "MSG item",
    "ANIM damage",
    "LOADING",
    "Dynamic lights",
    "HUD: message tags",
    "Change colour maps",
    "CINE WATCH",
    "DECALDIST",
    "UPDSPLIT",
    "SPAWNACT",
    "DIFFCTL",
    "ROD: ",
    "TEXSW ",
};

/* 1: QUIET leaves this row out. The load's one total row and a sound block that did not load stay, whatever their prefix (the review gate reads them). */
static inline int serial_row_verbose(const char *row) {
    if (strncmp(row, "LOADTIME files =", 16) == 0 || strstr(row, "NOT loaded") || strstr(row, "DROPPED")) return 0;   /* the load total, a sound that did not load, a HUD message dropped: errors stay on the cable */
    for (size_t i = 0; i < sizeof(SERIAL_VERBOSE_PREFIX) / sizeof(SERIAL_VERBOSE_PREFIX[0]); i++)
        if (strncmp(row, SERIAL_VERBOSE_PREFIX[i], strlen(SERIAL_VERBOSE_PREFIX[i])) == 0) return 1;
    return 0;
}

/* PARITYTEST tier (2026-11-11: "PARITYTEST has too much stuff logging, it bogs the testing down so much"; b5 log 4.8 MB / 46,000 rows = about 7.5 minutes of serial): a SERIAL_VERBOSE image still
 * sends everything except the rows below (about 70 % of that log's bytes) until DEBUG > SERIAL LOG flips it to FULL (the flood: serial_flood in level.c). Kept: every gate row (LOADRAM, HEAP after load,
 * HEAPCENSUS's per load summary, HEAPWALK holes, VRAM LEDGER, UPFAIL, Texture upload failed, SFX NOT loaded, the Hitch row), SKY, TORCH, errors and every row not named here.
 * FRAMESUM / FRAMELOG (the 120 frame summary: histogram, steps a frame, mover cost, the serial's own cost) and HITCHX1 (the hitch frame's tick split) are KEPT since #378: b13 PARITYTEST log had 51 HITCHX2 rows and no frame
 * summary, because these three prefixes were filtered here; about 390 B per 120 frames (37 ms of serial, under 1% of the time). */
static const char *const SERIAL_FLOOD_PREFIX[] = { "PMOVE", "WINC1", "WINC2", "WINC3", "HEAPOWNER", "AIFIRE", "CAMDIAG", "DYNSTEP", "CONTROL ", "HITCHM",
    "HEAPCLASS", "HEAPNEW", "MSG ", "LOADTIME" };

/* 1: a PARITYTEST image leaves this row out until SERIAL LOG is FULL. HEAPCENSUS keeps its summary rows (" chunks >= "), only the per chunk list goes; LOADTIME keeps the load's one total row. */
static inline int serial_row_flood(const char *row) {
    if (strncmp(row, "LOADTIME files =", 16) == 0 || strstr(row, "DROPPED")) return 0;   /* Parity 2026-11-11: MSG DROPPED / MSG item DROPPED / help DROPPED are errors */
    if (strncmp(row, "HEAPCENSUS", 10) == 0) return strstr(row, " chunks >= ") == NULL;
    for (size_t i = 0; i < sizeof(SERIAL_FLOOD_PREFIX) / sizeof(SERIAL_FLOOD_PREFIX[0]); i++)
        if (strncmp(row, SERIAL_FLOOD_PREFIX[i], strlen(SERIAL_FLOOD_PREFIX[i])) == 0) return 1;
    return 0;
}
#endif
