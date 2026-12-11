#include "credits_draw.h"
#include <sh4zam/shz_sh4zam.h>
#include "credits_art.h"
#include "dce_mem.h"

static float clampf(float v, float lo, float hi) { return shz_clampf(v, lo, hi); }
static float lerpf(float a, float b, float k) { return shz_lerpf(a, b, k); }

/* an ARGB colour at `a` times its own opacity */
static uint32_t fade(uint32_t argb, float a) {
    const float k = clampf(a, 0.0f, 1.0f) * (float)(argb >> 24);
    return (uint32_t)(k + 0.5f) << 24 | (argb & 0x00ffffffu);
}

static float smooth(float k) { k = clampf(k, 0.0f, 1.0f); return shz_smoothstepf(k, 0.0f, 1.0f); }

float credits_art_alpha(float background) { return smooth(background); }

/* one picture's view: its window, eased between its two windows over its own turn */
static void view_of(const credits_motion_t *m, unsigned index, unsigned count, float period, float t, float alpha, credits_view_t *v) {
    const float start = index ? (float)index * period - CREDITS_ART_FADE : 0.0f;
    const float end = index + 1 < count ? (float)(index + 1) * period : CREDITS_ART_SPAN;
    const float s = smooth((t - start) / (end - start));
    const float unit = (float)CREDITS_ART_UNIT;
    float w[4];
    for (int k = 0; k < 4; k++) w[k] = lerpf((float)m->start[k], (float)m->end[k], s) / unit;
    v->index = (int)index;
    v->alpha = alpha;
    v->u0 = w[0]; v->v0 = w[1]; v->u1 = w[0] + w[2]; v->v1 = w[1] + w[3];
}

unsigned credits_art_views(const credits_motion_t *motion, unsigned count, float t, credits_view_t out[2]) {
    if (!count || !motion) return 0;
    const float period = CREDITS_ART_SPAN / (float)count;
    unsigned i = t <= 0.0f ? 0u : (unsigned)(t / period);
    if (i >= count) i = count - 1;
    view_of(&motion[i], i, count, period, t, 1.0f, &out[0]);
    if (i + 1 < count && t >= (float)(i + 1) * period - CREDITS_ART_FADE) {
        view_of(&motion[i + 1], i + 1, count, period, t, smooth((t - ((float)(i + 1) * period - CREDITS_ART_FADE)) / CREDITS_ART_FADE), &out[1]);
        return 2;
    }
    return 1;
}

void credits_squeeze_x(float x0, float x1, float aspect, float edge, float *left, float *right) {
    *left = x0 <= 0.5f ? -edge : shz_lerpf(320.0f, x0, aspect);
    *right = x1 >= 639.5f ? 640.0f + edge : shz_lerpf(320.0f, x1, aspect);
}

void credits_draw_art(const credits_sink_t *s, const credits_motion_t *motion, unsigned count, float t, float alpha) {
    credits_view_t views[2];
    const unsigned n = credits_art_views(motion, count, t, views);
    alpha = credits_art_alpha(alpha);
    for (unsigned i = 0; i < n; i++) {
        views[i].alpha *= alpha;
        if (views[i].alpha > 0.0f) s->picture(s->base.user, &views[i]);
    }
}

/* a scrolling line: at its fractional baseline when the sink can (sub-pixel steps of about 0.75 px a frame look smooth, whole pixel ones alternate 0 and 1) */
static void put_text(const credits_sink_t *sink, mw_font_t font, int x, float baseline, const char *s, uint32_t argb, int pct) {
    if (sink->text_sub) sink->text_sub(sink->base.user, font, x, baseline, s, argb, pct);
    else sink->base.text(sink->base.user, font, x, (int)(baseline + 0.5f), s, argb, pct);
}

void credits_draw_column(const credits_sink_t *sink, float t, float alpha) {
    const mw_sink_t *s = &sink->base;
    const float shown = alpha;   /* the strip's own threshold reads the roll's opacity, the rest the eased one */
    alpha = credits_art_alpha(alpha);
    /* the scrim: solid, then fading out to the right */
    s->rect(s->user, 0, 0, CREDITS_COLUMN_SOLID, 480, fade(MW_SCRIM, alpha));
    sink->gradient(s->user, CREDITS_COLUMN_SOLID, 0, 120, 480, fade(MW_SCRIM, alpha), fade(MW_SCRIM, 0.0f));
    s->text(s->user, MW_FONT_HEADER, CREDITS_COLUMN_X, 70, "CREDITS", fade(MW_HEAD, alpha), MW_HEADER_SCALE);
    /* the bar under the header starts at the text's left edge, runs the column's width (about 300 px) and fades out to the right (batch 9) */
    sink->gradient(s->user, CREDITS_COLUMN_X, 80, CREDITS_BAR_W, 3, fade(MW_ACCENT, alpha), fade(MW_ACCENT, 0.0f));
    for (unsigned i = 0; i < credits_line_count; i++) {
        const credits_line_t *l = &credits_lines[i];
        const float base = credits_line_y(i, t) + 16.0f;
        if (l->kind == CREDITS_BLANK || base < CREDITS_TEXT_TOP - 24 || base > CREDITS_TEXT_BOTTOM + 24) continue;
        const float k = clampf((base - CREDITS_TEXT_TOP) / 24.0f, 0.0f, 1.0f) * clampf(((float)CREDITS_TEXT_BOTTOM - base) / 24.0f, 0.0f, 1.0f);
        if (k <= 0.0f) continue;
        if (l->kind == CREDITS_HEADER) {   /* headings: LARGE at 90 %, narrowed to fit the column */
            int pct = MW_ITEM_SCALE;
            const int w = s->width(s->user, MW_FONT_ITEM, l->text, pct);
            if (w > CREDITS_COLUMN_W) pct = pct * CREDITS_COLUMN_W / w;
            put_text(sink, MW_FONT_ITEM, CREDITS_COLUMN_X, base, l->text, fade(MW_HEAD, alpha * k), pct);
        } else {
            put_text(sink, MW_FONT_SMALL, CREDITS_COLUMN_X, base, l->text, fade(MW_BODY, alpha * k), 100);
        }
    }
    static const mw_hint_t skip[2] = { { MW_BTN_START, "" }, { MW_BTN_B, "SKIP" } };   /* START / B: SKIP: two chips, one word */
    if (shown > 0.5f) mw_help_strip(s, skip, 2, CREDITS_COLUMN_X, 610, 432, 408, 640);   /* gone with the art: the finale is its own picture */
}
