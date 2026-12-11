#include "menu_widgets.h"
#include "lang.h"
#include <string.h>
#include "dce_mem.h"

static const mw_theme_t mw_themes[3] = {
    /* FEET FIRST pass 1 (Gouache, 2026-11-03): one ice line per screen, the 3 px tick of the selected row; every other accent paper, the selected text white, no slab, no slash band */
    /* pass 2 (Gouache, 2026-11-03): one even dim over the whole backdrop, 65 % (166 / 255), no half fade (hold and end past the 768 wide edge); the warning red, failures only */
    { MW_HEAD, MW_BODY, MW_ITEM, MW_MUTE, MW_FAINT, MW_VALUE, MW_WHITE, MW_WASH_RGB, MW_PAPER, 0xffe0786cu, 0x5a96a5b2u, MW_TICK, 800, 800,
      249, 334, 604, MW_HEADER_SCALE, 30, 166, MW_VIGNETTE, 0, 0 },   /* 249, 334, 604: menu_draw.h MD_LIST_W, MD_CARD_X, MD_CARD_R; pitch 30: menu_draw.c list pitch, Gouache 2026-11-04 (was 40) */
    /* DOSSIER v2: white header and selection, paper text #C8D2DC, slate #7F97B0 small type and tick, a red only for a failure */
    { 0xffffffffu, 0xffc8d2dcu, 0xffc8d2dcu, 0xff7f97b0u, 0xff4a5866u, 0xffc8d2dcu, 0xffffffffu, 0x00141c26u, 0xffc8d2dcu, 0xffe0786cu, 0x667f97b0u, 0xff7f97b0u, 200, 360,
      274, 339, 599, 105, 24, 165, 100, 0, 1 },
    /* outside the menu pages (FIREFIGHT overlays, terminal, picker, gallery, credits, intro): today's widgets, amber, until their own pass */
    { MW_HEAD, MW_BODY, MW_ITEM, MW_MUTE, MW_FAINT, MW_VALUE, MW_INK, MW_WASH_RGB, MW_ACCENT, MW_WARN, 0x5a96a5b2u, MW_ACCENT, MW_WASH_HOLD_X, MW_WASH_END_X,
      249, 334, 604, MW_HEADER_SCALE, 40, MW_WASH_PEAK, MW_VIGNETTE, MW_BAND_ALPHA, 0 },
};
const mw_theme_t *mw_theme = &mw_themes[2], *mw_wash_theme = &mw_themes[0];
int mw_menu_page;
void mw_theme_set(int theme) { mw_theme = mw_wash_theme = &mw_themes[theme == 1]; mw_menu_page = 1; }
void mw_theme_end(void) { mw_theme = &mw_themes[2]; mw_menu_page = 0; }
int mw_dossier_loaded;
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
int mw_mp_saira;
#endif
int mw_dossier_pct(mw_font_t font, int pct) {
    static const int16_t nominal[3] = { MW_HEADER_SCALE, 84, 100 };
    const int p = pct * 100 / nominal[font];
    return p >= 95 && p <= 111 ? 100 : p;
}
#include "menu_theme_colours.h"

static int text_w(const mw_sink_t *s, mw_font_t font, const char *t, int scale_pct) { return s->width(s->user, font, t, scale_pct); }

/* ---- the language (lang.h, design D): mw_lang_sink puts lang_tr in front of a sink's text and width; English (NULL hook): the sink itself */
static void (*tr_text_of)(void *user, mw_font_t font, int x, int baseline, const char *s, uint32_t argb, int scale_pct);
static int (*tr_width_of)(void *user, mw_font_t font, const char *s, int scale_pct);
static void tr_text(void *user, mw_font_t font, int x, int baseline, const char *t, uint32_t argb, int pct) { tr_text_of(user, font, x, baseline, lang_tr(t), argb, pct); }
static int tr_width(void *user, mw_font_t font, const char *t, int pct) { return tr_width_of(user, font, lang_tr(t), pct); }
mw_sink_t mw_lang_sink(const mw_sink_t *s) {
    mw_sink_t out = *s;
    if (!lang_hook || s->text == tr_text) return out;   /* English: the sink itself */
    tr_text_of = s->text; tr_width_of = s->width;   /* one menu frame draws through one sink at a time */
    out.text = tr_text; out.width = tr_width;
    return out;
}

