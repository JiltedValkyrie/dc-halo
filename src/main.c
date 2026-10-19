/* Dreamcast menu frontend; local-disc music is streamed by audio.c. */
#include <kos.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "map.h"
#include "menu.h"
#include "audio.h"
#include "scene.h"
#include "level.h"
#include "video.h"
#include "settings.h"
#include "font.h"
#include "hud.h"
#include "controls_dc.h"
#include "campaign.h"

KOS_INIT_FLAGS(INIT_DEFAULT);

#define W 640
#define H 480
static uint16_t *backdrop, *frame;

static int resident_menu;
static uint32_t menu_argb(uint16_t c) {
    return ((uint32_t)((c>>12)&15)*17<<24)|((uint32_t)((c>>8)&15)*17<<16)|
           ((uint32_t)((c>>4)&15)*17<<8)|(uint32_t)(c&15)*17;
}
static uint16_t rgb(unsigned r, unsigned g, unsigned b) {
    return 0xf000 | ((r >> 4) << 8) | ((g >> 4) << 4) | (b >> 4);
}

static void background(void) {
    unsigned seed = 42;
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x)
            backdrop[y * W + x] = rgb(3 + y / 80, 8 + y / 40, 18 + y / 18);
    for (int i = 0; i < 360; ++i) {
        seed = seed * 1664525u + 1013904223u;
        unsigned x = (seed >> 8) % W;
        seed = seed * 1664525u + 1013904223u;
        unsigned y = (seed >> 8) % H;
        backdrop[y * W + x] = rgb(90, 130, 155);
    }
    /* Tilted orbital ring, generated on title entry instead of shipping artwork. */
    for (int y = 0; y < H; ++y) {
        for (int x = 0; x < W; ++x) {
            float dx = x - 445.0f, dy = y - 235.0f;
            float u = dx * 0.91f + dy * 0.415f;
            float v = -dx * 0.415f + dy * 0.91f;
            float r = u*u / (112.0f*112.0f) + v*v / (268.0f*268.0f);
            if (r > 0.83f && r < 1.0f) {
                unsigned light = 65 + (unsigned)((1.0f-r) * 600);
                backdrop[y*W+x] = rgb(light / 2, light, light + 35);
            }
        }
    }
}

/* Title-only CPU images: release both before gameplay instead of pinning
 * 1.17 MiB in BSS across every campaign BSP. OpenCE main_setup_connection
 * disposes the UI map before main_new_map; main_load_ui_scenario performs the
 * reverse transition for title return. */
static int title_buffers_init(void) {
    backdrop = memalign(32, W * H * sizeof(*backdrop));
    frame = memalign(32, W * H * sizeof(*frame));
    if (!backdrop || !frame) {
        free(backdrop); free(frame);
        backdrop = frame = NULL;
        return -1;
    }
    background();
    return 0;
}

static void title_buffers_shutdown(void) {
    free(backdrop); free(frame);
    backdrop = frame = NULL;
}

/* Halo's own UI fonts from /cd/fonts.pak; the Dreamcast BIOS font only if the pack is missing. */
static void draw_text(font_id_t font, int x, int y, const char *s, uint16_t color) {
    if(resident_menu) {
        if(font==FONT_SMALL) hud_small_text(x,y,s,menu_argb(color));
        else hud_text(x,y,s,2.0f/3.0f,100,menu_argb(color));
        return;
    }
    if (font_ready()) font_draw(font, FONT_ARGB4444, frame, W, W, H, x, y, color, s);
    else bfont_draw_str_ex(frame + y * W + x, W, color, 0, 16, false, s);
}
static void text(int x, int y, const char *s, uint16_t color) { draw_text(FONT_LARGE, x, y, s, color); }
static void small(int x, int y, const char *s, uint16_t color) { draw_text(FONT_SMALL, x, y + 3, s, color); }
static void heading(int x, int y, const char *s, uint16_t color) { draw_text(FONT_INTERSTATE, x, y, s, color); }
static int text_width(font_id_t font, const char *s) { return font_ready() ? font_width(font, s) : (int)strlen(s) * 12; }

