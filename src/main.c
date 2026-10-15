/* Dreamcast menu frontend; local-disc music is streamed by audio.c. */
#include <kos.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "menu.h"
#include "audio.h"
#include "scene.h"
#include "level.h"
#include "video.h"
#include "settings.h"
#include "font.h"
#include "hud.h"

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
    if(resident_menu) { heading(64,80,"HALO: DREAMCAST EVOLVED",rgb(160,205,235));return; }
    if (scene_logo_ready()) {
        heading(64,compact ? 112 : 224,"DREAMCAST EVOLVED",rgb(160,205,235));
        return;
    }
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
/* Label left, value right-aligned: the font is proportional, so columns cannot be padded with spaces. */
static void item_value(int y, const char *label, const char *value, int selected, uint64_t now) {
    item(y, label, selected, now);
    text(484 - text_width(FONT_LARGE, value), y + 4, value, selected ? rgb(235, 248, 255) : rgb(140, 175, 195));
}
static void item(int y, const char *label, int selected, uint64_t now) {
    if (selected) {
        unsigned glow = (now / 8) % 100;
        if (glow > 50) glow = 100 - glow;
        bar(52, y - 3, 440, 31, rgb(15, 38 + glow / 4, 62 + glow / 3));
        bar(52, y - 3, 3, 31, rgb(120, 205, 245));
    }
    text(68, y + 4, label, selected ? rgb(235, 248, 255) : rgb(140, 175, 195));
}

static void guide(int y, const char *key, const char *action) {
    text(64, y, key, rgb(220, 235, 245));
    text(220, y, action, rgb(130, 165, 190));
}

static int saved_ok;
static int level_paused;   /* the level was left with START: CAMPAIGN reads RESUME and continues from the same spot */   /* the last VMU save succeeded (or nothing to save yet and a card is present) */

