/* MULTIPLAYER death drops (tracker F15.b, issue 30). OpenCE: units/units.c:6817-6834 the held weapon after its drop delay, :2698-2735 the other weapons, :2853 the grenades;
 * game/game_engine.c game_engine_update_purge: an item nobody has owned for 900 ticks goes. This table is that purge for the drops of a match, with a cap because the pickup
 * pool is shared and small. DEPARTURE (GP_MAX_PICKUPS): at most MP_DROPS_MAX lie at once, the oldest goes first. Pure, host tested (tests/mp_drops_test.c). */
#ifndef HALO_MP_DROPS_H
#define HALO_MP_DROPS_H

#include <stdint.h>

#define MP_DROP_TICKS 900u    /* game_engine.c game_engine_update_purge: 30 s */
#define MP_DROPS_MAX 16u
#define MP_DROP_ID_BASE 0x40000000u   /* never a placed item's hash range in practice, nor 0x10000 + row or the player's 0x20000000 + serial */

typedef struct {
    uint32_t id[MP_DROPS_MAX], born[MP_DROPS_MAX];   /* oldest first */
    uint32_t count, serial;
} mp_drops_t;

/* A new drop's id, its life starting now. *evict: the id that had to make room, 0 for none. An id is never reused, so a body that dies twice drops twice. */
static inline uint32_t mp_drops_add(mp_drops_t *d, uint32_t now, uint32_t *evict) {
    *evict = 0;
    if (d->count == MP_DROPS_MAX) {
        *evict = d->id[0];
        for (uint32_t k = 1; k < d->count; k++) { d->id[k - 1] = d->id[k]; d->born[k - 1] = d->born[k]; }
        d->count--;
    }
    const uint32_t id = MP_DROP_ID_BASE | (d->serial++ & 0x0fffffffu);
    d->id[d->count] = id; d->born[d->count] = now; d->count++;
    return id;
}

/* The next drop out of time and off the table, 0 when none. */
static inline uint32_t mp_drops_expired(mp_drops_t *d, uint32_t now) {
    if (!d->count || now - d->born[0] < MP_DROP_TICKS) return 0;
    const uint32_t id = d->id[0];
    for (uint32_t k = 1; k < d->count; k++) { d->id[k - 1] = d->id[k]; d->born[k - 1] = d->born[k]; }
    d->count--;
    return id;
}

/* weapons.c:1470-1485: a spent battery or an empty magazine weapon is no use to anyone (OpenCE's game engine refuses its pickup); it is not dropped. */
static inline int mp_drop_worth(int battery, int mag, int reserve, float age) {
    return battery ? age < 1.0f : mag > 0 || reserve > 0;
}

#endif
