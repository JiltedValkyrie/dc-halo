/* OUTPOST O9, the base: six facilities, levels 0..3, paid in SUPPLY, and what each level does (docs/archive/outpost/OUTPOST.md 3.6, MEDIUM without staffing, her pick).
 * Halo: DCE DEPARTURE, not OpenCE: OpenCE has no Firefight and no base. Portable C (host tested, tests/outpost_base_test.c): no Dreamcast headers, no float.
 *
 * Pure API for d2's BASE page and the run's start:
 *   - the levels are HALOPOST's base[OPS_FACILITIES] bytes (d2's outpost_save.h) and the BALANCE is its supply; this file takes them as plain pointers;
 *   - the page lists obase_rows (name, a 38 character line per level), shows obase_cost and calls obase_buy;
 *   - the run reads the effects: obase_loadout (ARMOURY), obase_roster_cap / obase_walkin_slots (BARRACKS), obase_motor_pool (MOTOR POOL),
 *     obase_medbay (MED BAY: the level goes to 03's outpost_caps.h, which holds the revive amounts and their cap), obase_comms_gain_pm (COMMS),
 *     obase_range (SHOOTING RANGE); obase_run_supply is what a run earns.
 * A level that is not bought (0) is today's FIREFIGHT: the pistol, the assault rifle and two frag grenades, the Warthog, no range. */
#ifndef DCE_OUTPOST_BASE_H
#define DCE_OUTPOST_BASE_H

#include <stdint.h>

enum { OBA_ARMOURY, OBA_BARRACKS, OBA_MOTOR_POOL, OBA_MED_BAY, OBA_COMMS, OBA_RANGE, OBA_FACILITIES };   /* the order of HALOPOST base[] (outpost_save.h OPS_FACILITIES) */
#define OBA_LEVELS 3
#define OBA_LINE_MAX 38               /* a line of the page, as the chat's */
#define OBA_SUPPLY_MAX 99999u         /* the BALANCE never shows more (outpost_save.h OPS_SUPPLY_MAX) */

/* cost of level 1, 2, 3 of any facility (850 for one facility in all, 5,100 for the whole base) */
static const uint16_t oba_cost[OBA_LEVELS] = { 100, 250, 500 };
#define OBA_ENGINEER_PCT 90           /* an ENGINEER in the roster (recruited): MOTOR POOL levels cost 90 % (plan 3.1), rounded down */

typedef struct { const char *name; const char *line[OBA_LEVELS + 1]; } oba_row_t;   /* line[0]: what level 0 is, line[k]: what level k gives */
static const oba_row_t obase_rows[OBA_FACILITIES] = {
    { "ARMOURY",        { "PISTOL, RIFLE, 2 GRENADES",  "ONE GRENADE MORE AT THE START",  "PICK: RIFLE OR PLASMA RIFLE",    "PICK ADDS SHOTGUN, ROCKETS" } },
    { "BARRACKS",       { "ROSTER 6, 2 WALK-INS",       "ROSTER 10, 4 WALK-INS, SKILLS",  "ROSTER 15, 6 WALK-INS",          "ROSTER 20, 8 WALK-INS" } },
    { "MOTOR POOL",     { "THE WARTHOG",                "ONE VEHICLE MORE",               "TWO VEHICLES MORE",              "TWO MORE AND A TURRET" } },
    { "MED BAY",        { "REVIVE IN 5 SECONDS",        "REVIVES 15% FASTER",             "REVIVES 30% FASTER",             "REVIVES 40% FASTER (THE CAP)" } },
    { "COMMS",          { "AFFINITY AS EARNED",         "AFFINITY GAINS X1.1, TOPICS",    "AFFINITY GAINS X1.2, TOPICS",    "AFFINITY GAINS X1.3, TOPICS" } },
    { "SHOOTING RANGE", { "CLOSED",                     "6 STANDING TARGETS",             "10 TARGETS, SOME WALK",          "14 TARGETS AND A TEST DRIVE" } },
};