/* ---- chevrons: a triangle from one rect per column (left / right) or per row (up / down) */
void mw_chevron(const mw_sink_t *s, int x, int y, int h, mw_dir_t dir, uint32_t argb) {
    if (dir == MW_LEFT || dir == MW_RIGHT) {   /* 5 wide, h tall, apex on the far side */
        for (int i = 0; i < 5; i++) {
            int col = dir == MW_RIGHT ? i : 4 - i;
            int hh = h * (5 - i) / 5;
            if (hh < 1) hh = 1;
            s->rect(s->user, x + col, y + (h - hh) / 2, 1, hh, argb);
        }
    } else {                                   /* h wide, 5 tall, apex up or down */
        for (int j = 0; j < 5; j++) {
            int row = dir == MW_UP ? j : 4 - j;
            int ww = h * (j + 1) / 5;
            if (ww < 1) ww = 1;
            s->rect(s->user, x + (h - ww) / 2, y + row, ww, 1, argb);
        }
    }
}

/* ---- vertical centring */
__attribute__((noinline)) int mw_cap_height(mw_font_t font, int pct) {
    if (mw_dossier_text()) return ((font == MW_FONT_HEADER ? 12 : font == MW_FONT_ITEM ? 10 : 8) * mw_dossier_pct(font, pct) + 50) / 100;   /* Saira Medium 17 / 14 / 11 px: cap 12 / 10 / 8 */
    const int cap = font == MW_FONT_SMALL ? 10 : 13;
    return (cap * pct + 50) / 100;
}
int mw_text_centre_y(mw_font_t font, int pct, int box_y, int box_h) { return box_y + (box_h + mw_cap_height(font, pct)) / 2; }
int mw_cap_centre(mw_font_t font, int pct, int baseline) { return baseline - mw_cap_height(font, pct) / 2; }
void mw_chevron_cap(const mw_sink_t *s, int x, mw_font_t font, int pct, int baseline, int h, mw_dir_t dir, uint32_t argb) {
    const int centre = mw_cap_centre(font, pct, baseline);
    mw_chevron(s, x, dir == MW_UP || dir == MW_DOWN ? centre - 2 : centre - h / 2, h, dir, argb);
}

void mw_list_window(const int *heights, int count, int selected, int avail, int *first, int *shown) {
    int total = 0;
    for (int i = 0; i < count; i++) total += heights[i];
    if (total <= avail || count <= 0) { *first = 0; *shown = count; return; }
    if (selected < 0) selected = 0;
    if (selected >= count) selected = count - 1;
    int a = selected, b = selected, used = heights[selected];
    for (;;) {   /* grow around the selected row, alternately below and above, while the window holds */
        int grew = 0;
        if (b + 1 < count && used + heights[b + 1] <= avail) { used += heights[++b]; grew = 1; }
        if (a > 0 && used + heights[a - 1] <= avail) { used += heights[--a]; grew = 1; }
        if (!grew) break;
    }
    *first = a; *shown = b - a + 1;
}

/* ---- tab strip */
#define TAB_GAP 14
void mw_tab_window(const int *widths, int count, int sel, int room, int gap, int *lo, int *hi) {
    int a = sel, b = sel;
    if (count <= 0) { *lo = *hi = 0; return; }
    if (sel < 0) sel = a = b = 0;
    if (sel >= count) sel = a = b = count - 1;
    int used = widths[sel];
    for (;;) {
        int grew = 0;
        if (b + 1 < count && used + gap + widths[b + 1] <= room) { used += gap + widths[b + 1]; b++; grew = 1; }
        if (a - 1 >= 0 && used + gap + widths[a - 1] <= room) { used += gap + widths[a - 1]; a--; grew = 1; }
        if (!grew) break;
    }
    *lo = a; *hi = b;
}

