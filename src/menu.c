#include "menu.h"
#include <string.h>

static void defaults(menu_t *m) {
    m->music_enabled = 1;
    m->music_volume = 8;
    m->effects_enabled = 1;
}

void menu_init(menu_t *m) {
    memset(m, 0, sizeof(*m));
    defaults(m);
}

menu_sound_t menu_update(menu_t *m, unsigned input, uint64_t now) {
    unsigned pressed = input & ~m->previous;
    unsigned direction = input & (INPUT_UP|INPUT_DOWN|INPUT_LEFT|INPUT_RIGHT);
    m->previous = input;
    /* Opposing directions cancel. Repeat follows time, not frame rate. */
    if ((direction & (INPUT_UP|INPUT_DOWN)) == (INPUT_UP|INPUT_DOWN))
        direction &= ~(INPUT_UP|INPUT_DOWN);
    if ((direction & (INPUT_LEFT|INPUT_RIGHT)) == (INPUT_LEFT|INPUT_RIGHT))
        direction &= ~(INPUT_LEFT|INPUT_RIGHT);
    unsigned movement = 0;
    if (direction != m->direction) {
        movement = direction;
        m->repeat_at = now + 400;
    } else if (direction && now >= m->repeat_at) {
        movement = direction;
        m->repeat_at = now + 140;
    }
    m->direction = direction;
    if (pressed & INPUT_BACK) {
        if (m->page == PAGE_TITLE) return MENU_SILENT;
        m->page = m->page == PAGE_MAIN ? PAGE_TITLE : PAGE_MAIN;
        return MENU_BACK;
    }
    if (m->page == PAGE_TITLE) {
        if (!(pressed & INPUT_ACCEPT)) return MENU_SILENT;
        m->page = PAGE_MAIN;
        return MENU_ACCEPT;
    }
    if (m->page != PAGE_MAIN && m->page != PAGE_SETTINGS) {
        if (!(pressed & INPUT_ACCEPT)) return MENU_SILENT;
        if (m->page == PAGE_CAMPAIGN) m->launch_level = 1;
        m->page = PAGE_MAIN;
        return MENU_BACK;
    }
    int *row = m->page == PAGE_MAIN ? &m->main_row : &m->settings_row;
    if (movement & (INPUT_UP|INPUT_DOWN)) {
        *row = (*row + ((movement & INPUT_DOWN) ? 1 : 3)) % 4;
        return MENU_MOVE;
    }
    if (m->page == PAGE_MAIN) {
        static const menu_page_t pages[] = {
            PAGE_CAMPAIGN, PAGE_SETTINGS, PAGE_CONTROLS, PAGE_CREDITS
        };
        if (!(pressed & INPUT_ACCEPT)) return MENU_SILENT;
        m->page = pages[*row];
        return MENU_ACCEPT;
    }
    int accept = (pressed & INPUT_ACCEPT) != 0;
    int horizontal = (movement & (INPUT_LEFT|INPUT_RIGHT)) != 0;
    if (!accept && !horizontal) return MENU_SILENT;
    switch (*row) {
        case 0:
            m->music_enabled ^= 1;
            break;
        case 1: {
            if (!horizontal) return MENU_SILENT;
            int volume = m->music_volume + ((movement & INPUT_RIGHT) ? 1 : -1);
            if (volume < 0 || volume > 10) return MENU_SILENT;
            m->music_volume = volume;
            break;
        }
        case 2:
            m->effects_enabled ^= 1;
            break;
        case 3:
            if (!accept) return MENU_SILENT;
            defaults(m);
            break;
    }
    return MENU_ACCEPT;
}
