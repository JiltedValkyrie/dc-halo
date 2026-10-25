/* Host test of src/outpost_caps.h (tests/test_outpost_caps.py builds and runs it). The OUTPOST bonuses are small and capped (plan 3.7). */
#include <stdio.h>
#include "outpost_caps.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

int main(void) {
    static const char *names[OC_STATS] = { "shield_delay", "move_speed", "melee_damage", "revive_time", "accuracy", "turret_aim" };
    const int whos[2] = { OC_WHO_PLAYER, OC_WHO_BOT };

    /* every source at its maximum: no stat past its cap, the clamp holds, and only REVIVE TIME may have a raw sum over 10 % */
    for (int w = 0; w < 2; w++) {
        const oc_levels_t max = oc_levels_max(whos[w]);
        for (int s = 0; s < OC_STATS; s++) {
            const int raw = oc_bonus_raw(s, whos[w], &max), got = oc_bonus(1, s, whos[w], &max);
            printf("max %s %s raw %d clamped %d cap %d\n", w ? "bot" : "player", names[s], raw, got, oc_caps[s]);
            CHECK(got <= oc_caps[s] && got >= 0, "%s over its cap: %d", names[s], got);
            CHECK(oc_caps[s] == OC_CAP_DEFAULT || s == OC_REVIVE_TIME, "%s has a cap other than 10 %%", names[s]);
            if (s != OC_REVIVE_TIME) CHECK(raw <= OC_CAP_DEFAULT, "%s raw sum %d is over 10 %% without the clamp", names[s], raw);
            CHECK(got == (raw > oc_caps[s] ? oc_caps[s] : raw), "%s clamp", names[s]);
        }
    }
    /* the one exception is pinned: MED BAY 3 + MEDIC + T4 stack to the floor of -40 % */
    {
        oc_levels_t medic = { 0, 3, 4, OC_SK_MEDIC };
        CHECK(oc_bonus(1, OC_REVIVE_TIME, OC_WHO_BOT, &medic) == 400, "revive floor -40 %%");
        CHECK(oc_scale(1000, OC_REVIVE_TIME, 400) == 600, "revive time 1000 -> 600");
    }
    /* armour: tier 2 REPLACES tier 1 (plan 3.7), it does not add */
    for (int t = 0; t <= 2; t++) {
        const oc_levels_t lv = { (uint8_t)t, 0, 0, 0 };
        const int sh = oc_bonus(1, OC_SHIELD_DELAY, OC_WHO_PLAYER, &lv), mv = oc_bonus(1, OC_MOVE_SPEED, OC_WHO_PLAYER, &lv), me = oc_bonus(1, OC_MELEE_DAMAGE, OC_WHO_PLAYER, &lv);
        printf("armour %d shield %d move %d melee %d\n", t, sh, mv, me);
        CHECK(sh == (t == 0 ? 0 : t == 1 ? 50 : 100), "tier %d shield", t);
        CHECK(mv == (t == 0 ? 0 : t == 1 ? 20 : 30), "tier %d move", t);
        CHECK(me == (t == 2 ? 50 : 0), "tier %d melee", t);
        CHECK(oc_bonus(1, OC_ACCURACY, OC_WHO_PLAYER, &lv) == 0 && oc_bonus(1, OC_REVIVE_TIME, OC_WHO_PLAYER, &lv) == 0, "armour touches only its three stats");
    }
    /* a bot gets no earned armour even when the field is set; the player gets no bot perks */
    {
        const oc_levels_t lv = { 2, 0, 4, OC_SK_RUNNER };
        CHECK(oc_bonus(1, OC_SHIELD_DELAY, OC_WHO_BOT, &lv) == 0, "bot armour");
        CHECK(oc_bonus(1, OC_MOVE_SPEED, OC_WHO_PLAYER, &lv) == 30, "player: armour only, no skill");
        CHECK(oc_bonus(1, OC_MOVE_SPEED, OC_WHO_BOT, &lv) == 100, "bot: runner");
        CHECK(oc_bonus(1, OC_ACCURACY, OC_WHO_PLAYER, &lv) == 0 && oc_bonus(1, OC_ACCURACY, OC_WHO_BOT, &lv) == 50, "affinity accuracy for bots only");
    }
    /* levels climb in steps and never go down */
    for (int s = 0; s < OC_STATS; s++)
        for (int w = 0; w < 2; w++) {
            int prev = 0;
            for (int l = 0; l <= 4; l++) {
                const oc_levels_t lv = { (uint8_t)(l > 2 ? 2 : l), (uint8_t)(l > 3 ? 3 : l), (uint8_t)l, 0 };
                const int b = oc_bonus(1, s, whos[w], &lv);
                CHECK(b >= prev, "%s level %d went down", names[s], l);
                prev = b;
            }
        }
    /* OUTPOST off: nothing changes, whatever the levels */
    {
        const oc_levels_t lv = { 2, 3, 4, OC_SK_MEDIC | OC_SK_RUNNER | OC_SK_GUNNER };
        for (int s = 0; s < OC_STATS; s++) {
            CHECK(oc_bonus(0, s, OC_WHO_PLAYER, &lv) == 0 && oc_bonus(0, s, OC_WHO_BOT, &lv) == 0, "%s with OUTPOST off", names[s]);
            CHECK(oc_scale(1234, s, oc_bonus(0, s, OC_WHO_BOT, &lv)) == 1234, "%s scale with OUTPOST off", names[s]);
            CHECK(oc_factor(s, 0) == 1.0f, "%s factor", names[s]);
        }
        CHECK(oc_bonus(1, -1, OC_WHO_PLAYER, &lv) == 0 && oc_bonus(1, OC_STATS, OC_WHO_PLAYER, &lv) == 0 && oc_bonus(1, 0, OC_WHO_PLAYER, NULL) == 0, "bad arguments");
    }
    /* scaling: shortening stats shrink, the others grow, rounded, a delay of 1 tick stays 1 */
    CHECK(oc_scale(180, OC_SHIELD_DELAY, 100) == 162, "shield delay 180 -> 162");
    CHECK(oc_scale(180, OC_SHIELD_DELAY, 50) == 171, "shield delay 180 -> 171");
    CHECK(oc_scale(1000, OC_MOVE_SPEED, 30) == 1030, "speed +3 %%");
    CHECK(oc_scale(1000, OC_MELEE_DAMAGE, 50) == 1050, "melee +5 %%");
    CHECK(oc_scale(1, OC_SHIELD_DELAY, 100) == 1 && oc_scale(0, OC_SHIELD_DELAY, 100) == 0, "floor of 1");
    CHECK(oc_factor(OC_REVIVE_TIME, 400) == 0.6f && oc_factor(OC_MOVE_SPEED, 100) > 1.099f && oc_factor(OC_MOVE_SPEED, 100) < 1.101f, "factor");
    /* the table holds no row past its stat's cap on its own, and no duplicate (stat, source, level, who) */
    for (unsigned i = 0; i < OC_SOURCE_COUNT; i++) {
        CHECK(oc_sources[i].permille > 0 && oc_sources[i].stat < OC_STATS && oc_sources[i].src < OC_SRC_SKILL, "row %u", i);
        for (unsigned j = i + 1; j < OC_SOURCE_COUNT; j++)
            CHECK(!(oc_sources[i].stat == oc_sources[j].stat && oc_sources[i].src == oc_sources[j].src && oc_sources[i].level == oc_sources[j].level && (oc_sources[i].who & oc_sources[j].who)), "duplicate row %u %u", i, j);
    }
    for (unsigned i = 0; i < OC_SKILL_COUNT; i++) CHECK(oc_skills[i].permille <= oc_caps[oc_skills[i].stat], "skill %u over its cap", i);
    if (fails) { printf("outpost_caps_test: %d FAILED\n", fails); return 1; }
    printf("outpost_caps_test: ok\n");
    return 0;
}
