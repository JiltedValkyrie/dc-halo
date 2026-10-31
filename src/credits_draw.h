#ifndef DCE_CREDITS_DRAW_H
#define DCE_CREDITS_DRAW_H
#include "credits.h"
#include "credits_art.h"
#include "menu_widgets.h"

/* The credits roll over its picture carousel, in the menu style (docs/archive/ui/MENU_LAYOUT.md): the pictures of credits_art.pak cover the whole 640 x 480 screen, each a
 * slow pan or zoom (a window of its texture moving between two windows, eased at both ends), crossfading into the next; a left column (scrim, a CREDITS header,
 * the credits text: names SMALL, headings LARGE) and the help strip with START / B: SKIP. Pure layout through a sink (src/menu_widgets.h plus callbacks for a
 * picture and a gradient), so credits_play.c draws it with PVR polygons and tests/credits_draw_render.c on the host. The text's timeline is credits.c's, unchanged. */
#define CREDITS_ART_SPAN (CREDITS_TEXT_OUT + 2.0f)   /* the pictures run until the art fades out with the text (credits_frame) */
#define CREDITS_ART_FADE 1.75f                       /* a crossfade, seconds: eased (smoothstep), the incoming picture over an opaque outgoing one so the light never dips */
#define CREDITS_COLUMN_X 30
#define CREDITS_COLUMN_W 266                         /* text width of the left column */
#define CREDITS_COLUMN_SOLID 280                     /* scrim: solid to here, then 120 px fading out */
#define CREDITS_BAR_W 300                            /* the accent bar under the header, fading out to its right end */
#define CREDITS_TEXT_TOP 100                         /* text fades out above this baseline and below CREDITS_TEXT_BOTTOM */
#define CREDITS_TEXT_BOTTOM 396

typedef struct {
    int index;               /* the picture */
    float alpha;             /* 0..1 over what is under it (the opaque picture below, or black) */
    float u0, v0, u1, v1;    /* the window of its texture the whole screen shows, 0..1 each: a 4:3 window moving between the picture's two windows */
} credits_view_t;

/* A picture's two windows, x y w h as fractions of its texture in credits_art.h units (credits_art_row_t start / end). */
typedef struct { uint16_t start[4], end[4]; } credits_motion_t;

/* The pictures on the screen at time t: one (alpha 1), or two while the next fades in over the current. `count` pictures share CREDITS_ART_SPAN; picture i
 * moves from the start of its own fade in (the first from 0) until the next picture has fully faded in, so both keep moving through every fade and nothing
 * jumps at the handover. Returns how many views were written (0 for no pictures). */
unsigned credits_art_views(const credits_motion_t *motion, unsigned count, float t, credits_view_t out[2]);

/* The art's own opacity at a roll opacity `background` (credits_frame, a linear ramp): a smoothstep, so the roll fades in from black and out softly. */
float credits_art_alpha(float background);

/* Where a flat quad that spans x0 .. x1 (640 space) goes when the picture is squeezed about the centre by `aspect` (level.c rect and hud_text do the same for the HUD): the squeezed
 * span, with an edge that touches the screen's side kept touching it, and `edge` more (768 x 480: the frame is wider than the 640 the layout uses) so a scrim or a strip still
 * reaches the side. Pure: tests/credits_draw_test.c. */
void credits_squeeze_x(float x0, float x1, float aspect, float edge, float *left, float *right);

typedef struct {
    mw_sink_t base;
    void (*picture)(void *user, const credits_view_t *view);   /* draws a picture over the whole screen at view->alpha */
    void (*gradient)(void *user, int x, int y, int w, int h, uint32_t left, uint32_t right);   /* a fill whose colour runs from left to right */
    void (*text_sub)(void *user, mw_font_t font, int x, float baseline, const char *s, uint32_t argb, int pct);   /* text at a fractional baseline (the scrolling lines), or NULL: rounded */
    void (*art)(void *user, float alpha);   /* OUTPOST story pages only (outpost_intro.h outpost_doc_draw): the page's picture over its backdrop and under its column, at the page's opacity
                                             * (src/outpost_story_art.h); NULL or no picture: the drawn backdrop alone. The credits roll never reads it. */
} credits_sink_t;

/* Draws the art (global opacity `alpha`, credits_frame's background) and the column. `motion` has `count` entries. */
void credits_draw_art(const credits_sink_t *s, const credits_motion_t *motion, unsigned count, float t, float alpha);
void credits_draw_column(const credits_sink_t *sink, float t, float alpha);

#endif
