/* F-LANG-JA (#418, Lead 2026-11-16 option E): the ja glyph slots of the gameplay text (subtitles, HUD text). 96 slots of 16 x 16 px at 4 bpp = 12 KB of VRAM, fixed
 * at build time: nothing here allocates, nothing grows. A line asks for each of its glyphs (glyph_pool_get): a slot already holding it is reused, else a free slot
 * or the least recently used slot of an EARLIER line is taken (the caller uploads that glyph's 128 B into the slot: fresh = 1). A line with more than GLYPH_POOL_SLOTS
 * distinct glyphs drops the rest (-1: the caller draws nothing for it): the hard cap, never over 12 KB. Plain C: the host tests run it (tests/glyph_pool_test.c).
 * The upload itself (pvr_txr_load of the slot's block, src/subtitles.c) is the caller's. */
#ifndef DCE_GLYPH_POOL_H
#define DCE_GLYPH_POOL_H

#include <stdint.h>

#define GLYPH_POOL_SLOTS 96u   /* worst frame of the ten campaign maps: one subtitle page (42 glyphs) + one HUD help text (51) = 81 distinct; 64 slots dropped glyphs there */
#define GLYPH_POOL_CELL 16u                                              /* px, one slot is a 16 x 16 cell */
#define GLYPH_POOL_BYTES (GLYPH_POOL_SLOTS * GLYPH_POOL_CELL * GLYPH_POOL_CELL / 2u)   /* 12,288 B at 4 bpp: the VRAM this pool may ever use (Japanese only: no other language opens it) */
#define GLYPH_POOL_NONE 0xFFFFu

typedef struct {
    uint16_t glyph[GLYPH_POOL_SLOTS];   /* the glyph index in the slot, GLYPH_POOL_NONE empty */
    uint32_t line[GLYPH_POOL_SLOTS];    /* the line number that last used the slot */
    uint32_t now;                       /* the current line number (starts at 1) */
    uint32_t dropped;                   /* glyphs refused because every slot belongs to the current line */
} glyph_pool_t;

void glyph_pool_reset(glyph_pool_t *p);           /* every slot empty (a level's load) */
void glyph_pool_line(glyph_pool_t *p);            /* a new line (a subtitle page, a HUD text): its slots are the only ones that stay */
int glyph_pool_get(glyph_pool_t *p, unsigned glyph, int *fresh);   /* the slot 0..GLYPH_POOL_SLOTS-1 for the glyph, *fresh 1 when the caller must upload it; -1 dropped */

#endif
