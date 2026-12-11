/* Host test for src/controls.c.
 *   gcc -std=c11 -Wall -Wextra -Werror -Isrc tests/controls_test.c src/controls.c -o build/controls_test */
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "controls.h"
#include "vmu_bio.h"
#include "vmu_font.h"

static controls_input_t in;
static controls_state_t st;
static controls_out_t out;
static controls_map_t map;
static int use_extra;

static void begin(int scheme) {
    controls_scheme_defaults(&map, scheme);
    memset(&in, 0, sizeof(in));
    in.have_pad = 1;
    use_extra = scheme == SCHEME_KEY_MOUSE;
    controls_state_reset(&st);
}
static void frame(float dt) { controls_eval(&map, use_extra ? controls_key_mouse_pad_map() : NULL, &in, &st, dt, &out); }
static void button(unsigned pad_id, int down) {
    unsigned bit = pad_id - IN_PAD;
    if (down) in.pad |= 1u << bit; else in.pad &= ~(1u << bit);
}
static void key(unsigned usage, int down) {
    if (down) in.keys[usage >> 3] |= (uint8_t)(1u << (usage & 7)); else in.keys[usage >> 3] &= (uint8_t)~(1u << (usage & 7));
}
#define HELD(a) ((out.held >> (a)) & 1u)
#define PRESSED(a) ((out.pressed >> (a)) & 1u)

static void test_classic(void) {   /* CLASSIC (STICK MOVES), user 2026-10-23: the stick walks, the D-pad looks, the face diamond is the action diamond */
    begin(SCHEME_CLASSIC);
    in.ly = -128;   /* stick up */
    frame(0.033f);
    assert(out.value[ACT_FORWARD] > 0.999f && out.value[ACT_BACK] == 0.0f);
    in.ly = -10;    /* inside the dead zone */
    frame(0.033f);
    assert(out.value[ACT_FORWARD] == 0.0f);
    in.ly = 0; in.lx = 127;
    frame(0.033f);
    assert(out.value[ACT_STRAFE_RIGHT] > 0.99f && out.value[ACT_LOOK_RIGHT] == 0.0f);   /* the stick strafes, the D-pad looks */
    in.lx = 0; button(IN_PAD + PAD_DRIGHT, 1); button(IN_PAD + PAD_DUP, 1);
    frame(0.033f);
    assert(out.value[ACT_LOOK_RIGHT] == 1.0f && out.value[ACT_LOOK_UP] == 1.0f && ((out.digital >> ACT_LOOK_UP) & 1u));
    assert(!((out.digital >> ACT_FORWARD) & 1u) && !HELD(ACT_MELEE) && !HELD(ACT_CROUCH));
    button(IN_PAD + PAD_DRIGHT, 0); button(IN_PAD + PAD_DUP, 0); button(IN_PAD + PAD_DDOWN, 1);
    frame(0.033f);
    assert(HELD(ACT_LOOK_DOWN) && !HELD(ACT_JUMP));   /* the D-pad down looks down, it no longer jumps */
    button(IN_PAD + PAD_DDOWN, 0); button(IN_PAD + PAD_Y, 1);
    frame(0.033f);
    assert(HELD(ACT_JUMP) && !PRESSED(ACT_JUMP) && !HELD(ACT_LOOK_DOWN));   /* Y (top of the diamond): jump is a tap, it fires on the release (#516) */
    button(IN_PAD + PAD_Y, 0);
    frame(0.033f);
    assert(PRESSED(ACT_JUMP) && !HELD(ACT_JUMP));
    button(IN_PAD + PAD_X, 1);
    frame(0.033f);
    assert(PRESSED(ACT_RELOAD) && HELD(ACT_RELOAD) && !HELD(ACT_LOOK_LEFT));   /* X is reload / use: a plain press (its hold is empty since 2026-12-08); the level reads it while it is down */
    button(IN_PAD + PAD_X, 0);
    frame(0.033f);
    assert(!PRESSED(ACT_RELOAD) && !HELD(ACT_RELOAD));
    button(IN_PAD + PAD_B, 1);
    frame(0.033f);
    button(IN_PAD + PAD_B, 0);
    frame(0.033f);
    assert(PRESSED(ACT_MELEE));   /* B is the melee tap (on release) */
    button(IN_PAD + PAD_B, 1); button(IN_PAD + PAD_L, 1);
    frame(0.033f);
    assert(!HELD(ACT_GRENADE) && HELD(ACT_ZOOM));   /* #516: the grenade chord is gone, B + L is a zoom with the B held */
    button(IN_PAD + PAD_B, 0); button(IN_PAD + PAD_L, 0);
    frame(0.033f);
    button(IN_PAD + PAD_A, 1);   /* A (bottom of the diamond): a tap crouches, a hold swaps */
    frame(0.033f);
    button(IN_PAD + PAD_A, 0);
    frame(0.033f);
    assert(PRESSED(ACT_CROUCH));
}

static void test_face_move(void) {   /* the requested scheme: X left, Y forward, B right, A back, stick looks, D-pad has the old face actions */
    begin(SCHEME_FACE_MOVE);
    button(IN_PAD + PAD_Y, 1);
    frame(0.033f);
    assert(HELD(ACT_FORWARD) && !HELD(ACT_BACK));
    button(IN_PAD + PAD_Y, 0); button(IN_PAD + PAD_A, 1); button(IN_PAD + PAD_X, 1);
    frame(0.033f);
    assert(HELD(ACT_BACK) && HELD(ACT_STRAFE_LEFT) && !HELD(ACT_STRAFE_RIGHT) && !HELD(ACT_JUMP));   /* A is movement now, not jump */
    button(IN_PAD + PAD_A, 0); button(IN_PAD + PAD_X, 0);
    in.ly = -128; in.lx = -128;
    frame(0.033f);
    assert(out.value[ACT_LOOK_UP] > 0.99f && out.value[ACT_LOOK_LEFT] > 0.99f && out.value[ACT_FORWARD] == 0.0f);   /* stick: analog look both axes */
    assert(!((out.digital >> ACT_LOOK_UP) & 1u));
    in.ly = 0; in.lx = 0;
    button(IN_PAD + PAD_DUP, 1);
    frame(0.033f);
    assert(HELD(ACT_JUMP) && !PRESSED(ACT_JUMP));   /* #516: jump is the tap of D-pad up (its hold is the flashlight): it fires on the release, held while down (a vehicle's handbrake) */
    frame(0.033f);
    assert(HELD(ACT_JUMP) && !PRESSED(ACT_JUMP));
    button(IN_PAD + PAD_DUP, 0); button(IN_PAD + PAD_DLEFT, 1);
    frame(0.033f);
    assert(PRESSED(ACT_JUMP) && !HELD(ACT_JUMP) && PRESSED(ACT_RELOAD));   /* D-pad left reloads on the press: its hold is empty since 2026-12-08 */
    button(IN_PAD + PAD_DLEFT, 0);
    frame(0.033f);
    assert(!PRESSED(ACT_RELOAD) && !HELD(ACT_RELOAD));
}

