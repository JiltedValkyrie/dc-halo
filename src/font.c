#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "font.h"
#include "div255.h"
#include "discio_route.h"   /* last: this file's fopen / fread read the disc through discio (docs/archive/campaign/DISC_LOAD_PLAN.md D1) */

#define HEAD 16u
#define MAP_BYTES 512u
#define GLYPH_BYTES 10u
#define NONE 0xFFFFu

typedef struct {
    uint16_t ascent, descent, line, count, atlas_w, atlas_h, space;
    const uint8_t *map, *glyphs, *atlas;   /* little-endian blob data (SH4 is little-endian too) */
    uint16_t packed;   /* the atlas is 4 bits a pixel (tools/assets/convert_fonts.py): font_levels */
} font_t;

static font_t fonts[FONT_COUNT];
static uint8_t *owned;
static int ready;

static uint16_t rd16(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }
static uint32_t rd32(const uint8_t *p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24); }

static const uint8_t font_levels[16] = { 0, 104, 124, 140, 154, 167, 178, 189, 199, 208, 217, 225, 233, 240, 248, 255 };   /* convert_fonts.py ATLAS_LEVELS */
static unsigned atlas_read(const font_t *f, unsigned x, unsigned y) {
    if (!f->packed) return f->atlas[y * f->atlas_w + x];
    const uint8_t b = f->atlas[y * ((f->atlas_w + 1u) / 2u) + x / 2u];
    return font_levels[x & 1u ? b >> 4 : b & 15u];
}

static int parse_font(font_t *f, const uint8_t *b, size_t size) {
    if (size < HEAD + MAP_BYTES) return -1;
    font_t t = {rd16(b), rd16(b + 2), rd16(b + 4), rd16(b + 6), rd16(b + 8), rd16(b + 10), rd16(b + 12), 0, 0, 0, 0};
    size_t glyph_end = HEAD + MAP_BYTES + (size_t)t.count * GLYPH_BYTES;
    t.packed = rd16(b + 14);
    size_t atlas_bytes = (size_t)(t.packed ? (t.atlas_w + 1) / 2 : t.atlas_w) * t.atlas_h;
    if (glyph_end > size || atlas_bytes > size - glyph_end || !t.atlas_w) return -1;
    t.map = b + HEAD;
    t.glyphs = b + HEAD + MAP_BYTES;
    t.atlas = b + glyph_end;
    for (unsigned c = 0; c < 256; c++) {
        unsigned g = rd16(t.map + c * 2);
        if (g == NONE) continue;
        if (g >= t.count) return -1;
        const uint8_t *p = t.glyphs + g * GLYPH_BYTES;
        if ((unsigned)rd16(p) + p[4] > t.atlas_w || (unsigned)rd16(p + 2) + p[5] > t.atlas_h) return -1;
    }
    *f = t;
    return 0;
}

int font_parse(const uint8_t *pak, size_t size) {
    if (!pak || size < 8 || memcmp(pak, "DCFT", 4) || rd32(pak + 4) != FONT_COUNT) return -1;
    if (size < 8 + (size_t)FONT_COUNT * 12) return -1;
    font_t next[FONT_COUNT];
    for (unsigned i = 0; i < FONT_COUNT; i++) {
        const uint8_t *e = pak + 8 + i * 12;
        uint32_t id = rd32(e), off = rd32(e + 4), len = rd32(e + 8);
        if (id != i || off > size || len > size - off || parse_font(&next[i], pak + off, len)) return -1;
    }
    memcpy(fonts, next, sizeof(fonts));
    ready = 1;
    return 0;
}

int font_load(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return -1;
    uint8_t *data = NULL;
    long size = -1;
    if (!fseek(f, 0, SEEK_END)) size = ftell(f);
    if (size > 8 && size < (4 << 20) && !fseek(f, 0, SEEK_SET) && (data = malloc((size_t)size)) &&
        fread(data, 1, (size_t)size, f) == (size_t)size && !font_parse(data, (size_t)size)) {
        fclose(f);
        free(owned);
        owned = data;
        return 0;
    }
    fclose(f);
    free(data);
    return -1;
}

