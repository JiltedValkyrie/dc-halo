/* OUTPOST, the save: the VMU file HALOPOST (docs/plans/OUTPOST.md section 4). Portable (no KOS), host tested by tests/outpost_save_test.c. Halo: DCE DEPARTURE, not OpenCE: OpenCE has no Firefight, no roster and no base.
 * It never reads or writes the campaign save (HALOSAV), the settings (HALOCFG) or the FIREFIGHT record (HALOFIRE).
 * File = 16 byte header + body, always OPS_FILE_BYTES (896) long so it is two VMU blocks with the 128 byte package header and never has to grow; the body now uses OPS_BODY_BYTES, the rest is zero and reserved.
 *   header: "HPST" | version u8 | pad u8 | used u16 (the body bytes the crc covers) | crc32 u32 of the body[used] | pad u32
 *   body (little endian, field by field, never a struct dump):
 *     0  profile (16): tag[3] A-Z 0-9 | gender u8 | colour u8 | interests u16 | flags u8 | backstory[5] | armoury_pick u8 (the BASE page's ARMOURY choice, 0..3) | mission_difficulty u8 (level + 1, 0 reads NORMAL) | pad 1
 *     16 progress (32): contracts u32 (24 bits: arena * 3 + side) | best_wave[8] | supply u32 | earned u32 | medals u16 | tier u8 | seed u8 | runs u16 | wins u16 | last_arena | last_side | last_result | pad
 *     48 base (8): level[6] 0..3 | pad 2
 *     56 team (8): slot[3] roster id or 0xFF | pad 5
 *     64 roster (21 x 8): state u8 | affinity u8 | runs u16 | flags u16 (the bot's 16 topic flags) | last_arena u8 | last_result u8
 *     232 walk-ins (8 x 4): name u8 | archetype u8 | affinity u8 | flags u8
 *     264 global flags u64
 *     272 reserved 128 bytes (docs/plans/OUTPOST_GLUE.md: the share-code plan's 8 import slots), zero
 *     400 the MISSIONS chain (M3, docs/plans/OUTPOST_MISSIONS.md 4): cleared mask u32 (27 bits, contract n = bit n - 1) | best score u32 x 27 | best step u8 x 27 (the wave table's step the best was made at)
 * A bad magic, version, size or crc reads as an empty file (ops_default). Every field is clamped on load (ops_sanitize), so a hand edited file cannot break the game.
 * The API for the other OUTPOST pieces is the "ops_" functions at the bottom: one global `outpost` lives in outpost_vmu.c. */
#ifndef DCE_OUTPOST_SAVE_H
#define DCE_OUTPOST_SAVE_H

#include <stdint.h>
#include <string.h>

#include "outpost.h"   /* OUTPOST_RELEASE */
#include "firefight_difficulty.h"   /* FF_DIFF_*: the STORY briefing's DIFFICULTY */

#define OPS_FILE_NAME "HALOPOST"
#define OPS_MAGIC "HPST"
#define OPS_VERSION 1
#define OPS_HEADER_BYTES 16
#define OPS_BODY_BYTES 272        /* the first version's body: the least a file must use to be read */
#define OPS_CHAIN_OFF 400         /* the MISSIONS chain block (M3); 272..399 are the share code's reserved slots */
#define OPS_CHAIN 27              /* outpost_chain.h OPC_CONTRACTS */
#define OPS_USED_BYTES (OPS_CHAIN_OFF + 4 + 5 * OPS_CHAIN)   /* 539: what this build writes and the crc covers; an older file (272 or 400 used) reads with an empty chain */
#define OPS_CHAIN_STEPS 7         /* firefight_difficulty.h: steps 0..6 */
#define OPS_CHAIN_SCORE_MAX 99999999u
#define OPS_FILE_BYTES 896        /* 128 + 896 = 1024 = two VMU blocks; the unused tail is zero */

