/* See crossplay_limits.h. Today's values are the one profile that has native
 * gameplay code: two slots, Slayer, Blood Gulch or Hang Em High, network version 42.
 * A Blood Gulch host with vehicles on is listed, then refused at admission.
 * Player hosts and dedicated servers alike: a dedicated v42 server admits a broadband
 * console the same way (the official pin only marks which row is ours). */
#include "crossplay_limits.h"

static const char *const maps[] = { "bloodgulch", "hangemhigh" };
static const crossplay_limits_t table = {
    42, 2, 1, CROSSPLAY_MODE_BIT(2), maps, sizeof maps / sizeof maps[0]
};
const crossplay_limits_t *crossplay_limits(void) { return &table; }
