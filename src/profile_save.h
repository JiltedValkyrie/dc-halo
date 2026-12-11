/* The player PROFILE: achievements, skulls found / selected and the campaign wins, kept on the VMU in two files, HALOPROF and HALOPRF2 (GitHub #23 / #33, 2026-11-06).
 * Halo: DCE DEPARTURE (addition): OpenCE retail has no achievements and no skull pickups. Portable (no KOS, stdint and string only), host tested by tests/profile_save_test.c; the VMU calls are two
 * callbacks, so profile_vmu.c is the only KOS code. It never reads or writes the campaign save (HALOSAV), the settings (HALOCFG), the FIREFIGHT record (HALOFIRE) or OUTPOST (HALOPOST), and a
 * new game does not touch it: the profile is permanent.
 *
 * File = 16 byte header + 48 byte body = 64 bytes; with the 128 byte package header 192 bytes = ONE VMU block each, two blocks for the pair, always the same size.
 *   header: "HPRF" | version u8 | pad u8 | used u16 (the body bytes this build writes: 26; a file with used 16 is a b1 / b2 profile, used 24 has a 16 bit mp_maps) | crc32 u32 | generation u32
 *           the crc covers bytes 4..7 (version, pad, used), the generation (12..15) and body[used]; the magic and the crc itself are checked separately.
 *   body (little endian, field by field, never a struct dump):
 *     0 ach u32 (bits 0..28 = achievements 1..29 of docs achievements copy, in order) | 4 skulls_found u32 | 8 skulls_selected u32 (always written 0 and ignored on load since #119: the selection is session only) | 12 wins[4] u8 (campaign finishes EASY..LEGENDARY, saturate 255)
 *     16 ach2 u32 (#51 F-PROFILE-ACH2: bits 0..10 = the OUTPOST rows OP01..OP11, bits 11..21 = the MULTIPLAYER rows MP01..MP11; global row index 32 + bit) | 20 mp_modes u8 (bit per game type won,
 *       MP_MODE_*, bits 0..4) | 21 pad | 22 mp_maps u32 (bit per match map won, map index - MAP_MP_FIRST; a used 24 file holds it as u16 at 22)
 *     26..47 reserved, zero (room for counters; a build with a larger `used` reads an older file with defaults, the HALOPOST rule: used 16 reads ach2 / mp_* as 0, used 20 reads ach2 only, used 24 reads mp_maps from 22..23 only)
 * Power loss / a pulled card: KOS vmufs_write (OVERWRITE) frees the old entry, reuses a block and writes the DATA block first, then the FAT, then the directory, so an interrupted write can leave the
 * one file half written (crc fail). Hence the pair: a write goes to the file that does NOT hold the newest good generation, so the other file still holds everything up to the previous write; load
 * reads both and takes the newest good crc (signed generation compare, wrap safe; equal generation: HALOPROF wins). The KOS directory / FAT critical point itself (a corrupt card) is not covered,
 * the same exposure HALOCFG and HALOPOST have.
 * WRITE RULES: a find / unlock sets its bit in RAM, arms ONE write (write_pending) and queues the toasts; the frame after "SAVING..." is drawn (saving_drawn) prf_frame writes; loops that
 * draw no frame call prf_flush. prf_write is the ONLY code that clears write_pending (success, failure and no card alike), so a failed write or a missing card never keeps the player in a menu; while it
 * is set every leave path is refused (prf_try_leave). A failed write keeps `dirty`; prf_save_point re-arms it (one try per save point; after 3 failures in play only from a menu). debug_cheating is
 * set the moment any gameplay-changing DEBUG row is used and refuses every change. The mode gate (single-player campaign only) is the caller's `allowed` argument. */
#ifndef DCE_PROFILE_SAVE_H
#define DCE_PROFILE_SAVE_H

#include <stdint.h>
#include <string.h>
#include "dce_mem.h"

