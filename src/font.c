#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "font.h"
#include "div255.h"
#include "menu_widgets.h"   /* MW_DOSSIER_SAIRA */
#include "dce_mem.h"
#include "discio_route.h"   /* last: this file's fopen / fread read the disc through discio (docs/archive/campaign/DISC_LOAD_PLAN.md D1) */

#define HEAD 16u
#define MAP_BYTES 512u
#define GLYPH_BYTES 10u
#define NONE 0xFFFFu

typedef struct {
    uint16_t ascent, descent, line, count, atlas_w, atlas_h, space;
    const uint8_t *map, *glyphs, *atlas;   /* little-endian blob data (SH4 is little-endian too) */
    uint16_t packed;   /* bit FONT_WIDE (0x100): ja (F-LANG-JA, #418), a text byte >= 0x80 and the next one are one glyph index (see code_at); the low byte as below. The atlas is 4 bits a pixel (tools/assets/convert_fonts.py): 1 font_levels, 2 linear coverage (Saira: its soft edges have no place in Halo's levels) */
    const uint8_t *ids;   /* FONT_SPARSE: count u16 glyph ids, ascending (a glyph 256 + id is the entry at that place; the entries of the map's codes carry 0xFFFF, last) */
} font_t;
#define FONT_WIDE 0x100u
#define FONT_SPARSE 0x200u   /* #522 follow-up: a ja pak with only some of the glyphs (the pause's): the entries are looked up by id (ids), not by place */

static font_t fonts[FONT_ALL];
static uint8_t *owned;
static int ready;

static uint16_t rd16(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }
static uint32_t rd32(const uint8_t *p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24); }

static const uint8_t font_levels[16] = { 0, 104, 124, 140, 154, 167, 178, 189, 199, 208, 217, 225, 233, 240, 248, 255 };   /* convert_fonts.py ATLAS_LEVELS */
static unsigned atlas_read(const font_t *f, unsigned x, unsigned y) {
    const unsigned pk = f->packed & 0xFFu;
    if (!pk) return f->atlas[y * f->atlas_w + x];
    const uint8_t b = f->atlas[y * ((f->atlas_w + 1u) / 2u) + x / 2u];
    const unsigned n = x & 1u ? b >> 4 : b & 15u;
    return pk == 2 ? n * 17u : font_levels[n];
}

static int parse_font(font_t *f, const uint8_t *b, size_t size) {
    if (size < HEAD + MAP_BYTES) return -1;
    font_t t = {rd16(b), rd16(b + 2), rd16(b + 4), rd16(b + 6), rd16(b + 8), rd16(b + 10), rd16(b + 12), 0, 0, 0, 0, NULL};
    size_t glyph_end = HEAD + MAP_BYTES + (size_t)t.count * GLYPH_BYTES;
    t.packed = rd16(b + 14);
    const size_t ids_at = glyph_end;
    if (t.packed & FONT_SPARSE) glyph_end += (size_t)t.count * 2;
    size_t atlas_bytes = (size_t)(t.packed & 0xFFu ? (t.atlas_w + 1) / 2 : t.atlas_w) * t.atlas_h;
    if (glyph_end > size || atlas_bytes > size - glyph_end || !t.atlas_w) return -1;
    t.map = b + HEAD;
    t.glyphs = b + HEAD + MAP_BYTES;
    t.atlas = b + glyph_end;
    if (t.packed & FONT_SPARSE) {
        t.ids = b + ids_at;
        for (unsigned g = 1; g < t.count; g++)
            if (rd16(t.ids + g * 2) < rd16(t.ids + (g - 1) * 2)) return -1;   /* the search needs them in order */
    }
    for (unsigned c = 0; c < 256; c++) {
        unsigned g = rd16(t.map + c * 2);
        if (g == NONE) continue;
        if (g >= t.count) return -1;
        const uint8_t *p = t.glyphs + g * GLYPH_BYTES;
        if ((unsigned)rd16(p) + p[4] > t.atlas_w || (unsigned)rd16(p + 2) + p[5] > t.atlas_h) return -1;
    }
    if (t.packed & FONT_WIDE)
        for (unsigned g = 0; g < t.count; g++) {
            const uint8_t *p = t.glyphs + g * GLYPH_BYTES;
            if ((unsigned)rd16(p) + p[4] > t.atlas_w || (unsigned)rd16(p + 2) + p[5] > t.atlas_h) return -1;
        }
    *f = t;
    return 0;
}

static int parse_pak(const uint8_t *pak, size_t size, font_t *out, unsigned count) {
    if (!pak || size < 8 || memcmp(pak, "DCFT", 4) || rd32(pak + 4) != count) return -1;
    if (size < 8 + (size_t)count * 12) return -1;
    font_t next[FONT_COUNT];
    for (unsigned i = 0; i < count; i++) {
        const uint8_t *e = pak + 8 + i * 12;
        uint32_t id = rd32(e), off = rd32(e + 4), len = rd32(e + 8);
        if (id != i || off > size || len > size - off || parse_font(&next[i], pak + off, len)) return -1;
    }
    dce_memcpy(out, next, count * sizeof(font_t));
    return 0;
}

