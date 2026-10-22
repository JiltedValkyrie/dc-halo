#include "menu_draw.h"
#include "map.h"
#include <stdio.h>
#include <string.h>

/* Layout (menu pixels, 640x480): the header sits under the logo (scene.c draws it at 200x80 from (40, 8) on every page but the title); the list
 * column is 232 wide, the card takes the rest down to the help strip. */
#define LIST_X MD_LIST_X
#define LIST_W MD_LIST_W
#define CARD_X MD_CARD_X
#define CARD_R MD_CARD_R
#define CARD_W (CARD_R - CARD_X)
#define CARD_BOTTOM 400
#define HEADER_BASE 118
#define STRIP_Y MD_STRIP_Y
#define ROW_PITCH MW_PITCH_ITEM

typedef struct {
    const mw_sink_t *s;
    const menu_draw_info_t *info;
    int list_top;   /* baseline of the first list row */
    int card_top;
    int pulse;
} page_t;

typedef struct {
    const char *name;            /* the selected row's name (LARGE, wraps to two lines) */
    const char *value;           /* its current value, or NULL */
    int adjustable;              /* LEFT / RIGHT change it: chevrons around the value */
    const char *const *options;  /* every choice, or NULL */
    int option_count, option_current;
    const char *note;            /* SMALL, wrapped */
    const char *extra_title, *extra;   /* a second block under the note (the pause menu's objective) */
    const char *status;          /* the last line of the card, faint (the VMU save result) */
    uint32_t status_colour;
} card_t;

static int glow(uint64_t now) {
    unsigned g = (unsigned)((now / 8) % 100);
    return (int)(g > 50 ? 100 - g : g);
}

static int tw(const mw_sink_t *s, mw_font_t f, const char *t, int pct) { return s->width(s->user, f, t, pct); }

/* scrim + header + the accent rule under it; tabs: a strip sits under the header and everything below moves down 24 px */
static void begin(page_t *p, const char *title, int tabs, int full_width) {
    const mw_sink_t *s = p->s;
    s->rect(s->user, 0, 0, full_width ? 640 : LIST_X + LIST_W + 14, 480, MW_SCRIM);
    s->text(s->user, MW_FONT_HEADER, LIST_X, HEADER_BASE, title, MW_HEAD, MW_HEADER_SCALE);
    s->rect(s->user, LIST_X, HEADER_BASE + 10, 64, 3, MW_ACCENT);
    p->list_top = tabs ? 188 : 164;
    p->card_top = tabs ? 164 : 140;
    p->pulse = glow(p->info->now);
}

static void list_row(const page_t *p, int k, const char *label, const char *value, int selected) {
    const mw_sink_t *s = p->s;
    int base = p->list_top + k * ROW_PITCH;
    if (selected) mw_selected_bar(s, LIST_X - 10, base - 18, LIST_W + 14, 25, p->pulse);
    s->text(s->user, MW_FONT_ITEM, LIST_X + 4, base, label, selected ? MW_WHITE : MW_ITEM, MW_ITEM_SCALE);
    if (value && value[0] && tw(s, MW_FONT_ITEM, label, MW_ITEM_SCALE) + tw(s, MW_FONT_SMALL, value, 100) < LIST_W - 22)
        mw_text_right(s, MW_FONT_SMALL, LIST_X + LIST_W - 6, base, value, selected ? MW_VALUE : MW_MUTE, 100);
}

