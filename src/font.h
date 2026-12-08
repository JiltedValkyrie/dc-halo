#ifndef DCE_FONT_H
#define DCE_FONT_H
#include <stddef.h>
#include <stdint.h>

/* Original Halo UI fonts (tools/assets/convert_fonts.py -> fonts.pak). Pen model: glyph drawn at
 * (pen_x - origin_x, baseline - origin_y), pen_x += advance. Latin-1 only. */
typedef enum { FONT_INTERSTATE, FONT_LARGE, FONT_SMALL, FONT_SYSTEM, FONT_COUNT, FONT_DOSSIER_TITLE = FONT_COUNT, FONT_DOSSIER_TEXT, FONT_DOSSIER_SMALL,
               FONT_HUD_RU_LARGE, FONT_HUD_RU_SMALL, FONT_ALL } font_id_t;   /* FONT_HUD_RU_*: hud_fonts_ru.pak (O3: Exo 2 Cyrillic at the HUD sizes), only while hud.c builds its atlas */   /* FONT_DOSSIER_*: dossier_fonts.pak (Saira Semi Condensed Medium 17 / 14 / 11 px: page name, rows, notes), while font_dossier_ready */

typedef struct {
    uint16_t x, y;       /* atlas position */
    uint8_t w, h;
    int8_t origin_x, origin_y;
    uint8_t advance, pad;
} font_glyph_t;

/* #159: a hidden menu chevron keeps its place: these advance as '<' / '>' and draw nothing */
#define FONT_GHOST_LT '\x01'
#define FONT_GHOST_GT '\x02'

int font_parse(const uint8_t *pak, size_t size);   /* pak must stay alive; 0 = ok, -1 = invalid (fonts unchanged) */
int font_load(const char *path);                   /* read whole pack from disc; 0 = ok */
int font_ready(void);                              /* all fonts available */
void font_shutdown(void);
size_t font_pak_size(const char *path);           /* the file's bytes, 0 when it is missing: a pak is sized before it is read (menu_sink_hud.c DOSSIER_PAK_RAM) */
int font_dossier_load(const char *path);           /* F-DOSSIER-SAIRA: 0 = ok; never resident: loaded for the DOSSIER theme, freed before a level */
void font_dossier_free(void);
const uint8_t *font_atlas(font_id_t id, int *w, int *h);   /* the raw atlas of a packed font (its row is (w + 1) / 2 bytes), for a PVR copy */
int font_dossier_ready(void);
int font_has_text(font_id_t id, const char *text);   /* a sparse pak (the Japanese pause's, some of the glyphs): every character of text has its own glyph in it; a whole pak: always 1 */
int font_hud_ru_load(const char *path);            /* O3: hud_fonts_ru.pak into FONT_HUD_RU_*: 0 = ok; hud.c reads it while it builds the RU atlas, then frees it */
void font_hud_ru_free(void);

int font_ascent(font_id_t id);
int font_line_height(font_id_t id);
int font_width(font_id_t id, const char *text);    /* widest line of a '\n' separated string */
extern int font_tabular_digits;   /* 1: every figure takes the widest figure's advance (DOSSIER v2 menu pages, menu_draw.c sets and clears it) */
/* Glyph for a character (unknown -> '?', then NULL). atlas gets the coverage bitmap (a packed font's is 4-bit: coverage_at in font.c). */
const font_glyph_t *font_glyph(font_id_t id, unsigned c, const uint8_t **atlas, int *atlas_w);

typedef enum { FONT_RGB565, FONT_ARGB4444 } font_fmt_t;

/* Alpha-blend text onto a 16-bit surface (ARGB4444 keeps coverage in alpha over empty pixels); (x, y) = top-left of the first line. Clipped to
 * clip_w x clip_h. Returns the pen advance of the last line. */
int font_draw(font_id_t id, font_fmt_t fmt, uint16_t *dst, int stride, int clip_w, int clip_h, int x, int y,
              uint16_t color, const char *text);

/* The same pen model at scale_pct percent (100 = font_draw; 150 = a page header): each glyph is resampled bilinearly from its 8-bit coverage, so a
 * header costs only its own pixels. font_width_scaled is the advance font_draw_scaled walks (a glyph's advance times scale_pct, summed, then / 100). */
int font_draw_scaled(font_id_t id, font_fmt_t fmt, uint16_t *dst, int stride, int clip_w, int clip_h, int x, int y,
                     uint16_t color, const char *text, int scale_pct);
int font_width_scaled(font_id_t id, const char *text, int scale_pct);

#endif
