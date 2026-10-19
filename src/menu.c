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

const int video_res_width[VIDEO_RES_COUNT] = { 320, 640 };
/* Dreamcast performance options; the last (draw, particles) or 12 wu (detail) step is the behaviour before the options existed. */
const float video_draw_scale[VIDEO_DRAW_COUNT] = { 0.6f, 0.8f, 1.0f };
const int video_particle_cap[VIDEO_PARTICLE_COUNT] = { 32, 64, 128 };
const float video_detail_distance[VIDEO_DETAIL_DISTANCE_COUNT] = { 0.0f, 3.0f, 6.0f, 9.0f, 12.0f, 16.0f, 24.0f };

/* Performance: the cheapest of everything. Balanced: 640x480, 80% draw distance, 64 particles, medium object detail, detail maps
 * to 9 wu, flashlight on objects. Fidelity: the most of everything (detail maps to 24 wu). */
const video_preset_t video_presets[VIDEO_PRESETS] = {
    { 0, 0, 0, 0, 0, 0 },
    { VIDEO_RES_DEFAULT, VIDEO_DRAW_DEFAULT, VIDEO_DETAIL_DEFAULT, VIDEO_PARTICLE_DEFAULT, 1, VIDEO_DETAIL_DISTANCE_DEFAULT },
    { 1, 2, 2, 2, 1, 6 },
};

int video_preset_of(const video_t *v) {
    for (int i = 0; i < VIDEO_PRESETS; i++) {
        const video_preset_t *p = &video_presets[i];
        if (v->res_index == p->res_index && v->draw_distance == p->draw_distance && v->object_detail == p->object_detail &&
            v->particles == p->particles && v->flash_objects == p->flash_objects && v->detail_distance == p->detail_distance)
            return i;
    }
    return VIDEO_PRESET_CUSTOM;
}

void video_apply_preset(video_t *v, int preset) {
    if (preset < 0 || preset >= VIDEO_PRESETS) return;
    const video_preset_t *p = &video_presets[preset];
    v->res_index = p->res_index;
    v->draw_distance = p->draw_distance;
    v->object_detail = p->object_detail;
    v->particles = p->particles;
    v->flash_objects = p->flash_objects;
    v->detail_distance = p->detail_distance;
}

static void video_defaults(menu_t *m) {
    m->video.widescreen = 0;
    m->video.hud_margin = HUD_MARGIN_DEFAULT;
    video_apply_preset(&m->video, VIDEO_PRESET_DEFAULT);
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
    m->video.draw_distance = clamp(m->video.draw_distance, 0, VIDEO_DRAW_COUNT - 1);
    m->video.object_detail = clamp(m->video.object_detail, 0, VIDEO_DETAIL_LEVELS - 1);
    m->video.particles = clamp(m->video.particles, 0, VIDEO_PARTICLE_COUNT - 1);
    m->video.flash_objects = m->video.flash_objects != 0;
    m->video.detail_distance = clamp(m->video.detail_distance, 0, VIDEO_DETAIL_DISTANCE_COUNT - 1);
}

/* A stepped option row: LEFT/RIGHT step and stop at the ends (silent), A cycles and wraps. 0: nothing changed. */
static int step_option(int *value, int count, unsigned movement, int accept) {
    int v = *value + ((movement & INPUT_LEFT) ? -1 : 1);
    if (v < 0 || v >= count) {
        if (!accept || (movement & (INPUT_LEFT|INPUT_RIGHT))) return 0;
        v = 0;
    }
    *value = v;
    return 1;
}

static menu_sound_t update(menu_t *m, unsigned input, uint64_t now);

const char *menu_help_line(const char *p, char line[MENU_HELP_COLUMNS + 1]) {
    int n = 0, space = -1;
    while (p[n] && p[n] != '\n' && n < MENU_HELP_COLUMNS) {
        if (p[n] == ' ') space = n;
        n++;
    }
    if (n == MENU_HELP_COLUMNS && p[n] && p[n] != '\n' && space > 0) n = space;
    memcpy(line, p, (size_t)n); line[n] = 0;
    p += n;
    if (*p == '\n') p++;
    else while (*p == ' ') p++;
    return p;
}