/* the card: SELECTED tag, name, the value large (chevrons when LEFT / RIGHT change it), the options as a row of chips, a rule, the note */
static void card_draw(const page_t *p, const card_t *c) {
    const mw_sink_t *s = p->s;
    const int top = p->card_top;
    mw_card(s, CARD_X - 10, top, CARD_W + 20, CARD_BOTTOM - top);
    s->text(s->user, MW_FONT_SMALL, CARD_X, top + 26, "SELECTED", MW_MUTE, 100);
    int lines = mw_wrap(s, MW_FONT_ITEM, CARD_X, top + 54, c->name, MW_HEAD, CARD_W, 22, 2, 100);
    int y = top + 54 + (lines > 0 ? lines - 1 : 0) * 22 + 40;
    if (c->value && c->value[0]) {
        const int big = tw(s, MW_FONT_HEADER, c->value, 100) < CARD_W - 40;
        const mw_font_t font = big ? MW_FONT_HEADER : MW_FONT_ITEM;
        int x = CARD_X;
        if (c->adjustable) { mw_chevron(s, CARD_X, y - 12, 12, MW_LEFT, MW_ACCENT); x += 16; mw_chevron(s, CARD_R - 8, y - 12, 12, MW_RIGHT, MW_ACCENT); }
        int n = mw_wrap(s, font, x, y + 6, c->value, MW_WHITE, CARD_W - 40, 26, 2, 100);
        y += 12 + 26 * (n > 0 ? n : 1);
    } else y += 4;
    if (c->options && c->option_count > 1) {   /* a chip per choice; the current one lit; wraps to the next line */
        int x = CARD_X;
        for (int i = 0; i < c->option_count; i++) {
            int w = tw(s, MW_FONT_SMALL, c->options[i], 100);
            if (x > CARD_X && x + w + 6 > CARD_R) { x = CARD_X; y += 22; }
            const int on = i == c->option_current;
            s->rect(s->user, x - 3, y - 12, w + 6, 17, on ? MW_ACCENT : 0x99324858u);
            s->text(s->user, MW_FONT_SMALL, x, y, c->options[i], on ? 0xff061020u : MW_MUTE, 100);
            x += w + 14;
        }
        y += 12;
    } else y += 2;
    s->rect(s->user, CARD_X, y + 6, CARD_W, 1, MW_RULE);
    y += 26;
    if (c->note && c->note[0]) {
        int room = (CARD_BOTTOM - 30 - y) / 16 + 1;
        y += mw_wrap(s, MW_FONT_SMALL, CARD_X, y, c->note, MW_BODY, CARD_W, 16, room < 1 ? 1 : room, 100) * 16 + 6;
    }
    if (c->extra && c->extra[0]) {
        if (c->extra_title) { s->text(s->user, MW_FONT_SMALL, CARD_X, y + 6, c->extra_title, MW_MUTE, 100); y += 22; }
        mw_wrap(s, MW_FONT_SMALL, CARD_X, y + 6, c->extra, MW_WHITE, CARD_W, 16, (CARD_BOTTOM - 14 - y) / 16, 100);
    }
    if (c->status && c->status[0]) s->text(s->user, MW_FONT_SMALL, CARD_X, CARD_BOTTOM - 12, c->status, c->status_colour ? c->status_colour : MW_FAINT, 100);
}

/* help strip: chips and words, one status line under them (campaign error, music state), the version at the right */
static void footer(const page_t *p, const mw_hint_t *hints, int count, const char *plain, int show_version) {
    const mw_sink_t *s = p->s;
    const menu_draw_info_t *info = p->info;
    if (!info->controller) { hints = NULL; count = 0; plain = "CONNECT DREAMCAST CONTROLLER"; }
    mw_help_strip(s, hints, count, LIST_X, CARD_R, 432, STRIP_Y, 640);
    if (plain) s->text(s->user, MW_FONT_SMALL, LIST_X, 432, plain, MW_BODY, 100);
    const char *status = info->campaign_error && info->campaign_error[0] ? info->campaign_error : !info->music_ready ? "Music unavailable" : info->music_muted ? "Music muted" : NULL;
    uint32_t colour = info->campaign_error && info->campaign_error[0] ? MW_WARN : MW_FAINT;
    if (status) s->text(s->user, MW_FONT_SMALL, LIST_X, 454, status, colour, 100);
    if (show_version && info->version) mw_text_right(s, MW_FONT_SMALL, CARD_R, 454, info->version, MW_FAINT, 100);
}

