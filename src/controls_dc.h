/* Dreamcast side of the controls: reads the pad, keyboard and mouse on the Maple bus into a controls_input_t. */
#ifndef HALO_CONTROLS_DC_H
#define HALO_CONTROLS_DC_H

#include "controls.h"
#include "menu.h"

/* Reads port A's pad (and second stick), the first keyboard and the first mouse. dt scales the mouse: the Maple driver keeps only the
 * newest 1/60 s report, so a frame slower than that sees a share of the motion and takes the rest on trust. */
void controls_dc_poll(controls_input_t *in, float dt);
/* Menu navigation (INPUT_* of menu.h) from the pad and the keyboard: arrows or D-pad/stick move, A START ENTER SPACE accept, B ESC BACKSPACE back. */
unsigned controls_dc_menu_input(int *have_input);
/* The keys typed since the last call, as menu characters (A-Z, 0-9, '-', 8 for
 * Backspace), up to max. The keyboard's queue is emptied either way.
 * Returns 0 for none, or no keyboard. */
int controls_dc_typed(char *out, int max);
/* 1 while the keyboard is what plays the menus: it was pressed after the pad last was, or it is the only device. The menus then name its keys (menu_draw_info_t.keys). */
int controls_dc_keys_in_use(void);
/* #506 FISHING ROD (EXP) on any port. controls_dc_player_pad: the device that plays (the rod with the setting on, else the first controller). controls_dc_pad: the plain pad's raw
 * buttons (START, debug codes; with the setting on and a rod plugged, the first controller that is not the rod, NULL if none). Setting off: both are maple_enum_type(0, CONTROLLER). */
struct maple_device;
struct maple_device *controls_dc_player_pad(void);
struct maple_device *controls_dc_pad(void);
/* REMAP capture: call controls_dc_capture_begin() when menu.remap_capture turns on, then every frame controls_dc_capture() until it
 * returns nonzero: an input id (controls.h), or CONTROLS_CAPTURE_CLEAR for START or ESCAPE. Waits until everything is released first. */
void controls_dc_capture_begin(void);
unsigned controls_dc_capture(void);

/* One call a frame from a menu loop: runs the capture when the REMAP page asked for one (binds, or cancels with the press) and
 * blanks *input while it does. */
void controls_dc_service_capture(menu_t *menu, unsigned *input);

#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
/* #571: the mouse's raw counts since the match start cleared it (level.c MOUSELOOK row): every take, and the takes made by a menu poll (controls_dc_menu_input), whose movement the look never sees. */
typedef struct { long abs_dx, abs_dy, menu_abs_dx; unsigned takes, menu_takes; int max_dx; } controls_mouse_tally_t;
extern controls_mouse_tally_t controls_mouse_tally;
#endif

#endif
