#ifndef DCE_MENU_DRAW_H
#define DCE_MENU_DRAW_H
#include <stdint.h>
#include "menu.h"
#include "menu_widgets.h"

/* The menu pages in the list + card layout (docs/archive/ui/MENU_LAYOUT.md): a left list (232 px), a card with the selected row's name, current value,
 * its options, a note and the cost; headers INTERSTATE at 150 %, a full-width help strip. Drawn through a menu_widgets sink, so main.c's title
 * menu (CPU frame), the resident pause menu (HUD quads) and the host screenshot renderer (tests/menu_draw_render.c) run the same code.
 * Behaviour (focus, back, sounds) is menu.c's; this file only draws menu_t. */
typedef struct {
    int controller;                  /* a pad is connected (else the strip says so) */
    int resident;                    /* the in-game pause menu over the world: no logo or title art is expected behind it */
    int level_paused;                /* a level was left with START: main menu row 0 reads RESUME, the campaign page header PAUSED */
    int saved_ok;                    /* a VMU is present: settings pages say whether they save */
    int music_ready;
    int music_muted;                 /* music is off or its volume is 0 */
    uint64_t now;                    /* ms: the selected row's glow */
    const char *version;             /* halo_version_string(), shown on the title and pause pages */
    const char *save_message;        /* level_save_message(): the VMU save's last result, or "" */
    const char *(*section_name)(unsigned);   /* campaign.h campaign_section_name, a callback so the host renderer needs no campaign.c */
    int on_scene;   /* the title scene is under this frame (main.c): the wash replaces the page scrim */
} menu_draw_info_t;

/* Draws the page m->page. Returns 1 when it is a menu page (every menu_page_t value is). */
/* DOSSIER VIDEO's MEMORY block: the last level's end of load, set by level.c (HEAP after load row; the texture pool at the PVR init row). 0: no level loaded since power on. */
typedef struct { uint32_t ram_free_kb, vram_pool_kb, vram_free_kb; } menu_memory_t;
extern menu_memory_t menu_memory;
int menu_draw_page(const mw_sink_t *s, const menu_t *m, const menu_draw_info_t *info);
int menu_page_wash(const menu_t *m);   /* MW_WASH_* for scene_set_wash */
/* The keyboard is what plays the menus (controls_dc_keys_in_use): the chips and footer hints name its keys whatever the control scheme. Set by main.c before each draw; a change needs the frame cache invalidated. */
void menu_draw_set_keys(int on);

/* The failed-load pop-up (menu_t.load_error, drawn over the page by menu_draw_page): a dimmed screen, a centred card, the title COULD NOT LOAD LEVEL in the warning colour, the whole text wrapped
 * (up to MD_POPUP_LINES lines, a word wider than the line cut hard, never "..."), and the OK button with its chip (A, or ENTER with the keyboard). Public for the host tests. */
#define MD_POPUP_LINES 8
void menu_draw_load_error(const mw_sink_t *s, const char *text, int kind);   /* kind: menu_t load_error_back, MENU_POP_* */

/* What on a page changes with the clock besides the menu's own state: a number that is the same while the page looks the same (the title's PRESS START step,
 * the wide test's seconds left, 0 for every other page: their glow is the PVR's, mw_sink_t.glow). main.c redraws the CPU frame only when menu_t, the info or this
 * changes (menu_cache.h). */
unsigned menu_draw_time_key(const menu_t *m, uint64_t now);

/* The last page drawn has the logo bottom right (MAIN, and a panel page outside a running game; its words are the page's): scene.c draws the art (main.c). */
int menu_draw_logo_shown(void);

/* The difficulty badge at the top right of the OUTPOST contract cards and the FIREFIGHT card: Halo CE's difficulty icon (menu_icons.h) through this hook, which draws icon
 * `icon` (MENU_ICON_*) with its top left at (x, y) on `s` and returns 1, or returns 0 when it cannot (another sink, no icons loaded): the card then draws one to four small
 * squares, lit up to the level, in its place. main.c sets menu_sink_frame.c menu_frame_icon; NULL (the default, the host tests) is the squares. */
typedef int (*menu_draw_icon_fn)(const mw_sink_t *s, unsigned icon, int x, int y);
void menu_draw_set_icon_hook(menu_draw_icon_fn hook);

#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
/* The map marks before a match map's name on SET UP MATCH and in the lobby (menu_marks.h).
 * The hook draws mark `mark` (MAP_MARK_*) with its top left at (x, y) in the colour `argb` on
 * `s` and returns 1, or returns 0 when it cannot (another sink, no marks loaded): the name is
 * then drawn as before. main.c sets menu_frame_mark; NULL (the default, host tests): no marks. */
typedef int (*menu_draw_mark_fn)(const mw_sink_t *s, unsigned mark, int x, int y,
                                 uint32_t argb);
void menu_draw_set_mark_hook(menu_draw_mark_fn hook);
#endif

/* The note the VIDEO card shows for a row (tests compare it with what is drawn: every word of it must show). */
const char *menu_draw_video_note(const menu_t *m, int tab, int row);

/* Layout constants the callers share (menu pixels). */
#define MD_LIST_X 41
#define MD_LIST_W 249
#define MD_CARD_X 334
#define MD_ROW_SCALE 84   /* list rows and the card's name, the mock's width */
#define MD_CARD_R 604
#define MD_LEVEL_LIST_W 298     /* LEVEL SELECT, both themes (pass 2): the list to x 339 holds the longest level name on one line, the card from 363 */
#define MD_LEVEL_CARD_X 363
#define MD_STRIP_Y 480          /* the help strip: chips on baseline 432, one status line on 454 (inside the 456 action safe line) */

#endif