static const char *debug_name(int v) { return v == 3 ? "ASSETS" : v == 2 ? "VERBOSE" : v ? "SIMPLE" : "OFF"; }
static const char *const on_off[2] = { "OFF", "ON" };
static const char *const debug_options[4] = { "OFF", "SIMPLE", "VERBOSE", "ASSETS" };
static const char *const difficulty_names[4] = { "EASY", "NORMAL", "HEROIC", "LEGENDARY" };
static const mw_hint_t hints_select[2] = { { MW_BTN_A, "SELECT" }, { MW_BTN_B, "BACK" } };
static const mw_hint_t hints_adjust[2] = { { MW_BTN_LEFTRIGHT, "ADJUST" }, { MW_BTN_B, "BACK" } };
static const mw_hint_t hints_pause[2] = { { MW_BTN_A, "SELECT" }, { MW_BTN_B, "RESUME" } };
static const mw_hint_t hints_choose[3] = { { MW_BTN_LEFTRIGHT, "CHOOSE" }, { MW_BTN_A, "SELECT" }, { MW_BTN_B, "CANCEL" } };

/* ---- pages */
static void page_main(page_t *p, const menu_t *m) {
    static const char *const labels[MAIN_ROWS] = { "CAMPAIGN", "SETTINGS", "VIDEO", "CONTROLS", "CREDITS", "DREAMCAST MAGIC" };
    static const char *const notes[MAIN_ROWS] = {
        "Campaign: choose any level.", "Audio, debug info, VMU screens.", "Resolution, draw distance, detail.",
        "Dreamcast controller guide.", "The people behind Halo.", "Model viewer: heroes, enemies, vehicles, weapons."
    };
    begin(p, "MAIN MENU", 0, 0);
    for (int i = 0; i < MAIN_ROWS; i++) list_row(p, i, i == 0 && (p->info->level_paused || p->info->resident) ? "RESUME" : labels[i], NULL, i == m->main_row);
    card_t c = { 0 };
    c.name = m->main_row == 0 && (p->info->level_paused || p->info->resident) ? "RESUME" : labels[m->main_row];
    c.note = m->main_row == MAIN_ROWS - 1 && m->campaign_active ? "Quit the campaign first." : notes[m->main_row];
    card_draw(p, &c);
    footer(p, hints_select, 2, NULL, 0);
}

static void page_pause(page_t *p, const menu_t *m) {
    static const char *const labels[5] = { "RESUME GAME", "RESTART CHECKPOINT", "SETTINGS / MAIN MENU", "DEBUG INFO", "QUIT TO TITLE" };
    static const char *const notes[5] = { "Back to the level.", "Reload the last checkpoint.", "Open the main menu: settings, video, controls.",
                                         "Frame rate and timing rows on the screen.", "Leave the level and the campaign for the title." };
    begin(p, "PAUSED", 0, 0);
    for (int i = 0; i < 5; i++) list_row(p, i, labels[i], i == 3 ? debug_name(m->debug_info) : NULL, i == m->pause_row);
    card_t c = { 0 };
    c.name = labels[m->pause_row];
    c.note = notes[m->pause_row];
    if (m->pause_row == 3) { c.value = debug_name(m->debug_info); c.adjustable = 1; c.options = debug_options; c.option_count = 4; c.option_current = m->debug_info; }
    if (m->objective[0]) { c.extra_title = "OBJECTIVE"; c.extra = m->objective; }
    card_draw(p, &c);
    footer(p, hints_pause, 2, NULL, 1);
}