#define PRF_FILE_A "HALOPROF"
#define PRF_FILE_B "HALOPRF2"
#define PRF_MAGIC "HPRF"
#define PRF_VERSION 1
#define PRF_HEADER_BYTES 16
#define PRF_BODY_MIN 16         /* the b1 / b2 profile: ach, skulls, wins */
#define PRF_BODY_BYTES 26       /* what this build writes and the crc covers (ach2 at 16, mp_modes 20, mp_maps u32 at 22; used 24 = the u16 mp_maps) */
#define PRF_BODY_MAX 48
#define PRF_FILE_BYTES (PRF_HEADER_BYTES + PRF_BODY_MAX)   /* 64 */
#define PRF_READ_CAP 512        /* a block: the package pads its data to it */

#define PRF_ACH_COUNT 31        /* #473: + bit 30 Two Heads are Better than One (an old file's bit 30 is 0: the mask was 0x3FFFFFFF, see tests/profile_save_test.c) */
#define PRF_ACH_MASK 0x7FFFFFFFu
#define PRF_ACH2_COUNT 22       /* ach2 rows 0..21 (page rows 32..53): OUTPOST OP01..OP11 (ach2 bits 0..10), MULTIPLAYER MP01..MP11 (bits 11..21) */
#define PRF_ACH2_MASK 0x3FFFFFu
#define PRF_A2_BASE 32          /* global row index of ach2 bit 0 (the toast code is the index + 1) */
#define PRF_A2_OUTPOST0 0       /* OP01 Suit Up, OP02 Second Skin, OP03 The Long Watch, OP04 Hold the Door, OP05 The Weld Holds, OP06 A Room with a Door, OP07 Load Bearing, OP08 Forward Outpost, OP09 Millionaire, OP10 Got to Know You, OP11 Crush Crush */
#define PRF_A2_OUTPOSTS 11
#define PRF_A2_MP0 11           /* MP01 Lock and Load (any win), MP02 Slayer, MP03 CTF, MP04 King of the Hill, MP05 Oddball, MP06 Race, MP07 Killtacular, MP08 Running Riot, MP09 Full House, MP10 Grand Tour, MP11 How Did We Get Here? */
#define PRF_A2_MP_WIN 11
#define PRF_A2_MP_KILLTACULAR 17
#define PRF_A2_MP_RIOT 18
#define PRF_A2_MP_FULLHOUSE 19
#define PRF_A2_MP_GRAND 20
#define PRF_A2_MP_H2 21         /* MP11 How Did We Get Here?: the game over of a match on a Halo 2 map (the map table's origin flag) */
#define PRF_MP_MODES 5          /* MP_MODE_SLAYER 0, KING 1, CTF 2, ODDBALL 3, RACE 4 (mp_engine.h) */
#define PRF_MP_MODES_ALL ((1u << PRF_MP_MODES) - 1u)
#define PRF_MP_MAP_BITS 32u   /* mp_maps holds one bit a match map row; later rows have none */
#ifndef PRF_MP_MAPS_ALL         /* the match maps of the disc (bit = map - MAP_MP_FIRST); the game defines it from MAP_MP_COUNT before the include */
#define PRF_MP_MAPS_ALL 0xFFFFFFFFu
#endif
#define PRF_DIFFS 4
#define PRF_SKULLS 7            /* Bandanna 0, Grunt Birthday Party 1, Spoils 2 (was Iron), Mythic 3, Boom 4, Famine 5, Pinata 6 */
#define PRF_SKULL_MASK ((1u << PRF_SKULLS) - 1u)
#define PRF_SKULL_COSMETIC (1u << 1)   /* #119 (her point 11-08, Scholar): Grunt Birthday Party is confetti and cheers only; it never stops an achievement. The other five change gameplay and keep the gate. */
/* achievement bit = id - 1 (achievements copy, 2026-11-06) */
#define PRF_A_EGG0 0            /* ids 1..5: Megg, Madrigal Debut, No Smoking, Dry Throat, T-Rex */
#define PRF_A_MISSION0 5        /* ids 6..15: a10 a30 a50 b30 b40 c10 c20 c40 d20 d40 */
#define PRF_A_MISSIONS 10
#define PRF_A_FINISH 15         /* id 16 Finish the Fight (any difficulty) */
#define PRF_A_EASY 16           /* ids 17..20: Easy, Normal, Heroic, Legendary; a higher finish unlocks all lower */
#define PRF_A_SKULL0 20         /* ids 21..27: the skull rows (derived from the found mask) */
#define PRF_A_HEADHUNTER 27     /* id 28: every skull found (derived) */
#define PRF_A_PARADOX 28        /* id 29: Time Paradox, the Halo 2 Chief found in the ONI DATABASE (#49; before It's Thinking, which asks for it) */
#define PRF_A_THINKING 29       /* id 30: every other achievement (derived) */
#define PRF_A_TWOHEADS 30       /* id 31: Two Heads are Better than One, a second skull taken while one is in hand (#473, F-SKULLBASHER; a direct row, counts toward It's Thinking: 2026-11-23) */
#define PRF_OTHERS_MASK 0x5FFFFFFFu   /* bits 0..28 and 30 */
/* The skulls this build ships (a skull not finished is NOT in the list, Lead 2026-11-06): the game defines PRF_SKULL_SHIPPED before the include (profile.h); the host test and any other
 * user get all seven. Only a shipped skull has a row, counts for Headhunter, and the SHOWN rows are what It's Thinking asks for. A found bit of an unshipped skull is kept in the file. */
