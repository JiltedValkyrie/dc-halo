/* gcc -std=gnu17 -O2 -Wall -Wextra -Werror -Isrc -Ithird_party/SH4DER-PVR/third_party/sh4zam/include tests/sun_glow_test.c src/sun_glow.c -lm -o build/sun_glow_test */
#include "sun_glow.h"
#include <stdio.h>
#include <math.h>

static int near(float a, float b) { return fabsf(a - b) < 1e-4f; }

int main(void) {
    float d[3];
    if (sun_glow_has(5, 0) || sun_glow_has(6, 0) || sun_glow_has(8, 1) || sun_glow_direction(1, -1, d))
        return 1;
    if (!sun_glow_direction(1, 0, d))
        return 2;
    if (!near(d[0], -0.6679569f) || !near(d[1], -0.6013759f) || !near(d[2], 0.4383841f))
        return 3;
    float len = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    if (!near(len, 1.0f))
        return 4;
    if (sun_glow_strength(1.0f, 1.1f) < 0.99f)
        return 5;
    if (sun_glow_strength(cosf(SUN_GLOW_CUTOFF), 1.0f) != 0.0f)
        return 6;
    if (sun_glow_strength(1.0f, 0.4f) < 0.39f || sun_glow_strength(1.0f, 0.4f) > 0.41f)
        return 7;
    if (sun_glow_strength(-1.0f, 1.0f) != 0.0f)
        return 8;

    /* Look straight at the a10 exterior sun. Right and up only place the card. */
    float aim[3];
    if (!sun_glow_direction(0, 1, aim))
        return 9;
    float right[3] = { 0, 1, 0 }, up[3] = { 0, 0, 1 }, fwd[3] = { aim[0], aim[1], aim[2] };
    float corner[4][5], rgb[3], alpha;
    if (!sun_glow_eval(0, 1, right, up, fwd, corner, rgb, &alpha))
        return 9;
    if (!(alpha > 0.5f) || !near(rgb[0], 0xb0 / 255.0f) || !near(rgb[2], 0x80 / 255.0f))
        return 10;
    if (!near(corner[0][2], corner[3][2]) || !(corner[0][2] > 0.9f))
        return 11;
    if (!near(corner[1][0] - corner[0][0], 2.0f * SUN_GLOW_HALF))
        return 12;
    if (!near(corner[0][3], 0.0f) || !near(corner[1][3], 1.0f) || !near(corner[2][4], 1.0f))
        return 13;

    /* Same camera, a30 dusk sun is not in front of +X: outside the 20 degree cutoff. */
    if (sun_glow_eval(1, 0, right, up, fwd, corner, rgb, &alpha))
        return 14;
    /* Look along the a30 sun. */
    float f2[3] = { d[0], d[1], d[2] };
    float r2[3] = { 0, 1, 0 }, u2[3] = { 0, 0, 1 };
    /* Rebuild a right axis roughly perpendicular so the card still has width. The test only checks that it draws. */
    if (!sun_glow_eval(1, 0, r2, u2, f2, corner, rgb, &alpha) || !(alpha > 0.9f))
        return 15;

    /* The 7 sky rows with no OpenCE lens have no corona; those with one keep it. */
    if (sun_glow_has(2, 0) || sun_glow_has(2, 1) || sun_glow_has(4, 0) || sun_glow_has(7, 0) || sun_glow_has(8, 0) || sun_glow_has(9, 1) || sun_glow_has(9, 2))
        return 30;
    if (!sun_glow_has(0, 0) || !sun_glow_has(0, 1) || !sun_glow_has(1, 0) || !sun_glow_has(1, 1) || !sun_glow_has(3, 0) || !sun_glow_has(9, 0) || !sun_glow_has(9, 3) || !sun_glow_has(9, 4))
        return 31;
    /* Rays alone: the fraction of clear points, the frame unproven. */
    sun_occl_t oc = { 0 };
    sun_occl_reset(&oc);
    if (oc.visibility != 0 || oc.clear != 0 || sun_occl_latest(&oc, 0, 0) != 0)   /* entering the screen: nothing yet */
        return 55;
    for (int i = 0; i < SUN_OCC_POINTS; i++)
        sun_occl_ray(&oc, i, 1);
    if (sun_occl_latest(&oc, 0, 0) != 255 || sun_occl_latest(&oc, 0, 12) != 255 || oc.proven)
        return 32;
    for (int i = 0; i < 6; i++)
        sun_occl_ray(&oc, i, 0);
    if (sun_occl_latest(&oc, 0, 12) != 128)
        return 33;
    /* A lit sample proves the frame: from then the lower of the two, and an all dark frame is 0. */
    if (sun_occl_latest(&oc, 3, 12) != 64 || !oc.proven || sun_occl_latest(&oc, 12, 12) != 128)
        return 34;
    /* One dark read is no word (the frame may be torn); the second is. */
    if (sun_occl_latest(&oc, 0, 12) != 128 || sun_occl_latest(&oc, 0, 12) != 0 || sun_occl_latest(&oc, 1, 12) != 21 || sun_occl_latest(&oc, 0, 12) != 128)
        return 34;
    sun_occl_reset(&oc);
    for (int i = 0; i < SUN_OCC_POINTS; i++)
        sun_occl_ray(&oc, i, 1);
    if (!oc.proven || sun_occl_latest(&oc, 0, 0) != 255)   /* no frame this time: rays */
        return 35;
    for (int i = 0; i < SUN_OCC_POINTS; i++)
        sun_occl_ray(&oc, i, 0);
    if (sun_occl_latest(&oc, 12, 12) != 0)   /* a bright thing in front of a wall: the rays win */
        return 36;
    /* rasterizer_lights.c: 0 at once, up a quarter, down a half a tick, a minimum step, a dead band going up */
    if (sun_occl_smooth(200, 0, 1.0f) != 0 || sun_occl_smooth(0, 200, 1.0f) != 50 || sun_occl_smooth(200, 100, 1.0f) != 150)
        return 37;
    if (sun_occl_smooth(0, 200, 0.01f) != 1 || sun_occl_smooth(200, 100, 0.01f) != 199 || sun_occl_smooth(100, 103, 1.0f) != 100 || sun_occl_smooth(100, 100, 1.0f) != 100)
        return 38;
    /* #457 the lens chain: the pin point (centre) covered = 0 whatever the ring; else the share of the other 11 points; down in 3 ticks to 0, up as the corona */
    sun_occl_reset(&oc);
    if (oc.lens != 0 || oc.centre != 0)
        return 62;
    for (int i = 0; i < SUN_OCC_POINTS; i++)
        sun_occl_ray(&oc, i, 1);
    if (sun_lens_latest(&oc) != 0)   /* 12 of 12 clear, the pin point's own read says covered */
        return 63;
    oc.centre = 1;
    sun_occl_ray(&oc, 0, 0);   /* bit 0 is the corona's stale read: the lens ignores it */
    if (sun_lens_latest(&oc) != 255)
        return 64;
    for (int i = 1; i <= 5; i++)
        sun_occl_ray(&oc, i, 0);
    if (sun_lens_latest(&oc) != 139)   /* 6 of 11 */
        return 65;
    if (sun_lens_smooth(255, 0, 1.0f) != 170 || sun_lens_smooth(170, 0, 1.0f) != 85 || sun_lens_smooth(85, 0, 1.0f) != 0)   /* no cut: three ticks, about 100 ms */
        return 66;
    if (sun_lens_smooth(255, 0, 1.5f) != 127 || sun_lens_smooth(200, 0, 0.01f) != 199 || sun_lens_smooth(30, 0, 5.0f) != 0)   /* 20 fps tick of 1.5; the minimum step; never below the target */
        return 67;
    if (sun_lens_smooth(0, 200, 1.0f) != 50 || sun_lens_smooth(100, 103, 1.0f) != 100 || sun_lens_smooth(100, 100, 1.0f) != 100 || sun_lens_smooth(200, 100, 1.0f) != 115)   /* up as the corona; down to a part: the line */
        return 68;
    /* The chain: the sun itself in place at half brightness; a ghost mirrored through the centre, x (1 - 2 x position); later rows times reflection 0's 0.5; the fraction scales all;
     * only the last row fades by facing; the tint is real_argb_color, alpha first. */
    sun_flare_row_t fr;
    if (!sun_flare_row(1, 0, 0, 0.2f, 0.1f, 1.0f, 1.0f, &fr) || !near(fr.x, 0.2f) || !near(fr.alpha, 0.5f) || fr.bitmap != 0 || !near(fr.half, 0.25f) || !near(fr.r, 1.0f))
        return 50;
    if (!sun_flare_row(1, 0, 1, 0.2f, 0.1f, 1.0f, 1.0f, &fr) || !near(fr.x, 0.14f) || !near(fr.y, 0.07f) || !near(fr.alpha, 0.4f) || fr.bitmap != 1 || !near(fr.g, 128.0f / 255.0f) || !near(fr.b, 0.0f))
        return 51;
    if (!sun_flare_row(1, 0, 10, 0.2f, 0.1f, 1.0f, 0.5f, &fr) || !near(fr.alpha, 0.03f) || fr.bitmap != 6)
        return 52;
    if (!sun_flare_row(1, 0, 1, 0.2f, 0.1f, 0.5f, 1.0f, &fr) || sun_flare_row(1, 0, SUN_FLARE_ROWS - 1, 0.2f, 0.1f, 0.5f, 1.0f, &fr) || sun_flare_row(1, 0, 1, 0.2f, 0.1f, 1.0f, 0.0f, &fr))
        return 53;
    if (!sun_flare_row(1, 0, SUN_FLARE_ROWS - 1, 0.0f, 0.0f, 1.0f, 1.0f, &fr) || !near(fr.alpha, 0.5f) || !near(fr.half, 1.5f))
        return 54;
    /* Rows with a tint draw it, factor or none (rows 6, 7 have factor 0 in the tag); rows with none are white. */
    if (!sun_flare_row(1, 0, 6, 0.2f, 0.1f, 1.0f, 1.0f, &fr) || !near(fr.r, 1.0f) || !near(fr.g, 128.0f / 255.0f) || !near(fr.b, 0.0f))
        return 56;
    if (!sun_flare_row(1, 0, 7, 0.2f, 0.1f, 1.0f, 1.0f, &fr) || !near(fr.r, 77.0f / 255.0f) || !near(fr.g, 0.8f))
        return 57;
    if (!sun_flare_row(1, 0, 10, 0.2f, 0.1f, 1.0f, 1.0f, &fr) || !near(fr.r, 1.0f) || !near(fr.b, 1.0f))
        return 58;
    /* The fraction fades over the box at the screen edge. */
    if (!near(sun_box_share(0.0f, 0.0f, 0.7f, 0.5f), 1.0f) || !near(sun_box_share(0.7f, 0.0f, 0.7f, 0.5f), 0.5f) || sun_box_share(0.8f, 0.0f, 0.7f, 0.5f) != 0.0f || !near(sun_box_share(0.7f, -0.5f, 0.7f, 0.5f), 0.25f))
        return 59;
    /* The BSP's outer box is the sky; a real surface, or a slope with no material, is not. */
    const float axial[3] = { 0, 1, 0 }, slope[3] = { 0.6f, 0.8f, 0 };
    if (!sun_ray_hit_is_sky(255, axial) || sun_ray_hit_is_sky(3, axial) || sun_ray_hit_is_sky(255, slope))
        return 46;
    /* The frame is read only after the core stays near; a pan starts the count again. */
    sun_occl_reset(&oc);
    oc.anchor_x = oc.anchor_y = 0;
    if (sun_core_still(&oc, 100, 100) || sun_core_still(&oc, 101, 100) || sun_core_still(&oc, 102, 101) || !sun_core_still(&oc, 102, 102))
        return 47;
    if (sun_core_still(&oc, 120, 102) || sun_core_still(&oc, 120, 102))
        return 48;
    if (!sun_probe_lit(0xffff) || sun_probe_lit(0x0000) || sun_probe_lit(0xf800) || sun_probe_lit(0x07e0) || !sun_probe_lit((26 << 11) | (54 << 5) | 26) || sun_probe_lit((25 << 11) | (54 << 5) | 26))
        return 39;
    if (sun_core_alpha(0.25f) < 0.999f || !near(sun_core_alpha(0.125f), 0.5f) || sun_core_alpha(0.0f) != 0.0f)
        return 40;
    /* The frame buffer pixel of the screen centre, and one to the right, in each mode: 640 and 480p, 320x240, 768 wide (the 640 layout centred), AA 2X (tile space 1280, buffer 640). */
    float fx, fy;
    const struct { float mid, rx, r, fsaa, cx, cy, dx; } modes[] = {
        { 320, 1, 1.0f, 1, 320, 240, 100 },
        { 160, 0.5f, 0.5f, 1, 160, 120, 50 },
        { 384, 1, 1.0f, 1, 384, 240, 100 },
        { 640, 2, 1.0f, 2, 320, 240, 100 },
    };
    for (unsigned k = 0; k < sizeof(modes) / sizeof(modes[0]); k++) {
        sun_frame_xy(0, 0, modes[k].mid, 500, 1, modes[k].rx, modes[k].r, modes[k].fsaa, &fx, &fy);
        if (!near(fx, modes[k].cx) || !near(fy, modes[k].cy))
            return 41;
        sun_frame_xy(0.2f, 0, modes[k].mid, 500, 1, modes[k].rx, modes[k].r, modes[k].fsaa, &fx, &fy);
        if (!near(fx, modes[k].cx + modes[k].dx))
            return 42;
    }
    int px, py;
    if (!sun_probe_xy(320, 240, 8, 8, 0, 640, 480, &px, &py) || px != 320 || py != 240)
        return 43;
    if (!sun_probe_xy(320, 240, 8, 8, 7, 640, 480, &px, &py) || px != 320 || py != 232)   /* up is a lower row */
        return 44;
    if (sun_probe_xy(1, 240, 8, 8, 8, 640, 480, &px, &py) || sun_probe_xy(639, 240, 8, 8, 6, 640, 480, &px, &py) || sun_probe_xy(320, 1, 8, 8, 7, 640, 480, &px, &py))
        return 45;

    if (sun_flare_tag(0) != 13u || sun_flare_tag(1) != 24u || sun_flare_tag(3) != 23u || sun_flare_tag(9) != 20u || sun_flare_tag(2) || sun_flare_tag(4) || sun_flare_tag(8))
        return 50;

    {   /* each map's tag */
        sun_flare_row_t f;
        if (!sun_flare_row(0, 0, 0, 0, 0, 1, 1, &f) || f.alpha < 0.79f || f.b < 0.59f || f.r > 0.25f)   /* a10: 0.8, violet tint */
            return 55;
        if (sun_flare_row(0, 0, 13, 0, 0, 1, 1, &f))   /* a10: 13 rows */
            return 56;
        if (!sun_flare_row(3, 0, 12, 1, 0, 1, 1, &f) || f.x != 1.0f)   /* b30: row 12 at position 0, a30 at -0.11 */
            return 57;
        if (!sun_flare_row(1, 0, 12, 1, 0, 1, 1, &f) || f.x < 1.21f)
            return 58;
        if (sun_flare_row(2, 0, 0, 0, 0, 1, 1, &f))   /* a50: no lens */
            return 59;
    }

    unsigned char tex[8 * 8];
    sun_glow_texture(tex, 8);
    if (tex[15] < 238 || tex[15] != tex[48])   /* (3, 3) and (4, 4), twiddled: near the top, symmetric */
        return 16;
    if (tex[0] != 0 || tex[63] != 0)
        return 17;
    {
        sun_flare_row_t f;
        if (!sun_flare_hot(0, 0, 0, 0, 1, &f) || f.bitmap != 0 || f.alpha < 0.79f || f.half < 0.074f || f.half > 0.076f || f.r < 0.75f || f.b > 0.41f)   /* a10: 1 - violet */
            return 60;
        if (sun_flare_hot(1, 0, 0, 0, 1, &f) || sun_flare_hot(3, 0, 0, 0, 1, &f) || sun_flare_hot(2, 0, 0, 0, 1, &f) || sun_flare_hot(0, 0, 0, 0, 0, &f))
            return 61;
    }
    printf("sun_glow_test: ok\n");
    return 0;
}
