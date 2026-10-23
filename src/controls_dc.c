#include <kos.h>
#include <dc/maple/keyboard.h>
#include <dc/maple/mouse.h>
#include <stdlib.h>
#include <string.h>
#include "controls_dc.h"
#include "menu.h"

static void set_key(controls_input_t *in, unsigned usage) { in->keys[usage >> 3] |= (uint8_t)(1u << (usage & 7)); }

void controls_dc_poll(controls_input_t *in, float dt) {
    memset(in, 0, sizeof(*in));
    maple_device_t *pad = maple_enum_type(0, MAPLE_FUNC_CONTROLLER);
    cont_state_t *s = pad ? maple_dev_status(pad) : NULL;
    if (s) {
        in->have_pad = 1;
        static const struct { uint32_t cont; unsigned pad; } map[] = {
            { CONT_A, PAD_A }, { CONT_B, PAD_B }, { CONT_X, PAD_X }, { CONT_Y, PAD_Y },
            { CONT_DPAD_UP, PAD_DUP }, { CONT_DPAD_DOWN, PAD_DDOWN }, { CONT_DPAD_LEFT, PAD_DLEFT }, { CONT_DPAD_RIGHT, PAD_DRIGHT },
        };
        for (unsigned i = 0; i < sizeof(map) / sizeof(map[0]); i++)
            if (s->buttons & map[i].cont) in->pad |= 1u << map[i].pad;
        in->ltrig = (uint8_t)s->ltrig; in->rtrig = (uint8_t)s->rtrig;
        if (s->ltrig > 64) in->pad |= 1u << PAD_L;
        if (s->rtrig > 64) in->pad |= 1u << PAD_R;
        in->lx = (int8_t)s->joyx; in->ly = (int8_t)s->joyy; in->rx = (int8_t)s->joy2x; in->ry = (int8_t)s->joy2y;
        {   /* a second stick: the capability bits (KOS cont_has_capabilities; a plain pad reports the first stick and the triggers only) or an axis seen to move from where it first rested
             * (an emulator may report an unused axis at a fixed raw 0, which KOS turns into -128: that is not a stick). Once seen, it stays. */
            static int rest_set, rest_rx, rest_ry, seen;
            if (!rest_set) { rest_rx = in->rx; rest_ry = in->ry; rest_set = 1; }
            if (abs(in->rx - rest_rx) >= 48 || abs(in->ry - rest_ry) >= 48) seen = 1;
            in->second_stick = seen || cont_has_capabilities(pad, CONT_CAPABILITY_ANALOG2_X | CONT_CAPABILITY_ANALOG2_Y) > 0;
        }
        if (s->buttons & CONT_START) in->start = 1;
    }
    maple_device_t *kd = maple_enum_type(0, MAPLE_FUNC_KEYBOARD);
    kbd_state_t *ks = kd ? kbd_get_state(kd) : NULL;
    if (ks) {
        in->have_keyboard = 1;
        for (unsigned k = 0x04; k <= 0x65; k++)
            if (ks->key_states[k].is_down) set_key(in, k);
        kbd_mods_t mods = ks->cond.modifiers;
        if (mods.lctrl) set_key(in, 0xe0);
        if (mods.lshift) set_key(in, 0xe1);
        if (mods.lalt) set_key(in, 0xe2);
        if (mods.rctrl) set_key(in, 0xe4);
        if (mods.rshift) set_key(in, 0xe5);
        if (mods.ralt) set_key(in, 0xe6);
        if (ks->key_states[KEY_ESCAPE].is_down) in->start = 1;
    }
    maple_device_t *md = maple_enum_type(0, MAPLE_FUNC_MOUSE);
    mouse_state_t *ms = md ? (mouse_state_t *)maple_dev_status(md) : NULL;
    if (ms) {
        in->have_mouse = 1;
        if (ms->buttons & MOUSE_LEFTBUTTON) in->mouse_buttons |= 1u << MOUSE_BTN_LEFT;
        if (ms->buttons & MOUSE_MIDDLEBUTTON) in->mouse_buttons |= 1u << MOUSE_BTN_MIDDLE;
        if (ms->buttons & MOUSE_RIGHTBUTTON) in->mouse_buttons |= 1u << MOUSE_BTN_RIGHT;
        if (ms->buttons & MOUSE_SIDEBUTTON) in->mouse_buttons |= 1u << MOUSE_BTN_SIDE;
        float scale = dt * 60.0f;
        scale = scale < 1.0f ? 1.0f : scale > 6.0f ? 6.0f : scale;
        in->mouse_dx = (float)ms->dx * scale;
        in->mouse_dy = (float)ms->dy * scale;
        in->wheel = -ms->dz;   /* the Maple mouse reports a scroll toward the user as positive */
    }
}

