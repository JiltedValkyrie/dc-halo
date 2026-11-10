/* F-FLASH-TUNE (her order 2026-11-10): the flashlight tuning rows of SETTINGS > DEBUG > RENDER (dev and PARITYTEST images only), so the beam can be
 * compared in the game: BEAM (three ready shapes), CORE (full strength this far off the aim), EDGE (the light ends), REACH, AMBER, POWER. This session only: no HALOCFG byte, every
 * boot starts at the defaults, and the defaults are the release look (flashlight.h: SPOT A, 14 / 30 degrees, 5 wu; FLASHLIGHT_TINT_G / _B, FLASHLIGHT_STRENGTH),
 * so a release image and an untouched dev image draw the same beam. Portable, no dependencies (menu.c, menu_draw.c, level.c and the host tests read it).
 * A row holds a step relative to its default (video_t flash_tune, 0 = the default), so a zeroed video_t is the release look. */
#ifndef DCE_FLASHLIGHT_TUNE_H
#define DCE_FLASHLIGHT_TUNE_H
#include <stdint.h>

enum { FLT_CORE, FLT_EDGE, FLT_REACH, FLT_AMBER, FLT_POWER, FLT_ROWS };
#define FLT_STEPS_MAX 11
typedef struct { uint8_t count, def; int16_t value[FLT_STEPS_MAX]; } flt_row_t;
static const flt_row_t flt_rows[FLT_ROWS] = {
    { 10, 4, { 6, 8, 10, 12, 14, 16, 18, 20, 24, 28 } },            /* CORE, degrees off the aim (default 14; the tag: 20) */
    { 11, 5, { 16, 18, 20, 22, 26, 30, 35, 40, 45, 50, 60 } },      /* EDGE, degrees off the aim (default 30; the tag: 45) */
    { 7, 3, { 2, 3, 4, 5, 6, 7, 8 } },                              /* REACH, world units (default 5; the tag: 6); the row shows metres */
    { 7, 2, { 0, 50, 100, 150, 200, 300, 400 } },                   /* AMBER, % of the release tint (0 = the tag's white) */
    { 7, 3, { 25, 50, 75, 100, 125, 150, 200 } },                   /* POWER, % of FLASHLIGHT_STRENGTH (200 = the 0.85 before 2026-11-10) */
};
#define FLT_METRES_PER_WU 3.048f   /* 1 world unit = 10 feet */

/* The row's position in its table for a stored step (clamped: a stray value reads as the nearest end). */
static inline int flt_index(int row, int step) {
    const int i = (int)flt_rows[row].def + step;
    return i < 0 ? 0 : i >= (int)flt_rows[row].count ? (int)flt_rows[row].count - 1 : i;
}
static inline int flt_value(int row, int step) { return flt_rows[row].value[flt_index(row, step)]; }
/* LEFT (dir -1) or RIGHT (dir 1): 1 when the row moved, 0 at its end. */
static inline int flt_move(int8_t *step, int row, int dir) {
    const int i = flt_index(row, *step) + dir;
    if (i < 0 || i >= (int)flt_rows[row].count) return 0;
    *step = (int8_t)(i - (int)flt_rows[row].def);
    return 1;
}
/* BEAM: the three ready shapes, widest first (CORE, EDGE, REACH values). XBOX is the ligh tag's cone, SPOT A the release look (her pick 2026-11-10), SPOT B tighter. */
enum { FLT_BEAM_XBOX, FLT_BEAM_SPOT_A, FLT_BEAM_SPOT_B, FLT_BEAMS };
static const uint8_t flt_beams[FLT_BEAMS][3] = { { 20, 45, 6 }, { 14, 30, 5 }, { 10, 22, 4 } };
/* The shape the three rows hold, -1 when they match none (the row reads CUSTOM). */
static inline int flt_beam_of(const int8_t step[FLT_ROWS]) {
    for (int b = 0; b < FLT_BEAMS; b++)
        if (flt_value(FLT_CORE, step[FLT_CORE]) == flt_beams[b][0] && flt_value(FLT_EDGE, step[FLT_EDGE]) == flt_beams[b][1] && flt_value(FLT_REACH, step[FLT_REACH]) == flt_beams[b][2]) return b;
    return -1;
}
static inline void flt_beam_set(int8_t step[FLT_ROWS], int beam) {
    for (int r = FLT_CORE; r <= FLT_REACH; r++)
        for (int i = 0; i < (int)flt_rows[r].count; i++)
            if (flt_rows[r].value[i] == flt_beams[beam][r]) step[r] = (int8_t)(i - (int)flt_rows[r].def);
}
/* LEFT (dir -1: wider) or RIGHT (dir 1: tighter); from CUSTOM either way goes to SPOT A. 1 when the rows changed. */
static inline int flt_beam_move(int8_t step[FLT_ROWS], int dir) {
    const int b = flt_beam_of(step), to = b < 0 ? FLT_BEAM_SPOT_A : b + dir;
    if (to < 0 || to >= FLT_BEAMS) return 0;
    flt_beam_set(step, to);
    return 1;
}
#endif
