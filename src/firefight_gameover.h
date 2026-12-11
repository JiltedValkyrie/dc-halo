/* FIREFIGHT's all-dead screen: the CARNAGE REPORT with two buttons under it, RETRY and MAIN MENU (docs: <patches>/d2_allies_plan.md piece G). Portable (no KOS), host tested by
 * tests/firefight_gameover_test.c. DEPARTURE, not OpenCE (OpenCE has no Firefight). RETRY is a fresh run with the same side, arena and PLAYERS (level.c: the existing status-5 fresh run of
 * level_firefight), MAIN MENU leaves to the FIREFIGHT page as the old "A or B continues" did. A press only counts after half a second and a held button is no press, as on the report. */
#ifndef DCE_FIREFIGHT_GAMEOVER_H
#define DCE_FIREFIGHT_GAMEOVER_H

#include <stdint.h>
#include <string.h>
#include "menu_widgets.h"
#include "dce_mem.h"

enum { FFGO_NONE, FFGO_RETRY, FFGO_MENU };
enum { FFGO_NAV_LEFT = 1, FFGO_NAV_RIGHT = 2, FFGO_NAV_UP = 4, FFGO_NAV_DOWN = 8 };
#define FFGO_DELAY_S 0.5f   /* no press counts before this */

typedef struct {
    uint8_t sel;       /* 0 RETRY, 1 MAIN MENU */
    uint8_t held_a, held_b, held_nav;
    float age;
} ffgo_t;

/* The buttons held when the screen opens are no presses. RETRY is chosen at first. */
static inline void ffgo_open(ffgo_t *g, int a_held, int b_held, unsigned nav_held) {
    dce_memset(g, 0, sizeof(*g));
    g->held_a = (uint8_t)(a_held != 0); g->held_b = (uint8_t)(b_held != 0); g->held_nav = (uint8_t)nav_held;
}

/* One frame: the buttons held now (a, b, nav bits FFGO_NAV_*). Returns FFGO_RETRY or FFGO_MENU the frame it is chosen: A on the highlighted button, B = MAIN MENU. LEFT / UP choose RETRY, RIGHT / DOWN MAIN MENU. */
static inline int ffgo_update(ffgo_t *g, float dt, int a, int b, unsigned nav) {
    g->age += dt > 0.0f ? dt : 0.0f;
    const int ea = a && !g->held_a, eb = b && !g->held_b;
    const unsigned en = nav & ~(unsigned)g->held_nav;
    g->held_a = (uint8_t)(a != 0); g->held_b = (uint8_t)(b != 0); g->held_nav = (uint8_t)nav;
    if (g->age <= FFGO_DELAY_S) return FFGO_NONE;
    if (en & (FFGO_NAV_LEFT | FFGO_NAV_UP)) g->sel = 0;
    if (en & (FFGO_NAV_RIGHT | FFGO_NAV_DOWN)) g->sel = 1;
    if (eb) return FFGO_MENU;
    if (ea) return g->sel == 0 ? FFGO_RETRY : FFGO_MENU;
    return FFGO_NONE;
}

#define FFGO_Y 410       /* the buttons' top, under the report's cards (they end at y 400) */
#define FFGO_W 180
#define FFGO_H 30
static const char *const ffgo_names[2] = { "RETRY", "OUTPOST MENU" };

/* The two buttons and the hint line; the report is drawn above with FFREP_NO_STRIP. */
static inline void ffgo_draw(const mw_sink_t *s, const ffgo_t *g) {
    for (int i = 0; i < 2; i++) {
        const int x = 320 - FFGO_W - 10 + i * (FFGO_W + 20);
        if (i == g->sel) mw_selected_bar(s, x, FFGO_Y, FFGO_W, FFGO_H, 0);
        mw_text_fit(s, MW_FONT_ITEM, x + 14, FFGO_Y + 22, ffgo_names[i], i == g->sel ? MW_WHITE : MW_ITEM, FFGO_W - 28, MW_ITEM_SCALE, 70, 0);
    }
    mw_text_fit(s, MW_FONT_SMALL, 40, 468, "LEFT / RIGHT  CHOOSE     A  SELECT     B  OUTPOST MENU", MW_MUTE, 560, 100, 70, 0);
}

#endif
