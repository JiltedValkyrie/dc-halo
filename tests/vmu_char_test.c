/* FIELD OPS character record tests (src/vmu_char.h). Halo: DCE DEPARTURE, not OpenCE.
 * gcc -std=c11 -O2 -Wall -Wextra -Werror -I src tests/vmu_char_test.c */
#include <stdio.h>
#include "vmu_char.h"

static int failures;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)
static uint32_t rng = 0x2545F491u;
static uint32_t rnd(void) { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return rng; }

static vchr_t sample(void) {
    vchr_t c;
    memset(&c, 0, sizeof(c));
    c.ident = 123456789u;
    c.level[0] = 1; c.level[1] = 7; c.level[2] = 0; c.level[3] = 4; c.level[4] = 6;
    c.xp = 0xBEEF; c.day = 4321; c.sessions = 2; c.counter = 200;
    return c;
}

/* sample() by hand, from section 1's table, with its CRC-16 from an independent CRC (Python binascii.crc_hqx, init 0xFFFF). */
static const uint8_t golden[VCHR_FILE_BYTES] = {
    0xC1, 0x15, 0xCD, 0x5B, 0x07, 0x00,   /* magic, identity 123456789 */
    0x39, 0x68,                           /* levels 1,7,0,4,6 in 3-bit fields */
    0xEF, 0xBE,                           /* xp 0xBEEF */
    0xE1, 0x10,                           /* day 4321 */
    0x02, 0xC8,                           /* sessions 2, counter 200 */
    0xEA, 0x52                            /* crc16 of bytes 0..13 */
};

static void test_crc_vector(void) {
    const uint8_t check[] = "123456789";
    CHECK(vchr_crc16(check, 9) == 0x29B1u);
}

static void test_golden_layout(void) {
    uint8_t blob[VCHR_FILE_BYTES] = {0};
    vchr_t back = {0};
    const vchr_t s = sample();
    CHECK(vchr_pack(&s, blob) == VCHR_OK);
    CHECK(memcmp(blob, golden, VCHR_FILE_BYTES) == 0);
    CHECK(vchr_unpack(golden, &back) == VCHR_OK);
    CHECK(back.ident == 123456789u && back.level[1] == 7 && back.level[4] == 6);
}

static void test_round_trip(void) {
    for (int n = 0; n < 2000; n++) {
        vchr_t c;
        uint8_t blob[VCHR_FILE_BYTES];
        vchr_t back;
        memset(&c, 0, sizeof(c));
        c.ident = ((uint64_t)rnd() << 16 ^ rnd()) % VCHR_IDENT_LIMIT;
        for (unsigned i = 0; i < VCHR_SKILLS; i++) c.level[i] = (uint8_t)(rnd() % (VCHR_LEVEL_MAX + 1));
        c.xp = (uint16_t)rnd();
        c.day = (uint16_t)(rnd() % VCHR_DAY_LIMIT);
        c.sessions = (uint8_t)(rnd() % (VCHR_SESSIONS_PER_DAY + 1));
        c.counter = (uint8_t)rnd();
        CHECK(vchr_pack(&c, blob) == VCHR_OK);
        CHECK(blob[0] == VCHR_MAGIC);
        CHECK(vchr_unpack(blob, &back) == VCHR_OK);
        CHECK(back.ident == c.ident && back.xp == c.xp && back.day == c.day);
        CHECK(back.sessions == c.sessions && back.counter == c.counter);
        CHECK(memcmp(back.level, c.level, sizeof(c.level)) == 0);
    }
}

static void test_pack_refuses_out_of_range(void) {
    uint8_t blob[VCHR_FILE_BYTES] = {0};
    uint8_t before[VCHR_FILE_BYTES] = {0};
    vchr_t c = sample();
    CHECK(vchr_pack(&c, blob) == VCHR_OK);
    memcpy(before, blob, sizeof(before));
    /* level 8 must not wrap to 0 */
    c.level[0] = 8;
    CHECK(vchr_pack(&c, blob) == VCHR_E_RANGE);
    CHECK(memcmp(blob, before, sizeof(blob)) == 0);
    c = sample();
    c.sessions = 4;
    CHECK(vchr_pack(&c, blob) == VCHR_E_RANGE);
    c = sample();
    c.ident = VCHR_IDENT_LIMIT;
    CHECK(vchr_pack(&c, blob) == VCHR_E_RANGE);
    CHECK(memcmp(blob, before, sizeof(blob)) == 0);
}

