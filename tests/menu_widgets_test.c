#include <stdio.h>
#include <string.h>
#include "menu_widgets.h"

#define CHECK(condition) do { \
    if (!(condition)) { \
        fprintf(stderr, "menu_widgets check failed at line %d: %s\n", __LINE__, #condition); \
        return 2; \
    } \
} while (0)

/* A fake sink: 8 px a character, records what was drawn. */
typedef struct { int x, y, w, h; uint32_t argb; } rect_t;
static rect_t rects[512];
static int rect_count;
static char texts[64][64];
static int text_x[64], text_y[64], text_count;

static void fake_rect(void *u, int x, int y, int w, int h, uint32_t argb) {
    (void)u;
    if (rect_count < 512) rects[rect_count++] = (rect_t){ x, y, w, h, argb };
}
static void fake_text(void *u, mw_font_t f, int x, int baseline, const char *s, uint32_t argb, int scale) {
    (void)u; (void)f; (void)argb; (void)scale;
    if (text_count < 64) { snprintf(texts[text_count], 64, "%s", s); text_x[text_count] = x; text_y[text_count++] = baseline; }
}
static int fake_width(void *u, mw_font_t f, const char *s, int scale) { (void)u; (void)f; return (int)strlen(s) * 8 * scale / 100; }
static const mw_sink_t sink = { 0, fake_rect, fake_text, fake_width, 0, NULL, NULL, NULL };
static void reset(void) { rect_count = text_count = 0; }

static int inside(const rect_t *r) { return r->x >= 0 && r->y >= 0 && r->x + r->w <= 640 && r->y + r->h <= 480 && r->w > 0 && r->h > 0; }

