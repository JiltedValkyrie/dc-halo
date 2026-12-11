#include <string.h>
#include "autosave.h"
#include "dce_mem.h"

void autosave_init(autosave_t *a) { dce_memset(a, 0, sizeof(*a)); }

void autosave_request(autosave_t *a, int mode) {
    if (mode == AUTOSAVE_UNSAFE) {   /* main_save_map_nonsafe */
        a->saving = 1;
        a->safely = 0;
        return;
    }
    if (!a->saving || a->timeout) {  /* a request in progress without a time-out is not restarted */
        a->saving = 1;
        a->safely = 1;
        a->timeout = 1;
        a->until_check = 0;
        a->unable = 0;
        a->intervals = 0;
    }
    if (mode == AUTOSAVE_NO_TIMEOUT) a->timeout = 0;   /* main_save_map_no_timeout clears it either way */
}

void autosave_cancel(autosave_t *a) { a->saving = 0; }

int autosave_tick(autosave_t *a, int safe_now) {
    if (a->completed) {   /* main.c:3505, at the top of the next game loop */
        a->completed = 0;
        return AUTOSAVE_WRITE;
    }
    if (!a->saving) return AUTOSAVE_IDLE;
    int save = 0;
    if (a->safely) {
        if (a->unable++ >= AUTOSAVE_TICKS_TO_GIVE_UP && a->timeout) {   /* "gave up trying to save" */
            a->saving = 0;
            return AUTOSAVE_IDLE;
        }
        if (a->until_check-- <= 0) {
            if (safe_now) {
                if (a->intervals++ >= AUTOSAVE_SAFE_INTERVALS) save = 1;
            } else {
                a->intervals = 0;
            }
            a->until_check = AUTOSAVE_CHECK_TICKS;
        }
    } else {
        save = 1;   /* "unsafe save" */
    }
    if (!save) return AUTOSAVE_IDLE;
    a->completed = 1;
    a->saving = 0;
    return AUTOSAVE_BEGIN;
}
