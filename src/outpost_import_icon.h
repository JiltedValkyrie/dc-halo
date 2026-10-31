/* Imported-friend badge. Halo: DCE DEPARTURE, NOT OpenCE; only shared recruits show it.
 * The 10 x 10 silhouette and plus match docs/archive/outpost/OUTPOST_SHARE_CODE.md section 5.
 * Eleven untextured menu rects (border, plate, nine shapes) use no texture or VRAM.
 * Keep independent of gameplay.h and the pickup icon's different grid and colours.
 * tests/test_outpost_share.py checks the rect table against the approved art. */
#ifndef DCE_OUTPOST_IMPORT_ICON_H
#define DCE_OUTPOST_IMPORT_ICON_H

#include <stdint.h>

#include "menu_widgets.h"   /* mw_sink_t */

#define OPI_GRID 10        /* the art is 10 x 10 */
#define OPI_PAD 2          /* dark pad between the border and the art */
#define OPI_BORDER 1
#define OPI_QUADS 11       /* border + plate + the 9 rects of opi_shape */
#define OPI_COLOUR_SILHOUETTE 0xffe8eef4u
#define OPI_COLOUR_MARK 0xff60c8ffu     /* the menu accent blue; the border too */
#define OPI_COLOUR_PLATE 0xff0a1018u    /* the pickup plate's dark, drawn at 82 % */

typedef struct { uint8_t x, y, w, h, c; } opi_rect_t;   /* c 0 silhouette, 1 the plus mark */
#define OPI_SHAPE_N 9
static const opi_rect_t opi_shape[OPI_SHAPE_N] = {
    { 2, 0, 3, 1, 0 },   /* top of the head */
    { 1, 1, 5, 3, 0 },   /* head */
    { 2, 4, 3, 1, 0 },   /* chin */
    { 3, 5, 1, 1, 0 },   /* neck */
    { 1, 6, 5, 1, 0 },   /* shoulders */
    { 0, 7, 7, 3, 0 },   /* chest */
    { 8, 1, 1, 1, 1 },   /* the plus: top */
    { 7, 2, 3, 1, 1 },   /* the plus: bar */
    { 8, 3, 1, 1, 1 },   /* the plus: bottom */
};

static inline int opi_size(int scale) { return OPI_GRID * (scale < 1 ? 1 : scale) + 2 * (OPI_PAD + OPI_BORDER); }   /* 16 at scale 1 */

static inline uint32_t opi_argb(uint32_t argb, float alpha) {   /* the colour's own alpha times alpha (0..1) */
    float a = (float)(argb >> 24) * alpha;
    if (a < 0.0f) a = 0.0f;
    if (a > 255.0f) a = 255.0f;
    return (argb & 0x00ffffffu) | ((uint32_t)(a + 0.5f) << 24);
}

/* the plate's top left at (x, y), the art `scale` pixels per cell (integer, at least 1), alpha 0..1: exactly OPI_QUADS s->rect calls */
static inline void opi_draw(const mw_sink_t *s, int x, int y, int scale, float alpha) {
    if (scale < 1) scale = 1;
    const int size = opi_size(scale);
    const int gx = x + OPI_BORDER + OPI_PAD, gy = y + OPI_BORDER + OPI_PAD;
    /* All shape rects share these colours; fade each colour once per icon. */
    const uint32_t mark = opi_argb(OPI_COLOUR_MARK, alpha);
    const uint32_t silhouette = opi_argb(OPI_COLOUR_SILHOUETTE, alpha);
    const uint32_t plate = opi_argb(OPI_COLOUR_PLATE, alpha * 0.82f);
    s->rect(s->user, x, y, size, size, mark);
    s->rect(s->user, x + OPI_BORDER, y + OPI_BORDER,
            size - 2 * OPI_BORDER, size - 2 * OPI_BORDER, plate);
    for (int i = 0; i < OPI_SHAPE_N; i++) {
        const opi_rect_t *r = &opi_shape[i];
        s->rect(s->user, gx + r->x * scale, gy + r->y * scale,
                r->w * scale, r->h * scale, r->c ? mark : silhouette);
    }
}

#endif
