/* Host test of src/mp_king.h (MULTIPLAYER King of the Hill, OpenCE game_engine_king.c; docs/archive/multiplayer/MP_MODE_KING.md S11). Run by tests/test_mp_engine.py. */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "mp_king.h"

static int failures;
#define CHECK(c, msg) do { if (!(c)) { failures++; fprintf(stderr, "FAIL %s:%d %s\n", __FILE__, __LINE__, msg); } } while (0)

typedef struct { float x, y, z; int16_t id; } hp_t;
static uint32_t buf[(20 + 64 * 20) / 4 + 1];
static mp_netgame_t ng;

/* an mpgame.bin with only hill flags (type 8) of the given ids, in the given order */
static void make_ng(const hp_t *h, unsigned n) {
    memset(buf, 0, sizeof(buf));
    mp_netgame_header_t *hd = (mp_netgame_header_t *)buf;
    memcpy(hd->magic, "MPG1", 4); hd->version = 1; hd->flags = (uint16_t)n;
    mp_netgame_flag_t *f = (mp_netgame_flag_t *)((uint8_t *)buf + 20);
    for (unsigned i = 0; i < n; i++) { f[i].pos[0] = h[i].x; f[i].pos[1] = h[i].y; f[i].pos[2] = h[i].z; f[i].type = MP_KING_FLAG_HILL; f[i].usage = h[i].id; }
    if (mp_netgame_parse(buf, 20 + n * 20, &ng)) { failures++; fprintf(stderr, "FAIL test netgame does not parse\n"); }
}

static float rv;
static float rnd_fixed(void *u) { (void)u; return rv; }

static const float IN[3] = { 0, 0, 0.5f };
static const float OUT[3] = { 50, 50, 0.5f };

static void begin(mp_king_t *k, mp_game_t *g, int kind, unsigned players, int minutes) {
    mp_variant_t v;
    mp_variant_king(&v, kind);
    v.score_to_win = mp_king_minutes_to_ticks(minutes);
    mp_game_init(g, &v, players, NULL);
    mp_king_load(k, &ng, kind);
}

/* a 4-corner hill id 0 around the origin, z 0 */
static void square(void) {
    const hp_t sq[] = { {-5, -5, 0, 0}, {5, -5, 0, 0}, {5, 5, 0, 0}, {-5, 5, 0, 0} };
    make_ng(sq, 4);
}

static void tick1(mp_king_t *k, mp_game_t *g, const float (*pos)[3], const uint8_t *alive) {
    mp_king_tick(k, g, &ng, pos, alive, rnd_fixed, NULL);
    mp_tick(g);
}

static void variants(void) {
    mp_variant_t v;
    mp_variant_king(&v, MP_KING_KING);
    CHECK(v.mode == MP_MODE_KING && !v.teams && v.respawn_time == 150 && v.suicide_penalty == 150 && v.score_to_win == 3600 && !mp_king_moving(MP_KING_KING), "King");
    mp_variant_king(&v, MP_KING_CRAZY);
    CHECK(!v.teams && v.respawn_time == 0 && v.suicide_penalty == 150 && mp_king_moving(MP_KING_CRAZY), "Crazy King");
    mp_variant_king(&v, MP_KING_PRO);
    CHECK(!v.teams && v.respawn_time == 300 && v.suicide_penalty == 450 && !mp_king_moving(MP_KING_PRO) && mp_king_generic_start_eq(MP_KING_PRO), "King Pro");
    mp_variant_king(&v, MP_KING_TEAM);
    CHECK(v.teams && v.respawn_time == 300 && v.suicide_penalty == 150 && mp_king_moving(MP_KING_TEAM) && !mp_king_generic_start_eq(MP_KING_TEAM), "Team King");
    CHECK(v.motion_sensor && v.friendly_navpoints && v.health == 1.0f, "all four: motion sensor, navpoints, health 1");
    CHECK(mp_king_start_sound(MP_KING_TEAM) == 32 && mp_king_start_sound(MP_KING_PRO) == 36, "start sounds");
}

