/* tests/credits_draw_test <fonts.pak>: the carousel's timeline and the column's layout of credits_draw.c, with the real fonts and the real credits text. */
#include <stdio.h>
#include <string.h>
#include "credits_draw.h"
#include "font.h"

#define CHECK(condition) do { \
    if (!(condition)) { \
        fprintf(stderr, "credits_draw check failed at line %d (t %.2f, text \"%s\"): %s\n", __LINE__, g_t, g_text, #condition); \
        return 2; \
    } \
} while (0)

static float g_t;
static char g_text[96] = "";
static int g_bad, g_pictures, g_strip;
static const font_id_t font_of[3] = { FONT_INTERSTATE, FONT_LARGE, FONT_SMALL };

static void rec_rect(void *u, int x, int y, int w, int h, uint32_t argb) {
    (void)u; (void)argb;
    if (x < 0 || y < 0 || w <= 0 || h <= 0 || x + w > 640 || y + h > 480) g_bad = 1;
}
static int rec_width(void *u, mw_font_t f, const char *s, int pct) { (void)u; return font_width_scaled(font_of[f], s, pct); }
static void rec_text(void *u, mw_font_t f, int x, int baseline, const char *s, uint32_t argb, int pct) {
    (void)u;
    snprintf(g_text, sizeof(g_text), "%.90s", s);
    const int w = rec_width(NULL, f, s, pct);
    if (x < 0 || baseline < 8 || baseline > 470) g_bad = 1;
    if (baseline >= 428) { g_strip++; return; }                          /* the help strip's own text */
    if (x + w > CREDITS_COLUMN_X + CREDITS_COLUMN_W + 2) g_bad = 1;       /* the column keeps its width */
    if ((argb >> 24) && baseline > 80 && (baseline < CREDITS_TEXT_TOP || baseline > CREDITS_TEXT_BOTTOM)) g_bad = 1;   /* visible text stays between the header and the strip */
}
static void rec_picture(void *u, const credits_view_t *v) {
    (void)u;
    g_pictures++;
    if (v->alpha <= 0.0f || v->alpha > 1.0f) g_bad = 1;
    /* the quad always covers the screen: the push in and the drift never show an edge */
    if (v->x > 0.01f || v->y > 0.01f || v->x + v->w < 639.99f || v->y + v->h < 479.99f) g_bad = 1;
}
static void rec_gradient(void *u, int x, int y, int w, int h, uint32_t left, uint32_t right) {
    (void)u; (void)left; (void)right;
    if (x < 0 || y < 0 || w <= 0 || h <= 0 || x + w > 640 || y + h > 480) g_bad = 1;
}

int main(int argc, char **argv) {
    if (argc < 2) { fprintf(stderr, "usage: credits_draw_test fonts.pak\n"); return 2; }
    if (font_load(argv[1]) != 0) { fprintf(stderr, "fonts.pak not loaded\n"); return 1; }

    /* the schedule: worst case motion (the largest drift the pack builder writes), 20 pictures */
    credits_motion_t motion[20];
    for (int i = 0; i < 20; i++) motion[i] = (credits_motion_t){ 256, 282, (int16_t)(i & 1 ? 14 : -14), (int16_t)(i & 2 ? 8 : -8) };
    credits_view_t v[2];
    CHECK(credits_art_views(motion, 0, 1.0f, v) == 0 && credits_art_views(NULL, 5, 1.0f, v) == 0);
    int previous = 0, crossfades = 0;
    float last_alpha = 0.0f;
    for (g_t = -1.0f; g_t <= CREDITS_ART_SPAN + 5.0f; g_t += 0.05f) {
        const unsigned n = credits_art_views(motion, 20, g_t, v);
        CHECK(n == 1 || n == 2);
        CHECK(v[0].alpha == 1.0f && v[0].index >= previous && v[0].index < 20);
        CHECK(v[0].x <= 0.01f && v[0].y <= 0.01f && v[0].x + v[0].w >= 639.99f && v[0].y + v[0].h >= 479.99f);
        if (n == 2) {
            crossfades++;
            CHECK(v[1].index == v[0].index + 1 && v[1].alpha > 0.0f && v[1].alpha <= 1.0f);
            CHECK(v[1].x <= 0.01f && v[1].y <= 0.01f && v[1].x + v[1].w >= 639.99f && v[1].y + v[1].h >= 479.99f);
            CHECK(v[1].alpha + 0.001f >= last_alpha || v[0].index != previous);   /* the fade only rises */
            last_alpha = v[1].alpha;
        } else last_alpha = 0.0f;
        previous = v[0].index;
    }
    CHECK(previous == 19 && crossfades > 19 * (int)(CREDITS_ART_FADE / 0.05f) - 40);
    CHECK(credits_art_views(motion, 20, 0.0f, v) == 1 && v[0].index == 0);

    /* the column over the whole roll */
    credits_sink_t sink = { { NULL, rec_rect, rec_text, rec_width }, rec_picture, rec_gradient };
    for (g_t = 0.0f; g_t <= CREDITS_END; g_t += 0.25f) {
        g_bad = g_pictures = g_strip = 0;
        credits_frame_t f;
        credits_frame(g_t, &f);
        credits_draw_art(&sink, motion, 20, g_t, f.background);
        credits_draw_column(&sink, g_t, f.background);
        CHECK(!g_bad);
        CHECK(f.background > 0.0f ? g_pictures >= 1 : g_pictures == 0);
        CHECK(f.background > 0.5f ? g_strip >= 2 : 1);   /* START and B: SKIP while the art shows */
    }
    puts("credits_draw_test: ok");
    return 0;
}
