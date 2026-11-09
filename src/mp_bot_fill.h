/* MULTIPLAYER bots: a gun row (mp_bot_gun_t, src/mp_bot_gun.h) filled from weapons.bin (B7; docs/archive/multiplayer/MP_PORT_PLAN.md; tracker F15). Pure (the
 * weapon.h record types only, no KOS), host tested by tests/mp_bot_gun_test.c. DEPARTURE, no OpenCE source (no bots); the numbers it reads are the player's:
 *   - rate (HYPOTHESIS, Senior 2026-11-03): the trigger's SUSTAINED rate, rof_final (the AR ramps rof_initial -> rof_final, weapons.c trigger_update; a bot holds the trigger, so it fires at the
 *     end of the ramp; a trigger with rof_final 0 takes rof_initial). Senior 2026-11-03.
 *   - automatic: not WPN_TRIGGER_LATCHED (items/weapon_definitions.h:52 _weapon_trigger_latched_bit; items/weapons.c:1984: a latched trigger of a player's
 *     weapon fires again only after a release, mp_bot_trigger's press / let go).
 *   - magazine: rounds_loaded_maximum; reload: the reload-while-empty animation length - 1 ticks (weapon.c start_reload, weapons.c:1750 / :1351), 67 - 1
 *     when it has none (the pistol's); the shotgun (wpn_def_t type 1) reloads one shell a cycle (weapons.c:1531-1578): per_round, the same ticks a shell (HYPOTHESIS: the shell cycle
 *     length read as the reload-empty animation's; Senior 2026-11-03).
 *   - heat_per_round, charging_ticks, zoom_levels: mp_bot_gun_class's refusals (heat, charge, the sniper's two zoom levels).
 *   - projectiles_per_shot pellets are fire_as_actor's (level.c), one round a shot (rounds_per_shot as the trigger says). */
#ifndef MP_BOT_FILL_H
#define MP_BOT_FILL_H

#include <string.h>
#include "weapon.h"
#include "mp_bot_gun.h"

#define MP_BOT_FILL_SHOTGUN_TYPE 1   /* weapon_definitions.h weapon type shotgun (weapon.c WPN_TYPE_SHOTGUN) */

/* The class of a kind (WPN_* of weapon.h): rifle class the assault rifle and the needler (automatic, magazine), then pistol, rocket, shotgun, and (#169 S4) the
 * sniper; the plasma guns are refused by their own numbers anyway (heat). */
static inline unsigned mp_bot_kind_class(unsigned kind) {
    switch (kind) {
    case WPN_RIFLE: case WPN_NEEDLER: return MP_GUN_RIFLE;
    case WPN_PISTOL: return MP_GUN_PISTOL;
    case WPN_ROCKET: return MP_GUN_ROCKET;
    case WPN_SHOTGUN: return MP_GUN_SHOTGUN;
    case WPN_SNIPER: return MP_GUN_SNIPER;   /* #169 S4: a far gun (mp_bot_inv.h) */
    default: return MP_GUN_REFUSED;
    }
}

/* One gun row from a weapon record and its first trigger (the one a bot pulls). 0 ok; -1 no record or trigger (the row is refused). */
static inline int mp_bot_gun_fill(mp_bot_gun_t *g, unsigned kind, const wpn_def_t *d, const wpn_trigger_def_t *t) {
    memset(g, 0, sizeof(*g));
    if (!d || !t) return -1;
    g->rate_of_fire = t->rof_final > 0.0f ? t->rof_final : t->rof_initial;
    g->heat_per_round = t->heat_per_round;
    g->charging_ticks = t->charging_ticks;
    g->zoom_levels = d->zoom_levels;
    g->automatic = (uint8_t)!(t->flags & WPN_TRIGGER_LATCHED);
    g->magazine = d->rounds_loaded_maximum;
    g->total_max = d->rounds_total_maximum;
    g->rounds_per_shot = (int16_t)(t->rounds_per_shot > 0 ? t->rounds_per_shot : 1);
    const int ticks = d->fp_ticks[WFP_RELOAD_EMPTY] > 1 ? d->fp_ticks[WFP_RELOAD_EMPTY] : 67;
    g->reload_ticks = (int16_t)(ticks - 1);
    g->per_round = (uint8_t)(d->type == MP_BOT_FILL_SHOTGUN_TYPE);
    g->cls = (uint8_t)mp_bot_kind_class(kind);
    return 0;
}

#endif
