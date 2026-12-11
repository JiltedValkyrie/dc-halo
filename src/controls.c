#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sh4zam/shz_sh4zam.h>
#include "controls.h"
#include "lang.h"
#include "dce_mem.h"

#define PAD(n) ((uint16_t)(IN_PAD + (n)))
#define KEY(n) ((uint16_t)(IN_KEY + (n)))
#define MOUSE(n) ((uint16_t)(IN_MOUSE + (n)))

/* ---- input values ---- */
static float stick(int v, int positive) {   /* one direction of a Dreamcast stick axis, dead zone taken out of the range */
    int m = positive ? v : -v;
    if (m <= 0) return 0.0f;
    float a = (float)m / 128.0f;
    if (a < 0.15f) return 0.0f;
    a = (a - 0.15f) * (1.0f / 0.85f);
    return a > 1.0f ? 1.0f : a;
}

int controls_input_is_digital(unsigned input) {
    if (input >= IN_PAD && input < IN_PAD + PAD_INPUTS) return input - IN_PAD <= PAD_R;
    if (input >= IN_MOUSE && input < IN_MOUSE + MOUSE_INPUTS) return input - IN_MOUSE < MOUSE_MOVE_LEFT;
    return input >= IN_KEY && input < IN_KEY + 256;
}

float controls_input_value(const controls_input_t *in, unsigned input) {
    if (input >= IN_PAD && input < IN_PAD + PAD_INPUTS) {
        unsigned p = input - IN_PAD;
        if (p <= PAD_R) return (in->pad >> p) & 1u ? 1.0f : 0.0f;
        switch (p) {
        case PAD_LS_UP: return stick(in->ly, 0);
        case PAD_LS_DOWN: return stick(in->ly, 1);
        case PAD_LS_LEFT: return stick(in->lx, 0);
        case PAD_LS_RIGHT: return stick(in->lx, 1);
        case PAD_RS_UP: return stick(in->ry, 0);
        case PAD_RS_DOWN: return stick(in->ry, 1);
        case PAD_RS_LEFT: return stick(in->rx, 0);
        case PAD_RS_RIGHT: return stick(in->rx, 1);
        }
        return 0.0f;
    }
    if (input >= IN_KEY && input < IN_KEY + 256) {
        unsigned k = input - IN_KEY;
        return (in->keys[k >> 3] >> (k & 7)) & 1u ? 1.0f : 0.0f;
    }
    if (input >= IN_MOUSE && input < IN_MOUSE + MOUSE_INPUTS) {
        unsigned m = input - IN_MOUSE;
        switch (m) {
        case MOUSE_BTN_LEFT: case MOUSE_BTN_MIDDLE: case MOUSE_BTN_RIGHT: case MOUSE_BTN_SIDE:
            return (in->mouse_buttons >> m) & 1u ? 1.0f : 0.0f;
        case MOUSE_WHEEL_UP: return in->wheel > 0 ? (float)in->wheel : 0.0f;
        case MOUSE_WHEEL_DOWN: return in->wheel < 0 ? (float)-in->wheel : 0.0f;
        case MOUSE_WHEEL_ANY: return in->wheel < 0 ? (float)-in->wheel : (float)in->wheel;
        case MOUSE_MOVE_LEFT: return in->mouse_dx < 0 ? -in->mouse_dx : 0.0f;
        case MOUSE_MOVE_RIGHT: return in->mouse_dx > 0 ? in->mouse_dx : 0.0f;
        case MOUSE_MOVE_UP: return in->mouse_dy < 0 ? -in->mouse_dy : 0.0f;
        case MOUSE_MOVE_DOWN: return in->mouse_dy > 0 ? in->mouse_dy : 0.0f;
        }
    }
    return 0.0f;
}

static int is_motion(unsigned id) { return id >= IN_MOUSE + MOUSE_MOVE_LEFT && id <= IN_MOUSE + MOUSE_MOVE_DOWN; }

/* ---- defaults ---- */
static void set(controls_map_t *m, int action, unsigned a, unsigned b) {
    m->slot[action][0].input = (uint16_t)a; m->slot[action][0].modifier = 0;
    m->slot[action][1].input = (uint16_t)b; m->slot[action][1].modifier = 0;
}
static void chord(controls_map_t *m, int action, unsigned input, unsigned modifier) {
    set(m, action, input, 0);
    m->slot[action][0].modifier = (uint16_t)modifier;
}

/* what the four face-and-trigger actions share: fire R, zoom L, grenade L with the melee button, grenade type R with the melee button */
static void pad_actions(controls_map_t *m, unsigned melee_button) {
    set(m, ACT_FIRE, PAD(PAD_R), 0);
    set(m, ACT_ZOOM, PAD(PAD_L), 0);
    set(m, ACT_MELEE, melee_button, 0);
    chord(m, ACT_GRENADE, PAD(PAD_L), melee_button);
    chord(m, ACT_SWITCH_GRENADE, PAD(PAD_R), melee_button);
}

/* #516 the action diamond of CLASSIC and SOUTHPAW, on the D-pad in both (#578; the face buttons for the D-pad look map below): fire R, zoom the TAP of L, throw grenade the HOLD of L (F-LT-GRENADE; OpenCE's grenade is the left
 * trigger, input_abstraction.c:906; zoom keeps L, so it fires on the release), and on each of the four buttons a TAP and a HOLD: top jump / flashlight, left reload / nothing, right melee /
 * switch grenade, bottom crouch / swap weapon. OpenCE throws a grenade on the press (units.c); the hold is a DEPARTURE (a button that also does something else cannot tell a press from a
 * hold before it is let go or held long enough). */
static void diamond(controls_map_t *m, unsigned top, unsigned left, unsigned right, unsigned bottom) {
    set(m, ACT_FIRE, PAD(PAD_R), 0);
    set(m, ACT_ZOOM, PAD(PAD_L), 0);        set(m, ACT_GRENADE, PAD(PAD_L) | BIND_HOLD, 0);
    set(m, ACT_JUMP, PAD(top), 0);          set(m, ACT_FLASHLIGHT, PAD(top) | BIND_HOLD, 0);
    set(m, ACT_RELOAD, PAD(left), 0);       /* its HOLD is empty: reload is a plain press, the pick-up hold (level.c reload_command) times the button itself */
    set(m, ACT_MELEE, PAD(right), 0);       set(m, ACT_SWITCH_GRENADE, PAD(right) | BIND_HOLD, 0);
    set(m, ACT_CROUCH, PAD(bottom), 0);     set(m, ACT_SWITCH_WEAPON, PAD(bottom) | BIND_HOLD, 0);
}

