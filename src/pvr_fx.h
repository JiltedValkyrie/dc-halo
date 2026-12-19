/* SH4DER-PVR effects of the DEBUG > SH4DER page (#303, 2026-11-11: "update DCE with the new sh4der-pvr library and make sure it's all wired up in debug for untouched things").
 * Halo: DCE addition (OpenCE has no post effects), DEPARTURE, dev image rows only, never saved, every row OFF at start, a release image forces them OFF: the release picture is byte-identical.
 * Step 2: the frame read (sh4der_frame), BLOOM, RAYS and CURVE (sh4der_glow); EYE, CA, TAA, FOCUS, AO and VISOR removed 2026-12-02 (Lead's order, removal (B)). The rows' strengths are her demo presets. Campaign ELF only (the match has no debug rows).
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
/* Two tiers (release tier, 2026-11-12 spec: BLOOM, GODRAYS, VIGNETTE, GRAIN, SH4FTS are player settings, so the release link carries them; Cortana + Junior, #132 / #303):
 *   DCE_PVR_FX 0  no SH4DER code at all (the match ELF is always 0).
 *   DCE_PVR_FX 2  the release subset, PVR_FX_SUBSET: the frame read, BLOOM, RAYS, CURVE, SH4FTS, BOX / EDGE / COPIES / HALO / READ, VIGNETTE, GRAIN (objects sh4der_frame, glow, shafts, lens + pvr_fx.c).
 *   DCE_PVR_FX 1  the dev tier (PARITYTEST), PVR_FX_LIVE: the subset plus the DEBUG > SH4DER / LENS tabs (same objects).
 * Campaign ELF only. */
#if DCE_PVR_FX >= 1 && !DCE_MULTIPLAYER
#define PVR_FX_SUBSET 1
#else
#define PVR_FX_SUBSET 0
#endif
#if DCE_PVR_FX == 1 && !DCE_MULTIPLAYER
#define PVR_FX_LIVE 1
#else
#define PVR_FX_LIVE 0
#endif
/* The normal maps are not a switch (2026-12-02: "that shouldn't even be an option to NOT bake it"): the campaign ELF always has them, a clean checkout and tools/build-game.ps1
 * build them with no environment and no make argument. The one exception is the MULTIPLAYER ELF: 0 (F-MP-TORCHBUMP-BUILD: level.c's muzzle code is campaign only; a match has no torch normal map). */
#ifdef TORCH_BUMP
#error "TORCH_BUMP is not a build switch since 2026-12-02: src/pvr_fx.h sets it (campaign 1, MULTIPLAYER 0)"
#endif
#if DCE_MULTIPLAYER
#define TORCH_BUMP 0
#else
#define TORCH_BUMP 1
#endif
/* F-TORCH-C-DEBUG: the multi-pass bump's DEBUG > NORMAL MAP PASSES row exists only in a PARITYTEST image (TORCH_C_DEBUG). */
#define TORCH_C (TORCH_BUMP && PVR_FX_SUBSET)   /* the multi-pass ENGINE (level.c, torch_c_palette.h): in every campaign ELF (TORCH_BUMP 1 above; the bake always makes the layers, tools/assets/torch_bump.py). The NORMAL MAPS row ON = BEST 4 on the map of level.c torch_c_list: c20 */
#define TORCH_C_DEBUG (TORCH_BUMP && PVR_FX_LIVE)   /* its DEBUG > NORMAL > NORMAL MAP PASSES row and notes: PARITYTEST images only */
/* The VRAM gate (#336, b6: "Bloom and godrays dont even work": the fixed 448 KB reserve of 2026-11-12 left them idle at 170-292 KB free): the bloom map (17 KB), SH4FTS (16 KB) and
 * the grain tile (8 KB) are made when their size, this margin and the lazy bytes still to come (level.c level_lazy_left: the map's effects\ / weapons\ bitmaps and model spheres not
 * yet resident, capped as the load's lazy reserve) are free; a refusal waits for sh4der_fx_wake() (#496: no timer; level.c calls it when a lazy texture lands or fails in play). */