#ifndef PRF_SKULL_SHIPPED
#define PRF_SKULL_SHIPPED PRF_SKULL_MASK
#endif
/* The eggs are listed the same way: PRF_EGG_SHIPPED (bit n = egg n, the game defines it before the include) names the eggs whose behaviour is in the build; an egg row without its hook is NOT in the list
 * (Lead 2026-11-06) and tests/test_profile_pages.py fails a shipped egg that has no prf_unlock for it. The host test gets all five. */
#ifndef PRF_EGG_SHIPPED
#define PRF_EGG_SHIPPED 0x1Fu
#endif
#define PRF_SHOWN_MASK ((0xFFFE0u | (uint32_t)PRF_EGG_SHIPPED) | ((uint32_t)PRF_SKULL_SHIPPED << PRF_A_SKULL0) | (1u << PRF_A_HEADHUNTER) | (1u << PRF_A_PARADOX) | (1u << PRF_A_THINKING) | (1u << PRF_A_TWOHEADS))
#define PRF_OTHERS_SHOWN (PRF_SHOWN_MASK & ~(1u << PRF_A_THINKING))

#define PRF_TOAST_MAX 16
#define PRF_TOAST_SKULL 0x80u   /* toast code: this | skull index = SKULL FOUND; 1..30 = that achievement (id = bit + 1, up to 31; the ach2 rows follow at 33) */
#define PRF_NO_FILE 0xFFu
#define PRF_MAX_FAILS 3

typedef struct { uint32_t ach, skulls_found, skulls_selected; uint8_t wins[PRF_DIFFS]; uint32_t ach2; uint8_t mp_modes; uint32_t mp_maps; } prf_t;

typedef struct {
    prf_t p;
    uint32_t generation;       /* of the newest good file, 0 none */
    uint8_t newest_slot;       /* 0 HALOPROF, 1 HALOPRF2, PRF_NO_FILE: no good file */
    uint8_t dirty;             /* a change is not on the card yet */
    uint8_t write_pending;     /* a write is armed: every leave path is refused until prf_write ran */
    uint8_t saving_drawn;      /* the "SAVING..." corner was drawn this pending: prf_frame may write */
    uint8_t select_dirty;      /* the selected mask changed: written when the skull page is left */
    uint8_t head_start;        /* #473 HEAD START: the SKULLS page's row, ON / OFF; session only, never packed or written (a boot starts OFF, like the skulls_selected mask); read by level.c at a campaign load */
    uint8_t debug_cheating;    /* a gameplay-changing DEBUG row was used this session: nothing is earned or found */
    uint8_t fails;             /* failed writes in a row */
    uint8_t held;              /* a leave was refused: re-issue it once the write is done */
    uint8_t toast_n;
    uint8_t toast[PRF_TOAST_MAX];
} prf_state_t;

