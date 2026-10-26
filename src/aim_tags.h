/* Aim tags of the player's weapons and the globals player control block, read from /cd/a10/tags.pak (aim.h). */
#ifndef HALO_AIM_TAGS_H
#define HALO_AIM_TAGS_H

#include "aim.h"

/* Loads on first use, every weapon of weapons.bin by tag index (load weapons.bin first). Returns 0 when ready; the getters then
 * never return NULL for WPN_PISTOL / WPN_RIFLE, and return NULL for a weapon whose tag is absent. */
int aim_tags_load(void);
/* weapon_kind < WPN_TYPES: a carried weapon; WPN_TYPES..: a vehicle weapon record (weapons.bin v6, weapon_def_any), its weap tag's aim assist block too
 * (aim_line.h: the player gunner's shot, aim_assist.c:563 unit_get_aim_assist_parameters of the aiming unit = the vehicle). */
const aim_weapon_t *aim_tags_weapon(unsigned weapon_kind);
const aim_control_t *aim_tags_control(void);
void aim_tags_reset(void);   /* a map change: the next load reads the new map's tags */

#endif
