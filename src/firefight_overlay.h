/* FIREFIGHT's pause overlay (Halo: DCE DEPARTURE from OpenCE's single player pause). Portable, host tested by tests/firefight_overlay_test.c.
 * OpenCE's solo pause stops the game: the pause widget calls game_time_set_paused(TRUE) and sound_pause(TRUE) (interface/ui_widget.c:3856-3869), and game_time_update then runs
 * no tick (game/game_time.c:393-398). Its MULTIPLAYER pause widgets pause nothing (ui_widget.c:3805-3806, 8268-8293): the game runs on and only the player whose controller the
 * menu holds gets no input (game/player_control.c:611-626 player_control_port_menu_has_controller, :655-659 csmemset of his input). FIREFIGHT is that multiplayer case (the
 * user, 2026-10-25: with replication later it can never stop the other players), so START opens this overlay over the running game: the world, the enemies, the bots, the
 * waves, the music and the clocks go on; the player's input is zeroed while it is open (level.c), he stands still and can be hurt or downed.
 * Tabs (L / R): CONTROLS, CHAT LOG, WAVE, ITEMS (what every pickup icon and light colour means: src/ff_pickup_tags.h), CARNAGE. Buttons (LEFT / RIGHT, A): RESUME, SETTINGS (the pause menu's pages over the running game), QUIT RUN. B or START closes.
 * UP / DOWN scroll the tab's list. The state is here; level.c draws it and acts on ffo_input's answer. */
#ifndef DCE_FIREFIGHT_OVERLAY_H
#define DCE_FIREFIGHT_OVERLAY_H

#include <stdint.h>
#include "menu.h"   /* INPUT_* (controls_dc_menu_input's bits) */

enum { FFO_TAB_CONTROLS, FFO_TAB_CHAT, FFO_TAB_WAVE, FFO_TAB_ITEMS, FFO_TAB_CARNAGE, FFO_TABS };
enum { FFO_ROW_RESUME, FFO_ROW_SETTINGS, FFO_ROW_QUIT, FFO_ROWS };
enum { FFO_ACT_NONE, FFO_ACT_RESUME, FFO_ACT_SETTINGS, FFO_ACT_QUIT, FFO_ACT_MOVE };

typedef struct {
    uint8_t open, tab, row;
    uint8_t settings;     /* the pause menu's pages hold the pad (SETTINGS); the overlay is under them */
    int16_t scroll;       /* the tab list's first line (CONTROLS, CHAT LOG) */
    unsigned previous;    /* the menu input of the last frame: an edge is a press */
} ffo_t;

static const char *const ffo_tab_names[FFO_TABS] = { "CONTROLS", "CHAT LOG", "WAVE", "ITEMS", "CARNAGE" };
static const char *const ffo_row_names[FFO_ROWS] = { "RESUME", "SETTINGS", "QUIT RUN" };

/* Opens on the tab it was left on; the button is RESUME. Every input held now counts as held (a START still down is no press of A). */
static inline void ffo_open(ffo_t *o) {
    o->open = 1; o->row = FFO_ROW_RESUME; o->settings = 0; o->scroll = 0; o->previous = ~0u;
    if (o->tab >= FFO_TABS) o->tab = FFO_TAB_CONTROLS;
}
static inline void ffo_close(ffo_t *o) { o->open = 0; o->settings = 0; }
/* The player's own input reaches him: never while the overlay (or the settings pages over it) is open. */
static inline int ffo_player_input(const ffo_t *o) { return !o->open; }

/* One frame of the menu input (held bits). The tab list scrolls within [0, lines - shown]. Returns FFO_ACT_*: RESUME (A on RESUME, or B), SETTINGS, QUIT, MOVE (the cursor moved), NONE. */
static inline int ffo_input(ffo_t *o, unsigned held, int lines, int shown) {
    const unsigned pressed = held & ~o->previous;
    o->previous = held;
    if (!o->open || o->settings) return FFO_ACT_NONE;
    if (pressed & INPUT_BACK) return FFO_ACT_RESUME;
    if (pressed & (INPUT_TAB_PREV | INPUT_TAB_NEXT)) {
        o->tab = (uint8_t)((o->tab + ((pressed & INPUT_TAB_NEXT) ? 1 : FFO_TABS - 1)) % FFO_TABS);
        o->scroll = 0;
        return FFO_ACT_MOVE;
    }
    if (pressed & (INPUT_LEFT | INPUT_RIGHT)) {
        o->row = (uint8_t)((o->row + ((pressed & INPUT_RIGHT) ? 1 : FFO_ROWS - 1)) % FFO_ROWS);
        return FFO_ACT_MOVE;
    }
    if (pressed & (INPUT_UP | INPUT_DOWN)) {
        const int top = lines > shown ? lines - shown : 0;
        int s = o->scroll + ((pressed & INPUT_DOWN) ? 1 : -1);
        s = s < 0 ? 0 : s > top ? top : s;
        if (s == o->scroll) return FFO_ACT_NONE;
        o->scroll = (int16_t)s;
        return FFO_ACT_MOVE;
    }
    if (pressed & INPUT_ACCEPT) return o->row == FFO_ROW_SETTINGS ? FFO_ACT_SETTINGS : o->row == FFO_ROW_QUIT ? FFO_ACT_QUIT : FFO_ACT_RESUME;
    return FFO_ACT_NONE;
}

/* The WAVE tab's next-wave clock: seconds to wave 1 before it, the quiet after a wave, or the wave's safety cap (FF_WAVE_MAX_S) during one (the next wave may come sooner: 3 or fewer left). -1: none (victory). */
static inline float ffo_next_wave_s(int state_pre, int state_break, int state_wave, float pre_left, float break_left, float wave_t, float wave_max_s) {
    if (state_pre) return pre_left;
    if (state_break) return break_left;
    if (state_wave) return wave_max_s - wave_t > 0.0f ? wave_max_s - wave_t : 0.0f;
    return -1.0f;
}

#endif
