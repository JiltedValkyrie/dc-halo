#ifndef DCE_MENU_SINK_FRAME_H
#define DCE_MENU_SINK_FRAME_H
#include <stdint.h>
#include "menu_widgets.h"

/* The menu sink for the title menu's CPU frame (an ARGB4444 surface the scene composites): translucent rects blend into what is already
 * there (the backdrop, or nothing when the 3D scene shows through), text is Halo's fonts (font.h) at the widget's scale. The host test
 * renderer draws through this same file, so what the screenshot shows is what the Dreamcast draws. */
typedef struct {
    uint16_t *pixels;
    int w, h;
    int glow_on, glow_x, glow_y, glow_w, glow_h;   /* the glowing bar behind the selected row, recorded by the last page drawn (mw_sink_t.glow): scene.c draws it under the frame */
} menu_frame_t;

void menu_frame_sink(mw_sink_t *sink, menu_frame_t *frame);
uint16_t menu_argb4444(uint32_t argb);
int menu_font_ascent(mw_font_t font);   /* the font's ascent in pixels at 100 % */

#endif
