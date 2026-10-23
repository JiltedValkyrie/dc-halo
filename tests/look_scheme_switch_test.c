/* Host test: a control scheme changed in the pause menu applies to the very next frame. level.c reads ctl->scheme and ctl->maps[] (ctl = &menu.controls, the struct the pause menu
 * edits) at the top of every frame, so after the CONTROL SCHEME row steps (the same menu_update the resident pause runs) the camera must turn with the new scheme's look control.
 *   gcc -std=c11 -Wall -Wextra -Werror -Isrc tests/look_scheme_switch_test.c src/menu.c src/controls.c src/map.c -o look_scheme_switch_test */
#include <stdio.h>
#include <string.h>
#include "menu.h"
#include "controls.h"

static int failed;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL: " __VA_ARGS__); printf("\n"); failed++; } } while (0)

/* what a frame of the level does with the menu's controls: the effective map, the look it reads */
static unsigned frame_look(const menu_t *m, controls_input_t in, int frames) {
    controls_state_t st;
    controls_out_t out;
    unsigned latched = 0;
    controls_state_reset(&st);
    for (int f = 0; f < frames; f++) {
        controls_eval(controls_effective_map(m->controls.maps, m->controls.scheme, &in), m->controls.scheme == SCHEME_KEY_MOUSE ? controls_key_mouse_pad_map() : controls_keyboard_mouse_extra_map(),
                      &in, &st, 1.0f / 60.0f, &out);
        latched |= controls_look_latch(&out, .2f);
    }
    return latched;
}

int main(void) {
    static menu_t m;
    uint64_t now = 1000;
    menu_init(&m);
    CHECK(m.controls.scheme == SCHEME_FACE_MOVE, "the default scheme is SOUTHPAW (menu_init)");
    m.controls.scheme = SCHEME_DUAL_STICK;   /* what her VMU held */
    m.page = PAGE_CONTROLS;
    m.controls_row = 0;
    controls_input_t dpad_left;
    memset(&dpad_left, 0, sizeof(dpad_left));
    dpad_left.have_pad = 1;
    dpad_left.pad = 1u << PAD_DLEFT;
    /* DUAL STICK on a pad with a second stick: the D-pad is the grenade, not a look */
    dpad_left.second_stick = 1;
    CHECK(!(frame_look(&m, dpad_left, 30) & (1u << (ACT_LOOK_LEFT - ACT_LOOK_UP))), "DUAL STICK with a second stick: the D-pad must not look");
    /* the pause menu steps the scheme: LEFT from DUAL STICK = SOUTHPAW, again = CLASSIC */
    menu_update(&m, INPUT_LEFT, now += 500); menu_update(&m, 0, now += 100);
    CHECK(m.controls.scheme == SCHEME_FACE_MOVE, "LEFT on the scheme row: SOUTHPAW (got %d)", m.controls.scheme);
    controls_input_t stick_left;
    memset(&stick_left, 0, sizeof(stick_left));
    stick_left.have_pad = 1;
    stick_left.lx = -100;
    CHECK(frame_look(&m, stick_left, 30) & (1u << (ACT_LOOK_LEFT - ACT_LOOK_UP)), "SOUTHPAW, the very next frame: the stick looks left");
    menu_update(&m, INPUT_LEFT, now += 500); menu_update(&m, 0, now += 100);
    CHECK(m.controls.scheme == SCHEME_CLASSIC, "LEFT again: CLASSIC (got %d)", m.controls.scheme);
    CHECK(frame_look(&m, dpad_left, 30) & (1u << (ACT_LOOK_LEFT - ACT_LOOK_UP)), "CLASSIC, the very next frame: the D-pad looks left");
    /* the same pad without a second stick on DUAL STICK: the fallback looks with the D-pad */
    m.controls.scheme = SCHEME_DUAL_STICK;
    dpad_left.second_stick = 0;
    CHECK(frame_look(&m, dpad_left, 30) & (1u << (ACT_LOOK_LEFT - ACT_LOOK_UP)), "DUAL STICK without a second stick: the D-pad looks left (fallback)");
    if (failed) return 1;
    printf("look_scheme_switch_test: ok\n");
    return 0;
}
