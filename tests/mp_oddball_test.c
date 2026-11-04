/* Host test of src/mp_oddball.h (MULTIPLAYER Oddball family, OpenCE game_engine_oddball.c; docs/archive/multiplayer/MP_MODE_ODDBALL.md S11). Run by tests/test_mp_engine.py. */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "mp_oddball.h"
#include "mp_modes.h"

static int failures;
#define CHECK(c, msg) do { if (!(c)) { failures++; fprintf(stderr, "FAIL %s:%d %s\n", __FILE__, __LINE__, msg); } } while (0)

typedef struct { float x, y, z; int16_t id; } sp_t;
static uint32_t buf[(20 + 28 + 8 * 20) / 4 + 4];
static mp_netgame_t ng;
static void make_ng(const sp_t *s, unsigned n) {   /* ball spawn flags (type 2) and one player start */
    memset(buf, 0, sizeof(buf));
    mp_netgame_header_t *hd = (mp_netgame_header_t *)buf;
    memcpy(hd->magic, "MPG1", 4); hd->version = 1; hd->starts = 1; hd->flags = (uint16_t)n;
    mp_netgame_start_t *st = (mp_netgame_start_t *)((uint8_t *)buf + 20);
    st->pos[0] = 7; st->pos[1] = 8; st->pos[2] = 9;
    mp_netgame_flag_t *f = (mp_netgame_flag_t *)((uint8_t *)buf + 20 + 28);
    for (unsigned i = 0; i < n; i++) { f[i].pos[0] = s[i].x; f[i].pos[1] = s[i].y; f[i].pos[2] = s[i].z; f[i].type = MP_FLAG_BALL_SPAWN; f[i].usage = s[i].id; }
    if (mp_netgame_parse(buf, 20 + 28 + n * 20, &ng)) { failures++; fprintf(stderr, "FAIL test netgame does not parse\n"); }
}
static float rv;
static float rnd_fixed(void *u) { (void)u; return rv; }

static float P[MP_MAX_PLAYERS][3];
static uint8_t A[MP_MAX_PLAYERS];
static const sp_t TWO[] = { { 10, 0, 0, 0 }, { 20, 0, 0, 1 }, { 30, 0, 0, 5 } };

static unsigned begin(mp_oddball_t *o, mp_game_t *g, int kind, unsigned players, int balls, int units) {
    make_ng(TWO, 3);
    mp_variant_t v;
    mp_variant_oddball(&v, kind);
    if (units) v.score_to_win = mp_oddball_score_to_win(kind, units);
    mp_game_init(g, &v, players, NULL);
    for (unsigned i = 0; i < players; i++) { g->p[i].alive = 1; A[i] = 1; memset(P[i], 0, 12); }
    return mp_oddball_load(o, &ng, kind, balls, rnd_fixed, NULL);
}
static void tick(mp_oddball_t *o, mp_game_t *g) { mp_oddball_flush(o); mp_oddball_tick(o, g, &ng, (const float (*)[3])P, A, rnd_fixed, NULL); mp_tick(g); }   /* a level that reads, flushes, ticks */
static void tick_keep(mp_oddball_t *o, mp_game_t *g) { mp_oddball_tick(o, g, &ng, (const float (*)[3])P, A, rnd_fixed, NULL); mp_tick(g); }
static int has_sound(const mp_oddball_t *o, int id) { for (unsigned i = 0; i < o->nsound; i++) if (o->sound[i] == id) return 1; return 0; }
static const mp_oddball_msg_t *find_msg(const mp_oddball_t *o, int str) { for (unsigned i = 0; i < o->nmsg; i++) if (o->msg[i].str == str) return &o->msg[i]; return NULL; }
static void run_to(mp_oddball_t *o, mp_game_t *g, int32_t t) { for (int n = 0; n < 100000 && g->tick < t && !g->over; n++) tick(o, g); }

static void kill_then_tick_keeps_events(void) {   /* the kill hook runs before the tick: its messages survive it */
    mp_oddball_t o; mp_game_t g;
    begin(&o, &g, MP_ODDBALL_JUGGERNAUT, 3, 1, 0);
    mp_oddball_player_killed(&o, &g, 0, 1, P[1]);
    tick_keep(&o, &g);
    CHECK(find_msg(&o, MP_ODDBALL_STR_ENEMY_IS_IT) != NULL, "is-it message survives the tick");
    mp_oddball_flush(&o);
    CHECK(o.nmsg == 0 && o.nsound == 0, "flush empties");
}