static inline unsigned obase_level(const uint8_t levels[OBA_FACILITIES], unsigned f) { return levels && f < OBA_FACILITIES ? (levels[f] > OBA_LEVELS ? OBA_LEVELS : levels[f]) : 0u; }

/* the price of the next level of f (0: it is at level 3 already, or no such facility) */
static inline uint32_t obase_cost(const uint8_t levels[OBA_FACILITIES], unsigned f, int engineer) {
    const unsigned l = obase_level(levels, f);
    if (f >= OBA_FACILITIES || l >= OBA_LEVELS) return 0u;
    const uint32_t c = oba_cost[l];
    return f == OBA_MOTOR_POOL && engineer ? c * OBA_ENGINEER_PCT / 100u : c;
}

enum { OBA_BUY_OK, OBA_BUY_SHORT, OBA_BUY_MAX, OBA_BUY_BAD };
/* buy the next level of f: the level goes up by one and the cost comes off the BALANCE, or nothing changes */
static inline int obase_buy(uint8_t levels[OBA_FACILITIES], uint32_t *supply, unsigned f, int engineer) {
    if (!levels || !supply || f >= OBA_FACILITIES) return OBA_BUY_BAD;
    const uint32_t c = obase_cost(levels, f, engineer);
    if (!c) return OBA_BUY_MAX;
    if (*supply < c) return OBA_BUY_SHORT;
    *supply -= c;
    levels[f] = (uint8_t)(obase_level(levels, f) + 1u);
    return OBA_BUY_OK;
}

/* ---- ARMOURY: the run's start loadout. weapon kinds in weapon.h WPN_ order (outpost_roster_data.h OPR_WEAPON_* is the same) ---- */
enum { OBA_W_PISTOL = 0, OBA_W_RIFLE = 1, OBA_W_PLASMA_RIFLE = 3, OBA_W_SHOTGUN = 5, OBA_W_ROCKET = 6 };
typedef struct { uint8_t weapon[2], frags, plasmas; } oba_loadout_t;   /* weapon[0] in the hand, weapon[1] the second (Halo carries two) */
/* the second weapons the player may pick at a level (the BASE page's choice; pick is an index into this list, HALOPOST keeps it) */
static inline unsigned obase_armoury_picks(unsigned level, uint8_t out[4]) {
    static const uint8_t picks[4] = { OBA_W_RIFLE, OBA_W_PLASMA_RIFLE, OBA_W_SHOTGUN, OBA_W_ROCKET };
    const unsigned n = level >= 3 ? 4u : level >= 2 ? 2u : 1u;
    for (unsigned i = 0; out && i < n; i++) out[i] = picks[i];
    return n;
}
static inline oba_loadout_t obase_loadout(const uint8_t levels[OBA_FACILITIES], unsigned pick) {
    const unsigned l = obase_level(levels, OBA_ARMOURY);
    uint8_t p[4];
    const unsigned n = obase_armoury_picks(l, p);
    oba_loadout_t o = { { OBA_W_PISTOL, p[pick < n ? pick : 0] }, (uint8_t)(l >= 1 ? 3 : 2), 0 };   /* two frags, three at ARMOURY 1 (her answer 2026-10-27: "keep it 2 then like it was before"; under GP_GRENADE_MAX 4) */
    return o;
}

/* ---- BARRACKS: how many bots may be recruited at once, how many walk-ins are kept, whether a card shows the skill ---- */
static inline unsigned obase_roster_cap(const uint8_t levels[OBA_FACILITIES]) { static const uint8_t c[4] = { 6, 10, 15, 20 }; return c[obase_level(levels, OBA_BARRACKS)]; }
static inline unsigned obase_walkin_slots(const uint8_t levels[OBA_FACILITIES]) { return 2u + 2u * obase_level(levels, OBA_BARRACKS); }
static inline int obase_can_recruit(const uint8_t levels[OBA_FACILITIES], unsigned recruited) { return recruited < obase_roster_cap(levels); }
static inline int obase_skill_shown(const uint8_t levels[OBA_FACILITIES]) { return obase_level(levels, OBA_BARRACKS) >= 1; }

