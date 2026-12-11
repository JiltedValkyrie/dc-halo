/* FIELD OPS character record on the VMU (docs/archive/feature/VMU_MINIGAME.md sections 1 and 5): the 16 byte HALOCHR v1 record, its CRC-16, and the rules that merge a VMU's
 * training into the console's OUTPOST profile. Pure code: no VMU, no ops_t, so the host test (tests/vmu_char_test.c) runs it on the PC.
 * Halo: DCE DEPARTURE, port-only extra, not OpenCE (OpenCE has no VMU training, no character sharing). */
#ifndef VMU_CHAR_H
#define VMU_CHAR_H

#include <stdint.h>
#include <string.h>
#include "dce_mem.h"

#define VCHR_FILE_BYTES 16
#define VCHR_MAGIC 0xC1u                 /* magic and version: v1 only, future formats are refused, not guessed */
#define VCHR_SKILLS 5                    /* SHIELD, MOVE, MELEE, REVIVE, AIM (the capped stats of outpost_caps.h) */
#define VCHR_LEVEL_MAX 7                 /* 3 bits per level */
#define VCHR_SESSIONS_PER_DAY 3
#define VCHR_IDENT_LIMIT UINT64_C(64349538048)   /* OPSH_PROFILE_VALUES: the 36-bit share payload, every value is a legal profile */
#define VCHR_DAY_LIMIT 30000u            /* a day stamp at or past this is refused: no plausible VMU clock gets there, and a hostile card must not hold a value for decades */
#define VCHR_MERGE_LEVEL_STEP 2          /* a merge raises one skill by at most this many levels */
#define VCHR_MERGE_XP_MAX 300u           /* a merge adds at most this much XP */

enum { VCHR_OK = 0, VCHR_E_MAGIC = -1, VCHR_E_CRC = -2, VCHR_E_RANGE = -3 };
enum { VCHR_M_MERGED = 0, VCHR_M_REPLAY = -1, VCHR_M_IDENT = -2, VCHR_M_FUTURE = -3 };

/* The record as the VMU keeps it. ident is the 36-bit share payload (outpost_share.h opsh_encode without its CRC-12). */
typedef struct {
    uint64_t ident;
    uint8_t level[VCHR_SKILLS];          /* 0..VCHR_LEVEL_MAX */
    uint16_t xp;                         /* training XP, a total that is never lowered */
    uint16_t day;                        /* last training day, days since the VMU clock's epoch, 0 = never */
    uint8_t sessions;                    /* sessions today, 0..VCHR_SESSIONS_PER_DAY */
    uint8_t counter;                     /* session counter, wraps at 256 */
} vchr_t;

/* What the console keeps of a character's training. Its fields go to HALOPOST body 540..547 (outpost_save.h) one by one, never as a memcpy:
 * the struct is larger than those eight bytes (padding). merged is 0 until the first record was merged, so a counter of 0 is a valid first session. */
typedef struct {
    uint8_t level[VCHR_SKILLS];
    uint16_t xp;
    uint16_t day;
    uint8_t counter;                     /* the session counter last merged, valid when merged is 1 */
    uint8_t merged;
} vchr_store_t;

/* CRC-16/CCITT-FALSE (poly 0x1021, init 0xFFFF, no reflection): check value of "123456789" is 0x29B1. */
static inline uint16_t vchr_crc16(const uint8_t *d, unsigned n) {
    uint16_t crc = 0xFFFFu;
    for (unsigned i = 0; i < n; i++) {
        crc ^= (uint16_t)d[i] << 8;
        for (int b = 0; b < 8; b++) crc = (uint16_t)((crc << 1) ^ ((crc & 0x8000u) ? 0x1021u : 0u));
    }
    return crc;
}

/* Layout: 0 magic | 1..5 ident (little endian) | 6..7 five 3-bit levels | 8..9 xp | 10..11 day | 12 sessions | 13 counter | 14..15 crc16 of 0..13 */
/* Writes out only when every field is in range (VCHR_E_RANGE otherwise, out untouched): a level of 8 must not wrap to 0 in a record whose CRC is valid. */
static inline int vchr_pack(const vchr_t *c, uint8_t out[VCHR_FILE_BYTES]) {
    uint16_t levels = 0;
    if (c->ident >= VCHR_IDENT_LIMIT || c->sessions > VCHR_SESSIONS_PER_DAY || c->day >= VCHR_DAY_LIMIT) return VCHR_E_RANGE;
    for (unsigned i = 0; i < VCHR_SKILLS; i++) {
        if (c->level[i] > VCHR_LEVEL_MAX) return VCHR_E_RANGE;
        levels |= (uint16_t)(c->level[i] << (3u * i));
    }
    dce_memset(out, 0, VCHR_FILE_BYTES);
    out[0] = VCHR_MAGIC;
    for (unsigned i = 0; i < 5; i++) out[1 + i] = (uint8_t)(c->ident >> (8u * i));
    out[6] = (uint8_t)levels;
    out[7] = (uint8_t)(levels >> 8);
    out[8] = (uint8_t)c->xp;
    out[9] = (uint8_t)(c->xp >> 8);
    out[10] = (uint8_t)c->day;
    out[11] = (uint8_t)(c->day >> 8);
    out[12] = c->sessions;
    out[13] = c->counter;
    const uint16_t crc = vchr_crc16(out, 14);
    out[14] = (uint8_t)crc;
    out[15] = (uint8_t)(crc >> 8);
    return VCHR_OK;
}