#define SH4DER_FX_VRAM_MARGIN_KB 48   /* #340: covers the pause fonts (menu_sink_hud.c DOSSIER_VRAM_MAX 40 KB, made on every pause and outside level_lazy_left) + 8 KB: a part never takes the room they need */
/* level.c: the lazy uploads' bytes still to come this load (0 in a cutscene); a walk over every texture entry, so only on a wake */
uint32_t level_lazy_left(void);
/* A pending effect part tests its VRAM gate once on the next draw (a load and a row change wake it themselves). */
void sh4der_fx_wake(void);
/* The VRAM gate above for `kb` KB: 1 when it fits now. */
int sh4der_fx_vram_fits(unsigned kb);
/* Counts the wakes: an effect that was refused asks the gate again when this moves. */
uint32_t sh4der_fx_wake_count(void);

/* The rows' steps: 0 is OFF (CURVE: straight). The first ON step of each is her demo preset. */
#define SH4DER_FX_BLOOM_STEPS 31   /* OFF, then 0.05 .. 1.50 in 0.05 steps (her preset 1.00 = step 20) */
#define SH4DER_FX_RAYS_STEPS 41    /* OFF, then 0.05 .. 2.00 in 0.05 steps (her preset 1.00 = step 20) */
#define SH4DER_FX_SHAFTS_STEPS 41  /* OFF, then 0.05 .. 2.00 in 0.05 steps (her preset 0.50 = step 10) */
#define SH4DER_FX_CURVE_STEPS 2    /* STRAIGHT (her default), SQUARED: the threshold stays 0.80 */
#define SH4DER_FX_BLOOM_DEFAULT_ON 20
#define SH4DER_FX_RAYS_DEFAULT_ON 20

/* BLOOM, RAYS and SH4FTS: the level is the step over 20 (0.05 per step, exact for 0.25 / 0.50 / 1.00 / 1.50 / 2.00); a step outside the row reads as OFF. */
#define SH4DER_FX_STEP_DIV 20.0f
static inline float sh4der_fx_ladder(int s, int steps) { return s > 0 && s < steps ? (float)s / SH4DER_FX_STEP_DIV : 0.0f; }
static inline float sh4der_fx_shafts_value(int s) { return sh4der_fx_ladder(s, SH4DER_FX_SHAFTS_STEPS); }
static inline float sh4der_fx_bloom_value(int s) { return sh4der_fx_ladder(s, SH4DER_FX_BLOOM_STEPS); }
static inline float sh4der_fx_rays_value(int s) { return sh4der_fx_ladder(s, SH4DER_FX_RAYS_STEPS); }

/* #132 (2026-11-12: bloom and rays only matter in a middle box, and she sets it): BOX 0 OFF, 1..15 = size 0.30 .. 1.00 of the screen width (height 0.95 x that), centred; the first ON step is her box
 * 0.65 (step 8). RAY COPIES (1..6) and GLOW PASSES (1..3) are stored inverted: 0 = the old 6 copies / 3 passes, so a zeroed video_t draws what it did. */
#define SH4DER_FX_BOX_STEPS 16
#define SH4DER_FX_BOX_DEFAULT_ON 8
#define SH4DER_FX_EDGE_STEPS 7        /* BOX EDGE: 0 HARD (the 32 px tile edge), then 0.05 .. 0.30 of the box, the glow and rays fade to 0 over that width inside the box edge */
#define SH4DER_FX_EDGE_DEFAULT_ON 2   /* 0.10 */
#define SH4DER_FX_BOX_DEFAULT 0       /* BOX OFF (2026-11-20, hidden; 15 = size 1.00 before, her defaults 2026-11-12 #308): ONE constant, the debug row starts here; EDGE 0 = HARD (the feather shows a dotted texture, #308) */
#define SH4DER_FX_COPIES_STEPS 6
#define SH4DER_FX_HALO_STEPS 3
static inline float sh4der_fx_box_size(int s) { return s > 0 && s < SH4DER_FX_BOX_STEPS ? 0.25f + 0.05f * (float)s : 0.0f; }
static inline float sh4der_fx_edge_width(int s) { return s > 0 && s < SH4DER_FX_EDGE_STEPS ? 0.05f * (float)s : 0.0f; }
static inline int sh4der_fx_copies(int s) { return s >= 0 && s < SH4DER_FX_COPIES_STEPS ? SH4DER_FX_COPIES_STEPS - s : SH4DER_FX_COPIES_STEPS; }
static inline int sh4der_fx_halo_passes(int s) { return s >= 0 && s < SH4DER_FX_HALO_STEPS ? SH4DER_FX_HALO_STEPS - s : SH4DER_FX_HALO_STEPS; }
void sh4der_fx_set_box(int box, int edge, int copies, int halo);

