/* A selected row to the invite route. See crossplay_route.h. */
#include "crossplay_route.h"
#include "../dce_mem.h"
int menu_net_join_invite(void *menu, const char *invite);
int crossplay_route_available(void) { return 1; }
int crossplay_route_join(void *m, const crossplay_row_t *row) { return row ? menu_net_join_invite(m, row->invite) : -1; }