unsigned controls_dc_menu_input(int *have_input) {
    controls_input_t in;
    controls_dc_poll(&in, 1.0f / 60.0f);
    unsigned input = 0;
    if (have_input) *have_input = in.have_pad || in.have_keyboard;
    if (in.have_pad) {
        if ((in.pad & (1u << PAD_DUP)) || in.ly < -48) input |= INPUT_UP;
        if ((in.pad & (1u << PAD_DDOWN)) || in.ly > 48) input |= INPUT_DOWN;
        if ((in.pad & (1u << PAD_DLEFT)) || in.lx < -48) input |= INPUT_LEFT;
        if ((in.pad & (1u << PAD_DRIGHT)) || in.lx > 48) input |= INPUT_RIGHT;
        if (in.pad & (1u << PAD_A)) input |= INPUT_ACCEPT;
        if (in.pad & (1u << PAD_B)) input |= INPUT_BACK;
        if (in.pad & (1u << PAD_L)) input |= INPUT_TAB_PREV;   /* the VIDEO page's tabs */
        if (in.pad & (1u << PAD_R)) input |= INPUT_TAB_NEXT;
    }
    if (in.have_pad) {   /* START as on the pad alone, unless the keyboard's escape is what is down */
        maple_device_t *pad = maple_enum_type(0, MAPLE_FUNC_CONTROLLER);
        cont_state_t *s = pad ? maple_dev_status(pad) : NULL;
        if (s && (s->buttons & CONT_START)) input |= INPUT_ACCEPT;
    }
    if (in.have_keyboard) {
        static const struct { unsigned key, bit; } keys[] = {
            { 0x52, INPUT_UP }, { 0x51, INPUT_DOWN }, { 0x50, INPUT_LEFT }, { 0x4f, INPUT_RIGHT },
            { 0x28, INPUT_ACCEPT }, { 0x2c, INPUT_ACCEPT }, { 0x29, INPUT_BACK }, { 0x2a, INPUT_BACK },
            { 0x14, INPUT_TAB_PREV }, { 0x4b, INPUT_TAB_PREV }, { 0x08, INPUT_TAB_NEXT }, { 0x4e, INPUT_TAB_NEXT },   /* Q / PgUp, E / PgDn */
        };
        for (unsigned i = 0; i < sizeof(keys) / sizeof(keys[0]); i++)
            if ((in.keys[keys[i].key >> 3] >> (keys[i].key & 7)) & 1u) input |= keys[i].bit;
    }
    return input;
}

static int capture_armed;   /* everything was released since the capture began */

void controls_dc_capture_begin(void) { capture_armed = 0; }

unsigned controls_dc_capture(void) {
    controls_input_t in;
    controls_dc_poll(&in, 1.0f / 60.0f);
    unsigned found = 0;
    /* pad START and the keyboard's escape cancel and clear; checked first so a held modifier cannot hide them */
    if (in.start) found = CONTROLS_CAPTURE_CLEAR;
    for (unsigned b = 0; !found && b <= PAD_R; b++)
        if ((in.pad >> b) & 1u) found = IN_PAD + b;
    if (!found) {   /* a stick pushed far, the second stick too */
        static const struct { unsigned negative, positive; } axes[] = {   /* lx ly rx ry: the first direction is the negative one */
            { PAD_LS_LEFT, PAD_LS_RIGHT }, { PAD_LS_UP, PAD_LS_DOWN }, { PAD_RS_LEFT, PAD_RS_RIGHT }, { PAD_RS_UP, PAD_RS_DOWN },
        };
        int vals[4] = { in.lx, in.ly, in.rx, in.ry };
        for (unsigned i = 0; !found && i < 4; i++) {
            if (vals[i] < -96) found = IN_PAD + axes[i].negative;
            else if (vals[i] > 96) found = IN_PAD + axes[i].positive;
        }
    }
    for (unsigned k = 0; !found && k < 256; k++)
        if ((in.keys[k >> 3] >> (k & 7)) & 1u) found = IN_KEY + k;
    for (unsigned b = 0; !found && b <= MOUSE_BTN_SIDE; b++)
        if ((in.mouse_buttons >> b) & 1u) found = IN_MOUSE + b;
    if (!found && in.wheel) found = IN_MOUSE + MOUSE_WHEEL_ANY;
    if (!found && in.have_mouse) {   /* a firm sweep binds the look direction */
        if (in.mouse_dx < -30.0f) found = IN_MOUSE + MOUSE_MOVE_LEFT;
        else if (in.mouse_dx > 30.0f) found = IN_MOUSE + MOUSE_MOVE_RIGHT;
        else if (in.mouse_dy < -30.0f) found = IN_MOUSE + MOUSE_MOVE_UP;
        else if (in.mouse_dy > 30.0f) found = IN_MOUSE + MOUSE_MOVE_DOWN;
    }
    if (!capture_armed) {   /* the press that opened the capture must be let go before the next one counts */
        if (!found) capture_armed = 1;
        return 0;
    }
    return found;
}

void controls_dc_service_capture(menu_t *m, unsigned *input) {
    static int was_capturing;
    if (!m->remap_capture) { was_capturing = 0; return; }
    if (!was_capturing) { controls_dc_capture_begin(); was_capturing = 1; }
    unsigned got = controls_dc_capture();
    if (got) { menu_remap_apply(m, got); was_capturing = 0; }
    *input = 0;   /* the menu sees nothing while a binding is being captured */
}