int s_tab_tight;   /* menu pages: the underline close under the words; viewer and FIREFIGHT keep theirs */
void mw_draw_tabs(const mw_sink_t *s, const char *const *names, int count, int sel, int x0, int x1, int baseline, int *lo_out, int *hi_out) {
    int widths[16], lo, hi;
    if (count > 16) count = 16;
    for (int i = 0; i < count; i++) widths[i] = text_w(s, MW_FONT_SMALL, names[i], 100);
    mw_tab_window(widths, count, sel, x1 - x0 - 24, TAB_GAP, &lo, &hi);
    int x = x0 + (lo > 0 ? 12 : 0);
    if (lo > 0) mw_chevron_cap(s, x0, MW_FONT_SMALL, 100, baseline, 9, MW_LEFT, MW_ACCENT);
    for (int i = lo; i <= hi; i++) {
        s->text(s->user, MW_FONT_SMALL, x, baseline, names[i], i == sel ? MW_WHITE : MW_MUTE, 100);
        if (i == sel) s->rect(s->user, x - 2, baseline + (s_tab_tight ? 2 : 6), widths[i] + 4, mw_theme->rules ? 1 : 2, MW_ACCENT);   /* DOSSIER: a hairline */
        x += widths[i] + TAB_GAP;
    }
    if (hi < count - 1) mw_chevron_cap(s, x1 - 5, MW_FONT_SMALL, 100, baseline, 9, MW_RIGHT, MW_ACCENT);
    if (lo_out) *lo_out = lo;
    if (hi_out) *hi_out = hi;
}

/* ---- scrollbar */
#define SB_W 3
#define SB_TRI_W 7
void mw_scrollbar_layout(mw_scrollbar_t *bar, int x, int y, int h, int first, int visible, int total) {
    if (total < 1) total = 1;
    if (visible > total) visible = total;
    if (first < 0) first = 0;
    if (first > total - visible) first = total - visible;
    bar->x = x; bar->y = y; bar->w = SB_W; bar->h = h;
    bar->first = first; bar->visible = visible; bar->total = total;
    int thumb = h * visible / total;
    if (thumb < 14) thumb = 14;
    if (thumb > h) thumb = h;
    bar->thumb_h = thumb;
    bar->thumb_y = total > visible ? y + (h - thumb) * first / (total - visible) : y;
    bar->more_up = first > 0;
    bar->more_down = first + visible < total;
}

void mw_scrollbar_draw(const mw_sink_t *s, const mw_scrollbar_t *bar) {
    if (bar->total <= bar->visible) return;   /* nothing hidden: no bar */
    s->rect(s->user, bar->x, bar->y, bar->w, bar->h, 0x733c5a73u);
    s->rect(s->user, bar->x, bar->thumb_y, bar->w, bar->thumb_h, MW_ACCENT);
    if (bar->more_up) mw_chevron(s, bar->x + SB_W / 2 - SB_TRI_W / 2, bar->y - 10, SB_TRI_W, MW_UP, MW_ACCENT);
    if (bar->more_down) mw_chevron(s, bar->x + SB_W / 2 - SB_TRI_W / 2, bar->y + bar->h + 5, SB_TRI_W, MW_DOWN, MW_ACCENT);
}

mw_hit_t mw_scrollbar_hit(const mw_scrollbar_t *bar, int mx, int my) {
    if (bar->total <= bar->visible) return MW_HIT_NONE;
    int cx = bar->x + SB_W / 2;
    if (mx < cx - SB_TRI_W / 2 || mx > cx + SB_TRI_W / 2) return MW_HIT_NONE;
    if (bar->more_up && my >= bar->y - 10 && my < bar->y - 5) return MW_HIT_UP;
    if (bar->more_down && my >= bar->y + bar->h + 5 && my < bar->y + bar->h + 10) return MW_HIT_DOWN;
    if (my < bar->y || my >= bar->y + bar->h) return MW_HIT_NONE;
    return my >= bar->thumb_y && my < bar->thumb_y + bar->thumb_h ? MW_HIT_THUMB : MW_HIT_TRACK;
}

int mw_scrollbar_first_at(const mw_scrollbar_t *bar, int my) {
    int range = bar->h - bar->thumb_h, span = bar->total - bar->visible;
    if (span <= 0 || range <= 0) return 0;
    int top = my - bar->thumb_h / 2 - bar->y;
    if (top < 0) top = 0;
    if (top > range) top = range;
    return (top * span + range / 2) / range;
}

int mw_window_first(int selected, int visible, int total) {
    if (total <= visible) return 0;
    int first = selected - visible / 2;
    if (first < 0) first = 0;
    if (first > total - visible) first = total - visible;
    return first;
}

