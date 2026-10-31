/* OUTPOST's TALK page engine (docs/archive/outpost/OUTPOST.md 3.5; Halo: DCE DEPARTURE, not OpenCE). The page is menu.c / menu_draw.c (PAGE_OP_TALK); the answers are 83's outpost_chat.h, which needs SH4ZAM and a lines image, so they live
 * here, in outpost_talk.c, and menu.c reaches them through these WEAK functions: a build that does not link outpost_talk.c (the menu host tests) sees them as NULL and the page just has no lines.
 * State is menu_t's (talk_*); the picker's memory is the file's. */
#ifndef DCE_OUTPOST_TALK_H
#define DCE_OUTPOST_TALK_H

#include "menu.h"

/* Opens the TALK page for roster row `id` (0-based): loads the lines image (about 70 KB, outpost_lines.bin), lists the topics the bot can answer now (menu_t.talk_topics, a wheel of at most MENU_TALK_MAX), and clears the log.
 * 1 when the image is there, 0 when the disc has none (the log says so, the topic list is empty). */
int outpost_talk_open(menu_t *m, int id) __attribute__((weak));
/* A on the page: stage 0: asks talk_topics[talk_sel] (a topic about a bot, an interest or an arena first lists its choices: stage 1); stage 1: asks the topic with talk_choice[talk_sel]. 1 when the page changed, 0 nothing. */
int outpost_talk_pick(menu_t *m) __attribute__((weak));
/* Leaves the page: frees the lines image. */
void outpost_talk_close(void) __attribute__((weak));
/* A game run starts: the trust the chat can earn is counted from here again (outpost_affinity.h: +1 for at most 3 topics a bot a run). */
void outpost_talk_new_run(void) __attribute__((weak));

#endif
