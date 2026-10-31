/* OUTPOST MISSIONS, the chain (M3; docs/archive/outpost/OUTPOST_MISSIONS.md 2.1, 6 and 12). Portable (no KOS), host tested by tests/outpost_chain_test.c. Halo: DCE DEPARTURE, not OpenCE: OpenCE has no Firefight
 * and no story after the campaign, so there is no OpenCE behaviour to keep for the list; what a contract spawns and how it fights stays the campaign's own code, as in FIREFIGHT today.
 * 27 contracts in one linear chain, in the Halo CE campaign order, split by disc (1 to 14 on disc 1, 15 to 27 on disc 2) with a Halo 2 simulation (WAR GAMES) inside each disc. A contract is a place
 * (a piece of a level: the arena_bake.py row that carries the same contract number, a resident ARENA row for the four free-play pieces, a disc file for the others, src/firefight_arena_file.h),
 * a side, a star rating and (SIM) a Halo 2 pick. Contract n opens when n - 1 is cleared; the disc 2 chain needs disc 1's clears from the same HALOPOST (the mask is one number).
 * This header is the chain table and its rules only: the HALOPOST tail is outpost_save.h (ops_chain_*), the STORY pages (menu.c, menu_draw.c) and level.c's host selection read this. The old 8 x 3 table
 * (outpost_missions.h) is untouched until the page that uses it is rewritten. Text is upper case ASCII, at most OPC_LINE (38) characters a line. */
#ifndef DCE_OUTPOST_CHAIN_H
#define DCE_OUTPOST_CHAIN_H

#include <stdint.h>
#include <string.h>

#define OPC_CONTRACTS 27
#define OPC_PICK_FILE 0xFFu        /* a file piece has no ARENA pick: firefight.h OPC_PICK_FILE (this header includes no firefight header, so the menu code can include it on the host without SH4ZAM; the test pins it) */
#define OPC_DISC1_LAST 14
#define OPC_LINE 38
#define OPC_ALL ((1u << OPC_CONTRACTS) - 1u)
#define OPC_UNLOCK_NONE 0u
#define OPC_UNLOCK_BASE 0xF0u      /* outpost_roster_data.h OPR_UNLOCK_BASE / OPR_UNLOCK_UPGRADE (the same values; this header does not include the roster) */
#define OPC_UNLOCK_UPGRADE 0xF1u

/* The sides of the chain, in her order (section 11). QUARANTINE is Covenant and Flood together with a few sentinels: firefight_waves.h FF_SIDE_QUARANTINE, its make-up per contract the mix column below. */
enum { OPC_COVENANT, OPC_FLOOD, OPC_QUARANTINE, OPC_SIDES };
static const char *const opc_side_names[OPC_SIDES] = { "COVENANT", "FLOOD", "QUARANTINE" };
enum { OPC_FF_FLOOD, OPC_FF_COVENANT, OPC_FF_QUARANTINE };   /* firefight_waves.h FF_SIDE_* in this order (the test pins it) */
static inline int opc_ff_side(unsigned side) { return side == OPC_COVENANT ? OPC_FF_COVENANT : side == OPC_FLOOD ? OPC_FF_FLOOD : OPC_FF_QUARANTINE; }

enum { OPC_F_SIM = 1, OPC_F_MAYHEM = 2, OPC_F_REWARD = 4 };   /* SIM: a Halo 2 map; MAYHEM: the last wave runs MAYHEM; REWARD: the first clear brings the reward (CHIEF (SIM), contract 27 THE LAST RUN) */

