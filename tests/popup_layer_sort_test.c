/* tests/popup_layer_sort_test <fonts.pak> <HUD_POP_LIFT> <CRT_Z>: #264 (her b13 shot: RESTART CHECKPOINT's card let "KPOINT" and the rows behind it show through). The resident pause draws HUD quads
 * into the PVR's translucent list, which sorts by depth, not by order. This runs the real menu_draw.c pop-ups through a sink that behaves like menu_sink_hud.c / level.c / hud.c (rect z 1000, letter z
 * 2000, both raised by the lift while the sink's layer is up), sorts what was drawn by z (stable, as the list does for equal z) and asserts, for the pause confirms, the FILTER note, the load error and
 * the hop: every page letter that lies under the card is painted BEFORE the card, the dim is painted after the whole page, the pop-up's own letters are painted after the card, and the VIDEO FILTER
 * (CRT_Z) is still the last. The control run (no layer, the b13 build) must fail the same check, or the test proves nothing. Host-side only: 0 B in the game. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "font.h"
#include "menu.h"
#include "menu_draw.h"

static const font_id_t font_of[3] = { FONT_INTERSTATE, FONT_LARGE, FONT_SMALL };
typedef struct { int is_text, popup, x0, y0, x1, y1, order; float z; uint32_t argb; } item_t;
static item_t item[2048];
static int item_n;
static float lift_now, lift_value, crt_z;
static int layer_on, in_popup;   /* layer_on 0 = the control run: the b13 build never lifts (in_popup still marks what a pop-up drew, for the check) */

static void put(int is_text, int x0, int y0, int x1, int y1, uint32_t argb) {
    if (item_n >= 2048) { fprintf(stderr, "popup_layer_sort_test: item table full\n"); exit(2); }
    item_t *t = &item[item_n];
    t->is_text = is_text; t->popup = in_popup; t->x0 = x0; t->y0 = y0; t->x1 = x1; t->y1 = y1; t->argb = argb; t->order = item_n;
    t->z = (is_text ? 2000.0f : 1000.0f) + lift_now;   /* level.c rect_hdr, hud.c text_draw / menu_sink_hud.c: the depth + hud_lift */
    item_n++;
}
static void s_rect(void *u, int x, int y, int w, int h, uint32_t argb) { (void)u; put(0, x, y, x + w, y + h, argb); }
static int s_width(void *u, mw_font_t f, const char *s, int pct) { (void)u; return font_width_scaled(font_of[f], s, pct); }
static void s_text(void *u, mw_font_t f, int x, int b, const char *s, uint32_t argb, int pct) {
    if (!s[0]) return;
    put(1, x, b - 18, x + s_width(u, f, s, pct), b + 4, argb);   /* a letter's box: the cap height above the baseline, a descender under it */
}
static void s_layer(void *u, int up) { (void)u; in_popup = up; lift_now = up && layer_on ? lift_value : 0.0f; }

static const char *section_name(unsigned s) { return s ? "FINAL" : "BEGINNING"; }
static void draw(const menu_t *m, uint64_t now) {
    mw_sink_t sink = { NULL, s_rect, s_text, s_width, NULL, NULL, s_layer, NULL };
    menu_draw_info_t info = { 1, 1, 0, 1, 1, 0, now, "v0.55 b1", "", section_name, 0 };
    item_n = 0; lift_now = 0.0f; in_popup = 0;
    menu_draw_page(&sink, m, &info);
}

/* the list's order: ascending z, equal z in submission order */
static int by_paint(const void *a, const void *b) {
    const item_t *p = a, *q = b;
    if (p->z != q->z) return p->z < q->z ? -1 : 1;
    return p->order - q->order;
}
static int overlap(const item_t *a, const item_t *b) { return a->x0 < b->x1 && b->x0 < a->x1 && a->y0 < b->y1 && b->y0 < a->y1; }