/* ---- MOTOR POOL: vehicles at the run's start beyond today's Warthog. extra: a Ghost where the host has one, else another Warthog; turret: the host's
 * Covenant gun turret (c40, d40) ---- */
typedef struct { uint8_t extra, turret; } oba_motor_t;
#define OBA_POOL_MAX 3                /* the most extra vehicles a run has: two plus the turret */
static inline oba_motor_t obase_motor_pool(const uint8_t levels[OBA_FACILITIES]) {
    const unsigned l = obase_level(levels, OBA_MOTOR_POOL);
    oba_motor_t m = { (uint8_t)(l >= 2 ? 2 : l), (uint8_t)(l >= 3) };
    return m;
}

/* ---- MED BAY: the level for outpost_caps.h (oc_levels_t.base_medbay: -15 / -30 / -45 %, capped at -40 %) ---- */
static inline unsigned obase_medbay(const uint8_t levels[OBA_FACILITIES]) { return obase_level(levels, OBA_MED_BAY); }

/* ---- COMMS: affinity gains x1.0 / 1.1 / 1.2 / 1.3 (permille, for 83's outpost_affinity.h), and the chat topic tier it opens (83 gates topics on it) ---- */
static inline unsigned obase_comms_gain_pm(const uint8_t levels[OBA_FACILITIES]) { return 1000u + 100u * obase_level(levels, OBA_COMMS); }
static inline unsigned obase_comms_topics(const uint8_t levels[OBA_FACILITIES]) { return obase_level(levels, OBA_COMMS); }

/* ---- SHOOTING RANGE: a practice run with no score and no record (open from level 1) ---- */
typedef struct { uint8_t open, targets, walking, test_drive; } oba_range_t;
static inline oba_range_t obase_range(const uint8_t levels[OBA_FACILITIES]) {
    const unsigned l = obase_level(levels, OBA_RANGE);
    oba_range_t r = { (uint8_t)(l >= 1), (uint8_t)(l ? 2u + 4u * l : 0u), (uint8_t)(l >= 2 ? 2u * (l - 1u) + 2u : 0u), (uint8_t)(l >= 3) };
    return r;
}

/* where target k stands, decimetres from the player's start (x, y): rings of 8, 12, 16 and 20 wu, 1.885 rad (108 degrees) a turn: every two at least 7 wu apart;
 * a walking target paces OBA_RANGE_LANE_DM either side of it, across the line from the player */
#define OBA_RANGE_MAX 14
#define OBA_RANGE_LANE_DM 30
#define OBA_RANGE_RESPAWN_S 3          /* a target that went down stands again this many seconds later */
static const int16_t oba_range_spots[OBA_RANGE_MAX][2] = {
    { 80, 0 }, { -37, 114 }, { -129, -94 }, { 162, -118 }, { 25, 76 }, { -120, 0 }, { 49, -152 }, { 162, 118 }, { -65, 47 }, { -37, -114 }, { 160, 0 }, { -62, 190 }, { -65, -47 }, { 97, -70 },
};

/* ---- SUPPLY a run earns (plan 3.6 / 3.7): score / 100, +10 for the wave 10 clear, +2 a medal, +25 the first time this contract is cleared; a FAILED run also pays
 * +1 for each wave it cleared (the consolation, 2026-11-08: a win already has its +10 and +25, so it never takes this). Placeholders
 * until real HALOFIRE scores tune them; the BALANCE and EARNED both take it (outpost_save.h ops_add_supply, ops_add_earned). ---- */
static inline uint32_t obase_run_supply(uint32_t score, int won, unsigned medals, int first_clear, unsigned waves_cleared) {
    uint64_t s = score / 100u + (won ? 10u : (uint64_t)waves_cleared) + 2u * (uint64_t)medals + (first_clear ? 25u : 0u);
    return s > OBA_SUPPLY_MAX ? OBA_SUPPLY_MAX : (uint32_t)s;
}

#endif
