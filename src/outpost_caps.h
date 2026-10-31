#ifndef OUTPOST_CAPS_H
#define OUTPOST_CAPS_H
/* OUTPOST stat bonuses and their caps (Halo: DCE DEPARTURE, not OpenCE: OpenCE has no Firefight, no recruits, no armour tiers; docs/archive/outpost/OUTPOST.md 3.7).
 * Portable C (host tested, tests/outpost_caps_test.c): integers only (permille), no Dreamcast headers, no float, so there is no SH4ZAM call to make.
 *
 * The rule (her answer, rev 3): armour, base facilities, a bot's affinity and its skill give SMALL bonuses, and no stat may move more than its cap
 * over its base value from all of them together. One table lists every source (oc_sources) and one table every stat's cap (oc_caps); oc_bonus sums
 * the sources an entity has and clamps to the cap, so a number that changes later can never break the cap, and the host test sums every source at
 * its maximum and fails when a stat is over (raw sum) or when the clamp does not hold.
 *
 * Caps: 100 permille (+/-10 %) for every stat but REVIVE TIME, which the plan itself lets stack further (3.2 T4: "stacks with MEDIC to a floor of -40 %";
 * 3.6: MED BAY -15 / -30 / -45 %): its cap is 400 permille, so MED BAY level 3 clamps at -40 %. That is the one place the plan's two sentences disagree
 * ("10 % over everything" and a -45 % MED BAY); the table follows the explicit numbers and the test pins the exception. Change oc_caps to make it 100.
 *
 * Direction: DELAY and TIME stats get SHORTER with a bonus (shield recharge delay, revive time), the others get BIGGER. oc_scale applies it.
 * Replacement, not addition: within one source (armour tier, facility level, affinity tier) the highest level reached counts alone (tier 2's -10 % shield
 * delay REPLACES tier 1's -5 %, plan 3.7), so a row is the total at that level.
 *
 * OUTPOST off (outside OUTPOST, every FIREFIGHT run today): oc_bonus returns 0 and oc_scale returns the base unchanged, pinned by the test. */
#include <stdint.h>

typedef enum { OC_SHIELD_DELAY, OC_MOVE_SPEED, OC_MELEE_DAMAGE, OC_REVIVE_TIME, OC_ACCURACY, OC_TURRET_AIM, OC_STATS } oc_stat_t;
typedef enum { OC_SRC_ARMOUR, OC_SRC_BASE, OC_SRC_AFFINITY, OC_SRC_SKILL, OC_SOURCES } oc_src_t;
enum { OC_WHO_PLAYER = 1, OC_WHO_BOT = 2 };

#define OC_UNIT 1000          /* permille: 1000 is 100 % */
#define OC_CAP_DEFAULT 100    /* +/-10 % */
#define OC_CAP_REVIVE 400     /* the one exception, see above */

/* Skill flags a bot carries (oc_levels_t.skills). The bit values are this file's; the bot skill table (firefight_allies*.h, O3) maps its own ids to them. */
enum { OC_SK_MEDIC = 1, OC_SK_RUNNER = 2, OC_SK_GUNNER = 4 };

typedef struct { uint8_t stat, src, level, who; int16_t permille; } oc_row_t;
/* src's `level`: ARMOUR the tier (1 MARK V, 2 MARK VI); BASE the facility level (0..3); AFFINITY the tier (1..4); SKILL the OC_SK_* flag (level 1 when held). */
static const oc_row_t oc_sources[] = {
    /* armour (plan 3.7 table): shield recharge delay -5 / -10 %, movement +2 / +3 %, melee +0 / +5 % */
    { OC_SHIELD_DELAY, OC_SRC_ARMOUR, 1, OC_WHO_PLAYER, 50 }, { OC_SHIELD_DELAY, OC_SRC_ARMOUR, 2, OC_WHO_PLAYER, 100 },
    { OC_MOVE_SPEED,   OC_SRC_ARMOUR, 1, OC_WHO_PLAYER, 20 }, { OC_MOVE_SPEED,   OC_SRC_ARMOUR, 2, OC_WHO_PLAYER, 30 },
    { OC_MELEE_DAMAGE, OC_SRC_ARMOUR, 2, OC_WHO_PLAYER, 50 },
    /* base (3.6): MED BAY revive -15 / -30 / -45 % (the player's and the bots' revives alike: it clamps at the cap) */
    { OC_REVIVE_TIME, OC_SRC_BASE, 1, OC_WHO_PLAYER | OC_WHO_BOT, 150 }, { OC_REVIVE_TIME, OC_SRC_BASE, 2, OC_WHO_PLAYER | OC_WHO_BOT, 300 },
    { OC_REVIVE_TIME, OC_SRC_BASE, 3, OC_WHO_PLAYER | OC_WHO_BOT, 450 },
    /* affinity (3.2): T3 +5 % accuracy, T4 revive time -20 % when this bot revives */
    { OC_ACCURACY,    OC_SRC_AFFINITY, 3, OC_WHO_BOT, 50 },  { OC_ACCURACY,    OC_SRC_AFFINITY, 4, OC_WHO_BOT, 50 },
    { OC_REVIVE_TIME, OC_SRC_AFFINITY, 4, OC_WHO_BOT, 200 },
};
#define OC_SOURCE_COUNT ((unsigned)(sizeof(oc_sources) / sizeof(oc_sources[0])))

