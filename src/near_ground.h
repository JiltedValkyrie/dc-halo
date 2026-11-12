/* Video > SHADERS, GRASS and SNOW (F-NEAR-GROUND, her ask 2026-11-01, test rows, default OFF): pictures and placement of the near ground pass (level.c draw_near_ground). No disc data:
 * a blade's place comes from its world grid cell. Portable (no KOS / PVR), host tested by tests/near_ground_test.c.
 * DEPARTURE, Dreamcast technique, her ask: a stand-in on a30 for OpenCE's detail objects (structures/structure_detail_objects.c:420, render/render.c:414, rasterizer_xbox_detail_objects.c:603), tufts to 3 wu where the tag's fade runs 3 to 8. b40's snow crust has no OpenCE source. */
#ifndef NEAR_GROUND_H
#define NEAR_GROUND_H

#include <stdint.h>

/* VIDEO GRASS: one value, so the two kinds of blade can never be on together */
enum { NG_GRASS_OFF, NG_GRASS_SOFT, NG_GRASS_PT, NG_GRASS_VALUES };
#define NG_SNOW_VALUES 3     /* OFF, one layer, two layers */

#define NG_MASK_SIDE 32
#define NG_BLADE_SIDE 16
#define NG_CELL 0.5f         /* wu: a grid cell holds one tuft at most */
#define NG_TUFT_PERCENT 40   /* of the cells hold a tuft */

static inline uint32_t ng_hash(int32_t x, int32_t y) {
    uint32_t h = (uint32_t)x * 0x9E3779B1u ^ (uint32_t)y * 0x85EBCA77u;
    h ^= h >> 15; h *= 0xC2B2AE3Du; h ^= h >> 13;
    return h;
}

/* The tuft of world cell (ix, iy): 0 none, else 1 and its offset inside the cell (wu) and height (wu). */
static inline int ng_tuft(int32_t ix, int32_t iy, float *dx, float *dy, float *height) {
    const uint32_t h = ng_hash(ix, iy);
    if (h % 100u >= NG_TUFT_PERCENT) return 0;
    *dx = (float)((h >> 8) & 255u) * (NG_CELL / 256.0f);
    *dy = (float)((h >> 16) & 255u) * (NG_CELL / 256.0f);
    *height = 0.05f + (float)(h >> 24) * (0.03f / 256.0f);
    return 1;
}

/* #302: the SOFT ring (past the inner tufts) keeps this share of the tufts, by the cell's own hash: 43 % of 1.6 per wu^2 = 0.69, her 120 over 3..8 wu (173 wu^2) */
#define NG_TUFT_FAR_KEEP 43

/* #302: the Xbox detail object bitmap grass_small (a30 bitmaps.pak, tag name below; baked 64 px ARGB4444 VQ with mips, 3,414 B VRAM): six blades in the top half of the sheet.
 * Rectangles (left, right, top, bottom, 0..1) read from the tag's sprite sequence (assets_build/a30/bitmaps.json, entry effects\\detail_objects\\grass_small\\grass_small). */
#define NG_XB_GRASS_TAG "effects\\detail_objects\\grass_small\\grass_small"
#define NG_XB_BLADES 6
static const float ng_xb_blade[NG_XB_BLADES][4] = {
    { 0.15625f, 0.3359375f, 0.0f, 0.546875f }, { 0.5f, 0.6640625f, 0.0f, 0.453125f }, { 0.0f, 0.1328125f, 0.0f, 0.546875f },
    { 0.34375f, 0.484375f, 0.0f, 0.5234375f }, { 0.84375f, 0.9921875f, 0.0f, 0.3515625f }, { 0.6875f, 0.828125f, 0.0f, 0.4140625f } };
#define NG_XB_HEIGHT_MUL 3.2f   /* the tuft's 0.05-0.08 wu height times this = the blade's height (0.16-0.26 wu); the width follows the blade's own aspect */
static inline int ng_tuft_far(int32_t ix, int32_t iy) { return ng_hash(ix + 7919, iy - 104729) % 100u < NG_TUFT_FAR_KEEP; }

static inline uint16_t ng_grey565(int g) {
    if (g < 0) g = 0;
    if (g > 255) g = 255;
    return (uint16_t)((g >> 3) << 11 | (g >> 2) << 5 | (g >> 3));
}

/* The shell mask: grey about neutral 2ab (127), tiled. contrast: how far from neutral. */
static inline void ng_mask(uint16_t *texels, int contrast, uint32_t seed) {
    for (int y = 0; y < NG_MASK_SIDE; y++)
        for (int x = 0; x < NG_MASK_SIDE; x++) {
            int sum = 0;
            for (int s = 2; s <= 8; s *= 2) {   /* three grids, wrapped: the picture repeats without a seam */
                const int n = NG_MASK_SIDE / s, cx = x / s, cy = y / s;
                sum += (int)(ng_hash(cx % n + (int)seed, cy % n + s) & 255u) - 128;
            }
            texels[y * NG_MASK_SIDE + x] = ng_grey565(127 + sum * contrast / 384);
        }
}

/* A clump of three blades: where is_blade says so. Column offset leans with height (y 0 = the tip). */
static inline int ng_is_blade(int x, int y) {
    static const int8_t root[3] = { 4, 8, 12 }, lean[3] = { -2, 0, 3 }, tip[3] = { 5, 0, 3 };
    for (int b = 0; b < 3; b++) {
        if (y < tip[b]) continue;
        const int from_root = NG_BLADE_SIDE - 1 - y;
        const int centre = root[b] + lean[b] * from_root / (NG_BLADE_SIDE - 1);
        const int half = from_root < 8 ? 1 : 0;
        if (x >= centre - half && x <= centre + half) return 1;
    }
    return 0;
}

/* 2ab's neutral has no 16 bit value: 127 is 0.965, 128 is 1.03. Texel by texel the two cancel under the bilinear filter, so the quad leaves no rectangle. */
static inline uint16_t ng_neutral565(int x, int y) { return ng_grey565((x + y) & 1 ? 123 : 132); }

/* The soft blade: dark on neutral grey (2ab shades the frame, the ground shows through). */
static inline void ng_blade_soft(uint16_t *texels) {
    for (int y = 0; y < NG_BLADE_SIDE; y++)
        for (int x = 0; x < NG_BLADE_SIDE; x++)
            texels[y * NG_BLADE_SIDE + x] = ng_is_blade(x, y) ? ng_grey565(70 + y * 3) : ng_neutral565(x, y);
}

/* The punch-through blade: ARGB1555, a green blade, transparent elsewhere. Tip lighter than root. */
static inline void ng_blade_pt(uint16_t *texels) {
    for (int y = 0; y < NG_BLADE_SIDE; y++)
        for (int x = 0; x < NG_BLADE_SIDE; x++) {
            const int g = 24 - y / 2, r = 11 - y / 3, b = 5;
            texels[y * NG_BLADE_SIDE + x] = ng_is_blade(x, y) ? (uint16_t)(0x8000u | r << 10 | g << 5 | b) : (uint16_t)0;
        }
}

#endif