/* ---- buttons */
static const struct { const char *label; uint32_t colour; } buttons[MW_BTN_COUNT] = {
    { "A", 0xffd73c3cu }, { "B", 0xffe1be32u }, { "X", 0xff3c78dcu }, { "Y", 0xff46b45au },   /* the Dreamcast pad's own button colours */
    { "LT", 0xff96a0afu }, { "RT", 0xff96a0afu }, { "START", 0xffc8cdd7u }, { "UP/DOWN", 0xff96a0afu }, { "LEFT/RIGHT", 0xff96a0afu }
};
static const char *const key_labels[MW_BTN_COUNT] = { "ENTER", "ESC", "X", "Y", "Q", "E", "ENTER", "UP/DOWN", "LEFT/RIGHT" };   /* the keyboard's menu keys (controls_dc.c: Enter, Escape, Q / PgUp, E / PgDn) */
static int keyboard_keys;
void mw_set_keyboard_keys(int on) { keyboard_keys = on != 0; }
int mw_keyboard_keys(void) { return keyboard_keys; }
const char *mw_button_label(mw_button_t b) { return keyboard_keys ? key_labels[b] : buttons[b].label; }
#define CHIP_H 16
#define CHIP_R 8

static int isqrt(int v) { int r = 0; while ((r + 1) * (r + 1) <= v) r++; return r; }

int mw_chip_width(const mw_sink_t *s, mw_button_t b) {
    if (b <= MW_BTN_Y && !keyboard_keys && !mw_theme->rules) return 2 * CHIP_R;
    int w = text_w(s, MW_FONT_SMALL, mw_button_label(b), 100) + 8;
    return w < 14 ? 14 : w;
}

int mw_chip(const mw_sink_t *s, mw_button_t b, int x, int baseline) {
    int w = mw_chip_width(s, b), top = baseline - 12;
    if (mw_theme->rules) {   /* DOSSIER v2: every key an outlined paper cap, its name in paper (no pad colours) */
        s->rect(s->user, x, top, w, 1, MW_ACCENT); s->rect(s->user, x, top + CHIP_H - 1, w, 1, MW_ACCENT);
        s->rect(s->user, x, top, 1, CHIP_H, MW_ACCENT); s->rect(s->user, x + w - 1, top, 1, CHIP_H, MW_ACCENT);
        s->text(s->user, MW_FONT_SMALL, x + (w - text_w(s, MW_FONT_SMALL, mw_button_label(b), 100)) / 2, mw_text_centre_y(MW_FONT_SMALL, 100, top, CHIP_H), mw_button_label(b), MW_ACCENT, 100);
    } else if (b <= MW_BTN_Y && !keyboard_keys) {   /* a disc: one rect per row */
        for (int dy = 0; dy < CHIP_H; dy++) {
            int d = 2 * dy - (CHIP_H - 1), hw = isqrt((4 * CHIP_R * CHIP_R - d * d) / 4);
            s->rect(s->user, x + CHIP_R - hw, top + dy, 2 * hw, 1, buttons[b].colour);
        }
        s->text(s->user, MW_FONT_SMALL, x + (w - text_w(s, MW_FONT_SMALL, buttons[b].label, 100)) / 2, mw_text_centre_y(MW_FONT_SMALL, 100, top, CHIP_H), buttons[b].label, 0xff0a0e14u, 100);
    } else {               /* a plate with the colour on its top edge */
        s->rect(s->user, x, top, w, CHIP_H, 0xff283a4eu);
        s->rect(s->user, x, top, w, 1, keyboard_keys ? 0xff96a0afu : buttons[b].colour);   /* a key: a grey box, the START box's shape */
        s->text(s->user, MW_FONT_SMALL, x + (w - text_w(s, MW_FONT_SMALL, mw_button_label(b), 100)) / 2, mw_text_centre_y(MW_FONT_SMALL, 100, top, CHIP_H), mw_button_label(b), 0xffd7e8f4u, 100);
    }
    return w;
}

void mw_help_strip(const mw_sink_t *s, const mw_hint_t *hints, int count, int x0, int x1, int baseline, int strip_y, int screen_w) {
    if (strip_y < 480) { s->rect(s->user, 0, strip_y, screen_w, 480 - strip_y, MW_SCRIM); s->rect(s->user, x0, strip_y, x1 - x0, 1, MW_RULE); }
    int x = x0;
    for (int i = 0; i < count; i++) {
        x += mw_chip(s, hints[i].button, x, baseline) + 5;
        s->text(s->user, MW_FONT_SMALL, x, baseline, hints[i].label, MW_BODY, 100);
        x += text_w(s, MW_FONT_SMALL, hints[i].label, 100) + 18;
    }
}

