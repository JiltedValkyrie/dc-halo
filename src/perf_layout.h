#ifndef PERF_LAYOUT_H
#define PERF_LAYOUT_H
/* Where the VERBOSE perf overlay puts things, in the HUD's 640x480 layout px (level.c rect / hud_small_text map them to 4:3, wide and reduced screens).
 * Pure numbers so tests/perf_window_test.c can prove every region sits inside the panel and no two overlap, as menu_overlap_test.c does for the menu. */

#include <stdint.h>
#include "frame_profile.h"

#define PL_PHASES 19          /* rows of the Frame table */
#define PL_VIEWS 8            /* tab slots: VERBOSE uses eight (Frame, Collision, Mover, Models, BSP, Pie, Memory, Report), KOS three (Pie, Memory, KOS) */
#define PL_ROW_H 13.0f        /* the small font's ink is about 13 px tall */

#define PL_PANEL_X 16.0f
#define PL_PANEL_Y 6.0f
#define PL_PANEL_W 608.0f
#define PL_PANEL_H 468.0f

/* The Frame table's columns: the phase name from PL_X_NAME, numbers right aligned at these edges, the bar between PL_BAR_X and PL_BAR_X + PL_BAR_W. */
#define PL_X_SWATCH 26.0f
#define PL_X_NAME 40.0f
#define PL_R_AVG120 238.0f
#define PL_R_AVG600 306.0f
#define PL_R_P95 366.0f
#define PL_R_MAX 426.0f
#define PL_BAR_X 438.0f
#define PL_BAR_W 118.0f
#define PL_R_PCT 612.0f
#define PL_NOTE_X 432.0f      /* the overlay note on the Frame row */

/* The graph: PL_GRAPH_W / PW_GRAPH px a frame, PL_GRAPH_MS at the top. */
#define PL_GRAPH_X 64.0f
#define PL_GRAPH_W 480.0f
#define PL_GRAPH_Y 350.0f
#define PL_GRAPH_H 66.0f
#define PL_GRAPH_MS 66.7f

/* The Pie view's legend, from the body's left edge: the swatch, the phase name, the numbers right aligned at these offsets. */
#define PL_PIE_LEGEND_X 290.0f
#define PL_PIE_NAME_X 14.0f
#define PL_PIE_R_MS 250.0f
#define PL_PIE_R_PCT 296.0f

/* The KOS view's columns, from the body's left edge: the event name, per frame right aligned, share of wall time right aligned. */
#define PL_KOS_NAME_X 14.0f
#define PL_KOS_R_VAL 360.0f
#define PL_KOS_R_SHARE 470.0f

/* The BSP view: text lines from the body's top, PL_BSP_LINE_H apart, PL_BSP_LINES of them at most. */
#define PL_BSP_LINE_H 16.0f
#define PL_BSP_LINES 22

#define PL_TAB_STEP 74.0f     /* eight tabs between the panel's edges: the longest name (Collision) is about 57 px at the small font */
#define PL_TAB_W 70.0f

/* The Collision page (src/coll_prof.h, level.c perf_draw_collision): text rows from the body's top, PL_CP_ROW_H apart. Row 0 the window line, 1 the instrumentation cost, 2 the
 * table heads, 3.. the two tables side by side (who asked, left; what ran, right), then the biggest (who + what) cells and the top entities. Columns are right edges from the body's left. */
#define PL_CP_ROW_H 13.0f
#define PL_CP_WHO_ROWS 12
#define PL_CP_CELL_ROWS 6
#define PL_CP_ENT_ROWS 5
#define PL_CP_ROW_HEAD 2
#define PL_CP_ROW_WHO 3
#define PL_CP_ROW_CELL_HEAD (PL_CP_ROW_WHO + PL_CP_WHO_ROWS)
#define PL_CP_ROW_CELL (PL_CP_ROW_CELL_HEAD + 1)
#define PL_CP_ROW_ENT_HEAD (PL_CP_ROW_CELL + PL_CP_CELL_ROWS)
#define PL_CP_ROW_ENT (PL_CP_ROW_ENT_HEAD + 1)
#define PL_CP_ROWS (PL_CP_ROW_ENT + PL_CP_ENT_ROWS)
#define PL_CP_L_NAME 4.0f
#define PL_CP_L_AVG 184.0f
#define PL_CP_L_MAX 238.0f
#define PL_CP_L_N 276.0f
#define PL_CP_R_NAME 300.0f
#define PL_CP_R_AVG 484.0f
#define PL_CP_R_MAX 538.0f
#define PL_CP_R_N 580.0f
#define PL_CP_E_AVG 330.0f      /* the cell and entity rows: name from PL_CP_L_NAME, then avg, worst frame, entries a frame */
#define PL_CP_E_MAX 392.0f
#define PL_CP_E_N 462.0f
#define PL_CP_E_TRI 530.0f      /* the Models page's triangles a frame */
/* The Mover page (level.c perf_draw_mover): rows as the Collision page (row 0 window, 1 cost, 2 head), PL_MV_ROWS_N metric rows from PL_MV_ROW0, then a head and PL_MV_TOP_N rows of object
 * types; six right aligned number columns: the average step, probe and player move, then the slowest of each. */
