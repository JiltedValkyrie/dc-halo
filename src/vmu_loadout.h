/* F-VMU-LOADOUT (11-03): the VMU LOADOUT screen, the player's guns and grenades on a 48 x 32 LCD. Portable (host tested by tests/vmu_loadout_test.c); vmu.c
 * writes the picture, level.c fills the struct. ADDITION, Dreamcast-side: OpenCE has no VMU screens.
 *
 * Layout: docs/archive/ui/VMU_LOADOUT.md (Gouache final, 11-03). Content x 1..46, y 1..30 (one dot of padding). Each line is a LEFT part at x 1 and a RIGHT part
 * whose last glyph column is x 46 (n glyphs start at x 48 - 4n). Line 1 (y 2): the held weapon, inside an inverse bar x 1..46, y 1..7 (glyphs cut out). Line 2
 * (y 10): the other carried weapon, plain. Line 3 blank. Line 4 (y 25): FG-n at x 2, PG-n at x 31; the cell of the type the grenade button throws (FG x 1..17,
 * PG x 30..46, y 24..30) is inverse while it has grenades. No player: LOADOUT centred at y 14. Codes: Scholar (MENU_WORDING.md section 10), by WPN_* kind. */
#ifndef DCE_VMU_LOADOUT_H
#define DCE_VMU_LOADOUT_H

#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "vmu_font.h"
#include "weapon.h"   /* WPN_* */

/* kind[0] is the held weapon, kind[1] the other carried one; -1 = a blank line (nothing held, a vehicle seat without its gun, a scripted camera). count = rounds
 * left (magazine + reserve) zero-padded to `width` digits (the weapon's maximum), or the battery % when width is 0. valid 0 = no player. No padding bytes:
 * the LCD compares it whole (memcmp). */
typedef struct {
    int16_t count[2];
    int8_t kind[2];        /* WPN_*, -1 none */
    uint8_t width[2];      /* digits; 0: count is a battery % */
    uint8_t frag, plasma, grenade_type, valid;   /* grenade_type bit 0: the plasma cell is the active one; bit 1 (#473): the frag cell reads SK-n, the next frag is a skull grenade */
} vmu_loadout_t;
#define VMU_LOADOUT_MS 250   /* level.c samples it this often; an LCD is written only when it changed (4 writes a second at most) */
#define VMU_LCD_W 48
#define VMU_LCD_H 32
#define VMU_LCD_BYTES (VMU_LCD_W * VMU_LCD_H / 8)

static const char *const vmu_loadout_code[WPN_CE_TYPES] = { "PISTL", "AR", "PP", "PR", "SNIPR", "SHOTG", "SPNKR", "NEEDL" };

static inline void vmu_lcd_pixel(uint8_t *bmp, int px, int py, int ink) {   /* byte 0 = top-left, MSB = the left pixel (vmu_draw_lcd_rotated) */
    if (px < 0 || px >= VMU_LCD_W || py < 0 || py >= VMU_LCD_H) return;
    uint8_t *b = &bmp[py * (VMU_LCD_W / 8) + (px >> 3)];
    if (ink) *b |= (uint8_t)(0x80 >> (px & 7)); else *b &= (uint8_t)~(0x80 >> (px & 7));
}
static inline void vmu_lcd_text(uint8_t *bmp, int x, int y, const char *s, int ink) {   /* 3x5 glyphs, 4 px a character; ink 0 cuts them out of a filled bar */
    for (; *s && x + 3 <= VMU_LCD_W; s++, x += 4) {
        const uint8_t *g = vmu_font_glyph(*s);
        if (!g) continue;
        for (int row = 0; row < 5; row++)
            for (int col = 0; col < 3; col++)
                if (g[row] & (4 >> col)) vmu_lcd_pixel(bmp, x + col, y + row, ink);
    }
}
static inline void vmu_lcd_fill(uint8_t *bmp, int x0, int y0, int x1, int y1) {   /* inclusive */
    for (int y = y0; y <= y1; y++)
        for (int x = x0; x <= x1; x++) vmu_lcd_pixel(bmp, x, y, 1);
}

/* Draws onto a cleared bitmap of VMU_LCD_BYTES. */
static inline void vmu_loadout_render(const vmu_loadout_t *l, uint8_t *bmp) {
    static const int line_y[2] = { 2, 10 };
    char right[12];
    if (!l->valid) { vmu_lcd_text(bmp, (VMU_LCD_W - (7 * 4 - 1)) / 2, 14, "LOADOUT", 1); return; }
    for (int k = 0; k < 2; k++) {
        if (l->kind[k] < 0 || l->kind[k] >= WPN_CE_TYPES) continue;   /* a blank line */
        const int ink = k != 0;   /* the held line: glyphs cut out of the bar */
        if (k == 0) vmu_lcd_fill(bmp, 1, 1, 46, 7);
        vmu_lcd_text(bmp, 1, line_y[k], vmu_loadout_code[(int)l->kind[k]], ink);
        const int n = l->count[k] < 0 ? 0 : l->count[k] > 9999 ? 9999 : l->count[k];   /* level.c fills 0..9999, width 1..4 */
        if (l->width[k]) snprintf(right, sizeof(right), "%0*d", l->width[k] > 4 ? 4 : (int)l->width[k], n);
        else snprintf(right, sizeof(right), "%d%%", n > 100 ? 100 : n);
        vmu_lcd_text(bmp, VMU_LCD_W - 4 * (int)strlen(right), line_y[k], right, ink);
    }
    char fg[8], pg[8];
    snprintf(fg, sizeof(fg), (l->grenade_type & 2u) ? "SK-%u" : "FG-%u", (unsigned)(l->frag > 9 ? 9 : l->frag));
    snprintf(pg, sizeof(pg), "PG-%u", (unsigned)(l->plasma > 9 ? 9 : l->plasma));
    const int plasma_active = l->grenade_type & 1u, fg_on = !plasma_active && l->frag, pg_on = plasma_active && l->plasma;   /* the cell the grenade button throws, while it has some */
    if (fg_on) vmu_lcd_fill(bmp, 1, 24, 17, 30);
    if (pg_on) vmu_lcd_fill(bmp, 30, 24, 46, 30);
    vmu_lcd_text(bmp, 2, 25, fg, !fg_on);
    vmu_lcd_text(bmp, 31, 25, pg, !pg_on);
}

#endif