/* ---- text */
static void hard_spaces(char *p, size_t n) { for (size_t i = 0; i < n; i++) if (p[i] == MW_HARD_SPACE) p[i] = ' '; }   /* a word's MW_HARD_SPACE is measured and drawn as ' ' */
/* F-LANG-JA (#418): a Japanese character is two bytes, both >= 0x80 (tools/lang_strings.py encode_ja); a cut at byte k must not land between them. The largest
 * pair boundary at or below k; Latin-1 and Cyrillic text (one byte a character) keep k. */
size_t mw_cut_floor(const char *s, size_t k) {
    if (lang_get() != LANG_JA) return k;
    size_t i = 0, last = 0;
    while (i < k && s[i]) {
        last = i;
        i += ((unsigned char)s[i] >= 0x80 && (unsigned char)s[i + 1] >= 0x80) ? 2 : 1;
    }
    return i == k ? k : last;
}
/* the byte length of the character at s (2 for a ja pair, else 1) */
size_t mw_char_len(const char *s) {
    return lang_get() == LANG_JA && (unsigned char)s[0] >= 0x80 && (unsigned char)s[1] >= 0x80 ? 2 : 1;
}

static int wrap_lines(const mw_sink_t *s, mw_font_t font, int x, int baseline, const char *text, uint32_t argb, int max_w, int lead, int max_lines, int scale_pct, int draw);
static int wrap(const mw_sink_t *s, mw_font_t font, int x, int baseline, const char *text, uint32_t argb, int max_w, int lead, int max_lines, int scale_pct, int draw) {
    text = lang_tr(text);   /* the whole text in the language first; its lines are pieces of it (lang_raw: no lookup of a piece) */
    lang_raw++;
    const int n = wrap_lines(s, font, x, baseline, text, argb, max_w, lead, max_lines, scale_pct, draw);
    lang_raw--;
    return n;
}
static int wrap_lines(const mw_sink_t *s, mw_font_t font, int x, int baseline, const char *text, uint32_t argb, int max_w, int lead, int max_lines, int scale_pct, int draw) {
    /* line and trial are 160 bytes; nothing is ever written past either: a word is taken in pieces of at most 158 bytes, a line only grows while it still has room for ' ' + the word + NUL, and a word that is
     * wider than the whole line (or longer than a piece) is broken hard at the width, never left to run past the box. NULL and empty text draw nothing. */
    char line[160], trial[160];
    int lines = 0, n = 0;
    line[0] = 0;
    if (!text) return 0;
    while (*text && lines < max_lines) {
        while (*text == ' ') text++;
        if (!*text) break;
        const char *end = text;
        while (*end && *end != ' ') end++;
        size_t len = (size_t)(end - text);
        int piece = 0;   /* the word is longer than one buffer piece */
        if (len > sizeof(line) - 2) { len = sizeof(line) - 2; piece = 1; }
        dce_memcpy(trial, text, len);
        trial[len] = 0;
        hard_spaces(trial, len);
        if (piece || text_w(s, font, trial, scale_pct) > max_w) {   /* wider than a whole line: it starts a line of its own and is cut at the width */
            if (n) {   /* the open line ends first */
                if (draw) s->text(s->user, font, x, baseline + lines * lead, line, argb, scale_pct);
                lines++; n = 0; line[0] = 0;
                continue;
            }
            size_t k = mw_cut_floor(trial, len);
            while (k > 1) {
                trial[k] = 0;
                if (text_w(s, font, trial, scale_pct) <= max_w) break;
                k = mw_cut_floor(trial, k - 1);
            }
            if (k < mw_char_len(trial)) k = mw_char_len(trial);   /* one character at least: the loop always ends */
            trial[k] = 0;
            if (draw && lines < max_lines) s->text(s->user, font, x, baseline + lines * lead, trial, argb, scale_pct);
            lines++;
            text += k;
            continue;
        }
        if (n && (size_t)n + 1 + len <= sizeof(line) - 1) {
            dce_memcpy(trial, line, (size_t)n); trial[n] = ' '; dce_memcpy(trial + n + 1, text, len); trial[n + 1 + (int)len] = 0;
            hard_spaces(trial + n + 1, len);
        }
        if (n && ((size_t)n + 1 + len > sizeof(line) - 1 || text_w(s, font, trial, scale_pct) > max_w)) {   /* the word does not fit (or the buffer is full): flush the line, retry the word on the next */
            if (draw) s->text(s->user, font, x, baseline + lines * lead, line, argb, scale_pct);
            lines++; n = 0; line[0] = 0;
            continue;
        }
        dce_memcpy(line, trial, strlen(trial) + 1);
        n = (int)strlen(line);
        text = end;
    }
    if (n && lines < max_lines) {
        if (draw) s->text(s->user, font, x, baseline + lines * lead, line, argb, scale_pct);
        lines++;
    }
    return lines;
}

