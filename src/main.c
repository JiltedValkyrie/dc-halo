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
/* Small text wrapped at spaces to max_w pixels, at most max_lines lines line_h apart (a word wider than the line is cut). Returns the lines drawn. */
static int small_wrapped(int x, int y, const char *s, uint16_t color, int max_w, int line_h, int max_lines) {
    char line[160];
    int lines = 0;
    while (*s && lines < max_lines) {
        while (*s == ' ') s++;
        size_t n = 0, fit = 0;
        while (s[n] && n < sizeof(line) - 1) {
            size_t end = n;
            while (s[end] && s[end] != ' ' && end < sizeof(line) - 1) end++;
            memcpy(line, s, end); line[end] = 0;
            if (fit && text_width(FONT_SMALL, line) > max_w) break;   /* the next word does not fit: wrap before it */
            fit = end;
            n = end;
            while (s[n] == ' ') n++;
            if (text_width(FONT_SMALL, line) > max_w) break;           /* one word wider than the line */
        }
        if (!fit) fit = n ? n : strlen(s);
        memcpy(line, s, fit); line[fit] = 0;
        small(x, y + lines * line_h, line, color);
        lines++;
        s += fit;
    }
    return lines;
}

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

/* One row of a VIDEO tab, by id (menu.h video_row_id_t): its label, its value text ("" for an action row) and the help line under the list. */
static void video_row_text(const menu_t *m, video_row_id_t id, const char **label, char *value, size_t cap, const char **note) {
    static const char *const presets[] = { "< PERFORMANCE >", "< BALANCED >", "< FIDELITY >", "< XTREME >", "< CUSTOM >" };
    static const char *const margins[] = { "< NONE >", "< SMALL >", "< MEDIUM >", "< LARGE >" };
    /* Value names say what the value does (user 2026-10-21); the hint of each value says what it costs */
    static const char *const levels[] = { "< LOW >", "< MEDIUM >", "< HIGH >", "< SUPER HIGH >" };   /* Halo's own LOD names */
    static const char *const level_notes[] = { "Halo's low models (Chief 653 tris), cards early. Least CPU. Marines: next load.",
                                               "Halo's medium models (Chief 1134 tris), cards by size. Some CPU. Marines: next load.",
                                               "Halo's high models (Chief 1605) while the budget lasts. More CPU. Marines: next load.",
                                               "Halo's super high, hand cut (Chief 1767). Most CPU. Marines: next load." };
    static const char *const wall_levels[] = { "< OFF >", "< CHROME >", "< TINTED CHROME >", "< REAL MAP >", "< GLASS ONLY >" };   /* by stored value (menu.h) */
    static const char *const wall_notes[] = { "No shine; glass is only tinted. Costs nothing.",
                                              "Chrome slides on metal walls (3000 verts) and on glass. Some CPU.",
                                              "Chrome tinted by each map's colour (6000 verts), glass chrome. More CPU.",
                                              "Halo's real reflection maps on walls and glass. Most CPU + VRAM.",
                                              "Chrome on all glass only, no wall shine. Little CPU." };
    static const char *const vehicle_levels[] = { "< OFF >", "< CHROME, YOURS >", "< REAL, NEAR >", "< REAL, ALL >" };
    static const char *const vehicle_notes[] = { "No shine on vehicle bodies. Costs nothing.",
                                                 "Chrome on the vehicle you ride. Little CPU, no VRAM.",
                                                 "Real maps on yours and vehicles in reach. More CPU + VRAM.",
                                                 "Real maps on every vehicle. Most CPU + VRAM." };
    static const char *const armour_levels[] = { "< OFF >", "< VISOR >", "< FINE VISOR, FOES >", "< FULL ARMOUR >" };
    static const char *const armour_notes[] = { "No shine on the Chief's visor. Costs nothing.",
                                                "Visor shine on its base mesh. Little CPU.",
                                                "4x finer visor + chrome on near enemies' armour. More CPU.",
                                                "16x finer visor + all his armour + enemies. Most CPU." };
    static const char *const lighting[] = { "< FIXED SUN >", "< ROOM LIGHT >", "< ROOM + LAMPS >", "< ROOM + ALL LAMPS >" };
    static const char *const lighting_notes[] = { "One grey sun in every room. Least CPU.",
                                                  "Models take the light under them, as Halo. Little CPU.",
                                                  "Also alarm lights, fires and screens light models and nearest walls. More CPU.",
                                                  "Lamps light every wall they reach, as Halo. Most CPU." };
    const video_t *v = &m->video;
    int width = video_res_width[v->res_index];
    value[0] = 0;
    switch (id) {
        case VROW_QUALITY:
            *label = "QUALITY"; *note = "Sets every option on every tab but CHEST MOTION. Changing one reads CUSTOM.";
            snprintf(value, cap, "%s", presets[video_preset_of(v)]); break;
        case VROW_WIDESCREEN:
            *label = "WIDESCREEN 16:9"; *note = "Stretch picture on TV to 16:9.";
            snprintf(value, cap, "%s", v->widescreen ? "ON" : "OFF"); break;
        case VROW_RESOLUTION:   /* the video mode of levels and cutscenes (level.c level_pvr_start); menus always run at 640x480 */
            *label = "RESOLUTION";
            *note = width >= 640 ? "640x480: sharp. Most VRAM for the picture. Applies on reload." : "320x240 doubled: frees VRAM and fill, softer. Applies on reload.";
            snprintf(value, cap, "< %dx%d >", width, width * 3 / 4); break;
        case VROW_HUD_MARGIN:
            *label = "HUD MARGIN"; *note = "Keeps the HUD off the screen edges.";
            snprintf(value, cap, "%s", margins[v->hud_margin]); break;
        case VROW_DEFAULTS:
            *label = "RESTORE DEFAULTS"; *note = "Balanced quality, all video options."; break;
        case VROW_DRAW_DISTANCE:
            *label = "DRAW DISTANCE"; *note = "Far clip. Shorter: fewer world triangles (CPU); fog hides the edge.";
            snprintf(value, cap, "< %d%% >", (int)(video_draw_scale[v->draw_distance] * 100.0f + 0.5f)); break;
        case VROW_DETAIL_DISTANCE:
            *label = "DETAIL DISTANCE"; *note = "Fine grain textures on near walls, wu. Each wall in range: 1 more pass.";
            if (video_detail_distance[v->detail_distance] <= 0.0f) { snprintf(value, cap, "< OFF >"); }
            else { snprintf(value, cap, "< %d >", (int)video_detail_distance[v->detail_distance]); }
            break;
        case VROW_BUMP:
            *label = "BUMP MAP"; *note = "Real bump lighting on near walls, wu. 1 more pass + small maps in VRAM.";
            if (video_bump_distance[v->bump_distance] <= 0.0f) { snprintf(value, cap, "< OFF >"); }
            else { snprintf(value, cap, "< %d >", (int)video_bump_distance[v->bump_distance]); }
            break;
        case VROW_OBJECT_DISTANCE:   /* level.c object_reach: props, vehicles and allied / neutral bipeds fade out here; enemies keep their own rule */
            *label = "OBJECT DISTANCE"; *note = "Props, vehicles, allies drawn to here, wu. Farther: more CPU.";
            if (video_object_distance[v->object_distance] <= 0.0f) { snprintf(value, cap, "< FAR >"); }
            else { snprintf(value, cap, "< %d >", (int)video_object_distance[v->object_distance]); }
            break;
        case VROW_OBJECT_DETAIL:
            *label = "OBJECT DETAIL"; *note = level_notes[v->object_detail];
            snprintf(value, cap, "%s", levels[v->object_detail]); break;
        case VROW_OBJECT_LIGHTING:
            *label = "OBJECT LIGHTING"; *note = lighting_notes[v->object_lighting];
            snprintf(value, cap, "%s", lighting[v->object_lighting]); break;
        case VROW_OBJECT_SHADOWS:
            *label = "OBJECT SHADOWS";
            *note = video_shadow_cap[v->object_shadows] <= 0 ? "No shadows. Costs nothing."
                  : video_shadow_mesh[v->object_shadows] ? "Hero mesh shadow, floor + self, in cutscenes: 70-262 KB VRAM. On reload."
                  : video_shadow_volume[v->object_shadows] ? "+ hard hero shadows in cutscenes: 70-262 KB VRAM. On reload."
                  : video_shadow_soft[v->object_shadows] >= 3 ? "Soft limb shade follows the room's light in cutscenes. CPU only."
                  : video_shadow_soft[v->object_shadows] == 2 ? "Soft shade from every limb in cutscenes. CPU only."
                  : v->object_shadows == VIDEO_SHADOW_SOFT ? "Soft head, neck, chest, arm shade in cutscenes. CPU only."
                  : video_shadow_cast[v->object_shadows] ? "Soft blobs leaning from the room's light. 1 ray each (CPU)."
                  : "Soft blobs straight under the nearest. 1 ray each (CPU).";
            if (video_shadow_cap[v->object_shadows] <= 0) { snprintf(value, cap, "< OFF >"); }
            else if (video_shadow_mesh[v->object_shadows]) { snprintf(value, cap, "< WORLD SERIES >"); }   /* level.c ws_capture: the hero's own mesh as the volume */
            else if (video_shadow_volume[v->object_shadows])   /* level.c draw_shadow_volumes: blobs + hard hero volumes */
                snprintf(value, cap, "< %d + %d HARD >", video_shadow_cap[v->object_shadows], video_shadow_heroes[v->object_shadows]);
            else if (video_shadow_soft[v->object_shadows] >= 3) { snprintf(value, cap, "< %d + LIGHT LIMBS >", video_shadow_cap[v->object_shadows]); }
            else if (video_shadow_soft[v->object_shadows] == 2) { snprintf(value, cap, "< %d + FULL LIMBS >", video_shadow_cap[v->object_shadows]); }
            else if (v->object_shadows == VIDEO_SHADOW_SOFT) { snprintf(value, cap, "< %d + SOFT LIMBS >", video_shadow_cap[v->object_shadows]); }
            else if (video_shadow_cast[v->object_shadows]) { snprintf(value, cap, "< %d SLANTED >", video_shadow_cap[v->object_shadows]); }
            else { snprintf(value, cap, "< %d BLOBS >", video_shadow_cap[v->object_shadows]); }
            break;
        case VROW_ARMOUR_DETAIL:   /* level.c draw_hero_detail: OpenCE's detail map on the Chief's armour and first person hands */
            *label = "ARMOUR DETAIL"; *note = "Metal grain on the Chief's armour and hands. 1 more pass on him.";
            snprintf(value, cap, "%s", v->armour_detail ? "ON" : "OFF"); break;
        case VROW_CHEST_MOTION:   /* level.c jig_prepare: Cortana's chest spring, a few vertices a frame; not a QUALITY knob */
            *label = "CHEST MOTION"; *note = "Cortana's chest bounces as she moves and turns. Almost free. Not set by QUALITY.";
            snprintf(value, cap, "%s", v->chest_motion ? "ON" : "OFF"); break;
        case VROW_WALL_REFLECTIONS:
            *label = "WALL + GLASS SHINE"; *note = wall_notes[v->reflection_environment];   /* every glass follows this row (menu.h video_wall_glass) */
            snprintf(value, cap, "%s", wall_levels[v->reflection_environment]); break;
        case VROW_REFLECTION_DISTANCE:
            *label = "REFLECTION DISTANCE"; *note = "How far wall shine reaches, wu (more when zoomed). Farther: more CPU.";
            snprintf(value, cap, "< %d >", (int)video_reflection_distance[v->reflection_distance]); break;
        case VROW_VEHICLE_REFLECTIONS:
            *label = "VEHICLE SHINE"; *note = vehicle_notes[v->reflection_vehicles];   /* vehicle glass follows WALL + GLASS SHINE */
            snprintf(value, cap, "%s", vehicle_levels[v->reflection_vehicles]); break;
        case VROW_ARMOUR_REFLECTIONS:
            *label = "ARMOUR SHINE"; *note = armour_notes[v->reflection_armour];
            snprintf(value, cap, "%s", armour_levels[v->reflection_armour]); break;
        case VROW_PARTICLES:
            *label = "PARTICLES";
            *note = v->particles == VIDEO_PARTICLE_XTREME ? "256 sprites, all emitters, 2 plasma floor lights. Most CPU."
                  : v->particles == 2 ? "128 sprites, 16 emitters, splashes, 2 plasma floor lights."
                  : v->particles == 1 ? "64 sprites, 8 nearest emitters at 3/4 rate. Some CPU."
                  : "32 sprites, 4 nearest emitters at half rate. Least CPU.";
            if (v->particles == VIDEO_PARTICLE_XTREME) snprintf(value, cap, "< 256, ALL EMITTERS >");
            else snprintf(value, cap, "< %d >", video_particle_cap[v->particles]);
            break;
        case VROW_FLASHLIGHT:
            *label = "FLASHLIGHT ON OBJECTS"; *note = v->flash_objects ? "Flashlight also lights characters and props. CPU per vertex." : "Flashlight lights walls only. Cheaper.";
            snprintf(value, cap, "%s", v->flash_objects ? "ON" : "OFF"); break;
        case VROW_ANTI_ALIASING:   /* the PVR's horizontal supersample (level.c level_pvr_fsaa); the PVR is set up when a level starts */
            *label = "ANTI-ALIASING"; *note = v->anti_aliasing == VIDEO_AA_2X ? "Smoother upright edges. 2x graphics chip + picture VRAM. On reload." : "No edge smoothing. Least graphics chip work and VRAM.";
            snprintf(value, cap, "< %s >", v->anti_aliasing == VIDEO_AA_2X ? "2X" : "OFF"); break;
        default:
            *label = ""; *note = ""; break;
    }
}