static void variants(void) {
    mp_variant_t v;
    mp_variant_oddball(&v, MP_ODDBALL_ODDBALL);
    CHECK(v.mode == MP_MODE_ODDBALL && !v.teams && v.respawn_time == 150 && v.suicide_penalty == 150 && v.score_to_win == 3600 && v.motion_sensor && !v.team_bound, "Oddball");
    mp_variant_oddball(&v, MP_ODDBALL_TEAM);
    CHECK(v.teams && v.respawn_time == 300 && v.score_to_win == 3600 && v.motion_sensor && mp_oddball_generic_start_eq(MP_ODDBALL_TEAM), "Team Oddball");
    mp_variant_oddball(&v, MP_ODDBALL_REVERSE_TAG);
    CHECK(!v.teams && v.score_to_win == 3600 && !v.motion_sensor && mp_oddball_type(MP_ODDBALL_REVERSE_TAG) == MP_BALL_MAGIC, "Reverse Tag");
    mp_variant_oddball(&v, MP_ODDBALL_ACCUMULATION);
    CHECK(v.score_to_win == 5 * 1800 && !v.motion_sensor && mp_oddball_default_balls(MP_ODDBALL_ACCUMULATION) == 16, "Accumulation: 5 minutes, 16 balls");
    mp_variant_oddball(&v, MP_ODDBALL_JUGGERNAUT);
    CHECK(v.score_to_win == 10 && v.motion_sensor && mp_oddball_type(MP_ODDBALL_JUGGERNAUT) == MP_BALL_TERMINATOR, "Juggernaut: 10 points");
    mp_variant_oddball(&v, MP_ODDBALL_STALKER);
    CHECK(v.score_to_win == 10 && !v.motion_sensor, "Stalker");
    CHECK(mp_oddball_score_to_win(MP_ODDBALL_ODDBALL, 5) == 9000 && mp_oddball_score_to_win(MP_ODDBALL_STALKER, 15) == 15, "score units: minutes x 1800, points as is");
}

static void spawning(void) {
    mp_oddball_t o; mp_game_t g;
    CHECK(begin(&o, &g, MP_ODDBALL_ODDBALL, 2, 3, 0) == 0, "ball spawn 0 and 1 present");
    CHECK(o.timer[0] == 450 && o.timer[1] == 900 && o.timer[2] == 1350, "ball timers 450 / 900 / 1350");
    CHECK(o.spawn[0] == 0 && o.spawn[1] == 1, "balls 0 and 1 use their flags");
    rv = 0.99f;   /* ball 2 has no flag of its own (flags 0, 1, 5): the random branch, last of the three */
    begin(&o, &g, MP_ODDBALL_ODDBALL, 2, 3, 0);
    CHECK(o.spawn[2] == 2, "ball 2 takes a random spawn flag (the third)");
    rv = 0.0f;
    begin(&o, &g, MP_ODDBALL_ODDBALL, 2, 3, 0);
    CHECK(o.spawn[2] == 0, "random 0.0: the first");
    /* nothing at all: the first start; missing 0 / 1 reported */
    const sp_t one[] = { { 4, 5, 6, 1 } };
    make_ng(one, 1);
    mp_variant_t v; mp_variant_oddball(&v, MP_ODDBALL_ODDBALL); mp_game_init(&g, &v, 2, NULL);
    CHECK(mp_oddball_load(&o, &ng, MP_ODDBALL_ODDBALL, 1, rnd_fixed, NULL) == 1u, "ball spawn 0 missing: bit 0");
    make_ng(NULL, 0);
    CHECK(mp_oddball_load(&o, &ng, MP_ODDBALL_ODDBALL, 1, rnd_fixed, NULL) == 3u && o.spawn[0] == -2, "no spawn flag: the first start");
    float out[3]; mp_oddball_spawn_pos(&o, &ng, 0, out);
    CHECK(out[0] == 7.0f && out[2] == 9.0f, "at the first start");
    /* the ball appears at its time */
    begin(&o, &g, MP_ODDBALL_ODDBALL, 2, 2, 0);
    int appeared0 = -1, appeared1 = -1;
    for (int t = 1; t <= 1000; t++) {
        tick(&o, &g);
        if (o.appeared & 1) { appeared0 = t; CHECK(has_sound(&o, MP_ODDBALL_SND_PLAY_BALL), "play_ball sound"); }
        if (o.appeared & 2) appeared1 = t;
    }
    CHECK(appeared0 == 450 && appeared1 == 900, "ball 0 at tick 450, ball 1 at 900");
    CHECK(o.pos[0][0] == 10.0f && o.pos[1][0] == 20.0f, "at their spawn flags");
    /* types 1 / 2 never create an object */
    begin(&o, &g, MP_ODDBALL_ACCUMULATION, 3, 16, 0);
    for (int t = 0; t < 1500; t++) tick(&o, &g);
    CHECK(o.created == 0, "magic balls have no object");
    /* the start announcement at tick 60 */
    begin(&o, &g, MP_ODDBALL_ODDBALL, 2, 1, 0);
    int heard = 0;
    for (int t = 0; t < 100; t++) { tick(&o, &g); if (has_sound(&o, MP_ODDBALL_SND_ODDBALL)) heard = g.tick; }
    CHECK(heard == 61, "oddball sound at game_time 60");
    begin(&o, &g, MP_ODDBALL_TEAM, 2, 1, 0);
    heard = 0;
    for (int t = 0; t < 100; t++) { tick(&o, &g); if (has_sound(&o, MP_ODDBALL_SND_TEAM_ODDBALL)) heard = g.tick; }
    CHECK(heard == 61, "team_oddball sound for the team game");
}

