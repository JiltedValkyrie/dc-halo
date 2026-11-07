/* OUTPOST achievements (#51, Halo: DCE DEPARTURE, DCE original): which of the 11 OUTPOST rows (profile_save.h PRF_A2_OUTPOST0 + 0..10) the saved OUTPOST progress already satisfies.
 * Portable C (host tested, tests/outpost_ach_test.c). A pure function of ops_t, so a row cannot be missed or earned twice: the caller (profile.h profile_outpost_scan, from outpost_store)
 * hands every set bit to prf_unlock2, which only counts a row the first time. Rows: 0 Suit Up (MARK V), 1 Second Skin (MARK VI), 2 The Long Watch (every contract), 3 Hold the Door (a contract on
 * LEGENDARY), 4 The Weld Holds (every contract on LEGENDARY), 5 A Room with a Door (the BASE is open), 6 Load Bearing (a facility at level 3), 7 Forward Outpost (all six at 3), 8 Millionaire
 * (EARNED 1,000,000), 9 Got to Know You (max affinity: a recruited teammate at the top tier, BONDED; her words), 10 Crush Crush (a recruited roster teammate who can flirt with the player now: oaf_flirt_allowed = ROMANCE ON, the bot flirts, interested in the player's sex, CLOSE or more; Lead's ruling, so a NEVER-list or same-sex recruit does not count). */
#ifndef DCE_OUTPOST_ACH_H
#define DCE_OUTPOST_ACH_H

#include <stdint.h>
#include "outpost_save.h"
#include "outpost_armour.h"
#include "outpost_chain.h"
#include "outpost_affinity.h"
#include "outpost_base.h"
#include "outpost_persona.h"   /* opx_people: who flirts, and with whom */

#define OACH_ROWS 11
#define OACH_MILLION 1000000u

static inline uint32_t oach_mask(const ops_t *o) {
    uint32_t m = 0;
    const unsigned tier = oa_tier_for(o->chain, o->tier);
    if (tier >= OA_MARK_V) m |= 1u << 0;
    if (tier >= OA_MARK_VI) m |= 1u << 1;
    if ((o->chain & OPC_ALL) == OPC_ALL) m |= 1u << 2;
    if (o->legend & OPC_ALL) m |= 1u << 3;
    if ((o->legend & OPC_ALL) == OPC_ALL) m |= 1u << 4;
    if (ops_base_open(o)) m |= 1u << 5;
    unsigned full = 0;
    for (unsigned f = 0; f < OPS_FACILITIES; f++) full += obase_level(o->base, f) >= OBA_LEVELS;
    if (full >= 1u) m |= 1u << 6;
    if (full >= OPS_FACILITIES) m |= 1u << 7;
    if (o->earned >= OACH_MILLION) m |= 1u << 8;
    unsigned top = 0;   /* the best tier of a recruited teammate: the roster (the reward entry too, once recruited) and the friends kept as recruits */
    for (unsigned i = 0; i < OPS_ROSTER; i++) if (o->bot[i].state == OPS_BOT_RECRUITED) { const unsigned t = (unsigned)oaf_tier(o->bot[i].affinity); if (t > top) top = t; }
    for (unsigned i = 0; i < OPS_IMPORTS; i++) if (o->import[i].flags & 1u) { const unsigned t = (unsigned)oaf_tier(o->import[i].affinity); if (t > top) top = t; }
    if (top >= OAF_BONDED) m |= 1u << 9;
    for (unsigned i = 0; i < OPX_BOTS && i < OPS_ROSTER; i++)
        if (o->bot[i].state == OPS_BOT_RECRUITED && oaf_flirt_allowed((o->flags & OPS_F_ROMANCE) != 0, o->bot[i].affinity, opx_people[i].flirt, opx_people[i].interested_in, o->gender, 0)) { m |= 1u << 10; break; }
    return m;
}

#endif
