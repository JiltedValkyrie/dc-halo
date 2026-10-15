#ifndef DCE_MENU_H
#define DCE_MENU_H
#include <stdint.h>

typedef enum { PAGE_TITLE, PAGE_MAIN, PAGE_CAMPAIGN, PAGE_SETTINGS,
               PAGE_CONTROLS, PAGE_CREDITS, PAGE_GUIDE, PAGE_VIDEO, PAGE_PAUSE } menu_page_t;
enum { INPUT_UP=1, INPUT_DOWN=2, INPUT_LEFT=4, INPUT_RIGHT=8,
       INPUT_ACCEPT=16, INPUT_BACK=32 };
typedef enum { MENU_SILENT=-1, MENU_MOVE, MENU_ACCEPT, MENU_BACK } menu_sound_t;
/* Gameplay input options (CONTROLS page), read by the level viewer. */
typedef struct {
    int dual_stick;   /* left stick moves + strafes, second stick (Maple pad / USB4Maple) looks */
    int invert_y;     /* push up to look down */
    int look_sens;    /* 1..10, 5 = default turn rates */
} controls_t;
#define CONTROLS_ROWS 5   /* dual stick, invert Y, sensitivity, button guide, restore defaults */

/* Video options (VIDEO page), read by the menu scene, intro and level viewer. */
typedef struct {
    int widescreen;   /* 16:9 content squeezed into the 4:3 frame; the user stretches it on the TV */
    int res_index;    /* index into video_res_percent[]: 3D render resolution */
} video_t;
#define MAIN_ROWS 5    /* campaign, settings, video, controls, credits */
#define VIDEO_ROWS 3  /* widescreen, resolution, restore defaults */
#define VIDEO_RES_COUNT 6
#define VIDEO_RES_DEFAULT 3
extern const int video_res_percent[VIDEO_RES_COUNT];   /* 25 33 50 66 80 100 */

typedef struct {
    menu_page_t page;
    int main_row, settings_row, controls_row, video_row, campaign_row;
    int pause_row, debug_info; /* on-screen diagnostics, saved to VMU: 0 off, 1 simple, 2 verbose */
    int campaign_active, difficulty; /* session only; no settings save migration */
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
#endif