int mw_wrap(const mw_sink_t *s, mw_font_t font, int x, int baseline, const char *text, uint32_t argb, int max_w, int lead, int max_lines, int scale_pct) {
    return wrap(s, font, x, baseline, text, argb, max_w, lead, max_lines, scale_pct, 1);
}

int mw_wrap_lines(const mw_sink_t *s, mw_font_t font, const char *text, int max_w, int scale_pct) {
    return wrap(s, font, 0, 0, text, 0, max_w, 0, 64, scale_pct, 0);
}

void mw_text_right(const mw_sink_t *s, mw_font_t font, int right, int baseline, const char *text, uint32_t argb, int scale_pct) {
    s->text(s->user, font, right - text_w(s, font, text, scale_pct), baseline, text, argb, scale_pct);
}

int mw_wrap_fit(const mw_sink_t *s, mw_font_t font, int x, int baseline, const char *text, uint32_t argb, int max_w, int lead, int bottom, int pct, int floor_pct) {
    int p = pct, pitch = lead, n = 0;
    for (;; p -= 5) {
        if (p < floor_pct) p = floor_pct;
        pitch = lead * p / 100;
        if (pitch < mw_cap_height(font, p) + 3) pitch = mw_cap_height(font, p) + 3;
        n = mw_wrap_lines(s, font, text, max_w, p);
        if (baseline + (n - 1) * pitch <= bottom || p == floor_pct) break;
    }
    wrap(s, font, x, baseline, text, argb, max_w, pitch, 64, p, 1);
    return n * pitch;
}

/* As mw_wrap at pct, by words, and the last line never one word alone (Gouache 2026-12-01): the line before gives it its last word when that still fits.
 * Plain spaces only (no MW_HARD_SPACE, no word wider than the line: 0, the caller wraps it as before). Returns the lines drawn. */
int mw_wrap_widow(const mw_sink_t *s, mw_font_t font, int x, int baseline, const char *text, uint32_t argb, int max_w, int lead, int pct) {
    enum { MAXL = 16 };
    int start[MAXL], end[MAXL], n = 0;
    char buf[256];
    const int len = (int)strlen(text);
    if (len >= (int)sizeof(buf) || memchr(text, MW_HARD_SPACE, (size_t)len)) return 0;
    for (int i = 0; i < len && n < MAXL;) {
        while (i < len && text[i] == ' ') i++;
        if (i >= len) break;
        int j = i, last = -1;
        for (;;) {   /* the longest run of whole words from i that fits */
            int k = j;
            while (k < len && text[k] != ' ') k++;
            dce_memcpy(buf, text + i, (size_t)(k - i)); buf[k - i] = 0;
            if (text_w(s, font, buf, pct) > max_w) break;
            last = k;
            if (k >= len) break;
            j = k + 1;
        }
        if (last < 0) return 0;   /* a word wider than the line */
        start[n] = i; end[n] = last; n++;
        i = last;
    }
    if (n >= 2 && !memchr(text + start[n - 1], ' ', (size_t)(end[n - 1] - start[n - 1]))) {   /* a widow: pull the last word of the line before down */
        int sp = end[n - 2] - 1;
        while (sp > start[n - 2] && text[sp] != ' ') sp--;
        if (sp > start[n - 2]) {
            dce_memcpy(buf, text + sp + 1,
                (size_t)(end[n - 1] - sp - 1)); buf[end[n - 1] - sp - 1] = 0;
            if (text_w(s, font, buf, pct) <= max_w) { end[n - 2] = sp; start[n - 1] = sp + 1; }
        }
    }
    for (int l = 0; l < n; l++) {
        dce_memcpy(buf, text + start[l], (size_t)(end[l] - start[l])); buf[end[l] - start[l]] = 0;
        s->text(s->user, font, x, baseline + l * lead, buf, argb, pct);
    }
    return n;
}

