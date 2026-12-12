/* Player controls: actions, bindings, the four control schemes and their defaults. Portable (no KOS): controls_dc.c reads the
 * Maple devices into a controls_input_t and the level asks controls_eval() what the player is doing.
 *
 * Schemes (CONTROLS page, SCHEME):
 *   CLASSIC      SOUTHPAW with the stick and the face buttons swapped: stick moves (forward/back
 *                and strafe); the face buttons look (Y up, A down, X left, B right); the
 *                triggers and the D-pad action diamond as SOUTHPAW
 *   FACE MOVE southpaw, the DEFAULT (2026-10-23): face buttons move (Y forward, A back, X left, B right); stick looks both ways; the triggers as CLASSIC; the D-pad is the action
 *                diamond with the same tap / hold pairs (#516): up jump / flashlight, left reload / nothing, right melee / switch grenade, down crouch / swap weapon
 *   DUAL STICK   left stick moves and strafes, second stick looks; RT fire, LT a tap zoom / a
 *                hold throw grenade; D-pad up flashlight, right grenade type, down toggle
 *                crouch, left free; A jump, B melee, X reload/action, Y swap weapon (no Y-hold
 *                crouch)
 *   KEY + MOUSE  OpenCE's own defaults (port/linux/README.md "Controls"): W A S D, mouse aim, left mouse fire, ...
 *   CLASSIC + MOUSE  the pad is the left hand (stick moves, LT jumps, D-pad crouch / reload / grenade type / light, START pauses), the mouse the right (look, left click fire, right click
 *                grenade, side button melee, wheel click zoom, wheel switches weapon: the OpenCE mouse buttons). No mouse plugged in: it plays as CLASSIC.
 * Every action takes two bindings that the REMAP page changes. A binding may need a modifier held (the model viewer's single stick map,
 * controls_classic_defaults_v38: grenade L with D-pad right held). OpenCE: player_control.c (look, zoom), input_abstraction.c. */
#ifndef HALO_CONTROLS_H
#define HALO_CONTROLS_H

#include <stddef.h>
#include <stdint.h>

enum {
    ACT_FORWARD, ACT_BACK, ACT_STRAFE_LEFT, ACT_STRAFE_RIGHT,
    ACT_LOOK_UP, ACT_LOOK_DOWN, ACT_LOOK_LEFT, ACT_LOOK_RIGHT,
    ACT_JUMP, ACT_CROUCH, ACT_FIRE, ACT_GRENADE, ACT_MELEE, ACT_RELOAD, ACT_ZOOM, ACT_SWITCH_WEAPON, ACT_SWITCH_GRENADE,
    ACT_FLASHLIGHT,   /* #276 OpenCE _game_control_flashlight (Xbox WHITE, keyboard Q): a press toggles it. #516: on CLASSIC / SOUTHPAW the HOLD of D-pad up (its tap jumps);
                       * DUAL STICK: D-pad up, a press */
    ACT_COUNT
};
#define ACT_SAVED ACT_FLASHLIGHT   /* the actions the HALOCFG binding table holds from byte 16 (settings.c); the flashlight's bindings sit in the save's tail */
enum { SCHEME_CLASSIC, SCHEME_FACE_MOVE, SCHEME_DUAL_STICK, SCHEME_KEY_MOUSE, SCHEME_CLASSIC_MOUSE, CONTROLS_SCHEMES };
#define CONTROLS_SCHEMES_LEGACY SCHEME_CLASSIC_MOUSE   /* the schemes the HALOCFG binding table holds from byte 16 (settings.c); CLASSIC + MOUSE (#347 b8) sits in the save's tail */
#define CONTROLS_SLOTS 2
#define CONTROLS_TAP_TIME 0.3f   /* #516: a button that has a HOLD binding fires its TAP binding on release (held shorter than this) and its HOLD binding once held this long */
/* #516 TAP / HOLD: a binding whose input id has this bit set is the HOLD of that input (the plain id is its TAP). Only pad digital buttons (PAD_A..PAD_R) take one. Bit 15 of the 16 bit id the
 * save already stores, so HALOCFG grows by no byte. Code that reads a binding's input for a device reads controls_bind_input(). */
#define BIND_HOLD 0x8000u

