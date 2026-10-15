#include "menu.h"
#include <string.h>

static void defaults(menu_t *m) {
    m->music_enabled = 1;
    m->music_volume = 8;
    m->effects_enabled = 1;
    m->debug_info = 0;
}

static void controls_defaults(menu_t *m) {
    m->controls.dual_stick = 0;
    m->controls.invert_y = 0;
    m->controls.look_sens = 5;
}

const int video_res_percent[VIDEO_RES_COUNT] = { 25, 33, 50, 66, 80, 100 };

static void video_defaults(menu_t *m) {
    m->video.widescreen = 0;
    m->video.res_index = VIDEO_RES_DEFAULT;
}

void menu_init(menu_t *m) {
    memset(m, 0, sizeof(*m));
    defaults(m);
    controls_defaults(m);
    video_defaults(m);
    m->difficulty = 1;
}

static int clamp(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

void menu_sanitize(menu_t *m) {
    m->music_enabled = m->music_enabled != 0;
    m->effects_enabled = m->effects_enabled != 0;
    m->debug_info = clamp(m->debug_info, 0, 2);
    m->music_volume = clamp(m->music_volume, 0, 10);
    m->controls.dual_stick = m->controls.dual_stick != 0;
    m->controls.invert_y = m->controls.invert_y != 0;
    m->controls.look_sens = clamp(m->controls.look_sens, 1, 10);
    m->video.widescreen = m->video.widescreen != 0;
    m->video.res_index = clamp(m->video.res_index, 0, VIDEO_RES_COUNT - 1);
}

static menu_sound_t update(menu_t *m, unsigned input, uint64_t now);

/* Wraps update(): any change to a persistent setting raises m->dirty so main() can save it. */
menu_sound_t menu_update(menu_t *m, unsigned input, uint64_t now) {
    struct { int a, b, c, d; controls_t controls; video_t video; } before = {
        m->music_enabled, m->music_volume, m->effects_enabled, m->debug_info, m->controls, m->video
    };
    menu_sound_t sound = update(m, input, now);
    if (before.a != m->music_enabled || before.b != m->music_volume || before.c != m->effects_enabled || before.d != m->debug_info ||
        memcmp(&before.controls, &m->controls, sizeof(controls_t)) || memcmp(&before.video, &m->video, sizeof(video_t)))
        m->dirty = 1;
    return sound;
}

static menu_sound_t update(menu_t *m, unsigned input, uint64_t now) {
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
        if (m->page == PAGE_PAUSE) { m->launch_level=2; return MENU_ACCEPT; }
        if (m->page == PAGE_MAIN && m->campaign_active) { m->page=PAGE_PAUSE; return MENU_BACK; }
        m->page = m->page == PAGE_MAIN ? PAGE_TITLE : m->page == PAGE_GUIDE ? PAGE_CONTROLS : PAGE_MAIN;
        return MENU_BACK;
    }
    if (m->page == PAGE_TITLE) {
        if (!(pressed & INPUT_ACCEPT)) return MENU_SILENT;
        m->page = PAGE_MAIN;
        return MENU_ACCEPT;
    }
    if (m->page == PAGE_PAUSE) {
        if (movement & (INPUT_UP|INPUT_DOWN)) {
            m->pause_row=(m->pause_row+((movement&INPUT_DOWN)?1:4))%5;
            return MENU_MOVE;
        }
        if (m->pause_row==3 && ((pressed&INPUT_ACCEPT) || (movement&(INPUT_LEFT|INPUT_RIGHT)))) {
            /* OFF -> SIMPLE -> VERBOSE; LEFT steps back */
            m->debug_info=(m->debug_info+((movement&INPUT_LEFT)?2:1))%3;
            return MENU_ACCEPT;
        }
        if (!(pressed&INPUT_ACCEPT)) return MENU_SILENT;
        if (m->pause_row==2) m->page=PAGE_MAIN;
        else m->launch_level=m->pause_row==0?2:m->pause_row==1?3:4;
        return MENU_ACCEPT;
    }
    if (m->page == PAGE_CAMPAIGN) {
        int rows=m->campaign_active?5:2;
        if(m->campaign_row>=rows) m->campaign_row=0;
        if(movement&(INPUT_UP|INPUT_DOWN)) {
            m->campaign_row=(m->campaign_row+((movement&INPUT_DOWN)?1:rows-1))%rows;
            return MENU_MOVE;
        }
        int difficulty_row=m->campaign_active?3:1;
        if(m->campaign_row==difficulty_row) {
            if(movement&(INPUT_LEFT|INPUT_RIGHT)) {
                m->difficulty=clamp(m->difficulty+((movement&INPUT_RIGHT)?1:-1),0,3);
                return MENU_MOVE;
            }
            return MENU_SILENT;
        }
        if(pressed&INPUT_ACCEPT) {
            m->launch_level=m->campaign_active?(m->campaign_row==0?2:m->campaign_row==1?3:m->campaign_row==2?1:4):1;
            m->page=PAGE_MAIN;
            return MENU_ACCEPT;
        }
        return MENU_SILENT;
    }
    if (m->page != PAGE_MAIN && m->page != PAGE_SETTINGS && m->page != PAGE_CONTROLS && m->page != PAGE_VIDEO) {   /* campaign, credits, guide: A leaves */
        if (!(pressed & INPUT_ACCEPT)) return MENU_SILENT;
        if (m->page == PAGE_CAMPAIGN) m->launch_level = 1;
        m->page = m->page == PAGE_GUIDE ? PAGE_CONTROLS : PAGE_MAIN;
        return MENU_BACK;
    }
    int *row = m->page == PAGE_MAIN ? &m->main_row : m->page == PAGE_SETTINGS ? &m->settings_row :
               m->page == PAGE_VIDEO ? &m->video_row : &m->controls_row;
    if (movement & (INPUT_UP|INPUT_DOWN)) {
        int rows = m->page == PAGE_CONTROLS ? CONTROLS_ROWS : m->page == PAGE_VIDEO ? VIDEO_ROWS :
                   m->page == PAGE_MAIN ? MAIN_ROWS : 5;
        *row = (*row + ((movement & INPUT_DOWN) ? 1 : rows - 1)) % rows;
        return MENU_MOVE;
    }
    if (m->page == PAGE_MAIN) {
        static const menu_page_t pages[] = {
            PAGE_CAMPAIGN, PAGE_SETTINGS, PAGE_VIDEO, PAGE_CONTROLS, PAGE_CREDITS
        };
        if (!(pressed & INPUT_ACCEPT)) return MENU_SILENT;
        m->page = pages[*row];
        return MENU_ACCEPT;
    }
    int accept = (pressed & INPUT_ACCEPT) != 0;
    int horizontal = (movement & (INPUT_LEFT|INPUT_RIGHT)) != 0;
    if (!accept && !horizontal) return MENU_SILENT;
    if (m->page == PAGE_VIDEO) {
        switch (*row) {
            case 0: m->video.widescreen ^= 1; break;
            case 1: {
                if (!horizontal) return MENU_SILENT;
                int index = m->video.res_index + ((movement & INPUT_RIGHT) ? 1 : -1);
                if (index < 0 || index >= VIDEO_RES_COUNT) return MENU_SILENT;
                m->video.res_index = index;
                break;
            }
            case 2:
                if (!accept) return MENU_SILENT;
                video_defaults(m);
                break;
        }
        return MENU_ACCEPT;
    }
    if (m->page == PAGE_CONTROLS) {
        switch (*row) {
            case 0: m->controls.dual_stick ^= 1; break;
            case 1: m->controls.invert_y ^= 1; break;
            case 2: {
                if (!horizontal) return MENU_SILENT;
                int sens = m->controls.look_sens + ((movement & INPUT_RIGHT) ? 1 : -1);
                if (sens < 1 || sens > 10) return MENU_SILENT;
                m->controls.look_sens = sens;
                break;
            }
            case 3:
                if (!accept) return MENU_SILENT;
                m->page = PAGE_GUIDE;
                break;
            case 4:
                if (!accept) return MENU_SILENT;
                controls_defaults(m);
                break;
        }
        return MENU_ACCEPT;
    }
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
        case 3:   /* OFF -> SIMPLE -> VERBOSE; LEFT steps back */
            m->debug_info = (m->debug_info + ((movement & INPUT_LEFT) ? 2 : 1)) % 3;
            break;
        case 4:
            if (!accept) return MENU_SILENT;
            defaults(m);
            break;
    }
    return MENU_ACCEPT;
}
