/* tests/outpost_affinity_test: src/outpost_affinity.h (OUTPOST affinity, docs/archive/outpost/OUTPOST.md 3.2): the tiers, every gain and its x1.5, the +8 a run cap, the TAG point window,
 * the commit (walk-in cap, the reward entry), the benefits per tier against the 10 % cap, the last stand once a run, the romance gate. */
#include <stdio.h>
#include <string.h>
#include "outpost_affinity.h"

static int failures;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)

int main(void) {
    /* tiers */
    CHECK(oaf_tier(0) == OAF_STRANGER && oaf_tier(19) == OAF_STRANGER && oaf_tier(20) == OAF_ACQUAINTED && oaf_tier(44) == OAF_ACQUAINTED && oaf_tier(45) == OAF_TRUSTED);
    CHECK(oaf_tier(69) == OAF_TRUSTED && oaf_tier(70) == OAF_CLOSE && oaf_tier(89) == OAF_CLOSE && oaf_tier(90) == OAF_BONDED && oaf_tier(100) == OAF_BONDED && oaf_tier(255) == OAF_BONDED);
    CHECK(oaf_to_next(0) == 20 && oaf_to_next(19) == 1 && oaf_to_next(20) == 25 && oaf_to_next(89) == 1 && oaf_to_next(90) == 0 && oaf_to_next(100) == 0);
    CHECK(!strcmp(oaf_tier_name[oaf_tier(50)], "TRUSTED") && !strcmp(oaf_tier_name[OAF_BONDED], "BONDED"));
    CHECK(OAF_BOTS == 21 && OAF_SIM == 20 && OAF_WALKIN_MAX < oaf_tier_min[OAF_CLOSE] && OAF_SIM_START == oaf_tier_min[OAF_TRUSTED]);

    /* interests */
    CHECK(oaf_overlap(0x0005, 0x0004) && !oaf_overlap(0x0005, 0x000a) && !oaf_overlap(0, 0xffff));

    /* the gains: no interests overlap */
    uint16_t bot_int[OAF_BOTS];
    for (int b = 0; b < OAF_BOTS; b++) bot_int[b] = (uint16_t)(1u << (b % 16));
    oaf_run_t r;
    oaf_run_begin(&r, 0x8000u, bot_int);   /* bit 15: only bots 15 overlaps (and 31 mod 16 is out of range) */
    CHECK(r.overlap[15] == 1 && r.overlap[0] == 0 && r.overlap[14] == 0 && r.overlap[OAF_SIM] == 0);
    oaf_wave_won(&r, 0x7u);                                 /* bots 0, 1, 2: +1 each */
    CHECK(r.half[0] == 2 && r.half[1] == 2 && r.half[2] == 2 && r.half[3] == 0);
    oaf_revived(&r, 1);                                     /* +2 */
    CHECK(r.half[1] == 6);
    oaf_wave_won(&r, 1u << 15);                             /* an overlapping bot: 2 half points x1.5 = 3 */
    CHECK(r.half[15] == 3);
    oaf_revived(&r, 15);                                    /* 4 x 1.5 = 6 */
    CHECK(r.half[15] == 9);
    oaf_wave_won(&r, 1u << OAF_SIM);                        /* the reward entry never gains */
    CHECK(r.half[OAF_SIM] == 0);
    CHECK(oaf_gain_half(&r, -1, 2) == 0 && oaf_gain_half(&r, OAF_BOTS, 2) == 0);

    /* the run cap: +8 points (16 half points) whatever happens */
    oaf_run_begin(&r, 0, bot_int);
    for (int i = 0; i < 50; i++) { oaf_wave_won(&r, 1u); oaf_revived(&r, 0); }
    CHECK(r.half[0] == OAF_RUN_CAP_HALF);
    CHECK(oaf_commit(&r, 0, 10, 0) == 18);
    CHECK(oaf_commit(&r, 0, 96, 0) == 100);                  /* the byte stops at 100 */
    CHECK(oaf_commit(&r, 0, 66, 1) == 69);                   /* a walk-in stops at TRUSTED */
    CHECK(oaf_commit(&r, 0, 80, 1) == 80);                   /* ... and a byte already over is not lowered */
    CHECK(oaf_commit(&r, 5, 33, 0) == 33);                   /* a bot that did nothing: unchanged */
    CHECK(oaf_commit(&r, OAF_SIM, 45, 0) == 45 && oaf_commit(&r, -1, 7, 0) == 7);
    /* an overlapping bot hits the same cap */
    oaf_run_begin(&r, 1, bot_int);
    for (int i = 0; i < 50; i++) oaf_wave_won(&r, 1u);
    CHECK(r.half[0] == OAF_RUN_CAP_HALF);
    /* half points round up at the commit: three waves = 3 points; a lone TAG point (half) = 1 */
    oaf_run_begin(&r, 0, bot_int);
    oaf_wave_won(&r, 2u); oaf_wave_won(&r, 2u); oaf_wave_won(&r, 2u);
    CHECK(oaf_commit(&r, 1, 0, 0) == 3);
    oaf_run_begin(&r, 0, bot_int);
    oaf_player_hit(&r, 7, 10.0f);
    CHECK(oaf_bot_kill(&r, 3, 7, 11.0f) == 1 && r.half[3] == 1 && oaf_commit(&r, 3, 0, 0) == 1);
    CHECK(oaf_tier_up(19, 20) == OAF_ACQUAINTED && oaf_tier_up(20, 25) == -1 && oaf_tier_up(44, 71) == OAF_CLOSE && oaf_tier_up(90, 100) == -1);

    /* chat topics: +1 the first time, at most 3 topics a bot a run */
    oaf_run_begin(&r, 0, bot_int);
    CHECK(oaf_chat_topic(&r, 4, 3) == 1 && r.half[4] == 2);
    CHECK(oaf_chat_topic(&r, 4, 3) == 0 && r.half[4] == 2);   /* the same topic again pays nothing */
    CHECK(oaf_chat_topic(&r, 4, 5) == 1 && oaf_chat_topic(&r, 4, 9) == 1 && r.half[4] == 6);
    CHECK(oaf_chat_topic(&r, 4, 11) == 0 && r.half[4] == 6);  /* the fourth topic is free talk */
    CHECK(oaf_chat_topic(&r, 5, 3) == 1);                     /* another bot has its own count */
    CHECK(oaf_chat_topic(&r, 4, 40) == 0 && oaf_chat_topic(&r, -1, 1) == 0 && oaf_chat_topic(&r, OAF_SIM, 1) == 0);

    /* tag-team: inside 2 s on the same target */
    oaf_run_begin(&r, 0, bot_int);
    oaf_player_hit(&r, 9, 5.0f);
    CHECK(oaf_bot_kill(&r, 0, 8, 5.5f) == 0);                 /* another target */
    CHECK(oaf_bot_kill(&r, 0, 9, 7.1f) == 0);                 /* too late */
    CHECK(oaf_bot_kill(&r, 0, 9, 4.0f) == 0);                 /* before the hit (clocks do not run back) */
    CHECK(oaf_bot_kill(&r, 0, 9, 6.9f) == 1 && r.tag_points[0] == 1);
    CHECK(oaf_bot_kill(&r, 0, 9, 7.0f) == 0);                 /* one TAG per hit */
    oaf_player_hit(&r, 10, 20.0f);
    CHECK(oaf_bot_kill(&r, 0, 10, 22.0f) == 1 && r.tag_points[0] == 2);   /* exactly 2 s counts */
    CHECK(oaf_bot_kill(&r, 0, -1, 20.5f) == 0);
    CHECK(oaf_tag_score(&r, 0, 0) == 20 && oaf_tag_score(&r, 0, 19) == 20);   /* STRANGER: x1.00 */
    CHECK(oaf_tag_score(&r, 0, 20) == 25 && oaf_tag_score(&r, 0, 95) == 25);  /* ACQUAINTED and up: x1.25 */
    CHECK(oaf_tag_score(&r, 1, 99) == 0 && oaf_tag_score(&r, -1, 99) == 0);

    /* the benefits: cumulative per tier, every one inside the 10 % cap */
    for (unsigned a = 0; a <= 100; a += 5) {
        const oaf_perks_t p = oaf_perks(a);
        const int pm_a = p.accuracy_pm < 0 ? -p.accuracy_pm : p.accuracy_pm, pm_r = p.revive_pm < 0 ? -p.revive_pm : p.revive_pm;
        CHECK(pm_a <= OAF_PERK_CAP_PM && pm_r <= OAF_PERK_CAP_PM && p.tag_team_x100 >= 100 && p.tag_team_x100 <= 125);
        CHECK(p.uses_tag == 1);
    }
    CHECK(oaf_perks(0).tag_team_x100 == 100 && oaf_perks(20).tag_team_x100 == 125);
    CHECK(oaf_perks(44).accuracy_pm == 0 && oaf_perks(45).accuracy_pm == 50 && oaf_perks(45).follow_once == 1 && oaf_perks(44).follow_once == 0);
    CHECK(oaf_perks(69).revive_pm == 0 && oaf_perks(69).deep_topics == 0 && oaf_perks(70).revive_pm == -100 && oaf_perks(70).deep_topics == 1 && oaf_perks(89).last_stand == 0);
    CHECK(oaf_perks(90).last_stand == 1 && oaf_perks(100).revive_pm == -100);
    CHECK(oaf_accuracy_scale_pm(0) == 1000 && oaf_accuracy_scale_pm(45) == 1050 && oaf_accuracy_scale_pm(100) == 1050);
    CHECK(oaf_revive_scale_pm(0, 0) == 1000 && oaf_revive_scale_pm(0, 1) == 750 && oaf_revive_scale_pm(70, 0) == 900 && oaf_revive_scale_pm(70, 1) == 650 && oaf_revive_scale_pm(90, 1) == 650);
    CHECK(oaf_revive_scale_pm(100, 1) >= 600);                /* the plan's floor of -40 % */
    /* a walk-in (capped at 69) never reaches the deep perks */
    CHECK(oaf_perks(oaf_commit(&r, 0, 66, 1)).deep_topics == 0 && oaf_perks(oaf_commit(&r, 0, 66, 1)).last_stand == 0);
    CHECK(OAF_SIM_START == 45 && oaf_perks(OAF_SIM_START).accuracy_pm == 50);

    /* the last stand: BONDED only, once a run per bot */
    oaf_run_begin(&r, 0, bot_int);
    CHECK(oaf_last_stand(&r, 2, 89) == 0);
    CHECK(oaf_last_stand(&r, 2, 90) == 1 && oaf_last_stand(&r, 2, 90) == 0);
    CHECK(oaf_last_stand(&r, 12, 100) == 1 && oaf_last_stand(&r, 20, 100) == 1 && oaf_last_stand(&r, -1, 100) == 0 && oaf_last_stand(&r, 21, 100) == 0);
    oaf_run_begin(&r, 0, bot_int);
    CHECK(oaf_last_stand(&r, 2, 90) == 1);                    /* a new run: available again */

    /* the romance gate: switch, CLOSE or more, the bot's flag, the player's gender in the mask, never a walk-in */
    CHECK(oaf_flirt_allowed(1, 70, 1, 3u, OAF_GENDER_MALE, 0) && oaf_flirt_allowed(1, 70, 1, 3u, OAF_GENDER_FEMALE, 0));
    CHECK(!oaf_flirt_allowed(0, 100, 1, 3u, OAF_GENDER_MALE, 0));            /* the switch is off */
    CHECK(!oaf_flirt_allowed(1, 69, 1, 3u, OAF_GENDER_MALE, 0));             /* TRUSTED is not enough */
    CHECK(!oaf_flirt_allowed(1, 100, 0, 3u, OAF_GENDER_MALE, 0));            /* the bot does not flirt */
    CHECK(oaf_flirt_allowed(1, 90, 1, 1u, OAF_GENDER_MALE, 0) && !oaf_flirt_allowed(1, 90, 1, 1u, OAF_GENDER_FEMALE, 0));
    CHECK(oaf_flirt_allowed(1, 90, 1, 2u, OAF_GENDER_FEMALE, 0) && !oaf_flirt_allowed(1, 90, 1, 2u, OAF_GENDER_MALE, 0));
    CHECK(!oaf_flirt_allowed(1, 90, 1, 0u, OAF_GENDER_FEMALE, 0));
    CHECK(!oaf_flirt_allowed(1, 90, 1, 3u, OAF_GENDER_MALE, 1));             /* a walk-in never */

    /* the size of the per run tracker stays small (static in level.c) */
    CHECK(sizeof(oaf_run_t) <= 256);

    if (failures) { printf("outpost_affinity_test: %d failures\n", failures); return 1; }
    printf("outpost_affinity_test: ok\n");
    return 0;
}
