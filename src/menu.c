#include "map.h"
#include "menu.h"
#include "campaign.h"
#include <string.h>

static void defaults(menu_t *m) {
    m->music_enabled = 1;
    m->music_volume = 8;
    m->effects_enabled = 1;
    m->debug_info = 0;
}

static void controls_defaults(menu_t *m) {
    m->controls.scheme = SCHEME_CLASSIC;
    m->controls.invert_y = 0;
    m->controls.look_sens = 5;
    for (int s = 0; s < CONTROLS_SCHEMES; s++) controls_scheme_defaults(&m->controls.maps[s], s);
}

const int video_res_percent[VIDEO_RES_COUNT] = { 25, 33, 50, 66, 80, 100 };

static void video_defaults(menu_t *m) {
    m->video.widescreen = 0;
    m->video.res_index = VIDEO_RES_DEFAULT;
    m->video.hud_margin = HUD_MARGIN_DEFAULT;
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
    m->controls.scheme = clamp(m->controls.scheme, 0, CONTROLS_SCHEMES - 1);
    for (int s = 0; s < CONTROLS_SCHEMES; s++) controls_map_sanitize(&m->controls.maps[s]);
    m->controls.invert_y = m->controls.invert_y != 0;
    m->controls.look_sens = clamp(m->controls.look_sens, 1, 10);
    m->video.widescreen = m->video.widescreen != 0;
    m->video.res_index = clamp(m->video.res_index, 0, VIDEO_RES_COUNT - 1);
    m->video.hud_margin = clamp(m->video.hud_margin, 0, HUD_MARGIN_MAX);
}

static menu_sound_t update(menu_t *m, unsigned input, uint64_t now);