static void hills(void) {
    mp_king_t k;
    /* one point: a 2 x 2 square, z window [z-0.1, z+0.8] */
    const hp_t one[] = { {10, 20, 3, 0} };
    make_ng(one, 1);
    CHECK(mp_king_load(&k, &ng, MP_KING_KING) && k.point_count == 1 && k.hull_count == 4, "one point: a square");
    float p[3] = { 10.9f, 20.9f, 3.0f };
    CHECK(mp_king_inside(&k, p), "inside the square");
    p[0] = 11.1f; CHECK(!mp_king_inside(&k, p), "outside the square (x)");
    p[0] = 11.0f; p[1] = 20.0f; CHECK(mp_king_inside(&k, p), "on the edge counts");
    p[0] = 10; p[1] = 20; p[2] = 2.9001f; CHECK(mp_king_inside(&k, p), "z just above bottom");
    p[2] = 2.89f; CHECK(!mp_king_inside(&k, p), "z below bottom");
    p[2] = 3.79f; CHECK(mp_king_inside(&k, p), "z just under top");
    p[2] = 3.81f; CHECK(!mp_king_inside(&k, p), "z above top");
    CHECK(fabsf(k.center[0] - 10) < 1e-5f && fabsf(k.center[2] - 3) < 1e-5f, "centre");
    /* triangle + an inner point: the hull is the triangle */
    const hp_t tri[] = { {0, 0, 0, 0}, {10, 0, 0, 0}, {5, 10, 1, 0}, {5, 3, 0, 0} };
    make_ng(tri, 4);
    CHECK(mp_king_load(&k, &ng, MP_KING_KING) && k.point_count == 4 && k.hull_count == 3, "4 points, one inside: a 3 point hull");
    float q[3] = { 5, 3, 0.5f };
    CHECK(mp_king_inside(&k, q), "inside the triangle");
    q[0] = 0.5f; q[1] = 9.0f; CHECK(!mp_king_inside(&k, q), "outside the triangle");
    CHECK(fabsf(k.top - 1.8f) < 1e-5f && fabsf(k.bottom + 0.1f) < 1e-5f, "top = max z + 0.8, bottom = min z - 0.1");
    CHECK(fabsf(k.center[2] - 0.5f) < 1e-5f, "centre z is the middle of min and max");
    /* counter-clockwise */
    float area = 0;
    for (unsigned i = 0; i < k.hull_count; i++) { const float *a = k.hull[i], *b = k.hull[(i + 1) % k.hull_count]; area += a[0] * b[1] - a[1] * b[0]; }
    CHECK(area > 0, "hull is counter-clockwise");
    /* collinear and two points: no hill */
    const hp_t line[] = { {0, 0, 0, 0}, {5, 5, 0, 0}, {10, 10, 0, 0} };
    make_ng(line, 3);
    CHECK(!mp_king_load(&k, &ng, MP_KING_KING) && k.point_count == 0, "collinear: no hill");
    const hp_t two[] = { {0, 0, 0, 0}, {5, 5, 0, 0} };
    make_ng(two, 2);
    CHECK(!mp_king_load(&k, &ng, MP_KING_KING), "two points: no hill");
    /* a hill with no flag */
    make_ng(NULL, 0);
    CHECK(!mp_king_load(&k, &ng, MP_KING_KING) && k.hill_count == 0, "no flags: King not offered");
    /* more than 12 rows of one id: only the first 12 */
    hp_t many[16];
    for (int i = 0; i < 16; i++) { many[i].x = (float)i; many[i].y = (float)(i * i % 7); many[i].z = i < 12 ? 0.0f : 100.0f; many[i].id = 0; }
    make_ng(many, 16);
    mp_king_load(&k, &ng, MP_KING_KING);
    CHECK(k.point_count == 12 && fabsf(k.top - 0.8f) < 1e-5f, "13th to 16th row ignored (their z 100 never counts)");
    /* ids in first-seen order, once each */
    const hp_t ids[] = { {0, 0, 0, 7}, {1, 0, 0, 3}, {0, 1, 0, 7}, {5, 5, 0, 0}, {6, 5, 0, 3} };
    make_ng(ids, 5);
    mp_king_load(&k, &ng, MP_KING_CRAZY);
    CHECK(k.hill_count == 3 && k.hill[0] == 7 && k.hill[1] == 3 && k.hill[2] == 0, "hill ids first seen, once");
    CHECK(k.hill_id == 0 && k.hill_timer == 1800, "start hill 0, timer 60 s");
    CHECK(k.point_count == 1, "hill 0 has the one flag");
    /* 64 ids is the cap */
    hp_t cap[64];
    for (int i = 0; i < 64; i++) { cap[i].x = (float)i; cap[i].y = 0; cap[i].z = 0; cap[i].id = (int16_t)i; }
    make_ng(cap, 64);
    mp_king_load(&k, &ng, MP_KING_CRAZY);
    CHECK(k.hill_count == 64, "64 ids");
}

