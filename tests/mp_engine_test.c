/* Host test of src/mp_engine.h (MULTIPLAYER Slayer / Team Slayer rules, OpenCE 1:1; docs/archive/multiplayer/MP_PORT_PLAN.md S1). Run by tests/test_mp_engine.py. */
#include <math.h>
#include <stdio.h>
#include "mp_engine.h"

static int failures;
#define CHECK(c, msg) do { if (!(c)) { failures++; fprintf(stderr, "FAIL %s:%d %s\n", __FILE__, __LINE__, msg); } } while (0)
#define NEAR(a, b) (fabsf((a) - (b)) < 1e-4f)

static float fixed_rnd_value;
static float fixed_rnd(void *u) { (void)u; return fixed_rnd_value; }

static void variants(void) {
    mp_variant_t s, t;
    mp_variant_slayer(&s, 0);
    mp_variant_slayer(&t, 1);
    CHECK(!s.teams && s.score_to_win == 15 && s.respawn_time == 0 && s.suicide_penalty == 300, "build_game_variant_slayer: 15, respawn 0, suicide 300");
    CHECK(t.teams && t.score_to_win == 50 && t.respawn_time == 300 && t.suicide_penalty == 300, "build_game_variant_team_slayer: 50, respawn 300");
    CHECK(s.motion_sensor && s.friendly_navpoints && !s.no_death_bonus && !s.no_kill_penalty && !s.kill_in_order && s.time_limit_min == 0, "slayer flags");
}

static void teams(void) {
    mp_variant_t v; mp_game_t g;
    mp_variant_slayer(&v, 0);
    mp_game_init(&g, &v, 8, NULL);
    int ok = 1;
    for (int i = 0; i < 8; i++) ok &= g.p[i].team == i && g.p[i].speed == 1.0f && g.p[i].in_game;
    CHECK(ok, "free for all: team = slot, speed 1");
    mp_variant_slayer(&v, 1);
    mp_game_init(&g, &v, 5, NULL);
    CHECK(g.p[0].team == 0 && g.p[1].team == 1 && g.p[2].team == 0 && g.p[4].team == 0, "team: next_team_index alternates from red");
    int8_t tm[8];
    mp_teams_fill(tm, 8, 1);
    mp_game_init(&g, &v, 8, tm);
    int blue = 0; for (int i = 0; i < 8; i++) blue += g.p[i].team;
    CHECK(g.p[0].team == 1 && blue == 4, "player on blue, 4 a side");
    mp_game_init(&g, &v, 9, NULL);
    CHECK(g.count == MP_MAX_PLAYERS, "cap 8 players");
}