int font_ready(void) { return ready; }

void font_shutdown(void) {
    ready = 0;
    memset(fonts, 0, sizeof(fonts));
    free(owned);
    owned = NULL;
}

int font_ascent(font_id_t id) { return ready && id < FONT_COUNT ? fonts[id].ascent : 0; }
int font_line_height(font_id_t id) { return ready && id < FONT_COUNT ? fonts[id].line : 0; }

const font_glyph_t *font_glyph(font_id_t id, unsigned char c, const uint8_t **atlas, int *atlas_w) {
    static font_glyph_t g;
    if (!ready || id >= FONT_COUNT) return NULL;
    const font_t *f = &fonts[id];
    unsigned i = rd16(f->map + c * 2);
    if (i == NONE) i = rd16(f->map + '?' * 2);
    if (i == NONE) return NULL;
    const uint8_t *p = f->glyphs + i * GLYPH_BYTES;
    g.x = rd16(p); g.y = rd16(p + 2); g.w = p[4]; g.h = p[5];
    g.origin_x = (int8_t)p[6]; g.origin_y = (int8_t)p[7]; g.advance = p[8]; g.pad = 0;
    if (atlas) *atlas = f->atlas;
    if (atlas_w) *atlas_w = f->atlas_w;
    return &g;
}

int font_width(font_id_t id, const char *text) {
    int best = 0, run = 0;
    for (; text && *text; text++) {
        if (*text == '\n') { run = 0; continue; }
        const font_glyph_t *g = font_glyph(id, (unsigned char)*text, NULL, NULL);
        run += g ? g->advance : 0;
        if (run > best) best = run;
    }
    return best;
}

static uint16_t blend(uint16_t d, uint16_t s, unsigned a) {
    unsigned dr = d >> 11, dg = (d >> 5) & 63, db = d & 31;
    unsigned sr = s >> 11, sg = (s >> 5) & 63, sb = s & 31;
    unsigned r = div255_round(dr * (255 - a) + sr * a);
    unsigned g = div255_round(dg * (255 - a) + sg * a);
    unsigned b = div255_round(db * (255 - a) + sb * a);
    return (uint16_t)((r << 11) | (g << 5) | b);
}

static uint16_t blend4444(uint16_t d, uint16_t s, unsigned a) {
    unsigned da = d >> 12, sa = s >> 12;
    unsigned a4 = div255_round(a * sa);     /* coverage scaled by the source alpha */
    if (!da) return (uint16_t)((a4 << 12) | (s & 0x0fff));
    unsigned out = 0;
    for (int shift = 8; shift >= 0; shift -= 4)
        out |= div255_round((d >> shift & 15) * (255 - a) + (s >> shift & 15) * a) << shift;
    return (uint16_t)((((da > a4) ? da : a4) << 12) | out);
}

int font_draw(font_id_t id, font_fmt_t fmt, uint16_t *dst, int stride, int clip_w, int clip_h, int x, int y,
              uint16_t color, const char *text) {
    if (!ready || id >= FONT_COUNT || !dst || !text) return 0;
    const font_t *f = &fonts[id];
    int pen = x, baseline = y + f->ascent;
    for (; *text; text++) {
        if (*text == '\n') { pen = x; baseline += f->line; continue; }
        const uint8_t *atlas;
        int atlas_w;
        const font_glyph_t *g = font_glyph(id, (unsigned char)*text, &atlas, &atlas_w);
        if (!g) continue;
        int gx = pen - g->origin_x, gy = baseline - g->origin_y;
        for (int row = 0; row < g->h; row++) {
            int py = gy + row;
            if (py < 0 || py >= clip_h) continue;
            for (int col = 0; col < g->w; col++) {
                int px = gx + col;
                const unsigned ink = px < 0 || px >= clip_w ? 0 : atlas_read(f, g->x + (unsigned)col, g->y + (unsigned)row);
                if (!ink) continue;
                uint16_t *d = dst + py * stride + px;
                *d = ink == 255 ? color : fmt == FONT_ARGB4444 ? blend4444(*d, color, ink) : blend(*d, color, ink);
            }
        }
        pen += g->advance;
    }
    return pen - x;
}

