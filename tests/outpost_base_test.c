/* Host: gcc -std=gnu17 -O2 -Wall -Wextra -Werror -Isrc tests/outpost_base_test.c
 * OUTPOST O9 (Halo: DCE DEPARTURE): the base (src/outpost_base.h): costs, buying, and each facility's effect by level; level 0 everywhere is today's FIREFIGHT. */
#include <stdio.h>
#include <string.h>
#include "outpost_base.h"
#include "outpost_caps.h"
#include "outpost_roster_data.h"

static int failures, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { failures++; printf("FAIL %d: ", __LINE__); printf(__VA_ARGS__); puts(""); } } while (0)

int main(void) {
    uint8_t lv[OBA_FACILITIES];
    memset(lv, 0, sizeof(lv));

    /* the page's text: a name and four lines per facility, each fits the 38 character panel, upper case ASCII */
    for (unsigned f = 0; f < OBA_FACILITIES; f++)
        for (unsigned l = 0; l <= OBA_LEVELS; l++) {
            const char *s = obase_rows[f].line[l];
            CHECK(s && strlen(s) <= OBA_LINE_MAX && strlen(s) > 0, "facility %u line %u fits", f, l);
            for (const char *c = s; c && *c; c++) CHECK(*c >= ' ' && *c <= '~' && !(*c >= 'a' && *c <= 'z'), "facility %u line %u: upper case ASCII", f, l);
        }

    /* level 0 = today */
    oba_loadout_t k = obase_loadout(lv, 3);
    CHECK(k.weapon[0] == OBA_W_PISTOL && k.weapon[1] == OBA_W_RIFLE && k.frags == 2 && k.plasmas == 0, "level 0: pistol, rifle, two frags (any pick)");
    CHECK(obase_motor_pool(lv).extra == 0 && !obase_motor_pool(lv).turret && !obase_range(lv).open && obase_medbay(lv) == 0 && obase_comms_gain_pm(lv) == 1000, "level 0: nothing more");

    /* costs and buying: 100 / 250 / 500, 850 a facility, the MOTOR POOL 10 % off with an ENGINEER */
    uint32_t supply = 0, total = 0;
    for (unsigned f = 0; f < OBA_FACILITIES; f++) for (unsigned l = 0; l < OBA_LEVELS; l++) total += oba_cost[l];
    CHECK(total == 5100, "the whole base costs 5,100 (got %u)", (unsigned)total);
    CHECK(obase_buy(lv, &supply, OBA_ARMOURY, 0) == OBA_BUY_SHORT && lv[OBA_ARMOURY] == 0 && supply == 0, "no SUPPLY: nothing changes");
    supply = 900;
    CHECK(obase_buy(lv, &supply, OBA_ARMOURY, 0) == OBA_BUY_OK && lv[OBA_ARMOURY] == 1 && supply == 800, "ARMOURY 1 for 100");
    CHECK(obase_buy(lv, &supply, OBA_ARMOURY, 0) == OBA_BUY_OK && obase_buy(lv, &supply, OBA_ARMOURY, 0) == OBA_BUY_OK && lv[OBA_ARMOURY] == 3 && supply == 50, "ARMOURY 2 and 3 for 250 + 500");
    CHECK(obase_buy(lv, &supply, OBA_ARMOURY, 0) == OBA_BUY_MAX && obase_cost(lv, OBA_ARMOURY, 0) == 0 && supply == 50, "level 3 is the top");
    CHECK(obase_cost(lv, OBA_MOTOR_POOL, 1) == 90 && obase_cost(lv, OBA_MOTOR_POOL, 0) == 100 && obase_cost(lv, OBA_MED_BAY, 1) == 100, "an ENGINEER: MOTOR POOL 90, the others full price");
    CHECK(obase_buy(lv, &supply, OBA_FACILITIES, 0) == OBA_BUY_BAD && obase_buy(NULL, &supply, 0, 0) == OBA_BUY_BAD, "bad calls refused");
    uint8_t wild[OBA_FACILITIES] = { 9, 9, 9, 9, 9, 9 };
    CHECK(obase_level(wild, OBA_COMMS) == 3 && obase_cost(wild, OBA_COMMS, 0) == 0, "a level past 3 reads as 3");

    /* ARMOURY */
    uint8_t p[4];
    CHECK(obase_armoury_picks(0, p) == 1 && obase_armoury_picks(1, p) == 1 && obase_armoury_picks(2, p) == 2 && obase_armoury_picks(3, p) == 4 && p[3] == OBA_W_ROCKET, "picks per level: 1, 1, 2, 4");
    uint8_t a[OBA_FACILITIES] = { 1 };
    CHECK(obase_loadout(a, 0).frags == 3 && obase_loadout(a, 0).plasmas == 0 && obase_loadout(a, 1).weapon[1] == OBA_W_RIFLE, "ARMOURY 1: three frags, no plasma grenade; a pick it does not offer is the rifle");
    a[OBA_ARMOURY] = 2;
    CHECK(obase_loadout(a, 1).weapon[1] == OBA_W_PLASMA_RIFLE, "ARMOURY 2: the plasma rifle");
    a[OBA_ARMOURY] = 3;
    CHECK(obase_loadout(a, 2).weapon[1] == OBA_W_SHOTGUN && obase_loadout(a, 3).weapon[1] == OBA_W_ROCKET, "ARMOURY 3: shotgun or rockets");
    CHECK((int)OBA_W_PLASMA_RIFLE == (int)OPR_WEAPON_PLASMA_RIFLE && (int)OBA_W_SHOTGUN == (int)OPR_WEAPON_SHOTGUN && (int)OBA_W_ROCKET == (int)OPR_WEAPON_ROCKET && (int)OBA_W_RIFLE == (int)OPR_WEAPON_RIFLE, "weapon kinds = the roster's = weapon.h");

    /* BARRACKS */
    uint8_t b[OBA_FACILITIES] = { 0 };
    static const unsigned cap[4] = { 6, 10, 15, 20 }, walk[4] = { 2, 4, 6, 8 };
    for (unsigned l = 0; l <= 3; l++) {
        b[OBA_BARRACKS] = (uint8_t)l;
        CHECK(obase_roster_cap(b) == cap[l] && obase_walkin_slots(b) == walk[l] && obase_skill_shown(b) == (l >= 1), "BARRACKS %u: roster %u, walk-ins %u", l, cap[l], walk[l]);
    }
    CHECK(obase_roster_cap(b) == OPR_RECRUITABLE && obase_walkin_slots(b) == 8, "BARRACKS 3 holds every recruitable bot and the 8 walk-in slots (plan 8.2)");
    b[OBA_BARRACKS] = 0;
    CHECK(obase_can_recruit(b, 5) && !obase_can_recruit(b, 6), "BARRACKS 0: the seventh recruit waits");

    /* MOTOR POOL, MED BAY, COMMS, RANGE */
    uint8_t m[OBA_FACILITIES] = { 0, 0, 1, 1, 1, 1 };
    CHECK(obase_motor_pool(m).extra == 1 && !obase_motor_pool(m).turret, "MOTOR POOL 1: one more");
    m[OBA_MOTOR_POOL] = 3;
    CHECK(obase_motor_pool(m).extra == 2 && obase_motor_pool(m).turret, "MOTOR POOL 3: two more and a turret");
    for (unsigned l = 0; l <= 3; l++) {
        m[OBA_MED_BAY] = (uint8_t)l;
        const oc_levels_t olv = { 0, (uint8_t)obase_medbay(m), 0, 0 };
        static const int pm[4] = { 0, 150, 300, 400 };
        CHECK(oc_bonus(1, OC_REVIVE_TIME, OC_WHO_PLAYER, &olv) == pm[l], "MED BAY %u: revive %d permille faster (outpost_caps.h, capped)", l, pm[l]);
    }
    m[OBA_COMMS] = 3;
    CHECK(obase_comms_gain_pm(m) == 1300 && obase_comms_topics(m) == 3, "COMMS 3: gains x1.3, topic tier 3");
    static const unsigned tg[4] = { 0, 6, 10, 14 }, wk[4] = { 0, 0, 4, 6 };
    for (unsigned l = 0; l <= 3; l++) {
        m[OBA_RANGE] = (uint8_t)l;
        const oba_range_t r = obase_range(m);
        CHECK(r.open == (l >= 1) && r.targets == tg[l] && r.walking == wk[l] && r.test_drive == (l == 3), "RANGE %u: %u targets, %u walking (got %u %u)", l, tg[l], wk[l], r.targets, r.walking);
    }

    /* the range's spots: 8 to 20 wu out, none closer than 3 wu to another; every other one paces, enough odd slots for the walkers at every level */
    for (unsigned i = 0; i < OBA_RANGE_MAX; i++) {
        const long x = oba_range_spots[i][0], y = oba_range_spots[i][1], r2 = x * x + y * y;
        CHECK(r2 >= 79L * 79L && r2 <= 201L * 201L, "spot %u at %ld dm", i, r2);
        for (unsigned j = 0; j < i; j++) {
            const long dx = x - oba_range_spots[j][0], dy = y - oba_range_spots[j][1];
            CHECK(dx * dx + dy * dy >= 30L * 30L, "spots %u and %u 3 wu apart", i, j);
        }
    }
    for (unsigned l = 0; l <= 3; l++) { m[OBA_RANGE] = (uint8_t)l; const oba_range_t r = obase_range(m); CHECK(r.targets <= OBA_RANGE_MAX && r.walking <= r.targets / 2u, "RANGE %u: room for %u walkers", l, r.walking); }

    /* SUPPLY a run earns */
    CHECK(obase_run_supply(0, 0, 0, 0, 0) == 0 && obase_run_supply(12345, 0, 0, 0, 0) == 123, "score / 100");
    CHECK(obase_run_supply(12345, 0, 0, 0, 4) == 123 + 4 && obase_run_supply(0, 0, 0, 0, 9) == 9, "a failed run: +1 a cleared wave");
    CHECK(obase_run_supply(12345, 1, 3, 1, 9) == 123 + 10 + 6 + 25, "a win never takes the wave pay");
    CHECK(obase_run_supply(12345, 1, 3, 1, 0) == 123 + 10 + 6 + 25, "+10 the clear, +2 a medal, +25 the first clear");
    CHECK(obase_run_supply(0xFFFFFFFFu, 1, 1000, 1, 0) == OBA_SUPPLY_MAX, "never past 99,999");

    printf("outpost_base_test: %d checks, %d failures\n", checks, failures);
    if (!failures) printf("outpost_base_test: ok\n");
    return failures ? 1 : 0;
}
