#include "menu_draw.h"
#include "theatre.h"
#include "serial_tier.h"   /* SERIAL LOG: the image's default */
#include "firefight_chat.h"   /* BUTTON GUIDE: the FIREFIGHT chat wheel line (ffc_wheel_hint_text) */
#include "firefight_players.h"   /* PLAYERS: ffa_players_from_flags */
#include "outpost_profile.h"    /* OUTPOST: your Spartan's picklists and colour */
#include "outpost_roster_data.h"   /* the ROSTER page */
#include "outpost_codex.h"         /* ... and the cards it reads */
#include "outpost_affinity.h"
#include "outpost_armour.h"          /* the ARMOUR UP page: tiers, the SERVICE bar */
#include "outpost_caps.h"            /* ... and the bonuses it lists */
#include "outpost_missions.h"        /* the ARENA row's contract briefings */
#include "outpost_base.h"            /* the BASE page */
#include "outpost_chat.h"            /* the TALK page's topic words */
#include "outpost_docs.h"            /* the ARCHIVE */
#include "outpost_chain.h"           /* the STORY pages: the 27 contracts */
#include "outpost_import_icon.h"      /* ROSTER and IMPORT: the icon of an imported friend (Halo: DCE DEPARTURE, outpost_share.h) */
#include "menu_icons.h"             /* the difficulty badge: Halo CE's difficulty icons */
#include "map.h"
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
#include "map_mp.h"   /* MULTIPLAYER: the match maps (MP ELF only) */
#endif
#include "video_costs.h"
#include <stdio.h>
#include <string.h>

/* Layout (menu pixels, 640x480): the header sits under the logo (scene.c draws it at 200x80 from (40, 8) on every page but the title); the list
 * column is 232 wide, the card takes the rest down to the help strip. */
#define LIST_X MD_LIST_X
#define LIST_W MD_LIST_W
#define CARD_X MD_CARD_X
#define CARD_R MD_CARD_R
#define CARD_W (CARD_R - CARD_X)
#define CARD_BOTTOM 440
#define HEADER_BASE 59
#define TAB_BASE 91
#define FOOTER_BASE 456
#define STRIP_Y MD_STRIP_Y
#define ROW_PITCH 40
#define ROW_SLAB_H 36

typedef struct {
    const mw_sink_t *s;
    const menu_draw_info_t *info;
    int list_top;   /* baseline of the first list row */
    int pitch;      /* between list rows */
    int card_top;
    int pulse;
    int header_w;   /* the width the header was drawn at (a subtitle goes beside it) */
} page_t;

typedef struct {
    const char *name;            /* the selected row's name (LARGE, wraps to two lines) */
    const char *value;           /* its current value, or NULL */
    int adjustable;              /* LEFT / RIGHT change it: chevrons around the value */
    const char *const *options;  /* every choice, or NULL */
    int option_count, option_current;
    int slider_max, slider_value;   /* a number slider under the value (AGE): 0..slider_max, slider_max 0 = none */
    const char *note;            /* SMALL, wrapped */
    const char *extra_title, *extra;   /* a second block under the note (the pause menu's objective) */
    const char *status;          /* the last line of the card, faint (the VMU save result) */
    uint32_t status_colour;
    const video_cost_t *cost;    /* VIDEO: the CPU / GPU / VRAM pips of the current value (video_costs.h), or NULL: none */
    int badge;                   /* the difficulty badge at the top right: MENU_ICON_* + 1, 0 none (the name then wraps short of it) */
} card_t;

#include "menu_theme_colours.h"

static int glow(uint64_t now) {
    unsigned g = (unsigned)((now / 8) % 100);
    return (int)(g > 50 ? 100 - g : g);
}

static int tw(const mw_sink_t *s, mw_font_t f, const char *t, int pct) { return s->width(s->user, f, t, pct); }

/* The wash a page takes over the title scene (F-MENU-REDO step 2). */
int menu_page_wash(const menu_t *m) { return m->page == PAGE_TITLE ? MW_WASH_OFF : m->page == PAGE_HELP || m->page == PAGE_GUIDE ? MW_WASH_ALL : MW_WASH_LEFT; }

/* scrim (none over the title scene: the wash, scene.c) + header + the accent rule under it; tabs: a strip sits under the header and everything below moves down 24 px */
/* "v0.5.3 Build 6 (hash)" on screen is "v0.5.3 b6": the hash stays in the serial log */
static int version_text(const menu_draw_info_t *info, char *out, size_t size) {
    char v[16], b[16];
    if (!info->version || sscanf(info->version, "%15s Build %15s", v, b) != 2) return 0;
    snprintf(out, size, "%s b%s", v, b);
    return 1;
}

static void draw_version(const page_t *p) {
    const mw_sink_t *s = p->s;
    char version[40];
    if (version_text(p->info, version, sizeof(version))) {
        mw_text_right(s, MW_FONT_SMALL, CARD_R - 7, 33, version, 0xff000000u, 100);   /* it must read over a bright limb: a shadow, no plate */
        mw_text_right(s, MW_FONT_SMALL, CARD_R - 8, 32, version, MW_WHITE, 100);
    }
}

static void begin(page_t *p, const char *title, int tabs, int full_width) {
    const mw_sink_t *s = p->s;
    if (!p->info->on_scene) s->rect(s->user, 0, 0, full_width ? 640 : LIST_X + LIST_W + 14, 480, MW_SCRIM);
    if (!title) title = "";   /* MAIN: the logo has the place */
    else {
        s->text(s->user, MW_FONT_SMALL, LIST_X + 3, 32, "HALO DREAMCAST EVOLVED", MW_MUTE, 100);
        draw_version(p);
    }
    p->header_w = mw_text_fit(s, MW_FONT_HEADER, LIST_X + 4, HEADER_BASE, title, MW_HEAD, full_width ? 640 - 2 * LIST_X : LIST_W - 8, MW_HEADER_SCALE, 105, 0);   /* inside the panel: shrunk to fit, 70 % of 150 at the least */
    (void)tabs;
    p->list_top = 122;
    p->pitch = ROW_PITCH;
    p->card_top = 72;
    p->pulse = glow(p->info->now);
}

/* A list row: the label, and its value at the right in the small font. A row whose values do not all fit beside the label (any one of them: the row decides, never the
 * current value, so the layout does not jump as the player steps through) puts its value on a second line under the label, right aligned to the same edge, in the same
 * colour as the other values (the user's mockup, 2026-10-22); the row is VALUE_LINE taller and the selected bar still covers the label line only. */
#define VALUE_LINE 16
#define LIST_ROWS_MAX 40   /* the 27 contracts of STORY > CONTRACTS; the ROSTER's 21 people + 8 imported friends + IMPORT (+ the 8 walk-ins to come) */
#define LIST_ICON_W 20     /* an item with an icon (an imported friend) moves its label right by the icon's 16 px and a gap */
typedef struct { const char *label, *value; int two_line, dim; } list_item_t;   /* dim: LIST_DIM (any other row passes 0 or 1) | LIST_ICON (the imported-friend icon before the label; a fifth field would break every positional initialiser under -Wextra) */
#define LIST_DIM 1
#define LIST_ICON 2
#define LIST_KEEP_VALUE 4   /* the value is never dropped: the label is squeezed (down to LIST_KEEP_MIN_PCT, then shortened) to leave room for it: the DISCOGRAPHY track times */
#define LIST_KEEP_MIN_PCT 50
#define LIST_KEEP_GAP 14

/* 1 when any of `names` (or the current value) would not fit beside `label` in the value column */
/* a list label is shrunk to fit its column (90 % down to 72), then shortened */
static int label_pct(const mw_sink_t *s, const char *label) { return mw_fit_scale(s, MW_FONT_ITEM, label, LIST_W - 8, MD_ROW_SCALE, 72); }
static int label_width(const mw_sink_t *s, const char *label) { return tw(s, MW_FONT_ITEM, label, label_pct(s, label)); }

static int two_line_value(const mw_sink_t *s, const char *label, const char *const *names, int count, const char *current) {
    const int room = LIST_W - 22 - label_width(s, label);
    for (int i = 0; i < count; i++) if (names[i] && tw(s, MW_FONT_SMALL, names[i], 100) >= room) return 1;
    return current && current[0] && tw(s, MW_FONT_SMALL, current, 100) >= room;
}

/* DOSSIER: the rule under a row, where the slab would end; selected: amber, with a 3 px tick left of the row */
static void row_rule(const page_t *p, int base, int selected, int two_line) {
    const mw_sink_t *s = p->s;
    const int y = base - 18 + (p->pitch == ROW_PITCH ? ROW_SLAB_H : p->pitch - 3) + (two_line ? VALUE_LINE : 0);   /* under a two-line row's value, selected or not */
    s->rect(s->user, LIST_X, y, LIST_W, 1, selected ? MW_ACCENT : 0x5a96a5b2u);
    if (selected) s->rect(s->user, LIST_X - 14, base - 14, 3, y - 2 - (base - 14), MW_ACCENT);
}

static void list_row_at(const page_t *p, int base, const list_item_t *it, int selected) {
    const mw_sink_t *s = p->s;
    if (mw_theme->rules) row_rule(p, base, selected, it->two_line);
    else if (selected) mw_slab(s, LIST_X + LIST_W + 10, base - 18, p->pitch == ROW_PITCH ? ROW_SLAB_H : p->pitch - 3);   /* a long value is the card's when selected */   /* a two-line row's value is on the slab too */
    const int shift = (it->dim & LIST_ICON) ? LIST_ICON_W : 0, dim = it->dim & LIST_DIM;
    const uint32_t on = !dim ? mw_theme->selected : mw_theme->rules ? MW_MUTE : MW_INK_DIM;
    if (it->dim & LIST_ICON) opi_draw(s, LIST_X + 4, base - 14, 1, dim ? 0.5f : 1.0f);
    const int has_value = it->value && it->value[0];
    const int keep = (it->dim & LIST_KEEP_VALUE) && !it->two_line && has_value;   /* a long song name is squeezed so its time still shows (her request, 2026-10-29) */
    const int value_w = has_value ? tw(s, MW_FONT_SMALL, it->value, 100) : 0;
    mw_text_fit(s, MW_FONT_ITEM, LIST_X + 4 + shift, base, it->label, selected ? on : dim ? MW_FAINT : MW_ITEM,
                LIST_W - 8 - shift - (keep ? value_w + LIST_KEEP_GAP : 0), MD_ROW_SCALE, keep ? LIST_KEEP_MIN_PCT : 72, 0);
    if (!has_value || (selected && it->two_line)) return;
    const uint32_t colour = selected ? on : dim ? MW_FAINT : MW_MUTE;
    if (it->two_line) mw_text_fit(s, MW_FONT_SMALL, LIST_X + LIST_W - 6, base + VALUE_LINE, it->value, colour, LIST_W - 12, 100, 80, 1);   /* its own line: shrunk to the column if it is long */
    else if (keep || shift + label_width(s, it->label) + value_w < LIST_W - 22) mw_text_right(s, MW_FONT_SMALL, LIST_X + LIST_W - 6, base, it->value, colour, 100);
}

static void list_row_ex(const page_t *p, int k, const char *label, const char *value, int selected, int dim) {
    const list_item_t it = { label, value, 0, dim };
    list_row_at(p, p->list_top + k * p->pitch, &it, selected);
}

static void list_row(const page_t *p, int k, const char *label, const char *value, int selected) { list_row_ex(p, k, label, value, selected, 0); }

/* The rows of a page whose rows may have a second line: positions from the real heights; when they do not all fit above the card's bottom the list windows around the
 * selected row (mw_list_window) and a progress bar says so (rows counted, as the REMAP list). */
static void list_rows(const page_t *p, const list_item_t *items, int count, int selected) {
    int heights[LIST_ROWS_MAX] = { 0 }, first, shown;
    if (count > LIST_ROWS_MAX) count = LIST_ROWS_MAX;
    for (int i = 0; i < count; i++) heights[i] = p->pitch + (items[i].two_line ? VALUE_LINE : 0);
    const int top = p->list_top - 18, avail = CARD_BOTTOM - 4 - top;
    mw_list_window(heights, count, selected, avail, &first, &shown);
    int y = top;
    for (int i = first; i < first + shown; i++) {
        list_row_at(p, y + 18, &items[i], i == selected);
        y += heights[i];
    }
    if (shown < count) {
        mw_scrollbar_t bar;
        mw_scrollbar_layout(&bar, LIST_X + LIST_W + 4, top, avail - 6, first, shown, count);
        mw_scrollbar_draw(p->s, &bar);
    }
}

/* The chips of a card: ONE row at the normal size when they fit; else up to TWO rows at the normal size (the first rows hold as many as fit, balanced so the
 * second is not a lone chip), tightening only when two rows still do not fit; the small font narrowed on one row is the last resort. The names stay whole (the
 * frame draws the scaled font scaled, the HUD path through hud_small_text_scaled). 0 when nothing fits: the row is not drawn. */
#define CHIPS_MAX 12
typedef struct { int scale, pad, gap, rows, split, width[CHIPS_MAX]; } chip_row_t;   /* split: the index of the first chip of the second row */
static int chip_run(const chip_row_t *row, int from, int to) {   /* the width of chips [from, to) with the row's padding and gap */
    int total = 0;
    for (int i = from; i < to; i++) total += row->width[i] + 2 * row->pad + (i > from ? row->gap : 0);
    return total;
}
static int chip_row_fit(const mw_sink_t *s, const char *const *names, int count, chip_row_t *row) {
    static const struct { int scale, pad, gap, rows; } tries[] = {
        { 100, 3, 14, 1 }, { 100, 3, 8, 1 },                                   /* one row, as before */
        { 100, 3, 8, 2 }, { 90, 3, 6, 2 }, { 80, 2, 5, 2 },                    /* two rows before shrinking a single row */
        { 90, 3, 6, 1 }, { 80, 2, 5, 1 }, { 70, 2, 4, 1 } };
    if (count > CHIPS_MAX) return 0;
    for (unsigned t = 0; t < sizeof(tries) / sizeof(tries[0]); t++) {
        row->scale = tries[t].scale; row->pad = tries[t].pad; row->gap = tries[t].gap; row->rows = tries[t].rows; row->split = count;
        for (int i = 0; i < count; i++) row->width[i] = tw(s, MW_FONT_SMALL, names[i], tries[t].scale);
        if (tries[t].rows == 1) {
            if (chip_run(row, 0, count) <= CARD_W) return 1;
            continue;
        }
        int best = -1, best_worst = 0;   /* the split that fits both rows and leaves the narrower widest row */
        for (int k = 1; k < count; k++) {
            const int a = chip_run(row, 0, k), b = chip_run(row, k, count);
            if (a > CARD_W || b > CARD_W) continue;
            const int worst = a > b ? a : b;
            if (best < 0 || worst < best_worst) { best = k; best_worst = worst; }
        }
        if (best > 0) { row->split = best; return 1; }
    }
    return 0;
}

#define PIP_SIZE 6
#define PIP_GAP 3
#define PIP_ROW_H 26   /* the pips line and the gap to the note (the caption sits on the SELECTED line) */

/* CPU / GPU / VRAM, four pips each, filled up to the figure; a resource with no figure for the row shows a dash. Centred on the capitals of the labels. */
static void pips_draw(const mw_sink_t *s, int x, int baseline, const video_cost_t *cost) {   /* the caption is drawn by card_draw */
    static const char *const names[3] = { "CPU", "GPU", "VRAM" };
    const int values[3] = { cost->cpu, cost->gpu, cost->vram };
    const int centre = mw_cap_centre(MW_FONT_SMALL, 100, baseline);
    const int group = (CARD_W - 3 * 4) / 3;
    for (int i = 0; i < 3; i++) {
        const int gx = x + i * (group + 4);
        s->text(s->user, MW_FONT_SMALL, gx, baseline, names[i], MW_MUTE, 100);
        int px = gx + tw(s, MW_FONT_SMALL, names[i], 100) + 6;
        if (values[i] < 0) { s->rect(s->user, px, centre, PIP_SIZE + 2, 1, MW_FAINT); continue; }   /* no figure: a dash */
        for (int k = 0; k < 4; k++) {
            s->rect(s->user, px, centre - PIP_SIZE / 2, PIP_SIZE, PIP_SIZE, k < values[i] ? MW_ACCENT : 0x66324858u);
            px += PIP_SIZE + PIP_GAP;
        }
    }
}

/* The difficulty badge (menu_draw.h): Halo CE's icon for `icon` at the top right of the card, right aligned to its edge, beside the SELECTED tag and above the
 * value; without the hook (or icons) four small squares, lit up to the level, at the top of that place. */
#define BADGE_GAP 8   /* between the badge and the name's lines */
static menu_draw_icon_fn icon_hook;
void menu_draw_set_icon_hook(menu_draw_icon_fn hook) { icon_hook = hook; }
static void badge_draw(const page_t *p, unsigned icon) {
    if (icon >= MENU_ICONS) icon = MENU_ICON_LEGENDARY;
    if (icon_hook && icon_hook(p->s, icon, CARD_R - MENU_ICON_W, p->card_top + 6)) return;
    for (int i = 0; i < MENU_ICONS; i++) p->s->rect(p->s->user, CARD_R - MENU_ICONS * 16 + i * 16 + 2, p->card_top + 8, 12, 12, i <= (int)icon ? MW_ACCENT : 0x99324858u);
}

/* the card: SELECTED tag, name, the value large (chevrons when LEFT / RIGHT change it), the options as a row of chips, a rule, the note */
static void card_draw(const page_t *p, const card_t *c) {
    const mw_sink_t *s = p->s;
    const int top = p->card_top;
       /* the pips are approximate: said on the tag line, at the right */
    if (c->badge > 0) badge_draw(p, (unsigned)c->badge - 1u);
    int lines = mw_wrap(s, MW_FONT_ITEM, CARD_X + 1, top + 53, c->name, MW_HEAD, c->badge > 0 ? CARD_W - MENU_ICON_W - BADGE_GAP : CARD_W, 22, 2, MD_ROW_SCALE);
    int y = top + 54 + (lines > 0 ? lines - 1 : 0) * 22 + 26;
    if (c->value && c->value[0]) {
        const int big = tw(s, MW_FONT_HEADER, c->value, 100) < CARD_W - 40;
        const mw_font_t font = big ? MW_FONT_HEADER : MW_FONT_ITEM;
        int x = CARD_X;
        if (c->adjustable) { mw_chevron_cap(s, CARD_X, font, 100, y + 6, 12, MW_LEFT, MW_ACCENT); x += 16; mw_chevron_cap(s, CARD_R - 8, font, 100, y + 6, 12, MW_RIGHT, MW_ACCENT); }
        int n = mw_wrap(s, font, x, y + 6, c->value, MW_WHITE, CARD_W - 40, 26, 2, 100);
        y += 12 + 26 * (n > 0 ? n : 1);
    } else y += 4;
    chip_row_t row;
    if (c->options && c->option_count > 1 && chip_row_fit(s, c->options, c->option_count, &row)) {   /* a chip per choice in one or two rows; the current one lit */
        const int box = mw_cap_height(MW_FONT_SMALL, row.scale) + 7;
        int x = CARD_X, line = 0;
        for (int i = 0; i < c->option_count; i++) {
            if (i == row.split) { x = CARD_X; line++; }
            const int on = i == c->option_current, top_y = y - 12 + line * (box + 6);
            s->rect(s->user, x, top_y, row.width[i] + 2 * row.pad, box, on ? MW_ACCENT : 0x99324858u);
            s->text(s->user, MW_FONT_SMALL, x + row.pad, mw_text_centre_y(MW_FONT_SMALL, row.scale, top_y, box), c->options[i], on ? 0xff061020u : MW_MUTE, row.scale);
            x += row.width[i] + 2 * row.pad + row.gap;
        }
        y += 12 + line * (box + 6);
    } else if (c->slider_max > 0) {   /* a number slider: the track, the filled part, a tick every tenth */
        const int w = CARD_W, h = 8, fill = c->slider_value <= 0 ? 0 : (c->slider_value >= c->slider_max ? w : w * c->slider_value / c->slider_max);
        s->rect(s->user, CARD_X, y - 6, w, h, 0x99324858u);
        if (fill > 0) s->rect(s->user, CARD_X, y - 6, fill, h, MW_ACCENT);
        for (int t = 1; t < 10; t++) s->rect(s->user, CARD_X + w * t / 10, y - 8, 1, h + 4, MW_MUTE);
        y += 14;
    } else y += 2;   /* no chips: the names would not fit two rows of the card even at the smallest (the value line above has the name) */
    if (c->cost) { mw_text_fit(s, MW_FONT_SMALL, CARD_X, y + 6, VIDEO_COST_CAPTION, MW_MUTE, CARD_W, 100, 80, 0); y += 16; pips_draw(s, CARD_X, y + 8, c->cost); y += PIP_ROW_H; }   /* the faint caption under the pips is the rule between the choices and the note */
    else y += 18;
    if (c->note && c->note[0]) {
        y += mw_wrap_fit(s, MW_FONT_SMALL, CARD_X, y, c->note, MW_BODY, CARD_W, 20, c->extra && c->extra[0] ? CARD_BOTTOM - 70 : CARD_BOTTOM - 26, 100, 70) + 6;   /* the whole note, smaller if it must be */
    }
    if (c->extra && c->extra[0]) {
        if (c->extra_title) { mw_text_fit(s, MW_FONT_SMALL, CARD_X, y + 6, c->extra_title, MW_MUTE, CARD_W, 100, 80, 0); y += 22; }
        y += mw_wrap_fit(s, MW_FONT_SMALL, CARD_X, c->extra_title ? y + 6 : y - 6, c->extra, MW_WHITE, CARD_W, 20, CARD_BOTTOM - 26, 100, 70);
    }
    if (c->status && c->status[0]) mw_text_fit(s, MW_FONT_SMALL, CARD_X, y + 6, c->status, c->status_colour ? c->status_colour : MW_MUTE, CARD_W, 100, 80, 0);
}

/* help strip: chips and words, one status line under them (music state), the version at the right. A failed level load is not here: it is the pop-up (menu_draw_load_error). */
static void footer(const page_t *p, const mw_hint_t *hints, int count, const char *plain, int show_version) {
    const mw_sink_t *s = p->s;
    const menu_draw_info_t *info = p->info;
    if (!info->controller) { hints = NULL; count = 0; plain = "CONNECT DREAMCAST CONTROLLER"; }
    mw_help_strip(s, hints, count, LIST_X, CARD_R, FOOTER_BASE, STRIP_Y, 640);
    if (plain) mw_text_fit(s, MW_FONT_SMALL, LIST_X, FOOTER_BASE, plain, MW_BODY, CARD_R - LIST_X, 100, 80, 0);
    const char *status = !info->music_ready && !info->resident ? "Music unavailable" :   /* resident (pause) menu: the title stream is shut down on purpose (main.c audio_shutdown before a level) */
                          info->music_muted ? "Music muted" : NULL;
    char version[40];
    const int version_w = show_version && version_text(info, version, sizeof(version)) ? tw(s, MW_FONT_SMALL, version, 100) : 0;   /* the title page: no header has it */
    if (status) mw_text_right(s, MW_FONT_SMALL, CARD_R - (version_w ? version_w + 12 : 0), FOOTER_BASE, status, MW_FAINT, 100);
    if (version_w) mw_text_right(s, MW_FONT_SMALL, CARD_R, FOOTER_BASE, version, MW_FAINT, 100);
}

static const char *debug_name(int v) { return v == DEBUG_INFO_KOS ? "KOS" : v == DEBUG_INFO_FOGGY ? "FOGGY" : v == 3 ? "ASSETS" : v == 2 ? "VERBOSE" : v ? "SIMPLE" : "OFF"; }
static const char *const on_off[2] = { "OFF", "ON" };
static const char *const debug_options[DEBUG_INFO_TIERS] = { "OFF", "SIMPLE", "VERBOSE", "ASSETS", "FOGGY", "KOS" };
static const char *const difficulty_names[4] = { "EASY", "NORMAL", "HEROIC", "LEGENDARY" };
static const mw_hint_t hints_select[2] = { { MW_BTN_A, "SELECT" }, { MW_BTN_B, "BACK" } };
static const mw_hint_t hints_adjust[2] = { { MW_BTN_LEFTRIGHT, "ADJUST" }, { MW_BTN_B, "BACK" } };
static const mw_hint_t hints_pause[2] = { { MW_BTN_A, "SELECT" }, { MW_BTN_B, "RESUME" } };
static const mw_hint_t hints_choose[3] = { { MW_BTN_UPDOWN, "CHOOSE" }, { MW_BTN_A, "SELECT" }, { MW_BTN_B, "CANCEL" } };

/* ---- VIDEO rows: the words of every value, as main.c had them (the hint of a value says what it costs) */
/* Distances are shown in metres: Halo's world unit (wu) is 10 feet = 3.048 m (the cyborg's 0.70 wu standing height is the Chief's 2.13 m). Only the shown number changes. */
static int metres(float wu) { return (int)(wu * 3.048f + 0.5f); }

static const char *const presets[] = { "< PERFORMANCE >", "< BALANCED >", "< FIDELITY >", "< XTREME >", "< CUSTOM >" };
static const char *const margins[] = { "< NONE >", "< SMALL >", "< MEDIUM >", "< LARGE >" };
/* Value names say what the value does (user 2026-10-21); the notes say what an option does, never what it costs: the pips on the card are the cost (user 2026-10-24) */
static const char *const levels[] = { "< LOW >", "< MEDIUM >", "< HIGH >", "< SUPER HIGH >" };   /* Halo's own LOD names */
static const char *const object_levels[VIDEO_OBJECT_DETAIL_LEVELS] = { "< DYNAMIC (STRONG) >", "< LOW >", "< MEDIUM >", "< HIGH >", "< SUPER HIGH >", "< DYNAMIC >" };   /* OBJECT DETAIL by stored value (menu.h VIDEO_OBJECT_*); the menu order is video_object_order */
static const char *const level_notes[VIDEO_OBJECT_DETAIL_LEVELS] = { "Medium models. When frames slow, far characters go simpler, then return.",
                                           "Simplest models; things past 37 m look flat. Applies on the next load.",
                                           "Simpler characters. Only 2 enemies at once get sharp models: aimed, then nearest.",
                                           "Rounder models up close; Cortana glows. Applies on the next load.",
                                           "Sharpest models up close; Cortana glows. Applies on the next load.",
                                           "Medium models. Far ones simplify when slow; the aimed one stays sharp." };   /* six values put the chips on two rows: each note fits under them (menu_layout_test) */
static const char *const wall_levels[] = { "< OFF >", "< CHROME >", "< TINTED CHROME >", "< REAL MAP >", "< GLASS ONLY >" };   /* by stored value (menu.h) */
static const char *const wall_notes[] = { "No shine; glass is only tinted.",
                                          "Chrome slides on metal walls and on glass.",
                                          "Chrome tinted to each level's colour, on twice as many walls and all glass.",
                                          "Real reflections on walls and glass in cutscenes; in play, tinted chrome.",
                                          "Chrome on all glass only, no wall shine." };
static const char *const vehicle_levels[] = { "< OFF >", "< CHROME, YOURS >", "< REAL, NEAR >", "< REAL, ALL >" };
static const char *const vehicle_notes[] = { "No shine on vehicle bodies.",
                                             "Chrome on the vehicle you ride.",
                                             "Real reflections on your vehicle and nearby ones in cutscenes. In play: chrome on yours.",
                                             "Real reflections on every vehicle in cutscenes. In play: chrome on yours." };
/* CHARACTER SHINE (menu.h reflection_armour, stored and named as before: HALOCFG byte VIDEO_MORE_AT + 8 is unchanged, F85). It no longer names the Master Chief's armour: his armour glint is always on. What it still sets:
 * the visor, the monitor and the enemies' reflections (off / on, the mesh level), docs/GAME_GUIDE.md Video settings. */
