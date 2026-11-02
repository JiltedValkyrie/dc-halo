#include "menu_sink_hud.h"
#include "font.h"
#include "hud.h"
#include <kos.h>

static void hud_rect(void *user, int x, int y, int w, int h, uint32_t argb) {
    ((menu_hud_t *)user)->rect((float)x, (float)y, (float)w, (float)h, argb);
}

/* the text at a baseline that is not a whole pixel (the credits' scrolling lines: the quads' vertices take the fraction, the atlas is bilinear) */
void menu_hud_text_f(mw_font_t font, int x, float baseline, const char *s, uint32_t argb, int pct) {
    if (font == MW_FONT_SMALL) {   /* hud.c CELL_BASE 14 */
        if (pct == 100) hud_small_text((float)x, baseline - 14.0f, s, argb);
        else hud_small_text_scaled((float)x, baseline - 14.0f * (float)pct / 100.0f, s, (float)pct / 100.0f, argb);
        return;
    }
    hud_text((float)x, baseline - 14.0f * (float)pct / 100.0f, s, (float)pct / 150.0f, 100, argb);
}

static void hud_line(void *user, mw_font_t font, int x, int baseline, const char *s, uint32_t argb, int pct) {
    (void)user;
    menu_hud_text_f(font, x, (float)baseline, s, argb, pct);
}

static int hud_width(void *user, mw_font_t font, const char *s, int pct) {
    (void)user;
    return font == MW_FONT_SMALL ? font_width_scaled(FONT_SMALL, s, pct) : (int)(hud_text_width(s, (float)pct / 150.0f) + 0.5f);
}

static void hud_glow(void *user, int x, int y, int w, int h) {   /* the HUD quads are drawn every frame: the pulse is free */
    ((menu_hud_t *)user)->rect((float)x, (float)y, (float)w, (float)h, ((uint32_t)mw_glow_alpha(timer_ms_gettime64()) << 24) | MW_ACCENT_RGB);
}

void menu_hud_sink(mw_sink_t *sink, menu_hud_t *state, menu_hud_rect_fn rect) {
    state->rect = rect;
    sink->user = state;
    sink->rect = hud_rect;
    sink->text = hud_line;
    sink->width = hud_width;
    sink->glow = hud_glow;
}
