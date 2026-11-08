/* Host test of src/mp_ctf.h (MULTIPLAYER Capture the Flag, OpenCE game_engine_ctf.c; docs/archive/multiplayer/MP_MODE_CTF.md S11). Run by tests/test_mp_engine.py. */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "mp_ctf.h"

static int failures;
#define CHECK(c, msg) do { if (!(c)) { failures++; fprintf(stderr, "FAIL %s:%d %s\n", __FILE__, __LINE__, msg); } } while (0)

static uint32_t buf[(20 + 8 * 20) / 4 + 1];
static mp_netgame_t ng;
static void make_ng(const float (*pos)[3], const int16_t *team, unsigned n) {   /* CTF flags (type 0), team = usage */
    memset(buf, 0, sizeof(buf));
    mp_netgame_header_t *hd = (mp_netgame_header_t *)buf;
    memcpy(hd->magic, "MPG1", 4); hd->version = 1; hd->flags = (uint16_t)n;
    mp_netgame_flag_t *f = (mp_netgame_flag_t *)((uint8_t *)buf + 20);
    for (unsigned i = 0; i < n; i++) { memcpy(f[i].pos, pos[i], 12); f[i].type = MP_FLAG_CTF; f[i].usage = team[i]; }
    if (mp_netgame_parse(buf, 20 + n * 20, &ng)) { failures++; fprintf(stderr, "FAIL test netgame does not parse\n"); }
}

static const float RED[3] = { 0, 0, 0 }, MID[3] = { 50, 0, 0 };
static float P[MP_MAX_PLAYERS][3];
static uint8_t A[MP_MAX_PLAYERS];

static void begin(mp_ctf_t *c, mp_game_t *g, int kind, unsigned players, int assault) {
    const float fp[2][3] = { { 0, 0, 0 }, { 100, 0, 0 } };
    const int16_t ft[2] = { 0, 1 };
    make_ng(fp, ft, 2);
    mp_variant_t v;
    mp_variant_ctf(&v, kind);
    mp_game_init(g, &v, players, NULL);   /* 0 red, 1 blue, 2 red, 3 blue */
    if (!mp_ctf_load(c, &ng, kind, assault)) { failures++; fprintf(stderr, "FAIL load\n"); }
    for (unsigned i = 0; i < players; i++) { g->p[i].alive = 1; A[i] = 1; memcpy(P[i], MID, 12); }
}
static void tick(mp_ctf_t *c, mp_game_t *g) { mp_ctf_tick(c, g, (const float (*)[3])P, A); mp_tick(g); }
static void rtick(mp_ctf_t *c, mp_game_t *g) { mp_ctf_flush(c); tick(c, g); }   /* a level that reads, flushes, then ticks */
static int has_sound(const mp_ctf_t *c, int id) { for (unsigned i = 0; i < c->nsound; i++) if (c->sound[i] == id) return 1; return 0; }
static const mp_ctf_msg_t *find_msg(const mp_ctf_t *c, int str) { for (unsigned i = 0; i < c->nmsg; i++) if (c->msg[i].str == str) return &c->msg[i]; return NULL; }

static void touch_then_tick_keeps_events(void) {   /* OpenCE order: item scan (touch) -> player update -> engine update: the touch's sound and message survive the tick */
    mp_ctf_t c; mp_game_t g;
    begin(&c, &g, MP_CTF_CTF, 4, 0);
    mp_ctf_touch(&c, &g, 0, 1);
    tick(&c, &g);
    CHECK(has_sound(&c, MP_CTF_SND_RED_HAS_FLAG) && find_msg(&c, MP_CTF_STR_ENEMY_HAS_FLAG), "grab sound and message are still there after the tick");
    mp_ctf_flush(&c);
    CHECK(c.nsound == 0 && c.nmsg == 0, "flush empties them");
    const float spot[3] = { 30, 5, 1 };
    mp_ctf_unit_died(&c, 0, spot);
    mp_ctf_touch(&c, &g, 1, 1);
    tick(&c, &g);
    CHECK(has_sound(&c, MP_CTF_SND_BLUE_RETURNED), "return sound survives the tick");
}

