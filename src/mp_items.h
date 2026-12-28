/* MULTIPLAYER netgame items: the weapons, grenades and powerups on the map (F15; docs/archive/multiplayer/MP_PORT_PLAN.md "netgame items"). Pure and portable
 * (no KOS), host tested by tests/mp_items_test.c (tests/test_mp_engine.py). The level (level.c, MP ELF only) turns a spot into a placement and back.
 *
 * OpenCE game/game_engine.c:9045 game_engine_update_item_spawn, every game tick: each scenario netgame equipment row whose four game types match the game
 * (match_game_type :3569) has a period: its own spawn time in seconds, else (0) its item collection's spawn time, else 30 s (:8856-8876). When
 * game_time % period is 0 (game time 0 too: the map starts full) a new object of random_item(collection) (:8802, weighted, the global seed) is placed at the
 * row's position (:8896-8899, the Xbox copies no facing), at rest when the row says so, and its last_owned_time is moved on by period - 30 s (:8913) so the
 * item garbage (:3652, untouched for 30 s) takes the old one just as the next one comes. So a spot is refilled every period: taken -> a new item, still
 * lying -> replaced by a fresh one.
 *
 * ADAPTATIONS (the port keeps one placement a spot, no object garbage): a spot that still holds its item at the period keeps it (OpenCE swaps it for a fresh
 * roll of the same collection: only a collection of two or more permutations could differ; Blood Gulch and Hang 'Em High have none, ISO 2026-11-03); the
 * roll uses the match's seed, not the global one. A grenade spot cut by the remap roll (level.c mp_item_refill: hidden) reads as taken at the next period:
 * its record forget is a no-op and the remap rolls again, harmless, the same as OpenCE remapping each spawn (game_engine.c:3094). HEADROOM: MP_ITEMS_MAX spots (Hang 'Em High has 45 rows, Zanzibar 65), the rest dropped and counted. */
#ifndef MP_ITEMS_H
#define MP_ITEMS_H

#include <stdint.h>
#include <string.h>
#include "mp_engine.h"
#include "mp_netgame.h"
#include "weapon.h"
#include "dce_mem.h"

#if defined(WPN_PC_KINDS) && WPN_PC_KINDS >= 2
#define MP_ITEMS_MAX 112  /* Halo PC maps: Ice Fields has 104 Slayer (105 King/Oddball) rows, Infinity 77; vanilla stays 72 */
#else
#define MP_ITEMS_MAX 72   /* Zanzibar has 65 Slayer rows (the active camouflage is the 65th), the CE maps at most 50; MP_BOT_ITEM_BITS (mp_bot.h) must cover it */
#endif

typedef struct {
    uint16_t item;        /* the netgame equipment row (mp_netgame_t.item) */
    int16_t placement;    /* the level's placement, -1 until bound / none (the item had no model) */
    int32_t period;       /* ticks, > 0 */
} mp_item_spot_t;

typedef struct {
    uint16_t count, dropped;   /* spots kept, matching rows past MP_ITEMS_MAX */
    mp_item_spot_t spot[MP_ITEMS_MAX];
} mp_items_t;

/* The row's respawn period in ticks (mp_engine.h mp_item_period, game_engine.c:9068-9089). A negative spawn time (not in the CE maps) counts as its
 * size: OpenCE's game_time % period is 0 at the same ticks either way. */
static inline int32_t mp_item_spot_period(const mp_netgame_t *ng, const mp_netgame_item_t *it) {
    const int own = it->spawn_time < 0 ? -it->spawn_time : it->spawn_time;
    int coll = it->collection >= 0 && it->collection < (int)ng->h->collections ? ng->coll[it->collection].default_spawn_time : 0;
    if (coll < 0) coll = -coll;
    return mp_item_period(own, coll);
}

/* The spots of game type `type` (MP_GT_*): every netgame equipment row that matches (match_game_type) and names a collection, in scenario order. */
static inline void mp_items_build(mp_items_t *s, const mp_netgame_t *ng, int type) {
    dce_memset(s, 0, sizeof(*s));
    for (unsigned i = 0; ng->h && i < ng->h->items; i++) {
        const mp_netgame_item_t *it = &ng->item[i];
        if (it->collection < 0 || !mp_match_game_type(type, 4, it->types)) continue;
        if (s->count >= MP_ITEMS_MAX) { s->dropped++; continue; }
        mp_item_spot_t *sp = &s->spot[s->count++];
        sp->item = (uint16_t)i;
        sp->placement = -1;
        sp->period = mp_item_spot_period(ng, it);
    }
}

/* A refill tick of the spot (mp_engine.h mp_item_due: game_time % period == 0; tick 0: the start). */
static inline int mp_item_spot_due(const mp_item_spot_t *sp, int32_t tick) { return tick >= 0 && mp_item_due(tick, sp->period); }

/* real_seed_random (math/random_math.c:211): the next roll in [0, 1], for game_engine_remap_equipment's grenade cut (mp_engine.h mp_grenade_pickup_kept). */
static inline float mp_item_real_roll(uint32_t *seed) {
    *seed = *seed * 1664525u + 1013904223u;
    return (float)(*seed >> 16) / 65535.0f;
}

/* random_item (game_engine.c:9015): seed_random_range(seed, 0, total) (math/random_math.c:202, seed = seed * 1664525 + 1013904223, :68), the total the
 * weights summed in OpenCE's long / real steps (:8782 item_collection_get_total); the first permutation that takes the remainder below 0. Its path index
 * (mp_netgame_path), or -1 (no collection, an empty one, weights 0). */
static inline int mp_item_roll(const mp_netgame_t *ng, int collection, uint32_t *seed) {
    if (collection < 0 || collection >= (int)ng->h->collections) return -1;
    const mp_netgame_coll_t *c = &ng->coll[collection];
    const mp_netgame_perm_t *p = &ng->perm[c->first];
    int32_t total = 0;
    for (unsigned k = 0; k < c->count; k++) total = (int32_t)((float)total + p[k].weight);
    *seed = *seed * 1664525u + 1013904223u;
    const uint32_t r16 = (*seed >> 16) & 0xFFFFu;
    int32_t remaining = (int16_t)((uint32_t)(uint16_t)(int16_t)total * r16 >> 16);
    for (unsigned k = 0; k < c->count; k++) {
        remaining = (int32_t)((float)remaining - p[k].weight);
        if (remaining < 0) return p[k].path;
    }
    return -1;
}

#endif