static const char *const shine_levels[] = { "< OFF >", "< LIGHT >", "< FINE, FOES TOO >", "< FINEST, FOES TOO >" };
static const char *const shine_notes[] = { "No shine.",
                                           "Light shine, coarse.",
                                           "Finer shine (4x), foes too.",
                                           "Finest shine (16x), foes too." };
static const char *const lighting[] = { "< FIXED SUN >", "< ROOM LIGHT >", "< ROOM + LAMPS >", "< ROOM + ALL LAMPS >" };
static const char *const lighting_notes[] = { "One grey sun in every room.",
                                              "Characters and props take the light and colour of the floor under them.",
                                              "Also lights from alarms, fires, screens and energy swords, on characters and near walls.",
                                              "Every lamp lights every wall in its reach, not just the nearest." };

static const char *const video_shape_names[VIDEO_SHAPE_COUNT] = { "4:3", "16:10", "16:9" };

/* One row of a VIDEO tab, by id (menu.h video_row_id_t): its label, its value text ("" for an action row) and the help line under the list. */
static const char *const shadow_names[VIDEO_SHADOW_COUNT] = { "OFF", "", "", "CHAO", "FAIRY", "", "", "",
                                                                "", "ROCKFORT (HIGH)", "ROCKFORT (LOW)", "", "WORLD SERIES", "CALIBUR", "", "YOKOSUKA" };   /* by stored value; "" = deprecated.
                                                                 * CHAO was ITALIAN, ROCKFORT was FOGGY HILL (her 2026-11-03; identifiers keep the old names) */

static void debug_row_text(const video_t *v, video_row_id_t id, const char **label, char *value, size_t cap, const char **note);   /* below the pages marker */
static void video_row_text(const menu_t *m, video_row_id_t id, const char **label, char *value, size_t cap, const char **note) {
    const video_t *v = &m->video;
    int width = video_res_width[v->res_index];
    value[0] = 0;
    switch (id) {
        case VROW_QUALITY:
            *label = "QUALITY";
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
            *note = m->campaign_active ? "Sets all but RESOLUTION. In a match: 90% distance, no bump."   /* F15.d: level.c video_apply_options */
                                       : "Sets every option. In a match: 90% distance, no bump.";
#else
            *note = m->campaign_active ? "Sets every option but RESOLUTION and AGE. XTREME asks to save, then goes to the menu."
                                       : "Sets every option on every tab but AGE. Changing one reads CUSTOM.";
#endif
            snprintf(value, cap, "%s", presets[video_preset_match(v, m->campaign_active)]); break;
        case VROW_WIDESCREEN:
            *label = "SCREEN SHAPE";
            *note = v->res_index == VIDEO_RES_WIDE ? "Your TV's shape. Set the TV to stretch to match. No 4:3 at 768x480."
                                                   : "Your TV's shape. 16:10 or 16:9: stretch the picture on the TV to match.";
            snprintf(value, cap, "%s", video_shape_names[v->widescreen >= 0 && v->widescreen < VIDEO_SHAPE_COUNT ? v->widescreen : 0]); break;
        case VROW_RESOLUTION:   /* the video mode of levels and cutscenes (level.c level_pvr_start); menus always run at 640x480 */
            *label = "RESOLUTION";
            if (m->campaign_active) { *note = "Locked in a running game. Quit to the title to change it."; snprintf(value, cap, "%dx%d", width, video_res_height[v->res_index]); break; }
            *note = v->res_index == VIDEO_RES_WIDE ? "EXPERIMENTAL wider picture. May blank the screen. Applies on the next load."
                  : width >= 640 ? "640x480: sharp. RIGHT tests 768x480 (experimental, back after 10 s). Applies on the next load."
                                 : "320x240: softer picture. Applies on the next load.";
            snprintf(value, cap, "< %dx%d >", width, video_res_height[v->res_index]); break;
        case VROW_CAMPAIGN_FOV:
            *label = "FIELD OF VIEW";
            *note = "Campaign view width, 40 to 90 degrees. Presets 60 or 70.";
            snprintf(value, cap, "< %d DEG >", v->campaign_fov); break;
        case VROW_FRAME_RATE:
            *label = "FRAME RATE";
            *note = v->frame_rate == VIDEO_FPS_UNCAPPED ? "Up to 60 frames a second. Camera and aim feel lighter."
                                                         : "Locks the picture to 30 frames a second: even, steady motion.";
            snprintf(value, cap, "< %s >", v->frame_rate == VIDEO_FPS_UNCAPPED ? "UNCAPPED" : "30 CAP"); break;
        case VROW_HUD_MARGIN:
            *label = "HUD MARGIN"; *note = "Keeps the HUD off the screen edges.";
            snprintf(value, cap, "%s", margins[v->hud_margin]); break;
        case VROW_DEFAULTS:
            *label = "RESTORE DEFAULTS"; *note = "Balanced quality, all video options."; break;
        case VROW_DRAW_DISTANCE:
            *label = "DRAW DISTANCE"; *note = "How far the world is drawn, as a share of full range. Fog hides the edge.";
            if (video_draw_dynamic(v->draw_distance)) {
                static char dyn_note[144];   /* level.c dd_frame, dyndist.h: after OBJECT DETAIL DYNAMIC, this, then the detail maps; 50% floor in a vehicle (dyndist_mode) */
                const int strong = v->draw_distance == VIDEO_DRAW_DYNAMIC_STRONG;
                const char *const base = strong ? "Keeps 30 frames a second: 30 to 90%, reacts fast; 50% in a vehicle." : "Keeps 30 frames a second: 50 to 90%.";
                if (menu_dyndist_live_pct > 0) snprintf(dyn_note, sizeof(dyn_note), "%s Now %d%%.", base, menu_dyndist_live_pct);
                else snprintf(dyn_note, sizeof(dyn_note), "%s", base);
                *note = dyn_note;
                snprintf(value, cap, strong ? "< DYNAMIC (STRONG) >" : "< DYNAMIC >"); break;
            }
            snprintf(value, cap, "< %d%% >", video_draw_percent(v->draw_distance)); break;
        case VROW_DETAIL_DISTANCE:
            *label = "DETAIL DISTANCE"; *note = "Fine surface detail on near walls, up to this many metres.";
            if (video_detail_distance[v->detail_distance] <= 0.0f) { snprintf(value, cap, "< OFF >"); }
            else { snprintf(value, cap, "< %d m >", metres(video_detail_distance[v->detail_distance])); }
            break;
        case VROW_BUMP:
            *label = "BUMP MAP"; *note = "Real bump lighting on near walls, up to this many metres.";
            if (video_bump_distance[v->bump_distance] <= 0.0f) { snprintf(value, cap, "< OFF >"); }
            else { snprintf(value, cap, "< %d m >", metres(video_bump_distance[v->bump_distance])); }
            break;
        case VROW_OBJECT_DISTANCE:   /* level.c object_reach: props, vehicles and allied / neutral bipeds fade out here; enemies keep their own rule */
            *label = "OBJECT DISTANCE"; *note = "Props, vehicles, doors and allies fade past this distance. Enemies stay hidden until they fight.";
            if (video_object_distance[v->object_distance] <= 0.0f) { snprintf(value, cap, "< FAR >"); }
            else { snprintf(value, cap, "< %d m >", metres(video_object_distance[v->object_distance])); }
            break;
        case VROW_FAR_PROPS:   /* level.c xfar_on: the XFAR far-far trees (cross-quads) and rocks; campaign only, OUTPOST / FIREFIGHT always show them */
            *label = "FAR PROPS"; *note = "Far trees and rocks stay to 152 m. OFF: they fade at the object distance. Applies on the next load.";
            snprintf(value, cap, "%s", v->far_props ? "ON" : "OFF"); break;
        case VROW_OBJECT_DETAIL:
            *label = "OBJECT DETAIL"; *note = level_notes[v->object_detail];
            snprintf(value, cap, "%s", object_levels[v->object_detail]); break;
        case VROW_CUTSCENE_DETAIL:
            *label = "CUTSCENE DETAIL"; *note = "Chief, Cortana and other stars in cutscenes. MEDIUM+: Cortana glow, code rain.";
            snprintf(value, cap, "%s", levels[v->cutscene_detail]); break;
        case VROW_OBJECT_LIGHTING:
            *label = "OBJECT LIGHTING"; *note = lighting_notes[v->object_lighting];
            snprintf(value, cap, "%s", lighting[v->object_lighting]); break;
        case VROW_OBJECT_SHADOWS:
            *label = "OBJECT SHADOWS";
            {   /* the user's names (2026-10-22); a deprecated value (never offered, menu_sanitize moves it) reads as its replacement */
                const char *const *names = shadow_names;
                static const char *const notes[VIDEO_SHADOW_COUNT] = {
                    "No shadows at all.", "", "",
                    "A soft round blob under the 16 nearest characters.",
                    "Foot cones to 61 m, up to 8 a character.",
                    "", "",
                    "",
                    "",
                    "Foot cones; the nearest few shade their own bodies, in play too.",
                    "Foot cones; in cutscenes characters softly shade their own bodies.",
                    "",
                    "Body-shaped blue-grey shadows. Next load. Used with permission by John" MW_HARD_SPACE_S "Brooks.",   /* the credit's name never splits (menu_layout_test) */
                    "Hard floor shadows under those near you, vehicles too. Next load.",
                    "",
                    "Experimental. Hard floor shadows on those near you; cutscenes add self-shading. Next load." };   /* MENU_WORDING.md G3 (Gouache + Scholar 2026-11-03); SH4DOW-DC's copyright sits in the credits */
                const int s = video_shadow_kept[v->object_shadows < 0 ? 0 : v->object_shadows >= VIDEO_SHADOW_COUNT ? VIDEO_SHADOW_COUNT - 1 : v->object_shadows];
                *note = notes[s];
                snprintf(value, cap, "< %s >", names[s]);
            }
            break;
        case VROW_ARMOUR_DETAIL:   /* level.c draw_hero_detail: OpenCE's detail map on the Chief's armour and the first person hands (the hands' shed under load, S1 of dyndist.h, is FRAME FAR step 0: the hands lose the grain first, OBJECT DETAIL DYNAMIC only) */
            *label = "ARMOUR DETAIL"; *note = "Extra fine detail on the armour. OFF: plain.";
            snprintf(value, cap, "%s", v->armour_detail ? "ON" : "OFF"); break;
        case VROW_AGE:   /* level.c jig_prepare: Cortana's chest springs, a few vertices a frame; AGE is a general setting, today it drives Cortana's physics; not a QUALITY knob */
            *label = "AGE";
            *note = "The \"Tomonobu Itagaki would be proud\" option.";
            if (v->age <= 0) snprintf(value, cap, "< OFF >"); else snprintf(value, cap, "< AGE %d >", v->age > VIDEO_AGE_MAX ? VIDEO_AGE_MAX : v->age);
            break;
        case VROW_SHADER_WATER:   /* level.c draw_detail: two of the tag's four ripple rows (water_rows.h) */
            *label = "WATER RIPPLES"; *note = "A busier moving surface.";
            if (v->shader_water <= 0) snprintf(value, cap, "< OFF >"); else snprintf(value, cap, "< %d%% >", v->shader_water * 25);
            break;
#if SHADERS_TEST
        case VROW_SHADER_GRASS: {   /* level.c draw_near_ground */
            static const char *const grass[VIDEO_GRASS_VALUES] = { "< OFF >", "< SOFT >", "< SHARP >" };
            *label = "GRASS"; *note = v->shader_grass == 2 ? "Crisp blades. Applies from the next level." : "Blades and rough turf close to you.";
            snprintf(value, cap, "%s", grass[v->shader_grass < 0 || v->shader_grass >= VIDEO_GRASS_VALUES ? 0 : v->shader_grass]); break;
        }
        case VROW_SHADER_SNOW:
            *label = "SNOW"; *note = "A soft crust close to you.";
            snprintf(value, cap, "%s", v->shader_snow == 2 ? "< HIGH >" : v->shader_snow == 1 ? "< LOW >" : "< OFF >"); break;
        case VROW_SHADER_WATER_Z: {
            static const char *const water_z[VIDEO_WATER_Z_VALUES] = { "< OFF >", "< LADDER >", "< RIPPLE >", "< NEAR >" };
            *label = "WATER DEPTH TEST"; *note = "Test image only. Compare water edges.";
            snprintf(value, cap, "%s", water_z[v->shader_water_z < 0 || v->shader_water_z >= VIDEO_WATER_Z_VALUES ? 0 : v->shader_water_z]); break;
        }
        case VROW_SHADER_FORCE_DETAIL: {
            static const char *const force[VIDEO_FORCE_DETAIL_VALUES] = { "< OFF >", "< 49 M >", "< 37 M >", "< 27 M >", "< 18 M >", "< 9 M >" };
            *label = "FORCE DETAIL"; *note = "Test image only. Fixes the fine detail range.";
            snprintf(value, cap, "%s", force[v->shader_force_detail < 0 || v->shader_force_detail >= VIDEO_FORCE_DETAIL_VALUES ? 0 : v->shader_force_detail]); break;
        }
        case VROW_SHADER_DETAIL_FADE:
            *label = "DETAIL FADE"; *note = "Test image only. Fine detail fades later.";
            snprintf(value, cap, "%s", v->shader_detail_fade ? "< 85 % >" : "< 70 % >"); break;
        case VROW_SHADER_MIP_BIAS:
            *label = "MIP BIAS"; *note = "Test image only. Sharper far textures, may shimmer.";
            snprintf(value, cap, "%s", v->shader_mip_bias ? "< 0.75 >" : "< 1.00 >"); break;
#endif
        case VROW_WALL_REFLECTIONS:
            *label = "WALL + GLASS SHINE"; *note = wall_notes[v->reflection_environment];   /* every glass follows this row (menu.h video_wall_glass) */
            snprintf(value, cap, "%s", wall_levels[v->reflection_environment]); break;
        case VROW_REFLECTION_DISTANCE:
            *label = "REFLECTION DISTANCE"; *note = "How far wall shine reaches, in metres (more when zoomed).";
            snprintf(value, cap, "< %d m >", metres(video_reflection_distance[v->reflection_distance])); break;
        case VROW_VEHICLE_REFLECTIONS:
            *label = "VEHICLE SHINE"; *note = vehicle_notes[v->reflection_vehicles];   /* vehicle glass follows WALL + GLASS SHINE */
            snprintf(value, cap, "%s", vehicle_levels[v->reflection_vehicles]); break;
        case VROW_ARMOUR_REFLECTIONS:
            *label = "CHARACTER SHINE"; *note = shine_notes[v->reflection_armour];
            snprintf(value, cap, "%s", shine_levels[v->reflection_armour]); break;
        case VROW_PARTICLES:
            *label = "PARTICLES";
            *note = v->particles == VIDEO_PARTICLE_XTREME ? "Most sparks, smoke and scorch marks; every steam and fire in view. Rocket smoke trails 2.4 s."
                  : v->particles == 2 ? "Many sparks, smoke and scorch marks. Rocket smoke trails 2 s."
                  : v->particles == 1 ? "More sparks, smoke and scorch marks. Rocket smoke trails 1 s."
                  : "Fewer sparks, smoke and scorch marks. Rocket smoke trails 0.5 s.";
            if (v->particles == VIDEO_PARTICLE_XTREME) snprintf(value, cap, "< 256, ALL EMITTERS >");
            else snprintf(value, cap, "< %d >", video_particle_cap[v->particles]);
            break;
        case VROW_TOOL_THEATRE:   /* F-THEATRE (dev images only) */
            *label = "PLAY SCENE";
            *note = "LEFT / RIGHT picks a cutscene, A plays it. Writes no save.";
            if (m->campaign_active) snprintf(value, cap, "END THE GAME FIRST");
            else snprintf(value, cap, "< %s >", theatre_scenes[menu_theatre_pick].name);
            break;
        case VROW_VEHICLE_PARTICLES:   /* Halo: DCE DEPARTURE (src/vehicle_fx_density.h): visual only, no gameplay */
            *label = "VEHICLE PARTICLES";
            *note = "Dust, spray, smoke and fire from vehicles, as a percent of full. Gameplay never changes.";
            snprintf(value, cap, "< %d%% >", (int)video_vehicle_particle_pct[v->vehicle_particles]); break;
        case VROW_FLASHLIGHT:
            *label = "FLASHLIGHT ON OBJECTS"; *note = v->flash_objects ? "Flashlight also lights characters and props." : "Flashlight lights walls only.";
            snprintf(value, cap, "%s", v->flash_objects ? "ON" : "OFF"); break;
        case VROW_FLASHLIGHT_SENS:   /* Halo: DCE DEPARTURE (the auto-on threshold; 100 % = OpenCE); a release row since HALOCFG v43; no QUALITY preset sets it */
            *label = "FLASHLIGHT SENSITIVITY";
            *note = "When it turns on alone. Higher: sooner.";
            snprintf(value, cap, "< %d%% >", video_flash_sens_pct[v->flash_sens >= 0 && v->flash_sens < VIDEO_FLASH_SENS_COUNT ? v->flash_sens : VIDEO_FLASH_SENS_DEFAULT]); break;
        case VROW_DEBUG_INFO:
            *label = "DEBUG INFO";
            *note = "On-screen panel for testers: frame rate, timings, models in view.";
            snprintf(value, cap, "< %s >", debug_name(m->debug_info)); break;
        case VROW_DEBUG_SHIP_CARDS: case VROW_DEBUG_ALL_CARDS: case VROW_DEBUG_UPFAILS: case VROW_DEBUG_MEMLOG: case VROW_DEBUG_LOGSCREEN: case VROW_DEBUG_LADDER:
        case VROW_DEBUG_KEEPNAMES: case VROW_DEBUG_SERIAL: case VROW_CMP_HIDE: case VROW_CMP_TREES: case VROW_CMP_ROCKS: case VROW_CMP_BALANCED: case VROW_CMP_SPHERE: case VROW_CMP_PERCEPTION: case VROW_CMP_BOULDER_HULLS: case VROW_CMP_REJECT_OFF: case VROW_CMP_KEEP_ON: case VROW_TOOL_TELEPORT:
        case VROW_TOOL_NEXT: case VROW_TOOL_GOD: case VROW_TOOL_FREEZE: case VROW_TOOL_VIS: case VROW_TOOL_LIFT:
            debug_row_text(v, id, label, value, cap, note); break;
        case VROW_ANTI_ALIASING:   /* the PVR's horizontal supersample (level.c level_pvr_fsaa); the PVR is set up when a level starts */
            *label = "ANTI-ALIASING"; *note = v->res_index == VIDEO_RES_WIDE ? "Off at 768x480." : v->anti_aliasing == VIDEO_AA_2X ? "Smooths upright edges, HUD included. Applies on the next load." : "No edge smoothing.";
            snprintf(value, cap, "< %s >", v->anti_aliasing == VIDEO_AA_2X ? "2X" : "OFF"); break;
        default:
            *label = ""; *note = ""; break;
    }
}


/* ---- pages */
/* The DEBUG, COMPARE and TOOLS rows (dev images only, menu_dev_image): engineering text for the testers (memory words allowed here, not in the player rows). */
static void debug_row_text(const video_t *v, video_row_id_t id, const char **label, char *value, size_t cap, const char **note) {
    switch (id) {
        case VROW_DEBUG_SHIP_CARDS:   /* level.c debug_ship_cards (dev images only) */
            *label = "DISABLE VEHICLE CARDS";
            *note = "Banshee, Ghost, Wraith and dropship draw their simplest model far away. Applies on the next load.";
            snprintf(value, cap, "%s", v->debug_ship_cards ? "ON" : "OFF"); break;
        case VROW_DEBUG_ALL_CARDS:
            *label = "DISABLE ALL CARDS";
            *note = "No flat pictures: things draw their model up close and vanish where the picture was. Applies on the next load.";
            snprintf(value, cap, "%s", v->debug_all_cards ? "ON" : "OFF"); break;
        case VROW_DEBUG_MEMLOG:
            *label = "MEMORY LOG";
            *note = "Screen of free memory per load phase, failed sounds and freed tag names. Next load fills it.";
            snprintf(value, cap, "%s", v->debug_bits & MENU_DBG_MEMLOG ? "ON" : "OFF"); break;
        case VROW_DEBUG_LOGSCREEN:
            *label = "LOG ON SCREEN";
            *note = "The last 100 serial log lines on screen, a page at a time, for screenshots.";
            snprintf(value, cap, "%s", v->debug_bits & MENU_DBG_LOGSCREEN ? "ON" : "OFF"); break;
        case VROW_DEBUG_LADDER: {
            static const char *const steps[MENU_DBG_LADDER_STEPS] = { "< OFF >", "< L1 >", "< L1+L2 >", "< L1+L2+L4 >" };
            *label = "FORCE RAM LADDER";
            *note = "Forces the tight-map steps (L1, L2, L4) on any map. Applies on the next load.";
            snprintf(value, cap, "%s", steps[v->debug_ladder < 0 ? 0 : v->debug_ladder >= MENU_DBG_LADDER_STEPS ? MENU_DBG_LADDER_STEPS - 1 : v->debug_ladder]); break;
        }
        case VROW_DEBUG_KEEPNAMES:
            *label = "KEEP TAG NAMES";
            *note = "Keeps map file names loaded, so each log line names its file. Applies on the next load.";
            snprintf(value, cap, "%s", v->debug_bits & MENU_DBG_KEEPNAMES ? "ON" : "OFF"); break;
        case VROW_DEBUG_SERIAL:
            *label = "SERIAL LOG";
            *note = "Full log on the serial cable, loads run slower. Next load.";
            snprintf(value, cap, "%s", SERIAL_VERBOSE ^ (v->debug_serial != 0) ? "FULL" : "QUIET"); break;
        case VROW_CMP_HIDE:
            *label = "ENEMY HIDE/SLEEP OFF";
            *note = "Enemies past the object distance drawn and targetable again; far ones keep thinking. Applies at once.";
            snprintf(value, cap, "%s", v->debug_bits & MENU_DBG_HIDE_OFF ? "ON" : "OFF"); break;
        case VROW_CMP_TREES:
            *label = "CROSS-QUADS OFF";
            *note = "Far trees past the object distance are not drawn as crossed pictures. At once.";
            snprintf(value, cap, "%s", v->debug_bits & MENU_DBG_QUADS_OFF ? "ON" : "OFF"); break;
        case VROW_CMP_ROCKS:
            *label = "FAR ROCKS OFF";
            *note = "Far rocks and small props past the object distance are not drawn. At once.";
            snprintf(value, cap, "%s", v->debug_bits & MENU_DBG_ROCKS_OFF ? "ON" : "OFF"); break;
        case VROW_CMP_BALANCED:
            *label = "BALANCED NEAR/FAR OFF";
            *note = "At Balanced every enemy gets the sharper model again, not just the aimed and nearest ones. At once.";
            snprintf(value, cap, "%s", v->debug_bits & MENU_DBG_BALANCED_OFF ? "ON" : "OFF"); break;
        case VROW_CMP_SPHERE:
            *label = "SPHERE CAP OFF";
            *note = "Real reflection maps on walls, glass and vehicles in play, as the setting says. On resume.";
            snprintf(value, cap, "%s", v->debug_bits & MENU_DBG_SPHERE_OFF ? "ON" : "OFF"); break;
        case VROW_CMP_REJECT_OFF:
            *label = "SURFACE REJECT OFF";
            *note = "Collision tests every nearby surface in full instead of skipping those clearly out of reach. Same result, slower. At once.";
            snprintf(value, cap, "%s", v->debug_bits & MENU_DBG_REJECT_OFF ? "ON" : "OFF"); break;
        case VROW_CMP_KEEP_ON:
            *label = "KEEP ACROSS BSP";
            *note = "Next part of a level reuses what it shares. Faster.";
            snprintf(value, cap, "%s", v->debug_bits & MENU_DBG_KEEP_ON ? "ON" : "OFF"); break;
        case VROW_CMP_BOULDER_HULLS:
            *label = "BOULDER HULLS";
            *note = "Walking and AI use simple hulls on the four desert boulder types. Shots keep the real rock. At once.";
            snprintf(value, cap, "%s", v->debug_bits & MENU_DBG_BOULDER_HULLS ? "ON" : "OFF"); break;
        case VROW_CMP_PERCEPTION:
            *label = "ENEMY EYES FROM TAGS";
            *note = "Enemies see by their own sight range and angle.";
            snprintf(value, cap, "%s", v->debug_bits & MENU_DBG_PERCEPTION ? "ON" : "OFF"); break;
        case VROW_TOOL_TELEPORT:
            *label = "TELEPORT TO CLUSTER";
            *note = "LEFT / RIGHT picks a room of this map, A moves you to its middle when you resume.";
            if (menu_debug_clusters > 0) snprintf(value, cap, "< %d OF %d%s >", menu_debug_pick + 1, menu_debug_clusters,
                                                  menu_debug_cluster_valid && !menu_debug_cluster_valid(menu_debug_pick) ? " EMPTY" : "");
            else snprintf(value, cap, "IN A LEVEL ONLY");
            break;
        case VROW_TOOL_NEXT:
            *label = "NEXT CLUSTER";
            *note = "A moves you to the middle of the next room of this map, in order, when you resume.";
            if (menu_debug_clusters > 0) snprintf(value, cap, "%d OF %d", menu_debug_pick + 1, menu_debug_clusters);
            else snprintf(value, cap, "IN A LEVEL ONLY");
            break;
        case VROW_TOOL_GOD:
            *label = "GODMODE";
            *note = "You take no damage. At once. Campaign only: never in OUTPOST or FIREFIGHT.";
            snprintf(value, cap, "%s", v->debug_bits & MENU_DBG_GOD ? "ON" : "OFF"); break;
        case VROW_TOOL_FREEZE:
            *label = "FREEZE AI";
            *note = "Every character stands still and does not think or shoot. At once.";
            snprintf(value, cap, "%s", v->debug_bits & MENU_DBG_FREEZE ? "ON" : "OFF"); break;
        case VROW_TOOL_VIS:
            *label = "SHOW HIDDEN WALLS";
            *note = "Draws the ground and walls that hills and buildings hide. For comparing. At once.";
            snprintf(value, cap, "%s", v->debug_bits & MENU_DBG_VIS_OFF ? "ON" : "OFF"); break;
        case VROW_TOOL_LIFT:
            *label = "HIDE GRAV LIFT";
            *note = "Hides the lift beam. At once.";
            snprintf(value, cap, "%s", v->debug_bits & MENU_DBG_LIFT_OFF ? "ON" : "OFF"); break;
        case VROW_TOOL_GIVE_SHIELD:
            *label = "GIVE OVER SHIELD";
            *note = "Gives the over shield on the next frame. Session only.";
            snprintf(value, cap, "%s", "< A >"); break;
        case VROW_TOOL_GIVE_CAMO:
            *label = "GIVE CAMO";
            *note = "Gives active camouflage on the next frame. Session only.";
            snprintf(value, cap, "%s", "< A >"); break;
        case VROW_DEBUG_UPFAILS:
            *label = "UPFAILS";
            *note = "Lists every texture, picture, model and file that failed to load, on screen and in the log.";
            snprintf(value, cap, "%s", v->debug_upfails ? "ON" : "OFF"); break;
        default: *label = ""; *note = ""; break;
    }
}