/* Input ids. 0 is none. */
enum {
    IN_NONE = 0,
    IN_PAD = 0x100,   /* + PAD_* */
    IN_KEY = 0x200,   /* + USB HID usage (the KBD_KEY_* values of KOS) */
    IN_MOUSE = 0x300  /* + MOUSE_* */
};
enum {
    PAD_A, PAD_B, PAD_X, PAD_Y, PAD_DUP, PAD_DDOWN, PAD_DLEFT, PAD_DRIGHT, PAD_L, PAD_R,   /* digital, also the bits of controls_input_t.pad */
    PAD_LS_UP, PAD_LS_DOWN, PAD_LS_LEFT, PAD_LS_RIGHT, PAD_RS_UP, PAD_RS_DOWN, PAD_RS_LEFT, PAD_RS_RIGHT,   /* sticks, analog */
    PAD_INPUTS
};
#define PAD_DIGITALS PAD_LS_UP   /* the digital buttons PAD_A..PAD_R: the ones that take a HOLD binding (#516) */
enum {
    MOUSE_BTN_LEFT, MOUSE_BTN_MIDDLE, MOUSE_BTN_RIGHT, MOUSE_BTN_SIDE, MOUSE_WHEEL_UP, MOUSE_WHEEL_DOWN, MOUSE_WHEEL_ANY,
    MOUSE_MOVE_LEFT, MOUSE_MOVE_RIGHT, MOUSE_MOVE_UP, MOUSE_MOVE_DOWN, MOUSE_INPUTS
};
#define KEY_LCTRL 0xe0   /* modifier keys sit at their HID usage, 0xe0..0xe7 */
#define KEY_LSHIFT 0xe1
#define KEY_LALT 0xe2
#define KEY_RCTRL 0xe4
#define KEY_RSHIFT 0xe5
#define KEY_RALT 0xe6
#define KEY_ESCAPE 0x29
#define KEY_ENTER 0x28
#define KEY_SPACE 0x2c

typedef struct { uint16_t input, modifier; } controls_binding_t;
typedef struct { controls_binding_t slot[ACT_COUNT][CONTROLS_SLOTS]; } controls_map_t;

/* What the devices say this frame. */
typedef struct {
    int have_pad, have_keyboard, have_mouse;
    int second_stick;             /* the pad has a second analog stick: its Maple capabilities say so, or it has been seen to move (controls_dc.c); a plain Dreamcast pad has none */
    uint32_t pad;                 /* bit PAD_A..PAD_R */
    uint8_t ltrig, rtrig;         /* the analogue triggers, 0..255 (the pad bits L / R are these past 64); 0 without a pad */
    int start;                    /* pad START or keyboard escape: the pause control, not rebindable */
    int8_t lx, ly, rx, ry;        /* sticks, Dreamcast ranges (-128..127, y negative up) */
    int8_t rx_rest, ry_rest;      /* where the second stick first rested (controls_dc.c): menu_pad_input measures it from there, so an axis that reports a fixed edge value never scrolls a menu */
    uint8_t keys[32];             /* bit per HID usage, 0..255 */
    uint8_t mouse_buttons;        /* bit per MOUSE_BTN_* */
    float mouse_dx, mouse_dy;     /* pixels since last frame */
    int wheel;                    /* notches since last frame, positive up */
    int have_rod;                 /* FISHING ROD (EXP): a rod by its name (controls_rod_name); the fields below are its own, the trigger / second-stick channels stay zeroed (controls_rod_filter) */
    int8_t rod_raw[3];            /* accel X (joy2x, right +), Y (joy2y, down +), Z (ltrig - 128, forward +), counts */
    uint8_t rod_reel;             /* reel speed (rtrig): 0 stopped .. 255 at 360 rpm, updated every 100 ms */
    uint8_t rod_melee, rod_fire, rod_fire_pressed, rod_auto_ok;   /* a flick this frame; the reel turning (and its first frame); rod_auto_rest is set */
    float rod_g[3];               /* the low-passed vector (gravity: the tilt), counts */
    float rod_auto_rest[3];       /* g once the rod was held still 0.5 s: the level until LEVEL ROD is pressed */
} controls_input_t;

typedef struct {
    uint32_t held_prev, phys_prev;
    float hold[ACT_COUNT];
    uint8_t cancelled[ACT_COUNT];
    float btn_hold[PAD_DIGITALS];   /* #516: how long each pad button that has a HOLD binding has been down (s) */
    uint16_t btn_prev, btn_cancel;  /* bit per button: down last frame; this press is a chord's, so neither its tap nor its hold counts */
} controls_state_t;

