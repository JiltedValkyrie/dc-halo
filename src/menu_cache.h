#ifndef DCE_MENU_CACHE_H
#define DCE_MENU_CACHE_H
#include <stdint.h>
#include "menu.h"
#include "menu_draw.h"

/* The title menu's CPU frame is redrawn only when what it shows changed. The loop used to clear and redraw the 640 x 480 ARGB4444 frame every iteration; with the list +
 * card pages that is about 280,000 translucent pixels and a few hundred glyphs, 40 ms or more on the SH4, so the menu ran at 15 frames a second. The cache keeps a copy
 * of everything a page is a function of (menu_t, the info that is not the clock, the page's own time key, menu_draw_time_key) and says whether this iteration's differs.
 * Pure: host tested (tests/menu_cache_test.c). */
typedef struct {
    int valid;
    menu_t menu;
    int controller, resident, level_paused, saved_ok, music_ready, music_muted;
    unsigned time_key;
    char version[48], save_message[96], campaign_error[96];
} menu_cache_t;

/* 1 when the frame must be redrawn (nothing was drawn yet, or menu / info / time key differ from the last call that returned 1), else 0. The cache then holds the new state. */
int menu_cache_changed(menu_cache_t *cache, const menu_t *menu, const menu_draw_info_t *info);
/* Forget what was drawn: the next call says changed (the frame buffer was made again, the scene came back, the display mode changed). */
void menu_cache_invalidate(menu_cache_t *cache);

#endif
