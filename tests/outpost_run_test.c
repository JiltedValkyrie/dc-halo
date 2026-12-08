/* Host test of src/outpost_run.h and src/outpost_team.h (OUTPOST): what a run earns, what a first clear unlocks, the team's seats into the match's slots.
 * gcc -std=c11 -Wall -Wextra -Werror -I src -I third_party/SH4DER-PVR/third_party/sh4zam/include tests/outpost_run_test.c */
#include <stdio.h>
#include "outpost_run.h"
#include "outpost_team.h"
#include "outpost_docs.h"

static int failures;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)

static const char hooked_text[] = "Hooked line.";
static int hook_slot = -1, hook_situation = -1;
static const char *test_hook(int slot, int situation) { hook_slot = slot; hook_situation = situation; return hooked_text; }

int main(void) {
    ops_t o;
    orun_result_t r;
    /* SUPPLY */
    CHECK(orun_supply(1234, 0, 0, 0, 0) == 12 && orun_supply(20000, 1, 3, 1, 0) == 200 + 10 + 6 + 25 && orun_supply(99, 0, 0, 0, 0) == 0 && orun_supply(1234, 0, 0, 0, 2) == 14 && orun_supply(20000, 1, 3, 1, 9) == 200 + 10 + 6 + 25);
    CHECK(orun_supply(0xFFFFFFFFu, 1, 1000, 1, 0) == OPS_SUPPLY_MAX && orun_supply(12345, 1, 3, 1, 0) == obase_run_supply(12345, 1, 3, 1, 0));   /* 69's formula, saturating */
    /* the voices (53's numbering: male 0 perez .. 5 sgt_cautious, female 6 tough, 7 sassy) from 9d's voice_bank */
    CHECK(ot_voice_of(&opr_rows[0]) == 6 && ot_voice_of(&opr_rows[2]) == 7);   /* REEF tough, QUILL sassy: the women */
    for (unsigned i = 0; i < OPR_COUNT; i++) { const int v = ot_voice_of(&opr_rows[i]); CHECK(v >= -1 && v < 8); CHECK(v < 0 || (opr_is_female(&opr_rows[i]) == (v >= 6))); }   /* a bank matches the row's gender */
    /* trust after a run: oaf_commit's gain times COMMS, rounded half up, never past 100, never down */
    CHECK(orun_trust(10, 18, 1000) == 18 && orun_trust(10, 18, 1300) == 20 && orun_trust(10, 11, 1100) == 11 && orun_trust(10, 12, 1100) == 12 && orun_trust(95, 103, 1300) == 100 && orun_trust(50, 40, 1300) == 50 && orun_trust(0, 0, 1300) == 0);
    {   /* a run's tracker through the real oaf rules: 3 waves together, a revive and a shared interest x1.5 */
        oaf_run_t run;
        uint16_t interests[OAF_BOTS] = { 0 };
        interests[5] = 1u << 4;
        oaf_run_begin(&run, 1u << 4, interests);
        for (int w = 0; w < 3; w++) oaf_wave_won(&run, 1u << 5 | 1u << 0);
        oaf_revived(&run, 5);
        CHECK(orun_trust(0, oaf_commit(&run, 0, 0, 0), 1000) == 3 && orun_trust(0, oaf_commit(&run, 5, 0, 0), 1000) == 8 && orun_trust(0, oaf_commit(&run, 5, 0, 0), 1300) == 10);   /* 3 waves = 3; with the shared interest 3 x 1.5 + 2 x 1.5 = 7.5 points, +8 after rounding; COMMS 3: 10 */
    }
    /* the documents: the opening and the tie-in once the opening has played, a report once its contract is cleared (the chain mask), the bridge after contract 14, the ending after contract 27; read bits in global_hi */
    {
        ops_t d;
        uint8_t list[OD_DOCS];
        char title[40];
        ops_default(&d);
        CHECK(OD_DOCS == 31 && OD_ENDING == 29 && OD_TIE_IN == 28 && OD_BRIDGE == 30);
        CHECK(od_list(&d, list) == 0 && !od_open(&d, 0) && !od_open(&d, OD_TIE_IN) && od_new(&d) == 0 && !od_open(&d, 1) && !od_open(&d, OD_ENDING));   /* nothing listed before the opening has played */
        d.flags |= OPS_F_INTRO_SEEN;
        CHECK(od_list(&d, list) == 2 && list[0] == 0 && list[1] == OD_TIE_IN && od_new(&d) == 2);
        { char hint[96]; od_locked_hint(7, hint, sizeof(hint)); CHECK(strstr(hint, "contract 7") != NULL && strstr(hint, "GRAV LIFT FIELD") != NULL); od_locked_hint(0, hint, sizeof(hint)); CHECK(strstr(hint, "PROFILE") != NULL); od_locked_hint(OD_ENDING, hint, sizeof(hint)); CHECK(strstr(hint, "THE LAST RUN") != NULL); od_locked_hint(OD_BRIDGE, hint, sizeof(hint)); CHECK(strstr(hint, "contract 14") != NULL); }
        ops_chain_clear(&d, 7, 100, 3);
        CHECK(od_open(&d, 7) && !od_open(&d, 6) && od_list(&d, list) == 3 && list[1] == 7 && list[2] == OD_TIE_IN);   /* in id order */
        od_title(7, title, sizeof(title)); CHECK(!strcmp(title, "7 GRAV LIFT FIELD"));
        od_title(0, title, sizeof(title)); CHECK(!strcmp(title, "OPENING"));
        od_title(OD_TIE_IN, title, sizeof(title)); CHECK(!strcmp(title, "THE CONTRACTS"));
        od_title(OD_ENDING, title, sizeof(title)); CHECK(!strcmp(title, "THE LONG WATCH"));
        od_title(OD_BRIDGE, title, sizeof(title)); CHECK(!strcmp(title, "THE DEEPER DEBRIS"));
        ops_chain_clear(&d, 14, 100, 3);
        CHECK(od_open(&d, OD_BRIDGE) && !od_open(&d, OD_ENDING));
        ops_chain_clear(&d, 27, 100, 3);
        CHECK(od_open(&d, OD_ENDING) && od_open(&d, 27) && od_list(&d, list) == 7);
        CHECK(!od_read(&d, 0) && od_new(&d) == 7);
        od_mark_read(&d, 0); od_mark_read(&d, OD_ENDING);
        CHECK(od_read(&d, 0) && od_read(&d, OD_ENDING) && !od_read(&d, 6) && od_new(&d) == 5 && (d.global_hi & 1u) && !(d.global_lo & 1u));
        ops_t r2;
        uint8_t file[OPS_FILE_BYTES];
        ops_pack(&d, file);
        CHECK(ops_unpack(&r2, file, OPS_FILE_BYTES) == 0 && od_read(&r2, OD_ENDING) && od_new(&r2) == 5);   /* kept in HALOPOST */
    }
    {   /* the auto-play and the reward (F-OUTPOST-CODEX-AUTOPLAY) */
        ops_t d;
        ops_default(&d);
        unsigned n = 0;
        for (unsigned c = 0; c < 32; c++) n += OD_STORY_MASK >> c & 1u;
        CHECK(n == 17 && !(OD_STORY_MASK & 1u) && !(OD_STORY_MASK >> OD_TIE_IN & 1u) && !(OD_STORY_MASK >> OD_ENDING & 1u) && !(OD_STORY_MASK >> OD_BRIDGE & 1u));
        ops_chain_clear(&d, 1, 100, 3);
        CHECK(od_autoplay(&d, 1, 0) == 1 && od_autoplay(&d, 1, 1) == 0);   /* first clear only: a replay plays nothing */
        ops_chain_clear(&d, 4, 100, 3);
        CHECK(od_autoplay(&d, 4, 0) == 0 && od_new(&d) == 2);              /* supplemental: NEW only */
        CHECK(od_autoplay(&d, 2, 0) == 0);                                 /* not cleared: a lost run */
        ops_chain_clear(&d, 14, 100, 3);
        CHECK(od_autoplay(&d, 14, 0) == 14 && od_open(&d, OD_BRIDGE) && !od_read(&d, OD_BRIDGE));   /* one document: 30 stays NEW */
        ops_chain_clear(&d, 27, 100, 3);
        CHECK(od_autoplay(&d, 27, 0) == 27 && od_open(&d, OD_ENDING) && od_autoplay(&d, 0, 0) == 0 && od_autoplay(&d, OD_ENDING, 0) == 0);
        const uint32_t s0 = d.supply, e0 = d.earned;
        CHECK(!od_finish_read(&d, 1, 0) && !od_read(&d, 1) && d.supply == s0 && d.earned == e0);   /* closed early: NEW, nothing paid */
        CHECK(od_autoplay(&d, 1, 0) == 1);
        CHECK(od_finish_read(&d, 1, 1) && od_read(&d, 1) && d.supply == s0 + 25u && d.earned == e0 + 25u);
        CHECK(od_autoplay(&d, 1, 0) == 0);                                 /* read: never replays */
        CHECK(!od_finish_read(&d, 1, 1) && d.supply == s0 + 25u);          /* pays once */
        ops_t r3;
        uint8_t file3[OPS_FILE_BYTES];
        ops_pack(&d, file3);
        CHECK(ops_unpack(&r3, file3, OPS_FILE_BYTES) == 0 && od_read(&r3, 1) && !od_finish_read(&r3, 1, 1) && r3.supply == s0 + 25u);   /* no repay after a reload */
        od_mark_read(&r3, 27);                                             /* an old save, read under the b8 rule: nothing retroactive, no replay */
        const uint32_t s1 = r3.supply;
        CHECK(od_autoplay(&r3, 27, 0) == 0 && !od_finish_read(&r3, 27, 1) && r3.supply == s1);
    }
    /* a lost run (wave 3: two waves cleared, +2): supply and earned, runs of the bots in the seats, nothing unlocked */
    ops_default(&o);
    orun_award(&o, 1234, 3, 0, 0, 0, 0, &r);
    CHECK(r.supply == 14 && o.supply == 14 && o.earned == 14 && r.unlocked == -1 && o.bot[0].runs == 1 && o.tier == OA_VOLUNTEER);
    /* a first clear of LANDFALL on FLOOD unlocks KILN (roster id 2 = row 1) */
    ops_default(&o);
    orun_award(&o, 20000, 10, 1, 0, 1, opr_contract(OPR_ARENA_LANDFALL, OPR_SIDE_FLOOD), &r);
    CHECK(r.supply == 235 && r.unlocked == 1 && o.bot[1].state == OPS_BOT_UNLOCKED && !r.base_opened && o.tier == OA_VOLUNTEER && r.earned_before == 0);   /* EARNED no longer gates armour */
    {   /* the story chain does: C05 THE RUBBLE gives MARK V, C15 THE SWAMP MARK VI, on the run that clears it (level.c sets the chain bit before orun_award_unlock) */
        ops_t s;
        ops_default(&s);
        for (unsigned n = 1; n <= 4; n++) ops_chain_clear(&s, n, 1, 3);
        orun_award_unlock(&s, 5000, 10, 1, 0, 1, 0, &r);
        CHECK(s.tier == OA_VOLUNTEER);
        const unsigned before = oa_tier_for(s.chain, s.tier);
        ops_chain_clear(&s, 5, 1, 3);
        orun_award_unlock(&s, 5000, 10, 1, 0, 1, OPR_UNLOCK_BASE, &r);
        CHECK(s.tier == OA_MARK_V && oa_armour_up(before, s.tier, 1) == OA_MARK_V && oa_armour_up(s.tier, s.tier, 1) == -1);
        for (unsigned n = 6; n <= 14; n++) ops_chain_clear(&s, n, 1, 3);
        orun_award_unlock(&s, 5000, 10, 1, 0, 1, 0, &r);
        CHECK(s.tier == OA_MARK_V);
        ops_chain_clear(&s, 15, 1, 3);
        orun_award_unlock(&s, 0, 10, 1, 0, 1, 0, &r);
        CHECK(s.tier == OA_MARK_VI && oa_armour_up(OA_MARK_V, s.tier, 1) == OA_MARK_VI);
        ops_default(&s); s.tier = OA_MARK_V;   /* an older save's EARNED-rule tier byte: kept, never demoted */
        orun_award_unlock(&s, 100, 1, 0, 0, 0, 0, &r);
        CHECK(s.tier == OA_MARK_V);
    }
    /* not a first clear: no unlock */
    orun_award(&o, 20000, 10, 1, 0, 0, opr_contract(OPR_ARENA_LANDFALL, OPR_SIDE_FLOOD), &r);
    CHECK(r.supply == 210 && r.unlocked == -1);
    /* the KESTREL YARD third slot opens the BASE, the PURGATORY third a facility slot, TERMINUS the reward (row 20) */
    ops_default(&o);
    orun_award(&o, 0, 10, 1, 0, 1, opr_contract(OPR_ARENA_KESTREL_YARD, OPR_SIDE_FORERUNNER), &r);
    CHECK(r.base_opened && r.unlocked == -1);
    orun_award(&o, 0, 10, 1, 0, 1, opr_contract(OPR_ARENA_PURGATORY, OPR_SIDE_FORERUNNER), &r);
    CHECK(r.upgrade_slot && r.unlocked == -1);
    orun_award(&o, 0, 10, 1, 0, 1, opr_contract(OPR_ARENA_TERMINUS, OPR_SIDE_COVENANT), &r);
    CHECK(r.unlocked == OPS_ROSTER_REWARD && o.bot[OPS_ROSTER_REWARD].state == OPS_BOT_UNLOCKED);
    /* every contract's unlock is the roster table's, once each */
    int seen[OPS_ROSTER] = { 0 };
    for (unsigned c = 0; c < OPS_CONTRACTS; c++) { const unsigned u = opr_unlock_of(c); if (u >= 1 && u <= OPS_ROSTER) seen[u - 1]++; }
    for (int i = 1; i < OPS_ROSTER; i++) CHECK(seen[i] == (i == OPS_ROSTER_REWARD ? 3 : 1));   /* the reward from the three TERMINUS slots */
    /* a run that never reached wave 1, a huge score, the caps */
    ops_default(&o);
    orun_award(&o, 99999, 0, 0, 0, 0, 0, &r);
    CHECK(r.supply == 0 && o.supply == 0 && o.earned == 0);
    orun_award(&o, 0xFFFFFFF0u, 10, 1, 65535, 0, 0, &r);
    CHECK(o.supply == OPS_SUPPLY_MAX && o.earned <= OPS_EARNED_MAX && o.tier == OA_VOLUNTEER);   /* a huge EARNED: still no armour without the story */

    /* the team: recruited bots in seats, packed to the front; an unrecruited or empty seat is skipped; the cap follows */
    ops_default(&o);
    CHECK(ot_apply(&o) == 1 && !strcmp(ffa_name(1), "REEF") && ffa_slot_id[0] == 0 && ffa_team_cap_get() == 1 && ffa_slot_argb[0] == 0xff4f8cffu);
    CHECK(ffa_slot_callsign[1] == NULL && !strcmp(ffa_name(2), "KILN"));   /* a seat nobody holds keeps today's name */
    ops_bot_unlock(&o, 5); ops_bot_recruit(&o, 5);   /* TORQUE */
    ops_slot_clear(&o, 0);
    ops_slot_assign(&o, 2, 5);
    CHECK(ot_apply(&o) == 1 && !strcmp(ffa_name(1), "TORQUE") && ffa_slot_id[0] == 5 && ffa_team_cap_get() == 1);
    CHECK(ffa_slot_argb[0] == 0 && ffa_argb(1) == 0xff4f8cffu);   /* a seeded recruit takes its body's colour at the squad prepare (level.c), until then the slot's */
    ffa_slot_argb[0] = 0xff112233u;
    CHECK(ffa_argb(1) == 0xff112233u && ffa_argb(2) == 0xffe05050u && ffa_argb(0) == 0xff6b7a3cu);
    ops_slot_assign(&o, 0, 0);
    CHECK(ot_apply(&o) == 2 && !strcmp(ffa_name(1), "REEF") && !strcmp(ffa_name(2), "TORQUE") && ffa_team_cap_get() == 2);
    o.bot[5].state = OPS_BOT_UNLOCKED;   /* a bot that is not recruited cannot fly */
    CHECK(ot_apply(&o) == 1);
    /* the chat follows the seats: a companion keeps its own lines in any seat, a roster bot speaks through the hook, the names she types follow */
    {
        static const char *hooked = "Hooked line.";
        ops_default(&o);
        ops_bot_unlock(&o, 5); ops_bot_recruit(&o, 5);
        ops_slot_clear(&o, 0); ops_slot_assign(&o, 0, 5); ops_slot_assign(&o, 1, 0);   /* seat 1 TORQUE, seat 2 REEF */
        ot_apply(&o);
        ffc_t c;
        ffc_init(&c, 7, 2);
        CHECK(!strcmp(ffc_who_name(1), "TORQUE") && !strcmp(ffc_who_name(2), "REEF") && ffc_who_argb(2) == ffb_people[0].argb && ffc_persona(0) == 5 && ffc_persona(1) == 0);
        const char *reef = ffc_pick(&c, 1, FFC_S_KILL);
        int found = 0;
        for (int v = 0; v < FFB_VARIANTS; v++) if (ffb_say[0][FFC_S_KILL][v] && reef == ffb_say[0][FFC_S_KILL][v]) found = 1;
        CHECK(reef && found);                                            /* REEF in seat 2 says REEF's lines, not KILN's */
        CHECK(ffc_pick(&c, 0, FFC_S_KILL) == NULL);                      /* TORQUE: no hook, no image: quiet */
        ffc_line_hook = test_hook;
        CHECK(ffc_pick(&c, 0, FFC_S_KILL) == hooked_text && hook_slot == 0 && hook_situation == FFC_S_KILL);
        ffc_line_hook = NULL;
        (void)hooked;
        CHECK(ffc_talk(0) == opr_rows[5].talk && ffc_talk(1) == ffb_people[0].talk);
        ffc_names_t names;
        ffc_names_make(0, &names);
        CHECK(!strcmp(names.call, "torque"));
        ffc_names_make(1, &names);
        CHECK(!strcmp(names.call, "reef") && !strcmp(names.first, "tamsin"));
        oct_mem_t mem;
        o.last_result = OPS_RESULT_CLEARED; o.bot[5].flags = 0x0102; memcpy(o.tag, "ABCD", 5);
        ot_mem(&o, &mem);
        CHECK(mem.last_result == 1 && mem.bot_flags[5] == 0x0102 && !strcmp(mem.tag, "ABCD") && mem.romance);
        mem.bot_flags[5] = 0x0103;
        ot_mem_store(&o, &mem);
        CHECK(o.bot[5].flags == 0x0103);
        ot_clear();
        ffc_init(&c, 7, 2);
        CHECK(!strcmp(ffc_who_name(1), "REEF") && !strcmp(ffc_who_name(2), "KILN") && ffc_persona(1) == 1);
    }
    ot_clear();
    CHECK(ffa_team_cap_get() == -1 && !strcmp(ffa_name(1), "REEF") && !strcmp(ffa_name(2), "KILN") && !strcmp(ffa_name(3), "QUILL") && ffa_argb(3) == 0xfff0f0f0u && !strcmp(ffa_name(0), "YOU"));
    if (failures) { printf("outpost_run_test: %d failures\n", failures); return 1; }
    printf("outpost_run_test: ok\n");
    return 0;
}
