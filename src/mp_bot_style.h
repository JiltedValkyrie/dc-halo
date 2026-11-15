/* #169 S2: how each MP bot persona plays its pickups, its pauses and (S3) its guns by range. Halo: DCE DEPARTURE (OpenCE has no bots; F-MP-BOT-STYLE).
 * One 8 B row a persona (rodata, MP ELF only), by the persona row of mp_bot.h (mp_bot_persona_row). Scholar's spec and review (pick split, ignore %, bands, switch
 * ticks), her recorded profile (Kilo's row: her own numbers; no switch under 40 ticks; the camper rows crouch on their nest). Pure: host tested by mp_bot_style_test.c.
 *   pick        MP_PICK_*: RUSH power first from across the map; VULTURE watches the power spot from near it (mp_bot_set_anchor); SOMETIMES lets ignore_pct of the guns
 *               lie; OPPORTUNIST takes only what is within near_wu (power within twice that)
 *   ignore_pct  SOMETIMES: the chance a wanted gun is left until its spot refills
 *   near_wu     OPPORTUNIST: how far it goes for a gun
 *   band        WPN_* it wants out at close (< 5 wu), mid, far (> 20 wu) range (S3)
 *   switch_t    plain ticks (30 a second) between two range switches (S3)
 *   dwell       seconds it stands at a wander node it reached (plus up to 1 s); MP_STYLE_NEST_S or more: crouched (a nest) */
#ifndef MP_BOT_STYLE_H
#define MP_BOT_STYLE_H

#include <stdint.h>
#include "weapon.h"   /* WPN_* */

enum { MP_PICK_RUSH, MP_PICK_VULTURE, MP_PICK_SOMETIMES, MP_PICK_OPPORTUNIST };
enum { MP_BAND_CLOSE, MP_BAND_MID, MP_BAND_FAR };

typedef struct { uint8_t pick, ignore_pct, near_wu, band[3], switch_t, dwell; } mp_bot_style_t;   /* 8 B */

#define MP_STYLE_ROWS 14     /* = MP_PERSONA_COUNT (mp_bot.h _Static_assert) */
#define MP_STYLE_KILO 5      /* her row (Lead 2026-11-09: a style row, Kilo carries it) */
#define MP_STYLE_NEST_S 10   /* a dwell this long is a camper's nest: crouched (her profile) */

static inline const mp_bot_style_t *mp_bot_style_row(unsigned i) {
    static const mp_bot_style_t rows[MP_STYLE_ROWS] = {
        /* pick                 ign near  close         mid           far          switch dwell */
        { MP_PICK_RUSH,         0,  0, { WPN_SHOTGUN, WPN_ROCKET,  WPN_PISTOL  }, 45,  0 },   /* 1 Zealot: power first, hunts */
        { MP_PICK_RUSH,         0,  0, { WPN_PISTOL,  WPN_PISTOL,  WPN_SNIPER  }, 40,  0 },   /* 2 Ultra: leads */
        { MP_PICK_VULTURE,      0,  0, { WPN_PISTOL,  WPN_PISTOL,  WPN_SNIPER  }, 60, 20 },   /* 3 Ranger: sniper nest */
        { MP_PICK_OPPORTUNIST,  0,  8, { WPN_SHOTGUN, WPN_RIFLE,   WPN_RIFLE   }, 45,  0 },   /* 4 Bravo: sprays */
        { MP_PICK_VULTURE,      0,  0, { WPN_RIFLE,   WPN_PISTOL,  WPN_PISTOL  }, 40,  5 },   /* 5 Echo: kites */
        { MP_PICK_OPPORTUNIST,  0, 12, { WPN_RIFLE,   WPN_RIFLE,   WPN_SNIPER  }, 40,  3 },   /* 6 Kilo: her row (moves 81 % of the time, 3-4 s stops) */
        { MP_PICK_RUSH,         0,  0, { WPN_SHOTGUN, WPN_ROCKET,  WPN_PISTOL  }, 40,  0 },   /* 7 Tango: splash */
        { MP_PICK_SOMETIMES,   35,  0, { WPN_RIFLE,   WPN_PISTOL,  WPN_PISTOL  }, 60,  3 },   /* 8 Walker: strolls */
        { MP_PICK_OPPORTUNIST,  0,  8, { WPN_RIFLE,   WPN_PISTOL,  WPN_PISTOL  }, 40,  0 },   /* 9 Teabagger */
        { MP_PICK_SOMETIMES,   50,  0, { WPN_SHOTGUN, WPN_RIFLE,   WPN_PISTOL  }, 50,  0 },   /* 10 Jumper: jittery */
        { MP_PICK_VULTURE,      0,  0, { WPN_PISTOL,  WPN_PISTOL,  WPN_SNIPER  }, 40, 10 },   /* 11 Coward: holds cover */
        { MP_PICK_RUSH,         0,  0, { WPN_SHOTGUN, WPN_SHOTGUN, WPN_ROCKET  }, 80,  0 },   /* 12 Zerger: charges */
        { MP_PICK_OPPORTUNIST,  0,  6, { WPN_RIFLE,   WPN_RIFLE,   WPN_PISTOL  }, 70,  0 },   /* 13 Objective Hog: tunnel vision */
        { MP_PICK_SOMETIMES,   50,  0, { WPN_RIFLE,   WPN_ROCKET,  WPN_SHOTGUN }, 120, 0 },   /* 14 Clown: the wrong gun on purpose (Scholar yes) */
    };
    return i < MP_STYLE_ROWS ? &rows[i] : (const mp_bot_style_t *)0;
}

