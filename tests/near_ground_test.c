/* GRASS and SNOW: placement and pictures of the near ground pass (near_ground.h). */
#include <assert.h>
#include <stdio.h>
#include "near_ground.h"

int main(void) {
    int count = 0, cells = 0;
    for (int y = -50; y < 50; y++)
        for (int x = -50; x < 50; x++) {
            float dx, dy, h, dx2, dy2, h2;
            cells++;
            if (!ng_tuft(x, y, &dx, &dy, &h)) continue;
            count++;
            assert(dx >= 0.0f && dx < NG_CELL && dy >= 0.0f && dy < NG_CELL && h >= 0.05f && h <= 0.08f);
            assert(ng_tuft(x, y, &dx2, &dy2, &h2) && dx2 == dx && dy2 == dy && h2 == h);   /* the same blades every visit */
        }
    assert(count > cells * 3 / 10 && count < cells / 2);
    /* #302: the SOFT ring keeps NG_TUFT_FAR_KEEP % of the tufts: about 0.64 tufts per wu^2 (her 120 over the 3..8 wu ring of 173 wu^2 is 0.69), the same cells every visit */
    {
        int far_kept = 0, tufts = 0;
        for (int y = -100; y < 100; y++)
            for (int x = -100; x < 100; x++) {
                float dx, dy, h;
                if (!ng_tuft(x, y, &dx, &dy, &h)) continue;
                tufts++;
                far_kept += ng_tuft_far(x, y);
                assert(ng_tuft_far(x, y) == ng_tuft_far(x, y));
            }
        assert(far_kept * 100 > tufts * (NG_TUFT_FAR_KEEP - 6) && far_kept * 100 < tufts * (NG_TUFT_FAR_KEEP + 6));
        const float per_wu2 = (float)far_kept / (200.0f * 200.0f * NG_CELL * NG_CELL);
        assert(per_wu2 > 0.55f && per_wu2 < 0.80f);
    }
    /* #302: the six Xbox grass_small blades: inside the sheet, in its top half, each taller than wide (a blade, not a card) */
    for (int i = 0; i < NG_XB_BLADES; i++) {
        const float *b = ng_xb_blade[i];
        assert(b[0] >= 0.0f && b[1] <= 1.0f && b[0] < b[1] && b[2] >= 0.0f && b[3] <= 0.6f && b[2] < b[3]);
        assert((b[3] - b[2]) > 2.0f * (b[1] - b[0]));
    }
    uint16_t mask[NG_MASK_SIDE * NG_MASK_SIDE], mask2[NG_MASK_SIDE * NG_MASK_SIDE], soft[NG_BLADE_SIDE * NG_BLADE_SIDE], pt[NG_BLADE_SIDE * NG_BLADE_SIDE];
    ng_mask(mask, 60, 1);
    ng_mask(mask2, 60, 2);
    long sum = 0; int differ = 0;
    for (int i = 0; i < NG_MASK_SIDE * NG_MASK_SIDE; i++) {
        sum += (mask[i] >> 5) & 63;
        differ += mask[i] != mask2[i];
    }
    const long mean = sum / (NG_MASK_SIDE * NG_MASK_SIDE);
    assert(mean > 26 && mean < 37);   /* about neutral, 31: the shell does not darken or lighten the ground */
    assert(differ > 100);
    ng_blade_soft(soft);
    ng_blade_pt(pt);
    int blade = 0;
    for (int i = 0; i < NG_BLADE_SIDE * NG_BLADE_SIDE; i++) {
        const int on = (pt[i] & 0x8000u) != 0;
        blade += on;
        const int x = i % NG_BLADE_SIDE, y = i / NG_BLADE_SIDE;
        assert(on == (soft[i] != ng_neutral565(x, y)));   /* the two pictures are one shape */
        if (!on) assert(((ng_neutral565(0, 0) >> 5 & 63) + (ng_neutral565(1, 0) >> 5 & 63)) == 63);   /* the pair averages to neutral */
        assert(on || pt[i] == 0);
    }
    assert(blade > 16 && blade < NG_BLADE_SIDE * NG_BLADE_SIDE / 2);
    assert(NG_GRASS_OFF == 0 && NG_GRASS_VALUES == 3);
    puts("near_ground ok");
    return 0;
}
