/* MULTIPLAYER vehicles: which of a map's vehicle placements a match places (F15.v, b3 item 13; Lead 2026-11-03: bake every placement, the runtime places the variant's
 * set). MP ELF only (level.c vehicle_models_load / vehicles_reconcile through MP_VEH_OK). Pure, host tested by tests/mp_vehicles_test.c. OpenCE, CONFIRMED:
 * - objects/object_types.c:1180-1240 object_types_place_all: a vehicle placement is made only when game_engine_vehicle_placement_allowed says so (the Custom Edition
 *   placement flags, port/linux/game/custom_edition_objects.c:113-120, apply to CE cache tags only: the Xbox maps never read them).
 * - game/game_engine.c:7819-7850 game_engine_vehicle_placement_allowed: the set of the placement's side (one set for both in every built-in variant, :4160-4161);
 *   _game_engine_vehicles_default: every type up to the scorpion (and an unknown one); none: nothing; warthog / ghost / tank: that type alone
 *   (set - _game_engine_vehicles_warthog == type); a type the sets do not know (NONE) stands in every set but none.
 * - :7548-7588 game_engine_variant_vehicle_type: the matg multiplayer vehicles (0 warthog, 1 ghost, 2 scorpion), else by the tag name (rwarthog / rocket, banshee,
 *   turret, warthog, ghost, scorpion, in that order). ADAPTATION: the name rule only (the matg block is not baked); on the CE maps the two agree
 *   (vehicles\warthog\warthog, vehicles\ghost\ghost_mp, vehicles\scorpion\scorpion_mp; matg multiplayer vehicles the same three, ISO 2026-11-03).
 * -:6058 /:6094: Slayer and Team Slayer's built-in vehicle set is the warthog. DEPARTURE (2026-11-05, F-NET-VEH-ALL): mp_type_variant makes it the Default set, all 8 placements on Blood Gulch and Sidewinder. */
#ifndef DCE_MP_VEHICLES_H
#define DCE_MP_VEHICLES_H

#include <string.h>
#include "mp_engine.h"   /* #185: mp_match_game_type, MP_GT_* */

/* game/game_engine.h:207-215 _variant_vehicle_* */
enum { MP_VEH_WARTHOG = 0, MP_VEH_GHOST, MP_VEH_SCORPION, MP_VEH_ROCKET_WARTHOG, MP_VEH_BANSHEE, MP_VEH_GUN_TURRET, MP_VEH_TYPES };
#define MP_VEH_NONE (-1)
/* game/game_engine.c:699-707 enum game_engine_vehicles */
enum { MP_VEH_SET_DEFAULT = 0, MP_VEH_SET_NONE, MP_VEH_SET_WARTHOG, MP_VEH_SET_GHOST, MP_VEH_SET_TANK, MP_VEH_SETS };

/* game_engine.c:7774-7789: the type by the vehicle tag's name, MP_VEH_NONE. */
static inline int mp_vehicle_type_of_name(const char *name) {
    if (!name) return MP_VEH_NONE;
    if (strstr(name, "rwarthog") || strstr(name, "rocket")) return MP_VEH_ROCKET_WARTHOG;
    if (strstr(name, "banshee")) return MP_VEH_BANSHEE;
    if (strstr(name, "turret")) return MP_VEH_GUN_TURRET;
    if (strstr(name, "warthog")) return MP_VEH_WARTHOG;
    if (strstr(name, "ghost")) return MP_VEH_GHOST;
    if (strstr(name, "scorpion")) return MP_VEH_SCORPION;
    if (strstr(name, "wraith")) return MP_VEH_SCORPION;   /* DEPARTURE (2026-12-11, F-MMP-WRAITH): OpenCE's MP sets have no Wraith; a hosted Halo 2 map's Wraith (Terminal) is a tank with the tank */
    return MP_VEH_NONE;
}

/* game_engine.c:7837-7850 for a built-in set (not PC, not custom counts): 1 placed. */
static inline int mp_vehicle_placement_allowed(int set, int type) {
    /* DEPARTURE (2026-12-11, F-MMP-BANSHEE): the Default set also places a Banshee. OpenCE's Default stops at the scorpion; no CE host places a Banshee, so only a hosted
     * Halo 2 map's Banshee spawn (Containment) meets this, as its own Default set has it. */
    if (set == MP_VEH_SET_DEFAULT) return type == MP_VEH_NONE || type <= MP_VEH_SCORPION || type == MP_VEH_BANSHEE;
    if (type == MP_VEH_NONE) return set != MP_VEH_SET_NONE;
    return set != MP_VEH_SET_NONE && set - MP_VEH_SET_WARTHOG == type;
}

/* The set rule for one match. DEPARTURE: on a hosted Halo 2 arena the Default set also places
 * the gun turret, as Halo 2's own Default set does. A Halo CE map keeps OpenCE's Default set
 * (game_engine.c:7837-7838), which has no turret. On a Halo PC exclusive map (rows 34-39),
 * the Default set also places rwarthog, banshee_mp, and c gun turret_mp as Halo PC retail does. */
static inline int mp_vehicle_arena_allowed(int set, int type, int h2_arena) {
    const int arena_turret = h2_arena && set == MP_VEH_SET_DEFAULT;
    if (arena_turret && type == MP_VEH_GUN_TURRET)
        return 1;
    return mp_vehicle_placement_allowed(set, type);
}
static inline int mp_vehicle_pc_allowed(int set, int type, int h2_arena, int pc_map) {
    if (pc_map && set == MP_VEH_SET_DEFAULT)
        return type == MP_VEH_NONE || type < MP_VEH_TYPES;
    return mp_vehicle_arena_allowed(set, type, h2_arena);
}

/* #185: a Halo 2 hosted spawn's game type (placement flags bits 8..11, export_vehicles_h2.py; 0 on every CE map: no test) against the match's, by OpenCE's
 * match_game_type (game_engine.c:3670, mp_engine.h mp_match_game_type): Zanzibar's CTF-only Ghost stands in CTF only, its Warthog and a Ghost in every game but CTF. */
static inline int mp_vehicle_game_type_ok(unsigned flags, int type) {
    const int16_t gt = (int16_t)(flags >> 8 & 15u);
    return !gt || mp_match_game_type(type, 1, &gt);
}

/* game_engine.c:6226 (Slayer), :6094 (Team Slayer): the built-in variants' set. */
static inline int mp_vehicle_set_slayer(int teams) { (void)teams; return MP_VEH_SET_WARTHOG; }

#endif
