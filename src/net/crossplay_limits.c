/* See crossplay_limits.h. Today's values are the one profile that has native
 * gameplay code: two slots, Slayer, Blood Gulch, player host, network version 41. */
#include "crossplay_limits.h"

static const char *const maps[] = { "bloodgulch" };
static const crossplay_limits_t table = {
    41, 2, 0, CROSSPLAY_MODE_BIT(2), maps, sizeof maps / sizeof maps[0]
};
const crossplay_limits_t *crossplay_limits(void) { return &table; }
