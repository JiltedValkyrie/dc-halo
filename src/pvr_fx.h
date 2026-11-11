/* SH4DER-PVR effects of the DEBUG > SH4DER page (#303, her order 2026-11-11: "update DCE with the new sh4der-pvr library and make sure it's all wired up in debug for untouched things").
 * Halo: DCE addition (OpenCE has no post effects), DEPARTURE, dev image rows only, never saved, every row OFF at start, a release image forces them OFF: the release picture is byte-identical.
 * Step 2: the frame read (sh4der_frame), EYE (sh4der_look), BLOOM, RAYS and CURVE (sh4der_glow). The rows' strengths are her demo presets. Campaign ELF only (the match has no debug rows).
 * RAM while any row is on: one malloc, SH4DER_FX_RAM bytes (the two 80 x 60 read grids, the bloom map's staging); freed when every row is OFF. VRAM: the bloom map and its shrink 17 KB while BLOOM or RAYS is on
 * (sh4der_glow_init refuses when it does not fit: one serial row, the row idles). */
#ifndef DCE_PVR_FX_H
#define DCE_PVR_FX_H

#include <stdint.h>

/* The BUILD switch (Lead's ruling 2026-11-11, Parity's memory line): the SH4DER-PVR rows and their code are compiled only into a PARITYTEST / dev image (Makefile PVR_FX, default = SERIAL_VERBOSE),
 * campaign ELF only. A release / TESTER image and the match ELF carry none of it: no object, no hook, no menu row, no video_t field. */
#ifndef DCE_PVR_FX
#define DCE_PVR_FX 0
#endif
#if DCE_PVR_FX && !DCE_MULTIPLAYER
#define PVR_FX_LIVE 1
#else
#define PVR_FX_LIVE 0
#endif

/* The rows' steps: 0 is OFF (CURVE: straight). The first ON step of each is her demo preset. */
#define SH4DER_FX_EYE_STEPS 4      /* OFF, 0.25 (her preset), 0.50, 1.00 */
#define SH4DER_FX_BLOOM_STEPS 4    /* OFF, 0.50, 1.00 (her preset), 1.50 */
#define SH4DER_FX_RAYS_STEPS 4     /* OFF, 0.50, 1.00 (her preset), 2.00 */
#define SH4DER_FX_SHAFTS_STEPS 4   /* OFF, 0.50 (her preset), 1.00, 2.00 */
#define SH4DER_FX_CA_STEPS 4       /* OFF, 1.00 (her preset: red and blue 3 px apart in the corner), 2.00, 4.00 */
#define SH4DER_FX_TAA_STEPS 4      /* OFF, 0.90 (her preset, dynamic 68 % still / 30 % moving), 0.60, 0.30 */
#define SH4DER_FX_FOCUS_STEPS 4    /* OFF, DISC (the scope), BAND (tilt-shift), RECT (a close-up subject) */
#define SH4DER_FX_CURVE_STEPS 2    /* STRAIGHT (her default), SQUARED: the threshold stays 0.80 */
#define SH4DER_FX_EYE_DEFAULT_ON 1     /* the step the A button / first RIGHT lands on: her preset */
#define SH4DER_FX_BLOOM_DEFAULT_ON 2
#define SH4DER_FX_RAYS_DEFAULT_ON 2

static const float SH4DER_FX_EYE_LEVEL[SH4DER_FX_EYE_STEPS] = { 0.0f, 0.25f, 0.50f, 1.00f };
static const float SH4DER_FX_BLOOM_LEVEL[SH4DER_FX_BLOOM_STEPS] = { 0.0f, 0.50f, 1.00f, 1.50f };
static const float SH4DER_FX_RAYS_LEVEL[SH4DER_FX_RAYS_STEPS] = { 0.0f, 0.50f, 1.00f, 2.00f };
static const float SH4DER_FX_SHAFTS_LEVEL[SH4DER_FX_SHAFTS_STEPS] = { 0.0f, 0.50f, 1.00f, 2.00f };
static inline float sh4der_fx_shafts_value(int s) { return SH4DER_FX_SHAFTS_LEVEL[s >= 0 && s < SH4DER_FX_SHAFTS_STEPS ? s : 0]; }
static const float SH4DER_FX_CA_LEVEL[SH4DER_FX_CA_STEPS] = { 0.0f, 1.00f, 2.00f, 4.00f };
static const float SH4DER_FX_TAA_LEVEL[SH4DER_FX_TAA_STEPS] = { 0.0f, 0.90f, 0.60f, 0.30f };
static inline float sh4der_fx_ca_value(int s) { return SH4DER_FX_CA_LEVEL[s >= 0 && s < SH4DER_FX_CA_STEPS ? s : 0]; }
static inline float sh4der_fx_taa_value(int s) { return SH4DER_FX_TAA_LEVEL[s >= 0 && s < SH4DER_FX_TAA_STEPS ? s : 0]; }
static inline float sh4der_fx_eye_value(int s) { return SH4DER_FX_EYE_LEVEL[s >= 0 && s < SH4DER_FX_EYE_STEPS ? s : 0]; }
static inline float sh4der_fx_bloom_value(int s) { return SH4DER_FX_BLOOM_LEVEL[s >= 0 && s < SH4DER_FX_BLOOM_STEPS ? s : 0]; }
static inline float sh4der_fx_rays_value(int s) { return SH4DER_FX_RAYS_LEVEL[s >= 0 && s < SH4DER_FX_RAYS_STEPS ? s : 0]; }

/* The rows' steps, from video_apply_options (this session only). */
void sh4der_fx_set(int eye, int bloom, int rays, int curve, int shafts, int ca, int taa);
/* The LENS page (step 5): vignette, grain (sh4der_lens), focus (0 OFF, 1 DISC, 2 BAND, 3 RECT), ao (the screen cavity), visor (THERMAL). 0 / 1 each but focus. All OFF at start; the library's own strengths. */
void sh4der_fx_set_lens(int vignette, int grain, int focus, int ao, int visor);
/* CA and TAA (the frame texture). The texture is the VIDEO mode's size (640x480: 640 KB, 320x240: 160 KB; TAA holds two) and only those two modes: not the widescreen modes, not AA 2X, not REC ROOM (its trail shares the PVR's one
 * stride register). TAA is locked off unless the mode is 320x240 (her ruling). No VRAM: the row idles and one row says "CA: needs N KB more VRAM". RES is the existing VIDEO > RESOLUTION row: no row of its own. */
/* Once a frame, before the scene begins: what the rows need this frame. yaw, pitch (radians), focal (render pixels), the camera's x, y, dt for the walk. allowed: 0 in a mode the texture cannot be (wide, AA 2X, REC ROOM). */
void sh4der_fx_frame_begin(float yaw, float pitch, float focal, float cam_x, float cam_y, float dt, unsigned fb_w, unsigned fb_h, int allowed);
/* In place of pvr_scene_begin: into the frame texture when a row diverts the frame, else the screen as before. */
void sh4der_fx_scene_begin(void);
/* The TAA jitter in render pixels (0 when TAA is off), added to the projection centre of the world; restored by the caller after the composite. */
float sh4der_fx_jitter_x(void);
float sh4der_fx_jitter_y(void);
/* After the world's translucent list: closes the texture's scene and opens the screen's with the picture on it (plain, or CA's three copies, and the TAA history). The HUD and the effects go on after it. Returns 1 if it did. */
int sh4der_fx_composite(void);
/* 1 while the frame goes through the texture. */
int sh4der_fx_diverted(void);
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
