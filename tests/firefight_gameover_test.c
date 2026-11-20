/* Host: gcc -std=gnu17 -O2 -Wall -Wextra -Werror -Isrc tests/firefight_gameover_test.c src/menu_widgets.c -lm
 * The all-dead screen's buttons (src/firefight_gameover.h): RETRY and MAIN MENU, the half second, the held buttons, the choice, and the draw with a recording sink. */
#include <stdio.h>
#include <string.h>
#include "firefight_gameover.h"

static int failures;
#define CHECK(c, ...) do { if (!(c)) { failures++; printf("FAIL: " __VA_ARGS__); puts(""); } } while (0)

typedef struct { int x, y, w, h; } rect_t;
static rect_t rects[64]; static int rect_count;
static char texts[32][64]; static int text_count;
static void rec_rect(void *u, int x, int y, int w, int h, uint32_t argb) { (void)u; (void)argb; if (rect_count < 64) rects[rect_count++] = (rect_t){ x, y, w, h }; }
static int rec_width(void *u, mw_font_t f, const char *s, int pct) { (void)u; (void)f; return (int)strlen(s) * 8 * pct / 100; }
static void rec_text(void *u, mw_font_t f, int x, int b, const char *s, uint32_t argb, int pct) { (void)u; (void)f; (void)x; (void)b; (void)argb; (void)pct; if (text_count < 32) snprintf(texts[text_count++], 64, "%s", s); }
static const mw_sink_t sink = { NULL, rec_rect, rec_text, rec_width, NULL, NULL, NULL, NULL };
static int said(const char *s) { for (int i = 0; i < text_count; i++) if (!strcmp(texts[i], s)) return 1; return 0; }

static int run(ffgo_t *g, float seconds, int a, int b, unsigned nav) {
    int r = FFGO_NONE;
    for (int i = 0; i < (int)(seconds * 30.0f + 0.5f) && r == FFGO_NONE; i++) r = ffgo_update(g, 1.0f / 30.0f, a, b, nav);
    return r;
}

int main(void) {
    ffgo_t g;
    /* nothing counts in the first half second */
    ffgo_open(&g, 0, 0, 0);
    CHECK(run(&g, 0.4f, 1, 0, 0) == FFGO_NONE, "A before 0.5 s does nothing");
    CHECK(g.sel == 0, "RETRY is the first choice");
    /* a button held when it opened is no press; releasing and pressing again is */
    ffgo_open(&g, 1, 0, 0);
    CHECK(run(&g, 1.0f, 1, 0, 0) == FFGO_NONE, "A held from before the screen is no press");
    CHECK(run(&g, 0.1f, 0, 0, 0) == FFGO_NONE, "released");
    CHECK(run(&g, 0.1f, 1, 0, 0) == FFGO_RETRY, "A on RETRY");
    /* the choice: RIGHT -> MAIN MENU, LEFT -> RETRY, A confirms the highlighted one */
    ffgo_open(&g, 0, 0, 0);
    run(&g, 0.6f, 0, 0, 0);
    ffgo_update(&g, 1.0f / 30.0f, 0, 0, FFGO_NAV_RIGHT);
    CHECK(g.sel == 1, "RIGHT picks MAIN MENU");
    CHECK(ffgo_update(&g, 1.0f / 30.0f, 1, 0, 0) == FFGO_MENU, "A on MAIN MENU");
    ffgo_open(&g, 0, 0, 0);
    run(&g, 0.6f, 0, 0, 0);
    ffgo_update(&g, 1.0f / 30.0f, 0, 0, FFGO_NAV_DOWN);
    ffgo_update(&g, 1.0f / 30.0f, 0, 0, 0);
    ffgo_update(&g, 1.0f / 30.0f, 0, 0, FFGO_NAV_UP);
    CHECK(g.sel == 0, "DOWN then UP is back on RETRY");
    /* B is MAIN MENU whatever is highlighted */
    ffgo_open(&g, 0, 0, 0);
    run(&g, 0.6f, 0, 0, 0);
    CHECK(ffgo_update(&g, 1.0f / 30.0f, 0, 1, 0) == FFGO_MENU, "B = MAIN MENU");
    /* a held direction at the opening does not move the choice until it is released and pressed */
    ffgo_open(&g, 0, 0, FFGO_NAV_RIGHT);
    run(&g, 0.6f, 0, 0, FFGO_NAV_RIGHT);
    CHECK(g.sel == 0, "a held RIGHT from before is no press");
    /* the draw: both buttons, the highlighted one has the bar, the hint line */
    ffgo_open(&g, 0, 0, 0);
    rect_count = text_count = 0;
    ffgo_draw(&sink, &g);
    CHECK(said("RETRY") && said("OUTPOST MENU") && rect_count >= 1, "both buttons and a selection bar are drawn");
    for (int i = 0; i < rect_count; i++) CHECK(rects[i].y >= 400 && rects[i].y + rects[i].h <= 480 && rects[i].x >= 0 && rects[i].x + rects[i].w <= 640, "bar %d inside the screen under the cards (%d %d %d %d)", i, rects[i].x, rects[i].y, rects[i].w, rects[i].h);
    printf("firefight_gameover_test: %s\n", failures ? "FAILED" : "ok");
    return failures != 0;
}