static void page_main(page_t *p, const menu_t *m) {
    /* by id (menu.h main_id_t); the order on screen is menu.c menu_main_order */
    static const char *const labels[MAIN_IDS] = { "CAMPAIGN", "MULTIPLAYER", OUTPOST_RELEASE ? "OUTPOST" : "OUTPOST FIREFIGHT", "ONI DATABASE", "DISCOGRAPHY", "SETTINGS", "CREDITS", "RECORDINGS" };
    static const char *const notes[MAIN_IDS] = {
        "Campaign: choose any level.",
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
        "Slayer or Team Slayer with up to 7 bots.",
#else
        "",
#endif
        "Survive waves of the Flood or Covenant in a ruined arena. Play alone or with up to 3 teammates.",
        "Model viewer: heroes, enemies, vehicles, weapons.",
        "The music player. Play the albums back to back or one track at a time.",
        "Controls, video, audio and console.", "The people behind Halo.", "Replay the scenes you have seen."
    };
    begin(p, NULL, 0, 0);
    p->list_top = 170; p->card_top = 120; p->pitch = 36;   /* under the logo and its line; 36 at any row count: nothing jumps when a row appears (F-MP-GREY) */
    p->s->text(p->s->user, MW_FONT_SMALL, 44, 114, "DREAMCAST EVOLVED", MW_MUTE, 100);
    draw_version(p);
    const int rows = menu_main_rows(m), cursor = m->main_row >= 0 && m->main_row < rows ? m->main_row : 0;   /* a running campaign hides OUTPOST FIREFIGHT, DREAMCAST MAGIC and DISCOGRAPHY */
    for (int i = 0; i < rows; i++) {
#if !(defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER)   /* the MP ELF: a live row */
        if (menu_main_id(m, i) == MAIN_MULTIPLAYER) {   /* F-MP-GREY: faint, no slab, no card; two pieces close the font's wide A-Y */
            const int x = LIST_X + 4, base = p->list_top + i * p->pitch;
            p->s->text(p->s->user, MW_FONT_ITEM, x, base, "MULTIPLA", MW_FAINT, MD_ROW_SCALE);
            p->s->text(p->s->user, MW_FONT_ITEM, x + tw(p->s, MW_FONT_ITEM, "MULTIPLA", MD_ROW_SCALE) - 2, base, "YER", MW_FAINT, MD_ROW_SCALE);
            if (mw_theme->rules) row_rule(p, base, 0, 0);
            continue;
        }
#endif
        list_row(p, i, i == 0 && (p->info->level_paused || p->info->resident) ? "RESUME" : labels[menu_main_id(m, i)], NULL, i == cursor);
    }
    const int sel = menu_main_id(m, cursor);
    card_t c = { 0 };
    c.name = cursor == 0 && (p->info->level_paused || p->info->resident) ? "RESUME" : labels[sel];
    c.note = notes[sel];
    card_draw(p, &c);
    footer(p, hints_select, 2, NULL, 0);
}

/* RECORDINGS (F-THEATRE, slice 2; a Halo: DCE extra): the scenes seen, in story order; a row not seen yet keeps its place with no name */
static void page_recordings(page_t *p, const menu_t *m) {
    static const char *const missions[MAP_COUNT] = { "THE PILLAR OF AUTUMN", "HALO", "THE TRUTH AND RECONCILIATION", "THE SILENT CARTOGRAPHER", "ASSAULT ON THE CONTROL ROOM",
                                                     "343 GUILTY SPARK", "THE LIBRARY", "TWO BETRAYALS", "KEYES", "THE MAW" };
    list_item_t items[RECORDINGS];
    const int rows = menu_recording_rows(m), row = m->rec_row >= 0 && m->rec_row < rows ? m->rec_row : 0;
    begin(p, "RECORDINGS", 0, 0);
    for (int i = 0; i < rows; i++) {
        const int id = menu_recording_id(m, i), seen = (int)(m->played >> id & 1u);
        items[i] = (list_item_t){ seen ? recordings[id].name : "?????", NULL, 0, seen ? 0 : LIST_DIM };
    }
    list_rows(p, items, rows, row);
    const int id = menu_recording_id(m, row), seen = (int)(m->played >> id & 1u);
    card_t c = { 0 };
    c.name = items[row].label;
    c.value = seen && recordings[id].map < MAP_COUNT ? missions[recordings[id].map] : NULL;
    c.note = seen ? "Press A to play." : "Not seen yet.";
    card_draw(p, &c);
    footer(p, hints_select, 2, NULL, 0);
}

/* A HIGH SCORES entry's arena (the high nibble of its side byte, firefight.h FF_PICKS): nothing for PURGATORY (old entries are PURGATORY), ", NAME" for the others. */
static const char *arena_suffix(unsigned pick) {
    static const char *const names[MENU_FF_ARENAS] = { "", ", TERMINUS", ", LANDFALL", ", HIGH GROUND", ", ICEFALL", ", WHITEOUT", ", LANDFALL", ", SALT PAN", ", KESTREL YARD", ", VARGA RING", ", LOW CAIRN", ", DEAD LIGHT", ", LOCKOUT", ", ZANZIBAR", ", MIDSHIP", ", IVORY TOWER" };
    return pick < MENU_FF_ARENAS ? names[pick] : "";
}

/* FIREFIGHT's start page (a Halo: DCE extra, not in the original game): FIGHT picks what the waves are made of, START begins. */
static void page_firefight(page_t *p, const menu_t *m) {
    static const char *const sides[MENU_FF_SIDES] = { "FLOOD", "COVENANT", "QUARANTINE" };
    static const char *const side_notes[MENU_FF_SIDES] = {
        "Flood infection, combat forms and carriers. Their guns drop for you. Hosted on both discs.",
        "Grunts, jackals, elites and hunters; their guns drop for you. The host map differs by disc.",
        "Covenant, Flood and rare Forerunner sentinels together. Sentinels are worth three times the points."
    };
    const int side = m->ff_side >= 0 && m->ff_side < MENU_FF_SIDES ? m->ff_side : 0;
    const int ok = menu_ff_side_ok(m, side);
    static const char *const arenas[MENU_FF_ARENAS] = { "PURGATORY", "TERMINUS", "LANDFALL", "HIGH GROUND", "ICEFALL", "WHITEOUT", "LANDFALL", "SALT PAN", "KESTREL YARD", "VARGA RING", "LOW CAIRN", "DEAD LIGHT", "LOCKOUT", "ZANZIBAR", "MIDSHIP", "IVORY TOWER" };   /* firefight.h ff_pick_names: LANDFALL at 2 and 6 duplicate, not renamed here -- cross-file with firefight.h / firefight_arenas.h / tests/test_firefight_arena.py, flagged to the lead rather than renamed alone */
    static const char *const arena_notes[MENU_FF_ARENAS] = {
        "A flat floor, the barrier 55 m out, the host map's sky and music.",
        "A darker, tighter flat ruin, barrier 43 m out, half gravity, a wave 10 gone wild.",
        "Beach under Forerunner pylons, with stairs and decks. Barrier 67 m out.",
        "Plateau, Forerunner structure and shore slopes. Barrier 67 m out; a wave 10 gone wild.",
        "Snow canyon, cliffs for walls, rock terraces. Barrier 67 m out.",
        "Open snow bowl and a Forerunner door. Barrier 67 m out; a wave 10 gone wild.",
        "A small field under the drop zone. Barrier 40 m out.",
        "A wide dry flat, long sight lines, little cover. Barrier 55 m out.",
        "An old shipyard, walls and crates in short lanes. Barrier 46 m out.",
        "A dead refinery of pillars in dark rust, narrow lanes. Barrier 49 m out.",
        "A rock field by the old dig site. Barrier 49 m out.",
        "Night arena, floor and barrier near black. Bring the flashlight. Barrier 49 m out.",
        "Stairs, decks and narrow lanes under snow. Barrier 67 m out.",
        "Sunlit beach: seawall, big wheel, gate and crane. Barrier 67 m out.",
        "Small hall: central pillar, ramps, glass and light panels. Barrier 67 m out.",
        "A park of concrete blocks, a pool and glass. Barrier 67 m out."
    };
    const int arena = m->ff_arena >= 0 && m->ff_arena < MENU_FF_ARENAS ? m->ff_arena : 0;
    const unsigned arena_mask = menu_ff_arena_mask(m);   /* the card lists only the arenas this side's host offers (4 on a host with real-level arenas) */
    const char *arena_list[MENU_FF_ARENAS];
    int arena_count = 0, arena_at = 0;
    for (int a = 0; a < MENU_FF_ARENAS; a++)
        if (arena_mask >> a & 1u) { if (a == arena) arena_at = arena_count; arena_list[arena_count++] = arenas[a]; }
    static const char *const rates[2] = { "60", "30" };   /* FRAME RATE, in the order of FFR_FLAG_FPS30 */
    static const char *const rate_notes[2] = {
        "60 fps for this run only, video at Performance. Crowded waves hold 30. Saved settings unchanged.",
        "30: your own video settings, as in the campaign."
    };
    const int rate = (m->ff_table.flags & FFR_FLAG_FPS30) ? 1 : 0;
    char value[24], arena_value[24], rate_value[12], players_note[200];   /* the card points at these after the row blocks close: function scope */
    snprintf(value, sizeof(value), ok ? "< %s >" : "NOT ON THIS DISC", sides[side]);
    begin(p, OUTPOST_RELEASE ? "FIREFIGHT" : "OUTPOST FIREFIGHT", 0, 0);
    list_row(p, 0, "FIGHT", value, m->ff_row == 0);
    snprintf(arena_value, sizeof(arena_value), "< %s >", arenas[arena]);
    list_row(p, 1, "ARENA", arena_value, m->ff_row == 1);
    const unsigned diff = ffd_level_from_flags(m->ff_table.flags);   /* DIFFICULTY (src/firefight_difficulty.h): the HALOFIRE flags, NORMAL by default */
    char diff_value[16], diff_note[400];
    snprintf(diff_value, sizeof(diff_value), "< %s >", ff_diff_names[diff]);
    list_row(p, MENU_FF_ROW_DIFF, "DIFFICULTY", diff_value, m->ff_row == MENU_FF_ROW_DIFF);
    snprintf(rate_value, sizeof(rate_value), "< %s >", rates[rate]);
    list_row(p, MENU_FF_ROW_FPS, "FRAME RATE", rate_value, m->ff_row == MENU_FF_ROW_FPS);
    const unsigned players = menu_ff_players_of(m, ffa_players_from_flags(m->ff_table.flags));
    static const char *const players_options[4] = { "1", "2", "3", "4" };
    char players_value[12];
    snprintf(players_value, sizeof(players_value), "< %u >", players);
    list_row(p, MENU_FF_ROW_PLAYERS, "PLAYERS", players_value, m->ff_row == MENU_FF_ROW_PLAYERS);
    list_row(p, MENU_FF_ROW_START, "START", NULL, m->ff_row == MENU_FF_ROW_START);
    list_row(p, MENU_FF_ROW_SCORES, "HIGH SCORES", NULL, m->ff_row == MENU_FF_ROW_SCORES);
    if (!OUTPOST_RELEASE) list_row(p, MENU_FF_ROW_CODEX, "CODEX", NULL, m->ff_row == MENU_FF_ROW_CODEX);
    card_t c = { 0 };
    if (m->ff_row == 0) {
        c.name = "FIGHT";
        c.value = value;
        c.adjustable = ok;
        c.options = sides;
        c.option_count = MENU_FF_SIDES;
        c.option_current = side;
        c.note = side_notes[side];
    } else if (m->ff_row == 1) {
        c.name = "ARENA";
        c.value = arena_value;
        c.adjustable = 1;
        c.options = arena_list;
        c.option_count = arena_count;
        c.option_current = arena_at;
        c.note = arena_notes[arena];
    } else if (m->ff_row == MENU_FF_ROW_DIFF) {
        /* the numbers are the step's own (firefight_difficulty.h ffd_steps), so a tuned table never leaves the card behind */
        const ffd_step_t *st = ffd_step(ff_step_free(diff));
        const int units = (int)(st->units * 100.0f + 0.5f) - 100, gap = (int)(st->interval * 100.0f + 0.5f) - 100;   /* percent, rounded */
        const int dmg = (int)(st->damage_add * 100.0f + (st->damage_add >= 0.0f ? 0.5f : -0.5f)), pts = (int)(st->score * 100.0f + 0.5f);
        if (diff == FF_DIFF_NORMAL) snprintf(diff_note, sizeof(diff_note), "How hard the waves are. NORMAL is standard; easier earns fewer points, harder more. Points x1.00.");
        else snprintf(diff_note, sizeof(diff_note), "%s: %d%% %s enemies, %d%% %s apart, %d%% %s damage taken. Points x%d.%02d.", ff_diff_names[diff],
                      units < 0 ? -units : units, units < 0 ? "fewer" : "more", gap < 0 ? -gap : gap, gap < 0 ? "less time" : "more time", dmg < 0 ? -dmg : dmg, dmg < 0 ? "less" : "more", pts / 100, pts % 100);
        c.name = "DIFFICULTY";
        c.value = diff_value;
        c.adjustable = 1;
        c.options = ff_diff_names;
        c.option_count = FF_DIFFS;
        c.option_current = (int)diff;
        c.note = diff_note;
    } else if (m->ff_row == MENU_FF_ROW_FPS) {
        c.name = "FRAME RATE";
        c.value = rate_value;
        c.adjustable = 1;
        c.options = rates;
        c.option_count = 2;
        c.option_current = rate;
        c.note = rate_notes[rate];
    } else if (m->ff_row == MENU_FF_ROW_PLAYERS) {
        static const char *const players_notes[4] = {
            "1: alone. A death ends the run.",
            "2: you and REEF (Blue), a teammate who follows, shoots and revives you. The default.",
            "3: you, REEF (Blue) and KILN (Red).",
            "4: you, REEF (Blue), KILN (Red) and QUILL (White)."
        };
        const unsigned top = menu_ff_players_max(m);
        c.name = "PLAYERS";
        c.value = players_value;
        c.adjustable = top > 1u;
        c.options = players_options;
        c.option_count = (int)top;
        c.option_current = (int)players - 1;
        c.note = players_notes[players - 1];
        if (OUTPOST_RELEASE) {   /* OUTPOST: only the bots she has recruited and seated are named, and offered */
            uint8_t ids[OPS_SLOTS];
            const unsigned seated = menu_ff_bots_seated(m, ids), bots = players - 1u;
            size_t n = (size_t)snprintf(players_note, sizeof(players_note), "%u: ", players);
            if (!bots) n += (size_t)snprintf(players_note + n, sizeof(players_note) - n, "alone. A death ends the run.");
            else {
                n += (size_t)snprintf(players_note + n, sizeof(players_note) - n, "you and %u bot%s: ", bots, bots == 1u ? "" : "s");
                for (unsigned i = 0; i < bots; i++) {
                    char friend_name[8];
                    const char *who = opr_rows[ids[i] < OPS_ROSTER ? ids[i] : 0].callsign;   /* a friend (id 21..28) has no roster row: its name is built from the save */
                    if (ids[i] >= OPS_ROSTER) { ops_import_name(&m->op.import[ids[i] - OPS_ID_IMPORT0], friend_name); who = friend_name; }
                    n += (size_t)snprintf(players_note + n, sizeof(players_note) - n, "%s%.8s", i == 0 ? "" : i + 1u == bots ? " and " : ", ", who);
                }
                n += (size_t)snprintf(players_note + n, sizeof(players_note) - n, ".");
            }
            if (seated < OPS_SLOTS && n < sizeof(players_note))
                snprintf(players_note + n, sizeof(players_note) - n, ops_recruited(&m->op) + ops_import_count(&m->op) > seated ? " Seat more bots on ROSTER." : " Recruit more bots on ROSTER.");
            c.note = players_note;
        }
    } else if (!OUTPOST_RELEASE && m->ff_row == MENU_FF_ROW_CODEX) {
        c.name = "CODEX";
        c.note = "Who fights beside you: the three bots, their armour colours, names and backstories.";
    } else if (m->ff_row == MENU_FF_ROW_SCORES) {
        c.name = "HIGH SCORES";
        c.note = m->ff_table.count ? "Your best sixteen runs: score, players, wave, difficulty (E N H L), time and favourite weapon." : "No runs yet. Survive a wave to be on the list.";
    } else {
        c.name = "START";
        c.note = ok ? "Clear each wave to end it, rest and take the loot, then the next comes. 10 waves, then endless." : "This disc has no map to host that side.";
    }
    c.badge = (int)menu_icon_of_level(diff) + 1;   /* the run's DIFFICULTY, the player's: Halo CE's icon at the top right of every row's card */
    card_draw(p, &c);
    footer(p, hints_adjust, 2, NULL, 0);
}

#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
/* ---- HOST / JOIN / LEAVE MULTIPLAYER (F-NET-JOIN-UI; her sheet 3, 2026-11-03, option A: Cortana's look, Scholar's words). What they read is m->mp_net
 * (src/net/menu_net.c, once a frame). The dot at the top right of every MULTIPLAYER page while a link dials, is open, closes or was lost: its colour and the 3 bars are the link
 * quality (net_play.h NET_Q_*: GOOD green, OKAY amber, BAD red), the words the state; a dial, a join and a lost link blink the dot (menu_draw_time_key). */
#define NET_DOT_GOOD 0xff6fd08cu   /* sheet 3's two new colours (option A) */
#define NET_DOT_BAD 0xffff6b5eu
#define NET_IND_BASE 56            /* the dot's baseline: beside the header, under the version */
#define NET_BARS_W 13              /* the 3 bars: 3 px wide, 5 px apart */
#define NET_BLINK_MS 500u          /* the dot blinks every half second (menu_draw_time_key redraws on the same beat) */
#define NET_PLATE_H 44             /* a player plate; plates 6 px apart, from NET_PLATE_TOP */
#define NET_PLATE_PITCH 50
#define NET_PLATE_TOP 122
static const mw_hint_t hints_digit[3] = { { MW_BTN_UPDOWN, "DIGIT" }, { MW_BTN_LEFTRIGHT, "MOVE" }, { MW_BTN_B, "BACK" } };
static int net_blinks(const menu_net_view_t *v) { return v->ind.state == NET_IND_CONNECTING || v->ind.state == NET_IND_JOINING || v->ind.state == NET_IND_LOST; }
static void net_dot(const mw_sink_t *s, int cx, int cy, uint32_t col) {
    static const int half[9] = { 2, 3, 4, 4, 4, 4, 4, 3, 2 };
    for (int i = 0; i < 9; i++) s->rect(s->user, cx - half[i], cy - 4 + i, half[i] * 2 + 1, 1, col);
}
static void net_bars(const mw_sink_t *s, int x, int base, int lit, uint32_t on) {
    for (int b = 0; b < 3; b++) { const int h = 4 + b * 3; s->rect(s->user, x + b * 5, base - h, 3, h, b < lit ? on : MW_FAINT); }
}
static int net_bars_lit(int quality) { return quality == NET_Q_GOOD ? 3 : quality == NET_Q_OKAY ? 2 : quality == NET_Q_BAD ? 1 : 0; }
static uint32_t net_q_colour(int quality) { return quality == NET_Q_GOOD ? NET_DOT_GOOD : quality == NET_Q_OKAY ? MW_ACCENT : NET_DOT_BAD; }
static const char *net_link_word(int link) { return link == NET_LINK_MODEM ? "DIAL-UP" : link == NET_LINK_BBA ? "BBA" : ""; }

/* offline: the word when no link is open after a lost one (JOIN says OFFLINE, the others CONNECTION LOST) */
static void net_indicator(const page_t *p, const menu_net_view_t *v, const char *offline) {
    const mw_sink_t *s = p->s;
    const char *word = NULL;
    int quality = NET_Q_NONE, ms = -1;
    switch (v->ind.state) {
    case NET_IND_CONNECTING: word = "CONNECTING"; quality = NET_Q_OKAY; break;
    case NET_IND_JOINING: word = "JOINING"; quality = NET_Q_OKAY; break;
    case NET_IND_LEAVING: word = "LEAVING"; quality = NET_Q_OKAY; break;
    case NET_IND_LOST: word = "CONNECTION LOST"; quality = NET_Q_BAD; break;
    case NET_IND_WAITING: word = "ONLINE"; quality = v->ind.quality; break;
    case NET_IND_ONLINE: word = "ONLINE"; quality = v->ind.quality; ms = v->ind.ping_ms == NET_PING_NONE ? -1 : v->ind.ping_ms; break;
    default: if (v->lost) { word = offline; quality = NET_Q_BAD; } break;
    }
    if (!word) return;
    const int bars = v->ind.state == NET_IND_ONLINE || v->ind.state == NET_IND_WAITING ? net_bars_lit(quality) : 0;   /* CONNECTING / LEAVING / LOST: no bars */
    const uint32_t col = net_q_colour(quality), txt = bars == 0 && quality == NET_Q_BAD ? NET_DOT_BAD : bars == 1 ? MW_WARN : MW_WHITE;   /* lost: red, alone */
    char t[48];
    if (ms >= 0) snprintf(t, sizeof(t), "%s  %s %d ms", word, net_link_word(v->link), ms); else snprintf(t, sizeof(t), "%s", word);
    int r = CARD_R - 8;
    net_bars(s, r - NET_BARS_W, NET_IND_BASE, bars, col);
    r -= NET_BARS_W + 8;
    mw_text_right(s, MW_FONT_SMALL, r + 1, NET_IND_BASE + 1, t, 0xff000000u, 100);   /* over a bright limb: a shadow, as the version */
    mw_text_right(s, MW_FONT_SMALL, r, NET_IND_BASE, t, txt, 100);
    if (!net_blinks(v) || !((p->info->now / NET_BLINK_MS) & 1u)) net_dot(s, r - tw(s, MW_FONT_SMALL, t, 100) - 10, NET_IND_BASE - 5, col);
}

static const char *net_error_text(int e) {
    switch (e) {
    case NET_E_NO_ADAPTER: return "NO NETWORK ADAPTER";
    case NET_E_DHCP: return "NO ADDRESS FROM THE NETWORK";
    case NET_E_NO_DIALTONE: return "NO DIAL TONE";
    case NET_E_NO_CARRIER: return "NO ANSWER ON THE LINE";
    case NET_E_PPP: return "LOGIN FAILED";
    case NET_E_BIND: return "PORT IN USE";
    case NET_E_NOMEM: return "NOT ENOUGH MEMORY";
    case NET_E_NONE: return NULL;
    default: return "CONNECTION LOST";   /* NET_E_LINK_LOST, NET_E_SOCKET */
    }
}
/* STATUS while the link comes up, or after it closed; NULL when it is up (the caller says what the session does) */
static const char *net_link_status(const menu_net_view_t *v) {
    if (v->checking) return v->checking == 3 ? "CANCELLING DATA CHECK" : "CHECKING GAME DATA";
    if (v->data_error) return v->data_error == NET_R_GAMETYPE ? "UNSUPPORTED MAP OR RULES" : "GAME DATA CHECK FAILED";
    if (v->ind.state == NET_IND_CONNECTING) return v->trying == NET_LINK_MODEM ? "DIALLING, ABOUT 30 s" : "CONNECTING";
    if (v->ind.state == NET_IND_LEAVING) return "LEAVING";
    if (v->ind.state != NET_IND_NONE && v->ind.state != NET_IND_LOST) return NULL;
    if (v->lost) return "CONNECTION LOST";
    const char *e = net_error_text(v->error);
    return e ? e : "OFFLINE";
}
static int net_joined(const menu_net_view_t *v) { return v->status == NET_PLAY_JOINED || v->status == NET_PLAY_PEER_QUIET; }
static void net_ip_text(uint32_t ip, char out[16]) {   /* 3 digits an octet, as the JOIN page types it */
    snprintf(out, 16, "%03u.%03u.%03u.%03u", (unsigned)(ip >> 24), (unsigned)(ip >> 16 & 0xFFu), (unsigned)(ip >> 8 & 0xFFu), (unsigned)(ip & 0xFFu));
}
/* a list line that is not a row (STATUS, the HOST address): its value on a second line when it does not fit beside the label; returns the next baseline */
static int net_line(const page_t *p, int base, const char *label, const char *value, int selected, int dim) {
    const list_item_t it = { label, value, two_line_value(p->s, label, NULL, 0, value), dim };
    list_row_at(p, base, &it, selected);
    return base + p->pitch + (it.two_line ? VALUE_LINE : 0);
}

/* a player plate: the colour swatch (the team's in TEAM SLAYER), callsign, YOU, HOST; the other player's ping and bars (no READY: the wire has no ready state, Lead 2026-11-03; the second line's word is Gouache's and Scholar's) */
static void net_plate(const page_t *p, int x, int y, int w, const net_play_slot_t *sl) {
    const mw_sink_t *s = p->s;
    const int h = NET_PLATE_H;
    mw_card(s, x, y, w, h);
    if (!sl->present) { s->text(s->user, MW_FONT_SMALL, x + 16, y + h / 2 + 5, "WAITING", MW_FAINT, 100); return; }
    s->rect(s->user, x, y, 6, h, opp_colour_argb(sl->colour));
    s->text(s->user, MW_FONT_ITEM, x + 16, y + 19, sl->name, MW_WHITE, 90);
    if (sl->is_you) s->text(s->user, MW_FONT_SMALL, x + 16 + tw(s, MW_FONT_ITEM, sl->name, 90) + 8, y + 19, "YOU", MW_MUTE, 100);
    if (sl->is_host) mw_text_right(s, MW_FONT_SMALL, x + w - 8, y + 19, "HOST", MW_ACCENT, 100);
    if (sl->ping_ms != NET_PING_NONE) {
        char t[16];
        snprintf(t, sizeof(t), "%u ms", (unsigned)sl->ping_ms);
        mw_text_right(s, MW_FONT_SMALL, x + w - 26, y + 35, t, MW_MUTE, 100);
        net_bars(s, x + w - 21, y + 35, net_bars_lit(sl->quality), MW_WHITE);
    }
}

/* HOST: STATUS, this console's ADDRESS (the guest types it), START (dim until match play is wired). The plates once the link is up. */
static void page_mp_host(page_t *p, const menu_t *m) {
    const menu_net_view_t *v = &m->mp_net;
    const char *st = net_link_status(v);
    if (!st) st = net_joined(v) ? (v->status == NET_PLAY_PEER_QUIET ? "WAITING FOR THE OTHER PLAYER" : "PLAYER JOINED") : "WAITING FOR A PLAYER";
    char ip[16], addr[32];
    if (v->ip) net_ip_text(v->ip, ip); else snprintf(ip, sizeof(ip), "---");
    snprintf(addr, sizeof(addr), "%s : %05u", ip, v->port ? (unsigned)v->port : (unsigned)NET_PORT_DEFAULT);
    begin(p, "HOST", 0, 0);
    int base = net_line(p, p->list_top, "STATUS", st, 0, 0);
    base = net_line(p, base, "ADDRESS", addr, 0, LIST_DIM);
    net_line(p, base, "START", NULL, 1, LIST_DIM); /* gameplay start is not wired yet */
    net_indicator(p, v, "CONNECTION LOST");
    if (v->players) {   /* the link is up: the plates */
        const mw_sink_t *s = p->s;
        char head[24];
        snprintf(head, sizeof(head), "PLAYERS  %u / %u", (unsigned)v->players, (unsigned)NET_MAX_PLAYERS);
        s->text(s->user, MW_FONT_ITEM, CARD_X, 104, head, MW_HEAD, 100);
        s->rect(s->user, CARD_X, 112, CARD_W, 1, MW_RULE);
        for (unsigned i = 0; i < NET_MAX_PLAYERS; i++) net_plate(p, CARD_X, NET_PLATE_TOP + (int)i * NET_PLATE_PITCH, CARD_W, &v->slots[i]);
        s->text(s->user, MW_FONT_SMALL, CARD_X, NET_PLATE_TOP + NET_MAX_PLAYERS * NET_PLATE_PITCH + 18, "Connected lobby. Match play is not available yet.", MW_MUTE, 100);
    } else {
        card_t c = { 0 };
        c.name = "START";
        c.note = v->ind.state == NET_IND_CONNECTING ? "Opening the connection." : v->ind.state == NET_IND_LEAVING ? "Closing the connection." : "Go back and HOST to try again.";
        if (v->lost) { c.status = "CONNECTION LOST"; c.status_colour = MW_WARN; }
        card_draw(p, &c);
    }
    footer(p, hints_select, 2, NULL, 0);
}

/* the address with the digit being typed in brackets: "192.168.[0]01.020" */
static void net_digits_text(const menu_t *m, int at, int n, int dots, int edit_pos, char *out, size_t cap) {
    size_t k = 0;
    for (int i = 0; i < n && k + 4 < cap; i++) {
        if (dots && i && i % 3 == 0) out[k++] = '.';
        const int ed = edit_pos == at + i;
        if (ed) out[k++] = '[';
        out[k++] = (char)('0' + m->mp_join_digits[at + i] % 10);
        if (ed) out[k++] = ']';
    }
    out[k] = 0;
}