/* #516: every button of the D-pad diamond is a TAP (fires on the release, under CONTROLS_TAP_TIME) and a HOLD (fires once at CONTROLS_TAP_TIME, held until let go). */
static void hold_pair(int scheme, unsigned pad, int tap, int hold) {
    begin(scheme);
    button(pad, 1);
    frame(0.1f);
    assert(!PRESSED(tap) && !PRESSED(hold) && !HELD(hold));       /* undecided */
    button(pad, 0);
    frame(0.033f);
    assert(PRESSED(tap) && !PRESSED(hold));                       /* a tap, on the release */
    frame(0.033f);
    assert(!PRESSED(tap));
    button(pad, 1);
    frame(0.2f);
    assert(!HELD(hold));
    frame(0.2f);
    assert(PRESSED(hold) && HELD(hold) && !PRESSED(tap));         /* 0.4 s: the hold */
    frame(0.2f);
    assert(HELD(hold) && !PRESSED(hold));                         /* once, then held */
    button(pad, 0);
    frame(0.033f);
    assert(!HELD(hold) && !PRESSED(tap) && !PRESSED(hold));       /* a hold is no tap on its release */
}
static void test_tap_and_hold(void) {
    hold_pair(SCHEME_FACE_MOVE, IN_PAD + PAD_DUP, ACT_JUMP, ACT_FLASHLIGHT);
    hold_pair(SCHEME_FACE_MOVE, IN_PAD + PAD_L, ACT_ZOOM, ACT_GRENADE);   /* 2026-12-08: LT a tap zooms, a hold throws */
    hold_pair(SCHEME_FACE_MOVE, IN_PAD + PAD_DRIGHT, ACT_MELEE, ACT_SWITCH_GRENADE);
    hold_pair(SCHEME_FACE_MOVE, IN_PAD + PAD_DDOWN, ACT_CROUCH, ACT_SWITCH_WEAPON);
    hold_pair(SCHEME_CLASSIC, IN_PAD + PAD_Y, ACT_JUMP, ACT_FLASHLIGHT);
    hold_pair(SCHEME_CLASSIC, IN_PAD + PAD_L, ACT_ZOOM, ACT_GRENADE);
    hold_pair(SCHEME_CLASSIC, IN_PAD + PAD_B, ACT_MELEE, ACT_SWITCH_GRENADE);
    hold_pair(SCHEME_CLASSIC, IN_PAD + PAD_A, ACT_CROUCH, ACT_SWITCH_WEAPON);
    /* the reload button's hold is empty: a plain press, reload at once and held while down (the pick-up hold times it), no grenade however long */
    for (int s = 0; s < 2; s++) {
        const unsigned reload = IN_PAD + (s ? PAD_X : PAD_DLEFT);
        begin(s ? SCHEME_CLASSIC : SCHEME_FACE_MOVE);
        assert(controls_button_action(&map, reload, 1) == -1 && controls_button_action(&map, reload, 0) == ACT_RELOAD);
        button(reload, 1);
        frame(0.033f);
        assert(PRESSED(ACT_RELOAD) && HELD(ACT_RELOAD));
        frame(0.5f);
        assert(HELD(ACT_RELOAD) && !PRESSED(ACT_RELOAD) && !HELD(ACT_GRENADE) && !PRESSED(ACT_GRENADE));
        button(reload, 0);
        frame(0.033f);
        assert(!HELD(ACT_RELOAD) && !PRESSED(ACT_RELOAD) && !PRESSED(ACT_GRENADE));
    }
    /* RT fires at once; LT's zoom is its tap (on the release) and is held while LT is down (the horn reads it); no chord with the diamond */
    begin(SCHEME_FACE_MOVE);
    button(IN_PAD + PAD_R, 1);
    frame(0.033f);
    assert(HELD(ACT_FIRE) && PRESSED(ACT_FIRE));
    button(IN_PAD + PAD_R, 0); button(IN_PAD + PAD_L, 1);
    frame(0.033f);
    assert(HELD(ACT_ZOOM) && !PRESSED(ACT_ZOOM) && !PRESSED(ACT_GRENADE));
    {
        controls_vehicle_t cv;
        controls_vehicle_map(&out, &cv);
        assert(cv.horn);                                          /* the Warthog's horn sounds from the press, as before */
        frame(0.4f);
        controls_vehicle_map(&out, &cv);
        assert(cv.horn && HELD(ACT_GRENADE));                     /* held on: still the horn (a driver throws nothing) */
        button(IN_PAD + PAD_R, 1);
        frame(0.033f);
        controls_vehicle_map(&out, &cv);
        assert(!cv.horn && HELD(ACT_FIRE));                       /* RT held: no horn (the LT + RT debug chord) */
        button(IN_PAD + PAD_R, 0); button(IN_PAD + PAD_L, 0);
        frame(0.033f);
        assert(!HELD(ACT_ZOOM) && !PRESSED(ACT_ZOOM));            /* a hold is no zoom */
    }
    button(IN_PAD + PAD_L, 1);
    frame(0.033f);
    button(IN_PAD + PAD_L, 0);
    frame(0.033f);
    assert(PRESSED(ACT_ZOOM) && !PRESSED(ACT_GRENADE));
    /* the LT + RT perf chord (level.c perf_pad_poll) cancels LT's press: no zoom tap and no grenade hold after it */
    begin(SCHEME_CLASSIC);
    button(IN_PAD + PAD_L, 1); button(IN_PAD + PAD_R, 1);
    frame(0.1f);
    st.btn_cancel |= (uint16_t)(1u << PAD_L);
    button(IN_PAD + PAD_R, 0);
    frame(0.4f);
    assert(!HELD(ACT_GRENADE) && !PRESSED(ACT_GRENADE));
    begin(SCHEME_CLASSIC);
    button(IN_PAD + PAD_L, 1); button(IN_PAD + PAD_R, 1);
    frame(0.1f);
    st.btn_cancel |= (uint16_t)(1u << PAD_L);
    button(IN_PAD + PAD_L, 0); button(IN_PAD + PAD_R, 0);
    frame(0.033f);
    assert(!PRESSED(ACT_ZOOM) && !PRESSED(ACT_GRENADE));
    begin(SCHEME_FACE_MOVE);
    button(IN_PAD + PAD_DRIGHT, 1); button(IN_PAD + PAD_R, 1);
    frame(0.033f);
    assert(HELD(ACT_FIRE) && !PRESSED(ACT_SWITCH_GRENADE));       /* RT with the melee button held is a shot (the old chord is gone) */
    /* a hold that began as a tap too long is no tap even when let go quickly after */
    begin(SCHEME_FACE_MOVE);
    button(IN_PAD + PAD_DRIGHT, 1);
    frame(0.5f);
    button(IN_PAD + PAD_DRIGHT, 0);
    frame(0.033f);
    assert(!PRESSED(ACT_MELEE));
    /* a remapped hold: the grenade moves to the hold of D-pad down, the swap loses it */
    begin(SCHEME_FACE_MOVE);
    controls_button_set(&map, IN_PAD + PAD_DDOWN, 1, ACT_GRENADE);
    assert(controls_button_action(&map, IN_PAD + PAD_DDOWN, 1) == ACT_GRENADE && controls_button_action(&map, IN_PAD + PAD_L, 1) == ACT_GRENADE);
    assert(controls_action_tap_deferred(&map, ACT_ZOOM));
    controls_button_set(&map, IN_PAD + PAD_L, 1, -1);
    assert(controls_button_action(&map, IN_PAD + PAD_L, 1) == -1 && controls_button_action(&map, IN_PAD + PAD_L, 0) == ACT_ZOOM);
    assert(!controls_action_tap_deferred(&map, ACT_ZOOM) && controls_action_tap_deferred(&map, ACT_CROUCH));
    controls_button_set(&map, IN_PAD + PAD_DDOWN, 1, ACT_FIRE);   /* a hold cannot be fire */
    assert(controls_button_action(&map, IN_PAD + PAD_DDOWN, 1) == -1);   /* the slot was cleared, the new action refused */
    controls_button_set(&map, IN_PAD + PAD_DDOWN, 1, controls_button_default(SCHEME_FACE_MOVE, IN_PAD + PAD_DDOWN, 1));
    assert(controls_button_action(&map, IN_PAD + PAD_DDOWN, 1) == ACT_SWITCH_WEAPON);   /* Y: this one slot back */
    assert(!controls_action_holdable(ACT_FIRE) && !controls_action_holdable(ACT_ZOOM) && !controls_action_holdable(ACT_FORWARD) && !controls_action_holdable(ACT_LOOK_RIGHT) && controls_action_holdable(ACT_JUMP));
    /* a save keeps the hold bit; a hold on a stick or a key is dropped */
    controls_map_t dirty = map;
    dirty.slot[ACT_JUMP][1].input = (uint16_t)(IN_PAD + PAD_LS_UP) | BIND_HOLD;
    dirty.slot[ACT_MELEE][1].input = (uint16_t)(IN_KEY + 4) | BIND_HOLD;
    controls_map_sanitize(&dirty);
    assert(dirty.slot[ACT_JUMP][1].input == IN_PAD + PAD_LS_UP && dirty.slot[ACT_MELEE][1].input == IN_KEY + 4);
    assert(dirty.slot[ACT_SWITCH_WEAPON][0].input == ((IN_PAD + PAD_DDOWN) | BIND_HOLD));
}

