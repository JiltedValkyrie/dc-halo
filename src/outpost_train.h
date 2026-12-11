/* FIELD OPS (VMU): the auto-check of OUTPOST's character against the VMU cards, and the SUPPLY it earns (docs/archive/feature/VMU_MINIGAME.md section 5). Portable, host tested by tests/outpost_train_test.c.
 * outpost_vmu.c reads the cards; this file decides what they are worth. Halo: DCE DEPARTURE, port-only extra, not OpenCE (OpenCE has no VMU training).
 * The numbers are conservative defaults, not tuned: change them here and in the tracker row (F57) together. */
#ifndef DCE_OUTPOST_TRAIN_H
#define DCE_OUTPOST_TRAIN_H

#include <stdint.h>
#include <string.h>

#include "outpost_save.h"
#include "outpost_share.h"
#include "vmu_char.h"
#include "dce_mem.h"

#define OT_SUPPLY_PER_DAY 10u     /* SUPPLY and EARNED for a merge that brings a VMU day stamp not seen before (the first merge ever counts) */
#define OT_SUPPLY_PER_LEVEL 1u    /* more SUPPLY per skill level that merge raised */
#define OT_SUPPLY_PER_CHECK 30u   /* the most one auto-check pays, whatever the number of cards */

enum { OT_NO_CARD, OT_NOTHING_NEW, OT_MERGED, OT_OTHERS_ONLY };   /* what the check found: no FIELD OPS card at all, cards but nothing newer, a merge, cards of other characters only */

/* The check's report, shown on the FIELD OPS page (menu_draw.c page_op_fieldops). */
typedef struct {
    uint8_t kind;        /* OT_* */
    unsigned cards;      /* FIELDCHR cards read as records */
    unsigned merged;     /* records merged */
    unsigned levels;     /* skill levels gained */
    unsigned xp;         /* training XP gained */
    unsigned supply;     /* SUPPLY (and EARNED) paid */
} ot_report_t;

/* This character's identity: the 36-bit share payload (outpost_share.h opsh_encode_ops, without the CRC-12). UINT64_MAX when the profile cannot be encoded: then no card matches. */
static inline uint64_t ot_ident(const ops_t *o) {
    char text[OPSH_TEXT_LEN];
    uint64_t word = 0;
    if (opsh_encode_ops(o, text)) return UINT64_MAX;
    for (int i = 0; i < OPSH_SYMBOLS; i++) word = word << 6 | (uint64_t)(unsigned)opsh_symbol(text[i]);
    return word >> 12;
}

/* Merges every readable card of a scan into the character (slot order), pays SUPPLY and EARNED, and fills r.
 * Pay: a merge whose record has a day stamp other than the last merged one (or is the first merge) pays OT_SUPPLY_PER_DAY plus OT_SUPPLY_PER_LEVEL per level gained, at most OT_SUPPLY_PER_CHECK per check.
 * A VMU pays once per day stamp however often it is checked. A refused card changes nothing and pays nothing. A hand-edited day can pay once more: capped per check, and the record is still only as trusted as the FRIEND ID (docs/archive/feature/VMU_MINIGAME.md section 5). */
static inline void ot_check(ops_t *o, const vchr_card_t *cards, unsigned n, ot_report_t *r) {
    const uint64_t ident = ot_ident(o);
    unsigned foreign = 0;
    dce_memset(r, 0, sizeof(*r));
    for (unsigned i = 0; i < n; i++) {
        if (!cards[i].ok) continue;
        r->cards++;
        const vchr_store_t before = o->train;
        const int res = vchr_merge(&o->train, ident, &cards[i].rec, 0xFFFFu);   /* the console has no VMU clock yet: no future-day check (docs/archive/feature/VMU_MINIGAME.md section 5, a gap) */
        if (res == VCHR_M_IDENT) { foreign++; continue; }
        if (res != VCHR_M_MERGED) continue;
        unsigned gained = 0;
        for (unsigned k = 0; k < VCHR_SKILLS; k++) gained += o->train.level[k] - before.level[k];
        r->merged++;
        r->levels += gained;
        r->xp += o->train.xp - before.xp;
        if (!before.merged || cards[i].rec.day != before.day) {
            unsigned award = OT_SUPPLY_PER_DAY + OT_SUPPLY_PER_LEVEL * gained;
            if (r->supply + award > OT_SUPPLY_PER_CHECK) award = OT_SUPPLY_PER_CHECK - r->supply;
            ops_add_supply(o, award);
            ops_add_earned(o, award);
            r->supply += award;
        }
    }
    if (!r->cards) r->kind = OT_NO_CARD;
    else if (r->merged) r->kind = OT_MERGED;
    else if (foreign == r->cards) r->kind = OT_OTHERS_ONLY;
    else r->kind = OT_NOTHING_NEW;
}

/* outpost_vmu.c: reads FIELDCHR from every memory card and runs ot_check on the global `outpost`; no VMU or no file = OT_NO_CARD. Returns the number of cards looked at. */
unsigned outpost_train_scan(ot_report_t *r);

#endif
