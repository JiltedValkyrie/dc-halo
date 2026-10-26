/* tests/footer_error_test <fonts.pak>: a load failure on the title (her a30_a boot, 2026-10-25: "Level a30_a failed: Out of RAM: render buffers 11 K...") shows its whole text, wrapped over at most two
 * lines inside the action safe line, never cut with "...", while the page's own hint (HALO: DREAMCAST EVOLVED, or CONNECT DREAMCAST CONTROLLER with no pad) and the version stay; an error that fits the one
 * line beside the version keeps it. The sink measures with the real fonts (font.h), as the game and menu_overlap_test do. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "font.h"
#include "menu.h"
#include "menu_draw.h"

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "footer_error check failed at line %d: %s\n", __LINE__, #c); return 2; } } while (0)

static const font_id_t font_of[3] = { FONT_INTERSTATE, FONT_LARGE, FONT_SMALL };
typedef struct { int x, w, base; char text[200]; } shown_t;
static shown_t shown[64];
static int shown_n;
static void s_rect(void *u, int x, int y, int w, int h, uint32_t argb) { (void)u; (void)x; (void)y; (void)w; (void)h; (void)argb; }
static int s_width(void *u, mw_font_t f, const char *s, int pct) { (void)u; return font_width_scaled(font_of[f], s, pct); }
static void s_text(void *u, mw_font_t f, int x, int b, const char *s, uint32_t argb, int pct) {
    (void)argb;
    if (b >= 430 && shown_n < 64) { shown_t *t = &shown[shown_n++]; t->x = x; t->base = b; t->w = s_width(u, f, s, pct); snprintf(t->text, sizeof(t->text), "%s", s); }
}
static const char *section_name(unsigned s) { return s ? "FINAL" : "BEGINNING"; }
static const char *const version = "v0.3.11 build 598 37f61ba-sh4dow-review";

static void draw(const char *error, int controller) {
    mw_sink_t sink = { NULL, s_rect, s_text, s_width, NULL };
    static menu_t m;
    menu_init(&m);
    m.page = PAGE_TITLE;
    menu_draw_info_t info = { controller, 0, 0, 1, 1, 0, 1000, version, "", error, section_name };
    shown_n = 0;
    menu_draw_page(&sink, &m, &info);
}
static const shown_t *find(const char *needle) {
    for (int i = 0; i < shown_n; i++) if (strstr(shown[i].text, needle)) return &shown[i];
    return NULL;
}
static int lines_at(int base_min) {
    int n = 0;
    for (int i = 0; i < shown_n; i++) if (shown[i].base >= base_min && shown[i].x == 40) n++;
    return n;
}

int main(int argc, char **argv) {
    if (argc < 2 || font_load(argv[1]) != 0) { fprintf(stderr, "usage: footer_error_test fonts.pak\n"); return 2; }
    const char *full = "Level a30_a failed: Out of RAM: render buffers 11 KB free, 283 KB needed";
    for (int pad = 0; pad < 2; pad++) {
        draw(full, pad);
        CHECK(find("11 KB free, 283 KB needed") && find(version));                      /* the numbers that were lost, and the version */
        CHECK(!find("..."));                                                              /* never cut */
        const char *hint = pad ? "DREAMCAST EVOLVED" : "CONNECT DREAMCAST CONTROLLER";
        CHECK(find(hint));                                                                /* the page's own line stays */
        for (int i = 0; i < shown_n; i++) CHECK(shown[i].base <= 456 && shown[i].x + shown[i].w <= 605);
        const shown_t *plain = find(hint), *ver = find(version);
        CHECK(plain->x + plain->w < ver->x);                                              /* the hint and the version side by side, not over each other */
    }
    /* longer than a line: two lines, whole */
    const char *two = "Level a30_a failed: Out of RAM: render buffers 11 KB free, 283 KB needed after the shadow proxies and the cards took the rest of the heap";
    draw(two, 1);
    CHECK(!find("...") && find("heap") && lines_at(445) == 2);
    /* longer than two lines even at 80 %: it ends on a whole word, no "...", and stays inside the safe line */
    char huge[800];
    huge[0] = 0;
    for (int i = 0; i < 12; i++) strcat(huge, "Level a30_a failed: Out of RAM: render buffers 11 KB free. ");
    draw(huge, 1);
    CHECK(!find("...") && lines_at(445) == 2);
    for (int i = 0; i < shown_n; i++) CHECK(shown[i].base <= 456);
    /* one unbreakable word (no space at all): broken hard at the width over two lines, never "..." */
    char word[300];
    memset(word, 'W', 200); word[200] = 0;
    draw(word, 1);
    CHECK(!find("...") && lines_at(445) == 2);
    for (int i = 0; i < shown_n; i++) CHECK(shown[i].base <= 456 && shown[i].x + shown[i].w <= 605);
    /* a short error keeps its one line beside the version */
    draw("NO DISC", 1);
    CHECK(find("NO DISC") && find(version) && find("NO DISC")->base == 454 && find(version)->base == 454);
    printf("footer_error_test: ok\n");
    return 0;
}
