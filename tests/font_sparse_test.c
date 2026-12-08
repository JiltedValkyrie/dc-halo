/* #522 follow-up: tests/font_sparse_test <ja_pause.pak> <whole pak> <present id>... - <absent id>... : a sparse Japanese pak finds a glyph by id, not by place, and
 * font_has_text says which texts the pak can draw whole. The ids after "-" are ones the pak lacks. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "font.h"

#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); return 1; } } while (0)

static void ja_text(char *out, unsigned id) {   /* tools/lang_strings.py encode_ja */
    out[0] = (char)(0x80 | (id >> 7));
    out[1] = (char)(0x80 | (id & 0x7F));
    out[2] = 0;
}

int main(int argc, char **argv) {
    if (argc < 4) return 2;
    static const font_id_t rows[3] = { FONT_DOSSIER_TITLE, FONT_DOSSIER_TEXT, FONT_DOSSIER_SMALL };
    CHECK(font_dossier_load(argv[1]) == 0);
    for (int r = 0; r < 3; r++) {
        int absent = 0;
        CHECK(font_glyph(rows[r], 'A', NULL, NULL) && font_glyph(rows[r], 'B', NULL, NULL));
        CHECK(!font_glyph(rows[r], 'z', NULL, NULL));   /* no '?' in the pak: a glyph it lacks is nothing, not another one */
        for (int i = 3; i < argc; i++) {
            if (!strcmp(argv[i], "-")) { absent = 1; continue; }
            const unsigned id = (unsigned)atoi(argv[i]);
            char text[3];
            ja_text(text, id);
            if (!absent) {
                const font_glyph_t *g = font_glyph(rows[r], 256 + id, NULL, NULL);
                CHECK(g && g->w > 0 && g->advance > 0);
                CHECK(font_has_text(rows[r], text));
                CHECK(font_width(rows[r], text) == g->advance);
            } else {
                CHECK(!font_glyph(rows[r], 256 + id, NULL, NULL));
                CHECK(!font_has_text(rows[r], text));
            }
        }
    }
    {   /* a text is covered only when every character of it is */
        int first = -1, gone = -1, absent = 0;
        for (int i = 3; i < argc; i++) {
            if (!strcmp(argv[i], "-")) { absent = 1; continue; }
            if (!absent && first < 0) first = atoi(argv[i]);
            if (absent && gone < 0) gone = atoi(argv[i]);
        }
        char a[3], b[3], text[16];
        CHECK(first >= 0 && gone >= 0);
        ja_text(a, (unsigned)first);
        ja_text(b, (unsigned)gone);
        snprintf(text, sizeof text, "%sAB%s", a, a);
        CHECK(font_has_text(FONT_DOSSIER_TEXT, text));
        snprintf(text, sizeof text, "%sAB%s", a, b);
        CHECK(!font_has_text(FONT_DOSSIER_TEXT, text));
        CHECK(font_has_text(FONT_DOSSIER_TEXT, "") && font_has_text(FONT_DOSSIER_TEXT, "A\nB"));
        CHECK(!font_has_text(FONT_DOSSIER_TEXT, "AZ"));
    }
    font_dossier_free();
    CHECK(font_dossier_load(argv[2]) == 0);   /* a whole pak: every text counts as covered, the old '?' behaviour stands */
    CHECK(font_has_text(FONT_DOSSIER_TEXT, "Hello") && font_has_text(FONT_DOSSIER_TEXT, "\x01\x02"));
    font_dossier_free();
    printf("font_sparse_test: ok\n");
    return 0;
}
