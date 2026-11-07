/* FIREFIGHT / OUTPOST loot of a dead enemy (Halo: DCE DEPARTURE, FIREFIGHT / OUTPOST only; the campaign is unchanged).
 * OpenCE: unit_died drops the dead unit's weapon every time, weapon_drop_delay ticks after the death (units.c:6853-6870; the
 * drop values come from actors.c:2440 actor_customize_unit). Her ask 2026-10-27: "Enemies shouldn't always drop their weapon in
 * this mode. It clutters the floor ... Weapons dropped should fade away after 30 seconds ... Randomise the table for loot. Add
 * SUPPLY as loot ... Sometimes let enemies drop a grenade, or just ammo, or nothing. 50% nothing dropped."
 * So a death here rolls ONE item from the weighted table below (out of FFLT_W_TOTAL), with the gameplay RNG (gameplay_random_unit):
 *   nothing 85 (tester report b8, 2026-10-28: 15 % of kills drop), the enemy's own weapon 4, a grenade 2 (the rarest; the variant's own type, else frag / plasma by the
 *   weapon's side), an ammo pack 5 (rounds only, no gun: the enemy's weapon's, else the one in the player's hand; battery weapons
 *   have none), SUPPLY 4 (OUTPOST's SUPPLY counter, ops_t.supply, paid at the run's end with the run's own SUPPLY).
 * Every such item lies FFLT_LIFE_TICKS and blinks over the last FFLT_BLINK_TICKS, then is gone (no alpha on the cards or the
 * sprites: a blink is free). The player's drops, the ring, health packs and script-placed pickups never fade. */
#ifndef DCE_FF_LOOT_H
#define DCE_FF_LOOT_H

#include <stdint.h>

/* the table: weights out of FFLT_W_TOTAL (100, so each is a percent) */
#define FFLT_W_NOTHING 85   /* tester report b8: only 15 % of kills drop anything (was 50 %) */
#define FFLT_W_WEAPON 4     /* the dead's own weapon */
#define FFLT_W_GRENADE 2    /* one grenade: the rarest drop (was 14) */
#define FFLT_W_AMMO 5       /* an ammo pack, no weapon */
#define FFLT_W_SUPPLY 4     /* a SUPPLY crate */
#define FFLT_W_TOTAL (FFLT_W_NOTHING + FFLT_W_WEAPON + FFLT_W_GRENADE + FFLT_W_AMMO + FFLT_W_SUPPLY)

#define FFLT_LIFE_TICKS (30u * 30u)   /* 30 s at 30 ticks a second after it lands */
#define FFLT_BLINK_TICKS (2u * 30u)   /* the last 2 s it blinks */
#define FFLT_BLINK_SHIFT 2u           /* on / off every 4 ticks (7.5 blinks a second) */
#define FFLT_SUPPLY_AMOUNT 5u         /* SUPPLY a crate pays (a run pays score / 100: a crate is about 500 points' worth) */
#define FFLT_GRENADES 1u              /* grenades in a grenade drop */

enum { FFLT_NOTHING, FFLT_WEAPON, FFLT_GRENADE, FFLT_AMMO, FFLT_SUPPLY };

/* u in [0, 1) -> FFLT_* by the weights above */
static inline unsigned fflt_roll(float u) {
    float at = u * (float)FFLT_W_TOTAL;
    if ((at -= (float)FFLT_W_NOTHING) < 0.0f) return FFLT_NOTHING;
    if ((at -= (float)FFLT_W_WEAPON) < 0.0f) return FFLT_WEAPON;
    if ((at -= (float)FFLT_W_GRENADE) < 0.0f) return FFLT_GRENADE;
    if ((at -= (float)FFLT_W_AMMO) < 0.0f) return FFLT_AMMO;
    return FFLT_SUPPLY;
}

/* an item that landed at tick `born`, now `now`: 1 when it is past its life (free it) */
static inline int fflt_expired(uint32_t born, uint32_t now) { return now - born >= FFLT_LIFE_TICKS; }
/* 1 when it is in its last FFLT_BLINK_TICKS and in the off half of a blink (do not draw it this frame) */
static inline int fflt_blink_off(uint32_t born, uint32_t now) {
    const uint32_t age = now - born;
    return age + FFLT_BLINK_TICKS >= FFLT_LIFE_TICKS && ((age >> FFLT_BLINK_SHIFT) & 1u);
}

#endif
