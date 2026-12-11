/* OUTPOST, the team (docs/archive/outpost/OUTPOST.md 3.1): the ROSTER page's seats become the match's bots. Halo: DCE DEPARTURE, not OpenCE. Pure C, host tested by tests/outpost_team_test.c.
 * ot_apply fills firefight_allies.h's slot tables (ffa_name, ffa_argb and everything keyed by the callsign: the skills, the bodies, the tags) from HALOPOST's seats: the recruited bots in seats 1 to 3, in order,
 * packed to the front (no gaps: a bot needs the slot before it), and caps the match's bots at that count. ot_clear puts today's three companions back (campaign-style FIREFIGHT, the codex). */
#ifndef DCE_OUTPOST_TEAM_H
#define DCE_OUTPOST_TEAM_H

#include <stdint.h>
#include <stdio.h>
#include "firefight_allies.h"
#include "outpost_save.h"
#include "outpost_callsigns.h"   /* oc_label: LOSR for a callsign that is not allowed */
#include "outpost_roster_data.h"
#include "outpost_codex.h"   /* the cards: a bot's full name */
#include "outpost_chat.h"    /* oct_mem_t: what a bot knows */
#include "outpost_import_bot.h"   /* a friend's imported bot (the Friend ID, Halo: DCE DEPARTURE): its role, voice, body and trust */
#include "dce_mem.h"

_Static_assert(FFA_ID_IMPORT0 == OPS_ID_IMPORT0 && FFA_IMPORTS == OPS_IMPORTS, "firefight_slots.h names the import ids of the save");

/* The voice (53's outpost_voice.h numbering: male 0 perez, 1 aussie, 2 timid, 3 cross, 4 sgt_gruff, 5 sgt_cautious; female 6 tough, 7 sassy) of a roster row: its voice_bank field (9d's OPR_VOICE_*), or -1 when the row has
 * none a bank maps to (the caller picks one by gender and the callsign's checksum, ov_pick). */
static inline int ot_voice_of(const opr_row_t *r) {
    static const int8_t map[OPR_VOICE_CE_CHIEF_HURT] = { 6, 7, 0, 1, 2, 3, 4, 5 };   /* tough, sassy, perez, aussie, timid, cross, gruff, cautious */
    return r->voice_bank < OPR_VOICE_CE_CHIEF_HURT ? map[r->voice_bank] : -1;
}

_Static_assert((int)OPR_DRIVE_LOVES == (int)FFB_PREF_LOVES && (int)OPR_DRIVE_IF_NOBODY == (int)FFB_PREF_IF_NOBODY && (int)OPR_DRIVE_REFUSES == (int)FFB_PREF_REFUSES, "level.c reads a seated bot's driving trait from the roster row");

static inline void ot_clear(void) {
    for (int k = 0; k < 3; k++) { ffa_slot_callsign[k] = NULL; ffa_slot_full[k] = NULL; ffa_slot_argb[k] = 0; ffa_slot_talk[k] = 0; ffa_slot_id[k] = -1; }
    ffa_team_cap_set(-1);
}
/* Which kind of bot a match slot (0..2) holds, from ffa_slot_id alone: the roster row (0..OPR_COUNT-1) or -1; the import slot (0..OPS_IMPORTS-1) or -1. A slot with no callsign is today's companion: both -1.
 * Every reader of ffa_slot_id that indexes opr_rows[] or a roster sized array uses ot_slot_roster, so an import id (21..28) never reaches them (tests/test_outpost_share.py pins level.c and main.c). */
static inline int ot_slot_roster(int slot) {
    return slot >= 0 && slot < 3 && ffa_slot_callsign[slot] && ffa_slot_id[slot] >= 0 && ffa_slot_id[slot] < OPR_COUNT ? (int)ffa_slot_id[slot] : -1;
}
static inline int ot_slot_import(int slot) {
    return slot >= 0 && slot < 3 && ffa_slot_callsign[slot] && ffa_id_is_import(ffa_slot_id[slot]) ? (int)ffa_slot_id[slot] - FFA_ID_IMPORT0 : -1;
}
/* The built names of the seated imports (TAG-B, TAG-B0, ...): eight buffers, one per import slot, so ffa_slot_callsign never points at a temporary and stays valid after a second ot_apply (the buffer of a slot is refilled
 * by ot_apply, and by nothing else). The names are rebuilt from the save every time. */
