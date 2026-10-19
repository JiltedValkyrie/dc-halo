#ifndef DCE_MENU_H
#define DCE_MENU_H
#include <stdint.h>

#include "controls.h"
typedef enum { PAGE_TITLE, PAGE_MAIN, PAGE_CAMPAIGN, PAGE_SETTINGS,
               PAGE_CONTROLS, PAGE_CREDITS, PAGE_GUIDE, PAGE_VIDEO, PAGE_PAUSE, PAGE_REMAP,
               PAGE_VIDEO_MORE, PAGE_HELP } menu_page_t;   /* PAGE_HELP: the scripted player help screen (display_scenario_help) */
enum { INPUT_UP=1, INPUT_DOWN=2, INPUT_LEFT=4, INPUT_RIGHT=8,
       INPUT_ACCEPT=16, INPUT_BACK=32 };
typedef enum { MENU_SILENT=-1, MENU_MOVE, MENU_ACCEPT, MENU_BACK } menu_sound_t;
/* Gameplay input options (CONTROLS page), read by the level viewer. */
typedef struct {
    int scheme;       /* SCHEME_* (controls.h): classic, face buttons move, dual stick, keyboard + mouse */
    int invert_y;     /* push up to look down */
    int look_sens;    /* 1..10, 5 = default turn rates */
    controls_map_t maps[CONTROLS_SCHEMES];   /* the bindings of every scheme, remapped on the REMAP page */
} controls_t;
#define CONTROLS_ROWS 6   /* scheme, invert Y, sensitivity, remap, button guide, restore defaults */
#define REMAP_ROWS (ACT_COUNT + 1)   /* every action, then "restore this scheme" */

/* Video options (VIDEO page), read by the menu scene, intro and level viewer. */
typedef struct {
    int widescreen;   /* 16:9 content squeezed into the 4:3 frame; the user stretches it on the TV */
    int res_index;    /* index into video_res_width[]: the video mode in levels and cutscenes */
    int hud_margin;   /* 0..3: how far the HUD keeps from the screen edges (a TV overscans, the HUD is anchored to the corners) */
    /* Dreamcast performance options (VIDEO and VIDEO MORE pages), not in OpenCE; every default is the behaviour before them.
     * level.c video_apply_options reads them at level start and on every resume. */
    int draw_distance;    /* index into video_draw_scale[]: gameplay far clip and object ranges */
    int object_detail;    /* 0 low, 1 medium, 2 high: impostor.c impostor_detail_levels (far mesh and card thresholds) */
    int particles;        /* index into video_particle_cap[]: fx.c pool size */
    int flash_objects;    /* the flashlight lights actors and scenery too (off: the world only) */
    int detail_distance;  /* index into video_detail_distance[]: detail map range, 0 = off */
} video_t;
#define MAIN_ROWS 5    /* campaign, settings, video, controls, credits */
#define SETTINGS_ROWS 6 /* music, volume, menu sounds, debug info, god mode, defaults */
#define VIDEO_ROWS 7  /* quality preset, widescreen, resolution, HUD margin, draw distance, more..., restore defaults (all video options) */
#define VIDEO_MORE_ROWS 5   /* object detail, particles, flashlight on objects, detail distance, back */
#define HUD_MARGIN_MAX 3
#define HUD_MARGIN_DEFAULT 2
#define VIDEO_RES_COUNT 2
#define VIDEO_RES_DEFAULT 1   /* 640x480 (the Balanced preset); 0 is the 320x240 video mode (level.c level_pvr_start), applied when a level starts */
extern const int video_res_width[VIDEO_RES_COUNT];   /* 320 640: the menu shows WxH, 3:4 height */
#define VIDEO_DRAW_COUNT 3
#define VIDEO_DRAW_DEFAULT 1   /* 80%: the Balanced preset */
extern const float video_draw_scale[VIDEO_DRAW_COUNT];   /* 0.6 0.8 1.0 */
#define VIDEO_DETAIL_LEVELS 3
#define VIDEO_DETAIL_DEFAULT 1   /* balanced */
#define VIDEO_PARTICLE_COUNT 3
#define VIDEO_PARTICLE_DEFAULT 1   /* 64 */
extern const int video_particle_cap[VIDEO_PARTICLE_COUNT];   /* 32 64 128 (fx.h FX_MAX) */
#define VIDEO_DETAIL_DISTANCE_COUNT 7
#define VIDEO_DETAIL_DISTANCE_DEFAULT 3   /* 9 wu */
extern const float video_detail_distance[VIDEO_DETAIL_DISTANCE_COUNT];   /* world units: 0 (off) 3 6 9 12 16 24 */

