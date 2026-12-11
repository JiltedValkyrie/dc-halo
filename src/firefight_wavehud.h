/* The WAVE plate and the LAST ENEMIES markers of OUTPOST FIREFIGHT's HUD (Halo: DCE DEPARTURE, not OpenCE: OpenCE has no waves). Her second playtest: "no visible counter on the wave until a new
 * wave starts" and "it takes a while to find the last enemy". The plate is always on: the wave and the enemies left in every state of the director (before the first wave, in a wave, in the break
 * between waves, in the finish, after the victory), drawn in a dark plate with the menus' font through the HUD sink (the chat panel's path, which she sees), not the large HUD text. When three
 * enemies or fewer are left, and none is still to be made, each gets a marker: a down pointing triangle over its head with its distance in metres when it is on the screen, an arrow on the
 * screen edge (the hit arrows' ellipse, in orange) when it is not, seen through walls on purpose. Portable (no KOS): the lines, the plate and the marker choice are host tested by
 * tests/firefight_wavehud_test.c; level.c firefight_wave_plate_draw feeds it the director, the score and the actors. */
#ifndef DCE_FIREFIGHT_WAVEHUD_H
#define DCE_FIREFIGHT_WAVEHUD_H

#include <stdint.h>
#include "lang.h"
#include <sh4zam/shz_sh4zam.h>
#include <stdio.h>
#include <string.h>
#include "firefight_waves.h"
#include "firefight_hits.h"
#include "firefight_tags.h"
#include "menu_widgets.h"
#include "dce_mem.h"

#define FWH_LAST_MAX 3          /* markers for this many enemies or fewer */
#define FWH_PLATE_X 170         /* the plate: 300 wide, centred, its top inside the TV's safe area */
#define FWH_PLATE_Y 30
#define FWH_PLATE_W 300
#define FWH_PLATE_H 52
#define FWH_MARK_ARGB 0xffffa020u

/* The two lines of the plate for the director's state. left: the enemies still to be killed (alive + still to spawn). */
static inline void fwh_lines(const ff_dir_t *d, unsigned left, int score, unsigned kills, char *top, size_t top_size, char *bottom, size_t bottom_size) {
    switch (d->state) {
    case FF_DIR_PRE:
        snprintf(top, top_size, "GET READY");
        snprintf(bottom, bottom_size, LB("WAVE 1 IN %d"), (int)(d->pre_left + 0.99f));
        break;
    case FF_DIR_BREAK:
        snprintf(top, top_size, LB("WAVE %d CLEARED"), d->wave);
        snprintf(bottom, bottom_size, LB("NEXT WAVE IN %d    SCORE %d"), (int)(d->break_left + 0.99f), score);
        break;
    case FF_DIR_VICTORY:
        snprintf(top, top_size, "VICTORY");
        snprintf(bottom, bottom_size, LB("SCORE %d    KILLS %u"), score, kills);
        break;
    default:   /* FF_DIR_WAVE and FF_DIR_FINISH: the fight */
        if (d->endless) snprintf(top, top_size, LB("WAVE %d  ENDLESS"), d->wave);
        else snprintf(top, top_size, LB("WAVE %d OF %d%s"), d->wave, FF_WAVES, ff_dir_is_mayhem(d) ? LB("  MAYHEM") : "");
        snprintf(bottom, bottom_size, LB("ENEMIES LEFT %u    SCORE %d    KILLS %u"), left, score, kills);
        break;
    }
}

/* An enemy as the HUD needs it: where its feet are and how tall it is (world units). */
typedef struct { float feet[3]; float height; } fwh_enemy_t;

/* One marker: on the screen (x, y in layout space over the head, the distance in metres) or on the screen edge (an arrow of the hit arrows' kind). */
typedef struct {
    int on_screen;
    float x, y;              /* on screen: over the head */
    fhit_arrow_t arrow;      /* off screen: the edge arrow (alpha 1) */
    int metres;              /* 1 wu = 10 ft = 3.048 m */
} fwh_mark_t;

