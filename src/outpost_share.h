/* OUTPOST Friend ID codec. Halo: DCE DEPARTURE, NOT OpenCE: sharing is a port-only feature.
 * Wire specification: docs/archive/outpost/OUTPOST_SHARE_CODE.md. Host tests: tests/outpost_share_test.c.
 * Portable integer code; no KOS, allocation, shared state or SH4ZAM math needed.
 *
 * Eight case-sensitive base64 symbols (A-Z a-z 0-9 + /), no padding or grouping.
 * 48 bits, MSB first: 36-bit mixed-radix profile followed by CRC-12.
 * P = ((((tag_index * 2 + gender) * 8 + swatch) * 3 + tier) * 697 + interests_rank).
 * Existing sparse TAG indices stay unchanged; interests rank the 697 masks with 0..3 bits.
 * No version or reserved field: this unreleased format replaces the old prototype entirely.
 * Derive codes from the profile when displayed; identity includes the whole payload.
 * Refused callsigns return OPSH_E_BANNED, displayed as OPSH_E_BAD to avoid revealing list membership.
 * Zero to three interests are valid. opsh_import delegates roster storage to ops_import_add. */
#ifndef DCE_OUTPOST_SHARE_H
#define DCE_OUTPOST_SHARE_H

#include <stdint.h>
#include <string.h>

#include "outpost_save.h"
#include "outpost_profile.h"      /* opp_colour_argb, oc_allowed */
#include "outpost_armour.h"       /* oa_tier_for */
#include "outpost_bodies.h"       /* ob_player_swatch_nearest */
#include "outpost_persona.h"      /* OPX_A_*, opx_interest_name */
#include "outpost_roster_data.h"  /* OPR_SKILL_*, opr_skill_names */
#include "dce_mem.h"

#define OPSH_SYMBOLS 8             /* eight 6-bit symbols */
#define OPSH_BITS 48
#define OPSH_PAYLOAD_BITS 36
#define OPSH_TEXT_LEN 9            /* eight symbols + NUL */
#define OPSH_INTEREST_SETS 697u    /* C(16,0) + C(16,1) + C(16,2) + C(16,3) */
#define OPSH_CRC_POLY 0x080Fu      /* x^12 + x^11 + x^3 + x^2 + x + 1; MSB first */
#define OPSH_CRC_INIT 0x0B67u      /* fixed 12-bit initial register; freeze with this format */
#define OPSH_TAG_VALUES 1923408u   /* 36 * 38 * 38 * 37 */
#define OPSH_PROFILE_VALUES UINT64_C(64349538048) /* TAG_VALUES * 2 * 8 * 3 * 697 */
static const char opsh_alphabet[65] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

/* Identity includes every field. tag is NUL terminated; save slots use four cells. */
typedef struct {
    char tag[OPS_TAG_LEN + 1];
    uint8_t gender, swatch, tier;
    uint16_t interests;
} ops_share_t;

/* Decoder checks syntax, completeness, checksum, payload, then callsign rules. */
enum { OPSH_OK = 0,
       OPSH_E_INCOMPLETE,
       OPSH_E_CHECK,
       OPSH_E_BAD,
       OPSH_E_BANNED,       /* displayed as OPSH_E_BAD: no word-list oracle */
       OPSH_E_DUPLICATE };  /* import layer only */

/* ---- symbols ---- */
/* Base64 is case sensitive. Spaces/hyphens are optional separators, never symbols.
 * In particular, O/0 and I/l/1 are different; no Crockford aliases apply. */
static inline int opsh_symbol(char c) {
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return 26 + c - 'a';
    if (c >= '0' && c <= '9') return 52 + c - '0';
    if (c == '+') return 62;
    if (c == '/') return 63;
    if (c == ' ' || c == '-') return -2;
    return -1;
}

/* count is zero on invalid input, otherwise 0..8. */
static inline int opsh_normalise(const char *typed, uint8_t sym[OPSH_SYMBOLS], unsigned *count) {
    unsigned n = 0;
    *count = 0;
    for (; typed && *typed; typed++) {
        const int value = opsh_symbol(*typed);
        if (value == -2) continue;
        if (value < 0 || n >= OPSH_SYMBOLS) return OPSH_E_BAD;
        sym[n++] = (uint8_t)value;
    }
    *count = n;
    return OPSH_OK;
}