#define GLYPH_W 96   /* "HALO" in the Halo title font, stretched 4x wide, 2-3x tall */
static void title(int compact) {
    if(resident_menu || scene_logo_ready()) return;
    static uint16_t glyphs[GLYPH_W * 24];
    static int loaded;
    if (!loaded) {
        if (font_ready()) font_draw(FONT_INTERSTATE, FONT_ARGB4444, glyphs, GLYPH_W, GLYPH_W, 24, 2, 0, rgb(210, 235, 250), "HALO");
        else bfont_draw_str_ex(glyphs, GLYPH_W, rgb(210, 235, 250), 0, 16, false, "HALO");
        loaded = 1;
    }
    int height = compact ? 2 : 3;
    int top = compact ? 40 : 88;
    for (int y = 0; y < 24; ++y)
        for (int x = 0; x < GLYPH_W; ++x)
            if (glyphs[y * GLYPH_W + x])
                for (int sy = 0; sy < height; ++sy)
                    for (int sx = 0; sx < 4; ++sx)
                        frame[(top + y*height + sy)*W + 64 + x*4 + sx] = glyphs[y*GLYPH_W+x];
    heading(64, compact ? 94 : 168, "DREAMCAST EVOLVED", rgb(160, 205, 235));
}

static void bar(int x, int y, int width, int height, uint16_t color) {
    if(resident_menu) { level_menu_rect(x,y,width,height,menu_argb(color));return; }
    for (int row = y; row < y + height; ++row)
        for (int col = x; col < x + width; ++col)
            frame[row * W + col] = color;
}

static void item(int y, const char *label, int selected, uint64_t now);
/* Five generous rows, with help/footer space reserved independently. */
static int list_first, list_count, list_index, list_y;
static void list_begin(int selected, int count) {
    list_count = count; list_index = 0;
    list_first = selected > 2 ? selected - 2 : 0;
    if (list_first > count - 5) list_first = count > 5 ? count - 5 : 0;
}
/* Label left, value right-aligned: the font is proportional, so columns cannot be padded with spaces. */
static void item_value(int y, const char *label, const char *value, int selected, uint64_t now) {
    int compact = text_width(FONT_LARGE, label) + text_width(FONT_LARGE, value) > 400;
    item(y, compact ? "" : label, selected, now);
    if (list_y < 0) return;
    uint16_t color = selected ? rgb(235, 248, 255) : rgb(140, 175, 195);
    if (compact) {
        small(68, list_y + 4, label, color);
        small(484 - text_width(FONT_SMALL, value), list_y + 4, value, color);
    }
    else text(484 - text_width(FONT_LARGE, value), list_y + 4, value, color);
}
static void item(int y, const char *label, int selected, uint64_t now) {
    if (list_count) {
        int row = list_index++ - list_first;
        if (row < 0 || row >= 5) { list_y = -1; return; }
        y = 170 + row * 34;
    }
    list_y = y;
    if (selected) {
        unsigned glow = (now / 8) % 100;
        if (glow > 50) glow = 100 - glow;
        bar(52, y - 3, 440, list_count ? 33 : 27, rgb(15, 38 + glow / 4, 62 + glow / 3));
        bar(52, y - 3, 3, list_count ? 33 : 27, rgb(120, 205, 245));
    }
    text(68, y + 4, label, selected ? rgb(235, 248, 255) : rgb(140, 175, 195));
}

static int saved_ok;
static int level_paused;   /* the level was left with START: CAMPAIGN reads RESUME and continues from the same spot */   /* the last VMU save succeeded (or nothing to save yet and a card is present) */