typedef struct {
    float value[ACT_COUNT];       /* 0..1, analog for stick bindings */
    uint32_t held, pressed, released;   /* bit per ACT_*: a tap action (melee, swap) is "pressed" on release; crouch is held after the tap time */
    uint32_t digital;             /* the action's strongest source is a button or key: the look ramps instead of using the stick curve */
    float mouse_look[2];          /* look actions bound to mouse motion: pixels right and down */
} controls_out_t;

/* Defaults. Fills the map of one scheme. */
void controls_scheme_defaults(controls_map_t *map, int scheme);
/* The pad that also works with the keyboard and mouse scheme (the first gamepad is added to the keyboard's, as OpenCE does). */
const controls_map_t *controls_key_mouse_pad_map(void);
/* The extra map every pad scheme evaluates beside the player's own: the keyboard and mouse defaults (unplugged devices read zero). */
const controls_map_t *controls_keyboard_mouse_extra_map(void);
void controls_classic_defaults_v38(controls_map_t *m);   /* the CLASSIC layout before 2026-10-23: the model viewer's map on a single stick pad (level.c) */

void controls_state_reset(controls_state_t *state);
/* One frame. extra may be NULL. dt in seconds. */
void controls_eval(const controls_map_t *map, const controls_map_t *extra, const controls_input_t *in, controls_state_t *state,
                   float dt, controls_out_t *out);
/* player_enable_input false (OpenCE players.c:4982: "the player can still free-look, but nothing else"): drops every action but the four look ones from one frame's output. */
void controls_input_off(controls_out_t *out);
/* The look actions a frame deflects past `threshold` (OpenCE player_control.c:1756 player_control_action_test_note latches them for the scripts' look tests): bit 0 up, 1 down, 2 left, 3 right. */
unsigned controls_look_latch(const controls_out_t *out, float threshold);
/* DUAL STICK looks with the second analog stick. A pad that has none (a standard Dreamcast pad)
   could never turn the camera, so there DUAL STICK is played with the D-pad looking
   (controls_effective_map's D-pad look map: stick moves, face buttons the action diamond; a
   fishing rod on CLASSIC plays it too). The DUAL STICK map's own D-pad is the light / grenade
   type / crouch, so the D-pad cannot simply be added to it. The player's maps, REMAP and
   BUTTON GUIDE are unchanged; this is the map the frame evaluates (and the HUD prompts name). */
int controls_dual_fallback(int scheme, const controls_input_t *in);
/* #442 SECOND STICK (SETTINGS > CONTROLS): AUTO decides from the pad, ON plays the second stick, OFF never. Her PantherDC on a USB4Maple answers the capability word 0xFFFF3F00: EVERY bit set,
 * the second D-pad, Z and D too (a standard Dreamcast pad is 0xFE060F00, a dual analog pad or the fishing rod 0xFE063F00; none sets Z, D or the second D-pad), with the right stick coming in as
 * the D-pad. Such a word claims everything and is not believed: the ANALOG2 bits only count with none of those, else the stick must have been SEEN to move (controls_stick2_poll). */
enum { STICK2_AUTO, STICK2_ON, STICK2_OFF, STICK2_MODES };
#define CONTROLS_CAPS_NOT_SEGA 0x00F90000u   /* Z (16), D (19), the second D-pad (20-23): bits no Sega pad sets */
#define CONTROLS_CAPS_ANALOG2 0x00003000u    /* KOS CONT_CAPABILITY_ANALOG2_X | _Y */
static inline int controls_caps_trusted(unsigned caps) { return (caps & CONTROLS_CAPS_NOT_SEGA) == 0; }
int controls_second_stick_decide(int mode, unsigned caps, int seen);   /* 1: the pad has a second stick */
extern int controls_second_stick_mode;   /* STICK2_*: menu.c keeps it equal to the saved setting; controls_dc.c reads it at every poll */
/* The scheme the frame plays: DUAL STICK on a pad with one stick, and CLASSIC + MOUSE with no mouse plugged in, play as CLASSIC (a saved choice is never changed). */
int controls_scheme_effective(int scheme, const controls_input_t *in);
const controls_map_t *controls_effective_map(const controls_map_t *maps, int scheme, const controls_input_t *in);
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
/* #530 dual wield: `map` as the frame evaluates it while a gun is held in each hand (written into `out`, which is returned): ZOOM is the left gun's fire (the left trigger, the right mouse button, Z), and the grenade
 * has no binding (Halo 2: no throw with both hands full). */