static void page_settings(page_t *p, const menu_t *m) {
    static const char *const labels[SETTINGS_ROWS] = { "MUSIC", "MUSIC VOLUME", "MENU SOUNDS", "DEBUG INFO", "GOD MODE", "VMU SCREENS", "RESTORE DEFAULTS" };
    static const char *const notes[SETTINGS_ROWS] = {
        "Menu and level music.", "How loud the music plays, 0 to 100 percent.", "The cursor and button sounds.",
        "SIMPLE: frame rate. VERBOSE: timing rows. ASSETS: every model's vertices and triangles.",
        "The Chief takes no damage. Not saved: it resets when you quit.", "What each controller's VMU shows during a level.", "Music, sounds, debug info and VMU screens."
    };
    char volume[16];
    snprintf(volume, sizeof(volume), "%d%%", m->music_volume * 10);
    const char *values[SETTINGS_ROWS] = { on_off[!!m->music_enabled], volume, on_off[!!m->effects_enabled], debug_name(m->debug_info), on_off[!!m->god_mode], NULL, NULL };
    begin(p, "SETTINGS", 0, 0);
    for (int i = 0; i < SETTINGS_ROWS; i++) list_row(p, i, labels[i], values[i], i == m->settings_row);
    card_t c = { 0 };
    c.name = labels[m->settings_row];
    c.value = values[m->settings_row];
    c.adjustable = c.value != NULL;
    c.note = notes[m->settings_row];
    const int r = m->settings_row;
    if (r == 0 || r == 2 || r == 4) { c.options = on_off; c.option_count = 2; c.option_current = r == 0 ? !!m->music_enabled : r == 2 ? !!m->effects_enabled : !!m->god_mode; }
    if (r == 3) { c.options = debug_options; c.option_count = 4; c.option_current = m->debug_info; }
    c.status = p->info->saved_ok ? "Saved to VMU." : "No VMU: settings not saved.";
    card_draw(p, &c);
    footer(p, hints_adjust, 2, NULL, 0);
}

static void page_vmu(page_t *p, const menu_t *m) {
    begin(p, "VMU SCREENS", 0, 0);
    char label[VMU_SLOTS][8], value[VMU_SLOTS][24];
    for (int i = 0; i < VMU_SLOTS; i++) {
        snprintf(label[i], sizeof(label[i]), "VMU %d", i + 1);
        snprintf(value[i], sizeof(value[i]), "%s", vmu_screen_name(m->vmu_screen[i]));
        list_row(p, i, label[i], value[i], i == m->vmu_row);
    }
    list_row(p, VMU_SLOTS, "RESTORE DEFAULTS", NULL, m->vmu_row == VMU_SLOTS);
    card_t c = { 0 };
    if (m->vmu_row < VMU_SLOTS) { c.name = label[m->vmu_row]; c.value = value[m->vmu_row]; c.adjustable = 1; }
    else c.name = "RESTORE DEFAULTS";
    c.note = "VMU 1 is the first LCD found, port A first. No screen shows on two VMUs.";
    card_draw(p, &c);
    footer(p, hints_adjust, 2, NULL, 0);
}

static void page_controls(page_t *p, const menu_t *m) {
    static const char *const labels[CONTROLS_ROWS] = { "CONTROL SCHEME", "INVERT LOOK Y", "LOOK SPEED", "REMAP CONTROLS", "BUTTON GUIDE", "RESTORE DEFAULTS" };
    static const char *const notes[CONTROLS_ROWS] = {
        "Stick + D-pad, or face buttons, dual stick, mouse.", "Push up to look down.", "Turn speed and mouse speed.",
        "Change what each button does.", "What each button does now.", "All schemes and bindings."
    };
    char speed[8];
    snprintf(speed, sizeof(speed), "%d", m->controls.look_sens);
    const char *values[CONTROLS_ROWS] = { controls_scheme_name(m->controls.scheme), on_off[!!m->controls.invert_y], speed, NULL, NULL, NULL };
    begin(p, "CONTROL SETTINGS", 0, 0);
    for (int i = 0; i < CONTROLS_ROWS; i++) list_row(p, i, labels[i], values[i], i == m->controls_row);
    card_t c = { 0 };
    c.name = labels[m->controls_row];
    c.value = values[m->controls_row];
    c.adjustable = c.value != NULL;
    c.note = notes[m->controls_row];
    if (m->controls_row == 1) { c.options = on_off; c.option_count = 2; c.option_current = !!m->controls.invert_y; }
    card_draw(p, &c);
    footer(p, hints_adjust, 2, NULL, 0);
}

