/* The PLAYER's own weapon in a vehicle seat (9c_hog_passenger_fire, her playtest 2 item 5; docs/archive/feature/VEHICLES.md "The player's weapon in a seat"). Portable, host tested by
 * tests/seat_fire_test.c (tests/test_seat_fire.py). The seat row is level.c's vehicle_rider_row_t (9c P2): bit k of its weapon mask = weapon kind k (weapon.h WPN_*) has a type label
 * in one of the seat's weapon classes of the rider's graph.
 * OpenCE:
 * - units.c:2399 unit_can_use_weapon -> :8151 unit_set_or_test_seat_and_weapon_label: a weapon the seat's classes list by label is usable in the seat (seat_fire_can_use).
 * - units.c:3117-3139 unit_enter_seat: unit_weapon_next_index(current, 0) (:7829) readies a usable weapon, the current one first; none usable: the weapon is put away (seat_fire_ready).
 *   The next-weapon control walks the same list, so a switch in a seat only reaches a usable weapon (seat_fire_switch_ok).
 * - ai/actors.c:984 actor_get_weapon / items/weapons.c:2482-2502: the gunner fires the vehicle's weapon (use_aiming_vector off, the gunner's player index), the driver seat's
 *   classes list no weapon (the W-driver row is unarmed): neither fires his own (seat_fire_allowed).
 * - units.c:6034 unit_animation_busy sets _weapon_control_user_busy_bit: no shot while the enter / exit clip runs (seated only).
 * - units.c:7579 unit_clip_to_aiming_bounds over the seat's aiming screen (:10051, :11539): seat_fire_clip_dir, through gameplay_seat_clip_aim (gameplay.c).
 * - items/weapons.c:1558 (reload: rounds_total spent unless cheat.infinite_ammo), :2636 (a shot spends rounds_loaded unless cheat.bottomless_clip), :2793 (a player's weapon ages per round
 *   unless cheat.infinite_ammo): the campaign spends ammo seated as on foot.
 * Halo: DCE DEPARTURE (FIREFIGHT only, her request): a player passenger in FIREFIGHT has unlimited ammo, as OpenCE's infinite_ammo + bottomless_clip cheats would give for the magazine,
 * the reserve and the battery (seat_fire_keep_ammo); the heat still builds (the overheat is the weapon's rate, not its ammo). The campaign is unchanged. */
#ifndef DCE_SEAT_FIRE_H
#define DCE_SEAT_FIRE_H

#include <stdint.h>
#include "gameplay.h"   /* gameplay_seat_fire_t, gameplay_seat_clip_aim */

/* unit_can_use_weapon in the seat: the seat row's mask lists the kind */
static inline int seat_fire_can_use(uint16_t seat_weapons, unsigned kind) { return kind < 16u && ((seat_weapons >> kind) & 1u); }

/* The player pulls his own weapon's trigger in this seat: seated (no enter / exit clip), not at the wheel, not on the gun, and the seat can use the weapon in hand. */
static inline int seat_fire_allowed(uint16_t seat_weapons, unsigned kind, int is_driver, int is_gunner, int seated) {
    return seated && !is_driver && !is_gunner && seat_fire_can_use(seat_weapons, kind);
}

/* unit_weapon_next_index(current, 0) at the seat: the weapon in hand when the seat can use it, else the other carried one (`other`, -1 none) when it can, else -1 (put away). */
static inline int seat_fire_ready(uint16_t seat_weapons, unsigned current, int other) {
    if (seat_fire_can_use(seat_weapons, current)) return (int)current;
    if (other >= 0 && seat_fire_can_use(seat_weapons, (unsigned)other)) return other;
    return -1;
}

/* The next-weapon press in a seat: only to a weapon the seat can use. */
static inline int seat_fire_switch_ok(uint16_t seat_weapons, int other) { return other >= 0 && seat_fire_can_use(seat_weapons, (unsigned)other); }

/* Halo: DCE DEPARTURE: the FIREFIGHT passenger's unlimited ammo (the campaign: never). */
static inline int seat_fire_unlimited(int firefight, int seat_fire) { return firefight && seat_fire; }

typedef struct { int mag, reserve; float age; } seat_fire_ammo_t;
/* After the weapon's frame: nothing it spent stays spent (a reload may still fill the magazine; the reserve it took is given back). */
static inline void seat_fire_keep_ammo(const seat_fire_ammo_t *before, int *mag, int *reserve, float *age) {
    if (*mag < before->mag) *mag = before->mag;
    if (*reserve < before->reserve) *reserve = before->reserve;
    if (*age > before->age) *age = before->age;
}

/* units.c:7579: the player's aiming vector (unit length) clipped to the seat's aiming screen in the seat marker frame; 1 when it was clipped. */
static inline int seat_fire_clip_dir(const gameplay_seat_fire_t *s, float dir[3]) {
    const float from[3] = { 0.0f, 0.0f, 0.0f };
    float aim[3] = { dir[0], dir[1], dir[2] };
    if (!gameplay_seat_clip_aim(s, from, aim)) return 0;
    dir[0] = aim[0]; dir[1] = aim[1]; dir[2] = aim[2];
    return 1;
}

#endif