int menu_help_lines(const char *p) {
    int count = 0;
    char line[MENU_HELP_COLUMNS + 1];
    while (*p) { p = menu_help_line(p, line); count++; }
    return count;
}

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
    if (m->page == PAGE_HELP) {   /* a modal screen: A or B closes it (the player_help widget's single button) */
        int last = menu_help_lines(m->help) - MENU_HELP_VISIBLE;
        if (last < 0) last = 0;
        m->help_scroll = clamp(m->help_scroll, 0, last);
        if (movement & (INPUT_UP|INPUT_DOWN)) {
            int next = clamp(m->help_scroll + ((movement & INPUT_DOWN) ? 1 : -1), 0, last);
            if (next != m->help_scroll) { m->help_scroll = next; return MENU_MOVE; }
        }
        if (!(pressed & (INPUT_ACCEPT|INPUT_BACK))) return MENU_SILENT;
        m->launch_level = 2;
        return MENU_ACCEPT;
    }
    if (pressed & INPUT_BACK) {
        if (m->page == PAGE_TITLE) return MENU_SILENT;
        if (m->page == PAGE_PAUSE) { m->launch_level=2; return MENU_ACCEPT; }
        if (m->page == PAGE_MAIN && m->campaign_active) { m->page=PAGE_PAUSE; return MENU_BACK; }
        m->page = m->page == PAGE_MAIN ? PAGE_TITLE : (m->page == PAGE_GUIDE || m->page == PAGE_REMAP) ? PAGE_CONTROLS :
                  m->page == PAGE_VIDEO_MORE ? PAGE_VIDEO : PAGE_MAIN;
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
        int base=!m->campaign_active && m->save_present;   /* CONTINUE heads the idle page when the VMU holds a save */
        int rows=m->campaign_active?7:4+base;
        int level_row=m->campaign_active?3:1+base,difficulty_row=m->campaign_active?4:2+base,section_row=m->campaign_active?5:3+base;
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
            if(base && m->campaign_row==0) { m->launch_level=5;m->page=PAGE_MAIN;return MENU_ACCEPT; }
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
    if (m->page != PAGE_MAIN && m->page != PAGE_SETTINGS && m->page != PAGE_CONTROLS && m->page != PAGE_VIDEO &&
        m->page != PAGE_VIDEO_MORE) {   /* campaign, credits, guide: A leaves */
        if (!(pressed & INPUT_ACCEPT)) return MENU_SILENT;
        if (m->page == PAGE_CAMPAIGN) m->launch_level = 1;
        m->page = m->page == PAGE_GUIDE ? PAGE_CONTROLS : PAGE_MAIN;
        return MENU_BACK;
    }
    int *row = m->page == PAGE_MAIN ? &m->main_row : m->page == PAGE_SETTINGS ? &m->settings_row :
               m->page == PAGE_VIDEO ? &m->video_row : m->page == PAGE_VIDEO_MORE ? &m->video_more_row : &m->controls_row;
    if (movement & (INPUT_UP|INPUT_DOWN)) {
        int rows = m->page == PAGE_CONTROLS ? CONTROLS_ROWS : m->page == PAGE_VIDEO ? VIDEO_ROWS :
                   m->page == PAGE_VIDEO_MORE ? VIDEO_MORE_ROWS :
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
            case 0: {   /* preset: LEFT/RIGHT step and stop at the ends, A cycles and wraps; from CUSTOM either way gives Balanced */
                int current = video_preset_of(&m->video), next;
                if (current == VIDEO_PRESET_CUSTOM) next = VIDEO_PRESET_DEFAULT;
                else {
                    next = current + ((movement & INPUT_LEFT) ? -1 : 1);
                    if (next < 0 || next >= VIDEO_PRESETS) {
                        if (!accept || horizontal) return MENU_SILENT;
                        next = 0;
                    }
                }
                video_apply_preset(&m->video, next);
                break;
            }
            case 1: m->video.widescreen ^= 1; break;
            case 2: {
                if (!horizontal) return MENU_SILENT;
                int index = m->video.res_index + ((movement & INPUT_RIGHT) ? 1 : -1);
                if (index < 0 || index >= VIDEO_RES_COUNT) return MENU_SILENT;
                m->video.res_index = index;
                break;
            }
            case 3: {
                if (!horizontal && !accept) return MENU_SILENT;
                int margin = m->video.hud_margin + ((movement & INPUT_LEFT) ? -1 : 1);
                if (margin < 0 || margin > HUD_MARGIN_MAX) { if (!accept) return MENU_SILENT; margin = margin < 0 ? HUD_MARGIN_MAX : 0; }
                m->video.hud_margin = margin;
                break;
            }
            case 4:
                if (!step_option(&m->video.draw_distance, VIDEO_DRAW_COUNT, movement, accept)) return MENU_SILENT;
                break;
            case 5:
                if (!accept) return MENU_SILENT;
                m->page = PAGE_VIDEO_MORE;
                m->video_more_row = 0;
                break;
            case 6:   /* every video option, the VIDEO MORE page's included */
                if (!accept) return MENU_SILENT;
                video_defaults(m);
                break;
        }
        return MENU_ACCEPT;
    }
    if (m->page == PAGE_VIDEO_MORE) {
        switch (*row) {
            case 0:
                if (!step_option(&m->video.object_detail, VIDEO_DETAIL_LEVELS, movement, accept)) return MENU_SILENT;
                break;
            case 1:
                if (!step_option(&m->video.particles, VIDEO_PARTICLE_COUNT, movement, accept)) return MENU_SILENT;
                break;
            case 2: m->video.flash_objects ^= 1; break;
            case 3:
                if (!step_option(&m->video.detail_distance, VIDEO_DETAIL_DISTANCE_COUNT, movement, accept)) return MENU_SILENT;
                break;
            case 4:
                if (!accept) return MENU_SILENT;
                m->page = PAGE_VIDEO;
                return MENU_BACK;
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