/* JOIN: the host's ADDRESS and PORT (typed digit by digit), JOIN, and STATUS (with the host's setup once joined) */
static void page_mp_join(page_t *p, const menu_t *m) {
    static const char *const types[2] = { "SLAYER", "TEAM SLAYER" };
    const menu_net_view_t *v = &m->mp_net;
    const int edit = m->mp_join_edit ? m->mp_join_pos : -1, row = m->mp_join_row;
    char addr[24], port[12], setup[48] = "";
    net_digits_text(m, 0, MENU_MP_JOIN_ADDR, 1, edit, addr, sizeof(addr));
    net_digits_text(m, MENU_MP_JOIN_ADDR, MENU_MP_JOIN_PORT, 0, edit, port, sizeof(port));
    const char *st = net_link_status(v);
    if (v->ind.state == NET_IND_NONE && !v->lost && !v->error && !v->checking && !v->data_error) st = "";   /* nothing tried yet */
    if (v->lost && v->ind.state == NET_IND_NONE) st = "OFFLINE";
    if (!st) switch (v->status) {
        case NET_PLAY_JOINING: st = "JOINING..."; break;
        case NET_PLAY_JOINED: st = "JOINED, WAITING FOR HOST"; break;
        case NET_PLAY_PEER_QUIET: st = "WAITING FOR THE HOST"; break;
        case NET_PLAY_REFUSED: st = v->reason == NET_R_FULL || v->reason == NET_R_CLOSED ? "GAME FULL" : v->reason == NET_R_MAP ? "DIFFERENT MAP DATA" : "DIFFERENT VERSION"; break;
        case NET_PLAY_NO_ANSWER: st = "NO ANSWER"; break;
        case NET_PLAY_LOST: st = "CONNECTION LOST"; break;
        case NET_PLAY_ENDED: st = "THE HOST LEFT"; break;
        default: st = ""; break;
        }
    if (net_joined(v)) {
        const map_info_t *mi = v->match.map < MAP_MP_COUNT ? map_info((unsigned)(MAP_MP_FIRST + v->match.map)) : NULL;
        snprintf(setup, sizeof(setup), "%s, %s, %u kills", types[v->match.gametype & 1u], mi ? mi->title : "?", (unsigned)v->match.score);
    }
    begin(p, "JOIN", 0, 0);
    list_row(p, MP_JOIN_ADDRESS, "ADDRESS", addr, row == MP_JOIN_ADDRESS);
    list_row(p, MP_JOIN_PORT, "PORT", port, row == MP_JOIN_PORT);
    list_row_ex(p, MP_JOIN_GO, "JOIN", NULL, row == MP_JOIN_GO, net_joined(v) || v->status == NET_PLAY_JOINING ? LIST_DIM : 0);
    const int st_base = p->list_top + MP_JOIN_ROWS * p->pitch;
    const int two = net_line(p, st_base, "STATUS", st, 0, 0) - st_base > p->pitch;   /* the status on its own line: the setup under it */
    if (setup[0]) mw_text_fit(p->s, MW_FONT_SMALL, LIST_X + LIST_W - 6, st_base + (two ? 2 : 1) * VALUE_LINE, setup, MW_MUTE, LIST_W - 12, 100, 80, 1);
    net_indicator(p, v, "OFFLINE");
    card_t c = { 0 };
    switch (row) {
    case MP_JOIN_ADDRESS: c.name = "ADDRESS"; c.value = addr; c.note = "The host console's address."; break;
    case MP_JOIN_PORT: c.name = "PORT"; c.value = port; c.note = "Leave as is unless the host changed it."; break;
    default:
        c.name = "JOIN";
        c.note = !menu_mp_join_ip(m) || !menu_mp_join_port(m) ? "Set the host's address first." :
                 v->status == NET_PLAY_JOINING || v->ind.state == NET_IND_CONNECTING ? "Waiting for the host to answer." :
                 net_joined(v) ? "Connected lobby. Match play is not available yet." :
                 v->lost ? "Connection lost. JOIN to try again." :
                 v->status == NET_PLAY_REFUSED || v->status == NET_PLAY_NO_ANSWER || v->error ? "Try again, or check the address." :
                 "Play in a game another console started.";
        break;
    }
    card_draw(p, &c);
    if (m->mp_join_edit) footer(p, hints_digit, 3, NULL, 0); else footer(p, hints_select, 2, NULL, 0);
}

/* LEAVE MULTIPLAYER: B on the MULTIPLAYER page with a link up (leaving closes it; on dial-up, the phone line) */
static void page_mp_leave(page_t *p, const menu_t *m) {
    const menu_net_view_t *v = &m->mp_net;
    const int leave = m->mp_leave_row == MP_LEAVE_DISCONNECT;
    begin(p, "LEAVE MULTIPLAYER", 0, 0);
    list_row(p, MP_LEAVE_STAY, "STAY CONNECTED", NULL, !leave);
    list_row(p, MP_LEAVE_DISCONNECT, "DISCONNECT", NULL, leave);
    net_indicator(p, v, "CONNECTION LOST");
    card_t c = { 0 };
    c.name = leave ? "DISCONNECT" : "STAY CONNECTED";
    c.note = !leave ? "Back to the multiplayer screen." : net_joined(v) ? "Ends the game for the other player too." : "Closes the connection.";
    card_draw(p, &c);
    footer(p, hints_choose, 3, NULL, 0);
}
/* MULTIPLAYER (F15, MP ELF only; a DEPARTURE: offline, against bots): the match setup; START begins (menu.c PAGE_MP, main.c launch 17 level_multiplayer). */
static void page_mp(page_t *p, const menu_t *m) {
    static const char *const types[2] = { "SLAYER", "TEAM SLAYER" };
    static const char *const type_notes[2] = { "Every player for themselves. The most kills wins.", "Red against Blue. The team with most kills wins." };
    static const char *const teams[2] = { "RED", "BLUE" };
    static const char *const scores[MENU_MP_SCORES] = { "10", "15", "25", "50" };   /* menu.h menu_mp_score */
    static const char *const skills[MENU_MP_SKILLS] = { "EASY", "NORMAL", "HEROIC", "LEGENDARY" };
    static const char *const skill_notes[MENU_MP_SKILLS] = {   /* the reaction times of mp_bot.h mp_bot_skill (react_ticks / 30) */
        "Bots react in 0.8 s and miss often.", "Bots react in 0.5 s.", "Bots react in 0.33 s and aim well.", "Bots react in 0.23 s and rarely miss."
    };
    static const char *const bot_counts[MENU_MP_BOTS_MAX + 1] = { "0", "1", "2", "3", "4", "5", "6", "7" };
    static const char *const map_notes[MAP_MP_COUNT] = {   /* map.c mp_maps order. Scholar checked all 16 (2026-11-03) */
        "A small canyon with a creek between two bases.",
        "A frozen canyon that bends between two bases.",
        "A Covenant plant of ledges, lifts and a waterfall.",
        "A tight loop of corridors and ramps.",
        "A tall indoor well of floors, ramps and ledges.",
        "A high stone yard of ramps, pits and tombstones.",
        "Small cool blue rooms, ramps and teleporters.",
        "A dark ring of walkways around a central core.",
        "Two facing ships joined only by teleporters.",
        "A wide canyon with two bases, long sight lines.",
        "A small square arena round a central pillar.",
        "Small lab rooms joined only by teleporters.",
        "A long narrow hall with a room at each end.",
        "A small Covenant hall around a raised centre.",
        "A snowy tower of walkways and long drops.",
        "A tall white tower of floors joined by lifts."
    };
    const int type = m->mp_type & 1, map = m->mp_map >= 0 && m->mp_map < MAP_MP_COUNT ? m->mp_map : 0;
    const int bots = m->mp_bots >= 0 && m->mp_bots <= MENU_MP_BOTS_MAX ? m->mp_bots : 0, team = m->mp_team & 1;
    const int score = m->mp_score >= 0 && m->mp_score < MENU_MP_SCORES ? m->mp_score : 0, skill = m->mp_skill >= 0 && m->mp_skill < MENU_MP_SKILLS ? m->mp_skill : 1;
    const char *map_names[MAP_MP_COUNT];
    for (int i = 0; i < MAP_MP_COUNT; i++) { const map_info_t *mi = map_info((unsigned)(MAP_MP_FIRST + i)); map_names[i] = mi ? mi->title : "?"; }
    char type_value[20], map_value[24], bots_value[16], team_value[12], score_value[12], skill_value[16], note[128];
    snprintf(type_value, sizeof(type_value), "< %s >", types[type]);
    snprintf(map_value, sizeof(map_value), "< %s >", map_names[map]);
    snprintf(bots_value, sizeof(bots_value), "< %d >", bots);
    snprintf(team_value, sizeof(team_value), "< %s >", teams[team]);
    snprintf(score_value, sizeof(score_value), "< %s >", scores[score]);
    snprintf(skill_value, sizeof(skill_value), "< %s >", skills[skill]);
    begin(p, "MULTIPLAYER", 0, 0);
    p->pitch = 36;   /* 9 rows (HOST, JOIN): 40 runs into the help strip */
    list_row(p, MP_ROW_TYPE, "GAME TYPE", type_value, m->mp_row == MP_ROW_TYPE);
    list_row(p, MP_ROW_MAP, "MAP", map_value, m->mp_row == MP_ROW_MAP);
    list_row(p, MP_ROW_BOTS, "BOTS", bots_value, m->mp_row == MP_ROW_BOTS);
    list_row_ex(p, MP_ROW_TEAM, "TEAM", type ? team_value : NULL, m->mp_row == MP_ROW_TEAM, type ? 0 : LIST_DIM);   /* SLAYER: no teams, faint (the cursor skips it) */
    list_row(p, MP_ROW_SCORE, "SCORE", score_value, m->mp_row == MP_ROW_SCORE);
    list_row(p, MP_ROW_SKILL, "BOT SKILL", skill_value, m->mp_row == MP_ROW_SKILL);
    list_row(p, MP_ROW_START, "START", NULL, m->mp_row == MP_ROW_START);
    list_row(p, MP_ROW_HOST, "HOST", NULL, m->mp_row == MP_ROW_HOST);
    list_row(p, MP_ROW_JOIN, "JOIN", NULL, m->mp_row == MP_ROW_JOIN);
    net_indicator(p, &m->mp_net, "CONNECTION LOST");
    card_t c = { 0 };
    c.adjustable = 1;
    switch (m->mp_row) {
    case MP_ROW_TYPE: c.name = "GAME TYPE"; c.value = type_value; c.options = types; c.option_count = 2; c.option_current = type; c.note = type_notes[type]; break;
    case MP_ROW_MAP: {
        const map_mp_t *mm = map_mp((unsigned)(MAP_MP_FIRST + map));
        const int swapped = mm && strcmp(mm->folder, mm->info.id) != 0;   /* a Halo 2 arena on a CE map's folder (map.c): its weapons are the CE stand-ins */
        snprintf(note, sizeof(note), "%s%s", map_notes[map], swapped ? " Some weapons swapped for their closest match." : "");   /* WHAT, not WHERE: no disc number (Cortana 2026-11-03) */
        c.name = "MAP"; c.value = map_value; c.options = map_names; c.option_count = MAP_MP_COUNT; c.option_current = map; c.note = note;
        break;
    }
    case MP_ROW_BOTS:
        if (!bots) snprintf(note, sizeof(note), "No bots: you alone on the map.");
        else snprintf(note, sizeof(note), type ? "%d players in all, split across both teams." : "%d players in all.", bots + 1);   /* one line on the card (no orphan word) */
        c.name = "BOTS"; c.value = bots_value; c.options = bot_counts; c.option_count = MENU_MP_BOTS_MAX + 1; c.option_current = bots; c.note = note;
        break;
    case MP_ROW_TEAM: c.name = "TEAM"; c.value = team_value; c.options = teams; c.option_count = 2; c.option_current = team; c.note = "Your side in Team Slayer."; break;
    case MP_ROW_SCORE:
        snprintf(note, sizeof(note), "Kills to win. Standard is %s.", scores[menu_mp_score_default(type)]);
        c.name = "SCORE"; c.value = score_value; c.options = scores; c.option_count = MENU_MP_SCORES; c.option_current = score; c.note = note;
        break;
    case MP_ROW_SKILL: c.name = "BOT SKILL"; c.value = skill_value; c.options = skills; c.option_count = MENU_MP_SKILLS; c.option_current = skill; c.note = skill_notes[skill]; break;
    case MP_ROW_HOST: c.name = "HOST"; c.adjustable = 0; c.note = "Let another console join this game."; break;
    case MP_ROW_JOIN: c.name = "JOIN"; c.adjustable = 0; c.note = "Play in a game another console started."; break;
    default: c.name = "START"; c.adjustable = 0; c.note = "Play against bots on this console."; break;
    }
    card_draw(p, &c);
    if (m->mp_row >= MP_ROW_START) footer(p, hints_select, 2, NULL, 0); else footer(p, hints_adjust, 2, NULL, 0);
}
#endif

/* The OUTPOST hub (docs/archive/outpost/OUTPOST.md O1, a Halo: DCE DEPARTURE): one row per screen. The values read the save (HALOPOST, outpost_save.h). */
static void page_outpost(page_t *p, const menu_t *m) {
    static const char *const names[OP_ROWS] = { "STORY", "ROSTER", "BASE", "FIREFIGHT", "CODEX", "PROFILE", "FIELD OPS (VMU)" };
    static const char *const notes[OP_ROWS] = {
        "Continue the story or review its contracts. Each contract sets the location, enemy and objective.",
        "Your squad and who is unlocked. A first clear brings a new one.",
        "Spend SUPPLY on the armoury, barracks, motor pool, med bay, comms, range. Opens at contract 5.",
        "Custom run: arena, enemies and difficulty. Ten waves, then endless. Story not affected.",
        "PEOPLE: squad cards and conversations. ARCHIVE: unlocked documents to read again.",
        "Your Spartan: tag, armour colour, background and likes. Your squad uses them when it talks.",
        "Your Spartan's training on a VMU card: skill levels and the SUPPLY it earned."
    };
    const int row = m->op_row >= 0 && m->op_row < OP_ROWS ? m->op_row : 0;
    char roster_count[16], base_value[24], archive_value[16], story_value[16];
    snprintf(story_value, sizeof(story_value), "%u OF %u", opc_cleared_count(m->op.chain), (unsigned)OPC_CONTRACTS);
    if (od_new(&m->op)) snprintf(archive_value, sizeof(archive_value), "%u NEW", od_new(&m->op)); else archive_value[0] = 0;
    if (ops_base_open(&m->op)) snprintf(base_value, sizeof(base_value), "%lu SUPPLY", (unsigned long)m->op.supply);
    else snprintf(base_value, sizeof(base_value), "CLOSED");
    snprintf(roster_count, sizeof(roster_count), "%u OF %u", ops_recruited(&m->op), (unsigned)OPR_RECRUITABLE);
    begin(p, "OUTPOST", 0, 0);
    for (int i = 0; i < OP_ROWS; i++) list_row(p, i, names[i], i == OP_ROW_ROSTER ? roster_count : i == OP_ROW_BASE ? base_value : i == OP_ROW_PROFILE ? m->op.tag : i == OP_ROW_CODEX ? archive_value : i == OP_ROW_STORY ? story_value : NULL, i == row);
    card_t c = { 0 };
    c.name = names[row];
    c.note = row == OP_ROW_CODEX && archive_value[0] ? "Read a report to the end: NEW clears and SUPPLY comes in." : notes[row];
    card_draw(p, &c);
    footer(p, hints_select, 2, NULL, 0);
}

/* STORY (OUTPOST, a Halo: DCE DEPARTURE; docs/archive/outpost/OUTPOST_CHAIN_API.md): CONTINUE and CONTRACTS, the 27-contract list and the briefing. A contract's place, enemy, objective and stars are fixed by the story;
 * only DIFFICULTY is the player's. Player text: metres, no counts of triangles. */
/* a contract's fixed rating (1..4 stars) as the card's difficulty badge: Halo CE's EASY .. LEGENDARY icon (menu_icons.h), never the player's DIFFICULTY */
static int contract_badge(unsigned stars) { return (int)menu_icon_of_stars(stars) + 1; }
/* the best score of a cleared contract and the difficulty word it was made at (the step is stars + offset, firefight_difficulty.h) */
static void best_text(const menu_t *m, unsigned n, char *out, size_t cap) {
    const int step = m->op.chain_step[n - 1u] - (int)opc_stars(n) + 1;
    if (!m->op.chain_best[n - 1u]) { out[0] = 0; return; }
    snprintf(out, cap, "Best %lu on %s.", (unsigned long)m->op.chain_best[n - 1u], step >= 0 && step < FF_DIFFS ? ff_diff_names[step] : ff_diff_names[FF_DIFF_NORMAL]);
}
/* the briefing as a card note: the story's two lines, the enemy, the objective */
static void brief_text(const menu_t *m, unsigned n, char *out, size_t cap) {
    const opc_contract_t *c = opc_get(n);
    const char *lines[3] = { 0, 0, 0 };
    const int k = m->story ? ost_brief(m->story, n, lines) : 0;
    size_t at = 0;
    out[0] = 0;
    for (int i = 0; i < k && i < 2; i++) { at += (size_t)snprintf(out + at, cap - at, "%s ", lines[i] ? lines[i] : ""); if (at >= cap) at = cap - 1u; }   /* snprintf returns the length it wanted: never past the buffer */
    snprintf(out + at, cap - at, "Enemy: %s. Hold %s for 10 waves%s.", c ? opc_side_names[c->side] : "?", c ? c->place : "?", c && (c->flags & OPC_F_MAYHEM) ? "; the last wave is MAYHEM" : "");
}
/* the card's last line for a contract that cannot start as it is (NULL: nothing to say): locked, or open but on the other disc (START then asks for that disc) */
static const char *contract_refusal(const menu_t *m, unsigned n, char *buf, size_t cap) {
    const opc_contract_t *c = opc_get(n);
    if (!c) return NULL;
    if (!opc_open(m->op.chain, n)) { snprintf(buf, cap, "LOCKED: CLEAR CONTRACT %u FIRST", n - 1u); return buf; }
    if (!(m->con_present >> (n - 1u) & 1u)) {
        if (m->single_image) snprintf(buf, cap, "NOT ON THIS IMAGE");   /* a complete image has every map: a missing file, no disc to ask for */
        else snprintf(buf, cap, "ON DISC %u: START ASKS FOR IT", (unsigned)c->disc);
        return buf;
    }
    return NULL;
}
static void page_op_story(page_t *p, const menu_t *m, int contracts) {
    const unsigned next = opc_next(m->op.chain);
    char refusal[64], best[48], brief[240], count[16], nextv[16];
    snprintf(count, sizeof(count), "%u OF %u", opc_cleared_count(m->op.chain), (unsigned)OPC_CONTRACTS);
    if (next) snprintf(nextv, sizeof(nextv), "%u", next); else snprintf(nextv, sizeof(nextv), "ALL CLEARED");
    card_t c = { 0 };
    if (!contracts) {
        begin(p, "STORY", 0, 0);
        list_row(p, 0, "CONTINUE", nextv, m->story_menu_row == 0);
        list_row(p, 1, "CONTRACTS", count, m->story_menu_row != 0);
        if (m->story_menu_row != 0) {
            c.name = "CONTRACTS";
            c.note = "All 27 contracts in order; each opens when the one before is cleared. Only the difficulty is yours.";
        } else if (!next) {
            c.name = "ALL CONTRACTS CLEARED";
            c.note = "Every contract is cleared. CONTRACTS lists them; any of them can be played again for a better score.";
        } else {
            const opc_contract_t *k = opc_get(next);
            brief_text(m, next, brief, sizeof(brief));
            c.name = k->place; c.value = k->level;
            c.note = brief;
            c.status = contract_refusal(m, next, refusal, sizeof(refusal));
            if (c.status) c.status_colour = MW_WARN;
            c.badge = contract_badge(k->stars);
        }
        card_draw(p, &c);
        static const mw_hint_t hints[2] = { { MW_BTN_A, "OPEN" }, { MW_BTN_B, "BACK" } };
        footer(p, hints, 2, NULL, 0);
        return;
    }
    const int row = m->con_row >= 0 && m->con_row < OPC_CONTRACTS ? m->con_row : 0;
    const unsigned n = (unsigned)row + 1u;
    list_item_t items[OPC_CONTRACTS];
    char labels[OPC_CONTRACTS][48], values[OPC_CONTRACTS][16];
    for (unsigned i = 1; i <= OPC_CONTRACTS; i++) {
        const int open = opc_open(m->op.chain, i);
        snprintf(labels[i - 1u], sizeof(labels[0]), "%u %s", i, opc_contracts[i - 1u].place);
        if (opc_done(m->op.chain, i)) snprintf(values[i - 1u], sizeof(values[0]), "CLEARED");
        else if (!open) snprintf(values[i - 1u], sizeof(values[0]), "LOCKED");
        else if (!(m->con_present >> (i - 1u) & 1u)) {
            if (m->single_image) snprintf(values[i - 1u], sizeof(values[0]), "MISSING");   /* single image: no disc number */
            else snprintf(values[i - 1u], sizeof(values[0]), "DISC %u", (unsigned)opc_contracts[i - 1u].disc);
        }
        else snprintf(values[i - 1u], sizeof(values[0]), "OPEN");   /* her word is AVAILABLE; it does not fit the row beside the longer place names (tried, rendered) */
        items[i - 1u] = (list_item_t){ labels[i - 1u], values[i - 1u], 0, !open && !opc_done(m->op.chain, i) };
    }
    begin(p, "CONTRACTS", 0, 0);
    list_rows(p, items, OPC_CONTRACTS, row);
    const opc_contract_t *k = opc_get(n);
    brief_text(m, n, brief, sizeof(brief));
    best_text(m, n, best, sizeof(best));
    c.name = k->place; c.value = k->level;
    c.note = brief;
    if (best[0]) { c.extra_title = "BEST"; c.extra = best; }
    c.status = contract_refusal(m, n, refusal, sizeof(refusal));
    if (c.status) c.status_colour = MW_WARN;
    c.badge = contract_badge(k->stars);
    card_draw(p, &c);
    static const mw_hint_t hints[2] = { { MW_BTN_A, "BRIEFING" }, { MW_BTN_B, "BACK" } };
    footer(p, hints, 2, NULL, 0);
}

/* the briefing: DIFFICULTY (the only choice) and START */
static void page_op_briefing(page_t *p, const menu_t *m) {
    const unsigned n = (unsigned)(m->brief_n >= 1 && m->brief_n <= OPC_CONTRACTS ? m->brief_n : 1);
    const opc_contract_t *k = opc_get(n);
    const unsigned level = ops_mission_difficulty(&m->op), step = ff_step_of(k->stars, level);
    char title[24], brief[240], note[260], best[48], refusal[64];
    snprintf(title, sizeof(title), "CONTRACT %u", n);
    begin(p, title, 0, 0);
    list_row(p, 0, "DIFFICULTY", ff_diff_names[level], m->brief_row == BRIEF_ROW_DIFFICULTY);
    list_row(p, 1, "START", NULL, m->brief_row != BRIEF_ROW_DIFFICULTY);
    brief_text(m, n, brief, sizeof(brief));
    best_text(m, n, best, sizeof(best));
    card_t c = { 0 };
    static const char *const words[FF_DIFFS] = { "EASY", "NORMAL", "HEROIC", "LEGENDARY" };
    if (m->brief_row == BRIEF_ROW_DIFFICULTY) {
        snprintf(note, sizeof(note), "Harder waves pay more: score x%.2f at this setting. Place, enemy and objective never change.", (double)ffd_steps[step].score);
        c.name = "DIFFICULTY"; c.value = ff_diff_names[level]; c.adjustable = 1;
        c.options = words; c.option_count = FF_DIFFS; c.option_current = (int)level;
        c.note = note;
    } else {
        c.name = k->place; c.value = k->level;
        c.note = brief;
        c.status = contract_refusal(m, n, refusal, sizeof(refusal));
        if (c.status) c.status_colour = MW_WARN;
        else if (best[0]) c.status = best;
    }
    if (m->brief_row == BRIEF_ROW_DIFFICULTY) { c.extra_title = "BRIEFING"; c.extra = brief; }
    c.badge = contract_badge(k->stars);
    card_draw(p, &c);
    static const mw_hint_t hints[3] = { { MW_BTN_LEFTRIGHT, "DIFFICULTY" }, { MW_BTN_A, "START" }, { MW_BTN_B, "BACK" } };
    footer(p, hints, 3, NULL, 0);
}

