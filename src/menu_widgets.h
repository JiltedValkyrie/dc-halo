#ifndef DCE_MENU_WIDGETS_H
#define DCE_MENU_WIDGETS_H
#include <stddef.h>
#include <stdint.h>

/* Menu widgets of the list + card layout (docs/archive/ui/MENU_LAYOUT.md): chevrons, the windowed tab strip, a scrollbar that is only a progress
 * indicator, controller button chips, the full-width help strip, word wrap, the selected-row bar and the card. They draw through a small
 * sink (rect, text, width), so the title menu (CPU frame), the resident pause menu and the gallery (HUD quads) share one set and the host
 * tests run them without a screen. No dependency on menu state. All coordinates are 640x480 menu pixels; text y is a BASELINE.
 * Colours are 0xAARRGGBB. Nothing here is OpenCE behaviour (focus, back and sounds stay in menu.c); this is a port layout. */

typedef enum { MW_FONT_HEADER, MW_FONT_ITEM, MW_FONT_SMALL } mw_font_t;   /* INTERSTATE, LARGE, SMALL (font.h) */

typedef struct {
    void *user;
    void (*rect)(void *user, int x, int y, int w, int h, uint32_t argb);                                 /* blended fill */
    void (*text)(void *user, mw_font_t font, int x, int baseline, const char *s, uint32_t argb, int scale_pct);
    int (*width)(void *user, mw_font_t font, const char *s, int scale_pct);
    /* The glowing bar behind the selected row (optional: NULL draws it as a plain rect). The title menu's CPU frame cannot animate it without redrawing the page, so its
     * sink only records the rectangle and the PVR draws the bar under the frame with the pulse of mw_glow_alpha (scene.c): the page is drawn when it changes, not every frame. */
    void (*glow)(void *user, int x, int y, int w, int h);
    /* A level banner (menu_sink_frame.c, src/menu_banner.c): the title menu's frame sink only; NULL (the resident pause and gallery sinks) = no pictures, the page keeps its text.
     * set MW_IMAGE_BEGIN starts a page (the last request is forgotten), MW_IMAGE_END ends it (no request this page: the banners are freed). Any other set asks for
     * banner `id` of that set at x, y, w, h: returns 1 when it is drawn this page (the page moves its card for it), 0 when not. */
    int (*image)(void *user, int set, int id, int x, int y, int w, int h);
    /* A pop-up's own layer (optional: NULL = draw order is the layering, the title menu's CPU frame). The HUD quads of the resident pause go into the PVR's translucent list, which
     * sorts by depth, not by order: every page rect at one depth and every letter nearer (hud.c), so a page's rows read through a later card (#264, her b13 shot 2026-11-10). Between up 1 and
     * up 0 everything sits in front of the page (menu_sink_hud.c hud_layer). Every pop-up (pop_card, confirm_card, the load error, the MULTIPLAYER failure) opens and closes it. */
    void (*layer)(void *user, int up);
    /* A rect that fades from argb_left to argb_right across its width (the lobby's and the carnage's team wash, alpha 150 -> 0). OPTIONAL and LAST (the positional sinks of the tests
     * stay in order): NULL = no gradient, mw_grad returns 0 and the page draws NO wash (Gouache 2026-11-20: a gradient or none, never steps). The title menu's CPU frame dithers the
     * 4 bit alpha, the HUD quads are one Gouraud quad. */
    void (*grad)(void *user, int x, int y, int w, int h, uint32_t argb_left, uint32_t argb_right);
} mw_sink_t;
static inline int mw_grad(const mw_sink_t *s, int x, int y, int w, int h, uint32_t argb_left, uint32_t argb_right) {
    if (!s->grad || w <= 0 || h <= 0) return 0;
    s->grad(s->user, x, y, w, h, argb_left, argb_right);
    return 1;
}
mw_sink_t mw_lang_sink(const mw_sink_t *s);   /* lang.h: the sink with lang_tr in front of its text and width; English, the sink itself */
static inline void mw_layer(const mw_sink_t *s, int up) { if (s->layer) s->layer(s->user, up); }
#define MW_IMAGE_BEGIN (-1)
#define MW_IMAGE_END (-2)
#define MW_IMAGE_SP 0   /* the campaign's level banners (menu_banners_sp.pak, id = map index) */
#define MW_IMAGE_MP 1   /* the match maps' banners (menu_banners_mp.pak, id = mp_maps order) */