/* Two runs under one fit (F-CONTRACT-LEDGER-DIM): text then dim, one scale for both, the last line of the pair at or above bottom, else both shrink together to the floor. Returns the height of both. */
int mw_wrap_fit2(const mw_sink_t *s, mw_font_t font, int x, int baseline, const char *text, uint32_t argb, const char *dim, uint32_t dim_argb, int max_w, int lead, int bottom, int pct, int floor_pct) {
    int p = pct, pitch = lead, n = 0, d = 0;
    for (;; p -= 5) {
        if (p < floor_pct) p = floor_pct;
        pitch = lead * p / 100;
        if (pitch < mw_cap_height(font, p) + 3) pitch = mw_cap_height(font, p) + 3;
        n = text && text[0] ? mw_wrap_lines(s, font, text, max_w, p) : 0;
        d = dim && dim[0] ? mw_wrap_lines(s, font, dim, max_w, p) : 0;
        if (baseline + (n + d - 1) * pitch <= bottom || p == floor_pct) break;
    }
    if (n) wrap(s, font, x, baseline, text, argb, max_w, pitch, 64, p, 1);
    if (d) wrap(s, font, x, baseline + n * pitch, dim, dim_argb, max_w, pitch, 64, p, 1);
    return (n + d) * pitch;
}

int mw_fit_scale(const mw_sink_t *s, mw_font_t font, const char *text, int max_width, int pct, int floor_pct) {
    for (int p = pct; p > floor_pct; p -= 5) if (text_w(s, font, text, p) <= max_width) return p;
    return floor_pct;
}

static int text_fit(const mw_sink_t *s, mw_font_t font, int x, int baseline, const char *text, uint32_t argb, int max_width, int pct, int floor_pct, int align_right);
int mw_text_fit(const mw_sink_t *s, mw_font_t font, int x, int baseline, const char *text, uint32_t argb, int max_width, int pct, int floor_pct, int align_right) {
    text = lang_tr(text);   /* in the language before it is measured and cut (a cut text is a piece: lang_raw) */
    lang_raw++;
    const int w = text_fit(s, font, x, baseline, text, argb, max_width, pct, floor_pct, align_right);
    lang_raw--;
    return w;
}
static int text_fit(const mw_sink_t *s, mw_font_t font, int x, int baseline, const char *text, uint32_t argb, int max_width, int pct, int floor_pct, int align_right) {
    char buffer[96];
    const int p = mw_fit_scale(s, font, text, max_width, pct, floor_pct);
    int w = text_w(s, font, text, p);
    if (w > max_width) {   /* below the floor: the text loses its end, "..." takes its place */
        size_t n = strlen(text);
        if (n > sizeof(buffer) - 4) n = mw_cut_floor(text, sizeof(buffer) - 4);
        while (n > 1) {
            dce_memcpy(buffer, text, n);
            dce_memcpy(buffer + n, "...", 4);
            if (text_w(s, font, buffer, p) <= max_width) break;
            n = mw_cut_floor(text, n - 1);
        }
        if (n <= 1) { const size_t c = mw_char_len(text); dce_memcpy(buffer, text, c); dce_memcpy(buffer + c, "...", 4); }
        text = buffer;
        w = text_w(s, font, buffer, p);
    }
    s->text(s->user, font, align_right ? x - w : x, baseline, text, argb, p);
    return w;
}

/* ---- surfaces */

int mw_glow_alpha(uint64_t now) {
    unsigned g = (unsigned)((now / 8) % 100);
    if (g > 50) g = 100 - g;
    return 0x38 + (int)g / 3;
}

void mw_selected_bar(const mw_sink_t *s, int x, int y, int w, int h, int pulse) {
    if (pulse < 0) pulse = 0;
    if (pulse > 50) pulse = 50;
    if (s->glow) s->glow(s->user, x, y, w, h);
    else s->rect(s->user, x, y, w, h, ((uint32_t)(0x38 + pulse / 3) << 24) | MW_ACCENT_RGB);
    s->rect(s->user, x, y, 3, h, MW_ACCENT);
}

void mw_card(const mw_sink_t *s, int x, int y, int w, int h) {
    s->rect(s->user, x, y, w, h, MW_CARD);
    s->rect(s->user, x, y, w, 2, (0xe6u << 24) | MW_ACCENT_RGB);
}