/* PROFILE (OUTPOST O4, a Halo: DCE DEPARTURE): the tag, colour, gender, interests and five background picks that the squad's talk uses; the tag shows instead of CHIEF in the chat and the report. */
static void page_op_profile(page_t *p, const menu_t *m) {
    const ops_t *o = &m->op;
    const int row = m->profile_row >= 0 && m->profile_row < PROFILE_ROWS && menu_profile_row_shown(m, m->profile_row) ? m->profile_row : PROFILE_TAG;   /* FRIEND ID does not exist until the profile is made */
    const int made = (o->flags & OPS_F_CREATED) != 0, ok = opp_callsign_ok(o);
    char tag[12], hue[12], picks[16];
    { int n = 0; for (int i = 0; i < OPS_TAG_LEN; i++) { const int at = m->profile_edit && i == m->profile_pos; if (at) tag[n++] = '['; tag[n++] = o->tag[i] ? o->tag[i] : ' '; if (at) tag[n++] = ']'; } tag[n] = 0; }   /* the letter being edited in brackets; a 0 (the callsign ends there) shows as a space */
    snprintf(hue, sizeof(hue), "%u", (unsigned)o->colour);
    snprintf(picks, sizeof(picks), "%u OF %u", ops_interest_count(o), (unsigned)OPS_INTEREST_PICKS);
    /* made (OPS_F_CREATED): only the TAG and DONE can change, the rest is shown dimmed; DONE is off, and says why, while the callsign is not allowed */
    char id[8];
    snprintf(id, sizeof(id), "%04X", (unsigned)o->char_id);
    list_item_t items[PROFILE_ROWS];
    memset(items, 0, sizeof(items));
    char friend_code[OPSH_TEXT_LEN];
    const int friend_ok = made && opsh_encode_ops(o, friend_code) == OPSH_OK;   /* the code is made from the profile every time it is shown; a refused callsign has none */
    if (!friend_ok) strcpy(friend_code, "-");
    items[PROFILE_TAG] = (list_item_t){ "TAG", tag, 0, 0 };
    items[PROFILE_FRIEND] = (list_item_t){ "FRIEND ID", friend_code, 1, 0 };   /* two lines: the code under its label; only drawn once made */
    items[PROFILE_COLOUR] = (list_item_t){ "COLOUR", hue, 0, made };
    items[PROFILE_GENDER] = (list_item_t){ "GENDER", o->gender == OPS_GENDER_FEMALE ? "FEMALE" : "MALE", 0, made };
    items[PROFILE_INTERESTS] = (list_item_t){ "INTERESTS", picks, 0, made };
    for (int f = 0; f < OPS_BACKSTORY; f++) items[PROFILE_FIELD0 + f] = (list_item_t){ opp_field_names[f], opp_choices[f][o->backstory[f] % OPS_BACKSTORY_CHOICES], 1, made };
    items[PROFILE_ROMANCE] = (list_item_t){ "ROMANCE FLAVOUR", (o->flags & OPS_F_ROMANCE) ? "ON" : "OFF", 0, made };
    items[PROFILE_RANDOM] = (list_item_t){ "RANDOMISE", NULL, 0, made };
    items[PROFILE_ID] = (list_item_t){ "CHARACTER ID", made ? id : "-", 0, !made };
    items[PROFILE_DONE] = (list_item_t){ "DONE", ok ? NULL : "Callsign not allowed", !ok, !ok };   /* the message sits under DONE until the callsign is fixed */
    begin(p, "PROFILE", 0, 0);
    {   /* the rows that exist: FRIEND ID only once the profile is made */
        list_item_t shown[PROFILE_ROWS];
        int n = 0, at = 0;
        for (int i = 0; i < PROFILE_ROWS; i++) if (menu_profile_row_shown(m, i)) { if (i == row) at = n; shown[n++] = items[i]; }
        list_rows(p, shown, n, at);
    }
    static const char *const genders[2] = { "MALE", "FEMALE" };
    static const char *const onoff[2] = { "OFF", "ON" };
    char friend_note[360];
    card_t c = { 0 };
    if (row == PROFILE_TAG) {
        c.name = "TAG"; c.value = tag;
        c.note = m->profile_edit ? "UP / DOWN change the letter, LEFT / RIGHT move on, A or B when done. A blank makes it shorter." : "One to four characters: A-Z, 0-9, a hyphen in place 2 or 3. Your squad calls you by it.";
    } else if (row == PROFILE_FRIEND) {
        c.name = "FRIEND ID"; c.value = friend_code;
        if (friend_ok) snprintf(friend_note, sizeof(friend_note), "Your code. A friend types it in ROSTER, IMPORT. Your progress is never shared.");
        else snprintf(friend_note, sizeof(friend_note), "No code while the callsign is not allowed.");
        c.note = friend_note;
    } else if (row == PROFILE_COLOUR) {
        c.name = "COLOUR"; c.value = hue; c.adjustable = 1; c.slider_max = 255; c.slider_value = o->colour;
        c.note = "Your armour's colour, around the whole circle. The squad keeps their own colours; the swatch above shows yours.";
    } else if (row == PROFILE_GENDER) {
        c.name = "GENDER"; c.value = items[PROFILE_GENDER].value; c.adjustable = 1; c.options = genders; c.option_count = 2; c.option_current = o->gender == OPS_GENDER_FEMALE;
        c.note = "Your voice and how the squad talks to you. Your armour is the same for both.";
    } else if (row == PROFILE_INTERESTS) {
        c.name = "INTERESTS"; c.value = picks;
        c.note = "Pick up to three likes. Squad mates who share one warm to you sooner. A opens the list.";
    } else if (row >= PROFILE_FIELD0 && row < PROFILE_FIELD0 + OPS_BACKSTORY) {
        const int f = row - PROFILE_FIELD0;
        c.name = opp_field_names[f]; c.value = items[row].value; c.adjustable = 1; c.options = opp_choices[f]; c.option_count = OPS_BACKSTORY_CHOICES; c.option_current = o->backstory[f] % OPS_BACKSTORY_CHOICES;
        c.note = opp_field_notes[f];
    } else if (row == PROFILE_ROMANCE) {
        c.name = "ROMANCE FLAVOUR"; c.value = items[PROFILE_ROMANCE].value; c.adjustable = 1; c.options = onoff; c.option_count = 2; c.option_current = (o->flags & OPS_F_ROMANCE) ? 1 : 0;
        c.note = "ON: squad mates may tease you in talk once close. Words only. OFF: none.";
    } else if (row == PROFILE_RANDOM) {
        c.name = "RANDOMISE"; c.note = made ? "Set when the profile was made." : "A draws every choice on this page again, the callsign too (a clean one). New profiles only.";
    } else if (row == PROFILE_ID) {
        c.name = "CHARACTER ID"; c.value = made ? id : "-";
        c.note = "Your number. It stays with this character when the callsign changes.";
    } else {
        c.name = "DONE";
        c.note = ok ? "Back to the outpost. B does the same." : "Callsign not allowed: DONE comes back when the callsign is a clean one.";
    }
    if (made && row != PROFILE_TAG && row != PROFILE_DONE && row != PROFILE_ID && row != PROFILE_FRIEND) { c.adjustable = 0; c.note = "Set when the profile was made; only your callsign changes now."; }
    card_draw(p, &c);
    if (row == PROFILE_COLOUR) p->s->rect(p->s->user, CARD_R - 44, p->card_top + 8, 44, 22, opp_colour_argb(o->colour));   /* the swatch, by the tag line */
    footer(p, m->profile_edit ? hints_adjust : hints_select, 2, NULL, 0);
}

/* Flatten the BIO's body lines into a card note. The first line is its name,
 * already shown by the card. Return stored length for appending page-specific help. */
static unsigned import_bio_note(const char *name, unsigned tier, uint16_t interests, char *note, unsigned cap) {
    char lines[OPSH_BIO_LINES][OPSH_LINE_MAX + 1];
    const unsigned count = opsh_bio(name, tier, interests, lines);
    unsigned used = 0;
    note[0] = 0;
    for (unsigned i = 1; i < count; i++) {
        if (i > 1) used = opsh_append(note, used, cap, " ");
        used = opsh_append(note, used, cap, lines[i]);
    }
    return used;
}

/* ROSTER (OUTPOST O2, a Halo: DCE DEPARTURE; docs/archive/outpost/OUTPOST.md 3.1): the 21 people. A locked one is a silhouette with the clear that brings it; an unlocked one is recruited with A (free, BARRACKS caps how
 * many are kept); a recruited one walks through team seats 1, 2, 3 and out with A. The card: rank and role, skill, weapon, driving, how close you are. The seats are what flies with you (outpost_team.h). */
static void page_op_roster(page_t *p, const menu_t *m) {
    const ops_t *o = &m->op;
    const int rows = (int)menu_op_roster_rows(m), row = m->rost_row >= 0 && m->rost_row < rows ? m->rost_row : 0;
    const int imp = menu_op_roster_import(m, row), import_row = row == rows - 1;   /* an imported friend / the IMPORT row (Halo: DCE DEPARTURE, outpost_share.h) */
    list_item_t items[OPS_ROSTER + OPS_IMPORTS + 1];
    char seats[OPS_ROSTER][16], names[OPS_IMPORTS][8], import_seats[OPS_IMPORTS][16];
    memset(items, 0, sizeof(items));
    for (int i = 0; i < OPS_ROSTER; i++) {
        const int st = o->bot[i].state, seat = ops_slot_of(o, (unsigned)i);
        seats[i][0] = 0;
        if (st == OPS_BOT_RECRUITED) { if (seat >= 0) snprintf(seats[i], sizeof(seats[i]), "SEAT %d", seat % 3 + 1); else snprintf(seats[i], sizeof(seats[i]), "IN RESERVE"); }
        else if (st == OPS_BOT_UNLOCKED) snprintf(seats[i], sizeof(seats[i]), "NEW");
        items[i] = (list_item_t){ st == OPS_BOT_LOCKED ? "? ? ?" : opr_rows[i].callsign, seats[i], 0, st == OPS_BOT_LOCKED };
    }
    for (int r = OPS_ROSTER; r < rows - 1; r++) {   /* one row per imported friend, in slot order, with the icon */
        const int slot = menu_op_roster_import(m, r);
        const int seat = ops_slot_of(o, (unsigned)OPS_ID_IMPORT0 + (unsigned)slot);
        ops_import_name(&o->import[slot], names[r - OPS_ROSTER]);
        if (seat >= 0) snprintf(import_seats[r - OPS_ROSTER], sizeof(import_seats[0]), "SEAT %d", seat % 3 + 1); else snprintf(import_seats[r - OPS_ROSTER], sizeof(import_seats[0]), "IN RESERVE");
        items[r] = (list_item_t){ names[r - OPS_ROSTER], import_seats[r - OPS_ROSTER], 0, LIST_ICON };
    }
    items[rows - 1] = (list_item_t){ "IMPORT", NULL, 0, 0 };
    begin(p, "ROSTER", 0, 0);
    list_rows(p, items, rows, row);
    const opr_row_t *r = &opr_rows[row < OPS_ROSTER ? row : 0];
    const int st = row < OPS_ROSTER ? o->bot[row].state : OPS_BOT_RECRUITED;
    char name[24], value[40], note[400];
    ocx_card_t card;
    const int have = row < OPS_ROSTER && ocx_card(row, &card);
    note[0] = 0;
    if (imp >= 0) {   /* an imported friend: built name, the BIO from the code, trust; A seats them like any recruit, L sends them home */
        const ops_import_t *im = &o->import[imp];
        const int seat = ops_slot_of(o, (unsigned)OPS_ID_IMPORT0 + (unsigned)imp);
        ops_import_name(im, name);
        const unsigned at = import_bio_note(name, im->tier, im->interests, note, sizeof(note));
        snprintf(note + at, sizeof(note) - at, " Trust: %s. A seats them in the team. L sends them home.", oaf_tier_name[ops_affinity_tier_of(im->affinity)]);
        if (seat >= 0) snprintf(value, sizeof(value), "SEAT %d", seat % 3 + 1); else snprintf(value, sizeof(value), "IN RESERVE");
    } else if (import_row) {
        snprintf(name, sizeof(name), "IMPORT");
        snprintf(value, sizeof(value), "%u OF %u HELD", ops_import_count(o), (unsigned)OPS_IMPORTS);
        snprintf(note, sizeof(note), "Enter a friend's FRIEND ID (on their PROFILE page) to add them as a recruit. Up to %u friends.", (unsigned)OPS_IMPORTS);
    } else if (st == OPS_BOT_LOCKED) {
        snprintf(name, sizeof(name), "LOCKED");
        value[0] = 0;
        if (r->flags & OPR_F_REWARD) snprintf(note, sizeof(note), "%s", OCX_SIM_LOCKED_HINT);
        else if (opc_unlocking((unsigned)row)) snprintf(note, sizeof(note), "Clear contract %u, %s, to bring this person to the outpost.", opc_unlocking((unsigned)row), opc_contracts[opc_unlocking((unsigned)row) - 1u].place);
    } else {
        snprintf(name, sizeof(name), "%s", r->callsign);
        snprintf(value, sizeof(value), "%s", st == OPS_BOT_UNLOCKED ? "A: RECRUIT" : seats[row][0] ? seats[row] : "");
        snprintf(note, sizeof(note), "%s %s. %s. %s. Trust: %s.", have && card.rank_role ? card.rank_role : "", opr_skill_names[r->skill % OPR_SKILLS], opr_weapon_names[r->pref_weapon % 8], opr_drive_names[r->drive_pref % 3],
                 oaf_tier_name[ops_affinity_tier(o, (unsigned)row)]);
    }
    card_t c = { 0 };
    c.name = name; c.value = value; c.note = note;
    card_draw(p, &c);
    if (imp >= 0) opi_draw(p->s, CARD_R - opi_size(1), p->card_top + 8, 1, 1.0f);   /* the icon at the card's corner, as the list row has it */
    if (row < OPS_ROSTER && st != OPS_BOT_LOCKED && (r->flags & OPR_F_FIXED_COLOUR)) p->s->rect(p->s->user, CARD_R - 44, p->card_top + 8, 44, 22, r->argb);   /* the armour colour of a companion */
    static const mw_hint_t hints[2] = { { MW_BTN_A, "RECRUIT / SEAT" }, { MW_BTN_B, "BACK" } };
    static const mw_hint_t hints_import[2] = { { MW_BTN_A, "IMPORT" }, { MW_BTN_B, "BACK" } };
    static const mw_hint_t hints_friend[3] = { { MW_BTN_A, "SEAT" }, { MW_BTN_L, "SEND HOME" }, { MW_BTN_B, "BACK" } };
    footer(p, imp >= 0 ? hints_friend : import_row ? hints_import : hints, imp >= 0 ? 3 : 2, NULL, 0);
}

/* IMPORT (OUTPOST Friend ID, a Halo: DCE DEPARTURE; docs/archive/outpost/OUTPOST_SHARE_CODE.md): the code line, the grid of the 64 case-sensitive symbols, one refusal line; the card of the decoded friend; the questions of a full squad. */
static const char *import_error_text(const menu_t *m, char *buf, size_t cap) {
    switch (m->imp_err) {
        case OPSH_E_INCOMPLETE: return "CODE NOT COMPLETE";
        case OPSH_E_CHECK: return "CHECK FAILED: LOOK AGAIN AT THE CODE";
        case OPSH_E_DUPLICATE: {
            char name[8];
            ops_import_name(&m->op.import[m->imp_slot >= 0 && m->imp_slot < OPS_IMPORTS ? m->imp_slot : 0], name);
            snprintf(buf, cap, "ALREADY IN YOUR SQUAD: %s", name);
            return buf;
        }
        case 0: return NULL;
        default: return "CODE NOT RECOGNISED";   /* OPSH_E_BAD and OPSH_E_BANNED read the same: the page is not an oracle for the list of refused names */
    }
}

static void page_op_import(page_t *p, const menu_t *m) {
    const mw_sink_t *s = p->s;
    char code[OPSH_TEXT_LEN], name[24], newname[8], value[40], note[400], err[48];
    begin(p, "IMPORT", 0, 0);
    /* Missing symbols stay visible without altering case or adding separators. */
    for (int i = 0; i < OPSH_SYMBOLS; i++) code[i] = i < m->imp_n ? m->imp_code[i] : '_';
    code[OPSH_SYMBOLS] = 0;
    card_t c = { 0 };
    c.name = name; c.value = value; c.note = note;
    name[0] = value[0] = note[0] = 0;
    int icon = 0;
    if (m->imp_stage == IMP_GRID) {
        const int x0 = LIST_X, cell_w = LIST_W / IMP_COLS, cell_h = 22, y0 = 180;
        mw_text_fit(s, MW_FONT_ITEM, LIST_X + 4, p->list_top + 2, code, MW_WHITE, LIST_W - 8, MD_ROW_SCALE, 72, 0);
        for (int k = 0; k < IMP_CELLS; k++) {
            const int x = x0 + (k % IMP_COLS) * cell_w, y = y0 + (k / IMP_COLS) * cell_h, on = k == m->imp_cell;
            char one[2] = { opsh_alphabet[k], 0 };
            if (on) mw_selected_bar(s, x, y, cell_w - 2, cell_h - 2, p->pulse);
            else s->rect(s->user, x, y, cell_w - 2, cell_h - 2, 0x66324858u);
            s->text(s->user, MW_FONT_ITEM, x + (cell_w - 2 - tw(s, MW_FONT_ITEM, one, 100)) / 2, mw_text_centre_y(MW_FONT_ITEM, 100, y, cell_h - 2), one, on ? MW_WHITE : MW_ITEM, 100);
        }
        const char *text = import_error_text(m, err, sizeof(err));
        if (text) mw_wrap(s, MW_FONT_SMALL, LIST_X + 4, y0 + IMP_ROWS * cell_h + 22, text, 0xffffa060u, LIST_W - 8, 16, 2, 100);   /* one refusal under the grid, gone at the next key */
        snprintf(name, sizeof(name), "FRIEND ID");
        snprintf(value, sizeof(value), "%d OF %d", m->imp_n, OPSH_SYMBOLS);
        snprintf(note, sizeof(note), "8 symbols, case sensitive (A-Z, a-z, 0-9, + /). D-pad picks, A types, B deletes, R clears.");
    } else if (m->imp_stage == IMP_CONFIRM) {
        const ops_share_t *d = &m->imp_decoded;
        mw_text_fit(s, MW_FONT_ITEM, LIST_X + 4, p->list_top + 2, code, MW_WHITE, LIST_W - 8, MD_ROW_SCALE, 72, 0);
        menu_imp_new_name(m, newname);
        snprintf(name, sizeof(name), "%s", newname);
        snprintf(value, sizeof(value), "%s %s", d->gender ? "FEMALE" : "MALE", opsh_role_name(opsh_role(d->interests)));
        const unsigned at = import_bio_note(newname, d->tier, d->interests, note, sizeof(note));
        snprintf(note + at, sizeof(note) - at, " Starts as a stranger. A keeps this friend, B goes back to the code.");
        icon = 1;
    } else {   /* the full squad: the 8 held; UP / DOWN pick one, then the last question */
        list_item_t items[OPS_IMPORTS];
        char names[OPS_IMPORTS][8];
        int n = 0, at = 0;
        memset(items, 0, sizeof(items));
        for (int i = 0; i < OPS_IMPORTS; i++) {
            if (!(m->op.import[i].flags & 1u)) continue;
            ops_import_name(&m->op.import[i], names[n]);
            if (m->imp_stage == IMP_SENDHOME ? i == m->imp_slot : n == m->imp_row) at = n;
            items[n] = (list_item_t){ names[n], opsh_role_name(opsh_role(m->op.import[i].interests)), 0, LIST_ICON };
            n++;
        }
        list_rows(p, items, n, at);
        if (m->imp_stage == IMP_FULL) {
            snprintf(name, sizeof(name), "SQUAD FULL");
            snprintf(value, sizeof(value), "%d OF %d HELD", n, OPS_IMPORTS);
            snprintf(note, sizeof(note), "You keep %d friends already. Pick the one to send home to make room for %.4s. Nothing changes until you say so.", n, m->imp_decoded.tag);
        } else {
            const int slot = m->imp_slot >= 0 && m->imp_slot < OPS_IMPORTS ? m->imp_slot : 0;
            ops_import_name(&m->op.import[slot], name);
            snprintf(value, sizeof(value), "SEND HOME?");
            if (m->imp_pending) {
                menu_imp_new_name(m, newname);
                snprintf(note, sizeof(note), "SEND %s HOME FOR %s? A sends them home; B goes back.", name, newname);
            } else snprintf(note, sizeof(note), "SEND %s HOME? A sends them home and their trust with you is lost. B cancels.", name);
        }
    }
    card_draw(p, &c);
    if (icon) opi_draw(s, CARD_R - opi_size(1), p->card_top + 8, 1, 1.0f);
    static const mw_hint_t hints_grid[3] = { { MW_BTN_A, "TYPE" }, { MW_BTN_B, "DELETE" }, { MW_BTN_R, "CLEAR" } };
    static const mw_hint_t hints_ok[2] = { { MW_BTN_A, "KEEP" }, { MW_BTN_B, "BACK" } };
    static const mw_hint_t hints_pick[3] = { { MW_BTN_UPDOWN, "CHOOSE" }, { MW_BTN_A, "SELECT" }, { MW_BTN_B, "BACK" } };
    static const mw_hint_t hints_yes[2] = { { MW_BTN_A, "SEND HOME" }, { MW_BTN_B, "BACK" } };
    if (m->imp_stage == IMP_GRID) footer(p, hints_grid, 3, NULL, 0);
    else if (m->imp_stage == IMP_CONFIRM) footer(p, hints_ok, 2, NULL, 0);
    else if (m->imp_stage == IMP_FULL) footer(p, hints_pick, 3, NULL, 0);
    else footer(p, hints_yes, 2, NULL, 0);
}

#define CODEX_LINES_MAX 120
typedef struct { const char *text; int length; uint8_t kind; } codex_line_t;   /* kind 0 body, 1 field title */

static int codex_wrap(const mw_sink_t *s, const char *text, int width, codex_line_t *lines, int count, int cap) {
    const char *at = text;
    while (*at && count < cap) {
        while (*at == ' ') at++;
        const char *start = at, *best = at;
        int best_len = 0;
        char probe[96];
        for (const char *q = at; ; q++) {
            if (*q == ' ' || *q == 0) {
                const int n = (int)(q - start);
                if (n >= (int)sizeof(probe)) break;
                memcpy(probe, start, (size_t)n);
                probe[n] = 0;
                if (tw(s, MW_FONT_SMALL, probe, 100) > width && best_len) break;
                best = q;
                best_len = n;
                if (*q == 0) break;
            }
        }
        if (!best_len) { best = at + 1; best_len = 1; }
        lines[count++] = (codex_line_t){ start, best_len, 0 };
        at = best;
    }
    return count;
}

/* CODEX (OUTPOST, a Halo: DCE DEPARTURE): the 21 people as a list (a locked one is a silhouette), the selected one's card scrolls: name, age, then the eight fields of outpost_codex.h ocx_card (rank and role ... namesake). A talks. */
static void codex_tabs(page_t *p, int tab) {
    static const char *const names[2] = { "PEOPLE", "ARCHIVE" };
    s_tab_tight = 1;
    mw_draw_tabs(p->s, names, 2, tab, LIST_X + 5, CARD_R, TAB_BASE, NULL, NULL);
    s_tab_tight = 0;
}

/* The CODEX's ARCHIVE section (OUTPOST, a Halo: DCE DEPARTURE; docs/archive/outpost/OUTPOST.md 3.4): the 31 documents of 83's story file: the opening (listed once it has played), a report for each contract (once cleared), the ending (once TERMINUS is held);
 * a locked one reads ???. A reads an open one in the reader (main.c launch 11); reading it to the end the first time clears NEW and pays SUPPLY and EARNED, closing early leaves it NEW. */
static void page_op_codex_story(page_t *p, const menu_t *m) {
    const ops_t *o = &m->op;
    const int row = m->story_row >= 0 && m->story_row < OD_DOCS ? m->story_row : 0;
    list_item_t items[OD_DOCS];
    char titles[OD_DOCS][40];
    memset(items, 0, sizeof(items));
    for (unsigned id = 0; id < OD_DOCS; id++) {
        const int open = od_open(o, id);
        od_title(id, titles[id], sizeof(titles[id]));
        items[id] = (list_item_t){ open ? titles[id] : "? ? ?", open ? (od_read(o, id) ? "READ" : "NEW") : NULL, 0, !open };
    }
    begin(p, "CODEX", 1, 0);
    codex_tabs(p, 1);
    list_rows(p, items, OD_DOCS, row);
    const int open = od_open(o, (unsigned)row);
    char note[160];
    card_t c = { 0 };
    if (open) {
        c.name = titles[row]; c.value = od_read(o, (unsigned)row) ? "READ" : "NEW";
        snprintf(note, sizeof(note), "%s", row == 0 ? "The opening: how the detachment came to the platform. A reads it again." : row == OD_TIE_IN ? "How the contracts came about. A reads it." : row == OD_BRIDGE ? "A page for the second disc. A reads it." : row == OD_ENDING ? "The ending of the outpost's first chapter. A reads it." :
                 "The contract report and a diary page. UP / DOWN scroll; A pauses.");
        if (!od_read(o, (unsigned)row)) c.status = "READ TO THE END: NEW CLEARS, 25 SUPPLY";
    } else {
        c.name = "LOCKED";
        od_locked_hint((unsigned)row, note, sizeof(note));
    }
    c.note = note;
    card_draw(p, &c);
    static const mw_hint_t hints[4] = { { MW_BTN_L, "TAB" }, { MW_BTN_R, "TAB" }, { MW_BTN_A, "READ" }, { MW_BTN_B, "BACK" } };
    footer(p, hints, 4, NULL, 0);
}

static void page_op_codex(page_t *p, const menu_t *m) {
    if (m->cdx_tab) { page_op_codex_story(p, m); return; }
    const mw_sink_t *s = p->s;
    const ops_t *o = &m->op;
    const int row = m->cdx_row >= 0 && m->cdx_row < OPS_ROSTER ? m->cdx_row : 0;
    list_item_t items[OPS_ROSTER];
    memset(items, 0, sizeof(items));
    for (int i = 0; i < OPS_ROSTER; i++) {
        const int st = o->bot[i].state;
        items[i] = (list_item_t){ st == OPS_BOT_LOCKED ? "? ? ?" : opr_rows[i].callsign, st == OPS_BOT_LOCKED ? NULL : oaf_tier_name[ops_affinity_tier(o, (unsigned)i)], 0, st == OPS_BOT_LOCKED };
    }
    begin(p, "CODEX", 1, 0);
    codex_tabs(p, 0);
    list_rows(p, items, OPS_ROSTER, row);
    const opr_row_t *r = &opr_rows[row];
    const int locked = o->bot[row].state == OPS_BOT_LOCKED;
    const int top = p->card_top, x = CARD_X, right = CARD_R;
    ocx_card_t card;
    const int have = ocx_card(row, &card);
    codex_line_t lines[CODEX_LINES_MAX];
    int count = 0;
    if (locked || !have) {
        mw_text_fit(s, MW_FONT_HEADER, x, top + 30, "LOCKED", MW_HEAD, CARD_W, 100, 80, 0);
        static char hint[120];
        if (r->flags & OPR_F_REWARD) snprintf(hint, sizeof(hint), "%s", OCX_SIM_LOCKED_HINT);
        else if (opc_unlocking((unsigned)row)) snprintf(hint, sizeof(hint), "Clear contract %u, %s, to bring this person to the outpost.", opc_unlocking((unsigned)row), opc_contracts[opc_unlocking((unsigned)row) - 1u].place);
        else hint[0] = 0;
        count = codex_wrap(s, hint, CARD_W - 16, lines, 0, CODEX_LINES_MAX);
    } else {
        char head[96];
        if (r->flags & OPR_F_FIXED_COLOUR) s->rect(s->user, x, top + 14, 14, 14, r->argb);
        mw_text_fit(s, MW_FONT_HEADER, x + ((r->flags & OPR_F_FIXED_COLOUR) ? 22 : 0), top + 30, r->callsign, MW_HEAD, CARD_W - 120, 100, 80, 0);
        snprintf(head, sizeof(head), "%s   AGE %d", card.full ? card.full : "", card.age);
        mw_text_fit(s, MW_FONT_SMALL, x, top + 52, head, MW_BODY, CARD_W, 100, 70, 0);
        s->rect(s->user, x, top + 60, CARD_W, 1, MW_RULE);
        struct { const char *title, *text; } fields[] = {
            { "RANK AND ROLE", card.rank_role }, { "HOMETOWN", card.hometown }, { "RELATIONSHIP", card.relationship }, { "DRIVING", card.driving },
            { "SAYING", card.saying }, { "IN A FIGHT", card.fight_tell }, { "BACKSTORY", card.backstory }, { "NAMESAKE", card.namesake },
        };
        for (unsigned f = 0; f < sizeof(fields) / sizeof(fields[0]) && count < CODEX_LINES_MAX - 1; f++) {
            if (!fields[f].text || !fields[f].text[0]) continue;
            lines[count++] = (codex_line_t){ fields[f].title, (int)strlen(fields[f].title), 1 };
            count = codex_wrap(s, fields[f].text, CARD_W - 16, lines, count, CODEX_LINES_MAX);
        }
    }
    const int pitch = 16, first_y = top + 80, last_y = CARD_BOTTOM - 10;
    const int visible = (last_y - first_y) / pitch + 1;
    menu_codex_max_scroll = count > visible ? count - visible : 0;
    int scroll = m->cdx_scroll < 0 ? 0 : m->cdx_scroll > menu_codex_max_scroll ? menu_codex_max_scroll : m->cdx_scroll;
    for (int i = 0; i < visible && scroll + i < count; i++) {
        const codex_line_t *l = &lines[scroll + i];
        char buf[96];
        const int n = l->length < (int)sizeof(buf) - 1 ? l->length : (int)sizeof(buf) - 1;
        memcpy(buf, l->text, (size_t)n);
        buf[n] = 0;
        s->text(s->user, MW_FONT_SMALL, x + (l->kind ? 0 : 8), first_y + i * pitch, buf, l->kind ? MW_MUTE : MW_WHITE, 100);
    }
    if (count > visible) {
        mw_scrollbar_t bar;
        mw_scrollbar_layout(&bar, right + 4, first_y - 12, last_y - first_y + 8, scroll, visible, count);
        mw_scrollbar_draw(s, &bar);
    }
    static const mw_hint_t hints[5] = { { MW_BTN_L, "TAB" }, { MW_BTN_R, "TAB" }, { MW_BTN_LEFTRIGHT, "SCROLL" }, { MW_BTN_A, "TALK" }, { MW_BTN_B, "BACK" } };
    footer(p, hints, 5, NULL, 0);
}

/* TALK (OUTPOST O8, a Halo: DCE DEPARTURE; docs/archive/outpost/OUTPOST.md 3.5): the list is what the person can answer now (the topic wheel, new topics first), or the choices of a topic about someone, something or somewhere; the card is the log
 * of the talk, newest at the bottom. Words are 83's lines (outpost_chat.h), picked by outpost_talk.c. */
