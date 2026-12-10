/* MULTIPLAYER match maps (MP ELF only, disc 3; docs/archive/multiplayer/MP_PORT_PLAN.md S7; tracker F15). Included by map.c and the MP code only under
 * `#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER`; map.h stays as it is, so the campaign's translation units see the same lines (their text is compared
 * byte for byte, and header line numbers reach it).
 * The match maps follow the campaign's ids: MAP_MP_FIRST + i goes to map_info / map_select like a campaign map (a campaign loop over MAP_COUNT never
 * sees them). Blood Gulch and Hang 'Em High are CE multiplayer scenarios, known to OpenCE by their scenario names
 * (interface/ui_widget_game_data_input_functions.c:2456 hangemhigh = map string 5, :2476 bloodgulch = 9; the shown name is that ui string list's, S7 menus).
 * MIDSHIP is Halo 2's, hosted in hangemhigh's folder (DEPARTURE: tools/assets/mp_maps.py MP_H2_HOSTED; its BSP staged in the host's bsp/ by
 * tools/assets/stage_h2_arena.py). netgame / nav: the match's files in the folder (tools/assets/export_netgame*.py, mp_nav_bake.py). */
#ifndef DCE_MAP_MP_H
#define DCE_MAP_MP_H

#include "map.h"
#include <string.h>

#define MAP_MP_COUNT 21
#define MAP_MP_DEFAULT 9   /* BLOOD GULCH (Xbox list index 9): the MAP row's first value, the baked and tested map (Lead 2026-11-03) */
#define MAP_MP_FIRST MAP_COUNT
#define MAP_ALL_COUNT (MAP_COUNT + MAP_MP_COUNT)

typedef struct {
    map_info_t info;            /* id, title, disc 3, one BSP */
    const char *folder;         /* /cd/<folder> */
    const char *netgame, *nav;  /* the match's starts / items and the bot graph, in the folder */
    const char *vehicles;       /* the match's own vehicles table in the folder (a hosted Halo 2 map's placements), NULL: the folder's vehicles.bin */
} map_mp_t;

/* this map stands vehicles in a match (tools/assets/convert_vehicle_collision.py MP_VEHICLE_HULLS) */
static inline int map_mp_has_vehicles(const map_mp_t *m) { return m && (!strcmp(m->info.id, "bloodgulch") || !strcmp(m->info.id, "sidewinder") || !strcmp(m->info.id, "burial_mounds")); }
const map_mp_t *map_mp(unsigned map);   /* map: MAP_MP_FIRST + i; NULL for a campaign map or past the list */

#endif
