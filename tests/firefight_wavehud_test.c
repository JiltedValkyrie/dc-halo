/* tests/firefight_wavehud_test <fonts.pak>: src/firefight_wavehud.h (the always-on WAVE plate and the markers of the last enemies of OUTPOST FIREFIGHT): the plate's words in every state of the
 * director, every text inside the plate at 4:3 (the layout space is the same in widescreen), and the markers: only for 1 to 3 enemies with none left to spawn, on the screen over the head or
 * as an edge arrow, with the distance in metres. */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "font.h"
#include "firefight_wavehud.h"

static int failures;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)

typedef struct { int x, y, w, h; uint32_t argb; } rect_t;
typedef struct { int x, base; char text[96]; int width; } text_t;
static rect_t rects[32]; static int rect_count;
static text_t texts[32]; static int text_count;
static const font_id_t font_of[3] = { FONT_INTERSTATE, FONT_LARGE, FONT_SMALL };
static void rec_rect(void *u, int x, int y, int w, int h, uint32_t argb) { (void)u; if (rect_count < 32) rects[rect_count++] = (rect_t){ x, y, w, h, argb }; }
static int rec_width(void *u, mw_font_t f, const char *s, int pct) { (void)u; return font_width_scaled(font_of[f], s, pct); }
static void rec_text(void *u, mw_font_t f, int x, int b, const char *s, uint32_t argb, int pct) {
    (void)u; (void)argb;
    if (text_count < 32) { text_t *t = &texts[text_count++]; t->x = x; t->base = b; t->width = rec_width(NULL, f, s, pct); snprintf(t->text, sizeof(t->text), "%s", s); }
}
static const mw_sink_t sink = { NULL, rec_rect, rec_text, rec_width, NULL, NULL, NULL, NULL };

static fft_view_t view(void) {
    fft_view_t v;
    memset(&v, 0, sizeof(v));
    v.right[1] = -1.0f; v.up[2] = 1.0f; v.fwd[0] = 1.0f;
    const float focal = 320.0f / 0.70020753821f;
    v.scr_cx = 320.0f; v.scr_cy = 240.0f; v.scr_sx = v.scr_sy = focal;
    v.hud_scale = v.hud_scale_x = v.aspect = 1.0f;
    return v;
}

