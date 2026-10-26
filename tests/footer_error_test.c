/* A load failure on the title (her a30_a boot, 2026-10-25: "Level a30_a failed: Out of RAM: render buffers 11 K..."): the footer shows the whole text, wrapped over two
 * lines, never cut with "..."; a short error keeps its one line beside the version. A recording sink with the real font widths of an 8 px face. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "menu.h"
#include "menu_draw.h"

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "footer_error check failed at line %d: %s\n", __LINE__, #c); return 2; } } while (0)

static char shown[8][160];
static int shown_y[8], shown_n;
static void s_rect(void *u, int x, int y, int w, int h, uint32_t argb) { (void)u; (void)x; (void)y; (void)w; (void)h; (void)argb; }
static void s_text(void *u, mw_font_t f, int x, int b, const char *s, uint32_t argb, int pct) {
    (void)u; (void)f; (void)x; (void)argb; (void)pct;
    if (b >= 430 && shown_n < 8) { snprintf(shown[shown_n], sizeof(shown[0]), "%s", s); shown_y[shown_n++] = b; }
}
static int s_width(void *u, mw_font_t f, const char *s, int pct) { (void)u; (void)f; return (int)strlen(s) * 8 * pct / 100; }
static const char *section_name(unsigned s) { return s ? "FINAL" : "BEGINNING"; }

static int draw(const char *error, char out[512]) {
    mw_sink_t sink = { NULL, s_rect, s_text, s_width, NULL };
    static menu_t m;
    menu_init(&m);
    m.page = PAGE_TITLE;
    menu_draw_info_t info = { 1, 0, 0, 1, 1, 0, 1000, "v0.3.11 build 598 37f61ba-sh4dow-review", "", error, section_name };
    shown_n = 0;
    if (menu_draw_page(&sink, &m, &info) != 1) return 0;
    out[0] = 0;
    for (int i = 0; i < shown_n; i++) { strcat(out, shown[i]); strcat(out, "|"); }
    return 1;
}

int main(void) {
    char out[512];
    const char *full = "Level a30_a failed: Out of RAM: render buffers 11 KB free, 283 KB needed";
    CHECK(draw(full, out));
    CHECK(!strstr(out, "..."));                                              /* never cut */
    CHECK(strstr(out, "11 KB free") && strstr(out, "283 KB needed") && strstr(out, "v0.3.11 build 598"));
    int error_lines = 0, max_y = 0;
    for (int i = 0; i < shown_n; i++) { if (strstr(shown[i], "Level") || strstr(shown[i], "KB") || strstr(shown[i], "RAM") || strstr(shown[i], "needed")) error_lines++; if (shown_y[i] > max_y) max_y = shown_y[i]; }
    CHECK(error_lines >= 1 && max_y <= 456);                                  /* the whole text on one full-width line inside the action safe line (the one beside the version cut it) */
    CHECK(draw("Level a30_a failed: Out of RAM: render buffers 11 KB free, 283 KB needed (the shadow proxies and the cards took the rest of the heap)", out));
    CHECK(!strstr(out, "...") && strstr(out, "283 KB") && strstr(out, "heap)"));   /* longer than a line: wrapped, still whole */
    CHECK(draw("NO DISC", out) && strstr(out, "NO DISC") && strstr(out, "v0.3.11 build 598"));   /* a short error: one line beside the version, as before */
    printf("footer_error_test: ok\n");
    return 0;
}