/* palette: FEET FIRST (docs/archive/ui/SETTINGS_REARRANGE.md section 9): one accent, amber */
#define MW_ACCENT   0xffffba38u
#define MW_ACCENT_RGB 0x00ffba38u
#define MW_HEAD     0xffdee4e8u
#define MW_WHITE    0xfff4f7f9u
#define MW_BODY     0xffdee4e8u
#define MW_ITEM     0xffdee4e8u
#define MW_MUTE     0xff808e98u
#define MW_FAINT    0xff5e6a74u
#define MW_VALUE    0xffdee4e8u
#define MW_WARN     0xffffd796u
#define MW_SCRIM    0xcc060a10u   /* list scrim and strips */
#define MW_CARD     0xb8060a10u
/* F-POPUP-OPACITY (her ask 2026-11-10: "don't make the pop-up background so transparent, it's confusing"; the value is Gouache's: solid, a card is paper): the one opacity
 * of every pop-up card that opens over a page's rows (the pause confirm #215, the FILTER note #199, COULD NOT LOAD LEVEL and the hop, the MULTIPLAYER failure card), and one
 * colour per theme for them (Gouache: FEET FIRST 001122, DOSSIER 112233, a step up from the panel's black so the card's edge reads). Both sit on the title frame's
 * 4 bit steps (ARGB4444: a channel is a multiple of 0x11), so the title's CPU frame and the pause's quads draw the same colour. */
#define MW_POP_ALPHA 0xffu
#define MW_POP_RGB (mw_theme->rules ? 0x112233u : 0x001122u)
#define MW_POP_BG ((MW_POP_ALPHA << 24) | MW_POP_RGB)
#define MW_RULE     0xff4a565eu
/* The wash over the title scene (scene.c scene_set_wash): PVR Gouraud quads under the frame, so the page's pixels stay empty over them */
#define MW_WASH_RGB 0x00050a12u
#define MW_WASH_PEAK 190u         /* left ramp: this alpha at x 0 */
#define MW_WASH_HOLD_X 280        /* flat to the list's right edge */
#define MW_WASH_END_X 400         /* ... 0 here */
#define MW_WASH_FULL 165u         /* a full-width page */
#define MW_VIGNETTE 120u          /* top and bottom strips, at the screen's edge */
#define MW_VIGNETTE_H 64
#define MW_BAND_ALPHA 26u         /* the slash band, steel */
#define MW_BAND_RGB 0x007896aau
#define MW_INK 0xff060a10u         /* text on the amber slab */
#define MW_PAPER 0xffdee4e8u       /* FEET FIRST pass 1 (Gouache, 2026-11-03): every accent but the tick */
#define MW_TICK 0xff8fb8d8u        /* ... and the tick of the selected row, ice (Gouache 2026-11-03, CE HUD blue; amber went on her word) */
enum { MW_WASH_OFF, MW_WASH_LEFT, MW_WASH_ALL };
/* F-TITLE-LOCKUP (her go 2026-11-03, Gouache's lockup v2 sheet): the title logo 1.44x (576 wide, was 400), centred inside the 32 px TV safe edge, top 105 (scene.c draws
 * it); "DREAMCAST EVOLVED" under it in the header face at native size, tracked 9 px, one cap (13 px) below the logo (menu_draw.c page_title) */