static void scoring(void) {
    mp_king_t k; mp_game_t g;
    square();
    float pos[MP_MAX_PLAYERS][3];
    uint8_t alive[MP_MAX_PLAYERS];
    /* free for all, 2 minutes: two players in = each +1; one out = nothing */
    begin(&k, &g, MP_KING_KING, 3, 2);
    for (int i = 0; i < 3; i++) { memcpy(pos[i], i < 2 ? IN : OUT, sizeof(pos[i])); alive[i] = 1; }
    tick1(&k, &g, pos, alive);
    CHECK(g.team_score[0] == 1 && g.team_score[1] == 1 && g.team_score[2] == 0 && g.p[0].score == 1 && g.p[2].score == 0, "FFA: each player inside +1, outside 0");
    CHECK(k.on_hill == 3, "on_hill bits");
    /* a dead player on the hill does not score */
    alive[0] = 0;
    tick1(&k, &g, pos, alive);
    CHECK(g.team_score[0] == 1 && g.team_score[1] == 2, "dead: no point");
    /* teams: two members of one team inside = +1, other team inside = +1 */
    begin(&k, &g, MP_KING_TEAM, 4, 2);   /* teams 0,1,0,1 */
    for (int i = 0; i < 4; i++) { memcpy(pos[i], IN, sizeof(pos[i])); alive[i] = 1; }
    memcpy(pos[3], OUT, sizeof(pos[3]));
    tick1(&k, &g, pos, alive);
    CHECK(g.team_score[0] == 1 && g.team_score[1] == 1 && g.p[0].score == 1 && g.p[2].score == 1, "two members of one team: +1 not +2; the other team +1");
    /* kills score nothing in King */
    begin(&k, &g, MP_KING_KING, 2, 2);
    mp_player_killed(&g, 0, 1);
    CHECK(g.team_score[0] == 0 && g.p[0].score == 0 && g.p[0].kills == 1 && g.p[1].deaths == 1, "kill in King: statistics yes, score no");
    mp_variant_t sv; mp_game_t sg;
    mp_variant_slayer(&sv, 0); mp_game_init(&sg, &sv, 2, NULL);
    mp_player_killed(&sg, 0, 1);
    CHECK(sg.team_score[0] == 1 && sg.p[0].score == 1, "Slayer still scores a kill");
}

