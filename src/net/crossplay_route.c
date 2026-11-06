/* No invite route yet; see crossplay_route.h. */
#include "crossplay_route.h"
int crossplay_route_available(void) { return 0; }
int crossplay_route_join(void *m, const crossplay_row_t *row) { (void)m; (void)row; return -1; }