static void kills(void) {
    mp_variant_t v; mp_game_t g;
    mp_variant_slayer(&v, 0);
    mp_game_init(&g, &v, 4, NULL);
    mp_kill_msgs_t m = mp_player_killed(&g, 0, 1);
    CHECK(g.p[0].score == 1 && g.team_score[0] == 1 && g.p[0].kills == 1, "enemy kill +1");
    CHECK(NEAR(g.p[0].speed, 0.98f) && NEAR(g.p[1].speed, 1.1f), "update_speed_for_score: killer -0.02, dead +0.1");
    CHECK(g.p[1].respawn_timer == 90 && g.p[1].deaths == 1 && !g.p[1].alive, "enemy kill: respawn 0 -> at least 90 ticks");
    CHECK(m.to_dead == MP_MSG_KILLED_BY_PLAYER && m.to_killer == MP_MSG_KILLED_ENEMY, "kill messages");
    m = mp_player_killed(&g, 2, 2);
    CHECK(g.p[2].score == -1 && g.p[2].suicides == 1 && g.p[2].respawn_timer == 300 && m.to_dead == MP_MSG_KILLED_BY_SELF, "suicide -1, + suicide penalty 300");
    CHECK(NEAR(g.p[2].speed, 1.0f), "suicide: no speed change");
    m = mp_player_killed(&g, MP_NONE, 3);
    CHECK(g.p[3].score == 0 && g.p[3].respawn_timer == 300 && m.to_dead == MP_MSG_KILLED_BY_UNKNOWN && m.to_killer == MP_MSG_NONE, "fall: no score, penalty 300");
    for (int k = 0; k < 3; k++) {   /* the dead player's speed tops out at 1.5 */
        g.tick += 200; mp_player_killed(&g, 0, 1);
    }
    for (int k = 0; k < 6; k++) { g.tick += 200; mp_player_killed(&g, 0, 1); }
    CHECK(NEAR(g.p[1].speed, 1.5f) && NEAR(g.p[0].speed, 0.9f), "speed clamps 0.9 .. 1.5");
    /* the killer's speed comes down from over 1 by 0.15 more (to no less than 1) */
    g.p[3].speed = 1.3f;
    mp_player_killed(&g, 3, 2);
    CHECK(NEAR(g.p[3].speed, 1.13f), "killer over 1: -0.02 then -0.15");

    /* team game: betrayal */
    mp_variant_slayer(&v, 1);
    mp_game_init(&g, &v, 4, NULL);   /* 0 red, 1 blue, 2 red, 3 blue */
    m = mp_player_killed(&g, 0, 2);
    CHECK(g.team_score[0] == -1 && g.p[0].score == -1 && g.p[0].betrayals == 1, "betrayal -1 to the team");
    CHECK(g.p[2].respawn_timer == 600 && m.to_dead == MP_MSG_KILLED_BY_FRIENDLY && m.to_killer == MP_MSG_KILLED_FRIENDLY, "betrayal: 300 + 300 suicide penalty");
    CHECK(v.friendly_fire == 1 && v.betrayal_penalty == 0 && g.betrayal[0] == 0, "game_variant_options_default: friendly fire on, betrayal penalty 0");
    m = mp_player_killed(&g, 1, 0);
    CHECK(g.team_score[1] == 1 && g.p[0].respawn_timer == 300, "team kill: respawn 300");
    /* the betrayal penalty (game_engine.c:5088-5098): friendly_fire_penalty 5 s */
    v.betrayal_penalty = 5 * MP_TICKS_PER_SECOND;
    mp_game_init(&g, &v, 4, NULL);
    mp_player_killed(&g, 0, 2);   /* red kills red */
    CHECK(g.betrayal[0] == 150 && g.p[2].respawn_timer == 600, "betrayal: the killer's penalty set, the dead's timer as before");
    mp_player_killed(&g, 1, 0);   /* the team killer dies to an enemy */
    CHECK(g.p[0].respawn_timer == 300 + 150 && g.betrayal[0] == 0, "his next respawn 150 ticks later, the penalty spent");
    mp_player_killed(&g, 1, 0);
    CHECK(g.p[0].respawn_timer == 300, "once only");
    mp_player_killed(&g, 2, 2);   /* a suicide sets no penalty */
    CHECK(g.betrayal[2] == 0, "suicide: no betrayal penalty");
    mp_variant_slayer(&v, 0); v.betrayal_penalty = 150;
    mp_game_init(&g, &v, 4, NULL);
    mp_player_killed(&g, 0, 2);
    CHECK(g.betrayal[0] == 0, "free for all: every kill an enemy kill, no penalty");
}

static void sprees(void) {
    mp_variant_t v; mp_game_t g;
    mp_variant_slayer(&v, 0);
    mp_game_init(&g, &v, 3, NULL);
    g.tick = 1000;
    CHECK(mp_player_killed(&g, 0, 1).to_killer == MP_MSG_KILLED_ENEMY, "first kill");
    g.tick += 100;
    CHECK(mp_player_killed(&g, 0, 2).to_killer == MP_MSG_DOUBLE_KILL, "double inside 120 ticks");
    g.tick += 120;
    CHECK(mp_player_killed(&g, 0, 1).to_killer == MP_MSG_TRIPLE_KILL, "triple at 120 ticks exactly");
    g.tick += 100;
    CHECK(mp_player_killed(&g, 0, 2).to_killer == MP_MSG_MULTI_KILL, "4: multi");
    g.tick += 121;
    CHECK(mp_player_killed(&g, 0, 1).to_killer == MP_MSG_FIVE_IN_ROW, "121 ticks later: chain broken, 5 in a row");
    int msg = 0;
    for (int k = 6; k <= 15; k++) { g.tick += 500; msg = mp_player_killed(&g, 0, 1 + (k & 1)).to_killer; if (k == 10) CHECK(msg == MP_MSG_TEN_IN_ROW, "10 in a row"); if (k == 11) CHECK(msg == MP_MSG_KILLED_ENEMY, "11"); }
    CHECK(msg == MP_MSG_TEN_IN_ROW, "15: the tenth message again (OpenCE: every multiple of 5 past 5)");
    mp_player_killed(&g, 1, 0);
    CHECK(g.p[0].kills_in_a_row == 0 && g.p[0].multiple_kills == 0 && g.p[0].last_kill_tick == MP_NONE, "death resets the spree");
}

