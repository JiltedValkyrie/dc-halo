/* A public list row to a native join. The invite tunnel fills this file in. A row
 * is never given an address it did not come with. */
#ifndef DCE_CROSSPLAY_ROUTE_H
#define DCE_CROSSPLAY_ROUTE_H
#include "crossplay_catalog.h"
/* Nonzero only when a real invite route is linked; off, fitting rows stay disabled. */
int crossplay_route_available(void);
/* Menu thread, from menu_directory_join. The row is a copy, the list is already
 * released. 0 = join under way, as mp_lobby_open; nonzero = stays on the list. */
int crossplay_route_join(void *menu, const crossplay_row_t *);
#endif
