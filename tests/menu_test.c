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
    assert(m.main_row == 4);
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
    assert(m.debug_info == 1 && m.dirty);   /* settings DEBUG INFO row: OFF -> SIMPLE */
    tap(&m, INPUT_RIGHT);
    assert(m.debug_info == 2);
    tap(&m, INPUT_RIGHT);
    assert(m.debug_info == 0);
    tap(&m, INPUT_LEFT);
    assert(m.debug_info == 2);
    tap(&m, INPUT_DOWN);
    tap(&m, INPUT_ACCEPT);
    assert(m.effects_enabled && m.music_enabled && m.music_volume == 8 && m.debug_info == 0);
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
    assert(m.main_row == 4);
    menu_update(&m, INPUT_DOWN, start + 680);
    assert(m.main_row == 0);
    now = start + 750;
    tap(&m, INPUT_UP | INPUT_DOWN);
    assert(m.main_row == 0);
    tap(&m, INPUT_BACK);
    assert(m.page == PAGE_TITLE);
    tap(&m, INPUT_ACCEPT);
    tap(&m, INPUT_DOWN);
    tap(&m, INPUT_DOWN);
    tap(&m, INPUT_DOWN);
    tap(&m, INPUT_ACCEPT);
    assert(m.page == PAGE_CONTROLS);
    assert(!m.controls.dual_stick && !m.controls.invert_y && m.controls.look_sens == 5);
    tap(&m, INPUT_ACCEPT);
    assert(m.controls.dual_stick);
    tap(&m, INPUT_DOWN);
    tap(&m, INPUT_ACCEPT);
    assert(m.controls.invert_y);
    tap(&m, INPUT_DOWN);
    for (int i = 0; i < 20; ++i) tap(&m, INPUT_RIGHT);
    assert(m.controls.look_sens == 10);
    for (int i = 0; i < 20; ++i) tap(&m, INPUT_LEFT);
    assert(m.controls.look_sens == 1);
    tap(&m, INPUT_DOWN);
    tap(&m, INPUT_ACCEPT);
    assert(m.page == PAGE_GUIDE);
    tap(&m, INPUT_BACK);
    assert(m.page == PAGE_CONTROLS && m.controls_row == 3);
    tap(&m, INPUT_DOWN);
    tap(&m, INPUT_ACCEPT);
    assert(!m.controls.dual_stick && !m.controls.invert_y && m.controls.look_sens == 5);
    tap(&m, INPUT_BACK);
    assert(m.page == PAGE_MAIN && m.main_row == 3);
    tap(&m, INPUT_UP);
    tap(&m, INPUT_ACCEPT);
    assert(m.page == PAGE_VIDEO);
    assert(!m.video.widescreen && m.video.res_index == 3 && video_res_percent[m.video.res_index] == 66);
    m.dirty = 0;
    tap(&m, INPUT_ACCEPT);
    assert(m.video.widescreen && m.dirty);
    tap(&m, INPUT_DOWN);
    for (int i = 0; i < 20; ++i) tap(&m, INPUT_RIGHT);
    assert(m.video.res_index == 5 && video_res_percent[5] == 100);
    for (int i = 0; i < 20; ++i) tap(&m, INPUT_LEFT);
    assert(m.video.res_index == 0 && video_res_percent[0] == 25);
    tap(&m, INPUT_DOWN);
    tap(&m, INPUT_ACCEPT);
    assert(!m.video.widescreen && m.video.res_index == 3);
    m.video.res_index = 99;
    menu_sanitize(&m);
    assert(m.video.res_index == VIDEO_RES_COUNT - 1);
    tap(&m, INPUT_BACK);
    assert(m.page == PAGE_MAIN && m.main_row == 2);
    tap(&m, INPUT_DOWN);
    tap(&m, INPUT_DOWN);
    tap(&m, INPUT_ACCEPT);
    assert(m.page == PAGE_CREDITS);
    menu_init(&m);
    assert(m.difficulty == 1 && !m.campaign_active);
    tap(&m, INPUT_ACCEPT);
    tap(&m, INPUT_ACCEPT);
    assert(m.page == PAGE_CAMPAIGN && !m.launch_level);
    tap(&m, INPUT_DOWN);
    for (int i = 0; i < 8; i++) tap(&m, INPUT_RIGHT);
    assert(m.difficulty == 3 && !m.dirty);
    tap(&m, INPUT_ACCEPT);
    assert(!m.launch_level && m.page == PAGE_CAMPAIGN); /* Difficulty row never launches. */
    for (int i = 0; i < 8; i++) tap(&m, INPUT_LEFT);
    assert(m.difficulty == 0);
    tap(&m, INPUT_UP);
    tap(&m, INPUT_ACCEPT);
    assert(m.launch_level == 1 && m.page == PAGE_MAIN);
    m.launch_level = 0;
    m.campaign_active = 1;
    tap(&m, INPUT_ACCEPT);
    tap(&m, INPUT_ACCEPT);
    assert(m.launch_level == 2); /* Resume preserves active state. */
    m.launch_level = 0;
    tap(&m, INPUT_ACCEPT);
    tap(&m, INPUT_DOWN);
    tap(&m, INPUT_ACCEPT);
    assert(m.launch_level == 3); /* Explicit checkpoint restart. */
    m.launch_level = 0;
    tap(&m, INPUT_ACCEPT);
    tap(&m, INPUT_DOWN);
    tap(&m, INPUT_ACCEPT);
    assert(m.launch_level == 1); /* Explicit new campaign. */
    m.launch_level = 0;
    tap(&m, INPUT_ACCEPT);
    tap(&m, INPUT_DOWN);
    tap(&m, INPUT_DOWN);
    tap(&m, INPUT_ACCEPT);
    assert(m.launch_level == 4); /* Explicit abandon. */
    m.launch_level = 0;
    m.campaign_active = 0;
    tap(&m, INPUT_ACCEPT);
    menu_update(&m, 0, now += 20);
    assert(m.campaign_row == 0); /* A stale paused row cannot launch wrong command. */
    tap(&m, INPUT_BACK);
    assert(m.page == PAGE_MAIN && !m.launch_level);
    menu_init(&m);
    m.campaign_active=1;m.page=PAGE_PAUSE;
    assert(!m.debug_info);
    tap(&m,INPUT_UP);assert(m.pause_row==4);
    tap(&m,INPUT_UP);assert(m.pause_row==3);
    tap(&m,INPUT_ACCEPT);assert(m.debug_info && !m.launch_level && m.dirty);   /* persisted: saved once back on the main menu */
    menu_update(&m,INPUT_ACCEPT,now+=20);assert(m.debug_info); /* Held A cannot toggle twice. */
    tap(&m,INPUT_LEFT);assert(!m.debug_info && !m.launch_level);
    tap(&m,INPUT_RIGHT);assert(m.debug_info);
    tap(&m,INPUT_UP);tap(&m,INPUT_ACCEPT);assert(m.page==PAGE_MAIN);
    tap(&m,INPUT_BACK);assert(m.page==PAGE_PAUSE && m.debug_info);
    tap(&m,INPUT_BACK);assert(m.launch_level==2);
    m.launch_level=0;m.pause_row=1;
    tap(&m,INPUT_ACCEPT);assert(m.launch_level==3);
    m.launch_level=0;m.pause_row=4;
    tap(&m,INPUT_ACCEPT);assert(m.launch_level==4);
    m.launch_level=0;m.pause_row=0;
    tap(&m,INPUT_ACCEPT);assert(m.launch_level==2);
    puts("Menu navigation, repeat, volume bounds, toggles and reset: PASS");
}
