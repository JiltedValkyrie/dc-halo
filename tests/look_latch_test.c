/* Host test: every control scheme turns the camera and latches the four look directions the a10 tutorial waits for (player_action_test_look_relative_*, OpenCE
 * player_control.c:1756 player_control_action_test_note), also with player_enable_input false (tutorial_setup: players.c:4982 free-look stays). It drives the real controls_eval
 * the way level.c does (the scheme's own map plus the keyboard / mouse extra map) with a synthetic pad, half a second per direction.
 *   gcc -std=c11 -Wall -Wextra -Werror -Isrc tests/look_latch_test.c src/controls.c -o look_latch_test */
#include <stdio.h>
#include <string.h>
#include "controls.h"

static int failed;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL: " __VA_ARGS__); printf("\n"); failed++; } } while (0)

enum { UP, DOWN, LEFT, RIGHT };
/* What the physical control of direction d is: a pad bit or a stick axis, per scheme (docs/CONTROLS.md). */
static void press(controls_input_t *in, int scheme, int dir, int on) {
    static const unsigned classic[4] = { PAD_DUP, PAD_DDOWN, PAD_DLEFT, PAD_DRIGHT };
    int8_t v = on ? 100 : 0;
    if (scheme == SCHEME_CLASSIC) { if (on) in->pad |= 1u << classic[dir]; else in->pad &= ~(1u << classic[dir]); return; }
    if (scheme == SCHEME_FACE_MOVE) { if (dir == UP) in->ly = -v; if (dir == DOWN) in->ly = v; if (dir == LEFT) in->lx = -v; if (dir == RIGHT) in->lx = v; return; }
    if (scheme == SCHEME_DUAL_STICK) { if (dir == UP) in->ry = -v; if (dir == DOWN) in->ry = v; if (dir == LEFT) in->rx = -v; if (dir == RIGHT) in->rx = v; return; }
    {   /* KEYBOARD + MOUSE and CLASSIC + MOUSE: the mouse */
        const float d = on ? 40.0f : 0.0f;
        if (dir == UP) in->mouse_dy = -d;
        if (dir == DOWN) in->mouse_dy = d;
        if (dir == LEFT) in->mouse_dx = -d;
        if (dir == RIGHT) in->mouse_dx = d;
    }
}

static unsigned run(int scheme, int input_off, int pad_has_second_stick, unsigned *turned) {
    controls_map_t map;
    controls_state_t st;
    controls_input_t in;
    controls_out_t out;
    unsigned latched = 0;
    controls_scheme_defaults(&map, scheme);
    controls_state_reset(&st);
    *turned = 0;
    for (int dir = 0; dir < 4; dir++) {
        memset(&in, 0, sizeof(in));
        in.have_pad = 1;
        in.have_mouse = scheme == SCHEME_KEY_MOUSE || scheme == SCHEME_CLASSIC_MOUSE;
        for (int f = 0; f < 30; f++) {   /* half a second at 60 Hz */
            memset(&in, 0, sizeof(in));
            in.have_pad = 1;
            in.have_mouse = scheme == SCHEME_KEY_MOUSE || scheme == SCHEME_CLASSIC_MOUSE;
            if (pad_has_second_stick || scheme != SCHEME_DUAL_STICK) press(&in, scheme, dir, 1);
            controls_eval(&map, controls_overlay_map(scheme, &in), &in, &st, 1.0f / 60.0f, &out);
            const controls_out_t raw = out;
            if (input_off) controls_input_off(&out);
            latched |= controls_look_latch(&raw, .2f);
            /* the camera turns when the look value (or the mouse) reads on the frame level.c applies it from */
            if (out.value[ACT_LOOK_UP + dir] > .2f || ((scheme == SCHEME_KEY_MOUSE || scheme == SCHEME_CLASSIC_MOUSE) && (out.mouse_look[0] != 0 || out.mouse_look[1] != 0))) *turned |= 1u << dir;
        }
    }
    return latched;
}

int main(void) {
    for (int scheme = 0; scheme < CONTROLS_SCHEMES; scheme++)
        for (int off = 0; off < 2; off++) {
            unsigned turned;
            unsigned latched = run(scheme, off, 1, &turned);
            CHECK(latched == 15u, "%s input_off %d: latched %#x, want all four", controls_scheme_name(scheme), off, latched);
            CHECK(turned == 15u, "%s input_off %d: the camera turned %#x, want all four", controls_scheme_name(scheme), off, turned);
        }
    {   /* a standard Dreamcast pad has no second stick (joy2x / joy2y read 0): the DUAL STICK map alone cannot look on it ... */
        unsigned turned, latched = run(SCHEME_DUAL_STICK, 0, 0, &turned);
        CHECK(latched == 0 && turned == 0, "DUAL STICK on a pad without a second stick looks %#x", latched);
    }
    {   /* ... so the frame evaluates CLASSIC there (controls_effective_map): the D-pad looks, the stick walks, and the player's DUAL STICK map is untouched */
        controls_map_t maps[CONTROLS_SCHEMES], dual;
        controls_input_t in;
        controls_state_t st;
        controls_out_t out;
        for (int s = 0; s < CONTROLS_SCHEMES; s++) controls_scheme_defaults(&maps[s], s);
        dual = maps[SCHEME_DUAL_STICK];
        memset(&in, 0, sizeof(in));
        in.have_pad = 1;
        CHECK(controls_dual_fallback(SCHEME_DUAL_STICK, &in) && !controls_dual_fallback(SCHEME_CLASSIC, &in) && !controls_dual_fallback(SCHEME_FACE_MOVE, &in), "fallback only for DUAL STICK without a second stick");
        CHECK(controls_effective_map(maps, SCHEME_DUAL_STICK, &in) == &maps[SCHEME_CLASSIC], "DUAL STICK without a second stick evaluates CLASSIC");
        unsigned latched = 0;
        static const unsigned dpad[4] = { PAD_DUP, PAD_DDOWN, PAD_DLEFT, PAD_DRIGHT };
        for (int dir = 0; dir < 4; dir++) {
            controls_state_reset(&st);
            for (int f = 0; f < 30; f++) {
                memset(&in, 0, sizeof(in));
                in.have_pad = 1;
                in.pad = 1u << dpad[dir];
                controls_eval(controls_effective_map(maps, SCHEME_DUAL_STICK, &in), controls_keyboard_mouse_extra_map(), &in, &st, 1.0f / 60.0f, &out);
                latched |= controls_look_latch(&out, .2f);
            }
        }
        CHECK(latched == 15u, "DUAL STICK fallback: the D-pad latched %#x, want all four", latched);
        memset(&in, 0, sizeof(in));
        in.have_pad = 1;
        in.ly = -100;
        controls_state_reset(&st);
        controls_eval(controls_effective_map(maps, SCHEME_DUAL_STICK, &in), controls_keyboard_mouse_extra_map(), &in, &st, 1.0f / 60.0f, &out);
        CHECK(out.value[ACT_FORWARD] > .5f, "the stick still walks in the fallback");
        in.second_stick = 1;   /* a pad that has the second stick keeps DUAL STICK's own map */
        CHECK(!controls_dual_fallback(SCHEME_DUAL_STICK, &in) && controls_effective_map(maps, SCHEME_DUAL_STICK, &in) == &maps[SCHEME_DUAL_STICK], "a second stick keeps DUAL STICK");
        CHECK(!memcmp(&dual, &maps[SCHEME_DUAL_STICK], sizeof(dual)), "the DUAL STICK map is not modified");
    }
    if (failed) return 1;
    printf("look_latch_test: ok\n");
    return 0;
}