static void test_dual(void) {
    begin(SCHEME_DUAL_STICK);
    in.lx = 127;
    frame(0.033f);
    assert(out.value[ACT_STRAFE_RIGHT] > 0.99f && out.value[ACT_LOOK_RIGHT] == 0.0f);   /* left stick strafes */
    in.lx = 0; in.ry = -128;
    frame(0.033f);
    assert(out.value[ACT_LOOK_UP] > 0.99f);   /* the second stick's up looks up */
    char text[64];
    controls_binding_text(&map, ACT_LOOK_UP, text, sizeof(text));
    assert(!strcmp(text, "2ND STICK UP"));
    controls_binding_text(&map, ACT_GRENADE, text, sizeof(text));
    assert(!strcmp(text, "D-PAD LEFT"));
    controls_binding_text(&map, ACT_SWITCH_GRENADE, text, sizeof(text));
    assert(!strcmp(text, "D-PAD RIGHT"));
    controls_binding_text(&map, ACT_CROUCH, text, sizeof(text));
    assert(!strcmp(text, "D-PAD DOWN"));
    button(IN_PAD + PAD_DLEFT, 1);
    frame(0.033f);
    assert(PRESSED(ACT_GRENADE) && !HELD(ACT_STRAFE_LEFT));
    button(IN_PAD + PAD_DLEFT, 0); button(IN_PAD + PAD_DRIGHT, 1);
    frame(0.033f);
    assert(PRESSED(ACT_SWITCH_GRENADE) && !HELD(ACT_STRAFE_RIGHT));
    button(IN_PAD + PAD_DRIGHT, 0); button(IN_PAD + PAD_DDOWN, 1);
    frame(0.033f);
    assert(HELD(ACT_CROUCH) && !HELD(ACT_LOOK_DOWN));
}

static void test_keyboard_mouse(void) {
    begin(SCHEME_KEY_MOUSE);
    in.have_keyboard = in.have_mouse = 1;
    key(0x1a, 1);   /* W */
    frame(0.033f);
    assert(HELD(ACT_FORWARD));
    key(0x1a, 0); key(KEY_SPACE, 1);
    frame(0.033f);
    assert(PRESSED(ACT_JUMP));
    key(KEY_SPACE, 0);
    in.mouse_dx = 12.0f; in.mouse_dy = -3.0f;
    frame(0.033f);
    assert(out.mouse_look[0] == 12.0f && out.mouse_look[1] == -3.0f);
    assert(out.value[ACT_LOOK_RIGHT] == 0.0f);   /* mouse motion is a delta, not a stick value */
    in.mouse_dx = in.mouse_dy = 0;
    in.mouse_buttons = 1u << MOUSE_BTN_LEFT;
    frame(0.033f);
    assert(HELD(ACT_FIRE));
    in.mouse_buttons = 1u << MOUSE_BTN_RIGHT;
    frame(0.033f);
    assert(PRESSED(ACT_GRENADE));
    in.mouse_buttons = 0; key(0x0a, 1);   /* G, the second grenade key */
    frame(0.033f);
    assert(HELD(ACT_GRENADE));
    key(0x0a, 0);
    key(KEY_LCTRL, 1);
    frame(0.5f);
    assert(HELD(ACT_CROUCH));
    key(KEY_LCTRL, 0);
    in.wheel = -1;
    frame(0.033f);
    assert(PRESSED(ACT_SWITCH_WEAPON));
    in.wheel = 0;
    frame(0.033f);
    assert(!PRESSED(ACT_SWITCH_WEAPON));
    /* the pad still plays beside the keyboard (OpenCE adds the first gamepad to controller 1) */
    button(IN_PAD + PAD_R, 1);
    frame(0.033f);
    assert(HELD(ACT_FIRE));
    button(IN_PAD + PAD_R, 0);
    frame(0.033f);
    /* extra classic map: the A button is both crouch and swap (tap crouch, hold swap), not in the keyboard map */
    button(IN_PAD + PAD_A, 1);
    frame(0.033f);
    assert(!PRESSED(ACT_CROUCH) && !HELD(ACT_SWITCH_WEAPON));
    button(IN_PAD + PAD_A, 0);
    frame(0.033f);
    assert(PRESSED(ACT_CROUCH) && !HELD(ACT_SWITCH_WEAPON));
    button(IN_PAD + PAD_A, 1);
    frame(0.5f);
    assert(HELD(ACT_SWITCH_WEAPON) && !PRESSED(ACT_CROUCH));
    button(IN_PAD + PAD_A, 0);
    frame(0.033f);
    assert(!PRESSED(ACT_CROUCH) && !HELD(ACT_SWITCH_WEAPON));
    /* the keyboard's own inputs stay immediate beside the paired pad button */
    in.wheel = 1;
    frame(0.033f);
    assert(PRESSED(ACT_SWITCH_WEAPON));
    in.wheel = 0;
    key(KEY_LCTRL, 1);
    frame(0.033f);
    assert(HELD(ACT_CROUCH));
    key(KEY_LCTRL, 0);
}

static void test_remap(void) {
    char text[64];
    begin(SCHEME_CLASSIC);
    controls_bind(&map, ACT_JUMP, 0, IN_PAD + PAD_DDOWN);
    controls_bind(&map, ACT_JUMP, 1, IN_KEY + KEY_SPACE);
    controls_binding_text(&map, ACT_JUMP, text, sizeof(text));
    assert(!strcmp(text, "D-PAD DOWN / SPACE"));
    button(IN_PAD + PAD_A, 1);
    frame(0.033f);
    assert(!HELD(ACT_JUMP));              /* A no longer jumps (it crouches) */
    button(IN_PAD + PAD_A, 0); button(IN_PAD + PAD_DDOWN, 1);
    frame(0.033f);
    assert(HELD(ACT_JUMP));
    controls_binding_text(&map, ACT_GRENADE, text, sizeof(text));
    assert(!strcmp(text, "LT (HOLD)"));   /* 2026-12-08: the grenade is the hold of LT */
    controls_binding_text(&map, ACT_SWITCH_GRENADE, text, sizeof(text));
    assert(!strcmp(text, "B (HOLD)"));
    controls_binding_text(&map, ACT_RELOAD, text, sizeof(text));
    assert(!strcmp(text, "X"));           /* X has no hold: no TAP mark */
    controls_bind(&map, ACT_GRENADE, 0, 0);
    controls_bind(&map, ACT_GRENADE, 1, 0);
    controls_binding_text(&map, ACT_GRENADE, text, sizeof(text));
    assert(!strcmp(text, "NOT SET"));
    assert(controls_input_icon(IN_PAD + PAD_A) == 0 && controls_input_icon(IN_PAD + PAD_R) == 7 && controls_input_icon(IN_KEY + 4) == -1);
}

static void test_defaults_complete(void) {
    for (int s = 0; s < CONTROLS_SCHEMES; s++) {
        controls_map_t m;
        controls_scheme_defaults(&m, s);
        for (int a = 0; a < ACT_COUNT; a++) {
            assert(m.slot[a][0].input != 0);   /* every action has a primary binding in every scheme */
        }
    }
}

/* Halo: DCE DEPARTURE horn (no CE source): the vehicle map's horn is ZOOM held (LT on the pad, Z or middle mouse on the keyboard), ignored while FIRE is held
 * (LT with RT is the debug chord). The seat (driver only, the Warthog only) is level.c's test: tests/test_warthog_horn.py pins it. */
