/* tests/menu_layout_test <fonts.pak>: the list + card layout rules with the real fonts, measured on what the pages draw (a recording sink):
 *  - a list row is ONE line (pass 2, Gouache 2026-11-03): the label whole, the value right aligned beside it, shrunk (to VALUE_FLOOR) then shortened to fit, in EVERY
 *    state (OBJECT SHADOWS: all seven); the window of mixed height rows keeps the selected row whole;
 *  - the chips of the card are ONE row, or TWO when one would shrink them, inside the card's inner width, on every row of every VIDEO tab at every preset, at 640 x 480 and 768 x 480 WIDE;
 *  - the vertical centring: chevrons, chips and the selected bar sit within 1 pixel of the middle of the CAPITALS of their text (measured on the font's own glyphs). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "font.h"
#include "menu.h"
#include "menu_draw.h"
#include "video_costs.h"
#define PAGE_ACCENT (mw_wash_theme->accent)   /* the last page's accent (FEET FIRST pass 1: paper; DOSSIER steel) */

#define CHECK(condition) do { \
    if (!(condition)) { \
        fprintf(stderr, "menu_layout check failed at line %d (%s): %s\n", __LINE__, g_what, #condition); \
        return 2; \
    } \
} while (0)

static char g_what[160] = "";
static int n_chips_checked, n_chevrons_checked, n_bars_checked;
static double worst_dev;
static const font_id_t font_of[3] = { FONT_INTERSTATE, FONT_LARGE, FONT_SMALL };

typedef struct { int x, y, w, h; uint32_t argb; } rect_t;
typedef struct { mw_font_t font; int x, base, pct, width; char text[96]; uint32_t argb; } text_t;
static rect_t rects[1024]; static int rect_count;
static text_t texts[512]; static int text_count;
static rect_t glow; static int glow_on;

static void rec_rect(void *u, int x, int y, int w, int h, uint32_t argb) { (void)u; if (rect_count < 1024) rects[rect_count++] = (rect_t){ x, y, w, h, argb }; }
static int rec_width(void *u, mw_font_t f, const char *s, int pct) { (void)u; return font_width_scaled(font_of[f], s, pct); }
static void rec_text(void *u, mw_font_t f, int x, int b, const char *s, uint32_t argb, int pct) {
    (void)u;
    if (text_count < 512) {
        text_t *t = &texts[text_count++];
        t->font = f; t->x = x; t->base = b; t->pct = pct; t->argb = argb; t->width = rec_width(NULL, f, s, pct);
        snprintf(t->text, sizeof(t->text), "%s", s);
    }
}
static void rec_glow(void *u, int x, int y, int w, int h) { (void)u; glow = (rect_t){ x, y, w, h, 0 }; glow_on = 1; }
static const mw_sink_t sink = { NULL, rec_rect, rec_text, rec_width, rec_glow, NULL, NULL, NULL };
static const char *section_name(unsigned s) { return s == 0 ? "BEGINNING" : "FINAL"; }

static void draw(const menu_t *m) {
    menu_draw_info_t info = { 1, 0, 0, 1, 1, 0, 1000, "v0.5.5 Build 999 Debug Mode (abcdef0-dirty)", "", section_name, 0 };   /* F-MP-VERSION: the widest short lines ("v0.55 b999", "MP 0.15 b999", title "v0.55 b999  MP 0.15") drawn and checked on every page */
    rect_count = text_count = glow_on = 0;
    menu_draw_page(&sink, m, &info);
}

/* the real capital: the ink rows of 'H' (not the glyph tile, INTERSTATE's has padding), top and bottom relative to the baseline, at a scale */
static void cap_of(mw_font_t f, int pct, double *top, double *bottom) {
    const uint8_t *atlas;
    int aw;
    const font_glyph_t *g = font_glyph(font_of[f], 'H', &atlas, &aw);
    int first = -1, last = -1;
    for (int row = 0; row < g->h; row++) {
        int ink = 0;
        for (int col = 0; col < g->w; col++) if (atlas[(g->y + row) * aw + g->x + col] > 100) ink = 1;
        if (ink) { if (first < 0) first = row; last = row; }
    }
    *top = (double)(first - g->origin_y) * pct / 100.0;           /* above the baseline: negative */
    *bottom = (double)(last + 1 - g->origin_y) * pct / 100.0;
}
static double cap_centre(const text_t *t) { double a, b; cap_of(t->font, t->pct, &a, &b); return t->base + (a + b) / 2.0; }
static double fabs_(double v) { return v < 0 ? -v : v; }

static const text_t *find_text(const char *s) {
    for (int i = 0; i < text_count; i++) if (!strcmp(texts[i].text, s)) return &texts[i];
    return NULL;
}

