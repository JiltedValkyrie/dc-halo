/* MULTIPLAYER bots: the item list their brain reads (mp_bot_world_t.item, src/mp_bot.h mp_item_t) and their persona row (F15.r wiring). Pure (weapon.h record
 * types, no KOS), host tested by tests/mp_bot_items_test.c. DEPARTURE (no bots in OpenCE); the items are OpenCE's netgame spots (mp_items.h,
 * game_engine.c:8832 game_engine_update_item_spawn), the classes the weapons.bin item record's (export_weapons.py: health pack, over shield, grenade,
 * weapon, ammo, camo powerup).
 *   - kind: MP_ITEM_HEALTH a health pack; MP_ITEM_POWER the rocket launcher, the sniper rifle, the over shield, the active camouflage (Lead 2026-11-03;
 *     the power weapons Scholar's MP_BOT_PERSONALITIES.md names, timed 90 / 120 / 60 / 180 s on Blood Gulch); MP_ITEM_WEAPON the other weapons, grenades, ammo.
 *   - value (HYPOTHESIS, the brain weighs it against distance and the persona's weapon_pref): power MP_BOT_ITEM_POWER_VALUE, a weapon MP_BOT_ITEM_WEAPON_VALUE,
 *     a health pack 0 for the roam (the retreat looks for health packs by kind, mp_bot_retreat), grenades and ammo 0 (the bots throw none, their rifle's
 *     rounds are the level's); a gate (want_weapons) puts every weapon and power value at 0.
 *   - respawn_tick: a taken spot comes back at its next period tick (mp_item_spot_due: game_time % period == 0).
 *   - persona: the bot's name row (mp_hud.h mp_hud_bot_names, the same seven rows as mp_bot_persona_row: Zealot .. Tango). */
#ifndef MP_BOT_ITEMS_H
#define MP_BOT_ITEMS_H

#include <stdint.h>
#include <string.h>
#include "weapon.h"
#include "mp_bot.h"

#define MP_BOT_ITEM_POWER_VALUE 200u
#define MP_BOT_ITEM_WEAPON_VALUE 80u

/* The bot row of a weapons.bin item record (NULL: an item this map has no record of, value 0) at pos; present 1 lying there; period the spot's ticks. */
static inline void mp_bot_item_row(mp_item_t *out, const wpn_item_t *wi, const float pos[3], int present, int32_t period, int32_t tick, int want_weapons) {
    memset(out, 0, sizeof(*out));
    memcpy(out->pos, pos, sizeof(out->pos));
    out->kind = MP_ITEM_WEAPON;
    out->wpn = MP_PREF_NONE;
    out->present = (uint8_t)(present != 0);
    if (wi) {
        switch (wi->kind) {
        case WPN_ITEM_HEALTH: out->kind = MP_ITEM_HEALTH; break;
        case WPN_ITEM_SHIELD: case WPN_ITEM_POWERUP: out->kind = MP_ITEM_POWER; out->value = MP_BOT_ITEM_POWER_VALUE; break;
        case WPN_ITEM_WEAPON:
            out->wpn = wi->weapon_kind < WPN_TYPES ? wi->weapon_kind : MP_PREF_NONE;
            out->kind = wi->weapon_kind == WPN_ROCKET || wi->weapon_kind == WPN_SNIPER ? MP_ITEM_POWER : MP_ITEM_WEAPON;
            out->value = out->kind == MP_ITEM_POWER ? MP_BOT_ITEM_POWER_VALUE : MP_BOT_ITEM_WEAPON_VALUE;
            break;
        default: break;   /* grenade, ammo: 0 */
        }
    }
    if (!want_weapons && out->kind != MP_ITEM_HEALTH) out->value = 0;
    if (!present && period > 0 && tick >= 0) out->respawn_tick = (tick / period + 1) * period;   /* the next tick with game_time % period == 0 */
}

/* The persona of the bot named `name`: its row in names[count] (mp_hud_bot_names), MP_PERSONA_NONE when it is none of them. */
static inline uint8_t mp_bot_persona_of(const char *name, const char *const *names, unsigned count) {
    for (unsigned k = 0; name && k < count && k < MP_PERSONA_COUNT; k++)
        if (names[k] && !strcmp(name, names[k])) return (uint8_t)k;
    return (uint8_t)MP_PERSONA_NONE;
}

#endif