void controls_scheme_defaults(controls_map_t *m, int scheme) {
    dce_memset(m, 0, sizeof(*m));
    switch (scheme) {
    case SCHEME_FACE_MOVE:   /* SOUTHPAW (STICK LOOKS): face diamond walks, stick looks; D-pad is the action diamond */
        set(m, ACT_FORWARD, PAD(PAD_Y), 0);
        set(m, ACT_BACK, PAD(PAD_A), 0);
        set(m, ACT_STRAFE_LEFT, PAD(PAD_X), 0);
        set(m, ACT_STRAFE_RIGHT, PAD(PAD_B), 0);
        set(m, ACT_LOOK_UP, PAD(PAD_LS_UP), 0);
        set(m, ACT_LOOK_DOWN, PAD(PAD_LS_DOWN), 0);
        set(m, ACT_LOOK_LEFT, PAD(PAD_LS_LEFT), 0);
        set(m, ACT_LOOK_RIGHT, PAD(PAD_LS_RIGHT), 0);
        diamond(m, PAD_DUP, PAD_DLEFT, PAD_DRIGHT, PAD_DDOWN);   /* 2026-10-23: jump on TOP, crouch on BOTTOM; #516: each a TAP and a HOLD */
        break;
    case SCHEME_DUAL_STICK:
        set(m, ACT_FORWARD, PAD(PAD_LS_UP), 0);
        set(m, ACT_BACK, PAD(PAD_LS_DOWN), 0);
        set(m, ACT_STRAFE_LEFT, PAD(PAD_LS_LEFT), 0);
        set(m, ACT_STRAFE_RIGHT, PAD(PAD_LS_RIGHT), 0);
        set(m, ACT_LOOK_UP, PAD(PAD_RS_UP), 0);
        set(m, ACT_LOOK_DOWN, PAD(PAD_RS_DOWN), 0);
        set(m, ACT_LOOK_LEFT, PAD(PAD_RS_LEFT), 0);
        set(m, ACT_LOOK_RIGHT, PAD(PAD_RS_RIGHT), 0);
        set(m, ACT_JUMP, PAD(PAD_A), 0);
        set(m, ACT_RELOAD, PAD(PAD_X), 0);
        set(m, ACT_SWITCH_WEAPON, PAD(PAD_Y), 0);
        set(m, ACT_CROUCH, PAD(PAD_DDOWN), 0);   /* toggle in level.c: D-pad down is not shared with swap */
        set(m, ACT_MELEE, PAD(PAD_B), 0);
        set(m, ACT_FIRE, PAD(PAD_R), 0);
        set(m, ACT_ZOOM, PAD(PAD_L), 0);        set(m, ACT_GRENADE, PAD(PAD_L) | BIND_HOLD, 0);   /* #578: LT tap zoom, hold throw, as CLASSIC and SOUTHPAW */
        set(m, ACT_SWITCH_GRENADE, PAD(PAD_DRIGHT), 0);
        set(m, ACT_FLASHLIGHT, PAD(PAD_DUP), 0);     /* #292: D-pad up, a plain press (OpenCE toggles on the press), in a match too */
        break;   /* #578: D-pad left has no action (push-to-talk later, F-MP-VOICE) */
    case SCHEME_KEY_MOUSE:   /* OpenCE port/linux/README.md "Controls" */
        set(m, ACT_FORWARD, KEY(0x1a), 0);        /* W */
        set(m, ACT_BACK, KEY(0x16), 0);           /* S */
        set(m, ACT_STRAFE_LEFT, KEY(0x04), 0);    /* A */
        set(m, ACT_STRAFE_RIGHT, KEY(0x07), 0);   /* D */
        set(m, ACT_LOOK_UP, MOUSE(MOUSE_MOVE_UP), 0);
        set(m, ACT_LOOK_DOWN, MOUSE(MOUSE_MOVE_DOWN), 0);
        set(m, ACT_LOOK_LEFT, MOUSE(MOUSE_MOVE_LEFT), 0);
        set(m, ACT_LOOK_RIGHT, MOUSE(MOUSE_MOVE_RIGHT), 0);
        set(m, ACT_JUMP, KEY(KEY_SPACE), 0);
        set(m, ACT_CROUCH, KEY(KEY_LCTRL), KEY(0x06));            /* left ctrl, C */
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
        set(m, ACT_FIRE, MOUSE(MOUSE_BTN_LEFT), KEY(KEY_RCTRL));   /* left mouse button, right ctrl (#530: with Z, the two guns of a dual wield from the keyboard alone) */
#else
        set(m, ACT_FIRE, MOUSE(MOUSE_BTN_LEFT), 0);
#endif
        set(m, ACT_GRENADE, MOUSE(MOUSE_BTN_RIGHT), KEY(0x0a));   /* right mouse button, G */
        set(m, ACT_MELEE, KEY(0x09), MOUSE(MOUSE_BTN_SIDE));      /* F, side mouse button */
        set(m, ACT_RELOAD, KEY(0x15), 0);                         /* R */
        set(m, ACT_ZOOM, KEY(0x1d), MOUSE(MOUSE_BTN_MIDDLE));     /* Z, middle mouse button */
        set(m, ACT_SWITCH_WEAPON, MOUSE(MOUSE_WHEEL_ANY), KEY(0x1e));   /* wheel either way, 1 */
        set(m, ACT_SWITCH_GRENADE, KEY(0x1b), 0);                 /* X */
        set(m, ACT_FLASHLIGHT, KEY(0x14), 0);                     /* Q (#276: Halo PC's key) */
        break;
    case SCHEME_CLASSIC_MOUSE:   /* the pad is the left hand, the mouse the right: the mouse rows are OpenCE's (README.md "Controls"), the D-pad is free for the actions (#347 b8, 2026-11-14) */
        set(m, ACT_FORWARD, PAD(PAD_LS_UP), 0);
        set(m, ACT_BACK, PAD(PAD_LS_DOWN), 0);
        set(m, ACT_STRAFE_LEFT, PAD(PAD_LS_LEFT), 0);
        set(m, ACT_STRAFE_RIGHT, PAD(PAD_LS_RIGHT), 0);
        set(m, ACT_LOOK_UP, MOUSE(MOUSE_MOVE_UP), 0);
        set(m, ACT_LOOK_DOWN, MOUSE(MOUSE_MOVE_DOWN), 0);
        set(m, ACT_LOOK_LEFT, MOUSE(MOUSE_MOVE_LEFT), 0);
        set(m, ACT_LOOK_RIGHT, MOUSE(MOUSE_MOVE_RIGHT), 0);
        set(m, ACT_JUMP, PAD(PAD_L), 0);                       /* LT */
        set(m, ACT_CROUCH, PAD(PAD_DDOWN), 0);                 /* a toggle in level.c: D-pad down is not shared with the weapon swap */
        set(m, ACT_RELOAD, PAD(PAD_DLEFT), 0);                 /* reload / action */
        set(m, ACT_SWITCH_GRENADE, PAD(PAD_DRIGHT), 0);
        set(m, ACT_FLASHLIGHT, PAD(PAD_DUP), 0);               /* a plain press: the button is its own (#292) */
        set(m, ACT_FIRE, MOUSE(MOUSE_BTN_LEFT), 0);
        set(m, ACT_GRENADE, MOUSE(MOUSE_BTN_RIGHT), 0);
        set(m, ACT_MELEE, MOUSE(MOUSE_BTN_SIDE), 0);
        set(m, ACT_ZOOM, MOUSE(MOUSE_BTN_MIDDLE), 0);          /* the wheel's click */
        set(m, ACT_SWITCH_WEAPON, MOUSE(MOUSE_WHEEL_ANY), 0);  /* a scroll either way: one switch (controls_wheel_step) */
        break;
    default:   /* SCHEME_CLASSIC (STICK MOVES; #578, 2026-12-11): SOUTHPAW with the stick and the face buttons swapped, nothing else: the stick walks, the face buttons look,
                * the D-pad is SOUTHPAW's action diamond */
        set(m, ACT_FORWARD, PAD(PAD_LS_UP), 0);
        set(m, ACT_BACK, PAD(PAD_LS_DOWN), 0);
        set(m, ACT_STRAFE_LEFT, PAD(PAD_LS_LEFT), 0);
        set(m, ACT_STRAFE_RIGHT, PAD(PAD_LS_RIGHT), 0);
        set(m, ACT_LOOK_UP, PAD(PAD_Y), 0);
        set(m, ACT_LOOK_DOWN, PAD(PAD_A), 0);
        set(m, ACT_LOOK_LEFT, PAD(PAD_X), 0);
        set(m, ACT_LOOK_RIGHT, PAD(PAD_B), 0);
        diamond(m, PAD_DUP, PAD_DLEFT, PAD_DRIGHT, PAD_DDOWN);
        break;
    }
}