static void sounds(void) {
    mp_king_t k; mp_game_t g;
    square();
    float pos[1][3]; uint8_t alive[1] = { 1 };
    memcpy(pos[0], IN, sizeof(pos[0]));
    /* FFA, 2 minutes = 3600 ticks. warnings at score 1800 (60 s left) and 2700 (30 s left), tick at multiples of 150, game over at 3600 */
    begin(&k, &g, MP_KING_KING, 2, 2);
    int n60 = 0, n30 = 0, nct = 0, nend = 0, tick60 = 0, tick30 = 0;
    for (int t = 1; t <= 3600 && !g.over; t++) {
        g.tick = t;   /* mp_tick advances; keep it explicit */
        mp_king_tick(&k, &g, &ng, pos, alive, rnd_fixed, NULL);
        for (unsigned s = 0; s < k.nsound; s++) {
            if (k.sound[s] == MP_KING_SND_ONE_MINUTE) { n60++; tick60 = g.team_score[0]; }
            if (k.sound[s] == MP_KING_SND_30_SECONDS) { n30++; tick30 = g.team_score[0]; }
            if (k.sound[s] == MP_KING_SND_COUNTDOWN_END) { nct++; CHECK(g.team_score[0] % 150 == 0 && g.team_score[0] < 3600, "tick at 150 multiples, not at the end"); }
            if (k.sound[s] == MP_KING_SND_GAME_OVER) nend++;
        }
    }
    CHECK(n60 == 1 && tick60 == 1800, "60 s warning once at score 1800");
    CHECK(n30 == 1 && tick30 == 2700, "30 s warning once at score 2700");
    CHECK(nct == 23, "countdown tick: 150..3450 = 23");
    CHECK(g.over && g.team_score[0] == 3600 && nend == 1, "ends at minutes x 1800");
    /* nothing scores after over */
    g.tick = 5000; mp_king_tick(&k, &g, &ng, pos, alive, rnd_fixed, NULL);
    CHECK(g.team_score[0] == 3600 && k.on_hill == 0, "no scoring after over");
    /* a 1 minute game never plays the 60 s warning; the 30 s one still comes */
    begin(&k, &g, MP_KING_KING, 2, 1);
    n60 = n30 = 0;
    for (int t = 1; t <= 1800 && !g.over; t++) {
        g.tick = t;
        mp_king_tick(&k, &g, &ng, pos, alive, rnd_fixed, NULL);
        for (unsigned s = 0; s < k.nsound; s++) { n60 += k.sound[s] == MP_KING_SND_ONE_MINUTE; n30 += k.sound[s] == MP_KING_SND_30_SECONDS; }
    }
    CHECK(n60 == 0 && n30 == 1 && g.over, "1 minute game: no 60 s warning, one 30 s");
    /* teams: red / blue variants */
    begin(&k, &g, MP_KING_TEAM, 2, 2);   /* player 0 red, player 1 blue */
    float tp[2][3]; uint8_t ta[2] = { 1, 1 };
    memcpy(tp[0], OUT, sizeof(tp[0])); memcpy(tp[1], IN, sizeof(tp[1]));
    int blue60 = 0, blue30 = 0;
    for (int t = 1; t <= 2700; t++) {
        g.tick = t; mp_king_tick(&k, &g, &ng, tp, ta, rnd_fixed, NULL);
        for (unsigned s = 0; s < k.nsound; s++) { blue60 += k.sound[s] == MP_KING_SND_BLUE_MINUTE; blue30 += k.sound[s] == MP_KING_SND_BLUE_30; }
    }
    CHECK(blue60 == 1 && blue30 == 1, "team game: the blue lines");
}

static void can_score_per_player(void) {
    mp_king_t k; mp_game_t g;
    square();
    float pos[2][3]; uint8_t alive[2] = { 1, 1 };
    begin(&k, &g, MP_KING_KING, 2, 1);
    memcpy(pos[0], IN, sizeof(pos[0])); memcpy(pos[1], IN, sizeof(pos[1]));
    g.team_score[0] = g.team_score[1] = 1799;
    g.tick = 5;
    mp_king_tick(&k, &g, &ng, pos, alive, rnd_fixed, NULL);
    CHECK(g.over && g.team_score[0] == 1800 && g.team_score[1] == 1799 && g.p[1].score == 0, "player 0 ends the game: player 1, later in the same loop, does not score (can_score per player)");
}

