/* Host test of a friend's imported bot in the field (the Friend ID, M3a / M3b / the safe part of M3c; a Halo: DCE DEPARTURE): src/outpost_team.h ot_apply with import ids 21..28, src/outpost_import_bot.h (role, voice,
 * body, trust), src/firefight_chat.h (the names a typed line addresses them by), src/outpost_chat.h oct_event_line_import (never an owner id, no flirt, trust capped).
 * gcc -std=c11 -Wall -Wextra -Werror -I src -I third_party/SH4DER-PVR/third_party/sh4zam/include tests/outpost_import_team_test.c */
#include <stdio.h>
#include <string.h>
#include "outpost_team.h"
#include "firefight_chat.h"

static int failures;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)

static unsigned add(ops_t *o, const char *tag, unsigned gender, unsigned swatch, unsigned tier, unsigned interests) {
    char t[4] = { 0, 0, 0, 0 };
    unsigned slot = 99;
    for (int i = 0; i < 4 && tag[i]; i++) t[i] = tag[i];
    CHECK(ops_import_add(o, t, gender, swatch, tier, interests, &slot) == OPS_IMPORT_OK);
    return slot;
}

/* a tiny lines image: records (owner, topic, tier, flags, id, text offset), sorted by (owner, topic) */
typedef struct { uint8_t owner, topic, tier, flags; const char *text; } rec_t;
static size_t make_image(uint8_t *out, const rec_t *r, unsigned count) {
    size_t pool = 12 + 8u * count, off = 0;
    memset(out, 0, 4096);
    memcpy(out, "OLN1", 4);
    out[4] = (uint8_t)count; out[8] = (uint8_t)pool; out[9] = (uint8_t)(pool >> 8);
    for (unsigned i = 0; i < count; i++) {
        uint8_t *p = out + 12 + 8u * i;
        p[0] = r[i].owner; p[1] = r[i].topic; p[2] = r[i].tier; p[3] = r[i].flags; p[4] = 0;
        p[5] = (uint8_t)off; p[6] = (uint8_t)(off >> 8); p[7] = (uint8_t)(off >> 16);
        memcpy(out + pool + off, r[i].text, strlen(r[i].text) + 1);
        off += strlen(r[i].text) + 1;
    }
    return pool + off + 1;
}