static void page_op_talk(page_t *p, const menu_t *m) {
    const mw_sink_t *s = p->s;
    const int id = m->talk_id >= 0 && m->talk_id < OPS_ROSTER ? m->talk_id : 0;
    const int rows = m->talk_stage ? m->talk_choice_n : m->talk_topic_n;
    const int sel = rows > 0 ? (m->talk_sel < 0 ? 0 : m->talk_sel >= rows ? rows - 1 : m->talk_sel) : 0;
    list_item_t items[MENU_TALK_MAX + 1];
    memset(items, 0, sizeof(items));
    int count = 0;
    for (int i = 0; i < rows && i < MENU_TALK_MAX; i++) {
        const int v = m->talk_stage ? m->talk_choice[i] : m->talk_topics[i];
        const char *label;
        if (!m->talk_stage) label = v >= OCT_T_GREETING && v < OCT_T_END ? oct_topic_label[v - OCT_T_GREETING] : "?";
        else if (m->talk_choice_kind == OCT_SLOT_BOT) label = v < OPR_COUNT ? opr_rows[v].callsign : "?";
        else if (m->talk_choice_kind == OCT_SLOT_INTEREST) label = v < OPX_INTERESTS ? opx_interest_name[v] : "?";
        else label = v < 8 ? opr_arena_names[v] : "?";
        items[count++] = (list_item_t){ label, NULL, 0, 0 };
    }
    if (!count) items[count++] = (list_item_t){ "(NOTHING TO SAY)", NULL, 0, 1 };
    char title[40];
    snprintf(title, sizeof(title), "TALK: %.12s", opr_rows[id].callsign);
    begin(p, title, 0, 0);
    list_rows(p, items, count, sel);
    const int top = p->card_top, x = CARD_X;
    char head[48];
    snprintf(head, sizeof(head), "%s   %s", m->op.tag, m->talk_stage ? "CHOOSE" : oaf_tier_name[ops_affinity_tier(&m->op, (unsigned)id)]);
    mw_text_fit(s, MW_FONT_SMALL, x, top + 26, head, MW_MUTE, CARD_W, 100, 70, 0);
    s->rect(s->user, x, top + 34, CARD_W, 1, MW_RULE);
    codex_line_t lines[48];
    int nl = 0;
    char texts[MENU_TALK_LOG][MENU_TALK_LINE + 24];
    for (int i = 0; i < m->talk_log_n && i < MENU_TALK_LOG; i++) {
        const int who = m->talk_who[i];
        snprintf(texts[i], sizeof(texts[i]), "%.12s: %.96s", who == 0 ? m->op.tag : who == 1 ? opr_rows[id].callsign : "NOTE", m->talk_log[i]);
        if (who == 2) snprintf(texts[i], sizeof(texts[i]), "%s", m->talk_log[i]);
        nl = codex_wrap(s, texts[i], CARD_W - 16, lines, nl, 48);
    }
    const int pitch = 16, first_y = top + 58, last_y = CARD_BOTTOM - 10, visible = (last_y - first_y) / pitch + 1;
    const int from = nl > visible ? nl - visible : 0;   /* the newest at the bottom */
    for (int i = from; i < nl; i++) {
        char buf[96];
        const int n = lines[i].length < (int)sizeof(buf) - 1 ? lines[i].length : (int)sizeof(buf) - 1;
        memcpy(buf, lines[i].text, (size_t)n);
        buf[n] = 0;
        s->text(s->user, MW_FONT_SMALL, x, first_y + (i - from) * pitch, buf, MW_WHITE, 100);
    }
    static const mw_hint_t hints[2] = { { MW_BTN_A, "ASK" }, { MW_BTN_B, "BACK" } };
    footer(p, hints, 2, NULL, 0);
}

/* REWARD (OUTPOST O11): TERMINUS cleared for the first time brings the training core online: 83's public text, ten short lines. A goes on. */
static void page_op_reward(page_t *p, const menu_t *m) {
    (void)m;
    begin(p, "SIMULATOR ONLINE", 0, 0);
    list_row(p, 0, "NEW ENTRY", OCX_SIM_NAME, 1);
    const mw_sink_t *s = p->s;
    const int top = p->card_top, x = CARD_X;
    for (int i = 0; i < OCX_SIM_UNLOCK_LINES; i++) mw_text_fit(s, MW_FONT_SMALL, x, top + 34 + i * 20, ocx_sim_unlock[i], i == 0 || i == OCX_SIM_UNLOCK_LINES - 1 ? MW_HEAD : MW_WHITE, CARD_W, 100, 70, 0);
    static const mw_hint_t hints[1] = { { MW_BTN_A, "CONTINUE" } };
    footer(p, hints, 1, NULL, 0);
}

/* FIELD OPS (VMU, docs/archive/feature/VMU_MINIGAME.md; Halo: DCE DEPARTURE, not OpenCE): the report of the start-up check of the VMU cards (outpost_train.h ot_check): what it found, the SUPPLY it paid and the skill levels the character keeps.
 * The levels are shown; their effect on the game is not wired yet (outpost_caps.h). */
static void page_op_fieldops(page_t *p, const menu_t *m) {
    const ot_report_t *r = &m->train_report;
    const ops_t *o = &m->op;
    char value[32], status[64], note[320];
    const char *name = "NO CARD";
    switch (r->kind) {
        case OT_MERGED:
            name = "TRAINING MERGED";
            snprintf(note, sizeof(note), "%u levels and %u XP came in from the VMU card. Paid: %u SUPPLY, and as much EARNED.", r->levels, r->xp, r->supply);
            break;
        case OT_NOTHING_NEW:
            name = "NOTHING NEW";
            snprintf(note, sizeof(note), "The VMU card holds no training newer than the last merge. Nothing paid.");
            break;
        case OT_OTHERS_ONLY:
            name = "NOT YOURS";
            snprintf(note, sizeof(note), "The VMU cards hold another character's training. Nothing was taken.");
            break;
        default:
            snprintf(note, sizeof(note), "No FIELD OPS character on a VMU card. Copy FIELDCHR to a VMU in any slot, then start the game again.");
            break;
    }
    snprintf(value, sizeof(value), "%lu SUPPLY", (unsigned long)o->supply);
    snprintf(status, sizeof(status), "SHIELD %u  MOVE %u  MELEE %u  REVIVE %u  AIM %u", (unsigned)o->train.level[0], (unsigned)o->train.level[1], (unsigned)o->train.level[2], (unsigned)o->train.level[3], (unsigned)o->train.level[4]);
    begin(p, "FIELD OPS", 0, 0);
    list_row(p, 0, "REPORT", value, 1);
    card_t c = { 0 };
    c.name = name;
    c.value = value;
    c.note = note;
    c.status = status;
    card_draw(p, &c);
    static const mw_hint_t hints[1] = { { MW_BTN_A, "BACK" } };
    footer(p, hints, 1, NULL, 0);
}

/* BASE (OUTPOST O9, a Halo: DCE DEPARTURE; docs/archive/outpost/OUTPOST_BASE.md): six facilities at levels 0 to 3 bought with SUPPLY, and PRACTICE (the SHOOTING RANGE run). The card: the level, the price of the next one, what the level does and what
 * the next adds (outpost_base.h obase_rows), the ARMOURY's second weapon as chips from level 2, and the last answer. Closed until contract 5, THE RUBBLE, is cleared. */
static void page_op_base(page_t *p, const menu_t *m) {
    const ops_t *o = &m->op;
    const int row = m->base_row >= 0 && m->base_row < BASE_ROWS ? m->base_row : 0, open = ops_base_open(o);
    list_item_t items[BASE_ROWS];
    char levels[BASE_ROWS][16];
    memset(items, 0, sizeof(items));
    for (int f = 0; f < OPS_FACILITIES; f++) {
        const unsigned l = obase_level(o->base, (unsigned)f);
        if (l >= OBA_LEVELS) snprintf(levels[f], sizeof(levels[f]), "MAX"); else snprintf(levels[f], sizeof(levels[f]), "LEVEL %u", l);
        items[f] = (list_item_t){ obase_rows[f].name, levels[f], 0, !open };
    }
    snprintf(levels[BASE_ROW_PRACTICE], sizeof(levels[BASE_ROW_PRACTICE]), "%s", obase_range(o->base).open ? "OPEN" : "CLOSED");
    items[BASE_ROW_PRACTICE] = (list_item_t){ "PRACTICE", levels[BASE_ROW_PRACTICE], 0, !open || !obase_range(o->base).open };
    begin(p, "BASE", 0, 0);
    list_rows(p, items, BASE_ROWS, row);
    static const char *const messages[6] = { "", "BOUGHT.", "NOT ENOUGH SUPPLY.", "ALREADY AT THE TOP LEVEL.", "CLEAR CONTRACT 5, THE RUBBLE, TO OPEN THE BASE.", "BUY THE SHOOTING RANGE FIRST." };
    char value[48], note[300], status[64];
    card_t c = { 0 };
    const char *pick_names[4];
    snprintf(status, sizeof(status), "%lu SUPPLY%s%s", (unsigned long)o->supply, m->base_msg ? "   " : "", messages[m->base_msg % 6]);
    c.status = status;
    if (!open) {
        c.name = "BASE CLOSED"; c.note = "The detachment holds no base yet. Clear contract 5, THE RUBBLE, and the outpost moves in.";
    } else if (row == BASE_ROW_PRACTICE) {
        c.name = "PRACTICE";
        c.note = obase_range(o->base).open ? "A starts a practice run: target dummies, no waves, no score. Saved records stay." : "The shooting range is closed. Buy it first (SHOOTING RANGE).";
    } else {
        const unsigned f = (unsigned)row, l = obase_level(o->base, f);
        int engineer = 0;
        for (unsigned i = 0; i < OPS_ROSTER && i < OPR_COUNT; i++) if (o->bot[i].state == OPS_BOT_RECRUITED && opr_rows[i].skill == OPR_SKILL_ENGINEER) engineer = 1;
        const uint32_t price = obase_cost(o->base, f, engineer);
        if (price) snprintf(value, sizeof(value), "LEVEL %u   NEXT %lu", l, (unsigned long)price); else snprintf(value, sizeof(value), "LEVEL %u   MAX", l);
        snprintf(note, sizeof(note), "%s.%s%s", obase_rows[f].line[l], price ? " NEXT: " : "", price ? obase_rows[f].line[l + 1] : "");
        c.name = obase_rows[f].name; c.value = value; c.note = note;
        if (f == OBA_ARMOURY && l >= 2) {   /* the second weapon: LEFT / RIGHT */
            uint8_t picks[4];
            const unsigned n = obase_armoury_picks(l, picks);
            for (unsigned i = 0; i < n; i++) pick_names[i] = opr_weapon_names[picks[i] % 8];
            c.adjustable = 1; c.options = pick_names; c.option_count = (int)n; c.option_current = o->armoury_pick < n ? o->armoury_pick : 0;
        }
    }
    card_draw(p, &c);
    static const mw_hint_t hints[2] = { { MW_BTN_A, "BUY / START" }, { MW_BTN_B, "BACK" } };
    footer(p, hints, 2, NULL, 0);
}

/* ARMOUR UP (OUTPOST O12, a Halo: DCE DEPARTURE; docs/archive/outpost/OUTPOST.md 3.7): shown after the debrief when a contract clear raised the tier (C05 MARK V, C15 MARK VI). Flat quads and text: the old and the new name, the SERVICE bar, the colour chip and
 * the bonuses of the new tier (outpost_caps.h, which replace the last tier's, they do not add). A continues. The new body is seen in the next mission's third person view; the first person arms stay the same. */
static void page_op_armour_up(page_t *p, const menu_t *m) {
    static const char *const stats[3] = { "SHIELD RECHARGE DELAY", "MOVEMENT SPEED", "MELEE DAMAGE" };   /* oc_stat_t OC_SHIELD_DELAY, OC_MOVE_SPEED, OC_MELEE_DAMAGE */
    const unsigned now = (unsigned)(m->au_new < 0 ? 0 : m->au_new >= OA_TIERS ? OA_TIERS - 1 : m->au_new), was = (unsigned)(m->au_old < 0 ? 0 : m->au_old >= OA_TIERS ? OA_TIERS - 1 : m->au_old);
    char name[40], value[40], note[240];
    snprintf(name, sizeof(name), "%s > %s", oa_name[was], oa_name[now]);
    const unsigned tier = oa_tier_for(m->op.chain, m->op.tier), next = oa_next_contract(tier);   /* the story chain (C05 MARK V, C15 MARK VI) */
    if (next) snprintf(value, sizeof(value), "NEXT ARMOUR AT C%02u", next);
    else snprintf(value, sizeof(value), "TOP ARMOUR");
    oc_levels_t lv = { (uint8_t)now, 0, 0, 0 };
    int n = snprintf(note, sizeof(note), "You earned a new armour. Bonuses: ");
    for (int s = 0; s < 3 && n > 0 && n < (int)sizeof(note) - 50; s++) {
        const int amount = oc_source_amount(s, OC_SRC_ARMOUR, OC_WHO_PLAYER, &lv);
        if (amount) n += snprintf(note + n, sizeof(note) - (size_t)n, "%s%s %c%d.%d%%", n > 34 ? ", " : "", stats[s], oc_shortens(s) ? '-' : '+', amount / 10, amount % 10);
    }
    snprintf(note + n, sizeof(note) - (size_t)n, ". They replace the last tier's.");
    begin(p, "ARMOUR UP", 0, 0);
    list_row(p, 0, "FROM", oa_name[was], 0);
    list_row(p, 1, "TO", oa_name[now], 1);
    card_t c = { 0 };
    c.name = name; c.value = value; c.slider_max = 100; c.slider_value = (int)oa_service_percent(m->op.chain, tier);
    c.note = note;
    card_draw(p, &c);
    p->s->rect(p->s->user, CARD_R - 44, p->card_top + 8, 44, 22, opp_colour_argb(m->op.colour));   /* the colour chip: your armour takes it */
    static const mw_hint_t hints[1] = { { MW_BTN_A, "CONTINUE" } };
    footer(p, hints, 1, NULL, 0);
}

/* The 16 interests: a list, A toggles the highlighted one, three at most. */
static void page_op_interests(page_t *p, const menu_t *m) {
    list_item_t items[OPS_INTEREST_BITS];
    for (int i = 0; i < OPS_INTEREST_BITS; i++) items[i] = (list_item_t){ opp_interest_names[i], ops_interest_has(&m->op, (unsigned)i) ? "YES" : NULL, 0, 0 };
    const int row = m->int_row >= 0 && m->int_row < OPS_INTEREST_BITS ? m->int_row : 0;
    begin(p, "INTERESTS", 0, 0);
    list_rows(p, items, OPS_INTEREST_BITS, row);
    card_t c = { 0 };
    c.name = opp_interest_names[row];
    c.value = ops_interest_has(&m->op, (unsigned)row) ? "YES" : "NO";
    c.note = ops_interest_count(&m->op) >= OPS_INTEREST_PICKS && !ops_interest_has(&m->op, (unsigned)row) ? "Three are picked. Turn one off first." : "A toggles it. Up to three. Squad mates with the same interest warm to you faster.";
    card_draw(p, &c);
    footer(p, hints_select, 2, NULL, 0);
}

/* FIREFIGHT HIGH SCORES (a Halo: DCE extra): the sixteen best runs by score; the card shows the highlighted one: wave, side, difficulty, time survived, kills and the weapon fired most.
 * DIFFICULTY (docs/archive/outpost/OUTPOST_MISSIONS.md 3.1): a row ends with the first letter of its word (E, N, H, L: the full words do not fit the row beside the players and the wave) and C and the contract's number for
 * a contract run; the card spells the word out. A row from before reads NORMAL, free play. */
static void page_ff_scores(page_t *p, const menu_t *m) {
    static const char *const sides[MENU_FF_SIDES] = { "FLOOD", "COVENANT", "QUARANTINE" };
    const ffr_table_t *t = &m->ff_table;
    begin(p, "HIGH SCORES", 0, 0);
    char label[FFR_MAX][16], value[FFR_MAX][24];
    const int rows = t->count ? t->count : 1;
    list_item_t items[FFR_MAX];
    for (int i = 0; i < rows; i++) {
        if (!t->count) { snprintf(label[i], sizeof(label[i]), "NO RUNS YET"); value[i][0] = 0; }
        else {
            snprintf(label[i], sizeof(label[i]), "%lu", (unsigned long)t->e[i].score);
            char pl[8];
            ffr_players_text(pl, sizeof(pl), t->e[i].humans ? t->e[i].humans : 1u, t->e[i].bots);
            char contract[8] = "";
            if (t->e[i].contract) snprintf(contract, sizeof(contract), " C%u", (unsigned)t->e[i].contract);
            snprintf(value[i], sizeof(value[i]), "%s W%u%s %c%s", pl, (unsigned)t->e[i].wave, t->e[i].won ? "*" : "", ff_diff_names[ffr_entry_level(&t->e[i])][0], contract);
        }
        items[i] = (list_item_t){ label[i], value[i][0] ? value[i] : NULL, 0, 0 };
    }
    list_rows(p, items, rows, m->ff_score_row);
    card_t c = { 0 };
    char name[24], note[200];
    if (t->count) {
        const int k = m->ff_score_row >= 0 && m->ff_score_row < t->count ? m->ff_score_row : 0;
        const ffr_entry_t *e = &t->e[k];
        const int fav = ffr_favourite(e);
        snprintf(name, sizeof(name), "#%d  %lu", k + 1, (unsigned long)e->score);
        char pl[8];
        ffr_players_text(pl, sizeof(pl), e->humans ? e->humans : 1u, e->bots);
        char contract[16] = "";
        if (e->contract) snprintf(contract, sizeof(contract), ", contract %u", (unsigned)e->contract);
        snprintf(note, sizeof(note), "Wave %u%s, vs %s%s%s, %s, %s%s. Time %u:%02u. %u kills. Favourite weapon: %s.", (unsigned)e->wave, e->won ? " (all 10 cleared)" : "",
                 sides[(e->side & 15) < MENU_FF_SIDES ? (e->side & 15) : 0], arena_suffix(e->side >> 4), e->endless ? ", endless" : "", pl, ff_diff_names[ffr_entry_level(e)], contract,
                 (unsigned)(e->seconds / 60u), (unsigned)(e->seconds % 60u), (unsigned)e->kills, fav >= 0 ? ffr_weapon_names[fav] : "none");
        c.name = name;
        c.note = note;
    } else {
        c.name = "HIGH SCORES";
        c.note = "Survive at least one wave in OUTPOST FIREFIGHT and your run is kept here.";
    }
    c.status = m->ff_saved ? "Saved to VMU." : "No VMU: scores not saved.";
    card_draw(p, &c);
    footer(p, hints_select + 1, 1, NULL, 0);
}

static void page_pause(page_t *p, const menu_t *m) {
    static const char *const labels[PAUSE_ROWS] = { "RESUME GAME", "RESTART CHECKPOINT", "RESTART LEVEL", "SETTINGS", "MAIN MENU", "QUIT TO TITLE" };
    static const char *const notes[PAUSE_ROWS] = { "Back to the level.", "Reload the last checkpoint.", "Start the level again from the beginning.", "Controls, video, audio and console.",
                                         "Open the main menu.", "Leave the level and the campaign for the title." };
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
    if (m->mp_pause) {   /* a match's pause: the game runs on behind it (menu.h MP_PAUSE_*) */
        static const char *const mp_labels[MP_PAUSE_ROWS] = { "CARNAGE REPORT", "RESUME GAME", "SETTINGS", "QUIT MATCH" };
        static const char *const mp_notes[MP_PAUSE_ROWS] = { "Every player's score, kills and deaths so far.", "Back to the match.", "Controls, video, audio and console.", "Leave the match." };
        const int row = m->pause_row < MP_PAUSE_ROWS ? m->pause_row : 0;
        begin(p, "MATCH", 0, 0);
        for (int i = 0; i < MP_PAUSE_ROWS; i++) list_row(p, i, mp_labels[i], NULL, i == row);
        card_t c = { 0 };
        c.name = mp_labels[row];
        c.note = mp_notes[row];
        card_draw(p, &c);
        footer(p, hints_pause, 2, NULL, 0);
        return;
    }
#endif
    begin(p, "PAUSED", 0, 0);
    for (int i = 0; i < PAUSE_ROWS; i++) list_row(p, i, labels[i], NULL, i == m->pause_row);
    card_t c = { 0 };
    c.name = labels[m->pause_row];
    c.note = notes[m->pause_row];
    if (m->objective[0]) { c.extra_title = "OBJECTIVE"; c.extra = m->objective; }
    card_draw(p, &c);
    footer(p, hints_pause, 2, NULL, 0);
}

static const char *const theme_names[2] = { "FEET FIRST", "DOSSIER" };

static void page_settings(page_t *p, const menu_t *m) {
    static const char *const labels[SROW_IDS] = { "CONTROLS", "VIDEO", "AUDIO", "CONSOLE", "THEME", "MASTER CHIEF", "RESTORE ALL DEFAULTS", "DEBUG" };
    static const char *const notes[SROW_IDS] = {
        "Scheme, look speed, rumble and buttons.", "Picture, distance, detail and effects.", "Music and menu sounds.", "What each VMU shows.",
        "How the menus look.",
        "Which Master Chief the campaign shows.",
        "Controls, video, audio and console back to default.",
        "Test panels, comparisons and tools."
    };
    static const char *const chiefs[2] = { "HALO 1", "HALO 2" };
    const int alt = (m->unlocks & (int)MENU_FLAG_ALT_CHIEF) != 0;
    const int rows = menu_settings_rows(m);
    begin(p, "SETTINGS", 0, 0);
    for (int i = 0; i < rows; i++) { const int id = menu_settings_row_id(m, i); list_row(p, i, labels[id], id == SROW_CHIEF ? chiefs[alt] : id == SROW_THEME ? theme_names[m->theme != 0] : NULL, i == m->settings_row); }
    const int r = menu_settings_row_id(m, m->settings_row);
    card_t c = { 0 };
    c.name = labels[r];
    c.note = notes[r];
    if (r == SROW_THEME) { c.value = theme_names[m->theme != 0]; c.adjustable = 1; c.options = theme_names; c.option_count = 2; c.option_current = m->theme != 0; }
    if (r == SROW_CHIEF) { c.value = chiefs[alt]; c.adjustable = 1; c.options = chiefs; c.option_count = 2; c.option_current = alt; }
    c.status = p->info->saved_ok ? "Saved to VMU." : "No VMU: settings not saved.";
    card_draw(p, &c);
    footer(p, hints_adjust, 2, NULL, 0);
}

static void page_audio(page_t *p, const menu_t *m) {
    static const char *const labels[AUDIO_ROWS] = { "MUSIC VOLUME", "MENU SOUNDS", "RESTORE DEFAULTS" };
    static const char *const notes[AUDIO_ROWS] = { "How loud the music plays. OFF silences it.", "The cursor and button sounds.", "Music volume and menu sounds." };
    char volume[16];
    if (m->music_enabled && m->music_volume) snprintf(volume, sizeof(volume), "%d%%", m->music_volume * 10);
    else snprintf(volume, sizeof(volume), "OFF");
    const char *values[AUDIO_ROWS] = { volume, on_off[!!m->effects_enabled], NULL };
    begin(p, "AUDIO", 0, 0);
    for (int i = 0; i < AUDIO_ROWS; i++) list_row(p, i, labels[i], values[i], i == m->audio_row);
    card_t c = { 0 };
    c.name = labels[m->audio_row];
    c.value = values[m->audio_row];
    c.adjustable = c.value != NULL;
    c.note = notes[m->audio_row];
    if (m->audio_row == AROW_SOUNDS) { c.options = on_off; c.option_count = 2; c.option_current = !!m->effects_enabled; }
    c.status = p->info->saved_ok ? "Saved to VMU." : "No VMU: settings not saved.";
    card_draw(p, &c);
    footer(p, hints_adjust, 2, NULL, 0);
}

static void page_console(page_t *p, const menu_t *m) {
    static const char *const labels[CONSOLE_ROWS] = { "VMU SCREENS", "RESTORE DEFAULTS" };
    static const char *const notes[CONSOLE_ROWS] = { "What each controller's VMU shows during a level.", "The VMU screens." };
    begin(p, "CONSOLE", 0, 0);
    for (int i = 0; i < CONSOLE_ROWS; i++) list_row(p, i, labels[i], NULL, i == m->console_row);
    card_t c = { 0 };
    c.name = labels[m->console_row];
    c.note = notes[m->console_row];
    c.status = p->info->saved_ok ? "Saved to VMU." : "No VMU: settings not saved.";
    card_draw(p, &c);
    footer(p, hints_adjust, 2, NULL, 0);
}

static void page_vmu(page_t *p, const menu_t *m) {
    begin(p, "VMU SCREENS", 0, 0);
    char label[VMU_SLOTS][8], value[VMU_SLOTS][24];
    for (int i = 0; i < VMU_SLOTS; i++) {
        snprintf(label[i], sizeof(label[i]), "VMU %d", i + 1);
        snprintf(value[i], sizeof(value[i]), "%s", vmu_screen_name(vmu_screen_effective(m->vmu_screen, i)));
        list_row(p, i, label[i], value[i], i == m->vmu_row);
    }
    list_row(p, VMU_SLOTS, "RESTORE DEFAULTS", NULL, m->vmu_row == VMU_SLOTS);
    card_t c = { 0 };   /* MENU_WORDING.md G3i */
    if (m->vmu_row < VMU_SLOTS) { c.name = label[m->vmu_row]; c.value = value[m->vmu_row]; c.adjustable = 1; c.note = vmu_screen_note(vmu_screen_effective(m->vmu_screen, m->vmu_row)); }
    else { c.name = "RESTORE DEFAULTS"; c.note = "VMU 1 LOADOUT, VMU 2 CORTANA."; }
    c.status = "VMU 1 is the first found, port A first.";   /* Gouache 11-03: answers which one is VMU 1, every row */
    card_draw(p, &c);
    footer(p, hints_adjust, 2, NULL, 0);
}

static void page_controls(page_t *p, const menu_t *m) {
    static const char *const labels[CONTROLS_ROWS] = { "CONTROL SCHEME", "LOOK SPEED", "INVERT LOOK Y", "RUMBLE STRENGTH", "REMAP CONTROLS", "BUTTON GUIDE", "RESTORE DEFAULTS" };
    static const char *const notes[CONTROLS_ROWS] = {
        "Stick + D-pad, or face buttons, dual stick, mouse.", "Turn speed and mouse speed.", "Push up to look down.",
        "Rumble strength. Default 75%; 100% is the full strength.",
        "Change what each button does.", "What each button does now.", "All schemes, bindings and rumble."
    };
    char speed[8];
    snprintf(speed, sizeof(speed), "%d", m->controls.look_sens);
    char rumble[16];
    if (menu_rumble_percent(m->rumble_strength)) snprintf(rumble, sizeof(rumble), "%d%%", menu_rumble_percent(m->rumble_strength));
    else snprintf(rumble, sizeof(rumble), "OFF");
    const char *values[CONTROLS_ROWS] = { controls_scheme_name(m->controls.scheme), speed, on_off[!!m->controls.invert_y], rumble, NULL, NULL, NULL };
    begin(p, "CONTROLS", 0, 0);
    const char *schemes[CONTROLS_SCHEMES];
    for (int i = 0; i < CONTROLS_SCHEMES; i++) schemes[i] = controls_scheme_name(i);
    list_item_t items[CONTROLS_ROWS];
    for (int i = 0; i < CONTROLS_ROWS; i++) items[i] = (list_item_t){ labels[i], values[i], i == 0 && two_line_value(p->s, labels[i], schemes, CONTROLS_SCHEMES, values[i]), 0 };
    list_rows(p, items, CONTROLS_ROWS, m->controls_row);
    card_t c = { 0 };
    c.name = labels[m->controls_row];
    c.value = values[m->controls_row];
    c.adjustable = c.value != NULL;
    c.note = m->controls_row == 0 && m->controls.scheme == SCHEME_DUAL_STICK ? "Needs a 2nd stick; the D-pad looks without one. In menus the right stick scrolls." : notes[m->controls_row];   /* real-hardware report 2026-10-23: the look was dead on a one-stick pad */
    if (m->controls_row == CROW_INVERT) { c.options = on_off; c.option_count = 2; c.option_current = !!m->controls.invert_y; }
    card_draw(p, &c);
    footer(p, hints_adjust, 2, NULL, 0);
}