static void carrying(void) {
    mp_oddball_t o; mp_game_t g;
    begin(&o, &g, MP_ODDBALL_ODDBALL, 3, 2, 0);
    run_to(&o, &g, 451);
    CHECK(mp_oddball_touch(&o, &g, 0, 1) == MP_ODDBALL_IGNORE, "ball 1 is not out yet");
    CHECK(mp_oddball_touch(&o, &g, 0, 0) == MP_ODDBALL_TAKE && o.owner[0] == 0 && o.touched[0], "player 0 takes ball 0");
    CHECK(mp_oddball_touch(&o, &g, 1, 0) == MP_ODDBALL_IGNORE, "a held ball cannot be taken");
    run_to(&o, &g, 901);
    CHECK(mp_oddball_touch(&o, &g, 0, 1) == MP_ODDBALL_IGNORE, "a holder cannot take a second ball");
    CHECK(mp_oddball_touch(&o, &g, 1, 1) == MP_ODDBALL_TAKE, "another player takes ball 1");
    /* time with the ball */
    const int32_t s0 = g.p[0].score, s1 = g.p[1].score;
    tick(&o, &g);
    CHECK(g.p[0].score == s0 + 1 && g.p[1].score == s1 + 1 && g.team_score[0] == g.p[0].score && g.team_score[2] == 0 && o.time_with_ball[0] > 0, "+1 per tick per holder; others 0");
    CHECK(o.state[0].str == MP_ODDBALL_STR_PLACE_SCORE && o.state[2].str == 0, "the holder's state line");
    CHECK(mp_oddball_speed(&o, 0) == 0.75f && mp_oddball_speed(&o, 2) == 1.0f && (o.depower & 3) == 3 && !(o.depower & 4), "0.75 x speed holding, camo depowered");
    CHECK(mp_oddball_trait(&o, 0) == 0, "no trait");
    /* death drops the ball where he fell */
    const float spot[3] = { 3, 4, 5 };
    mp_oddball_player_killed(&o, &g, 1, 0, spot);
    CHECK(o.owner[0] == MP_NONE && o.pos[0][0] == 3.0f && o.touched[0], "dropped, still away");
    /* the same ball held by two (Accumulation-like) is a type 1 thing: see transfer */
    CHECK(mp_oddball_touch(&o, &g, 2, 0) == MP_ODDBALL_TAKE, "picked up again");
    /* speed table */
    begin(&o, &g, MP_ODDBALL_STALKER, 2, 1, 0);
    o.owner[0] = 0;
    tick(&o, &g);
    CHECK(mp_oddball_speed(&o, 0) == 1.25f && o.trait_with_ball == MP_TRAIT_INVISIBLE && o.trait_without_ball == MP_TRAIT_DAMAGE_RESISTANT, "Stalker: 1.25 x, invisible with, resistant without");
    CHECK(!(o.depower & 1), "invisible trait: no camo depower");
    CHECK(mp_oddball_trait(&o, 0) == MP_TRAIT_INVISIBLE && mp_oddball_trait(&o, 1) == MP_TRAIT_DAMAGE_RESISTANT, "trait by holding");
    begin(&o, &g, MP_ODDBALL_JUGGERNAUT, 2, 1, 0);
    CHECK(o.trait_with_ball == MP_TRAIT_EXTRA_DAMAGE && o.speed_with_ball == 0, "Juggernaut: extra damage with the ball");
    o.speed_with_ball = 1;
    o.owner[0] = 1;
    tick(&o, &g);
    CHECK(mp_oddball_speed(&o, 1) == 1.0f, "speed value 1 is normal");
}