typedef int (*prf_read_fn)(void *user, int slot, uint8_t *buf, unsigned cap);          /* the file's data bytes, or < 0 (no card, no file, unreadable) */
typedef int (*prf_write_fn)(void *user, int slot, const uint8_t *buf, unsigned n);     /* 0 written, < 0 failed (no card included) */

static inline uint32_t prf_crc_run(uint32_t c, const uint8_t *d, unsigned n) {
    for (unsigned i = 0; i < n; i++) { c ^= d[i]; for (int b = 0; b < 8; b++) c = c >> 1 ^ (0xedb88320u & (0u - (c & 1u))); }
    return c;
}
static inline uint32_t prf_file_crc(const uint8_t *d, unsigned used) {
    uint32_t c = 0xffffffffu;
    c = prf_crc_run(c, d + 4, 4);                      /* version | pad | used */
    c = prf_crc_run(c, d + 12, 4);                     /* generation */
    c = prf_crc_run(c, d + PRF_HEADER_BYTES, used);    /* body */
    return ~c;
}
static inline void prf_put32(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24); }
static inline uint32_t prf_get32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
/* `a` is newer than `b` (signed difference: wrap safe) */
static inline int prf_gen_newer(uint32_t a, uint32_t b) { return (int32_t)(a - b) > 0; }

static inline void prf_default(prf_state_t *s) {
    dce_memset(s, 0, sizeof(*s));
    s->newest_slot = PRF_NO_FILE;
}

/* The rows that follow from the others: a skull row for each found skull, Headhunter, It's Thinking. Used on load (silent) and after a change. */
static inline void prf_derive(prf_t *p) {
    p->skulls_found &= PRF_SKULL_MASK;
    p->skulls_selected &= p->skulls_found;
    p->ach |= (p->skulls_found & PRF_SKULL_SHIPPED) << PRF_A_SKULL0;
    if ((p->skulls_found & PRF_SKULL_SHIPPED) == PRF_SKULL_SHIPPED) p->ach |= 1u << PRF_A_HEADHUNTER;
    if ((p->ach & PRF_OTHERS_SHOWN) == PRF_OTHERS_SHOWN) p->ach |= 1u << PRF_A_THINKING;
    p->ach &= PRF_ACH_MASK;
    p->ach2 &= PRF_ACH2_MASK;
    p->mp_modes &= (uint8_t)PRF_MP_MODES_ALL;
    p->mp_maps &= PRF_MP_MAPS_ALL;
    if (p->mp_modes == PRF_MP_MODES_ALL) p->ach2 |= 1u << PRF_A2_MP_FULLHOUSE;
    if (p->mp_maps == PRF_MP_MAPS_ALL) p->ach2 |= 1u << PRF_A2_MP_GRAND;
}

static inline unsigned prf_pack(const prf_t *p, uint32_t generation, uint8_t out[PRF_FILE_BYTES]) {
    dce_memset(out, 0, PRF_FILE_BYTES);
    uint8_t *b = out + PRF_HEADER_BYTES;
    prf_put32(b, p->ach & PRF_ACH_MASK);
    prf_put32(b + 4, p->skulls_found & PRF_SKULL_MASK);
    prf_put32(b + 8, 0u);   /* #119: the selection is session only, never written (the field stays so the file layout is unchanged) */
    dce_memcpy(b + 12, p->wins, PRF_DIFFS);
    prf_put32(b + 16, p->ach2 & PRF_ACH2_MASK);
    b[20] = (uint8_t)(p->mp_modes & PRF_MP_MODES_ALL);
    prf_put32(b + 22, p->mp_maps);
    dce_memcpy(out, PRF_MAGIC, 4);
    out[4] = PRF_VERSION;
    out[6] = (uint8_t)PRF_BODY_BYTES; out[7] = 0;
    prf_put32(out + 12, generation);
    prf_put32(out + 8, prf_file_crc(out, PRF_BODY_BYTES));
    return PRF_FILE_BYTES;
}