static void draw_menu(const menu_t *m, int controller, uint64_t now) {
    uint16_t white = rgb(220, 235, 245), dim = rgb(130, 165, 190);
    list_count = 0;
    switch (m->page) {
        case PAGE_MAIN: list_begin(m->main_row, MAIN_ROWS); break;
        case PAGE_PAUSE: list_begin(m->pause_row, 5); break;
        case PAGE_SETTINGS: list_begin(m->settings_row, SETTINGS_ROWS); break;
        case PAGE_VMU: list_begin(m->vmu_row, VMU_ROWS); break;
        case PAGE_VIDEO: list_begin(m->video_row, video_tab_row_count[m->video_tab]); break;
        case PAGE_CONTROLS: list_begin(m->controls_row, CONTROLS_ROWS); break;
        case PAGE_CAMPAIGN: list_begin(m->campaign_row, m->campaign_active ? 7 : 4 + !!m->save_present); break;
        default: break;
    }
    if(resident_menu) { /* World remains behind the resident menu. */ }
    else if (scene_ready()) memset(frame,0,W * H * sizeof(*frame));
    else memcpy(frame,backdrop,W * H * sizeof(*frame));
    if (m->page != PAGE_VIDEO && m->page != PAGE_REMAP) {   /* the list + card pages: menu_draw.c (VIDEO and REMAP follow in their own piece) */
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
        return;
    }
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
    } else if (m->page == PAGE_VIDEO_CONFIRM) {
        int low = m->video_confirm_choice == 0;
        heading(64,140,"XTREME",dim);
        small(64,178,"XTREME RECOMMENDS 320X240 FOR",white);
        small(64,198,"BEST PERFORMANCE.",white);
        small(64,238,"GAME RESOLUTION CHANGES AFTER MENU",dim);
        small(64,258,"EXIT AND RELOAD.",dim);
        item(304,"USE 320X240",low,now);
        item(338,"KEEP CURRENT RESOLUTION",!low,now);
        hint="LEFT/RIGHT: CHOOSE   A / START: SELECT   B: CANCEL";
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
        item_value(286,"DEBUG INFO",m->debug_info==3?"ASSETS":m->debug_info==2?"VERBOSE":m->debug_info?"SIMPLE":"OFF",m->pause_row==3,now);
        item(320,"QUIT TO TITLE",m->pause_row==4,now);
        hint="A / START: SELECT   B: RESUME";
    } else if (m->page == PAGE_MAIN) {
        heading(64, 140, "MAIN MENU", dim);
        static const char *labels[] = {"CAMPAIGN", "SETTINGS", "VIDEO", "CONTROLS", "CREDITS", "DREAMCAST MAGIC"};
        for (int i = 0; i < MAIN_ROWS; ++i) item(184 + i * 34, i == 0 && (level_paused || resident_menu) ? "RESUME" : labels[i], i == m->main_row, now);
        static const char *descriptions[] = {
            "Campaign: choose any level.", "Audio, debug info, VMU screens.",
            "Resolution, draw distance, detail.", "Dreamcast controller guide.", "The people behind Halo.",
            "Model viewer: heroes, enemies, vehicles, weapons."
        };
        small(64, 356, m->main_row == 5 && m->campaign_active ? "Quit the campaign first." : descriptions[m->main_row], dim);
    } else if (m->page == PAGE_SETTINGS) {
        char volume[32];
        snprintf(volume, sizeof(volume), "< %d%% >", m->music_volume * 10);
        heading(64, 140, "SETTINGS", dim);
        item_value(186, "MUSIC", m->music_enabled ? "ON" : "OFF", m->settings_row == 0, now);
        item_value(220, "MUSIC VOLUME", volume, m->settings_row == 1, now);
        item_value(254, "MENU SOUNDS", m->effects_enabled ? "ON" : "OFF", m->settings_row == 2, now);
        item_value(288, "DEBUG INFO", m->debug_info == 3 ? "ASSETS" : m->debug_info == 2 ? "VERBOSE" : m->debug_info ? "SIMPLE" : "OFF", m->settings_row == 3, now);
        item_value(322, "GOD MODE", m->god_mode ? "ON" : "OFF", m->settings_row == 4, now);
        item(356, "VMU SCREENS", m->settings_row == 5, now);
        item(390, "RESTORE DEFAULTS", m->settings_row == 6, now);
        small(64, 380, saved_ok ? "Saved to VMU." : "No VMU: settings not saved.", dim);
        hint = "LEFT/RIGHT: ADJUST   B: BACK";
    } else if (m->page == PAGE_VMU) {
        heading(64, 140, "VMU SCREENS", dim);
        for (int i = 0; i < VMU_SLOTS; ++i) {
            char label[8], value[24];
            snprintf(label, sizeof(label), "VMU %d", i + 1);
            snprintf(value, sizeof(value), "< %s >", vmu_screen_name(m->vmu_screen[i]));
            item_value(186 + i * 34, label, value, m->vmu_row == i, now);
        }
        item(322, "RESTORE DEFAULTS", m->vmu_row == VMU_SLOTS, now);
        small(64, 380, "VMU 1 is the first LCD found, port A first. No screen twice.", dim);
        hint = "LEFT/RIGHT: CHOOSE   B: BACK";
    } else if (m->page == PAGE_VIDEO) {
        /* Tabs (menu.h video_tab_rows): L / R switch; QUALITY only lives on DISPLAY. The strip sits where the page title does elsewhere. */
        static const char *const tab_names[VIDEO_TABS] = { "DISPLAY", "WORLD", "OBJECTS", "REFLECTIONS", "EFFECTS" };
        int tab_x = 64;
        for (int t = 0; t < VIDEO_TABS; ++t) {
            int w = text_width(FONT_SMALL, tab_names[t]);
            small(tab_x, 140, tab_names[t], t == m->video_tab ? rgb(235, 248, 255) : rgb(110, 145, 170));
            if (t == m->video_tab) bar(tab_x - 4, 162, w + 8, 2, rgb(120, 205, 245));
            tab_x += w + 22;
        }
        const char *note = "";
        for (int r = 0; r < video_tab_row_count[m->video_tab]; ++r) {
            const char *label, *row_note;
            char value[40];
            video_row_text(m, video_tab_rows[m->video_tab][r], &label, value, sizeof(value), &row_note);
            if (value[0]) item_value(168, label, value, r == m->video_row, now);
            else item(168, label, r == m->video_row, now);
            if (r == m->video_row) note = row_note;
        }
        small_wrapped(64, 366, note, dim, 420, 18, 2);   /* inside the 440 px panel (x 52..492), two lines at most */
        small(64, 402, saved_ok ? "Saved to VMU." : "No VMU: settings not saved.", dim);   /* under the two hint lines */
        hint = "L / R: TAB   LEFT/RIGHT: ADJUST   B: BACK";
    } else if (m->page == PAGE_CAMPAIGN) {
        heading(64, 140, level_paused ? "PAUSED" : "CAMPAIGN", dim);
        static const char *const names[]={"EASY","NORMAL","HEROIC","LEGENDARY"};
        const map_info_t *level=map_info((unsigned)m->level);
        if(!level) level=map_info(MAP_A10);
        char difficulty[40],section[48],map_name[56],start[64];
        snprintf(difficulty,sizeof(difficulty),"< %s >",names[m->difficulty]);
        if(level->alpha || (m->level!=MAP_A10 && level->bsp_count>1)) {   /* an Alpha or compiled map's start points are its BSPs (upper case, as the menu font shows them) */
            unsigned start_bsp=map_start_bsp((unsigned)m->level,(unsigned)m->start_section);
            char bsp[32];snprintf(bsp,sizeof(bsp),"%s",level->bsps[start_bsp<level->bsp_count?start_bsp:0]);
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
    if (m->page == PAGE_TITLE || m->page == PAGE_PAUSE) small(64, 438, halo_version_string(), dim);   /* the build (src/version.h) */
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
