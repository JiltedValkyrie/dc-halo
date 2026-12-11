#include "glyph_pool.h"
#include "dce_mem.h"

void glyph_pool_reset(glyph_pool_t *p) {
    for (unsigned i = 0; i < GLYPH_POOL_SLOTS; i++) { p->glyph[i] = GLYPH_POOL_NONE; p->line[i] = 0; }
    p->now = 1;
    p->dropped = 0;
}

void glyph_pool_line(glyph_pool_t *p) { p->now++; }

int glyph_pool_get(glyph_pool_t *p, unsigned glyph, int *fresh) {
    int pick = -1;
    uint32_t oldest = 0xFFFFFFFFu;
    if (fresh) *fresh = 0;
    for (unsigned i = 0; i < GLYPH_POOL_SLOTS; i++) {
        if (p->glyph[i] == glyph) { p->line[i] = p->now; return (int)i; }
        if (p->line[i] != p->now && p->line[i] < oldest) { oldest = p->line[i]; pick = (int)i; }   /* a slot of an earlier line; empty slots have line 0: first */
    }
    if (pick < 0) { p->dropped++; return -1; }   /* every slot is in use by this line */
    p->glyph[pick] = (uint16_t)glyph;
    p->line[pick] = p->now;
    if (fresh) *fresh = 1;
    return pick;
}
