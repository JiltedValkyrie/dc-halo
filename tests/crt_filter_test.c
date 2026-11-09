/* src/crt_filter.h (#155 VIDEO FILTER): the line texture and the corner mask, host side. */
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include "crt_filter.h"

int main(void) {
    for (unsigned y = 0; y < CRT_LINE_SIDE; y++) assert(crt_line_texel(y) == ((y & 1u) ? 0x3000u : 0u));   /* every second row 3/15 = 20 % black */
    assert(CRT_LINE_ALPHA4 * 100u / 15u >= 20u && CRT_LINE_ALPHA4 * 100u / 15u <= 25u);   /* Gouache: 20-25 % */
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
    /* about a quarter of the square outside the arc: 1 - pi / 4 = 21.5 % */
    const float outside = (solid + edge * 0.5f) / (float)(CRT_CORNER_SIDE * CRT_CORNER_SIDE);
    assert(outside > 0.19f && outside < 0.24f);
    printf("crt_filter_test: ok (%u clear, %u edge, %u solid)\n", clear, edge, solid);
    return 0;
}
