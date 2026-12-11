/* Per-pixel lightmap layer of a BSP (CE fidelity plan Phase E, project ruling 4 of 2026-10-21; docs/archive/graphics/SPACE_RENDERING.md "Autumn hull lighting").
 *
 * CONFIRMED (OpenCE source/rasterizer/xbox/rasterizer_xbox_environment.c _rasterizer_environment_lightmap_draw): the environment's
 * lightmap is a texture stage of the environment pass, sampled per pixel with the surface's own lightmap uv (the second vertex stream,
 * `vertex_buffer + !lightmap_missing`). The port bakes it into one colour per vertex (tools/assets/convert_bsp.py LM_GAIN), which on the
 * Pillar of Autumn hull (a10_space) leaves the lit panels and the shadow edges of the lightmap between vertices.
 *
 * DREAMCAST ADAPTATION: the PVR has one texture per pass. A chunk of a material whose detail slot carries DETAIL_LAYER_LIGHTMAP (convert_bsp
 * LIGHTMAP_LAYER) is drawn with a white base colour in the opaque pass, and the TR list multiplies the frame by the lightmap page:
 * 2 x frame x (texel x gain), gain = LM_GAIN / 2 in the vertex colour, so the result is base x lightmap x LM_GAIN, the converter's gain.
 * Only at OBJECT DETAIL Fidelity / Xtreme (level.c lm_layer_on); a chunk the layer's vertex budget cannot take keeps its baked colour.
 *
 * bsp/<name>.dlu (convert_bsp.pack_lmuv): 'DCLU' | version u32 = 1 | vertex count u32 | gain f32 | count x (u16 u, u16 v), u = q / 65535.
 * Portable (host tests: tests/lmlayer_test.c). */
#ifndef LMLAYER_H
#define LMLAYER_H

#include <stdint.h>
#include <string.h>
#include "dce_mem.h"

#define LMLAYER_FLAG 0x40000000u          /* detail layer func bit (convert_bsp DETAIL_LAYER_LIGHTMAP); tag = lightmap tag | page << 16 */
#define LMLAYER_HEADER 16u
#define LMLAYER_VERTEX_BUDGET 18000u      /* TR list vertices the layer may take a frame (LIST_VERTEX_BUDGET 30000: the rest keeps 12000) */

/* The .dlu header: 1 and the gain when it is a version 1 table of exactly vertex_count vertices and size bytes hold it all, else 0. */
static inline int lmlayer_header(const uint8_t *blob, uint32_t size, uint32_t vertex_count, float *gain) {
    uint32_t version, count;
    float g;
    if (!blob || size < LMLAYER_HEADER || memcmp(blob, "DCLU", 4))
        return 0;
    dce_memcpy(&version, blob + 4, 4);
    dce_memcpy(&count, blob + 8, 4);
    dce_memcpy(&g, blob + 12, 4);
    if (version != 1 || count != vertex_count || count > (0xFFFFFFFFu - LMLAYER_HEADER) / 4u || size - LMLAYER_HEADER < count * 4u)
        return 0;
    if (!(g > 0.0f && g <= 1.0f))   /* a gain the vertex colour cannot carry (NaN fails too) */
        return 0;
    *gain = g;
    return 1;
}

/* The layer of one material: the detail layer word pair (tag, func) whose func has LMLAYER_FLAG -> 1, the lightmap tag and page. */
static inline int lmlayer_of(uint32_t tag, uint32_t func, uint32_t *bitmap_tag, int *page) {
    if (tag == 0xFFFFFFFFu || !(func & LMLAYER_FLAG))
        return 0;
    *bitmap_tag = tag & 0xFFFFu;
    *page = (int)((tag >> 16) & 0xFFu);
    return 1;
}

/* Vertices one chunk may emit in the layer: its strip index words (one strip vertex each at most) plus an eighth for near / guard clipping. */
static inline uint32_t lmlayer_chunk_cost(uint32_t index_count) {
    return index_count + index_count / 8u + 8u;
}

/* The frame's reservation: 1 and the cost added when it fits the budget, else 0 (the chunk keeps its baked colour). */
static inline int lmlayer_reserve(uint32_t *reserved, uint32_t budget, uint32_t index_count) {
    uint32_t cost = lmlayer_chunk_cost(index_count);
    if (cost > budget || *reserved > budget - cost)
        return 0;
    *reserved += cost;
    return 1;
}

static inline float lmlayer_uv(uint16_t q) { return (float)q * (1.0f / 65535.0f); }

#endif
