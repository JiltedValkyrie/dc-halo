/* Host test of src/mp_race.h (MULTIPLAYER Race, OpenCE game_engine_race.c; docs/archive/multiplayer/MP_MODE_RACE.md S11). Run by tests/test_mp_engine.py. */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "mp_race.h"

static int failures;
#define CHECK(c, msg) do { if (!(c)) { failures++; fprintf(stderr, "FAIL %s:%d %s\n", __FILE__, __LINE__, msg); } } while (0)

static uint32_t buf[(20 + 64 * 20) / 4 + 1];
static mp_netgame_t ng;

/* flags at x = 10*row; rows: {usage, type} */
static void make_ng(const int16_t (*rows)[2], unsigned n) {
    memset(buf, 0, sizeof(buf));
    mp_netgame_header_t *hd = (mp_netgame_header_t *)buf;
    memcpy(hd->magic, "MPG1", 4); hd->version = 1; hd->flags = (uint16_t)n;
    mp_netgame_flag_t *f = (mp_netgame_flag_t *)((uint8_t *)buf + 20);
    for (unsigned i = 0; i < n; i++) { f[i].pos[0] = 10.0f * (float)i; f[i].type = rows[i][1]; f[i].usage = rows[i][0]; }
    if (mp_netgame_parse(buf, 20 + n * 20, &ng)) { failures++; fprintf(stderr, "FAIL test netgame does not parse\n"); }
}
static void track(unsigned n) {
    int16_t rows[32][2];
    for (unsigned i = 0; i < n; i++) { rows[i][0] = (int16_t)i; rows[i][1] = MP_RACE_FLAG_TRACK; }
    make_ng((const int16_t (*)[2])rows, n);
}
static float rv;
static float rnd_fixed(void *u) { (void)u; return rv; }

static void begin(mp_race_t *r, mp_game_t *g, int kind, unsigned players, int laps) {
    mp_variant_t v;
    mp_variant_race(&v, kind);
    v.score_to_win = laps;
    mp_game_init(g, &v, players, NULL);
    rv = 0.0f;
    mp_race_load_variant(r, &ng, &v, rnd_fixed, NULL);
}
/* player i stands on slot s for one tick; 1 when it counted (a countdown sound was added) */
static int touch(mp_race_t *r, mp_game_t *g, int i, int s) {
    float pos[MP_MAX_PLAYERS][3];
    uint8_t alive[MP_MAX_PLAYERS];
    memset(pos, 0, sizeof(pos));
    memset(alive, 0, sizeof(alive));
    const int before = r->nsound;
    pos[i][0] = ng.flag[r->slot_index[s]].pos[0];
    alive[i] = 1;
    mp_race_tick(r, g, &ng, (const float (*)[3])pos, alive, NULL, rnd_fixed, NULL);
    return r->nsound > before;
}