/* 0 ok (p filled and sanitised, *generation set), -1: magic, version, size or crc wrong (p is left as it was). Every field is clamped, so a hand edited file cannot break the game. */
static inline int prf_unpack(prf_t *p, uint32_t *generation, const uint8_t *d, unsigned size) {
    if (size < PRF_HEADER_BYTES + PRF_BODY_MIN || memcmp(d, PRF_MAGIC, 4) || d[4] != PRF_VERSION) return -1;
    const unsigned used = (unsigned)d[6] | (unsigned)d[7] << 8;
    if (used < PRF_BODY_MIN || used > PRF_BODY_MAX || PRF_HEADER_BYTES + used > size) return -1;   /* a later version may append; this one reads the part it knows */
    if (prf_get32(d + 8) != prf_file_crc(d, used)) return -1;
    const uint8_t *b = d + PRF_HEADER_BYTES;
    prf_t q;
    dce_memset(&q, 0, sizeof(q));
    q.ach = prf_get32(b) & PRF_ACH_MASK;
    q.skulls_found = prf_get32(b + 4) & PRF_SKULL_MASK;
    q.skulls_selected = 0u;   /* #119: an old profile's selected bits (offset 8) are ignored: every boot starts with no skull on */
    dce_memcpy(q.wins, b + 12, PRF_DIFFS);
    if (used >= 20) q.ach2 = prf_get32(b + 16) & PRF_ACH2_MASK;   /* a b1 / b2 file (used 16) has no ach2 and no mp masks */
    if (used >= 24) { q.mp_modes = (uint8_t)(b[20] & PRF_MP_MODES_ALL); q.mp_maps = (uint32_t)b[22] | (uint32_t)b[23] << 8; }   /* a b3 file (used 24) holds 16 map bits */
    if (used >= 26) q.mp_maps |= (uint32_t)b[24] << 16 | (uint32_t)b[25] << 24;
    prf_derive(&q);
    *p = q;
    *generation = prf_get32(d + 12);
    return 0;
}

/* Reads both files: the newest good one wins (equal generation: HALOPROF). Returns how many files were good (0 = defaults, the next write goes to HALOPROF). */
static inline int prf_load(prf_state_t *s, prf_read_fn rd, void *user) {
    uint8_t buf[PRF_READ_CAP];
    prf_t p[2];
    uint32_t g[2] = { 0, 0 };
    int ok[2] = { 0, 0 };
    prf_default(s);
    for (int slot = 0; slot < 2; slot++) {
        const int n = rd ? rd(user, slot, buf, sizeof(buf)) : -1;
        ok[slot] = n > 0 && prf_unpack(&p[slot], &g[slot], buf, (unsigned)n) == 0;
    }
    if (!ok[0] && !ok[1]) return 0;
    const int pick = ok[0] && ok[1] ? (prf_gen_newer(g[1], g[0]) ? 1 : 0) : (ok[0] ? 0 : 1);
    s->p = p[pick];
    s->generation = g[pick];
    s->newest_slot = (uint8_t)pick;
    return ok[0] + ok[1];
}

/* The file the next write goes to: never the one holding the newest good generation. */
static inline int prf_target(const prf_state_t *s) { return s->newest_slot == 0u ? 1 : 0; }

/* THE write, and the only code that clears write_pending (success, failure and no card alike: it can never keep anyone from leaving). 0 written, -1 failed (dirty stays for the next save point). */
static inline int prf_write(prf_state_t *s, prf_write_fn wr, void *user) {
    uint8_t buf[PRF_FILE_BYTES];
    const int slot = prf_target(s);
    const uint32_t gen = s->generation + 1u;
    const unsigned n = prf_pack(&s->p, gen, buf);
    const int rv = wr ? wr(user, slot, buf, n) : -1;
    if (rv == 0) {
        s->generation = gen;
        s->newest_slot = (uint8_t)slot;
        s->dirty = 0;
        s->fails = 0;
    } else if (s->fails < 255) s->fails++;
    s->select_dirty = 0;   /* the page may close either way; a failed write keeps `dirty` for the next save point */
    s->saving_drawn = 0;
    s->write_pending = 0;
    return rv == 0 ? 0 : -1;
}

