/* OUTPOST imported bots in the field (the Friend ID, docs/archive/outpost/OUTPOST_SHARE_CODE.md M3a / M3b / M3c safe part). Halo: DCE DEPARTURE, NOT OpenCE: OpenCE has no Firefight, no bots and no sharing.
 * Portable integer code (no KOS, no float; there is no vector math here, so SH4ZAM does not apply), host tested by tests/outpost_import_team_test.c.
 *
 * What an imported bot (ops_import_t, outpost_save.h) is when a match seats it (ids 21..28, firefight_slots.h FFA_ID_IMPORT0), everything the code decides from the slot's own fields and never from a roster row:
 *   role    opsh_role(interests): RIFLEMAN GUNNER SNIPER MEDIC DRIVER RUNNER, which gives the skill (the roster's OPR_SKILL_*), the driving trait (DRIVER LOVES, the rest IF NOBODY ELSE), the chat voice
 *           (outpost_persona.h opx_archetype_voice). No romance and no walk-in-only talk: an import is a stranger the player met by code (its trust stops at TRUSTED, OAF_WALKIN_MAX).
 *   body    tier VOLUNTEER: a seeded marine of its gender (a marine has no armour colour: no copy row), the seed of its built name (so two imports of one TAG look different). MARK V and MARK VI: the
 *           Spartan of its gender in the sharer's swatch (ob_player_row). A MARK VI is drawn as MARK V (Dreamcast resource departure: the male Mark VI is the one alternate player model, resident for the
 *           player only, and the female Mark VI cut is not resident either: both would cost a model and its maps of VRAM and RAM); the BIO still says MARK VI. No twin re-roll: the swatch IS the look.
 *   trust   a separate 8 entry per run tracker (an oaf_run_t used by import SLOT index 0..7; the 21 sized roster tracker and the chat memory are untouched) and oaf_commit(..., walkin = 1): the cap is 69 whatever COMMS says. */
#ifndef DCE_OUTPOST_IMPORT_BOT_H
#define DCE_OUTPOST_IMPORT_BOT_H

#include <stdint.h>
#include <string.h>

#include "outpost_share.h"      /* ops_import_t, opsh_role, opsh_role_skill, opsh_name (pulls outpost_save.h, outpost_bodies.h, outpost_persona.h, outpost_roster_data.h) */
#include "outpost_affinity.h"   /* oaf_run_t, oaf_commit, OAF_WALKIN_MAX */
#include "dce_mem.h"

/* the role (OPSH_ROLE_*) the import's interests give */
static inline unsigned oib_role(const ops_import_t *im) { return opsh_role(im->interests); }
/* the roster skill (OPR_SKILL_*) it flies as: ffs_row_from_roster's first argument */
static inline unsigned oib_skill(const ops_import_t *im) { return opsh_role_skill(oib_role(im)); }
/* a marine (tier VOLUNTEER) is a marine class bot: no Spartan shield and speed of its own */
static inline int oib_marine(const ops_import_t *im) { return im->tier == OPS_TIER_VOLUNTEER; }
static inline int oib_female(const ops_import_t *im) { return im->gender == OPS_GENDER_FEMALE; }
/* DRIVER loves the wheel, everyone else drives only when nobody better is there; nobody refuses (OPR_DRIVE_*, the order of FFB_PREF_*) */
static inline unsigned oib_drive_pref(const ops_import_t *im) { return oib_role(im) == OPSH_ROLE_DRIVER ? (unsigned)OPR_DRIVE_LOVES : (unsigned)OPR_DRIVE_IF_NOBODY; }
/* the chat voice archetype (OPX_V_*) its situation lines come from: the voice bank of its role, shared by every bot of that voice (outpost_chat.h oct_event_line with bot -1 and this voice) */
static inline int oib_chat_voice(const ops_import_t *im) { return (int)opx_archetype_voice[oib_role(im) % OPX_ARCHETYPES]; }
/* the TAG as a NUL terminated string (up to 4 cells; the slot's own field is not terminated) and its length: the seed of the spoken voice */
static inline unsigned oib_tag(const ops_import_t *im, char out[OPS_TAG_LEN + 1]) {
    unsigned n = 0;
    while (n < OPS_TAG_LEN && im->tag[n]) { out[n] = im->tag[n]; n++; }
    out[n] = 0;
    return n;
}

/* The look a squad slot draws (outpost_bodies.h ob_slot_t): see the header comment. name is the built name (ops_import_name). */
static inline ob_slot_t oib_slot(const ops_import_t *im, const char *name) {
    ob_slot_t s;
    if (oib_marine(im)) {
        const ob_look_t l = ob_look(ob_class_of(0, oib_female(im)), ob_seed(name, 0));
        s.body = l.body; s.row = (uint8_t)OB_NO_CC_ROW; s.argb = 0xffffffffu;
    } else {
        const unsigned sw = im->swatch < OB_PLAYER_SWATCHES ? im->swatch : 0u;
        s.body = (uint8_t)(oib_female(im) ? OB_SPARTAN_F : OB_SPARTAN_M);   /* MARK VI too: see the header comment */
        s.row = ob_player_row(sw);
        s.argb = ob_recruit_palette[ob_player_swatch[sw]];
    }
    return s;
}

/* ---- trust ---- */
/* The tracker for a run: import slot i is entry i; the x1.5 follows the player's shared interest with that import. */
static inline void oib_run_begin(oaf_run_t *r, const ops_t *o) {
    uint16_t interests[OAF_BOTS];
    dce_memset(interests, 0, sizeof(interests));
    for (unsigned i = 0; i < OPS_IMPORTS; i++) interests[i] = (o->import[i].flags & 1u) ? o->import[i].interests : 0u;
    oaf_run_begin(r, o->interests, interests);
}
/* the byte after the run: oaf_commit's walk-in rule (never past OAF_WALKIN_MAX; an old byte over it is kept, not lowered), the gain multiplied by COMMS (comms_pm: obase_comms_gain_pm, permille) and rounded half up, then the cap again */
static inline unsigned oib_trust_after(const oaf_run_t *r, unsigned slot, unsigned before, unsigned comms_pm) {
    if (slot >= OPS_IMPORTS) return before;
    const unsigned raw_after = oaf_commit(r, (int)slot, before, 1);
    const unsigned raw = raw_after > before ? raw_after - before : 0u;
    unsigned after = before + (raw * comms_pm + 500u) / 1000u;
    const unsigned cap = before > OAF_WALKIN_MAX ? before : OAF_WALKIN_MAX;
    if (after > cap) after = cap;
    return after;
}

#endif
