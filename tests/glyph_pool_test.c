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
    /* F-LANG-JA: the line is one frame (ja_glyphs_frame advances it once; no timer bucket). Two draws of one frame that straddle a former 16 ms bucket edge keep
     * their slots: the second draw is the same line, so its glyph is reused and nothing of this frame is taken; the 65th distinct glyph is dropped, not evicting */
    {
        glyph_pool_t q;
        int a, b, f_a = -1, f_b = -1, f_c = -1;
        glyph_pool_reset(&q);
        glyph_pool_line(&q);                                    /* the frame's one advance */
        a = glyph_pool_get(&q, 3000, &f_a);                     /* draw 1 of the frame, bucket N */
        CHECK(a >= 0 && f_a == 1);
        for (i = 0; i < 40; i++) CHECK(glyph_pool_get(&q, 3100 + i, &f_c) >= 0 && f_c == 1);
        b = glyph_pool_get(&q, 3000, &f_b);                     /* draw 2 of the frame, bucket N + 1: no advance, the same slot, no upload */
        CHECK(b == a && f_b == 0);
        for (i = 40; i < 63; i++) CHECK(glyph_pool_get(&q, 3100 + i, &f_c) >= 0);
        CHECK(glyph_pool_get(&q, 3200, &f_c) == -1 && q.dropped == 1u);   /* 64 in this frame: the 65th is dropped */
        CHECK(glyph_pool_get(&q, 3000, &f_b) == a && f_b == 0);           /* draw 1's slot still holds it */
        glyph_pool_line(&q);                                    /* the next frame: the slots are free again */
        CHECK(glyph_pool_get(&q, 3200, &f_c) >= 0 && f_c == 1);
    }
    printf("ok\n");
    return 0;
}