/* GUESTS (her rules 2026-10-27, docs/archive/outpost/OUTPOST_MISSIONS.md 11.1; Halo: DCE DEPARTURE): a named Covenant elite put into the contract's waves from a given wave on, on top of the normal mix (it replaces
 * one normal elite: firefight_mix.h ffm_add_guests). One a wave; a COMMANDER guest as many as FF_SWORD_GUESTS_BY_DIFFICULTY (firefight_mix.h). A guest the host map lacks is skipped with a log line (level.c),
 * except the commander, which falls back to the Spec Ops plasma rifle elite where the host has that. The names are the actor variants' last part (firefight_waves.h ff_roster_covenant). Besides this column,
 * every QUARANTINE run (contract or free play) and every free-play COVENANT run has the sword commander from wave 8 (firefight_mix.h FFM_SWORD_GUEST_WAVE). */
enum { OPC_G_NONE, OPC_G_SPECOPS_NEEDLER, OPC_G_SPECOPS_PLASMA, OPC_G_STEALTH, OPC_G_COMMANDER, OPC_GUESTS };
static const char *const opc_guest_variants[OPC_GUESTS] = { "", "elite specops needler", "elite specops plasma rifle", "stealth elite plasma rifle", "elite commander energy sword" };
#define OPC_GUEST_SLOTS 2
typedef struct { uint8_t wave, unit; } opc_guest_t;   /* unit OPC_G_*; wave: the first wave it comes (0 / OPC_G_NONE: no guest) */
/* QUARANTINE's fixed make-up of a contract: Covenant, Flood, sentinel shares in percent (sum 100; firefight_mix.h FFM_G_* order). KEYES has no sentinels (her section 11 line), so its sentinel share is 0. */
enum { OPC_MIX_COVENANT, OPC_MIX_FLOOD, OPC_MIX_SENTINEL, OPC_MIXES };

typedef struct {
    const char *level;     /* the Halo CE level, or the simulator */
    const char *place;     /* the contract's name */
    const char *map;       /* the host map id on its disc (the piece's own map; SIM: the host the Halo 2 arena is staged beside) */
    const char *bsp;       /* the piece's BSP (arena_bake.py), NULL for a SIM contract */
    uint8_t side, stars, disc, flags;
    uint8_t pick;          /* the ARENA row's pick for a free-play piece (2..5) and a SIM contract (firefight.h FF_PICK_H2 ..), else OPC_PICK_FILE: a file piece */
    uint8_t unlock;        /* what a first clear unlocks: a roster id (1..21), OPC_UNLOCK_BASE, OPC_UNLOCK_UPGRADE or none */
    uint8_t mix[OPC_MIXES];   /* QUARANTINE: the fixed Covenant / Flood / sentinel shares (%); 0 0 0 for the other sides */
    opc_guest_t guest[OPC_GUEST_SLOTS];   /* GUESTS: the contract's named elites (none: zeros) */
} opc_contract_t;

/* Index n - 1 is contract n. The SIM contracts are the story's (docs/archive/outpost/OUTPOST_STORY_M4.md): WAR GAMES 1 is MIDSHIP (pick 14), 2 ZANZIBAR (13), 3 LOCKOUT (12), 4 IVORY TOWER (15); the host test pins that each is a
 * Halo 2 pick used once. The unlocks are the story's table (one a contract, each granted once): 19 people, the BASE at 5, the facility slot at 14, CHIEF (SIM) at 27; a SIM contract and 24 to 26 unlock nothing. */
