/* See crossplay_limits.h. Today's values: two slots, every mode, every stock map this disc ships, network version 42.
 * A Blood Gulch host with vehicles on is listed, then refused at admission.
 * Player hosts and dedicated servers alike: a dedicated v42 server admits a broadband
 * console the same way (the official pin only marks which row is ours).
 * Broadband also joins network version 41 (stock OpenCE): the same profile, the host sends the legacy forms the compact ones are rebuilt into, and 43 and 44 (Chupathingy's Delta layouts,
 * opence_session.h OPENCE_SESSION_NETWORK_DELTA_*; the newest OpenCE release is 44): the legacy forms again behind a 12 byte header, a 352 byte join request and 13,200 byte settings.
 * A modem stays at 42 (the compact forms are what fit its line) and Slayer only (crossplay_modem_limits.h).
 * DEPARTURE (decision 2026-12-10, #538): the maps and modes offered are our own table, not the Delta spec's. The maps are the join's stock map table
 * (opence_stock_maps.inc, generated from tools/assets/mp_maps.py over the disc's maps), so a map added there is offered with no second list. Every mode
 * is listed; admission (opence_content.c) still refuses settings the native match cannot play. */
#include "crossplay_limits.h"
#include "opence_players.h"
#include "opence_content.h"
#include "../dce_mem.h"
/* Broadband: the most players a native match holds (opence_players.h): 16, EXPERIMENTAL since 2026-11-19 ; 8 is what the 2026-11-10 Flycast sweep (ceiling.md) covered.
 * A modem is held to CROSSPLAY_MODEM_MAX_PLAYERS by the list (crossplay_modem_limits.h) and to OPENCE_XP_MODEM_PLAYERS by its session. */
#define CROSSPLAY_BROADBAND_PLAYERS OPENCE_XP_PLAYERS
#define CROSSPLAY_ALL_MODES (CROSSPLAY_MODE_BIT(1) | CROSSPLAY_MODE_BIT(2) | CROSSPLAY_MODE_BIT(3) | CROSSPLAY_MODE_BIT(4) | CROSSPLAY_MODE_BIT(5))

static const crossplay_limits_t table = {
    42, CROSSPLAY_BROADBAND_PLAYERS, 1, CROSSPLAY_ALL_MODES, 41, 43, 44
};
const crossplay_limits_t *crossplay_limits(void) { return &table; }
/* The list readers keep the last part of a path ("levels\test\bloodgulch\bloodgulch" -> "bloodgulch"); servers differ in case. A variant name
 * (bloodgulch_all_vehicles, hangemhigh@cex) is another map and stays refused. */
int crossplay_limits_map(const char *leaf) {
    for (unsigned i = 0; leaf && i < OPENCE_STOCK_MAPS; i++) {
        const char *a = leaf, *b = opence_content_stock_map(i)->folder;
        while (*a && (*a | 0x20) == *b) a++, b++;   /* the folders are lower case letters only */
        if (!*a && !*b) return 1;
#if DCE_XP_PC_MAPS
        /* @pc trial (test images only): a Halo PC retail host lists its stock map as "<folder>.pc" or "<folder>@pc" (opence_content.c pc_map) */
        if (!*b && (*a == '.' || *a == '@') && (a[1] | 0x20) == 'p' && (a[2] | 0x20) == 'c' && !a[3]) return 1;
#endif
    }
    return 0;
}