int font_parse(const uint8_t *pak, size_t size) {
    if (parse_pak(pak, size, fonts, FONT_COUNT)) return -1;
    ready = 1;
    return 0;
}

static uint8_t *read_pak(const char *path, size_t *got) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    uint8_t *data = NULL;
    long size = -1;
    if (!fseek(f, 0, SEEK_END)) size = ftell(f);
    if (size > 8 && size < (4 << 20) && !fseek(f, 0, SEEK_SET) && (data = malloc((size_t)size)) && fread(data, 1, (size_t)size, f) != (size_t)size) {
        free(data);
        data = NULL;
    }
    fclose(f);
    *got = (size_t)size;
    return data;
}

size_t font_pak_size(const char *path) {
    FILE *f = fopen(path, "rb");
    long size = -1;
    if (!f) return 0;
    if (!fseek(f, 0, SEEK_END)) size = ftell(f);
    fclose(f);
    return size > 0 ? (size_t)size : 0;
}

int font_load(const char *path) {
    size_t size;
    uint8_t *data = read_pak(path, &size);
    if (!data) return -1;
    if (font_parse(data, size)) { free(data); return -1; }
    free(owned);
    owned = data;
    return 0;
}

/* dossier_fonts.pak: the DCFT layout of fonts.pak with two rows, bold and medium. The Dreamcast build carries the loader only with MW_DOSSIER_SAIRA on
 * (F-DOSSIER-SAIRA PARKED 11-03: DOSSIER in the Halo fonts); the host build keeps it, so its tests keep the dormant path honest. */
#if MW_DOSSIER_SAIRA || !defined(_arch_dreamcast)
static uint8_t *dossier_owned;
int font_dossier_load(const char *path) {
    size_t size;
    uint8_t *data = read_pak(path, &size);
    if (!data) return -1;
    if (parse_pak(data, size, fonts + FONT_COUNT, FONT_HUD_RU_LARGE - FONT_COUNT)) { free(data); return -1; }
    free(dossier_owned);
    dossier_owned = data;
    return 0;
}

void font_dossier_free(void) {
    free(dossier_owned);
    dossier_owned = NULL;
}

int font_dossier_ready(void) { return dossier_owned != NULL; }
#else
#define dossier_owned ((const uint8_t *)NULL)
int font_dossier_load(const char *path) { (void)path; return -1; }
void font_dossier_free(void) {}
int font_dossier_ready(void) { return 0; }
#endif

/* O3: hud_fonts_ru.pak, two rows (FONT_HUD_RU_LARGE, _SMALL): the Cyrillic of the RU HUD atlas; read for hud_init, freed after it */
static uint8_t *hud_ru_owned;
int font_hud_ru_load(const char *path) {
    size_t size;
    uint8_t *data = read_pak(path, &size);
    if (!data) return -1;
    if (parse_pak(data, size, fonts + FONT_HUD_RU_LARGE, FONT_ALL - FONT_HUD_RU_LARGE)) { free(data); return -1; }
    free(hud_ru_owned);
    hud_ru_owned = data;
    return 0;
}
void font_hud_ru_free(void) {
    free(hud_ru_owned);
    hud_ru_owned = NULL;
}
static int owner_ready(font_id_t id) { return id < FONT_COUNT ? ready : id < FONT_HUD_RU_LARGE ? dossier_owned != NULL : id < FONT_ALL && hud_ru_owned != NULL; }
const uint8_t *font_atlas(font_id_t id, int *w, int *h) {
    if (!owner_ready(id)) return NULL;
    *w = fonts[id].atlas_w; *h = fonts[id].atlas_h;
    return fonts[id].atlas;
}

int font_ready(void) { return ready; }

static int usable(font_id_t id) { return owner_ready(id); }

void font_shutdown(void) {
    ready = 0;
    dce_memset(fonts, 0, sizeof(fonts));
    free(owned);
    owned = NULL;
    font_dossier_free();
    font_hud_ru_free();
}

int font_ascent(font_id_t id) { return usable(id) ? fonts[id].ascent : 0; }
int font_line_height(font_id_t id) { return usable(id) ? fonts[id].line : 0; }

int font_tabular_digits;
static unsigned digit_advance(const font_t *f) {   /* the widest figure's advance (the fonts are proportional) */
    unsigned best = 0;
    for (unsigned c = '0'; c <= '9'; c++) {
        const unsigned i = rd16(f->map + c * 2);
        if (i != NONE && f->glyphs[i * GLYPH_BYTES + 8] > best) best = f->glyphs[i * GLYPH_BYTES + 8];
    }
    return best;
}