static char ot_import_name_buf[OPS_IMPORTS][8];
/* Returns the bots the team has (0..3): the recruited roster bots and the kept imports of the seats 1 to 3, in order. */
static inline unsigned ot_apply(const ops_t *o) {
    ot_clear();
    unsigned n = 0;
    for (unsigned s = 0; s < OPS_SLOTS; s++) {
        const unsigned id = o->slot[s];
        if (ops_id_is_import(id)) {   /* a friend: its name, its look's colour and an ordinary talker; no full name, no roster row (the Friend ID, Halo: DCE DEPARTURE) */
            const unsigned k = id - OPS_ID_IMPORT0;
            const ops_import_t *im = &o->import[k];
            if (!(im->flags & 1u)) continue;
            ops_import_name(im, ot_import_name_buf[k]);
            ffa_slot_callsign[n] = ot_import_name_buf[k];
            ffa_slot_id[n] = (int8_t)id;
            ffa_slot_talk[n] = 2;
            ffa_slot_full[n] = NULL;
            ffa_slot_argb[n] = im->tier == OPS_TIER_VOLUNTEER ? 0u : ob_recruit_palette[ob_player_swatch[im->swatch < OB_PLAYER_SWATCHES ? im->swatch : 0u]];   /* a marine takes its body's colour (white) at the squad prepare (level.c) */
            n++;
            continue;
        }
        if (id >= OPS_ROSTER || id >= OPR_COUNT || o->bot[id].state != OPS_BOT_RECRUITED) continue;
        ffa_slot_callsign[n] = opr_rows[id].callsign;
        ffa_slot_id[n] = (int8_t)id;
        ffa_slot_talk[n] = opr_rows[id].talk;
        { ocx_card_t card; ffa_slot_full[n] = ocx_card((int)id, &card) ? card.full : NULL; }   /* the names she may type: callsign, first name, surname */
        ffa_slot_argb[n] = (opr_rows[id].flags & OPR_F_FIXED_COLOUR) ? opr_rows[id].argb : 0u;   /* a seeded recruit takes its body's colour at the squad prepare (level.c) */
        n++;
    }
    ffa_team_cap_set((int)n);
    return n;
}

/* What a bot knows about the player, for the chat (outpost_chat.h): HALOPOST's profile, contracts, last mission, flags and trust. oct_mem_t keeps the last result as 0 none / 1 won / 2 lost. */
static inline void ot_mem(const ops_t *o, oct_mem_t *m) {
    dce_memset(m, 0, sizeof(*m));
    snprintf(m->tag, sizeof(m->tag), "%s", oc_label(o->tag));   /* the bots say LOSR for a callsign that is not allowed (a byte edited save); the saved one is never changed */
    m->gender = o->gender; m->romance = (o->flags & OPS_F_ROMANCE) != 0;
    for (int i = 0; i < OPS_BACKSTORY && i < OPX_BACKSTORY; i++) m->backstory[i] = o->backstory[i];
    m->interests = o->interests; m->cleared = o->contracts;
    m->last_arena = o->last_arena; m->last_side = o->last_side;
    m->last_result = o->last_result == OPS_RESULT_CLEARED ? 1 : o->last_result == OPS_RESULT_LOST ? 2 : 0;
    m->global = (uint64_t)o->global_lo | (uint64_t)o->global_hi << 32;
    for (int b = 0; b < OAF_BOTS && b < OPS_ROSTER; b++) { m->bot_flags[b] = o->bot[b].flags; m->affinity[b] = o->bot[b].affinity; }
}
/* The chat marked topics said (bot flags) and game flags: back into the save. */
static inline void ot_mem_store(ops_t *o, const oct_mem_t *m) {
    for (int b = 0; b < OAF_BOTS && b < OPS_ROSTER; b++) o->bot[b].flags = m->bot_flags[b];
    o->global_lo = (uint32_t)m->global; o->global_hi = (uint32_t)(m->global >> 32);
}

#endif