#define OPS_ROSTER 21             /* 20 recruitable bots + the reserved reward entry (id 20, CHIEF (SIM)) */
#define OPS_ROSTER_REWARD 20
#define OPS_SLOTS 3               /* the match's bots (firefight_allies.h FFA_BOTS) */
#define OPS_SLOT_NONE 0xFFu
#define OPS_ARENAS 8              /* the contract arenas (plan 3.4): LANDFALL .. TERMINUS */
#define OPS_SIDES 3               /* FLOOD, COVENANT, FORERUNNER */
#define OPS_CONTRACTS (OPS_ARENAS * OPS_SIDES)
#define OPS_WALKINS 8
#define OPS_FACILITIES 6          /* ARMOURY, BARRACKS, MOTOR POOL, MED BAY, COMMS, SHOOTING RANGE (outpost_base.h) */
#define OPS_FACILITY_MAX 3
#define OPS_SUPPLY_MAX 99999u     /* SUPPLY shows 99,999 at most */
#define OPS_EARNED_MAX 9999999u   /* EARNED never goes down */
#define OPS_TAG_LEN 3
#define OPS_INTEREST_BITS 16
#define OPS_INTEREST_PICKS 3
#define OPS_BACKSTORY 5
#define OPS_BACKSTORY_CHOICES 6

enum { OPS_BOT_LOCKED, OPS_BOT_UNLOCKED, OPS_BOT_RECRUITED, OPS_BOT_STATES };   /* unlocked = the mission clear, recruited = one A press and a one line scene (free) */
enum { OPS_GENDER_MALE, OPS_GENDER_FEMALE };
#define OPS_F_ROMANCE 1u          /* ROMANCE FLAVOUR (default ON, her answer; one A press turns it off in PROFILE) */
#define OPS_F_INTRO_SEEN 2u       /* the OUTPOST opening was played */
#define OPS_F_PROFILE 4u          /* the player made a Spartan (the profile screen was finished once) */
enum { OPS_TIER_VOLUNTEER, OPS_TIER_MARK_V, OPS_TIER_MARK_VI, OPS_TIERS };
enum { OPS_RESULT_NONE, OPS_RESULT_LOST, OPS_RESULT_CLEARED };   /* last_result */
enum { OPS_FAC_ARMOURY, OPS_FAC_BARRACKS, OPS_FAC_MOTOR_POOL, OPS_FAC_MED_BAY, OPS_FAC_COMMS, OPS_FAC_RANGE };

typedef struct {
    uint8_t state, affinity;   /* OPS_BOT_*; 0..100 */
    uint16_t runs;             /* missions flown with this bot */
    uint16_t flags;            /* the bot's 16 chat memory flags (83: topics said, a favourite told, a secret shared) */
    uint8_t last_arena, last_result;
} ops_bot_t;
typedef struct { uint8_t name, archetype, affinity, flags; } ops_walkin_t;   /* a walk-in recruit (plan 8.2): name index into outpost_names.json, archetype 0..5; flags bit 0 = in use */

typedef struct {
    /* profile */
    char tag[OPS_TAG_LEN + 1];
    uint8_t gender, colour;
    uint16_t interests;
    uint8_t flags;
    uint8_t backstory[OPS_BACKSTORY];
    uint8_t armoury_pick;      /* the BASE page's ARMOURY choice: an index into outpost_base.h obase_armoury_picks (0..3); 0 in a file from before it */
    uint8_t mission_difficulty;   /* the player's MISSION DIFFICULTY (docs/plans/OUTPOST_MISSIONS.md 3.1 and 4): FF_DIFF_* 0..3; body byte 14 (a pad byte before) keeps level + 1, so 0 (an older file) reads NORMAL */
    /* progress */
    uint32_t contracts;        /* bit arena * 3 + side: cleared at wave 10 */
    uint8_t best_wave[OPS_ARENAS];
    uint32_t supply;           /* BALANCE: spent on the base */
    uint32_t earned;           /* a lifetime total that never goes down: armour is unlocked by it, never bought */
    uint16_t medals;
    uint8_t tier, seed;        /* OPS_TIER_*; the save's seed byte for the walk-in rule (plan 8.2) */
    uint16_t runs, wins;
    uint8_t last_arena, last_side, last_result;
    /* base, team, roster, walk-ins, flags */
    uint8_t base[OPS_FACILITIES];
    uint8_t slot[OPS_SLOTS];
    ops_bot_t bot[OPS_ROSTER];
    ops_walkin_t walkin[OPS_WALKINS];
    uint32_t global_lo, global_hi;   /* the 64 bit global flag word (83: first revive, first loss, ...) */
    /* the MISSIONS chain (outpost_chain.h): contract n is bit n - 1; the best score at any difficulty and the step it was made at */
    uint32_t chain;
    uint32_t chain_best[OPS_CHAIN];
    uint8_t chain_step[OPS_CHAIN];
} ops_t;