/* ja: a byte >= 0x80 with a trail byte >= 0x80 is glyph 256 + ((lead & 0x7F) << 7 | (trail & 0x7F)); tools/lang_strings.py encode_ja. Other fonts: the byte. */
static unsigned code_at(const font_t *f, const char **t) {
    unsigned c = (unsigned char)**t;
    if ((f->packed & FONT_WIDE) && c >= 0x80 && ((unsigned char)(*t)[1] & 0x80u)) {
        c = 256u + (((c & 0x7Fu) << 7) | ((unsigned char)(*t)[1] & 0x7Fu));
        (*t)++;
    }
    return c;
}

/* the entry of a ja glyph id: its place in a whole pak, a search of the ids in a sparse one (a text may hold an id the pak lacks: NONE) */
static unsigned glyph_of_id(const font_t *f, unsigned id) {
    if (!(f->packed & FONT_SPARSE)) return id < f->count ? id : NONE;
    unsigned lo = 0, hi = f->count;
    while (lo < hi) {
        const unsigned mid = (lo + hi) >> 1;
        if (rd16(f->ids + mid * 2) < id) lo = mid + 1; else hi = mid;
    }
    return lo < f->count && rd16(f->ids + lo * 2) == id ? lo : NONE;
}

const font_glyph_t *font_glyph(font_id_t id, unsigned c, const uint8_t **atlas, int *atlas_w) {
    static font_glyph_t g;
    if (!usable(id)) return NULL;
    const font_t *f = &fonts[id];
    const int ghost = c < 256 && (c == (unsigned char)FONT_GHOST_LT || c == (unsigned char)FONT_GHOST_GT);
    if (ghost) c = c == (unsigned char)FONT_GHOST_LT ? '<' : '>';
    unsigned i = c >= 256 ? glyph_of_id(f, c - 256) : rd16(f->map + c * 2);
    if (i == NONE) i = rd16(f->map + '?' * 2);
    if (i == NONE) return NULL;
    const uint8_t *p = f->glyphs + i * GLYPH_BYTES;
    g.x = rd16(p); g.y = rd16(p + 2); g.w = p[4]; g.h = p[5];
    g.origin_x = (int8_t)p[6]; g.origin_y = (int8_t)p[7]; g.advance = p[8]; g.pad = 0;
    if (ghost) g.w = g.h = 0;   /* #159: the chevron's advance, no ink */
    if (font_tabular_digits && c >= '0' && c <= '9') {   /* a figure in the widest figure's cell, centred */
        const int cell = (int)digit_advance(f);
        if (cell > g.advance) g.origin_x = (int8_t)(g.origin_x - (cell - (int)g.advance) / 2);   /* a '?' wider than the figures, or no figures: as it is */
        if (cell > g.advance) g.advance = (uint8_t)cell;
    }
    if (atlas) *atlas = f->atlas;
    if (atlas_w) *atlas_w = f->atlas_w;
    return &g;
}

int font_has_text(font_id_t id, const char *text) {
    if (!usable(id)) return 0;
    const font_t *f = &fonts[id];
    if (!(f->packed & FONT_SPARSE)) return 1;   /* a whole pak: a missing glyph is the '?' as it always was */
    for (; text && *text; text++) {
        if (*text == '\n') continue;
        const unsigned c = code_at(f, &text);
        if ((c >= 256 ? glyph_of_id(f, c - 256) : rd16(f->map + c * 2)) == NONE) return 0;
    }
    return 1;
}

int font_width(font_id_t id, const char *text) {
    const font_t *f = &fonts[id];
    int best = 0, run = 0;
    for (; text && *text; text++) {
        if (*text == '\n') { run = 0; continue; }
        const font_glyph_t *g = font_glyph(id, code_at(f, &text), NULL, NULL);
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
    if (!usable(id) || !dst || !text) return 0;
    const font_t *f = &fonts[id];
    int pen = x, baseline = y + f->ascent;
    for (; *text; text++) {
        if (*text == '\n') { pen = x; baseline += f->line; continue; }
        const uint8_t *atlas;
        int atlas_w;
        const font_glyph_t *g = font_glyph(id, code_at(f, &text), &atlas, &atlas_w);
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
    const font_t *f = &fonts[id];
    int best = 0, run = 0;
    for (; text && *text; text++) {
        if (*text == '\n') { run = 0; continue; }
        const font_glyph_t *g = font_glyph(id, code_at(f, &text), NULL, NULL);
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
    if (!usable(id) || !dst || !text || scale_pct < 25 || scale_pct > 400) return 0;
    const font_t *f = &fonts[id];
    const int step = (100 << 16) / scale_pct;            /* source pixels per destination pixel, 16.16 */
    int pen = x * 100, baseline = y + f->ascent * scale_pct / 100;
    for (; *text; text++) {
        if (*text == '\n') { pen = x * 100; baseline += f->line * scale_pct / 100; continue; }
        const uint8_t *atlas;
        int atlas_w;
        const font_glyph_t *g = font_glyph(id, code_at(f, &text), &atlas, &atlas_w);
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
