#include "menu_sink_frame.h"
#include "font.h"
#include "div255.h"
#include <sh4zam/shz_sh4zam.h>
#include "dce_mem.h"

static const font_id_t font_of[3] = { FONT_INTERSTATE, FONT_LARGE, FONT_SMALL };

uint16_t menu_argb4444(uint32_t argb) {
    return (uint16_t)(((argb >> 28) << 12) | (((argb >> 20) & 15) << 8) | (((argb >> 12) & 15) << 4) | ((argb >> 4) & 15));
}

int menu_font_ascent(mw_font_t font) { return font_ascent(font_of[font]); }

font_id_t menu_page_font(mw_font_t font, int *pct) {
    if (!mw_dossier_text()) return font_of[font];
    *pct = mw_dossier_pct(font, *pct);
    return font == MW_FONT_HEADER ? FONT_DOSSIER_TITLE : font == MW_FONT_ITEM ? FONT_DOSSIER_TEXT : FONT_DOSSIER_SMALL;
}

/* n 16 bit pixels set to v: the head up to an 8 byte boundary and the tail a pixel at a time, the body through SH4ZAM's 8 byte fill (shz_memset8: dst 8 aligned, a multiple
 * of 8 bytes) when there are 16 pixels or more. */
static void fill16(uint16_t *d, int n, uint16_t v) {
    while (n > 0 && ((uintptr_t)d & 7)) { *d++ = v; n--; }
    const int body = n & ~3;
    if (body >= 16) {
        shz_memset8(d, (uint64_t)v * 0x0001000100010001ull, (size_t)body * 2);
        d += body; n -= body;
    }
    while (n-- > 0) *d++ = v;
}

/* Source over the frame pixel; an empty pixel (the 3D scene shows through) keeps the colour and takes the alpha. Nothing per pixel but a load, a test and a store
 * or three table lookups: the word an opaque or empty pixel becomes is made once, and the blend of a frame channel (4 bits, 16 values) over this rect's colour
 * is three 16 entry tables made once (the SH4 has no divide instruction: the old division by 255 per channel per pixel was the slow part over the big panels). */
static void frame_rect(void *user, int x, int y, int w, int h, uint32_t argb) {
    menu_frame_t *f = user;
    const unsigned a = argb >> 24;
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > f->w) w = f->w - x;
    if (y + h > f->h) h = f->h - y;
    if (w <= 0 || h <= 0 || !a) return;
    const uint16_t solid = menu_argb4444((a >> 4 << 28) | (argb & 0xffffff));   /* an opaque or empty pixel becomes this */
    if (a == 255) {
        for (int row = y; row < y + h; row++) fill16(f->pixels + row * f->w + x, w, solid);
        return;
    }
    const unsigned sr = (argb >> 16) & 255, sg = (argb >> 8) & 255, sb = argb & 255;
    uint16_t rt[16], gt[16], bt[16];
    for (unsigned v = 0; v < 16; v++) {   /* the frame channel v (0..15, as 8 bit v * 17) under this colour */
        rt[v] = (uint16_t)(div255_round(v * 17 * (255 - a) + sr * a) >> 4 << 8);
        gt[v] = (uint16_t)(div255_round(v * 17 * (255 - a) + sg * a) >> 4 << 4);
        bt[v] = (uint16_t)(div255_round(v * 17 * (255 - a) + sb * a) >> 4);
    }
    for (int row = y; row < y + h; row++) {
        uint16_t *d = f->pixels + row * f->w + x;
        for (int col = 0; col < w; col++) {
            const unsigned p = d[col];
            d[col] = p >> 12 ? (uint16_t)(0xf000 | rt[(p >> 8) & 15] | gt[(p >> 4) & 15] | bt[p & 15]) : solid;
        }
    }
}

/* A horizontal ramp, each column its own colour and alpha (fixed point: one division a rect, none a column). The frame's pixel holds 4 bits of alpha and 4 of each colour: a ramp
 * of alpha 150 -> 0 has 10 levels, so the result is DITHERED by a 4 x 4 ordered pattern on the frame's own coordinates (nib: v / 17, the expected value is the exact 8 bit
 * value), the bands never show. Over a pixel the frame already holds it blends as frame_rect does (the card under the wash), over an empty pixel the colour and the dithered
 * alpha stay (the 3D scene shows through the rest). */