static void moving(void) {
    mp_king_t k; mp_game_t g;
    const hp_t three[] = { {0, 0, 0, 0}, {1, 0, 0, 0}, {0, 1, 0, 0}, {50, 50, 0, 1}, {51, 50, 0, 1}, {50, 51, 0, 1}, {90, 90, 0, 2}, {91, 90, 0, 2}, {90, 91, 0, 2} };
    make_ng(three, 9);
    float pos[1][3] = { { 0.3f, 0.3f, 0.3f } }; uint8_t alive[1] = { 1 };
    begin(&k, &g, MP_KING_CRAZY, 2, 15);
    rv = 0.0f;   /* start index 0 = id 0 = the current one: the next id from there that differs is 1 */
    int moves = 0;
    for (int t = 1; t < 1800; t++) { g.tick = t; mp_king_tick(&k, &g, &ng, pos, alive, rnd_fixed, NULL); moves += k.moved; }
    CHECK(moves == 0 && k.hill_id == 0, "no move before 60 s");
    g.tick = 1800; mp_king_tick(&k, &g, &ng, pos, alive, rnd_fixed, NULL);
    CHECK(k.moved == 1 && k.hill_id == 1 && k.hill_timer == 1800, "moves at 1800 ticks to an id that differs");
    CHECK(k.nsound >= 1 && k.sound[k.nsound - 1] != 0, "the move sound");
    int has = 0; for (unsigned s = 0; s < k.nsound; s++) has |= k.sound[s] == MP_KING_SND_HILL_MOVE;
    CHECK(has, "hill_move sound 30");
    rv = 0.99f;   /* start index 2 = id 2 */
    k.hill_timer = 1; g.tick++; mp_king_tick(&k, &g, &ng, pos, alive, rnd_fixed, NULL);
    CHECK(k.hill_id == 2, "random start picks id 2");
    rv = 0.34f;   /* start index 1 = id 1 */
    k.hill_timer = 1; g.tick++; mp_king_tick(&k, &g, &ng, pos, alive, rnd_fixed, NULL);
    CHECK(k.hill_id == 1, "random start 1 (id 1), differs from id 2");
    /* a fixed hill never moves */
    begin(&k, &g, MP_KING_KING, 2, 15);
    for (int t = 1; t <= 4000; t++) { g.tick = t; mp_king_tick(&k, &g, &ng, pos, alive, rnd_fixed, NULL); }
    CHECK(k.hill_id == 0, "King (fixed) never moves");
    /* single hill: stays */
    square();
    begin(&k, &g, MP_KING_CRAZY, 2, 15);
    g.tick = 1; k.hill_timer = 1; rv = 0.0f;
    mp_king_tick(&k, &g, &ng, pos, alive, rnd_fixed, NULL);
    CHECK(k.hill_id == 0 && k.point_count == 4 && k.moved == 1, "single hill: same id, still there");
    /* an id without area is skipped: ids 0 (square), 1 (two points: no hill), 2 (square) */
    const hp_t skip[] = { {-5, -5, 0, 0}, {5, -5, 0, 0}, {5, 5, 0, 0}, {0, 0, 0, 1}, {3, 3, 0, 1}, {40, 40, 0, 2}, {50, 40, 0, 2}, {45, 50, 0, 2} };
    make_ng(skip, 8);
    begin(&k, &g, MP_KING_CRAZY, 2, 15);
    g.tick = 1; k.hill_timer = 1; rv = 0.34f;   /* start index 1 = id 1: no area, the loop goes on */
    mp_king_tick(&k, &g, &ng, pos, alive, rnd_fixed, NULL);
    CHECK(k.point_count != 0 && k.hill_id != 1, "a hill with no area is skipped");
    CHECK(k.moved >= 1 && k.moved <= 64, "tries are capped");
    /* all other ids without area: stop at the cap */
    const hp_t dead[] = { {-5, -5, 0, 0}, {5, -5, 0, 0}, {5, 5, 0, 0}, {0, 0, 0, 1}, {3, 3, 0, 1} };
    make_ng(dead, 5);
    begin(&k, &g, MP_KING_CRAZY, 2, 15);
    g.tick = 1; k.hill_timer = 1; rv = 0.0f;
    mp_king_tick(&k, &g, &ng, pos, alive, rnd_fixed, NULL);
    CHECK(k.moved <= 64, "no hill with area anywhere: the loop ends");
}

