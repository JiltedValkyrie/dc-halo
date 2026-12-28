/* MULTIPLAYER bots: a gun row (mp_bot_gun_t, src/mp_bot_gun.h) filled from weapons.bin (B7; docs/archive/multiplayer/MP_PORT_PLAN.md; tracker F15). Pure (the
 * weapon.h record types only, no KOS), host tested by tests/mp_bot_gun_test.c. DEPARTURE, no OpenCE source (no bots); the numbers it reads are the player's:
 *   - rate (HYPOTHESIS, Senior 2026-11-03): the trigger's SUSTAINED rate, rof_final (the AR ramps rof_initial -> rof_final, weapons.c trigger_update; a bot holds the trigger, so it fires at the
 *     end of the ramp; a trigger with rof_final 0 takes rof_initial). Senior 2026-11-03.
 *   - automatic: not WPN_TRIGGER_LATCHED (items/weapon_definitions.h:52 _weapon_trigger_latched_bit; items/weapons.c:1984: a latched trigger of a player's
 *     weapon fires again only after a release, mp_bot_trigger's press / let go).
 *   - magazine: rounds_loaded_maximum; reload: the reload-while-empty animation length - 1 ticks (weapon.c start_reload, weapons.c:1750 / :1351), 67 - 1
 *     when it has none (the pistol's); the shotgun (wpn_def_t type 1) reloads one shell a cycle (weapons.c:1531-1578): per_round, the same ticks a shell (HYPOTHESIS: the shell cycle
 *     length read as the reload-empty animation's; Senior 2026-11-03).
 *   - heat_per_round, charging_ticks, zoom_levels: mp_bot_gun_class's refusals (heat, charge, the sniper's two zoom levels); #230: the plasma guns' heat and battery
 *     in thousandths (heat_per_round, heat_overheated, heat_recovery, heat_loss_per_second / 30 a tick; age_per_round a shot of a gun with no magazine).
 *   - projectiles_per_shot pellets are fire_as_actor's (level.c), one round a shot (rounds_per_shot as the trigger says). */
#ifndef MP_BOT_FILL_H
#define MP_BOT_FILL_H

#include <string.h>
#include "weapon.h"
#include "mp_bot_gun.h"
#include "dce_mem.h"

#define MP_BOT_FILL_SHOTGUN_TYPE 1   /* weapon_definitions.h weapon type shotgun (weapon.c WPN_TYPE_SHOTGUN) */

/* The class of a kind (WPN_* of weapon.h): rifle class the assault rifle and the needler (automatic, magazine), then pistol, rocket, shotgun, and (#169 S4) the
 * sniper; the plasma guns are refused by their own numbers anyway (heat). Each Halo 2 gun
 * takes the class of the Halo CE gun it plays like; the plasma pistol (a charge gun) stays
 * refused. */
static inline unsigned mp_bot_kind_class(unsigned kind) {
    switch (kind) {
    case WPN_RIFLE:
    case WPN_NEEDLER:
        return MP_GUN_RIFLE;
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
    case WPN_H2_SMG:
    case WPN_H2_BATTLE_RIFLE:
    case WPN_H2_CARBINE:
    case WPN_H2_NEEDLER:
        return MP_GUN_RIFLE;
    case WPN_H2_MAGNUM:
        return MP_GUN_PISTOL;
    case WPN_H2_SHOTGUN:
        return MP_GUN_SHOTGUN;
    case WPN_H2_SNIPER_RIFLE:
    case WPN_H2_BEAM_RIFLE:
        return MP_GUN_SNIPER;
    case WPN_H2_ROCKET_LAUNCHER:
        return MP_GUN_ROCKET;
    case WPN_H2_PLASMA_RIFLE:
        return MP_GUN_PLASMA;   /* #230: a heat gun */
#if WPN_PC_KINDS
    case WPN_PC_FLAMETHROWER:
        return MP_GUN_SHOTGUN;  /* close-range rush weapon */
    case WPN_PC_FUELROD:
        return MP_GUN_PLASMA;   /* heat/battery arc-splash weapon */
#endif
#endif
    case WPN_PISTOL: return MP_GUN_PISTOL;
    case WPN_ROCKET: return MP_GUN_ROCKET;
    case WPN_SHOTGUN: return MP_GUN_SHOTGUN;
    case WPN_SNIPER: return MP_GUN_SNIPER;   /* #169 S4: a far gun (mp_bot_inv.h) */
    case WPN_PLASMA_RIFLE: case WPN_PLASMA_PISTOL: return MP_GUN_PLASMA;   /* #230: the heat guns */
    case WPN_H2_ENERGY_SWORD:
        return MP_GUN_MELEE;
    default: return MP_GUN_REFUSED;
    }
}