/* CRC over exactly 36 profile bits. Every <=12-bit burst is detected, including
 * any one symbol edit or adjacent unequal-symbol swap (at most 12 changed bits). */
static inline uint16_t opsh_crc12(uint64_t payload) {
    unsigned reg = OPSH_CRC_INIT;
    for (unsigned i = 0; i < OPSH_PAYLOAD_BITS; i++) {
        const unsigned bit = (unsigned)((payload >> (OPSH_PAYLOAD_BITS - 1u - i)) & 1u);
        const unsigned top = (reg >> 11) ^ bit;
        reg = (reg << 1) & 0xFFFu;
        if (top) reg ^= OPSH_CRC_POLY;
    }
    return (uint16_t)reg;
}

/* Low 48 bits to eight base64 symbols; also used by malformed-payload tests. */
static inline void opsh_text_from_word(uint64_t word, char out[OPSH_TEXT_LEN]) {
    for (unsigned i = 0; i < OPSH_SYMBOLS; i++)
        out[i] = opsh_alphabet[(word >> (6u * (OPSH_SYMBOLS - 1u - i))) & 63u];
    out[OPSH_SYMBOLS] = 0;
}

/* ---- TAG ---- */
static inline int opsh_tag_index(char c) {
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= '0' && c <= '9') return 26 + (c - '0');
    return -1;
}
/* the profile prefix string -> 0..1,923,407. 0 ok, -1 not packable (first char A-Z 0-9, cells 1 and 2 add the hyphen, a 0 ends it; characters after the 0 are ignored, more than 4 characters is not packable). */
static inline int opsh_tag_pack(const char *tag, uint32_t *value) {
    unsigned idx[OPS_TAG_LEN];
    unsigned i = 0;
    for (; tag[i]; i++) {
        if (i == OPS_TAG_LEN) return -1;   /* more than 4 characters */
        int v = opsh_tag_index(tag[i]);
        if (v < 0 && tag[i] == '-' && (i == 1 || i == 2)) v = 37;
        if (v < 0) return -1;
        idx[i] = (unsigned)v;
    }
    if (i == 0) return -1;
    for (unsigned k = i; k < OPS_TAG_LEN; k++) idx[k] = 36;   /* blank */
    *value = ((idx[0] * 38u + idx[1]) * 38u + idx[2]) * 37u + idx[3];
    return 0;
}
/* 0 ok, -1 value >= OPSH_TAG_VALUES or a letter after a blank */
static inline int opsh_tag_unpack(uint32_t value, char tag[OPS_TAG_LEN + 1]) {
    if (value >= OPSH_TAG_VALUES) return -1;
    unsigned idx[OPS_TAG_LEN];
    idx[3] = value % 37u;
    value /= 37u;
    idx[2] = value % 38u;
    value /= 38u;
    idx[1] = value % 38u;
    value /= 38u;
    idx[0] = value;
    unsigned n = 0;
    int blank = 0;
    for (unsigned i = 0; i < OPS_TAG_LEN; i++) {
        if (idx[i] == 36) { blank = 1; continue; }
        if (blank) return -1;
        tag[n++] = idx[i] < 26 ? (char)('A' + idx[i]) : idx[i] < 36 ? (char)('0' + (idx[i] - 26)) : '-';
    }
    tag[n] = 0;
    return 0;
}

