/* F-LANG-JA (#418): the 64-slot glyph pool never exceeds its slots, drops what a line cannot hold, reuses and recycles. */
#include <stdio.h>
#include "glyph_pool.h"

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "glyph_pool check failed line %d: %s\n", __LINE__, #c); return 2; } } while (0)

int main(void) {
    glyph_pool_t p;
    int fresh, slot, i, got = 0, used[GLYPH_POOL_SLOTS] = {0};
    CHECK(GLYPH_POOL_BYTES == 8192u && sizeof p < 1024u);
    glyph_pool_reset(&p);
    /* worst case: one line of 200 all-distinct glyphs: 64 take slots, the other 136 are dropped, no slot twice */
    for (i = 0; i < 200; i++) {
        slot = glyph_pool_get(&p, 1000 + i, &fresh);
        if (slot >= 0) { CHECK(slot < (int)GLYPH_POOL_SLOTS && fresh && !used[slot]); used[slot] = 1; got++; }
        else CHECK(i >= (int)GLYPH_POOL_SLOTS);
    }
    CHECK(got == (int)GLYPH_POOL_SLOTS && p.dropped == 200u - GLYPH_POOL_SLOTS);
    /* the same glyph in the line again: its slot, nothing to upload */
    slot = glyph_pool_get(&p, 1005, &fresh);
    CHECK(slot >= 0 && !fresh);
    /* the next line: its glyphs recycle the old line's slots, the pool still 64 */
    glyph_pool_line(&p);
    for (i = 0; i < 64; i++) { slot = glyph_pool_get(&p, 5000 + i, &fresh); CHECK(slot >= 0 && fresh); }
    CHECK(glyph_pool_get(&p, 6000, &fresh) == -1);
    /* a glyph kept from the line before stays without an upload: line 3 repeats 5003 and adds new ones */
    glyph_pool_line(&p);
    slot = glyph_pool_get(&p, 5003, &fresh);
    CHECK(slot >= 0 && !fresh);
    for (i = 0; i < 63; i++) CHECK(glyph_pool_get(&p, 7000 + i, &fresh) >= 0);
    CHECK(glyph_pool_get(&p, 7100, &fresh) == -1);
    glyph_pool_reset(&p);
    CHECK(p.dropped == 0 && glyph_pool_get(&p, 1, &fresh) == 0 && fresh);
    printf("ok\n");
    return 0;
}
