/* FIREFIGHT, the record (piece C; docs/archive/firefight/FIREFIGHT.md). Portable (no KOS), host tested by tests/firefight_record_test.c.
 * DEPARTURE, not OpenCE: OpenCE has no Firefight. The best sixteen runs by score, kept in the VMU file HALOFIRE (firefight_vmu.c); the rest are dropped, so the file never grows. HALOCFG and the campaign save are untouched.
 * File: "FFR2" | count u8 | flags u8 | pad 2 | crc32 u32 of the entries | count x 30 byte entries, little endian field by field (never a struct dump). 12 + 16 x 30 = 492 bytes at most.
 * FFR2 (2026-10-25): sixteen runs instead of ten, and an entry also keeps the match's humans and bots (bytes 28 and 29). A FFR1 file fails the magic and reads as an empty table (nothing had shipped). 
 * flags (byte 5, a pad byte before 2026-10-25: old files read 0, the byte is kept in FFR2): FFR_FLAG_FPS30, the FIREFIGHT page's FRAME RATE row set to 30; bits 1-3 PLAYERS (firefight_players.h); bits 4-6 DIFFICULTY
 * as level + 1 (firefight_difficulty.h ffd_level_from_flags: 0 reads NORMAL).
 * DIFFICULTY in an entry (docs/archive/outpost/OUTPOST_MISSIONS.md section 4, no version step: an old row reads exactly as before, step 3 free play at NORMAL): byte 6 bit 0 is won, bits 1-7 the contract (0 free play, else
 * the chain's number 1..127); byte 7 bit 0 is endless, bits 1-3 step + 1 and bits 4-6 level + 1 (0 in both: an old row, step 3 and NORMAL). The level is kept beside the step so the row's word needs no contract table
 * (a contract's step depends on its stars). Byte 5 stays side | ARENA pick << 4 (level.c firefight_record_run). */
#ifndef DCE_FIREFIGHT_RECORD_H
#define DCE_FIREFIGHT_RECORD_H

#include <stdint.h>
#include <string.h>

#include "firefight_difficulty.h"   /* FF_STEPS, FF_STEP_TODAY, FF_DIFFS */
#include "dce_mem.h"

#define FFR_MAX 16
#define FFR_WEAPONS 8            /* weapon.h WPN_CE_TYPES (level.c asserts it) */
#define FFR_ENTRY_BYTES 30
#define FFR_FILE_MAX (12 + FFR_MAX * FFR_ENTRY_BYTES)
#define FFR_FILE_NAME "HALOFIRE"
#define FFR_MAGIC "FFR2"

typedef struct {
    uint32_t score;
    uint8_t wave, side, won, endless;   /* wave reached; FF_SIDE_*; won: wave 10 was cleared; endless: the run went past 10 */
    uint16_t seconds, kills;
    uint8_t humans, bots;               /* the match as it started: human players and Chief bots (1 and 0 for a solo match) */
    uint16_t shots[FFR_WEAPONS];        /* rounds fired with each weapon kind (WPN_ order): the favourite weapon is the most fired */
    uint8_t step1, level1, contract;    /* DIFFICULTY: step + 1 and level + 1 (0: an old row, read by ffr_entry_step / ffr_entry_level as step 3, NORMAL); the contract, 0 free play */
} ffr_entry_t;
#define FFR_FLAG_FPS30 1u      /* FRAME RATE 30 chosen; clear = 60, the default (no file, an old file, a bad checksum) */
typedef struct { uint8_t count, flags; ffr_entry_t e[FFR_MAX]; } ffr_table_t;   /* flags: FFR_FLAG_*, the page's remembered choices */

static const char *const ffr_weapon_names[FFR_WEAPONS] = { "PISTOL", "ASSAULT RIFLE", "PLASMA PISTOL", "PLASMA RIFLE", "SNIPER RIFLE", "SHOTGUN", "ROCKET LAUNCHER", "NEEDLER" };