static const opc_contract_t opc_contracts[OPC_CONTRACTS] = {
    { "THE PILLAR OF AUTUMN", "MESS HALL", "a10", "a10b", OPC_COVENANT, 1, 1, 0, OPC_PICK_FILE, 2, { 0, 0, 0 }, { { 0, OPC_G_NONE } } },
    { "THE PILLAR OF AUTUMN", "LIFEBOAT BAY", "a10", "a10e", OPC_COVENANT, 1, 1, 0, OPC_PICK_FILE, 3, { 0, 0, 0 }, { { 0, OPC_G_NONE } } },
    { "HALO", "CRASH SITE", "a30", "a30_a", OPC_COVENANT, 1, 1, 0, OPC_PICK_FILE, 11, { 0, 0, 0 }, { { 0, OPC_G_NONE } } },
    { "HALO", "THE CLIFFSIDE", "a30", "a30_b", OPC_COVENANT, 1, 1, 0, OPC_PICK_FILE, 16, { 0, 0, 0 }, { { 0, OPC_G_NONE } } },
    { "HALO", "THE RUBBLE", "a30", "a30_b", OPC_COVENANT, 2, 1, 0, OPC_PICK_FILE, OPC_UNLOCK_BASE, { 0, 0, 0 }, { { 0, OPC_G_NONE } } },
    { "THE SIMULATOR", "WAR GAMES 1", "b30", NULL, OPC_COVENANT, 2, 1, OPC_F_SIM, 14, OPC_UNLOCK_NONE, { 0, 0, 0 }, { { 0, OPC_G_NONE } } },
    { "THE TRUTH AND RECONCILIATION", "GRAV LIFT FIELD", "a50", "a50_exterior", OPC_COVENANT, 2, 1, 0, OPC_PICK_FILE, 15, { 0, 0, 0 }, { { 0, OPC_G_NONE } } },
    { "THE TRUTH AND RECONCILIATION", "SHUTTLE BAY", "a50", "a50_hangar", OPC_COVENANT, 2, 1, 0, OPC_PICK_FILE, 14, { 0, 0, 0 }, { { 7, OPC_G_STEALTH } } },
    { "THE SILENT CARTOGRAPHER", "LANDFALL", "b30", "b30a", OPC_COVENANT, 2, 1, 0, 2, 4, { 0, 0, 0 }, { { 0, OPC_G_NONE } } },
    { "THE SILENT CARTOGRAPHER", "HIGH GROUND", "b30", "b30a", OPC_COVENANT, 2, 1, 0, 3, 7, { 0, 0, 0 }, { { 0, OPC_G_NONE } } },
    { "THE SILENT CARTOGRAPHER", "SECURITY CENTRE", "b30", "b30b", OPC_COVENANT, 3, 1, 0, OPC_PICK_FILE, 18, { 0, 0, 0 }, { { 6, OPC_G_STEALTH } } },
    { "ASSAULT ON THE CONTROL ROOM", "BRIDGE CANYON", "b40", "b40_b", OPC_COVENANT, 3, 1, 0, OPC_PICK_FILE, 6, { 0, 0, 0 }, { { 0, OPC_G_NONE } } },
    { "ASSAULT ON THE CONTROL ROOM", "CONTROL ROOM APPROACH", "b40", "b40_c", OPC_COVENANT, 3, 1, 0, OPC_PICK_FILE, 17, { 0, 0, 0 }, { { 7, OPC_G_STEALTH } } },
    { "THE SIMULATOR", "WAR GAMES 2", "b30", NULL, OPC_COVENANT, 3, 1, OPC_F_SIM, 13, OPC_UNLOCK_UPGRADE, { 0, 0, 0 }, { { 8, OPC_G_COMMANDER } } },
    { "343 GUILTY SPARK", "THE SWAMP", "c10", "c10_exteriora", OPC_FLOOD, 2, 2, 0, OPC_PICK_FILE, 8, { 0, 0, 0 }, { { 0, OPC_G_NONE } } },
    { "343 GUILTY SPARK", "THE FACILITY YARD", "c10", "c10_exteriorb", OPC_FLOOD, 3, 2, 0, OPC_PICK_FILE, 13, { 0, 0, 0 }, { { 0, OPC_G_NONE } } },
    { "THE LIBRARY", "THE STACKS", "c20", "c20_2", OPC_FLOOD, 3, 2, 0, OPC_PICK_FILE, 9, { 0, 0, 0 }, { { 0, OPC_G_NONE } } },
    { "THE LIBRARY", "INDEX VAULT", "c20", "c20_4", OPC_FLOOD, 3, 2, 0, OPC_PICK_FILE, 5, { 0, 0, 0 }, { { 0, OPC_G_NONE } } },
    { "THE SIMULATOR", "WAR GAMES 3", "c40", NULL, OPC_FLOOD, 3, 2, OPC_F_SIM, 12, OPC_UNLOCK_NONE, { 0, 0, 0 }, { { 0, OPC_G_NONE } } },
    { "TWO BETRAYALS", "ICEFALL", "c40", "c40_a", OPC_QUARANTINE, 3, 2, 0, 4, 19, { 40, 40, 20 }, { { 0, OPC_G_NONE } } },
    { "TWO BETRAYALS", "WHITEOUT", "c40", "c40_a", OPC_QUARANTINE, 3, 2, 0, 5, 20, { 40, 40, 20 }, { { 0, OPC_G_NONE } } },
    { "TWO BETRAYALS", "THE GENERATOR", "c40", "c40_a3", OPC_QUARANTINE, 4, 2, 0, OPC_PICK_FILE, 10, { 40, 40, 20 }, { { 7, OPC_G_COMMANDER } } },
    { "KEYES", "SHUTTLE BAY, FLOODED", "d20", "d20_hangar", OPC_QUARANTINE, 4, 2, 0, OPC_PICK_FILE, 12, { 35, 65, 0 }, { { 6, OPC_G_SPECOPS_PLASMA } } },
    { "KEYES", "THE CONTROL DECK", "d20", "d20_control", OPC_QUARANTINE, 4, 2, 0, OPC_PICK_FILE, OPC_UNLOCK_NONE, { 50, 50, 0 }, { { 5, OPC_G_SPECOPS_NEEDLER } } },
    { "THE SIMULATOR", "WAR GAMES 4", "c40", NULL, OPC_QUARANTINE, 4, 2, OPC_F_SIM, 15, OPC_UNLOCK_NONE, { 40, 40, 20 }, { { 0, OPC_G_NONE } } },
    { "THE MAW", "ENGINE ROOM", "d40", "d40e", OPC_QUARANTINE, 4, 2, 0, OPC_PICK_FILE, OPC_UNLOCK_NONE, { 40, 40, 20 }, { { 5, OPC_G_SPECOPS_PLASMA } } },
    { "THE MAW", "THE LAST RUN", "d40", "d40h", OPC_QUARANTINE, 4, 2, OPC_F_MAYHEM | OPC_F_REWARD, OPC_PICK_FILE, 21, { 40, 40, 20 }, { { 5, OPC_G_SPECOPS_PLASMA } } },
};

