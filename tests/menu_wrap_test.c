/* tests/menu_wrap_test: mw_wrap / mw_wrap_lines never write past their buffers and never lose a byte (the error footer feeds them text nobody wrote by hand): two 150 byte words, a 1000 byte message,
 * a word with no space at all, empty, NULL, only spaces, Latin-1 bytes. A sink with a fixed 6 px glyph measures; every drawn line must fit the width (a single glyph excepted), the lines come back in
 * order and, with room, hold every byte of the input but the spaces. Build with -fstack-protector-all (and -fsanitize=address where the compiler has it) to make an overflow loud. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "menu_widgets.h"

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "menu_wrap check failed at line %d: %s\n", __LINE__, #c); return 2; } } while (0)

static char got[64][400];
static int got_y[64], got_n;
static void s_rect(void *u, int x, int y, int w, int h, uint32_t argb) { (void)u; (void)x; (void)y; (void)w; (void)h; (void)argb; }
static int s_width(void *u, mw_font_t f, const char *s, int pct) { (void)u; (void)f; return (int)strlen(s) * 6 * pct / 100; }
static void s_text(void *u, mw_font_t f, int x, int b, const char *s, uint32_t argb, int pct) {
    (void)u; (void)f; (void)x; (void)argb; (void)pct;
    if (got_n < 64) { snprintf(got[got_n], sizeof(got[0]), "%s", s); got_y[got_n++] = b; }
}
static const mw_sink_t sink = { NULL, s_rect, s_text, s_width, NULL, NULL, NULL, NULL };

static int run(const char *text, int max_w, int max_lines) {
    got_n = 0;
    const int drawn = mw_wrap(&sink, MW_FONT_SMALL, 40, 100, text, 0xffffffffu, max_w, 11, max_lines, 100);
    CHECK(drawn == got_n);
    CHECK(mw_wrap_lines(&sink, MW_FONT_SMALL, text, max_w, 100) >= drawn);   /* the count of the whole text is never less than what a capped draw shows */
    return drawn;
}
/* every drawn line within the width, baselines 100, 111, ...; returns 0 when fine */
static int lines_fit(int max_w) {
    for (int i = 0; i < got_n; i++) {
        if (got_y[i] != 100 + 11 * i) return 1;
        if (strlen(got[i]) > 1 && (int)strlen(got[i]) * 6 > max_w) return 2;
        if (strstr(got[i], "...")) return 3;
    }
    return 0;
}
static size_t squeeze(char *out, size_t cap) {   /* every drawn byte but spaces, in order */
    size_t n = 0;
    for (int i = 0; i < got_n; i++) for (const char *p = got[i]; *p && n + 1 < cap; p++) if (*p != ' ') out[n++] = *p;
    out[n] = 0;
    return n;
}
static void without_spaces(const char *in, char *out) { size_t n = 0; for (; *in; in++) if (*in != ' ') out[n++] = *in; out[n] = 0; }

int main(void) {
    char a[2000], want[2000], have[2000];
    /* NULL, empty, spaces only */
    CHECK(run(NULL, 300, 2) == 0 && run("", 300, 2) == 0 && run("      ", 300, 2) == 0);
    CHECK(mw_wrap_lines(&sink, MW_FONT_SMALL, NULL, 300, 100) == 0);
    /* two 150 byte words: together 301 bytes, over both 160 byte buffers; wide enough (3000 px) that the width alone would join them */
    memset(a, 'A', 150); a[150] = ' '; memset(a + 151, 'B', 150); a[301] = 0;
    CHECK(run(a, 3000, 64) == 2);                                   /* the buffer, not the width, ends the line: no overflow, no lost byte */
    without_spaces(a, want);
    squeeze(have, sizeof(have));
    CHECK(!strcmp(have, want));
    CHECK(run(a, 300, 64) >= 2 && lines_fit(300) == 0);
    /* a 1000 byte message of ordinary words, in a 276 px box (46 glyphs): every byte comes back, in order, every line fits */
    size_t n = 0;
    while (n < 1000) n += (size_t)snprintf(a + n, sizeof(a) - n, "%s ", (n / 7) % 3 ? "render buffers" : "KB");
    a[1000] = 0;
    run(a, 276, 64);
    CHECK(lines_fit(276) == 0);
    without_spaces(a, want);
    squeeze(have, sizeof(have));
    CHECK(!strcmp(have, want));
    /* the line cap: 2 lines of the same text, no ellipsis, the first two lines of the full wrap */
    char first[2][400];
    run(a, 276, 64);
    snprintf(first[0], sizeof(first[0]), "%s", got[0]); snprintf(first[1], sizeof(first[1]), "%s", got[1]);
    CHECK(run(a, 276, 2) == 2 && !strcmp(got[0], first[0]) && !strcmp(got[1], first[1]) && lines_fit(276) == 0);
    /* one word with no space at all, 600 bytes: broken hard at the width, never "...", 2 lines when capped, nothing lost when not */
    memset(a, 'W', 600); a[600] = 0;
    CHECK(run(a, 276, 2) == 2 && lines_fit(276) == 0);
    CHECK(strlen(got[0]) == 46 && strlen(got[1]) == 46);
    run(a, 276, 64);
    CHECK(lines_fit(276) == 0);
    CHECK(squeeze(have, sizeof(have)) == 600);
    /* a long word after short ones: the open line ends, the word starts the next */
    snprintf(a, sizeof(a), "ab cd ");
    memset(a + 6, 'X', 100); a[106] = 0;
    run(a, 276, 64);
    CHECK(!strcmp(got[0], "ab cd") && lines_fit(276) == 0);
    without_spaces(a, want);
    squeeze(have, sizeof(have));
    CHECK(!strcmp(have, want));
    /* Latin-1 / high bytes, signed char trap: widths and copies take them as bytes */
    snprintf(a, sizeof(a), "caf\xe9 cr\xe8me \xff\xfe\xfd na\xefve \xa0 end");
    run(a, 100, 64);
    CHECK(got_n >= 1);
    without_spaces(a, want);
    squeeze(have, sizeof(have));
    CHECK(!strcmp(have, want));
    /* a width smaller than one glyph: one byte a line, still terminates */
    CHECK(run("abc", 3, 64) == 3);
    printf("menu_wrap_test: ok\n");
    return 0;
}
