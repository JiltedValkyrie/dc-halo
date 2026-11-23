/* See crossplay_limits.h. Today's values are the one profile that has native
 * gameplay code: two slots, Slayer, Blood Gulch or Hang Em High, network version 42.
 * A Blood Gulch host with vehicles on is listed, then refused at admission.
 * Player hosts and dedicated servers alike: a dedicated v42 server admits a broadband
 * console the same way (the official pin only marks which row is ours).
 * Broadband also joins network version 41 (stock OpenCE): the same profile, the host sends the legacy forms the compact ones are rebuilt into, and 43 and 44 (Chupathingy's Delta layouts,
 * opence_session.h OPENCE_SESSION_NETWORK_DELTA_*; the newest OpenCE release is 44): the legacy forms again behind a 12 byte header, a 352 byte join request and 13,200 byte settings.
 * A modem stays at 42 (the compact forms are what fit its line). */
#include "crossplay_limits.h"
#include "opence_players.h"
/* Broadband: the most players a native match holds (opence_players.h): 16, EXPERIMENTAL since 2026-11-19 (her order); 8 is what the 2026-11-10 Flycast sweep (ceiling.md) covered.
 * A modem is held to CROSSPLAY_MODEM_MAX_PLAYERS by the list (crossplay_modem_limits.h) and to OPENCE_XP_MODEM_PLAYERS by its session. */
#define CROSSPLAY_BROADBAND_PLAYERS OPENCE_XP_PLAYERS

static const char *const maps[] = { "bloodgulch", "hangemhigh" };
static const crossplay_limits_t table = {
    42, CROSSPLAY_BROADBAND_PLAYERS, 1, CROSSPLAY_MODE_BIT(2), maps, sizeof maps / sizeof maps[0], 41, 43, 44
};
const crossplay_limits_t *crossplay_limits(void) { return &table; }