/* DIFFICULTY of a row: its step (0..6) and the word's level (FF_DIFF_*); a row from before reads step 3, NORMAL. */
static inline unsigned ffr_entry_step(const ffr_entry_t *e) { return e->step1 >= 1u && e->step1 <= FF_STEPS ? e->step1 - 1u : (unsigned)FF_STEP_TODAY; }
static inline unsigned ffr_entry_level(const ffr_entry_t *e) { return e->level1 >= 1u && e->level1 <= FF_DIFFS ? e->level1 - 1u : (unsigned)FF_DIFF_NORMAL; }
/* The hardest DIFFICULTY (FF_DIFF_*) of a won run (wave 10 cleared) in the table, -1: none won. FIREFIGHT's card badge (pass 2, Lead 11-03): the table keeps only
 * the best sixteen runs by score, so a win that falls off it no longer counts (F-FF-BADGE-BEST PARTLY). */
static inline int ffr_best_won_level(const ffr_table_t *t) {
    const unsigned n = t->count > FFR_MAX ? FFR_MAX : t->count;
    int best = -1;
    for (unsigned i = 0; i < n; i++) if (t->e[i].won && (int)ffr_entry_level(&t->e[i]) > best) best = (int)ffr_entry_level(&t->e[i]);
    return best;
}
/* Step 3 at NORMAL is written as 0 / 0, an old row's bytes, so a NORMAL free-play row still reads right in an older build (which reads bytes 6 and 7 whole as won and endless: there any other row reads won / endless). */
static inline void ffr_entry_set_difficulty(ffr_entry_t *e, unsigned step, unsigned level, unsigned contract) {
    if (step >= FF_STEPS) step = FF_STEPS - 1u;
    if (level >= FF_DIFFS) level = FF_DIFFS - 1u;
    const int today = step == FF_STEP_TODAY && level == FF_DIFF_NORMAL;
    e->step1 = (uint8_t)(today ? 0u : step + 1u);
    e->level1 = (uint8_t)(today ? 0u : level + 1u);
    e->contract = (uint8_t)(contract > 127u ? 127u : contract);
}

/* "1H 1B": the match's humans and bots, for the HIGH SCORES list and the CARNAGE REPORT. out needs 8 bytes. */
static inline void ffr_players_text(char *out, unsigned size, unsigned humans, unsigned bots) {
    unsigned n = 0;
    out[0] = 0;
    if (humans > 9) humans = 9;
    if (bots > 9) bots = 9;
    if (size < 8) return;
    out[n++] = (char)('0' + humans); out[n++] = 'H'; out[n++] = ' ';
    out[n++] = (char)('0' + bots); out[n++] = 'B'; out[n] = 0;
}

/* The favourite weapon of a run: the most shots, a tie to the later kind; -1 when nothing was fired. */
static inline int ffr_favourite(const ffr_entry_t *e) {
    int best = -1;
    unsigned most = 0;
    for (int k = 0; k < FFR_WEAPONS; k++) if (e->shots[k] && e->shots[k] >= most) { most = e->shots[k]; best = k; }
    return best;
}

/* Puts a run in the table by score (a tie ranks below the older run). Returns its rank (0 best), or -1 when it does not make the sixteen (the worst run falls off the end). A run of score 0 and wave 0 is never kept. */
static inline int ffr_insert(ffr_table_t *t, const ffr_entry_t *e) {
    if (!e->wave) return -1;
    unsigned at = t->count;
    while (at > 0 && t->e[at - 1].score < e->score) at--;
    if (at >= FFR_MAX) return -1;
    unsigned last = t->count < FFR_MAX ? t->count : FFR_MAX - 1;
    for (unsigned k = last; k > at; k--) t->e[k] = t->e[k - 1];
    t->e[at] = *e;
    if (t->count < FFR_MAX) t->count++;
    return (int)at;
}

