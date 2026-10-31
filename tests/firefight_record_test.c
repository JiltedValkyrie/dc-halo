/* Host test of src/firefight_record.h (FIREFIGHT piece C): the top ten, the favourite weapon, the file. gcc -std=c11 -Wall -Wextra -Werror -I src tests/firefight_record_test.c */
#include <stdio.h>
#include "firefight_record.h"
#include "firefight_players.h"   /* the flags byte's PLAYERS bits, beside DIFFICULTY's */

static int failures;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)

static ffr_entry_t run(uint32_t score, uint8_t wave) { ffr_entry_t e; memset(&e, 0, sizeof(e)); e.score = score; e.wave = wave; e.seconds = (uint16_t)(wave * 40); e.kills = (uint16_t)(wave * 9); return e; }

int main(void) {
    ffr_table_t t;
    memset(&t, 0, sizeof(t));
    CHECK(FFR_FILE_MAX == 492 && FFR_ENTRY_BYTES == 30 && FFR_MAX == 16);   /* 12 + 16 x 30: with the 128 byte package header 620 bytes, two blocks */
    ffr_entry_t none = run(500, 0);
    CHECK(ffr_insert(&t, &none) == -1 && t.count == 0);   /* a run that never reached wave 1 */
    ffr_entry_t a = run(100, 2), b = run(300, 4), c = run(200, 3), tie = run(200, 9);
    CHECK(ffr_insert(&t, &a) == 0 && ffr_insert(&t, &b) == 0 && ffr_insert(&t, &c) == 1);
    CHECK(ffr_insert(&t, &tie) == 2 && t.e[1].wave == 3 && t.e[2].wave == 9);   /* a tie ranks below the older run */
    CHECK(t.count == 4 && t.e[0].score == 300 && t.e[3].score == 100);
    for (int i = 0; i < 20; i++) { ffr_entry_t e = run(1000u + (uint32_t)i, 5); ffr_insert(&t, &e); }
    CHECK(t.count == FFR_MAX && t.e[0].score == 1019 && t.e[15].score == 1004);   /* 20 runs in, sixteen kept, the four worst gone */
    ffr_entry_t low = run(5, 1);
    CHECK(ffr_insert(&t, &low) == -1 && t.count == FFR_MAX);
    ffr_entry_t top = run(5000, 10);
    CHECK(ffr_insert(&t, &top) == 0 && t.e[0].score == 5000 && t.e[15].score == 1005 && t.count == FFR_MAX);   /* the worst (1004) falls off */
    /* favourite */
    ffr_entry_t f = run(1, 1);
    CHECK(ffr_favourite(&f) == -1);
    f.shots[0] = 50; f.shots[3] = 120; f.shots[7] = 120;
    CHECK(ffr_favourite(&f) == 7);
    f.shots[7] = 10;
    CHECK(ffr_favourite(&f) == 3);
    /* the file */
    t.e[0].humans = 1; t.e[0].bots = 3; t.e[1].humans = 2; t.e[1].bots = 0; t.e[0].shots[5] = 777; t.e[0].won = 1; t.e[0].endless = 1; t.e[0].side = 1; t.e[0].seconds = 65535;
    uint8_t buf[FFR_FILE_MAX];
    const unsigned n = ffr_pack(&t, buf);
    CHECK(n == FFR_FILE_MAX);
    ffr_table_t u;
    CHECK(ffr_unpack(&u, buf, n) == 0 && u.count == t.count && !memcmp(&u.e[0], &t.e[0], sizeof(t.e[0])) && u.e[15].score == t.e[15].score && u.e[0].humans == 1 && u.e[0].bots == 3 && u.e[1].humans == 2 && u.e[1].bots == 0);   /* the players survive the file */
    ffr_table_t empty;
    memset(&empty, 0, sizeof(empty));
    CHECK(ffr_pack(&empty, buf) == 12 && ffr_unpack(&u, buf, 12) == 0 && u.count == 0);
    ffr_pack(&t, buf);
    uint8_t bad[FFR_FILE_MAX];
    memcpy(bad, buf, sizeof(bad)); bad[40] ^= 1;
    CHECK(ffr_unpack(&u, bad, FFR_FILE_MAX) == -1 && u.count == 0);   /* a flipped bit */
    memcpy(bad, buf, sizeof(bad)); bad[0] = 'X';
    CHECK(ffr_unpack(&u, bad, FFR_FILE_MAX) == -1);
    memcpy(bad, buf, sizeof(bad)); bad[4] = 17;   /* more runs than the table keeps */
    CHECK(ffr_unpack(&u, bad, FFR_FILE_MAX) == -1);
    CHECK(ffr_unpack(&u, buf, FFR_FILE_MAX - 1) == -1 && ffr_unpack(&u, buf, 5) == -1);
    /* a FFR1 file (ten runs of 28 bytes) is rejected, not migrated: an empty table */
    memcpy(bad, buf, sizeof(bad)); memcpy(bad, "FFR1", 4);
    CHECK(ffr_unpack(&u, bad, FFR_FILE_MAX) == -1 && u.count == 0);
    uint8_t old[12 + 28];
    memset(old, 0, sizeof(old)); memcpy(old, "FFR1", 4); old[4] = 1;
    CHECK(ffr_unpack(&u, old, sizeof(old)) == -1 && u.count == 0);
    /* DIFFICULTY (docs/archive/outpost/OUTPOST_MISSIONS.md section 4, no version step) */
    {
        /* an old row (byte 6 won 0 / 1, byte 7 endless 0 / 1) reads exactly as before: step 3, NORMAL, free play */
        ffr_table_t o2;
        memset(&o2, 0, sizeof(o2));
        ffr_entry_t e = run(4321, 12);
        e.won = 1; e.endless = 1; e.side = (uint8_t)(1 | 3 << 4); e.humans = 2; e.bots = 1;
        o2.count = 1; o2.e[0] = e;
        uint8_t file[FFR_FILE_MAX];
        const unsigned size = ffr_pack(&o2, file);
        CHECK(file[12 + 6] == 1 && file[12 + 7] == 1 && file[12 + 5] == (1 | 3 << 4));   /* the bytes an old build wrote */
        CHECK(ffr_unpack(&u, file, size) == 0 && u.count == 1 && u.e[0].won == 1 && u.e[0].endless == 1 && u.e[0].side == (1 | 3 << 4) && u.e[0].score == 4321);
        CHECK(ffr_entry_step(&u.e[0]) == FF_STEP_TODAY && ffr_entry_level(&u.e[0]) == FF_DIFF_NORMAL && u.e[0].contract == 0);
        file[12 + 6] = 0; file[12 + 7] = 0; ffr_put32(file + 8, ffr_crc(file + 12, FFR_ENTRY_BYTES));
        CHECK(ffr_unpack(&u, file, size) == 0 && u.e[0].won == 0 && u.e[0].endless == 0 && ffr_entry_step(&u.e[0]) == FF_STEP_TODAY && ffr_entry_level(&u.e[0]) == FF_DIFF_NORMAL);
        /* the new bits round trip, every step, level and a few contracts, with won and endless both ways */
        for (unsigned st = 0; st < FF_STEPS; st++)
            for (unsigned lv = 0; lv < FF_DIFFS; lv++)
                for (unsigned k = 0; k < 4; k++) {
                    const unsigned contract = k == 0 ? 0u : k == 1 ? 1u : k == 2 ? 27u : 127u;
                    ffr_entry_t x = run(1000u + st * 10u + lv, (uint8_t)(1 + k));
                    x.won = (uint8_t)(k & 1); x.endless = (uint8_t)(st & 1); x.side = 2;
                    ffr_entry_set_difficulty(&x, st, lv, contract);
                    o2.count = 1; o2.e[0] = x;
                    const unsigned n2 = ffr_pack(&o2, file);
                    CHECK(ffr_unpack(&u, file, n2) == 0 && ffr_entry_step(&u.e[0]) == st && ffr_entry_level(&u.e[0]) == lv && u.e[0].contract == contract);
                    CHECK(u.e[0].won == x.won && u.e[0].endless == x.endless && u.e[0].side == 2 && u.e[0].wave == x.wave && u.e[0].score == x.score);
                }
        {   /* step 3 at NORMAL, free play: written as an old row (bytes 6 and 7 are won and endless, nothing else), so an older build reads it right */
            ffr_entry_t x = run(77, 4);
            x.won = 1; x.endless = 1;
            ffr_entry_set_difficulty(&x, FF_STEP_TODAY, FF_DIFF_NORMAL, 0u);
            CHECK(x.step1 == 0 && x.level1 == 0);
            o2.count = 1; o2.e[0] = x;
            ffr_pack(&o2, file);
            CHECK(file[12 + 6] == 1 && file[12 + 7] == 1);
            ffr_entry_set_difficulty(&x, FF_STEP_TODAY, FF_DIFF_EASY, 0u);   /* step 3 of another word (an EASY contract, M3) keeps its word */
            CHECK(x.step1 == 4 && ffr_entry_level(&x) == FF_DIFF_EASY);
        }
        ffr_entry_t clampy = run(1, 1);
        ffr_entry_set_difficulty(&clampy, 99, 99, 999);
        CHECK(ffr_entry_step(&clampy) == FF_STEPS - 1 && ffr_entry_level(&clampy) == FF_DIFF_LEGENDARY && clampy.contract == 127);
        clampy.step1 = 7; clampy.level1 = 5;   /* every 3 bit step code is a step (7 = step 6); a level code past LEGENDARY (a hand edited file) reads NORMAL */
        CHECK(ffr_entry_step(&clampy) == FF_STEPS - 1 && ffr_entry_level(&clampy) == FF_DIFF_NORMAL);
        /* the flags byte: DIFFICULTY in bits 4-6 as level + 1, 0 reads NORMAL; FRAME RATE (bit 0) and PLAYERS (bits 1-3) are not disturbed either way */
        CHECK(ffd_level_from_flags(0) == FF_DIFF_NORMAL && ffd_level_from_flags(0x80u) == FF_DIFF_NORMAL && ffd_level_from_flags(0x70u) == FF_DIFF_NORMAL);
        for (unsigned fps = 0; fps < 2; fps++)
            for (unsigned players = 0; players <= 4; players++)
                for (unsigned lv = 0; lv < FF_DIFFS; lv++) {
                    unsigned flags = fps ? FFR_FLAG_FPS30 : 0u;
                    if (players) flags = ffa_flags_with_players(flags, players);
                    const unsigned before_players = ffa_players_from_flags(flags);
                    CHECK(ffd_level_from_flags(flags) == FF_DIFF_NORMAL);
                    const unsigned with = ffd_flags_with_level(flags, lv);
                    CHECK(ffd_level_from_flags(with) == lv && (with & FFR_FLAG_FPS30) == (flags & FFR_FLAG_FPS30) && ffa_players_from_flags(with) == before_players && (with & 0x0Fu) == (flags & 0x0Fu));
                    if (players) CHECK(ffd_level_from_flags(ffa_flags_with_players(with, players % 4u + 1u)) == lv);   /* a PLAYERS change keeps the difficulty */
                    CHECK(ffd_level_from_flags(with ^ FFR_FLAG_FPS30) == lv);   /* ... and so does a FRAME RATE change */
                    ffr_table_t ft;
                    memset(&ft, 0, sizeof(ft));
                    ft.flags = (uint8_t)with;
                    const unsigned n3 = ffr_pack(&ft, file);
                    CHECK(file[5] == (uint8_t)with && ffr_unpack(&u, file, n3) == 0 && ffd_level_from_flags(u.flags) == lv && u.flags == (uint8_t)with);
                }
        CHECK(ffd_level_from_flags(ffd_flags_with_level(0, 9)) == FF_DIFF_LEGENDARY);
    }
    /* the players text */
    char pl[8];
    ffr_players_text(pl, sizeof(pl), 1, 1);
    CHECK(!strcmp(pl, "1H 1B"));
    ffr_players_text(pl, sizeof(pl), 4, 0);
    CHECK(!strcmp(pl, "4H 0B"));
    printf(failures ? "firefight_record_test: %d FAILED\n" : "firefight_record_test: ok\n", failures);
    return failures != 0;
}