static void variants(void) {
    mp_variant_t v;
    mp_variant_ctf(&v, MP_CTF_CTF);
    CHECK(v.mode == MP_MODE_CTF && v.teams && v.team_bound && v.respawn_time == 300 && v.suicide_penalty == 150 && v.health == 1.0f && v.score_to_win == 3, "CTF");
    mp_variant_ctf(&v, MP_CTF_PRO);
    CHECK(v.respawn_time == 300 && v.suicide_penalty == 450 && v.health == 1.0f && mp_ctf_generic_start_eq(MP_CTF_PRO), "CTF Pro");
    mp_variant_ctf(&v, MP_CTF_IRON);
    CHECK(v.respawn_time == 450 && v.suicide_penalty == 150 && v.health == 2.0f && !mp_ctf_generic_start_eq(MP_CTF_IRON), "Iron CTF");
    CHECK(v.motion_sensor && v.friendly_navpoints && mp_ctf_start_sound() == 22, "flags and start sound");
}

static void load(void) {
    mp_ctf_t c; mp_game_t g;
    begin(&c, &g, MP_CTF_CTF, 2, 0);
    CHECK(c.slot_flag[0] == 0 && c.slot_flag[1] == 1 && c.home[1][0] == 100.0f && c.pos[0][0] == 0.0f, "normal: slot t = team t's flag");
    begin(&c, &g, MP_CTF_CTF, 2, 1);
    CHECK(c.slot_flag[0] == 1 && c.slot_flag[1] == 0 && c.home[0][0] == 100.0f, "assault: slot t reads the other team's flag");
    /* a missing flag; first match in tag order wins */
    const float fp[3][3] = { { 5, 0, 0 }, { 6, 0, 0 }, { 7, 0, 0 } };
    const int16_t one[1] = { 0 };
    make_ng(fp, one, 1);
    mp_variant_t v; mp_variant_ctf(&v, MP_CTF_CTF);
    CHECK(!mp_ctf_load(&c, &ng, MP_CTF_CTF, 0), "missing the second flag: 0");
    const int16_t dup[3] = { 1, 0, 0 };
    make_ng(fp, dup, 3);
    CHECK(mp_ctf_load(&c, &ng, MP_CTF_CTF, 0) && c.slot_flag[0] == 1 && c.home[0][0] == 6.0f, "first flag of team 0 in tag order");
    /* the starts: normal keeps the near ones */
    begin(&c, &g, MP_CTF_CTF, 2, 0);
    mp_start_t st[5] = {
        { { 10, 0, 0 }, 0, 0, { MP_GT_CTF, 0, 0, 0 } },      /* red, near red: ok */
        { { 90, 0, 0 }, 0, 0, { MP_GT_CTF, 0, 0, 0 } },      /* red, near blue: bad */
        { { 90, 0, 0 }, 0, 1, { MP_GT_CTF, 0, 0, 0 } },      /* blue near blue: ok */
        { { 10, 0, 0 }, 0, 2, { MP_GT_CTF, 0, 0, 0 } },      /* team index 2: not used */
        { { 90, 0, 0 }, 0, 0, { MP_GT_SLAYER, 0, 0, 0 } },   /* not a CTF start: untouched */
    };
    CHECK(mp_ctf_filter_starts(&c, st, 5) == 2 && st[0].team == 0 && st[1].team == 3 && st[2].team == 1 && st[3].team == 3 && st[4].team == 0, "start filter, normal");
    begin(&c, &g, MP_CTF_CTF, 2, 1);
    mp_start_t as[2] = { { { 10, 0, 0 }, 0, 0, { MP_GT_CTF, 0, 0, 0 } }, { { 90, 0, 0 }, 0, 0, { MP_GT_CTF, 0, 0, 0 } } };
    mp_ctf_filter_starts(&c, as, 2);
    CHECK(as[0].team == 0 && as[1].team == 3, "start filter, assault: the opposite test over the swapped slots (spec: dist(own slot) < dist(other slot) is bad)");
}