static void test_corruption_refused(void) {
    const vchr_t c = sample();
    uint8_t blob[VCHR_FILE_BYTES];
    CHECK(vchr_pack(&c, blob) == VCHR_OK);
    for (unsigned i = 0; i < VCHR_FILE_BYTES; i++) {
        for (unsigned bit = 0; bit < 8; bit++) {
            uint8_t bad[VCHR_FILE_BYTES];
            vchr_t got = c;
            memcpy(bad, blob, sizeof(bad));
            bad[i] ^= (uint8_t)(1u << bit);
            CHECK(vchr_unpack(bad, &got) != VCHR_OK);
            CHECK(memcmp(&got, &c, sizeof(c)) == 0);   /* a refused read leaves the output as it was */
        }
    }
}

/* Puts a new CRC on a blob whose body was edited on purpose, so only the range check can refuse it. */
static void reseal(uint8_t blob[VCHR_FILE_BYTES]) {
    const uint16_t crc = vchr_crc16(blob, 14);
    blob[14] = (uint8_t)crc;
    blob[15] = (uint8_t)(crc >> 8);
}

static void test_magic_and_range(void) {
    uint8_t blob[VCHR_FILE_BYTES];
    vchr_t got;
    memcpy(blob, golden, sizeof(blob));
    blob[0] = 0xC2;
    CHECK(vchr_unpack(blob, &got) == VCHR_E_MAGIC);
    /* identity with bit 36 set (byte 5 = 0xFF gives at least 2^36) */
    memcpy(blob, golden, sizeof(blob));
    blob[5] = 0xFF;
    reseal(blob);
    CHECK(vchr_unpack(blob, &got) == VCHR_E_RANGE);
    /* sessions 4 */
    memcpy(blob, golden, sizeof(blob));
    blob[12] = 4;
    reseal(blob);
    CHECK(vchr_unpack(blob, &got) == VCHR_E_RANGE);
    /* a day stamp at the limit (30000 = 0x7530) is refused: one hostile card cannot hold the day for decades */
    memcpy(blob, golden, sizeof(blob));
    blob[10] = 0x30; blob[11] = 0x75;
    reseal(blob);
    CHECK(vchr_unpack(blob, &got) == VCHR_E_RANGE);
    blob[10] = 0x2F; blob[11] = 0x75;                  /* 29999: still in range */
    reseal(blob);
    CHECK(vchr_unpack(blob, &got) == VCHR_OK);
    /* bit 15 of the level word is reserved */
    memcpy(blob, golden, sizeof(blob));
    blob[7] |= 0x80u;
    reseal(blob);
    CHECK(vchr_unpack(blob, &got) == VCHR_E_RANGE);
}

