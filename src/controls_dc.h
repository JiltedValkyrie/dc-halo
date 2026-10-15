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
/* REMAP capture: call controls_dc_capture_begin() when menu.remap_capture turns on, then every frame controls_dc_capture() until it
 * returns nonzero: an input id (controls.h), or CONTROLS_CAPTURE_CLEAR for START or ESCAPE. Waits until everything is released first. */
void controls_dc_capture_begin(void);
unsigned controls_dc_capture(void);

/* One call a frame from a menu loop: runs the capture when the REMAP page asked for one (binds, or cancels with the press) and
 * blanks *input while it does. */
void controls_dc_service_capture(menu_t *menu, unsigned *input);

#endif
