/* Host: gcc -std=gnu17 -O2 -Wall -Wextra -Werror -Isrc -Ithird_party/SH4DER-PVR/third_party/sh4zam/include tests/firefight_skills_test.c -lm
 * OUTPOST O3 (Halo: DCE DEPARTURE): the bots' 12 skills (src/firefight_allies_skills.h) and what they change in the allies' AI (src/firefight_allies.h): ranges, the
 * MEDIC's revive, the RUNNER's flank, the capped numbers through src/outpost_caps.h, the marine rule, the ENGINEER's refill. An all-zero record is today's bot. */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "firefight_allies.h"
#include "outpost_roster_data.h"

static int failures, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { failures++; printf("FAIL %d: ", __LINE__); printf(__VA_ARGS__); puts(""); } } while (0)
static int near(float a, float b) { return fabsf(a - b) < 1e-4f; }

static ffs_bot_t make(int skill, int kind, int companion, int affinity, int medbay) {
    const ffs_row_t r = { (uint8_t)skill, (uint8_t)kind, FFS_NO_WEAPON, FFB_PREF_IF_NOBODY, (uint8_t)companion, (uint8_t)affinity, (uint8_t)medbay, FFS_NO_DRIVE_SKILL };
    ffs_bot_t b;
    ffs_resolve(1, &r, &b);
    return b;
}

/* one bot (slot 1) fighting one enemy straight ahead: the plan the tactics make on its first tick */
static int first_want(const ffs_bot_t *skill, float enemy_wu) {
    static ffa_t a;
    memset(&a, 0, sizeof(a));
    ffa_init(&a, 2);
    if (skill) a.skill[0] = *skill;
    ffa_bot_view_t v;
    memset(&v, 0, sizeof(v));
    v.pos[0] = 1.0f; v.health_fraction = v.fit = 1.0f;
    v.enemy_pos[0] = 1.0f + enemy_wu; v.enemy_distance = enemy_wu; v.enemy_near_body = 1e9f;
    for (int i = 0; i < FFA_BOTS; i++) v.enemy_near_bots[i] = 1e9f;
    ffa_bot_plan_t p;
    ffa_bot_decide(&a, 1, &v, -1, &p);
    ffa_bot_tactics(&a, 1, &v, 0.033f, &a.tac[0], &p);
    return p.want;
}