static void scoring(void) {
    mp_oddball_t o; mp_game_t g;
    /* FFA, 2 minutes: warnings at 900 / 1800 left, the 5 second sound at own score % 150, end at 3600 */
    begin(&o, &g, MP_ODDBALL_ODDBALL, 2, 1, 0);
    o.created = 1; o.owner[0] = 0; o.timer[0] = 0;
    int n60 = 0, n30 = 0, nct = 0, nend = 0, at60 = 0, at30 = 0;
    for (int t = 0; t < 3700 && !g.over; t++) {
        tick(&o, &g);
        for (unsigned s = 0; s < o.nsound; s++) {
            if (o.sound[s] == MP_ODDBALL_SND_ONE_MINUTE) { n60++; at60 = g.team_score[0]; }
            if (o.sound[s] == MP_ODDBALL_SND_30_SECONDS) { n30++; at30 = g.team_score[0]; }
            if (o.sound[s] == MP_ODDBALL_SND_COUNTDOWN_END) nct++;
            if (o.sound[s] == MP_ODDBALL_SND_GAME_OVER) nend++;
        }
    }
    CHECK(n60 == 1 && at60 == 1800 && n30 == 1 && at30 == 2700, "warnings at 1800 / 2700 of 3600");
    CHECK(nct == 23, "5 second sound at 150, 300 ... 3450 (23), not at the end");
    CHECK(g.over && g.team_score[0] == 3600 && nend == 1, "ends at minutes x 1800");
    /* teams: red / blue warning ids; team score shared */
    begin(&o, &g, MP_ODDBALL_TEAM, 4, 1, 0);   /* 0 red, 1 blue, 2 red, 3 blue */
    o.created = 1; o.owner[0] = 1; o.timer[0] = 0;
    int blue60 = 0;
    for (int t = 0; t < 1900; t++) { tick(&o, &g); blue60 += has_sound(&o, MP_ODDBALL_SND_BLUE_MINUTE); }
    CHECK(blue60 == 1, "blue team minute warning");
    /* nothing after over */
    begin(&o, &g, MP_ODDBALL_ODDBALL, 2, 1, 1);   /* 1 minute */
    o.created = 1; o.owner[0] = 0; o.timer[0] = 0;
    run_to(&o, &g, 1850);
    CHECK(g.over && g.team_score[0] == 1800, "1 minute game ends at 1800");
    /* a point game never reaches 900 / 1800 left */
    begin(&o, &g, MP_ODDBALL_JUGGERNAUT, 2, 1, 0);
    mp_oddball_add_score(&o, &g, 0);
    CHECK(!has_sound(&o, MP_ODDBALL_SND_30_SECONDS) && !has_sound(&o, MP_ODDBALL_SND_ONE_MINUTE), "10 points: no minute / 30 s calls");
    /* a kill scores nothing in Oddball */
    begin(&o, &g, MP_ODDBALL_ODDBALL, 2, 1, 0);
    mp_player_killed(&g, 0, 1);
    CHECK(g.team_score[0] == 0 && g.p[0].score == 0, "Slayer score gated off");
}

