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
    o.tag[0] = 'A'; o.tag[1] = '7'; o.tag[2] = 'Z'; o.tag[3] = '4';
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
    for (int i = OPS_HEADER_BYTES + OPS_BODY_BYTES; i < OPS_HEADER_BYTES + OPS_CHAIN_OFF; i++) if (file[i]) { CHECK(0); break; }   /* 272..399: the import slots, zero here because this ops_t holds no import */
    ops_t r;
    CHECK(ops_unpack(&r, file, OPS_FILE_BYTES) == 0);
    CHECK(!memcmp(&r, &o, sizeof(r)));
    CHECK(!strcmp(r.tag, "A7Z4") && r.colour == 77 && r.interests == 0x0111 && r.contracts == o.contracts && r.best_wave[3] == 7 && r.supply == 1234 && r.earned == 777);
    CHECK(r.slot[1] == 5 && r.walkin[2].name == 40 && r.base[OPS_FAC_RANGE] == 3 && r.last_arena == 5 && r.bot[5].flags == 0x8000);

    CHECK(r.armoury_pick == 2);   /* the BASE page's ARMOURY choice, in the profile's old pad byte */
    CHECK(file[OPS_HEADER_BYTES + 14] == FF_DIFF_LEGENDARY + 1 && ops_mission_difficulty(&r) == FF_DIFF_LEGENDARY && file[OPS_HEADER_BYTES + 15] == '4');   /* MISSION DIFFICULTY: body byte 14 is level + 1; byte 15 is the tag's 4th character */
    for (unsigned lv = 0; lv < FF_DIFFS; lv++) {   /* every level round trips */
        ops_set_mission_difficulty(&o, lv);
        CHECK(ops_pack(&o, file) == OPS_FILE_BYTES && ops_unpack(&r, file, OPS_FILE_BYTES) == 0 && ops_mission_difficulty(&r) == lv && file[OPS_HEADER_BYTES + 14] == lv + 1u);
    }
    {   /* a file from before (byte 14 a zero pad) and a bad value both read NORMAL; nothing else moves (no version step, used stays 272) */
        uint8_t old[OPS_FILE_BYTES];
        ops_set_mission_difficulty(&o, FF_DIFF_EASY);
        CHECK(ops_pack(&o, old) == OPS_FILE_BYTES && ops_get16(old + 6) == OPS_USED_BYTES && OPS_BODY_BYTES == 272 && OPS_USED_BYTES == 552 && old[4] == OPS_VERSION);
        for (int v = 0; v < 2; v++) {
            old[OPS_HEADER_BYTES + 14] = v ? 9 : 0;
            ops_put32(old + 8, ops_crc(old + OPS_HEADER_BYTES, OPS_USED_BYTES));
            CHECK(ops_unpack(&r, old, OPS_FILE_BYTES) == 0 && r.mission_difficulty == FF_DIFF_NORMAL && r.armoury_pick == 2 && !strcmp(r.tag, "A7Z4"));
        }
        {   /* a 3 character file (byte 15 a 0, the callsign ends after the third): the tag reads A7Z, and the file is still good */
            old[OPS_HEADER_BYTES + 14] = FF_DIFF_EASY + 1;
            old[OPS_HEADER_BYTES + 15] = 0;
            ops_put32(old + 8, ops_crc(old + OPS_HEADER_BYTES, OPS_USED_BYTES));
            CHECK(ops_unpack(&r, old, OPS_FILE_BYTES) == 0 && !strcmp(r.tag, "A7Z") && r.colour == 77 && ops_mission_difficulty(&r) == FF_DIFF_EASY);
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
    CHECK(ops_unpack(&r, file, OPS_HEADER_BYTES + OPS_USED_BYTES - 1) == -1);              /* a file that says it uses 548 and is shorter is bad */

    /* a hostile struct is clamped when it is packed and again when it is read */
    ops_t h;
    ops_default(&h);
    memcpy(h.tag, "a!z", 4); h.gender = 9; h.flags = 0xFF; h.interests = 0xFFFF; h.contracts = 0xFFFFFFFFu; h.supply = 0xFFFFFFFFu; h.earned = 0xFFFFFFFFu; h.tier = 9;
    h.last_arena = 99; h.last_side = 99; h.last_result = 99; for (int i = 0; i < OPS_FACILITIES; i++) h.base[i] = 200;
    h.slot[0] = 3; h.slot[1] = 0; h.slot[2] = 0; h.bot[3].state = 77; h.bot[7].affinity = 250; h.walkin[1].affinity = 99; h.walkin[1].archetype = 9; h.bot[0].state = OPS_BOT_LOCKED;
    h.backstory[2] = 200; h.armoury_pick = 9; h.mission_difficulty = 200;
    CHECK(ops_pack(&h, file) == OPS_FILE_BYTES && ops_unpack(&r, file, OPS_FILE_BYTES) == 0);
    CHECK(!strcmp(r.tag, "S") && r.gender == OPS_GENDER_MALE && r.flags == (OPS_F_ROMANCE | OPS_F_INTRO_SEEN | OPS_F_PROFILE | OPS_F_CREATED) && ops_interest_count(&r) == OPS_INTEREST_PICKS);
    CHECK(r.contracts == (1u << OPS_CONTRACTS) - 1u && r.supply == OPS_SUPPLY_MAX && r.earned == OPS_EARNED_MAX && r.tier == OPS_TIER_VOLUNTEER);
    CHECK(r.last_arena == 0 && r.last_side == 0 && r.last_result == OPS_RESULT_NONE && r.base[0] == OPS_FACILITY_MAX && r.bot[7].affinity == 100 && r.walkin[1].affinity == OAF_WALKIN_MAX && OAF_WALKIN_MAX == 69 && r.walkin[1].archetype == 0);   /* a walk-in stops at TRUSTED = the commit cap 69 (it was a literal 45) */
    CHECK(r.bot[3].state == OPS_BOT_LOCKED && r.slot[0] == OPS_SLOT_NONE && r.slot[1] == 0 && r.slot[2] == OPS_SLOT_NONE);   /* a locked bot cannot hold a slot; a bot holds one slot; REEF is always recruited */
    CHECK(r.bot[0].state == OPS_BOT_RECRUITED && r.backstory[2] == 0 && r.armoury_pick == 0 && r.mission_difficulty == FF_DIFF_NORMAL);
    {   /* a walk-in between the old cap 45 and the new 69 is kept; one above 69 stops at 69 */
        ops_t w; ops_default(&w);
        w.walkin[0].flags = 1; w.walkin[0].affinity = 46; w.walkin[1].flags = 1; w.walkin[1].affinity = 69; w.walkin[2].flags = 1; w.walkin[2].affinity = 70; w.walkin[3].affinity = 45;
        ops_sanitize(&w);
        CHECK(w.walkin[0].affinity == 46 && w.walkin[1].affinity == 69 && w.walkin[2].affinity == 69 && w.walkin[3].affinity == 45);
    }

    /* the MISSIONS chain (M3): the tail round trips; a 272 or 400 byte file loads with an empty chain; hostile values are clamped; a first clear is told once */
    {
        ops_t c; ops_default(&c);
        { unsigned is; char it[4] = { 'Z', 'Q', 0, 0 }; CHECK(ops_import_add(&c, it, OPS_GENDER_FEMALE, 3, OPS_TIER_MARK_V, 0x0003u, &is) == OPS_IMPORT_OK && is == 0); c.import[0].runs = 7; c.import[0].topics = 0x1234; c.import[0].affinity = 40; }
        CHECK(ops_chain_clear(&c, 1, 1200, 3) == 1 && ops_chain_clear(&c, 1, 900, 4) == 0 && c.chain_best[0] == 1200 && c.chain_step[0] == 3);   /* the better score stays with its step */
        CHECK(ops_chain_clear(&c, 1, 5000, 5) == 0 && c.chain_best[0] == 5000 && c.chain_step[0] == 5);
        CHECK(ops_chain_clear(&c, 27, 77, 0) == 1 && ops_chain_clear(&c, 0, 1, 1) == 0 && ops_chain_clear(&c, 28, 1, 1) == 0);
        CHECK(ops_chain_done(&c, 1) && ops_chain_done(&c, 27) && !ops_chain_done(&c, 2) && !ops_chain_done(&c, 0) && !ops_chain_done(&c, 28) && c.chain == (1u | 1u << 26));
        CHECK(ops_chain_clear(&c, 14, 4000000000u, 99) == 1 && c.chain_best[13] == OPS_CHAIN_SCORE_MAX && c.chain_step[13] == 3);
        uint8_t f2[OPS_FILE_BYTES];
        ops_t g;
        CHECK(ops_pack(&c, f2) == OPS_FILE_BYTES && ops_unpack(&g, f2, OPS_FILE_BYTES) == 0);
        CHECK(g.chain == c.chain && g.chain_best[0] == 5000 && g.chain_step[0] == 5 && g.chain_best[26] == 77 && g.chain_step[26] == 0 && g.chain_best[13] == OPS_CHAIN_SCORE_MAX);
        CHECK(ops_get16(f2 + 6) == OPS_USED_BYTES && f2[OPS_HEADER_BYTES + OPS_CHAIN_OFF] == (uint8_t)c.chain);
        for (int used = OPS_BODY_BYTES; used <= OPS_CHAIN_OFF; used += OPS_CHAIN_OFF - OPS_BODY_BYTES) {   /* a 272 byte file (before the chain) and a 400 byte one (the share code's block, no chain) */
            uint8_t old[OPS_FILE_BYTES];
            memcpy(old, f2, sizeof(old));
            memset(old + OPS_HEADER_BYTES + used, 0, OPS_FILE_BYTES - OPS_HEADER_BYTES - used);
            ops_put16(old + 6, (uint16_t)used);
            ops_put32(old + 8, ops_crc(old + OPS_HEADER_BYTES, (unsigned)used));
            CHECK(ops_unpack(&g, old, OPS_FILE_BYTES) == 0 && g.chain == 0 && g.chain_best[0] == 0 && g.chain_best[26] == 0 && !strcmp(g.tag, c.tag));
            if (used == OPS_BODY_BYTES) CHECK(ops_import_count(&g) == 0);   /* a 272 byte file: no import slots */
            else CHECK(ops_import_count(&g) == 1 && !memcmp(&g.import[0], &c.import[0], sizeof(g.import[0])) && g.import[0].runs == 7 && g.import[0].affinity == 40);   /* a 400 byte file: the slots, no chain */
        }
        {   /* a 539 byte file whose block is all zero loads with no imports */
            ops_t z; uint8_t fz[OPS_FILE_BYTES];
            ops_default(&z);
            CHECK(ops_pack(&z, fz) == OPS_FILE_BYTES && ops_unpack(&g, fz, OPS_FILE_BYTES) == 0 && ops_import_count(&g) == 0 && !memcmp(&g, &z, sizeof(g)));
        }
        ops_t hc; ops_default(&hc);
        hc.chain = 0xFFFFFFFFu; for (int i = 0; i < OPS_CHAIN; i++) { hc.chain_best[i] = 0xFFFFFFFFu; hc.chain_step[i] = 200; }
        CHECK(ops_pack(&hc, f2) == OPS_FILE_BYTES && ops_unpack(&g, f2, OPS_FILE_BYTES) == 0 && g.chain == (1u << OPS_CHAIN) - 1u && g.chain_best[5] == OPS_CHAIN_SCORE_MAX && g.chain_step[5] == 3);
        { ops_t d0; ops_default(&d0); CHECK(d0.chain == 0 && d0.chain_best[3] == 0 && d0.chain_step[3] == 0); }
        {   /* the FIELD OPS training store (540..547) round trips; a file that stops at 539 (the chain's end, before the store) reads with none */
            ops_t t; uint8_t ft[OPS_FILE_BYTES];
            ops_default(&t);
            t.train.level[0] = 7; t.train.level[4] = 3; t.train.xp = 1234; t.train.day = 4321; t.train.counter = 200; t.train.merged = 1;
            CHECK(ops_pack(&t, ft) == OPS_FILE_BYTES && ops_unpack(&g, ft, OPS_FILE_BYTES) == 0);
            CHECK(g.train.level[0] == 7 && g.train.level[1] == 0 && g.train.level[4] == 3 && g.train.xp == 1234 && g.train.day == 4321 && g.train.counter == 200 && g.train.merged == 1);
            memset(ft + OPS_HEADER_BYTES + OPS_CHAIN_END, 0, OPS_FILE_BYTES - OPS_HEADER_BYTES - OPS_CHAIN_END);
            ops_put16(ft + 6, OPS_CHAIN_END);
            ops_put32(ft + 8, ops_crc(ft + OPS_HEADER_BYTES, OPS_CHAIN_END));
            CHECK(ops_unpack(&g, ft, OPS_FILE_BYTES) == 0 && g.train.merged == 0 && g.train.xp == 0 && g.train.level[0] == 0 && g.chain == t.chain);
        }
    }

    /* the 8 import slots (the share code's FRIEND ID kept as a recruit) */
    {
        char t[4];
        uint8_t fi[OPS_FILE_BYTES];
        ops_t a, b;
        CHECK(sizeof(ops_import_t) == OPS_IMPORT_BYTES && OPS_IMPORT_OFF == 272 && OPS_IMPORT_OFF + OPS_IMPORTS * OPS_IMPORT_BYTES == OPS_CHAIN_OFF);
        CHECK(OPS_ID_IMPORT0 == OPS_ROSTER && OPS_ID_IMPORT0 == 21 && OPS_ID_WALKIN0 == 29 && OPS_IDS == 37 && OPS_COUNTERS == 36);
        CHECK(!ops_id_is_import(20) && ops_id_is_import(21) && ops_id_is_import(28) && !ops_id_is_import(29) && !ops_id_is_import(255));

        /* (a) all 8 slots round trip, the whole ops_t is equal (no padding), every field sits at 272 + 16 * i + its offset */
        static const char *const tags[OPS_IMPORTS] = { "XK7Q", "XK7Q", "AB1", "K-9", "Q", "R2D2", "T-1", "N0V4" };
        ops_default(&a);
        for (int i = 0; i < OPS_IMPORTS; i++) {
            ops_import_t *m = &a.import[i];
            memset(m, 0, sizeof(*m));
            m->flags = 1; memcpy(m->tag, tags[i], strlen(tags[i])); m->counter = (uint8_t)(i == 1 ? 3 : i); m->gender = (uint8_t)(i & 1); m->swatch = (uint8_t)i; m->tier = (uint8_t)(i % 3);
            m->interests = (uint16_t)(0x0101u << (i % 7)); m->affinity = (uint8_t)(i * 9); m->runs = (uint16_t)(1000 + i); m->topics = (uint16_t)(0xA000u + i);
        }
        CHECK(ops_import_count(&a) == OPS_IMPORTS && ops_pack(&a, fi) == OPS_FILE_BYTES && ops_unpack(&b, fi, OPS_FILE_BYTES) == 0);
        CHECK(!memcmp(&a, &b, sizeof(a)));
        for (int i = 0; i < OPS_IMPORTS; i++) {
            const uint8_t *m = fi + OPS_HEADER_BYTES + 272 + 16 * i;
            CHECK(m[0] == 1 && !memcmp(m + 1, a.import[i].tag, 4) && m[5] == a.import[i].counter && m[6] == a.import[i].gender && m[7] == a.import[i].swatch && m[8] == a.import[i].tier);
            CHECK(ops_get16(m + 9) == a.import[i].interests && m[11] == a.import[i].affinity && ops_get16(m + 12) == a.import[i].runs && ops_get16(m + 14) == a.import[i].topics);
        }
        CHECK(fi[OPS_HEADER_BYTES + 272 + 1] == 'X' && fi[OPS_HEADER_BYTES + 272 + 16 + 4] == 'Q' && fi[OPS_HEADER_BYTES + 272 + 16 * 2 + 4] == 0);   /* the tag cells are bytes 1..4 */
        /* (h) the version does not move; the used size is 552 since #51 (the Legendary mask at 548..551); the tail after it is zero */
        CHECK(fi[4] == 1 && OPS_VERSION == 1 && ops_get16(fi + 6) == 552 && OPS_USED_BYTES == 552);
        for (int i = OPS_HEADER_BYTES + OPS_USED_BYTES; i < OPS_FILE_BYTES; i++) if (fi[i]) { CHECK(0); break; }
        /* the 9 names built from tag + counter: counter 0 none, 1..10 '0'..'9', 11..36 'A'..'Z' */
        {
            char nm[8]; ops_import_t m; memset(&m, 0, sizeof(m)); memcpy(m.tag, "XK7Q", 4);
            ops_import_name(&m, nm); CHECK(!strcmp(nm, "XK7Q-B"));
            m.counter = 1; ops_import_name(&m, nm); CHECK(!strcmp(nm, "XK7Q-B0"));
            m.counter = 10; ops_import_name(&m, nm); CHECK(!strcmp(nm, "XK7Q-B9"));
            m.counter = 11; ops_import_name(&m, nm); CHECK(!strcmp(nm, "XK7Q-BA"));
            m.counter = 36; ops_import_name(&m, nm); CHECK(!strcmp(nm, "XK7Q-BZ"));
            memset(m.tag, 0, 4); memcpy(m.tag, "A-", 2); m.counter = 2; ops_import_name(&m, nm); CHECK(!strcmp(nm, "A--B1"));
            memset(m.tag, 0, 4); m.tag[0] = 'Q'; m.counter = 0; ops_import_name(&m, nm); CHECK(!strcmp(nm, "Q-B"));
        }

        /* (d) the counter rule: none, then 0, 1 ...; a freed counter is reused lowest first while the others keep theirs */
        {
            ops_t c; unsigned s0 = 99, s1 = 99, s2 = 99, s3 = 99; char nm[8];
            ops_default(&c);
            memcpy(t, "XK7Q", 4);
            CHECK(ops_import_add(&c, t, 0, 0, 1, 0x0001u, &s0) == OPS_IMPORT_OK && s0 == 0 && c.import[0].counter == 0 && c.import[0].affinity == 0 && c.import[0].runs == 0 && c.import[0].topics == 0);
            CHECK(ops_import_add(&c, t, 0, 0, 1, 0x0002u, &s1) == OPS_IMPORT_OK && s1 == 1 && c.import[1].counter == 1);
            CHECK(ops_import_add(&c, t, 0, 0, 1, 0x0004u, &s2) == OPS_IMPORT_OK && s2 == 2 && c.import[2].counter == 2);
            ops_import_name(&c.import[0], nm); CHECK(!strcmp(nm, "XK7Q-B"));
            ops_import_name(&c.import[1], nm); CHECK(!strcmp(nm, "XK7Q-B0"));
            ops_import_name(&c.import[2], nm); CHECK(!strcmp(nm, "XK7Q-B1"));
            CHECK(ops_import_counter_used(&c, t, 0) && ops_import_counter_used(&c, t, 1) && !ops_import_counter_used(&c, t, 3));
            c.import[1].affinity = 33;
            ops_import_remove(&c, 1);
            CHECK(ops_import_count(&c) == 2 && !ops_import_counter_used(&c, t, 1) && c.import[0].counter == 0 && c.import[2].counter == 2 && c.import[1].flags == 0 && c.import[1].affinity == 0);
            CHECK(ops_import_add(&c, t, 1, 2, 2, 0x0008u, &s3) == OPS_IMPORT_OK && s3 == 1 && c.import[1].counter == 1 && c.import[2].counter == 2 && c.import[1].affinity == 0);   /* the freed slot and counter come back, the new one is a stranger */
            ops_import_name(&c.import[1], nm); CHECK(!strcmp(nm, "XK7Q-B0"));
            CHECK(ops_import_next_counter(&c, t) == 3);
            memcpy(t, "ZZ", 3); t[3] = 0;
            CHECK(ops_import_next_counter(&c, t) == 0);   /* another TAG starts at none */
            ops_import_remove(&c, OPS_IMPORTS); ops_import_remove(&c, 99);   /* a bad slot is ignored */
            CHECK(ops_import_count(&c) == 3);
        }

        /* (e) the same payload is refused with the existing slot; another payload with the same TAG gets a new counter; the 9th is FULL and changes nothing; a bad value is BAD and changes nothing */
        {
            ops_t c; unsigned s = 99; ops_t before;
            ops_default(&c);
            memcpy(t, "AB", 3); t[3] = 0;
            CHECK(ops_import_add(&c, t, 1, 4, 2, 0x0030u, &s) == OPS_IMPORT_OK && s == 0);
            CHECK(ops_import_find(&c, t, 1, 4, 2, 0x0030u) == 0 && ops_import_find(&c, t, 0, 4, 2, 0x0030u) == -1 && ops_import_find(&c, t, 1, 5, 2, 0x0030u) == -1 && ops_import_find(&c, t, 1, 4, 1, 0x0030u) == -1 && ops_import_find(&c, t, 1, 4, 2, 0x0031u) == -1);
            before = c; s = 99;
            CHECK(ops_import_add(&c, t, 1, 4, 2, 0x0030u, &s) == OPS_IMPORT_DUPLICATE && s == 0 && !memcmp(&before, &c, sizeof(c)));
            CHECK(ops_import_add(&c, t, 0, 0, 2, 0x0030u, &s) == OPS_IMPORT_OK && s == 1 && c.import[1].counter == 1);   /* a different gender: a different code, a new counter */
            for (unsigned k = 2; k < OPS_IMPORTS; k++) CHECK(ops_import_add(&c, t, 0, k, 2, 0x0030u, &s) == OPS_IMPORT_OK && s == k);
            CHECK(ops_import_count(&c) == OPS_IMPORTS);
            before = c; s = 99;
            CHECK(ops_import_add(&c, t, 1, 7, 0, 0x0001u, &s) == OPS_IMPORT_FULL && s == 99 && !memcmp(&before, &c, sizeof(c)));
            CHECK(ops_import_add(&c, t, 1, 4, 2, 0x0030u, &s) == OPS_IMPORT_DUPLICATE && s == 0);   /* a duplicate is told even when full */
            char bt[4];
            memcpy(bt, "ANAL", 4); CHECK(ops_import_add(&c, bt, 0, 0, 0, 0, &s) == OPS_IMPORT_BAD);
            memcpy(bt, "REEF", 4); CHECK(ops_import_add(&c, bt, 0, 0, 0, 0, &s) == OPS_IMPORT_BAD);
            memcpy(bt, "F-AG", 4); CHECK(ops_import_add(&c, bt, 0, 0, 0, 0, &s) == OPS_IMPORT_BAD);
            memcpy(bt, "KILN", 4); CHECK(ops_import_add(&c, bt, 0, 0, 0, 0, &s) == OPS_IMPORT_BAD);   /* another reserved callsign (a hyphen cannot hide a 4 cell reserved word: it would be 3 letters) */
            memcpy(bt, "BUTT", 4); CHECK(ops_import_add(&c, bt, 0, 0, 0, 0, &s) == OPS_IMPORT_FULL);   /* a questionable word is allowed (full here, but not BAD) */
            memcpy(bt, "-ABC", 4); CHECK(ops_import_add(&c, bt, 0, 0, 0, 0, &s) == OPS_IMPORT_BAD);
            memcpy(bt, "A\0B\0", 4); CHECK(ops_import_add(&c, bt, 0, 0, 0, 0, &s) == OPS_IMPORT_BAD);   /* a letter after the end of the callsign */
            memcpy(bt, "ABCD", 4);
            CHECK(ops_import_add(&c, bt, 2, 0, 0, 0, &s) == OPS_IMPORT_BAD && ops_import_add(&c, bt, 0, 8, 0, 0, &s) == OPS_IMPORT_BAD && ops_import_add(&c, bt, 0, 0, 3, 0, &s) == OPS_IMPORT_BAD && ops_import_add(&c, bt, 0, 0, 0, 0x000Fu, &s) == OPS_IMPORT_BAD && ops_import_add(&c, bt, 0, 0, 0, 0x10000u, &s) == OPS_IMPORT_BAD);
            CHECK(!memcmp(&before, &c, sizeof(c)));
            ops_import_remove(&c, 5);
            CHECK(ops_import_add(&c, bt, 0, 0, 0, 0, &s) == OPS_IMPORT_OK && s == 5);   /* a created profile may have no interest: popcount 0 is fine */
            memcpy(bt, "BUTT", 4); CHECK(ops_import_add(&c, bt, 0, 0, 0, 0, &s) == OPS_IMPORT_FULL);
        }

        /* (f) a hand edited file is repaired on pack and on read */
        {
            ops_t h2, r2;
            ops_default(&h2);
            ops_import_t *m = h2.import;
            memset(m, 0, sizeof(h2.import));
            m[0].flags = 1; memcpy(m[0].tag, "ABCD", 4); m[0].counter = 5; m[0].affinity = 10; m[0].runs = 77; m[0].topics = 0x00F0;
            m[1].flags = 1; memcpy(m[1].tag, "ABCD", 4); m[1].counter = 5; m[1].gender = 1;                   /* a duplicate (tag, counter) */
            m[2].flags = 1; memcpy(m[2].tag, "WXYZ", 4); m[2].counter = 200;                                    /* counter out of range */
            m[3].flags = 1; memcpy(m[3].tag, "QQ1", 3); m[3].swatch = 9; m[3].tier = 9; m[3].gender = 9; m[3].interests = 0xFFFF; m[3].affinity = 250;
            m[4].flags = 1; memcpy(m[4].tag, "ANAL", 4); m[4].affinity = 20;                                   /* banned */
            m[5].flags = 1; memcpy(m[5].tag, "REEF", 4);                                                         /* reserved */
            m[6].flags = 1; m[6].tag[0] = 'A'; m[6].tag[1] = 'B'; m[6].tag[2] = 1; m[6].tag[3] = 'D';          /* a bad cell ends the TAG, the rest is dropped */
            m[7].flags = 0xFF; m[7].tag[0] = 'Z'; m[7].affinity = 69;                                            /* flags keep bit 0 only */
            CHECK(ops_pack(&h2, fi) == OPS_FILE_BYTES && ops_unpack(&r2, fi, OPS_FILE_BYTES) == 0);
            { ops_t s2 = h2; ops_sanitize(&s2); CHECK(!memcmp(&s2, &r2, sizeof(r2))); }   /* the same repair either way */
            CHECK(r2.import[0].counter == 5 && !memcmp(r2.import[0].tag, "ABCD", 4) && r2.import[0].affinity == 10 && r2.import[0].runs == 77 && r2.import[0].topics == 0x00F0);
            CHECK(r2.import[1].flags == 1 && !memcmp(r2.import[1].tag, "ABCD", 4) && r2.import[1].counter == 0 && r2.import[1].gender == 1);   /* the later duplicate takes the lowest free counter (none) */
            CHECK(r2.import[2].counter == 0 && !memcmp(r2.import[2].tag, "WXYZ", 4));
            CHECK(r2.import[3].swatch == 0 && r2.import[3].tier == 0 && r2.import[3].gender == 0 && r2.import[3].affinity == OAF_WALKIN_MAX && r2.import[3].affinity == 69);
            { unsigned n = 0; for (int k = 0; k < OPS_INTEREST_BITS; k++) n += r2.import[3].interests >> k & 1u; CHECK(n == OPS_INTEREST_PICKS && (r2.import[3].interests & ~0xFFFFu) == 0); }
            CHECK(r2.import[4].flags == 0 && r2.import[5].flags == 0);
            { ops_import_t zero; memset(&zero, 0, sizeof(zero)); CHECK(!memcmp(&r2.import[4], &zero, sizeof(zero)) && !memcmp(&r2.import[5], &zero, sizeof(zero))); }   /* a cleared slot is all zero */
            CHECK(r2.import[6].flags == 1 && !memcmp(r2.import[6].tag, "AB\0\0", 4));
            CHECK(r2.import[7].flags == 1 && r2.import[7].affinity == 69 && !memcmp(r2.import[7].tag, "Z\0\0\0", 4));
            CHECK(ops_import_count(&r2) == 6);
            /* an unused slot with garbage is zeroed; a first cell that is no callsign character clears the slot */
            ops_default(&h2);
            h2.import[0].flags = 2; memcpy(h2.import[0].tag, "ZZ", 3); h2.import[0].affinity = 9; h2.import[0].counter = 4; h2.import[0].runs = 5;
            h2.import[1].flags = 1; memcpy(h2.import[1].tag, "-AB", 4);
            h2.import[2].flags = 1; memcpy(h2.import[2].tag, "ab", 3);
            ops_sanitize(&h2);
            { ops_import_t zero; memset(&zero, 0, sizeof(zero)); CHECK(!memcmp(&h2.import[0], &zero, sizeof(zero)) && !memcmp(&h2.import[1], &zero, sizeof(zero)) && !memcmp(&h2.import[2], &zero, sizeof(zero))); }
            /* three slots of one TAG all counter 0: none, 0, 1 */
            ops_default(&h2);
            for (int k = 0; k < 3; k++) { h2.import[k].flags = 1; memcpy(h2.import[k].tag, "XK7Q", 4); h2.import[k].interests = (uint16_t)(1u << k); }
            ops_sanitize(&h2);
            CHECK(h2.import[0].counter == 0 && h2.import[1].counter == 1 && h2.import[2].counter == 2);
        }

        /* (g) seats: an in-use import id survives, a free one, a walk-in id (29..36) and anything above is dropped; remove clears the seat; assign accepts an in-use import only */
        {
            ops_t c, r3; unsigned s = 0;
            ops_default(&c);
            memcpy(t, "XK7Q", 4);
            CHECK(ops_import_add(&c, t, 0, 0, 1, 0x0001u, &s) == OPS_IMPORT_OK && s == 0);
            memcpy(t, "AB", 3); t[3] = 0;
            CHECK(ops_import_add(&c, t, 1, 1, 2, 0x0002u, &s) == OPS_IMPORT_OK && s == 1);
            CHECK(ops_id_recruited(&c, 0) && !ops_id_recruited(&c, 1) && ops_id_recruited(&c, 21) && ops_id_recruited(&c, 22) && !ops_id_recruited(&c, 23) && !ops_id_recruited(&c, 29) && !ops_id_recruited(&c, 255));
            CHECK(ops_slot_assign(&c, 1, 21) == 1 && c.slot[1] == 21 && ops_slot_assign(&c, 2, 22) == 1 && c.slot[2] == 22 && ops_slot_of(&c, 22) == 2);
            CHECK(ops_slot_assign(&c, 0, 23) == 0 && ops_slot_assign(&c, 0, 29) == 0 && ops_slot_assign(&c, 0, 36) == 0 && ops_slot_assign(&c, 0, 37) == 0 && ops_slot_assign(&c, 0, 255) == 0 && c.slot[0] == 0);   /* a free import, walk-in ids, out of range */
            CHECK(ops_slot_assign(&c, 0, 21) == 1 && c.slot[0] == 21 && c.slot[1] == OPS_SLOT_NONE);   /* taken out of its other seat first */
            CHECK(ops_pack(&c, fi) == OPS_FILE_BYTES && ops_unpack(&r3, fi, OPS_FILE_BYTES) == 0 && !memcmp(&c, &r3, sizeof(c)) && r3.slot[0] == 21 && r3.slot[2] == 22 && fi[OPS_HEADER_BYTES + 56] == 21);
            ops_import_remove(&c, 0);
            CHECK(c.slot[0] == OPS_SLOT_NONE && c.slot[2] == 22 && ops_import_count(&c) == 1 && !ops_id_recruited(&c, 21));
            /* hand edited seats */
            ops_default(&c);
            c.slot[0] = 21; c.slot[1] = 29; c.slot[2] = 36;
            ops_sanitize(&c);
            CHECK(c.slot[0] == OPS_SLOT_NONE && c.slot[1] == OPS_SLOT_NONE && c.slot[2] == OPS_SLOT_NONE);   /* slot 21 is not in use */
            ops_default(&c);
            memcpy(t, "XK7Q", 4); CHECK(ops_import_add(&c, t, 0, 0, 1, 0, &s) == OPS_IMPORT_OK);
            c.slot[0] = 21; c.slot[1] = 21; c.slot[2] = 37;
            ops_sanitize(&c);
            CHECK(c.slot[0] == 21 && c.slot[1] == OPS_SLOT_NONE && c.slot[2] == OPS_SLOT_NONE);   /* in use survives once; 37 is dropped */
            c.slot[1] = 200; c.slot[2] = 30; ops_sanitize(&c);
            CHECK(c.slot[1] == OPS_SLOT_NONE && c.slot[2] == OPS_SLOT_NONE);
            /* a cleared (banned) import takes its seat with it */
            ops_default(&c);
            memcpy(c.import[0].tag, "ANAL", 4); c.import[0].flags = 1; c.slot[1] = 21;
            ops_sanitize(&c);
            CHECK(c.import[0].flags == 0 && c.slot[1] == OPS_SLOT_NONE);
            /* affinity by id: roster and import; anything else is 0 */
            ops_default(&c);
            c.bot[3].affinity = 50; c.bot[3].state = OPS_BOT_RECRUITED; c.bot[4].affinity = 95;
            memcpy(t, "XK7Q", 4); CHECK(ops_import_add(&c, t, 0, 0, 1, 0, &s) == OPS_IMPORT_OK);
            c.import[0].affinity = 46;
            CHECK(ops_id_affinity(&c, 3) == 50 && ops_id_affinity_tier(&c, 3) == 2 && ops_id_affinity(&c, 4) == 95 && ops_id_affinity_tier(&c, 4) == 4);
            CHECK(ops_id_affinity(&c, 21) == 46 && ops_id_affinity_tier(&c, 21) == 2 && ops_id_affinity(&c, 22) == 0 && ops_id_affinity_tier(&c, 22) == 0);
            c.import[0].affinity = 69; CHECK(ops_id_affinity_tier(&c, 21) == 2);   /* the cap 69 is TRUSTED, never CLOSE */
            CHECK(ops_id_affinity(&c, 29) == 0 && ops_id_affinity(&c, 36) == 0 && ops_id_affinity(&c, 255) == 0 && ops_id_affinity_tier(&c, 37) == 0);
            CHECK(ops_id_recruited(&c, 3) && !ops_id_recruited(&c, 5) && ops_id_recruited(&c, 21));
        }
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

    /* the profile: the tag cells step blank (after the first), A-Z, then 0-9, and wrap; the colour circle gives distinct strong colours; every choice has text */
    CHECK(opp_tag_step('A', 1, 3) == 'B' && opp_tag_step('Z', 1, 3) == '0' && opp_tag_step('9', 1, 3) == 0 && opp_tag_step(0, 1, 3) == 'A' && opp_tag_step('A', -1, 3) == 0 && opp_tag_step(0, -1, 3) == '9' && opp_tag_step('0', -1, 3) == 'Z');
    CHECK(opp_tag_step('9', 1, 1) == '-' && opp_tag_step('-', 1, 1) == 0 && opp_tag_step(0, -1, 2) == '-' && opp_tag_step('-', -1, 2) == '9' && opp_tag_step(0, 1, 2) == 'A');   /* a hyphen in the 2nd and 3rd cell */
    CHECK(opp_tag_step('9', 1, 0) == 'A' && opp_tag_step('A', -1, 0) == '9' && opp_tag_step(0, 1, 0) == 'A');   /* the first cell has no blank */
    CHECK(opp_tag_step('-', 1, 0) == 'A' && opp_tag_step('-', 1, 3) == 'A');   /* and no hyphen in the 1st or 4th */
    {   /* the callsign is a prefix: a blank ends it, a cell after a blank is locked, the first cell never blanks */
        char t[OPS_TAG_LEN] = { 'A', 'A', 'C', 'D' };
        opp_tag_edit(t, OPS_TAG_LEN, 1, -1);
        CHECK(t[0] == 'A' && !t[1] && !t[2] && !t[3]);
        opp_tag_edit(t, OPS_TAG_LEN, 2, 1);
        CHECK(!t[1] && !t[2] && !t[3]);
        opp_tag_edit(t, OPS_TAG_LEN, 1, 1);
        CHECK(t[1] == 'A' && !t[2] && !t[3]);
        opp_tag_edit(t, OPS_TAG_LEN, 0, -1);
        CHECK(t[0] == '9');
    }
    {   /* a hyphen is kept in the 2nd and 3rd cell only; anywhere else it ends the callsign (a bad first cell becomes S) */
        ops_t hy = o;
        memcpy(hy.tag, "A-B-", 5); ops_sanitize(&hy); CHECK(!strcmp(hy.tag, "A-B"));
        memcpy(hy.tag, "AB-C", 5); ops_sanitize(&hy); CHECK(!strcmp(hy.tag, "AB-C"));
        memcpy(hy.tag, "ABC-", 5); ops_sanitize(&hy); CHECK(!strcmp(hy.tag, "ABC"));
        memcpy(hy.tag, "A-", 3); ops_sanitize(&hy); CHECK(!strcmp(hy.tag, "A-"));
        memcpy(hy.tag, "-AB", 4); ops_sanitize(&hy); CHECK(!strcmp(hy.tag, "SAB"));
    }
    {   /* the created profile keeps its CHARACTER ID; RANDOMISE draws every field and a clean callsign; the callsign classes and what the others see */
        ops_t cr = o, cu;
        uint8_t cf[OPS_FILE_BYTES];
        cr.flags |= OPS_F_CREATED; cr.char_id = 0x3F0Au;
        CHECK(ops_pack(&cr, cf) == OPS_FILE_BYTES && ops_unpack(&cu, cf, OPS_FILE_BYTES) == 0 && cu.char_id == 0x3F0Au && (cu.flags & OPS_F_CREATED));
        CHECK(opp_char_id_from(0) == 1 && opp_char_id_from(0x00010001u) == 1 && opp_char_id_from(0x12345678u) != 0);
        uint32_t rnd = 12345;
        for (int k = 0; k < 200; k++) {
            ops_t rd = o;
            opp_randomise(&rd, &rnd);
            CHECK(oc_class(rd.tag) == OC_CLEAN && strlen(rd.tag) == OPS_TAG_LEN && ops_interest_count(&rd) == OPS_INTEREST_PICKS && rd.gender <= OPS_GENDER_FEMALE);
        }
        ops_t bad = o;
        memcpy(bad.tag, "ANAL", 5); CHECK(!opp_callsign_ok(&bad) && !strcmp(oc_label(bad.tag), "LOSR"));   /* a banned word */
        memcpy(bad.tag, "F-AG", 5); CHECK(!opp_callsign_ok(&bad));   /* the hyphen does not hide it */
        memcpy(bad.tag, "KILN", 5); CHECK(!opp_callsign_ok(&bad) && !strcmp(oc_label(bad.tag), "LOSR"));   /* a reserved roster callsign */
        memcpy(bad.tag, "CUM1", 5); CHECK(opp_callsign_ok(&bad) && oc_response(bad.tag) == 2 && !strcmp(oc_label(bad.tag), "CUM1"));   /* inappropriate: allowed, her second answer */
        memcpy(bad.tag, "HALO", 5); CHECK(opp_callsign_ok(&bad) && oc_response(bad.tag) == 1);   /* impressive */
        memcpy(bad.tag, "SG-1", 5); CHECK(oc_class(bad.tag) == OC_IMPRESSIVE);   /* the list's hyphen is dropped on both sides */
        memcpy(bad.tag, "COOL", 5); CHECK(oc_class(bad.tag) == OC_REALLY && oc_response(bad.tag) == 0 && opp_callsign_ok(&bad));
        memcpy(bad.tag, "WXYZ", 5); CHECK(oc_class(bad.tag) == OC_CLEAN && oc_response(bad.tag) == 0);
    }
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
