/* VIDEO FILTER (#155; Halo: DCE DEPARTURE, a DCE addition: OpenCE has no CRT look). Gouache's locked look (v2, 2026-11-08): OFF / CRT (FLATSCREEN): fine scanlines (every
 * second line 20 % darker) and a soft warm haze along the edges / CRT (DAD'S TV): the same and rounded corners (32 px at 640x480). No dot mask, fringing, rolling bar,
 * flicker or vignette. PVR-native, no copy of the frame: one translucent quad of an 8x8 line texture repeated over the screen, four vertex-coloured additive edge
 * strips, and (DAD'S TV) four corner quads of one 32x32 mask, last in the translucent list over the game and the menus. Default OFF: nothing is drawn, no VRAM.
 * The portable half (this header, host tested by tests/crt_filter_test.c): the texel and vertex values. src/crt_filter.c draws it. */
#ifndef DCE_CRT_FILTER_H
#define DCE_CRT_FILTER_H

#include <stdint.h>
#include <sh4zam/shz_sh4zam.h>

#define CRT_LINE_ALPHA4 3u          /* the dark line's alpha, 4 bits: 3/15 = 20 % darker (Gouache: 20-25 %; the mock's 22 %) */
#define CRT_LINE_SIDE 8u            /* the line texture: 8x8 ARGB4444, rows alternate clear / dark, repeated: one dark row every second frame-buffer row */
#define CRT_HAZE_PX 40.0f           /* the edge haze reaches this far in at 480 lines (the mock: 40 px) */
#define CRT_HAZE_ALPHA 31u          /* its strength at the edge: 0.12 of full (the mock), additive */
#define CRT_HAZE_RGB 0xffdb9eu      /* warm: 1.0, 0.86, 0.62 (the mock's tint) */
#define CRT_CORNER_SIDE 32u         /* the corner mask: 32x32 ARGB4444, the radius at 480 lines (Gouache v2: 16 was too shy) */
#define CRT_Z 9000.0f               /* over the HUD (1000), the menus (1100) and the toasts */

/* The line texture's texel at row y (any column): clear, or black at CRT_LINE_ALPHA4. */
static inline uint16_t crt_line_texel(unsigned y) { return (y & 1u) ? (uint16_t)(CRT_LINE_ALPHA4 << 12) : 0u; }

/* The top-left corner mask's texel (x, y): black outside the quarter circle of radius CRT_CORNER_SIDE centred at (side, side), clear inside, one texel of soft edge. */
static inline uint16_t crt_corner_texel(unsigned x, unsigned y) {
    const float dx = (float)CRT_CORNER_SIDE - ((float)x + 0.5f), dy = (float)CRT_CORNER_SIDE - ((float)y + 0.5f);
    const float d2 = shz_vec2_magnitude_sqr(shz_vec2_init(dx, dy)), r = (float)CRT_CORNER_SIDE;
    if (d2 <= (r - 0.5f) * (r - 0.5f)) return 0u;
    if (d2 >= (r + 0.5f) * (r + 0.5f)) return 0xf000u;
    /* the edge texel: alpha by how far past the arc its centre lies, linear across one texel (d ~ r + t, t in -0.5..0.5) */
    const float t = (d2 - r * r) / (2.0f * r) + 0.5f;
    const unsigned a = (unsigned)(t * 15.0f + 0.5f);
    return (uint16_t)((a > 15u ? 15u : a) << 12);
}

#if defined(_arch_dreamcast)
/* The PVR re-initialised (level_pvr_start, menu_pvr_start, main.c): the textures went with it; made again on the next draw. */
void crt_filter_forget(void);
/* The player's FILTER value (menu.h VIDEO_CRT_*): video_apply_options and the front end set it. */
void crt_filter_set(int mode);
int crt_filter_mode(void);
/* Into the open translucent list, last: the whole frame of w x h pixels (h 480 or 240), its top-left at (x0, 0). Nothing at OFF. */
void crt_filter_draw(float x0, float w, float h);
#endif

#endif