static float half(void *u) { (void)u; return 0.5f; }
static void spawns(void) {
    mp_ctf_t c; mp_game_t g;
    begin(&c, &g, MP_CTF_CTF, 3, 0);   /* 0 red, 1 blue, 2 red */
    mp_start_t st[2] = { { { 0, 0, 0 }, 0, 1, { MP_GT_CTF, 0, 0, 0 } }, { { 30, 0, 0 }, 0, 0, { MP_GT_CTF, 0, 0, 0 } } };
    float pos[3][3] = { { 500, 0, 0 }, { 500, 0, 0 }, { 500, 0, 0 } };
    uint8_t al[3] = { 0, 0, 0 };
    CHECK(mp_pick_start(&g, 0, st, 2, (const float (*)[3])pos, al, NULL, half, NULL) == 1, "red spawns at the red start only");
    CHECK(mp_pick_start(&g, 1, st, 2, (const float (*)[3])pos, al, NULL, half, NULL) == 0, "blue spawns at the blue start only");
    mp_variant_t v; mp_variant_slayer(&v, 1); mp_game_init(&g, &v, 3, NULL);
    st[0].types[0] = st[1].types[0] = MP_GT_ALL_NORMAL;
    CHECK(mp_pick_start(&g, 0, st, 2, (const float (*)[3])pos, al, NULL, half, NULL) >= 0, "Slayer: team index does not matter");
    /* King / Oddball match their own start types */
    mp_game_t k; mp_variant_t kv = v; kv.mode = MP_MODE_KING; mp_game_init(&k, &kv, 2, NULL);
    st[0].types[0] = MP_GT_KING; st[1].types[0] = MP_GT_SLAYER;
    CHECK(mp_pick_start(&k, 0, st, 2, (const float (*)[3])pos, al, NULL, half, NULL) == 0, "King matches its own start type");
    {   /* #98 FORCE TEAM SPAWNS (game_engine.c:3575-3617): Team Slayer at the CTF starts of the player's own team, only when both teams have one */
        mp_start_t ts[3] = { { { 0, 0, 0 }, 0, 0, { MP_GT_CTF, 0, 0, 0 } }, { { 90, 0, 0 }, 0, 1, { MP_GT_CTF, 0, 0, 0 } }, { { 45, 0, 0 }, 0, 0, { MP_GT_ALL_NORMAL, 0, 0, 0 } } };
        mp_variant_t tv; mp_variant_slayer(&tv, 1);
        mp_game_t t; mp_game_init(&t, &tv, 2, NULL);   /* 0 red, 1 blue */
        CHECK(mp_pick_start(&t, 0, ts, 3, (const float (*)[3])pos, al, NULL, half, NULL) == 2, "off (OpenCE's default): Team Slayer takes the Slayer start");
        tv.force_team_spawns = 1; mp_game_init(&t, &tv, 2, NULL);
        CHECK(mp_pick_start(&t, 0, ts, 3, (const float (*)[3])pos, al, NULL, half, NULL) == 0, "on: red at the red CTF start");
        CHECK(mp_pick_start(&t, 1, ts, 3, (const float (*)[3])pos, al, NULL, half, NULL) == 1, "on: blue at the blue CTF start");
        ts[1].team = 0;
        CHECK(mp_pick_start(&t, 1, ts, 3, (const float (*)[3])pos, al, NULL, half, NULL) == 2, "on, no blue CTF start: the normal rule");
        mp_variant_t fv; mp_variant_slayer(&fv, 0); fv.force_team_spawns = 1; mp_game_init(&t, &fv, 2, NULL);
        CHECK(!mp_force_team_spawns(&t, 0, ts, 3), "free for all: never");
    }
}