static const uint8_t bayer4[16] = { 0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5 };
static inline unsigned nib(unsigned v) { return (v * 241u) >> 12; }   /* v / 17, exact for v <= 270 */
static void frame_grad(void *user, int x, int y, int w, int h, uint32_t argb_left, uint32_t argb_right) {
    menu_frame_t *f = user;
    const int x0 = x, w0 = w;
    if (w0 <= 0 || h <= 0) return;
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > f->w) w = f->w - x;
    if (y + h > f->h) h = f->h - y;
    if (w <= 0 || h <= 0) return;
    const unsigned step = 65536u / (unsigned)w0;
    const int la = (int)(argb_left >> 24), lr = (int)((argb_left >> 16) & 255), lg = (int)((argb_left >> 8) & 255), lb = (int)(argb_left & 255);
    const int da = (int)(argb_right >> 24) - la, dr = (int)((argb_right >> 16) & 255) - lr, dg = (int)((argb_right >> 8) & 255) - lg, db = (int)(argb_right & 255) - lb;
    for (int col = 0; col < w; col++) {
        const int pos = (int)(step * (unsigned)(x + col - x0) + step / 2u);   /* the column's centre, 0..65535 */
        const unsigned a = (unsigned)(la + (da * pos >> 16)), sr = (unsigned)(lr + (dr * pos >> 16)), sg = (unsigned)(lg + (dg * pos >> 16)), sb = (unsigned)(lb + (db * pos >> 16));
        if (!a) continue;
        for (int row = y; row < y + h; row++) {
            const unsigned t = bayer4[(row & 3) * 4 + ((x + col) & 3)];
            uint16_t *d = f->pixels + row * f->w + x + col;
            const unsigned p = *d;
            if (p >> 12) {
                const unsigned r8 = (p >> 8 & 15) * 17, g8 = (p >> 4 & 15) * 17, b8 = (p & 15) * 17;
                const unsigned r = nib(div255_round(r8 * (255 - a) + sr * a) + t), g = nib(div255_round(g8 * (255 - a) + sg * a) + t), b = nib(div255_round(b8 * (255 - a) + sb * a) + t);
                *d = (uint16_t)(0xf000 | (r > 15 ? 15 : r) << 8 | (g > 15 ? 15 : g) << 4 | (b > 15 ? 15 : b));
            } else {
                const unsigned n = nib(a + t);
                if (n) *d = (uint16_t)((n > 15 ? 15 : n) << 12 | nib(sr + t) << 8 | nib(sg + t) << 4 | nib(sb + t));
            }
        }
    }
}

static void frame_text(void *user, mw_font_t font, int x, int baseline, const char *s, uint32_t argb, int scale_pct) {
    menu_frame_t *f = user;
    font_id_t id = menu_page_font(font, &scale_pct);
    int top = baseline - font_ascent(id) * scale_pct / 100;
    if (scale_pct == 100) font_draw(id, FONT_ARGB4444, f->pixels, f->w, f->w, f->h, x, top, menu_argb4444(argb), s);
    else font_draw_scaled(id, FONT_ARGB4444, f->pixels, f->w, f->w, f->h, x, top, menu_argb4444(argb), s, scale_pct);
}

static int frame_width(void *user, mw_font_t font, const char *s, int scale_pct) {
    (void)user;
    font_id_t id = menu_page_font(font, &scale_pct);
    return font_width_scaled(id, s, scale_pct);
}

static void frame_glow(void *user, int x, int y, int w, int h) {
    menu_frame_t *f = user;
    f->glow_on = 1; f->glow_x = x; f->glow_y = y; f->glow_w = w; f->glow_h = h;
    /* The glow is drawn UNDER the frame, so the scrim already in the frame would dim it: the frame is cleared in the bar's rectangle (the scene draws the scrim colour and the
     * glow there instead, scene.c) and the row's text goes on the bare pixels. */
    for (int row = y < 0 ? 0 : y; row < y + h && row < f->h; row++)
        for (int col = x < 0 ? 0 : x; col < x + w && col < f->w; col++) f->pixels[row * f->w + col] = 0;
}

static menu_icons_t icons;   /* the difficulty icons, NULL until main.c loads /cd/difficulty.argb */

void menu_frame_set_icons(const menu_icons_t *set) { icons.pixels = set ? set->pixels : NULL; }

/* MENU_ICON_W x MENU_ICON_H texels, each blended over the frame (menu_icon_blend), clipped to the frame: about 1100 texels when the page is redrawn */
int menu_frame_icon(const mw_sink_t *s, unsigned icon, int x, int y) {
    if (!s || s->rect != frame_rect || !icons.pixels || icon >= MENU_ICONS) return 0;
    menu_frame_t *f = s->user;
    const uint16_t *src = icons.pixels + (size_t)icon * MENU_ICON_W * MENU_ICON_H;
    for (int row = 0; row < MENU_ICON_H; row++) {
        const int fy = y + row;
        if (fy < 0 || fy >= f->h) continue;
        uint16_t *d = f->pixels + fy * f->w;
        for (int col = 0; col < MENU_ICON_W; col++) {
            const int fx = x + col;
            if (fx >= 0 && fx < f->w) d[fx] = menu_icon_blend(d[fx], src[row * MENU_ICON_W + col]);
        }
    }
    return 1;
}

