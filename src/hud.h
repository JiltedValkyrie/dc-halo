#ifndef DCE_HUD_H
#define DCE_HUD_H
#include <stdint.h>
int hud_init(void);
void hud_shutdown(void);
#if SERIAL_VERBOSE
uintptr_t hud_font_atlas(int i, uint32_t *bytes);   /* #263 VRAM CHECK: font atlas i (0, 1), 0 none */
#endif
void hud_set_aspect(float squeeze);
float hud_get_aspect(void);   /* the squeeze hud_text applies about the screen centre: flat quads placed next to HUD text (the credits roll) must apply it too, as level.c rect does */
/* Screen scale of the 640x480 HUD coordinates: 1, or 0.5 in the 320x240 video mode (level.c level_pvr_start). hud_scale_x is the X
 * scale: hud_scale, doubled under ANTI-ALIASING 2X (the PVR tiles are twice as wide as the frame buffer, level.c level_pvr_fsaa). */
extern float hud_scale, hud_scale_x;
/* Frame pixels added to every HUD x: 64 in the 768x480 mode (the 640x480 layout centred in the wider frame, level.c video_setup_target), else 0. */
extern float hud_off;
/* The depth added to the HUD's flat rects (level.c rect_hdr, 1000) and letters (text_draw, 2000) while a menu pop-up draws (menu_sink_hud.c hud_layer): the translucent list sorts
 * by depth, so the pop-up's card (3500) covers the page's letters and its own letters (4500) sit on the card; under the VIDEO FILTER (CRT_Z 9000). 0 the rest of the time. */
#define HUD_POP_LIFT 2500.0f
extern float hud_lift;
/* Call inside the translucent PVR list. ASCII, wraps at max_columns. */
void hud_text(float x, float y, const char *text, float scale, unsigned max_columns, uint32_t color);
void hud_small_text(float x, float y, const char *text, uint32_t color);
void hud_small_text_scaled(float x, float y, const char *text, float scale, uint32_t color);   /* the small font at `scale` (the menu's chip rows narrow to fit their card) */
/* Advance of a line of hud_text at `scale`, and the height of a line, in 640x480 pixels (before the widescreen squeeze). */
float hud_text_width(const char *text, float scale);
float hud_small_text_width(const char *text);   /* the small font at scale 1 (hud_small_text): the perf overlay aligns its columns with it */
float hud_text_height(float scale);
/* MSGDIAG (real-hardware report: messages not shown): the glyph atlases are in VRAM (both), and the text calls / glyph quads drawn since boot. */
int hud_text_ready(void);
void hud_text_counts(unsigned *calls, unsigned *chars);
/* F-SUBTITLES (subtitles.c draws its own quads from the large font's atlas, at the font's own size): an ASCII glyph's texel rectangle (u0 v0 u1 v1, as text_draw
 * samples it), its quad (w x h, 640x480 px before the squeeze) placed at the pen + dx and the baseline + dy. 0: not ASCII 33..126, or no atlas. */
typedef struct { float u0, v0, u1, v1, dx, dy, w, h; } hud_glyph_t;
int hud_large_glyph(unsigned c, hud_glyph_t *g);
unsigned hud_large_advance(unsigned c);   /* the pen advance of ASCII 32..126 at the font's size, 0 any other byte */
const void *hud_large_header(void);       /* the atlas's pvr_poly_hdr_t (the bank 29 entries written first, as every text call), NULL without the atlas */
#endif