/* fwh_marks_any: the same markers for any list (level.c's LOST enemies: not met for a while), no wave rule. */
static inline int fwh_marks_any(const fft_view_t *v, const fwh_enemy_t *e, int count, fwh_mark_t out[FWH_LAST_MAX]) {
    int n = 0;
    for (int i = 0; i < count && n < FWH_LAST_MAX; i++) {
        const float head[3] = { e[i].feet[0], e[i].feet[1], e[i].feet[2] + e[i].height + 0.25f };
        fwh_mark_t *m = &out[n];
        dce_memset(m, 0, sizeof(*m));
        fft_point_t p;
        const int in_front = fft_project(v, head, &p);
        if (in_front && p.x >= FFT_MARGIN && p.x <= 640 - FFT_MARGIN && p.y >= FFT_MARGIN + 18 && p.y <= 480 - FFT_MARGIN) {
            m->on_screen = 1; m->x = p.x; m->y = p.y; m->metres = (int)(p.distance * 3.048f + 0.5f);
        } else {
            if (!fhit_edge_arrow(v->cam, v->right, v->fwd, head, &m->arrow)) continue;   /* straight over or under the camera: no direction */
            const float dx = head[0] - v->cam[0], dy = head[1] - v->cam[1], dz = head[2] - v->cam[2];
            m->metres = (int)(shz_sqrtf(shz_mag_sqr3f(dx, dy, dz)) * 3.048f + 0.5f);
        }
        n++;
    }
    return n;
}
/* The markers to draw: only while 1 to FWH_LAST_MAX enemies are left and none is still to be made (a wave that is still spawning keeps its stragglers coming). Returns how many (<= FWH_LAST_MAX). */
static inline int fwh_marks(const fft_view_t *v, const ff_dir_t *d, unsigned left, const fwh_enemy_t *e, int count, fwh_mark_t out[FWH_LAST_MAX]) {
    if (left == 0 || left > FWH_LAST_MAX || d->to_spawn != 0 || (d->state != FF_DIR_WAVE && d->state != FF_DIR_FINISH)) return 0;
    return fwh_marks_any(v, e, count, out);
}

/* Drawing through the menu sink: the plate with its two lines (the count of enemies left warms up to orange at FWH_LAST_MAX or fewer), then the markers. The edge arrows are drawn by the caller
 * (flat triangles: fhit_triangle), the on screen marker's triangle too; this draws the texts and the plate. */
static inline void fwh_draw_plate(const mw_sink_t *s, const char *top, const char *bottom, int few) {
    s->rect(s->user, FWH_PLATE_X, FWH_PLATE_Y, FWH_PLATE_W, FWH_PLATE_H, 0x90040c18u);
    s->rect(s->user, FWH_PLATE_X, FWH_PLATE_Y, FWH_PLATE_W, 2, 0xe678cdf5u);
    const int pct = mw_fit_scale(s, MW_FONT_ITEM, top, FWH_PLATE_W - 20, MW_ITEM_SCALE, 70);
    const int w1 = s->width(s->user, MW_FONT_ITEM, top, pct);
    s->text(s->user, MW_FONT_ITEM, 320 - w1 / 2, FWH_PLATE_Y + 25, top, MW_HEAD, pct);
    const int w2 = s->width(s->user, MW_FONT_SMALL, bottom, 100);
    if (w2 > FWH_PLATE_W - 16) mw_text_fit(s, MW_FONT_SMALL, FWH_PLATE_X + 8, FWH_PLATE_Y + 44, bottom, few ? FWH_MARK_ARGB : MW_BODY, FWH_PLATE_W - 16, 100, 70, 0);
    else s->text(s->user, MW_FONT_SMALL, 320 - w2 / 2, FWH_PLATE_Y + 44, bottom, few ? FWH_MARK_ARGB : MW_BODY, 100);
}

/* #400 (hardware boot: no SUPPLY count in OUTPOST, in or out of a run; Gouache: no plate, no accent, the stat line's own tone): the balance the terminal spends. fwh_append_supply puts "SUPPLY n" on the
 * plate's bottom line as one more stat when the line still fits the plate (1); else (0) fwh_draw_supply_line writes it centred under the plate, the same tone, no plate behind it. */
static inline int fwh_append_supply(const mw_sink_t *s, char *bottom, size_t size, unsigned long supply) {
    char grown[96];
    snprintf(grown, sizeof(grown), LB("%s    SUPPLY %lu"), bottom, supply);
    if (s->width(s->user, MW_FONT_SMALL, grown, 100) > FWH_PLATE_W - 16) return 0;
    snprintf(bottom, size, "%s", grown);
    return 1;
}
static inline void fwh_draw_supply_line(const mw_sink_t *s, unsigned long supply) {
    char text[32];
    snprintf(text, sizeof(text), LB("SUPPLY %lu"), supply);
    s->text(s->user, MW_FONT_SMALL, 320 - s->width(s->user, MW_FONT_SMALL, text, 100) / 2, FWH_PLATE_Y + FWH_PLATE_H + 16, text, MW_BODY, 100);
}

/* The triangle of an on screen marker (points down, tip at the head): 3 layout points. */
static inline void fwh_mark_triangle(const fwh_mark_t *m, float x[3], float y[3]) {
    x[0] = m->x;        y[0] = m->y - 2.0f;
    x[1] = m->x - 7.0f; y[1] = m->y - 14.0f;
    x[2] = m->x + 7.0f; y[2] = m->y - 14.0f;
}

#endif
