/* OUTPOST, the team (docs/plans/OUTPOST.md 3.1): the ROSTER page's seats become the match's bots. Halo: DCE DEPARTURE, not OpenCE. Pure C, host tested by tests/outpost_team_test.c.
 * ot_apply fills firefight_allies.h's slot tables (ffa_name, ffa_argb and everything keyed by the callsign: the skills, the bodies, the tags) from HALOPOST's seats: the recruited bots in seats 1 to 3, in order,
 * packed to the front (no gaps: a bot needs the slot before it), and caps the match's bots at that count. ot_clear puts today's three companions back (campaign-style FIREFIGHT, the codex). */
#ifndef DCE_OUTPOST_TEAM_H
#define DCE_OUTPOST_TEAM_H

#include <stdint.h>
#include "firefight_allies.h"
#include "outpost_save.h"
#include "outpost_roster_data.h"

/* The voice (53's outpost_voice.h numbering: male 0 perez, 1 aussie, 2 timid, 3 cross, 4 sgt_gruff, 5 sgt_cautious; female 6 tough, 7 sassy) of a roster row: its voice_bank field (9d's OPR_VOICE_*), or -1 when the row has
 * none a bank maps to (the caller picks one by gender and the callsign's checksum, ov_pick). */
static inline int ot_voice_of(const opr_row_t *r) {
    static const int8_t map[OPR_VOICE_CE_CHIEF_HURT] = { 6, 7, 0, 1, 2, 3, 4, 5 };   /* tough, sassy, perez, aussie, timid, cross, gruff, cautious */
    return r->voice_bank < OPR_VOICE_CE_CHIEF_HURT ? map[r->voice_bank] : -1;
}

static inline void ot_clear(void) {
    for (int k = 0; k < 3; k++) { ffa_slot_callsign[k] = NULL; ffa_slot_argb[k] = 0; ffa_slot_id[k] = -1; }
    ffa_team_cap = -1;
}
/* Returns the bots the team has (0..3). */
static inline unsigned ot_apply(const ops_t *o) {
    ot_clear();
    unsigned n = 0;
    for (unsigned s = 0; s < OPS_SLOTS; s++) {
        const unsigned id = o->slot[s];
        if (id >= OPS_ROSTER || id >= OPR_COUNT || o->bot[id].state != OPS_BOT_RECRUITED) continue;
        ffa_slot_callsign[n] = opr_rows[id].callsign;
        ffa_slot_id[n] = (int8_t)id;
        ffa_slot_argb[n] = (opr_rows[id].flags & OPR_F_FIXED_COLOUR) ? opr_rows[id].argb : 0u;   /* a seeded recruit takes its body's colour at the squad prepare (level.c) */
        n++;
    }
    ffa_team_cap = (int)n;
    return n;
}

#endif