static void page_campaign(page_t *p, const menu_t *m) {
    const map_info_t *level = map_info((unsigned)m->level);
    if (!level) level = map_info(MAP_A10);
    char section[48], start[64], what[64], disc[40], note[96];
    if (level->alpha || (m->level != MAP_A10 && level->bsp_count > 1)) {   /* an Alpha or compiled map's start points are its BSPs, upper case like the menu font */
        unsigned bsp = map_start_bsp((unsigned)m->level, (unsigned)m->start_section);
        snprintf(section, sizeof(section), "%s", level->bsps[bsp < level->bsp_count ? bsp : 0]);
        for (char *c = section; *c; c++) if (*c >= 'a' && *c <= 'z') *c = (char)(*c - 32);
    } else snprintf(section, sizeof(section), "%s", p->info->section_name ? p->info->section_name((unsigned)m->start_section) : "");
    snprintf(start, sizeof(start), "START %s", level->title);
    snprintf(disc, sizeof(disc), "Disc %d.", level->disc);
    const int active = m->campaign_active, base = !active && m->save_present;
    const int rows = active ? 7 : 4 + base;
    const int level_row = active ? 3 : 1 + base, diff_row = active ? 4 : 2 + base, section_row = active ? 5 : 3 + base;
    static const char *const active_labels[7] = { "RESUME", "RESTART CHECKPOINT", "NEW CAMPAIGN", "LEVEL", "DIFFICULTY", "START POINT", "ABANDON TO TITLE" };
    static const char *const active_notes[7] = { "Back to the level.", "Reload the last checkpoint.", "Start again with the options below.", "", "", "", "Leave the campaign for the title." };
    begin(p, p->info->level_paused ? "PAUSED" : "CAMPAIGN", 0, 0);
    if (base) {
        const map_info_t *saved = map_info((unsigned)m->save_map);
        if (m->save_won && (unsigned)m->save_map + 1u < MAP_COUNT) saved = map_info((unsigned)m->save_map + 1u);
        snprintf(what, sizeof(what), "%s%s %s", m->save_won ? "NEXT: " : "", saved ? saved->title : "?", difficulty_names[m->save_difficulty & 3]);
    } else what[0] = 0;
    for (int i = 0; i < rows; i++) {
        const char *label = active ? active_labels[i] : base && i == 0 ? "CONTINUE" : i == base ? "START" : i == level_row ? "LEVEL" : i == diff_row ? "DIFFICULTY" : "START POINT";
        const char *value = i == level_row ? level->title : i == diff_row ? difficulty_names[m->difficulty & 3] : i == section_row ? section : base && i == 0 ? what : NULL;
        list_row(p, i, label, value, i == m->campaign_row);
    }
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
        snprintf(note, sizeof(note), "%s %s", disc, c.note);
        c.note = note;
    } else if (r == diff_row) {
        c.name = "DIFFICULTY"; c.value = difficulty_names[m->difficulty & 3]; c.adjustable = 1;
        c.options = difficulty_names; c.option_count = 4; c.option_current = m->difficulty & 3;
    } else if (r == section_row) {
        c.name = "START POINT"; c.value = section; c.adjustable = 1;
        c.note = "Start point: begin later in the mission.";
    } else if (active) {
        c.name = active_labels[r]; c.note = active_notes[r];
    } else if (base && r == 0) {
        c.name = "CONTINUE"; c.value = what; c.note = "Load the VMU save.";
    } else {
        c.name = start; c.note = level->alpha ? "ALPHA: map preview only." : "Begin the level with the options below.";
    }
    if (p->info->save_message && p->info->save_message[0]) { c.status = p->info->save_message; c.status_colour = MW_WARN; }
    card_draw(p, &c);
    footer(p, hints_select, 2, NULL, 0);
}

