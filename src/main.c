/* Dreamcast menu frontend; local-disc music is streamed by audio.c. */
#include <kos.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "map.h"
#include "menu.h"
#include "version.h"
#include "audio.h"
#include "scene.h"
#include "level.h"
#include "disc_prompt.h"
#include "video.h"
#include "settings.h"
#include "font.h"
#include "hud.h"
#include "controls_dc.h"
#include "campaign.h"
#include "menu_draw.h"
#include "menu_sink_frame.h"

KOS_INIT_FLAGS(INIT_DEFAULT);

#define W 640
#define H 480
static uint16_t *backdrop, *frame;

static int resident_menu;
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
    if (font_ready()) font_draw(font, FONT_ARGB4444, frame, W, W, H, x, y, color, s);
    else bfont_draw_str_ex(frame + y * W + x, W, color, 0, 16, false, s);
}
static void heading(int x, int y, const char *s, uint16_t color) { draw_text(FONT_INTERSTATE, x, y, s, color); }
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

static int saved_ok;
static int level_paused;   /* the level was left with START: CAMPAIGN reads RESUME and continues from the same spot */   /* the last VMU save succeeded (or nothing to save yet and a card is present) */

/* The list + card pages (menu_draw.c) draw through a sink: the CPU frame (title menu, menu_sink_frame.c), the HUD quads (resident pause menu) or,
 * when fonts.pak is missing, the BIOS font on the frame. The HUD atlas holds LARGE and SMALL at their own size: a width or height in percent
 * is the scale of hud_text (k = scale * 1.5), SMALL does not scale (menu_draw.c only asks for it at 100 %). */
static void resident_rect(void *user, int x, int y, int w, int h, uint32_t argb) {
    (void)user;
    level_menu_rect((float)x, (float)y, (float)w, (float)h, argb);
}
static void resident_text(void *user, mw_font_t font, int x, int baseline, const char *s, uint32_t argb, int pct) {
    (void)user;
    if (font == MW_FONT_SMALL) { hud_small_text((float)x, (float)(baseline - 14), s, argb); return; }   /* hud.c CELL_BASE 14 */
    hud_text((float)x, (float)baseline - 14.0f * (float)pct / 100.0f, s, (float)pct / 150.0f, 100, argb);
}
static int resident_width(void *user, mw_font_t font, const char *s, int pct) {
    (void)user;
    return font == MW_FONT_SMALL ? font_width_scaled(FONT_SMALL, s, 100) : (int)(hud_text_width(s, (float)pct / 150.0f) + 0.5f);
}
static void bios_text(void *user, mw_font_t font, int x, int baseline, const char *s, uint32_t argb, int pct) {
    (void)user; (void)font; (void)pct;
    int top = baseline - 12;
    if (top >= 0 && top < H - 24 && x >= 0 && x < W - 12) bfont_draw_str_ex(frame + top * W + x, W, menu_argb4444(argb | 0xff000000u), 0, 16, false, s);
}
static int bios_width(void *user, mw_font_t font, const char *s, int pct) {
    (void)user; (void)font; (void)pct;
    return (int)strlen(s) * 12;
}

static void draw_menu(const menu_t *m, int controller, uint64_t now) {
    if(resident_menu) { /* World remains behind the resident menu. */ }
    else if (scene_ready()) memset(frame,0,W * H * sizeof(*frame));
    else memcpy(frame,backdrop,W * H * sizeof(*frame));
    mw_sink_t sink = { NULL, resident_rect, resident_text, resident_width };
    menu_frame_t surface = { frame, W, H };
    if (!resident_menu) {
        menu_frame_sink(&sink, &surface);
        if (!font_ready()) { sink.text = bios_text; sink.width = bios_width; }
        if (m->page == PAGE_TITLE) title(0);   /* the BIOS font logo, only when the scene has no logo art */
    }
    menu_draw_info_t info = { controller, resident_menu, level_paused, saved_ok, audio_music_ready(), !m->music_enabled || !m->music_volume, now,
                              halo_version_string(), level_save_message(), level_campaign_error(), campaign_section_name };
    menu_draw_page(&sink, m, &info);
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
            if(action!=6) audio_shutdown();   /* DREAMCAST MAGIC keeps the title music looping through its loads (level_gallery feeds it) */
            title_buffers_shutdown();
            level_set_debug_info(menu.debug_info);
            if(action==6) {   /* DREAMCAST MAGIC (src/gallery.h): its own mode, back to the main menu; no save, no setting changes */
                level_gallery(&menu.controls,&menu.video);
                menu.page=PAGE_MAIN;
            } else if(action==7) {   /* CREDITS (src/credits.h): the roll with its music at the music setting, then the main menu */
                level_credits(&menu.video,menu.music_enabled?menu.music_volume*255/10:0);
                menu.page=PAGE_MAIN;
            } else {
            level_set_god_mode(menu.god_mode);
            if(action==1 && !disc_prompt_ensure((unsigned)menu.level)) {   /* a map on the other disc: INSERT DISC N first, before a running game is dropped; B: the menu as it was */
                menu.page=PAGE_CAMPAIGN;
            } else {
            if(action==1) level_set_map((unsigned)menu.level);   /* resume / checkpoint keep the running map; continue takes the save's */
            level_set_start_section(menu.start_section);
            level_campaign(action,(unsigned)menu.difficulty,&menu.controls,&menu.video,
                           menu.music_enabled?menu.music_volume*255/10:0);
            level_paused=level_campaign_active();menu.campaign_active=level_paused;menu.campaign_row=0;
            menu.save_present = level_save_peek((unsigned *)&menu.save_map, (unsigned *)&menu.save_difficulty, &menu.save_won);   /* a quit or a win wrote one */
            menu.page=level_paused?PAGE_PAUSE:PAGE_TITLE;menu.pause_row=0;
            }
            }
            menu.previous=~0u;menu.direction=0; /* Release START/B before a new menu action. */
            /* The title overlay needs its VRAM texture before scene_render(). */
            if (title_buffers_init() < 0 || scene_init() < 0) {
                title_buffers_shutdown();
                printf("Title UI texture unavailable after campaign\n");
                return 1;
            }
            if(action!=6) audio_init();   /* ... and it was never stopped */
            else if(!audio_music_ready()) { audio_shutdown(); audio_init(); }   /* unless the stream died in the viewer (a read error): start it again */
        }
    }
}