/* #578: the map a pad plays when its D-pad must look: DUAL STICK on a pad with no second stick (a PantherDC sends its right stick as the D-pad) and a fishing rod on CLASSIC (the rod
 * filter drops the D-pad). The stick walks, the D-pad looks, the face buttons are the action diamond (Y top, X left, B right, A bottom): CLASSIC as it was before #578. Fixed: a remap of
 * CLASSIC does not reach it. */
static const controls_map_t *dpad_look_map(void) {
    static controls_map_t map;
    static int ready;
    if (!ready) {
        controls_scheme_defaults(&map, SCHEME_CLASSIC);
        set(&map, ACT_LOOK_UP, PAD(PAD_DUP), 0);
        set(&map, ACT_LOOK_DOWN, PAD(PAD_DDOWN), 0);
        set(&map, ACT_LOOK_LEFT, PAD(PAD_DLEFT), 0);
        set(&map, ACT_LOOK_RIGHT, PAD(PAD_DRIGHT), 0);
        diamond(&map, PAD_Y, PAD_X, PAD_B, PAD_A);
        ready = 1;
    }
    return &map;
}

/* The CLASSIC layout before 2026-10-23 (face buttons looked, the D-pad was the action diamond): the model viewer's map on a single stick pad (level.c). */
void controls_classic_defaults_v38(controls_map_t *m) {
    dce_memset(m, 0, sizeof(*m));
    set(m, ACT_FORWARD, PAD(PAD_LS_UP), 0);
    set(m, ACT_BACK, PAD(PAD_LS_DOWN), 0);
    set(m, ACT_STRAFE_LEFT, PAD(PAD_LS_LEFT), 0);
    set(m, ACT_STRAFE_RIGHT, PAD(PAD_LS_RIGHT), 0);
    set(m, ACT_LOOK_UP, PAD(PAD_Y), 0);
    set(m, ACT_LOOK_DOWN, PAD(PAD_A), 0);
    set(m, ACT_LOOK_LEFT, PAD(PAD_X), 0);
    set(m, ACT_LOOK_RIGHT, PAD(PAD_B), 0);
    set(m, ACT_JUMP, PAD(PAD_DDOWN), 0);
    set(m, ACT_RELOAD, PAD(PAD_DLEFT), 0);
    set(m, ACT_SWITCH_WEAPON, PAD(PAD_DUP) | BIND_HOLD, 0);   /* #516: a tap crouches, a hold swaps (the viewer's HUD toggle) */
    set(m, ACT_CROUCH, PAD(PAD_DUP), 0);
    pad_actions(m, PAD(PAD_DRIGHT));
    set(m, ACT_FLASHLIGHT, PAD(PAD_DLEFT), 0);
}

/* Unadvertised second look keys for pure keyboard play: I J K L (HID 0x0c 0x0d 0x0e 0x0f) in the look actions' second slot of the two
 * extra maps below. The extra maps are not the player's map, so the BUTTON GUIDE and REMAP never list them. */
static void ijkl_look(controls_map_t *m) {
    m->slot[ACT_LOOK_UP][1].input = KEY(0x0c);      /* I */
    m->slot[ACT_LOOK_LEFT][1].input = KEY(0x0d);    /* J */
    m->slot[ACT_LOOK_DOWN][1].input = KEY(0x0e);    /* K */
    m->slot[ACT_LOOK_RIGHT][1].input = KEY(0x0f);   /* L */
}

/* The extra map of the KEYBOARD + MOUSE scheme: the first pad plays beside it with the classic layout (as OpenCE adds the first gamepad
 * to the keyboard). */
const controls_map_t *controls_key_mouse_pad_map(void) {
    static controls_map_t map;
    static int ready;
    if (!ready) { controls_scheme_defaults(&map, SCHEME_CLASSIC); ijkl_look(&map); ready = 1; }
    return &map;
}

/* The extra map of every pad scheme: a keyboard or mouse that is plugged in plays beside the pad with OpenCE's own keyboard + mouse
 * defaults. Unplugged, their inputs read zero and the map does nothing. */
const controls_map_t *controls_keyboard_mouse_extra_map(void) {
    static controls_map_t map;
    static int ready;
    if (!ready) { controls_scheme_defaults(&map, SCHEME_KEY_MOUSE); ijkl_look(&map); ready = 1; }
    return &map;
}

/* The overlay of CLASSIC + MOUSE: the keyboard's rows of the extra map alone (a keyboard beside the pad still plays); its mouse rows are the scheme's own, so a remap of them is not undone. */
static const controls_map_t *keyboard_only_map(void) {
    static controls_map_t map;
    static int ready;
    if (!ready) {
        map = *controls_keyboard_mouse_extra_map();
        for (int a = 0; a < ACT_COUNT; a++)
            for (int k = 0; k < CONTROLS_SLOTS; k++)
                if (map.slot[a][k].input >= IN_MOUSE && map.slot[a][k].input < IN_MOUSE + MOUSE_INPUTS) map.slot[a][k].input = map.slot[a][k].modifier = 0;
        ready = 1;
    }
    return &map;
}

