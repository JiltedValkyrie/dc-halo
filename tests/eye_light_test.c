/* src/eye_light.h (#217 LIGHT HALOS), host side. (#218 EYE ADAPT's maths removed 2026-12-02.) */
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include "eye_light.h"

int main(void) {
    /* the ring: dark in the middle and the corners, bright at LH_RING_R, a grey (R5 = B5, G6 = 2 x R5 +- 2) */
    const unsigned s = LH_RING_TEX, h = s / 2u, at = (unsigned)(h + LH_RING_R * h);
    assert(lh_ring_texel(h, h, s) == 0u && lh_ring_texel(0, 0, s) == 0u);
    const uint16_t peak = lh_ring_texel(at, h, s);
    assert((peak >> 11) >= 26u);
    for (unsigned y = 0; y < s; y++)
        for (unsigned x = 0; x < s; x++) {
            const uint16_t t = lh_ring_texel(x, y, s);
            assert((t >> 11) == (t & 31u));
            assert((unsigned)abs((int)((t >> 5) & 63u) - 2 * (int)(t >> 11)) <= 2u);
        }
    /* the headlights: never under half, white only dead on, the depth fade */
    assert(lh_head_level(0.0f) == LH_HEAD_FLOOR && lh_head_level(0.3f) == LH_HEAD_FLOOR && lh_head_level(1.0f) == 1.0f && lh_head_level(2.0f) == 1.0f);
    assert(lh_head_white(0.7f) == 0.0f && lh_head_white(LH_HEAD_WHITE_LO) == 0.0f && lh_head_white(1.0f) == 1.0f && lh_head_white(0.94f) > 0.4f);
    assert(lh_head_depth(1.0f) == 1.0f && lh_head_depth(LH_HEAD_FAR_WU) == 0.0f && lh_head_depth(80.0f) == 0.0f);
    assert(LH_HALO_K == 0.18f);
    printf("eye_light_test: ok\n");
    return 0;
}