/* the frame hook: writes once the corner text has been on screen */
static inline int prf_frame(prf_state_t *s, prf_write_fn wr, void *user) { return s->write_pending && s->saving_drawn ? prf_write(s, wr, user) : 0; }
/* a loop that draws no "SAVING..." frame (loading screen, cutscene skip, level exit, mission end screen): writes now if one is armed */
static inline int prf_flush(prf_state_t *s, prf_write_fn wr, void *user) { return s->write_pending ? prf_write(s, wr, user) : 0; }
static inline void prf_saving_drawn(prf_state_t *s) { if (s->write_pending) s->saving_drawn = 1; }

/* every leave path asks: pause open, menu back, quit to title, level change / complete / mission end / death restart, the skull page. A refusal is remembered (held) so the caller can re-issue it. */
static inline int prf_leave_ok(const prf_state_t *s) { return !s->write_pending; }
static inline int prf_try_leave(prf_state_t *s) { if (s->write_pending) { s->held = 1; return 0; } return 1; }
static inline int prf_take_held(prf_state_t *s) { if (s->write_pending || !s->held) return 0; s->held = 0; return 1; }

static inline void prf_cheat(prf_state_t *s) { s->debug_cheating = 1; }
static inline int prf_open(const prf_state_t *s, int allowed) { return allowed && !s->debug_cheating; }

static inline void prf_toast(prf_state_t *s, uint8_t code) { if (s->toast_n < PRF_TOAST_MAX) s->toast[s->toast_n++] = code; }
static inline int prf_toast_pop(prf_state_t *s) {
    if (!s->toast_n) return 0;
    const int code = s->toast[0];
    dce_memmove(s->toast, s->toast + 1, (size_t)--s->toast_n);
    return code;
}

/* After a change: derive the dependent rows, queue the toasts (SKULL FOUND first, then the achievements in order) and arm ONE write for everything that changed. 1 when something changed. */
static inline int prf_settle(prf_state_t *s, uint32_t ach_before, uint32_t found_before, int data_changed) {
    prf_derive(&s->p);
    const uint32_t found_new = s->p.skulls_found & ~found_before, ach_new = s->p.ach & ~ach_before;
    for (unsigned i = 0; i < PRF_SKULLS; i++) if (found_new >> i & 1u) prf_toast(s, (uint8_t)(PRF_TOAST_SKULL | i));
    for (unsigned i = 0; i < PRF_ACH_COUNT; i++) if (ach_new >> i & 1u) prf_toast(s, (uint8_t)(i + 1u));
    if (!found_new && !ach_new && !data_changed) return 0;
    s->dirty = 1;
    s->write_pending = 1;
    s->saving_drawn = 0;
    return 1;
}

