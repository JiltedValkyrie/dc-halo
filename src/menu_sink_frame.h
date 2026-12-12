#ifndef DCE_MENU_SINK_FRAME_H
#define DCE_MENU_SINK_FRAME_H
#include <stdint.h>
#include "menu_widgets.h"
#include "menu_icons.h"
#include "menu_marks.h"
#include "font.h"

font_id_t menu_page_font(mw_font_t font, int *pct);   /* F-DOSSIER-SAIRA: every width and every draw of a page ask here (both sinks), so a wrap and its text cannot disagree */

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

/* The difficulty icons (menu_icons.h, /cd/difficulty.argb) this sink blits; NULL pixels: none (menu_frame_icon then draws nothing and returns 0). The caller keeps
 * the pixels alive. menu_frame_icon is menu_draw.c's icon hook (menu_draw_set_icon_hook): icon `icon` with its top left at (x, y) when `s` is a frame sink and the
 * icons are loaded, 1 when drawn. */
void menu_frame_set_icons(const menu_icons_t *icons);
int menu_frame_icon(const mw_sink_t *s, unsigned icon, int x, int y);

#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
/* The map marks sheet (menu_marks.h) this sink blits; NULL: none, and menu_frame_mark draws
 * nothing and returns 0. The caller keeps the sheet alive. menu_frame_mark is menu_draw.c's mark
 * hook: mark `mark` with its top left at (x, y) in the colour `argb` when `s` is a frame sink. */
void menu_frame_set_marks(const uint16_t *sheet);
int menu_frame_mark(const mw_sink_t *s, unsigned mark, int x, int y, uint32_t argb);
#endif

/* Level banners (menu_banner.c, F-MENU-BANNERS): the frame sink's mw_sink_t.image records the page's request, scene.c draws the banner over the frame every
 * frame (menu_frame_banner) with the texture menu_banner_header gives. The loader and the freer are the video memory owner's (scene_init registers them): NULL
 * (host tests, a build without banners) = no pictures, every request is refused and the page keeps its text. */
typedef struct {
    int (*load)(int set);   /* 1 when the set is resident after the call (loads it when it is not) */
    void (*free)(void);     /* every banner freed */
    int (*has)(int set, int id);   /* 1 when banner `id` of the resident set exists (a short pack has fewer): no picture otherwise */
} menu_frame_banners_t;
void menu_frame_set_banners(const menu_frame_banners_t *banners);
int menu_frame_banner(int *set, int *id, int *x, int *y, int *w, int *h);   /* 1 when the page this frame shows has a banner (its rectangle in menu pixels) */
void menu_frame_banner_forget(void);   /* the request is dropped (the scene shut down: its pictures are gone) */

#endif
