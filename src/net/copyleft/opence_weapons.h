/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* Native four-slot weapon OBJECT identity over the shared weapon.c machine.
 * OpenCE source/units/units.c:5778,7675; source/items/weapons.c:667,2186;
 * port/linux/game/network_objects.c:3040-3179. All weapons.bin kinds. */
#ifndef DCE_OPENCE_WEAPONS_H
#define DCE_OPENCE_WEAPONS_H
#include "opence_authority.h"
#include "../../weapon.h"

typedef struct {
    weapon_machine_t machine;
    int32_t id, fired_tick, used_tick;
    uint32_t generation;
} opence_weapon_slot_t;
typedef struct {
    opence_weapon_slot_t slot[4];
    int32_t unit;
    uint32_t generation;
    int8_t current, desired;
    uint8_t reserved[2];
} opence_weapons_t;

/* Read/write the ACTUAL constructed object sidecar, checked by full ID and
 * generation. write=0 imports ADD; write=1 exports DROP. Return1 or failure.
 * No construction, replacement, network polling or reentrancy in callback. */
typedef int (*opence_weapon_transfer_fn)(void *, int32_t id, uint32_t generation,
                                        weapon_machine_t *, int write);
/* Factory after loaded-content mapping validated this constructed weapon.
 * Zero ammunition until host inventory arrives; never grants a loadout. */
int opence_weapons_construct(weapon_machine_t *, unsigned kind, uint32_t seed);
void opence_weapons_begin(opence_weapons_t *, weapon_t *, int32_t unit, uint32_t generation);
/* Slot edits, marked ammo/age only, and desired selection. Selection is not
 * made here. Callback failure requires session teardown (partial DROP possible).
 * Grenades belong to the unit; caller applies grenade_mask separately. */
int opence_weapons_apply(opence_weapons_t *, weapon_t *,
    const opence_authority_inventory_plan_t *, opence_weapon_transfer_fn, void *);
/* Request slot index, never tag kind. -1 requests unarmed; unknown slot waits
 * for host object construction. Busy blocks the real ready transition. */
int opence_weapons_request(opence_weapons_t *, int slot);
int opence_weapons_ready(opence_weapons_t *, weapon_t *, int busy, int32_t tick);
/* Read live active state and stored inactive state. The other magazine is0.
 * note runs after actual weapon_update, once per completed simulation tick. */
void opence_weapons_read(opence_weapons_t *, const weapon_t *, const int8_t grenades[2],
                         opence_authority_inventory_state_t *);
void opence_weapons_note(opence_weapons_t *, const weapon_t *, int32_t tick, int events);
#endif
