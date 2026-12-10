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
_Static_assert(sizeof(weapon_t) == 500 + sizeof(weapon_slot_t) * WPN_H2_KINDS, "human weapon state budget (a slot more for each Halo 2 kind)");
_Static_assert(sizeof(mp_weapon_t) == 508 + sizeof(weapon_slot_t) * WPN_H2_KINDS, "human inventory/control budget");
enum { MP_WEAPON_MELEE_BEGIN = 1 << 16, MP_WEAPON_MELEE_HIT = 1 << 17, MP_WEAPON_MELEE_SOUND = 1 << 18 };

/* Retain inventory identities when the local host swaps/picks up weapons.
 * The single-player weapon table is indexed by kind, not inventory slot.
 * Empty slots are filled without renumbering surviving weapons. */
static inline void mp_weapon_slots_sync(uint8_t slots[NET_INPUT_WEAPONS], const weapon_t *w) {
    unsigned seen = 0;
    for (unsigned i = 0; i < NET_INPUT_WEAPONS; i++) {
        const unsigned k = slots[i];
        if (k >= WPN_TYPES || !w->slots[k].owned || (seen & (1u << k))) slots[i] = WPN_TYPES;
        else seen |= 1u << k;
    }
    for (unsigned k = 0; k < WPN_TYPES; k++) if (w->slots[k].owned && !(seen & (1u << k))) {
        for (unsigned i = 0; i < NET_INPUT_WEAPONS; i++) if (slots[i] == WPN_TYPES) {
            slots[i] = (uint8_t)k; seen |= 1u << k; break;
        }
    }
}

static inline int8_t mp_weapon_selected_slot(const uint8_t slots[NET_INPUT_WEAPONS], const weapon_t *w) {
    if (w->kind < WPN_TYPES && w->slots[w->kind].owned)
        for (unsigned i = 0; i < NET_INPUT_WEAPONS; i++) if (slots[i] == w->kind) return (int8_t)i;
    return NET_INPUT_NONE;
}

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
    const int swinging = weapon_melee_busy(&m->weapon);
    busy = busy || swinging;
    int changed = 0;
    if (!busy && a->weapon >= 0 && a->weapon < NET_INPUT_WEAPONS) {
        const unsigned kind = m->slot_kind[(unsigned)a->weapon];
        if (kind < WPN_TYPES) changed = weapon_select(&m->weapon, kind);
    }
    const wpn_def_t *d = weapon_def(m->weapon.kind);
    m->zoom = !changed && !busy && m->weapon.reload_t <= 0.0f && a->zoom >= 0 && a->zoom < d->zoom_levels
        ? a->zoom : NET_INPUT_NONE;
    /* bipeds.c biped_update: start OR advance, never both on the start tick.
     * A recovered short press is already in flags. A held flag can start the
     * next swing after recovery, exactly as the unit control bit does. */
    int ev = 0;
    if (!swinging && (a->flags & NET_INPUT_MELEE) && weapon_melee_begin(&m->weapon, m->zoom >= 0))
        ev |= MP_WEAPON_MELEE_BEGIN;
    busy = busy || weapon_melee_busy(&m->weapon);
    ev |= weapon_update(&m->weapon, 1.0f / 30.0f,
        !busy && (a->flags & NET_INPUT_FIRE), !busy && (a->flags & NET_INPUT_RELOAD), eye, dir);
    if (ev & WPN_EV_RELOAD) m->zoom = NET_INPUT_NONE;
    if (swinging) {
        const int melee = weapon_melee_update(&m->weapon, 1.0f / 30.0f);
        if (melee & WPN_MELEE_HIT) ev |= MP_WEAPON_MELEE_HIT;
        if (melee & WPN_MELEE_SOUND) ev |= MP_WEAPON_MELEE_SOUND;
    }
    return ev;
}
#endif
