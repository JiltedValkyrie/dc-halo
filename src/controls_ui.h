#ifndef HALO_CONTROLS_UI_H
#define HALO_CONTROLS_UI_H

#include "controls.h"

enum { CONTROLS_UI_ACCEPT = 1u, CONTROLS_UI_BACK = 2u, CONTROLS_UI_ALL = 3u };

/* OpenCE player_control_action_test_check_reset_input_blob shares UI accept
 * with cinematic skip. Escape is the port's pause key during gameplay;
 * Backspace supplies Back without opening pause. These keys are not remapped. */
static inline unsigned controls_ui_edges(const controls_input_t *in, unsigned *previous) {
    unsigned held = 0;
    if ((in->pad & (1u << PAD_A)) ||
        (in->keys[KEY_ENTER >> 3] & (1u << (KEY_ENTER & 7))) ||
        (in->keys[KEY_SPACE >> 3] & (1u << (KEY_SPACE & 7)))) held |= CONTROLS_UI_ACCEPT;
    if ((in->pad & (1u << PAD_B)) ||
        (in->keys[0x2a >> 3] & (1u << (0x2a & 7)))) held |= CONTROLS_UI_BACK;
    const unsigned edges = held & ~*previous;
    *previous = held;
    return edges;
}

/* OpenCE hud_messaging.c enum hud_icon_type: 28 accept, 29 back.
 * Keep these separate from action bindings (22 is Jump). */
static inline int controls_ui_icon(int icon) {
    return icon == 28 ? 0 : icon == 29 ? 1 : icon;
}

static inline const char *controls_ui_icon_text(int icon, int keyboard_mouse) {
    if (!keyboard_mouse) return NULL;
    switch (controls_ui_icon(icon)) {
    case 0: return "ENTER";
    case 1: case 13: return "BACKSPACE";
    case 12: return "ESCAPE";
    default: return NULL;
    }
}

#endif