int main(int argc, char **argv) {
    if (argc < 2 || font_load(argv[1]) != 0) { printf("usage: firefight_wavehud_test fonts.pak\n"); return 2; }

    ff_dir_t d;
    memset(&d, 0, sizeof(d));
    char top[48], bottom[96];

    /* the words, every state */
    d.state = FF_DIR_PRE; d.wave = 0; d.pre_left = 4.2f;
    fwh_lines(&d, 0, 0, 0, top, sizeof(top), bottom, sizeof(bottom));
    CHECK(!strcmp(top, "GET READY") && !strcmp(bottom, "WAVE 1 IN 5"));
    d.state = FF_DIR_WAVE; d.wave = 3;
    fwh_lines(&d, 7, 1234, 21, top, sizeof(top), bottom, sizeof(bottom));
    CHECK(!strcmp(top, "WAVE 3 OF 10") && !strcmp(bottom, "ENEMIES LEFT 7    SCORE 1234    KILLS 21"));
    d.wave = 10; d.mayhem = 1;
    fwh_lines(&d, 12, 99999, 4321, top, sizeof(top), bottom, sizeof(bottom));
    CHECK(!strcmp(top, "WAVE 10 OF 10  MAYHEM"));
    d.mayhem = 0; d.endless = 1; d.wave = 14;
    fwh_lines(&d, 5, 0, 0, top, sizeof(top), bottom, sizeof(bottom));
    CHECK(!strcmp(top, "WAVE 14  ENDLESS") && strstr(bottom, "ENEMIES LEFT 5"));
    d.endless = 0; d.state = FF_DIR_BREAK; d.wave = 4; d.break_left = 7.3f;
    fwh_lines(&d, 0, 800, 30, top, sizeof(top), bottom, sizeof(bottom));
    CHECK(!strcmp(top, "WAVE 4 CLEARED") && !strcmp(bottom, "NEXT WAVE IN 8    SCORE 800"));   /* the counter is there between waves too */
    d.state = FF_DIR_FINISH; d.wave = 10;
    fwh_lines(&d, 2, 5000, 200, top, sizeof(top), bottom, sizeof(bottom));
    CHECK(!strcmp(top, "WAVE 10 OF 10") && strstr(bottom, "ENEMIES LEFT 2"));
    d.state = FF_DIR_VICTORY;
    fwh_lines(&d, 0, 7000, 250, top, sizeof(top), bottom, sizeof(bottom));
    CHECK(!strcmp(top, "VICTORY") && !strcmp(bottom, "SCORE 7000    KILLS 250"));

    /* the plate: every state at its worst case numbers stays inside the plate, nothing is cut, the plate is inside the safe area and under it nothing else is claimed (y < 83) */
    const int states[5] = { FF_DIR_PRE, FF_DIR_WAVE, FF_DIR_BREAK, FF_DIR_FINISH, FF_DIR_VICTORY };
    for (int st = 0; st < 5; st++)
        for (int endless = 0; endless < 2; endless++) {
            memset(&d, 0, sizeof(d));
            d.state = states[st]; d.wave = 99; d.endless = endless; d.mayhem = !endless; d.pre_left = 99.0f; d.break_left = 99.0f;
            fwh_lines(&d, 9999, 999999, 99999, top, sizeof(top), bottom, sizeof(bottom));
            rect_count = text_count = 0;
            fwh_draw_plate(&sink, top, bottom, st == 1);
            CHECK(rect_count == 2 && text_count == 2);
            for (int i = 0; i < rect_count; i++) CHECK(rects[i].x >= 0 && rects[i].x + rects[i].w <= 640 && rects[i].y >= 24 && rects[i].y + rects[i].h <= 83);
            for (int i = 0; i < text_count; i++) {
                CHECK(strstr(texts[i].text, "...") == NULL);
                CHECK(texts[i].x >= FWH_PLATE_X && texts[i].x + texts[i].width <= FWH_PLATE_X + FWH_PLATE_W && texts[i].base > FWH_PLATE_Y && texts[i].base < FWH_PLATE_Y + FWH_PLATE_H);
            }
        }

    /* the markers: when they show */
    const fft_view_t v = view();
    fwh_enemy_t e[5];
    memset(e, 0, sizeof(e));
    for (int i = 0; i < 5; i++) { e[i].feet[0] = 10.0f + (float)i * 5.0f; e[i].feet[1] = 0.0f; e[i].feet[2] = -0.9f; e[i].height = 0.7f; }   /* ahead, 10 to 30 wu */
    fwh_mark_t m[FWH_LAST_MAX];
    memset(&d, 0, sizeof(d));
    d.state = FF_DIR_WAVE; d.wave = 3; d.to_spawn = 0;
    CHECK(fwh_marks(&v, &d, 0, e, 0, m) == 0);   /* none left: none */
    CHECK(fwh_marks(&v, &d, 4, e, 4, m) == 0);   /* four left: too many to mark */
    d.to_spawn = 1;
    CHECK(fwh_marks(&v, &d, 3, e, 2, m) == 0);   /* one still to be made: the wave is not down to its last yet */
    d.to_spawn = 0;
    d.state = FF_DIR_BREAK;
    CHECK(fwh_marks(&v, &d, 3, e, 3, m) == 0);   /* between waves: none */
    d.state = FF_DIR_WAVE;
    int n = fwh_marks(&v, &d, 3, e, 3, m);
    CHECK(n == 3 && m[0].on_screen && fabsf(m[0].x - 320.0f) < 0.5f && m[0].metres >= 29 && m[0].metres <= 33 && m[0].y < 240.0f);   /* 10 wu ahead is about 30 m: the marker over its head, up the screen */
    CHECK(m[1].on_screen && m[1].metres > m[0].metres && m[2].metres > m[1].metres);
    d.state = FF_DIR_FINISH;
    CHECK(fwh_marks(&v, &d, 1, e, 1, m) == 1);   /* the finish counts too */
    CHECK(fwh_marks(&v, &d, 3, e, 5, m) == 3);   /* never more than three */
    /* an enemy behind: an edge arrow at the bottom, no screen position */
    fwh_enemy_t behind = { { -12.0f, 0.0f, -0.9f }, 0.7f };
    d.state = FF_DIR_WAVE;
    n = fwh_marks(&v, &d, 1, &behind, 1, m);
    CHECK(n == 1 && !m[0].on_screen && fabsf(fabsf(m[0].arrow.bearing) - 3.1415927f) < 0.01f && m[0].arrow.y > 240.0f + 150.0f && m[0].metres >= 36 && m[0].metres <= 38);
    /* off to the side */
    fwh_enemy_t side = { { 3.0f, -20.0f, -0.9f }, 0.7f };
    n = fwh_marks(&v, &d, 1, &side, 1, m);
    CHECK(n == 1 && !m[0].on_screen && m[0].arrow.x > 320.0f + 200.0f);   /* to the right of the view */
    /* straight over the camera: no direction, skipped */
    fwh_enemy_t above = { { 0.0f, 0.0f, 30.0f }, 0.7f };
    CHECK(fwh_marks(&v, &d, 1, &above, 1, m) == 0);
    /* every marker's shapes stay inside the layout */
    for (int deg = 0; deg < 360; deg += 15) {
        const float r = (float)deg * 0.0174532925f;
        fwh_enemy_t one = { { cosf(r) * 14.0f, -sinf(r) * 14.0f, -0.9f }, 0.7f };
        n = fwh_marks(&v, &d, 1, &one, 1, m);
        CHECK(n == 1);
        float x[3], y[3];
        if (m[0].on_screen) fwh_mark_triangle(&m[0], x, y); else fhit_triangle(&m[0].arrow, 3.0f, x, y);
        for (int k = 0; k < 3; k++) CHECK(x[k] >= 0.0f && x[k] <= 640.0f && y[k] >= 0.0f && y[k] <= 480.0f);
    }

    if (failures) { printf("firefight_wavehud_test: %d failures\n", failures); return 1; }
    printf("firefight_wavehud_test: ok\n");
    return 0;
}
