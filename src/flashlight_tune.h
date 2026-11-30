/* F-FLASH-TUNE (her order 2026-11-10): the flashlight tuning rows of SETTINGS > DEBUG > RENDER (dev and PARITYTEST images only), so the beam can be
 * compared in the game: BEAM (four ready shapes), CORE (full strength this far off the aim), EDGE (the light ends), REACH, AMBER, POWER. This session only: no HALOCFG byte, every
 * boot starts at the defaults, and the defaults are the release look (flashlight.h: SPOT C, 14 / 22 degrees, 6 wu: her "Default C" of 2026-11-11, back on 2026-11-30; the 20 / 31 / 5 of 2026-11-20 (#455) came bundled with the b40 bump, not her own pick); FLASHLIGHT_TINT_G / _B, FLASHLIGHT_STRENGTH),
 * so a release image and an untouched dev image draw the same beam. Portable, no dependencies (menu.c, menu_draw.c, level.c and the host tests read it).
 * A row holds a step relative to its default (video_t flash_tune, 0 = the default), so a zeroed video_t is the release look. */
#ifndef DCE_FLASHLIGHT_TUNE_H
#define DCE_FLASHLIGHT_TUNE_H
#include <stdint.h>

enum { FLT_CORE, FLT_EDGE, FLT_REACH, FLT_AMBER, FLT_POWER,
       FLT_FILL, FLT_SWEEP,   /* F-LIGHT-MODES: the lamps' two rows (level.c lamp_fill_k, lamp_sweep_k), not the flashlight's: they ride in the same table and video_t field */
       FLT_ROWS };
#define FLT_FLASH_ROWS 5   /* FLT_CORE .. FLT_POWER: the flashlight's */
#define FLT_STEPS_MAX 12
typedef struct { uint8_t count, def; int16_t value[FLT_STEPS_MAX]; } flt_row_t;
static const flt_row_t flt_rows[FLT_ROWS] = {
    { 10, 4, { 6, 8, 10, 12, 14, 16, 18, 20, 24, 28 } },            /* CORE, degrees off the aim (default 14, SPOT C of 2026-11-11, back 2026-11-30; the tag: 20) */
    { 12, 3, { 16, 18, 20, 22, 26, 30, 31, 35, 40, 45, 50, 60 } },  /* EDGE, degrees off the aim (default 22, SPOT C of 2026-11-11, back 2026-11-30; the tag: 45) */
    { 7, 4, { 2, 3, 4, 5, 6, 7, 8 } },                              /* REACH, world units (default 6, SPOT C of 2026-11-11, back 2026-11-30; the tag: 6); the row shows metres */
    { 7, 2, { 0, 50, 100, 150, 200, 300, 400 } },                   /* AMBER, % of the release tint (0 = the tag's white) */
    { 7, 3, { 25, 50, 75, 100, 125, 150, 200 } },                   /* POWER, % of FLASHLIGHT_STRENGTH (200 = the 0.85 before 2026-11-10) */
    { 7, 2, { 0, 10, 25, 50, 75, 100, 150 } },                      /* LAMP FILL, %: the lamps' soft light into a character's ambient at LAMPS and ROOM + LAMPS (default 25; ROOM's own fold is 50, unchanged) */
    { 6, 4, { 0, 25, 50, 65, 80, 100 } },                           /* LAMP SWEEP, %: how hard a turning lamp's beam is (default 80; 0 = OpenCE: the lamp does not turn) */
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
/* BEAM: the four ready shapes, widest first (a value a row, the flashlight's FLT_FLASH_ROWS rows in order; the lamps' two rows are no part of a shape: no shape reads or moves them). XBOX is the ligh tag's cone, SPOT A the release look (her pick 2026-11-10), SPOT C
 * a narrow long warm beam (her ask 2026-11-10, a choice only: the default stays SPOT A), SPOT B tighter. FLT_ANY: the shape does not hold that row; choosing
 * the shape puts it back at its default, and the row is not compared (AMBER and POWER may move under XBOX / SPOT A / SPOT B and the row still names it). */
#define FLT_ANY (-1)
enum { FLT_BEAM_XBOX, FLT_BEAM_SPOT_A, FLT_BEAM_SPOT_C, FLT_BEAM_SPOT_B, FLT_BEAMS };
static const int16_t flt_beams[FLT_BEAMS][FLT_FLASH_ROWS] = {
    { 20, 45, 6, FLT_ANY, FLT_ANY }, { 14, 30, 7, 50, 50 }, { 14, 22, 6, FLT_ANY, FLT_ANY },   /* SPOT C is the release look: 14 / 22 degrees, 6 wu (2026-11-11, back on 2026-11-30; 20 / 31 / 5 between, #455) (its AMBER / POWER are the rows' 100 %); SPOT A: the look before, about (AMBER 50 % = 3/4 of its tint) */
    { 10, 22, 4, FLT_ANY, FLT_ANY } };
/* The shape the rows hold, -1 when they match none (the row reads CUSTOM). */
static inline int flt_beam_of(const int8_t step[FLT_ROWS]) {
    for (int b = 0; b < FLT_BEAMS; b++) {
        int r = 0;
        while (r < FLT_FLASH_ROWS && (flt_beams[b][r] == FLT_ANY || flt_value(r, step[r]) == flt_beams[b][r])) r++;
        if (r == FLT_FLASH_ROWS) return b;
    }
    return -1;
}
static inline void flt_beam_set(int8_t step[FLT_ROWS], int beam) {
    for (int r = 0; r < FLT_FLASH_ROWS; r++) {
        if (flt_beams[beam][r] == FLT_ANY) { step[r] = 0; continue; }
        for (int i = 0; i < (int)flt_rows[r].count; i++)
            if (flt_rows[r].value[i] == flt_beams[beam][r]) step[r] = (int8_t)(i - (int)flt_rows[r].def);
    }
}
/* LEFT (dir -1: wider) or RIGHT (dir 1: tighter); from CUSTOM either way goes to SPOT A. 1 when the rows changed. */
static inline int flt_beam_move(int8_t step[FLT_ROWS], int dir) {
    const int b = flt_beam_of(step), to = b < 0 ? FLT_BEAM_SPOT_A : b + dir;
    if (to < 0 || to >= FLT_BEAMS) return 0;
    flt_beam_set(step, to);
    return 1;
}
#endif
