/* FIREFIGHT's wave composer (Halo: DCE DEPARTURE: OpenCE has no wave mode). Portable, host tested by tests/firefight_mix_test.c.
 * The director (firefight_waves.h) still decides HOW MANY units a wave makes and WHEN (2 + 2w, the bursts, the live caps, MAYHEM); this decides WHAT each one is. The roster (the host's resolved variants) is
 * read as KIND (a threat tier: a cost, the first wave it may come, a cap per wave) and WEAPON (a tier by wave); a wave gets a threat budget and its units are drawn from the kinds and weapons that wave
 * allows, deterministically from the run's seed and the wave. A variant whose own weapon is too strong for the wave is taken with a weaker weapon the host can give it (level.c overrides the actor's
 * weapon and trigger at spawn: the mask says which), else another entry is taken. Every table is here. */
#ifndef DCE_FIREFIGHT_MIX_H
#define DCE_FIREFIGHT_MIX_H

#include <stdint.h>
#include <string.h>
#include "firefight.h"   /* ff_hash */

/* ---- weapons ---- */
enum { FFM_W_NONE, FFM_W_PISTOL, FFM_W_PLASMA_PISTOL, FFM_W_RIFLE, FFM_W_PLASMA_RIFLE, FFM_W_NEEDLER, FFM_W_SHOTGUN, FFM_W_ROCKET, FFM_W_FUEL_ROD, FFM_W_SWORD, FFM_W_COUNT };
/* The first wave a weapon may be carried (the user, 2026-10-25: waves 1-2 the plasma pistol and the pistol only; the needler, shotgun, rocket launcher, fuel rod never before 5-6; the sword with the commander). */
static const uint8_t ffm_weapon_wave[FFM_W_COUNT] = { 1, 1, 1, 3, 3, 5, 6, 6, 6, 10 };
static const char *const ffm_weapon_names[FFM_W_COUNT] = { "unarmed", "pistol", "plasma pistol", "assault rifle", "plasma rifle", "needler", "shotgun", "rocket launcher", "fuel rod", "energy sword" };
/* A variant tag name's weapon (the weapon comes with the variant: "grunt minor plasma pistol"); the hunter's is its fuel rod. */
static inline int ffm_weapon_of(const char *variant) {
    if (!variant) return FFM_W_NONE;
    if (strstr(variant, "plasma pistol")) return FFM_W_PLASMA_PISTOL;
    if (strstr(variant, "plasma rifle")) return FFM_W_PLASMA_RIFLE;
    if (strstr(variant, "assault rifle")) return FFM_W_RIFLE;
    if (strstr(variant, "needler")) return FFM_W_NEEDLER;
    if (strstr(variant, "shotgun")) return FFM_W_SHOTGUN;
    if (strstr(variant, "rocket")) return FFM_W_ROCKET;
    if (strstr(variant, "fuel rod") || strstr(variant, "hunter")) return FFM_W_FUEL_ROD;
    if (strstr(variant, "sword")) return FFM_W_SWORD;
    if (strstr(variant, "pistol")) return FFM_W_PISTOL;
    return FFM_W_NONE;
}

/* ---- kinds (threat tiers) ---- */
enum { FFM_K_GRUNT, FFM_K_JACKAL, FFM_K_ELITE_MINOR, FFM_K_GRUNT_HIGH, FFM_K_ELITE_HIGH, FFM_K_ELITE_STEALTH, FFM_K_HUNTER, FFM_K_COMMANDER,
       FFM_K_INFECTION, FFM_K_FLOOD_UNARMED, FFM_K_FLOOD_HUMAN, FFM_K_CARRIER, FFM_K_FLOOD_ELITE,
       FFM_K_SENTINEL, FFM_K_SENTINEL_MAJOR, FFM_K_SENTINEL_SHIELDED, FFM_K_COUNT };
