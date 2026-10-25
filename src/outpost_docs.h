/* OUTPOST's documents as the menu sees them (docs/plans/OUTPOST.md 3.4; Halo: DCE DEPARTURE, not OpenCE): which of the 26 story documents are open, which the player has read, and their titles for the CODEX's STORY section.
 * The documents themselves are 83's outpost_story.bin (outpost_story.h: id 0 the OPENING, 1 + arena * 3 + side the report of a cleared contract, 25 the ENDING after the first TERMINUS clear); the reader is
 * outpost_reader.h (level_outpost_reader_doc). Open = the opening once it has played (OPS_F_INTRO_SEEN), a report once its contract is cleared, the ending once TERMINUS is cleared on any side. Read = one bit of HALOPOST's global_hi (document ids
 * 0..31, outpost_reader.h's read mask); the low 16 bits of the global word are the chat's facts. Pure C, no SH4ZAM; host tested by tests/outpost_run_test.c. */
#ifndef DCE_OUTPOST_DOCS_H
#define DCE_OUTPOST_DOCS_H

#include <stdint.h>
#include <stdio.h>
#include "outpost_save.h"
#include "outpost_roster_data.h"

#define OD_DOCS 26
#define OD_ENDING 25
#define OD_READ_POINTS 25u   /* EARNED for reading a document to the end the first time (outpost_reader.h OI_READ_POINTS) */

static inline int od_open(const ops_t *o, unsigned id) {
    if (id == 0) return (o->flags & OPS_F_INTRO_SEEN) != 0;   /* the opening is listed once it has played (YOUR SPARTAN, then main.c) */
    if (id < OD_ENDING) return (o->contracts >> (id - 1u) & 1u) != 0;
    if (id == OD_ENDING) return (o->contracts & (0x7u << 21)) != 0;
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
/* "OPENING", "SALT PAN / FORERUNNER", "THE ENDING" */
static inline void od_title(unsigned id, char *out, size_t cap) {
    if (id == 0) snprintf(out, cap, "OPENING");
    else if (id < OD_ENDING) snprintf(out, cap, "%s / %s", opr_arena_names[(id - 1u) / 3u], opr_side_names[(id - 1u) % 3u]);
    else if (id == OD_ENDING) snprintf(out, cap, "THE ENDING");
    else snprintf(out, cap, "?");
}

/* what a locked entry says it needs (the CODEX card): "Clear SALT PAN against FORERUNNER." */
static inline void od_locked_hint(unsigned id, char *out, size_t cap) {
    if (id == 0) snprintf(out, cap, "The opening plays after you finish YOUR SPARTAN.");
    else if (id < OD_ENDING) snprintf(out, cap, "Clear %s against %s to open this report.", opr_arena_names[(id - 1u) / 3u], opr_side_names[(id - 1u) % 3u]);
    else snprintf(out, cap, "Hold TERMINUS to read the ending.");
}

#endif