#define MW_TITLE_LOGO_W 460       /* her order 2026-11-04: 20 % smaller than the 576 of F-TITLE-LOCKUP (corner logo unchanged) */
#define MW_TITLE_LOGO_H 69        /* logo_title.argb's 800 x 120 art at 460 wide (scene.c draws art_h x scale, 69.0) */
#define MW_TITLE_LOGO_X ((640 - MW_TITLE_LOGO_W) / 2)
#define MW_TITLE_LOGO_Y 105
#define MW_TITLE_WORD_TRACK 9
#define MW_TITLE_WORD_BASE (MW_TITLE_LOGO_Y + MW_TITLE_LOGO_H + 10 + 13)   /* 10 px air (Gouache 11-04: 13 read too loose under the smaller logo), then the 13 px caps on their baseline */
#define MW_TITLE_PRESS_BASE (MW_TITLE_WORD_BASE + 104)   /* PRESS START keeps its distance from the word line (321 - 217 before the logo shrank) */
/* F-THEME-DOSSIER: one table, no second draw path. rules 0: the amber slab; 1: a 1 px rule under every row, a tick and white text on the selected one.
 * DOSSIER v2 (Gouache, 2026-11-03): steel and white, no amber: the accent (rules, chips, thumbs) is paper, the tick slate, the warning red; numbered rows, the list to x 315 and the card 260 wide. */
typedef struct {
    uint32_t head, body, item, mute, faint, value, selected, wash_rgb;
    uint32_t accent, warn, hair, tick;   /* hair: an unselected row's rule (DOSSIER) */
    int16_t wash_hold_x, wash_end_x;
    int16_t list_w, card_x, card_r, header_pct, pitch;
    uint8_t wash_peak, vignette, band_alpha, rules;
} mw_theme_t;
extern const mw_theme_t *mw_theme;        /* the colours: the theme during menu_draw_page, else mw_themes[2], today's amber (FIREFIGHT overlays, terminal, picker, gallery, credits, intro) */
extern const mw_theme_t *mw_wash_theme;   /* the wash under the page: the last menu page's, read later by scene.c */
void mw_theme_set(int theme);   /* 0 FEET FIRST, 1 DOSSIER */
void mw_theme_end(void);        /* the end of a menu page */
#define MW_DOSSIER_SAIRA 1   /* UI-11 (Gouache 2026-11-04): Saira Semi Condensed Medium on BOTH themes' menu pages (17 / 14 / 11 px); main.c dossier_fonts_sync and level.c pause_fonts_sync load it; 0 = the Halo fonts */
extern int mw_dossier_loaded;   /* F-DOSSIER-SAIRA: dossier_fonts.pak is in memory (the owner of the pak sets it) */
extern int mw_menu_page;        /* inside menu_draw_page (mw_theme_set .. mw_theme_end): the overlays, the HUD and the terminal keep their fonts */
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
extern int mw_mp_saira;        /* F-MP-SAIRA (Lead call 11-05): a match's names, CARNAGE REPORT and SCOREBOARD are drawing (level.c sets it around them); the HUD's top-left help keeps the Halo fonts */
#define MW_MP_SAIRA mw_mp_saira
#else
#define MW_MP_SAIRA 0           /* the campaign ELF: no match, the test folds away */
#endif
static inline int mw_dossier_text(void) { return MW_DOSSIER_SAIRA && (mw_menu_page || MW_MP_SAIRA) && mw_dossier_loaded; }   /* this text is Saira: a menu page (or a match's names / report) with the pak loaded (MW_DOSSIER_SAIRA 0: never, the Saira paths compile out) */
#if (defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER) || !defined(_arch_dreamcast)   /* the match's (and the host tests'): the campaign ELF never declares it, its objects stay byte-identical */
static inline mw_font_t mw_saira14_or_small(int *pct) { const int item = mw_dossier_text(); *pct = item ? 84 : 100; return item ? MW_FONT_ITEM : MW_FONT_SMALL; }   /* F-MP-SAIRA: Saira 14 px (the ITEM face at its nominal 84 %) when this text is Saira, else the Halo SMALL font (a match's names and scoreboard rows) */
#endif
int mw_dossier_pct(mw_font_t font, int pct);   /* a caller's percent (of the Halo fonts' sizes) as a percent of Saira's atlas: its nominal size draws 1:1 */
#define MW_HEADER_SCALE 150       /* page headers: INTERSTATE at 150 % */