/* ---- role (plan 3.2) ---- */
enum {
    OPSH_ROLE_RIFLEMAN = OPX_A_RIFLEMAN,
    OPSH_ROLE_GUNNER = OPX_A_GUNNER,
    OPSH_ROLE_SNIPER = OPX_A_SNIPER,
    OPSH_ROLE_MEDIC = OPX_A_MEDIC,
    OPSH_ROLE_DRIVER = OPX_A_DRIVER,
    OPSH_ROLE_RUNNER = OPX_A_RUNNER,
    OPSH_ROLES = OPX_ARCHETYPES
};
static const uint8_t opsh_interest_role[OPX_INTERESTS] = {   /* by interest bit 0..15: every interest votes for exactly one role */
    OPSH_ROLE_DRIVER,   /* 0 VEHICLES */  OPSH_ROLE_SNIPER,   /* 1 SNIPING */   OPSH_ROLE_GUNNER,   /* 2 SHOTGUNS */  OPSH_ROLE_GUNNER,   /* 3 ROCKETS */
    OPSH_ROLE_RUNNER,   /* 4 RUNNING */   OPSH_ROLE_GUNNER,   /* 5 TURRETS */   OPSH_ROLE_RUNNER,   /* 6 MUSIC */     OPSH_ROLE_MEDIC,    /* 7 COOKING */
    OPSH_ROLE_DRIVER,   /* 8 MECHANICS */ OPSH_ROLE_RIFLEMAN, /* 9 SEA */      OPSH_ROLE_SNIPER,   /* 10 STARS */   OPSH_ROLE_MEDIC,    /* 11 BOOKS */
    OPSH_ROLE_RIFLEMAN, /* 12 BOARD GAMES */ OPSH_ROLE_MEDIC, /* 13 DOGS */  OPSH_ROLE_RIFLEMAN, /* 14 OLD WAR STORIES */ OPSH_ROLE_SNIPER, /* 15 QUIET */
};
/* the role with the most votes among the picked interests; a tie goes to the role of the lowest picked bit; no pick -> RIFLEMAN */
static inline unsigned opsh_role(uint16_t interests) {
    unsigned votes[OPSH_ROLES] = { 0 };
    for (unsigned b = 0; b < OPX_INTERESTS; b++) {
        if ((interests >> b) & 1u) votes[opsh_interest_role[b]]++;
    }
    unsigned best = 0;
    for (unsigned r = 0; r < OPSH_ROLES; r++) if (votes[r] > best) best = votes[r];
    if (!best) return OPSH_ROLE_RIFLEMAN;
    for (unsigned b = 0; b < OPX_INTERESTS; b++) {
        if (!((interests >> b) & 1u)) continue;
        const unsigned role = opsh_interest_role[b];
        if (votes[role] == best) return role;
    }
    return OPSH_ROLE_RIFLEMAN;
}
static inline unsigned opsh_role_skill(unsigned role) {   /* the OPR_SKILL_* the role flies as */
    switch (role) {
        case OPSH_ROLE_GUNNER: return OPR_SKILL_GUNNER;
        case OPSH_ROLE_SNIPER: return OPR_SKILL_SNIPER;
        case OPSH_ROLE_MEDIC: return OPR_SKILL_MEDIC;
        case OPSH_ROLE_DRIVER: return OPR_SKILL_DRIVER;
        case OPSH_ROLE_RUNNER: return OPR_SKILL_RUNNER;
        default: return OPR_SKILL_RIFLEMAN;
    }
}
static inline const char *opsh_role_name(unsigned role) { return opr_skill_names[opsh_role_skill(role)]; }   /* RIFLEMAN GUNNER SNIPER MEDIC DRIVER RUNNER */

/* ---- code <-> payload ---- */
static inline void opsh_from_ops(const ops_t *o, ops_share_t *out) {
    dce_memset(out, 0, sizeof(*out));
    for (unsigned i = 0; i < OPS_TAG_LEN && o->tag[i]; i++) out->tag[i] = o->tag[i];
    out->gender = o->gender ? 1 : 0;
    out->swatch = (uint8_t)ob_player_swatch_nearest(opp_colour_argb(o->colour));
    out->tier = (uint8_t)oa_tier_for(o->chain, o->tier);
    out->interests = o->interests;
}
/* Clear one set bit per iteration; interest masks contain at most sixteen bits. */
static inline unsigned opsh_popcount(uint32_t v) {
    unsigned n = 0;
    for (; v; v &= v - 1u) n++;
    return n;
}
/* Integer combinations for k <= 3. This is serialization, not vector math. */
static inline unsigned opsh_choose(unsigned n, unsigned k) {
    if (n < k) return 0;
    if (k == 0) return 1;
    if (k == 1) return n;
    if (k == 2) return n * (n - 1u) / 2u;
    return n * (n - 1u) * (n - 2u) / 6u;
}

/* Cardinality first, then colex order: empty=0, singles=1..16, pairs=17..136,
 * triples=137..696. Freeze this order: changing it changes every shared code. */
static inline unsigned opsh_interest_rank(uint16_t mask) {
    static const unsigned offset[4] = { 0, 1, 17, 137 };
    const unsigned count = opsh_popcount(mask);
    if (count > OPS_INTEREST_PICKS) return OPSH_INTEREST_SETS;
    unsigned rank = offset[count], selected = 0;
    for (unsigned bit = 0; bit < OPX_INTERESTS; bit++)
        if ((mask >> bit) & 1u) rank += opsh_choose(bit, ++selected);
    return rank;
}

