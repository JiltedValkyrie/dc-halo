/* OUTPOST, the missions (O6; docs/archive/outpost/OUTPOST.md 3.4). Portable (no KOS), host tested by tests/outpost_missions_test.c. Halo: DCE DEPARTURE, not OpenCE: OpenCE has no Firefight and no story after the campaign.
 * A mission is a CONTRACT: one of the 8 arenas below against one of the 3 sides (firefight_waves.h FF_SIDE_*). It is cleared by the wave 10 victory (level.c firefight_mission_clear); ENDLESS is score, not a clear.
 * The 24 contracts are bits arena * 3 + side of HALOPOST's mask (outpost_save.h ops_contract_bit; the arena order is plan 3.4's, the same as outpost_roster_data.h opr_arena_names).
 * The open graph: LANDFALL is open from the start; clearing arena n on any side opens arena n + 1; TERMINUS opens when arenas 1 to 7 have each been cleared on at least one side. Every contract of an open arena is open.
 * What a first clear unlocks (a bot, the BASE, a facility slot, the reward) is the roster table's (outpost_roster_data.h opr_contract_unlock), granted by d2's hub at the clear event.
 * The text is original, ASCII, at most OPM_LINE (38) characters a line like the chat; the setting is the story bible's (2554, the Alpha Halo debris at Basis, the detachment's outpost). */
#ifndef DCE_OUTPOST_MISSIONS_H
#define DCE_OUTPOST_MISSIONS_H

#include <stdint.h>
#include "firefight.h"   /* the arena rows and the ARENA row's picks */

#define OPM_SIDES 3       /* FLOOD, COVENANT, QUARANTINE */
#define OPM_LINE 38
#define OPM_NONE 0xFFu
enum { OPM_LANDFALL, OPM_SALT_PAN, OPM_KESTREL_YARD, OPM_VARGA_RING, OPM_LOW_CAIRN, OPM_DEAD_LIGHT, OPM_PURGATORY, OPM_TERMINUS, OPM_ARENAS };
#define OPM_CONTRACTS (OPM_ARENAS * OPM_SIDES)

typedef struct {
    const char *name;
    uint8_t row;             /* firefight.h ff_arenas: the flat arena */
    uint8_t bsp_pick;        /* the ARENA row's real-level version, played where the host has it (LANDFALL: b30's beach), else OPM_NONE */
    const char *brief[2];    /* the CONTRACT page's first two lines; the third is the side's (opm_side_brief) */
    const char *debrief[2];  /* shown after the clear; [1] may be NULL */
} opm_arena_t;

static const opm_arena_t opm_arenas[OPM_ARENAS] = {
    { "LANDFALL", FF_ARENA_LANDFALL, 2, { "OUTPOST CALLING. DROP ZONE IS HOT.", "HOLD THE FIELD FOR TEN WAVES." },
      { "FIELD HELD. THE OUTPOST HAS A FLOOR.", NULL } },
    { "SALT PAN", FF_ARENA_SALT_PAN, OPM_NONE, { "A DRY FLAT. NOTHING TO HIDE BEHIND.", "LONG SIGHT LINES. MAKE THEM COUNT." },
      { "THE FLAT IS QUIET. SURVEY MOVES IN.", NULL } },
    { "KESTREL YARD", FF_ARENA_KESTREL_YARD, OPM_NONE, { "OLD SHIPYARD, NEW ENEMY.", "REEF KNOWS WHERE EVERY BEAM IS." },
      { "YARD SECURED. ROOM FOR A REAL BASE.", NULL } },
    { "VARGA RING", FF_ARENA_VARGA_RING, OPM_NONE, { "A DEAD REFINERY. NARROW LANES.", "KILN SAYS MIND THE PILLARS." },
      { "THE RING IS OURS. KILN IS SMILING.", NULL } },
    { "LOW CAIRN", FF_ARENA_LOW_CAIRN, OPM_NONE, { "ROCK FIELD BY THE OLD DIG SITE.", "QUILL WALKED THIS GROUND BEFORE." },
      { "DIG SITE HELD. THE SURVEY IS BACK.", NULL } },
    { "DEAD LIGHT", FF_ARENA_DEAD_LIGHT, OPM_NONE, { "THE LAMPS ARE OUT.", "WATCH YOUR SIX AND YOUR BATTERY." },
      { "LIGHTS BACK ON. NOBODY LEFT BEHIND.", NULL } },
    { "PURGATORY", FF_ARENA_PURGATORY, OPM_NONE, { "THEY KEEP COMING. SO DO WE.", "ONE MORE BEFORE THE END." },
      { "THEY STOPPED COMING. FOR NOW.", NULL } },
    { "TERMINUS", FF_ARENA_TERMINUS, OPM_NONE, { "LAST LINE. LOW GRAVITY, HIGH NOISE.", "NOBODY LEAVES." },
      { "LAST HOLD SECURED. THE SITE IS OURS.", "THE OLD SIM CORE IS BACK ONLINE." } },
};
/* The CONTRACT page's third line: what the side is (firefight_waves.h FF_SIDE_* order). */
static const char *const opm_side_brief[OPM_SIDES] = {
    "CONTACT: FLOOD. DO NOT LET THEM CLOSE.",
    "CONTACT: COVENANT REMNANT FORCES.",
    "CONTACT: QUARANTINE. ALL OF THEM.",
};

