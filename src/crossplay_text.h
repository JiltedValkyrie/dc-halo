/* Crossplay failure wording (Gouache 2026-11-14, his crossplay wording table items 1a, 1d, 1e): what happened, then what to do; a title in capitals, the line under it
 * in sentence case; no POC, world, sync or number on screen (the error code goes to the serial log). level.c joins a title and its line with a newline into campaign_error,
 * menu_draw_load_error draws the part before the newline as the pop-up's title (no newline: COULD NOT LOAD LEVEL, as before). Pieces apart so each is a row of the language tables. */
#ifndef DCE_CROSSPLAY_TEXT_H
#define DCE_CROSSPLAY_TEXT_H
#define XPLAY_TITLE_JOIN "COULD NOT JOIN"
#define XPLAY_LINE_JOIN "The other console stopped answering. Try again."
#define XPLAY_TITLE_SYNC "MATCH DID NOT START"
#define XPLAY_LINE_SYNC "The other players did not answer in time. Try again."
#define XPLAY_TITLE_BIND "MATCH CANNOT START"
#define XPLAY_LINE_BIND "This match is not available on this console. Pick another."
#endif
