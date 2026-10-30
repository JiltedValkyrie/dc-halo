/* FIELD OPS auto-check and SUPPLY award (src/outpost_train.h) tests. Halo: DCE DEPARTURE, not OpenCE.
 * gcc -std=c11 -O2 -Wall -Wextra -Werror -I src tests/outpost_train_test.c */
#include <stdio.h>
#include "outpost_train.h"

static int failures;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)

/* a card holding this character's record */
static vchr_card_t card(uint64_t ident, uint8_t day, uint8_t counter, uint8_t level0, uint16_t xp) {
    vchr_card_t c;
    memset(&c, 0, sizeof(c));
    c.ok = 1;
    c.rec.ident = ident;
    c.rec.day = day;
    c.rec.counter = counter;
    c.rec.level[0] = level0;
    c.rec.xp = xp;
    return c;
}

static void test_ident(void) {
    ops_t o;
    ops_default(&o);
    const uint64_t a = ot_ident(&o);
    CHECK(a != UINT64_MAX && a < OPSH_PROFILE_VALUES);
    CHECK(ot_ident(&o) == a);                              /* the same profile, the same identity */
    memcpy(o.tag, "QWE", 4);
    CHECK(ot_ident(&o) != a);                              /* another callsign, another identity */
}

static void test_no_card(void) {
    ops_t o;
    ot_report_t r;
    ops_default(&o);
    ot_check(&o, NULL, 0, &r);
    CHECK(r.kind == OT_NO_CARD && r.cards == 0 && r.supply == 0);
    CHECK(o.supply == 0 && o.earned == 0);
}

static void test_first_merge_pays(void) {
    ops_t o;
    ot_report_t r;
    vchr_card_t c[1];
    ops_default(&o);
    c[0] = card(ot_ident(&o), 5, 1, 2, 100);
    ot_check(&o, c, 1, &r);
    CHECK(r.kind == OT_MERGED && r.merged == 1 && r.levels == 2 && r.xp == 100);
    CHECK(r.supply == OT_SUPPLY_PER_DAY + 2 * OT_SUPPLY_PER_LEVEL);   /* 12 */
    CHECK(o.supply == r.supply && o.earned == r.supply);
    CHECK(o.train.level[0] == 2 && o.train.xp == 100 && o.train.merged == 1);
}

static void test_replay_and_same_day(void) {
    ops_t o;
    ot_report_t r;
    vchr_card_t c[1];
    ops_default(&o);
    const uint64_t me = ot_ident(&o);
    c[0] = card(me, 5, 1, 2, 100);
    ot_check(&o, c, 1, &r);
    const uint32_t paid = o.supply;
    /* the same record again: a replay, nothing changes and nothing is paid */
    ot_check(&o, c, 1, &r);
    CHECK(r.kind == OT_NOTHING_NEW && r.merged == 0 && r.supply == 0 && o.supply == paid);
    /* a newer session on the same day stamp: levels rise, no pay (once per day) */
    c[0] = card(me, 5, 2, 4, 150);
    ot_check(&o, c, 1, &r);
    CHECK(r.kind == OT_MERGED && r.merged == 1 && r.levels == 2 && r.supply == 0 && o.supply == paid);
    CHECK(o.train.level[0] == 4 && o.train.xp == 150);
    /* the next day stamp pays again */
    c[0] = card(me, 6, 3, 4, 150);
    ot_check(&o, c, 1, &r);
    CHECK(r.kind == OT_MERGED && r.levels == 0);
    CHECK(r.supply == OT_SUPPLY_PER_DAY && o.supply == paid + OT_SUPPLY_PER_DAY);
}

static void test_day_differs_pays(void) {
    ops_t o;
    ot_report_t r;
    vchr_card_t c[1];
    ops_default(&o);
    const uint64_t me = ot_ident(&o);
    /* a far day stamp merges and pays; a later card of an earlier day differs from it, so it pays too: a stored future day never blocks payment */
    c[0] = card(me, 200, 1, 0, 0);
    c[0].rec.day = 29000;
    ot_check(&o, c, 1, &r);
    CHECK(r.supply == OT_SUPPLY_PER_DAY && o.train.day == 29000);
    c[0] = card(me, 0, 2, 0, 0);
    c[0].rec.day = 40;
    ot_check(&o, c, 1, &r);
    CHECK(r.merged == 1 && r.supply == OT_SUPPLY_PER_DAY && o.train.day == 40);
    /* the same day stamp again, newer counter: merges, no pay */
    c[0].rec.counter = 3;
    ot_check(&o, c, 1, &r);
    CHECK(r.merged == 1 && r.supply == 0);
}

static void test_check_cap(void) {
    ops_t o;
    ot_report_t r;
    vchr_card_t c[4];
    ops_default(&o);
    const uint64_t me = ot_ident(&o);
    /* four new days in one check: each would pay 10 + 2 levels, the check pays at most OT_SUPPLY_PER_CHECK */
    for (int i = 0; i < 4; i++) c[i] = card(me, (uint8_t)(10 + i), (uint8_t)(1 + i), 0, 0);
    c[0].rec.level[0] = 2; c[1].rec.level[0] = 2; c[2].rec.level[0] = 2; c[3].rec.level[0] = 2;
    ot_check(&o, c, 4, &r);
    CHECK(r.merged == 4 && r.supply == OT_SUPPLY_PER_CHECK && o.supply == OT_SUPPLY_PER_CHECK);
}

static void test_foreign_only(void) {
    ops_t o;
    ot_report_t r;
    vchr_card_t c[2];
    ops_default(&o);
    const uint64_t other = ot_ident(&o) + 1u;
    c[0] = card(other, 3, 1, 7, 900);
    c[1] = card(other, 4, 2, 7, 900);
    ot_check(&o, c, 2, &r);
    CHECK(r.kind == OT_OTHERS_ONLY && r.cards == 2 && r.merged == 0 && r.supply == 0);
    CHECK(o.train.merged == 0 && o.train.level[0] == 0 && o.train.xp == 0 && o.supply == 0);
}

static void test_unreadable_card_ignored(void) {
    ops_t o;
    ot_report_t r;
    vchr_card_t c[2];
    ops_default(&o);
    c[0].ok = 0;                                    /* empty or corrupt */
    c[0].rec.ident = ot_ident(&o);
    c[1] = card(ot_ident(&o), 2, 1, 1, 0);
    ot_check(&o, c, 2, &r);
    CHECK(r.cards == 1 && r.merged == 1 && r.kind == OT_MERGED);
}

int main(void) {
    test_ident();
    test_no_card();
    test_first_merge_pays();
    test_replay_and_same_day();
    test_day_differs_pays();
    test_check_cap();
    test_foreign_only();
    test_unreadable_card_ignored();
    if (failures) {
        printf("outpost_train_test: %d failure(s)\n", failures);
        return 1;
    }
    printf("outpost_train_test: ok\n");
    return 0;
}