static inline uint32_t opm_bit(unsigned arena, unsigned side) { return arena < OPM_ARENAS && side < OPM_SIDES ? 1u << (arena * OPM_SIDES + side) : 0u; }
static inline int opm_done(uint32_t contracts, unsigned arena, unsigned side) { return (contracts & opm_bit(arena, side)) != 0; }
static inline int opm_cleared(uint32_t contracts, unsigned arena) { return arena < OPM_ARENAS && (contracts >> (arena * OPM_SIDES) & 7u) != 0; }
/* The open graph (plan 3.4). */
static inline int opm_open(uint32_t contracts, unsigned arena) {
    if (arena >= OPM_ARENAS) return 0;
    if (arena == OPM_LANDFALL) return 1;
    if (arena < OPM_TERMINUS) return opm_cleared(contracts, arena - 1u);
    for (unsigned a = 0; a < OPM_TERMINUS; a++) if (!opm_cleared(contracts, a)) return 0;
    return 1;
}
static inline unsigned opm_open_mask(uint32_t contracts) { unsigned m = 0; for (unsigned a = 0; a < OPM_ARENAS; a++) if (opm_open(contracts, a)) m |= 1u << a; return m; }
static inline unsigned opm_cleared_count(uint32_t contracts) { unsigned n = 0; for (unsigned b = 0; b < OPM_CONTRACTS; b++) n += contracts >> b & 1u; return n; }

/* The ARENA row's pick that plays mission `arena` on a host offering `host_picks` (level.c level_firefight_arenas): the real-level version when the host has it, else the flat row. */
static inline int opm_pick(unsigned arena, unsigned host_picks) {
    if (arena >= OPM_ARENAS) return -1;
    const opm_arena_t *m = &opm_arenas[arena];
    if (m->bsp_pick != OPM_NONE && (host_picks >> m->bsp_pick & 1u)) return m->bsp_pick;
    return ff_row_pick(m->row);
}
/* The mission a run's pick plays, -1 for none (HIGH GROUND, ICEFALL, WHITEOUT: real-level arenas no mission uses). */
static inline int opm_of_pick(int pick) {
    for (unsigned a = 0; a < OPM_ARENAS; a++) {
        const opm_arena_t *m = &opm_arenas[a];
        if (pick == ff_row_pick(m->row) || (m->bsp_pick != OPM_NONE && pick == (int)m->bsp_pick)) return (int)a;
    }
    return -1;
}
/* The ARENA row's picks the open missions use on this host (the old eight-mission table; the STORY chain is outpost_chain.h). */
static inline unsigned opm_picks_open(uint32_t contracts, unsigned host_picks) {
    unsigned picks = 0;
    for (unsigned a = 0; a < OPM_ARENAS; a++) {
        const int p = opm_pick(a, host_picks);
        if (p >= 0 && opm_open(contracts, a) && (host_picks >> p & 1u)) picks |= 1u << p;
    }
    return picks;
}
/* The CONTRACT page's three lines (out[0..2]); NULL lines for an arena or side out of range. */
static inline void opm_briefing(unsigned arena, unsigned side, const char *out[3]) {
    out[0] = arena < OPM_ARENAS ? opm_arenas[arena].brief[0] : NULL;
    out[1] = arena < OPM_ARENAS ? opm_arenas[arena].brief[1] : NULL;
    out[2] = side < OPM_SIDES ? opm_side_brief[side] : NULL;
}

#endif