const controls_map_t *controls_overlay_map(int scheme, const controls_input_t *in) {
    if (scheme == SCHEME_KEY_MOUSE) return controls_key_mouse_pad_map();
    if (scheme == SCHEME_CLASSIC_MOUSE && in->have_mouse) return keyboard_only_map();
    return controls_keyboard_mouse_extra_map();
}

/* ---- #516 TAP / HOLD helpers ---- */
static int pad_digital_id(unsigned id) { return id >= IN_PAD && id < IN_PAD + PAD_DIGITALS; }

int controls_button_action(const controls_map_t *map, unsigned input, int hold) {
    const unsigned want = hold ? (input | BIND_HOLD) : input;
    for (int a = 0; a < ACT_COUNT; a++)
        for (int s = 0; s < CONTROLS_SLOTS; s++) {
            const controls_binding_t *b = &map->slot[a][s];
            if (b->input == want && !b->modifier) return a;
        }
    return -1;
}

int controls_action_holdable(int a) {
    return !(a == ACT_FIRE || a == ACT_ZOOM || (a >= ACT_FORWARD && a <= ACT_LOOK_RIGHT));
}

void controls_button_set(controls_map_t *map, unsigned input, int hold, int action) {
    if (hold && !pad_digital_id(input)) return;
    const unsigned want = hold ? (input | BIND_HOLD) : input;
    for (int a = 0; a < ACT_COUNT; a++)
        for (int s = 0; s < CONTROLS_SLOTS; s++) {
            controls_binding_t *b = &map->slot[a][s];
            if (b->input == want && !b->modifier) b->input = 0;
        }
    if (action < 0 || action >= ACT_COUNT || (hold && !controls_action_holdable(action))) return;
    controls_bind(map, action, map->slot[action][0].input ? 1 : 0, want);   /* the first free slot, else the second */
}

int controls_button_default(int scheme, unsigned input, int hold) {
    controls_map_t d;
    controls_scheme_defaults(&d, scheme);
    return controls_button_action(&d, input, hold);
}

unsigned controls_action_input(const controls_map_t *map, int action, int hold) {
    for (int s = 0; s < CONTROLS_SLOTS; s++) {
        const controls_binding_t *b = &map->slot[action][s];
        if (b->input && !b->modifier && controls_bind_is_hold(b) == (hold != 0) && pad_digital_id(controls_bind_input(b->input))) return controls_bind_input(b->input);
    }
    return 0;
}

int controls_action_tap_deferred(const controls_map_t *map, int action) {
    const unsigned in = controls_action_input(map, action, 0);
    return in && controls_button_action(map, in, 1) >= 0;
}

/* ---- evaluation ---- */
void controls_state_reset(controls_state_t *s) { dce_memset(s, 0, sizeof(*s)); }

typedef struct { unsigned id[24]; int n; } idlist_t;
static void add(idlist_t *l, unsigned id) { if (l->n < 24) l->id[l->n++] = id; }
static int has(const idlist_t *l, unsigned id) { for (int i = 0; i < l->n; i++) if (l->id[i] == id) return 1; return 0; }

