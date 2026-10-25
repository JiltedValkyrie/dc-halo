/* Host test of src/firefight_overlay.h (FIREFIGHT's pause overlay; Halo: DCE DEPARTURE from OpenCE's solo pause, OpenCE's multiplayer pause: player_control.c:606-621 / 655-659).
 * gcc -std=c11 -Wall -Wextra -Werror -I src tests/firefight_overlay_test.c -lm */
#include <stdio.h>
#include "firefight_overlay.h"
#include "firefight_waves.h"

static int failures;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)

static int tap(ffo_t *o, unsigned bits, int lines, int shown) { ffo_input(o, 0, lines, shown); return ffo_input(o, bits, lines, shown); }

int main(void) {
    ffo_t o = { 0 };
    CHECK(ffo_player_input(&o) && ffo_input(&o, INPUT_ACCEPT, 0, 0) == FFO_ACT_NONE);   /* closed: nothing */
    ffo_open(&o);
    CHECK(o.open && o.row == FFO_ROW_RESUME && o.tab == FFO_TAB_CONTROLS && !ffo_player_input(&o));
    CHECK(ffo_input(&o, INPUT_ACCEPT, 0, 0) == FFO_ACT_NONE);   /* a START still held on the opening frame (the menus' accept) is no press */
    CHECK(tap(&o, INPUT_TAB_NEXT, 0, 0) == FFO_ACT_MOVE && o.tab == FFO_TAB_CHAT);
    CHECK(tap(&o, INPUT_TAB_PREV, 0, 0) == FFO_ACT_MOVE && o.tab == FFO_TAB_CONTROLS);
    CHECK(tap(&o, INPUT_TAB_PREV, 0, 0) == FFO_ACT_MOVE && o.tab == FFO_TAB_CARNAGE);   /* wraps */
    CHECK(tap(&o, INPUT_RIGHT, 0, 0) == FFO_ACT_MOVE && o.row == FFO_ROW_SETTINGS);
    CHECK(tap(&o, INPUT_ACCEPT, 0, 0) == FFO_ACT_SETTINGS);
    CHECK(tap(&o, INPUT_RIGHT, 0, 0) == FFO_ACT_MOVE && o.row == FFO_ROW_QUIT);
    CHECK(tap(&o, INPUT_ACCEPT, 0, 0) == FFO_ACT_QUIT);
    CHECK(tap(&o, INPUT_RIGHT, 0, 0) == FFO_ACT_MOVE && o.row == FFO_ROW_RESUME);   /* wraps */
    CHECK(tap(&o, INPUT_ACCEPT, 0, 0) == FFO_ACT_RESUME);
    CHECK(tap(&o, INPUT_BACK, 0, 0) == FFO_ACT_RESUME);
    /* the scrolled list: 24 chat lines, 14 shown, 10 lines back at most */
    o.tab = FFO_TAB_CHAT;
    CHECK(tap(&o, INPUT_UP, 24, 14) == FFO_ACT_NONE && o.scroll == 0);
    for (int i = 0; i < 15; i++) tap(&o, INPUT_DOWN, 24, 14);
    CHECK(o.scroll == 10);
    CHECK(tap(&o, INPUT_TAB_NEXT, 24, 14) == FFO_ACT_MOVE && o.scroll == 0);   /* a new tab starts at the top */
    /* the settings pages hold the pad: the overlay answers nothing */
    o.settings = 1;
    CHECK(tap(&o, INPUT_ACCEPT, 0, 0) == FFO_ACT_NONE && tap(&o, INPUT_BACK, 0, 0) == FFO_ACT_NONE && !ffo_player_input(&o));
    ffo_close(&o);
    CHECK(!o.open && !o.settings && ffo_player_input(&o));
    o.tab = FFO_TAB_WAVE;
    ffo_open(&o);
    CHECK(o.tab == FFO_TAB_WAVE && o.row == FFO_ROW_RESUME);   /* opens on the tab it was left on */

    /* the game runs on: level.c steps the director every frame whatever the overlay says; 300 frames of 1/60 s with it open move the clock 5 s and the pre-wave count down */
    ff_dir_t d;
    ff_dir_init(&d, 1234u, 6u, FF_SPAWN_R, 0);
    const float where[2] = { 0.0f, 0.0f };
    ff_order_t orders[FF_MAYHEM_LIVE_CAP];
    unsigned events = 0, made = 0;
    for (int f = 0; f < 300; f++) {
        CHECK(!ffo_player_input(&o));
        made += ff_dir_step(&d, 1.0f / 60.0f, 0, where, orders, FF_MAYHEM_LIVE_CAP, &events);
    }
    CHECK(d.clock > 4.99f && d.clock < 5.01f && d.pre_left > 24.99f && d.pre_left < 25.01f);
    for (int f = 0; f < 60 * 30; f++) made += ff_dir_step(&d, 1.0f / 60.0f, 0, where, orders, FF_MAYHEM_LIVE_CAP, &events);
    CHECK(d.state == FF_DIR_WAVE && d.wave == 1 && made > 0);   /* wave 1 came and made units while the overlay stayed open */
    CHECK(ffo_next_wave_s(1, 0, 0, 12.5f, 0, 0, FF_WAVE_MAX_S) == 12.5f && ffo_next_wave_s(0, 0, 1, 0, 0, 30.0f, FF_WAVE_MAX_S) == 10.0f);
    CHECK(ffo_next_wave_s(0, 1, 0, 0, 3.0f, 0, FF_WAVE_MAX_S) == 3.0f && ffo_next_wave_s(0, 0, 1, 0, 0, 45.0f, FF_WAVE_MAX_S) == 0.0f && ffo_next_wave_s(0, 0, 0, 0, 0, 0, FF_WAVE_MAX_S) < 0.0f);
    printf(failures ? "firefight_overlay_test: %d FAILED\n" : "firefight_overlay_test: ok\n", failures);
    return failures != 0;
}
