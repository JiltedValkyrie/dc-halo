/* F-DEBUG-CODE-RELEASE: the title's debug code (up up down down up up up up) on a release or tester image (SERIAL_VERBOSE 0) and on a PARITYTEST image (SERIAL_VERBOSE 1).
 * tests/test_debug_code_release.py builds this file with src/menu.c and src/settings.c twice, once with each value, and runs both.
 *   release: the code is a plain run of title presses. Nothing unlocks (no DEBUG row, no VMU test screen, debug mode stays off), and a save made with debug values on loads with them off.
 *   PARITYTEST: the code unlocks debug mode (the last UP plays the accept sound and stays on the title). */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "settings.h"

#if SERIAL_VERBOSE
int xf_movca = 1;   /* level.c's; a PARITYTEST menu.c has the FAST CACHE WRITES row */
#endif

static uint64_t now;
static menu_sound_t tap(menu_t *m, unsigned key) {
    menu_update(m, 0, now += 20);
    return menu_update(m, key, now += 20);
}

static const unsigned code[] = { INPUT_UP, INPUT_UP, INPUT_DOWN, INPUT_DOWN, INPUT_UP, INPUT_UP, INPUT_UP, INPUT_UP };

int main(void) {
    menu_t c; menu_init(&c);
    menu_dev_image = 0;
    const int rows = menu_settings_rows(&c);
#if SERIAL_VERBOSE
    for (int i = 0; i < 7; i++) assert(tap(&c, code[i]) == MENU_SILENT);
    assert(!menu_dev_image && c.page == PAGE_TITLE);
    assert(tap(&c, code[7]) == MENU_ACCEPT && menu_dev_image && c.page == PAGE_TITLE);   /* the last UP: the accept sound, still on the title */
    assert(menu_settings_rows(&c) == rows + 1 && vmu_screen_offered(VMU_SCREEN_GEOMETRY));   /* the DEBUG row and the VMU test screens */
    assert(tap(&c, INPUT_ACCEPT) == MENU_ACCEPT && c.page == PAGE_SCHEME_ASK);   /* START then goes on as usual */
    menu_dev_image = 0;
    /* a wrong press starts over; the first step counts again; another page never counts */
    menu_init(&c);
    tap(&c, INPUT_UP); tap(&c, INPUT_UP); tap(&c, INPUT_LEFT);
    for (int i = 2; i < 8; i++) tap(&c, code[i]);
    assert(!menu_dev_image);   /* UP UP LEFT then the last 6 steps: no unlock */
    menu_init(&c);
    tap(&c, INPUT_UP); tap(&c, INPUT_UP); tap(&c, INPUT_LEFT);
    for (int i = 0; i < 8; i++) tap(&c, code[i]);
    assert(menu_dev_image && c.page == PAGE_TITLE);   /* a wrong press, then the whole code: unlocks */
    menu_dev_image = 0;
    menu_init(&c);
    tap(&c, INPUT_UP); tap(&c, INPUT_UP); tap(&c, INPUT_DOWN); tap(&c, INPUT_UP);   /* the wrong UP is step 1 again */
    for (int i = 1; i < 8; i++) tap(&c, code[i]);
    assert(menu_dev_image);
    menu_dev_image = 0;
    menu_init(&c);
    for (int i = 0; i < 7; i++) tap(&c, code[i]);
    menu_update(&c, 0, now += 20);
    menu_update(&c, INPUT_UP | INPUT_LEFT, now += 20);   /* two buttons at once, not the code's last UP */
    assert(c.code_pos == 0 && !menu_dev_image);
    menu_init(&c); c.page = PAGE_MAIN;
    for (int i = 0; i < 8; i++) tap(&c, code[i]);
    assert(!menu_dev_image);
    menu_init(&c);
    for (int i = 0; i < 7; i++) tap(&c, code[i]);
    c.page = PAGE_MAIN; menu_update(&c, 0, now += 20); c.page = PAGE_TITLE;
    assert(c.code_pos == 0);
    printf("debug_code_test: PARITYTEST unlocks: ok\n");
#else
    for (int round = 0; round < 2; round++) {   /* twice in a row is no different */
        for (int i = 0; i < 8; i++) assert(tap(&c, code[i]) == MENU_SILENT);   /* no accept sound on the last UP */
        assert(!menu_dev_image && c.page == PAGE_TITLE && c.code_pos == 0);
    }
    assert(menu_settings_rows(&c) == rows);   /* no DEBUG row */
    assert(!vmu_screen_offered(VMU_SCREEN_GEOMETRY) && !vmu_screen_offered(VMU_SCREEN_POSITION) && !vmu_screen_offered(VMU_SCREEN_FRAME));
    assert(tap(&c, INPUT_ACCEPT) == MENU_ACCEPT && c.page == PAGE_SCHEME_ASK && !menu_dev_image);   /* START goes on as usual */

    /* a save made in debug mode (a PARITYTEST session) with debug values on, loaded on a release image */
    menu_t s, r; uint8_t blob[SETTINGS_SIZE];
    menu_init(&s); menu_init(&r);
    menu_dev_image = 1;
    s.debug_info = DEBUG_INFO_TIERS - 1;
    s.video.debug_bits = MENU_DBG_ALL; s.video.debug_ladder = 1;
    s.video.debug_ship_cards = s.video.debug_all_cards = s.video.debug_upfails = 1;
    s.vmu_screen[0] = VMU_SCREEN_GEOMETRY; s.vmu_screen[1] = VMU_SCREEN_FRAME;
    settings_pack(&s, blob);
    menu_dev_image = 0;
    assert(settings_unpack(&r, blob, sizeof(blob)) == 0);
    assert(r.debug_info == 0 && r.video.debug_bits == 0 && r.video.debug_ladder == 0);
    assert(!r.video.debug_ship_cards && !r.video.debug_all_cards && !r.video.debug_upfails);
    for (int i = 0; i < VMU_SLOTS; i++) {   /* a saved test screen shows the slot's default */
        const int e = vmu_screen_effective(r.vmu_screen, i);
        assert(e != VMU_SCREEN_GEOMETRY && e != VMU_SCREEN_POSITION && e != VMU_SCREEN_FRAME && e == vmu_screen_effective(NULL, i));
    }
    /* the debug values a save never holds (this session only) are cleared by menu_sanitize too, should a menu ever carry them in */
    s.video.skull_all = 1; s.video.debug_serial = 1; s.video.look_diag = 2; s.video.detail_depth = 4;
#if PVR_FX_LIVE
    s.video.fx_fog_colour = 1; s.video.fx_fog_dist = 1;
#endif
    menu_sanitize(&s);
    assert(!s.video.skull_all && !s.video.debug_serial && s.video.look_diag == 0 && s.video.detail_depth == 0);
#if PVR_FX_LIVE
    assert(s.video.fx_fog_colour == 0 && s.video.fx_fog_dist == 0);
#endif
    assert(s.debug_info == 0 && s.video.debug_bits == 0 && s.video.debug_ladder == 0 && !s.video.debug_ship_cards);
    printf("debug_code_test: release no-op: ok\n");
#endif
    return 0;
}
