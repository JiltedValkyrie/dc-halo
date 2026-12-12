/* MULTIPLAYER bots: the item list their brain reads (mp_bot_world_t.item, src/mp_bot.h mp_item_t) and their persona row (F15.r wiring). Pure (weapon.h record
 * types, no KOS), host tested by tests/mp_bot_items_test.c. DEPARTURE (no bots in OpenCE); the items are OpenCE's netgame spots (mp_items.h,
 * game_engine.c:9045 game_engine_update_item_spawn), the classes the weapons.bin item record's (export_weapons.py: health pack, over shield, grenade,
 * weapon, ammo, camo powerup).
 *   - kind: MP_ITEM_HEALTH a health pack; MP_ITEM_POWER the rocket launcher, the sniper rifle, the over shield, the active camouflage (Lead 2026-11-03, the only item a bot takes: F15.camo;
 *     the power weapons Scholar's MP_BOT_PERSONALITIES.md names, timed 90 / 120 / 60 / 180 s on Blood Gulch); MP_ITEM_WEAPON the other weapons, grenades, ammo.
 *   - value (HYPOTHESIS, the brain weighs it against distance and the persona's weapon_pref): power MP_BOT_ITEM_POWER_VALUE, a weapon MP_BOT_ITEM_WEAPON_VALUE,
 *     a health pack 0 for the roam (the retreat looks for health packs by kind, mp_bot_retreat), grenades and ammo 0 (the bots throw none, their rifle's
 *     rounds are the level's); a gate (want_weapons) puts every weapon and power value at 0.
 *   - respawn_tick: a taken spot comes back at its next period tick (mp_item_spot_due: game_time % period == 0).
 *   - persona: the bot's name row (mp_hud.h mp_hud_bot_names, the same 14 rows as mp_bot_persona_row: Zealot .. Grunt; #169 S0 draws 7 a match). */
#ifndef MP_BOT_ITEMS_H
#define MP_BOT_ITEMS_H

#include <stdint.h>
#include <sh4zam/shz_sh4zam.h>
#include <string.h>
#include "weapon.h"
#include "mp_bot.h"
#include "mp_bot_fill.h"   /* mp_bot_kind_class: the refused guns */
#include "dce_mem.h"

#define MP_BOT_ITEM_POWER_VALUE 200u
#define MP_BOT_ITEM_WEAPON_VALUE 80u
#define MP_BOT_ITEM_FLIP_VALUE 120u   /* #207 (a bot feature; the value a HYPOTHESIS): a vehicle to flip, above a weapon, below a power item */
#define MP_BOT_ITEM_RIDE_VALUE 100u   /* #209 (a bot feature; HYPOTHESIS): a vehicle to board, above a weapon, below a flip (mp_bot.h: none past MP_BOT_RIDE_FAR_WU) */
#define MP_BOT_FLIP_ROWS 16           /* #207: vehicle slots 0..15 can be a flip row (an MP map places up to 8 on Blood Gulch) */

/* The bot row of a weapons.bin item record (NULL: an item this map has no record of, value 0) at pos; present 1 lying there; period the spot's ticks. */
static inline void mp_bot_item_row(mp_item_t *out, const wpn_item_t *wi, const float pos[3], int present, int32_t period, int32_t tick, int want_weapons) {
    dce_memset(out, 0, sizeof(*out));
    dce_memcpy(out->pos, pos, sizeof(out->pos));
    out->kind = MP_ITEM_WEAPON;
    out->wpn = MP_PREF_NONE;
    out->present = (uint8_t)(present != 0);
    if (wi) {
        switch (wi->kind) {
        case WPN_ITEM_HEALTH: out->kind = MP_ITEM_HEALTH; break;
        case WPN_ITEM_SHIELD: case WPN_ITEM_POWERUP: out->kind = MP_ITEM_POWER; out->value = MP_BOT_ITEM_POWER_VALUE; break;
        case WPN_ITEM_WEAPON:
            out->wpn = wi->weapon_kind < WPN_TYPES ? wi->weapon_kind : MP_PREF_NONE;
            {
                const unsigned ce = mp_bot_kind_ce(wi->weapon_kind);
                const int power = ce == WPN_ROCKET || ce == WPN_SNIPER;
                out->kind = power ? MP_ITEM_POWER : MP_ITEM_WEAPON;
            }
            out->value = out->kind == MP_ITEM_POWER ? MP_BOT_ITEM_POWER_VALUE : MP_BOT_ITEM_WEAPON_VALUE;
            if (out->wpn == MP_PREF_NONE || mp_bot_kind_class(out->wpn) == MP_GUN_REFUSED) out->value = 0;   /* F-MP-BOT-TAKE: a gun the bot refuses (plasma) is no goal and never taken;
                                                                                                                * #169 S4: the sniper is a power item, wanted only by a persona that prefers it (mp_bot.h mp_bot_gun_ok) */
            break;
        case WPN_ITEM_AMMO:   /* F-MP-BOT-AMMO: wanted by a bot that is low on that gun (mp_bot_ammo_wanted), 0 otherwise */
            out->kind = MP_ITEM_AMMO;
            out->wpn = wi->weapon_kind < WPN_TYPES ? wi->weapon_kind : MP_PREF_NONE;
            break;
        default: break;   /* grenade: 0 */
        }
    }
    if (!want_weapons && out->kind != MP_ITEM_HEALTH) out->value = 0;
    if (!present && period > 0 && tick >= 0) out->respawn_tick = (tick / period + 1) * period;   /* the next tick with game_time % period == 0 */
}

/* F15.camo: the item record is the active camouflage (equipment powerup type 3, level.c populate_pickups). The only item a bot takes: players.c:3919 player_handle_powerup
 * starts the 45 s camouflage timer on the body, the spot is used up (players.c:4556-4571 object_delete). The rest stay the brain's mask (Lead ruling B 2026-11-03). */
static inline int mp_bot_item_is_camo(const wpn_item_t *wi) { return wi && wi->kind == WPN_ITEM_POWERUP && wi->powerup == 3; }

/* F15.camo: a bot standing at `feet` touches the item at `pos`: mp_bot_items_touch's test (MP_BOT_NODE_WU in 2D, within MP_BOT_EYE_WU in height). */
static inline int mp_bot_item_reach(const float feet[3], const float pos[3]) {
    const float dx = pos[0] - feet[0], dy = pos[1] - feet[1], dz = pos[2] - feet[2];
    return shz_fabsf(dz) <= MP_BOT_EYE_WU && shz_vec2_magnitude_sqr(shz_vec2_init(dx, dy)) <= MP_BOT_NODE_WU * MP_BOT_NODE_WU;
}

/* The persona of the bot named `name`: its row in names[count] (mp_hud_bot_names), MP_PERSONA_NONE when it is none of them. */
static inline uint8_t mp_bot_persona_of(const char *name, const char *const *names, unsigned count) {
    for (unsigned k = 0; name && k < count && k < MP_PERSONA_COUNT; k++)
        if (names[k] && !strcmp(name, names[k])) return (uint8_t)k;
    return (uint8_t)MP_PERSONA_NONE;
}

#endif