int main(int argc, char **argv) {
    menu_dev_image = 1;   /* the dev images' DEBUG / COMPARE / TOOLS tabs are laid out too (2026-10-27) */
    if (argc < 2 || font_load(argv[1]) != 0) { fprintf(stderr, "usage: menu_layout_test fonts.pak\n"); return 2; }
    static menu_t m;

    /* The largest saved score keeps every digit at the first and last rank. */
    for (int row = 0; row < FFR_MAX; row += FFR_MAX - 1) {
        menu_init(&m);
        m.page = PAGE_FF_SCORES; m.ff_table.count = FFR_MAX; m.ff_score_row = row;
        m.ff_table.e[row].score = UINT32_MAX;
        strcpy(g_what, "maximum score and rank");
        draw(&m);
        CHECK(find_text(row ? "#16 4294967295" : "#1 4294967295") || find_text(row ? "#16  4294967295" : "#1  4294967295") || find_text("4294967295"));   /* mw_wrap folds separator spaces; the panel card keeps them */
    }

    /* --- mw_list_window: rows of mixed heights, the selected one always whole */
    {
        int heights[10] = { 28, 44, 28, 44, 28, 28, 44, 28, 28, 28 }, first, shown;
        mw_list_window(heights, 10, 0, 1000, &first, &shown);
        CHECK(first == 0 && shown == 10);
        for (int sel = 0; sel < 10; sel++) {
            mw_list_window(heights, 10, sel, 150, &first, &shown);
            int used = 0;
            for (int i = first; i < first + shown; i++) used += heights[i];
            CHECK(used <= 150 && sel >= first && sel < first + shown && shown >= 2);
            if (sel > 0 && sel < 9) CHECK(first > 0 || shown + first < 10 || sel == 0);   /* a window that is not all of it */
        }
        mw_list_window(heights, 10, 7, 90, &first, &shown);
        CHECK(7 >= first && 7 < first + shown);
    }

    /* --- OBJECT SHADOWS: one line in all eight states, the label whole, the value beside it inside the list column (pass 2: never a second line; CHAO / ROCKFORT were ITALIAN / FOGGY HILL, YOKOSUKA appended: her 2026-11-03) */
    static const int shadow_values[8] = { 0, VIDEO_SHADOW_ITALIAN, VIDEO_SHADOW_FAIRY, VIDEO_SHADOW_MAP, VIDEO_SHADOW_HIGH, VIDEO_SHADOW_FOGGY_HILL, VIDEO_SHADOW_FOGGY_HILL_HIGH, VIDEO_SHADOW_WORLD_SERIES };   /* YOKOSUKA retired 2026-11-27, CALIBUR is SH4DOW MAP */
    static const char *const shadow_text[8] = { "OFF", "CHAO", "FAIRY", "SHADOW MAP LOW", "SHADOW MAP HIGH", "ROCKFORT LOW", "ROCKFORT HIGH", "WORLD SERIES" };
    int shadows_row = -1;
    for (int r = 0; r < video_tab_row_count[VIDEO_TAB_OBJECTS]; r++) if (video_tab_rows[VIDEO_TAB_OBJECTS][r] == VROW_OBJECT_SHADOWS) shadows_row = r;
    CHECK(shadows_row >= 0);
    for (int wide = 0; wide < 2; wide++)
        for (int k = 0; k < 8; k++) {
            menu_init(&m);
            m.page = PAGE_VIDEO; m.video_tab = VIDEO_TAB_OBJECTS; m.video_row = shadows_row; m.video.object_shadows = shadow_values[k];
            if (wide) m.video.res_index = VIDEO_RES_WIDE;
            snprintf(g_what, sizeof(g_what), "shadows %d wide %d", k, wide);
            draw(&m);
            const text_t *label = find_text("SHADOWS");
            CHECK(label);
            { int in_card = 0; for (int i = 0; i < text_count; i++) if (strstr(texts[i].text, shadow_text[k])) in_card = 1; CHECK(in_card); }   /* UI-11: no card, the value on the row between "< >" */
            int beside = 0;
            for (int i = 0; i < text_count; i++) {
                const text_t *t = &texts[i];
                if (t->x >= MD_CARD_X - 10 || t == label) continue;
                CHECK(t->base != label->base + 16);                                               /* never a second line */
                if (t->base != label->base) continue;
                CHECK(t->x >= label->x + label->width && t->x + t->width <= MD_LIST_X + MD_LIST_W && t->pct >= 75 && !strstr(t->text, "..."));   /* beside the whole label, inside the column, whole (Gouache 2026-12-01: the value gives way to 75 %, never cut) */
                beside++;
            }
            CHECK(beside == 1);
            { const text_t *armour = find_text("ARMOUR DETAIL"); CHECK(armour && armour->pct == label->pct && armour->width > 0); }   /* every label at the page's one size, OBJECT SHADOWS too (Gouache 2026-12-01) */
        }
    menu_init(&m);
    m.page = PAGE_VIDEO; m.video_tab = VIDEO_TAB_OBJECTS; m.video_row = 4;   /* ARMOUR DETAIL (OFF / ON): every value fits: one line */
    strcpy(g_what, "object detail");
    draw(&m);
    {
        const text_t *label = find_text("ARMOUR DETAIL");
        CHECK(label);
        int beside = 0;
        for (int i = 0; i < text_count; i++) if (texts[i].x < MD_CARD_X - 10 && texts[i].base == label->base && texts[i].x > label->x + label->width) beside = 1;
        CHECK(beside);
    }

    /* --- every VIDEO row at every preset, 4:3 and WIDE: one row of chips inside the card, the chevrons and chips centred, lists inside their column */
    int worst_scale = 100, rows_checked = 0;
    for (int wide = 0; wide < 2; wide++)
        for (int preset = 0; preset <= VIDEO_PRESETS; preset++)
            for (int tab = 0; tab < VIDEO_TABS_ALL; tab++)
                for (int row = 0; row < video_tab_row_count[tab]; row++) {
                    menu_init(&m);
                    m.page = PAGE_VIDEO; m.video_tab = tab; m.video_row = row;
                    if (preset < VIDEO_PRESETS) video_apply_preset(&m.video, preset);
                    if (wide) m.video.res_index = VIDEO_RES_WIDE;
                    snprintf(g_what, sizeof(g_what), "video wide %d preset %d tab %d row %d", wide, preset, tab, row);
                    draw(&m);
                    rows_checked++;
                    /* chips: rects in the card area under the value line, coloured as chips */
                    int chip_y = -1, chip_y2 = -1, chips = 0;
                    for (int i = 0; i < rect_count; i++) {
                        const rect_t *r = &rects[i];
                        if ((r->argb == PAGE_ACCENT || r->argb == 0x99324858u) && r->x >= MD_CARD_X - 1 && r->h >= 12 && r->h <= 18 && r->w > 8) {
                            if (chip_y < 0) chip_y = r->y;
                            else if (r->y != chip_y && chip_y2 < 0) chip_y2 = r->y;
                            CHECK(r->y == chip_y || r->y == chip_y2);                           /* at most two rows */
                            CHECK(r->x >= MD_CARD_X && r->x + r->w <= MD_CARD_R);                /* inside the card's inner width */
                            chips++;
                            /* the text inside it is centred on its capitals within 1 px */
                            for (int j = 0; j < text_count; j++) {
                                const text_t *t = &texts[j];
                                if (t->font == MW_FONT_SMALL && t->x >= r->x && t->x + t->width <= r->x + r->w && t->base > r->y && t->base < r->y + r->h + 4) {
                                    CHECK(fabs_(cap_centre(t) - (r->y + r->h / 2.0)) <= 1.01);
                                    n_chips_checked++;
                                    if (fabs_(cap_centre(t) - (r->y + r->h / 2.0)) > worst_dev) worst_dev = fabs_(cap_centre(t) - (r->y + r->h / 2.0));
                                    if (t->pct < worst_scale) worst_scale = t->pct;
                                }
                            }
                        }
                    }
                    (void)chips;
                    /* the value's chevrons: two of them, at the same y, centred on the value's capitals */
                    const text_t *value = NULL;
                    for (int i = 0; i < text_count; i++) if (texts[i].x >= MD_CARD_X + 10 && texts[i].x <= MD_CARD_X + 20 && texts[i].argb == MW_WHITE) { value = &texts[i]; break; }
                    if (value) {
                        int top[2] = { 9999, 9999 }, bottom[2] = { -1, -1 };
                        for (int i = 0; i < rect_count; i++) {
                            const rect_t *r = &rects[i];
                            if (r->argb != PAGE_ACCENT || r->w != 1 || r->y < value->base - 30 || r->y > value->base + 12) continue;
                            const int side = r->x < MD_CARD_X + 8 ? 0 : r->x >= MD_CARD_R - 10 ? 1 : -1;
                            if (side < 0) continue;
                            if (r->y < top[side]) top[side] = r->y;
                            if (r->y + r->h > bottom[side]) bottom[side] = r->y + r->h;
                        }
                        if (bottom[0] >= 0) {
                            CHECK(bottom[1] >= 0);
                            CHECK(top[0] == top[1] && bottom[0] == bottom[1]);                   /* both at the same y */
                            CHECK(fabs_((top[0] + bottom[0]) / 2.0 - cap_centre(value)) <= 1.01);   /* on the capitals' middle */
                            n_chevrons_checked++;
                            if (fabs_((top[0] + bottom[0]) / 2.0 - cap_centre(value)) > worst_dev) worst_dev = fabs_((top[0] + bottom[0]) / 2.0 - cap_centre(value));
                        }
                    }
                    /* the selected row's tick (was the slab): its middle within 1 px of the label's capitals and of the value's */
                    int slab_y0 = 1 << 30, slab_y1 = -1;
                    for (int i = 0; i < rect_count; i++) if (rects[i].x == MD_LIST_X - 14 && rects[i].w == 3 && rects[i].argb == mw_wash_theme->tick) {   /* FEET FIRST pass 1: the 3 px tick, the slab's rows */
                        if (rects[i].y < slab_y0) slab_y0 = rects[i].y;
                        if (rects[i].y + rects[i].h > slab_y1) slab_y1 = rects[i].y + rects[i].h;
                    }
                    glow = (rect_t){ 0, slab_y0, 0, slab_y1 - slab_y0, 0 };
                    if (slab_y1 > 0 && glow.h <= 36) {   /* a two-line row's slab also holds the value: centred on neither */
                        for (int i = 0; i < text_count; i++)
                            if (texts[i].font == MW_FONT_ITEM && texts[i].pct == MD_ROW_SCALE && texts[i].x == MD_LIST_X + 4 && texts[i].base >= glow.y && texts[i].base <= glow.y + glow.h)
                                { const double up = glow.y + glow.h / 2.0 - cap_centre(&texts[i]); CHECK(up >= 5.5 && up <= 7.5);   /* the mock's rows sit 6.5 px above the slab's middle */ n_bars_checked++; if (fabs_(cap_centre(&texts[i]) - (glow.y + glow.h / 2.0)) > worst_dev) worst_dev = fabs_(cap_centre(&texts[i]) - (glow.y + glow.h / 2.0)); }
                    }
                    /* UI-11: the panel's selected row is a full-width bar (x 0, 304 wide, 18 high): the label's capitals sit on its middle within 1.5 px */
                    for (int i = 0; i < rect_count; i++) {
                        const rect_t *r = &rects[i];
                        if (r->x != 0 || r->w != 304 || r->h != 18) continue;
                        for (int j = 0; j < text_count; j++) {
                            const text_t *t = &texts[j];
                            if (t->font != MW_FONT_ITEM || t->x != 16 || t->base < r->y || t->base > r->y + r->h) continue;
                            CHECK(fabs_(cap_centre(t) - (r->y + r->h / 2.0)) <= 1.5);
                            n_bars_checked++;
                        }
                    }
                    /* the list stays in its column: nothing but the scrollbar right of it, no text past the column edge */
                    for (int i = 0; i < text_count; i++)
                        if (texts[i].x < MD_CARD_X - 10 && texts[i].base > 140 && texts[i].base < 440) CHECK(texts[i].x + texts[i].width <= MD_LIST_X + MD_LIST_W - 2);
                }
    CHECK(rows_checked > 100);
    fprintf(stderr, "menu_layout: chips %d, chevron pairs %d, bars %d checked, worst centring error %.2f px\n", n_chips_checked, n_chevrons_checked, n_bars_checked, worst_dev);
    CHECK(n_bars_checked > 100);   /* UI-11: the panel has no chips or chevron pairs, its bars carry the centring check */
    fprintf(stderr, "menu_layout: %d rows checked, the narrowest chip text is drawn at %d %%\n", rows_checked, worst_scale);
    CHECK(worst_scale == 100);   /* two rows before ever shrinking the text */

    /* --- the other pages with a second line (CONTROL SCHEME, the campaign's LEVEL) and the tab strip chevrons / help chips centring */
    menu_init(&m);
    m.page = PAGE_CONTROLS; m.controls_row = 0;
    strcpy(g_what, "controls");
    draw(&m);
    {
        const text_t *label = find_text("CONTROL SCHEME");
        CHECK(label);
        int second = 0;
        for (int i = 0; i < text_count; i++) if (texts[i].x < MD_CARD_X - 10 && texts[i].base == label->base + 16) second = 1;
        { int in_card = 0; for (int i = 0; i < text_count; i++) if (texts[i].x > 100 && !strncmp(texts[i].text, controls_scheme_name(m.controls.scheme), 5)) in_card = 1; CHECK(in_card); }   /* UI-11: the short name on the row, right aligned */
        CHECK(!second);   /* selected: the long value is the card's */
    }
    for (int tab = 0; tab < VIDEO_TABS_ALL; tab++) {
        menu_init(&m);
        m.page = PAGE_VIDEO; m.video_tab = tab;
        snprintf(g_what, sizeof(g_what), "tabs %d", tab);
        draw(&m);
        const text_t *strip = find_text("DISPLAY") ? find_text("DISPLAY") : find_text("OBJECTS");
        for (int i = 0; i < rect_count && strip; i++) {
            const rect_t *r = &rects[i];
            if (r->argb == PAGE_ACCENT && r->w == 1 && r->y > 130 && r->y < 160 && r->x < MD_LIST_X + MD_LIST_W + 2) {   /* a tab strip chevron column */
                /* its column's middle is the capitals' middle of the tab text (baseline 152) */
                int lo = 9999, hi = -1;
                for (int j = 0; j < rect_count; j++) if (rects[j].argb == PAGE_ACCENT && rects[j].w == 1 && rects[j].y > 130 && rects[j].y < 160 && rects[j].x == r->x + 0) { if (rects[j].y < lo) lo = rects[j].y; if (rects[j].y + rects[j].h > hi) hi = rects[j].y + rects[j].h; }
                CHECK(fabs_((lo + hi) / 2.0 - cap_centre(strip)) <= 2.01);   /* the base column spans the full height: a 9 px chevron centred on the capitals */
            }
        }
    }

    /* --- shrink to fit: mw_text_fit never leaves its box; the longest of everything on every page stays inside it */
    {
        const char *long_text = "A LABEL WAY TOO LONG FOR ANY BOX OF THIS MENU AT ANY SIZE";
        for (int box = 60; box <= 400; box += 20) {
            rect_count = text_count = 0;
            const int w = mw_text_fit(&sink, MW_FONT_ITEM, 100, 200, long_text, MW_WHITE, box, 90, 72, 0);
            snprintf(g_what, sizeof(g_what), "fit box %d", box);
            CHECK(w <= box && text_count == 1 && texts[0].x == 100 && texts[0].width == w && texts[0].pct >= 72 && texts[0].pct <= 90);
            mw_text_fit(&sink, MW_FONT_ITEM, 500, 200, long_text, MW_WHITE, box, 90, 72, 1);
            CHECK(texts[1].x + texts[1].width == 500);                                           /* right aligned: x is the right edge */
        }
        rect_count = text_count = 0;
        mw_text_fit(&sink, MW_FONT_ITEM, 10, 200, "SHORT", MW_WHITE, 300, 90, 72, 0);
        CHECK(texts[0].pct == 90);                                                               /* a text that fits keeps its size */
        CHECK(mw_fit_scale(&sink, MW_FONT_HEADER, "CONTROL SETTINGS", 130, 150, 105) < 150);     /* the header that overran her scrim shrinks */
        for (int wide = 0; wide < 2; wide++)
            for (int page = 0; page < PAGE_SCHEME_WARN + 1; page++) {
                const int views = page == PAGE_VIDEO ? 5 * 16 : 1;
                for (int v = 0; v < views; v++) {
                    menu_init(&m);
                    m.page = (menu_page_t)page;
                    if (page == PAGE_VIDEO) { m.video_tab = v / 16; m.video_row = v % 16; if (m.video_row >= video_tab_row_count[m.video_tab]) continue; }
                    if (wide) m.video.res_index = VIDEO_RES_WIDE;
                    snprintf(g_what, sizeof(g_what), "page %d view %d wide %d", page, v, wide);
                    draw(&m);
                    for (int i = 0; i < text_count; i++) {
                        const text_t *t = &texts[i];
                        CHECK(t->x >= 0 && t->x + t->width <= 640);                                 /* on the screen */
                        if (page == PAGE_VIDEO && t->x < MD_CARD_X - 10 && t->base > 150 && t->base < 425) CHECK(t->x + t->width <= MD_LIST_X + MD_LIST_W);   /* list text inside the list column */
                        if (page == PAGE_VIDEO && t->font == MW_FONT_HEADER && t->x < MD_CARD_X - 10) CHECK(t->x + t->width <= MD_LIST_X + MD_LIST_W - 8);   /* the header inside the scrim */
                    }
                }
            }
    }
    /* --- no note loses a line (her screenshot: "4x finer visor + chrome on near enemies' armour. More CPU." stopped after "enemies'"): the words of every VIDEO row's note
     * appear, in order, in the card's texts, in both shapes and at every value of the row's neighbours; they stay above the status line */
    {
        int checked = 0, smallest = 100;
        for (int wide = 0; wide < 2; wide++)
            for (int tab = 0; tab < VIDEO_TABS_ALL; tab++)
                for (int row = 0; row < video_tab_row_count[tab]; row++) {
                    menu_init(&m);
                    m.page = PAGE_VIDEO; m.video_tab = tab; m.video_row = row;
                    if (wide) m.video.res_index = VIDEO_RES_WIDE;
                    snprintf(g_what, sizeof(g_what), "note tab %d row %d wide %d", tab, row, wide);
                    const char *note = menu_draw_video_note(&m, tab, row);
                    draw(&m);
                    char joined[2048] = "";
                    int last_base = 0;
                    for (int i = 0; i < text_count; i++) if (texts[i].x == 16 && texts[i].font == MW_FONT_SMALL && texts[i].base > 130 && texts[i].base < 442) {   /* UI-11: the note sits in the panel at x 16 above the footer rule */
                        if (strlen(joined) + strlen(texts[i].text) + 2 < sizeof(joined)) { strcat(joined, texts[i].text); strcat(joined, " "); }
                        if (texts[i].pct < smallest && strstr(note, texts[i].text)) smallest = texts[i].pct;
                    }
                    if (note[0]) {
                        char normal[512];
                        snprintf(normal, sizeof(normal), "%s ", note);
                        CHECK(strstr(joined, normal) != NULL);                                     /* every word, in order */
                        for (int i = 0; i < text_count; i++) if (texts[i].x == 16 && texts[i].base < 442 && strstr(note, texts[i].text) && texts[i].base > last_base) last_base = texts[i].base;
                        CHECK(last_base <= 442 - 4);                                             /* above the footer rule */
                    }
                    checked++;
                }
        /* OBJECT DETAIL (HALOCFG v39; two values since her rule 2026-11-15, the menu's order): every value's note stays whole and above the status line */
        for (int wide = 0; wide < 2; wide++)
            for (int ok = 0; ok < VIDEO_OBJECT_MENU; ok++) {
                const int od = video_object_order[ok];
                int row = -1;
                for (int r = 0; r < video_tab_row_count[VIDEO_TAB_OBJECTS]; r++) if (video_tab_rows[VIDEO_TAB_OBJECTS][r] == VROW_OBJECT_DETAIL) row = r;
                CHECK(row >= 0);
                menu_init(&m);
                m.page = PAGE_VIDEO; m.video_tab = VIDEO_TAB_OBJECTS; m.video_row = row; m.video.object_detail = od;
                if (wide) m.video.res_index = VIDEO_RES_WIDE;
                snprintf(g_what, sizeof(g_what), "object detail note %d wide %d", od, wide);
                const char *note = menu_draw_video_note(&m, VIDEO_TAB_OBJECTS, row);
                draw(&m);
                char joined[2048] = "", normal[512];
                int last_base = 0;
                for (int i = 0; i < text_count; i++) if (texts[i].x == 16 && texts[i].font == MW_FONT_SMALL && texts[i].base > 200 && texts[i].base < 442)
                    if (strlen(joined) + strlen(texts[i].text) + 2 < sizeof(joined)) { strcat(joined, texts[i].text); strcat(joined, " "); }
                snprintf(normal, sizeof(normal), "%s ", note);
                CHECK(note[0] && strstr(joined, normal) != NULL);
                for (int i = 0; i < text_count; i++) if (texts[i].x == 16 && texts[i].base < 442 && strstr(note, texts[i].text) && texts[i].base > last_base) last_base = texts[i].base;
                CHECK(last_base <= 442 - 4);
                checked++;
            }
        fprintf(stderr, "menu_layout: %d notes checked whole, the smallest note text is drawn at %d %%\n", checked, smallest);
    }
    /* --- FIREFIGHT: a side this disc cannot host names the disc that has it (contracts' pattern, Lead 2026-11-03); a single image and no disc say so; FIGHT and START alike */
    for (int row = 0; row < 2; row++) {
        static const char *const want[3] = { "On disc 2: START asks for it.", "Not on this image.", "Not on this disc." };
        for (int k = 0; k < 3; k++) {
            menu_init(&m);
            m.page = PAGE_FIREFIGHT; m.ff_row = row ? MENU_FF_ROW_START : 0; m.ff_side = 1;
            m.ff_sides = 1u | (k == 2 ? 0u : 2u << (MENU_FF_DISC_SHIFT + 4));   /* FLOOD here, COVENANT on disc 2 */
            m.single_image = k == 1;
            snprintf(g_what, sizeof(g_what), "firefight away row %d case %d", row, k);
            CHECK(menu_ff_side_disc(&m, 1) == (k == 2 ? 0u : 2u) && menu_ff_side_disc(&m, 0) == 0u && !menu_ff_side_ok(&m, 1));
            draw(&m);
            CHECK(find_text(want[k]));
        }
    }
    /* --- no cost pips (pass 2, Gouache 2026-11-03: the MEMORY block replaces them): no CPU / GPU / VRAM line, no caption, no 6 x 6 pip on any row of any tab */
    {
        int rows = 0;
        for (int tab = 0; tab < VIDEO_TABS_ALL; tab++)
            for (int row = 0; row < video_tab_row_count[tab]; row++) {
                menu_init(&m);
                m.page = PAGE_VIDEO; m.video_tab = tab; m.video_row = row;
                snprintf(g_what, sizeof(g_what), "no pips tab %d row %d", tab, row);
                draw(&m);
                CHECK(!find_text("CPU") && !find_text("GPU") && !find_text(VIDEO_COST_CAPTION));
                for (int i = 0; i < rect_count; i++) CHECK(!(rects[i].w == 6 && rects[i].h == 6 && rects[i].x >= MD_CARD_X));
                rows++;
            }
        fprintf(stderr, "menu_layout: no pips on %d rows\n", rows);
    }
    /* --- the credit line (John Brooks asked for it, she could not see it): the WORLD SERIES note ends with it, drawn as their last line, on the screen, above the MEMORY block */
    for (int wide = 0; wide < 2; wide++)
        for (int k = 7; k < 8; k++) {
            menu_init(&m);
            m.page = PAGE_VIDEO; m.video_tab = VIDEO_TAB_OBJECTS; m.video_row = shadows_row; m.video.object_shadows = shadow_values[k];
            if (wide) m.video.res_index = VIDEO_RES_WIDE;
            snprintf(g_what, sizeof(g_what), "brooks %d wide %d", k, wide);
            draw(&m);
            const text_t *last = NULL;
            for (int i = 0; i < text_count; i++) if (texts[i].x == 16 && texts[i].font == MW_FONT_SMALL && texts[i].base > 150 && texts[i].base < 392 && !strstr(texts[i].text, "VMU") && (!last || texts[i].base > last->base)) last = &texts[i];
            CHECK(last && strstr(last->text, "John Brooks.") != NULL);
            CHECK(last->base <= 380 && last->x + last->width <= 288);   /* UI-11: above the MEMORY block (from 392), inside the panel */
        }
    /* --- DISCOGRAPHY: the list, an album, the player on every track, both widths: the card stays inside its box, a title is never cut ("..."), "THE WELD GIVES WAY" (the longest
     * title) is drawn exactly, and so is the Grimfel song's artist line (her songs carry no credit line any more) */
    {
        int states = 0, exact_player = 0, exact_row = 0, credit = 0;
        for (int wide = 0; wide < 2; wide++)
            for (int view = 0; view < 3; view++)
                for (int row = 0; row < DISCOG_TRACKS; row++) {
                    menu_init(&m);
                    m.page = PAGE_DISCOG; m.dg_view = view; m.dg_row = row % 3; m.dg_album = row >= DISCOG_T_ROOM ? 1 : 0; m.dg_button = row % DG_BUTTONS;
                    memset(m.dg_present, 1, sizeof(m.dg_present));
                    for (int q = 0; q < DISCOG_TRACKS; q++) m.dg_length_ms[q] = 196240u;
                    m.dg_player.active = 1; m.dg_player.flat = row; m.dg_player.scope = view == 1 ? m.dg_album : -1; m.dg_player.pos_ms = 125000u; m.dg_player.len_ms = 232590u;
                    m.dg_player.loop = row % 3; m.dg_player.paused = row & 1;
                    if (view == 1) m.dg_row = row >= DISCOG_T_ROOM ? row - DISCOG_T_ROOM : row;
                    if (wide) m.video.res_index = VIDEO_RES_WIDE;
                    snprintf(g_what, sizeof(g_what), "discography view %d row %d wide %d", view, row, wide);
                    draw(&m);
                    for (int i = 0; i < text_count; i++) {
                        if (texts[i].x >= mw_wash_theme->card_x && texts[i].x < mw_wash_theme->card_r && texts[i].base > 140 && texts[i].base < 404) {   /* the page's theme's card */
                            CHECK(texts[i].x + texts[i].width <= mw_wash_theme->card_r + 10);
                            CHECK(texts[i].base <= 400);
                        }
                        CHECK(strstr(texts[i].text, "...") == NULL);
                        if (strcmp(texts[i].text, "THE WELD GIVES WAY") == 0) { if (view == 2) exact_player++; else exact_row++; }
                        if (strstr(texts[i].text, "Jilted Valkyrie") != NULL) credit++;   /* UI-11: the credit leads the panel note */   /* the album's list rows: her artist name on each of her songs */
                    }
                    states++;
                }
        fprintf(stderr, "menu_layout: %d DISCOGRAPHY states drawn, THE WELD GIVES WAY exact %d + %d times, her credit %d times\n", states, exact_player, exact_row, credit);
        CHECK(exact_player >= 2 && exact_row >= 2 && credit >= 2);
    }
    /* --- the longest shadow notes end whole over their last two lines, inside the card, at 4:3 and wide: ROCKFORT HIGH (stored 9) and (LOW) (10), her words (2026-12-01): 5 and 4 lines
     * at full size, never shrunk (Gouache), the last one above MEMORY; and SHADOW MAP LOW (13; YOKOSUKA retired) */
    static const struct { int value; const char *end, *last; int lines; } long_notes[3] = { { 9, "receive FAIRY shadows in addition.", "addition.", 5 }, { 10, "receive FAIRY shadows in addition.", "addition.", 4 },
                                                                                           { VIDEO_SHADOW_MAP, "characters and vehicles.", "vehicles.", 2 } };
    for (int wide = 0; wide < 6; wide++) {
        menu_init(&m);
        m.page = PAGE_VIDEO; m.video_tab = VIDEO_TAB_OBJECTS; m.video_row = shadows_row; m.video.object_shadows = long_notes[wide >> 1].value;
        if (wide & 1) m.video.res_index = VIDEO_RES_WIDE;
        snprintf(g_what, sizeof(g_what), "long shadow note %d", wide);
        draw(&m);
        const text_t *last = NULL;
        for (int i = 0; i < text_count; i++) if (texts[i].x == 16 && texts[i].font == MW_FONT_SMALL && texts[i].base > 150 && texts[i].base < 392 && !strstr(texts[i].text, "VMU") && (!last || texts[i].base > last->base)) last = &texts[i];
        const text_t *before = NULL;   /* the line above the last */
        for (int i = 0; i < text_count; i++) if (last && texts[i].x == last->x && texts[i].font == MW_FONT_SMALL && texts[i].base > 150 && texts[i].base < last->base && !strstr(texts[i].text, "VMU") && (!before || texts[i].base > before->base)) before = &texts[i];
        char tail[200];
        snprintf(tail, sizeof(tail), "%s %s", before ? before->text : "", last ? last->text : "");
        if (!last || !strstr(tail, long_notes[wide >> 1].end))   /* say what the card drew */
            for (int i = 0; i < text_count; i++) if (texts[i].x == MD_CARD_X && texts[i].base > 200) fprintf(stderr, "  [%d %d %d%%] %s\n", texts[i].base, texts[i].font, texts[i].pct, texts[i].text);
        CHECK(last && strstr(tail, long_notes[wide >> 1].end) != NULL && strstr(last->text, long_notes[wide >> 1].last) != NULL);
        CHECK(last->base <= 378 && last->x + last->width <= MD_CARD_R);
        {   /* full size, the note's own pitch, the lines her note takes, none starts with a stop */
            int lines = 0;
            for (int i = 0; i < text_count; i++)
                if (texts[i].x == last->x && texts[i].font == MW_FONT_SMALL && texts[i].base > 300 && texts[i].base <= last->base) {
                    CHECK(texts[i].pct == 100 && (last->base - texts[i].base) % 14 == 0 && texts[i].text[0] != '.' && texts[i].text[0] != ';');
                    lines++;
                }
            CHECK(lines == long_notes[wide >> 1].lines);
        }
    }
    /* --- the CODEX: every bot, scrolled from the top to the end: its text stays inside the card, nothing is cut with "...", the name, the full name and the namesake are all reachable;
     * the scroll limit menu.c clamps to is set by the draw; at 4:3 and wide */
    {
        int states = 0;
        for (int wide = 0; wide < 2; wide++)
            for (int bot = 0; bot < FFB_BOTS; bot++) {
                int max_seen = -1, saw_name = 0, saw_full = 0, saw_namesake = 0;
                for (int scroll = 0; scroll <= max_seen + 1 && scroll < 60; scroll++) {
                    menu_init(&m);
                    m.page = PAGE_FF_CODEX; m.ff_codex_row = bot; m.ff_codex_scroll = scroll;
                    if (wide) m.video.res_index = VIDEO_RES_WIDE;
                    snprintf(g_what, sizeof(g_what), "codex bot %d scroll %d wide %d", bot, scroll, wide);
                    draw(&m);
                    if (max_seen < 0) max_seen = menu_codex_max_scroll;
                    CHECK(menu_codex_max_scroll == max_seen);
                    for (int i = 0; i < text_count; i++) {
                        CHECK(strstr(texts[i].text, "...") == NULL);
                        if (texts[i].x >= MD_CARD_X - 12 && texts[i].base > 140 && texts[i].base < 406) {
                            CHECK(texts[i].x + texts[i].width <= MD_CARD_R + 10);
                            CHECK(texts[i].base <= 400);
                        }
                        if (!strcmp(texts[i].text, ffb_people[bot].name)) saw_name = 1;
                        if (strstr(texts[i].text, ffb_people[bot].full)) saw_full = 1;
                        if (!strcmp(texts[i].text, "NAMESAKE")) saw_namesake = 1;
                    }
                    states++;
                }
                CHECK(max_seen > 0);          /* a profile is longer than the window: it scrolls */
                CHECK(saw_name && saw_full);  /* the header is always there */
                CHECK(saw_namesake);          /* the last field is reachable by scrolling */
            }
        fprintf(stderr, "menu_layout: %d CODEX states inside the card\n", states);
    }
    /* --- every page, every row index: nothing of any card leaves it (the card's text stays between its top and the status line, inside its width) */
    {
        int states = 0;
        for (int wide = 0; wide < 2; wide++)
            for (int page = 0; page < PAGE_SCHEME_WARN + 1; page++)
                for (int row = 0; row < 12; row++) {
                    menu_init(&m);
                    m.page = (menu_page_t)page;
                    m.theme = m.theme_row = row & 1; m.main_row = row % 6; m.settings_row = row % SETTINGS_ROWS; m.controls_row = row % CONTROLS_ROWS; m.campaign_row = row % 3; m.pause_row = row % PAUSE_ROWS; m.vmu_row = row % (VMU_SLOTS + 1); m.remap_row = row % REMAP_ROWS;   /* each page's own range */
                    if (page == PAGE_VIDEO) { m.video_tab = row % VIDEO_TABS_ALL; m.video_row = row / VIDEO_TABS_ALL; if (m.video_row >= video_tab_row_count[m.video_tab]) continue; }
                    if (wide) m.video.res_index = VIDEO_RES_WIDE;
                    snprintf(g_what, sizeof(g_what), "card page %d row %d wide %d", page, row, wide);
                    draw(&m);
                    if (m.theme && page == PAGE_VIDEO) { states++; continue; }   /* DOSSIER v2 VIDEO: a ledger, the card is a foot block under the rows and MEMORY sits at its right to 422 (checked below) */
                    const int memory = page == PAGE_EXPERIENCE || page == PAGE_VIDEO;   /* pass 2: the MEMORY block from 380 at the card's foot; the card's own text stays above 368 */
                    for (int i = 0; i < text_count; i++)
                        if (texts[i].x >= mw_wash_theme->card_x && texts[i].x < mw_wash_theme->card_r && texts[i].base > 140 && texts[i].base < 404) {   /* the page's theme's card */
                            CHECK(texts[i].x + texts[i].width <= mw_wash_theme->card_r + 10);
                            if (memory && texts[i].base >= 380) continue;
                            CHECK(texts[i].base <= (memory ? 368 : 400));
                        }
                    states++;
                }
        fprintf(stderr, "menu_layout: %d card states kept inside the card\n", states);
    }
    /* --- DOSSIER v2 VIDEO ledger (Gouache 2026-11-03): every tab and row, 4:3 and WIDE: the rows inside the page above the foot rule (262), the foot's text in its
     * left column (to 310) and above the keys, MEMORY in the right column (330..599, baselines 380..422) */
    {
        int states = 0;
        for (int wide = 0; wide < 2; wide++)
            for (int tab = 0; tab < VIDEO_TABS_ALL; tab++)
                for (int row = 0; row < video_tab_row_count[tab]; row++) {
                    menu_init(&m);
                    m.page = PAGE_VIDEO; m.theme = 1; m.video_tab = tab; m.video_row = row;
                    if (wide) m.video.res_index = VIDEO_RES_WIDE;
                    snprintf(g_what, sizeof(g_what), "dossier ledger tab %d row %d wide %d", tab, row, wide);
                    /* MEMORY on every row (Lead review 11-03: not only the rows with a cost), from menu_memory: none loaded yet, a30_b 640x480 2X, a 320x240 pool */
                    static const menu_memory_t mems[3] = { { 0, 0, 0 }, { 1962, 1817, 448 }, { 2117, 3418, 1210 } };
                    static const char *const want[3][2] = { { NULL, NULL }, { "14.08 / 16.00", "1.33 / 1.77" }, { "13.93 / 16.00", "2.15 / 3.33" } };
                    const int k = (row + tab + wide) % 3;
                    menu_memory = mems[k];
                    draw(&m);
                    int memory = 0, figures = 0, waiting = 0;
                    for (int i = 0; i < text_count; i++) {
                        const text_t *t = &texts[i];
                        if (t->base > 100 && t->base < 262) CHECK(t->x + t->width <= 599);
                        if (t->base > 262 && t->base < 440 && !(t->base == 412 && t->x >= 336)) {   /* the logo's words (x 364..596, baseline 412) sit under the logo, outside the panel */
                            CHECK(t->x + t->width <= 310);   /* UI-11: everything down here is in the panel (304 wide) */
                        }
                        if (t->x == 16 && t->base == 392 && !strcmp(t->text, "MEMORY")) memory++;   /* the panel: above the footer rule, 50 px up */
                        if (want[k][0] && (!strcmp(t->text, want[k][0]) || !strcmp(t->text, want[k][1]))) figures++;
                        if (t->base == 414 && !strcmp(t->text, "After a level loads")) waiting++;
                    }
                    CHECK(memory == 1);
                    CHECK(k == 0 ? waiting == 1 && figures == 0 : figures == 2 && waiting == 0);
                    states++;
                }
        fprintf(stderr, "menu_layout: %d DOSSIER ledger states inside their columns, MEMORY on each\n", states);
        menu_memory = (menu_memory_t){ 0, 0, 0 };
    }
    /* SETTINGS with the extra row offered (SETTINGS_ROWS_MAX rows, test only): every row selected; the list's bars and rows end above the card's bottom (CARD_BOTTOM 400) */
    {
        int states = 0;
        for (int wide = 0; wide < 2; wide++)
            for (int row = 0; row < SETTINGS_ROWS_MAX; row++) {
                menu_init(&m);
                m.page = PAGE_SETTINGS; m.unlocks |= (int)MENU_UNLOCK_H2_CHIEF; m.unlocks |= (row & 1) ? (int)MENU_FLAG_ALT_CHIEF : 0; m.settings_row = row;
                if (wide) m.video.res_index = VIDEO_RES_WIDE;
                CHECK(menu_settings_rows(&m) == SETTINGS_ROWS_MAX);
                snprintf(g_what, sizeof(g_what), "settings full list row %d wide %d", row, wide);
                draw(&m);
                for (int i = 0; i < rect_count; i++)
                    if (rects[i].x < MD_CARD_X - 10 && rects[i].h < 100 && rects[i].y < 440) CHECK(rects[i].y + rects[i].h <= 440);
                for (int i = 0; i < text_count; i++)
                    if (texts[i].x < MD_CARD_X - 10 && texts[i].base > 140 && texts[i].base < 445) CHECK(texts[i].base < 440);   /* the footer chips start at 445 */
                states++;
            }
        fprintf(stderr, "menu_layout: %d SETTINGS full-list states above the card's bottom\n", states);
    }
    /* --- the failed-load pop-up (her order after the a30_a boot: the footer line was cut, "make it a pop-up error where OK is displayed to go away"): over every kind of page, at 640 and WIDE (the menus
     *     draw at 640 either way), with the pad's A chip and the keyboard's ENTER plate: the card inside the action safe area, every text inside the screen and the safe line, the title in the warning colour,
     *     the message whole (a message that fits eight lines loses no byte, a word wider than the line is cut hard) and never "...", the lit OK button holding its chip and its word */
    {
        static const menu_page_t pages[] = { PAGE_TITLE, PAGE_MAIN, PAGE_PAUSE, PAGE_CAMPAIGN, PAGE_SETTINGS, PAGE_VIDEO };
        static const char error_chunk[] = "Level a30_a failed: Out of RAM: render buffers 11 KB free. ";
        char word[260], huge[14 * (sizeof error_chunk - 1) + 1];
        memset(word, 'W', 150); word[150] = 0;   /* a word wider than the line: cut hard (menu_t.load_error holds 159 bytes, campaign_error is 127) */
        huge[0] = 0;
        for (int k = 0; k < 14; k++) strcat(huge, error_chunk);
        const char *const errors[5] = { "NO DISC",
            "Level a30_a failed: Out of RAM: render buffers 11 KB free, 283 KB needed",
            "Level b30a failed: Out of RAM: render buffers 11 KB free, 283 KB needed after the shadow proxies, the cards and the texture copies took the heap of this map",
            word, huge };
        int states = 0;
        for (int wide = 0; wide < 2; wide++)
            for (unsigned pg = 0; pg < sizeof(pages) / sizeof(pages[0]); pg++)
                for (int kb = 0; kb < 2; kb++)
                    for (int e = 0; e < 5; e++) {
                        menu_init(&m);
                        m.page = pages[pg];
                        if (wide) m.video.res_index = VIDEO_RES_WIDE;
                        if (kb) m.controls.scheme = SCHEME_KEY_MOUSE;
                        menu_show_load_error(&m, errors[e]);
                        draw(&m);
                        snprintf(g_what, sizeof(g_what), "load error pop-up page %d wide %d keyboard %d error %d", (int)pages[pg], wide, kb, e);
                        int first = -1;
                        for (int i = 0; i < text_count; i++) if (!strcmp(texts[i].text, "COULD NOT LOAD LEVEL")) first = i;
                        CHECK(first >= 0 && texts[first].argb == mw_wash_theme->warn);   /* the page's warning colour (FEET FIRST pass 2: the red) */
                        const rect_t *card = NULL, *button = NULL;
                        for (int i = 0; i < rect_count; i++) {
                            if (rects[i].argb == MW_POP_BG && rects[i].w == 440) card = &rects[i];   /* F-POPUP-OPACITY: the pop-ups' one card */
                            if (rects[i].argb == ((0x50u << 24) | (PAGE_ACCENT & 0x00ffffffu))) button = &rects[i];
                        }
                        CHECK(card && button);
                        CHECK(card->y >= 24 && card->y + card->h <= 456 && card->x >= 0 && card->x + card->w <= 640);
                        CHECK(button->x >= card->x && button->x + button->w <= card->x + card->w && button->y >= card->y && button->y + button->h <= card->y + card->h);
                        char got[1200]; got[0] = 0;
                        int body_lines = 0, ok_seen = 0, chip_seen = 0;
                        for (int i = first + 1; i < text_count; i++) {
                            const text_t *t = &texts[i];
                            double top, bottom;
                            cap_of(t->font, t->pct, &top, &bottom);
                            CHECK(t->x >= card->x && t->x + t->width <= card->x + card->w && t->base + top >= card->y && t->base + bottom <= card->y + card->h && t->base <= 456);
                            CHECK(!strstr(t->text, "..."));
                            if (!strcmp(t->text, "OK")) {
                                ok_seen = 1;
                                CHECK(t->x >= button->x && t->x + t->width <= button->x + button->w && t->base + top >= button->y && t->base + bottom <= button->y + button->h);
                            } else if (!strcmp(t->text, kb ? "ENTER" : "A")) {
                                chip_seen = 1;
                                CHECK(t->x >= button->x && t->x + t->width <= button->x + button->w);
                            } else { body_lines++; strcat(got, t->text); }
                        }
                        CHECK(ok_seen && chip_seen && body_lines >= 1 && body_lines <= 8);
                        if (e < 4) {   /* fits eight lines: no byte lost (spaces are what a wrap drops) */
                            char want[1200], have[1200];
                            int wn = 0, hn = 0;
                            for (const char *c = m.load_error; *c; c++) if (*c != ' ') want[wn++] = *c;   /* what menu_t keeps (148 bytes: the F15.exec fields took 11) */
                            for (const char *c = got; *c; c++) if (*c != ' ') have[hn++] = *c;
                            want[wn] = have[hn] = 0;
                            CHECK(!strcmp(want, have));
                        }
                        states++;
                    }
        fprintf(stderr, "menu_layout: %d load error pop-up states, whole message, inside the card and the safe area\n", states);
    }
    puts("menu_layout_test: ok");
    return 0;
}
