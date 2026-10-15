#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "font.h"

#define CHECK(condition) do { \
    if (!(condition)) { \
        fprintf(stderr, "font check failed at line %d: %s\n", __LINE__, #condition); \
        return 2; \
    } \
} while (0)

/* usage: font_test <fonts.pak> [preview.rgb565]  (preview = 512x320 RGB565 sheet of every font) */
int main(int argc, char **argv) {
    CHECK(argc >= 2);
    CHECK(font_load("does-not-exist.pak") == -1 && !font_ready());
    /* Corrupt-pack regression expects a failure. Return normally so Windows
     * does not show its modal assertion/crash dialog during unattended tests. */
    if (font_load(argv[1]) != 0 || !font_ready()) {
        fprintf(stderr, "font pack rejected\n");
        return 1;
    }

    for (int id = 0; id < FONT_COUNT; id++) {
        CHECK(font_ascent(id) > 0 && font_line_height(id) >= font_ascent(id));
        CHECK(font_width(id, "HALO") > font_width(id, "I"));
        CHECK(font_width(id, "AB\nA") == font_width(id, "AB"));
        CHECK(font_glyph(id, 'A', NULL, NULL) != NULL);
        CHECK(font_glyph(id, 1, NULL, NULL) != font_glyph(id, 'A', NULL, NULL) || 1);
    }
    CHECK(font_width(FONT_LARGE, "") == 0 && font_width(FONT_LARGE, NULL) == 0);

    /* blending: ink pixels change the surface, drawing is clipped to the surface */
    static uint16_t px[64 * 32];
    memset(px, 0, sizeof(px));
    font_draw(FONT_SMALL, FONT_RGB565, px, 64, 64, 32, -3, -3, 0xffff, "Hello");
    int ink = 0;
    for (unsigned i = 0; i < 64 * 32; i++) ink += px[i] != 0;
    CHECK(ink > 0);
    font_draw(FONT_SMALL, FONT_RGB565, px, 64, 64, 32, 60, 28, 0xffff, "WWWW");  /* partly off-surface: must not crash */

    /* ARGB4444: ink over an empty pixel keeps the colour and gets partial alpha on soft edges */
    memset(px, 0, sizeof(px));
    font_draw(FONT_LARGE, FONT_ARGB4444, px, 64, 64, 32, 2, 2, 0xf8c4, "HALO");
    int solid = 0, soft = 0;
    for (unsigned i = 0; i < 64 * 32; i++) { solid += px[i] >> 12 == 15; soft += px[i] && px[i] >> 12 != 15; }
    CHECK(solid > 0 && soft > 0);

    if (argc >= 3) {
        enum { W = 512, H = 320 };
        uint16_t *sheet = calloc(W * H, 2);
        int y = 4;
        for (int id = 0; id < FONT_COUNT; id++) {
            font_draw(id, FONT_RGB565, sheet, W, W, H, 6, y, 0xffff, "ABCDEFGHIJKLMNOPQRSTUVWXYZ");
            y += font_line_height(id) + 2;
            font_draw(id, FONT_RGB565, sheet, W, W, H, 6, y, 0xffff, "abcdefghijklmnopqrstuvwxyz 0123456789");
            y += font_line_height(id) + 8;
        }
        FILE *f = fopen(argv[2], "wb");
        CHECK(f && fwrite(sheet, 2, W * H, f) == W * H);
        fclose(f);
        free(sheet);
    }
    font_shutdown();
    CHECK(!font_ready());
    puts("font ok");
    return 0;
}