/* The player's EFFECTS / CAMERA rows and the debug values behind them (2026-11-12: "values hidden from Settings, only On/Off; adjustable in debug only"). PVR_FX_SUBSET = the effects a release image may carry
 * (DCE_PVR_FX >= 1, campaign ELF only; Cortana's tier block in this header defines it, this copy keeps the meaning if that block is not merged first); PVR_FX_LIVE (above) is the dev set on top.
 * BLOOM and GODRAYS (On / Off) follow the QUALITY preset (OFF on Performance), VIGNETTE and GRAIN are ON, SH4FTS runs with GODRAYS and DIFFRACTION (2026-11-20: 0.65, else OFF); every strength is a fixed value the DEBUG rows can change. */
#ifndef PVR_FX_SUBSET
#if DCE_PVR_FX >= 1 && !DCE_MULTIPLAYER
#define PVR_FX_SUBSET 1
#else
#define PVR_FX_SUBSET 0
#endif
#endif
/* 1: the BLOOM row runs this frame-read bloom and GODRAYS draws again. 0 (the game): BLOOM is
 * HACC's (src/hacc_bloom.c), GODRAYS and DIFFRACTION draw nothing. The code stays. */
#ifndef PVR_FX_OLD_BLOOM
#define PVR_FX_OLD_BLOOM 0
#endif
#define SH4DER_FX_BLOOM_DEFAULT 10    /* BLOOM 0.50 */
#define SH4DER_FX_RAYS_DEFAULT 10     /* GODRAYS 0.50 */
#define SH4DER_FX_SHAFTS_DEFAULT 0    /* SH4FTS OFF (2026-11-20, hidden; 0.40 before): a release image runs it through DIFFRACTION only */
#define SH4DER_FX_SHAFTS_DIFFRACTION 13   /* DIFFRACTION on (2026-11-20): the SH4FTS pass at step 13 = 0.65, with GODRAYS on; level.c video_apply_options */
#define SH4DER_FX_COPIES_DEFAULT 5    /* RAY COPIES 1: stored inverted (sh4der_fx_copies) */
#define SH4DER_FX_HALO_DEFAULT 2      /* GLOW PASSES 1: stored inverted (sh4der_fx_halo_passes) */
#define SH4DER_FX_READ_DEFAULT 1      /* FRAME READ 1 READ */
/* FRAME READ (#303, Senior): 0 the library's read (the glow cell's darker of two pixels 3 right and 3 down), 1 one 32-bit read a cell (the darker of two pixels side by side). */
void sh4der_fx_set_read(int one);

/* The rows' steps, from video_apply_options (this session only). */
void sh4der_fx_set(int bloom, int rays, int curve, int shafts);
/* #333 the vignette's mesh: 0 PVR (the release: 16 spokes x 3 bands, 102 vertices), 1 CLASSIC (the library's 32 x 9, 594). DEBUG > LENS VIGNETTE MESH, dev images, this session only. */
/* The PVR restarted: its textures went (like crt_filter_forget). */
void sh4der_fx_forget(void);
/* 1 while any row is on (the frame is read, a stamp is laid). */
int sh4der_fx_active(void);
/* The sun, once a frame before the draw: su, sv 0..1 across the screen rectangle, share 0..1 (0: no sun in view or hidden), facing the cosine between the view axis and the sun (SH4FTS casts as the camera turns to it). */
void sh4der_fx_sun(float su, float sv, float share, float facing);
/* One frame, after the world's translucent list and the torch, under the HUD: read the frame on screen, BLOOM, RAYS. w x h: the screen rectangle in PVR pixels; fb_w x fb_h: the front buffer;
 * paused: the frame is not advanced. */
void sh4der_fx_draw(float w, float h, unsigned fb_w, unsigned fb_h, int paused);
/* The frame's stamp, last of the frame, over everything (the next read names the frame it found). */
void sh4der_fx_stamp(void);
/* The serial rows of the last second: the read's time, once per load (VERBOSE builds). */
uint32_t sh4der_fx_read_us(void);

#endif