static void test_vehicle_horn(void) {
    controls_vehicle_t v;
    begin(SCHEME_DUAL_STICK);
    frame(0.033f);
    controls_vehicle_map(&out, &v);
    assert(!v.horn);                                   /* nothing held: no horn */
    button(IN_PAD + PAD_L, 1);                         /* LT: the horn while held */
    frame(0.033f);
    controls_vehicle_map(&out, &v);
    assert(v.horn);
    frame(0.033f);
    controls_vehicle_map(&out, &v);
    assert(v.horn);                                    /* held on: the loop goes on */
    button(IN_PAD + PAD_R, 1);                         /* RT (fire) with LT: the debug chord, the press is ignored */
    frame(0.033f);
    controls_vehicle_map(&out, &v);
    assert(!v.horn);
    button(IN_PAD + PAD_R, 0);                         /* RT let go while LT is still held: the horn sounds again */
    frame(0.033f);
    controls_vehicle_map(&out, &v);
    assert(v.horn);
    button(IN_PAD + PAD_L, 0);                         /* release: stops */
    frame(0.033f);
    controls_vehicle_map(&out, &v);
    assert(!v.horn);
    begin(SCHEME_KEY_MOUSE);
    key(0x1d, 1);                                      /* Z */
    frame(0.033f);
    controls_vehicle_map(&out, &v);
    assert(v.horn);
    key(0x1d, 0);
    in.mouse_buttons = 1u << MOUSE_BTN_MIDDLE;         /* the middle mouse button is ZOOM too */
    frame(0.033f);
    controls_vehicle_map(&out, &v);
    assert(v.horn);
    in.mouse_buttons = (1u << MOUSE_BTN_MIDDLE) | (1u << MOUSE_BTN_LEFT);   /* the left mouse button is FIRE: ignored */
    frame(0.033f);
    controls_vehicle_map(&out, &v);
    assert(!v.horn);
    in.mouse_buttons = 0;
    frame(0.033f);
    controls_vehicle_map(&out, &v);
    assert(!v.horn);
}

/* docs/CONTROLS.md "In a vehicle": the on-foot actions read as a driver's controls (vehicles spec D10) */
static void test_vehicle_map(void) {
    controls_vehicle_t v;
    begin(SCHEME_DUAL_STICK);
    in.ly = -128;                                      /* the left stick forward: full throttle */
    frame(0.033f);
    controls_vehicle_map(&out, &v);
    assert(v.throttle > 0.999f && v.strafe == 0.0f && !v.brake && !v.action_pressed);
    in.ly = 64;                                        /* part way back: an analog reverse, not a full one */
    frame(0.033f);
    controls_vehicle_map(&out, &v);
    assert(v.throttle < -0.1f && v.throttle > -0.9f);
    in.ly = 0; in.lx = 127;                            /* the same stick sideways, right: the slide (the Ghost's; the Warthog ignores it), negative = right (OpenCE strafe is +left) */
    frame(0.033f);
    controls_vehicle_map(&out, &v);
    assert(v.strafe < -0.99f && v.throttle == 0.0f);
    in.lx = -128;                                      /* left: +1 */
    frame(0.033f);
    controls_vehicle_map(&out, &v);
    assert(v.strafe > 0.99f && v.throttle == 0.0f);
    in.lx = 0; in.rx = 127;                            /* the look stick right: look yaw right (the facing the truck steers to) */
    frame(0.033f);
    controls_vehicle_map(&out, &v);
    assert(v.look_yaw > 0.99f && v.look_pitch == 0.0f);
    in.rx = 0; in.ry = -128;
    frame(0.033f);
    controls_vehicle_map(&out, &v);
    assert(v.look_pitch > 0.99f);                      /* up */
    in.ry = 0;
    button(IN_PAD + PAD_A, 1);                         /* jump: the handbrake, held */
    frame(0.033f);
    controls_vehicle_map(&out, &v);
    assert(v.brake && !v.action_pressed);
    frame(0.033f);
    controls_vehicle_map(&out, &v);
    assert(v.brake);
    button(IN_PAD + PAD_A, 0); button(IN_PAD + PAD_X, 1);   /* X is the action button: a press edge, once */
    frame(0.033f);
    controls_vehicle_map(&out, &v);
    assert(v.action_pressed && !v.brake);
    frame(0.033f);
    controls_vehicle_map(&out, &v);
    assert(!v.action_pressed);                         /* held: no second press (the exit must not repeat) */
    button(IN_PAD + PAD_X, 0); button(IN_PAD + PAD_B, 1);   /* fire, grenade, melee, zoom and the switches reach no vehicle field */
    button(IN_PAD + PAD_L, 1); button(IN_PAD + PAD_R, 1);
    frame(0.033f);
    controls_vehicle_map(&out, &v);
    assert(v.throttle == 0.0f && v.strafe == 0.0f && !v.brake && !v.crouch && !v.action_pressed);
    assert(!v.horn);                                   /* L and R both held: the debug chord, no horn */
    /* digital throttle: the keyboard W / S is +-1 */
    begin(SCHEME_KEY_MOUSE);
    key(0x1a, 1);                                      /* W */
    frame(0.033f);
    controls_vehicle_map(&out, &v);
    assert(v.throttle == 1.0f);
    key(0x1a, 0); key(0x16, 1);                        /* S */
    frame(0.033f);
    controls_vehicle_map(&out, &v);
    assert(v.throttle == -1.0f);
    key(0x16, 0); key(0x1a, 1); key(0x16, 1);          /* both: they cancel */
    frame(0.033f);
    controls_vehicle_map(&out, &v);
    assert(v.throttle == 0.0f);
}

#if DCE_MULTIPLAYER
/* #530 dual wield: the left trigger (ZOOM) fires the left gun; what shared its input moves, nothing else does. */
static void test_dual_wield(void) {
    controls_map_t d;
    begin(SCHEME_CLASSIC);
    const controls_map_t *m = controls_dual_map(&map, &d);
    assert(m == &d);
    int grenade_on_left_hold = 0;
    for (int s = 0; s < CONTROLS_SLOTS; s++) grenade_on_left_hold |= map.slot[ACT_GRENADE][s].input == ((IN_PAD + PAD_L) | BIND_HOLD);
    assert(grenade_on_left_hold);   /* the single-gun map keeps the grenade where it was */
    for (int s = 0; s < CONTROLS_SLOTS; s++) assert(!d.slot[ACT_GRENADE][s].input);   /* no throw with both hands full */
    assert(d.slot[ACT_ZOOM][0].input == map.slot[ACT_ZOOM][0].input);   /* the left trigger stays ZOOM: it is the left fire */
    button(IN_PAD + PAD_L, 1);   /* the left trigger of the pad: the left gun fires at once, no wait for a tap to end */
    controls_eval(&d, NULL, &in, &st, 0.033f, &out);
    assert(HELD(ACT_ZOOM) && (out.pressed >> ACT_ZOOM & 1u) && !HELD(ACT_GRENADE));
    begin(SCHEME_CLASSIC);
    button(IN_PAD + PAD_L, 1);
    controls_eval(&map, NULL, &in, &st, 0.033f, &out);
    assert(!(out.pressed >> ACT_ZOOM & 1u));   /* one gun: a tap zooms when LT is let go, the hold throws */
    begin(SCHEME_KEY_MOUSE);   /* a keyboard alone: Z (zoom) is the left gun, right ctrl the right gun */
    controls_dual_map(&map, &d);
    key(0x1d, 1);   /* Z */
    controls_eval(&d, controls_key_mouse_pad_map(), &in, &st, 0.033f, &out);
    assert(HELD(ACT_ZOOM) && !HELD(ACT_FIRE));
    key(0x1d, 0);
    in.mouse_buttons = 1u << MOUSE_BTN_RIGHT;   /* right mouse button: the left gun, not the grenade */
    controls_eval(&d, controls_key_mouse_pad_map(), &in, &st, 0.033f, &out);
    assert(HELD(ACT_ZOOM) && !HELD(ACT_GRENADE));
    key(0x0a, 1);   /* G: no grenade either */
    controls_eval(&d, controls_key_mouse_pad_map(), &in, &st, 0.033f, &out);
    assert(!HELD(ACT_GRENADE));
}
#endif

