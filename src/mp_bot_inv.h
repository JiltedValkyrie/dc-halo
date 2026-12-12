/* MULTIPLAYER bots: what a bot carries and takes (F-MP-BOT-AMMO, F-MP-BOT-TAKE). Pure (mp_bot_gun.h, no KOS), host tested by tests/mp_bot_inv_test.c.
 * DEPARTURE, no OpenCE source for bots; the rules it copies are the human's:
 *   - two guns, as the human's spawn loadout (players.c:1363 player_spawn, the rifle and the pistol; mp_loadout.h): kind[0] in hand with the bot's mp_bot_trigger_t (level.c
 *     r->trig), kind[1] holstered with `other`. unit_should_autopick_weapon players.c:3807 (MAXIMUM_WEAPONS_PER_UNIT 2).
 *   - never stands dry: a gun with no round and no reserve is put away for the other while that one has rounds (swap delay MP_INV_SWAP_TICKS, HYPOTHESIS: the ready
 *     animation, no shot meanwhile). Both dry: `low` 2 to the brain (mp_bot.h walks to ammo).
 *   - ammo of one of its guns: rounds up to rounds_total_maximum (weapons.c:1092-1096 gives rounds up to the room left); no room: refused, the spot stays.
 *   - a weapon of a kind it carries gives its rounds the same way; another kind replaces the lower scored gun (class + the persona's pref place) when it scores more
 *     or that gun is dry. The dropped gun is not dropped (DEPARTURE: counters only, no litter). Refused kinds (heat, charge: mp_bot_gun_class) are never taken.
 *   - #169 S4 (Valkyrie / Tango uses the sniper; Scholar: a far gun): the sniper is taken only by a persona with it in its pref, comes to hand only for a
 *     target past MP_BOT_SNIPER_FAR_WU (the caller's `far`, with 1.5 wu of hysteresis) and goes back to the other gun up close or with no target.
 *   - #230 (b7 log: 'no sense for every bot to be blasting the AR from long range if their pistol has ammo. Not that every bot is that smart'): the gun by range
 *     (mp_inv_range). In a fight the caller's `band` (close under MP_INV_CLOSE_WU, far past MP_BOT_SNIPER_FAR_WU, 1.5 wu of hysteresis) picks the persona's S3 style gun
 *     (mp_bot_style.h band[]); one it does not carry falls back to the better class for the band (mp_inv_fit), only when its own want suits the band (fit 2+): the
 *     gun sense is the row (the Clown's wrong guns stay wrong). switch_t ticks between two range switches; the sniper keeps its own rule; the idle swap waits for the fight's end. */
#ifndef MP_BOT_INV_H
#define MP_BOT_INV_H

#include <stdint.h>
#include <string.h>
#include "mp_bot_gun.h"
#include "mp_bot_style.h"   /* #230: MP_BAND_* */
#include "dce_mem.h"

#define MP_INV_SWAP_TICKS 15
#define MP_BOT_SNIPER_FAR_WU 20.0f   /* #169 S4: Scholar's far band (> 20 wu); the hand gives it back under 18.5 wu (level.c sets mp_bot_inv_t.far) */
#define MP_INV_NONE 0xFF
#define MP_INV_CLOSE_WU 5.0f          /* #230: Scholar's S3 close band (< 5 wu, mp_bot_style.h); left past 6.5 wu */

typedef struct {
    uint8_t kind[2];        /* WPN_*: [0] in hand, [1] holstered; MP_INV_NONE a free slot */
    uint8_t swap_left;      /* ticks of a running swap (no shot) */
    uint8_t far;            /* #169 S4: the caller's: its target is far (the sniper's range), 0 none or near */
    mp_bot_trigger_t other; /* the holstered gun's rounds and reserve */
    uint8_t band;           /* #230: the caller's: 0 no target, else 1 + MP_BAND_* (mp_inv_band) */
    uint8_t pad;
    uint16_t range_cool;    /* #230: ticks until the next range switch */
} mp_bot_inv_t;   /* 20 B a bot */

static inline int mp_inv_rounds(const mp_bot_trigger_t *t) { return t->rounds + t->reserve; }

/* No round and no reserve for the next shot (a reload that is running counts as rounds on its way). */
static inline int mp_inv_dry(const mp_bot_trigger_t *t, const mp_bot_gun_t *g) {
    return t->reload_left <= 0 && t->rounds < g->rounds_per_shot && t->reserve < g->rounds_per_shot;
}

static inline int mp_inv_usable(uint8_t kind, const mp_bot_gun_t *guns, unsigned kinds) {
    return kind < kinds && mp_bot_gun_class(&guns[kind]) != MP_GUN_REFUSED;
}

/* A new bot's guns: `hand` and `holster` kinds with their loaded / reserve rounds. */
static inline void mp_inv_arm(mp_bot_inv_t *v, mp_bot_trigger_t *hand, uint8_t k0, int loaded0, int reserve0, uint8_t k1, int loaded1, int reserve1) {
    dce_memset(v, 0, sizeof(*v));
    v->kind[0] = k0; v->kind[1] = k1;
    mp_bot_trigger_arm(hand, loaded0, reserve0);
    mp_bot_trigger_arm(&v->other, loaded1, reserve1);
}

