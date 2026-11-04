/* Remote human weapon state. OpenCE player_action.desired_weapon_index is an
 * inventory slot (player_control.c:698-727, units.c:11848-11857), not a tag kind.
 * Held fire/reload reach the same weapon.c machine as the local player; never
 * synthesize bot error, ammo, cooldown or charged-release state. Caller owns
 * authoritative shots, melee/grenade actions, pickups, sounds and replication. */
#ifndef DCE_MP_WEAPON_H
#define DCE_MP_WEAPON_H
#include <string.h>
#include "mp_loadout.h"
#include "net_input.h"

typedef struct {
    weapon_t weapon;
    uint8_t slot_kind[NET_INPUT_WEAPONS];
    int8_t zoom;
} mp_weapon_t;
_Static_assert(sizeof(weapon_t) == 500, "human weapon state budget");
_Static_assert(sizeof(mp_weapon_t) == 508, "human inventory/control budget");

/* The host owns this mapping. Pickups must replace the vacated inventory slot,
 * never reinterpret the guest's slot number as a weapon kind. */
static inline unsigned mp_weapon_spawn(mp_weapon_t *m, unsigned primary, unsigned secondary, uint32_t seed) {
    memset(m, 0, sizeof *m);
    memset(m->slot_kind, WPN_TYPES, sizeof m->slot_kind);
    m->zoom = NET_INPUT_NONE;
    const unsigned give[2] = {primary, secondary};
    for (unsigned i = 0; i < 2; i++) {
        const unsigned kind = give[i];
        const wpn_trigger_def_t *t = kind < WPN_TYPES ? weapon_trigger(kind, 0) : NULL;
        if (!t || weapon_def(kind)->tag == WPN_NONE || t->projectile_def == WPN_NO_PROJECTILE ||
                !weapon_projectile(t->projectile_def)) return 0;   /* weapon_init's default ownership is not asset validation */
    }
    const unsigned count = mp_loadout_give(&m->weapon, primary, secondary);
    if (weapon_has(&m->weapon, primary)) m->slot_kind[0] = (uint8_t)primary;
    if (secondary != primary && weapon_has(&m->weapon, secondary)) m->slot_kind[1] = (uint8_t)secondary;
    m->weapon.seed = seed ? seed : 1u;
    return count;
}

/* One host simulation tick; the same already-sampled action also drives motion.
 * Busy means the unit is throwing/otherwise unable to operate the weapon.
 * Secondary/grenade bits are not an immediate trigger-1 shot: weapon_update
 * emits FIRE2 itself when a charged weapon releases (weapons.c:3183-3204). */
static inline int mp_weapon_step(mp_weapon_t *m, const net_action_t *a, int busy,
        const float eye[3], const float dir[3]) {
    int changed = 0;
    if (!busy && a->weapon >= 0 && a->weapon < NET_INPUT_WEAPONS) {
        const unsigned kind = m->slot_kind[(unsigned)a->weapon];
        if (kind < WPN_TYPES) changed = weapon_select(&m->weapon, kind);
    }
    const wpn_def_t *d = weapon_def(m->weapon.kind);
    m->zoom = !changed && !busy && m->weapon.reload_t <= 0.0f && a->zoom >= 0 && a->zoom < d->zoom_levels
        ? a->zoom : NET_INPUT_NONE;
    const int ev = weapon_update(&m->weapon, 1.0f / 30.0f,
        !busy && (a->flags & NET_INPUT_FIRE), !busy && (a->flags & NET_INPUT_RELOAD), eye, dir);
    if (ev & WPN_EV_RELOAD) m->zoom = NET_INPUT_NONE;
    return ev;
}
#endif
