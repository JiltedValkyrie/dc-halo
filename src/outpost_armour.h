#ifndef OUTPOST_ARMOUR_H
#define OUTPOST_ARMOUR_H
/* OUTPOST earned armour (Halo: DCE DEPARTURE, not OpenCE: OpenCE has no Firefight, no tiers; docs/archive/outpost/OUTPOST.md 3.7). Portable C (host tested, tests/outpost_armour_test.c).
 * Nobody starts as a Spartan in armour: STORY PROGRESS unlocks the tier (her rule 2026-10-27: MARK V at C05, MARK VI at C15), it is never bought. The tier is derived from the MISSIONS chain mask
 * (outpost_save.h ops_t.chain, contract n = bit n - 1), so it cannot get out of sync; EARNED (SUPPLY earned, never goes down) no longer gates armour.
 *   0 VOLUNTEER (start)               a LOW marine body, male or female (outpost_bodies.h class MARINE_M / MARINE_F; head by the TAG's HEAD ID)
 *   1 MARK V    (C05 THE RUBBLE)      female: the female Spartan cut; male: the Chief's low body; the player's colour
 *   2 MARK VI   (C15 THE SWAMP, the   male: the second armour model (the alternate player body path, level.c alt_chief_prepare); female: her hand cut of it (819 triangles,
 *               first disc 2 contract) outpost_mark_vi_f.py, plan Question F). Both Marks take the player's colour swatch.
 * Save compatibility: the HALOPOST tier byte is kept as a floor (oa_tier_for's `kept`): a save written under the old EARNED rule (150 / 900) is never demoted.
 * The bonuses of each tier are outpost_caps.h (OC_SRC_ARMOUR rows). A missing second armour model (no Halo 2 import) shows MARK V at most; the bonuses of the
 * unlocked tier stay (3.7 "Save").
 * The campaign's SETTINGS > MASTER CHIEF is NOT read in OUTPOST: oa_alt_chief_wanted decides the alternate body from the tier alone. */
#include <stdint.h>
#include "outpost_bodies.h"
#include "outpost_callsigns.h"

enum { OA_VOLUNTEER, OA_MARK_V, OA_MARK_VI, OA_TIERS };
#define OA_CHAIN_MARK_V 5u        /* outpost_chain.h contract 5, THE RUBBLE (the host test pins the name) */
#define OA_CHAIN_MARK_VI 15u      /* outpost_chain.h contract 15, THE SWAMP: the first contract of disc 2 */
#define OA_EARNED_MAX 0xFFFFFFFFu
static const uint8_t oa_unlock_contract[OA_TIERS] = { 0u, OA_CHAIN_MARK_V, OA_CHAIN_MARK_VI };   /* the chain contract whose first clear unlocks the tier (0: from the start) */
static const char *const oa_name[OA_TIERS] = { "VOLUNTEER", "MARK V", "MARK VI" };

static inline int oa_chain_done(uint32_t chain, unsigned n) { return n >= 1u && n <= 32u && (chain >> (n - 1u) & 1u); }
/* The tier the story gives: MARK VI once C15 is cleared, else MARK V once C05 is, else VOLUNTEER (C15 without C05 only happens in an odd save: the max rule). */
static inline unsigned oa_tier_of_chain(uint32_t chain) { return oa_chain_done(chain, OA_CHAIN_MARK_VI) ? OA_MARK_VI : oa_chain_done(chain, OA_CHAIN_MARK_V) ? OA_MARK_V : OA_VOLUNTEER; }
/* The player's tier: the chain's, or the tier byte the save file carries when it is higher (kept: ops_t.tier; an older save's EARNED-rule tier is never demoted). */
static inline unsigned oa_tier_for(uint32_t chain, unsigned kept) { const unsigned t = oa_tier_of_chain(chain), k = kept < OA_TIERS ? kept : OA_VOLUNTEER; return t > k ? t : k; }
/* the tier SHOWN (body, name, page): the second model missing caps it at MARK V; the bonuses use oa_tier_for */
static inline unsigned oa_shown_tier(unsigned tier, int mark_vi_available) { return tier >= OA_MARK_VI && !mark_vi_available ? OA_MARK_V : tier > OA_MARK_VI ? OA_MARK_VI : tier; }
/* EARNED + gain, saturating */
static inline uint32_t oa_add_earned(uint32_t earned, uint32_t gain) { return gain > OA_EARNED_MAX - earned ? OA_EARNED_MAX : earned + gain; }
/* The ARMOUR UP page: the shown tier after a run that took the tier (oa_tier_for) from old to now, or -1 when the shown tier did not change. */
static inline int oa_armour_up(unsigned old_tier, unsigned now_tier, int mark_vi_available) {
    const unsigned a = oa_shown_tier(old_tier, mark_vi_available), b = oa_shown_tier(now_tier, mark_vi_available);
    return b > a ? (int)b : -1;
}
/* The SERVICE bar: the next tier's contract (0 at the top), and the percent of the chain contracts cleared from this tier's contract up to the next one's (100 at the top tier). */
static inline unsigned oa_next_contract(unsigned tier) { return tier + 1u < OA_TIERS ? (unsigned)oa_unlock_contract[tier + 1u] : 0u; }
static inline unsigned oa_service_percent(uint32_t chain, unsigned tier) {
    if (tier + 1u >= OA_TIERS) return 100u;
    const unsigned lo = oa_unlock_contract[tier], hi = oa_unlock_contract[tier + 1u];
    unsigned n = 0;
    for (unsigned c = lo + 1u; c <= hi; c++) n += (unsigned)oa_chain_done(chain, c);
    return n * 100u / (hi - lo);
}

/* The player's body: a body of outpost_bodies.h (OB_*), whether it takes the armour colour, and whether the alternate player body (Mark VI, male) is the model.
 * tag: the player's four characters (the seed of a volunteer's head). */
typedef struct { uint8_t body, spartan, alt_body, tier, grunt; } oa_body_t;
/* A refused callsign (banned or reserved, LOSR itself included: oc_class >= OC_BANNED; a byte edited save can carry one) is a Covenant GRUNT, whatever the tier:
 * the grunt row, pink, no swatch, no alternate Chief (Halo: DCE DEPARTURE). Only the body is overridden: the tag is read, never written, so the saved callsign
 * stays what it was. tag may be an unterminated char[4]. */
static inline oa_body_t oa_body(unsigned shown_tier, int female, const char tag[4]) {
    oa_body_t b = { OB_SPARTAN_M, 1, 0, (uint8_t)shown_tier, 0 };   /* Mark V and Mark VI both wear the player's swatch (the Mark VI's maps carry the copy rows); only the marine does not */
    const char key[5] = { tag ? tag[0] : 0, tag ? tag[1] : 0, tag ? tag[2] : 0, tag ? tag[3] : 0, 0 };
    if (oc_class(key) >= OC_BANNED) { b.body = OB_GRUNT; b.spartan = 0; b.grunt = 1; return b; }
    if (shown_tier == OA_VOLUNTEER) {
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