/* The sword's row: a full battery (a landed blow spends MP_BOT_SWORD_HIT); its swing comes
 * from the melee row (mp_bot_gun_swing). */
static inline int mp_bot_gun_melee(mp_bot_gun_t *g, const wpn_def_t *d) {
    if (!d)
        return -1;
    g->cls = MP_GUN_MELEE;
    g->battery = 1;
    g->automatic = 1;
    g->magazine = MP_BOT_BATTERY;
    g->total_max = MP_BOT_BATTERY;
    g->rounds_per_shot = 1;
    return 0;
}

#if WPN_H2_KINDS
#define MP_BOT_FILL_TICKS_PER_SECOND 30.0f

/* A Halo 2 gun's rate of fire as a bot fires it, from its Halo 2 row: a burst gun's rounds
 * spread over the burst and the recovery after it; a gun whose trigger has no rate (the
 * Magnum) one round each recovery. Called once a match, at load. */
static inline void mp_bot_gun_h2(mp_bot_gun_t *g, const wpn_h2_t *h) {
    if (!h || !h->recovery_ticks)
        return;
    const float recovery = (float)h->recovery_ticks / MP_BOT_FILL_TICKS_PER_SECOND;
    if (h->fire_mode == WPN_H2_BURST && h->burst_shots > 1 && g->rate_of_fire > 0.0f) {
        const float shots = (float)h->burst_shots;
        g->rate_of_fire = shots / (shots / g->rate_of_fire + recovery);
    } else if (g->rate_of_fire <= 0.0f) {
        g->rate_of_fire = 1.0f / recovery;
    }
}
#endif

/* The sword's swing length, ticks: the melee clip less the quarter the player's swing cuts. */
static inline void mp_bot_gun_swing(mp_bot_gun_t *g, unsigned clip_ticks) {
    if (g->cls == MP_GUN_MELEE)
        g->reload_ticks = (int16_t)(clip_ticks - (clip_ticks >> 2));
}

/* One gun row from a weapon record and its first trigger (the one a bot pulls). 0 ok; -1 no record or trigger (the row is refused). */
static inline int mp_bot_gun_fill(mp_bot_gun_t *g, unsigned kind, const wpn_def_t *d, const wpn_trigger_def_t *t) {
    dce_memset(g, 0, sizeof(*g));
    if (mp_bot_kind_class(kind) == MP_GUN_MELEE)
        return mp_bot_gun_melee(g, d);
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
    if (g->cls == MP_GUN_PLASMA) {
        g->heat_m = (int16_t)(t->heat_per_round * 1000.0f + 0.5f);
        g->cool_m = (int16_t)(d->heat_loss_per_second * (1000.0f / 30.0f) + 0.5f);
        g->over_m = (int16_t)(d->heat_overheated > 0.0f ? d->heat_overheated * 1000.0f + 0.5f : MP_BOT_BATTERY);
        g->recover_m = (int16_t)(d->heat_recovery * 1000.0f + 0.5f);
        if (g->magazine <= 0) {
            g->battery = 1;
            g->magazine = g->total_max = MP_BOT_BATTERY;
            const int age = (int)(t->age_per_round * 1000.0f + 0.5f);
            g->rounds_per_shot = (int16_t)(age > 0 ? age : 1);
        }
    }
    return 0;
}

#endif