static inline void mp_inv_swap(mp_bot_inv_t *v, mp_bot_trigger_t *hand) {
    const mp_bot_trigger_t held = *hand;
    const uint8_t k = v->kind[0];
    *hand = v->other; hand->held = 0;
    v->other = held; v->other.held = 0;
    v->kind[0] = v->kind[1]; v->kind[1] = k;
    v->swap_left = MP_INV_SWAP_TICKS;
}

/* One tick of the bot's finger: the swap clock, the dry swap, the swap back to the better class while idle, else mp_bot_trigger of the gun in hand. Returns the shots to spawn. */
static inline int mp_inv_step(mp_bot_inv_t *v, mp_bot_trigger_t *hand, const mp_bot_gun_t *guns, unsigned kinds, int want, int32_t tick) {
    if (v->swap_left) { v->swap_left--; hand->held = 0; return 0; }
    if (v->kind[0] >= kinds) return 0;
    const mp_bot_gun_t *g = &guns[v->kind[0]];
    if (mp_inv_dry(hand, g) && v->kind[1] < kinds && mp_inv_usable(v->kind[1], guns, kinds) && !mp_inv_dry(&v->other, &guns[v->kind[1]])) {
        mp_inv_swap(v, hand);
        return 0;
    }
    if (!hand->reload_left && v->kind[1] < kinds && mp_inv_usable(v->kind[1], guns, kinds) && !mp_inv_dry(&v->other, &guns[v->kind[1]]) &&
        (g->cls == MP_GUN_SNIPER ? !v->far : v->far && guns[v->kind[1]].cls == MP_GUN_SNIPER)) { mp_inv_swap(v, hand); return 0; }   /* #169 S4: the sniper far only */
    if (!want && !v->band && !hand->reload_left && v->kind[1] < kinds && mp_inv_usable(v->kind[1], guns, kinds) && !(v->far && g->cls == MP_GUN_SNIPER)) {   /* idle (no fight, #230): back to the better class once it has half a magazine */
        const mp_bot_gun_t *o = &guns[v->kind[1]];
        if (mp_bot_gun_rank(o->cls) > mp_bot_gun_rank(g->cls) && mp_inv_rounds(&v->other) * 2 >= o->magazine) { mp_inv_swap(v, hand); return 0; }
    }
    return mp_bot_trigger(hand, g, want, tick);
}

/* #230: the band of a target d2 (squared wu) away, the last band `was` (0 none) holding 1.5 wu longer: 1 + MP_BAND_CLOSE / MID / FAR. */
static inline uint8_t mp_inv_band(uint8_t was, float d2) {
    const float c = MP_INV_CLOSE_WU + (was == 1 + MP_BAND_CLOSE ? 1.5f : 0.0f), f = MP_BOT_SNIPER_FAR_WU - (was == 1 + MP_BAND_FAR ? 1.5f : 0.0f);
    return (uint8_t)(1 + (d2 < c * c ? MP_BAND_CLOSE : d2 > f * f ? MP_BAND_FAR : MP_BAND_MID));
}

/* #230: how well a class suits a band, 0..3 (HYPOTHESIS, Scholar's S3 bands: the shotgun and AR close, the rocket mid (its splash close), the pistol the far gun of the kit). */
static inline int mp_inv_fit(unsigned cls, unsigned band) {
    /* REFUSED SHOTGUN ROCKET PISTOL RIFLE SNIPER PLASMA MELEE */
    static const uint8_t fit[3][MP_GUN_CLASSES] = {
        { 0, 3, 0, 1, 3, 0, 3, 3 },   /* close */
        { 0, 1, 3, 2, 2, 1, 2, 0 },   /* mid */
        { 0, 0, 2, 3, 0, 3, 0, 0 },   /* far */
    };
    if (band >= 3 || cls >= MP_GUN_CLASSES)
        return 0;
    return fit[band][cls];
}

/* #230: the gun by range, once a tick before mp_inv_step; want = the persona's S3 style guns (close, mid, far), switch_t its ticks between two range switches.
 * 1: it swapped (mp_inv_step then counts the swap). Not while a swap or reload runs, never to or from the sniper (its own rule), never to a dry gun. */
static inline int mp_inv_range(mp_bot_inv_t *v, mp_bot_trigger_t *hand, const mp_bot_gun_t *guns, unsigned kinds, const uint8_t *want, unsigned switch_t) {
    if (v->range_cool) v->range_cool--;
    if (!v->band || v->band > 3 || !want || v->swap_left || hand->reload_left || v->range_cool || v->kind[0] >= kinds || v->kind[1] >= kinds) return 0;
    const unsigned band = v->band - 1u, w = want[band];
    const mp_bot_gun_t *gh = &guns[v->kind[0]], *go = &guns[v->kind[1]];
    if (v->kind[0] == w || !mp_inv_usable(v->kind[1], guns, kinds) || mp_inv_dry(&v->other, go) || gh->cls == MP_GUN_SNIPER || go->cls == MP_GUN_SNIPER) return 0;
    if (v->kind[1] != w && (w >= kinds || mp_inv_fit(guns[w].cls, band) < 2 || mp_inv_fit(go->cls, band) <= mp_inv_fit(gh->cls, band))) return 0;
    mp_inv_swap(v, hand);
    v->range_cool = (uint16_t)switch_t;
    return 1;
}