static inline const opc_contract_t *opc_get(unsigned n) { return n >= 1u && n <= OPC_CONTRACTS ? &opc_contracts[n - 1u] : (const opc_contract_t *)0; }
static inline uint32_t opc_bit(unsigned n) { return n >= 1u && n <= OPC_CONTRACTS ? 1u << (n - 1u) : 0u; }
static inline int opc_done(uint32_t cleared, unsigned n) { return (cleared & opc_bit(n)) != 0; }
/* Linear: contract 1 is open; contract n opens when n - 1 is cleared. The mask is one number across both discs. */
static inline int opc_open(uint32_t cleared, unsigned n) { return n == 1u ? 1 : n >= 2u && n <= OPC_CONTRACTS && opc_done(cleared, n - 1u); }
/* The contract a run on this disc may start: open AND on this disc ("ON DISC 2" for the other disc's). */
static inline int opc_playable(uint32_t cleared, unsigned n, unsigned disc) { const opc_contract_t *c = opc_get(n); return c && c->disc == disc && opc_open(cleared, n); }
static inline unsigned opc_cleared_count(uint32_t cleared) { unsigned k = 0; for (unsigned n = 1; n <= OPC_CONTRACTS; n++) k += opc_done(cleared, n); return k; }
/* The first contract not yet cleared (1..27), 0 when all are: where the list's cursor starts. */
static inline unsigned opc_next(uint32_t cleared) { for (unsigned n = 1; n <= OPC_CONTRACTS; n++) if (!opc_done(cleared, n)) return n; return 0u; }
/* The contract a run's host map id and ARENA pick play (a free-play piece or a SIM contract: the rows whose pick is not OPC_PICK_FILE), 0 for none. A file piece is found by the contract number
 * its arena carries (ff_bsp_arena_t.contract, level_firefight_contract_arena), never by name: several contracts share a bsp (a30_b, b30a, c40_a). */