void controls_eval(const controls_map_t *map, const controls_map_t *extra, const controls_input_t *in, controls_state_t *st,
                   float dt, controls_out_t *out) {
    const controls_map_t *maps[2] = { map, extra };
    int nm = extra ? 2 : 1;
    idlist_t suppressed, modifiers_down, modifier_ids;
    dce_memset(out, 0, sizeof(*out));
    dce_memset(&suppressed, 0, sizeof(suppressed));
    dce_memset(&modifiers_down, 0, sizeof(modifiers_down));
    dce_memset(&modifier_ids, 0, sizeof(modifier_ids));
    /* chords: a binding with its modifier held takes its input from every plain binding of that input */
    for (int m = 0; m < nm; m++)
        for (int a = 0; a < ACT_COUNT; a++)
            for (int s = 0; s < CONTROLS_SLOTS; s++) {
                const controls_binding_t *b = &maps[m]->slot[a][s];
                if (!b->input || !b->modifier || controls_bind_is_hold(b)) continue;
                add(&modifier_ids, b->modifier);
                if (controls_input_value(in, b->modifier) > 0.0f && controls_input_value(in, b->input) > 0.0f) {
                    add(&suppressed, b->input);
                    add(&modifiers_down, b->modifier);
                }
            }
    /* #516 TAP / HOLD: a pad button that some map gives a HOLD binding is timed. Let go before CONTROLS_TAP_TIME it is a tap (its plain bindings fire once, on the release); held that long
     * it is a hold (its HOLD bindings are held until it is let go). A press that is a chord's modifier, or that a chord took, is neither. */
    uint32_t hold_btn = 0, btn_tap = 0, btn_fire = 0;
    for (int m = 0; m < nm; m++)
        for (int a = 0; a < ACT_COUNT; a++)
            for (int s = 0; s < CONTROLS_SLOTS; s++) {
                const controls_binding_t *b = &maps[m]->slot[a][s];
                if (b->input && !b->modifier && controls_bind_is_hold(b) && pad_digital_id(controls_bind_input(b->input))) hold_btn |= 1u << (controls_bind_input(b->input) - IN_PAD);
            }
    for (unsigned k = 0; k < PAD_DIGITALS; k++) {
        const uint32_t bit = 1u << k;
        if (!(hold_btn & bit)) { st->btn_hold[k] = 0.0f; st->btn_prev &= (uint16_t)~bit; st->btn_cancel &= (uint16_t)~bit; continue; }
        const unsigned id = IN_PAD + k;
        const int down = controls_input_value(in, id) > 0.0f, was = (st->btn_prev & bit) != 0;
        if (down && !was) { st->btn_hold[k] = 0.0f; st->btn_cancel &= (uint16_t)~bit; }
        if (down) {
            st->btn_hold[k] += dt;
            if (has(&suppressed, id) || has(&modifiers_down, id)) st->btn_cancel |= (uint16_t)bit;
            if (st->btn_hold[k] >= CONTROLS_TAP_TIME && !(st->btn_cancel & bit)) btn_fire |= bit;
            st->btn_prev |= (uint16_t)bit;
        } else {
            if (was && !(st->btn_cancel & bit) && st->btn_hold[k] < CONTROLS_TAP_TIME) btn_tap |= bit;
            st->btn_hold[k] = 0.0f;
            st->btn_prev &= (uint16_t)~bit;
        }
    }
    uint32_t phys = 0, deferred = 0, tap_bits = 0, stay_bits = 0;
    for (int a = 0; a < ACT_COUNT; a++) {
        float v = 0.0f, hv = 0.0f;
        int digital = 0, plain_down = 0, plain_modifier = 0, tap_down = 0, tap_fire = 0, hold_fire = 0;
        for (int m = 0; m < nm; m++)
            for (int s = 0; s < CONTROLS_SLOTS; s++) {
                const controls_binding_t *b = &maps[m]->slot[a][s];
                if (!b->input) continue;
                if (controls_bind_is_hold(b)) {   /* a HOLD: held from CONTROLS_TAP_TIME until the button is let go */
                    const unsigned id = controls_bind_input(b->input);
                    if (!b->modifier && pad_digital_id(id) && ((btn_fire >> (id - IN_PAD)) & 1u)) { const float raw = controls_input_value(in, id); if (raw > hv) hv = raw; hold_fire = 1; }
                    continue;
                }
                if (is_motion(b->input)) {
                    if (b->input == IN_MOUSE + MOUSE_MOVE_LEFT || b->input == IN_MOUSE + MOUSE_MOVE_RIGHT) out->mouse_look[0] = in->mouse_dx;
                    else out->mouse_look[1] = in->mouse_dy;
                    continue;
                }
                float raw = controls_input_value(in, b->input);
                if (!b->modifier) {
                    if (pad_digital_id(b->input) && ((hold_btn >> (b->input - IN_PAD)) & 1u)) {   /* a TAP: acts on the release */
                        const unsigned k = b->input - IN_PAD;
                        if ((btn_tap >> k) & 1u) tap_fire = 1;
                        if (raw > 0.0f && !has(&suppressed, b->input)) tap_down = 1;
                        continue;
                    }
                    if (raw > 0.0f) plain_down = 1;
                    if (has(&modifier_ids, b->input)) plain_modifier = 1;
                    if (has(&suppressed, b->input)) raw = 0.0f;
                } else if (!(controls_input_value(in, b->modifier) > 0.0f)) {
                    raw = 0.0f;
                }
                if (raw > v) { v = raw; digital = controls_input_is_digital(b->input); }
            }
        if (v > 1.0f) v = 1.0f;
        if (hold_fire && hv > v) { v = hv > 1.0f ? 1.0f : hv; digital = 1; }
        out->value[a] = v;
        if (digital && v > 0.0f) out->digital |= 1u << a;
        if (plain_down) phys |= 1u << a;
        if (plain_modifier) deferred |= 1u << a;
        if (tap_fire) tap_bits |= 1u << a;
        /* the jump (a vehicle's handbrake), the reload / action (level.c reload_command times it itself) and the zoom (the horn, controls_vehicle_map) read the button while it is down;
         * their tap is still the release's press */
        if (tap_down && (a == ACT_JUMP || a == ACT_RELOAD || a == ACT_ZOOM)) stay_bits |= 1u << a;
    }
    uint32_t held = 0;
    for (int a = 0; a < ACT_COUNT; a++) {
        uint32_t bit = 1u << a;
        int down = (phys & bit) != 0, was = (st->phys_prev & bit) != 0;
        if (deferred & bit) {
            /* a tap on release: the melee button that is also a chord's modifier */
            if (down && !was) { st->hold[a] = 0.0f; st->cancelled[a] = 0; }
            if (down) {
                st->hold[a] += dt;
                if (st->hold[a] >= CONTROLS_TAP_TIME) st->cancelled[a] = 1;
                for (int m = 0; m < nm; m++)
                    for (int s = 0; s < CONTROLS_SLOTS; s++) {
                        unsigned id = maps[m]->slot[a][s].input;
                        if (id && !maps[m]->slot[a][s].modifier && has(&modifiers_down, (unsigned)controls_bind_input(id))) st->cancelled[a] = 1;
                    }
            } else if (was && !st->cancelled[a] && st->hold[a] < CONTROLS_TAP_TIME) {
                out->pressed |= bit;
            }
            out->value[a] = 0.0f;
        } else if (out->value[a] > 0.0f) {
            held |= bit;
        }
    }
    out->held = held | stay_bits;
    out->pressed |= (held & ~st->held_prev) | tap_bits;
    out->released = st->held_prev & ~held;
    st->held_prev = held;
    st->phys_prev = phys;
}

/* ---- text ---- */
static const char *const action_names[ACT_COUNT] = {
    "MOVE FORWARD", "MOVE BACK", "STRAFE LEFT", "STRAFE RIGHT", "LOOK UP", "LOOK DOWN", "LOOK LEFT", "LOOK RIGHT",
    "JUMP", "CROUCH", "FIRE", "THROW GRENADE", "MELEE", "RELOAD",
#if DCE_MULTIPLAYER
    "ZOOM / LEFT GUN",   /* #530: with a gun in each hand the zoom input is the left gun's trigger */
#else
    "ZOOM",
#endif
    "SWITCH WEAPON", "SWITCH GRENADE", "FLASHLIGHT"
};
static const char *const scheme_names[CONTROLS_SCHEMES] = {
    "CLASSIC (STICK MOVES)", "SOUTHPAW (STICK LOOKS)", "DUAL STICK", "KEYBOARD + MOUSE", "CLASSIC + MOUSE"
};

const char *controls_action_name(int a) { return a >= 0 && a < ACT_COUNT ? action_names[a] : "?"; }
const char *controls_scheme_name(int s) { return s >= 0 && s < CONTROLS_SCHEMES ? scheme_names[s] : "?"; }

static const char *const pad_names[PAD_INPUTS] = {
    "A", "B", "X", "Y", "D-PAD UP", "D-PAD DOWN", "D-PAD LEFT", "D-PAD RIGHT", "LT", "RT",
    "STICK UP", "STICK DOWN", "STICK LEFT", "STICK RIGHT", "2ND STICK UP", "2ND STICK DOWN", "2ND STICK LEFT", "2ND STICK RIGHT"
};
static const char *const mouse_names[MOUSE_INPUTS] = {
    "MOUSE LEFT", "MOUSE MIDDLE", "MOUSE RIGHT", "MOUSE SIDE", "WHEEL UP", "WHEEL DOWN", "WHEEL", "MOUSE LEFT", "MOUSE RIGHT", "MOUSE UP", "MOUSE DOWN"
};

