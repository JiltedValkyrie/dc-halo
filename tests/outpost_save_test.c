/* Host test of src/outpost_save.h (OUTPOST O1): the HALOPOST file round trip, the clamps and the ops_ API.
 * gcc -std=c11 -Wall -Wextra -Werror -I src tests/outpost_save_test.c src/outpost_vmu.c */
#include <stdio.h>
#include "outpost_save.h"
#include "outpost_profile.h"

static int failures;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)

int main(void) {
    CHECK(OPS_HEADER_BYTES + OPS_BODY_BYTES <= OPS_FILE_BYTES && 128 + OPS_FILE_BYTES == 1024);   /* two VMU blocks with the package header */
    ops_t o;
    ops_default(&o);
    CHECK(o.bot[0].state == OPS_BOT_RECRUITED && o.slot[0] == 0 && o.slot[1] == OPS_SLOT_NONE && (o.flags & OPS_F_ROMANCE));
    CHECK(ops_mission_difficulty(&o) == FF_DIFF_NORMAL);   /* MISSION DIFFICULTY: a new file is NORMAL */
    CHECK(ops_recruited(&o) == 1 && !strcmp(o.tag, "SPC") && ops_base_open(&o) == 0);

    /* round trip */
    o.tag[0] = 'A'; o.tag[1] = '7'; o.tag[2] = 'Z';
    o.gender = OPS_GENDER_FEMALE; o.colour = 77; o.interests = 0x0111; o.flags |= OPS_F_PROFILE;
    for (int i = 0; i < OPS_BACKSTORY; i++) o.backstory[i] = (uint8_t)(i + 1);
    CHECK(ops_contract_clear(&o, 0, OPS_SIDES - 1) == 1 && ops_contract_clear(&o, 0, OPS_SIDES - 1) == 0);
    CHECK(ops_contract_clear(&o, 2, 1) == 1 && ops_base_open(&o) && ops_arenas_cleared(&o) == 2);
    CHECK(ops_contract_clear(&o, OPS_ARENAS, 0) == 0 && ops_contract_clear(&o, 0, OPS_SIDES) == 0);
    ops_note_wave(&o, 3, 7); ops_note_wave(&o, 3, 4);
    ops_add_supply(&o, 1234); ops_add_earned(&o, 777); o.medals = 9; o.tier = OPS_TIER_MARK_V; o.seed = 200; o.runs = 12; o.wins = 3;
    o.last_arena = 5; o.last_side = 2; o.last_result = OPS_RESULT_CLEARED;
    o.base[OPS_FAC_MED_BAY] = 2; o.base[OPS_FAC_RANGE] = 3; o.armoury_pick = 2;
    ops_set_mission_difficulty(&o, FF_DIFF_LEGENDARY);
    CHECK(ops_bot_unlock(&o, 5) == 1 && ops_bot_unlock(&o, 5) == 0 && ops_bot_recruit(&o, 5) == 1 && ops_bot_recruit(&o, 6) == 0);
    CHECK(ops_slot_assign(&o, 2, 5) == 1 && ops_slot_assign(&o, 1, 5) == 1 && o.slot[1] == 5 && o.slot[2] == OPS_SLOT_NONE && ops_slot_of(&o, 5) == 1);
    CHECK(ops_slot_assign(&o, 2, 6) == 0 && ops_slot_assign(&o, 3, 5) == 0);   /* a locked bot, a bad slot */
    ops_affinity_add(&o, 5, 50); CHECK(o.bot[5].affinity == 50 && ops_affinity_tier(&o, 5) == 2);
    ops_affinity_add(&o, 5, 200); CHECK(o.bot[5].affinity == 100 && ops_affinity_tier(&o, 5) == 4);
    ops_affinity_add(&o, 5, -500); CHECK(o.bot[5].affinity == 0);
    o.bot[5].runs = 4; ops_bot_flag_set(&o, 5, 15); ops_bot_flag_set(&o, 5, 16); CHECK(ops_bot_flag(&o, 5, 15) && !ops_bot_flag(&o, 5, 16) && o.bot[5].flags == 0x8000);
    ops_global_flag_set(&o, 3); ops_global_flag_set(&o, 63); ops_global_flag_set(&o, 64);
    CHECK(ops_global_flag(&o, 3) && ops_global_flag(&o, 63) && !ops_global_flag(&o, 64) && !ops_global_flag(&o, 4) && o.global_hi == 0x80000000u);
    o.walkin[2].name = 40; o.walkin[2].archetype = 5; o.walkin[2].affinity = 30; o.walkin[2].flags = 1;

    uint8_t file[OPS_FILE_BYTES];
    CHECK(ops_pack(&o, file) == OPS_FILE_BYTES);
    CHECK(!memcmp(file, "HPST", 4) && file[4] == OPS_VERSION);
    for (int i = OPS_HEADER_BYTES + OPS_USED_BYTES; i < OPS_FILE_BYTES; i++) if (file[i]) { CHECK(0); break; }   /* the reserved tail is zero */
    for (int i = OPS_HEADER_BYTES + OPS_BODY_BYTES; i < OPS_HEADER_BYTES + OPS_CHAIN_OFF; i++) if (file[i]) { CHECK(0); break; }   /* 272..399: the share code's slots, zero here */
    ops_t r;
    CHECK(ops_unpack(&r, file, OPS_FILE_BYTES) == 0);
    CHECK(!memcmp(&r, &o, sizeof(r)));
    CHECK(!strcmp(r.tag, "A7Z") && r.colour == 77 && r.interests == 0x0111 && r.contracts == o.contracts && r.best_wave[3] == 7 && r.supply == 1234 && r.earned == 777);
    CHECK(r.slot[1] == 5 && r.walkin[2].name == 40 && r.base[OPS_FAC_RANGE] == 3 && r.last_arena == 5 && r.bot[5].flags == 0x8000);

    CHECK(r.armoury_pick == 2);   /* the BASE page's ARMOURY choice, in the profile's old pad byte */
    CHECK(file[OPS_HEADER_BYTES + 14] == FF_DIFF_LEGENDARY + 1 && ops_mission_difficulty(&r) == FF_DIFF_LEGENDARY && file[OPS_HEADER_BYTES + 15] == 0);   /* MISSION DIFFICULTY: body byte 14 is level + 1, byte 15 stays pad */
    for (unsigned lv = 0; lv < FF_DIFFS; lv++) {   /* every level round trips */
        ops_set_mission_difficulty(&o, lv);
        CHECK(ops_pack(&o, file) == OPS_FILE_BYTES && ops_unpack(&r, file, OPS_FILE_BYTES) == 0 && ops_mission_difficulty(&r) == lv && file[OPS_HEADER_BYTES + 14] == lv + 1u);
    }
    {   /* a file from before (byte 14 a zero pad) and a bad value both read NORMAL; nothing else moves (no version step, used stays 272) */
        uint8_t old[OPS_FILE_BYTES];
        ops_set_mission_difficulty(&o, FF_DIFF_EASY);
        CHECK(ops_pack(&o, old) == OPS_FILE_BYTES && ops_get16(old + 6) == OPS_USED_BYTES && OPS_BODY_BYTES == 272 && OPS_USED_BYTES == 539 && old[4] == OPS_VERSION);
        for (int v = 0; v < 2; v++) {
            old[OPS_HEADER_BYTES + 14] = v ? 9 : 0;
            ops_put32(old + 8, ops_crc(old + OPS_HEADER_BYTES, OPS_USED_BYTES));
            CHECK(ops_unpack(&r, old, OPS_FILE_BYTES) == 0 && r.mission_difficulty == FF_DIFF_NORMAL && r.armoury_pick == 2 && !strcmp(r.tag, "A7Z"));
        }
        ops_set_mission_difficulty(&o, 99); CHECK(ops_mission_difficulty(&o) == FF_DIFF_NORMAL);
        ops_set_mission_difficulty(&o, FF_DIFF_LEGENDARY);
        CHECK(ops_pack(&o, file) == OPS_FILE_BYTES);   /* the file the checks below edit */
    }
    /* a bad file reads as the default */
    uint8_t bad[OPS_FILE_BYTES];
    memcpy(bad, file, sizeof(bad)); bad[OPS_HEADER_BYTES + 20] ^= 1;
    CHECK(ops_unpack(&r, bad, OPS_FILE_BYTES) == -1 && r.bot[0].state == OPS_BOT_RECRUITED && r.contracts == 0);   /* crc */
    memcpy(bad, file, sizeof(bad)); bad[0] = 'X';
    CHECK(ops_unpack(&r, bad, OPS_FILE_BYTES) == -1);                                      /* magic */
    memcpy(bad, file, sizeof(bad)); bad[4] = 2;
    CHECK(ops_unpack(&r, bad, OPS_FILE_BYTES) == -1);                                      /* a later version */
    CHECK(ops_unpack(&r, file, OPS_HEADER_BYTES + OPS_BODY_BYTES - 1) == -1 && ops_unpack(&r, file, 0) == -1);   /* short */
    CHECK(ops_unpack(&r, file, OPS_HEADER_BYTES + OPS_USED_BYTES) == 0);                   /* the used part alone is enough */
    CHECK(ops_unpack(&r, file, OPS_HEADER_BYTES + OPS_USED_BYTES - 1) == -1);              /* a file that says it uses 539 and is shorter is bad */

    /* a hostile struct is clamped when it is packed and again when it is read */
    ops_t h;
    ops_default(&h);
    memcpy(h.tag, "a!z", 4); h.gender = 9; h.flags = 0xFF; h.interests = 0xFFFF; h.contracts = 0xFFFFFFFFu; h.supply = 0xFFFFFFFFu; h.earned = 0xFFFFFFFFu; h.tier = 9;
    h.last_arena = 99; h.last_side = 99; h.last_result = 99; for (int i = 0; i < OPS_FACILITIES; i++) h.base[i] = 200;
    h.slot[0] = 3; h.slot[1] = 0; h.slot[2] = 0; h.bot[3].state = 77; h.bot[7].affinity = 250; h.walkin[1].affinity = 99; h.walkin[1].archetype = 9; h.bot[0].state = OPS_BOT_LOCKED;
    h.backstory[2] = 200; h.armoury_pick = 9; h.mission_difficulty = 200;
    CHECK(ops_pack(&h, file) == OPS_FILE_BYTES && ops_unpack(&r, file, OPS_FILE_BYTES) == 0);
    CHECK(!strcmp(r.tag, "SPC") && r.gender == OPS_GENDER_MALE && r.flags == (OPS_F_ROMANCE | OPS_F_INTRO_SEEN | OPS_F_PROFILE) && ops_interest_count(&r) == OPS_INTEREST_PICKS);
    CHECK(r.contracts == (1u << OPS_CONTRACTS) - 1u && r.supply == OPS_SUPPLY_MAX && r.earned == OPS_EARNED_MAX && r.tier == OPS_TIER_VOLUNTEER);
    CHECK(r.last_arena == 0 && r.last_side == 0 && r.last_result == OPS_RESULT_NONE && r.base[0] == OPS_FACILITY_MAX && r.bot[7].affinity == 100 && r.walkin[1].affinity == 45 && r.walkin[1].archetype == 0);
    CHECK(r.bot[3].state == OPS_BOT_LOCKED && r.slot[0] == OPS_SLOT_NONE && r.slot[1] == 0 && r.slot[2] == OPS_SLOT_NONE);   /* a locked bot cannot hold a slot; a bot holds one slot; REEF is always recruited */
    CHECK(r.bot[0].state == OPS_BOT_RECRUITED && r.backstory[2] == 0 && r.armoury_pick == 0 && r.mission_difficulty == FF_DIFF_NORMAL);

    /* the MISSIONS chain (M3): the tail round trips; a 272 or 400 byte file loads with an empty chain; hostile values are clamped; a first clear is told once */
    {
        ops_t c; ops_default(&c);
        CHECK(ops_chain_clear(&c, 1, 1200, 3) == 1 && ops_chain_clear(&c, 1, 900, 4) == 0 && c.chain_best[0] == 1200 && c.chain_step[0] == 3);   /* the better score stays with its step */
        CHECK(ops_chain_clear(&c, 1, 5000, 5) == 0 && c.chain_best[0] == 5000 && c.chain_step[0] == 5);
        CHECK(ops_chain_clear(&c, 27, 77, 0) == 1 && ops_chain_clear(&c, 0, 1, 1) == 0 && ops_chain_clear(&c, 28, 1, 1) == 0);
        CHECK(ops_chain_done(&c, 1) && ops_chain_done(&c, 27) && !ops_chain_done(&c, 2) && !ops_chain_done(&c, 0) && !ops_chain_done(&c, 28) && c.chain == (1u | 1u << 26));
        CHECK(ops_chain_clear(&c, 14, 4000000000u, 99) == 1 && c.chain_best[13] == OPS_CHAIN_SCORE_MAX && c.chain_step[13] == 3);
        uint8_t f2[OPS_FILE_BYTES];
        ops_t g;
        CHECK(ops_pack(&c, f2) == OPS_FILE_BYTES && ops_unpack(&g, f2, OPS_FILE_BYTES) == 0);
        CHECK(g.chain == c.chain && g.chain_best[0] == 5000 && g.chain_step[0] == 5 && g.chain_best[26] == 77 && g.chain_step[26] == 0 && g.chain_best[13] == OPS_CHAIN_SCORE_MAX);
        CHECK(ops_get16(f2 + 6) == 539 && f2[OPS_HEADER_BYTES + OPS_CHAIN_OFF] == (uint8_t)c.chain);
        for (int used = OPS_BODY_BYTES; used <= OPS_CHAIN_OFF; used += OPS_CHAIN_OFF - OPS_BODY_BYTES) {   /* a 272 byte file (before the chain) and a 400 byte one (the share code's block, no chain) */
            uint8_t old[OPS_FILE_BYTES];
            memcpy(old, f2, sizeof(old));
            memset(old + OPS_HEADER_BYTES + used, 0, OPS_FILE_BYTES - OPS_HEADER_BYTES - used);
            ops_put16(old + 6, (uint16_t)used);
            ops_put32(old + 8, ops_crc(old + OPS_HEADER_BYTES, (unsigned)used));
            CHECK(ops_unpack(&g, old, OPS_FILE_BYTES) == 0 && g.chain == 0 && g.chain_best[0] == 0 && g.chain_best[26] == 0 && !strcmp(g.tag, c.tag));
        }
        ops_t hc; ops_default(&hc);
        hc.chain = 0xFFFFFFFFu; for (int i = 0; i < OPS_CHAIN; i++) { hc.chain_best[i] = 0xFFFFFFFFu; hc.chain_step[i] = 200; }
        CHECK(ops_pack(&hc, f2) == OPS_FILE_BYTES && ops_unpack(&g, f2, OPS_FILE_BYTES) == 0 && g.chain == (1u << OPS_CHAIN) - 1u && g.chain_best[5] == OPS_CHAIN_SCORE_MAX && g.chain_step[5] == 3);
        { ops_t d0; ops_default(&d0); CHECK(d0.chain == 0 && d0.chain_best[3] == 0 && d0.chain_step[3] == 0); }
    }

    /* supply and earned saturate; spending needs the balance */
    ops_default(&o);
    ops_add_supply(&o, OPS_SUPPLY_MAX); ops_add_supply(&o, 5); CHECK(o.supply == OPS_SUPPLY_MAX);
    CHECK(ops_spend_supply(&o, OPS_SUPPLY_MAX + 1u) == 0 && o.supply == OPS_SUPPLY_MAX && ops_spend_supply(&o, 99000) == 1 && o.supply == 999);
    ops_add_earned(&o, OPS_EARNED_MAX); ops_add_earned(&o, 1); CHECK(o.earned == OPS_EARNED_MAX);

    /* interests: three at most */
    ops_default(&o);
    CHECK(ops_interest_toggle(&o, 0) && ops_interest_toggle(&o, 5) && ops_interest_toggle(&o, 15) && !ops_interest_toggle(&o, 7) && !ops_interest_toggle(&o, 16));
    CHECK(ops_interest_toggle(&o, 5) == 1 && ops_interest_count(&o) == 2 && ops_interest_toggle(&o, 7) == 1);
    CHECK(ops_affinity_tier_of(19) == 0 && ops_affinity_tier_of(20) == 1 && ops_affinity_tier_of(45) == 2 && ops_affinity_tier_of(70) == 3 && ops_affinity_tier_of(90) == 4);
    ops_t t2 = o; t2.tag[0] = 'Q'; CHECK(ops_tag_seed(&t2) != ops_tag_seed(&o));

    /* the profile: the tag letters step A-Z then 0-9 and wrap; the colour circle gives distinct strong colours; every choice has text */
    CHECK(opp_tag_step('A', 1) == 'B' && opp_tag_step('Z', 1) == '0' && opp_tag_step('9', 1) == 'A' && opp_tag_step('A', -1) == '9' && opp_tag_step('0', -1) == 'Z' && opp_tag_step('?', 1) == 'B');
    for (int c = 0; c < 256; c++) { const uint32_t a = opp_colour_argb((unsigned)c); CHECK((a >> 24) == 0xff && ((a >> 16 & 255) | (a >> 8 & 255) | (a & 255)) != 0); }
    CHECK(opp_colour_argb(0) != opp_colour_argb(85) && opp_colour_argb(85) != opp_colour_argb(170) && opp_colour_argb(0) == opp_colour_argb(256));
    for (int f = 0; f < OPP_FIELDS; f++) {
        CHECK(opp_field_names[f] && opp_field_notes[f]);
        for (int c = 0; c < OPS_BACKSTORY_CHOICES; c++) { CHECK(opp_choices[f][c] && strlen(opp_choices[f][c]) <= 30); for (int d = 0; d < c; d++) CHECK(strcmp(opp_choices[f][c], opp_choices[f][d]) != 0); }
    }
    for (int i = 0; i < OPS_INTEREST_BITS; i++) CHECK(opp_interest_names[i] && strlen(opp_interest_names[i]) <= 16);
    CHECK(OPP_FIELDS == OPS_BACKSTORY && OPX_BACKSTORY == OPS_BACKSTORY && OPX_B_OPTIONS == OPS_BACKSTORY_CHOICES && OPX_INTERESTS == OPS_INTEREST_BITS);

    /* no card on the host: the load gives the default and the store reports -1 */
    CHECK(outpost_load() == -1 && outpost.bot[0].state == OPS_BOT_RECRUITED && outpost_store() == -1);
    if (failures) { printf("outpost_save_test: %d failures\n", failures); return 1; }
    printf("outpost_save_test: ok\n");
    return 0;
}
