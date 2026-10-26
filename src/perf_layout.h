#ifndef PERF_LAYOUT_H
#define PERF_LAYOUT_H
/* Where the VERBOSE perf overlay puts things, in the HUD's 640x480 layout px (level.c rect / hud_small_text map them to 4:3, wide and reduced screens).
 * Pure numbers so tests/perf_window_test.c can prove every region sits inside the panel and no two overlap, as menu_overlap_test.c does for the menu. */

#include <stdint.h>
#include "frame_profile.h"

#define PL_PHASES 19          /* rows of the Pie's phase table */
#define PL_VIEWS 3            /* Pie, Memory, KOS */
#define PL_ROW_H 13.0f        /* the small font's ink is about 13 px tall */

#define PL_PANEL_X 16.0f
#define PL_PANEL_Y 6.0f
#define PL_PANEL_W 608.0f
#define PL_PANEL_H 468.0f

/* The Pie view's legend, from the body's left edge: the swatch, the phase name, the numbers right aligned at these offsets. */
#define PL_PIE_LEGEND_X 290.0f
#define PL_PIE_NAME_X 14.0f
#define PL_PIE_R_MS 250.0f
#define PL_PIE_R_PCT 296.0f

/* The KOS view's columns, from the body's left edge: the event name, per frame right aligned, share of wall time right aligned. */
#define PL_KOS_NAME_X 14.0f
#define PL_KOS_R_VAL 360.0f
#define PL_KOS_R_SHARE 470.0f

typedef struct { float x, y, w, h; } pl_rect_t;

enum { PL_TITLE, PL_SYS, PL_FPS, PL_TAB0, PL_FOOTER = PL_TAB0 + PL_VIEWS, PL_REGIONS };

static inline pl_rect_t pl_region(int id) {
    const float x = 24.0f, w = 588.0f;
    if (id == PL_TITLE) return (pl_rect_t){ x, 9.0f, w, PL_ROW_H };
    if (id == PL_SYS) return (pl_rect_t){ x, 23.0f, w, PL_ROW_H };
    if (id == PL_FPS) return (pl_rect_t){ x, 37.0f, w, PL_ROW_H };
    if (id >= PL_TAB0 && id < PL_FOOTER) return (pl_rect_t){ x + 104.0f * (float)(id - PL_TAB0), 438.0f, 96.0f, 15.0f };
    if (id == PL_FOOTER) return (pl_rect_t){ x, 456.0f, w, PL_ROW_H };
    return (pl_rect_t){ 0, 0, 0, 0 };
}
/* The area the Pie, Memory and KOS views use between the system line and the tab strip. */
static inline pl_rect_t pl_body(void) { return (pl_rect_t){ 24.0f, 51.0f, 588.0f, 383.0f }; }

/* The Pie's phases and the frame_profile.h jobs each sums (exclusive buckets, so the rows add up to the frame without the overlay). Every FP_ job but
 * FP_OVERLAY is in exactly one row (tests/perf_window_test.c checks it). Our frame, not another engine's: the names follow what level.c really runs. */
typedef struct { const char *name; uint32_t argb; uint8_t jobs; uint8_t job[3]; } pl_phase_t;
static const pl_phase_t pl_phases[PL_PHASES] = {
    { "Audio",               0xff6a8cff, 1, { FP_AUDIO } },
    { "Input",               0xff58c8e8, 1, { FP_INPUT } },
    { "AI + gameplay",       0xff68d8a8, 1, { FP_AI } },
    { "Script + actors",     0xff48b878, 2, { FP_SCRIPT, FP_ACTORS } },
    { "Collision + physics", 0xff40c8c8, 1, { FP_PHYSICS } },
    { "Animation + skin",    0xffe8d048, 1, { FP_ANIMATION } },
    { "Texture upload",      0xffd89858, 1, { FP_UPLOAD } },
    { "Pre-draw (cull)",     0xff9878e8, 1, { FP_VISIBILITY } },
    { "World draw (BSP)",    0xff30d070, 1, { FP_BSP } },
    { "Detail passes",       0xff88e050, 1, { FP_DETAIL } },
    { "Model draw",          0xff38a8d8, 1, { FP_MODELS } },
    { "Particles + FX",      0xffe878c0, 1, { FP_FX } },
    { "Shadows",             0xffa8a8b8, 1, { FP_SHADOW } },
    { "HUD / UI build",      0xfff08898, 1, { FP_HUD } },
    { "PVR submit",          0xffc8e060, 1, { FP_PRESENT } },
    { "PVR wait",            0xff5898f0, 1, { FP_WAIT } },
    { "Vblank wait",         0xff7878c8, 1, { FP_VBLANK } },
    { "Update (rest)",       0xffe8a050, 1, { FP_UPDATE } },
    { "Other",               0xffb890c8, 1, { FP_OTHER } },
};

#endif
