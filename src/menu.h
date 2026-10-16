#ifndef DCE_MENU_H
#define DCE_MENU_H
#include <stdint.h>

#include "controls.h"
typedef enum { PAGE_TITLE, PAGE_MAIN, PAGE_CAMPAIGN, PAGE_SETTINGS,
               PAGE_CONTROLS, PAGE_CREDITS, PAGE_GUIDE, PAGE_VIDEO, PAGE_PAUSE, PAGE_REMAP } menu_page_t;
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
    int res_index;    /* index into video_res_percent[]: 3D render resolution */
    int hud_margin;   /* 0..3: how far the HUD keeps from the screen edges (a TV overscans, the HUD is anchored to the corners) */
} video_t;
#define MAIN_ROWS 5    /* campaign, settings, video, controls, credits */
#define SETTINGS_ROWS 6 /* music, volume, menu sounds, debug info, god mode, defaults */
#define VIDEO_ROWS 4  /* widescreen, resolution, HUD margin, restore defaults */
#define HUD_MARGIN_MAX 3
#define HUD_MARGIN_DEFAULT 2
#define VIDEO_RES_COUNT 6
#define VIDEO_RES_DEFAULT 3
extern const int video_res_percent[VIDEO_RES_COUNT];   /* 25 33 50 66 80 100 */

typedef struct {
    menu_page_t page;
    int main_row, settings_row, controls_row, video_row, campaign_row;
    int pause_row, debug_info, god_mode; /* diagnostics persistent; god mode is session-only */
    int remap_row, remap_slot;      /* REMAP page cursor */
    int remap_capture;              /* 1: waiting for the next input to bind (main.c / level.c read the devices) */
    int campaign_active, difficulty; /* session only; no settings save migration */
    int level;                       /* level select: map.h index (OpenCE main.c:712 order), session only */
    int start_section;               /* a10: campaign.h CAMPAIGN_SECTIONS; an Alpha map: its start BSP (map_start_count), session only */
    controls_t controls;
    video_t video;
    int dirty;                 /* a persistent setting changed; main() saves it and clears the flag */
    int music_enabled, music_volume, effects_enabled;
    int launch_level;          /* 1 new, 2 resume, 3 checkpoint, 4 abandon */
    unsigned previous, direction;
    uint64_t repeat_at;
} menu_t;

void menu_init(menu_t *menu);
void menu_sanitize(menu_t *menu);   /* clamp every persistent field to its valid range (used after loading a save) */
menu_sound_t menu_update(menu_t *menu, unsigned input, uint64_t now);
/* Finishes a capture: binds the pressed input (CONTROLS_CAPTURE_CLEAR empties the slot, 0 cancels) to the cursor's slot. */
#define CONTROLS_CAPTURE_CLEAR 0xffffu
void menu_remap_apply(menu_t *menu, unsigned input);
#endif