/* Quality presets (VIDEO page, first row): one choice sets the resolution and every performance option. Widescreen and the HUD
 * margin are the player's display, not a quality level, and are left alone. The label reads CUSTOM whenever the options do not
 * match a preset exactly (changing one, or loading such a save); picking a preset, or RESTORE DEFAULTS (Balanced), sets them all. */
#define VIDEO_PRESETS 3
#define VIDEO_PRESET_CUSTOM VIDEO_PRESETS
#define VIDEO_PRESET_PERFORMANCE 0
#define VIDEO_PRESET_DEFAULT 1   /* Balanced */
typedef struct { int res_index, draw_distance, object_detail, particles, flash_objects, detail_distance; } video_preset_t;
extern const video_preset_t video_presets[VIDEO_PRESETS];   /* performance, balanced, fidelity */
int video_preset_of(const video_t *video);   /* 0..VIDEO_PRESETS-1, or VIDEO_PRESET_CUSTOM */
void video_apply_preset(video_t *video, int preset);

typedef struct {
    menu_page_t page;
    int main_row, settings_row, controls_row, video_row, video_more_row, campaign_row;
    int pause_row, debug_info, god_mode; /* diagnostics persistent; god mode is session-only */
    int remap_row, remap_slot;      /* REMAP page cursor */
    int remap_capture;              /* 1: waiting for the next input to bind (main.c / level.c read the devices) */
    int campaign_active, difficulty; /* session only; no settings save migration */
    char help[640];                  /* PAGE_HELP: the screen's text, lines split by '\n' */
    int help_scroll;                 /* first wrapped help line; session only */
    char objective[96];              /* the current objective's text (the level sets it when the pause screen opens), empty: none */
    int level;                       /* level select: map.h index (OpenCE main.c:712 order), session only */
    int start_section;               /* a10: campaign.h CAMPAIGN_SECTIONS; an Alpha map: its start BSP (map_start_count), session only */
    controls_t controls;
    video_t video;
    int dirty;                 /* a persistent setting changed; main() saves it and clears the flag */
    int music_enabled, music_volume, effects_enabled;
    int launch_level;          /* 1 new, 2 resume, 3 checkpoint, 4 abandon, 5 continue the VMU save */
    int save_present, save_map, save_difficulty, save_won;   /* a campaign save on the VMU (main.c reads its header): the CAMPAIGN page then offers CONTINUE */
    unsigned previous, direction;
    uint64_t repeat_at;
} menu_t;

void menu_init(menu_t *menu);
void menu_sanitize(menu_t *menu);   /* clamp every persistent field to its valid range (used after loading a save) */
menu_sound_t menu_update(menu_t *menu, unsigned input, uint64_t now);
/* Finishes a capture: binds the pressed input (CONTROLS_CAPTURE_CLEAR empties the slot, 0 cancels) to the cursor's slot. */
#define CONTROLS_CAPTURE_CLEAR 0xffffu
void menu_remap_apply(menu_t *menu, unsigned input);
/* Shared bounded text layout for modal help; preserves explicit newlines. */
#define MENU_HELP_COLUMNS 48
#define MENU_HELP_VISIBLE 10
const char *menu_help_line(const char *text, char line[MENU_HELP_COLUMNS + 1]);
int menu_help_lines(const char *text);
#endif
