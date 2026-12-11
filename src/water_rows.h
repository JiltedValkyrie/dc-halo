/* WATER RIPPLES (Video > SHADERS, F-WATER-RIPPLES): two of a swat shader's four ripple rows, packed by convert_bsp.py into the material's second detail layer,
 * whose tag stays DETAIL_NONE so no other pass reads it. No bytes grow: a water material's second layer was empty. Portable (no KOS / PVR), host tested by
 * tests/water_rows_test.c.
 *
 * OpenCE rasterizer_xbox_water.c: 4 rows (NUMBER_OF_WATER_RIPPLES :77), each row's share r / sum of contribution factors. Dreamcast departure (PVR fill): one row
 * of each OpenCE pair (rows 0-1, rows 2-3), weights renormalised over the two, no mip fade (:407-410), and they shade the frame (2ab) rather than bend the reflection.
 * Motion (:351-361, :948-953; the composite as a full tile is Parity's reading): row uv = repeats x scale x uv + repeats x top scroll + row scroll + offset.
 * Layer words:  su = row 0 scroll, sv = row 1 scroll (angle in the high 16 bits, 65535 = 2 pi; speed in 1/10000 repeats per second in the low 16, as the world_env cube field),
 *               far_sq = map offsets (u0, v0, u1, v1, bytes, 255 = 1), func = WATER_ROWS_FLAG | weight of row 0 << 8 (255 = 1; row 1 has the rest) | repeats of row 1 << 4 | repeats of row 0. */
#ifndef WATER_ROWS_H
#define WATER_ROWS_H

#include <stdint.h>
#include <string.h>
#include "dce_mem.h"

#define WATER_ROWS_FLAG 0x20000000u   /* func bit 29 (bit 30 is lmlayer.h LMLAYER_FLAG): an older bake has no rows, the option then changes nothing */
#define WATER_ROWS_STEPS 4            /* menu.h VIDEO_WATER_RIPPLE_STEPS */

typedef struct { float angle, speed, off_u, off_v, repeats; } water_row_t;
typedef struct { water_row_t row[2]; float weight0; } water_rows_t;

/* layer: a bsp_detail_layer, 5 words (tag, su, sv, far_sq, func). 1 when it holds rows. */
static inline int water_rows_read(const void *layer, water_rows_t *out) {
    uint32_t w[5];
    dce_memcpy(w, layer, sizeof(w));
    if (w[0] != 0xFFFFFFFFu || !(w[4] & WATER_ROWS_FLAG))
        return 0;
    for (int r = 0; r < 2; r++) {
        const uint32_t scroll = w[1 + r], off = w[3] >> (r * 16);
        const uint32_t repeats = (w[4] >> (r * 4)) & 15u;
        out->row[r].angle = (float)(scroll >> 16) * (6.2831853f / 65535.0f);
        out->row[r].speed = (float)(scroll & 0xFFFFu) * 0.0001f;
        out->row[r].off_u = (float)(off & 255u) * (1.0f / 255.0f);
        out->row[r].off_v = (float)((off >> 8) & 255u) * (1.0f / 255.0f);
        out->row[r].repeats = (float)(repeats ? repeats : 1u);
    }
    out->weight0 = (float)((w[4] >> 8) & 255u) * (1.0f / 255.0f);
    return 1;
}

/* A row's share at strength 0..1: 1 the tag's weights over the two rows; lower, row 0 takes the rest (a test value, not OpenCE). OFF to the first step is a step: the rows have repeats and motion the single picture has not. */
static inline float water_row_weight(const water_rows_t *rows, int r, float strength) {
    return r == 0 ? 1.0f + (rows->weight0 - 1.0f) * strength : (1.0f - rows->weight0) * strength;
}

#endif