static void spawning(void) {
    mp_variant_t v; mp_game_t g;
    int snd;
    mp_variant_slayer(&v, 0);
    mp_game_init(&g, &v, 2, NULL);
    CHECK(mp_should_spawn(&g, 1, &snd) && snd == MP_SND_NONE, "first spawn at once in the first ticks");
    g.tick = 40;
    mp_player_killed(&g, 0, 1);   /* timer 90 */
    int sounds[4] = {0}, spawned_at = -1, countdowns = 0;
    for (int t = 0; t < 200; t++) {
        const int s = mp_should_spawn(&g, 1, &snd);
        if (snd == MP_SND_COUNTDOWN) sounds[countdowns++ & 3] = g.p[1].respawn_timer + 1;
        if (snd == MP_SND_RESPAWN) sounds[3] = 1;
        if (s) { spawned_at = g.tick; break; }
        mp_tick(&g);
    }
    CHECK(countdowns == 3 && sounds[0] == 90 && sounds[1] == 60 && sounds[2] == 30 && sounds[3] == 1, "countdown sounds 90, 60, 30, respawn at 1");
    CHECK(spawned_at >= 40 + 89 && spawned_at < 40 + 89 + 32 && spawned_at % 32 == 1, "90 calls run the timer out, then the first gate tick (tick % 32 == slot)");
    mp_spawned(&g, 1);
    CHECK(g.p[1].alive, "spawned");
}

static void winning(void) {
    mp_variant_t v; mp_game_t g;
    mp_variant_slayer(&v, 0);
    mp_game_init(&g, &v, 3, NULL);
    for (int k = 0; k < 14; k++) { mp_player_killed(&g, 2, k & 1); mp_tick(&g); }
    CHECK(!g.over, "14 of 15");
    mp_player_killed(&g, 2, 0); mp_tick(&g);
    CHECK(g.over && mp_leader(&g) == 2 && mp_place(&g, 2, 0) == 0, "15 wins");
    CHECK(!mp_should_spawn(&g, 0, NULL), "no spawn after the end");
    mp_variant_slayer(&v, 1);
    mp_game_init(&g, &v, 4, NULL);
    for (int k = 0; k < 49; k++) mp_player_killed(&g, (k & 1) ? 1 : 3, 0);
    mp_tick(&g);
    CHECK(!g.over && g.team_score[1] == 49, "team 49");
    mp_player_killed(&g, 1, 2); mp_tick(&g);
    CHECK(g.over && mp_leader(&g) == 1 && mp_place(&g, 0, 1) == 1 && mp_place(&g, 3, 1) == 0, "team 50 wins");
    v.time_limit_min = 1;
    mp_game_init(&g, &v, 2, NULL);
    for (int t = 0; t < 60 * 30; t++) mp_tick(&g);
    CHECK(!g.over, "under a minute");
    mp_tick(&g);
    CHECK(g.over && mp_leader(&g) == MP_NONE, "time limit: tie 0-0");
}

