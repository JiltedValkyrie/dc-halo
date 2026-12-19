/* The BLOOM row's glow: HACC's retained bloom (third_party/HACC,
 * effects/post/bloom_retained.h).
 *
 * The bright things the last frame drew (lamp and vehicle light halos, the energy sword, plasma
 * bolts, muzzle flashes) and this frame's sun are sent as up to 52 discs. After each frame's
 * render the PowerVR draws them into a 96 x 64 picture, blurs it down to 48 x 32, 24 x 16 and
 * 12 x 8, scales it back to 48 x 32, and the next frame adds that over itself under the HUD.
 * The passes were captured once into video memory at start, so the frame never waits for them.
 * The glow is one frame old and is not stopped by walls.
 *
 * Video memory: 84 KB while the row is on (HACC's private block and five targets), taken under
 * the same VRAM gate as the other frame effects. A failed start or a replay fault leaves the
 * bloom off for the run. Campaign ELF only. */
#ifndef DCE_HACC_BLOOM_H
#define DCE_HACC_BLOOM_H

#include <stdint.h>
#include "pvr_fx.h"

#if PVR_FX_SUBSET

/* Projects a world point to screen pixels with this frame's camera. Returns 0 when the point
 * is behind the near plane. radius_px is `radius` world units at that depth, in pixels. */
typedef int (*hacc_bloom_project_fn)(const float world[3], float radius, float *x, float *y,
                                     float *radius_px);

/* The row: 1 ON (the bloom starts at the next frame), 0 OFF (no handler, no video memory). */
void hacc_bloom_set(int on);

/* Before sh4der_pvrx_wait_hook(0) and pvr_shutdown: the replay leaves the render-done chain
 * and gives its video memory back. It starts again on the next frame that draws a bloom. */
void hacc_bloom_suspend(void);

/* After pvr_init and sh4der_pvrx_wait_hook(1): the old video memory is gone. tiles_x, tiles_y:
 * the new screen in 32 pixel tiles (not used by the retained bloom). */
void hacc_bloom_forget(unsigned tiles_x, unsigned tiles_y);

/* A bright thing drawn this frame, in world units; its glow shows from the next frame on, seen
 * through that frame's camera. argb: its colour, the alpha byte its strength. */
void hacc_bloom_light(const float world[3], float radius, uint32_t argb);

/* hacc_bloom_light whose disc is at most max_src_px source pixels in radius (96 x 64 picture). */
void hacc_bloom_light_capped(const float world[3], float radius, uint32_t argb,
                             float max_src_px);

/* A bright thing already on this frame's screen (the sun), in screen pixels. */
void hacc_bloom_disc(float x, float y, float radius_px, uint32_t argb);

/* Before the frame's scene, outside any list: sends this frame's discs to the replay. w, h:
 * the screen in pixels. Does nothing while the row is OFF or when the bloom did not fit. */
void hacc_bloom_render(hacc_bloom_project_fn project, float w, float h);

/* In the frame's translucent list, under the HUD: adds the glow over the screen. */
void hacc_bloom_composite(float w, float h);

#endif /* PVR_FX_SUBSET */

#endif
