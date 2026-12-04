/* F-LANG-TABLE host test (design D): tests/lang_test <table> with the table tests/test_lang.py bakes (BACK -> VOLTAR, ctx "verb" BACK -> RECUAR,
 * "< %s >" -> "<< %s >>", "30 CAP" -> "LIMITE 30", "%u KILLS" -> "%u ABATES"). English passes every text through untouched; the table answers by hash,
 * its own text and a raw text pass through, a bad table leaves English. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "lang.h"

static int bad;
#define CHECK(c) do { if (!(c)) { printf("FAILED line %d: %s\n", __LINE__, #c); bad = 1; } } while (0)

static int same_snprintf(const char *fmt_out, const char *want) { return !strcmp(fmt_out, want); }

int main(int argc, char **argv) {
    static uint32_t table[4096];
    char buf[64], ref[64];
    FILE *f = argc > 1 ? fopen(argv[1], "rb") : NULL;
    if (!f) { printf("usage: lang_test <table>\n"); return 2; }
    const size_t size = fread(table, 1, sizeof table, f);
    fclose(f);

    /* English: no hook, the pointer itself, snprintf's bytes */
    const char *back = "BACK";
    CHECK(lang_hook == NULL && lang_tr(back) == back && lang_trc("verb", back) == back && lang_tr(NULL) == NULL);
    lang_snprintf(buf, sizeof buf, "%-6s|%5.2f|%ld|%*d|%.*s|%%|%c|%x", "ab", 3.14159, -7L, 4, 9, 2, "xyz", 'Z', 255u);
    snprintf(ref, sizeof ref, "%-6s|%5.2f|%ld|%*d|%.*s|%%|%c|%x", "ab", 3.14159, -7L, 4, 9, 2, "xyz", 'Z', 255u);
    CHECK(same_snprintf(buf, ref));
    CHECK(lang_snprintf(buf, 4, "%s", "LONGER") == 6 && !strcmp(buf, "LON"));

    /* a bad table: refused, English stays */
    uint32_t junk[8] = { 0x12345678u, 0, 4, 0, 0, 0, 0, 0 };
    CHECK(lang_use(junk, sizeof junk) == -1 && lang_hook == NULL);
    CHECK(lang_use(table, size - 4) == -1 && lang_hook == NULL);   /* a short read */
    static uint32_t swapped[4096];
    memcpy(swapped, table, size);
    if (swapped[1] >= 2) {   /* two keys out of order */
        lang_key_t *k = (lang_key_t *)(swapped + 3), t = k[0];
        k[0] = k[1]; k[1] = t;
        CHECK(lang_use(swapped, size) == -1 && lang_hook == NULL);
    }

    /* the table */
    CHECK(lang_use(table, size) == 0 && lang_hook != NULL);
    const char *voltar = lang_tr(back);
    CHECK(!strcmp(voltar, "VOLTAR"));
    CHECK(lang_tr(voltar) == voltar);                       /* the table's own text: no second lookup */
    CHECK(!strcmp(lang_trc("verb", back), "RECUAR"));       /* same English, its other meaning */
    const char *other = "NOT IN THE TABLE";
    CHECK(lang_tr(other) == other && lang_tr("") != NULL);
    lang_raw++;
    CHECK(lang_tr(back) == back);                           /* a raw text (a wrapped line, a cut text) */
    lang_raw--;
    lang_snprintf(buf, sizeof buf, "< %s >", "30 CAP");
    CHECK(!strcmp(buf, "<< LIMITE 30 >>"));                 /* the format and its piece */
    lang_snprintf(buf, sizeof buf, "%-6s|%5.2f|%ld|%*d|%.*s|%%|%c|%x", "ab", 3.14159, -7L, 4, 9, 2, "xyz", 'Z', 255u);
    CHECK(same_snprintf(buf, ref));                         /* the table's walk of a format it has not: snprintf's bytes */
    lang_snprintf(buf, sizeof buf, "%u KILLS", 12u);
    CHECK(!strcmp(buf, "12 ABATES"));
    CHECK(lang_snprintf(buf, 6, "< %s >", "30 CAP") == 15 && !strcmp(buf, "<< LI"));   /* cut like snprintf, the full length back */
    {   /* user order 2026-11-16: a mission refuses every language change, then lets it again */
        lang_offered |= 1u << LANG_PT_BR;
        lang_set(LANG_PT_BR);
        CHECK(lang_get() == LANG_PT_BR && !lang_locked());
        lang_mission(1);
        CHECK(lang_locked());
        lang_set(LANG_EN); lang_set(LANG_RU); lang_set(LANG_COUNT + 3);
        CHECK(lang_get() == LANG_PT_BR);   /* unchanged by every call */
        lang_mission(0);
        CHECK(!lang_locked());
    }
    {   /* her order 2026-11-17: Greek and Japanese are switched off (LANG_DISABLED_MASK): offered or saved, they read English, no table is read */
        lang_offered |= (1u << LANG_JA) | (1u << LANG_EL);
        lang_set(LANG_JA); CHECK(lang_get() == LANG_EN);
        lang_set(LANG_EL); CHECK(lang_get() == LANG_EN);
        CHECK(!lang_included(LANG_JA) && !lang_included(LANG_EL) && lang_included(LANG_FR) && lang_included(LANG_PT_BR));
    }
    lang_set(LANG_COUNT + 3);                               /* a code this image has no table for: English */
    CHECK(lang_get() == LANG_EN && lang_hook == NULL);
    CHECK(!strcmp(lang_name(LANG_RU), "RUSSIAN") && !strcmp(lang_name(LANG_PT_BR), "PORTUGUESE"));   /* #431: the names in the language in use (English) */
    lang_offered = 1u << LANG_EN | 1u << LANG_RU;           /* H3: Russian offered, no /cd here: the table is refused, English text, the language stays */
    lang_set(LANG_RU);
    CHECK(lang_get() == LANG_RU && lang_hook == NULL && lang_table_open() == -1);   /* refused once: not read again until a close */
    CHECK(!strcmp(lang_name(LANG_RU), "\xD0\xD3\xD1\xD1\xCA\xC8\xC9") && !strcmp(lang_name(LANG_EN), "\xC0\xCD\xC3\xCB\xC8\xC9\xD1\xCA\xC8\xC9"));   /* #431: in Russian, CP1251 */
    CHECK(!strcmp(lang_dossier_pak(), "/cd/dossier_fonts_ru.pak"));
    CHECK(lang_table_release() == 0 && lang_hook == NULL);
    lang_offered = 1u << LANG_EN;
    lang_set(LANG_RU);                                      /* not offered: English */
    CHECK(lang_get() == LANG_EN && !strcmp(lang_dossier_pak(), "/cd/dossier_fonts.pak"));
    CHECK(lang_get() == LANG_EN && lang_hook == NULL && lang_tr(back) == back);

    /* D2: the level's tables. M alone: the HUD hook off (LH is English), LA reads M; H in: LH and LA read it, M still the menu's; H out: the hook off */
    static uint32_t hud[1024];
    f = argc > 2 ? fopen(argv[2], "rb") : NULL;
    const size_t hud_size = f ? fread(hud, 1, sizeof hud, f) : 0;
    if (f) fclose(f);
    CHECK(hud_size > 12);
    const char *jump = "JUMP", *wave = "WAVE %d";
    CHECK(lang_use(table, size) == 0);
    CHECK(LH(jump) == jump && LB(wave) == wave && !strcmp(LA(back), "VOLTAR"));
    CHECK(lang_use_blob(LANG_BLOB_H, hud, hud_size) == 0);
    CHECK(!strcmp(LH(jump), "PULAR") && !strcmp(LB(wave), "ONDA %d") && !strcmp(LA(jump), "PULAR"));
    CHECK(LH(back) == back && !strcmp(lang_tr(back), "VOLTAR"));   /* the HUD hook never reads the menu's table */
    snprintf(buf, sizeof buf, LB(wave), 3);
    CHECK(!strcmp(buf, "ONDA 3"));
    CHECK(LH(NULL) == NULL && LA(NULL) == NULL);
    CHECK(lang_use_blob(LANG_BLOB_H, NULL, 0) == -1 && LH(jump) == jump);
    CHECK(lang_use_blob(LANG_BLOBS, hud, hud_size) == -1);
    lang_level_close();
    lang_table_close();
    CHECK(lang_hook == NULL && LA(back) == back && LH(jump) == jump);
    CHECK(lang_level_open("/cd/a10", LANG_MODE_FIREFIGHT) == 0 && LH(jump) == jump);   /* English (and no HUD letters yet): nothing read */
    CHECK(lang_menu_mode_open(LANG_MODE_OUTPOST) == 0 && lang_menu_mode_open(LANG_MODE_CAMPAIGN) == 0 && lang_hook == NULL);   /* D2b: English, nothing read */
    CHECK(lang_use(table, size) == 0 && lang_menu_mode_open(LANG_MODE_OUTPOST) == 0 && !strcmp(lang_tr(back), "VOLTAR"));   /* no menu table read from a disc: none */
    CHECK(lang_table_release() == 0 && lang_hook == NULL);
    printf("lang_test: %s\n", bad ? "FAILED" : "ok");
    return bad;
}
