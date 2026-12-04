/* #431 host test (tests/test_lang_names_431.py): src/lang.c with every language included (-DLANG_DISABLED_MASK=0) and src/font.c's real dossier loader.
 * 1. A LANGUAGE switch reloads the menu pak whenever the pak changes (EN -> EL, EN -> JA, ...), not only to and from Russian (main.c dossier_fonts_sync, lang_dossier_changed).
 * 2. Prints "name <ui> <lang> <hex>" for every row of lang_name: the Python side decodes them and checks the glyphs of the real paks.
 * lang_names_431_test [paks directory]: with a directory, each pak path the switch asks for is loaded from there by font_dossier_load. */
#include <stdio.h>
#include <string.h>
#include "font.h"
#include "lang.h"

static int bad;
#define CHECK(c) do { if (!(c)) { printf("FAILED line %d: %s\n", __LINE__, #c); bad = 1; } } while (0)

static const char *dir;
static int switch_to(int lang, const char **loaded) {   /* the language, then main.c's rule: a changed pak is freed and the new one loaded */
    lang_set(lang);
    CHECK(lang_get() == lang);
    const int changed = lang_dossier_changed(loaded);
    if (changed && dir) {
        char path[512];
        snprintf(path, sizeof(path), "%s/%s", dir, *loaded + 4);   /* "/cd/" -> the directory */
        font_dossier_free();
        CHECK(font_dossier_load(path) == 0 && font_dossier_ready());
    }
    return changed;
}

int main(int argc, char **argv) {
    dir = argc > 1 ? argv[1] : NULL;
    lang_offered = (1u << LANG_COUNT) - 1u;
    const char *loaded = NULL;
    CHECK(switch_to(LANG_EN, &loaded) == 1 && !strcmp(loaded, "/cd/dossier_fonts.pak"));   /* the first sync loads */
    CHECK(lang_dossier_changed(&loaded) == 0);                                              /* the next frame: nothing */
    CHECK(switch_to(LANG_EL, &loaded) == 1 && !strcmp(loaded, "/cd/dossier_fonts_el.pak"));   /* the bug: EN -> EL kept the Latin pak */
    CHECK(switch_to(LANG_EN, &loaded) == 1 && !strcmp(loaded, "/cd/dossier_fonts.pak"));
    CHECK(switch_to(LANG_JA, &loaded) == 1 && !strcmp(loaded, "/cd/dossier_fonts_ja.pak"));   /* EN -> JA */
    CHECK(switch_to(LANG_EL, &loaded) == 1 && !strcmp(loaded, "/cd/dossier_fonts_el.pak"));   /* JA -> EL */
    CHECK(switch_to(LANG_RU, &loaded) == 1 && !strcmp(loaded, "/cd/dossier_fonts_ru.pak"));
    CHECK(switch_to(LANG_FR, &loaded) == 1 && !strcmp(loaded, "/cd/dossier_fonts.pak"));
    CHECK(switch_to(LANG_DE, &loaded) == 0);   /* FR -> DE: the same Latin pak, not read again */
    CHECK(switch_to(LANG_PT_BR, &loaded) == 0 && switch_to(LANG_IT, &loaded) == 0);
    font_dossier_free();

    for (int ui = 0; ui < LANG_COUNT; ui++) {
        lang_set(ui);
        CHECK(lang_get() == ui);
        for (int l = 0; l < LANG_COUNT; l++) {
            printf("name %d %d ", ui, l);
            for (const unsigned char *s = (const unsigned char *)lang_name(l); *s; s++) printf("%02x", *s);
            printf("\n");
        }
    }
    lang_set(LANG_EN);
    if (!bad) printf("lang_names_431_test: ok\n");
    return bad;
}