int main(void) {
    /* tab window: the selection is always inside, the window fits, and it grows both ways */
    const int widths[5] = { 56, 40, 60, 100, 54 };
    for (int sel = 0; sel < 5; sel++) {
        int lo, hi;
        mw_tab_window(widths, 5, sel, 208, 14, &lo, &hi);
        CHECK(lo <= sel && sel <= hi);
        int used = 0;
        for (int i = lo; i <= hi; i++) used += widths[i] + (i > lo ? 14 : 0);
        CHECK(used <= 208);
    }
    int lo, hi;
    mw_tab_window(widths, 5, 2, 1000, 14, &lo, &hi);
    CHECK(lo == 0 && hi == 4);
    mw_tab_window(widths, 5, 3, 10, 14, &lo, &hi);   /* nothing fits: the selected tab alone */
    CHECK(lo == 3 && hi == 3);

    /* the strip: chevrons only at the edges that hide tabs */
    static const char *const names[5] = { "DISPLAY", "WORLD", "OBJECTS", "REFLECTIONS", "EFFECTS" };
    reset();
    mw_draw_tabs(&sink, names, 5, 2, 40, 272, 110, &lo, &hi);
    CHECK(lo > 0 && hi < 4);
    int left_chevron = 0, right_chevron = 0;
    for (int i = 0; i < rect_count; i++) {
        CHECK(inside(&rects[i]));
        if (rects[i].argb == MW_ACCENT && rects[i].w == 1 && rects[i].x < 46) left_chevron++;
        if (rects[i].argb == MW_ACCENT && rects[i].w == 1 && rects[i].x >= 267) right_chevron++;
    }
    CHECK(left_chevron == 5 && right_chevron == 5);
    for (int i = 0; i < text_count; i++) CHECK(text_x[i] + 8 * (int)strlen(texts[i]) <= 272);
    reset();
    mw_draw_tabs(&sink, names, 5, 0, 40, 640, 110, &lo, &hi);   /* wide: all five, no chevron */
    CHECK(lo == 0 && hi == 4);
    for (int i = 0; i < rect_count; i++) CHECK(rects[i].w != 1);

    /* scrollbar: layout, thumb at the ends, drag mapping round trip, hit tests, nothing drawn when nothing hides */
    mw_scrollbar_t bar;
    for (int total = 2; total <= 20; total++)
        for (int visible = 1; visible < total; visible++)
            for (int first = 0; first <= total - visible; first++) {
                mw_scrollbar_layout(&bar, 300, 150, 200, first, visible, total);
                CHECK(bar.thumb_y >= bar.y && bar.thumb_y + bar.thumb_h <= bar.y + bar.h);
                CHECK(bar.thumb_h >= 14 || bar.thumb_h == bar.h);
                CHECK(bar.more_up == (first > 0) && bar.more_down == (first + visible < total));
                CHECK(mw_scrollbar_first_at(&bar, bar.thumb_y + bar.thumb_h / 2) == first);
                CHECK(mw_scrollbar_hit(&bar, 301, bar.thumb_y + bar.thumb_h / 2) == MW_HIT_THUMB);
            }
    mw_scrollbar_layout(&bar, 300, 150, 200, 3, 9, 17);
    CHECK(mw_scrollbar_hit(&bar, 301, 140) == MW_HIT_UP);
    CHECK(mw_scrollbar_hit(&bar, 301, 357) == MW_HIT_DOWN);
    CHECK(mw_scrollbar_hit(&bar, 100, 200) == MW_HIT_NONE);
    CHECK(mw_scrollbar_hit(&bar, 301, bar.y + bar.h - 1) == MW_HIT_TRACK);
    CHECK(mw_scrollbar_first_at(&bar, -50) == 0 && mw_scrollbar_first_at(&bar, 5000) == 17 - 9);
    reset();
    mw_scrollbar_draw(&sink, &bar);
    CHECK(rect_count > 2);
    for (int i = 0; i < rect_count; i++) CHECK(inside(&rects[i]));
    mw_scrollbar_layout(&bar, 300, 150, 200, 0, 5, 5);
    reset();
    mw_scrollbar_draw(&sink, &bar);
    CHECK(rect_count == 0 && mw_scrollbar_hit(&bar, 301, 200) == MW_HIT_NONE);

    /* window_first: centred and clamped */
    CHECK(mw_window_first(0, 9, 17) == 0 && mw_window_first(8, 9, 17) == 4 && mw_window_first(16, 9, 17) == 8 && mw_window_first(3, 9, 6) == 0);

    /* chevrons: 5 pieces each way, inside their box */
    for (int dir = MW_LEFT; dir <= MW_DOWN; dir++) {
        reset();
        mw_chevron(&sink, 100, 100, 10, (mw_dir_t)dir, MW_ACCENT);
        CHECK(rect_count == 5);
        for (int i = 0; i < 5; i++) CHECK(rects[i].x >= 100 && rects[i].x + rects[i].w <= 110 && rects[i].y >= 100 && rects[i].y + rects[i].h <= 110);
    }

    /* help strip: the four hints of the widest page (VIDEO) stay inside the title safe width */
    static const mw_hint_t video[4] = { { MW_BTN_L, "TAB" }, { MW_BTN_R, "TAB" }, { MW_BTN_LEFTRIGHT, "ADJUST" }, { MW_BTN_B, "BACK" } };
    reset();
    mw_help_strip(&sink, video, 4, 40, 604, 444, 416, 640);
    for (int i = 0; i < rect_count; i++) CHECK(inside(&rects[i]));
    for (int i = 0; i < text_count; i++) CHECK(text_x[i] + 8 * (int)strlen(texts[i]) <= 604);
    CHECK(rects[0].w == 640 && rects[0].y == 416);
    CHECK(mw_chip_width(&sink, MW_BTN_A) == 16 && mw_chip_width(&sink, MW_BTN_START) == 48);
    /* KEYBOARD + MOUSE (user 2026-10-24): the pad's discs become grey plates with the key's name, the START box's shape */
    mw_set_keyboard_keys(1);
    CHECK(mw_keyboard_keys() && !strcmp(mw_button_label(MW_BTN_A), "ENTER") && !strcmp(mw_button_label(MW_BTN_B), "ESC") && !strcmp(mw_button_label(MW_BTN_L), "Q") && !strcmp(mw_button_label(MW_BTN_R), "E"));
    CHECK(mw_chip_width(&sink, MW_BTN_A) > 16 && mw_chip_width(&sink, MW_BTN_A) == mw_chip_width(&sink, MW_BTN_START));   /* a plate, wider than the disc; ENTER on both */
    reset();
    mw_chip(&sink, MW_BTN_B, 40, 100);
    CHECK(rect_count == 2 && rects[1].h == 1 && rects[1].argb == 0xff96a0afu && text_count == 1 && !strcmp(texts[0], "ESC"));   /* the plate and its grey top edge, no disc rows */
    mw_set_keyboard_keys(0);
    CHECK(!mw_keyboard_keys() && mw_chip_width(&sink, MW_BTN_A) == 16 && !strcmp(mw_button_label(MW_BTN_A), "A"));

    /* wrap: widths respected, a word wider than the line gets its own line, the line cap holds */
    reset();
    int n = mw_wrap(&sink, MW_FONT_SMALL, 10, 100, "Halo's high models while the budget lasts. More CPU. Marines: next load.", MW_BODY, 200, 16, 5, 100);
    CHECK(n == text_count && n >= 3 && n <= 5);
    for (int i = 0; i < text_count; i++) CHECK(8 * (int)strlen(texts[i]) <= 200 && text_y[i] == 100 + i * 16);
    CHECK(mw_wrap_lines(&sink, MW_FONT_SMALL, "Halo's high models while the budget lasts. More CPU. Marines: next load.", 200, 100) == n);
    reset();
    n = mw_wrap(&sink, MW_FONT_SMALL, 0, 0, "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA B", MW_BODY, 100, 16, 5, 100);
    /* a word wider than the line is broken hard at the width (7238bd8): 36 x 8 px at 100 px = 12 bytes a line, nothing lost, then the next word */
    CHECK(n == 4 && n == text_count && strlen(texts[0]) == 12 && strlen(texts[1]) == 12 && strlen(texts[2]) == 12 && !strcmp(texts[3], "B"));
    for (int i = 0; i < text_count; i++) CHECK(8 * (int)strlen(texts[i]) <= 100);
    reset();
    CHECK(mw_wrap(&sink, MW_FONT_SMALL, 0, 0, "one two three four five six seven eight nine ten", MW_BODY, 80, 16, 2, 100) == 2);
    CHECK(mw_wrap_lines(&sink, MW_FONT_SMALL, "", 100, 100) == 0);

    /* right aligned text and surfaces */
    reset();
    mw_text_right(&sink, MW_FONT_ITEM, 600, 200, "HIGH", MW_WHITE, 100);
    CHECK(text_x[0] == 600 - 32);
    mw_selected_bar(&sink, 30, 100, 244, 25, 99);
    mw_card(&sink, 300, 96, 304, 300);
    CHECK(rect_count == 4 && (rects[0].argb >> 24) <= 0x50);

    printf("menu_widgets_test: ok\n");
    return 0;
}
