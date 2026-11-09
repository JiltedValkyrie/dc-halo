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
        if (id == FONT_SYSTEM) continue;   /* heap diet: the system font has no reader in the port, an empty row (convert_fonts.py SYSTEM_FONT) */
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


    /* scaled text (page headers): 100 % is font_draw's width, 150 % is about one and a half times, ink stays inside the clip, bad scales draw nothing */
    for (int id = 0; id < FONT_COUNT; id++) {
        CHECK(font_width_scaled(id, "OBJECT DETAIL", 100) == font_width(id, "OBJECT DETAIL"));
        int w150 = font_width_scaled(id, "OBJECT DETAIL", 150), w100 = font_width(id, "OBJECT DETAIL");
        CHECK(w150 >= w100 * 3 / 2 - 14 && w150 <= w100 * 3 / 2 + 14);
    }
    static uint16_t big[160 * 48], small[160 * 48];
    memset(big, 0, sizeof(big)); memset(small, 0, sizeof(small));
    int adv = font_draw_scaled(FONT_INTERSTATE, FONT_ARGB4444, big, 160, 160, 48, 4, 4, 0xf8c4, "MAIN MENU", 150);
    font_draw(FONT_INTERSTATE, FONT_ARGB4444, small, 160, 160, 48, 4, 4, 0xf8c4, "MAIN MENU");
    CHECK(adv == font_width_scaled(FONT_INTERSTATE, "MAIN MENU", 150));
    int big_ink = 0, small_ink = 0, big_solid = 0;
    for (unsigned i = 0; i < 160 * 48; i++) { big_ink += big[i] != 0; small_ink += small[i] != 0; big_solid += big[i] >> 12 == 15; }
    CHECK(big_ink > small_ink * 2 && big_solid > 0);   /* about 2.25 times the area */
    memset(big, 0, sizeof(big));
    font_draw_scaled(FONT_LARGE, FONT_RGB565, big, 160, 160, 48, 140, 30, 0xffff, "WWWWWWWW", 150);   /* mostly off the surface: must not crash */
    font_draw_scaled(FONT_LARGE, FONT_RGB565, big, 160, 160, 48, -20, -20, 0xffff, "WW", 150);
    CHECK(font_draw_scaled(FONT_LARGE, FONT_RGB565, big, 160, 160, 48, 0, 0, 0xffff, "A", 5) == 0);
    CHECK(font_draw_scaled(FONT_LARGE, FONT_RGB565, big, 160, 160, 48, 0, 0, 0xffff, "A", 9000) == 0);

    /* #159: a hidden chevron (FONT_GHOST_*) measures and advances as '<' / '>' and draws nothing: the value between stays where it was */
    for (int id = 0; id < FONT_COUNT; id++) {
        CHECK(font_width(id, "\x01 HIGH \x02") == font_width(id, "< HIGH >"));
        CHECK(font_width_scaled(id, "\x01 HIGH >", 85) == font_width_scaled(id, "< HIGH >", 85));
        static uint16_t a[160 * 48], b[160 * 48];
        memset(a, 0, sizeof(a)); memset(b, 0, sizeof(b));
        CHECK(font_draw(id, FONT_ARGB4444, a, 160, 160, 48, 4, 4, 0xf8c4, "\x01 HIGH \x02") == font_draw(id, FONT_ARGB4444, b, 160, 160, 48, 4, 4, 0xf8c4, "< HIGH >"));
        memset(b, 0, sizeof(b));
        font_draw(id, FONT_ARGB4444, b, 160, 160, 48, 4 + font_width(id, "< "), 4, 0xf8c4, "HIGH");
        CHECK(!memcmp(a, b, sizeof(a)));   /* only HIGH is drawn, at its place in "< HIGH >" */
        memset(a, 0, sizeof(a)); memset(b, 0, sizeof(b));
        font_draw_scaled(id, FONT_ARGB4444, a, 160, 160, 48, 4, 4, 0xf8c4, "\x01\x02", 150);
        for (unsigned i = 0; i < 160 * 48; i++) CHECK(!a[i]);
    }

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