static const char *key_name(unsigned k, char *buf) {
    if (k >= 0x04 && k <= 0x1d) { buf[0] = (char)('A' + k - 0x04); buf[1] = 0; return buf; }
    if (k >= 0x1e && k <= 0x26) { buf[0] = (char)('1' + k - 0x1e); buf[1] = 0; return buf; }
    if (k == 0x27) return "0";
    if (k >= 0x3a && k <= 0x45) { snprintf(buf, 8, "F%u", k - 0x3a + 1); return buf; }
    if (k >= 0x59 && k <= 0x61) { snprintf(buf, 8, LA("PAD %u"), k - 0x59 + 1); return buf; }
    switch (k) {
    case 0x28: return "ENTER"; case 0x29: return "ESCAPE"; case 0x2a: return "BACKSPACE"; case 0x2b: return "TAB"; case 0x2c: return "SPACE";
    case 0x2d: return "-"; case 0x2e: return "="; case 0x2f: return "["; case 0x30: return "]"; case 0x31: return "\\";
    case 0x33: return ";"; case 0x34: return "'"; case 0x35: return "`"; case 0x36: return ","; case 0x37: return "."; case 0x38: return "/";
    case 0x39: return "CAPS LOCK"; case 0x49: return "INSERT"; case 0x4a: return "HOME"; case 0x4b: return "PAGE UP"; case 0x4c: return "DELETE";
    case 0x4d: return "END"; case 0x4e: return "PAGE DOWN"; case 0x4f: return "RIGHT"; case 0x50: return "LEFT"; case 0x51: return "DOWN"; case 0x52: return "UP";
    case 0x62: return "PAD 0"; case 0x63: return "PAD .";
    case KEY_LCTRL: return "LEFT CTRL"; case KEY_LSHIFT: return "LEFT SHIFT"; case KEY_LALT: return "LEFT ALT";
    case KEY_RCTRL: return "RIGHT CTRL"; case KEY_RSHIFT: return "RIGHT SHIFT"; case KEY_RALT: return "RIGHT ALT";
    }
    snprintf(buf, 12, LA("KEY %02X"), k);
    return buf;
}

static const char *input_name(unsigned input, char *tmp) {
    if (input >= IN_PAD && input < IN_PAD + PAD_INPUTS) return pad_names[input - IN_PAD];
    if (input >= IN_MOUSE && input < IN_MOUSE + MOUSE_INPUTS) return mouse_names[input - IN_MOUSE];
    if (input >= IN_KEY && input < IN_KEY + 256) return key_name(input - IN_KEY, tmp);
    return "NONE";
}

void controls_input_name(unsigned input, char *out, size_t size) {
    char tmp[16];
    snprintf(out, size, "%s", input_name(input, tmp));
}

/* #335: the same name in the language in use (LA: the tables loaded, English the text itself). A key made from a number (PAD 3, KEY 4A, F5) came out of LA's own format already. The VMU and
 * the help hints keep controls_input_name (English: the VMU font has no other letters). */
void controls_input_name_lang(unsigned input, char *out, size_t size) {
    char tmp[16];
    snprintf(out, size, "%s", LA(input_name(input, tmp)));
}

void controls_binding_text(const controls_map_t *map, int action, char *out, size_t size) {
    size_t used = 0;
    out[0] = 0;
    for (int s = 0; s < CONTROLS_SLOTS; s++) {
        const controls_binding_t *b = &map->slot[action][s];
        char a[24], c[24];
        if (!b->input) continue;
        controls_input_name_lang(controls_bind_input(b->input), a, sizeof(a));   /* #335: each input in the player's language (the BUTTON GUIDE and the pause overlay), a composed binding had no row of its own */
        if (b->modifier) { controls_input_name_lang(b->modifier, c, sizeof(c)); used += (size_t)snprintf(out + used, size - used, "%s%s + %s", used ? " / " : "", a, c); }
        else {
            /* #516: a button that has a HOLD names which of the two this is: "D-PAD LEFT (HOLD)" / "D-PAD LEFT (TAP)" */
            const int hold = controls_bind_is_hold(b), tap = !hold && pad_digital_id(b->input) && controls_button_action(map, b->input, 1) >= 0;
            used += (size_t)snprintf(out + used, size - used, "%s%s%s", used ? " / " : "", a, hold ? LA(" (HOLD)") : tap ? LA(" (TAP)") : "");
        }
        if (used >= size) { out[size - 1] = 0; return; }
    }
    if (!used) snprintf(out, size, "%s", LA("NOT SET"));
}

void controls_hint_text(const controls_map_t *map, int action, char *out, size_t size) {
    const controls_binding_t *b = map->slot[action][0].input ? &map->slot[action][0] : &map->slot[action][1];
    char a[24], c[24];
    out[0] = 0;
    if (!b->input) { snprintf(out, size, "NOT SET"); return; }
    controls_input_name(controls_bind_input(b->input), a, sizeof(a));
    const int hold = controls_bind_is_hold(b);
    if (b->modifier) { controls_input_name(b->modifier, c, sizeof(c)); snprintf(out, size, "%s%s AND %s", hold ? "HOLD " : "", c, a); }   /* the VMU's: English (its font, vmu_bio_hint_text's "HOLD ") */
    else snprintf(out, size, "%s%s", hold ? "HOLD " : "", a);
}

void controls_device_text(const controls_map_t *map, int action, char *out, size_t size) {
    const unsigned in = controls_bind_input(map->slot[action][0].input ? map->slot[action][0].input : map->slot[action][1].input);
    int second = 0;
    for (int a = 0; a < ACT_COUNT; a++)
        for (int s = 0; s < CONTROLS_SLOTS; s++)
            if (controls_bind_input(map->slot[a][s].input) >= IN_PAD + PAD_RS_UP && controls_bind_input(map->slot[a][s].input) <= IN_PAD + PAD_RS_RIGHT) second = 1;
    const char *word = NULL;
    if (in >= IN_PAD + PAD_LS_UP && in <= IN_PAD + PAD_LS_RIGHT) word = second ? "the left stick" : "the stick";
    else if (in >= IN_PAD + PAD_RS_UP && in <= IN_PAD + PAD_RS_RIGHT) word = "the right stick";
    else if (in >= IN_PAD + PAD_DUP && in <= IN_PAD + PAD_DRIGHT) word = "the D-pad";
    else if (in >= IN_PAD + PAD_A && in <= IN_PAD + PAD_Y) word = "the face buttons";
    else if (in >= IN_MOUSE && in < IN_MOUSE + MOUSE_INPUTS) word = "the mouse";
    if (word) { snprintf(out, size, "%s", word); return; }
    if (in >= IN_KEY && in < IN_KEY + 256) {   /* the group's four keys in W A S D order */
        static const uint8_t group[2][4] = { { ACT_FORWARD, ACT_STRAFE_LEFT, ACT_BACK, ACT_STRAFE_RIGHT }, { ACT_LOOK_UP, ACT_LOOK_LEFT, ACT_LOOK_DOWN, ACT_LOOK_RIGHT } };
        const uint8_t *g = group[action >= ACT_LOOK_UP];
        size_t used = (size_t)snprintf(out, size, "the");
        for (int k = 0; k < 4 && used < size; k++) {
            const unsigned key = map->slot[g[k]][0].input >= IN_KEY && map->slot[g[k]][0].input < IN_KEY + 256 ? map->slot[g[k]][0].input : map->slot[g[k]][1].input;
            char name[24];
            controls_input_name(key, name, sizeof(name));
            used += (size_t)snprintf(out + used, size - used, " %s", name);
        }
        if (used < size) snprintf(out + used, size - used, " keys");
        return;
    }
    controls_binding_text(map, action, out, size);
}

