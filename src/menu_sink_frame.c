#include "menu_sink_frame.h"
#include "font.h"

static const font_id_t font_of[3] = { FONT_INTERSTATE, FONT_LARGE, FONT_SMALL };

uint16_t menu_argb4444(uint32_t argb) {
    return (uint16_t)(((argb >> 28) << 12) | (((argb >> 20) & 15) << 8) | (((argb >> 12) & 15) << 4) | ((argb >> 4) & 15));
}

int menu_font_ascent(mw_font_t font) { return font_ascent(font_of[font]); }

/* Source over the frame pixel; an empty pixel (the 3D scene shows through) keeps the colour and takes the alpha. */
static void frame_rect(void *user, int x, int y, int w, int h, uint32_t argb) {
    menu_frame_t *f = user;
    unsigned a = argb >> 24;
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > f->w) w = f->w - x;
    if (y + h > f->h) h = f->h - y;
    if (w <= 0 || h <= 0 || !a) return;
    unsigned sr = (argb >> 16) & 255, sg = (argb >> 8) & 255, sb = argb & 255;
    for (int row = y; row < y + h; row++) {
        uint16_t *d = f->pixels + row * f->w + x;
        for (int col = 0; col < w; col++, d++) {
            unsigned da = *d >> 12;
            if (a == 255 || !da) { *d = menu_argb4444((a >> 4 << 28) | (argb & 0xffffff)); continue; }
            unsigned dr = ((*d >> 8) & 15) * 17, dg = ((*d >> 4) & 15) * 17, db = (*d & 15) * 17;
            unsigned r = (dr * (255 - a) + sr * a + 127) / 255, g = (dg * (255 - a) + sg * a + 127) / 255, b = (db * (255 - a) + sb * a + 127) / 255;
            *d = (uint16_t)(15 << 12 | (r >> 4) << 8 | (g >> 4) << 4 | (b >> 4));
        }
    }
}

static void frame_text(void *user, mw_font_t font, int x, int baseline, const char *s, uint32_t argb, int scale_pct) {
    menu_frame_t *f = user;
    font_id_t id = font_of[font];
    int top = baseline - font_ascent(id) * scale_pct / 100;
    if (scale_pct == 100) font_draw(id, FONT_ARGB4444, f->pixels, f->w, f->w, f->h, x, top, menu_argb4444(argb | 0xff000000u), s);
    else font_draw_scaled(id, FONT_ARGB4444, f->pixels, f->w, f->w, f->h, x, top, menu_argb4444(argb | 0xff000000u), s, scale_pct);
}

static int frame_width(void *user, mw_font_t font, const char *s, int scale_pct) {
    (void)user;
    return font_width_scaled(font_of[font], s, scale_pct);
}

void menu_frame_sink(mw_sink_t *sink, menu_frame_t *frame) {
    sink->user = frame;
    sink->rect = frame_rect;
    sink->text = frame_text;
    sink->width = frame_width;
}