static inline uint16_t opsh_interest_unrank(unsigned rank) {   /* rank < 697 */
    unsigned count;
    if (rank >= 137u) { count = 3; rank -= 137u; }
    else if (rank >= 17u) { count = 2; rank -= 17u; }
    else if (rank) { count = 1; rank--; }
    else return 0;
    uint16_t mask = 0;
    unsigned bit = OPX_INTERESTS - 1u;
    while (count) {
        while (opsh_choose(bit, count) > rank) bit--;
        mask |= (uint16_t)(1u << bit);
        rank -= opsh_choose(bit, count);
        if (--count) bit--;
    }
    return mask;
}

/* Encode only legal profile choices; caller output is untouched on failure. */
static inline int opsh_encode(const ops_share_t *s, char out[OPSH_TEXT_LEN]) {
    uint32_t tag;
    const unsigned rank = opsh_interest_rank(s->interests);
    if (opsh_tag_pack(s->tag, &tag) || s->gender > 1 || s->swatch > 7 || s->tier > 2 ||
        rank >= OPSH_INTEREST_SETS) return OPSH_E_BAD;
    if (!oc_allowed(s->tag)) return OPSH_E_BANNED;
    const uint32_t appearance = ((tag * 2u + s->gender) * 8u + s->swatch) * 3u + s->tier;
    const uint64_t payload = (uint64_t)appearance * OPSH_INTEREST_SETS + rank;
    opsh_text_from_word((payload << 12) | opsh_crc12(payload), out);
    return OPSH_OK;
}

static inline int opsh_encode_ops(const ops_t *o, char out[OPSH_TEXT_LEN]) {
    ops_share_t s;
    opsh_from_ops(o, &s);
    return opsh_encode(&s, out);
}

/* Caller output changes only after all checks pass. No legacy decoder: the
 * 13-symbol prototype was never used. A wrong length cannot import a prefix. */
static inline int opsh_decode(const char *typed, ops_share_t *out) {
    uint8_t sym[OPSH_SYMBOLS];
    unsigned count;
    if (opsh_normalise(typed, sym, &count)) return OPSH_E_BAD;
    if (count < OPSH_SYMBOLS) return OPSH_E_INCOMPLETE;
    uint64_t word = 0;
    for (unsigned i = 0; i < OPSH_SYMBOLS; i++) word = (word << 6) | sym[i];
    const uint64_t payload = word >> 12;
    if ((word & 0xFFFu) != opsh_crc12(payload)) return OPSH_E_CHECK;
    if (payload >= OPSH_PROFILE_VALUES) return OPSH_E_BAD;
    ops_share_t s;
    dce_memset(&s, 0, sizeof(s));
    const unsigned rank = (unsigned)(payload % OPSH_INTEREST_SETS);
    /* After removing interests, the value is below TAG_VALUES * 48 (<2^27).
     * Keep the remaining divisions 32-bit on SH4. */
    uint32_t appearance = (uint32_t)(payload / OPSH_INTEREST_SETS);
    s.interests = opsh_interest_unrank(rank);
    s.tier = (uint8_t)(appearance % 3u);
    appearance /= 3u;
    s.swatch = (uint8_t)(appearance % 8u);
    appearance /= 8u;
    s.gender = (uint8_t)(appearance % 2u);
    appearance /= 2u;
    if (opsh_tag_unpack(appearance, s.tag)) return OPSH_E_BAD;
    if (!oc_allowed(s.tag)) return OPSH_E_BANNED;
    *out = s;
    return OPSH_OK;
}

/* ---- names and BIO (plan 3.3, 3.5) ---- */
/* TAG + "-B" + the counter character (1..36 = '0'..'9','A'..'Z'; 0 none): "XK7Q-B", "XK7Q-B0" .. "XK7Q-BZ". tag is the 4 character slot field (a 0 ends it, no terminator needed). */
static inline void opsh_name(const char tag[OPS_TAG_LEN], unsigned counter, char out[8]) {
    ops_import_name_from(tag, counter, out);
}

#define OPSH_BIO_LINES 6
#define OPSH_LINE_MAX 38
/* Append within cap, including the terminator. n is the current length (< cap).
 * Return bytes actually stored, so callers can safely continue after truncation. */
