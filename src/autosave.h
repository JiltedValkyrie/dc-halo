/* The checkpoint request state machine of OpenCE main/main.c (main_save_map_safe :1609, main_save_map_no_timeout :1624,
 * main_save_map_nonsafe :987, main_save_cancel :915, main_save_map_private :2079, main_saving_map_private :2070). Pure state: the level
 * says whether the world is safe to save (game.c:538 game_safe_to_save) and does the saving and the HUD messages. */
#ifndef AUTOSAVE_H
#define AUTOSAVE_H

#define AUTOSAVE_TICKS_TO_GIVE_UP 240   /* main.c:2127: 8 seconds at 30 Hz */
#define AUTOSAVE_SAFE_INTERVALS 3       /* main.c:2135: the fourth safe check in a row saves */
#define AUTOSAVE_CHECK_TICKS 10         /* main.c:2158: a check every 10 ticks */

enum { AUTOSAVE_SAFE, AUTOSAVE_NO_TIMEOUT, AUTOSAVE_UNSAFE };   /* game_save, game_save_no_timeout, game_save_totally_unsafe */
enum { AUTOSAVE_IDLE, AUTOSAVE_BEGIN, AUTOSAVE_WRITE };

typedef struct {
    int saving;             /* main_globals.saving_map: game_saving */
    int safely, timeout;    /* save_map_safely, save_map_timeout */
    int until_check, unable, intervals;
    int completed;          /* save_map_completed: the write happens on the next tick */
} autosave_t;

void autosave_init(autosave_t *a);
void autosave_request(autosave_t *a, int mode);
void autosave_cancel(autosave_t *a);
/* One 30 Hz game tick. AUTOSAVE_BEGIN: the request was met (hud_autosave(TRUE): "Checkpoint..."); AUTOSAVE_WRITE: the tick after it, save the
 * game state now and print "Checkpoint... done" (hud_autosave(FALSE)). `safe_now` is game_safe_to_save and is only read on a check tick. */
int autosave_tick(autosave_t *a, int safe_now);

#endif