/* Persistent options and session GOD MODE use the existing dirty/save boundary. */
menu_sound_t menu_update(menu_t *m, unsigned input, uint64_t now) {
    struct { int a, b, c, d, e; controls_t controls; video_t video; } before = {
        m->music_enabled, m->music_volume, m->effects_enabled, m->debug_info, m->god_mode, m->controls, m->video
    };
    menu_sound_t sound = update(m, input, now);
    if (before.a != m->music_enabled || before.b != m->music_volume || before.c != m->effects_enabled || before.d != m->debug_info || before.e != m->god_mode ||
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
        m->page = m->page == PAGE_MAIN ? PAGE_TITLE : (m->page == PAGE_GUIDE || m->page == PAGE_REMAP) ? PAGE_CONTROLS : PAGE_MAIN;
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
        /* idle: START, LEVEL, DIFFICULTY, START POINT; a game in progress: RESUME, RESTART CHECKPOINT, NEW CAMPAIGN, LEVEL,
         * DIFFICULTY, START POINT, ABANDON. LEVEL picks the map a new campaign loads (map.h, every level unlocked: docs/MAPS.md). */
        int rows=m->campaign_active?7:4;
        int level_row=m->campaign_active?3:1,difficulty_row=m->campaign_active?4:2,section_row=m->campaign_active?5:3;
        if(m->campaign_row>=rows) m->campaign_row=0;
        if(m->level<0 || m->level>=MAP_COUNT) m->level=0;
        int sections=(int)map_start_count((unsigned)m->level);
        if(m->start_section<0 || m->start_section>=sections) m->start_section=0;
        if(movement&(INPUT_UP|INPUT_DOWN)) {
            m->campaign_row=(m->campaign_row+((movement&INPUT_DOWN)?1:rows-1))%rows;
            return MENU_MOVE;
        }
        if(m->campaign_row==level_row) {
            if(movement&(INPUT_LEFT|INPUT_RIGHT)) {
                m->level=(m->level+((movement&INPUT_RIGHT)?1:MAP_COUNT-1))%MAP_COUNT;
                m->start_section=0;   /* the start points are the new map's */
                return MENU_MOVE;
            }
            return MENU_SILENT;
        }
        if(m->campaign_row==difficulty_row) {
            if(movement&(INPUT_LEFT|INPUT_RIGHT)) {
                m->difficulty=clamp(m->difficulty+((movement&INPUT_RIGHT)?1:-1),0,3);
                return MENU_MOVE;
            }
            return MENU_SILENT;
        }
        if(m->campaign_row==section_row) {   /* level select: wraps */
            if(movement&(INPUT_LEFT|INPUT_RIGHT)) {
                m->start_section=(m->start_section+((movement&INPUT_RIGHT)?1:sections-1))%sections;
                return MENU_MOVE;
            }
            return MENU_SILENT;
        }
        if(pressed&INPUT_ACCEPT) {
            /* only the action rows get here (LEVEL / DIFFICULTY / START POINT returned above): resume 2, checkpoint 3, new 1, abandon 4 */
            m->launch_level=m->campaign_active?(m->campaign_row==0?2:m->campaign_row==1?3:m->campaign_row==2?1:4):1;
            m->page=PAGE_MAIN;
            return MENU_ACCEPT;
        }
        return MENU_SILENT;
    }
    if (m->page == PAGE_REMAP) {
        if (m->remap_row < 0 || m->remap_row >= REMAP_ROWS) m->remap_row = 0;
        if (movement & (INPUT_UP|INPUT_DOWN)) {
            m->remap_row = (m->remap_row + ((movement & INPUT_DOWN) ? 1 : REMAP_ROWS - 1)) % REMAP_ROWS;
            return MENU_MOVE;
        }
        if (movement & (INPUT_LEFT|INPUT_RIGHT)) { m->remap_slot ^= 1; return MENU_MOVE; }
        if (!(pressed & INPUT_ACCEPT)) return MENU_SILENT;
        if (m->remap_row == ACT_COUNT) {   /* restore this scheme only */
            controls_scheme_defaults(&m->controls.maps[m->controls.scheme], m->controls.scheme);
            return MENU_ACCEPT;
        }
        m->remap_capture = 1;
        return MENU_ACCEPT;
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
                   m->page == PAGE_MAIN ? MAIN_ROWS : m->page == PAGE_SETTINGS ? SETTINGS_ROWS : 5;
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
            case 2: {
                if (!horizontal && !accept) return MENU_SILENT;
                int margin = m->video.hud_margin + ((movement & INPUT_LEFT) ? -1 : 1);
                if (margin < 0 || margin > HUD_MARGIN_MAX) { if (!accept) return MENU_SILENT; margin = margin < 0 ? HUD_MARGIN_MAX : 0; }
                m->video.hud_margin = margin;
                break;
            }
            case 3:
                if (!accept) return MENU_SILENT;
                video_defaults(m);
                break;
        }
        return MENU_ACCEPT;
    }
    if (m->page == PAGE_CONTROLS) {
        switch (*row) {
            case 0: {   /* scheme: LEFT/RIGHT step, A cycles */
                int step = (movement & INPUT_LEFT) ? CONTROLS_SCHEMES - 1 : 1;
                m->controls.scheme = (m->controls.scheme + step) % CONTROLS_SCHEMES;
                break;
            }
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
                m->page = PAGE_REMAP;
                m->remap_row = 0;
                break;
            case 4:
                if (!accept) return MENU_SILENT;
                m->page = PAGE_GUIDE;
                break;
            case 5:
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
            m->god_mode ^= 1;
            break;
        case 5:
            if (!accept) return MENU_SILENT;
            defaults(m);
            break;
    }
    return MENU_ACCEPT;
}

void menu_remap_apply(menu_t *m, unsigned input) {
    m->remap_capture = 0;
    m->previous = ~0u;   /* the press that gave the input is not a menu press */
    m->direction = 0;
    if (!input || m->remap_row < 0 || m->remap_row >= ACT_COUNT) return;
    controls_bind(&m->controls.maps[m->controls.scheme], m->remap_row, m->remap_slot & 1, input == CONTROLS_CAPTURE_CLEAR ? 0 : input);
    m->dirty = 1;
}