/* A keyboard or mouse plugged in plays beside every pad scheme (the extra map), and I J K L look on the keyboard without being listed in any player map. */
static void test_keyboard_beside_pad(void) {
    static const int schemes[] = { SCHEME_CLASSIC, SCHEME_FACE_MOVE, SCHEME_DUAL_STICK };
    for (unsigned i = 0; i < sizeof(schemes) / sizeof(schemes[0]); i++) {
        begin(schemes[i]);
        const controls_map_t *extra = controls_keyboard_mouse_extra_map();
        controls_eval(&map, extra, &in, &st, 0.033f, &out);
        assert(!out.held);   /* nothing plugged in, nothing happens */
        key(0x1a, 1);        /* W */
        controls_eval(&map, extra, &in, &st, 0.033f, &out);
        assert(HELD(ACT_FORWARD));
        key(0x1a, 0);
        in.mouse_buttons = 1u << MOUSE_BTN_LEFT; in.mouse_dx = 7.0f; in.mouse_dy = -3.0f;
        controls_eval(&map, extra, &in, &st, 0.033f, &out);
        assert(HELD(ACT_FIRE) && out.mouse_look[0] == 7.0f && out.mouse_look[1] == -3.0f);
        in.mouse_buttons = 0; in.mouse_dx = in.mouse_dy = 0.0f;
        key(0x0c, 1); key(0x0f, 1);   /* I and L: look up and right */
        controls_eval(&map, extra, &in, &st, 0.033f, &out);
        assert(HELD(ACT_LOOK_UP) && HELD(ACT_LOOK_RIGHT) && !HELD(ACT_LOOK_DOWN) && !HELD(ACT_LOOK_LEFT));
        assert(((out.digital >> ACT_LOOK_UP) & 1u) && ((out.digital >> ACT_LOOK_RIGHT) & 1u));   /* keys ramp like the D-pad (OpenCE), not like a stick */
        key(0x0c, 0); key(0x0f, 0); key(0x0d, 1); key(0x0e, 1);   /* J and K: left and down */
        controls_eval(&map, extra, &in, &st, 0.033f, &out);
        assert(HELD(ACT_LOOK_LEFT) && HELD(ACT_LOOK_DOWN) && !HELD(ACT_LOOK_UP));
        /* the pad plays as before with the keyboard map in use */
        key(0x0d, 0); key(0x0e, 0);
        memset(&in.keys, 0, sizeof(in.keys));
        button(IN_PAD + PAD_R, 1);
        controls_eval(&map, extra, &in, &st, 0.033f, &out);
        assert(HELD(ACT_FIRE));
    }
    /* the player's own maps never list I J K L, so the BUTTON GUIDE and REMAP do not show them */
    for (int sc = 0; sc < CONTROLS_SCHEMES; sc++) {
        controls_map_t m;
        controls_scheme_defaults(&m, sc);
        for (int a = 0; a < ACT_COUNT; a++)
            for (int sl = 0; sl < CONTROLS_SLOTS; sl++) assert(m.slot[a][sl].input < IN_KEY + 0x0c || m.slot[a][sl].input > IN_KEY + 0x0f);
    }
    /* the KEYBOARD + MOUSE scheme's pad map carries them too */
    begin(SCHEME_KEY_MOUSE);
    key(0x0d, 1);   /* J */
    frame(0.033f);
    assert(HELD(ACT_LOOK_LEFT));
}

/* The HUD toggle's hint on the VMU (user 2026-10-24: labels follow the bindings): the first binding of SWITCH WEAPON, HOLD in front of the shared crouch button, every
 * character in the LCD font, the lines within 12 characters and 4 lines. */
static void test_hint_text(void) {
    char t[64];
    const struct { int scheme; const char *want; } rows[] = { { SCHEME_CLASSIC, "HOLD A" }, { SCHEME_FACE_MOVE, "HOLD D-PAD DOWN" }, { SCHEME_DUAL_STICK, "Y" }, { SCHEME_KEY_MOUSE, "WHEEL" } };
    for (size_t i = 0; i < sizeof(rows) / sizeof(rows[0]); i++) {
        controls_map_t m;
        controls_scheme_defaults(&m, rows[i].scheme);
        controls_hint_text(&m, ACT_SWITCH_WEAPON, t, sizeof(t));
        assert(!strcmp(t, rows[i].want));
    }
    controls_map_t viewer;
    controls_classic_defaults_v38(&viewer);   /* the model viewer's map on a single stick pad */
    controls_hint_text(&viewer, ACT_SWITCH_WEAPON, t, sizeof(t));
    assert(!strcmp(t, "HOLD D-PAD UP"));
    controls_map_t m;
    controls_scheme_defaults(&m, SCHEME_DUAL_STICK);
    controls_bind(&m, ACT_SWITCH_WEAPON, 0, IN_PAD + PAD_X);   /* a remap is followed */
    controls_hint_text(&m, ACT_SWITCH_WEAPON, t, sizeof(t));
    assert(!strcmp(t, "X"));
    memset(&m.slot[ACT_SWITCH_WEAPON], 0, sizeof(m.slot[ACT_SWITCH_WEAPON]));
    controls_hint_text(&m, ACT_SWITCH_WEAPON, t, sizeof(t));
    assert(!strcmp(t, "NOT SET"));
    for (int scheme = 0; scheme < CONTROLS_SCHEMES; scheme++) {
        controls_scheme_defaults(&m, scheme);
        for (int a = 0; a < ACT_COUNT; a++) {
            controls_hint_text(&m, a, t, sizeof(t));
            vmu_bio_t b;
            vmu_bio_hint(&b, t);
            assert(b.count <= 4);
            for (int k = 0; k < b.count; k++) {
                assert(strlen(b.line[k]) <= VMU_BIO_COLS);
                for (const char *c = b.line[k]; *c; c++) assert(vmu_font_has(*c));
            }
        }
    }
}

/* #276 / #516: FLASHLIGHT on a pad: CLASSIC and SOUTHPAW hold the jump button (a tap jumps), DUAL STICK presses the free D-pad up, KEYBOARD Q. */
static void test_flashlight(void) {
    const unsigned light_of[CONTROLS_SCHEMES] = { (IN_PAD + PAD_Y) | BIND_HOLD, (IN_PAD + PAD_DUP) | BIND_HOLD, IN_PAD + PAD_DUP, IN_KEY + 0x14u, IN_PAD + PAD_DUP };
    for (int s = 0; s < CONTROLS_SCHEMES; s++) {
        controls_map_t m;
        controls_scheme_defaults(&m, s);
        assert(m.slot[ACT_FLASHLIGHT][0].input == light_of[s] && !m.slot[ACT_FLASHLIGHT][1].input);
        assert(!controls_action_tap_deferred(&m, ACT_RELOAD));   /* 2026-12-08: no scheme puts a hold on the reload button (its press reloads at once) */
        assert(controls_action_tap_deferred(&m, ACT_ZOOM) == (s == SCHEME_CLASSIC || s == SCHEME_FACE_MOVE));   /* LT also holds the grenade there: the zoom is the release of a short press */
    }
    char t[64];
    controls_map_t m;
    controls_scheme_defaults(&m, SCHEME_CLASSIC); controls_hint_text(&m, ACT_FLASHLIGHT, t, sizeof(t)); assert(!strcmp(t, "HOLD Y"));
    controls_scheme_defaults(&m, SCHEME_FACE_MOVE); controls_hint_text(&m, ACT_GRENADE, t, sizeof(t)); assert(!strcmp(t, "HOLD LT"));
    controls_scheme_defaults(&m, SCHEME_CLASSIC); controls_hint_text(&m, ACT_GRENADE, t, sizeof(t)); assert(!strcmp(t, "HOLD LT"));
    controls_binding_text(&m, ACT_GRENADE, t, sizeof(t)); assert(!strcmp(t, "LT (HOLD)"));
    controls_binding_text(&m, ACT_ZOOM, t, sizeof(t)); assert(!strcmp(t, "LT (TAP)"));
    controls_binding_text(&m, ACT_RELOAD, t, sizeof(t)); assert(!strcmp(t, "X"));
    controls_scheme_defaults(&m, SCHEME_DUAL_STICK); controls_hint_text(&m, ACT_FLASHLIGHT, t, sizeof(t)); assert(!strcmp(t, "D-PAD UP"));
    controls_scheme_defaults(&m, SCHEME_KEY_MOUSE); controls_hint_text(&m, ACT_FLASHLIGHT, t, sizeof(t)); assert(!strcmp(t, "Q"));
    assert(!strcmp(controls_action_name(ACT_FLASHLIGHT), "FLASHLIGHT"));
    begin(SCHEME_CLASSIC);
    button(IN_PAD + PAD_Y, 1); frame(0.1f);
    assert(!HELD(ACT_FLASHLIGHT) && !PRESSED(ACT_FLASHLIGHT));
    frame(0.1f); assert(!PRESSED(ACT_FLASHLIGHT));
    frame(0.1f); assert(PRESSED(ACT_FLASHLIGHT));                                                   /* 0.3 s */
    frame(0.1f); assert(!PRESSED(ACT_FLASHLIGHT));                                                  /* once a hold */
    button(IN_PAD + PAD_Y, 0); frame(0.1f); assert(!PRESSED(ACT_JUMP) && !PRESSED(ACT_FLASHLIGHT));   /* a hold is no jump */
    button(IN_PAD + PAD_Y, 1); frame(0.1f); button(IN_PAD + PAD_Y, 0); frame(0.1f);
    assert(PRESSED(ACT_JUMP) && !PRESSED(ACT_FLASHLIGHT));                                          /* a tap jumps, no light */
    begin(SCHEME_FACE_MOVE);
    key(0x14, 1); controls_eval(&map, controls_keyboard_mouse_extra_map(), &in, &st, 0.016f, &out);
    assert(PRESSED(ACT_FLASHLIGHT));                                                                /* Q beside a pad scheme, at once */
    begin(SCHEME_DUAL_STICK);
    button(IN_PAD + PAD_DUP, 1); frame(0.016f); assert(PRESSED(ACT_FLASHLIGHT));                    /* #292: D-pad up, a press at once */
}

