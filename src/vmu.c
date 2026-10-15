#include <kos.h>
#include <stdio.h>
#include <string.h>
#include <sh4zam/shz_sh4zam.h>
#include "vmu.h"
#include "vmu_icon.h"

static void draw_all(const void *bitmap) {
    maple_device_t *dev;
    for (int i = 0; (dev = maple_enum_type(i, MAPLE_FUNC_LCD)) != NULL; ++i)
        vmu_draw_lcd_rotated(dev, bitmap);   /* byte 0 = top-left; needs 4-byte alignment */
}

void vmu_icon_show(void) {
    draw_all(vmu_icon_halo);
}

void vmu_icon_clear(void) {
    static uint8_t blank[192] __attribute__((aligned(4)));
    draw_all(blank);
}

/* 3x5 font, 5 rows of 3 bits (MSB = left pixel). Only the characters the diagnostic screen needs. */
static const struct { char c; uint8_t r[5]; } font[] = {
    {'0', {7,5,5,5,7}}, {'1', {2,6,2,2,7}}, {'2', {7,1,7,4,7}}, {'3', {7,1,7,1,7}}, {'4', {5,5,7,1,1}},
    {'5', {7,4,7,1,7}}, {'6', {7,4,7,5,7}}, {'7', {7,1,1,1,1}}, {'8', {7,5,7,5,7}}, {'9', {7,5,7,1,7}},
    {'A', {2,5,7,5,5}}, {'C', {7,4,4,4,7}}, {'D', {6,5,5,5,6}}, {'E', {7,4,6,4,7}}, {'H', {5,5,7,5,5}},
    {'I', {7,2,2,2,7}}, {'L', {4,4,4,4,7}}, {'O', {7,5,5,5,7}}, {'R', {6,5,6,5,5}}, {'S', {7,4,7,1,7}},
    {'T', {7,2,2,2,2}}, {'V', {5,5,5,5,2}}, {'X', {5,5,2,5,5}}, {'Y', {5,5,2,2,2}}, {'Z', {7,1,2,4,7}},
    {'M', {5,7,7,5,5}}, {'%', {5,1,2,4,5}}, {'.', {0,0,0,0,2}},
    {'-', {0,0,7,0,0}}, {':', {0,2,0,2,0}}, {'i', {2,0,2,2,2}},
};

static void put_char(uint8_t *bmp, int x, int y, char ch) {
    for (unsigned k = 0; k < sizeof(font) / sizeof(font[0]); k++) {
        if (font[k].c != ch) continue;
        for (int row = 0; row < 5; row++)
            for (int col = 0; col < 3; col++)
                if (font[k].r[row] & (4 >> col)) {
                    int px = x + col, py = y + row;
                    bmp[py * 6 + (px >> 3)] |= 0x80 >> (px & 7);
                }
        return;
    }
}

static void put_text(uint8_t *bmp, int y, const char *s) {
    for (int x = 0; *s && x + 3 <= 48; s++, x += 4)
        put_char(bmp, x, y, *s);
}

void vmu_diag_update(uint32_t tris, uint32_t verts, unsigned ram, unsigned vram,
                     float x, float y, float z, float yaw) {
    static uint8_t bmp[2][192] __attribute__((aligned(4)));
    char line[16];
    float deg = shz_fmodf(SHZ_RAD_TO_DEG(yaw), 360.0f);
    if (deg < 0) deg += 360;
    if (deg >= 359.95f) deg = 0; /* one decimal must not display 360.0 */
    memset(bmp, 0, sizeof(bmp));
    put_text(bmp[0], 1, "HALO: DCE");
    snprintf(line, sizeof(line), "TRIS:%u", (unsigned)tris); put_text(bmp[0], 7, line);
    snprintf(line, sizeof(line), "VERT:%u", (unsigned)verts); put_text(bmp[0], 13, line);
    snprintf(line, sizeof(line), "RAM:%u%%", ram);           put_text(bmp[0], 19, line);
    snprintf(line, sizeof(line), "VRAM:%u%%", vram);         put_text(bmp[0], 25, line);
    snprintf(line, sizeof(line), "X%.1f", (double)x);        put_text(bmp[1], 1, line);
    snprintf(line, sizeof(line), "Y%.1f", (double)y);        put_text(bmp[1], 9, line);
    snprintf(line, sizeof(line), "Z%.1f", (double)z);        put_text(bmp[1], 17, line);
    snprintf(line, sizeof(line), "R%.1f", (double)deg);      put_text(bmp[1], 25, line);
    for (unsigned i = 0; i < 2; i++) {
        maple_device_t *dev = maple_enum_type(i, MAPLE_FUNC_LCD);
        if (dev) vmu_draw_lcd_rotated(dev, bmp[i]);
    }
}