static void test_merge_rules(void) {
    const uint64_t me = 777u;
    vchr_store_t own;
    vchr_t in;
    memset(&own, 0, sizeof(own));
    memset(&in, 0, sizeof(in));
    in.ident = me; in.day = 100; in.counter = 1;
    in.level[0] = 7;                                 /* 0 -> 2 only: +2 cap */
    in.level[1] = 1; own.level[1] = 3;               /* the VMU is lower: keep 3 */
    in.xp = 900;                                     /* 0 -> 300: XP cap */

    /* identity refusal: nothing changes */
    vchr_store_t before = own;
    vchr_t other = in; other.ident = me + 1;
    CHECK(vchr_merge(&own, me, &other, 200) == VCHR_M_IDENT);
    CHECK(memcmp(&own, &before, sizeof(own)) == 0);

    /* future day refusal: nothing changes */
    CHECK(vchr_merge(&own, me, &in, 99) == VCHR_M_FUTURE);
    CHECK(memcmp(&own, &before, sizeof(own)) == 0);

    /* first merge applies the caps */
    CHECK(vchr_merge(&own, me, &in, 100) == VCHR_M_MERGED);
    CHECK(own.level[0] == 2);
    CHECK(own.level[1] == 3);
    CHECK(own.xp == 300);
    CHECK(own.day == 100 && own.counter == 1 && own.merged == 1);

    /* the same session again is a replay, nothing changes */
    before = own;
    CHECK(vchr_merge(&own, me, &in, 100) == VCHR_M_REPLAY);
    CHECK(memcmp(&own, &before, sizeof(own)) == 0);

    /* a new session: levels rise by at most 2 again, never lowered, XP total never lowered */
    in.counter = 2; in.xp = 100; in.level[2] = 6;
    CHECK(vchr_merge(&own, me, &in, 101) == VCHR_M_MERGED);
    CHECK(own.level[0] == 4);                        /* 2 + 2 */
    CHECK(own.level[2] == 2);                        /* 0 + 2 */
    CHECK(own.xp == 300);                            /* 100 below own: kept */

    /* the stored day is the day of the last merge: an older day is merged too (a later counter is what makes it new) */
    in.counter = 3; in.day = 50;
    CHECK(vchr_merge(&own, me, &in, 101) == VCHR_M_MERGED);
    CHECK(own.day == 50);

    /* levels top out at 7 */
    own.level[3] = 6;
    in.counter = 4; in.level[3] = 7;
    CHECK(vchr_merge(&own, me, &in, 101) == VCHR_M_MERGED);
    CHECK(own.level[3] == 7);
    in.counter = 5; in.level[3] = 7;
    CHECK(vchr_merge(&own, me, &in, 101) == VCHR_M_MERGED);
    CHECK(own.level[3] == 7);
}

static void test_first_merge_counter_zero(void) {
    /* a fresh console store (merged 0) must take session counter 0; a replay is only refused after a merge */
    const uint64_t me = 42u;
    vchr_store_t own;
    vchr_t in;
    memset(&own, 0, sizeof(own));
    memset(&in, 0, sizeof(in));
    in.ident = me; in.counter = 0; in.level[0] = 1;
    CHECK(vchr_merge(&own, me, &in, 0) == VCHR_M_MERGED);
    CHECK(own.level[0] == 1 && own.merged == 1);
    CHECK(vchr_merge(&own, me, &in, 0) == VCHR_M_REPLAY);
}

static void test_xp_total_cap(void) {
    vchr_store_t own;
    vchr_t in;
    const uint64_t me = 9u;
    memset(&own, 0, sizeof(own));
    memset(&in, 0, sizeof(in));
    own.xp = 0xFFF0u;
    in.ident = me; in.counter = 5; in.xp = 0xFFFFu;
    CHECK(vchr_merge(&own, me, &in, 0) == VCHR_M_MERGED);
    CHECK(own.xp == 0xFFFFu);                        /* the total is clamped to 16 bits */
}

static void test_counter_wrap(void) {
    const uint64_t me = 3u;
    vchr_store_t own;
    vchr_t in;
    memset(&own, 0, sizeof(own));
    memset(&in, 0, sizeof(in));
    in.ident = me; in.level[0] = 1;
    in.counter = 255;
    CHECK(vchr_merge(&own, me, &in, 0) == VCHR_M_MERGED);
    in.counter = 0;                                  /* one step after 255: newer across the wrap */
    CHECK(vchr_merge(&own, me, &in, 0) == VCHR_M_MERGED);
    in.counter = 255;                                /* back to an older counter: refused */
    CHECK(vchr_merge(&own, me, &in, 0) == VCHR_M_REPLAY);
    CHECK(own.counter == 0);
    in.counter = 128;                                /* 128 steps is not newer */
    CHECK(vchr_merge(&own, me, &in, 0) == VCHR_M_REPLAY);
}

int main(void) {
    test_crc_vector();
    test_golden_layout();
    test_round_trip();
    test_pack_refuses_out_of_range();
    test_corruption_refused();
    test_magic_and_range();
    test_merge_rules();
    test_first_merge_counter_zero();
    test_xp_total_cap();
    test_counter_wrap();
    if (failures) {
        printf("vmu_char_test: %d failure(s)\n", failures);
        return 1;
    }
    printf("vmu_char_test: ok\n");
    return 0;
}
