/* OUTPOST, the end of a run (docs/archive/outpost/OUTPOST.md 3.4, 3.6, 3.7): what a finished FIREFIGHT run earns, and what a first clear unlocks. Pure C, host tested by tests/outpost_run_test.c. Halo: DCE DEPARTURE, not OpenCE.
 * SUPPLY per run = score / 100, +10 for a wave 10 clear, +2 per medal, +25 the first time a contract is cleared (plan 3.7; placeholders until a boot shows real HALOFIRE scores). EARNED (the lifetime total; the
 * armour tiers follow the story chain instead, outpost_armour.h) grows by the same amount; BALANCE (ops_t.supply) is spent on the base. A first clear unlocks what outpost_roster_data.h opr_contract_unlock says: a bot (roster id,
 * row + 1), the BASE (opened by the KESTREL YARD clear itself, outpost_save.h ops_base_open) or a facility slot. level.c firefight_outpost_award calls orun_award once per run, 77's firefight_mission_clear
 * having set the contract bits. */
#ifndef DCE_OUTPOST_RUN_H
#define DCE_OUTPOST_RUN_H

#include <stdint.h>
#include "outpost_save.h"
#include "outpost_armour.h"
#include "outpost_roster_data.h"
#include "outpost_base.h"   /* obase_run_supply: the one formula */
#include "outpost_affinity.h"   /* OAF_MAX */

#define ORUN_SUPPLY_PER_SCORE 100u
#define ORUN_SUPPLY_CLEAR 10u
#define ORUN_SUPPLY_MEDAL 2u
#define ORUN_SUPPLY_FIRST_CLEAR 25u

static inline uint32_t orun_supply(uint32_t score, int won, unsigned medals, int first_clear, unsigned waves_cleared) {
    return obase_run_supply(score, won, medals, first_clear, waves_cleared);   /* 69's: score / 100, +10 the clear, +2 a medal, +25 the first clear, +1 a cleared wave on a failed run, never past 99,999 */
}

/* The trust byte after a run: `raw_after` is oaf_commit's answer (the run's gain, +8 at most, x1.5 with a shared interest), the gain is multiplied by COMMS (obase_comms_gain_pm: 1000 + 100 per level, permille) and rounded half up; never past 100. */
static inline unsigned orun_trust(unsigned before, unsigned raw_after, unsigned comms_pm) {
    const unsigned raw = raw_after > before ? raw_after - before : 0u;
    const unsigned after = before + (raw * comms_pm + 500u) / 1000u;
    return after > OAF_MAX ? (unsigned)OAF_MAX : after;
}

typedef struct {
    uint32_t supply;       /* gained now */
    int unlocked;          /* the roster row (0-based) a first clear unlocked, -1 for none */
    int base_opened;       /* the first clear opened the BASE */
    int upgrade_slot;      /* ... or a facility upgrade slot */
    uint32_t earned_before;
} orun_result_t;

/* Applies a finished run: SUPPLY and EARNED, the tier (from the chain), and (first_clear, `unlock` = a roster id 1..21, OPR_UNLOCK_BASE, OPR_UNLOCK_UPGRADE or 0) the unlock. A run that never reached wave 1 earns nothing. */
static inline void orun_award_unlock(ops_t *o, uint32_t score, unsigned wave, int won, unsigned medals, int first_clear, unsigned unlock, orun_result_t *out) {
    orun_result_t r;
    r.supply = 0; r.unlocked = -1; r.base_opened = r.upgrade_slot = 0; r.earned_before = o->earned;
    if (wave >= 1) {
        r.supply = orun_supply(score, won, medals, first_clear, wave - 1u);   /* `wave` = the wave the run ended in: the waves before it were cleared (a death inside the break between two waves counts one short) */
        ops_add_supply(o, r.supply);
        ops_add_earned(o, r.supply);
        if (first_clear) {
            const unsigned u = unlock;
            if (u == OPR_UNLOCK_BASE) r.base_opened = 1;
            else if (u == OPR_UNLOCK_UPGRADE) r.upgrade_slot = 1;
            else if (u >= 1 && u <= OPS_ROSTER && ops_bot_unlock(o, u - 1u)) r.unlocked = (int)u - 1;
        }
        for (int s = 0; s < OPS_SLOTS; s++) {   /* the bots that flew with you: one more run */
            const unsigned id = o->slot[s];
            if (id < OPS_ROSTER && o->bot[id].runs < 65535u) o->bot[id].runs++;
        }
    }
    o->tier = (uint8_t)oa_tier_for(o->chain, o->tier);   /* the story's tier (the chain mask level.c set before this call), never below the save's own byte */
    *out = r;
}
/* The old arena x side keys (contract = arena * 3 + side, outpost_roster_data.h opr_contract_unlock). */
static inline void orun_award(ops_t *o, uint32_t score, unsigned wave, int won, unsigned medals, int first_clear, unsigned contract, orun_result_t *out) {
    orun_award_unlock(o, score, wave, won, medals, first_clear, opr_unlock_of(contract), out);
}

#endif
