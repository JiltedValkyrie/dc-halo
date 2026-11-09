/* src/crt_filter.h (#155 VIDEO FILTER, #199 T1): the line texture, T1, the band tile, the dropout and the corner mask, host side. */
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include "crt_filter.h"

int main(void) {
    for (unsigned y = 0; y < CRT_LINE_SIDE; y++) assert(crt_line_texel(y) == ((y & 1u) ? 0xfcccu : 0xffffu));   /* every second row x12/15: 20 % darker, as the old 3/15 black */
    assert(CRT_LINE_RGB4 * 100u / 15u == 80u);
    /* #199: the flicker's targets stay in R .97-1, G / B .985-1 (Gouache: tiny), change with the tick, differ by corner */
    float lo[3] = { 1, 1, 1 }, mean[3] = { 0, 0, 0 };
    unsigned changed = 0, cornered = 0;
    for (uint32_t t = 0; t < 3000u; t++)
        for (unsigned c = 0; c < 4; c++)
            for (unsigned ch = 0; ch < 3; ch++) {
                const float g = crt_wobble_target(t, c, ch);
                assert(g >= crt_wobble_lo[ch] - 1e-6f && g <= 1.0f);
                if (g < lo[ch]) lo[ch] = g;
                mean[ch] += g / 12000.0f;
                changed += g != crt_wobble_target(t + 1u, c, ch);
                cornered += c && g != crt_wobble_target(t, 0, ch);
            }
    assert(lo[0] < 0.972f && lo[1] < 0.987f && lo[2] < 0.987f);
    assert(mean[0] > 0.98f && mean[0] < 0.99f && mean[1] > 0.99f && mean[2] > 0.99f);   /* about 1 % darker on average */
    assert(changed > 30000u && cornered > 20000u);
    const float one[3] = { 1, 1, 1 }, mid[3] = { 0.94f, 0.97f, 1.0f };
    assert(crt_wobble_argb(one) == 0xffffffffu && crt_wobble_argb(mid) == 0xfff0f7ffu);
    /* #199 T1: the pixel centres (u = 1/6 + 4/3 p) land inside texels 0 2 3 4 6 7, never within 1/6 of an edge; the pattern: one full channel a stripe, the
     * others x0.88 (q4: 13/15), the checker dims G and B on alternate pixels and rows, every odd row x12/15 */
    static const unsigned used[6] = { 0, 2, 3, 4, 6, 7 };
    for (unsigned p = 0; p < 6; p++) {
        const float u = CRT_T1_U0 + CRT_T1_U_PX * ((float)p + 0.5f), f = u - floorf(u);
        assert((unsigned)u == used[p] && f > 0.16f && f < 0.84f);
        const float uc = u + CRT_T1_CRAWL;   /* the crawl: 3 pixels on, the same stripe, the other checker cell */
        assert(((unsigned)uc & 7u) == used[(p + 3u) % 6u]);
    }
    for (unsigned y = 0; y < 8; y++)
        for (unsigned p = 0; p < 6; p++) {
            const uint16_t t = crt_t1_texel(used[p], y, 1);
            const unsigned r = t >> 8 & 15u, g = t >> 4 & 15u, b = t & 15u, full = (y & 1u) ? 12u : 15u;
            assert(t >> 12 == 15u);
            const unsigned ch[3] = { r, g, b };
            assert(ch[p % 3u] == full || (((p + y) & 1u) && p % 3u && ch[p % 3u] < full));   /* the stripe's own channel full (the checker may dim G / B) */
            for (unsigned c = 0; c < 3; c++) assert(ch[c] <= full && ch[c] >= full - 3u);   /* the mask and the checker take at most ~0.17 */
        }
    assert(crt_t1_texel(1, 0, 1) == crt_t1_texel(0, 0, 1) && crt_t1_texel(5, 3, 1) == crt_t1_texel(4, 3, 1));   /* the unused texels copy their left neighbour */
    assert(crt_t1_texel(0, 0, 1) == 0xffddu);   /* a red stripe pixel, bright cell, clear row: R 15, G / B 13 */
    /* #199 b5 v2 REC ROOM at 320x240 (Gouache (b)): no line rows; the mask and the checker as T1 (a clear row is T1's, an odd row is T1's clear row's checker twin) */
    for (unsigned y = 0; y < 8; y++)
        for (unsigned x = 0; x < 8; x++) {
            assert(!(y & 1u) ? crt_t1_texel(x, y, 0) == crt_t1_texel(x, y, 1) : crt_t1_texel(x, y, 0) != crt_t1_texel(x, y, 1));
            const uint16_t t = crt_t1_texel(x, y, 0);
            assert((t >> 8 & 15u) >= 13u && (t >> 4 & 15u) >= 12u && (t & 15u) >= 12u);   /* never a dark line row */
        }
    assert(crt_t1_texel(0, 1, 0) != crt_t1_texel(0, 0, 0) || crt_t1_texel(4, 1, 0) != crt_t1_texel(4, 0, 0));   /* the checker still alternates by row */
    /* FLATSCREEN dots (her order 2026-11-09): T1's stripe mask + lines, no checker (a texel's rows 2 apart equal), no crawl */
    for (unsigned y = 0; y < 8; y++)
        for (unsigned p = 0; p < 6; p++) {
            const uint16_t t = crt_flat_texel(used[p], y);
            const unsigned ch[3] = { t >> 8 & 15u, t >> 4 & 15u, t & 15u }, full = (y & 1u) ? 12u : 15u;
            assert(t >> 12 == 15u && t == crt_flat_texel(used[p], (y + 2u) & 7u));
            for (unsigned c = 0; c < 3; c++) assert(c == p % 3u ? ch[c] == full : ch[c] < full && ch[c] >= full - 2u);
        }
    assert(crt_flat_texel(0, 0) == 0xffeeu && crt_flat_texel(2, 0) == 0xfefeu);   /* red then green stripe, clear row */
    /* #199 dropouts: about 1 slot in 8, never two at once (one a slot) */
    unsigned drops = 0, pairs = 0;
    for (uint32_t s = 0; s < 8000u; s++) { const int d = crt_dropout(s) != 0u; drops += d; pairs += d && crt_dropout(s + 1u); }
    assert(drops > 800u && drops < 1200u && pairs < drops / 4u);
    /* #199 band tile: grey 0.78..1, sparks rare (about 5 %) at 5/15 */
    unsigned sparks = 0;
    for (unsigned y = 0; y < CRT_BAND_TILE; y++)
        for (unsigned x = 0; x < CRT_BAND_TILE; x++) {
            const uint16_t t = crt_band_texel(x, y);
            const unsigned g = t & 15u, a = t >> 12;
            assert((t >> 8 & 15u) == g && (t >> 4 & 15u) == g && g >= 12u && g <= 15u && (a == 0u || a == 5u));
            sparks += a != 0u;
        }
    assert(sparks > 100u && sparks < 330u);
    assert(CRT_BAND_TILE * CRT_BAND_TILE * 2u == 8192u && CRT_BAND_RESERVE == (448u + 8u) * 1024u);
    assert(CRT_CORNER_SIDE == 32u);   /* v2: 32 px at 480 lines */
    unsigned clear = 0, solid = 0, edge = 0;
    for (unsigned y = 0; y < CRT_CORNER_SIDE; y++)
        for (unsigned x = 0; x < CRT_CORNER_SIDE; x++) {
            const uint16_t t = crt_corner_texel(x, y);
            assert((t & 0x0fffu) == 0u);   /* black: only the alpha varies */
            if (t == 0u) clear++; else if (t == 0xf000u) solid++; else edge++;
            const float d = hypotf(32.0f - (x + 0.5f), 32.0f - (y + 0.5f));
            if (d < 31.0f) assert(t == 0u);
            if (d > 33.0f) assert(t == 0xf000u);
        }
    assert(crt_corner_texel(31, 31) == 0u && crt_corner_texel(0, 0) == 0xf000u);   /* the screen's inside clear, its very corner black */
    assert(crt_corner_texel(0, 31) == crt_corner_texel(31, 0));   /* symmetric */
    assert(edge > 0u && edge < 100u);   /* a one-texel soft arc */
    const float outside = (solid + edge * 0.5f) / (float)(CRT_CORNER_SIDE * CRT_CORNER_SIDE);
    assert(outside > 0.19f && outside < 0.24f);
    /* #199 GRAMPA'S TV bleed: neutral = 0x8410 (x1.0 over the 247 / 251 / 247 vertex colour); grey stays neutral; grey right of red turns redder; red's own left edge greyer; dark stays */
    { const float one[3] = { 1, 1, 1 }; assert(crt_bleed_texel(one) == 0x8410u); }
    {
        float c[CRT_BLEED_COLS][3];
        uint16_t out[CRT_BLEED_COLS];
        for (unsigned x = 0; x < CRT_BLEED_COLS; x++) { c[x][0] = c[x][1] = c[x][2] = 0.5f; }
        crt_bleed_row(c, CRT_BLEED_COLS, 1.6f, out);
        for (unsigned x = 0; x < CRT_BLEED_COLS; x++) assert(out[x] == 0x8410u);   /* flat grey: no change */
        for (unsigned x = 0; x < CRT_BLEED_COLS; x++) { const int red = x >= 20u && x < 30u; c[x][0] = red ? 0.8f : 0.5f; c[x][1] = c[x][2] = red ? 0.1f : 0.5f; }
        crt_bleed_row(c, CRT_BLEED_COLS, 1.6f, out);
        assert(out[10] == 0x8410u && out[40] == 0x8410u);   /* far from the red: untouched */
        assert((out[30] >> 11) > 16u && (out[31] >> 11) > 16u && (out[30] & 31u) < 16u);   /* the two grey cells after the red (1.6 cells): redder, less blue */
        assert((out[20] >> 11) < 16u && (out[20] & 31u) > 16u);   /* red's own left edge: its colour moved on (greyer) */
        assert(out[25] == 0x8410u);   /* red inside red: no over-saturation */
        for (unsigned x = 0; x < CRT_BLEED_COLS; x++) { c[x][0] = (x & 1u) ? 0.03f : 0.0f; c[x][1] = c[x][2] = 0.0f; }
        crt_bleed_row(c, CRT_BLEED_COLS, 1.6f, out);
        for (unsigned x = 0; x < CRT_BLEED_COLS; x++) assert(out[x] == 0x8410u);   /* black and near black: neutral (no divide by ~0) */
        float m[3] = { 2.0f, 0.0f, 9.0f };
        const uint16_t t = crt_bleed_texel(m);
        assert(t >> 11 <= 31u && (t >> 5 & 63u) == 0u && (t & 31u) == 31u);   /* clamped */
    }
    assert(CRT_BLEED_COLS * CRT_BLEED_TEX_ROWS * 2u == 8192u && CRT_BLEED_ROWS % CRT_BLEED_STEP == 0u && CRT_BLEED_ROWS < CRT_BLEED_TEX_ROWS);   /* 8 KB map (Gouache 199d), whole every 2 frames */
    printf("crt_filter_test: ok (%u clear, %u edge, %u solid; %u dropouts in 8000 slots, %u sparks)\n", clear, edge, solid, drops, sparks);
    return 0;
}
