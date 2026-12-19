/* The FILM GRAIN row: SH4DER-PVR's grain (sh4der_lens_grain_t), a 64 x 64 noise tile laid over
 * the whole screen at a new offset every frame, under the HUD.
 *
 * Video memory: the 8 KB tile while the row is on, under the frame effects' VRAM gate. One
 * translucent layer over the screen. Campaign ELF only. */
#ifndef DCE_FILM_GRAIN_H
#define DCE_FILM_GRAIN_H

#include <stdint.h>
#include "pvr_fx.h"

#if PVR_FX_SUBSET

/* The row: 1 ON, 0 OFF (the tile is freed). */
void film_grain_set(int on);

/* The PowerVR was reset: the tile went with its textures. */
void film_grain_forget(void);

/* Between scenes, before the frame's scene: makes the tile when the row is on. Its upload goes
 * by PVR DMA and waits for the last render, so it never runs inside an open list. */
void film_grain_prepare(void);

/* In the frame's translucent list, over the bloom and under the HUD. frame moves the tile. */
void film_grain_draw(uint32_t frame, float w, float h);

#endif /* PVR_FX_SUBSET */

#endif