const controls_map_t *controls_dual_map(const controls_map_t *map, controls_map_t *out);
#endif
/* The map evaluated beside the player's: KEY + MOUSE the classic pad, CLASSIC + MOUSE (a mouse in) the keyboard's rows alone (its own mouse rows are the scheme's), else the keyboard and mouse defaults. */
const controls_map_t *controls_overlay_map(int scheme, const controls_input_t *in);
/* The second stick's rest value and whether it is a stick at all (controls_dc.c keeps one of these). The state starts again, rest and "seen to move" forgotten, when another pad answers, when its capability
 * bits change, or when no pad answered in between (KOS keeps the same device pointer for a slot across an unplug and replug, so the pointer alone cannot tell a new pad). */
typedef struct { const void *id; unsigned caps; int valid, rest_set, seen; int8_t rest_rx, rest_ry; } controls_stick2_t;
void controls_stick2_absent(controls_stick2_t *st);   /* no pad answered this poll */
/* One poll of a present pad: id its device, caps its capability bits (any value that changes with the pad's kind), rx / ry the second stick now. Fills the rest value; returns 1 when the
 * stick has been seen to move 48 or more from its rest. */
int controls_stick2_poll(controls_stick2_t *st, const void *id, unsigned caps, int8_t rx, int8_t ry, int8_t *rest_rx, int8_t *rest_ry);
/* #351, Sega's Fishing Controller spec Rev 0.80 (read 2026-11-14): the rod's capability word is 00 3F 06 FE = 0xFE063F00, which is BIT FOR BIT KOS's CONT_TYPE_DUAL_ANALOG_CONTROLLER (and
 * CONT_TYPE_FISHING_ROD is that same set), so the word cannot tell a rod from any dual-analog pad: cont_is_type(FISHING_ROD) would zero the triggers and right stick of a legitimate pad.
 * The rod is recognised by its maple product NAME, " Dreamcast Fishing Controller " (30 bytes, space padded, NOT NUL-terminated): "FISH" in any case. A size-bounded scan, plain values, so the
 * host test can feed fake devices. */
static inline int controls_rod_name(const char *name, unsigned size) {
    for (unsigned i = 0; name && i + 4 <= size; i++) {
        if (!name[i]) break;
        if ((name[i] | 0x20) == 'f' && (name[i + 1] | 0x20) == 'i' && (name[i + 2] | 0x20) == 's' && (name[i + 3] | 0x20) == 'h') return 1;
    }
    return 0;
}
/* #506 FISHING ROD (EXP) on any port: the rod has no VMU slot, so a pad (with the VMU) is always plugged in too, in either order. names[p]: port p's controller name, NULL: no controller.
 * controls_rod_port: the first port whose controller is a rod, -1 none. controls_pad_port: the first controller port that is not skip (the rod's port; -1 skips none), -1 none. */
static inline int controls_rod_port(const char *const names[4], unsigned size) {
    for (int p = 0; p < 4; p++) if (names[p] && controls_rod_name(names[p], size)) return p;
    return -1;
}
static inline int controls_pad_port(const char *const names[4], int skip) {
    for (int p = 0; p < 4; p++) if (names[p] && p != skip) return p;
    return -1;
}
extern int controls_rod_mode;   /* #506: FISHING ROD (EXP) on: menu.c and settings.c keep it equal to the saved setting; controls_dc.c reads it at every poll */
/* Log a pad's capability word and name ONCE per device (its id and word change): at most 8 lines a run (serial rule), so a pad that comes and goes cannot flood the line. */
typedef struct { const void *id; unsigned word, logs; } controls_padlog_t;
static inline int controls_padlog_due(controls_padlog_t *log, const void *id, unsigned word) {
    if (log->id == id && log->word == word) return 0;
    log->id = id; log->word = word;
    if (log->logs >= 8) return 0;
    log->logs++;
    return 1;
}
/* #351: a Dreamcast fishing rod (ASCII HKT-8700, KOS CONT_TYPE_FISHING_ROD) reports its ACCELERATION sensor on the pad's trigger and second-stick channels (Sega's spec via Flycast issue
 * #681: A1 reel -> rtrig, A2 accel Z -> ltrig (rests 128), A3 / A4 the thumb stick -> joyx / joyy, A5 / A6 accel X / Y -> joy2x / joy2y). Read as a plain pad it would hold L forever and drift
 * the look. Accel and reel are NOT triggers or a stick: the rod keeps its thumb stick and buttons only, until approval on a rod mapping. Called by controls_dc.c on a rod after the pad was read. */