static void ratings(void) {
    mp_variant_t v; mp_game_t g;
    mp_variant_slayer(&v, 0);
    mp_game_init(&g, &v, 3, NULL);
    float pos[3][3] = { {0, 0, 0}, {1, 0, 0}, {50, 0, 0} };
    uint8_t alive[3] = { 0, 1, 1 };
    const float p0[3] = { 0, 0, 0 }, p35[3] = { 4.5f, 0, 0 }, p10[3] = { 11, 0, 0 };
    CHECK(mp_distance_rating(&g, 0, p0, (const float (*)[3])pos, alive) == 0.0f, "enemy under 2 wu: 0");
    CHECK(NEAR(mp_distance_rating(&g, 0, p35, (const float (*)[3])pos, alive), 0.5f), "enemy 3.5 wu: (d - 2) / 3");
    CHECK(NEAR(mp_distance_rating(&g, 0, p10, (const float (*)[3])pos, alive), 1.0f), "enemy past 5 wu: 1");
    mp_start_t st[3] = {
        { { 0, 0, 0 }, 0, 0, { MP_GT_ALL_NORMAL, 0, 0, 0 } },
        { { 20, 0, 0 }, 0, 0, { MP_GT_CTF, 0, 0, 0 } },
        { { 30, 0, 0 }, 0, 0, { MP_GT_ALL_NORMAL, 0, 0, 0 } },
    };
    fixed_rnd_value = 0.25f;
    CHECK(mp_pick_start(&g, 0, st, 3, (const float (*)[3])pos, alive, NULL, fixed_rnd, NULL) == 2, "the CTF start is never a Slayer start; the enemy-free one wins");
    const uint8_t veh[3] = { 0, 0, 1 };
    CHECK(mp_pick_start(&g, 0, st, 3, (const float (*)[3])pos, alive, veh, fixed_rnd, NULL) == MP_NONE, "a vehicle on the start: 0");
    CHECK(mp_match_game_type(MP_GT_SLAYER, 1, (const int16_t[]){ MP_GT_ALL }) && mp_match_game_type(MP_GT_SLAYER, 1, (const int16_t[]){ MP_GT_ALL_NON_TEAM })
          && !mp_match_game_type(MP_GT_SLAYER, 2, (const int16_t[]){ MP_GT_RACE, MP_GT_NONE }), "match_game_type");
    /* team bonus: a team mate 3 wu away */
    mp_variant_slayer(&v, 1);
    mp_game_init(&g, &v, 3, NULL);   /* 0 red, 1 blue, 2 red */
    float tp[3][3] = { {0, 0, 0}, {100, 0, 0}, {3, 0, 0} };
    uint8_t ta[3] = { 0, 1, 1 };
    const float want = powf(1.0f - 2.0f * 0.2f, 0.6f) * 3.0f + 1.0f;
    CHECK(fabsf(mp_friendly_bonus(&g, 0, p0, (const float (*)[3])tp, ta) - want) < 0.05f * want, "friendly bonus pow(1 - (d-1) 0.2, 0.6) x 3 + 1 (shz_powf within 5 %)");
    CHECK(fabsf(mp_start_rating(&g, 0, &st[0], (const float (*)[3])tp, ta, 0) - want) < 0.05f * want, "team start rating = distance x bonus (team mate 3 wu: no penalty)");
    /* the edges: a mate at exactly 6 wu adds pow(0, 0.6) = 0 (no NaN), at 1 wu pow(1, 0.6) = 1 */
    tp[2][0] = 6.0f;
    const float edge6 = mp_friendly_bonus(&g, 0, p0, (const float (*)[3])tp, ta);
    CHECK(edge6 == edge6 && NEAR(edge6, 1.0f), "mate at 6 wu: bonus 1, finite");
    tp[2][0] = 1.0f;
    CHECK(fabsf(mp_friendly_bonus(&g, 0, p0, (const float (*)[3])tp, ta) - 4.0f) < 0.05f * 4.0f, "mate at 1 wu: bonus 4");
}

static void items(void) {
    CHECK(mp_item_period(0, 0) == 900 && mp_item_period(45, 0) == 1350 && mp_item_period(0, 120) == 3600 && mp_item_period(10, 120) == 300, "item period");
    CHECK(mp_item_due(0, 900) && !mp_item_due(1, 900) && mp_item_due(1800, 900), "item due on period multiples");
    CHECK(mp_grenade_pickup_kept(4, 0.99f) && mp_grenade_pickup_kept(8, 0.55f) && !mp_grenade_pickup_kept(8, 0.56f), "5+ players keep grenades at 0.55");
    CHECK(mp_spawn_grenade_max(4, 4) == 4 && mp_spawn_grenade_max(5, 4) == 2 && mp_spawn_grenade_max(8, 4) == 2, "spawn grenade max");
}