/* #335: the binding names in the language in use. lang_any_find is weak in lang.h (the host tests link without lang.c); this strong one stands in for a baked table: LT, B and D-PAD DOWN
 * in a pseudo language, "NOT SET" too. English (tr_on 0) hands every text back, as before. A composed binding is made of its pieces: it never had a row of its own. */
static int tr_on;
const char *lang_any_find(const char *en) {
    if (!tr_on) return en;
    if (!strcmp(en, "LT")) return "GATILHO E";
    if (!strcmp(en, "D-PAD DOWN")) return "CRUZ BAIXO";
    if (!strcmp(en, "NOT SET")) return "SEM TECLA";
    return en;
}
static void test_binding_lang(void) {
    char text[64], name[24];
    begin(SCHEME_CLASSIC);
    controls_bind(&map, ACT_GRENADE, 0, IN_PAD + PAD_DDOWN);
    controls_bind(&map, ACT_GRENADE, 1, IN_PAD + PAD_L);
    controls_bind(&map, ACT_JUMP, 0, 0);
    controls_bind(&map, ACT_JUMP, 1, 0);
    controls_binding_text(&map, ACT_GRENADE, text, sizeof(text));
    assert(!strcmp(text, "D-PAD DOWN / LT"));                       /* English: the names themselves */
    tr_on = 1;
    controls_binding_text(&map, ACT_GRENADE, text, sizeof(text));
    assert(!strcmp(text, "CRUZ BAIXO / GATILHO E"));               /* each input in the language */
    controls_binding_text(&map, ACT_JUMP, text, sizeof(text));
    assert(!strcmp(text, "SEM TECLA"));
    controls_input_name(IN_PAD + PAD_L, name, sizeof(name));
    assert(!strcmp(name, "LT"));                                   /* the VMU's and the help hints' name stays English */
    controls_input_name_lang(IN_PAD + PAD_L, name, sizeof(name));
    assert(!strcmp(name, "GATILHO E"));
    tr_on = 0;
}

/* #347 CLASSIC + MOUSE (b8, her order 2026-11-14): the pad is the left hand, the mouse the right (OpenCE port/linux/README.md "Controls" for the mouse buttons). */
static void test_classic_mouse(void) {
    controls_map_t m;
    controls_scheme_defaults(&m, SCHEME_CLASSIC_MOUSE);
    assert(!strcmp(controls_scheme_name(SCHEME_CLASSIC_MOUSE), "CLASSIC + MOUSE") && CONTROLS_SCHEMES == 5 && SCHEME_CLASSIC_MOUSE == 4);
    const struct { int act; unsigned in; } want[] = {
        { ACT_FORWARD, IN_PAD + PAD_LS_UP }, { ACT_BACK, IN_PAD + PAD_LS_DOWN }, { ACT_STRAFE_LEFT, IN_PAD + PAD_LS_LEFT }, { ACT_STRAFE_RIGHT, IN_PAD + PAD_LS_RIGHT },
        { ACT_LOOK_UP, IN_MOUSE + MOUSE_MOVE_UP }, { ACT_LOOK_DOWN, IN_MOUSE + MOUSE_MOVE_DOWN }, { ACT_LOOK_LEFT, IN_MOUSE + MOUSE_MOVE_LEFT }, { ACT_LOOK_RIGHT, IN_MOUSE + MOUSE_MOVE_RIGHT },
        { ACT_JUMP, IN_PAD + PAD_L }, { ACT_CROUCH, IN_PAD + PAD_DDOWN }, { ACT_RELOAD, IN_PAD + PAD_DLEFT }, { ACT_SWITCH_GRENADE, IN_PAD + PAD_DRIGHT }, { ACT_FLASHLIGHT, IN_PAD + PAD_DUP },
        { ACT_FIRE, IN_MOUSE + MOUSE_BTN_LEFT }, { ACT_GRENADE, IN_MOUSE + MOUSE_BTN_RIGHT }, { ACT_MELEE, IN_MOUSE + MOUSE_BTN_SIDE }, { ACT_ZOOM, IN_MOUSE + MOUSE_BTN_MIDDLE },
        { ACT_SWITCH_WEAPON, IN_MOUSE + MOUSE_WHEEL_ANY },
    };
    for (unsigned i = 0; i < sizeof(want) / sizeof(want[0]); i++)
        assert(m.slot[want[i].act][0].input == want[i].in && !m.slot[want[i].act][0].modifier && !m.slot[want[i].act][1].input);
    for (int a = 0; a < ACT_COUNT; a++) {   /* every action has an input, none is bound twice, and none is a key (a keyboard plays through the overlay) */
        assert(m.slot[a][0].input);
        assert(m.slot[a][0].input < IN_KEY || m.slot[a][0].input >= IN_MOUSE);
        for (int b = a + 1; b < ACT_COUNT; b++) assert(m.slot[a][0].input != m.slot[b][0].input);
    }
    assert(!controls_action_tap_deferred(&m, ACT_RELOAD) && !controls_action_tap_deferred(&m, ACT_MELEE) && !controls_action_input(&m, ACT_FLASHLIGHT, 1));   /* the light has its own D-pad button: a plain press */
    assert(!controls_action_tap_deferred(&m, ACT_CROUCH) && !controls_action_input(&m, ACT_SWITCH_WEAPON, 1));   /* a toggle crouch, the wheel swaps */
    /* a mouse plugged in: it plays, and the keyboard rows of the overlay stay; the overlay holds no mouse row of its own */
    controls_input_t cin;
    memset(&cin, 0, sizeof(cin));
    cin.have_pad = 1; cin.have_mouse = 1;
    assert(controls_scheme_effective(SCHEME_CLASSIC_MOUSE, &cin) == SCHEME_CLASSIC_MOUSE);
    const controls_map_t *ov = controls_overlay_map(SCHEME_CLASSIC_MOUSE, &cin);
    for (int a = 0; a < ACT_COUNT; a++)
        for (int k = 0; k < CONTROLS_SLOTS; k++) assert(ov->slot[a][k].input < IN_MOUSE || ov->slot[a][k].input >= IN_MOUSE + MOUSE_INPUTS);
    assert(ov->slot[ACT_FORWARD][0].input == IN_KEY + 0x1a && ov != controls_keyboard_mouse_extra_map());
    /* no mouse: nobody could look, so it plays as CLASSIC (the saved choice is the caller's, untouched), with the full overlay */
    cin.have_mouse = 0;
    controls_map_t maps[CONTROLS_SCHEMES];
    for (int s = 0; s < CONTROLS_SCHEMES; s++) controls_scheme_defaults(&maps[s], s);
    assert(controls_scheme_effective(SCHEME_CLASSIC_MOUSE, &cin) == SCHEME_CLASSIC && controls_effective_map(maps, SCHEME_CLASSIC_MOUSE, &cin) == &maps[SCHEME_CLASSIC]);
    assert(controls_overlay_map(SCHEME_CLASSIC_MOUSE, &cin) == controls_keyboard_mouse_extra_map());
    assert(controls_scheme_effective(SCHEME_CLASSIC, &cin) == SCHEME_CLASSIC && controls_scheme_effective(SCHEME_KEY_MOUSE, &cin) == SCHEME_KEY_MOUSE);
    /* play: stick moves, LT jumps, the D-pad does not look, the mouse looks and fires */
    begin(SCHEME_CLASSIC_MOUSE);
    in.have_mouse = 1;
    in.ly = -128; in.lx = 127; button(IN_PAD + PAD_DUP, 1); button(IN_PAD + PAD_DLEFT, 1);
    frame(0.033f);
    assert(out.value[ACT_FORWARD] > 0.99f && out.value[ACT_STRAFE_RIGHT] > 0.99f && out.value[ACT_LOOK_UP] == 0.0f && out.value[ACT_LOOK_LEFT] == 0.0f);   /* the D-pad does not look */
    assert(PRESSED(ACT_FLASHLIGHT) && PRESSED(ACT_RELOAD));
    button(IN_PAD + PAD_DUP, 0); button(IN_PAD + PAD_DLEFT, 0); in.ly = in.lx = 0; button(IN_PAD + PAD_L, 1);
    frame(0.033f);
    assert(PRESSED(ACT_JUMP) && !HELD(ACT_GRENADE) && !HELD(ACT_FIRE));
    button(IN_PAD + PAD_L, 0); button(IN_PAD + PAD_A, 1); button(IN_PAD + PAD_B, 1); button(IN_PAD + PAD_X, 1); button(IN_PAD + PAD_Y, 1); button(IN_PAD + PAD_R, 1);
    frame(0.033f);
    assert(!out.held);   /* the right hand's pad buttons do nothing */
    button(IN_PAD + PAD_A, 0); button(IN_PAD + PAD_B, 0); button(IN_PAD + PAD_X, 0); button(IN_PAD + PAD_Y, 0); button(IN_PAD + PAD_R, 0);
    in.mouse_dx = 12.0f; in.mouse_dy = -3.0f; in.mouse_buttons = 1u << MOUSE_BTN_LEFT;
    frame(0.033f);
    assert(HELD(ACT_FIRE) && out.mouse_look[0] == 12.0f && out.mouse_look[1] == -3.0f);
    in.mouse_dx = in.mouse_dy = 0.0f; in.mouse_buttons = 1u << MOUSE_BTN_RIGHT;
    frame(0.033f);
    assert(HELD(ACT_GRENADE) && !HELD(ACT_FIRE));
    in.mouse_buttons = 1u << MOUSE_BTN_SIDE;
    frame(0.033f);
    assert(PRESSED(ACT_MELEE));   /* a plain button, no chord modifier and nothing shares it: the melee acts at once */
    in.mouse_buttons = 0;
    frame(0.033f);
    in.mouse_buttons = 1u << MOUSE_BTN_MIDDLE;
    frame(0.033f);
    assert(HELD(ACT_ZOOM));
    in.mouse_buttons = 0; in.wheel = 1;
    frame(0.033f);
    assert(PRESSED(ACT_SWITCH_WEAPON));
}

