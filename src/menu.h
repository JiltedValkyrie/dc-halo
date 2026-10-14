#ifndef DCE_MENU_H
#define DCE_MENU_H
#include <stdint.h>

typedef enum { PAGE_TITLE, PAGE_MAIN, PAGE_CAMPAIGN, PAGE_SETTINGS,
               PAGE_CONTROLS, PAGE_CREDITS } menu_page_t;
enum { INPUT_UP=1, INPUT_DOWN=2, INPUT_LEFT=4, INPUT_RIGHT=8,
       INPUT_ACCEPT=16, INPUT_BACK=32 };
typedef enum { MENU_SILENT=-1, MENU_MOVE, MENU_ACCEPT, MENU_BACK } menu_sound_t;
typedef struct {
    menu_page_t page;
    int main_row, settings_row;
    int music_enabled, music_volume, effects_enabled;
    int launch_level;          /* set when CAMPAIGN is accepted; main() runs the level viewer and clears it */
    unsigned previous, direction;
    uint64_t repeat_at;
} menu_t;

void menu_init(menu_t *menu);
menu_sound_t menu_update(menu_t *menu, unsigned input, uint64_t now);
#endif