static void draw_menu(const menu_t *m, int controller, uint64_t now) {
    uint16_t white = rgb(220, 235, 245), dim = rgb(130, 165, 190);
    list_count = 0;
    switch (m->page) {
        case PAGE_MAIN: list_begin(m->main_row, MAIN_ROWS); break;
        case PAGE_PAUSE: list_begin(m->pause_row, 5); break;
        case PAGE_SETTINGS: list_begin(m->settings_row, SETTINGS_ROWS); break;
        case PAGE_VIDEO: list_begin(m->video_row, VIDEO_ROWS); break;
        case PAGE_VIDEO_MORE: list_begin(m->video_more_row, VIDEO_MORE_ROWS); break;
        case PAGE_CONTROLS: list_begin(m->controls_row, CONTROLS_ROWS); break;
        case PAGE_CAMPAIGN: list_begin(m->campaign_row, m->campaign_active ? 7 : 4 + !!m->save_present); break;
        default: break;
    }
    if(resident_menu) { /* World remains behind the resident menu. */ }
    else if (scene_ready()) memset(frame,0,W * H * sizeof(*frame));
    else memcpy(frame,backdrop,W * H * sizeof(*frame));
    if (!resident_menu && m->page != PAGE_TITLE) {
        /* Dim the background under the menu, preserving the ring at right. */
        for (int y = 136; y < 400; ++y)
            for (int x = 44; x < 510; ++x)
                frame[y * W + x] = 0xa001;
    }
    title(m->page != PAGE_TITLE);
    const char *hint = "A / START: SELECT   B: BACK";
    if (m->page == PAGE_TITLE) {
        unsigned pulse = (now / 8) % 160;
        if (pulse > 80) pulse = 160 - pulse;
        text(64, 304, "PRESS START", rgb(150 + pulse, 170 + pulse, 175 + pulse));
        hint = "HALO: DREAMCAST EVOLVED";
    } else if (m->page == PAGE_HELP) {
        heading(64,140,"HELP",dim);
        int line = 0;
        for (const char *p = m->help; *p && line < m->help_scroll + MENU_HELP_VISIBLE; ) {
            char buffer[MENU_HELP_COLUMNS + 1];
            p = menu_help_line(p, buffer);
            if (line >= m->help_scroll) small(64, 174 + (line - m->help_scroll) * 20, buffer, white);
            line++;
        }
        hint = menu_help_lines(m->help) > MENU_HELP_VISIBLE ? "UP/DOWN: SCROLL   A / B: CONTINUE" : "A / B: CONTINUE";
    } else if (m->page == PAGE_PAUSE) {
        heading(64,140,"PAUSED",dim);
        if (m->objective[0]) {
            char line[MENU_HELP_COLUMNS + 1];
            const char *p = m->objective;
            for (int row = 0; *p && row < 3; row++) {
                p = menu_help_line(p,line);
                small(64,338 + row * 20,line,white);
            }
        }
        item(184,"RESUME GAME",m->pause_row==0,now);
        item(218,"RESTART CHECKPOINT",m->pause_row==1,now);
        item(252,"SETTINGS / MAIN MENU",m->pause_row==2,now);
        item_value(286,"DEBUG INFO",m->debug_info==2?"VERBOSE":m->debug_info?"SIMPLE":"OFF",m->pause_row==3,now);
        item(320,"QUIT TO TITLE",m->pause_row==4,now);
        hint="A / START: SELECT   B: RESUME";
    } else if (m->page == PAGE_MAIN) {
        heading(64, 140, "MAIN MENU", dim);
        static const char *labels[] = {"CAMPAIGN", "SETTINGS", "VIDEO", "CONTROLS", "CREDITS"};
        for (int i = 0; i < MAIN_ROWS; ++i) item(184 + i * 34, i == 0 && (level_paused || resident_menu) ? "RESUME" : labels[i], i == m->main_row, now);
        static const char *descriptions[] = {
            "Campaign: choose any level.", "Audio and on-screen debug info.",
            "Resolution, draw distance, detail.", "Dreamcast controller guide.", "The people behind Halo."
        };
        small(64, 356, descriptions[m->main_row], dim);
    } else if (m->page == PAGE_SETTINGS) {
        char volume[32];
        snprintf(volume, sizeof(volume), "< %d%% >", m->music_volume * 10);
        heading(64, 140, "SETTINGS", dim);
        item_value(186, "MUSIC", m->music_enabled ? "ON" : "OFF", m->settings_row == 0, now);
        item_value(220, "MUSIC VOLUME", volume, m->settings_row == 1, now);
        item_value(254, "MENU SOUNDS", m->effects_enabled ? "ON" : "OFF", m->settings_row == 2, now);
        item_value(288, "DEBUG INFO", m->debug_info == 2 ? "VERBOSE" : m->debug_info ? "SIMPLE" : "OFF", m->settings_row == 3, now);
        item_value(322, "GOD MODE", m->god_mode ? "ON" : "OFF", m->settings_row == 4, now);
        item(356, "RESTORE DEFAULTS", m->settings_row == 5, now);
        small(64, 380, saved_ok ? "Saved to VMU." : "No VMU: settings not saved.", dim);
        hint = "LEFT/RIGHT: ADJUST   B: BACK";
    } else if (m->page == PAGE_VIDEO) {
        char res[40];
        int width = video_res_width[m->video.res_index];
        snprintf(res, sizeof(res), "< %dx%d >", width, width * 3 / 4);
        /* the video mode of levels and cutscenes (level.c level_pvr_start); menus always run at 640x480 */
        char res_note[96];
        if (width >= 640) snprintf(res_note, sizeof(res_note), "Full 640x480. Sharp; applies when a level starts.");
        else snprintf(res_note, sizeof(res_note), "320x240, pixel doubled: faster, HUD softer. Applies at level start.");
        heading(64, 140, "VIDEO SETTINGS", dim);
        static const char *const margins[] = { "< NONE >", "< SMALL >", "< MEDIUM >", "< LARGE >" };
        char draw[24];
        snprintf(draw, sizeof(draw), "< %d%% >", (int)(video_draw_scale[m->video.draw_distance] * 100.0f + 0.5f));
        static const char *const presets[] = { "< PERFORMANCE >", "< BALANCED >", "< FIDELITY >", "< CUSTOM >" };
        item_value(168, "QUALITY", presets[video_preset_of(&m->video)], m->video_row == 0, now);
        item_value(198, "WIDESCREEN 16:9", m->video.widescreen ? "ON" : "OFF", m->video_row == 1, now);
        item_value(228, "RESOLUTION", res, m->video_row == 2, now);
        item_value(258, "HUD MARGIN", margins[m->video.hud_margin], m->video_row == 3, now);
        item_value(288, "DRAW DISTANCE", draw, m->video_row == 4, now);
        item(318, "MORE...", m->video_row == 5, now);
        item(348, "RESTORE DEFAULTS", m->video_row == 6, now);
        static const char *notes[] = {
            "Sets resolution and the options below. Changing one reads CUSTOM.", "Stretch picture on TV to 16:9.", "",
            "Keeps the HUD off the screen edges.", "Shorter is faster; far objects pop in sooner.",
            "Object detail, particles, flashlight, detail maps.", "Balanced quality, all video options."
        };
        small(64, 366, m->video_row == 2 ? res_note : notes[m->video_row], dim);
        small(64, 384, saved_ok ? "Saved to VMU." : "No VMU: settings not saved.", dim);
        hint = "LEFT/RIGHT: ADJUST   B: BACK";
    } else if (m->page == PAGE_VIDEO_MORE) {
        static const char *const levels[] = { "< PERFORMANCE >", "< BALANCED >", "< FIDELITY >" };
        char particles[24], detail[24];
        snprintf(particles, sizeof(particles), "< %d >", video_particle_cap[m->video.particles]);
        if (video_detail_distance[m->video.detail_distance] <= 0.0f) snprintf(detail, sizeof(detail), "< OFF >");
        else snprintf(detail, sizeof(detail), "< %d >", (int)video_detail_distance[m->video.detail_distance]);
        heading(64, 140, "MORE VIDEO SETTINGS", dim);
        item_value(186, "OBJECT DETAIL", levels[m->video.object_detail], m->video_more_row == 0, now);
        item_value(220, "PARTICLES", particles, m->video_more_row == 1, now);
        item_value(254, "FLASHLIGHT ON OBJECTS", m->video.flash_objects ? "ON" : "OFF", m->video_more_row == 2, now);
        item_value(288, "DETAIL DISTANCE", detail, m->video_more_row == 3, now);
        item(322, "BACK", m->video_more_row == 4, now);
        static const char *notes[] = {
            "Lower uses simpler models and cards sooner.", "Most effect sprites at once.",
            "Off: the flashlight lights the world only.", "Detail texture range, world units.", "Back to VIDEO SETTINGS."
        };
        small(64, 366, notes[m->video_more_row], dim);
        small(64, 384, saved_ok ? "Saved to VMU." : "No VMU: settings not saved.", dim);
        hint = "LEFT/RIGHT: ADJUST   B: BACK";
    } else if (m->page == PAGE_CAMPAIGN) {
        heading(64, 140, level_paused ? "PAUSED" : "CAMPAIGN", dim);
        static const char *const names[]={"EASY","NORMAL","HEROIC","LEGENDARY"};
        const map_info_t *level=map_info((unsigned)m->level);
        if(!level) level=map_info(MAP_A10);
        char difficulty[40],section[48],map_name[56],start[64];
        snprintf(difficulty,sizeof(difficulty),"< %s >",names[m->difficulty]);
        if(level->alpha) {   /* an Alpha map's start points are its BSPs (upper case, as the menu font shows them) */
            char bsp[32];snprintf(bsp,sizeof(bsp),"%s",level->bsps[m->start_section<level->bsp_count?m->start_section:0]);
            for(char *c=bsp;*c;c++) if(*c>='a' && *c<='z') *c=(char)(*c-32);
            snprintf(section,sizeof(section),"< %s >",bsp);
        } else snprintf(section,sizeof(section),"< %s >",campaign_section_name((unsigned)m->start_section));
        snprintf(map_name,sizeof(map_name),"< %s >",level->title);
        snprintf(start,sizeof(start),"START %s",level->title);
        int base=!m->campaign_active && m->save_present;
        if(m->campaign_active) {
            const char *labels[]={"RESUME","RESTART CHECKPOINT","NEW CAMPAIGN","LEVEL","DIFFICULTY","START POINT","ABANDON TO TITLE"};
            for(int i=0;i<7;i++) {
                if(i==3) item_value(166+i*30,labels[i],map_name,i==m->campaign_row,now);
                else if(i==4) item_value(166+i*30,labels[i],difficulty,i==m->campaign_row,now);
                else if(i==5) item_value(166+i*30,labels[i],section,i==m->campaign_row,now);
                else item(166+i*30,labels[i],i==m->campaign_row,now);
            }
        } else {
            if(base) {   /* the VMU save: the map and difficulty it was made on, or the next map after a win */
                const map_info_t *saved=map_info((unsigned)m->save_map);
                char what[64];
                if(m->save_won && (unsigned)m->save_map+1u<MAP_COUNT) saved=map_info((unsigned)m->save_map+1u);
                snprintf(what,sizeof(what),"%s%s %s",m->save_won?"NEXT: ":"",saved?saved->title:"?",names[m->save_difficulty&3]);
                item_value(186,"CONTINUE",what,m->campaign_row==0,now);
            }
            item(186+base*38,start,m->campaign_row==base,now);
            item_value(224+base*38,"LEVEL",map_name,m->campaign_row==1+base,now);
            item_value(262+base*38,"DIFFICULTY",difficulty,m->campaign_row==2+base,now);
            item_value(300+base*38,"START POINT",section,m->campaign_row==3+base,now);
        }
        if(level_save_message()[0]) small(64,384,level_save_message(),dim);
        if(level->alpha) small(64,366,"ALPHA: map preview only.",dim);
        else small(64,366,"Start point: begin later in the mission.",dim);
    } else if (m->page == PAGE_CONTROLS) {
        char sens[32];
        snprintf(sens, sizeof(sens), "< %d >", m->controls.look_sens);
        heading(64, 140, "CONTROL SETTINGS", dim);
        char scheme[48];
        snprintf(scheme, sizeof(scheme), "< %s >", controls_scheme_name(m->controls.scheme));
        item_value(180, "CONTROL SCHEME", scheme, m->controls_row == 0, now);
        item_value(214, "INVERT LOOK Y", m->controls.invert_y ? "ON" : "OFF", m->controls_row == 1, now);
        item_value(248, "LOOK SPEED", sens, m->controls_row == 2, now);
        item(282, "REMAP CONTROLS", m->controls_row == 3, now);
        item(316, "BUTTON GUIDE", m->controls_row == 4, now);
        item(350, "RESTORE DEFAULTS", m->controls_row == 5, now);
        static const char *notes[] = {
            "Stick + D-pad, or face buttons, dual stick, mouse.", "Push up to look down.",
            "Turn speed and mouse speed.", "Change what each button does.", "What each button does now.", "All schemes and bindings."
        };
        small(64, 384, notes[m->controls_row], dim);
        hint = "LEFT/RIGHT: ADJUST   B: BACK";
    } else if (m->page == PAGE_REMAP) {
        char title_text[64];
        snprintf(title_text, sizeof(title_text), "REMAP: %s", controls_scheme_name(m->controls.scheme));
        heading(64, 140, title_text, dim);
        const int visible = 7;
        int first = m->remap_row - visible / 2;
        if (first < 0) first = 0;
        if (first > REMAP_ROWS - visible) first = REMAP_ROWS - visible;
        const controls_map_t *map = &m->controls.maps[m->controls.scheme];
        for (int i = 0; i < visible; i++) {
            int row = first + i, y = 172 + i * 28, selected = row == m->remap_row;
            if (row == ACT_COUNT) { item(y, "RESTORE THIS SCHEME", selected, now); continue; }
            if (selected) bar(52, y - 3, 440, 27, rgb(15, 44, 72)), bar(52, y - 3, 3, 27, rgb(120, 205, 245));
            small(68, y, controls_action_name(row), selected ? rgb(235, 248, 255) : rgb(140, 175, 195));
            for (int slot = 0; slot < CONTROLS_SLOTS; slot++) {
                char name[40];
                const controls_binding_t *b = &map->slot[row][slot];
                if (!b->input) snprintf(name, sizeof(name), "-");
                else if (b->modifier) { char a[20], c[20]; controls_input_name(b->input, a, sizeof(a)); controls_input_name(b->modifier, c, sizeof(c)); snprintf(name, sizeof(name), "%s+%s", a, c); }
                else controls_input_name(b->input, name, sizeof(name));
                int active = selected && slot == m->remap_slot;
                if (active) bar(236 + slot * 130, y + 20, 120, 2, rgb(120, 205, 245));
                small(236 + slot * 130, y, name, active ? rgb(255, 255, 255) : selected ? rgb(200, 225, 240) : rgb(120, 155, 175));
            }
        }
        if (m->remap_capture) {
            bar(60, 372, 430, 20, rgb(40, 20, 12));
            small(68, 372, "PRESS THE NEW BUTTON, KEY OR MOUSE ...   START / ESC: CLEAR", rgb(255, 215, 150));
            hint = "WAITING FOR AN INPUT";
        } else {
            small(68, 372, "LEFT/RIGHT: SLOT 1 OR 2   A: CHANGE", dim);
            hint = "UP/DOWN: ACTION   A: CHANGE   B: BACK";
        }
    } else if (m->page == PAGE_GUIDE) {
        char guide_title[64];
        snprintf(guide_title, sizeof(guide_title), "BUTTON GUIDE: %s", controls_scheme_name(m->controls.scheme));
        heading(64, 140, guide_title, dim);
        const controls_map_t *map = &m->controls.maps[m->controls.scheme];
        for (int a = 0; a < ACT_COUNT; a++) {
            char binding[64];
            int col = a / 9, y = 176 + (a % 9) * 22;
            controls_binding_text(map, a, binding, sizeof(binding));
            small(60 + col * 225, y, controls_action_name(a), white);
            small(60 + col * 225, y + 11, binding, dim);
        }
        small(60 + 225, 176 + 8 * 22, m->controls.scheme == SCHEME_KEY_MOUSE ? "ESCAPE: pause   mouse: aim" : "START: pause / game menu", dim);

        hint = "A / B: BACK";
    } else {
        heading(64, 140, "CREDITS", dim);
        text(64, 192, "HALO: COMBAT EVOLVED", white);
        small(64, 224, "Bungie / Microsoft", dim);
        text(64, 266, "Original music", white);
        small(64, 298, "Martin O'Donnell", dim);
        small(64, 326, "Michael Salvatori", dim);
        small(64, 368, "Dreamcast homebrew / KallistiOS", dim);
    }
    if (list_count > 5) {
        small(500,174,list_first ? "UP" : "",dim);
        small(500,318,list_first + 5 < list_count ? "DOWN" : "",dim);
    }
    bar(64, 404, 512, 1, rgb(55, 95, 125));
    small(64, 416, controller ? hint : "CONNECT DREAMCAST CONTROLLER", dim);
    if(level_campaign_error()[0]) small(64,448,level_campaign_error(),dim);
    else if (!audio_music_ready()) small(64, 448, "Music unavailable", dim);
    else if (!m->music_enabled || !m->music_volume) small(64, 448, "Music muted", dim);
}