static void page_confirm(page_t *p, const menu_t *m) {
    const int low = m->video_confirm_choice == 0;
    begin(p, "XTREME", 0, 0);
    list_row(p, 0, "USE 320X240", NULL, low);
    list_row(p, 1, "KEEP CURRENT", NULL, !low);
    card_t c = { 0 };
    c.name = low ? "USE 320X240" : "KEEP CURRENT RESOLUTION";
    c.note = "XTREME recommends 320x240 for the best performance. The game's resolution changes after you leave the menu and reload.";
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
        s->text(s->user, MW_FONT_ITEM, x, base, controls_action_name(a), MW_ITEM, MW_ITEM_SCALE);
        s->text(s->user, MW_FONT_SMALL, x, base + 16, binding, MW_VALUE, 100);
    }
    s->text(s->user, MW_FONT_SMALL, LIST_X + 2 * (col_w + 12), 178 + 5 * 38 + 16, m->controls.scheme == SCHEME_KEY_MOUSE ? "ESC: pause  mouse: aim" : "START: pause", MW_MUTE, 100);
    static const mw_hint_t back[1] = { { MW_BTN_B, "BACK" } };
    footer(p, back, 1, NULL, 0);
}

static void page_credits(page_t *p) {
    const mw_sink_t *s = p->s;
    begin(p, "CREDITS", 0, 0);
    s->text(s->user, MW_FONT_ITEM, LIST_X + 4, 174, "HALO: COMBAT EVOLVED", MW_WHITE, 100);
    s->text(s->user, MW_FONT_SMALL, LIST_X + 4, 200, "Bungie / Microsoft", MW_BODY, 100);
    s->text(s->user, MW_FONT_ITEM, LIST_X + 4, 244, "Original music", MW_WHITE, 100);
    s->text(s->user, MW_FONT_SMALL, LIST_X + 4, 270, "Martin O'Donnell", MW_BODY, 100);
    s->text(s->user, MW_FONT_SMALL, LIST_X + 4, 290, "Michael Salvatori", MW_BODY, 100);
    s->text(s->user, MW_FONT_SMALL, LIST_X + 4, 336, "Dreamcast homebrew / KallistiOS", MW_MUTE, 100);
    static const mw_hint_t back[1] = { { MW_BTN_B, "BACK" } };
    footer(p, back, 1, NULL, 0);
}

static void page_title(page_t *p) {
    const mw_sink_t *s = p->s;
    p->pulse = glow(p->info->now);
    const unsigned pulse = (unsigned)((p->info->now / 8) % 160), q = pulse > 80 ? 160 - pulse : pulse;
    unsigned r = 150 + q, g = 170 + q, b = 175 + q;
    s->text(s->user, MW_FONT_ITEM, 64, 321, "PRESS START", 0xff000000u | (r > 255 ? 255 : r) << 16 | (g > 255 ? 255 : g) << 8 | (b > 255 ? 255 : b), 100);
    footer(p, NULL, 0, "HALO: DREAMCAST EVOLVED", 1);
}

int menu_draw_page(const mw_sink_t *s, const menu_t *m, const menu_draw_info_t *info) {
    page_t p = { s, info, 0, 0, 0 };
    switch (m->page) {
        case PAGE_TITLE: page_title(&p); return 1;
        case PAGE_MAIN: page_main(&p, m); return 1;
        case PAGE_PAUSE: page_pause(&p, m); return 1;
        case PAGE_SETTINGS: page_settings(&p, m); return 1;
        case PAGE_VMU: page_vmu(&p, m); return 1;
        case PAGE_CONTROLS: page_controls(&p, m); return 1;
        case PAGE_CAMPAIGN: page_campaign(&p, m); return 1;
        case PAGE_VIDEO_CONFIRM: page_confirm(&p, m); return 1;
        case PAGE_HELP: page_help(&p, m); return 1;
        case PAGE_GUIDE: page_guide(&p, m); return 1;
        case PAGE_CREDITS: page_credits(&p); return 1;
        default: return 0;   /* PAGE_VIDEO and PAGE_REMAP: drawn by main.c until their piece lands */
    }
}