/* Reads a record. VCHR_OK fills c; otherwise c is left as it was. A record is read only when magic, CRC and every range pass. */
static inline int vchr_unpack(const uint8_t in[VCHR_FILE_BYTES], vchr_t *c) {
    if (in[0] != VCHR_MAGIC) return VCHR_E_MAGIC;
    if ((uint16_t)(in[14] | in[15] << 8) != vchr_crc16(in, 14)) return VCHR_E_CRC;
    vchr_t r;
    r.ident = 0;
    for (unsigned i = 0; i < 5; i++) r.ident |= (uint64_t)in[1 + i] << (8u * i);
    const uint16_t levels = (uint16_t)(in[6] | in[7] << 8);
    for (unsigned i = 0; i < VCHR_SKILLS; i++) r.level[i] = (uint8_t)((levels >> (3u * i)) & VCHR_LEVEL_MAX);
    r.xp = (uint16_t)(in[8] | in[9] << 8);
    r.day = (uint16_t)(in[10] | in[11] << 8);
    r.sessions = in[12];
    r.counter = in[13];
    if (r.ident >= VCHR_IDENT_LIMIT || (levels >> 15) || r.sessions > VCHR_SESSIONS_PER_DAY || r.day >= VCHR_DAY_LIMIT) return VCHR_E_RANGE;
    *c = r;
    return VCHR_OK;
}

/* Merges a checked record into the console's store (docs/archive/feature/VMU_MINIGAME.md section 5). Store and identity:
 * the record must be this character (ident == own_ident), a session not yet merged (counter differs from the last merged one), and a day not in the future (day <= today).
 * Levels keep the higher of own and VMU, and rise by at most VCHR_MERGE_LEVEL_STEP per merge. XP keeps the higher total, and adds at most VCHR_MERGE_XP_MAX per merge.
 * A refused merge changes nothing. Returns VCHR_M_MERGED or a VCHR_M_* refusal. */
/* The session counter wraps at 256: a counter is newer when it is 1..127 steps after the last merged one. Equal or older is a replay. */
static inline int vchr_newer(uint8_t counter, uint8_t than) {
    const unsigned d = (uint8_t)(counter - than);
    return d != 0 && d < 128;
}

static inline int vchr_merge(vchr_store_t *own, uint64_t own_ident, const vchr_t *in, uint16_t today) {
    if (in->ident != own_ident) return VCHR_M_IDENT;
    if (own->merged && !vchr_newer(in->counter, own->counter)) return VCHR_M_REPLAY;
    if (in->day > today) return VCHR_M_FUTURE;
    vchr_store_t next = *own;
    for (unsigned i = 0; i < VCHR_SKILLS; i++) {
        unsigned top = own->level[i] + VCHR_MERGE_LEVEL_STEP;
        if (top > VCHR_LEVEL_MAX) top = VCHR_LEVEL_MAX;
        unsigned want = in->level[i] < top ? in->level[i] : top;
        if (want > next.level[i]) next.level[i] = (uint8_t)want;
    }
    unsigned xp_top = (unsigned)own->xp + VCHR_MERGE_XP_MAX;
    if (xp_top > 0xFFFFu) xp_top = 0xFFFFu;
    const unsigned xp_want = in->xp < xp_top ? in->xp : xp_top;
    if (xp_want > next.xp) next.xp = (uint16_t)xp_want;
    next.day = in->day;                              /* the day of the last merge: a later record of another day pays once (outpost_train.h), an older one is not a replay */
    next.counter = in->counter;
    next.merged = 1;
    *own = next;
    return VCHR_M_MERGED;
}

/* One VMU of an OUTPOST auto-check: ok is 1 when vchr_unpack read its record (rec is then valid). */
typedef struct {
    uint8_t ok;
    vchr_t rec;
} vchr_card_t;

#endif