#define PL_MV_ROW_HEAD 2
#define PL_MV_ROW0 3
#define PL_MV_ROWS_N 22
#define PL_MV_TOP_N 3
#define PL_MV_ROW_TOP_HEAD (PL_MV_ROW0 + PL_MV_ROWS_N)
#define PL_MV_ROW_TOP (PL_MV_ROW_TOP_HEAD + 1)
#define PL_MV_ROWS (PL_MV_ROW_TOP + PL_MV_TOP_N)
#define PL_MV_NAME 4.0f
#define PL_MV_R0 208.0f
#define PL_MV_R1 266.0f
#define PL_MV_R2 324.0f
#define PL_MV_R3 402.0f
#define PL_MV_R4 462.0f
#define PL_MV_R5 534.0f
/* The Models page: row 0 window, 1 cost, 2 head, 3.. the top models, then PL_MP_SPLIT_HEAD and the pass split. */
#define PL_MP_TOP_ROWS 5
#define PL_MP_ROW_TOP 3
#define PL_MP_ROW_SPLIT_HEAD (PL_MP_ROW_TOP + PL_MP_TOP_ROWS + 1)
#define PL_MP_ROW_SPLIT (PL_MP_ROW_SPLIT_HEAD + 1)
#define PL_MP_SPLIT_ROWS 4
#define PL_MP_ROWS (PL_MP_ROW_SPLIT + PL_MP_SPLIT_ROWS)

typedef struct { float x, y, w, h; } pl_rect_t;

/* DEBUG INFO SIMPLE (and the Report rows): the stats line draw_stats() puts under the objective, hud_small_text at PL_SIMPLE_X, PL_SIMPLE_Y (gameplay; inside the top letterbox in a cutscene).
 * The FIREFIGHT frame line (pale yellow, level.c) used to sit at y 92, centred, 600 px wide: it printed over the SIMPLE line (hardware report: the text mixed with the yellow). It now ends where
 * the SIMPLE line starts, and starts under the WAVE plate (src/firefight_wavehud.h, y 30..82; the game HUD does not move: one pixel of the plate's last row is shared, text ink starts lower). */
#define PL_SIMPLE_X 18.0f
#define PL_SIMPLE_Y 94.0f
#define PL_FF_LINE_Y (PL_SIMPLE_Y - PL_ROW_H)
#define PL_FF_LINE_MAX_W 600.0f   /* about 75 small characters, centred on 320 */


enum { PL_TITLE, PL_SYS, PL_FPS, PL_WINDOW, PL_HEADS, PL_ROW0, PL_FRAME = PL_ROW0 + PL_PHASES, PL_GRAPH, PL_CAPTION, PL_TAB0, PL_FOOTER = PL_TAB0 + PL_VIEWS, PL_REGIONS };

static inline pl_rect_t pl_region(int id) {
    const float x = 24.0f, w = 588.0f;
    if (id == PL_TITLE) return (pl_rect_t){ x, 9.0f, w, PL_ROW_H };
    if (id == PL_SYS) return (pl_rect_t){ x, 23.0f, w, PL_ROW_H };
    if (id == PL_FPS) return (pl_rect_t){ x, 37.0f, w, PL_ROW_H };
    if (id == PL_WINDOW) return (pl_rect_t){ x, 51.0f, w, PL_ROW_H };
    if (id == PL_HEADS) return (pl_rect_t){ x, 65.0f, w, PL_ROW_H };
    if (id >= PL_ROW0 && id < PL_FRAME) return (pl_rect_t){ x, 80.0f + PL_ROW_H * (float)(id - PL_ROW0), w, PL_ROW_H };
    if (id == PL_FRAME) return (pl_rect_t){ x, 80.0f + PL_ROW_H * (float)PL_PHASES + 2.0f, w, PL_ROW_H };
    if (id == PL_GRAPH) return (pl_rect_t){ 20.0f, PL_GRAPH_Y, PL_GRAPH_X + PL_GRAPH_W - 20.0f, PL_GRAPH_H };
    if (id == PL_CAPTION) return (pl_rect_t){ x, PL_GRAPH_Y + PL_GRAPH_H + 3.0f, w, PL_ROW_H };
    if (id >= PL_TAB0 && id < PL_FOOTER) return (pl_rect_t){ x + PL_TAB_STEP * (float)(id - PL_TAB0), 438.0f, PL_TAB_W, 15.0f };
    if (id == PL_FOOTER) return (pl_rect_t){ x, 456.0f, w, PL_ROW_H };
    return (pl_rect_t){ 0, 0, 0, 0 };
}
/* The area the Pie, Memory, BSP and KOS views use between the system line and the tab strip. */
static inline pl_rect_t pl_body(void) { return (pl_rect_t){ 24.0f, 51.0f, 588.0f, 383.0f }; }

/* The Frame table's phases and the frame_profile.h jobs each sums (exclusive buckets, so the rows add up to the frame without the overlay). Every FP_ job but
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
#define PL_PHASE_BSP 8        /* "World draw (BSP)": the BSP view cuts it in parts (src/bsp_spike.h) */
#define PL_PHASE_VBLANK 16    /* "Vblank wait": the idle out to the FRAME RATE cap, never a slow frame's cause */

#endif