int controls_input_icon(unsigned input) {
    switch (input) {
    case IN_PAD + PAD_A: return 0;
    case IN_PAD + PAD_B: return 1;
    case IN_PAD + PAD_X: return 2;
    case IN_PAD + PAD_Y: return 3;
    case IN_PAD + PAD_L: return 6;
    case IN_PAD + PAD_R: return 7;
    }
    return -1;
}

int controls_second_stick_mode;
int controls_rod_mode;
int controls_second_stick_decide(int mode, unsigned caps, int seen) {
    if (mode == STICK2_ON) return 1;
    if (mode == STICK2_OFF) return 0;
    return seen || ((caps & CONTROLS_CAPS_ANALOG2) == CONTROLS_CAPS_ANALOG2 && controls_caps_trusted(caps));
}

int controls_dual_fallback(int scheme, const controls_input_t *in) { return scheme == SCHEME_DUAL_STICK && in->have_pad && !in->second_stick; }

int controls_scheme_effective(int scheme, const controls_input_t *in) {
    if (controls_dual_fallback(scheme, in)) return SCHEME_CLASSIC;
    if (scheme == SCHEME_CLASSIC_MOUSE && !in->have_mouse) return SCHEME_CLASSIC;   /* no mouse: nobody could look; the saved choice stays */
    return scheme;
}

const controls_map_t *controls_effective_map(const controls_map_t *maps, int scheme, const controls_input_t *in) {
    const int eff = controls_scheme_effective(scheme, in);
    if (controls_dual_fallback(scheme, in) || (eff == SCHEME_CLASSIC && in->have_rod)) return dpad_look_map();   /* #578 */
    return &maps[eff];
}

#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
/* #530 dual wield, Halo 2: the left trigger fires the left gun (the right mouse button on a PC). The port has the one ZOOM action for that trigger (a gun in each hand has no zoom), so while two guns are held
 * ZOOM is the left hand's fire, held and immediate. Halo 2 forbids a grenade with both hands full: every grenade binding is off while two guns are held, which also frees the left trigger's hold and the right mouse
 * button, and the right mouse button becomes a second ZOOM input (the left gun). Nothing else changes, and a binding the player moved is kept as it is. */
const controls_map_t *controls_dual_map(const controls_map_t *map, controls_map_t *out) {
    *out = *map;
    int mouse_right_grenade = 0;
    for (int s = 0; s < CONTROLS_SLOTS; s++) {
        controls_binding_t *g = &out->slot[ACT_GRENADE][s];
        mouse_right_grenade |= !g->modifier && g->input == MOUSE(MOUSE_BTN_RIGHT);
        g->input = 0; g->modifier = 0;
    }
    if (mouse_right_grenade) {
        out->slot[ACT_ZOOM][1].input = MOUSE(MOUSE_BTN_RIGHT);
        out->slot[ACT_ZOOM][1].modifier = 0;
    }
    return out;
}
#endif

/* #347, OpenCE xinput_sdl.c:853-868 + 1055-1090 wheel_update: a scroll switches once; the wheel must be still for CONTROLS_WHEEL_GAP before the next one counts. The notches of the scroll's
 * later frames are swallowed. */
int controls_wheel_step(controls_wheel_t *w, int raw, float dt) {
    if (w->scrolling) {
        if (raw) w->still = 0.0f;
        else if ((w->still += dt) >= CONTROLS_WHEEL_GAP) w->scrolling = 0;
        return 0;
    }
    if (!raw) return 0;
    w->scrolling = 1;
    w->still = 0.0f;
    return raw > 0 ? 1 : -1;
}

/* ---- FISHING ROD (EXP) layer (controls.h) ---- */
void controls_rod_reset(controls_rod_t *r) { dce_memset(r, 0, sizeof(*r)); }

void controls_rod_step(controls_rod_t *r, controls_input_t *in, float dt) {
    const float raw[3] = { in->rod_raw[0], in->rod_raw[1], in->rod_raw[2] };
    if (!r->primed) {   /* the first poll: g starts at the reading (no ramp from zero that would look like a flick) */
        r->primed = 1;
        for (int i = 0; i < 3; i++) r->g[i] = raw[i];
    }
    /* a flick: the reading against the tilt so far (the high-pass, taken before this poll moves the low-pass) past ROD_FLICK, one press per ROD_LOCKOUT. A tilt alone is at most
     * 1 G (ROD_G_COUNTS) from any rest, far under ROD_FLICK, so no "the tilt stayed put" test is needed (the spec's 25 % test would refuse a real flick: its first frame moves g by 20 % of it) */
    float h[3];
    for (int i = 0; i < 3; i++) h[i] = raw[i] - r->g[i];
    in->rod_melee = 0;
    if (r->melee_wait > 0.0f) r->melee_wait -= dt;
    if (r->melee_wait <= 0.0f && shz_mag_sqr3f(h[0], h[1], h[2]) > ROD_FLICK * ROD_FLICK) {
        in->rod_melee = 1;
        r->melee_wait = ROD_LOCKOUT;
    }
    const float k = 1.0f - shz_expf(-dt * (1.0f / ROD_TAU));
    for (int i = 0; i < 3; i++) r->g[i] += h[i] * k;
    if (!r->auto_ok) {   /* the automatic level: the rod held STILL for ROD_AUTO_TIME (fuzz 2026-11-14: a level taken mid-swing turned the view for good, until LEVEL ROD) */
        r->seen_t = shz_mag_sqr3f(h[0], h[1], h[2]) < ROD_STILL * ROD_STILL ? r->seen_t + dt : 0.0f;
        if (r->seen_t >= ROD_AUTO_TIME) { r->auto_ok = 1; for (int i = 0; i < 3; i++) r->auto_rest[i] = r->g[i]; }
    }
    const int fire = in->rod_reel > ROD_REEL_FIRE;   /* the value IS the speed, held 100 ms between updates */
    in->rod_fire_pressed = (uint8_t)(fire && !r->fire);
    in->rod_fire = (uint8_t)fire;
    r->fire = fire;
    for (int i = 0; i < 3; i++) { in->rod_g[i] = r->g[i]; in->rod_auto_rest[i] = r->auto_rest[i]; }
    in->rod_auto_ok = (uint8_t)r->auto_ok;
}

static float rod_rate(float tilt) {   /* counts of tilt -> 0..1, the dead zone taken out as the stick's */
    const float a = shz_fabsf(tilt) * (1.0f / ROD_G_COUNTS);
    return a < ROD_DEAD ? 0.0f : shz_clampf((a - ROD_DEAD) * (1.0f / (1.0f - ROD_DEAD)), 0.0f, 1.0f);
}