/* Text metrics every layout shares (menu pixels): line heights of the three fonts at their drawn scale, and the row pitches. */
#define MW_PITCH_ITEM 28          /* a list row */
#define MW_PITCH_COMPACT 24       /* a small-font list row (the gallery) */
#define MW_ITEM_SCALE 90          /* LARGE at 90 % in the list column */

typedef enum { MW_LEFT, MW_RIGHT, MW_UP, MW_DOWN } mw_dir_t;

/* ---- vertical centring: the middle of a text's CAPITALS (not its line box or baseline) is what the eye centres on. mw_cap_height is the visible capital height of a font at a
 * scale in percent (INTERSTATE and LARGE 13 px, SMALL 10: measured on the glyphs of fonts.pak), mw_text_centre_y the baseline that puts the capitals' middle at the middle of a
 * box, mw_cap_centre the y of that middle for a baseline: chevrons, chips and bars take their position from it. */
int mw_cap_height(mw_font_t font, int pct);
int mw_text_centre_y(mw_font_t font, int pct, int box_y, int box_h);
int mw_cap_centre(mw_font_t font, int pct, int baseline);
/* chevron of height h centred on the capitals of the text at `baseline` (for LEFT / RIGHT; for UP / DOWN h is the width and the 5 px height is centred) */
void mw_chevron_cap(const mw_sink_t *s, int x, mw_font_t font, int pct, int baseline, int h, mw_dir_t dir, uint32_t argb);

/* ---- a list of rows of different heights in a window of `avail` pixels: the first row to show and how many fit (the selected one always whole, centred when it can be) */
void mw_list_window(const int *heights, int count, int selected, int avail, int *first, int *shown);

/* ---- chevrons: five pixels wide, h tall, drawn as one rect per column */
void mw_chevron(const mw_sink_t *s, int x, int y, int h, mw_dir_t dir, uint32_t argb);

/* ---- tab strip: the window of tabs that fits [x0, x1], always holding sel; an accent chevron at an edge says tabs hide beyond it */
void mw_tab_window(const int *widths, int count, int sel, int room, int gap, int *lo, int *hi);
void mw_draw_tabs(const mw_sink_t *s, const char *const *names, int count, int sel, int x0, int x1, int baseline, int *lo, int *hi);

/* ---- scrollbar: progress only. Geometry kept apart so a later mouse patch can hit-test it (track + thumb + the two triangles). */
typedef struct {
    int x, y, w, h;               /* the track */
    int thumb_y, thumb_h;
    int first, visible, total;
    int more_up, more_down;
} mw_scrollbar_t;
typedef enum { MW_HIT_NONE, MW_HIT_UP, MW_HIT_DOWN, MW_HIT_THUMB, MW_HIT_TRACK } mw_hit_t;
void mw_scrollbar_layout(mw_scrollbar_t *bar, int x, int y, int h, int first, int visible, int total);
void mw_scrollbar_draw(const mw_sink_t *s, const mw_scrollbar_t *bar);
mw_hit_t mw_scrollbar_hit(const mw_scrollbar_t *bar, int mx, int my);
int mw_scrollbar_first_at(const mw_scrollbar_t *bar, int my);   /* the first row that puts the thumb's middle at my (mouse drag), clamped */
int mw_window_first(int selected, int visible, int total);       /* first row of a window of `visible` rows holding `selected` (centred, clamped) */

/* ---- controller buttons and the help strip */
typedef enum { MW_BTN_A, MW_BTN_B, MW_BTN_X, MW_BTN_Y, MW_BTN_L, MW_BTN_R, MW_BTN_START, MW_BTN_UPDOWN, MW_BTN_LEFTRIGHT, MW_BTN_COUNT } mw_button_t;
typedef struct { mw_button_t button; const char *label; } mw_hint_t;
/* KEYBOARD + MOUSE (user 2026-10-24): the menus are driven by Enter / Esc / arrows / Q / E, so the chips are grey boxes with the key's name (the START box's shape) instead of the
 * pad's coloured buttons. menu_draw_page sets it from the control scheme every page; the DREAMCAST MAGIC viewer sets it for its own strip. */
