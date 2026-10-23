#ifndef DCE_CREDITS_DRAW_H
#define DCE_CREDITS_DRAW_H
#include "credits.h"
#include "menu_widgets.h"

/* The credits roll over its picture carousel, in the menu style (docs/MENU_LAYOUT.md): the pictures of credits_art.pak full screen with a slow push in and a
 * crossfade, a left column (scrim, a CREDITS header, the credits text: names SMALL, headings LARGE) and the help strip with START / B: SKIP. Pure layout through a
 * sink (src/menu_widgets.h plus one callback for a picture), so credits_play.c draws it with PVR polygons and tests/credits_draw_render.c on the host. The text's
 * timeline is credits.c's, unchanged. */
#define CREDITS_ART_SPAN (CREDITS_TEXT_OUT + 2.0f)   /* the pictures run until the art fades out with the text (credits_frame) */
#define CREDITS_ART_FADE 1.5f                        /* a crossfade, seconds */
#define CREDITS_COLUMN_X 30
#define CREDITS_COLUMN_W 266                         /* text width of the left column */
#define CREDITS_COLUMN_SOLID 280                     /* scrim: solid to here, then 120 px fading out */
#define CREDITS_TEXT_TOP 100                         /* text fades out above this baseline and below CREDITS_TEXT_BOTTOM */
#define CREDITS_TEXT_BOTTOM 396

typedef struct {
    int index;           /* the picture */
    float alpha;         /* 0..1 over what is under it */
    float x, y, w, h;    /* where its quad is, screen pixels (640 x 480 space): the push in and the drift applied */
} credits_view_t;

/* The pictures on the screen at time t: one (alpha 1), or two while the next one fades in over it. `count` pictures share CREDITS_ART_SPAN. Returns how many
 * views were written (0 for no pictures). `zoom0` / `zoom1` are the picture's 8.8 fixed point zooms and `drift_x` / `drift_y` its drift (credits_art.h row). */
typedef struct { uint16_t zoom0, zoom1; int16_t drift_x, drift_y; } credits_motion_t;
unsigned credits_art_views(const credits_motion_t *motion, unsigned count, float t, credits_view_t out[2]);

typedef struct {
    mw_sink_t base;
    void (*picture)(void *user, const credits_view_t *view);   /* draws a picture's quad at view->alpha */
    void (*gradient)(void *user, int x, int y, int w, int h, uint32_t left, uint32_t right);   /* a fill whose colour runs from left to right */
} credits_sink_t;

/* Draws the art (global opacity `alpha`, credits_frame's background) and the column. `motion` has `count` entries. */
void credits_draw_art(const credits_sink_t *s, const credits_motion_t *motion, unsigned count, float t, float alpha);
void credits_draw_column(const credits_sink_t *sink, float t, float alpha);

#endif
