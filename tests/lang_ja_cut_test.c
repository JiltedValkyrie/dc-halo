/* F-LANG-JA (#418): the menu's byte cuts (mw_text_fit "...", wrap's hard cut) never split a ja pair. A sink that records every drawn string; each drawn
 * string is walked as ja code (a byte >= 0x80 must be followed by one) and the width is a text with 7 px a pair byte so every cut offset is tried. */
#include <stdio.h>
#include <string.h>
#include "menu_widgets.h"
#include "lang.h"

static int bad;
static int width(void *u, mw_font_t f, const char *s, int pct) { (void)u; (void)f; (void)pct; return (int)strlen(s) * 7; }
static void text(void *u, mw_font_t f, int x, int b, const char *s, uint32_t a, int pct) {
    (void)u; (void)f; (void)x; (void)b; (void)a; (void)pct;
    for (; *s; s += mw_char_len(s)) {
        if ((unsigned char)*s >= 0x80 && !((unsigned char)s[1] >= 0x80)) { bad++; return; }
        if ((unsigned char)*s >= 0x80 && !s[1]) { bad++; return; }
    }
}
static void rect(void *u, int x, int y, int w, int h, uint32_t a) { (void)u; (void)x; (void)y; (void)w; (void)h; (void)a; }

int main(void) {
    unsigned char t[64];
    int i, n = 0, w;
    for (i = 0; i < 20; i++) { t[n++] = 0x80 | (i >> 7); t[n++] = 0x80 | (i & 0x7F); }
    t[n] = 0;
    lang_offered |= 1u << LANG_JA;
    lang_set(LANG_JA);
    if (lang_get() != LANG_JA) { fprintf(stderr, "ja not on\n"); return 2; }
    mw_sink_t s = { .user = 0, .rect = rect, .text = text, .width = width };
    for (w = 1; w < 300; w++) {   /* every width: every cut offset of the fit and the wrap */
        mw_text_fit(&s, MW_FONT_ITEM, 0, 0, (const char *)t, 0, w, 100, 100, 0);
        mw_wrap(&s, MW_FONT_ITEM, 0, 0, (const char *)t, 0, w, 10, 8, 100);
    }
    for (size_t k = 0; k <= 40; k++) {   /* mw_cut_floor: a boundary, never inside a pair */
        const size_t f = mw_cut_floor((const char *)t, k);
        if (f > k || (f & 1u)) { fprintf(stderr, "cut %zu -> %zu\n", k, f); bad++; }
    }
    lang_set(LANG_EN);
    if (mw_cut_floor((const char *)t, 3) != 3) { fprintf(stderr, "English cut moved\n"); bad++; }
    printf("bad %d\n", bad);
    return bad ? 1 : 0;
}