#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
static const uint16_t *marks;   /* the map marks' sheet; NULL until main.c loads it */

void menu_frame_set_marks(const uint16_t *sheet) {
    marks = sheet;
}

/* One glyph of the sheet (r) with its top left at (x, y): each texel in `argb`, blended over
 * the frame and clipped to it. */
static void mark_glyph(menu_frame_t *f, map_mark_rect_t r, int x, int y, uint32_t argb) {
    for (int row = 0; row < r.h; row++) {
        const int fy = y + row;
        if (fy < 0 || fy >= f->h)
            continue;
        uint16_t *d = f->pixels + fy * f->w;
        const uint16_t *src = marks + (r.y + row) * MAP_MARKS_W + r.x;
        for (int col = 0; col < r.w; col++) {
            const int fx = x + col;
            if (fx < 0 || fx >= f->w || !(src[col] >> 12))
                continue;
            d[fx] = menu_icon_blend(d[fx], map_mark_texel(src[col], argb));
        }
    }
}

/* At most 25 x 12 texels, only when the page is redrawn. */
int menu_frame_mark(const mw_sink_t *s, unsigned mark, int x, int y, uint32_t argb) {
    static const map_mark_rect_t two = MAP_MARK_RECT_TWO;
    static const map_mark_rect_t plus = MAP_MARK_RECT_PLUS;
    static const map_mark_rect_t ring = MAP_MARK_RECT_RING;
    if (!s || s->rect != frame_rect || !marks || !map_mark_w(mark))
        return 0;
    menu_frame_t *f = s->user;
    if (mark == MAP_MARK_CE) {
        mark_glyph(f, ring, x, y, argb);
        return 1;
    }
    mark_glyph(f, two, x, y, argb);
    if (mark == MAP_MARK_H2_PACK)
        mark_glyph(f, plus, x + two.w + MAP_MARK_PLUS_GAP, y, argb);
    return 1;
}
#endif

/* Level banners: the page's request (set, id, rectangle) for the scene to draw, and whether it is on. Set by frame_image during a frame draw (the page draws only
 * when what it shows changed, menu_cache.c), so the request holds between draws exactly as the frame does. */
static struct { int on, set, id, x, y, w, h; } banner_req;
static const menu_frame_banners_t *banners;

void menu_frame_set_banners(const menu_frame_banners_t *set) { banners = set; }

static int asked, refused = -1;   /* see frame_image */
void menu_frame_banner_forget(void) { banner_req.on = 0; refused = -1; }

int menu_frame_banner(int *set, int *id, int *x, int *y, int *w, int *h) {
    if (!banner_req.on) return 0;
    *set = banner_req.set; *id = banner_req.id; *x = banner_req.x; *y = banner_req.y; *w = banner_req.w; *h = banner_req.h;
    return 1;
}

/* asked: this page asked for a picture (BEGIN clears it). refused: the set the loader refused (no pack, no VRAM above the reserve) on this page: not asked
 * again on every redraw (LEFT / RIGHT on LEVEL would reopen the pak each time); cleared when the page leaves (END with no request frees) or the scene shuts down. */
static int frame_image(void *user, int set, int id, int x, int y, int w, int h) {
    (void)user;
    if (set == MW_IMAGE_BEGIN) { banner_req.on = 0; asked = 0; return 0; }
    if (set == MW_IMAGE_END) {   /* the page asked for no banner: they go (leaving the campaign list frees the video memory) */
        if (!asked) { if (banners && banners->free) banners->free(); refused = -1; }
        return 0;
    }
    asked = 1;
    if (!banners || !banners->load || !banners->has || id < 0) { banner_req.on = 0; return 0; }
    if (set != refused) {
        if (!banners->load(set)) refused = set;
        else refused = -1;
    }
    if (set == refused || !banners->has(set, id)) { banner_req.on = 0; return 0; }
    banner_req.on = 1; banner_req.set = set; banner_req.id = id; banner_req.x = x; banner_req.y = y; banner_req.w = w; banner_req.h = h;
    return 1;
}

void menu_frame_sink(mw_sink_t *sink, menu_frame_t *frame) {
    sink->user = frame;
    sink->rect = frame_rect;
    sink->text = frame_text;
    sink->width = frame_width;
    sink->glow = frame_glow;
    sink->image = frame_image;
    sink->layer = NULL;   /* the frame is drawn in order: a pop-up drawn last is on top */
    sink->grad = frame_grad;
}