static void credit(void) {
    mp_variant_t v; mp_game_t g; mp_attackers_t u;
    mp_variant_slayer(&v, 0);
    mp_game_init(&g, &v, 4, NULL);
    g.tick = 1000;
    mp_attackers_clear(&u);
    mp_record_damage(&u, 1, 30.0f, 990);
    mp_record_damage(&u, 2, 80.0f, 995);
    CHECK(mp_credit_kill(&g, &u, 1, 0) == 1, "the killing blow's player gets it (its row counts, an enemy kill)");
    CHECK(mp_credit_kill(&g, &u, MP_NONE, 0) == 2, "a fall after shots: the recent enemy with the most damage");
    CHECK(mp_credit_kill(&g, &u, 0, 0) == 2, "a suicide after shots: the recent enemy with the most damage");
    g.tick = 1200;   /* rows of 990 / 995 are past 180 ticks: empty rows (NONE stamp, damage 0) win, no one gets it */
    CHECK(mp_credit_kill(&g, &u, MP_NONE, 0) == MP_NONE, "stale shots: no credit");
    CHECK(mp_credit_kill(&g, &u, 0, 0) == MP_NONE, "stale shots and a suicide: an empty row (OpenCE NONE stamp) wins, no one");
    mp_record_damage(&u, 3, 5.0f, 1100);
    mp_record_damage(&u, 0, 7.0f, 1150);   /* rows full: 1, 2, 3, 0 */
    mp_record_damage(&u, 1, 1.0f, 1190);   /* row found: 31 */
    CHECK(u.a[0].damage == 31.0f && u.a[0].tick == 1190, "same attacker adds up");
    /* a fifth attacker: replace the oldest row but the one with the most damage (rows: 1:31@1190, 2:80@995, 3:5@1100, 0:7@1150; keep 2; oldest other 3@1100) */
    mp_attackers_t x; mp_attackers_clear(&x);
    mp_record_damage(&x, 1, 31.0f, 1190); mp_record_damage(&x, 2, 80.0f, 995); mp_record_damage(&x, 3, 5.0f, 1100); mp_record_damage(&x, 0, 7.0f, 1150);
    mp_game_init(&g, &v, 5, NULL);
    mp_record_damage(&x, 4, 2.0f, 1199);
    CHECK(x.a[1].player == 2 && x.a[2].player == 4 && x.a[2].damage == 2.0f, "full rows: the oldest but the most-damage row is replaced");
    /* range: a dead index out of the match gets no credit; an unknown killer counts as a fall */
    CHECK(mp_credit_kill(&g, &x, 1, 9) == MP_NONE && mp_credit_kill(&g, &x, 1, -2) == MP_NONE, "dead out of range: none");
    g.tick = 1200;
    CHECK(mp_credit_kill(&g, &x, 42, 0) == mp_credit_kill(&g, &x, MP_NONE, 0), "killer out of range = no killer");
}

/* game_statistics.c:173-177, :205-222: assist damage = 0.4 x the credited row's damage; every other row of an enemy that is the killer's or did more gets one;
 * no time window on the assisters. */