/* The saved game's level (or the NEXT one, after a win) and difficulty: the RESUME row's label names the level
 * itself (her 2026-10-29 correction: "RESUME <level>", not a separate CONTINUE row with the name as a value) and
 * the difficulty rides the value line when it still fits beside the label. */
static void campaign_save_resume(const menu_t *m, char *label, size_t label_n, const char **value) {
    const map_info_t *saved = map_info((unsigned)m->save_map);
    if (m->save_won && (unsigned)m->save_map + 1u < MAP_COUNT) saved = map_info((unsigned)m->save_map + 1u);
    snprintf(label, label_n, "RESUME %s", saved ? saved->title : "?");
    *value = difficulty_names[m->save_difficulty & 3];
}

/* Her 2026-10-29 ruling, after watching new players get confused by the flat idle list: RESUME <level> or LEVEL SELECT
 * first, only shown when a save exists (menu.c MAIN_CAMPAIGN routing skips straight to PAGE_CAMPAIGN with no save: one
 * less click, nothing to continue). Plain labels, a one-line note under each row. */
static void page_campaign_start(page_t *p, const menu_t *m) {
    char resume[64];
    const char *value;
    campaign_save_resume(m, resume, sizeof(resume), &value);
    begin(p, "CAMPAIGN", 0, 0);
    list_item_t items[2] = { { resume, value, two_line_value(p->s, resume, NULL, 0, value), 0 }, { "LEVEL SELECT", NULL, 0, 0 } };
    list_rows(p, items, 2, m->campaign_row);
    card_t c = { 0 };
    if (m->campaign_row == 0) { c.name = resume; c.value = value; c.note = "Resume your saved game where you left off."; }
    else { c.name = "LEVEL SELECT"; c.note = "Pick a mission, difficulty and start point."; }
    if (p->info->save_message && p->info->save_message[0]) { c.status = p->info->save_message; c.status_colour = MW_WARN; }
    card_draw(p, &c);
    footer(p, hints_select, 2, NULL, 0);
}

static void page_campaign(page_t *p, const menu_t *m) {
    const map_info_t *level = map_info((unsigned)m->level);
    if (!level) level = map_info(MAP_A10);
    char section[48], start[64], disc[40], note[96];
    if (level->alpha || (m->level != MAP_A10 && level->bsp_count > 1)) {   /* an Alpha or compiled map's start points are its BSPs, upper case like the menu font */
        unsigned bsp = map_start_bsp((unsigned)m->level, (unsigned)m->start_section);
        snprintf(section, sizeof(section), "%s", level->bsps[bsp < level->bsp_count ? bsp : 0]);
        for (char *c = section; *c; c++) if (*c >= 'a' && *c <= 'z') *c = (char)(*c - 32);
    } else snprintf(section, sizeof(section), "%s", p->info->section_name ? p->info->section_name((unsigned)m->start_section) : "");
    snprintf(start, sizeof(start), "START %s", level->title);
    snprintf(disc, sizeof(disc), "Disc %d.", level->disc);
    const int active = m->campaign_active;
    const int rows = active ? 7 : 4;
    const int level_row = active ? 3 : 1, diff_row = active ? 4 : 2, section_row = active ? 5 : 3;
    static const char *const active_labels[7] = { "RESUME", "RESTART CHECKPOINT", "NEW CAMPAIGN", "LEVEL", "DIFFICULTY", "START POINT", "ABANDON TO TITLE" };
    static const char *const active_notes[7] = { "Back to the level.", "Reload the last checkpoint.", "Start again with the options below.", "", "", "", "Leave the campaign for the title." };
    /* her 2026-10-29 ruling: CONTINUE moved to PAGE_CAMPAIGN_START; this page's idle rows are always LEVEL SELECT's own list now
     * (START, LEVEL, DIFFICULTY, START POINT), reached either with no save at all or via LEVEL SELECT (never with CONTINUE to show). */
    begin(p, p->info->level_paused ? "PAUSED" : "LEVEL SELECT", 0, 0);
    const char *titles[MAP_COUNT];
    for (int i = 0; i < MAP_COUNT; i++) { const map_info_t *mi = map_info((unsigned)i); titles[i] = mi ? mi->title : ""; }
    list_item_t items[LIST_ROWS_MAX];
    for (int i = 0; i < rows; i++) {
        const char *label = active ? active_labels[i] : i == 0 ? "START" : i == level_row ? "LEVEL" : i == diff_row ? "DIFFICULTY" : "START POINT";
        const char *value = i == level_row ? level->title : i == diff_row ? difficulty_names[m->difficulty & 3] : i == section_row ? section : NULL;
        const int two = i == level_row ? two_line_value(p->s, label, titles, MAP_COUNT, value) : value && two_line_value(p->s, label, NULL, 0, value);
        items[i] = (list_item_t){ label, value, two, 0 };
    }
    list_rows(p, items, rows, m->campaign_row);
    const int r = m->campaign_row;
    card_t c = { 0 };
    char mapids[MAP_COUNT][8];
    const char *ids[MAP_COUNT];
    if (r == level_row) {
        c.name = "LEVEL"; c.value = level->title; c.adjustable = 1;
        for (int i = 0; i < MAP_COUNT; i++) {
            const map_info_t *mi = map_info((unsigned)i);
            snprintf(mapids[i], sizeof(mapids[i]), "%s", mi ? mi->id : "?");
            for (char *q = mapids[i]; *q; q++) if (*q >= 'a' && *q <= 'z') *q = (char)(*q - 32);
            ids[i] = mapids[i];
        }
        c.options = ids; c.option_count = MAP_COUNT; c.option_current = m->level;
        c.note = level->alpha ? "ALPHA: map preview only." : "Choose any level.";
        if (m->single_image) snprintf(note, sizeof(note), "%s", c.note);   /* every map on this image: no disc to name (disc_single_image) */
        else snprintf(note, sizeof(note), "%s %s", disc, c.note);
        c.note = note;
    } else if (r == diff_row) {
        c.name = "DIFFICULTY"; c.value = difficulty_names[m->difficulty & 3]; c.adjustable = 1;
        c.options = difficulty_names; c.option_count = 4; c.option_current = m->difficulty & 3;
        static const char *const difficulty_notes[4] = {   /* main_menu/difficulty_select/difficulty_descriptions (OpenCE port/assets/menus/ce/strings.xml) */
            "Your foes cower and fall before your unstoppable onslaught, yet final victory will leave you wanting more.",
            "Hordes of aliens vie to destroy you, but nerves of steel and a quick trigger finger give you a solid chance to prevail.",
            "Your enemies are as numerous as they are ferocious; their attacks are devastating. Survival is not guaranteed.",
            "You face opponents who have never known defeat, who laugh in alien tongues at your efforts to survive. This is suicide." };
        c.note = difficulty_notes[m->difficulty & 3];
    } else if (r == section_row) {
        c.name = "START POINT"; c.value = section; c.adjustable = 1;
        c.note = m->level == MAP_A10 ? "Start point: begin later in the mission." : "Start in another area; the story begins again.";
    } else if (active) {
        c.name = active_labels[r]; c.note = active_notes[r];
    } else {
        c.name = start; c.note = level->alpha ? "ALPHA: map preview only." : "Begin the level with the options below.";
    }
    if (p->info->save_message && p->info->save_message[0]) { c.status = p->info->save_message; c.status_colour = MW_WARN; }
    else if (m->save_present && m->level == m->save_map && (m->difficulty & 3) != (m->save_difficulty & 3) && (r == diff_row || r == 0 || !active)) {   /* ui_widget_game_data_input_functions.c :3011 warn_if_difficulty_will_nuke_saved_game; main_menu/difficulty_select/warning_message */
        c.status = "WARNING! This difficulty loses your saved progress on this level."; c.status_colour = MW_WARN;
    }
    card_draw(p, &c);
    footer(p, hints_select, 2, NULL, 0);
}

static void page_confirm(page_t *p, const menu_t *m) {
    const int low = m->video_confirm_choice == 0;
    begin(p, "RESOLUTION", 0, 0);
    list_row(p, 0, m->campaign_active ? "SAVE, MAIN MENU" : "USE 320X240", NULL, low);
    list_row(p, 1, "KEEP CURRENT", NULL, !low);
    card_t c = { 0 };
    if (m->campaign_active) {   /* a running game: the resolution only changes through a save and a load (menu.c video_request) */
        c.name = low ? "SAVE AND GO TO MAIN MENU" : "KEEP CURRENT RESOLUTION";
        c.note = low ? "XTREME uses 320x240. Saves, then goes to the main menu. RESUME loads it at 320x240."
                     : "XTREME applies at the current resolution. You stay in your game.";
    } else {
    c.name = low ? "USE 320X240" : "KEEP CURRENT RESOLUTION";
    c.note = "XTREME recommends 320x240. The resolution changes when you reload.";
    }
    card_draw(p, &c);
    footer(p, hints_choose, 3, NULL, 0);
}

static void page_defaults_confirm(page_t *p, const menu_t *m) {
    const int restore = m->defaults_choice != 0;
    begin(p, "RESTORE ALL DEFAULTS", 0, 1);
    list_row(p, 0, "KEEP MY SETTINGS", NULL, !restore);
    list_row(p, 1, "RESTORE ALL DEFAULTS", NULL, restore);
    card_t c = { 0 };
    c.name = restore ? "RESTORE ALL DEFAULTS" : "KEEP MY SETTINGS";
    c.note = !restore ? "Nothing changes." : m->campaign_active && m->run_active ? "Every setting but video back to its default."
                                                                 : "Every setting back to its default.";
    c.extra = restore ? "Your saved game stays." : NULL;
    card_draw(p, &c);
    footer(p, hints_choose, 3, NULL, 0);
}

/* 768x480 WIDE live test (menu.h menu_wide_test_step): drawn by main.c in the 768x480 mode, centred in its frame. */
static void page_wide_test(page_t *p, const menu_t *m) {
    begin(p, "768x480 TEST", 0, 0);
    list_row(p, 0, "ACCEPT CHANGES", NULL, m->wide_choice == 0);
    list_row(p, 1, "CANCEL", NULL, m->wide_choice == 1);
    char note[160];
    const uint64_t left_ms = p->info->now < m->wide_deadline ? m->wide_deadline - p->info->now : 0;
    snprintf(note, sizeof(note), "If you can read this, press UP then %s. Otherwise do nothing: it goes back to 640x480 in %u s.", mw_keyboard_keys() ? "ENTER" : "A", (unsigned)((left_ms + 999) / 1000));
    card_t c = { 0 };
    c.name = "TESTING 768x480";
    c.note = note;
    c.extra_title = "EXPERIMENTAL";
    c.extra = "May blank the screen. 2X anti-aliasing is forced off.";
    card_draw(p, &c);
    footer(p, hints_choose, 3, NULL, 0);
}

/* The first start: which controls do you have (menu.c PAGE_SCHEME_ASK), then, for DUAL STICK, the adapter warning (PAGE_SCHEME_WARN). Platform UI, not OpenCE. */
static void page_scheme_ask(page_t *p, const menu_t *m) {
    static const char *const notes[CONTROLS_SCHEMES] = {
        "The stick moves, the D-pad looks, the face buttons act. One stick is enough.",
        "The face buttons move, the stick looks, the D-pad acts. One stick is enough. The default.",
        "Left stick moves, right stick looks. Needs a PantherDC or a USB4Maple adapter.",
        "A keyboard and a mouse."
    };
    begin(p, "CONTROLS", 0, 0);
    const char *names[CONTROLS_SCHEMES];
    list_item_t items[CONTROLS_SCHEMES];
    for (int i = 0; i < CONTROLS_SCHEMES; i++) { names[i] = controls_scheme_name(i); items[i] = (list_item_t){ names[i], NULL, 0, 0 }; }
    list_rows(p, items, CONTROLS_SCHEMES, m->scheme_row);
    card_t c = { 0 };
    const int row = m->scheme_row < 0 ? 0 : m->scheme_row >= CONTROLS_SCHEMES ? CONTROLS_SCHEMES - 1 : m->scheme_row;
    c.name = names[row];
    c.note = notes[row];
    c.extra_title = "WHICH CONTROLS DO YOU HAVE?";
    c.extra = "CONTROLS in the menu changes it later.";
    card_draw(p, &c);
    footer(p, hints_select, 2, NULL, 0);
}

/* The first start's second question (menu.c PAGE_THEME_ASK): the whole page draws in the highlighted row. Platform UI, not OpenCE. */
static void page_theme_ask(page_t *p, const menu_t *m) {
    static const char *const notes[2] = { "Amber bars on dark glass.", "White text and thin lines." };
    const int row = m->theme_row != 0;
    begin(p, "THEME", 0, 0);
    for (int i = 0; i < 2; i++) list_row(p, i, theme_names[i], NULL, i == row);
    card_t c = { 0 };
    c.name = theme_names[row];
    c.note = notes[row];
    c.extra_title = "WHICH THEME DO YOU WANT?";
    c.extra = "SETTINGS changes it later.";
    card_draw(p, &c);
    footer(p, hints_select, 2, NULL, 0);
}

/* The first start's third question (menu.c PAGE_EXPERIENCE; Cortana's layout, her texts 2026-11-02): rows = VIDEO_PRESET_*, drawn in the chosen theme. Platform UI, not OpenCE. */
static void page_experience(page_t *p, const menu_t *m) {
    static const char *const names[VIDEO_PRESETS] = { "PERFORMANCE", "BALANCED", "FIDELITY", "XTREME" };
    static const char *const notes[VIDEO_PRESETS] = {
        "For players who prefer to have the smoothest possible gameplay at the expense of fancier graphical effects.",
        "The de facto balance between performance and fidelity. More aggressive dynamic performance calculations try to keep the framerate up when things get tense.",
        "Some gamers just want the best possible image quality while still having a playable game and this is the setting for graphics snobs who want to see what the Dreamcast is capable of.",
        "If you're crazy, turn everything up to 11 to see what the Dreamcast could really do... but we highly recommend 320x240 mode to get the most out of this mode. We are not responsible if your Dreamcast catches fire in 640x480." };
    const mw_sink_t *s = p->s;
    const int row = m->experience_row < 0 ? 0 : m->experience_row >= VIDEO_PRESETS ? VIDEO_PRESETS - 1 : m->experience_row;
    begin(p, "EXPERIENCE", 0, 0);
    const int top = p->card_top;
    for (int i = 0; i < VIDEO_PRESETS; i++) list_row(p, i, names[i], NULL, i == row);
    mw_text_fit(s, MW_FONT_SMALL, CARD_X, top + 26, "WHAT KIND OF EXPERIENCE DO YOU WANT?", MW_MUTE, CARD_W, 100, 80, 0);
    mw_wrap(s, MW_FONT_ITEM, CARD_X + 1, top + 53, names[row], MW_HEAD, CARD_W, 22, 2, MD_ROW_SCALE);
    int y = top + 84;
    y += mw_wrap_fit(s, MW_FONT_SMALL, CARD_X, y, notes[row], MW_BODY, CARD_W, 20, CARD_BOTTOM - 90, 100, 85);
    const int rule = y - 8;
    s->rect(s->user, CARD_X, rule, CARD_W, 1, mw_theme->rules ? 0x5a96a5b2u : MW_RULE);
    mw_wrap(s, MW_FONT_SMALL, CARD_X, rule + 24, "You can change or tweak your graphics settings at any time after.", MW_MUTE, CARD_W, 20, 3, 100);
    footer(p, hints_select, 2, NULL, 0);
}

static void page_scheme_warn(page_t *p, const menu_t *m) {
    begin(p, "DUAL STICK", 0, 0);
    list_row(p, 0, "KEEP DUAL STICK", NULL, m->scheme_warn_choice == 0);
    list_row(p, 1, "CHOOSE ANOTHER", NULL, m->scheme_warn_choice == 1);
    card_t c = { 0 };
    c.name = m->scheme_warn_choice ? "CHOOSE ANOTHER" : "KEEP DUAL STICK";
    c.note = m->scheme_warn_choice ? "Back to the list of controls." : "You have the adapter. DUAL STICK is kept.";
    c.extra_title = "NEEDS A PANTHERDC OR A USB4MAPLE ADAPTER";
    c.extra = "DUAL STICK: the second stick looks. Needs a PantherDC or USB4Maple adapter.";
    card_draw(p, &c);
    footer(p, hints_choose, 3, NULL, 0);
}

static void page_help(page_t *p, const menu_t *m) {
    const mw_sink_t *s = p->s;
    begin(p, "HELP", 0, 1);
    const int lines = menu_help_lines(m->help), top = 160;
    int line = 0;
    for (const char *t = m->help; *t && line < m->help_scroll + MENU_HELP_VISIBLE;) {
        char buffer[MENU_HELP_COLUMNS + 1];
        t = menu_help_line(t, buffer);
        if (line >= m->help_scroll) s->text(s->user, MW_FONT_SMALL, LIST_X, top + (line - m->help_scroll) * 20, buffer, MW_BODY, 100);
        line++;
    }
    mw_scrollbar_t bar;
    mw_scrollbar_layout(&bar, CARD_R, top - 12, MENU_HELP_VISIBLE * 20 - 6, m->help_scroll, MENU_HELP_VISIBLE, lines);
    mw_scrollbar_draw(s, &bar);
    static const mw_hint_t scroll[3] = { { MW_BTN_UPDOWN, "SCROLL" }, { MW_BTN_A, "CONTINUE" }, { MW_BTN_B, "CONTINUE" } };
    static const mw_hint_t plain[2] = { { MW_BTN_A, "CONTINUE" }, { MW_BTN_B, "CONTINUE" } };
    footer(p, lines > MENU_HELP_VISIBLE ? scroll : plain, lines > MENU_HELP_VISIBLE ? 3 : 2, NULL, 0);
}

static void page_guide(page_t *p, const menu_t *m) {
    const mw_sink_t *s = p->s;
    char title[64];
    snprintf(title, sizeof(title), "BUTTON GUIDE");
    begin(p, title, 0, 1);
    s->text(s->user, MW_FONT_SMALL, LIST_X, 144, controls_scheme_name(m->controls.scheme), MW_MUTE, 100);
    const controls_map_t *map = &m->controls.maps[m->controls.scheme];
    const int col_w = 180;   /* three columns of six: the name, and its binding under it (bindings run to 170 px) */
    for (int a = 0; a < ACT_COUNT; a++) {
        char binding[64];
        int col = a / 6, base = 178 + (a % 6) * 38, x = LIST_X + col * (col_w + 12);
        controls_binding_text(map, a, binding, sizeof(binding));
        const int shared = (a == ACT_CROUCH || a == ACT_SWITCH_WEAPON) && controls_actions_share_input(map, ACT_CROUCH, ACT_SWITCH_WEAPON);   /* one button, tap crouch / hold swap (controls.h CONTROLS_TAP_TIME) */
        if (shared && strlen(binding) + 8 < sizeof(binding)) strcat(binding, a == ACT_CROUCH ? " (TAP)" : " (HOLD)");
        mw_text_fit(s, MW_FONT_ITEM, x, base, controls_action_name(a), MW_ITEM, col_w, MD_ROW_SCALE, 72, 0);
        mw_text_fit(s, MW_FONT_SMALL, x, base + 16, binding, MW_VALUE, col_w, 100, 80, 0);
    }
    mw_text_fit(s, MW_FONT_SMALL, LIST_X + 2 * (col_w + 12), 178 + 5 * 38 + 16, m->controls.scheme == SCHEME_KEY_MOUSE ? "ESC: pause  mouse: aim" : "START: pause", MW_MUTE, col_w, 100, 80, 0);
    {   /* FIREFIGHT's bot chat (src/firefight_chat.h, a Halo: DCE extra): the wheel's input in this scheme, as the game finds it (the first free D-pad direction, else START held) */
        char hint[24], wheel[48];
        ffc_wheel_hint_text(map, hint, sizeof(hint));
        if (m->controls.scheme == SCHEME_KEY_MOUSE) snprintf(wheel, sizeof(wheel), "chat: T or ENTER");
        else snprintf(wheel, sizeof(wheel), "chat wheel: %s", hint);
        mw_text_fit(s, MW_FONT_SMALL, LIST_X + 2 * (col_w + 12), 178 + 5 * 38, wheel, MW_MUTE, col_w, 100, 70, 0);
    }
    static const mw_hint_t back[1] = { { MW_BTN_B, "BACK" } };
    footer(p, back, 1, NULL, 0);
}

/* PRESS START breathes: 0 .. 80 in steps of 10 (a step a redraw: the page is drawn when something changed, main.c menu_cache.c) */
static unsigned title_pulse(uint64_t now) {
    const unsigned pulse = (unsigned)((now / 8) % 160), q = pulse > 80 ? 160 - pulse : pulse;
    return q / 10 * 10;
}

unsigned menu_draw_time_key(const menu_t *m, uint64_t now) {
    if (m->page == PAGE_TITLE) return title_pulse(now) / 10;
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
    if ((m->page == PAGE_MP || menu_mp_net_page(m->page)) && net_blinks(&m->mp_net)) return 1u + (unsigned)((now / NET_BLINK_MS) & 1u);   /* the dot blinks: 2 redraws a second */
#endif
    if (m->page == PAGE_WIDE_TEST) return now < m->wide_deadline ? (unsigned)((m->wide_deadline - now + 999) / 1000) : 0;   /* the seconds the page shows */
    if (m->page == PAGE_VIDEO && m->video_tab >= 0 && m->video_tab < VIDEO_TABS_ALL && m->video_row >= 0 && m->video_row < VIDEO_TAB_MAX_ROWS) {   /* a DYNAMIC row's pips move: redraw when its level changes */
        const video_row_id_t r = video_tab_rows[m->video_tab][m->video_row];
        if ((r == VROW_DRAW_DISTANCE && video_draw_dynamic(m->video.draw_distance)) || (r == VROW_OBJECT_DETAIL && video_object_dynamic(m->video.object_detail)))
            return 1u + (unsigned)pip_level_dynamic((uint32_t)now, 4);
    }
    return 0;
}

static void page_title(page_t *p) {
    const mw_sink_t *s = p->s;
    p->pulse = glow(p->info->now);
    const unsigned q = title_pulse(p->info->now);
    unsigned r = 150 + q, g = 170 + q, b = 175 + q;
    s->text(s->user, MW_FONT_ITEM, 64, 321, mw_keyboard_keys() ? "PRESS ENTER" : "PRESS START", 0xff000000u | (r > 255 ? 255 : r) << 16 | (g > 255 ? 255 : g) << 8 | (b > 255 ? 255 : b), 100);
    footer(p, NULL, 0, "HALO: DREAMCAST EVOLVED", 1);
}

/* ---- VIDEO: five tabs; the value arrays above give each row's name, value and note; the chips list every choice of the rows that have few */
/* "< HIGH >" -> "HIGH" (a toggle's "ON" stays) */
static const char *plain(const char *v, char *out, size_t cap) {
    size_t n = strlen(v);
    if (n >= 4 && v[0] == '<' && v[1] == ' ') { v += 2; n -= 4; }
    if (n >= cap) n = cap - 1;
    memcpy(out, v, n);
    out[n] = 0;
    return out;
}

#define VIDEO_CHIPS 10
typedef struct { char text[VIDEO_CHIPS][20]; const char *chip[VIDEO_CHIPS]; int count, current; } chips_t;

static void chips_from(chips_t *c, const char *const *names, int count, int current) {
    c->count = count > VIDEO_CHIPS ? VIDEO_CHIPS : count;
    for (int i = 0; i < c->count; i++) { plain(names[i], c->text[i], sizeof(c->text[i])); c->chip[i] = c->text[i]; }
    c->current = current;
}

static void chips_distance(chips_t *c, const float *values, int count, int current, const char *zero) {
    c->count = count > VIDEO_CHIPS ? VIDEO_CHIPS : count;
    for (int i = 0; i < c->count; i++) {
        if (values[i] <= 0.0f) snprintf(c->text[i], sizeof(c->text[i]), "%s", zero);
        else snprintf(c->text[i], sizeof(c->text[i]), "%d", metres(values[i]));
        c->chip[i] = c->text[i];
    }
    c->current = current;
}

/* The choices of one row as chips; count 0: the row has too many (DRAW DISTANCE, SHADOWS, REFLECTION DISTANCE) or none. */
static void video_chips(const video_t *v, video_row_id_t id, chips_t *c, int quality) {
    static const char *const off_on[2] = { "OFF", "ON" };
    static const char *const sizes[VIDEO_RES_COUNT] = { "320x240", "640x480", "768x480 EXP" };
    static const char *const particles[VIDEO_PARTICLE_COUNT] = { "32", "64", "128", "256" };
    static const char *const aa[2] = { "OFF", "2X" };
    const char *wall[VIDEO_WALL_COUNT];
    c->count = 0; c->current = -1;
    switch (id) {
        case VROW_QUALITY: chips_from(c, presets, 4, quality < 4 ? quality : -1); break;
        case VROW_WIDESCREEN: {   /* 768x480 has no 4:3 chip */
            const int first = v->res_index == VIDEO_RES_WIDE ? VIDEO_SHAPE_1610 : VIDEO_SHAPE_43;
            chips_from(c, video_shape_names + first, VIDEO_SHAPE_COUNT - first, (v->widescreen < first ? first : v->widescreen) - first);
            break;
        }
        case VROW_RESOLUTION: chips_from(c, sizes, VIDEO_RES_COUNT, v->res_index); break;
        case VROW_FRAME_RATE: { static const char *const fps[VIDEO_FPS_COUNT] = { "30 CAP", "UNCAPPED" }; chips_from(c, fps, VIDEO_FPS_COUNT, v->frame_rate); break; }
        case VROW_HUD_MARGIN: chips_from(c, margins, 4, v->hud_margin); break;
        case VROW_DETAIL_DISTANCE: chips_distance(c, video_detail_distance, VIDEO_DETAIL_DISTANCE_COUNT, v->detail_distance, "OFF"); break;
        case VROW_BUMP: chips_distance(c, video_bump_distance, VIDEO_BUMP_DISTANCE_COUNT, v->bump_distance, "OFF"); break;
        case VROW_OBJECT_DISTANCE: chips_distance(c, video_object_distance, VIDEO_OBJECT_DISTANCE_COUNT, v->object_distance, "FAR"); break;
        case VROW_FAR_PROPS: chips_from(c, off_on, 2, !!v->far_props); break;
        case VROW_OBJECT_DETAIL: {   /* in video_object_order (the strings are by stored value) */
            const char *names[VIDEO_OBJECT_DETAIL_LEVELS];
            for (int i = 0; i < VIDEO_OBJECT_DETAIL_LEVELS; i++) names[i] = object_levels[video_object_order[i]];
            chips_from(c, names, VIDEO_OBJECT_DETAIL_LEVELS, -1);
            for (int i = 0; i < VIDEO_OBJECT_DETAIL_LEVELS; i++) if (video_object_order[i] == v->object_detail) c->current = i;
            break;
        }
        case VROW_CUTSCENE_DETAIL: chips_from(c, levels, 4, v->cutscene_detail); break;
        case VROW_OBJECT_LIGHTING: chips_from(c, lighting, VIDEO_LIGHTING_COUNT, v->object_lighting); break;
        case VROW_ARMOUR_DETAIL: chips_from(c, off_on, 2, !!v->armour_detail); break;
        case VROW_FLASHLIGHT: chips_from(c, off_on, 2, !!v->flash_objects); break;
        case VROW_FLASHLIGHT_SENS: { static const char *const sens[VIDEO_FLASH_SENS_COUNT] = { "50%", "75%", "100%", "125%", "150%", "200%" }; chips_from(c, sens, VIDEO_FLASH_SENS_COUNT, v->flash_sens); break; }
        case VROW_OBJECT_SHADOWS: {   /* the seven values of the menu in video_shadow_order; the names never fit the card, the list needs them to choose its layout */
            const char *names[VIDEO_SHADOW_MENU];
            const int kept = video_shadow_kept[v->object_shadows < 0 ? 0 : v->object_shadows >= VIDEO_SHADOW_COUNT ? VIDEO_SHADOW_COUNT - 1 : v->object_shadows];
            for (int i = 0; i < VIDEO_SHADOW_MENU; i++) names[i] = shadow_names[video_shadow_order[i]];
            chips_from(c, names, VIDEO_SHADOW_MENU, -1);
            for (int i = 0; i < VIDEO_SHADOW_MENU; i++) if (video_shadow_order[i] == kept) c->current = i;
            break;
        }
        case VROW_WALL_REFLECTIONS:   /* in the order LEFT / RIGHT cycles them (menu.h video_wall_order); the strings are by stored value */
            for (int i = 0; i < VIDEO_WALL_COUNT; i++) wall[i] = wall_levels[video_wall_order[i]];
            chips_from(c, wall, VIDEO_WALL_COUNT, -1);
            for (int i = 0; i < VIDEO_WALL_COUNT; i++) if (video_wall_order[i] == v->reflection_environment) c->current = i;
            break;
        case VROW_VEHICLE_REFLECTIONS: chips_from(c, vehicle_levels, 4, v->reflection_vehicles); break;
        case VROW_ARMOUR_REFLECTIONS: chips_from(c, shine_levels, 4, v->reflection_armour); break;
        case VROW_PARTICLES: chips_from(c, particles, VIDEO_PARTICLE_COUNT, v->particles); break;
        case VROW_VEHICLE_PARTICLES: {
            static const char *const veh[VIDEO_VEHICLE_PARTICLE_COUNT] = { "25", "40", "50", "60", "70", "80", "90", "100" };
            chips_from(c, veh, VIDEO_VEHICLE_PARTICLE_COUNT, v->vehicle_particles);
            break;
        }
        case VROW_ANTI_ALIASING: chips_from(c, aa, 2, v->anti_aliasing == VIDEO_AA_2X); break;
        default: break;
    }
}