/* skills (3.1): MEDIC revive -25 %, RUNNER +10 % speed, GUNNER +10 % turret aim. Kept apart from oc_sources: one flag, one stat, one amount, and they add (a bot has one skill). */
typedef struct { uint8_t flag, stat; int16_t permille; } oc_skill_t;
static const oc_skill_t oc_skills[] = {
    { OC_SK_MEDIC, OC_REVIVE_TIME, 250 }, { OC_SK_RUNNER, OC_MOVE_SPEED, 100 }, { OC_SK_GUNNER, OC_TURRET_AIM, 100 },
};
#define OC_SKILL_COUNT ((unsigned)(sizeof(oc_skills) / sizeof(oc_skills[0])))

static const int16_t oc_caps[OC_STATS] = { OC_CAP_DEFAULT, OC_CAP_DEFAULT, OC_CAP_DEFAULT, OC_CAP_REVIVE, OC_CAP_DEFAULT, OC_CAP_DEFAULT };
/* true: a bonus makes the number smaller (a delay, a time) */
static inline int oc_shortens(int stat) { return stat == OC_SHIELD_DELAY || stat == OC_REVIVE_TIME; }

/* What an entity has: the levels of each source. Zero everything = nothing. */
typedef struct { uint8_t armour, base_medbay, affinity, skills; } oc_levels_t;

/* The amount one source gives an entity: the highest row of that (stat, source) whose level the entity has reached. Skills: a flag held. */
static inline int oc_source_amount(int stat, int src, int who, const oc_levels_t *lv) {
    int best = 0, best_level = -1;
    if (src == OC_SRC_SKILL) {
        if (!(who & OC_WHO_BOT)) return 0;
        for (unsigned i = 0; i < OC_SKILL_COUNT; i++)
            if (oc_skills[i].stat == stat && (lv->skills & oc_skills[i].flag)) best += oc_skills[i].permille;
        return best;
    }
    const int have = src == OC_SRC_ARMOUR ? lv->armour : src == OC_SRC_BASE ? lv->base_medbay : lv->affinity;
    for (unsigned i = 0; i < OC_SOURCE_COUNT; i++) {
        const oc_row_t *r = &oc_sources[i];
        if (r->stat != stat || r->src != src || !(r->who & who) || r->level > have) continue;
        if ((int)r->level > best_level) { best_level = r->level; best = r->permille; }
    }
    return best;
}

/* The sum of every source clamped to the stat's cap, permille. outpost 0: nothing (FIREFIGHT outside OUTPOST is unchanged). */
static inline int oc_bonus(int outpost, int stat, int who, const oc_levels_t *lv) {
    if (!outpost || stat < 0 || stat >= OC_STATS || !lv) return 0;
    int sum = 0;
    for (int s = 0; s < OC_SOURCES; s++) sum += oc_source_amount(stat, s, who, lv);
    return sum > oc_caps[stat] ? oc_caps[stat] : sum;
}
/* The same without the clamp: what the test compares against the cap, and what the codex card shows before it reads "MAX". */
static inline int oc_bonus_raw(int stat, int who, const oc_levels_t *lv) {
    int sum = 0;
    for (int s = 0; s < OC_SOURCES; s++) sum += oc_source_amount(stat, s, who, lv);
    return sum;
}

/* base * (1 +/- bonus) in integers, rounded to nearest; a shortening stat never below 1 when the base was positive. */
static inline uint32_t oc_scale(uint32_t base, int stat, int bonus_permille) {
    const int32_t f = oc_shortens(stat) ? OC_UNIT - bonus_permille : OC_UNIT + bonus_permille;
    const uint64_t v = ((uint64_t)base * (uint64_t)(f < 0 ? 0 : f) + OC_UNIT / 2u) / OC_UNIT;
    return base && !v ? 1u : (uint32_t)v;
}
/* the float form for the AI's tag numbers: factor to multiply a base with */
static inline float oc_factor(int stat, int bonus_permille) { return (float)(oc_shortens(stat) ? OC_UNIT - bonus_permille : OC_UNIT + bonus_permille) * (1.0f / OC_UNIT); }

/* The top of every source: the levels an entity has at most (player: armour 2, medbay 3; a bot: affinity 4, every skill). For the test and the card's MAX. */
static inline oc_levels_t oc_levels_max(int who) {
    oc_levels_t lv = { 2, 3, 4, OC_SK_MEDIC | OC_SK_RUNNER | OC_SK_GUNNER };
    if (who == OC_WHO_BOT) lv.armour = 0;       /* a bot wears no earned armour */
    return lv;
}
#endif
