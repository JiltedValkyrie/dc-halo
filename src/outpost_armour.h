#ifndef OUTPOST_ARMOUR_H
#define OUTPOST_ARMOUR_H
/* OUTPOST earned armour (Halo: DCE DEPARTURE, not OpenCE: OpenCE has no Firefight, no tiers; docs/plans/OUTPOST.md 3.7). Portable C (host tested, tests/outpost_armour_test.c).
 * Nobody starts as a Spartan in armour: a lifetime EARNED total (HALOPOST, never goes down, SUPPLY earned per run) unlocks the tier, it is never bought.
 *   0 VOLUNTEER (EARNED 0)   a LOW marine body, male or female (outpost_bodies.h class MARINE_M / MARINE_F; head by the TAG's HEAD ID)
 *   1 MARK V    (EARNED 150) female: the female Spartan cut; male: the Chief's low body; the player's colour
 *   2 MARK VI   (EARNED 900) male: the second armour model (the alternate player body path, level.c alt_chief_prepare); female: her hand cut of it (819 triangles,
 *                            outpost_mark_vi_f.py, plan Question F). Both Marks take the player's colour swatch. The thresholds are placeholders (about 4-5 runs, about 20 runs).
 * The bonuses of each tier are outpost_caps.h (OC_SRC_ARMOUR rows). A missing second armour model (no Halo 2 import) shows MARK V at most; EARNED keeps counting
 * and the bonuses of the earned tier stay (3.7 "Save").
 * The campaign's SETTINGS > MASTER CHIEF is NOT read in OUTPOST: oa_alt_chief_wanted decides the alternate body from the tier alone. */
#include <stdint.h>
#include "outpost_bodies.h"

enum { OA_VOLUNTEER, OA_MARK_V, OA_MARK_VI, OA_TIERS };
#define OA_EARNED_MARK_V 150u
#define OA_EARNED_MARK_VI 900u
#define OA_EARNED_MAX 0xFFFFFFFFu
static const uint32_t oa_threshold[OA_TIERS] = { 0u, OA_EARNED_MARK_V, OA_EARNED_MARK_VI };
static const char *const oa_name[OA_TIERS] = { "VOLUNTEER", "MARK V", "MARK VI" };

static inline unsigned oa_tier_for(uint32_t earned) { return earned >= OA_EARNED_MARK_VI ? OA_MARK_VI : earned >= OA_EARNED_MARK_V ? OA_MARK_V : OA_VOLUNTEER; }
/* the tier SHOWN (body, name, page): the second model missing caps it at MARK V; the bonuses use oa_tier_for (earned) */
static inline unsigned oa_shown_tier(unsigned tier, int mark_vi_available) { return tier >= OA_MARK_VI && !mark_vi_available ? OA_MARK_V : tier > OA_MARK_VI ? OA_MARK_VI : tier; }
/* EARNED + gain, saturating */
static inline uint32_t oa_add_earned(uint32_t earned, uint32_t gain) { return gain > OA_EARNED_MAX - earned ? OA_EARNED_MAX : earned + gain; }
/* The ARMOUR UP page: the shown tier after a run that took EARNED from old to now, or -1 when the shown tier did not change. */
static inline int oa_armour_up(uint32_t old_earned, uint32_t now_earned, int mark_vi_available) {
    const unsigned a = oa_shown_tier(oa_tier_for(old_earned), mark_vi_available), b = oa_shown_tier(oa_tier_for(now_earned), mark_vi_available);
    return b > a ? (int)b : -1;
}
/* The SERVICE bar: percent of the way from this tier's threshold to the next (100 at the top tier), and the next threshold (0 at the top). */
static inline unsigned oa_next_at(uint32_t earned) { const unsigned t = oa_tier_for(earned); return t + 1 < OA_TIERS ? (unsigned)oa_threshold[t + 1] : 0u; }
static inline unsigned oa_service_percent(uint32_t earned) {
    const unsigned t = oa_tier_for(earned);
    if (t + 1 >= OA_TIERS) return 100u;
    return (unsigned)(((uint64_t)(earned - oa_threshold[t]) * 100u) / (oa_threshold[t + 1] - oa_threshold[t]));
}

/* The player's body: a body of outpost_bodies.h (OB_*), whether it takes the armour colour, and whether the alternate player body (Mark VI, male) is the model.
 * tag: the player's three characters (the seed of a volunteer's head). */
typedef struct { uint8_t body, spartan, alt_body, tier; } oa_body_t;
static inline oa_body_t oa_body(unsigned shown_tier, int female, const char tag[3]) {
    oa_body_t b = { OB_SPARTAN_M, 1, 0, (uint8_t)shown_tier };   /* Mark V and Mark VI both wear the player's swatch (the Mark VI's maps carry the copy rows); only the marine does not */
    if (shown_tier == OA_VOLUNTEER) {
        const char key[4] = { tag ? tag[0] : 0, tag ? tag[1] : 0, tag ? tag[2] : 0, 0 };
        const ob_look_t l = ob_look(ob_class_of(0, female), ob_seed(key, 0));
        b.body = l.body; b.spartan = 0;
    } else if (female) b.body = shown_tier >= OA_MARK_VI ? OB_SPARTAN_F_MARK_VI : OB_SPARTAN_F;   /* her approved cut of the Mark VI (tools/assets/outpost_mark_vi_f.py) */
    else b.alt_body = shown_tier >= OA_MARK_VI;
    return b;
}
/* In OUTPOST the alternate player body follows the tier alone; outside it the campaign setting (menu MASTER CHIEF) decides. */
static inline int oa_alt_chief_wanted(int outpost, int campaign_setting, const oa_body_t *b) { return outpost ? (b && b->alt_body) : campaign_setting; }
/* A Spartan tier takes the player's colour (the profile's slider); a marine has no armour palette (no colour copy). */
static inline int oa_takes_colour(const oa_body_t *b) { return b && b->spartan; }
#endif
