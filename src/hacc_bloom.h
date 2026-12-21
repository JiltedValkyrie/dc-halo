/* The BLOOM row's glow: HACC's three-octave bloom (third_party/HACC,
 * effects/post/bloom_wide.h).
 *
 * Before each frame's scene, the bright things the last frame drew (lamp and vehicle light
 * halos, the energy sword, plasma bolts, muzzle flashes) and this frame's sun are drawn as soft
 * discs into a 96 x 64 picture. HACC cuts that picture to its bright part on the PowerVR, blurs
 * it at 48 x 32, 24 x 16 and 12 x 8, adds the three into one 48 x 32 picture, and the frame
 * adds that over itself under the HUD. Nothing reads the frame back and nothing is copied
 * between RAM and video memory. The glow is not stopped by walls: a lamp behind a wall still
 * glows round it.
 *
 * Video memory: 30 KB while the row is on (five render targets), taken under the same VRAM gate
 * as the other frame effects. Campaign ELF only. */
#ifndef DCE_HACC_BLOOM_H
#define DCE_HACC_BLOOM_H

#include <stdint.h>
#include "pvr_fx.h"

#if PVR_FX_SUBSET

/* Projects a world point to screen pixels with this frame's camera. Returns 0 when the point
 * is behind the near plane. radius_px is `radius` world units at that depth, in pixels. */
typedef int (*hacc_bloom_project_fn)(const float world[3], float radius, float *x, float *y,
                                     float *radius_px);

/* The row: 1 ON (the bloom starts at the next frame), 0 OFF (the render targets are freed). */
void hacc_bloom_set(int on);

/* Before pvr_shutdown or when freeing VRAM while paused: waits for idle and frees the render
 * targets. They are allocated again on the next frame that draws a bloom. */
void hacc_bloom_suspend(void);

/* The PowerVR was reset or the screen mode changed: the render targets and tile tables went.
 * tiles_x, tiles_y: the new screen in 32 pixel tiles. */
void hacc_bloom_forget(unsigned tiles_x, unsigned tiles_y);

/* A bright thing drawn this frame, in world units; its glow shows from the next frame on, seen
 * through that frame's camera. argb: its colour, the alpha byte its strength. */
void hacc_bloom_light(const float world[3], float radius, uint32_t argb);

/* hacc_bloom_light whose disc is at most max_src_px source pixels in radius (96 x 64 picture). */
void hacc_bloom_light_capped(const float world[3], float radius, uint32_t argb,
                             float max_src_px);

/* A bright thing already on this frame's screen (the sun), in screen pixels. */
void hacc_bloom_disc(float x, float y, float radius_px, uint32_t argb);

/* Before the frame's scene: the source picture and the four blur passes. w, h: the screen in
 * pixels. Does nothing while the row is OFF, while the tile tables are still being learnt, or
 * when the render targets did not fit. */
void hacc_bloom_render(hacc_bloom_project_fn project, float w, float h);

/* In the frame's translucent list, under the HUD: adds the glow over the screen. */
void hacc_bloom_composite(float w, float h);

#endif /* PVR_FX_SUBSET */

#endif