static void draw_menu(const menu_t *m, int controller, uint64_t now) {
    uint16_t white = rgb(220, 235, 245), dim = rgb(130, 165, 190);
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
    } else if (m->page == PAGE_PAUSE) {
        heading(64,140,"PAUSED",dim);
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
            "Pillar of Autumn campaign.", "Audio and on-screen debug info.",
            "Widescreen and 3D resolution.", "Dreamcast controller guide.", "The people behind Halo."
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
        item(322, "RESTORE DEFAULTS", m->settings_row == 4, now);
        small(64, 366, saved_ok ? "Saved to VMU." : "No VMU: settings not saved.", dim);
        hint = "LEFT/RIGHT: ADJUST   B: BACK";
    } else if (m->page == PAGE_VIDEO) {
        char res[40];
        snprintf(res, sizeof(res), "< %d%% >", video_res_percent[m->video.res_index]);
        heading(64, 140, "VIDEO SETTINGS", dim);
        item_value(192, "WIDESCREEN 16:9", m->video.widescreen ? "ON" : "OFF", m->video_row == 0, now);
        item_value(230, "3D RESOLUTION", res, m->video_row == 1, now);
        item(268, "RESTORE DEFAULTS", m->video_row == 2, now);
        static const char *notes[] = {
            "Stretch picture on TV to 16:9.", "Lower is faster but softer.", "Widescreen off, 66%."
        };
        small(64, 322, notes[m->video_row], dim);
        small(64, 356, saved_ok ? "Saved to VMU." : "No VMU: settings not saved.", dim);
        hint = "LEFT/RIGHT: ADJUST   B: BACK";
    } else if (m->page == PAGE_CAMPAIGN) {
        heading(64, 140, level_paused ? "PAUSED" : "CAMPAIGN", dim);
        static const char *const names[]={"EASY","NORMAL","HEROIC","LEGENDARY"};
        char difficulty[40];snprintf(difficulty,sizeof(difficulty),"< %s >",names[m->difficulty]);
        if(m->campaign_active) {
            const char *labels[]={"RESUME","RESTART CHECKPOINT","NEW CAMPAIGN","DIFFICULTY","ABANDON TO TITLE"};
            for(int i=0;i<5;i++) {
                if(i==3) item_value(184+i*34,labels[i],difficulty,i==m->campaign_row,now);
                else item(184+i*34,labels[i],i==m->campaign_row,now);
            }
        } else {
            item(200,"START PILLAR OF AUTUMN",m->campaign_row==0,now);
            item_value(242,"DIFFICULTY",difficulty,m->campaign_row==1,now);
        }
        small(64,372,"Checkpoints kept until quit.",dim);
    } else if (m->page == PAGE_CONTROLS) {
        char sens[32];
        snprintf(sens, sizeof(sens), "< %d >", m->controls.look_sens);
        heading(64, 140, "CONTROL SETTINGS", dim);
        item_value(192, "DUAL STICK", m->controls.dual_stick ? "ON" : "OFF", m->controls_row == 0, now);
        item_value(230, "INVERT LOOK Y", m->controls.invert_y ? "ON" : "OFF", m->controls_row == 1, now);
        item_value(268, "LOOK SPEED", sens, m->controls_row == 2, now);
        item(306, "BUTTON GUIDE", m->controls_row == 3, now);
        item(344, "RESTORE DEFAULTS", m->controls_row == 4, now);
        static const char *notes[] = {
            "Left stick moves, second stick looks.", "Push up to look down.",
            "Turn speed in the level.", "What each button does.", "Single stick, D-pad look."
        };
        small(64, 380, notes[m->controls_row], dim);
        hint = "LEFT/RIGHT: ADJUST   B: BACK";
    } else if (m->page == PAGE_GUIDE) {
        heading(64, 140, "BUTTON GUIDE", dim);
        if (m->controls.dual_stick) {
            guide(184, "L STICK", "Move / strafe");
            guide(212, "2ND STICK", "Look");
            guide(240, "D-PAD", "Strafe / look");
        } else {
            guide(184, "STICK", "Move / turn");
            guide(212, "D-PAD", "Strafe / look up-down");
        }
        guide(268, "A", "Jump");
        guide(296, "X", "Reload");
        guide(324, "R", "Fire");
        guide(352, "L / B / Y", "Grenade / melee / swap");
        small(64, 380, "START: pause / game menu    HOLD Y: crouch", dim);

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
        maple_device_t *pad = maple_enum_type(0, MAPLE_FUNC_CONTROLLER);
        cont_state_t *state = pad ? maple_dev_status(pad) : NULL;
        unsigned input = 0;
        if (state) {
            if ((state->buttons & CONT_DPAD_UP) || state->joyy < -48) input |= INPUT_UP;
            if ((state->buttons & CONT_DPAD_DOWN) || state->joyy > 48) input |= INPUT_DOWN;
            if ((state->buttons & CONT_DPAD_LEFT) || state->joyx < -48) input |= INPUT_LEFT;
            if ((state->buttons & CONT_DPAD_RIGHT) || state->joyx > 48) input |= INPUT_RIGHT;
            if (state->buttons & (CONT_START|CONT_A)) input |= INPUT_ACCEPT;
            if (state->buttons & CONT_B) input |= INPUT_BACK;
        }
        uint64_t now = timer_ms_gettime64();
        menu_sound_t event = menu_update(&menu, input, now);
        audio_update(&menu, event);
        /* Writing the VMU stalls for a moment: wait until the player leaves the editing pages (or starts the level). */
        if (menu.dirty && (menu.page == PAGE_TITLE || menu.page == PAGE_MAIN || menu.page == PAGE_CAMPAIGN)) {
            saved_ok = settings_save(&menu) == 0;
            menu.dirty = 0;
        }
        draw_menu(&menu, state != NULL, now);
        scene_render(frame,menu.page!=PAGE_TITLE,now,menu.video.widescreen);
        if (menu.launch_level) {
            int action=menu.launch_level;menu.launch_level=0;
            pvr_wait_ready();
            scene_shutdown();
            audio_shutdown();
            title_buffers_shutdown();
            level_set_debug_info(menu.debug_info);
            level_campaign(action,(unsigned)menu.difficulty,&menu.controls,&menu.video,
                           menu.music_enabled?menu.music_volume*255/10:0);
            level_paused=level_campaign_active();menu.campaign_active=level_paused;menu.campaign_row=0;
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