static void grab_and_return(void) {
    mp_ctf_t c; mp_game_t g;
    begin(&c, &g, MP_CTF_CTF, 4, 0);   /* 0 red, 1 blue, 2 red, 3 blue */
    CHECK(mp_ctf_touch(&c, &g, 0, 0) == MP_CTF_IGNORE && c.carrier[0] == MP_NONE, "own flag at home: not allowed");
    g.tick = 10;
    CHECK(mp_ctf_touch(&c, &g, 0, 1) == MP_CTF_TAKE && c.carrier[1] == 0 && c.carrying[0] == 1 && c.handled[1] && c.flag_grabs[0] == 1 && c.warn[1], "red grabs the blue flag");
    CHECK(has_sound(&c, MP_CTF_SND_RED_HAS_FLAG), "red team has the flag sound");
    const mp_ctf_msg_t *m = find_msg(&c, MP_CTF_STR_ALLY_HAS_FLAG);
    CHECK(m && m->to == 4 && m->a == 0, "the ally message goes to player 2 only, about the grabber (player 0)");
    m = find_msg(&c, MP_CTF_STR_ENEMY_HAS_FLAG);
    CHECK(m && m->to == 10 && m->a == 0, "the enemy message goes to players 1 and 3, about the grabber");
    CHECK(mp_ctf_touch(&c, &g, 2, 1) == MP_CTF_IGNORE, "a carried flag cannot be touched");
    /* death drops it where he stands; it is still away from home */
    const float spot[3] = { 30, 5, 1 };
    mp_ctf_unit_died(&c, 0, spot);
    CHECK(c.carrier[1] == MP_NONE && c.carrying[0] == MP_NONE && c.handled[1] && c.pos[1][0] == 30.0f, "dropped at the death position, away from home");
    g.tick = 20;
    /* red re-grabs it: no second grab count; the warning stays */
    c.nsound = 0;
    CHECK(mp_ctf_touch(&c, &g, 2, 1) == MP_CTF_TAKE && c.flag_grabs[2] == 0 && c.nsound == 0, "re-grab after a drop: no second grab, no second grab sound");
    mp_ctf_unit_died(&c, 2, spot);
    /* blue touches its own flag lying away: return */
    CHECK(mp_ctf_touch(&c, &g, 1, 1) == MP_CTF_RETURN && c.flag_returns[1] == 1 && !c.handled[1] && c.pos[1][0] == 100.0f && !c.warn[1], "own flag away: returned by touch");
    CHECK(has_sound(&c, MP_CTF_SND_BLUE_RETURNED) && find_msg(&c, MP_CTF_STR_YOU_RETURNED) && find_msg(&c, MP_CTF_STR_ENEMY_RETURNED) && find_msg(&c, MP_CTF_STR_ENEMY_RETURNED)->a == 1, "return sound and messages, about the returner (player 1)");
    /* Iron CTF: touch only plays the failure sound */
    begin(&c, &g, MP_CTF_IRON, 2, 0);
    g.tick = 500;
    mp_ctf_touch(&c, &g, 0, 1);
    mp_ctf_unit_died(&c, 0, spot);
    c.nsound = 0;
    CHECK(mp_ctf_touch(&c, &g, 1, 1) == MP_CTF_IGNORE && c.handled[1] && has_sound(&c, MP_CTF_SND_FLAG_FAILURE) == 0, "Iron: blue is not the local player: no sound, no return");
    c.nsound = 0;
    mp_ctf_touch(&c, &g, 0, 0);   /* red touches its own flag: at home, nothing */
    /* a red player touching its own away flag in Iron: failure sound for the local human */
    begin(&c, &g, MP_CTF_IRON, 2, 0);
    g.tick = 500;
    mp_ctf_touch(&c, &g, 1, 0);   /* blue grabs the red flag */
    mp_ctf_unit_died(&c, 1, spot);
    c.nsound = 0;
    CHECK(mp_ctf_touch(&c, &g, 0, 0) == MP_CTF_IGNORE && c.handled[0] && has_sound(&c, MP_CTF_SND_FLAG_FAILURE), "Iron: own flag away, the human hears the failure, no return");
    c.nsound = 0;
    mp_ctf_touch(&c, &g, 0, 0);
    CHECK(c.nsound == 0, "failure sound at most one per 120 ticks");
}