/* violations of the pop-up rule on what was just drawn; *cards = the cards found (MW_POP_RGB, any alpha: the FILTER note fades in) (a scenario without one is a failed scenario) */
static int violations(const char *name, int quiet, int *cards) {
    static item_t sorted[2048];
    int bad = 0, n = item_n, pos[2048], popups = 0;
    memcpy(sorted, item, sizeof(item_t) * (size_t)n);
    qsort(sorted, (size_t)n, sizeof(item_t), by_paint);
    for (int i = 0; i < n; i++) pos[sorted[i].order] = i;
    *cards = 0;
    for (int c = 0; c < n; c++) {
        const item_t *card = &item[c];
        if (card->is_text || !card->popup || (card->argb & 0xffffffu) != (MW_POP_BG & 0xffffffu)) continue;
        (*cards)++;
        for (int i = 0; i < n; i++) {
            const item_t *it = &item[i];
            if (i == c || !overlap(it, card)) continue;
            if (it->is_text && !it->popup && pos[i] > pos[c]) {   /* a page letter painted over the card: the b13 bug */
                if (!quiet) fprintf(stderr, "%s: page letter %d,%d painted over the card (z %.0f vs %.0f)\n", name, it->x0, it->y0, it->z, card->z);
                bad++;
            }
            if (it->is_text && it->popup && pos[i] < pos[c]) {   /* the card's own letter under its card */
                if (!quiet) fprintf(stderr, "%s: pop-up letter %d,%d painted under its card\n", name, it->x0, it->y0);
                bad++;
            }
        }
    }
    for (int i = 0; i < n; i++) {   /* the dim (whole screen, 40 % / 63 % black) over every page item */
        if (item[i].is_text || !item[i].popup || item[i].x1 - item[i].x0 < 640) continue;
        popups++;
        for (int j = 0; j < n; j++) if (!item[j].popup && pos[j] > pos[i]) { if (!quiet) fprintf(stderr, "%s: page item %d painted over the dim\n", name, j); bad++; }
    }
    for (int i = 0; i < n; i++) if (item[i].z >= crt_z) { if (!quiet) fprintf(stderr, "%s: item z %.0f reaches the VIDEO FILTER %.0f\n", name, item[i].z, crt_z); bad++; }
    (void)popups;
    return bad;
}

static int run(const char *name, const menu_t *m, uint64_t now, int must_have_page_letters) {
    int cards, page_letters = 0;
    layer_on = 1;
    draw(m, now);
    for (int i = 0; i < item_n; i++) page_letters += item[i].is_text && !item[i].popup;
    const int bad = violations(name, 0, &cards);
    if (!cards) { fprintf(stderr, "%s: no solid card drawn\n", name); return 1; }
    if (must_have_page_letters && !page_letters) { fprintf(stderr, "%s: no page letters behind the card: the test would prove nothing\n", name); return 1; }
    int ctl_cards;
    layer_on = 0;   /* control: the b13 build, no lift. A page behind a card must then read through, or this scenario does not test the cure */
    draw(m, now);
    const int ctl = violations(name, 1, &ctl_cards);
    printf("%-22s cards %d, page letters %3d, violations %d (control without the layer: %d)\n", name, cards, page_letters, bad, ctl);
    if (must_have_page_letters > 1 && !ctl) { fprintf(stderr, "%s: the control shows no bleed-through either\n", name); return 1; }
    return bad != 0;
}

int main(int argc, char **argv) {
    if (argc < 4 || font_load(argv[1]) != 0) { fprintf(stderr, "usage: popup_layer_sort_test fonts.pak lift crt_z\n"); return 2; }
    lift_value = (float)atof(argv[2]);
    crt_z = (float)atof(argv[3]);
    static menu_t m;
    int fail = 0;

    /* #215 the pause confirms: RESTART CHECKPOINT (row 1), RESTART LEVEL (2), SAVE AND QUIT (5); the rows and the note line are the page behind */
    static const struct { int confirm; const char *name; } pause[] = { { 2, "pause RESTART CHECKPOINT" }, { 3, "pause RESTART LEVEL" }, { 6, "pause SAVE AND QUIT" } };
    for (int i = 0; i < 3; i++) {
        menu_init(&m);
        m.page = PAGE_PAUSE;
        m.pause_row = (uint8_t)(pause[i].confirm - 1);
        m.pause_confirm = (uint8_t)pause[i].confirm;
        fail |= run(pause[i].name, &m, 1000, 2);
        m.pause_confirm_yes = 1;
        fail |= run("pause confirm, YES lit", &m, 1000, 2);
    }

    /* #199 the FILTER note, both values, mid-fade and full */
    for (int v = 1; v <= 2; v++) {
        menu_init(&m);
        m.page = PAGE_VIDEO;
        m.filter_pop = (uint8_t)(v == 1 ? VIDEO_CRT_TV : VIDEO_CRT_GRAMPA);
        m.filter_pop_at = 1000;
        fail |= run(v == 1 ? "FILTER note AERIALS" : "FILTER note REC ROOM", &m, 1050, 1);
        fail |= run("FILTER note full", &m, 2000, 1);
    }

    /* the load error and the hop over the title, the MULTIPLAYER failures when this build has them */
    menu_init(&m);
    m.page = PAGE_TITLE;
    menu_show_load_error(&m, "Level a30_a failed: Out of RAM: render buffers 11 KB free, 283 KB needed");
    fail |= run("COULD NOT LOAD LEVEL", &m, 1000, 2);
    m.load_error_back = MENU_POP_HOP;
    fail |= run("hop pop-up", &m, 1000, 1);
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
    for (int k = MENU_POP_JOIN; k <= MENU_POP_CONNECTING; k++) {
        m.load_error_back = (uint8_t)k;
        fail |= run("MULTIPLAYER failure", &m, 1000, 1);
    }
#endif
    if (fail) { fprintf(stderr, "popup_layer_sort_test: FAILED\n"); return 1; }
    printf("popup_layer_sort_test: ok\n");
    return 0;
}