/* The brain's need: 0 fine, 1 both guns under a magazine of rounds, 2 both dry. */
static inline unsigned mp_inv_low(const mp_bot_inv_t *v, const mp_bot_trigger_t *hand, const mp_bot_gun_t *guns, unsigned kinds) {
    const int h = v->kind[0] < kinds, o = v->kind[1] < kinds;
    const int hd = !h || mp_inv_dry(hand, &guns[v->kind[0]]), od = !o || mp_inv_dry(&v->other, &guns[v->kind[1]]);
    if (hd && od) return 2;
    const int hl = hd || mp_inv_rounds(hand) < guns[v->kind[0]].magazine, ol = od || mp_inv_rounds(&v->other) < guns[v->kind[1]].magazine;
    return hl && ol ? 1 : 0;
}

static inline mp_bot_trigger_t *mp_inv_slot(mp_bot_inv_t *v, mp_bot_trigger_t *hand, int slot) { return slot ? &v->other : hand; }

/* Ammo rounds for a gun of `kind` the bot carries: the rounds taken (0: not carried or no room, the spot stays). */
static inline int mp_inv_take_ammo(mp_bot_inv_t *v, mp_bot_trigger_t *hand, const mp_bot_gun_t *guns, unsigned kinds, unsigned kind, int rounds) {
    for (int s = 0; s < 2; s++) {
        if (v->kind[s] != kind || kind >= kinds) continue;
        mp_bot_trigger_t *t = mp_inv_slot(v, hand, s);
        const int room = guns[kind].total_max - mp_inv_rounds(t);
        const int give = rounds < room ? rounds : room;
        if (give <= 0) return 0;
        t->reserve = (int16_t)(t->reserve + give);
        return give;
    }
    return 0;
}

/* How much a bot likes a gun: its class (#230 her 'if they find a big gun, try it': the rocket 3; the AR, shotgun, sniper and plasma 2; the pistol 1, so any big gun
 * replaces it) and its place in the persona's pref (4, 3, 2, 1; pref may be NULL). */
static inline int mp_inv_score(const uint8_t *pref, unsigned kind, const mp_bot_gun_t *g) {
    /* REFUSED SHOTGUN ROCKET PISTOL RIFLE SNIPER PLASMA MELEE (a big gun, as the rocket) */
    static const uint8_t base[MP_GUN_CLASSES] = { 0, 2, 3, 1, 2, 2, 2, 3 };
    int score = g->cls < MP_GUN_CLASSES ? base[g->cls] : 1;
    for (int k = 0; pref && k < 4; k++) if (pref[k] == kind) { score += 4 - k; break; }
    return score;
}

/* A weapon of `kind` with loaded / reserve rounds, touched. 0 refused (the spot stays); 1 its rounds went into a carried gun; 2 replaced the gun in slot 0; 3 in slot 1. */
static inline int mp_inv_prefers(const uint8_t *pref, unsigned kind) { for (int k = 0; pref && k < 4; k++) if (pref[k] == kind) return 1; return 0; }
static inline int mp_inv_take_weapon(mp_bot_inv_t *v, mp_bot_trigger_t *hand, const mp_bot_gun_t *guns, unsigned kinds, const uint8_t *pref, unsigned kind, int loaded, int reserve) {
    if (!mp_inv_usable((uint8_t)kind, guns, kinds)) return 0;
    if (guns[kind].cls == MP_GUN_SNIPER && !mp_inv_prefers(pref, kind)) return 0;   /* #169 S4: only a persona that prefers it */
    for (int s = 0; s < 2; s++) if (v->kind[s] == kind) return !guns[kind].battery && mp_inv_take_ammo(v, hand, guns, kinds, kind, loaded + reserve) > 0 ? 1 : 0;   /* #230: a battery takes no rounds */
    if (guns[kind].battery) { loaded = guns[kind].magazine; reserve = 0; }   /* #230: a new plasma gun, its battery full (weapons.c:870 a new weapon, age 0) */
    int slot = -1, low_score = 1 << 20;
    for (int s = 0; s < 2; s++) {
        const int free_slot = v->kind[s] >= kinds;
        const int dry = !free_slot && mp_inv_dry(mp_inv_slot(v, hand, s), &guns[v->kind[s]]);
        const int score = free_slot ? -1 : dry ? 0 : mp_inv_score(pref, v->kind[s], &guns[v->kind[s]]);
        if (score < low_score) { low_score = score; slot = s; }
    }
    if (slot < 0 || mp_inv_score(pref, kind, &guns[kind]) <= low_score) return 0;
    mp_bot_trigger_arm(mp_inv_slot(v, hand, slot), loaded, reserve);
    v->kind[slot] = (uint8_t)kind;
    if (!slot) v->swap_left = MP_INV_SWAP_TICKS;   /* a new gun in hand: readied */
    return 2 + slot;
}

#endif