static void capture(void) {
    mp_ctf_t c; mp_game_t g;
    begin(&c, &g, MP_CTF_CTF, 4, 0);
    mp_ctf_touch(&c, &g, 0, 1);   /* red takes the blue flag */
    memcpy(P[0], (float[]){ 1.0f, 0, 0 }, 12);
    c.depower = 0;
    tick(&c, &g);
    CHECK(g.team_score[0] == 1 && g.p[0].score == 1 && c.flag_scores[0] == 1 && c.carrying[0] == MP_NONE && !c.handled[1] && c.pos[1][0] == 100.0f, "capture at 1.0 wu: +1, flag home, carrier loses it");
    CHECK(has_sound(&c, MP_CTF_SND_RED_SCORE), "red team score sound");
    const mp_ctf_msg_t *m = find_msg(&c, MP_CTF_STR_YOU_SCORED);
    CHECK(m && m->to == 1 && m->a == 1 && m->b == 0, "you scored 1 to 0");
    m = find_msg(&c, MP_CTF_STR_ENEMY_SCORED);
    CHECK(m && m->to == 10 && m->a == 0 && m->b == 1, "enemy scored: their number first");
    /* 1.1 wu: no capture */
    mp_ctf_touch(&c, &g, 0, 1);
    memcpy(P[0], (float[]){ 1.1f, 0, 0 }, 12);
    tick(&c, &g);
    CHECK(g.team_score[0] == 1 && c.carrying[0] == 1, "outside 1.0 wu: no capture");
    CHECK(c.depower == 1, "the carrier's camo is depowered");
    /* CTF scores with the own flag away; Pro does not */
    begin(&c, &g, MP_CTF_CTF, 2, 0);
    mp_ctf_touch(&c, &g, 1, 0);   /* blue takes the red flag: red's flag is away */
    mp_ctf_touch(&c, &g, 0, 1);   /* red takes the blue flag */
    memcpy(P[0], RED, 12);
    tick(&c, &g);
    CHECK(g.team_score[0] == 1, "CTF: scores with the own flag away");
    begin(&c, &g, MP_CTF_PRO, 2, 0);
    mp_ctf_touch(&c, &g, 1, 0);
    mp_ctf_touch(&c, &g, 0, 1);
    memcpy(P[0], RED, 12);
    g.tick = 1000;
    tick(&c, &g);
    CHECK(g.team_score[0] == 0 && c.carrying[0] == 1 && has_sound(&c, MP_CTF_SND_FLAG_FAILURE), "Pro: own flag away: no score, the failure sound");
    rtick(&c, &g);
    CHECK(!has_sound(&c, MP_CTF_SND_FLAG_FAILURE), "failure sound once per 120 ticks");
    g.tick += 120;
    rtick(&c, &g);
    CHECK(has_sound(&c, MP_CTF_SND_FLAG_FAILURE), "and again after 120 ticks");
    c.handled[0] = 0; c.carrier[0] = MP_NONE;   /* the red flag is back: now Pro scores */
    tick(&c, &g);
    CHECK(g.team_score[0] == 1, "Pro: scores once the own flag is home");
    /* a dead carrier cannot capture */
    begin(&c, &g, MP_CTF_CTF, 2, 0);
    mp_ctf_touch(&c, &g, 0, 1);
    memcpy(P[0], RED, 12);
    A[0] = 0;
    tick(&c, &g);
    CHECK(g.team_score[0] == 0, "a dead player does not capture");
}