int main(void) {
    /* the table: 12 skills, a word each, none twice */
    for (int s = 1; s < FFS_SKILLS; s++) {
        CHECK(ffs_skills[s].word[0] != 0, "skill %d has a word", s);
        for (int t = 1; t < s; t++) CHECK(strcmp(ffs_skills[s].word, ffs_skills[t].word) != 0, "skills %d and %d share a word", s, t);
        CHECK(ffs_skills[s].fight_wu == 0.0f || ffs_skills[s].too_close_wu < ffs_skills[s].fight_wu || ffs_skills[s].too_close_wu == 0.0f, "skill %d: too close below its fight range", s);
    }
    CHECK(FFS_SKILLS - 1 == 12, "twelve skills (plan 3.1)");

    /* OUTPOST off, or a zero record: nothing changes */
    ffs_bot_t z;
    const ffs_row_t runner = { FFS_RUNNER, FFS_MARINE, FFS_NO_WEAPON, 0, 0, 4, 3, FFS_NO_DRIVE_SKILL };
    ffs_resolve(0, &runner, &z);
    const ffs_bot_t zero = { 0 };
    CHECK(!memcmp(&z, &zero, sizeof(z)), "OUTPOST off: an all-zero record");
    CHECK(near(ffs_revive_time(&z), 1.0f) && near(ffs_fight_wu(&z, FFA_FIGHT_WU), FFA_FIGHT_WU) && near(ffs_player_revive_time(0, 3), 1.0f), "zero record: today's numbers");
    CHECK(first_want(NULL, 20.0f) == FFA_WANT_ADVANCE && first_want(NULL, 12.0f) != FFA_WANT_ADVANCE, "today's bot: walks in from 20 wu, fights from 12");

    /* capped numbers (03's outpost_caps.h): RUNNER +10 % speed, MEDIC -25 % revive, GUNNER +10 % turret aim, MED BAY, affinity; the marine rule is a penalty on top */
    ffs_bot_t b = make(FFS_RUNNER, FFS_SPARTAN, 0, 0, 0);
    CHECK(near(b.speed, 1.10f) && near(b.health, 1.0f), "RUNNER Spartan: speed 1.10 (got %.3f)", (double)b.speed);
    b = make(FFS_RUNNER, FFS_MARINE, 0, 0, 0);
    CHECK(near(b.speed, 1.10f * 0.9f) && near(b.health, 0.8f), "RUNNER marine: 1.10 x 0.9 speed, 0.8 health (got %.3f %.3f)", (double)b.speed, (double)b.health);
    b = make(FFS_ANCHOR, FFS_MARINE, 1, 0, 0);
    CHECK(near(b.speed, 1.0f) && near(b.health, 1.0f), "REEF (a companion marine) keeps today's speed and health");
    b = make(FFS_MEDIC, FFS_SPARTAN, 0, 0, 0);
    CHECK(near(b.revive_time, 0.75f), "MEDIC: revive time x0.75 (got %.3f)", (double)b.revive_time);
    b = make(FFS_MEDIC, FFS_SPARTAN, 0, 4, 3);
    CHECK(near(b.revive_time, 0.60f), "MEDIC + T4 + MED BAY 3: clamped at -40 %% (got %.3f)", (double)b.revive_time);
    CHECK(near(ffs_player_revive_time(1, 2), 0.70f), "the player with MED BAY 2: x0.70");
    b = make(FFS_GUNNER, FFS_SPARTAN, 0, 0, 0);
    CHECK(near(b.turret_error, 1.0f / 1.1f) && near(b.aim_error, 1.0f) && ffs_has(&b, FFS_F_TURRET_FIRST), "GUNNER: turret error / 1.1, turret first");
    b = make(FFS_RIFLEMAN, FFS_SPARTAN, 0, 3, 0);
    CHECK(near(b.aim_error, 1.0f / 1.05f), "affinity T3: +5 %% accuracy");
    for (int s = 1; s < FFS_SKILLS; s++)
        for (int kind = 0; kind < 2; kind++) {
            b = make(s, kind, 0, 4, 3);
            CHECK(b.speed <= 1.10f + 1e-4f && b.aim_error >= 1.0f / 1.1f - 1e-4f && b.turret_error >= 1.0f / 1.1f - 1e-4f && b.revive_time >= 0.60f - 1e-4f, "skill %d kind %d: every capped stat inside its cap at the top of every source", s, kind);
        }

    /* weapons: the skill's unless the row names one; DEMO one grenade more */
    CHECK(make(FFS_SNIPER, 0, 0, 0, 0).weapon == FFS_W_SNIPER && make(FFS_SHOTGUN, 0, 0, 0, 0).weapon == FFS_W_SHOTGUN && make(FFS_DEMO, 0, 0, 0, 0).weapon == FFS_W_ROCKET, "the skills' weapons");
    CHECK(make(FFS_DEMO, 0, 0, 0, 0).grenades_add == 1, "DEMO: +1 grenade");
    /* the roster (src/outpost_roster_data.h): its skill names are this table's words in order, every row resolves, the companions keep today's speed and health */
    CHECK(sizeof(opr_skill_names) / sizeof(opr_skill_names[0]) == FFS_SKILLS - 1, "the roster names 12 skills");
    for (unsigned k = 0; k + 1 < FFS_SKILLS; k++) CHECK(!strcmp(opr_skill_names[k], ffs_skills[k + 1].word), "roster skill %u is %s", k, ffs_skills[k + 1].word);
    for (unsigned i = 0; i < OPR_COUNT; i++) {
        const opr_row_t *o = &opr_rows[i];
        const int companion = i < 3;
        const ffs_row_t r = ffs_row_from_roster(o->skill, o->kind == OPR_KIND_MAR, o->pref_weapon, o->drive_pref, o->drive_skill, companion);
        ffs_resolve(1, &r, &b);
        CHECK(b.skill == o->skill + 1u && b.weapon == o->pref_weapon && b.drive_skill == o->drive_skill && b.drive_pref == o->drive_pref, "%s resolves from its row", o->callsign);
        const int marine = o->kind == OPR_KIND_MAR && !companion;
        CHECK(near(b.health, marine ? 0.8f : 1.0f), "%s health %.2f", o->callsign, (double)b.health);
    }
    const opr_row_t *kiln = &opr_rows[1];
    const ffs_row_t kr = ffs_row_from_roster(kiln->skill, 0, kiln->pref_weapon, kiln->drive_pref, kiln->drive_skill, 1);
    ffs_resolve(1, &kr, &b);
    CHECK(!strcmp(kiln->callsign, "KILN") && b.skill == FFS_GUNNER && b.weapon == FFS_W_SHOTGUN && near(b.speed, 1.0f), "KILN: GUNNER, the shotgun, today's speed");
    CHECK(!strcmp(ffs_variant_suffix(FFS_W_RIFLE), " assault rifle") && !strcmp(ffs_variant_suffix(FFS_W_ROCKET), " rocket launcher") && ffs_variant_suffix(FFS_NO_WEAPON) == NULL, "variant suffixes");

    /* ranges: the SNIPER holds back (no walk-in from 20 wu), the SHOTGUN closes in (walks in from 12) */
    b = make(FFS_SNIPER, 0, 0, 0, 0);
    CHECK(first_want(&b, 20.0f) != FFA_WANT_ADVANCE, "SNIPER fights from 20 wu");
    b = make(FFS_SHOTGUN, 0, 0, 0, 0);
    CHECK(first_want(&b, 12.0f) == FFA_WANT_ADVANCE, "SHOTGUN walks in from 12 wu");

    /* RUNNER: strafe after strafe (never the crouched stand) */
    {
        static ffa_t a;
        memset(&a, 0, sizeof(a));
        ffa_init(&a, 2);
        a.skill[0] = make(FFS_RUNNER, FFS_SPARTAN, 0, 0, 0);
        ffa_bot_view_t v;
        memset(&v, 0, sizeof(v));
        v.pos[0] = 1.0f; v.health_fraction = v.fit = 1.0f; v.enemy_pos[0] = 8.0f; v.enemy_distance = 7.0f;
        int stands = 0, strafes = 0;
        for (int t = 0; t < 600; t++) {
            ffa_bot_plan_t p;
            ffa_bot_decide(&a, 1, &v, -1, &p);
            ffa_bot_tactics(&a, 1, &v, 0.033f, &a.tac[0], &p);
            stands += p.want == FFA_WANT_FIGHT; strafes += p.want == FFA_WANT_STRAFE;
        }
        CHECK(stands == 0 && strafes > 500, "RUNNER: %d stands, %d strafes in 20 s", stands, strafes);
    }

    /* MEDIC: goes to a downed bot's body (a plain bot leaves it to the player), and revives it faster */
    {
        static ffa_t a;
        memset(&a, 0, sizeof(a));
        ffa_init(&a, 3);
        const float body[3] = { 5.0f, 0.0f, 0.0f };
        a.bot[1].actor = 1;
        ffa_bot_died(&a, 2, body);
        ffa_bot_view_t v;
        memset(&v, 0, sizeof(v));
        v.pos[0] = 0.0f; v.health_fraction = v.fit = 1.0f; v.enemy_distance = v.enemy_near_body = 1e9f;
        for (int i = 0; i < FFA_BOTS; i++) v.enemy_near_bots[i] = 1e9f;
        ffa_bot_plan_t p;
        ffa_bot_decide(&a, 1, &v, -1, &p);
        CHECK(p.want == FFA_WANT_FOLLOW, "a plain bot leaves the downed bot to the player");
        a.skill[0] = make(FFS_MEDIC, FFS_SPARTAN, 0, 0, 0);
        ffa_bot_decide(&a, 1, &v, -1, &p);
        CHECK(p.want == FFA_WANT_GO_REVIVE && near(p.goal[0], 5.0f), "the MEDIC goes to it");
        v.enemy_near_bots[1] = 2.0f;
        ffa_bot_decide(&a, 1, &v, -1, &p);
        CHECK(p.want == FFA_WANT_FOLLOW, "... not with an enemy at the body");
        /* the revive: crouched in the circle, 5 s x 0.75 */
        a.bot[0].actor = 0; a.bot[0].crouched = 1; memcpy(a.bot[0].pos, body, sizeof(body));
        a.player_pos[0] = 50.0f;
        int res[FFA_BOTS + 1], ticks = 0;
        for (; ticks < 400; ticks++) { ffa_step(&a, 0.05f, res); if (res[2] == FFV_EV_REVIVED) break; }
        CHECK(ticks + 1 >= 75 && ticks + 1 <= 76, "MEDIC revive in 3.75 s (75 to 76 ticks of 0.05 s: float steps, got %d)", ticks + 1);
        /* the MEDIC is the player's reviver from twice as far */
        static ffa_t c;
        memset(&c, 0, sizeof(c));
        ffa_init(&c, 3);
        c.bot[0].actor = 0; c.bot[1].actor = 1; c.bot[0].pos[0] = 3.0f; c.bot[1].pos[0] = 5.0f;
        CHECK(ffa_pick_reviver(&c, (float[3]){ 0, 0, 0 }, NULL) == 0, "the nearer bot revives");
        c.skill[1] = make(FFS_MEDIC, FFS_SPARTAN, 0, 0, 0);
        CHECK(ffa_pick_reviver(&c, (float[3]){ 0, 0, 0 }, NULL) == 1, "the MEDIC at 5 wu before a bot at 3");
    }

    /* the player's revive with the MED BAY */
    {
        static ffa_t a;
        memset(&a, 0, sizeof(a));
        ffa_init(&a, 3);
        a.player_revive_time = ffs_player_revive_time(1, 1);
        const float body[3] = { 0, 0, 0 };
        a.bot[0].actor = 0;
        ffa_bot_died(&a, 1, body);
        a.player_crouched = 1;
        int res[FFA_BOTS + 1], ticks = 0;
        for (; ticks < 400; ticks++) { ffa_step(&a, 0.05f, res); if (res[1] == FFV_EV_REVIVED) break; }
        CHECK(ticks + 1 >= 85 && ticks + 1 <= 86, "the player with MED BAY 1 revives in 4.25 s (got %d ticks)", ticks + 1);
    }

    /* ENGINEER: 4 s idle within 3 wu of the player, nobody within 15: one refill, then not again until the wave ends */
    {
        ffs_refill_t r = { 0 };
        const ffs_bot_t e = make(FFS_ENGINEER, FFS_SPARTAN, 0, 0, 0), plain = make(FFS_RIFLEMAN, FFS_SPARTAN, 0, 0, 0);
        int got = 0, t;
        for (t = 0; t < 200 && !got; t++) got = ffs_refill_step(&r, &e, 0.05f, 2.0f, 40.0f);
        CHECK(got && t >= 80 && t <= 81, "ENGINEER refills after 4 s (tick %d)", t);
        got = 0;
        for (t = 0; t < 400; t++) got |= ffs_refill_step(&r, &e, 0.05f, 2.0f, 40.0f);
        CHECK(!got, "once a wave");
        ffs_refill_wave(&r);
        for (t = 0; t < 400; t++) got |= ffs_refill_step(&r, &e, 0.05f, 2.0f, 10.0f);
        CHECK(!got, "not with an enemy 10 wu away");
        ffs_refill_t q = { 0 };
        for (t = 0; t < 400; t++) got |= ffs_refill_step(&q, &plain, 0.05f, 2.0f, 40.0f);
        CHECK(!got, "a RIFLEMAN never refills");
    }

    printf("firefight_skills_test: %d checks, %d failures\n", checks, failures);
    if (!failures) printf("firefight_skills_test: ok\n");
    return failures ? 1 : 0;
}