int main(void) {
    ops_t o;
    ops_default(&o);   /* REEF recruited, seat 0 */

    /* ---- ot_apply: seats, ids, names in static buffers ---- */
    const unsigned a = add(&o, "XK7Q", OPS_GENDER_FEMALE, 2, OPS_TIER_MARK_V, OPX_I(OPX_I_VEHICLES));   /* a DRIVER */
    const unsigned b = add(&o, "XK7Q", OPS_GENDER_MALE, 5, OPS_TIER_MARK_VI, OPX_I(OPX_I_SNIPING));    /* the same TAG: counter 0 */
    const unsigned c = add(&o, "AB", OPS_GENDER_MALE, 0, OPS_TIER_VOLUNTEER, 0);                        /* a TAG of two characters, no interest: a RIFLEMAN marine */
    CHECK(a == 0 && b == 1 && c == 2);
    CHECK(ops_slot_assign(&o, 1, OPS_ID_IMPORT0 + a) && ops_slot_assign(&o, 2, OPS_ID_IMPORT0 + b));
    CHECK(ot_apply(&o) == 3);
    CHECK(ffa_team_cap_get() == 3);
    CHECK(ffa_slot_id[0] == 0 && ffa_slot_id[1] == (int8_t)(OPS_ID_IMPORT0 + a) && ffa_slot_id[2] == (int8_t)(OPS_ID_IMPORT0 + b));
    CHECK(ot_slot_roster(0) == 0 && ot_slot_import(0) == -1);
    CHECK(ot_slot_roster(1) == -1 && ot_slot_import(1) == (int)a && ot_slot_import(2) == (int)b);
    CHECK(!strcmp(ffa_slot_callsign[1], "XK7Q-B") && !strcmp(ffa_slot_callsign[2], "XK7Q-B0"));
    CHECK(ffa_slot_talk[1] == 2 && ffa_slot_talk[2] == 2 && ffa_slot_full[1] == NULL && ffa_slot_full[2] == NULL);
    CHECK(ffa_slot_argb[1] == ob_recruit_palette[ob_player_swatch[2]] && ffa_slot_argb[2] == ob_recruit_palette[ob_player_swatch[5]]);   /* the swatch's colour */
    {   /* the name pointers survive a second ot_apply and never point at a temporary */
        const char *first = ffa_slot_callsign[1];
        CHECK(ot_apply(&o) == 3 && ffa_slot_callsign[1] == first && !strcmp(first, "XK7Q-B"));
        ops_slot_clear(&o, 2); ops_slot_assign(&o, 2, OPS_ID_IMPORT0 + c);
        CHECK(ot_apply(&o) == 3 && !strcmp(ffa_slot_callsign[2], "AB-B") && ffa_slot_argb[2] == 0u);   /* a marine takes its body's colour at the squad prepare */
    }
    {   /* a seat holding an import that was sent home is skipped and the team packs to the front (a bot needs the slot before it) */
        ops_t p = o;
        p.slot[1] = OPS_ID_IMPORT0 + 6; p.slot[2] = OPS_ID_IMPORT0 + a;   /* slot 6 is not in use */
        CHECK(ot_apply(&p) == 2 && ot_slot_import(1) == (int)a && ot_slot_import(2) == -1 && ffa_slot_callsign[2] == NULL);
        p.slot[1] = OPS_ID_WALKIN0; p.slot[2] = 200;   /* a walk-in id and garbage: nothing */
        CHECK(ot_apply(&p) == 1);
    }
    CHECK(ot_apply(&o) == 3);
    ot_clear();
    CHECK(ot_slot_roster(0) == -1 && ot_slot_import(0) == -1 && ffa_team_cap_get() == -1);

    /* ---- the role, the skill, driving, voice ---- */
    {
        const ops_import_t *d = &o.import[a], *s = &o.import[b], *m = &o.import[c];
        CHECK(oib_role(d) == OPSH_ROLE_DRIVER && oib_skill(d) == OPR_SKILL_DRIVER && oib_drive_pref(d) == OPR_DRIVE_LOVES);
        CHECK(oib_role(s) == OPSH_ROLE_SNIPER && oib_skill(s) == OPR_SKILL_SNIPER && oib_drive_pref(s) == OPR_DRIVE_IF_NOBODY);
        CHECK(oib_role(m) == OPSH_ROLE_RIFLEMAN && oib_skill(m) == OPR_SKILL_RIFLEMAN && oib_drive_pref(m) == OPR_DRIVE_IF_NOBODY);
        CHECK(oib_chat_voice(d) == OPX_V_CHEERY && oib_chat_voice(s) == OPX_V_QUIET && oib_chat_voice(m) == OPX_V_STEADY);
        CHECK(!oib_marine(d) && !oib_marine(s) && oib_marine(m) && oib_female(d) && !oib_female(s));
        for (unsigned r = 0; r < OPSH_ROLES; r++) CHECK(opsh_role_skill(r) < OPR_SKILLS && opx_archetype_voice[r] < OPX_VOICES);
        char tag[OPS_TAG_LEN + 1];
        CHECK(oib_tag(d, tag) == 4 && !strcmp(tag, "XK7Q") && oib_tag(m, tag) == 2 && !strcmp(tag, "AB"));
    }

    /* ---- the body (M3b): a seeded marine, or the Spartan in the sharer's swatch; MARK VI drawn as MARK V; no twin re-roll ---- */
    {
        char nm[8];
        ob_slot_t sl;
        ops_import_name(&o.import[a], nm); sl = oib_slot(&o.import[a], nm);   /* female MARK V swatch 2 */
        CHECK(sl.body == OB_SPARTAN_F && sl.row == ob_player_row(2) && sl.argb == ob_recruit_palette[ob_player_swatch[2]] && sl.row >= OB_RECRUIT_ROW0 && sl.row < OB_COMPANION_ROW0);
        ops_import_name(&o.import[b], nm); sl = oib_slot(&o.import[b], nm);   /* male MARK VI swatch 5: MARK V on the field, never the alternate model */
        CHECK(sl.body == OB_SPARTAN_M && sl.row == ob_player_row(5) && sl.argb == ob_recruit_palette[ob_player_swatch[5]]);
        ops_import_name(&o.import[c], nm); sl = oib_slot(&o.import[c], nm);   /* male VOLUNTEER: a marine, no copy row, white */
        CHECK(sl.row == OB_NO_CC_ROW && sl.argb == 0xffffffffu && ob_bodies[sl.body].cls == OB_CLASS_MARINE_M && sl.body != OB_SPARTAN_M);
        { ops_t w = o; ops_import_t *f = &w.import[a]; f->tier = OPS_TIER_VOLUNTEER; ops_import_name(f, nm); sl = oib_slot(f, nm);
          CHECK(sl.row == OB_NO_CC_ROW && ob_bodies[sl.body].cls == OB_CLASS_MARINE_F);   /* a female volunteer is a female marine */
          f->tier = OPS_TIER_MARK_VI; sl = oib_slot(f, nm);
          CHECK(sl.body == OB_SPARTAN_F && sl.body != OB_SPARTAN_F_MARK_VI); }   /* the female Mark VI cut is not resident for a bot */
        for (unsigned sw = 0; sw < OB_PLAYER_SWATCHES; sw++) {   /* every swatch is its own row, and two imports of one swatch and gender look the same: the exact swatch is the point */
            ops_t w; ops_default(&w);
            const unsigned x = add(&w, "AAAA", OPS_GENDER_MALE, sw, OPS_TIER_MARK_V, 0), y = add(&w, "BBBB", OPS_GENDER_MALE, sw, OPS_TIER_MARK_V, 0);
            ob_slot_t sx = oib_slot(&w.import[x], "AAAA-B"), sy = oib_slot(&w.import[y], "BBBB-B");
            CHECK(sx.body == sy.body && sx.row == sy.row && sx.argb == sy.argb && sx.row == ob_player_row(sw));
            CHECK(ob_rows_mask(&sx, 1) == (uint64_t)1u << ob_player_row(sw));   /* the VRAM guard sees exactly this copy row */
        }
        { ops_t w; ops_default(&w);   /* the seed of a marine is its built name: deterministic */
          const unsigned x = add(&w, "MMMM", OPS_GENDER_MALE, 0, OPS_TIER_VOLUNTEER, 0);
          CHECK(oib_slot(&w.import[x], "MMMM-B").body == oib_slot(&w.import[x], "MMMM-B").body); }
    }

    /* ---- the typed names (M3a 5): dash free forms, two imports sharing a TAG ---- */
    {
        ops_t w; ops_default(&w);
        add(&w, "XK7Q", OPS_GENDER_FEMALE, 2, OPS_TIER_MARK_V, 0);   /* XK7Q-B   (rank 0) */
        add(&w, "XK7Q", OPS_GENDER_MALE, 2, OPS_TIER_MARK_V, 0);     /* XK7Q-B0  (rank 1) */
        add(&w, "ZED", OPS_GENDER_MALE, 1, OPS_TIER_MARK_V, 0);      /* ZED-B */
        add(&w, "AB", OPS_GENDER_MALE, 1, OPS_TIER_MARK_V, 0);       /* AB-B: a TAG of two characters */
        ops_slot_clear(&w, 0);
        ops_slot_assign(&w, 0, OPS_ID_IMPORT0 + 0u); ops_slot_assign(&w, 1, OPS_ID_IMPORT0 + 1u); ops_slot_assign(&w, 2, OPS_ID_IMPORT0 + 2u);
        CHECK(ot_apply(&w) == 3);
        ffc_names_t n[3];
        for (int i = 0; i < 3; i++) ffc_names_make(i, &n[i]);
        CHECK(!strcmp(n[0].call, "xk7qb") && !strcmp(n[0].first, "xk7q") && !strcmp(n[0].tag, "xk7q") && !strcmp(n[0].ctr, "b") && n[0].rank == 0);
        CHECK(!strcmp(n[1].call, "xk7qb0") && !strcmp(n[1].tag, "xk7q") && !strcmp(n[1].ctr, "b0") && n[1].rank == 1);
        CHECK(!strcmp(n[2].call, "zedb") && !strcmp(n[2].first, "zed") && n[2].rank == 0);
        CHECK(ffc_named_in("xk7q follow me", n, 3) == 1u);        /* the bare TAG: the lowest counter */
        CHECK(ffc_named_in("xk7q b0 follow me", n, 3) == 2u);     /* "xk7q b0" */
        CHECK(ffc_named_in("xk7q-b0 follow me", n, 3) == 2u);     /* typed with the dash: the same two words */
        CHECK(ffc_named_in("xk7q b follow me", n, 3) == 1u);      /* "xk7q b" */
        CHECK(ffc_named_in("XK7Q-B0, follow me", n, 3) == 2u);
        CHECK(ffc_named_in("xk7qb0 follow me", n, 3) == 2u && ffc_named_in("xk7qb follow", n, 3) == 1u);   /* the joined forms */
        CHECK(ffc_named_in("get xk7q", n, 3) == 1u);              /* the TAG last in the line */
        CHECK(ffc_named_in("xk7q b1 hold", n, 3) == 1u);          /* a counter nobody has: the lowest */
        CHECK(ffc_named_in("xk7 hold", n, 3) == 0u);              /* a prefix of two bots: nobody */
        CHECK(ffc_named_in("zed hold", n, 3) == 4u && ffc_named_in("ze hold", n, 3) == 0u && ffc_named_in("zedb hold", n, 3) == 4u);
        CHECK(ffc_named_in("xk7q and zed hold", n, 3) == 5u);     /* two bots named */
        CHECK(ffc_named_in("a b go", n, 3) == 0u);                /* short words that are no TAG */
        {   /* a TAG of 1 or 2 characters is a short nickname: only with a comma or colon after it ("ab" and "a" are ordinary words) */
            ops_t v; ops_default(&v);
            add(&v, "AB", OPS_GENDER_MALE, 1, OPS_TIER_MARK_V, 0);
            ops_slot_clear(&v, 0); ops_slot_assign(&v, 0, OPS_ID_IMPORT0);
            CHECK(ot_apply(&v) == 1);
            ffc_names_t one;
            ffc_names_make(0, &one);
            CHECK(ffc_named_in("ab go", &one, 1) == 0u && ffc_named_in("ab, go", &one, 1) == 1u && ffc_named_in("ab b go", &one, 1) == 0u);
            CHECK(ffc_named_in("abb go", &one, 1) == 1u);   /* the whole joined name is a full form */
            CHECK(ffc_named_in("a, go", &one, 1) == 0u);
        }
        /* the speaker's name and colour come from the slot (outpost_team.h filled them), never from a roster row */
        CHECK(ot_apply(&w) == 3);
        CHECK(!strcmp(ffc_who_name(1), "XK7Q-B") && !strcmp(ffc_who_name(2), "XK7Q-B0") && !strcmp(ffc_who_name(3), "ZED-B"));
        CHECK(ffc_who_argb(1) == ob_recruit_palette[ob_player_swatch[2]] && ffc_who_argb(3) == ob_recruit_palette[ob_player_swatch[1]]);
        CHECK(ffc_persona(0) == (int)(OPS_ID_IMPORT0 + 0u) && ffc_talk(0) == 2u);
        ot_clear();
    }

    /* ---- the chat lines (M3a 4 and 6): an import is never an owner, never flirts, its trust stops at TRUSTED ---- */
    {
        const rec_t recs[] = {
            { 21, FFC_S_KILL, 0, 0, "OWNER21" },                 /* what the id would read as its own, if it were routed as an owner */
            { 28, FFC_S_KILL, 0, 0, "OWNER28" },
            { OCT_VOICE_BASE + OPX_V_STEADY, FFC_S_KILL, 0, 0, "STEADY" },
            { OCT_VOICE_BASE + OPX_V_STEADY, FFC_S_KILL, 3, 0, "STEADY-CLOSE" },           /* needs tier CLOSE (3): never for an import */
            { OCT_VOICE_BASE + OPX_V_STEADY, FFC_S_KILL, 0, OCT_L_FLIRT, "STEADY-FLIRT" },  /* a flirt line: never for an import */
            { OCT_VOICE_BASE + OPX_V_QUIET, FFC_S_KILL, 0, 0, "QUIET" },
            { OCT_VOICE_BASE + OPX_V_QUIET, FFC_S_KILL, 2, 0, "QUIET-TRUSTED" },            /* TRUSTED (2): reachable */
        };
        uint8_t img_bytes[4096];
        oct_img_t img;
        const size_t len = make_image(img_bytes, recs, sizeof(recs) / sizeof(recs[0]));
        CHECK(oct_img_open(&img, img_bytes, len));
        oct_state_t st;
        oct_mem_t mem;
        char out[96];
        memset(&st, 0, sizeof(st)); st.rng = 12345;
        memset(&mem, 0, sizeof(mem)); mem.romance = 1; mem.gender = OAF_GENDER_FEMALE;
        int steady = 0, bad = 0;
        for (int i = 0; i < 200; i++) {
            const char *l = oct_event_line_import(&img, &st, &mem, OPX_V_STEADY, i % 2 ? 100u : 0u, FFC_S_KILL, out, sizeof(out));   /* trust 100 is capped at 69 */
            if (l && !strcmp(l, "STEADY")) steady++; else bad++;
        }
        CHECK(steady == 200 && bad == 0);
        { int quiet = 0, trusted = 0, other = 0;
          for (int i = 0; i < 100; i++) {
              const char *l = oct_event_line_import(&img, &st, &mem, OPX_V_QUIET, 100u, FFC_S_KILL, out, sizeof(out));
              if (l && !strcmp(l, "QUIET-TRUSTED")) trusted++; else if (l && !strcmp(l, "QUIET")) quiet++; else other++;
          }
          CHECK(trusted > 0 && other == 0);   /* the deepest rank wins: TRUSTED lines, once past the last said one the plain one can stand in */
          (void)quiet; }
        for (int i = 0; i < 50; i++) { const char *l = oct_event_line_import(&img, &st, NULL, OPX_V_QUIET, 0u, FFC_S_KILL, out, sizeof(out)); CHECK(l && !strcmp(l, "QUIET")); }   /* m NULL: still stranger */
        CHECK(oct_event_line_import(&img, &st, &mem, -1, 0u, FFC_S_KILL, out, sizeof(out)) == NULL);               /* no voice: no lines, and no owner read */
        CHECK(oct_event_line_import(&img, &st, &mem, OPX_VOICES, 0u, FFC_S_KILL, out, sizeof(out)) == NULL);
        CHECK(oct_event_line_import(&img, &st, &mem, OPX_V_LOUD, 0u, FFC_S_KILL, out, sizeof(out)) == NULL);       /* a voice with no record */
        /* the other call, with the id as an owner, WOULD read the owner records: that is why level.c never calls it with an import id */
        { const char *l = oct_event_line(&img, &st, &mem, 21, -1, FFC_S_KILL, out, sizeof(out)); CHECK(l && !strcmp(l, "OWNER21")); }
        /* the flirt gate: an import is walk-in-like at every tier */
        CHECK(!oaf_flirt_allowed(1, 100, 1, 3, OAF_GENDER_FEMALE, 1));
    }

    /* ---- trust (M3c safe part): its own 8 entry tracker, the TRUSTED cap whatever COMMS says ---- */
    {
        ops_t w; ops_default(&w);
        w.interests = (uint16_t)OPX_I(OPX_I_VEHICLES);
        const unsigned x = add(&w, "AAAA", OPS_GENDER_MALE, 0, OPS_TIER_MARK_V, OPX_I(OPX_I_VEHICLES));   /* shares an interest: x1.5 */
        const unsigned y = add(&w, "BBBB", OPS_GENDER_MALE, 0, OPS_TIER_MARK_V, OPX_I(OPX_I_SNIPING));
        oaf_run_t run;
        oib_run_begin(&run, &w);
        CHECK(run.overlap[x] == 1 && run.overlap[y] == 0 && run.overlap[7] == 0);
        oaf_wave_won(&run, 1u << x | 1u << y);   /* +1 each (2 half points; x1.5 for the overlap: 3) */
        oaf_revived(&run, (int)x);
        CHECK(oib_trust_after(&run, x, 0, 1000) > oib_trust_after(&run, y, 0, 1000) && oib_trust_after(&run, y, 0, 1000) == 1);
        CHECK(oib_trust_after(&run, 99, 17, 1000) == 17);
        /* the cap: a run's +8 at COMMS x1.3 stops at 69, an old byte over it is kept, never lowered */
        for (int i = 0; i < 20; i++) oaf_revived(&run, (int)x);
        CHECK(oib_trust_after(&run, x, 60, 1300) == OAF_WALKIN_MAX && oib_trust_after(&run, x, 68, 1300) == OAF_WALKIN_MAX);
        CHECK(oib_trust_after(&run, x, 69, 1300) == 69 && oib_trust_after(&run, x, 80, 1300) == 80);
        CHECK(oib_trust_after(&run, x, 0, 1000) == 8 && oib_trust_after(&run, x, 0, 1300) == 10);   /* +8 at most a run; COMMS x1.3 -> 10.4 */
        for (unsigned s = 0; s < 40; s++) { oaf_run_t r2; oib_run_begin(&r2, &w); for (int i = 0; i < 30; i++) oaf_revived(&r2, (int)x); w.import[x].affinity = (uint8_t)oib_trust_after(&r2, x, w.import[x].affinity, 1300); }
        CHECK(w.import[x].affinity == OAF_WALKIN_MAX);   /* forty runs: TRUSTED and no more */
        CHECK(oaf_tier(w.import[x].affinity) == OAF_TRUSTED);
        ops_t sane = w;
        ops_sanitize(&sane);
        CHECK(sane.import[x].affinity == OAF_WALKIN_MAX);
    }

    if (!failures) printf("outpost_import_team_test: ok\n");
    return failures ? 1 : 0;
}