typedef struct { const char *name; uint8_t cost, wave, cap, heavy; } ffm_kind_t;   /* cap: at most this many in one wave; heavy: never a wave's first unit */
static const ffm_kind_t ffm_kinds[FFM_K_COUNT] = {
    { "grunt",            1, 1, 64, 0 },
    { "jackal",           2, 3, 8, 0 },
    { "minor elite",      3, 3, 4, 0 },
    { "major grunt",      2, 4, 8, 0 },   /* major and specops grunts */
    { "major elite",      4, 5, 4, 0 },   /* major and specops elites */
    { "stealth elite",    4, 6, 3, 0 },
    { "hunter",           8, 7, 2, 1 },
    { "commander",        6, 10, 1, 1 },
    { "infection form",   1, 1, 64, 0 },
    { "unarmed form",     1, 1, 64, 0 },
    { "armed human form", 2, 3, 12, 0 },
    { "carrier",          3, 4, 4, 0 },
    { "armed elite form", 3, 5, 8, 0 },
    { "sentinel",         2, 1, 64, 0 },   /* O10: the beam from wave 1 (it is the sentinel's only weapon), costed like a jackal */
    { "major sentinel",   3, 4, 8, 0 },
    { "shielded sentinel", 4, 6, 6, 0 },
};
/* The kind of a roster entry: the gameplay kind (firefight_waves.h FF_K_*: 2 grunt, 3 jackal, 4 elite, 5 hunter, 6 flood combat, 7 infection, 8 carrier) and the variant name. */
static inline int ffm_kind_of(unsigned gp_kind, const char *variant) {
    const char *v = variant ? variant : "";
    switch (gp_kind) {
    case 2: return strstr(v, "major") || strstr(v, "specops") ? FFM_K_GRUNT_HIGH : FFM_K_GRUNT;
    case 3: return FFM_K_JACKAL;
    case 4: return strstr(v, "commander") ? FFM_K_COMMANDER : strstr(v, "stealth") ? FFM_K_ELITE_STEALTH : strstr(v, "major") || strstr(v, "specops") ? FFM_K_ELITE_HIGH : FFM_K_ELITE_MINOR;
    case 5: return FFM_K_HUNTER;
    case 7: return FFM_K_INFECTION;
    case 8: return FFM_K_CARRIER;
    case 9: return strstr(v, "shielded") ? FFM_K_SENTINEL_SHIELDED : strstr(v, "major") ? FFM_K_SENTINEL_MAJOR : FFM_K_SENTINEL;
    default: return ffm_weapon_of(v) == FFM_W_NONE ? FFM_K_FLOOD_UNARMED : strstr(v, "elite") ? FFM_K_FLOOD_ELITE : FFM_K_FLOOD_HUMAN;
    }
}

/* ---- the composer ---- */
#define FFM_ENTRIES 20      /* firefight_waves.h FF_ROSTER_MAX */
#define FFM_PLAN_MAX 64
typedef struct { uint8_t kind, weapon; uint16_t override_mask; } ffm_entry_t;   /* override_mask: bit per FFM_W_* the host can give this entry's kind instead of its own weapon */
typedef struct { uint8_t entry, weapon; } ffm_unit_t;                          /* weapon: what it carries (its own, or an override) */
typedef struct { int wave; unsigned count, next; ffm_unit_t unit[FFM_PLAN_MAX]; } ffm_plan_t;

static inline unsigned ffm_budget(int wave) { return 8u + 6u * (unsigned)(wave < 1 ? 1 : wave); }   /* threat points of a wave: wave 1 = 14, wave 10 = 68 */
/* The weapon an entry carries in `wave`: its own when allowed, else the strongest allowed one in its override mask (by tier wave), else -1 (not usable this wave). */
static inline int ffm_weapon_for(const ffm_entry_t *e, int wave) {
    if (ffm_weapon_wave[e->weapon] <= wave) return e->weapon;
    int best = -1;
    for (int w = 1; w < FFM_W_COUNT; w++)
        if ((e->override_mask >> w & 1u) && ffm_weapon_wave[w] <= wave && (best < 0 || ffm_weapon_wave[w] >= ffm_weapon_wave[best])) best = w;
    return best;
}

/* Composes wave `wave` of `count` units over the n roster entries. Deterministic from seed and wave. Rules: kinds from their wave on, at most cap of a kind, a heavy never first, in waves 1-3 at most 2 of a
 * kind that is not the cheapest kind on offer, the cost within the budget leaving the cheapest unit for every unit still to come. When nothing fits (a host whose roster starts high: d40's Covenant has only specops
 * grunts and elites), the cheapest usable entry is taken whatever its kind's wave, so the wave is always full. Returns the units made (count, capped at FFM_PLAN_MAX). */
