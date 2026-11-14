/* O2 host test (tests/test_lang.py HostTests.test_outpost_own_text): one English text, two meanings. tests/lang_o2_test <M table> <O table>, the
 * pseudo-locale pair the test bakes: QUIET -> MINIMO in M (the log level), QUIET -> QUIETO in O (the OUTPOST voice, its "blob": "O" row), BACK -> VOLTAR in
 * M only. lang.c is included: the OUTPOST pages' mode is set as lang_menu_mode_open sets it after its disc read (no /cd here). */
#include <stdio.h>
#include <string.h>
#include "lang.c"

static int bad;
#define CHECK(c) do { if (!(c)) { printf("FAILED line %d: %s\n", __LINE__, #c); bad = 1; } } while (0)

static size_t read_table(const char *path, uint32_t *to, size_t cap) {
    FILE *f = path ? fopen(path, "rb") : NULL;
    const size_t n = f ? fread(to, 1, cap, f) : 0;
    if (f) fclose(f);
    return n;
}

int main(int argc, char **argv) {
    static uint32_t m[1024], o[1024];
    const size_t m_size = read_table(argc > 1 ? argv[1] : NULL, m, sizeof m), o_size = read_table(argc > 2 ? argv[2] : NULL, o, sizeof o);
    const char *quiet = "QUIET", *back = "BACK";
    CHECK(lang_use(m, m_size) == 0 && lang_use_blob(LANG_BLOB_B, o, o_size) == 0);
    CHECK(!strcmp(lang_tr(quiet), "MINIMO") && !strcmp(lang_tr(back), "VOLTAR"));   /* a menu page: M first */
    CHECK(!strcmp(LB(quiet), "QUIETO"));                                            /* the OUTPOST scenes (intro, chat): H, T, B */
    lang_menu_mode = LANG_MODE_OUTPOST;                                             /* the OUTPOST pages */
    const char *t = lang_tr(quiet);
    CHECK(!strcmp(t, "QUIETO") && lang_tr(t) == t);                                 /* O's own text; no second lookup */
    CHECK(!strcmp(lang_tr(back), "VOLTAR") && lang_tr("") != NULL);                 /* not in O: M */
    lang_menu_mode = 0;
    CHECK(!strcmp(lang_tr(quiet), "MINIMO"));
    lang_level_close();
    lang_table_close();
    CHECK(lang_hook == NULL && lang_tr(quiet) == quiet && LB(quiet) == quiet);
    printf("lang_o2_test: %s\n", bad ? "FAILED" : "ok");
    return bad;
}
