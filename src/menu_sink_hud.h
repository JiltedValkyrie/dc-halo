#ifndef DCE_MENU_SINK_HUD_H
#define DCE_MENU_SINK_HUD_H
#include <stdint.h>
#include "menu_widgets.h"

/* The menu sink for pictures made of HUD quads (the in-game pause menu over the world, the credits roll): text is hud_text / hud_small_text (the HUD atlas holds
 * LARGE and SMALL at their own size; a width in percent is hud_text's scale, k = scale * 1.5, and SMALL does not scale: the pages ask for it at 100 % only), rects
 * go through the caller's function (level_menu_rect over the world, a flat PVR quad in the roll). Dreamcast only: hud.c. */
typedef void (*menu_hud_rect_fn)(float x, float y, float w, float h, uint32_t argb);
typedef struct { menu_hud_rect_fn rect; } menu_hud_t;

void menu_hud_sink(mw_sink_t *sink, menu_hud_t *state, menu_hud_rect_fn rect);
/* The same text at a fractional baseline (sub-pixel scrolling). */
void menu_hud_text_f(mw_font_t font, int x, float baseline, const char *s, uint32_t argb, int pct);

#endif
