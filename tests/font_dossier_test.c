/* F-DOSSIER-SAIRA: tests/font_dossier_test <dossier_fonts.pak>: load, glyphs, free twice, nothing left to draw with. */
#include <stdio.h>
#include "font.h"

#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); return 1; } } while (0)

int main(int argc, char **argv) {
    if (argc < 2) return 2;
    int w, h;
    font_dossier_free();
    CHECK(!font_dossier_ready());
    CHECK(font_pak_size("no such pak") == 0 && font_pak_size(argv[1]) > 8 && font_pak_size(argv[1]) < 48u * 1024u);   /* #522: sized before it is read */
    CHECK(font_dossier_load("no such pak") == -1 && !font_dossier_ready());
    CHECK(font_dossier_load(argv[1]) == 0 && font_dossier_ready());
    CHECK(font_glyph(FONT_DOSSIER_TITLE, 'H', NULL, NULL) && font_glyph(FONT_DOSSIER_TEXT, '~', NULL, NULL) && font_glyph(FONT_DOSSIER_SMALL, 'a', NULL, NULL));
    CHECK(font_ascent(FONT_DOSSIER_TITLE) > font_ascent(FONT_DOSSIER_TEXT) && font_ascent(FONT_DOSSIER_TEXT) > font_ascent(FONT_DOSSIER_SMALL));
    CHECK(font_atlas(FONT_DOSSIER_TEXT, &w, &h) && w == 256 && font_atlas(FONT_DOSSIER_SMALL, &w, &h) && w == 256);
    CHECK(font_dossier_load(argv[1]) == 0);   /* over itself: the old block goes */
    font_dossier_free();
    font_dossier_free();
    CHECK(!font_dossier_ready() && !font_glyph(FONT_DOSSIER_TITLE, 'H', NULL, NULL) && !font_ascent(FONT_DOSSIER_TEXT) && !font_atlas(FONT_DOSSIER_TEXT, &w, &h));
    printf("font_dossier_test: ok\n");
    return 0;
}