static inline void controls_rod_filter(controls_input_t *in) {
    in->ltrig = in->rtrig = 0;
    in->pad &= ~((1u << PAD_L) | (1u << PAD_R) | (1u << PAD_DUP) | (1u << PAD_DDOWN) | (1u << PAD_DLEFT) | (1u << PAD_DRIGHT));   /* the d-pad bits too: the thumb stick raises Ua / Da / La / Ra at < 0x30 / > 0xD0 (spec 1.4), so a scheme's d-pad actions would fire with the stick */
    in->rx = in->ry = in->rx_rest = in->ry_rest = 0;
    in->second_stick = 0;
}
/* FISHING ROD (EXP) (2026-11-14, Senior's rod_spec; no OpenCE counterpart: DEPARTURE "Dreamcast hardware: rod input"). A layer on top of the player's scheme, never a scheme:
 * tilt = look (rate past a dead zone; roll turns, the sensor cannot see yaw), a flick = melee, the reel turning = fire, the scheme's melee button (B) a tap = grenade (its hold stays the switch grenade, #516).
 * Counts: +-10 G over 0x11..0xF0, so 1 G = about 11 counts (spec Rev 0.80 via Junior; the signs and whether the sensor reports gravity at rest wait for her rod: ROD_SIGN_*). */
#define ROD_G_COUNTS 11.0f       /* full tilt (90 degrees, 1 G) in counts, ESTIMATE */
#define ROD_DEAD 0.15f           /* of full tilt */
#define ROD_TAU 0.15f            /* the low-pass time constant (s): the tilt */
#define ROD_FLICK 48.0f          /* high-pass magnitude for a melee (counts, about 4 G), ESTIMATE */
#define ROD_LOCKOUT 0.3f         /* between two flick melees (s) */
#define ROD_REEL_FIRE 0x10       /* reel speed that holds fire, about 22 rpm, ESTIMATE */
#define ROD_AUTO_TIME 0.5f       /* the automatic level: the rod held still this long (s) */
#define ROD_STILL 2.75f          /* still = every reading within a quarter G of the tilt (counts), ESTIMATE until her rod's noise is read */
#define ROD_SIGN_PITCH (-1.0f)   /* look up = -Z tilt (tip up: gravity leaves Y toward -Z); U until her rod */
#define ROD_SIGN_ROLL 1.0f       /* turn right = +X tilt; U until her rod */
typedef struct { float g[3], melee_wait, seen_t; int primed, auto_ok, fire; float auto_rest[3]; } controls_rod_t;
void controls_rod_reset(controls_rod_t *r);
/* One poll of a rod: reads in->rod_raw / rod_reel, fills rod_g, rod_auto_rest / rod_auto_ok, rod_melee, rod_fire / rod_fire_pressed. dt in seconds. */
void controls_rod_step(controls_rod_t *r, controls_input_t *in, float dt);
/* ON and a rod: the layer's look, melee and fire added to a frame's output after controls_eval; rest = the saved level (NULL: the automatic one). */
void controls_rod_apply(controls_out_t *co, const controls_input_t *in, const int8_t *rest);
/* #347: the mouse's wheel is OpenCE's one switch per scroll (xinput_sdl.c:853-868 wheel_update: a scroll presses once, the next only after the wheel was still for WHEEL_SCROLL_GAP_MS).
 * raw: notches (positive up) summed since the last call; returns the notches the frame acts on (+-1 at the start of a scroll, else 0). dt in seconds. */
#define CONTROLS_WHEEL_GAP 0.2f
typedef struct { float still; int scrolling; } controls_wheel_t;
int controls_wheel_step(controls_wheel_t *w, int raw, float dt);
/* Value of one input this frame: 0..1 (stick directions after the dead zone), pixels for mouse motion, notches for the wheel. */
float controls_input_value(const controls_input_t *in, unsigned input);
/* A pad input that is a digital button (not a stick or the mouse's motion). */
int controls_input_is_digital(unsigned input);