static void draw_resident_menu(const menu_t *m,int controller,uint64_t now) {
    resident_menu=1;
    draw_menu(m,controller,now);
    resident_menu=0;
}

int main(int argc, char **argv) {
    (void)argc; (void)argv;
    pvr_init_defaults();
    menu_t menu;
    menu_init(&menu);
    level_set_pause_menu(&menu,draw_resident_menu);
    settings_load(&menu);   /* saved VMU settings, if any; the intro already honours the widescreen option */
    menu.save_present = level_save_peek((unsigned *)&menu.save_map, (unsigned *)&menu.save_difficulty, &menu.save_won);
    saved_ok = maple_enum_type(0, MAPLE_FUNC_MEMCARD) != NULL;
    bfont_set_encoding(BFONT_CODE_ISO8859_1);
    font_load("/cd/fonts.pak");   /* optional: without it the BIOS font is used */
    if (title_buffers_init()<0) { printf("Title image buffers unavailable\n"); return 1; }
    if (scene_init()<0) { title_buffers_shutdown(); return 1; }
    audio_init();
#ifdef HALO_AUTOSTART_LEVEL   /* test builds: make EXTRA_CFLAGS=-DHALO_AUTOSTART_LEVEL=\"a10a\" boots straight into the viewer */
    scene_shutdown();
    title_buffers_shutdown();
    level_view(HALO_AUTOSTART_LEVEL, &menu.controls, &menu.video, 0);
    if (title_buffers_init() < 0 || scene_init() < 0) {
        title_buffers_shutdown();
        printf("Title UI texture unavailable after viewer\n");
        return 1;
    }
#endif
    for (;;) {
        int have_input = 0;
        unsigned input = controls_dc_menu_input(&have_input);
        controls_dc_service_capture(&menu, &input);
        uint64_t now = timer_ms_gettime64();
        menu_sound_t event = menu_update(&menu, input, now);
        audio_update(&menu, event);
        /* Writing the VMU stalls for a moment: wait until the player leaves the editing pages (or starts the level). */
        if (menu.dirty && (menu.page == PAGE_TITLE || menu.page == PAGE_MAIN || menu.page == PAGE_CAMPAIGN)) {
            saved_ok = settings_save(&menu) == 0;
            menu.dirty = 0;
        }
        draw_menu(&menu, have_input, now);
        scene_render(frame,menu.page!=PAGE_TITLE,now,menu.video.widescreen);
        if (menu.launch_level) {
            int action=menu.launch_level;menu.launch_level=0;
            pvr_wait_ready();
            scene_shutdown();
            audio_shutdown();
            title_buffers_shutdown();
            level_set_debug_info(menu.debug_info);
            level_set_god_mode(menu.god_mode);
            if(action==1) level_set_map((unsigned)menu.level);   /* resume / checkpoint keep the running map; continue takes the save's */
            level_set_start_section(menu.start_section);
            level_campaign(action,(unsigned)menu.difficulty,&menu.controls,&menu.video,
                           menu.music_enabled?menu.music_volume*255/10:0);
            level_paused=level_campaign_active();menu.campaign_active=level_paused;menu.campaign_row=0;
            menu.save_present = level_save_peek((unsigned *)&menu.save_map, (unsigned *)&menu.save_difficulty, &menu.save_won);   /* a quit or a win wrote one */
            menu.page=level_paused?PAGE_PAUSE:PAGE_TITLE;menu.pause_row=0;
            menu.previous=~0u;menu.direction=0; /* Release START/B before a new menu action. */
            /* The title overlay needs its VRAM texture before scene_render(). */
            if (title_buffers_init() < 0 || scene_init() < 0) {
                title_buffers_shutdown();
                printf("Title UI texture unavailable after campaign\n");
                return 1;
            }
            audio_init();
        }
    }
}
