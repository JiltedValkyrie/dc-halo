#include "menu_sink_hud.h"
#include "font.h"
#include "hud.h"

static void hud_rect(void *user, int x, int y, int w, int h, uint32_t argb) {
    ((menu_hud_t *)user)->rect((float)x, (float)y, (float)w, (float)h, argb);
}

static void hud_line(void *user, mw_font_t font, int x, int baseline, const char *s, uint32_t argb, int pct) {
    (void)user;
    if (font == MW_FONT_SMALL) { hud_small_text((float)x, (float)(baseline - 14), s, argb); return; }   /* hud.c CELL_BASE 14 */
    hud_text((float)x, (float)baseline - 14.0f * (float)pct / 100.0f, s, (float)pct / 150.0f, 100, argb);
}

static int hud_width(void *user, mw_font_t font, const char *s, int pct) {
    (void)user;
    return font == MW_FONT_SMALL ? font_width_scaled(FONT_SMALL, s, 100) : (int)(hud_text_width(s, (float)pct / 150.0f) + 0.5f);
}

void menu_hud_sink(mw_sink_t *sink, menu_hud_t *state, menu_hud_rect_fn rect) {
    state->rect = rect;
    sink->user = state;
    sink->rect = hud_rect;
    sink->text = hud_line;
    sink->width = hud_width;
}
