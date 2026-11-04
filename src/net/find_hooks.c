/* src/net/find_hooks.c (F-MP-FIND-HOOKS, MP ELF only: mk/mp.mk): the two hook points of FIND MATCH, the internet match finder. Owner: the network developer. This build has NO
 * service client: both hooks answer "no service" (MP_FAIL_FIND_SERVICE, the NO NETWORK pop-up), so FIND MATCH shows its pop-up instead of a list. Nothing here opens a socket.
 *
 * What the developer fills in (docs/archive/multiplayer/NET_START_HERE.md, "FIND MATCH hooks"):
 *   find_join(m)  FIND MATCH > JOIN. Start the search for open matches (the service client over the MULTIPLAYER link, src/net.h; join a listed host with net_play_join, as menu_net.c
 *                 menu_net_join does for a typed address). Return -1 once something is on screen or under way (the list page), or an MP_FAIL_* the pop-up should show.
 *   find_host(m)  FIND MATCH > SET UP MATCH > START. List the match the page set up (m->mp_map, m->mp_type, m->mp_score ... as menu_net_host reads them) and host it
 *                 (net_play_host). Return -1 once listed, or an MP_FAIL_*.
 * The strong definitions below replace nothing at link time: edit this file. menu.h declares both weak for a host test of menu.c; this file is the only strong one. */
#include "find_hooks.h"

int find_join(menu_t *m) {
    (void)m;
    return MP_FAIL_FIND_SERVICE;
}

int find_host(menu_t *m) {
    (void)m;
    return MP_FAIL_FIND_SERVICE;
}
