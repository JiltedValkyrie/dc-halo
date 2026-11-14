/* F2 host test (tests/test_firefight_chat.py Host.test_the_language): a bot line in the player's language. tests/firefight_chat_lang_test <F table>, a PT-BR
 * table the test bakes. lang.c is included: the language is set as lang_set sets it after the disc probe (no /cd here), the level's F table in slot B. */
#include <stdio.h>
#include <string.h>
#include "lang.c"
#include "firefight_chat.h"

static int bad;
#define CHECK(c) do { if (!(c)) { printf("FAILED line %d: %s\n", __LINE__, #c); bad = 1; } } while (0)

static const char *last(const ffc_t *c) {
    const char *text = "";
    ffc_log_get(c, ffc_log_count(c) - 1, NULL, &text);
    return text;
}

int main(int argc, char **argv) {
    static uint32_t f[1024];
    FILE *in = argc > 1 ? fopen(argv[1], "rb") : NULL;
    const size_t size = in ? fread(f, 1, sizeof f, in) : 0;
    if (in) fclose(in);
    ffc_t c;
    ffc_init(&c, 3, 3);
    ffc_set_player(&c, "XYZ", 1);
    ffc_push(&c, 1, "Following, sir!");
    CHECK(!strcmp(last(&c), "Following, ma'am!"));                       /* English: as before */
    ffc_push(&c, 1, "Chief's down. Cover!");
    CHECK(!strcmp(last(&c), "XYZ's down. Cover!"));
    lang_now = LANG_PT_BR;
    CHECK(lang_use_blob(LANG_BLOB_B, f, size) == 0);
    ffc_push(&c, 1, "Following, sir!");
    CHECK(!strcmp(last(&c), "Seguindo, senhora!"));                      /* the line in Portuguese, then the language's sir word */
    ffc_push(&c, 1, "Hi, sir!");
    CHECK(!strcmp(last(&c), "Senhora, oi!"));                            /* the first letter's case kept */
    ffc_push(&c, 1, "Chief's down. Cover!");
    CHECK(!strcmp(last(&c), "O XYZ caiu. Cobre!"));                      /* PT's article is no clue: the player */
    ffc_push(&c, 1, "I trained with the Chief.");
    CHECK(!strcmp(last(&c), "Treinei com o Chief."));                    /* the English names the legend: left alone */
    ffc_push(&c, 1, "Health's low, Chief!");
    CHECK(!strcmp(last(&c), "Sa\xfa" "de baixa, XYZ!"));                 /* a Latin-1 letter kept */
    ffc_push(&c, 1, "Not in the table, sir.");
    CHECK(!strcmp(last(&c), "Not in the table, ma'am."));                /* no row: English and its own swaps */
    c.female = 0;
    ffc_push(&c, 1, "Following, sir!");
    CHECK(!strcmp(last(&c), "Seguindo, senhor!"));
    CHECK(ffc_lower('\xC9') == '\xE9' && ffc_lower('\xD7') == '\xD7' && ffc_lower('Q') == 'q');   /* the wheel echo: Latin-1 capitals */
    lang_now = LANG_RU;
    CHECK(ffc_lower('\xD7') == '\xF7' && ffc_lower('\xA8') == '\xB8');                           /* CP1251 */
    lang_level_close();
    printf("firefight_chat_lang_test: %s\n", bad ? "FAILED" : "ok");
    return bad;
}