/* Scaled text (menu headers). Coverage resampling has no SH4ZAM equivalent (it is not vector or matrix math): 16.16 fixed point, bilinear, the
 * glyph's outside counts as empty so its edge fades the way a PVR bilinear quad does. */
int font_width_scaled(font_id_t id, const char *text, int scale_pct) {
    int best = 0, run = 0;
    for (; text && *text; text++) {
        if (*text == '\n') { run = 0; continue; }
        const font_glyph_t *g = font_glyph(id, (unsigned char)*text, NULL, NULL);
        run += g ? g->advance * scale_pct : 0;
        if (run > best) best = run;
    }
    return best / 100;
}

static unsigned coverage_at(const font_t *f, const font_glyph_t *g, int sx, int sy) {
    if (sx < 0 || sy < 0 || sx >= g->w || sy >= g->h) return 0;
    return atlas_read(f, g->x + (unsigned)sx, g->y + (unsigned)sy);
}

int font_draw_scaled(font_id_t id, font_fmt_t fmt, uint16_t *dst, int stride, int clip_w, int clip_h, int x, int y,
                     uint16_t color, const char *text, int scale_pct) {
    if (!ready || id >= FONT_COUNT || !dst || !text || scale_pct < 25 || scale_pct > 400) return 0;
    const font_t *f = &fonts[id];
    const int step = (100 << 16) / scale_pct;            /* source pixels per destination pixel, 16.16 */
    int pen = x * 100, baseline = y + f->ascent * scale_pct / 100;
    for (; *text; text++) {
        if (*text == '\n') { pen = x * 100; baseline += f->line * scale_pct / 100; continue; }
        const uint8_t *atlas;
        int atlas_w;
        const font_glyph_t *g = font_glyph(id, (unsigned char)*text, &atlas, &atlas_w);
        if (!g) continue;
        const int left = (pen - g->origin_x * scale_pct) / 100, top = baseline - g->origin_y * scale_pct / 100;
        const int dw = (g->w * scale_pct + 99) / 100 + 1, dh = (g->h * scale_pct + 99) / 100 + 1;
        for (int row = 0; row < dh; row++) {
            int py = top + row;
            if (py < 0 || py >= clip_h) continue;
            int fy = row * step + (step >> 1) - (1 << 15), y0 = fy >> 16, wy = (fy & 0xffff) >> 8;   /* 0..255 */
            for (int col = 0; col < dw; col++) {
                int px = left + col;
                if (px < 0 || px >= clip_w) continue;
                int fx = col * step + (step >> 1) - (1 << 15), x0 = fx >> 16, wx = (fx & 0xffff) >> 8;
                unsigned top_row = (coverage_at(f, g, x0, y0) * (256 - wx) + coverage_at(f, g, x0 + 1, y0) * wx) >> 8;
                unsigned bot_row = (coverage_at(f, g, x0, y0 + 1) * (256 - wx) + coverage_at(f, g, x0 + 1, y0 + 1) * wx) >> 8;
                unsigned a = (top_row * (256 - wy) + bot_row * wy) >> 8;
                if (!a) continue;
                uint16_t *d = dst + py * stride + px;
                *d = a >= 255 ? color : fmt == FONT_ARGB4444 ? blend4444(*d, color, a) : blend(*d, color, a);
            }
        }
        pen += g->advance * scale_pct;
    }
    return pen / 100 - x;
}