static void reset(void) {
    mp_oddball_t o; mp_game_t g;
    begin(&o, &g, MP_ODDBALL_ODDBALL, 2, 1, 0);
    run_to(&o, &g, 451);   /* the ball appears at 450 */
    const float away[3] = { 77, 0, 0 };
    mp_oddball_touch(&o, &g, 0, 0);
    tick(&o, &g);
    mp_oddball_player_killed(&o, &g, 1, 0, away);
    const int32_t dropped = o.last_owned[0];
    int hill = 0;
    while (o.touched[0] && g.tick < dropped + 2000) { tick(&o, &g); hill += has_sound(&o, MP_ODDBALL_SND_HILL_MOVE); }
    CHECK(g.tick - dropped == 1202 && o.pos[0][0] == 10.0f && !o.touched[0] && (o.reset & 1), "put back after more than 1200 ticks, at its spawn, touched cleared");
    CHECK(hill == 1, "the hill_move sound (1 ball <= 2)");
    /* an untouched ball resets silently of the message, with the sound */
    hill = 0;
    for (int t = 0; t < 1300; t++) { tick(&o, &g); hill += has_sound(&o, MP_ODDBALL_SND_HILL_MOVE); }
    CHECK(hill >= 1, "untouched: the sound too");
    /* 3 balls: no sound */
    begin(&o, &g, MP_ODDBALL_ODDBALL, 2, 3, 0);
    hill = 0;
    for (int t = 0; t < 3000; t++) { tick(&o, &g); hill += has_sound(&o, MP_ODDBALL_SND_HILL_MOVE); }
    CHECK(hill == 0, "more than 2 balls: no reset sound");
    /* a held ball does not reset */
    begin(&o, &g, MP_ODDBALL_ODDBALL, 2, 1, 0);
    run_to(&o, &g, 451);
    mp_oddball_touch(&o, &g, 0, 0);
    run_to(&o, &g, 3000);
    CHECK(o.owner[0] == 0 && !(o.reset & 1), "a held ball never resets");
}