static void rod_look(controls_out_t *co, int action, float v) {
    if (v <= co->value[action]) return;
    co->value[action] = v;
    co->held |= 1u << action;
    co->digital &= ~(1u << action);   /* analog: the stick curve, not the button ramp */
}

void controls_rod_apply(controls_out_t *co, const controls_input_t *in, const int8_t *rest) {
    if (!in->have_rod) return;
    if (rest || in->rod_auto_ok) {   /* no level yet (the first ROD_AUTO_TIME): no tilt look */
        float t[3];
        for (int i = 0; i < 3; i++) t[i] = in->rod_g[i] - (rest ? (float)rest[i] : in->rod_auto_rest[i]);
        const float pitch = ROD_SIGN_PITCH * t[2], roll = ROD_SIGN_ROLL * t[0];
        rod_look(co, pitch > 0.0f ? ACT_LOOK_UP : ACT_LOOK_DOWN, rod_rate(pitch));
        rod_look(co, roll > 0.0f ? ACT_LOOK_RIGHT : ACT_LOOK_LEFT, rod_rate(roll));
    }
    if ((co->pressed & (1u << ACT_MELEE)) && !in->have_mouse && !in->have_keyboard) {   /* the melee button's tap is the grenade: the swing is the melee (its hold stays the light, #292).
        * Only the rod's own (fuzz 2026-11-14: with a mouse or keyboard in, their melee button turned into a grenade too); those have their own grenade binding, so the rod's B stays melee then */
        co->pressed = (co->pressed & ~(1u << ACT_MELEE)) | 1u << ACT_GRENADE;
        co->held |= 1u << ACT_GRENADE;
        co->value[ACT_GRENADE] = 1.0f;
    }
    if (in->rod_melee) co->pressed |= 1u << ACT_MELEE;
    if (in->rod_fire) {
        co->held |= 1u << ACT_FIRE;
        co->value[ACT_FIRE] = 1.0f;
        co->digital |= 1u << ACT_FIRE;
        if (in->rod_fire_pressed) co->pressed |= 1u << ACT_FIRE;
    }
}

void controls_input_off(controls_out_t *out) {
    const uint32_t keep = (1u << ACT_LOOK_UP) | (1u << ACT_LOOK_DOWN) | (1u << ACT_LOOK_LEFT) | (1u << ACT_LOOK_RIGHT);
    out->held &= keep; out->pressed &= keep; out->released &= keep;
    for (int a = 0; a < ACT_COUNT; a++) if (!((keep >> a) & 1u)) out->value[a] = 0.0f;
}

unsigned controls_look_latch(const controls_out_t *out, float threshold) {
    unsigned bits = 0;
    for (int a = ACT_LOOK_UP; a <= ACT_LOOK_RIGHT; a++) if (out->value[a] > threshold) bits |= 1u << (a - ACT_LOOK_UP);
    /* a look bound to the mouse reads in mouse_look (pixels, right and down positive), not in value: facing_delta of any size counts (player_control.c:1776-1793: > 0 / < 0) */
    if (out->mouse_look[0] > 0.0f) bits |= 1u << (ACT_LOOK_RIGHT - ACT_LOOK_UP);
    if (out->mouse_look[0] < 0.0f) bits |= 1u << (ACT_LOOK_LEFT - ACT_LOOK_UP);
    if (out->mouse_look[1] > 0.0f) bits |= 1u << (ACT_LOOK_DOWN - ACT_LOOK_UP);
    if (out->mouse_look[1] < 0.0f) bits |= 1u << (ACT_LOOK_UP - ACT_LOOK_UP);
    return bits;
}

void controls_vehicle_map(const controls_out_t *co, controls_vehicle_t *out) {
    out->throttle = co->value[ACT_FORWARD] - co->value[ACT_BACK];
    out->strafe = co->value[ACT_STRAFE_LEFT] - co->value[ACT_STRAFE_RIGHT];   /* OpenCE input_abstraction.c :643-651: strafe is positive to the LEFT (unit throttle.j) */
    out->look_yaw = co->value[ACT_LOOK_RIGHT] - co->value[ACT_LOOK_LEFT];
    out->look_pitch = co->value[ACT_LOOK_UP] - co->value[ACT_LOOK_DOWN];
    out->brake = (int)((co->held >> ACT_JUMP) & 1u);
    out->crouch = (int)((co->held >> ACT_CROUCH) & 1u);
    out->action_pressed = (int)((co->pressed >> ACT_RELOAD) & 1u);
    out->horn = (int)((co->held >> ACT_ZOOM) & 1u) && !((co->held >> ACT_FIRE) & 1u);   /* Halo: DCE DEPARTURE (no CE source): the horn, LT / Z held; RT held is the debug chord */
}

void controls_bind(controls_map_t *map, int action, int slot, unsigned input) {
    if (action < 0 || action >= ACT_COUNT || slot < 0 || slot >= CONTROLS_SLOTS) return;
    map->slot[action][slot].input = (uint16_t)input;
    map->slot[action][slot].modifier = 0;
}

static unsigned clean_input(unsigned id) {
    if (id >= IN_PAD && id < IN_PAD + PAD_INPUTS) return id;
    if (id >= IN_KEY && id < IN_KEY + 256) return id;
    if (id >= IN_MOUSE && id < IN_MOUSE + MOUSE_INPUTS) return id;
    return 0;
}

void controls_map_sanitize(controls_map_t *map) {
    for (int a = 0; a < ACT_COUNT; a++)
        for (int s = 0; s < CONTROLS_SLOTS; s++) {
            controls_binding_t *b = &map->slot[a][s];
            const unsigned hold = b->input & BIND_HOLD, plain = clean_input(b->input & ~BIND_HOLD);
            b->input = (uint16_t)(plain && (!hold || pad_digital_id(plain)) ? (plain | hold) : plain);   /* #516: only a pad button keeps a HOLD bit */
            b->modifier = (uint16_t)(b->input ? clean_input(b->modifier) : 0);
            if (is_motion(b->modifier)) b->modifier = 0;
        }
}

void controls_stick2_absent(controls_stick2_t *st) { st->valid = 0; }
int controls_stick2_poll(controls_stick2_t *st, const void *id, unsigned caps, int8_t rx, int8_t ry, int8_t *rest_rx, int8_t *rest_ry) {
    if (!st->valid || st->id != id || st->caps != caps) { dce_memset(st, 0, sizeof(*st)); st->id = id; st->caps = caps; st->valid = 1; }
    if (!st->rest_set) { st->rest_rx = rx; st->rest_ry = ry; st->rest_set = 1; }
    if (abs(rx - st->rest_rx) >= 48 || abs(ry - st->rest_ry) >= 48) st->seen = 1;
    *rest_rx = st->rest_rx; *rest_ry = st->rest_ry;
    return st->seen;
}
