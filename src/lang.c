/* lang.h: the English table, compiled in (src/lang_en.inc, written by tools/lang_strings.py from src/lang_en.json), and the language in use. */
#include "lang.h"

const char *const lang_en[STR_COUNT] = {
#define STR(id, text) text,
#include "lang_en.inc"
#undef STR
};

const char *const *lang_table = lang_en;
static int lang_now = LANG_EN;

void lang_set(int lang) {
    lang_now = LANG_EN;   /* phase 1: English is the only table; a code with no table (lang_included) reads English */
    (void)lang;
    lang_table = lang_en;
}

int lang_get(void) { return lang_now; }