static void transfer(void) {
    mp_oddball_t o; mp_game_t g;
    /* Juggernaut: 4 players FFA. first kill: nobody holds, a ball is available: +1 point? terminator: available -> add_score too (every transfer type) and the ball moves */
    begin(&o, &g, MP_ODDBALL_JUGGERNAUT, 4, 1, 0);
    mp_player_killed(&g, 1, 2);
    mp_oddball_player_killed(&o, &g, 1, 2, P[2]);
    CHECK(o.owner[0] == 1 && g.p[1].score == 1 && g.team_score[1] == 1, "first kill: a free ball is available: +1, the killer is it");
    CHECK(find_msg(&o, MP_ODDBALL_STR_ENEMY_IS_IT) && find_msg(&o, MP_ODDBALL_STR_ENEMY_IS_IT)->to == 0x0D, "enemy is it goes to everyone else (FFA)");
    CHECK(!find_msg(&o, MP_ODDBALL_STR_YOU_ARE_IT) && !find_msg(&o, MP_ODDBALL_STR_ALLY_IS_IT), "the killer gets no popup; FFA has no ally");
    /* killing the holder: +1 point, carrier_kills, the ball passes */
    mp_oddball_player_killed(&o, &g, 3, 1, P[1]);
    CHECK(o.owner[0] == 3 && g.p[3].score == 1 && o.carrier_kills[3] == 1, "kill the holder: point, ball passes");
    /* the holder kills: +1 point, kills_as_carrier, he keeps it? (the capture search finds a free ball only; none: he keeps) */
    mp_oddball_player_killed(&o, &g, 3, 0, P[0]);
    CHECK(g.p[3].score == 2 && o.kills_as_carrier[3] == 1 && o.owner[0] == 3, "holder kills: point, keeps the ball");
    /* a suicide / team kill leaves the ball free */
    mp_oddball_player_killed(&o, &g, 3, 3, P[3]);
    CHECK(o.owner[0] == MP_NONE && g.p[3].score == 2, "suicide: the ball is free, no point");
    mp_oddball_player_killed(&o, &g, MP_NONE, 2, P[2]);
    CHECK(o.owner[0] == MP_NONE, "a fall: nothing");
    /* the next enemy kill gives the free ball: terminator + available -> +1 */
    g.p[2].alive = 1;   /* mp_player_killed marked it dead: it respawned */
    mp_oddball_player_killed(&o, &g, 2, 0, P[0]);
    CHECK(o.owner[0] == 2 && g.p[2].score == 1, "free ball available again: +1, the ball");
    /* a dead killer does not receive the ball */
    begin(&o, &g, MP_ODDBALL_JUGGERNAUT, 3, 1, 0);
    g.p[1].alive = 0;
    mp_oddball_player_killed(&o, &g, 1, 2, P[2]);
    CHECK(o.owner[0] == MP_NONE && g.p[1].score == 1, "killer without a unit scores, gets no ball");
    /* the point end: 10 */
    begin(&o, &g, MP_ODDBALL_JUGGERNAUT, 2, 1, 0);
    g.p[0].alive = g.p[1].alive = 1;
    for (int n = 0; n < 20 && !g.over; n++) {
        mp_oddball_player_killed(&o, &g, 0, 1, P[1]);   /* player 0 keeps killing player 1: holder kills */
        mp_tick(&g);
    }
    CHECK(g.over && g.team_score[0] == 10, "ends at 10 points");
    /* Reverse Tag (time): the holder scores by time, a kill scores only for the first ball */
    begin(&o, &g, MP_ODDBALL_REVERSE_TAG, 3, 1, 0);
    mp_oddball_player_killed(&o, &g, 0, 1, P[1]);
    CHECK(o.owner[0] == 0 && g.p[0].score == 1, "Reverse Tag: first kill +1 tick, the killer is it");
    mp_oddball_player_killed(&o, &g, 0, 2, P[2]);
    CHECK(g.p[0].score == 1, "magic ball: the holder's kills score nothing");
    tick(&o, &g);
    CHECK(g.p[0].score == 2 && o.state[0].str == MP_ODDBALL_STR_YOU_ARE_IT && mp_oddball_speed(&o, 0) == 0.75f, "time while it, 'you are it'");
    mp_oddball_player_killed(&o, &g, 2, 0, P[0]);
    CHECK(o.owner[0] == 2 && g.p[2].score == 0, "killing the holder (time mode): the ball passes, no tick");
    /* Accumulation: one ball per kill, 16 balls */
    begin(&o, &g, MP_ODDBALL_ACCUMULATION, 4, 16, 0);
    mp_oddball_player_killed(&o, &g, 0, 1, P[1]);
    mp_oddball_player_killed(&o, &g, 0, 2, P[2]);
    mp_oddball_player_killed(&o, &g, 0, 3, P[3]);
    CHECK(mp_oddball_held(&o, 0) == 3, "Accumulation: a ball for each kill");
    tick(&o, &g);
    CHECK(g.p[0].score >= 3, "three balls held: +3 per tick");
    /* team game: ally / enemy messages */
    mp_variant_t v; mp_variant_oddball(&v, MP_ODDBALL_TEAM); v.teams = 1;
    begin(&o, &g, MP_ODDBALL_TEAM, 4, 1, 0);
    o.type = MP_BALL_MAGIC; o.timer[0] = 0;   /* a magic ball has no spawn timer */
    mp_oddball_player_killed(&o, &g, 0, 1, P[1]);   /* 0 red kills 1 blue; red mates: 2 */
    const mp_oddball_msg_t *m = find_msg(&o, MP_ODDBALL_STR_ALLY_IS_IT);
    CHECK(m && m->to == 4, "ally is it to the mate");
    m = find_msg(&o, MP_ODDBALL_STR_ENEMY_IS_IT);
    CHECK(m && m->to == 10, "enemy is it to the other team");
    /* friendly kill: nothing passes */
    begin(&o, &g, MP_ODDBALL_TEAM, 4, 1, 0);
    o.type = MP_BALL_MAGIC; o.timer[0] = 0;   /* a magic ball has no spawn timer */
    mp_oddball_player_killed(&o, &g, 0, 2, P[2]);
    CHECK(o.owner[0] == MP_NONE && g.p[0].score == 0, "a team kill hands nothing");
}

static void union_size(void) {
    printf("mp_oddball: state %u bytes, mode union %u bytes\n", (unsigned)sizeof(mp_oddball_t), (unsigned)sizeof(mp_mode_state_t));
}

int main(void) {
    variants(); kill_then_tick_keeps_events(); spawning(); carrying(); scoring(); reset(); transfer(); union_size();
    printf("mp_oddball: %d failures\n", failures);
    return failures != 0;
}