void mw_set_keyboard_keys(int on);
int mw_keyboard_keys(void);
const char *mw_button_label(mw_button_t button);   /* the chip's text now: "A" or "ENTER" */
int mw_chip(const mw_sink_t *s, mw_button_t button, int x, int baseline);               /* draws a chip, returns its width */
int mw_chip_width(const mw_sink_t *s, mw_button_t button);
void mw_help_strip(const mw_sink_t *s, const mw_hint_t *hints, int count, int x0, int x1, int baseline, int strip_y, int screen_w);

/* ---- text that must fit: shrink, never clip (her words, 2026-10-22: "menu label not respect boundary. Shrink to fit if too long"). mw_fit_scale is the largest scale, from `pct`
 * in steps of 5 down to `floor_pct`, at which the text is no wider than max_width (floor_pct when none is: the caller checks the width); mw_text_fit draws it at that scale
 * and, below the floor, shortens it with "..." so it never leaves its box; align_right takes x as the right edge. Returns the drawn width. */
int mw_fit_scale(const mw_sink_t *s, mw_font_t font, const char *text, int max_width, int pct, int floor_pct);
int mw_text_fit(const mw_sink_t *s, mw_font_t font, int x, int baseline, const char *text, uint32_t argb, int max_width, int pct, int floor_pct, int align_right);
size_t mw_cut_floor(const char *s, size_t k);   /* F-LANG-JA: the largest character boundary at or below byte k (a ja pair is never cut; other languages: k) */
size_t mw_char_len(const char *s);        /* the byte length of the character at s */
/* A block of wrapped text that must show whole: the largest scale from `pct` down to `floor_pct` (steps of 5, the line pitch scaled with it but never under the capitals + 3)
 * at which its last baseline is at or above `bottom`; at the floor it is drawn whole anyway (a line is never dropped). Returns the height used (lines x pitch). */
int mw_wrap_fit(const mw_sink_t *s, mw_font_t font, int x, int baseline, const char *text, uint32_t argb, int max_w, int lead, int bottom, int pct, int floor_pct);
int mw_wrap_widow(const mw_sink_t *s, mw_font_t font, int x, int baseline, const char *text, uint32_t argb, int max_w, int lead, int pct);
int mw_wrap_fit2(const mw_sink_t *s, mw_font_t font, int x, int baseline, const char *text, uint32_t argb, const char *dim, uint32_t dim_argb, int max_w, int lead, int bottom, int pct, int floor_pct);   /* two runs, one fit: the second in its own colour (a contract brief's ledger) */

/* ---- text */
#define MW_HARD_SPACE '\x1f'   /* in wrapped text: a space the wrap never breaks at, drawn as ' ' (MW_HARD_SPACE_S in a string literal: "John" MW_HARD_SPACE_S "Brooks."); only in text drawn by mw_wrap / mw_wrap_fit (a stray \x1f shows as a glyph elsewhere) */
#define MW_HARD_SPACE_S "\x1f"
int mw_wrap(const mw_sink_t *s, mw_font_t font, int x, int baseline, const char *text, uint32_t argb, int max_w, int lead, int max_lines, int scale_pct);   /* lines drawn */
int mw_wrap_lines(const mw_sink_t *s, mw_font_t font, const char *text, int max_w, int scale_pct);                                                       /* lines it needs */
void mw_text_right(const mw_sink_t *s, mw_font_t font, int right, int baseline, const char *text, uint32_t argb, int scale_pct);

/* ---- surfaces */
extern int s_tab_tight;
/* (mw_slab, the amber selected row, went with FEET FIRST pass 1: the menu pages draw a 3 px tick, menu_draw.c list_row_at) */
void mw_selected_bar(const mw_sink_t *s, int x, int y, int w, int h, int pulse);   /* pulse 0..50: the accent glow of today's menu (only for a sink without glow) */
int mw_glow_alpha(uint64_t now);   /* the glow's alpha at `now` ms: 0x38 .. 0x48 over 800 ms, the accent colour MW_ACCENT */
void mw_card(const mw_sink_t *s, int x, int y, int w, int h);

#endif
