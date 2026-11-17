/* F-LANG-JA (#418): draws the lines of a file (each line = font row 0..2, a space, the text bytes) with src/font.c from a dossier pak into a 640-wide RGB565 sheet (raw out).
 * usage: font_shot_test PAK LINES OUT.rgb565 ; the sheet is 640 x (36 * lines). A review shot, not a pass/fail test. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "font.h"

int main(int argc, char **argv) {
    static uint16_t sheet[640 * 36 * 40];
    char buf[512];
    int row = 0;
    if (argc < 4 || font_dossier_load(argv[1])) return 3;
    FILE *f = fopen(argv[2], "rb");
    if (!f) return 4;
    for (size_t i = 0; i < 640u * 36u * 40u; i++) sheet[i] = 0x1082;
    while (row < 40 && fgets(buf, sizeof buf, f)) {
        size_t n = strlen(buf);
        while (n && (buf[n - 1] == '\n' || buf[n - 1] == '\r')) buf[--n] = 0;
        if (n < 3) continue;
        font_draw((font_id_t)(FONT_DOSSIER_TITLE + (buf[0] - '0')), FONT_RGB565, sheet, 640, 640, 36 * 40, 8, row * 36 + 6, 0xFFFF, buf + 2);
        row++;
    }
    fclose(f);
    FILE *o = fopen(argv[3], "wb");
    fwrite(sheet, 2, 640u * 36u * (unsigned)(row ? row : 1), o);
    fclose(o);
    printf("rows %d\n", row);
    return 0;
}