static void state(void) {
    mp_king_t k; mp_game_t g;
    square();
    float pos[2][3]; uint8_t alive[2] = { 1, 1 };
    /* FFA: one player holds it 300 ticks: exactly one controlled sound at the 300th */
    begin(&k, &g, MP_KING_KING, 2, 15);
    memcpy(pos[0], IN, sizeof(pos[0])); memcpy(pos[1], OUT, sizeof(pos[1]));
    int ctl = 0, con = 0;
    for (int t = 1; t <= 400; t++) {
        g.tick = t; mp_king_tick(&k, &g, &ng, pos, alive, rnd_fixed, NULL);
        for (unsigned s = 0; s < k.nsound; s++) { ctl += k.sound[s] == MP_KING_SND_CONTROLLED; con += k.sound[s] == MP_KING_SND_CONTESTED; }
        if (t == 301) CHECK(k.state == MP_KING_CONTROLLED && k.controlled_count == 300 && k.controller == 0, "controlled by player 0 after 301 ticks (count 300)");
    }
    CHECK(ctl == 1 && con == 0, "one controlled sound per 10 s hold");
    /* contested after > 300: the sound once, count reset */
    memcpy(pos[1], IN, sizeof(pos[1]));
    g.tick++; mp_king_tick(&k, &g, &ng, pos, alive, rnd_fixed, NULL);
    int has = 0; for (unsigned s = 0; s < k.nsound; s++) has |= k.sound[s] == MP_KING_SND_CONTESTED;
    CHECK(has && k.state == MP_KING_CONTESTED && k.controlled_count == 0 && k.controller == MP_NONE, "contested after more than 10 s held: sound, count 0");
    g.tick++; mp_king_tick(&k, &g, &ng, pos, alive, rnd_fixed, NULL);
    has = 0; for (unsigned s = 0; s < k.nsound; s++) has |= k.sound[s] == MP_KING_SND_CONTESTED;
    CHECK(!has, "still contested: no second sound");
    /* contested with a short hold: no sound */
    begin(&k, &g, MP_KING_KING, 2, 15);
    memcpy(pos[0], IN, sizeof(pos[0])); memcpy(pos[1], OUT, sizeof(pos[1]));
    for (int t = 1; t <= 100; t++) { g.tick = t; mp_king_tick(&k, &g, &ng, pos, alive, rnd_fixed, NULL); }
    memcpy(pos[1], IN, sizeof(pos[1]));
    g.tick = 101; mp_king_tick(&k, &g, &ng, pos, alive, rnd_fixed, NULL);
    CHECK(k.nsound == 0 && k.state == MP_KING_CONTESTED, "contested at 100 ticks held: no sound");
    /* the controller changes: count restarts */
    memcpy(pos[0], OUT, sizeof(pos[0]));
    g.tick = 102; mp_king_tick(&k, &g, &ng, pos, alive, rnd_fixed, NULL);
    g.tick = 103; mp_king_tick(&k, &g, &ng, pos, alive, rnd_fixed, NULL);
    CHECK(k.state == MP_KING_CONTROLLED && k.controller == 1 && k.controlled_count == 1, "other player takes it: count restarts");
    /* empty hill */
    memcpy(pos[1], OUT, sizeof(pos[1]));
    g.tick = 104; mp_king_tick(&k, &g, &ng, pos, alive, rnd_fixed, NULL);
    CHECK(k.state == MP_KING_UNCONTROLLED && k.controller == MP_NONE && k.controlled_count == 0, "empty: uncontrolled");
    /* teams: both sides in = contested; team mate pair = one side, counts */
    begin(&k, &g, MP_KING_TEAM, 2, 15);
    memcpy(pos[0], IN, sizeof(pos[0])); memcpy(pos[1], IN, sizeof(pos[1]));
    g.tick = 1; mp_king_tick(&k, &g, &ng, pos, alive, rnd_fixed, NULL);
    CHECK(k.state == MP_KING_CONTESTED, "teams: both sides in: contested");
    memcpy(pos[1], OUT, sizeof(pos[1]));
    g.tick = 2; mp_king_tick(&k, &g, &ng, pos, alive, rnd_fixed, NULL);
    g.tick = 3; mp_king_tick(&k, &g, &ng, pos, alive, rnd_fixed, NULL);
    CHECK(k.state == MP_KING_CONTROLLED && k.controller == 0 && k.controlled_count == 1, "teams: red holds, count 1 on the second tick");
    /* the state never gates scoring: contested players both score */
    begin(&k, &g, MP_KING_KING, 2, 15);
    memcpy(pos[0], IN, sizeof(pos[0])); memcpy(pos[1], IN, sizeof(pos[1]));
    g.tick = 1; mp_king_tick(&k, &g, &ng, pos, alive, rnd_fixed, NULL);
    CHECK(g.team_score[0] == 1 && g.team_score[1] == 1, "contested hill scores for both");
}