static void assists(void) {
    mp_variant_t v; mp_game_t g; mp_attackers_t u;
    mp_variant_slayer(&v, 0);
    mp_game_init(&g, &v, 5, NULL);
    g.tick = 1000;
    mp_attackers_clear(&u);
    mp_record_damage(&u, 1, 50.0f, 990);   /* the killer: 50, assist bar 20 */
    mp_record_damage(&u, 2, 30.0f, 500);   /* old damage still assists */
    mp_record_damage(&u, 3, 10.0f, 995);   /* under the bar */
    mp_record_assists(&g, &u, 1, 0, mp_credit_kill(&g, &u, 1, 0));
    CHECK(g.p[1].assists == 0 && g.p[2].assists == 1 && g.p[3].assists == 0, "over 0.4 x the killer's damage: an assist, the credited player none");
    mp_game_init(&g, &v, 5, NULL);
    g.tick = 1000;
    mp_attackers_clear(&u);
    mp_record_damage(&u, 2, 30.0f, 995);
    mp_record_assists(&g, &u, 4, 0, mp_credit_kill(&g, &u, 4, 0));   /* the killer has no row: credited the killer, no assist damage, no assists */
    CHECK(g.p[2].assists == 0, "no row for the killer: no assists");
    static const int8_t teams[4] = { 0, 1, 0, 1 };
    mp_variant_slayer(&v, 1);
    mp_game_init(&g, &v, 4, teams);
    g.tick = 1000;
    mp_attackers_clear(&u);
    mp_record_damage(&u, 1, 40.0f, 990);
    mp_record_damage(&u, 2, 40.0f, 990);   /* a team mate of the dead: never an assist */
    mp_record_damage(&u, 3, 40.0f, 990);
    mp_record_assists(&g, &u, 1, 0, mp_credit_kill(&g, &u, 1, 0));
    CHECK(g.p[2].assists == 0 && g.p[3].assists == 1, "only enemies of the dead assist");
    /* a team kill (friendly fire, :136): every recent row "of an enemy" competes, and OpenCE passes the row's PLAYER index as the team (:150, kept, see
     * mp_credit_kill), so the team mate in slot 2 (team 0, index 2 != team 0) counts and, with the most damage, is credited (a friendly_fire kill, :191-195);
     * the assist bar is 0.4 x his 90 = 36: the enemy in slot 1 (50) assists, slot 3 (25) not, the credited team killer not */
    mp_game_init(&g, &v, 4, teams);
    g.tick = 1000;
    mp_attackers_clear(&u);
    mp_record_damage(&u, 2, 90.0f, 990);   /* the team mate who killed */
    mp_record_damage(&u, 1, 50.0f, 990);
    mp_record_damage(&u, 3, 25.0f, 990);
    CHECK(mp_credit_kill(&g, &u, 2, 0) == 2, "team kill: the row with the most damage (OpenCE's player-index-as-team test)");
    mp_record_assists(&g, &u, 2, 0, mp_credit_kill(&g, &u, 2, 0));
    CHECK(g.p[1].assists == 1 && g.p[3].assists == 0 && g.p[2].assists == 0, "team kill: the enemy over the bar assists, the credited team killer not");
    /* the fallback (:166-167): the killer's row is stale, no candidate: the killer's row with no window, its damage sets the bar */
    mp_variant_slayer(&v, 0);
    mp_game_init(&g, &v, 5, NULL);
    g.tick = 1000;
    mp_attackers_clear(&u);
    mp_record_damage(&u, 1, 50.0f, 100);   /* the killer, long ago */
    mp_record_damage(&u, 2, 30.0f, 995);
    mp_record_damage(&u, 3, 15.0f, 995);
    CHECK(mp_credit_kill(&g, &u, 1, 0) == 1, "stale killer row: still the killer (no window on the fallback)");
    mp_record_assists(&g, &u, 1, 0, 1);
    CHECK(g.p[2].assists == 1 && g.p[3].assists == 0, "fallback: bar 0.4 x 50 = 20");
    /* assist damage 0: the credited row did no damage, nobody assists */
    mp_game_init(&g, &v, 5, NULL);
    g.tick = 1000;
    mp_attackers_clear(&u);
    mp_record_damage(&u, 1, 0.0f, 995);
    mp_record_damage(&u, 2, 30.0f, 995);
    mp_record_assists(&g, &u, 1, 0, mp_credit_kill(&g, &u, 1, 0));
    CHECK(g.p[2].assists == 0, "assist damage 0: no assists (:205)");
}

int main(void) {
    credit();
    assists();
    variants(); teams(); kills(); sprees(); spawning(); winning(); ratings(); items();
    printf("mp_engine: %d failures\n", failures);
    return failures != 0;
}