/* An achievement earned by an event (an egg, a mission): the direct bits only; the derived rows come from prf_find. */
static inline int prf_unlock(prf_state_t *s, int allowed, unsigned bit) {
    if (!prf_open(s, allowed) || (bit >= PRF_A_SKULL0 && bit != PRF_A_PARADOX && bit != PRF_A_TWOHEADS) || (s->p.ach >> bit & 1u)) return 0;
    const uint32_t a = s->p.ach, f = s->p.skulls_found;
    s->p.ach |= 1u << bit;
    return prf_settle(s, a, f, 0);
}
/* #51 ach2 rows (OUTPOST OP01..OP11, MULTIPLAYER MP01..MP11): `row` = the ach2 bit. The caller's `allowed` is the mode gate (OUTPOST only for an OP row, a MULTIPLAYER match only for an MP row), debug_cheating still refuses. */
static inline int prf_unlock2(prf_state_t *s, int allowed, unsigned row) {
    if (!prf_open(s, allowed) || row >= PRF_ACH2_COUNT || (s->p.ach2 >> row & 1u)) return 0;
    s->p.ach2 |= 1u << row;
    prf_toast(s, (uint8_t)(PRF_A2_BASE + row + 1u));
    s->dirty = 1; s->write_pending = 1; s->saving_drawn = 0;
    return 1;
}
/* A MULTIPLAYER match won by the player (or his team) in game type `mode` on match map index `map`: Lock and Load, that type's row, the two masks, Full House and Grand Tour. Bots count. 1 when something changed. */
static inline int prf_mp_win(prf_state_t *s, int allowed, unsigned mode, unsigned map) {
    static const uint8_t mode_row[PRF_MP_MODES] = { PRF_A2_MP0 + 1, PRF_A2_MP0 + 3, PRF_A2_MP0 + 2, PRF_A2_MP0 + 4, PRF_A2_MP0 + 5 };   /* Slayer, King, CTF, Oddball, Race */
    if (!prf_open(s, allowed) || mode >= PRF_MP_MODES) return 0;
    int changed = prf_unlock2(s, allowed, PRF_A2_MP_WIN);
    changed |= prf_unlock2(s, allowed, mode_row[mode]);
    const uint8_t m0 = s->p.mp_modes; const uint32_t p0 = s->p.mp_maps;
    s->p.mp_modes |= (uint8_t)(1u << mode);
    if (map < PRF_MP_MAP_BITS)   /* a row without a bit: the win still counts for the rest */
        s->p.mp_maps |= 1u << map;
    s->p.mp_maps &= PRF_MP_MAPS_ALL;
    if (s->p.mp_modes != m0 || s->p.mp_maps != p0) { s->dirty = 1; s->write_pending = 1; s->saving_drawn = 0; changed = 1; }
    if (s->p.mp_modes == PRF_MP_MODES_ALL) changed |= prf_unlock2(s, allowed, PRF_A2_MP_FULLHOUSE);
    if (s->p.mp_maps == PRF_MP_MAPS_ALL) changed |= prf_unlock2(s, allowed, PRF_A2_MP_GRAND);
    return changed;
}
static inline int prf_find(prf_state_t *s, int allowed, unsigned skull) {
    if (!prf_open(s, allowed) || skull >= PRF_SKULLS || (s->p.skulls_found >> skull & 1u)) return 0;
    const uint32_t a = s->p.ach, f = s->p.skulls_found;
    s->p.skulls_found |= 1u << skull;
    return prf_settle(s, a, f, 0);
}
/* The campaign finished on `diff` 0..3: Finish the Fight, that difficulty's row and every lower one, and the wins count. */
static inline int prf_finish(prf_state_t *s, int allowed, unsigned diff) {
    if (!prf_open(s, allowed) || diff >= PRF_DIFFS) return 0;
    const uint32_t a = s->p.ach, f = s->p.skulls_found;
    const uint8_t w = s->p.wins[diff];
    if (w < 255u) s->p.wins[diff] = (uint8_t)(w + 1u);
    s->p.ach |= 1u << PRF_A_FINISH;
    for (unsigned d = 0; d <= diff; d++) s->p.ach |= 1u << (PRF_A_EASY + d);
    return prf_settle(s, a, f, s->p.wins[diff] != w);
}
/* The player page: selected skulls, never one that is not found. SESSION ONLY (#119, 11-08): nothing is written, a boot starts with none selected; found skulls stay saved.
 * A locked profile (debug_cheating, or `allowed` 0 outside the single-player campaign) can still turn a skull OFF, never ON: she was stuck with a skull on and no way to clear it. */
static inline int prf_select(prf_state_t *s, int allowed, uint32_t mask) {
    mask &= s->p.skulls_found;
    if (!prf_open(s, allowed)) mask &= s->p.skulls_selected;
    if (mask == s->p.skulls_selected) return 0;
    s->p.skulls_selected = mask;
    return 1;
}
/* Leaving the skull page: a changed selection arms the write; 1 when the page may close now (nothing to write), 0 held until prf_write ran. */
static inline int prf_leave_page(prf_state_t *s) {
    if (s->select_dirty && !s->write_pending) { s->write_pending = 1; s->saving_drawn = 0; }
    return prf_try_leave(s);
}
/* A save point (level load, pause open, level end, MAIN / TITLE): a failed or card-less write is armed again, one try; after PRF_MAX_FAILS failures in play only from a menu. 1 when armed. */
static inline int prf_save_point(prf_state_t *s, int in_menu) {
    if (!s->dirty || s->write_pending || (s->fails >= PRF_MAX_FAILS && !in_menu)) return 0;
    s->write_pending = 1;
    s->saving_drawn = 0;
    return 1;
}

#endif
