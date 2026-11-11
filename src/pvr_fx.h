/* SH4DER-PVR effects of the DEBUG > SH4DER page (#303, her order 2026-11-11: "update DCE with the new sh4der-pvr library and make sure it's all wired up in debug for untouched things").
 * Halo: DCE addition (OpenCE has no post effects), DEPARTURE, dev image rows only, never saved, every row OFF at start, a release image forces them OFF: the release picture is byte-identical.
 * Step 2: the frame read (sh4der_frame), EYE (sh4der_look), BLOOM, RAYS and CURVE (sh4der_glow). The rows' strengths are her demo presets. Campaign ELF only (the match has no debug rows).
 * RAM while any row is on: one malloc, SH4DER_FX_RAM bytes (the two 80 x 60 read grids, the bloom map's staging); freed when every row is OFF. VRAM: the bloom map and its shrink 17 KB while BLOOM or RAYS is on
 * (sh4der_glow_init refuses when it does not fit: one serial row, the row idles). */
#ifndef DCE_PVR_FX_H
#define DCE_PVR_FX_H

#include <stdint.h>

/* The rows' steps: 0 is OFF (CURVE: straight). The first ON step of each is her demo preset. */
#define SH4DER_FX_EYE_STEPS 4      /* OFF, 0.25 (her preset), 0.50, 1.00 */
#define SH4DER_FX_BLOOM_STEPS 4    /* OFF, 0.50, 1.00 (her preset), 1.50 */
#define SH4DER_FX_RAYS_STEPS 4     /* OFF, 0.50, 1.00 (her preset), 2.00 */
#define SH4DER_FX_SHAFTS_STEPS 4   /* OFF, 0.50 (her preset), 1.00, 2.00 */
#define SH4DER_FX_CURVE_STEPS 2    /* STRAIGHT (her default), SQUARED: the threshold stays 0.80 */
#define SH4DER_FX_EYE_DEFAULT_ON 1     /* the step the A button / first RIGHT lands on: her preset */
#define SH4DER_FX_BLOOM_DEFAULT_ON 2
#define SH4DER_FX_RAYS_DEFAULT_ON 2

static const float SH4DER_FX_EYE_LEVEL[SH4DER_FX_EYE_STEPS] = { 0.0f, 0.25f, 0.50f, 1.00f };
static const float SH4DER_FX_BLOOM_LEVEL[SH4DER_FX_BLOOM_STEPS] = { 0.0f, 0.50f, 1.00f, 1.50f };
static const float SH4DER_FX_RAYS_LEVEL[SH4DER_FX_RAYS_STEPS] = { 0.0f, 0.50f, 1.00f, 2.00f };
static const float SH4DER_FX_SHAFTS_LEVEL[SH4DER_FX_SHAFTS_STEPS] = { 0.0f, 0.50f, 1.00f, 2.00f };
static inline float sh4der_fx_shafts_value(int s) { return SH4DER_FX_SHAFTS_LEVEL[s >= 0 && s < SH4DER_FX_SHAFTS_STEPS ? s : 0]; }
static inline float sh4der_fx_eye_value(int s) { return SH4DER_FX_EYE_LEVEL[s >= 0 && s < SH4DER_FX_EYE_STEPS ? s : 0]; }
static inline float sh4der_fx_bloom_value(int s) { return SH4DER_FX_BLOOM_LEVEL[s >= 0 && s < SH4DER_FX_BLOOM_STEPS ? s : 0]; }
static inline float sh4der_fx_rays_value(int s) { return SH4DER_FX_RAYS_LEVEL[s >= 0 && s < SH4DER_FX_RAYS_STEPS ? s : 0]; }

/* The rows' steps, from video_apply_options (this session only). */
void sh4der_fx_set(int eye, int bloom, int rays, int curve, int shafts);
/* The PVR restarted: its textures went (like crt_filter_forget). */
void sh4der_fx_forget(void);
/* 1 while any row is on (the frame is read, a stamp is laid). */
int sh4der_fx_active(void);
/* The sun, once a frame before the draw: su, sv 0..1 across the screen rectangle, share 0..1 (0: no sun in view or hidden), facing the cosine between the view axis and the sun (SH4FTS casts as the camera turns to it). */
void sh4der_fx_sun(float su, float sv, float share, float facing);
/* One frame, after the world's translucent list and the torch, under the HUD: read the frame on screen, EYE, BLOOM, RAYS. w x h: the screen rectangle in PVR pixels; fb_w x fb_h: the front buffer;
 * torch_lit: the flashlight beam is lit (the eye holds, as in the demo); paused: the frame is not advanced. */
void sh4der_fx_draw(float w, float h, unsigned fb_w, unsigned fb_h, int torch_lit, int paused);
/* The frame's stamp, last of the frame, over everything (the next read names the frame it found). */
void sh4der_fx_stamp(void);
/* The serial rows of the last second: the read's time, once per load (VERBOSE builds). */
uint32_t sh4der_fx_read_us(void);

#endif
