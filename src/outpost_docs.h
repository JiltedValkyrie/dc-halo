/* OUTPOST's documents as the menu sees them (docs/archive/outpost/OUTPOST_STORY_M4.md; Halo: DCE DEPARTURE, not OpenCE): which of the 31 story documents are open, which the player has read, and their titles for the STORY list.
 * The documents themselves are outpost_story.bin (outpost_story.h): id 0 the OPENING, 1 to 27 the report of contract n (open once the chain's bit n - 1 is cleared, outpost_chain.h), 28 THE CONTRACTS (the tie-in, open
 * with the opening), 29 THE LONG WATCH (the ending, open once contract 27 is cleared), 30 THE DEEPER DEBRIS (the disc 2 bridge, open once contract 14 is cleared). The reader is outpost_reader.h (level_outpost_reader_doc).
 * Read = one bit of HALOPOST global_hi (0..31, outpost_reader.h's read mask); the low 16 bits of the global word are the chat's facts. Pure C, no SH4ZAM; host tested by tests/outpost_run_test.c. */
#ifndef DCE_OUTPOST_DOCS_H
#define DCE_OUTPOST_DOCS_H

#include <stdint.h>
#include <stdio.h>
#include "outpost_save.h"
#include "outpost_chain.h"
#include "outpost_story.h"   /* OST_DOC_* */

#define OD_DOCS 31
#define OD_ENDING OST_DOC_ENDING
#define OD_TIE_IN OST_DOC_TIE_IN
#define OD_BRIDGE OST_DOC_BRIDGE
#define OD_READ_POINTS 25u   /* EARNED for reading a document to the end the first time (outpost_reader.h OI_READ_POINTS) */

static inline int od_open(const ops_t *o, unsigned id) {
    if (id == 0 || id == OD_TIE_IN) return (o->flags & OPS_F_INTRO_SEEN) != 0;   /* the opening is listed once it has played (PROFILE, then main.c); the tie-in follows it */
    if (id <= OPC_CONTRACTS) return ops_chain_done(o, id);
    if (id == OD_ENDING) return ops_chain_done(o, OPC_CONTRACTS);
    if (id == OD_BRIDGE) return ops_chain_done(o, OST_BRIDGE_BIT + 1u);
    return 0;
}
static inline int od_read(const ops_t *o, unsigned id) { return id < 32 && (o->global_hi >> id & 1u); }
static inline void od_mark_read(ops_t *o, unsigned id) { if (id < 32) o->global_hi |= 1u << id; }
/* the open documents in order -> how many (out holds OD_DOCS) */
static inline unsigned od_list(const ops_t *o, uint8_t out[OD_DOCS]) {
    unsigned n = 0;
    for (unsigned id = 0; id < OD_DOCS; id++) if (od_open(o, id)) out[n++] = (uint8_t)id;
    return n;
}
/* open and not read yet */
static inline unsigned od_new(const ops_t *o) {
    unsigned n = 0;
    for (unsigned id = 0; id < OD_DOCS; id++) n += od_open(o, id) && !od_read(o, id);
    return n;
}
/* "OPENING", "MESS HALL / COVENANT", "THE LONG WATCH" */
static inline void od_title(unsigned id, char *out, size_t cap) {
    if (id == 0) snprintf(out, cap, "OPENING");
    else if (id <= OPC_CONTRACTS) snprintf(out, cap, "%u %s", id, opc_contracts[id - 1u].place);
    else if (id == OD_TIE_IN) snprintf(out, cap, "THE CONTRACTS");
    else if (id == OD_ENDING) snprintf(out, cap, "THE LONG WATCH");
    else if (id == OD_BRIDGE) snprintf(out, cap, "THE DEEPER DEBRIS");
    else snprintf(out, cap, "?");
}

/* what a locked entry says it needs (the card): "Clear contract 7, GRAV LIFT FIELD." */
static inline void od_locked_hint(unsigned id, char *out, size_t cap) {
    if (id == 0 || id == OD_TIE_IN) snprintf(out, cap, "The opening plays after you finish PROFILE.");
    else if (id <= OPC_CONTRACTS) snprintf(out, cap, "Clear contract %u, %s, to open this report.", id, opc_contracts[id - 1u].place);
    else if (id == OD_ENDING) snprintf(out, cap, "Clear THE LAST RUN to read the ending.");
    else if (id == OD_BRIDGE) snprintf(out, cap, "Clear contract %u, %s, to open this page.", OST_BRIDGE_BIT + 1u, opc_contracts[OST_BRIDGE_BIT].place);
    else snprintf(out, cap, "?");
}

#endif
