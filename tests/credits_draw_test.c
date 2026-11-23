/* tests/credits_draw_test <fonts.pak>: the carousel's timeline and the column's layout of credits_draw.c, with the real fonts and the real credits text.
 * Timeline: every window stays inside its texture, the crossfade is an eased, monotone, continuous curve with the outgoing picture opaque under it (no dip),
 * both pictures keep moving through a fade and nothing jumps at the handover, every move eases in and out, the roll fades in from black and out softly. */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "credits_draw.h"
#include "font.h"

#define CHECK(condition) do { \
    if (!(condition)) { \
        fprintf(stderr, "credits_draw check failed at line %d (t %.3f, text \"%s\"): %s\n", __LINE__, g_t, g_text, #condition); \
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
    /* the window is inside the texture and a real part of it: the picture always covers the whole screen */
    if (v->u0 < 0.0f || v->v0 < 0.0f || v->u1 > 1.0001f || v->v1 > 1.0001f || v->u1 - v->u0 < 0.1f || v->v1 - v->v0 < 0.1f) g_bad = 1;
}
static void rec_gradient(void *u, int x, int y, int w, int h, uint32_t left, uint32_t right) {
    (void)u; (void)left; (void)right;
    if (x < 0 || y < 0 || w <= 0 || h <= 0 || x + w > 640 || y + h > 480) g_bad = 1;
}


/* ---- the help strip: chips and labels measured, nothing overlaps, all inside the strip */
typedef struct { int x, y, w, h; uint32_t argb; } box_t;
static box_t sbox[512]; static int sbox_n;
typedef struct { int x, base, w; char text[40]; mw_font_t font; } stext_t;
static stext_t stexts[16]; static int stext_n;
static void s_rect(void *u, int x, int y, int w, int h, uint32_t argb) { (void)u; if (sbox_n < 512) sbox[sbox_n++] = (box_t){ x, y, w, h, argb }; }
static void s_text(void *u, mw_font_t f, int x, int b, const char *t, uint32_t argb, int pct) {
    (void)u; (void)argb;
    if (b >= 428 && stext_n < 16) { stexts[stext_n] = (stext_t){ x, b, rec_width(NULL, f, t, pct), "", f }; snprintf(stexts[stext_n].text, sizeof(stexts[0].text), "%s", t); stext_n++; }
}

#define N 20
static int inside(const credits_view_t *v) {
    return v->u0 >= 0.0f && v->v0 >= 0.0f && v->u1 <= 1.0001f && v->v1 <= 1.0001f && v->u1 - v->u0 >= 0.1f && v->v1 - v->v0 >= 0.1f;
}
static float window_gap(const credits_view_t *a, const credits_view_t *b) {
    return fabsf(a->u0 - b->u0) + fabsf(a->v0 - b->v0) + fabsf(a->u1 - b->u1) + fabsf(a->v1 - b->v1);
}

int main(int argc, char **argv) {
    if (argc < 2) { fprintf(stderr, "usage: credits_draw_test fonts.pak\n"); return 2; }
    if (font_load(argv[1]) != 0) { fprintf(stderr, "fonts.pak not loaded\n"); return 1; }

    /* the pictures: pans over a wide texture (a quarter of it wide), zooms in and out; the extremes the builder writes */
    credits_motion_t motion[N];
    for (int i = 0; i < N; i++) {
        const uint16_t u = CREDITS_ART_UNIT;
        if (i % 3 == 0) motion[i] = (credits_motion_t){ { 0, 0, u / 4 * 3, u }, { u / 4, 0, u / 4 * 3, u } };                  /* a pan right */
        else if (i % 3 == 1) motion[i] = (credits_motion_t){ { 0, 0, u, u }, { u / 10, u / 10, u / 5 * 4, u / 5 * 4 } };       /* a zoom in */
        else motion[i] = (credits_motion_t){ { u / 10, u / 10, u / 5 * 4, u / 5 * 4 }, { 0, 0, u, u } };                      /* a zoom out */
    }
    credits_view_t v[2], w[2];
    CHECK(credits_art_views(motion, 0, 1.0f, v) == 0 && credits_art_views(NULL, 5, 1.0f, v) == 0);

    /* the whole timeline in steps of 0.05 s: windows inside, the base picture opaque, the incoming fade rising smoothly from 0 to 1 */
    const float step = 0.05f, period = CREDITS_ART_SPAN / (float)N;
    int previous = 0, crossfades = 0;
    float last_alpha = 0.0f, worst_step = 0.0f;
    for (g_t = -1.0f; g_t <= CREDITS_ART_SPAN + 5.0f; g_t += step) {
        const unsigned n = credits_art_views(motion, N, g_t, v);
        CHECK(n == 1 || n == 2);
        CHECK(v[0].alpha == 1.0f && v[0].index >= previous && v[0].index < N && inside(&v[0]));   /* the base is opaque: the fade cannot dip */
        if (n == 2) {
            crossfades++;
            CHECK(v[1].index == v[0].index + 1 && v[1].alpha >= 0.0f && v[1].alpha <= 1.0f && inside(&v[1]));
            CHECK(v[1].alpha + 1e-6f >= last_alpha);                                  /* monotone */
            if (v[1].alpha - last_alpha > worst_step && last_alpha > 0.0f) worst_step = v[1].alpha - last_alpha;
            last_alpha = v[1].alpha;
        } else {
            CHECK(last_alpha == 0.0f || last_alpha > 0.98f);   /* a fade ends at 1 (the handover) and a new one starts from 0 */
            last_alpha = 0.0f;
        }
        previous = v[0].index;
    }
    CHECK(previous == N - 1 && crossfades >= (int)((float)(N - 1) * CREDITS_ART_FADE / step) - N);
    CHECK(worst_step <= 1.5f / CREDITS_ART_FADE * step * 1.05f);                   /* smoothstep: the steepest slope is 1.5 / fade */

    /* continuity at every handover and every fade start: the incoming picture does not move, jump or pop when it becomes the base */
    for (int i = 1; i < N; i++) {
        const float boundary = (float)i * period;
        g_t = boundary;
        CHECK(credits_art_views(motion, N, boundary - 0.0005f, v) == 2 && credits_art_views(motion, N, boundary + 0.0005f, w) >= 1);
        CHECK(v[1].index == i && w[0].index == i);
        CHECK(window_gap(&v[1], &w[0]) < 0.003f && v[1].alpha > 0.999f);                  /* the same window, fully faded in, then the base */
        CHECK(credits_art_views(motion, N, boundary - CREDITS_ART_FADE + 0.0005f, v) == 2 && v[1].alpha < 0.001f);   /* it starts from 0 */
        CHECK(credits_art_views(motion, N, boundary - CREDITS_ART_FADE - 0.0005f, w) == 1 && w[0].index == i - 1);
    }
    /* both pictures move through a fade: the outgoing one's window and the incoming one's change between two samples of the middle of the fade */
    g_t = 2.0f * period - CREDITS_ART_FADE / 2.0f;
    credits_art_views(motion, N, g_t, v);
    credits_art_views(motion, N, g_t + 0.25f, w);
    CHECK(window_gap(&v[0], &w[0]) > 0.0f && window_gap(&v[1], &w[1]) > 0.0f);

    /* every move eases in and out: the first and last half second travel far less than the middle half second */
    const float turn = period + CREDITS_ART_FADE;                                      /* picture 4's own turn (a pan: 4 % 3 = 1 is a zoom; use picture 3, a pan) */
    const float t0 = 3.0f * period - CREDITS_ART_FADE;
    credits_view_t at[6];
    credits_art_views(motion, N, t0 + 0.0f, v); credits_art_views(motion, N, t0 + 0.5f, w);
    at[0] = v[1].index == 3 ? v[1] : v[0]; at[1] = w[1].index == 3 ? w[1] : w[0];
    credits_art_views(motion, N, t0 + turn / 2.0f - 0.25f, v); credits_art_views(motion, N, t0 + turn / 2.0f + 0.25f, w);
    at[2] = v[0].index == 3 ? v[0] : v[1]; at[3] = w[0].index == 3 ? w[0] : w[1];
    credits_art_views(motion, N, t0 + turn - 0.5f - 0.0001f, v); credits_art_views(motion, N, t0 + turn - 0.0001f, w);
    at[4] = v[0].index == 3 ? v[0] : v[1]; at[5] = w[0].index == 3 ? w[0] : w[1];
    CHECK(at[0].index == 3 && at[2].index == 3 && at[4].index == 3);
    CHECK(window_gap(&at[0], &at[1]) * 4.0f < window_gap(&at[2], &at[3]) && window_gap(&at[4], &at[5]) * 4.0f < window_gap(&at[2], &at[3]));

    /* the roll's own fade: black to the first picture, the last out softly (a smoothstep: slow at both ends, monotone, no jump) */
    CHECK(credits_art_alpha(0.0f) == 0.0f && credits_art_alpha(1.0f) == 1.0f && credits_art_alpha(-1.0f) == 0.0f && credits_art_alpha(2.0f) == 1.0f);
    float prev = 0.0f;
    for (float a = 0.0f; a <= 1.0f; a += 0.01f) {
        const float k = credits_art_alpha(a);
        CHECK(k + 1e-6f >= prev && k - prev <= 0.016f);
        prev = k;
    }
    CHECK(credits_art_alpha(0.05f) < 0.01f && credits_art_alpha(0.95f) > 0.99f);      /* slow at both ends */

    /* the column and the art over the whole roll, as drawn */
    credits_sink_t sink = { { NULL, rec_rect, rec_text, rec_width, NULL, NULL, NULL, NULL }, rec_picture, rec_gradient, NULL, NULL };
    for (g_t = 0.0f; g_t <= CREDITS_END; g_t += 0.25f) {
        g_bad = g_pictures = g_strip = 0;
        credits_frame_t f;
        credits_frame(g_t, &f);
        credits_draw_art(&sink, motion, N, g_t, f.background);
        credits_draw_column(&sink, g_t, f.background);
        CHECK(!g_bad);
        CHECK(f.background > 0.0f ? g_pictures >= 1 || credits_art_alpha(f.background) == 0.0f : g_pictures == 0);
        CHECK(f.background > 0.5f ? g_strip >= 2 : 1);   /* START and B: SKIP while the art shows */
    }

    /* the squeeze that keeps flat quads beside HUD text: a left edge on the screen's side stays on it, the rest squeezes about the centre, 768 x 480 adds its margin */
    {
        float l, r;
        credits_squeeze_x(0.0f, 280.0f, 0.75f, 0.0f, &l, &r);
        CHECK(l == 0.0f && r == 320.0f + (280.0f - 320.0f) * 0.75f);
        credits_squeeze_x(30.0f, 330.0f, 0.75f, 0.0f, &l, &r);                              /* the bar under the header begins where the header's text does */
        CHECK(l == 320.0f + (30.0f - 320.0f) * 0.75f && r == 320.0f + (330.0f - 320.0f) * 0.75f);
        credits_squeeze_x(0.0f, 640.0f, 0.75f, 64.0f, &l, &r);                              /* the whole width: out to both sides of a 768 frame */
        CHECK(l == -64.0f && r == 704.0f);
        credits_squeeze_x(100.0f, 200.0f, 1.0f, 0.0f, &l, &r);                              /* 4:3: unchanged */
        CHECK(l == 100.0f && r == 200.0f);
    }
    /* the strip: [START] [B] SKIP in boxes that never overlap, inside the strip, at 4:3 spacing (the same boxes are placed at any aspect: the transform squeezes them together) */
    {
        credits_sink_t strip = { { NULL, s_rect, s_text, rec_width, NULL, NULL, NULL, NULL }, rec_picture, rec_gradient, NULL, NULL };
        sbox_n = stext_n = 0;
        credits_draw_column(&strip, 20.0f, 1.0f);
        CHECK(stext_n >= 2);                                                              /* START (inside its pill) and SKIP */
        int chip_lo[4], chip_hi[4], chips = 0;
        for (int i = 0; i < sbox_n; i++) {   /* the chip rects of the strip: 16 px tall (a plate) or 1 px rows of a disc, y 416 .. 436, narrower than the strip */
            if (sbox[i].y >= 416 && sbox[i].y < 436 && sbox[i].w < 100 && sbox[i].w > 1 && (sbox[i].h == 16 || sbox[i].h == 1)) {
                int j = 0;
                for (; j < chips; j++) if (sbox[i].x <= chip_hi[j] && sbox[i].x + sbox[i].w >= chip_lo[j]) break;   /* the same chip: its rows overlap */
                if (j == chips) { if (chips == 4) break; chip_lo[chips] = sbox[i].x; chip_hi[chips] = sbox[i].x + sbox[i].w; chips++; }
                else { if (sbox[i].x < chip_lo[j]) chip_lo[j] = sbox[i].x; if (sbox[i].x + sbox[i].w > chip_hi[j]) chip_hi[j] = sbox[i].x + sbox[i].w; }
            }
        }
        CHECK(chips == 2);                                                                /* the START pill and the B disc */
        CHECK(chip_hi[0] < chip_lo[1] || chip_hi[1] < chip_lo[0]);                         /* they do not overlap */
        for (int i = 0; i < stext_n; i++) {
            CHECK(stexts[i].x >= CREDITS_COLUMN_X && stexts[i].x + stexts[i].w <= 610);   /* inside the strip */
            int inside = 0, touches = 0;
            for (int c = 0; c < chips; c++) {
                if (stexts[i].x >= chip_lo[c] && stexts[i].x + stexts[i].w <= chip_hi[c]) inside = 1;
                else if (stexts[i].x < chip_hi[c] && stexts[i].x + stexts[i].w > chip_lo[c]) touches = 1;
            }
            CHECK(!touches);                                                              /* a label is inside its chip or clear of every chip */
            for (int k = i + 1; k < stext_n; k++) CHECK(stexts[i].x + stexts[i].w <= stexts[k].x || stexts[k].x + stexts[k].w <= stexts[i].x);   /* the labels do not overlap */
            if (!strcmp(stexts[i].text, "START")) CHECK(inside);                           /* START sits in its pill */
            if (!strcmp(stexts[i].text, "SKIP")) CHECK(!inside);                           /* SKIP is a word beside the chips */
        }
    }
    puts("credits_draw_test: ok");
    return 0;
}