static void auto_return(void) {
    mp_ctf_t c; mp_game_t g;
    const float spot[3] = { 30, 5, 1 };
    begin(&c, &g, MP_CTF_CTF, 2, 0);
    g.tick = 100;
    mp_ctf_touch(&c, &g, 0, 1);
    for (int i = 0; i < 400; i++) tick(&c, &g);   /* carried 400 ticks: last_owned follows */
    CHECK(c.handled[1] && c.carrier[1] == 0 && c.last_owned[1] == g.tick - 1, "refreshed while carried");
    mp_ctf_unit_died(&c, 0, spot);
    const int32_t dropped = c.last_owned[1];
    while (c.handled[1] && g.tick < dropped + 700) { tick(&c, &g); if (g.tick - dropped <= 511) CHECK(c.handled[1], "still away up to 510 ticks"); }
    CHECK(!c.handled[1] && c.pos[1][0] == 100.0f, "back home after more than 510 ticks");
    CHECK(has_sound(&c, MP_CTF_SND_BLUE_RETURNED) && find_msg(&c, MP_CTF_STR_YOUR_FLAG_RETURNED) && find_msg(&c, MP_CTF_STR_ENEMY_FLAG_RETURNED), "untouched return sound and messages");
    CHECK(g.tick - dropped == 512, "returned on the tick after the stamp passes 510");
    /* a flag that was never touched: the reset is silent */
    begin(&c, &g, MP_CTF_CTF, 2, 0);
    int sounds = 0;
    for (int i = 0; i < 600; i++) { rtick(&c, &g); sounds += c.nsound; }
    CHECK(sounds == 0, "an untouched flag at home resets silently");
}

static void warning(void) {
    mp_ctf_t c; mp_game_t g;
    begin(&c, &g, MP_CTF_CTF, 2, 0);
    mp_ctf_touch(&c, &g, 0, 1);   /* red takes blue's flag: the warning plays the RED team has the flag? no: it names blue's: t == 0 ? blue : red */
    int n = 0, first = 0, second = 0;
    for (int i = 1; i <= 1300; i++) {
        rtick(&c, &g);
        if (has_sound(&c, MP_CTF_SND_RED_HAS_FLAG)) { n++; if (n == 1) first = i; if (n == 2) second = i; }
    }
    CHECK(n == 2 && second - first == 601, "warning repeats every 601 ticks");
    CHECK(first == 602, "the first repeat: warn_ticks passes 600");
    /* clearing the flag clears the warning */
    mp_ctf_reset_flag(&c, 1, g.tick);
    CHECK(!c.warn[1], "reset clears the warning");
}

static void ending(void) {
    mp_ctf_t c; mp_game_t g;
    begin(&c, &g, MP_CTF_CTF, 2, 0);
    for (int n = 0; n < 3; n++) {
        mp_ctf_touch(&c, &g, 0, 1);
        memcpy(P[0], RED, 12);
        tick(&c, &g);
    }
    CHECK(g.team_score[0] == 3 && g.over && has_sound(&c, MP_CTF_SND_GAME_OVER) == 1, "3 captures end the game, the game over sound");
    c.nsound = 0;
    A[0] = 1;
    g.p[0].alive = 1;
    mp_ctf_touch(&c, &g, 0, 1);
    memcpy(P[0], RED, 12);
    tick(&c, &g);
    CHECK(g.team_score[0] == 3, "nothing scores after over");
    CHECK(mp_leader(&g) == 0, "mp_leader reads the mirror");
    /* kills score nothing */
    begin(&c, &g, MP_CTF_CTF, 2, 0);
    mp_player_killed(&g, 0, 1);
    CHECK(g.team_score[0] == 0 && g.p[0].score == 0 && g.p[0].kills == 1, "a kill in CTF changes no score");
    /* nav */
    begin(&c, &g, MP_CTF_CTF, 2, 0);
    float o[3];
    CHECK(mp_ctf_nav_flag(&c, &g, 0, 1, o) && o[0] == 100.0f && !mp_ctf_nav_flag(&c, &g, 0, 0, o), "the blue flag icon is red's, not the own flag's");
    mp_ctf_touch(&c, &g, 0, 1);
    CHECK(!mp_ctf_nav_flag(&c, &g, 0, 1, o) && mp_ctf_nav_capture(&c, &g, 0, o) && o[1] == 0.5f && !mp_ctf_nav_capture(&c, &g, 1, o), "carrier: no flag icon, sees the capture icon");
    printf("mp_ctf: state %u bytes\n", (unsigned)sizeof(mp_ctf_t));
}

int main(void) {
    variants(); touch_then_tick_keeps_events(); load(); spawns(); grab_and_return(); capture(); auto_return(); warning(); ending();
    printf("mp_ctf: %d failures\n", failures);
    return failures != 0;
}