static void nav_and_text(void) {
    mp_king_t k; mp_game_t g;
    square();
    float pos[2][3]; uint8_t alive[2] = { 1, 1 };
    begin(&k, &g, MP_KING_KING, 2, 2);
    memcpy(pos[0], IN, sizeof(pos[0])); memcpy(pos[1], OUT, sizeof(pos[1]));
    g.tick = 1; mp_king_tick(&k, &g, &ng, pos, alive, rnd_fixed, NULL);
    float o[3];
    CHECK(!mp_king_nav(&k, 0, o), "on the hill: no crown");
    CHECK(mp_king_nav(&k, 1, o) && fabsf(o[2] - 0.63f) < 1e-5f && o[0] == 0.0f, "off the hill: the crown at the centre, z + 0.63");
    char s[8];
    mp_king_time_string(5 * 30, s);   CHECK(!strcmp(s, "0:05"), "0:05");
    mp_king_time_string(65 * 30, s);  CHECK(!strcmp(s, "1:05"), "1:05");
    mp_king_time_string(0, s);        CHECK(!strcmp(s, "0:00"), "0:00");
    mp_king_time_string(59 * 30, s);  CHECK(!strcmp(s, "0:59"), "0:59");
    mp_king_time_string(61 * 30, s);  CHECK(!strcmp(s, "1:01"), "1:01");
    mp_king_time_string(600 * 30, s); CHECK(!strcmp(s, "10:00"), "10:00");
    mp_king_time_string(15 * 1800, s); CHECK(!strcmp(s, "15:00"), "15:00");
    CHECK(MP_KING_STR_ON_HILL == 155 && MP_KING_STR_TIME == 158, "string ids");
    /* the shared leader / end check works on the mirror */
    begin(&k, &g, MP_KING_KING, 2, 1);
    g.team_score[1] = 1800;
    mp_tick(&g);
    CHECK(g.over && mp_leader(&g) == 1, "mp_tick ends at score_to_win ticks; leader from the mirror");
    printf("mp_king: state %u bytes\n", (unsigned)sizeof(mp_king_t));
}

int main(void) {
    variants(); hills(); scoring(); can_score_per_player(); sounds(); moving(); state(); nav_and_text();
    printf("mp_king: %d failures\n", failures);
    return failures != 0;
}