int main(void) {
    mp_race_t r;
    mp_game_t g;

    /* 1 Normal: in order; out of order does nothing; the lap needs the first flag again */
    track(5);
    begin(&r, &g, MP_RACE_KIND_RACE, 2, 3);
    CHECK(r.nflags == 5, "5 track flags");
    CHECK(!touch(&r, &g, 0, 2), "flag 2 before 0 does nothing");
    CHECK(touch(&r, &g, 0, 0), "flag 0 first");
    CHECK(!touch(&r, &g, 0, 0), "flag 0 twice does nothing");
    CHECK(!touch(&r, &g, 0, 2), "flag 2 before 1 does nothing");
    for (int s = 1; s < 5; s++) CHECK(touch(&r, &g, 0, s), "flag in order");
    CHECK(r.laps[0] == 0, "no lap before the first flag again");
    g.tick = 900;
    CHECK(touch(&r, &g, 0, 0), "first flag again");
    CHECK(r.laps[0] == 1 && r.bits[0] == 0, "lap counted");
    CHECK(r.last_lap[0] == 900 && r.best_lap[0] == 900, "lap time");
    CHECK(g.team_score[0] == 1, "mirrored");
    CHECK(r.laps[1] == 0, "other player untouched");

    /* 2 Rally: the rally flag completes a lap, the next differs */
    track(4);
    begin(&r, &g, MP_RACE_KIND_RALLY, 1, 15);
    CHECK(r.rally_slot < 4, "rally flag chosen");
    for (int k = 0; k < 6; k++) {
        const int old = r.rally_slot;
        const int other = (old + 1) % 4;
        CHECK(!touch(&r, &g, 0, other), "not the rally flag");
        CHECK(touch(&r, &g, 0, old), "rally flag");
        CHECK(r.laps[0] == k + 1, "rally lap");
        CHECK(r.rally_slot != old && r.rally_slot < 4, "new rally flag differs");
        rv = (k & 1) ? 0.0f : 0.9f;
    }

    /* 3 reaching the laps ends it and nothing more counts */
    track(2);
    begin(&r, &g, MP_RACE_KIND_RACE, 2, 1);
    touch(&r, &g, 0, 0); touch(&r, &g, 0, 1);
    CHECK(!g.over, "not over yet");
    touch(&r, &g, 0, 0);
    CHECK(g.over && r.laps[0] == 1, "laps reached: over");
    CHECK(!mp_race_can_touch(&r, &g, 0, 0), "cannot touch after the laps");

    /* 4 team scoring: min, max, sum */
    track(2);
    {
        int8_t team[4] = { 0, 0, 1, 1 };
        mp_variant_t v;
        mp_variant_race(&v, MP_RACE_KIND_TEAM_RACE);
        v.score_to_win = 5;
        mp_game_init(&g, &v, 4, team);
        mp_race_load_variant(&r, &ng, &v, rnd_fixed, NULL);
        r.laps[0] = 2; r.laps[1] = 0;
        g.tick = 10;
        r.bits[1] = r.done_mask; r.first[1] = 0;
        CHECK(touch(&r, &g, 1, 0), "team mate lap");
        CHECK(r.laps[1] == 1, "mate has 1");
        CHECK(r.team_laps[0] == 1, "team laps = min of 2 and 1");
        CHECK(g.p[0].score == 1 && g.p[1].score == 1, "team score is the team laps");
        r.team_scoring = MP_RACE_TEAM_MAX; r.bits[1] = r.done_mask;
        touch(&r, &g, 1, 0);
        CHECK(r.team_laps[0] == 2, "max scoring");
        r.team_scoring = MP_RACE_TEAM_SUM; r.bits[1] = r.done_mask;
        touch(&r, &g, 1, 0);
        CHECK(r.team_laps[0] == 5, "sum scoring (2+3)");
    }

    /* 5 speed catch-up */
    track(2);
    begin(&r, &g, MP_RACE_KIND_RACE, 3, 9);
    r.laps[0] = 5; r.laps[1] = 4; r.laps[2] = 3;
    CHECK(fabsf(mp_race_speed(&r, &g, 0) - 1.0f) < 1e-6f, "leader 1.0");
    CHECK(fabsf(mp_race_speed(&r, &g, 1) - 1.1f) < 1e-6f, "1 behind 1.1");
    CHECK(fabsf(mp_race_speed(&r, &g, 2) - 1.2f) < 1e-6f, "2 behind 1.2");
    begin(&r, &g, MP_RACE_KIND_RALLY, 2, 25);
    r.laps[0] = 3;
    CHECK(fabsf(mp_race_speed(&r, &g, 1) - 1.1f) < 1e-6f, "rally 3 behind = 1.1");
    r.laps[0] = 2;
    CHECK(fabsf(mp_race_speed(&r, &g, 1) - 1.0f) < 1e-6f, "rally 2 behind = 1.0");

    /* 6 touch radius: foot 1.5 with z 0.6, vehicle 2.5 any height */
    track(2);
    begin(&r, &g, MP_RACE_KIND_RACE, 1, 3);
    {
        float p[3] = { 1.4f, 0, 0.5f };
        CHECK(mp_race_find(&r, &ng, p, MP_RACE_FOOT_RADIUS, MP_RACE_FOOT_Z) == 0, "foot inside");
        p[0] = 1.6f; CHECK(mp_race_find(&r, &ng, p, MP_RACE_FOOT_RADIUS, MP_RACE_FOOT_Z) < 0, "foot outside");
        p[0] = 1.45f; p[2] = 0.5f; CHECK(mp_race_find(&r, &ng, p, MP_RACE_FOOT_RADIUS, MP_RACE_FOOT_Z) < 0, "foot: 3-D 1.53 is outside 1.5");
        p[0] = 1.0f; p[2] = 0.7f; CHECK(mp_race_find(&r, &ng, p, MP_RACE_FOOT_RADIUS, MP_RACE_FOOT_Z) < 0, "foot too high");
        p[0] = 2.4f; p[2] = 0.0f; CHECK(mp_race_find(&r, &ng, p, MP_RACE_VEH_RADIUS, 0.0f) == 0, "vehicle inside");
        p[0] = 2.6f; CHECK(mp_race_find(&r, &ng, p, MP_RACE_VEH_RADIUS, 0.0f) < 0, "vehicle outside");
    }

    /* 7 duplicate indices get a free one; index >= 32 and other flag types are ignored */
    {
        const int16_t rows[5][2] = { {0, 3}, {1, 3}, {1, 3}, {40, 3}, {2, 4} };
        make_ng(rows, 5);
        begin(&r, &g, MP_RACE_KIND_RACE, 1, 3);
        CHECK(r.nflags == 3, "3 flags: 40 ignored, type 4 not a track flag");
        CHECK(r.slot_index[0] == 0 && r.slot_index[1] == 1 && r.slot_index[2] == 2, "unique slots in order");
        const int16_t dup[3][2] = { {0, 3}, {0, 3}, {0, 3} };
        make_ng(dup, 3);
        begin(&r, &g, MP_RACE_KIND_RACE, 1, 3);
        CHECK(r.nflags == 3, "three duplicates get three slots");
    }

    /* 8 score order: laps*33 + flags this lap */
    track(3);
    begin(&r, &g, MP_RACE_KIND_RACE, 2, 9);
    touch(&r, &g, 0, 0); touch(&r, &g, 0, 1);
    CHECK(g.p[0].score == 2, "two flags in a lap = 2");
    r.laps[1] = 1; mp_race_mirror(&r, &g);
    CHECK(g.p[1].score == 33 && g.p[1].score > g.p[0].score, "a lap beats the flags of a lap");

    /* 9 no track: nothing counts, nothing crashes */
    {
        const int16_t none[1][2] = { {0, 8} };
        make_ng(none, 1);
        begin(&r, &g, MP_RACE_KIND_RACE, 1, 3);
        CHECK(r.nflags == 0, "no track");
        CHECK(!mp_race_can_touch(&r, &g, 0, 0), "no flag to touch");
        CHECK(mp_race_next_slot(&r, 0) < 0, "no next flag");
    }

    /* the bot's goal */
    track(3);
    begin(&r, &g, MP_RACE_KIND_RACE, 1, 3);
    CHECK(mp_race_next_slot(&r, 0) == 0, "first goal flag 0");
    touch(&r, &g, 0, 0);
    CHECK(mp_race_next_slot(&r, 0) == 1, "next goal flag 1");
    touch(&r, &g, 0, 1); touch(&r, &g, 0, 2);
    CHECK(mp_race_next_slot(&r, 0) == 0, "all flags: the finish line");
    CHECK(mp_race_lap_of(&r, &g, 0) == 1, "lap 1 of 3");

    printf("mp_race: %d failures, state %u B\n", failures, (unsigned)sizeof(mp_race_t));
    return failures ? 1 : 0;
}