static inline unsigned opsh_append(char *dst, unsigned n, unsigned cap, const char *src) {
    for (; *src && n + 1u < cap; src++) dst[n++] = *src;
    dst[n] = 0;
    return n;
}
static inline unsigned opsh_cat(char *dst, unsigned n, const char *src) {
    return opsh_append(dst, n, OPSH_LINE_MAX + 1u, src);
}
/* Lines of at most 38 characters: the name; "A SPARTAN SHARED BY A PLAYER."; the armour; "LIKES ..." (1 or 2 lines, wrapped only at a join: after ", " or before " AND ", the space dropped);
 * "ROLE: X.". Interests are listed by ascending bit (at most 3). Returns the line count (4 to 6 on a full set of lines). */
static inline unsigned opsh_bio(const char *name, unsigned tier, uint16_t interests, char lines[OPSH_BIO_LINES][OPSH_LINE_MAX + 1]) {
    unsigned n = 0;
    opsh_cat(lines[n++], 0, name);
    opsh_cat(lines[n++], 0, "A SPARTAN SHARED BY A PLAYER.");
    opsh_cat(lines[n++], 0, tier == 0 ? "WEARS VOLUNTEER GEAR."
        : tier == 1 ? "WEARS MARK V ARMOUR." : "WEARS MARK VI ARMOUR.");
    const char *pick[OPS_INTEREST_PICKS];
    unsigned np = 0;
    for (unsigned b = 0; b < OPX_INTERESTS && np < OPS_INTEREST_PICKS; b++) if (interests >> b & 1u) pick[np++] = opx_interest_name[b];
    /* the whole text, then its joins: a join is a break position (the line before it ends at brk[k], the next begins at nxt[k]) */
    char full[160];
    unsigned len = 0, brk[OPS_INTEREST_PICKS], nxt[OPS_INTEREST_PICKS], nj = 0;
    full[0] = 0;
    len = opsh_append(full, len, sizeof(full), "LIKES ");
    if (!np) len = opsh_append(full, len, sizeof(full), "NOTHING IN PARTICULAR");
    for (unsigned k = 0; k < np; k++) {
        if (k) {
            if (k + 1 == np) {
                brk[nj] = len;
                nxt[nj++] = len + 1;
                len = opsh_append(full, len, sizeof(full), " AND ");
            } else {
                len = opsh_append(full, len, sizeof(full), ",");
                brk[nj] = len;
                nxt[nj++] = len + 1;
                len = opsh_append(full, len, sizeof(full), " ");
            }
        }
        len = opsh_append(full, len, sizeof(full), pick[k]);
    }
    len = opsh_append(full, len, sizeof(full), ".");
    if (len <= OPSH_LINE_MAX) {
        opsh_cat(lines[n++], 0, full);
    } else {   /* Break at the latest join that fits. Three picks need at most two lines. */
        unsigned use = 0;
        for (unsigned k = 0; k < nj; k++) if (brk[k] <= OPSH_LINE_MAX) use = k;
        char a[OPSH_LINE_MAX + 1];
        dce_memcpy(a, full, brk[use]);
        a[brk[use]] = 0;
        opsh_cat(lines[n++], 0, a);
        opsh_cat(lines[n++], 0, full + nxt[use]);
    }
    unsigned used = opsh_cat(lines[n], 0, "ROLE: ");
    used = opsh_cat(lines[n], used, opsh_role_name(opsh_role(interests)));
    opsh_cat(lines[n++], used, ".");
    return n;
}

/* ---- the importer (keeps a decoded code as a recruit; ops_import_add does the work, this keeps outpost_save.h free of the codec) ---- */
#define OPSH_E_FULL (-1)   /* opsh_import: all 8 import slots are in use, nothing changed */
/* OPSH_OK (slot = the new one), OPSH_E_DUPLICATE (slot = the same payload already held), OPSH_E_FULL, OPSH_E_BAD (a value out of range, or a TAG the callsign rules refuse) */
static inline int opsh_import(ops_t *o, const ops_share_t *s, unsigned *slot) {
    switch (ops_import_add(o, s->tag, s->gender, s->swatch, s->tier, s->interests, slot)) {
        case OPS_IMPORT_OK: return OPSH_OK;
        case OPS_IMPORT_DUPLICATE: return OPSH_E_DUPLICATE;
        case OPS_IMPORT_FULL: return OPSH_E_FULL;
        default: return OPSH_E_BAD;
    }
}

#endif
