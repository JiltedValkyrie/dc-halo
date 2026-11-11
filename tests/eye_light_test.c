/* src/eye_light.h (#217 LIGHT HALOS, #218 EYE ADAPT), host side. */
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
    /* the drive: the mock's three sources (sun 30 % before the cap -> 25 %, spire ~14 %, a weak lamp ~1 %) */
    assert(fabsf(expo_target(expo_drive(1.0f, 1.0f, 48.0f, EXPO_REF_PX)) - EXPO_CAP) < 1e-6f);
    const float spire = expo_target(expo_drive(0.85f, 1.0f, 0.55f * EXPO_REF_PX, EXPO_REF_PX));
    assert(spire > 0.12f && spire < 0.16f);
    assert(expo_target(expo_drive(0.25f, 1.0f, 0.1f * EXPO_REF_PX, EXPO_REF_PX)) < 0.01f);
    assert(expo_target(0.0f) == 0.0f && expo_target(100.0f) == EXPO_CAP && expo_drive(1.0f, 0.0f, 99.0f, EXPO_REF_PX) == 0.0f);
    /* the ease: ~95 % down in 2 s, ~95 % back in 4 s, at 30 frames a second (her ask 2026-11-10: seconds, not 0.3 s); dt 0 holds; never past the cap */
    float d = 0.0f;
    for (int i = 0; i < 15; i++) d = expo_ease(d, EXPO_CAP, 1.0f / 30.0f);
    assert(d > 0.4f * EXPO_CAP && d < 0.6f * EXPO_CAP);   /* half a second in: about half way */
    for (int i = 15; i < 60; i++) d = expo_ease(d, EXPO_CAP, 1.0f / 30.0f);
    assert(d > 0.93f * EXPO_CAP && d <= EXPO_CAP);
    for (int i = 0; i < 30; i++) d = expo_ease(d, 0.0f, 1.0f / 30.0f);
    assert(d > 0.4f * EXPO_CAP);   /* one second after looking away: still dark */
    for (int i = 30; i < 120; i++) d = expo_ease(d, 0.0f, 1.0f / 30.0f);
    assert(d < 0.07f * EXPO_CAP);
    assert(expo_ease(0.1f, 0.2f, 0.0f) == 0.1f && expo_ease(0.2f, 5.0f, 10.0f) <= EXPO_CAP);
    /* the layer: white at 0, 75 % at the cap; a core comes back to at least its old white */
    assert(expo_argb(0.0f) == 0xffffffffu && expo_argb(EXPO_CAP) == 0xffbfbfbfu && expo_argb(1.0f) == 0xffbfbfbfu);
    assert(expo_core_boost(0.0f) == 0.0f && (1.0f - EXPO_CAP) + expo_core_boost(EXPO_CAP) >= 1.0f);
    printf("eye_light_test: ok\n");
    return 0;
}
