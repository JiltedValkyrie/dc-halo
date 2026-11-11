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
            const uint16_t t = crt_t1_texel(used[p], y);
            const unsigned r = t >> 8 & 15u, g = t >> 4 & 15u, b = t & 15u, full = (y & 1u) ? 12u : 15u;
            assert(t >> 12 == 15u);
            const unsigned ch[3] = { r, g, b };
            assert(ch[p % 3u] == full || (((p + y) & 1u) && p % 3u && ch[p % 3u] < full));   /* the stripe's own channel full (the checker may dim G / B) */
            for (unsigned c = 0; c < 3; c++) assert(ch[c] <= full && ch[c] >= full - 3u);   /* the mask and the checker take at most ~0.17 */
        }
    assert(crt_t1_texel(1, 0) == crt_t1_texel(0, 0) && crt_t1_texel(5, 3) == crt_t1_texel(4, 3));   /* the unused texels copy their left neighbour */
    assert(crt_t1_texel(0, 0) == 0xffddu);   /* a red stripe pixel, bright cell, clear row: R 15, G / B 13 */
    /* #155 FLATSCREEN dots (Gouache's spec 2026-11-11): T1's stripe mask at 0.92 + AERIALS' crawl checker (dim cells G x0.96, B x0.94), no lines (CRT_FLAT_LINE 1) */
    assert(CRT_FLAT_LINE == 1.0f);
    for (unsigned y = 0; y < 8; y++)
        for (unsigned p = 0; p < 6; p++) {
            const uint16_t t = crt_flat_texel(used[p], y);
            const unsigned ch[3] = { t >> 8 & 15u, t >> 4 & 15u, t & 15u }, dim = (p + y) & 1u;
            assert(t >> 12 == 15u && t == crt_flat_texel(used[p], (y + 2u) & 7u));   /* the checker repeats every 2 rows; no line rows */
            for (unsigned c = 0; c < 3; c++) {
                const float g = (c == p % 3u ? 1.0f : CRT_FLAT_TRIAD) * (dim && c == 1u ? CRT_T1_CHECK_G : dim && c == 2u ? CRT_T1_CHECK_B : 1.0f);
                assert(ch[c] == crt_q4(g));
            }
            if (p % 3u && !dim) assert(ch[p % 3u] == 15u);   /* the stripe's own channel full in a bright cell */
        }
    assert(crt_flat_texel(0, 0) == 0xffeeu && crt_flat_texel(2, 0) == 0xfeedu);   /* red stripe bright cell, then green stripe dim cell (B 0.92 x 0.94), row 0 */
    assert(crt_flat_texel(0, 1) == 0xffddu);   /* row 1 no darker (no scanlines): the red stripe in a dim cell, G and B 0.92 x the checker */
    {   /* AERIALS / REC ROOM byte-same: all 64 T1 texels, the hash of the base (53e881bf) */
        uint32_t s = 0;
        for (unsigned y = 0; y < 8; y++)
            for (unsigned x = 0; x < 8; x++) s = s * 31u + crt_t1_texel(x, y);
        assert(s == 0xc2eeee98u);
    }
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
        assert(crt_bleed_row(c, CRT_BLEED_COLS, 1.6f, CRT_BLEED_STRENGTH, NULL, out) < 0.01f);   /* the load row: ~0 (the reciprocal's rounding) */
        for (unsigned x = 0; x < CRT_BLEED_COLS; x++) assert(out[x] == 0x8410u);   /* flat grey: no change */
        for (unsigned x = 0; x < CRT_BLEED_COLS; x++) { const int red = x >= 20u && x < 30u; c[x][0] = red ? 0.8f : 0.5f; c[x][1] = c[x][2] = red ? 0.1f : 0.5f; }
        crt_bleed_row(c, CRT_BLEED_COLS, 1.6f, CRT_BLEED_STRENGTH, NULL, out);
        assert(out[10] == 0x8410u && out[40] == 0x8410u);   /* far from the red: untouched */
        assert((out[30] >> 11) > 16u && (out[31] >> 11) > 16u && (out[30] & 31u) < 16u);   /* the two grey cells after the red (1.6 cells): redder, less blue */
        assert((out[20] >> 11) < 16u && (out[20] & 31u) > 16u);   /* red's own left edge: its colour moved on (greyer) */
        assert(out[25] == 0x8410u);   /* red inside red: no over-saturation */
        for (unsigned x = 0; x < CRT_BLEED_COLS; x++) { c[x][0] = (x & 1u) ? 0.03f : 0.0f; c[x][1] = c[x][2] = 0.0f; }
        crt_bleed_row(c, CRT_BLEED_COLS, 1.6f, CRT_BLEED_STRENGTH, NULL, out);
        for (unsigned x = 0; x < CRT_BLEED_COLS; x++) assert(out[x] == 0x8410u);   /* black and near black: neutral (no divide by ~0) */
        /* b6: bright cells throw more colour than dark ones (the weight); a cell right of a bright one gains light (the halo); flat white stays neutral */
        for (unsigned x = 0; x < CRT_BLEED_COLS; x++) { const int red = x >= 20u && x < 30u; c[x][0] = red ? 0.8f : 0.5f; c[x][1] = c[x][2] = red ? 0.1f : 0.5f; }
        crt_bleed_row(c, CRT_BLEED_COLS, 1.6f, CRT_BLEED_STRENGTH, NULL, out);
        const unsigned bright_r = out[31] >> 11;
        for (unsigned x = 0; x < CRT_BLEED_COLS; x++) { const int red = x >= 20u && x < 30u; c[x][0] = red ? 0.2f : 0.5f; c[x][1] = c[x][2] = red ? 0.025f : 0.5f; }
        crt_bleed_row(c, CRT_BLEED_COLS, 1.6f, CRT_BLEED_STRENGTH, NULL, out);
        assert((out[31] >> 11) < bright_r && (out[31] >> 11) >= 16u);   /* the same hue, a quarter as bright: less red thrown */
        for (unsigned x = 0; x < CRT_BLEED_COLS; x++) c[x][0] = c[x][1] = c[x][2] = x >= 20u && x < 30u ? 0.95f : 0.3f;
        crt_bleed_row(c, CRT_BLEED_COLS, 1.6f, CRT_BLEED_STRENGTH, NULL, out);
        assert(out[25] == 0x8410u && out[10] == 0x8410u && out[40] == 0x8410u);   /* inside the white and far from it: as it was */
        assert((out[30] >> 11) > 16u && (out[30] >> 5 & 63u) > 32u && (out[30] & 31u) > 16u);   /* right of the white: brighter, no hue */
        assert((out[20] >> 11) == 16u);   /* the white's own left edge: no halo (its source is darker) */
        for (unsigned x = 0; x < CRT_BLEED_COLS; x++) c[x][0] = c[x][1] = c[x][2] = 0.95f;
        crt_bleed_row(c, CRT_BLEED_COLS, 1.6f, CRT_BLEED_STRENGTH, NULL, out);
        for (unsigned x = 0; x < CRT_BLEED_COLS; x++) assert(out[x] == 0x8410u);   /* flat white: neutral */
        /* the smear factor multiplies in */
        float fx[CRT_BLEED_COLS][3];
        for (unsigned x = 0; x < CRT_BLEED_COLS; x++) { c[x][0] = c[x][1] = c[x][2] = 0.5f; fx[x][0] = fx[x][1] = fx[x][2] = 1.0f; }
        fx[7][0] = 1.5f; fx[7][2] = 0.5f;
        assert(crt_bleed_row(c, CRT_BLEED_COLS, 1.6f, CRT_BLEED_STRENGTH, (const float (*)[3])fx, out) > 0.9f);
        assert((out[7] >> 11) > 16u && (out[7] & 31u) < 16u && out[6] == 0x8410u && out[8] == 0x8410u);
        /* b6 read-back: a texel's multiply comes back within one step */
        for (unsigned i = 0; i < 40u; i++) {
            const float mm[3] = { 0.05f * (float)i, 2.0f - 0.05f * (float)i, 1.0f }, *pm = mm;
            float back[3];
            crt_bleed_untexel(crt_bleed_texel(pm), back);
            for (unsigned ch = 0; ch < 3; ch++) assert(fabsf(back[ch] - mm[ch]) < 0.04f);
        }
        { float back[3]; crt_bleed_untexel(0x8410u, back); for (unsigned ch = 0; ch < 3; ch++) assert(fabsf(back[ch] - 1.0f) < 0.003f); }
        assert(crt_bleed_ease(0x8410u, 0x8410u) == 0x8410u);   /* the ease: steady stays, a jump goes half way */
        { const float lo[3] = { 0.5f, 0.5f, 0.5f }, hi[3] = { 1.5f, 1.5f, 1.5f }; float e[3]; crt_bleed_untexel(crt_bleed_ease(crt_bleed_texel(hi), crt_bleed_texel(lo)), e);
          for (unsigned ch = 0; ch < 3; ch++) assert(fabsf(e[ch] - 1.0f) < 0.04f); }
        float m[3] = { 2.0f, 0.0f, 9.0f };
        const uint16_t t = crt_bleed_texel(m);
        assert(t >> 11 <= 31u && (t >> 5 & 63u) == 0u && (t & 31u) == 31u);   /* clamped */
    }
    /* b6 smear + degauss: 21 dots + 2-4 blobs at rest; the reticle (map centre) almost always clear; the degauss strong at 0.1 s, faint by 2 s, gone by 3 s; its rims only during it */
    {
        crt_spot_t sp[CRT_SMEAR_MAX];
        float fx[CRT_BLEED_COLS][3], amp, wob;
        unsigned clear_c = 0, touched = 0;
        for (unsigned i = 0; i < 400u; i++) {
            const float t = 0.137f * (float)i;
            const unsigned ns = crt_smear_spots(t, 0.0f, 0.0f, sp);
            assert(ns >= CRT_SMEAR_DOTS + 2u && ns <= CRT_SMEAR_DOTS + 3u);
            crt_smear_row(30u, CRT_BLEED_COLS, sp, ns, t, 0.0f, fx);
            clear_c += fabsf(fx[32][0] - 1.0f) < 0.08f && fabsf(fx[32][1] - 1.0f) < 0.08f && fabsf(fx[32][2] - 1.0f) < 0.08f;
            crt_smear_row(52u, CRT_BLEED_COLS, sp, ns, t, 0.0f, fx);
            for (unsigned x = 0; x < CRT_BLEED_COLS; x++) touched += fabsf(fx[x][0] - 1.0f) > 0.05f;
            for (unsigned x = 0; x < CRT_BLEED_COLS; x++) for (unsigned ch = 0; ch < 3; ch++) assert(fx[x][ch] > 0.2f && fx[x][ch] < 3.5f);
        }
        assert(clear_c >= 380u);   /* the reticle clear 95 % of the time at least */
        assert(touched > 400u);   /* the lower third moves */
        crt_degauss(0.1f, 1.0f, &amp, &wob); assert(amp > 0.8f && wob > 0.8f);
        crt_degauss(2.0f, 1.0f, &amp, &wob); assert(amp < 0.05f);
        crt_degauss(3.1f, 1.0f, &amp, &wob); assert(amp == 0.0f && wob == 0.0f);
        crt_degauss(0.1f, CRT_DEGAUSS_BUMP, &amp, &wob); assert(amp < 0.4f && amp > 0.3f);
        const unsigned ns = crt_smear_spots(0.1f, 1.0f, 1.0f, sp);
        assert(ns > CRT_SMEAR_DOTS + CRT_SMEAR_DOTS_DEGAUSS - 1u && ns <= CRT_SMEAR_MAX);
        crt_smear_row(30u, CRT_BLEED_COLS, sp, 0u, 0.1f, 1.0f, fx);   /* the rims alone: the screen's left and right edges at mid height, not its centre */
        assert(fabsf(fx[32][0] - 1.0f) < 1e-3f && (fabsf(fx[59][0] - 1.0f) > 0.2f || fabsf(fx[59][1] - 1.0f) > 0.2f));
        crt_smear_row(30u, CRT_BLEED_COLS / 2u, sp, ns, 0.1f, 1.0f, fx);   /* the 32 tier */
        for (unsigned x = 0; x < CRT_BLEED_COLS / 2u; x++) for (unsigned ch = 0; ch < 3; ch++) assert(fx[x][ch] >= 0.0f && fx[x][ch] < 6.0f);
        assert(CRT_TRAIL_ARGB == 0xff4d3d2au && CRT_TRAIL_MAP_ARGB == 0xffadbfceu);
        /* the compensation: the map's 247 251 247 x (1 - 0.30 x tint) + the trail's 0.30 x tint = 1 a channel (flat areas as they were), within a step */
        const float tr[3] = { 77.0f / 255.0f, 61.0f / 255.0f, 42.0f / 255.0f }, mp[3] = { 173.0f / 247.0f, 191.0f / 251.0f, 206.0f / 247.0f };
        for (unsigned ch = 0; ch < 3; ch++) assert(fabsf(tr[ch] + mp[ch] - 1.0f) < 0.01f);
    }
    assert(CRT_BLEED_COLS * CRT_BLEED_TEX_ROWS * 2u == 8192u && CRT_BLEED_ROWS % CRT_BLEED_STEP == 0u && CRT_BLEED_ROWS < CRT_BLEED_TEX_ROWS);   /* 8 KB map (Gouache 199d), whole every 2 frames */
    printf("crt_filter_test: ok (%u clear, %u edge, %u solid; %u dropouts in 8000 slots, %u sparks)\n", clear, edge, solid, drops, sparks);
    return 0;
}