static inline unsigned ffm_compose_at(ffm_plan_t *p, const ffm_entry_t *e, unsigned n, int wave, int tier, unsigned count, uint32_t seed, unsigned budget_base) {
    memset(p, 0, sizeof(*p));
    p->wave = wave;
    if (!n) return 0;
    if (n > FFM_ENTRIES) n = FFM_ENTRIES;
    if (count > FFM_PLAN_MAX) count = FFM_PLAN_MAX;
    unsigned min_cost = 255, spent = 0, made[FFM_K_COUNT] = { 0 };
    for (unsigned i = 0; i < n; i++) if (ffm_weapon_for(&e[i], tier) >= 0 && ffm_kinds[e[i].kind].wave <= tier && ffm_kinds[e[i].kind].cost < min_cost) min_cost = ffm_kinds[e[i].kind].cost;
    const int relaxed_kinds = min_cost == 255;   /* no kind of this wave on this host: its cheapest kind comes instead */
    if (relaxed_kinds) for (unsigned i = 0; i < n; i++) if (ffm_weapon_for(&e[i], tier) >= 0 && ffm_kinds[e[i].kind].cost < min_cost) min_cost = ffm_kinds[e[i].kind].cost;
    if (min_cost == 255) min_cost = 1;
    const unsigned budget = budget_base > count * min_cost ? budget_base : count * min_cost;
    for (unsigned u = 0; u < count; u++) {
        uint8_t cand[FFM_ENTRIES], weap[FFM_ENTRIES];
        unsigned c = 0, weight = 0;
        const unsigned left = budget - spent, reserve = (count - u - 1u) * min_cost;
        for (unsigned i = 0; i < n; i++) {
            const ffm_kind_t *k = &ffm_kinds[e[i].kind];
            const int w = ffm_weapon_for(&e[i], tier);
            if (w < 0 || (relaxed_kinds ? k->cost != min_cost : k->wave > tier) || made[e[i].kind] >= k->cap || (k->heavy && u == 0)) continue;   /* relaxed: the host's cheapest kind only */
            if (tier <= 3 && k->cost > min_cost && made[e[i].kind] >= 2) continue;
            if (k->cost + reserve > left) continue;
            cand[c] = (uint8_t)i; weap[c] = (uint8_t)w; c++;
            weight += k->cost;   /* the stronger kinds are likelier while the budget allows them */
        }
        if (!c) {   /* nothing fits: the cheapest usable entry (the wave is always full) */
            int best = -1;
            for (unsigned i = 0; i < n; i++) {
                if (ffm_weapon_for(&e[i], tier) < 0) continue;
                if (best < 0 || ffm_kinds[e[i].kind].cost < ffm_kinds[e[best].kind].cost) best = (int)i;
            }
            if (best < 0) best = 0;
            const int w = ffm_weapon_for(&e[best], tier);
            p->unit[u].entry = (uint8_t)best; p->unit[u].weapon = (uint8_t)(w >= 0 ? w : e[best].weapon);
            spent += ffm_kinds[e[best].kind].cost; made[e[best].kind]++;
            continue;
        }
        unsigned r = ff_hash(seed ^ 0x6d1a3c55u, wave, u) % weight, j = 0;
        for (; j + 1 < c && r >= ffm_kinds[e[cand[j]].kind].cost; j++) r -= ffm_kinds[e[cand[j]].kind].cost;
        p->unit[u].entry = cand[j]; p->unit[u].weapon = weap[j];
        spent += ffm_kinds[e[cand[j]].kind].cost; made[e[cand[j]].kind]++;
    }
    p->count = count;
    return count;
}
/* DIFFICULTY (docs/plans/OUTPOST_MISSIONS.md 3.1; Halo: DCE DEPARTURE): the same composer with the kinds, weapons and early-wave rule of wave `tier` (firefight_waves.h ff_kind_wave_at: the step's reach shift)
 * and the threat budget budget_base (ff_budget_at: ffm_budget(wave) x the step's units, so a harder step brings more of the stronger kinds, not only more grunts). The hash and p->wave stay the real wave.
 * ffm_compose is today's: tier = wave, budget ffm_budget(wave), number for number. */
static inline unsigned ffm_compose(ffm_plan_t *p, const ffm_entry_t *e, unsigned n, int wave, unsigned count, uint32_t seed) { return ffm_compose_at(p, e, n, wave, wave, count, seed, ffm_budget(wave)); }
/* The next unit of the wave (round robin past its end: units a short wave left over, a MAYHEM wave's extra). */
static inline const ffm_unit_t *ffm_next(ffm_plan_t *p) {
    if (!p->count) return NULL;
    const ffm_unit_t *u = &p->unit[p->next % p->count];
    p->next++;
    return u;
}

#endif
