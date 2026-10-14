#include <assert.h>
#include <stdio.h>
#include "menu.h"

static uint64_t now;
static menu_sound_t tap(menu_t *m, unsigned key) {
    menu_update(m, 0, now += 20);
    return menu_update(m, key, now += 20);
}

int main(void) {
    menu_t m;
    menu_init(&m);
    assert(m.page == PAGE_TITLE && m.music_volume == 8);
    assert(tap(&m, INPUT_ACCEPT) == MENU_ACCEPT && m.page == PAGE_MAIN);
    menu_update(&m, INPUT_ACCEPT, now += 20);
    assert(m.page == PAGE_MAIN); /* Holding START must not activate Campaign. */
    tap(&m, INPUT_UP);
    assert(m.main_row == 3);
    tap(&m, INPUT_DOWN);
    assert(m.main_row == 0);
    tap(&m, INPUT_ACCEPT);
    assert(m.page == PAGE_CAMPAIGN);
    tap(&m, INPUT_BACK);
    assert(m.page == PAGE_MAIN);
    tap(&m, INPUT_DOWN);
    tap(&m, INPUT_ACCEPT);
    assert(m.page == PAGE_SETTINGS && m.main_row == 1);
    tap(&m, INPUT_ACCEPT);
    assert(!m.music_enabled);
    tap(&m, INPUT_DOWN);
    for (int i = 0; i < 20; ++i) tap(&m, INPUT_LEFT);
    assert(m.music_volume == 0);
    for (int i = 0; i < 20; ++i) tap(&m, INPUT_RIGHT);
    assert(m.music_volume == 10);
    tap(&m, INPUT_DOWN);
    tap(&m, INPUT_ACCEPT);
    assert(!m.effects_enabled);
    tap(&m, INPUT_DOWN);
    tap(&m, INPUT_ACCEPT);
    assert(m.effects_enabled && m.music_enabled && m.music_volume == 8);
    tap(&m, INPUT_BACK);
    assert(m.page == PAGE_MAIN && m.main_row == 1);
    tap(&m, INPUT_DOWN);
    uint64_t start = now;
    assert(m.main_row == 2);
    menu_update(&m, INPUT_DOWN, start + 399);
    assert(m.main_row == 2);
    menu_update(&m, INPUT_DOWN, start + 400);
    assert(m.main_row == 3);
    menu_update(&m, INPUT_DOWN, start + 539);
    assert(m.main_row == 3);
    menu_update(&m, INPUT_DOWN, start + 540);
    assert(m.main_row == 0);
    now = start + 600;
    tap(&m, INPUT_UP | INPUT_DOWN);
    assert(m.main_row == 0);
    tap(&m, INPUT_BACK);
    assert(m.page == PAGE_TITLE);
    tap(&m, INPUT_ACCEPT);
    tap(&m, INPUT_DOWN);
    tap(&m, INPUT_DOWN);
    tap(&m, INPUT_ACCEPT);
    assert(m.page == PAGE_CONTROLS);
    tap(&m, INPUT_ACCEPT);
    tap(&m, INPUT_DOWN);
    tap(&m, INPUT_ACCEPT);
    assert(m.page == PAGE_CREDITS);
    puts("Menu navigation, repeat, volume bounds, toggles and reset: PASS");
}
