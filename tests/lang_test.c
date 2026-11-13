/* F-LANG-TABLE host test: every STR id through T() prints its English text (tests/test_lang.py compares them with src/lang_en.json), and lang_set keeps English
 * for a value with no table. Line format: "<index> <text>" with the text's bytes as \xHH escapes past ASCII. */
#include <stdio.h>
#include "lang.h"

int main(void) {
    int bad = 0;
    lang_set(LANG_COUNT + 3);
    if (lang_get() != LANG_EN || lang_table != lang_en) { printf("lang_set took a language with no table\n"); bad = 1; }
    for (int i = 0; i < STR_COUNT; i++) {
        const char *s = T((str_id_t)i);
        if (s != lang_en[i]) { printf("T(%d) is not the English entry\n", i); bad = 1; }
        printf("%d ", i);
        for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
            if (*p >= 32 && *p < 127 && *p != '\\') putchar(*p);
            else printf("\\x%02X", *p);
        }
        putchar('\n');
    }
    printf("lang_test: %d strings, %s\n", (int)STR_COUNT, bad ? "FAILED" : "ok");
    return bad;
}