/* Text. Names are short capitals for the menus and the help messages. */
const char *controls_action_name(int action);
const char *controls_scheme_name(int scheme);
void controls_input_name(unsigned input, char *out, size_t size);
void controls_input_name_lang(unsigned input, char *out, size_t size);   /* #335: the same in the language in use (LA); controls_binding_text uses it */
/* "L + B", "W / UP" for what an action is bound to in this map (both slots, joined). */
void controls_binding_text(const controls_map_t *map, int action, char *out, size_t size);
/* The short text of the first binding of an action for a one line hint ("PUSH <this> TO TOGGLE HUD" on a VMU): "Y", "D-PAD UP", "WHEEL", a modifier as "L AND B", and "HOLD " in front when
 * the action shares its button with crouch (the tap / hold pair: the hold is the second action). Only letters, digits, space and - . / : the VMU's 3x5 font has no more. */
void controls_hint_text(const controls_map_t *map, int action, char *out, size_t size);
/* The help screen's word for the device an action's first binding is on (the vehicle help's %move / %look): "the stick" ("the left stick" when the map uses a second stick),
 * "the right stick", "the D-pad", "the face buttons", "the mouse", "the W A S D keys" (the four keys of its move or look group); else controls_binding_text. */
void controls_device_text(const controls_map_t *map, int action, char *out, size_t size);
/* The sprite of the messaging icon sheet for a pad input (A B X Y = 0..3, L R = 6 7), -1 when the input has no icon. */
int controls_input_icon(unsigned input);
/* #516 TAP / HOLD. controls_bind_input: the device input of a binding (the HOLD bit cleared). controls_bind_is_hold: the binding is a HOLD. */
static inline int controls_bind_input(unsigned id) { return (int)(id & ~(unsigned)BIND_HOLD); }
static inline int controls_bind_is_hold(const controls_binding_t *b) { return (b->input & BIND_HOLD) != 0; }
/* The action on pad input `input`'s TAP (hold 0) or HOLD (hold 1) in this map, -1 none. A chord binding (modifier set) is not a slot. */
int controls_button_action(const controls_map_t *map, unsigned input, int hold);
/* Puts action (-1: none) on pad input's TAP or HOLD: the slot's old action loses it, the new one takes a free slot (else its second). Keeps the other actions as they are. */
void controls_button_set(controls_map_t *map, unsigned input, int hold, int action);
/* What scheme's defaults put on pad input's TAP or HOLD, -1 none. */
int controls_button_default(int scheme, unsigned input, int hold);
/* An action that can be the HOLD of a button: not fire, zoom, move or look. */
int controls_action_holdable(int action);
/* The pad input of an action's first TAP / HOLD binding (IN_PAD + ...), 0 none; hold != 0 asks for the HOLD. */
unsigned controls_action_input(const controls_map_t *map, int action, int hold);
/* The action's pad button also has a HOLD binding: its TAP fires on release (the button that also holds the flashlight, a grenade, ...). */
int controls_action_tap_deferred(const controls_map_t *map, int action);
/* The same actions read for a seated player (vehicles spec D10, docs/CONTROLS.md "In a vehicle"): the physical controls keep their meaning, the
 * actions that drive a unit on foot become the driver's. Forward minus back is the throttle (-1..1, analog on a stick, +-1 on a button or key),
 * the strafe pair the slide (the Warthog has none), the look pair and the look vector turn the facing, jump is the handbrake (_unit_control_jump_bit),
 * crouch is passed on. The action button exits (a press; it enters on foot). Zoom is the horn (Halo: DCE DEPARTURE, no CE source): held, and not
 * while fire is held (LT with RT is the debug chord). Melee and the two switches do nothing; the grenade held pulls the secondary trigger of a seat the player
 * guns from (level.c vehicle_gun_player_held: the Banshee's fuel rod, the tank's machine gun). */
typedef struct {
    float throttle, strafe;       /* -1..1; strafe positive LEFT, as OpenCE's throttle.j (input_abstraction.c :643-651; the Ghost slides along +left) */
    float look_yaw, look_pitch;   /* -1..1, right and up positive; the same values the on-foot look reads */
    int brake, crouch;            /* held */
    int action_pressed;           /* the action button went down this frame */
    int horn;                     /* the horn (ZOOM held, FIRE not held); the driver's seat and the Warthog decide in level.c */
} controls_vehicle_t;
void controls_vehicle_map(const controls_out_t *co, controls_vehicle_t *out);

/* Drops every input id that is not a real one (a damaged or newer save). */
void controls_map_sanitize(controls_map_t *map);
/* Sets one slot to a plain input (no modifier). */
void controls_bind(controls_map_t *map, int action, int slot, unsigned input);

#endif
