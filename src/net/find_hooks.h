/* src/net/find_hooks.h (F-MP-FIND-HOOKS, MP ELF only): the two hook points of FIND MATCH (the internet match finder). The service client behind them is the network developer's;
 * this build has none. Fill in find_hooks.c, docs/archive/multiplayer/NET_START_HERE.md "FIND MATCH hooks" says how. menu.h declares the same two functions weak, so a host
 * test of menu.c alone links without this file. */
#ifndef DCE_FIND_HOOKS_H
#define DCE_FIND_HOOKS_H

#include "../menu.h"

/* FIND MATCH > JOIN. -1 = it opened something (the developer's list page), else an MP_FAIL_* for the pop-up. */
int find_join(menu_t *m);
/* FIND MATCH > SET UP MATCH > START. -1 = the match is listed / hosting started, else an MP_FAIL_*. */
int find_host(menu_t *m);

#endif