const char *menu_draw_video_note(const menu_t *m, int tab, int row) {
    const char *label, *note = "";
    char value[40];
    video_row_text(m, video_tab_rows[tab][row], &label, value, sizeof(value), &note);
    return note;
}

static const mw_hint_t hints_video[4] = { { MW_BTN_L, "TAB" }, { MW_BTN_R, "TAB" }, { MW_BTN_LEFTRIGHT, "ADJUST" }, { MW_BTN_B, "BACK" } };

static void page_video(page_t *p, const menu_t *m) {
    static const char *const tab_names[VIDEO_TABS_ALL] = { "DISPLAY", "DISTANCE", "CHARACTERS + OBJECTS", "SHINE", "EFFECTS", "INFO", "RENDER", "COMPARE", "TOOLS" };
    const int tab = m->video_tab, rows = video_tab_row_count[tab];
    const int first = tab >= VIDEO_TABS ? VIDEO_TABS : 0;   /* PAGE_DEBUG: the same page over its own tabs */
    begin(p, first ? "DEBUG" : "VIDEO", 1, 0);
    s_tab_tight = 1;
    mw_draw_tabs(p->s, tab_names + first, first ? VIDEO_TABS_ALL - VIDEO_TABS : VIDEO_TABS, tab - first, LIST_X + 5, CARD_R, TAB_BASE, NULL, NULL);
    s_tab_tight = 0;
    card_t c = { 0 };
    chips_t chips = { { { 0 } }, { NULL }, 0, -1 };
    char current[40] = "";
    const char *picked_note = "";
    list_item_t items[LIST_ROWS_MAX];
    char shown[LIST_ROWS_MAX][40];
    const int quality = video_preset_match(&m->video, m->campaign_active);
    for (int r = 0; r < rows; r++) {
        const char *label, *note;
        char value[40];
        chips_t row_chips = { { { 0 } }, { NULL }, 0, -1 };
        video_row_text(m, video_tab_rows[tab][r], &label, value, sizeof(value), &note);
        plain(value, shown[r], sizeof(shown[r]));
        const video_row_id_t row_id = video_tab_rows[tab][r];
        const int locked = (m->campaign_active && row_id == VROW_RESOLUTION) ||   /* greyed: nothing changes it in a running game */
                           (m->video.res_index == VIDEO_RES_WIDE && row_id == VROW_ANTI_ALIASING);   /* ... or 2X anti-aliasing at 768x480 */
        video_chips(&m->video, row_id, &row_chips, quality);
        if (row_id == VROW_DEBUG_INFO) chips_from(&row_chips, debug_options, DEBUG_INFO_TIERS, m->debug_info);
        items[r] = (list_item_t){ label, shown[r], two_line_value(p->s, label, row_chips.chip, row_chips.count, shown[r]), locked };
        if (r == m->video_row) {
            c.name = label; picked_note = note;
            snprintf(current, sizeof(current), "%.39s", shown[r]);
            chips = row_chips;
            for (int i = 0; i < chips.count; i++) chips.chip[i] = chips.text[i];   /* the pointers of the copy */
            c.adjustable = value[0] != 0 && !locked;
            if (locked || row_id == VROW_OBJECT_SHADOWS) chips.count = 0;   /* no chips on the card for OBJECT SHADOWS: its seven names fill rows, two rows of chips push the credit line out of the card (the list row still uses the names) */
        }
    }
    list_rows(p, items, rows, m->video_row);
    c.value = current[0] ? current : NULL;
    c.note = picked_note;
    if (chips.count > 1) { c.options = chips.chip; c.option_count = chips.count; c.option_current = chips.current; }
    video_cost_t cost;
    const video_row_id_t picked = video_tab_rows[tab][m->video_row];
    if (!(m->campaign_active && picked == VROW_RESOLUTION) && video_cost_animate(&m->video, picked, (uint32_t)p->info->now, &cost)) c.cost = &cost;   /* DYNAMIC rows animate their CPU / GPU pips (video_costs.h) */   /* a locked row shows none */
    if (video_tab_rows[tab][m->video_row] == VROW_CAMPAIGN_FOV) { c.slider_max = VIDEO_FOV_MAX - VIDEO_FOV_MIN; c.slider_value = m->video.campaign_fov - VIDEO_FOV_MIN; }
    if (video_tab_rows[tab][m->video_row] == VROW_SHADER_WATER) { c.slider_max = VIDEO_WATER_RIPPLE_STEPS; c.slider_value = m->video.shader_water; }
    if (video_tab_rows[tab][m->video_row] == VROW_AGE) { c.slider_max = VIDEO_AGE_MAX; c.slider_value = m->video.age; }   /* AGE: a number slider, no chips */
    c.status = p->info->saved_ok ? "Saved to VMU." : "No VMU: settings not saved.";
    if (m->video_notice[0]) { c.extra_title = "XTREME NOT APPLIED"; c.extra = m->video_notice; }
    card_draw(p, &c);
    footer(p, hints_video, 4, NULL, 0);
}

/* ---- REMAP: the actions as a window of nine rows with a progress bar; the card holds the two slots */
static void binding_name(const controls_binding_t *b, char *name, size_t cap) {
    if (!b->input) snprintf(name, cap, "-");
    else if (b->modifier) {
        char a[20], c[20];
        controls_input_name(b->input, a, sizeof(a)); controls_input_name(b->modifier, c, sizeof(c));
        snprintf(name, cap, "%s+%s", a, c);
    } else controls_input_name(b->input, name, cap);
}

#define REMAP_VISIBLE 9
#define REMAP_PITCH 26
static void page_remap(page_t *p, const menu_t *m) {
    const mw_sink_t *s = p->s;
    begin(p, "REMAP", 0, 0);
    p->pitch = REMAP_PITCH;
    mw_text_fit(s, MW_FONT_SMALL, LIST_X + p->header_w + 12, HEADER_BASE, controls_scheme_name(m->controls.scheme), MW_MUTE, LIST_X + LIST_W + 14 - 8 - (LIST_X + p->header_w + 12), 100, 70, 0);   /* beside the header, inside the panel */
    const int first = mw_window_first(m->remap_row, REMAP_VISIBLE, REMAP_ROWS);
    for (int k = 0; k < REMAP_VISIBLE && first + k < REMAP_ROWS; k++) {
        const int row = first + k;
        list_row(p, k, row == ACT_COUNT ? "RESTORE THIS SCHEME" : controls_action_name(row), NULL, row == m->remap_row);
    }
    mw_scrollbar_t bar;
    mw_scrollbar_layout(&bar, LIST_X + LIST_W + 4, p->list_top - 18, REMAP_VISIBLE * REMAP_PITCH - 4, first, REMAP_VISIBLE, REMAP_ROWS);
    mw_scrollbar_draw(s, &bar);
    const int top = p->card_top;
    s->text(s->user, MW_FONT_SMALL, CARD_X, top + 26, "ACTION", MW_MUTE, 100);
    if (m->remap_row == ACT_COUNT) {
        mw_wrap(s, MW_FONT_ITEM, CARD_X, top + 54, "RESTORE THIS SCHEME", MW_HEAD, CARD_W, 22, 2, 100);
        mw_wrap(s, MW_FONT_SMALL, CARD_X, top + 100, "Put every button of this scheme back to its default.", MW_BODY, CARD_W, 16, 3, 100);
    } else {
        mw_text_fit(s, MW_FONT_ITEM, CARD_X, top + 54, controls_action_name(m->remap_row), MW_HEAD, CARD_W, 100, 75, 0);
        const controls_map_t *map = &m->controls.maps[m->controls.scheme];
        for (int slot = 0; slot < CONTROLS_SLOTS; slot++) {
            char name[40];
            const int active = slot == m->remap_slot, y = top + 100 + slot * 58;
            binding_name(&map->slot[m->remap_row][slot], name, sizeof(name));
            s->rect(s->user, CARD_X, y - 18, CARD_W, 42, active ? (0x4du << 24) | MW_ACCENT_RGB : 0x403c5a73u);
            char label[8];
            snprintf(label, sizeof(label), "SLOT %d", slot + 1);
            s->text(s->user, MW_FONT_SMALL, CARD_X + 10, y - 2, label, MW_MUTE, 100);
            mw_text_fit(s, MW_FONT_ITEM, CARD_X + 10, y + 17, name, active ? MW_WHITE : MW_BODY, CARD_W - 20 - (active ? 36 : 0), 100, 75, 0);
            if (active) { mw_chevron(s, CARD_R - 26, y - 2, 10, MW_LEFT, MW_ACCENT); mw_chevron(s, CARD_R - 14, y - 2, 10, MW_RIGHT, MW_ACCENT); }
        }
        if (m->remap_capture) mw_wrap(s, MW_FONT_SMALL, CARD_X, top + 240, "PRESS THE NEW BUTTON, KEY OR MOUSE ...  START / ESC: CLEAR", MW_WARN, CARD_W, 16, 3, 100);
        else mw_wrap(s, MW_FONT_SMALL, CARD_X, top + 240, mw_keyboard_keys() ? "LEFT / RIGHT: slot 1 or 2. ENTER: change it, then press the new button." : "LEFT / RIGHT: slot 1 or 2. A: change it, then press the new button.", MW_BODY, CARD_W, 16, 3, 100);
    }
    static const mw_hint_t hints[3] = { { MW_BTN_UPDOWN, "ACTION" }, { MW_BTN_A, "CHANGE" }, { MW_BTN_B, "BACK" } };
    footer(p, hints, m->remap_capture ? 0 : 3, m->remap_capture ? "WAITING FOR AN INPUT" : NULL, 0);
}

/* DISCOGRAPHY (a Halo: DCE extra): PLAY ALL and the albums, an album's tracks, the player (src/discography.h, discog_player.h). The track's title is shown exactly as
 * the table spells it; a subtitle is the second line of its list row and the first words of the player's note. */
static void page_discog(page_t *p, const menu_t *m) {
    static const char *const buttons[DG_BUTTONS] = { "BACK", "PLAY / PAUSE", "NEXT", "LOOP 1", "LOOP ALL" };
    static const mw_hint_t hints_player[3] = { { MW_BTN_LEFTRIGHT, "BUTTON" }, { MW_BTN_A, "PRESS" }, { MW_BTN_B, "BACK" } };
    const discog_player_t *dp = &m->dg_player;
    int rows[DISCOG_ALBUMS + 1], flats[DISCOG_MAX_TRACKS];
    card_t c = { 0 };
    if (m->dg_view == DG_VIEW_PLAYER && discog_track(dp->flat)) {
        const discog_track_t *tr = discog_track(dp->flat);
        int album, track;
        discog_unflat(dp->flat, &album, &track);
        char note[200], now[16], total[16];
        discog_time_text(dp->pos_ms, now, sizeof(now));
        discog_time_text(dp->len_ms, total, sizeof(total));
        snprintf(note, sizeof(note), "%s / %s. %s%s%s. %s%s", now, total, tr->subtitle, tr->subtitle[0] ? ". " : "", discog_albums[album].name,
                 dp->paused ? "Paused" : "Playing", dp->loop == DP_LOOP_ONE ? ". Loop 1." : dp->loop == DP_LOOP_ALL ? ". Loop all." : "");
        begin(p, discog_albums[album].name, 0, 0);
        list_row(p, 0, tr->title, NULL, 1);
        c.name = tr->title;
        c.value = discog_artist(dp->flat);
        c.options = buttons;
        c.option_count = DG_BUTTONS;
        c.option_current = m->dg_button;
        c.note = note;
        card_draw(p, &c);
        footer(p, hints_player, 3, NULL, 0);
        return;
    }
    if (m->dg_view == DG_VIEW_ALBUM) {
        const int n = dp_album_rows(m->dg_present, m->dg_album, flats);
        list_item_t items[DISCOG_MAX_TRACKS] = { { 0 } };
        char length[DISCOG_MAX_TRACKS][16];
        begin(p, discog_albums[m->dg_album].name, 0, 0);
        for (int i = 0; i < n; i++) {
            const discog_track_t *tr = discog_track(flats[i]);
            discog_time_text(m->dg_length_ms[flats[i]], length[i], sizeof(length[i]));
            items[i] = (list_item_t){ tr->title, tr->subtitle[0] ? tr->subtitle : length[i], tr->subtitle[0] != 0, tr->subtitle[0] ? 0 : LIST_KEEP_VALUE };   /* a time is squeezed in beside a long title, never dropped */
        }
        const int sel = m->dg_row >= 0 && m->dg_row < n ? m->dg_row : 0;
        list_rows(p, items, n, sel);
        if (n) {
            const discog_track_t *tr = discog_track(flats[sel]);
            c.name = tr->title;
            c.value = discog_artist(flats[sel]);
            c.note = tr->subtitle[0] ? tr->subtitle : "Press A to play it.";
        }
        card_draw(p, &c);
        footer(p, hints_select, 2, NULL, 0);
        return;
    }
    const int n = dp_list_rows(m->dg_present, rows);
    list_item_t items[DISCOG_ALBUMS + 1] = { { 0 } };
    begin(p, "DISCOGRAPHY", 0, 0);
    for (int i = 0; i < n; i++) items[i] = (list_item_t){ rows[i] < 0 ? "PLAY ALL" : discog_albums[rows[i]].name, NULL, 0, 0 };
    const int row = m->dg_row >= 0 && m->dg_row < n ? m->dg_row : 0;
    list_rows(p, items, n, row);
    if (n) {
        if (rows[row] < 0) {
            c.name = "PLAY ALL";
            c.note = "Every album, back to back.";
        } else {
            static char note[64];
            const int count = dp_album_rows(m->dg_present, rows[row], flats);
            snprintf(note, sizeof(note), "%d track%s. Press A to see them.", count, count == 1 ? "" : "s");
            c.name = discog_albums[rows[row]].name;
            c.value = discog_albums[rows[row]].artist[0] ? discog_albums[rows[row]].artist : NULL;
            c.note = note;
        }
    }
    card_draw(p, &c);
    footer(p, hints_select, 2, NULL, 0);
}

/* FIREFIGHT's CODEX (a Halo: DCE extra): the three bots of src/firefight_bots.h (the text is the data table, docs/archive/firefight/FIREFIGHT_BOTS.md is the same). The list names each bot with its armour colour chip;
 * the card shows the highlighted bot: name, full name, age, then the fields and the backstory, wrapped, scrolled by LEFT / RIGHT (L / R a page) with a scrollbar. Flat quads and the menu font only.
 * The wrap is measured here (the font's widths), so the limit of the scroll is set for menu.c (menu_codex_max_scroll) each frame. */

static void page_ff_codex(page_t *p, const menu_t *m) {
    const mw_sink_t *s = p->s;
    const int bot = m->ff_codex_row >= 0 && m->ff_codex_row < FFB_BOTS ? m->ff_codex_row : 0;
    const ffb_person_t *who = &ffb_people[bot];
    begin(p, "CODEX", 0, 0);
    for (int i = 0; i < FFB_BOTS; i++) {
        list_row(p, i, ffb_people[i].name, ffb_people[i].colour, i == bot);
        const int base = p->list_top + i * p->pitch;
        s->rect(s->user, LIST_X - 4, base - 12, 6, 14, ffb_people[i].argb);   /* the armour colour chip */
    }
    const int top = p->card_top, x = CARD_X, right = CARD_R;
    s->rect(s->user, x, top + 14, 14, 14, who->argb);
    mw_text_fit(s, MW_FONT_HEADER, x + 22, top + 30, who->name, MW_HEAD, CARD_W - 120, 100, 80, 0);
    char head[96];
    snprintf(head, sizeof(head), "%s   AGE %d", who->full, who->age);
    mw_text_fit(s, MW_FONT_SMALL, x, top + 52, head, MW_BODY, CARD_W, 100, 70, 0);
    s->rect(s->user, x, top + 60, CARD_W, 1, MW_RULE);

    /* the scrolling part: field titles and wrapped bodies */
    codex_line_t lines[CODEX_LINES_MAX];
    int count = 0;
    struct { const char *title, *text; } fields[] = {
        { "RANK AND ROLE", who->rank_role }, { "HOMETOWN", who->hometown }, { "RELATIONSHIP", who->relationship }, { "DRIVING", who->driving },
        { "SAYING", who->saying }, { "IN A FIGHT", who->fight_tell }, { "BACKSTORY", who->backstory }, { "NAMESAKE", who->namesake },
    };
    for (unsigned f = 0; f < sizeof(fields) / sizeof(fields[0]) && count < CODEX_LINES_MAX - 1; f++) {
        lines[count++] = (codex_line_t){ fields[f].title, (int)strlen(fields[f].title), 1 };
        count = codex_wrap(s, fields[f].text, CARD_W - 16, lines, count, CODEX_LINES_MAX);
    }
    const int pitch = 16, first_y = top + 80, last_y = CARD_BOTTOM - 10;
    const int visible = (last_y - first_y) / pitch + 1;
    menu_codex_max_scroll = count > visible ? count - visible : 0;
    int scroll = m->ff_codex_scroll < 0 ? 0 : m->ff_codex_scroll > menu_codex_max_scroll ? menu_codex_max_scroll : m->ff_codex_scroll;
    for (int i = 0; i < visible && scroll + i < count; i++) {
        const codex_line_t *l = &lines[scroll + i];
        char buf[96];
        const int n = l->length < (int)sizeof(buf) - 1 ? l->length : (int)sizeof(buf) - 1;
        memcpy(buf, l->text, (size_t)n);
        buf[n] = 0;
        s->text(s->user, MW_FONT_SMALL, x + (l->kind ? 0 : 8), first_y + i * pitch, buf, l->kind ? MW_MUTE : MW_WHITE, 100);
    }
    if (count > visible) {
        mw_scrollbar_t bar;
        mw_scrollbar_layout(&bar, right + 4, first_y - 12, last_y - first_y + 8, scroll, visible, count);
        mw_scrollbar_draw(s, &bar);
    }
    static const mw_hint_t hints[3] = { { MW_BTN_UPDOWN, "BOT" }, { MW_BTN_LEFTRIGHT, "SCROLL" }, { MW_BTN_B, "BACK" } };
    footer(p, hints, 3, NULL, 0);
}

/* ---- the failed-load pop-up (her order 2026-10-25: the a30_a "Out of RAM" footer line was cut; "make it a pop-up error where OK is displayed to go away"). The page behind is dimmed, the card is
 * centred on the 640 x 480 menu (the menus always draw at 640, WIDE centres them), the text is wrapped over as many lines as it needs (shrunk to 70 % before the 8th line, then cut at a whole word:
 * never "..."), and the OK button is lit. */
#define POPUP_W 440
#define POPUP_PAD 24
void menu_draw_load_error(const mw_sink_t *s, const char *text) {
    if (!text || !text[0]) return;
    const int x = (640 - POPUP_W) / 2, tx = x + POPUP_PAD, tw_ = POPUP_W - 2 * POPUP_PAD;
    int pct = 100;
    while (pct > 70 && mw_wrap_lines(s, MW_FONT_SMALL, text, tw_, pct) > MD_POPUP_LINES) pct -= 5;
    int lines = mw_wrap_lines(s, MW_FONT_SMALL, text, tw_, pct);
    if (lines > MD_POPUP_LINES) lines = MD_POPUP_LINES;
    if (lines < 1) lines = 1;
    const int lead = 16, title_h = 52, button_h = 30;
    const int h = title_h + lines * lead + 20 + button_h + 22;
    const int y = (480 - h) / 2;
    s->rect(s->user, 0, 0, 640, 480, 0xa0000000u);   /* the page behind stays visible, dimmed */
    mw_card(s, x, y, POPUP_W, h);
    s->rect(s->user, x, y + h - 2, POPUP_W, 2, (0xe6u << 24) | MW_ACCENT_RGB);
    mw_text_fit(s, MW_FONT_ITEM, tx, y + 32, "COULD NOT LOAD LEVEL", MW_WARN, tw_, 100, 80, 0);
    s->rect(s->user, tx, y + 42, tw_, 1, MW_RULE);
    mw_wrap(s, MW_FONT_SMALL, tx, y + title_h + 14, text, MW_WHITE, tw_, lead, MD_POPUP_LINES, pct);
    /* OK, lit: the A / ENTER chip and the word, centred in a bright button */
    const int chip_w = mw_chip_width(s, MW_BTN_A), word_w = tw(s, MW_FONT_ITEM, "OK", 100);
    const int bw = chip_w + 10 + word_w + 36, bx = x + (POPUP_W - bw) / 2, by = y + h - 22 - button_h;
    s->rect(s->user, bx, by, bw, button_h, (0x50u << 24) | MW_ACCENT_RGB);
    s->rect(s->user, bx, by, bw, 2, MW_ACCENT);
    s->rect(s->user, bx, by + button_h - 2, bw, 2, MW_ACCENT);
    s->rect(s->user, bx, by, 2, button_h, MW_ACCENT);
    s->rect(s->user, bx + bw - 2, by, 2, button_h, MW_ACCENT);
    const int baseline = mw_text_centre_y(MW_FONT_ITEM, 100, by, button_h);
    mw_chip(s, MW_BTN_A, bx + 18, mw_text_centre_y(MW_FONT_SMALL, 100, by, button_h));
    s->text(s->user, MW_FONT_ITEM, bx + 18 + chip_w + 10, baseline, "OK", MW_WHITE, 100);
}

static int draw_page_body(const mw_sink_t *s, const menu_t *m, const menu_draw_info_t *info) {
    page_t p = { s, info, 0, ROW_PITCH, 0, 0, 0 };
    mw_theme_set(m->page == PAGE_THEME_ASK ? m->theme_row : m->theme);
    mw_set_keyboard_keys(m->controls.scheme == SCHEME_KEY_MOUSE);   /* the chips name the keyboard's keys, the title says PRESS ENTER */
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
    if (m->page == PAGE_MP) { page_mp(&p, m); return 1; }   /* outside the menu_page_t list (menu.h) */
    if (m->page == PAGE_MP_HOST) { page_mp_host(&p, m); return 1; }
    if (m->page == PAGE_MP_JOIN) { page_mp_join(&p, m); return 1; }
    if (m->page == PAGE_MP_LEAVE) { page_mp_leave(&p, m); return 1; }
#endif
    switch (m->page) {
        case PAGE_TITLE: page_title(&p); return 1;
        case PAGE_MAIN: page_main(&p, m); return 1;
        case PAGE_PAUSE: page_pause(&p, m); return 1;
        case PAGE_OUTPOST: page_outpost(&p, m); return 1;
        case PAGE_OP_STORY: page_op_story(&p, m, 0); return 1;
        case PAGE_OP_CONTRACTS: page_op_story(&p, m, 1); return 1;
        case PAGE_OP_BRIEFING: page_op_briefing(&p, m); return 1;
        case PAGE_OP_PROFILE: page_op_profile(&p, m); return 1;
        case PAGE_OP_ROSTER: page_op_roster(&p, m); return 1;
        case PAGE_OP_IMPORT: page_op_import(&p, m); return 1;
        case PAGE_OP_ARMOUR_UP: page_op_armour_up(&p, m); return 1;
        case PAGE_OP_BASE: page_op_base(&p, m); return 1;
        case PAGE_OP_CODEX: page_op_codex(&p, m); return 1;
        case PAGE_OP_TALK: page_op_talk(&p, m); return 1;
        case PAGE_OP_REWARD: page_op_reward(&p, m); return 1;
        case PAGE_OP_FIELDOPS: page_op_fieldops(&p, m); return 1;
        case PAGE_OP_INTERESTS: page_op_interests(&p, m); return 1;
        case PAGE_FIREFIGHT: page_firefight(&p, m); return 1;
        case PAGE_FF_SCORES: page_ff_scores(&p, m); return 1;
        case PAGE_FF_CODEX: page_ff_codex(&p, m); return 1;
        case PAGE_DISCOG: page_discog(&p, m); return 1;
        case PAGE_RECORDINGS: page_recordings(&p, m); return 1;
        case PAGE_SETTINGS: page_settings(&p, m); return 1;
        case PAGE_AUDIO: page_audio(&p, m); return 1;
        case PAGE_CONSOLE: page_console(&p, m); return 1;
        case PAGE_VMU: page_vmu(&p, m); return 1;
        case PAGE_CONTROLS: page_controls(&p, m); return 1;
        case PAGE_CAMPAIGN_START: page_campaign_start(&p, m); return 1;
        case PAGE_CAMPAIGN: page_campaign(&p, m); return 1;
        case PAGE_VIDEO_CONFIRM: page_confirm(&p, m); return 1;
        case PAGE_DEFAULTS_CONFIRM: page_defaults_confirm(&p, m); return 1;
        case PAGE_HELP: page_help(&p, m); return 1;
        case PAGE_WIDE_TEST: page_wide_test(&p, m); return 1;
        case PAGE_THEME_ASK: page_theme_ask(&p, m); return 1;
        case PAGE_EXPERIENCE: page_experience(&p, m); return 1;
        case PAGE_SCHEME_ASK: page_scheme_ask(&p, m); return 1;
        case PAGE_SCHEME_WARN: page_scheme_warn(&p, m); return 1;
        case PAGE_GUIDE: page_guide(&p, m); return 1;
        case PAGE_VIDEO: case PAGE_DEBUG: page_video(&p, m); return 1;
        case PAGE_REMAP: page_remap(&p, m); return 1;
        default: return 0;
    }
}

int menu_draw_page(const mw_sink_t *s, const menu_t *m, const menu_draw_info_t *info) {
    const int drawn = draw_page_body(s, m, info);
    if (drawn && m->load_error[0]) menu_draw_load_error(s, m->load_error);   /* the pop-up over the page */
    mw_theme_end();
    return drawn;
}