/* #347: the wheel is OpenCE's one switch per scroll (xinput_sdl.c:853-868 wheel_update, WHEEL_SCROLL_GAP_MS 200). */
static void test_wheel_step(void) {
    controls_wheel_t w;
    memset(&w, 0, sizeof(w));
    assert(controls_wheel_step(&w, 0, 0.033f) == 0);
    assert(controls_wheel_step(&w, 1, 0.033f) == 1);                                       /* a scroll starts: one switch */
    for (int i = 0; i < 4; i++) assert(controls_wheel_step(&w, 1, 0.033f) == 0);           /* its later notches are swallowed */
    for (int i = 0; i < 5; i++) assert(controls_wheel_step(&w, 0, 0.033f) == 0);           /* 165 ms still: not yet */
    assert(controls_wheel_step(&w, 1, 0.033f) == 0);                                       /* a notch before the gap ends is the same scroll */
    for (int i = 0; i < 5; i++) assert(controls_wheel_step(&w, 0, 0.033f) == 0);           /* 165 ms again: still the scroll */
    for (int i = 0; i < 2; i++) controls_wheel_step(&w, 0, 0.033f);                        /* past 200 ms: it ended */
    assert(!w.scrolling);
    assert(controls_wheel_step(&w, -3, 0.033f) == -1);                                     /* the next scroll, the other way, notches summed: one switch */
    for (int i = 0; i < 3; i++) assert(controls_wheel_step(&w, 0, 0.1f) == 0);
    assert(!w.scrolling);
    assert(controls_wheel_step(&w, 2, 1.0f / 60.0f) == 1);                                 /* 60 Hz menu polls: the same */
}