static inline uint32_t ops_crc(const uint8_t *d, unsigned n) {
    uint32_t c = 0xffffffffu;
    for (unsigned i = 0; i < n; i++) { c ^= d[i]; for (int b = 0; b < 8; b++) c = c >> 1 ^ (0xedb88320u & (0u - (c & 1u))); }
    return ~c;
}
static inline void ops_put16(uint8_t *p, uint16_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static inline void ops_put32(uint8_t *p, uint32_t v) { ops_put16(p, (uint16_t)v); ops_put16(p + 2, (uint16_t)(v >> 16)); }
static inline uint16_t ops_get16(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }
static inline uint32_t ops_get32(const uint8_t *p) { return ops_get16(p) | (uint32_t)ops_get16(p + 2) << 16; }

/* A new file: nothing played, REEF recruited and in slot 1 (the safest first partner), ROMANCE FLAVOUR on, the tag "SPC", a random-looking but fixed colour. */
static inline void ops_default(ops_t *o) {
    memset(o, 0, sizeof(*o));
    memcpy(o->tag, "SPC", 4);
    o->colour = 160;
    o->flags = OPS_F_ROMANCE;
    o->mission_difficulty = FF_DIFF_NORMAL;
    memset(o->slot, OPS_SLOT_NONE, sizeof(o->slot));
    o->bot[0].state = OPS_BOT_RECRUITED;
    o->slot[0] = 0;
}

static inline int ops_tag_char_ok(char c) { return (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9'); }

/* Puts every field in range (a loaded file, or a caller that wrote a field directly). */
static inline void ops_sanitize(ops_t *o) {
    for (int i = 0; i < OPS_TAG_LEN; i++) if (!ops_tag_char_ok(o->tag[i])) o->tag[i] = i == 0 ? 'S' : i == 1 ? 'P' : 'C';
    o->tag[OPS_TAG_LEN] = 0;
    if (o->gender > OPS_GENDER_FEMALE) o->gender = OPS_GENDER_MALE;
    o->flags &= (uint8_t)(OPS_F_ROMANCE | OPS_F_INTRO_SEEN | OPS_F_PROFILE);
    o->interests = (uint16_t)(o->interests);
    { unsigned n = 0; for (int b = 0; b < OPS_INTEREST_BITS; b++) if (o->interests >> b & 1u) { if (++n > OPS_INTEREST_PICKS) o->interests &= (uint16_t)~(1u << b); } }
    for (int i = 0; i < OPS_BACKSTORY; i++) if (o->backstory[i] >= OPS_BACKSTORY_CHOICES) o->backstory[i] = 0;
    if (o->armoury_pick > 3) o->armoury_pick = 0;
    if (o->mission_difficulty >= FF_DIFFS) o->mission_difficulty = FF_DIFF_NORMAL;
    o->contracts &= (1u << OPS_CONTRACTS) - 1u;
    o->chain &= (1u << OPS_CHAIN) - 1u;
    for (int i = 0; i < OPS_CHAIN; i++) {
        if (o->chain_best[i] > OPS_CHAIN_SCORE_MAX) o->chain_best[i] = OPS_CHAIN_SCORE_MAX;
        if (o->chain_step[i] >= OPS_CHAIN_STEPS) o->chain_step[i] = 3;   /* a step out of range reads as today's tuning */
    }
    for (int i = 0; i < OPS_ARENAS; i++) if (o->best_wave[i] > 99) o->best_wave[i] = 99;
    if (o->supply > OPS_SUPPLY_MAX) o->supply = OPS_SUPPLY_MAX;
    if (o->earned > OPS_EARNED_MAX) o->earned = OPS_EARNED_MAX;
    if (o->tier >= OPS_TIERS) o->tier = OPS_TIER_VOLUNTEER;
    if (o->last_arena >= OPS_ARENAS) o->last_arena = 0;
    if (o->last_side >= OPS_SIDES) o->last_side = 0;
    if (o->last_result > OPS_RESULT_CLEARED) o->last_result = OPS_RESULT_NONE;
    for (int i = 0; i < OPS_FACILITIES; i++) if (o->base[i] > OPS_FACILITY_MAX) o->base[i] = OPS_FACILITY_MAX;
    for (int i = 0; i < OPS_ROSTER; i++) {
        if (o->bot[i].state >= OPS_BOT_STATES) o->bot[i].state = OPS_BOT_LOCKED;
        if (o->bot[i].affinity > 100) o->bot[i].affinity = 100;
        if (o->bot[i].last_arena >= OPS_ARENAS) o->bot[i].last_arena = 0;
        if (o->bot[i].last_result > OPS_RESULT_CLEARED) o->bot[i].last_result = OPS_RESULT_NONE;
    }
    o->bot[0].state = OPS_BOT_RECRUITED;   /* REEF is there from the start */
    o->bot[OPS_ROSTER_REWARD].state = o->bot[OPS_ROSTER_REWARD].state == OPS_BOT_LOCKED ? OPS_BOT_LOCKED : OPS_BOT_RECRUITED;
    for (int s = 0; s < OPS_SLOTS; s++) {   /* a slot holds a recruited bot, once */
        if (o->slot[s] >= OPS_ROSTER || o->bot[o->slot[s]].state != OPS_BOT_RECRUITED) o->slot[s] = OPS_SLOT_NONE;
        for (int t = 0; t < s; t++) if (o->slot[s] != OPS_SLOT_NONE && o->slot[s] == o->slot[t]) o->slot[s] = OPS_SLOT_NONE;
    }
    for (int i = 0; i < OPS_WALKINS; i++) { o->walkin[i].flags &= 1u; if (o->walkin[i].archetype > 5) o->walkin[i].archetype = 0; if (o->walkin[i].affinity > 45) o->walkin[i].affinity = 45; }   /* a walk-in stops at TRUSTED */
}

/* Writes the file into out (OPS_FILE_BYTES); returns OPS_FILE_BYTES. */
static inline unsigned ops_pack(const ops_t *src, uint8_t *out) {
    ops_t o = *src;
    ops_sanitize(&o);
    memset(out, 0, OPS_FILE_BYTES);
    uint8_t *b = out + OPS_HEADER_BYTES;
    memcpy(b, o.tag, OPS_TAG_LEN);
    b[3] = o.gender; b[4] = o.colour; ops_put16(b + 5, o.interests); b[7] = o.flags;
    memcpy(b + 8, o.backstory, OPS_BACKSTORY);
    b[13] = o.armoury_pick;
    b[14] = (uint8_t)(o.mission_difficulty + 1u);
    uint8_t *p = b + 16;
    ops_put32(p, o.contracts);
    memcpy(p + 4, o.best_wave, OPS_ARENAS);
    ops_put32(p + 12, o.supply); ops_put32(p + 16, o.earned); ops_put16(p + 20, o.medals);
    p[22] = o.tier; p[23] = o.seed; ops_put16(p + 24, o.runs); ops_put16(p + 26, o.wins);
    p[28] = o.last_arena; p[29] = o.last_side; p[30] = o.last_result;
    memcpy(b + 48, o.base, OPS_FACILITIES);
    memcpy(b + 56, o.slot, OPS_SLOTS);
    for (int i = 0; i < OPS_ROSTER; i++) {
        uint8_t *r = b + 64 + 8 * i;
        r[0] = o.bot[i].state; r[1] = o.bot[i].affinity; ops_put16(r + 2, o.bot[i].runs); ops_put16(r + 4, o.bot[i].flags);
        r[6] = o.bot[i].last_arena; r[7] = o.bot[i].last_result;
    }
    for (int i = 0; i < OPS_WALKINS; i++) {
        uint8_t *w = b + 232 + 4 * i;
        w[0] = o.walkin[i].name; w[1] = o.walkin[i].archetype; w[2] = o.walkin[i].affinity; w[3] = o.walkin[i].flags;
    }
    ops_put32(b + 264, o.global_lo); ops_put32(b + 268, o.global_hi);
    ops_put32(b + OPS_CHAIN_OFF, o.chain);
    for (int i = 0; i < OPS_CHAIN; i++) { ops_put32(b + OPS_CHAIN_OFF + 4 + 4 * i, o.chain_best[i]); b[OPS_CHAIN_OFF + 4 + 4 * OPS_CHAIN + i] = o.chain_step[i]; }
    memcpy(out, OPS_MAGIC, 4);
    out[4] = OPS_VERSION;
    ops_put16(out + 6, OPS_USED_BYTES);
    ops_put32(out + 8, ops_crc(b, OPS_USED_BYTES));
    return OPS_FILE_BYTES;
}

/* Reads a file. 0 ok (o filled and sanitised), -1 when the magic, version, size or crc is wrong (o is the default file). */
static inline int ops_unpack(ops_t *o, const uint8_t *d, unsigned size) {
    ops_default(o);
    if (size < OPS_HEADER_BYTES + OPS_BODY_BYTES || memcmp(d, OPS_MAGIC, 4) || d[4] != OPS_VERSION) return -1;
    const unsigned used = ops_get16(d + 6);
    if (used < OPS_BODY_BYTES || OPS_HEADER_BYTES + used > size) return -1;   /* a later version may append; this one reads the part it knows */
    if (ops_get32(d + 8) != ops_crc(d + OPS_HEADER_BYTES, used)) return -1;
    const uint8_t *b = d + OPS_HEADER_BYTES;
    memcpy(o->tag, b, OPS_TAG_LEN); o->tag[OPS_TAG_LEN] = 0;
    o->gender = b[3]; o->colour = b[4]; o->interests = ops_get16(b + 5); o->flags = b[7];
    memcpy(o->backstory, b + 8, OPS_BACKSTORY);
    o->armoury_pick = b[13];
    o->mission_difficulty = b[14] >= 1u && b[14] <= FF_DIFFS ? (uint8_t)(b[14] - 1u) : (uint8_t)FF_DIFF_NORMAL;
    const uint8_t *p = b + 16;
    o->contracts = ops_get32(p);
    memcpy(o->best_wave, p + 4, OPS_ARENAS);
    o->supply = ops_get32(p + 12); o->earned = ops_get32(p + 16); o->medals = ops_get16(p + 20);
    o->tier = p[22]; o->seed = p[23]; o->runs = ops_get16(p + 24); o->wins = ops_get16(p + 26);
    o->last_arena = p[28]; o->last_side = p[29]; o->last_result = p[30];
    memcpy(o->base, b + 48, OPS_FACILITIES);
    memcpy(o->slot, b + 56, OPS_SLOTS);
    for (int i = 0; i < OPS_ROSTER; i++) {
        const uint8_t *r = b + 64 + 8 * i;
        o->bot[i].state = r[0]; o->bot[i].affinity = r[1]; o->bot[i].runs = ops_get16(r + 2); o->bot[i].flags = ops_get16(r + 4);
        o->bot[i].last_arena = r[6]; o->bot[i].last_result = r[7];
    }
    for (int i = 0; i < OPS_WALKINS; i++) {
        const uint8_t *w = b + 232 + 4 * i;
        o->walkin[i].name = w[0]; o->walkin[i].archetype = w[1]; o->walkin[i].affinity = w[2]; o->walkin[i].flags = w[3];
    }
    o->global_lo = ops_get32(b + 264); o->global_hi = ops_get32(b + 268);
    if (used >= OPS_USED_BYTES) {   /* the MISSIONS chain; a file written before it (272 or 400 used) has nothing cleared on the chain */
        o->chain = ops_get32(b + OPS_CHAIN_OFF);
        for (int i = 0; i < OPS_CHAIN; i++) { o->chain_best[i] = ops_get32(b + OPS_CHAIN_OFF + 4 + 4 * i); o->chain_step[i] = b[OPS_CHAIN_OFF + 4 + 4 * OPS_CHAIN + i]; }
    }
    ops_sanitize(o);
    return 0;
}

/* ---- the API the other pieces call (they edit the global `outpost`, then call outpost_store() once at a quiet moment: menu, end of a run) ---- */

static inline uint32_t ops_contract_bit(unsigned arena, unsigned side) { return arena < OPS_ARENAS && side < OPS_SIDES ? 1u << (arena * OPS_SIDES + side) : 0u; }
static inline int ops_contract_done(const ops_t *o, unsigned arena, unsigned side) { return (o->contracts & ops_contract_bit(arena, side)) != 0; }
/* Marks a contract cleared; returns 1 when it was the first clear of it (the caller grants the unlock and the +25 SUPPLY), else 0. */
static inline int ops_contract_clear(ops_t *o, unsigned arena, unsigned side) {
    const uint32_t bit = ops_contract_bit(arena, side);
    if (!bit || (o->contracts & bit)) return 0;
    o->contracts |= bit;
    return 1;
}
/* 1 when the arena was cleared on at least one side. */
/* The MISSIONS chain (outpost_chain.h): contract n = 1..27. A first clear returns 1 (the caller grants the unlock); the best score keeps the higher, with the step it was made at. */
static inline int ops_chain_done(const ops_t *o, unsigned n) { return n >= 1u && n <= OPS_CHAIN && (o->chain >> (n - 1u) & 1u); }
static inline int ops_chain_clear(ops_t *o, unsigned n, uint32_t score, unsigned step) {
    if (n < 1u || n > OPS_CHAIN) return 0;
    const int first = !ops_chain_done(o, n);
    o->chain |= 1u << (n - 1u);
    if (score > OPS_CHAIN_SCORE_MAX) score = OPS_CHAIN_SCORE_MAX;
    if (first || score > o->chain_best[n - 1u]) { o->chain_best[n - 1u] = score; o->chain_step[n - 1u] = (uint8_t)(step < OPS_CHAIN_STEPS ? step : 3u); }
    return first;
}
static inline int ops_arena_cleared(const ops_t *o, unsigned arena) { return arena < OPS_ARENAS && (o->contracts >> (arena * OPS_SIDES) & 7u) != 0; }
static inline unsigned ops_arenas_cleared(const ops_t *o) { unsigned n = 0; for (unsigned a = 0; a < OPS_ARENAS; a++) n += (unsigned)ops_arena_cleared(o, a); return n; }
static inline void ops_note_wave(ops_t *o, unsigned arena, unsigned wave) { if (arena < OPS_ARENAS && wave > o->best_wave[arena]) o->best_wave[arena] = (uint8_t)(wave > 99 ? 99 : wave); }

static inline void ops_add_supply(ops_t *o, uint32_t n) { o->supply = n > OPS_SUPPLY_MAX - o->supply ? OPS_SUPPLY_MAX : o->supply + n; }
/* Spends SUPPLY; 1 when there was enough (nothing is taken otherwise). */
static inline int ops_spend_supply(ops_t *o, uint32_t n) { if (o->supply < n) return 0; o->supply -= n; return 1; }
static inline void ops_add_earned(ops_t *o, uint32_t n) { o->earned = n > OPS_EARNED_MAX - o->earned ? OPS_EARNED_MAX : o->earned + n; }

/* roster: 1 when the state changed. A locked bot unlocks; an unlocked one is recruited by A in the roster screen (ops_bot_recruit). */
static inline int ops_bot_unlock(ops_t *o, unsigned id) { if (id >= OPS_ROSTER || o->bot[id].state != OPS_BOT_LOCKED) return 0; o->bot[id].state = OPS_BOT_UNLOCKED; return 1; }
static inline int ops_bot_recruit(ops_t *o, unsigned id) { if (id >= OPS_ROSTER || o->bot[id].state != OPS_BOT_UNLOCKED) return 0; o->bot[id].state = OPS_BOT_RECRUITED; return 1; }
static inline unsigned ops_recruited(const ops_t *o) { unsigned n = 0; for (int i = 0; i < OPS_ROSTER; i++) n += o->bot[i].state == OPS_BOT_RECRUITED; return n; }
/* The team: a recruited bot goes into slot 0..2 (taken out of any other slot first); 1 when it did. A kicked bot stays recruited. */
static inline int ops_slot_assign(ops_t *o, unsigned slot, unsigned id) {
    if (slot >= OPS_SLOTS || id >= OPS_ROSTER || o->bot[id].state != OPS_BOT_RECRUITED) return 0;
    for (int s = 0; s < OPS_SLOTS; s++) if (o->slot[s] == id) o->slot[s] = OPS_SLOT_NONE;
    o->slot[slot] = (uint8_t)id;
    return 1;
}
static inline void ops_slot_clear(ops_t *o, unsigned slot) { if (slot < OPS_SLOTS) o->slot[slot] = OPS_SLOT_NONE; }
static inline int ops_slot_of(const ops_t *o, unsigned id) { for (int s = 0; s < OPS_SLOTS; s++) if (o->slot[s] == id) return s; return -1; }

/* affinity (83, plan 3.2): tiers 0 STRANGER, 1 ACQUAINTED (20), 2 TRUSTED (45), 3 CLOSE (70), 4 BONDED (90). The per-run +8 cap is the caller's. */
static inline unsigned ops_affinity_tier_of(unsigned a) { return a >= 90 ? 4u : a >= 70 ? 3u : a >= 45 ? 2u : a >= 20 ? 1u : 0u; }
static inline unsigned ops_affinity_tier(const ops_t *o, unsigned id) { return id < OPS_ROSTER ? ops_affinity_tier_of(o->bot[id].affinity) : 0u; }
static inline void ops_affinity_add(ops_t *o, unsigned id, int n) {
    if (id >= OPS_ROSTER) return;
    int a = (int)o->bot[id].affinity + n;
    o->bot[id].affinity = (uint8_t)(a < 0 ? 0 : a > 100 ? 100 : a);
}
/* the bot's 16 chat memory flags and the 64 bit global word */
static inline int ops_bot_flag(const ops_t *o, unsigned id, unsigned bit) { return id < OPS_ROSTER && bit < 16 && (o->bot[id].flags >> bit & 1u); }
static inline void ops_bot_flag_set(ops_t *o, unsigned id, unsigned bit) { if (id < OPS_ROSTER && bit < 16) o->bot[id].flags = (uint16_t)(o->bot[id].flags | 1u << bit); }
static inline int ops_global_flag(const ops_t *o, unsigned bit) { return bit < 64 && ((bit < 32 ? o->global_lo >> bit : o->global_hi >> (bit - 32)) & 1u); }
static inline void ops_global_flag_set(ops_t *o, unsigned bit) { if (bit < 32) o->global_lo |= 1u << bit; else if (bit < 64) o->global_hi |= 1u << (bit - 32); }

/* the base (plan 3.6): a level 0..3 per facility */
static inline unsigned ops_facility(const ops_t *o, unsigned f) { return f < OPS_FACILITIES ? o->base[f] : 0u; }
/* the base opens at the first clear of KESTREL YARD (arena 2) */
#define OPS_CHAIN_BASE 5          /* the chain contract whose first clear opens the BASE (outpost_chain.h: the row whose unlock is OPC_UNLOCK_BASE; the chain test pins it) */
static inline int ops_base_open(const ops_t *o) { return ops_arena_cleared(o, 2) || ops_chain_done(o, OPS_CHAIN_BASE); }   /* the old KESTREL YARD clear, or the chain's contract 5 THE RUBBLE (M3, M4) */

/* the profile */
/* MISSION DIFFICULTY (the STORY briefing sets it; firefight_difficulty.h ff_step_of turns it and a contract's stars into the step) */
static inline unsigned ops_mission_difficulty(const ops_t *o) { return o->mission_difficulty < FF_DIFFS ? o->mission_difficulty : (unsigned)FF_DIFF_NORMAL; }
static inline void ops_set_mission_difficulty(ops_t *o, unsigned level) { o->mission_difficulty = (uint8_t)(level < FF_DIFFS ? level : FF_DIFF_NORMAL); }
static inline int ops_interest_has(const ops_t *o, unsigned bit) { return bit < OPS_INTEREST_BITS && (o->interests >> bit & 1u); }
static inline unsigned ops_interest_count(const ops_t *o) { unsigned n = 0; for (int b = 0; b < OPS_INTEREST_BITS; b++) n += o->interests >> b & 1u; return n; }
/* toggles an interest; turning one on past three picks is refused (returns 0) */
static inline int ops_interest_toggle(ops_t *o, unsigned bit) {
    if (bit >= OPS_INTEREST_BITS) return 0;
    if (!(o->interests >> bit & 1u) && ops_interest_count(o) >= OPS_INTEREST_PICKS) return 0;
    o->interests ^= (uint16_t)(1u << bit);
    return 1;
}
/* the TAG checksum picks a voice bank within the gender, stable (plan 2.3, 3.3) */
static inline uint32_t ops_tag_seed(const ops_t *o) { return ops_crc((const uint8_t *)o->tag, OPS_TAG_LEN); }

/* the one live copy, loaded by main.c at start (outpost_vmu.c): no card = the session's RAM */
extern ops_t outpost;
int outpost_load(void);    /* 0 the card had a good file, -1 a default one (no card, no file, a bad file) */
int outpost_store(void);   /* 0 written, -1 no card (the session keeps the RAM copy) */

#endif