static inline unsigned opc_of_pick(const char *map, unsigned pick) {
    for (unsigned n = 1; n <= OPC_CONTRACTS; n++) {
        const opc_contract_t *c = &opc_contracts[n - 1u];
        if (c->pick != OPC_PICK_FILE && c->pick == pick && !strcmp(c->map, map)) return n;
    }
    return 0u;
}
/* A pick a contract plays: LANDFALL / HIGH GROUND / ICEFALL / WHITEOUT (b30a, c40_a) and the SIM contracts' Halo 2 picks (12..15). 1 for such a pick. The FIREFIGHT ARENA row (menu_ff_arena_mask, MENU_FF_FREEPLAY_MASK)
 * still offers them as free play (her 2026-10-25 arenas): a custom run is the same piece but writes nothing to the chain (ff.contract 0); the file pieces (the other 15 contracts) are never ARENA picks.
 * level_firefight_arenas() reports every pick the host has. Decided (the lead, 2026-10-26): the ARENA row keeps picks 2..5 and 12..15; only contract-only picks leave it. */
static inline int opc_pick_is_contract(unsigned pick) {
    if (pick == OPC_PICK_FILE) return 0;
    for (unsigned n = 1; n <= OPC_CONTRACTS; n++) if (opc_contracts[n - 1u].pick == pick) return 1;
    return 0;
}
/* A row of the STORY page's contract list. LOCKED: the one before it is not cleared. AVAILABLE: open, on this disc, not cleared (A starts it). CLEARED. OTHER_DISC: it belongs to the other disc
 * (shown "ON DISC n", whatever its state: the page asks opc_done for CLEARED first if it wants the mark kept). */
enum { OPC_ST_LOCKED, OPC_ST_AVAILABLE, OPC_ST_CLEARED, OPC_ST_OTHER_DISC };
static inline int opc_state(uint32_t cleared, unsigned n, unsigned disc) {
    const opc_contract_t *c = opc_get(n);
    if (!c) return OPC_ST_LOCKED;
    if (opc_done(cleared, n)) return OPC_ST_CLEARED;
    if (c->disc != disc) return OPC_ST_OTHER_DISC;
    return opc_open(cleared, n) ? OPC_ST_AVAILABLE : OPC_ST_LOCKED;
}
/* The contract whose first clear brings roster row `row` (0 REEF .. 20) to the outpost, 0 when none (REEF is there from the start). The roster, BASE and CODEX texts name it: "clear contract n, PLACE". */
static inline unsigned opc_unlocking(unsigned row) {
    for (unsigned n = 1; n <= OPC_CONTRACTS; n++) if (opc_contracts[n - 1u].unlock == row + 1u && row + 1u < OPC_UNLOCK_BASE) return n;
    return 0u;
}
_Static_assert(sizeof(opc_contracts) / sizeof(opc_contracts[0]) == OPC_CONTRACTS, "the chain has 27 contracts");
/* QUARANTINE: contract n's fixed make-up (opc_contract_t.mix), NULL when it is not a QUARANTINE contract. */
static inline const uint8_t *opc_quarantine_mix(unsigned n) { const opc_contract_t *c = opc_get(n); return c && c->side == OPC_QUARANTINE ? c->mix : (const uint8_t *)0; }
/* The step of the wave table a contract plays at (outpost_difficulty / firefight_difficulty.h ff_step_of: stars + the player's offset, clamped) is the caller's; here the stars only. */
static inline unsigned opc_stars(unsigned n) { const opc_contract_t *c = opc_get(n); return c ? c->stars : 0u; }

#endif
