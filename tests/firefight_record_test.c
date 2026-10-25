/* Host test of src/firefight_record.h (FIREFIGHT piece C): the top ten, the favourite weapon, the file. gcc -std=c11 -Wall -Wextra -Werror -I src tests/firefight_record_test.c */
#include <stdio.h>
#include "firefight_record.h"

static int failures;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)

static ffr_entry_t run(uint32_t score, uint8_t wave) { ffr_entry_t e; memset(&e, 0, sizeof(e)); e.score = score; e.wave = wave; e.seconds = (uint16_t)(wave * 40); e.kills = (uint16_t)(wave * 9); return e; }

int main(void) {
    ffr_table_t t;
    memset(&t, 0, sizeof(t));
    CHECK(FFR_FILE_MAX == 292 && FFR_ENTRY_BYTES == 28);
    ffr_entry_t none = run(500, 0);
    CHECK(ffr_insert(&t, &none) == -1 && t.count == 0);   /* a run that never reached wave 1 */
    ffr_entry_t a = run(100, 2), b = run(300, 4), c = run(200, 3), tie = run(200, 9);
    CHECK(ffr_insert(&t, &a) == 0 && ffr_insert(&t, &b) == 0 && ffr_insert(&t, &c) == 1);
    CHECK(ffr_insert(&t, &tie) == 2 && t.e[1].wave == 3 && t.e[2].wave == 9);   /* a tie ranks below the older run */
    CHECK(t.count == 4 && t.e[0].score == 300 && t.e[3].score == 100);
    for (int i = 0; i < 20; i++) { ffr_entry_t e = run(1000u + (uint32_t)i, 5); ffr_insert(&t, &e); }
    CHECK(t.count == FFR_MAX && t.e[0].score == 1019 && t.e[9].score == 1010);
    ffr_entry_t low = run(5, 1);
    CHECK(ffr_insert(&t, &low) == -1 && t.count == FFR_MAX);
    ffr_entry_t top = run(5000, 10);
    CHECK(ffr_insert(&t, &top) == 0 && t.e[0].score == 5000 && t.e[9].score == 1011);
    /* favourite */
    ffr_entry_t f = run(1, 1);
    CHECK(ffr_favourite(&f) == -1);
    f.shots[0] = 50; f.shots[3] = 120; f.shots[7] = 120;
    CHECK(ffr_favourite(&f) == 7);
    f.shots[7] = 10;
    CHECK(ffr_favourite(&f) == 3);
    /* the file */
    t.e[0].shots[5] = 777; t.e[0].won = 1; t.e[0].endless = 1; t.e[0].side = 1; t.e[0].seconds = 65535;
    uint8_t buf[FFR_FILE_MAX];
    const unsigned n = ffr_pack(&t, buf);
    CHECK(n == FFR_FILE_MAX);
    ffr_table_t u;
    CHECK(ffr_unpack(&u, buf, n) == 0 && u.count == t.count && !memcmp(&u.e[0], &t.e[0], sizeof(t.e[0])) && u.e[9].score == t.e[9].score);
    ffr_table_t empty;
    memset(&empty, 0, sizeof(empty));
    CHECK(ffr_pack(&empty, buf) == 12 && ffr_unpack(&u, buf, 12) == 0 && u.count == 0);
    ffr_pack(&t, buf);
    uint8_t bad[FFR_FILE_MAX];
    memcpy(bad, buf, sizeof(bad)); bad[40] ^= 1;
    CHECK(ffr_unpack(&u, bad, FFR_FILE_MAX) == -1 && u.count == 0);   /* a flipped bit */
    memcpy(bad, buf, sizeof(bad)); bad[0] = 'X';
    CHECK(ffr_unpack(&u, bad, FFR_FILE_MAX) == -1);
    memcpy(bad, buf, sizeof(bad)); bad[4] = 11;
    CHECK(ffr_unpack(&u, bad, FFR_FILE_MAX) == -1);
    CHECK(ffr_unpack(&u, buf, FFR_FILE_MAX - 1) == -1 && ffr_unpack(&u, buf, 5) == -1);
    printf(failures ? "firefight_record_test: %d FAILED\n" : "firefight_record_test: ok\n", failures);
    return failures != 0;
}