/* #229: each persona in a vehicle (Scholar's table 2026-11-15, Gouache KEEP; a bot feature, HYPOTHESIS: no bots in OpenCE). seat: the seat it boards for (FOOT never boards;
 * RIDER any seat but the wheel; ANY the #209 default); wait_s: seconds at the wheel it holds for a mate walking to its vehicle; horn: a mate's horn near it calls it
 * aboard. One 3 B row a persona (rodata). */
enum { MP_SEATPREF_ANY, MP_SEATPREF_DRIVER, MP_SEATPREF_GUNNER, MP_SEATPREF_RIDER, MP_SEATPREF_FOOT };
enum { MP_RIDE_WHEEL = 1u, MP_RIDE_GUN = 2u, MP_RIDE_PASS = 4u };   /* the free seats of a ride row (mp_item_t.wpn) */
typedef struct { uint8_t seat, wait_s, horn; } mp_bot_seat_t;
static inline const mp_bot_seat_t *mp_bot_seat_row(unsigned i) {
    static const mp_bot_seat_t rows[MP_STYLE_ROWS] = {
        { MP_SEATPREF_DRIVER, 0, 0 },   /* 1 Zealot */
        { MP_SEATPREF_GUNNER, 0, 0 },   /* 2 Ultra */
        { MP_SEATPREF_FOOT,   0, 0 },   /* 3 Ranger */
        { MP_SEATPREF_RIDER,  0, 1 },   /* 4 Bravo */
        { MP_SEATPREF_GUNNER, 5, 1 },   /* 5 Echo */
        { MP_SEATPREF_DRIVER, 10, 1 },  /* 6 Kilo (her ruling 2026-11-15: a driver; Scholar's table blank, so Tango's wait and horn) */
        { MP_SEATPREF_DRIVER, 10, 1 },  /* 7 Tango */
        { MP_SEATPREF_FOOT,   0, 0 },   /* 8 Walker */
        { MP_SEATPREF_RIDER,  0, 1 },   /* 9 Teabagger (Lead 2026-11-15: the name question settled, Scholar's row) */
        { MP_SEATPREF_RIDER,  0, 1 },   /* 10 Jumper */
        { MP_SEATPREF_FOOT,   0, 0 },   /* 11 Coward: never takes a seat */
        { MP_SEATPREF_GUNNER, 2, 1 },   /* 12 Zerger */
        { MP_SEATPREF_DRIVER, 0, 0 },   /* 13 Objective Hog */
        { MP_SEATPREF_DRIVER, 3, 1 },   /* 14 Clown */
    };
    return i < MP_STYLE_ROWS ? &rows[i] : (const mp_bot_seat_t *)0;
}
/* Does a vehicle whose free seats are `free` (MP_RIDE_*) have the seat this preference boards for: a GUNNER skips a Ghost (no gun seat) */
static inline int mp_bot_seat_fits(unsigned pref, unsigned free) {
    switch (pref) {
    case MP_SEATPREF_DRIVER: return (free & MP_RIDE_WHEEL) != 0;
    case MP_SEATPREF_GUNNER: return (free & MP_RIDE_GUN) != 0;
    case MP_SEATPREF_RIDER: return (free & (MP_RIDE_GUN | MP_RIDE_PASS)) != 0;
    case MP_SEATPREF_FOOT: return 0;
    default: return free != 0;
    }
}

#endif