static inline uint32_t ffr_crc(const uint8_t *d, unsigned n) {
    uint32_t c = 0xffffffffu;
    for (unsigned i = 0; i < n; i++) { c ^= d[i]; for (int b = 0; b < 8; b++) c = c >> 1 ^ (0xedb88320u & (0u - (c & 1u))); }
    return ~c;
}
static inline void ffr_put16(uint8_t *p, uint16_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static inline void ffr_put32(uint8_t *p, uint32_t v) { ffr_put16(p, (uint16_t)v); ffr_put16(p + 2, (uint16_t)(v >> 16)); }
static inline uint16_t ffr_get16(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }
static inline uint32_t ffr_get32(const uint8_t *p) { return ffr_get16(p) | (uint32_t)ffr_get16(p + 2) << 16; }

/* Writes the table into out (FFR_FILE_MAX bytes); returns the size. */
static inline unsigned ffr_pack(const ffr_table_t *t, uint8_t *out) {
    dce_memset(out, 0, FFR_FILE_MAX);
    dce_memcpy(out, FFR_MAGIC, 4);
    const unsigned n = t->count > FFR_MAX ? FFR_MAX : t->count;
    out[4] = (uint8_t)n;
    out[5] = t->flags;
    uint8_t *p = out + 12;
    for (unsigned i = 0; i < n; i++, p += FFR_ENTRY_BYTES) {
        const ffr_entry_t *e = &t->e[i];
        ffr_put32(p, e->score);
        p[4] = e->wave; p[5] = e->side;
        p[6] = (uint8_t)((e->won ? 1u : 0u) | (unsigned)(e->contract & 127u) << 1);
        p[7] = (uint8_t)((e->endless ? 1u : 0u) | (unsigned)(e->step1 & 7u) << 1 | (unsigned)(e->level1 & 7u) << 4);
        ffr_put16(p + 8, e->seconds); ffr_put16(p + 10, e->kills);
        p[28] = e->humans; p[29] = e->bots;
        for (int k = 0; k < FFR_WEAPONS; k++) ffr_put16(p + 12 + 2 * k, e->shots[k]);
    }
    ffr_put32(out + 8, ffr_crc(out + 12, n * FFR_ENTRY_BYTES));
    return 12 + n * FFR_ENTRY_BYTES;
}

/* Reads a file. 0 ok (the table filled), -1 when the magic, size or checksum is wrong (the table is left empty). Entries are re-sorted by score, so a hand edited file cannot break the order. */
static inline int ffr_unpack(ffr_table_t *t, const uint8_t *d, unsigned size) {
    dce_memset(t, 0, sizeof(*t));
    if (size < 12 || memcmp(d, FFR_MAGIC, 4) || d[4] > FFR_MAX || size != 12 + (unsigned)d[4] * FFR_ENTRY_BYTES) return -1;
    if (ffr_get32(d + 8) != ffr_crc(d + 12, d[4] * FFR_ENTRY_BYTES)) return -1;
    for (unsigned i = 0; i < d[4]; i++) {
        const uint8_t *p = d + 12 + i * FFR_ENTRY_BYTES;
        ffr_entry_t e;
        dce_memset(&e, 0, sizeof(e));
        e.score = ffr_get32(p); e.wave = p[4]; e.side = p[5];
        e.won = p[6] & 1u; e.contract = (uint8_t)(p[6] >> 1);
        e.endless = p[7] & 1u; e.step1 = (uint8_t)(p[7] >> 1 & 7u); e.level1 = (uint8_t)(p[7] >> 4 & 7u);   /* masks: an old row (0 / 1) reads as before */
        e.seconds = ffr_get16(p + 8); e.kills = ffr_get16(p + 10);
        e.humans = p[28]; e.bots = p[29];
        for (int k = 0; k < FFR_WEAPONS; k++) e.shots[k] = ffr_get16(p + 12 + 2 * k);
        ffr_insert(t, &e);
    }
    t->flags = d[5];
    return 0;
}

#endif