/* FISHING ROD (EXP) (rod_spec.md sec. 8): the layer on fake rod readings. Gravity rests on +Y (11 counts = 1 G, ROD_G_COUNTS). */
static controls_rod_t rod;
static void rod_poll(int x, int y, int z, int reel, float dt) {
    in.have_rod = 1;
    in.rod_raw[0] = (int8_t)x; in.rod_raw[1] = (int8_t)y; in.rod_raw[2] = (int8_t)z; in.rod_reel = (uint8_t)reel;
    controls_rod_step(&rod, &in, dt);
}
static void rod_frame(int x, int y, int z, int reel) {
    const float dt = 1.0f / 30.0f;
    rod_poll(x, y, z, reel, dt);
    frame(dt);
    controls_rod_apply(&out, &in, NULL);
}
static void test_rod_layer(void) {
    /* no rod: the layer leaves a frame's output alone, byte for byte (OFF is the same: level.c never calls it) */
    begin(SCHEME_CLASSIC);
    button(IN_PAD + PAD_X, 1);
    frame(1.0f / 30.0f);
    controls_out_t before = out;
    controls_rod_apply(&out, &in, NULL);
    assert(!memcmp(&before, &out, sizeof(out)));
    /* level: no tilt look before the automatic level (0.5 s), then the rest is where it was held */
    begin(SCHEME_CLASSIC);
    controls_rod_reset(&rod);
    rod_frame(0, 11, 0, 0);
    assert(!in.rod_auto_ok && out.value[ACT_LOOK_UP] == 0.0f && out.value[ACT_LOOK_DOWN] == 0.0f);
    for (int i = 0; i < 20; i++) rod_frame(0, 11, 0, 0);
    assert(in.rod_auto_ok && fabsf(in.rod_auto_rest[1] - 11.0f) < 0.01f && !HELD(ACT_LOOK_UP) && !HELD(ACT_FIRE) && !PRESSED(ACT_MELEE));
    /* tilt: 36 % of full tip-up looks up past the dead zone, the stick curve (analog), 9 % does nothing; roll turns */
    for (int i = 0; i < 60; i++) rod_frame(0, 11, -4, 0);
    assert(out.value[ACT_LOOK_UP] > 0.2f && out.value[ACT_LOOK_UP] < 0.3f && HELD(ACT_LOOK_UP) && !((out.digital >> ACT_LOOK_UP) & 1u) && out.value[ACT_LOOK_DOWN] == 0.0f);
    for (int i = 0; i < 60; i++) rod_frame(0, 11, -1, 0);
    assert(out.value[ACT_LOOK_UP] == 0.0f);
    for (int i = 0; i < 60; i++) rod_frame(6, 11, 0, 0);
    assert(out.value[ACT_LOOK_RIGHT] > 0.3f && out.value[ACT_LOOK_LEFT] == 0.0f);
    for (int i = 0; i < 60; i++) rod_frame(-6, 11, 0, 0);
    assert(out.value[ACT_LOOK_LEFT] > 0.3f && out.value[ACT_LOOK_RIGHT] == 0.0f);
    /* the saved level wins over the automatic one */
    const int8_t level[3] = { -6, 11, 0 };
    controls_rod_apply(&out, &in, level);
    assert(out.value[ACT_LOOK_LEFT] > 0.3f);   /* the value only grows: a fresh frame shows the level */
    rod_poll(-6, 11, 0, 0, 1.0f / 30.0f); frame(1.0f / 30.0f); controls_rod_apply(&out, &in, level);
    assert(out.value[ACT_LOOK_LEFT] == 0.0f && out.value[ACT_LOOK_RIGHT] == 0.0f);
    for (int i = 0; i < 60; i++) rod_frame(0, 11, 0, 0);
    /* a flick: a 3-frame spike is exactly one melee, none again for the lockout; a slow 2 s tilt is none */
    int melees = 0;
    for (int i = 0; i < 3; i++) { rod_frame(100, 11, 0, 0); melees += (int)PRESSED(ACT_MELEE); }
    for (int i = 0; i < 8; i++) { rod_frame(0, 11, 0, 0); melees += (int)PRESSED(ACT_MELEE); }   /* the fall back is inside the lockout */
    assert(melees == 1);
    for (int i = 0; i < 60; i++) { rod_frame((i * 11) / 60, 11 - (i * 11) / 60, 0, 0); assert(!PRESSED(ACT_MELEE)); }
    for (int i = 0; i < 60; i++) rod_frame(0, 11, 0, 0);
    /* the reel: past the threshold fire is held (pressed on its first frame), the reel's 100 ms holds keep it, stopped it lets go; under the threshold never */
    rod_frame(0, 11, 0, 0x40);
    assert(HELD(ACT_FIRE) && PRESSED(ACT_FIRE) && out.value[ACT_FIRE] == 1.0f);
    for (int i = 0; i < 6; i++) { rod_frame(0, 11, 0, 0x40); assert(HELD(ACT_FIRE) && !PRESSED(ACT_FIRE)); }
    rod_frame(0, 11, 0, 0);
    assert(!HELD(ACT_FIRE));
    for (int i = 0; i < 10; i++) { rod_frame(0, 11, 0, ROD_REEL_FIRE); assert(!HELD(ACT_FIRE)); }
    /* the melee button's tap is the grenade (the swing is the melee); its hold stays the switch grenade (#516) */
    button(IN_PAD + PAD_B, 1); rod_frame(0, 11, 0, 0);
    button(IN_PAD + PAD_B, 0); rod_frame(0, 11, 0, 0);
    assert(PRESSED(ACT_GRENADE) && HELD(ACT_GRENADE) && !PRESSED(ACT_MELEE));
    rod_frame(0, 11, 0, 0);
    assert(!PRESSED(ACT_GRENADE) && !HELD(ACT_GRENADE));
    int light = 0;
    button(IN_PAD + PAD_B, 1);
    for (int i = 0; i < 15; i++) { rod_frame(0, 11, 0, 0); light |= (int)PRESSED(ACT_SWITCH_GRENADE); assert(!PRESSED(ACT_GRENADE)); }
    button(IN_PAD + PAD_B, 0); rod_frame(0, 11, 0, 0);
    assert(light && !PRESSED(ACT_GRENADE) && !PRESSED(ACT_MELEE));
    /* fuzz 2026-11-14 (1): the automatic level waits for a STILL rod; a level taken mid-swing turned the view for good */
    begin(SCHEME_CLASSIC);
    controls_rod_reset(&rod);
    for (int i = 0; i < 45; i++) { rod_frame((i & 1) ? 9 : -9, 11, (i & 2) ? 6 : -6, 0); assert(!in.rod_auto_ok && !HELD(ACT_LOOK_LEFT) && !HELD(ACT_LOOK_RIGHT)); }   /* 1.5 s of swinging */
    for (int i = 0; i < 30; i++) rod_frame(0, 11, 0, 0);
    assert(in.rod_auto_ok && fabsf(in.rod_auto_rest[0]) < 1.0f && fabsf(in.rod_auto_rest[2]) < 1.0f);
    for (int i = 0; i < 30; i++) rod_frame(0, 11, 0, 0);
    assert(!HELD(ACT_LOOK_LEFT) && !HELD(ACT_LOOK_RIGHT) && !HELD(ACT_LOOK_UP) && !HELD(ACT_LOOK_DOWN));
    /* fuzz 2026-11-14 (2): with a mouse or keyboard in, the melee button stays melee (their own grenade button throws); only the rod alone turns its tap into a grenade */
    in.have_mouse = 1;
    button(IN_PAD + PAD_B, 1); rod_frame(0, 11, 0, 0);
    button(IN_PAD + PAD_B, 0); rod_frame(0, 11, 0, 0);
    assert(PRESSED(ACT_MELEE) && !PRESSED(ACT_GRENADE));
    in.have_mouse = 0;
    /* the thumb stick's D-pad bits are gone after the #351 filter: no double look on CLASSIC */
    in.pad = (1u << PAD_DUP) | (1u << PAD_A); in.ltrig = 200; in.rx = 90;
    controls_rod_filter(&in);
    assert(in.pad == (1u << PAD_A) && !in.ltrig && !in.rx);
    /* a dual-analog pad's name is not a rod; the rod's is */
    assert(controls_rod_name(" Dreamcast Fishing Controller ", 30) && !controls_rod_name("Dreamcast Twin Stick          ", 30));
}

static void test_second_stick_442(void) {
    /* her PantherDC on a USB4Maple (b5 log): the word 0xFFFF3F00 sets every capability bit, the second D-pad, Z and D too, and sends the right stick as the D-pad */
    const unsigned panther = 0xFFFF3F00u, standard = 0xFE060F00u, dual = 0xFE063F00u, rod = 0xFE063F00u;
    assert(!controls_caps_trusted(panther) && controls_caps_trusted(standard) && controls_caps_trusted(dual) && controls_caps_trusted(rod));
    assert(controls_second_stick_decide(STICK2_AUTO, dual, 0) == 1);        /* a dual analog pad: its capability bits are believed */
    assert(controls_second_stick_decide(STICK2_AUTO, standard, 0) == 0);    /* a standard pad has none */
    assert(controls_second_stick_decide(STICK2_AUTO, panther, 0) == 0);     /* claims everything: not believed until the stick is seen to move */
    assert(controls_second_stick_decide(STICK2_AUTO, panther, 1) == 1);     /* seen: it is one (the old rule, kept) */
    assert(controls_second_stick_decide(STICK2_AUTO, standard, 1) == 1);
    assert(controls_second_stick_decide(STICK2_ON, standard, 0) == 1 && controls_second_stick_decide(STICK2_ON, panther, 0) == 1);   /* ON: forced */
    assert(controls_second_stick_decide(STICK2_OFF, dual, 1) == 0 && controls_second_stick_decide(STICK2_OFF, panther, 1) == 0);      /* OFF: never */
    assert(controls_second_stick_decide(99, dual, 0) == 1 && controls_second_stick_decide(-1, standard, 0) == 0);                     /* an unknown mode is AUTO */
    /* what the frame plays: DUAL STICK on the PantherDC word falls back to CLASSIC (the right stick, a D-pad, looks), on a real dual analog pad it stays */
    controls_input_t in; memset(&in, 0, sizeof in); in.have_pad = 1;
    in.second_stick = controls_second_stick_decide(STICK2_AUTO, panther, 0);
    assert(controls_scheme_effective(SCHEME_DUAL_STICK, &in) == SCHEME_CLASSIC);
    in.second_stick = controls_second_stick_decide(STICK2_AUTO, dual, 0);
    assert(controls_scheme_effective(SCHEME_DUAL_STICK, &in) == SCHEME_DUAL_STICK);
}

int main(void) {
    test_second_stick_442();
    test_rod_layer();
    test_classic_mouse();
    test_wheel_step();
    test_binding_lang();
    test_flashlight();
    test_classic();
    test_vehicle_map();
    test_vehicle_horn();
    test_face_move();
    test_tap_and_hold();
    test_dual();
    test_keyboard_mouse();
    test_keyboard_beside_pad();
#if DCE_MULTIPLAYER
    test_dual_wield();
#endif
    test_remap();
    test_defaults_complete();
    test_hint_text();
    puts("controls_test: ok");
    return 0;
}
