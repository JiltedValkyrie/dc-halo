/* #522 follow-up: tests/font_sparse_test <ja pak> <whole pak> <row 0..2> <present id>... - <absent id>... [+<ASCII present>] [~<ASCII absent>]
 * A sparse Japanese pak finds a glyph by id, not by place, and font_has_text says which texts the pak can draw whole. Each row of a pak has its own glyph list, so one row is checked
 * per run. The ids after "-" are ones the row lacks; "+AB" names ASCII characters the row has, "~z" ones it lacks. */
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
    if (argc < 5) return 2;
    static const font_id_t rows[3] = { FONT_DOSSIER_TITLE, FONT_DOSSIER_TEXT, FONT_DOSSIER_SMALL };
    const font_id_t row = rows[atoi(argv[3]) % 3];
    int first = -1, gone = -1, absent = 0;
    CHECK(font_dossier_load(argv[1]) == 0);
    for (int i = 4; i < argc; i++) {
        if (!strcmp(argv[i], "-")) { absent = 1; continue; }
        if (argv[i][0] == '+' || argv[i][0] == '~') {
            for (const char *c = argv[i] + 1; *c; c++) CHECK((font_glyph(row, (unsigned char)*c, NULL, NULL) != NULL) == (argv[i][0] == '+'));   /* no '?' in the pak: a glyph it lacks is nothing, not another one */
            continue;
        }
        const unsigned id = (unsigned)atoi(argv[i]);
        char text[3];
        ja_text(text, id);
        if (!absent) {
            const font_glyph_t *g = font_glyph(row, 256 + id, NULL, NULL);
            CHECK(g && g->w > 0 && g->advance > 0);
            CHECK(font_has_text(row, text));
            CHECK(font_width(row, text) == g->advance);
            if (first < 0) first = (int)id;
        } else {
            CHECK(!font_glyph(row, 256 + id, NULL, NULL));
            CHECK(!font_has_text(row, text));
            if (gone < 0) gone = (int)id;
        }
    }
    {   /* a text is covered only when every character of it is */
        char a[3], b[3], text[16];
        CHECK(first >= 0 && gone >= 0);
        ja_text(a, (unsigned)first);
        ja_text(b, (unsigned)gone);
        snprintf(text, sizeof text, "%s%s", a, a);
        CHECK(font_has_text(row, text));
        snprintf(text, sizeof text, "%s%s", a, b);
        CHECK(!font_has_text(row, text));
        CHECK(font_has_text(row, "") && font_has_text(row, "\n"));
    }
    font_dossier_free();
    CHECK(font_dossier_load(argv[2]) == 0);   /* a whole pak: every text counts as covered, the old '?' behaviour stands */
    CHECK(font_has_text(row, "Hello") && font_has_text(row, "\x01\x02"));
    font_dossier_free();
    printf("font_sparse_test: ok\n");
    return 0;
}
