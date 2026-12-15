/* Host test of the MULTIPLAYER match glue (src/mp_level.h) and the fixed graphics profile (src/mp_video.h), S5. Built by tests/test_mp_engine.py with menu.c,
 * settings.c, controls.c, map.c (video_apply_preset). Prints "mp_level: 0 failures". */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "mp_level.h"
#include "mp_video.h"

static int failures;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)

/* an mpgame.bin in memory: n starts with the given type[0], no other rows */
static void *netgame(const int16_t *type0, unsigned n, uint32_t *len) {
    *len = 20u + 28u * n;
    uint8_t *b = malloc(*len + 4u);   /* malloc is at least 8-byte aligned (mp_netgame_parse wants 4) */
    memset(b, 0, *len);
    mp_netgame_header_t h = { { 'M', 'P', 'G', '1' }, 1, (uint16_t)n, 0, 0, 0, 0, 0, 0 };
    memcpy(b, &h, sizeof(h));
    for (unsigned i = 0; i < n; i++) {
        mp_netgame_start_t s = { { (float)i, 0.0f, 0.0f }, 0.0f, (int16_t)(i & 1), 0, { type0[i], 0, 0, 0 } };
        memcpy(b + 20 + 28 * i, &s, sizeof(s));
    }
    return b;
}

/* A Halo 2 arena whose starts have no game type (Containment, Warlock): the OpenCE load keeps
 * none; the Halo 2 load keeps the first 64, each usable by every game type. */
static void halo2_untyped_starts(void) {
    enum {
        ROWS = 70,   /* past the cap: the first 64 kept, as on any map */
    };
    int16_t none[ROWS];
    for (int i = 0; i < ROWS; i++)
        none[i] = MP_GT_NONE;
    uint32_t len;
    void *b = netgame(none, ROWS, &len);
    mp_netgame_t ng;
    CHECK(mp_netgame_parse(b, len, &ng) == 0);
    static mp_match_t m;
    CHECK(mp_match_load_starts(&m, &ng, MP_GT_SLAYER) == 0);
    CHECK(mp_match_load_starts_any_type(&m, &ng) == MP_LEVEL_MAX_STARTS);
    CHECK(m.dropped_starts == ROWS - MP_LEVEL_MAX_STARTS);
    CHECK(m.start[0].pos[0] == 0.0f);
    CHECK(m.start[MP_LEVEL_MAX_STARTS - 1].pos[0] == (float)(MP_LEVEL_MAX_STARTS - 1));
    for (unsigned k = 0; k < m.starts; k++) {
        CHECK(mp_match_game_type(MP_GT_SLAYER, 4, m.start[k].types));
        CHECK(mp_match_game_type(MP_GT_CTF, 4, m.start[k].types));
    }
    free(b);
}

static void starts(void) {
    /* Blood Gulch's mix (ISO 2026-11-03): 38 ctf (1), 17 race (5), 16 "all except race and ctf" (14) -> 16 Slayer starts */
    int16_t t[71];
    for (int i = 0; i < 71; i++) t[i] = i < 38 ? MP_GT_CTF : i < 55 ? MP_GT_RACE : MP_GT_ALL_NORMAL;
    uint32_t len;
    void *b = netgame(t, 71, &len);
    mp_netgame_t ng;
    CHECK(mp_netgame_parse(b, len, &ng) == 0);
    static mp_match_t m;
    CHECK(mp_match_load_starts(&m, &ng, MP_GT_SLAYER) == 16 && m.dropped_starts == 0);
    CHECK(m.start[0].pos[0] == 55.0f && m.start[15].pos[0] == 70.0f);   /* scenario order kept */
    CHECK(mp_match_load_starts(&m, &ng, MP_GT_CTF) == 38);
    free(b);
    /* Hang 'Em High: 39 ctf + 28 "all except ctf" (13) -> 28; Midship: 48 "all games" (12) -> 48 */
    for (int i = 0; i < 67; i++) t[i] = i < 39 ? MP_GT_CTF : MP_GT_ALL_NON_TEAM;
    b = netgame(t, 67, &len);
    CHECK(mp_netgame_parse(b, len, &ng) == 0 && mp_match_load_starts(&m, &ng, MP_GT_SLAYER) == 28);
    free(b);
    for (int i = 0; i < 48; i++) t[i] = MP_GT_ALL;
    b = netgame(t, 48, &len);
    CHECK(mp_netgame_parse(b, len, &ng) == 0 && mp_match_load_starts(&m, &ng, MP_GT_SLAYER) == 48);
    /* a begin keeps the starts */
    mp_match_begin(&m, 0, 7, 0, 0);
    CHECK(m.starts == 48 && m.start[47].pos[0] == 47.0f);
    free(b);
    /* more than the cap: kept up to it, the rest counted */
    int16_t many[70];
    for (int i = 0; i < 70; i++) many[i] = MP_GT_ALL;
    b = netgame(many, 70, &len);
    CHECK(mp_netgame_parse(b, len, &ng) == 0 && mp_match_load_starts(&m, &ng, MP_GT_SLAYER) == MP_LEVEL_MAX_STARTS && m.dropped_starts == 70 - MP_LEVEL_MAX_STARTS);
    free(b);
    /* #219: Team Slayer with FORCE TEAM SPAWNS. Blood Gulch's CTF starts carry only the CTF type (the fixture: team i & 1), so the plain Slayer load kept
     * none of them and game_engine_force_team_spawns (game_engine.c:3575-3608) never found a team start: any team spawned anywhere. The forced load keeps
     * the red / blue CTF starts first, then the Slayer ones, and the force now holds for both teams. */
    for (int i = 0; i < 71; i++) t[i] = i < 38 ? MP_GT_CTF : i < 55 ? MP_GT_RACE : MP_GT_ALL_NORMAL;
    b = netgame(t, 71, &len);
    CHECK(mp_netgame_parse(b, len, &ng) == 0);
    static mp_game_t tg;
    memset(&tg, 0, sizeof(tg));
    tg.v.teams = 1; tg.v.mode = MP_MODE_SLAYER; tg.v.force_team_spawns = 1; tg.count = 2; tg.p[0].team = 0; tg.p[1].team = 1;
    CHECK(mp_match_load_starts(&m, &ng, MP_GT_SLAYER) == 16);
    CHECK(!mp_force_team_spawns(&tg, 0, m.start, m.starts));   /* the bug: no CTF start loaded, no force */
    CHECK(mp_match_load_starts_forced(&m, &ng, MP_GT_SLAYER, 1) == 54 && m.dropped_starts == 0);
    CHECK(m.start[0].pos[0] == 0.0f && m.start[37].pos[0] == 37.0f && m.start[38].pos[0] == 55.0f);   /* the CTF starts first, then the Slayer ones, scenario order */
    CHECK(mp_force_team_spawns(&tg, 0, m.start, m.starts) && mp_force_team_spawns(&tg, 1, m.start, m.starts));
    CHECK(mp_match_load_starts_forced(&m, &ng, MP_GT_SLAYER, 0) == 16);   /* no force: the plain load */
    free(b);
    /* Hang 'Em High: 39 CTF + 28 Slayer = 67 past the cap: every CTF start kept, 3 Slayer starts dropped (the forced rating reads only the CTF ones) */
    for (int i = 0; i < 67; i++) t[i] = i < 39 ? MP_GT_CTF : MP_GT_ALL_NON_TEAM;
    b = netgame(t, 67, &len);
    CHECK(mp_netgame_parse(b, len, &ng) == 0 && mp_match_load_starts_forced(&m, &ng, MP_GT_SLAYER, 1) == MP_LEVEL_MAX_STARTS && m.dropped_starts == 3);
    { unsigned ctf = 0; for (unsigned k = 0; k < m.starts; k++) ctf += mp_match_game_type(MP_GT_CTF, 4, m.start[k].types) != 0; CHECK(ctf == 39); }
    free(b);
    halo2_untyped_starts();
}

static int kills_feed;
static void match(void) {
    static mp_match_t m;
    memset(&m, 0, sizeof(m));
    /* free for all, 7 bots: every player his own team, every faction mapped */
    mp_match_begin(&m, 0, 7, 0, 0);
    CHECK(m.game.count == 8 && m.game.v.score_to_win == 15 && m.hook.damage_scale == 1.0f && m.hook.user == &m && m.hook.damage == mp_match_on_damage);
    CHECK(m.hook.team[GP_PLAYER] == 0);
    for (int p = 1; p < 8; p++) CHECK(m.hook.team[GP_MP_FACTION0 + p - 1] == p && mp_faction_of(p) == GP_MP_FACTION0 + p - 1);
    for (int f = 0; f < GP_MP_FACTION_SLOTS; f++)
        if (f != GP_PLAYER && (f < GP_MP_FACTION0 || f >= GP_MP_FACTION0 + 7)) CHECK(m.hook.team[f] == -1);   /* campaign factions: no team, never hostile (gameplay.c mp_hostile) */
    CHECK(GP_MP_FACTION0 + 6 < GP_MP_FACTION_SLOTS);
    /* bots bound to actor slots 3 and 9 */
    mp_match_bind(&m, 1, 3);
    mp_match_bind(&m, 2, 9);
    mp_match_human_spawned(&m);
    CHECK(mp_match_player(&m, -1) == 0 && mp_match_player(&m, 3) == 1 && mp_match_player(&m, 9) == 2 && mp_match_player(&m, 4) == MP_NONE && mp_match_player(&m, GP_TARGET_NONE) == MP_NONE);
    /* the human hits bot 1 (slot 3) and bot 2 hits it too, the human's damage is larger, bot 2's blow: an enemy's blow, so only the killer's row counts
     * (game_statistics_record_kill: the other rows count only for a death with no enemy killer): bot 2 gets the kill */
    m.game.tick = 400;
    m.hook.damage(m.hook.user, 3, -1, 60.0f);
    m.game.tick = 410;
    m.hook.damage(m.hook.user, 3, 9, 20.0f);
    int who = -9;
    mp_kill_msgs_t msg = mp_match_died(&m, 1, 9, &who);
    CHECK(who == 2 && m.game.p[2].score == 1 && m.game.p[0].score == 0 && m.game.p[1].deaths == 1);
    CHECK(msg.to_dead == MP_MSG_KILLED_BY_PLAYER);
    CHECK(m.actor_of[1] == -1 && m.player_of_actor[3] == -1);   /* the slot is free again */
    CHECK(m.att[1].a[0].tick == MP_NONE && m.att[1].a[1].tick == MP_NONE);   /* a fresh unit has no attackers */
    CHECK(m.game.p[1].respawn_timer >= MP_RESPAWN_MIN_TICKS);
    /* own grenade: his own row, a suicide (-1, slayer_engine_player_killed_player: his 1 kill above, 0 now) */
    m.game.tick = 900;
    m.hook.damage(m.hook.user, 9, 9, 80.0f);
    CHECK(m.att[2].a[0].player == 2 && m.att[2].a[0].tick == 900);
    msg = mp_match_died(&m, 2, 9, &who);
    CHECK(who == 2 && m.game.p[2].score == 0 && m.game.p[2].suicides == 1 && msg.to_dead == MP_MSG_KILLED_BY_SELF);
    /* damage to a non-player actor slot, from none: nothing recorded, nothing breaks */
    m.hook.damage(m.hook.user, 20, GP_TARGET_NONE, 5.0f);
    m.hook.damage(m.hook.user, GP_TARGET_NONE, -1, 5.0f);
    /* a fall (no killer): no credit, no score change for anyone (killer none) */
    mp_match_bind(&m, 1, 5);
    m.game.tick = 2000;
    msg = mp_match_died(&m, 1, GP_TARGET_NONE, &who);
    CHECK(who == MP_NONE && m.game.p[1].deaths == 2 && msg.to_dead == MP_MSG_KILLED_BY_UNKNOWN);
    kills_feed = m.game.p[2].kills;
    CHECK(kills_feed == 1 && m.game.p[0].kills == 0);

    /* Team Slayer, 3 bots, the human blue: teams alternate from his, the score is 50, team mates share a team in the hook */
    mp_match_begin(&m, 1, 3, 1, 0);
    CHECK(m.game.count == 4 && m.game.v.score_to_win == 50 && m.game.v.respawn_time == 300);
    CHECK(m.game.p[0].team == 1 && m.game.p[1].team == 0 && m.game.p[2].team == 1 && m.game.p[3].team == 0);
    CHECK(m.hook.team[GP_PLAYER] == 1 && m.hook.team[GP_MP_FACTION0 + 1] == 1 && m.hook.team[GP_MP_FACTION0] == 0);
    /* the menu's SCORE row */
    mp_match_begin(&m, 1, 3, 0, 25);
    CHECK(m.game.v.score_to_win == 25);
    /* 9 players asked: 7 bots */
    mp_match_begin(&m, 0, 12, 0, 0);
    CHECK(m.game.count == MP_MAX_PLAYERS);
    /* game_engine_get_damage_multiplier */
    CHECK(mp_damage_multiplier(1.0f) == 1.0f && mp_damage_multiplier(2.0f) == 0.5f && mp_damage_multiplier(0.1f) == 4.0f && mp_damage_multiplier(9.0f) == 0.25f);
    /* bind refuses the human and out of range slots */
    mp_match_bind(&m, 0, 4);
    mp_match_bind(&m, 3, GP_MAX_ACTORS);
    CHECK(m.player_of_actor[4] == -1 && m.actor_of[3] == -1);
}

static float half(void *user) { (void)user; return 0.5f; }

/* players.c:4928-4942: who spawns this tick, where, and the retry when no start rates */
static void respawns(void) {
    static mp_match_t m;
    memset(&m, 0, sizeof(m));
    m.starts = 4;
    for (int k = 0; k < 4; k++) { m.start[k].pos[0] = (float)(k * 30); m.start[k].types[0] = MP_GT_ALL; m.start[k].team = 0; }
    mp_match_begin(&m, 0, 3, 0, 15);   /* free for all, the human + 3 bots */
    float pos[MP_MAX_PLAYERS][3] = { { 0 } };
    uint8_t alive[MP_MAX_PLAYERS] = { 0 };
    int8_t who[MP_MAX_PLAYERS];
    uint8_t at[MP_MAX_PLAYERS];
    int snd = -5;
    unsigned n = mp_match_respawns(&m, (const float (*)[3])pos, alive, half, NULL, who, at, &snd);
    CHECK(n == 4 && who[0] == 0 && who[3] == 3);   /* the first spawn of everyone: no timer, no gate before tick 3 */
    int distinct = 1;
    for (unsigned a = 0; a < n; a++) for (unsigned b = a + 1; b < n; b++) if (at[a] == at[b]) distinct = 0;
    CHECK(distinct);   /* each spawn is seen by the next one's rating: four players, four starts */
    CHECK(snd == MP_SND_NONE);
    mp_match_human_spawned(&m);
    for (int i = 1; i <= 3; i++) mp_match_bind(&m, i, 10 + i);
    CHECK(mp_match_respawns(&m, (const float (*)[3])pos, alive, half, NULL, who, at, &snd) == 0);   /* all alive: nobody */
    int credited = -1;
    mp_match_on_damage(&m, -1, 11, 50.0f);   /* bot 1 hits the human, then the human dies */
    mp_match_died(&m, 0, 11, &credited);
    CHECK(credited == 1 && !m.game.p[0].alive && m.game.p[0].respawn_timer > 0);
    const int32_t timer = m.game.p[0].respawn_timer;
    int countdown = 0, spawned_tick = -1;
    for (int32_t t = 0; t < timer + 64 && spawned_tick < 0; t++) {
        n = mp_match_respawns(&m, (const float (*)[3])pos, alive, half, NULL, who, at, &snd);
        countdown += snd == MP_SND_COUNTDOWN;
        if (n) { CHECK(n == 1 && who[0] == 0); spawned_tick = m.game.tick; }
        mp_tick(&m.game);
    }
    CHECK(spawned_tick >= 0 && spawned_tick % 32 == 0);   /* the human (slot 0) on the tick % 32 == 0 gate */
    CHECK(countdown == (timer >= 90 ? 3 : timer >= 60 ? 2 : timer >= 30 ? 1 : 0));   /* the 3 / 2 / 1 s beeps */
    /* no start rates (none of this game type): no spawn, timer 1, asked again */
    static mp_match_t e;
    memset(&e, 0, sizeof(e));
    mp_match_begin(&e, 0, 1, 0, 15);
    CHECK(mp_match_respawns(&e, (const float (*)[3])pos, alive, half, NULL, who, at, &snd) == 0 && e.game.p[0].respawn_timer == 1 && !e.game.p[0].alive);
}

static void video(void) {
    video_t saved, v;
    memset(&saved, 0, sizeof(saved));
    video_apply_preset(&saved, VIDEO_PRESET_FIDELITY);
    saved.res_index = 2; saved.widescreen = 1; saved.hud_margin = 3; saved.age = 77; saved.frame_rate = VIDEO_FPS_UNCAPPED; saved.crt_filter = VIDEO_CRT_TV;
    const video_t keep = saved;
    video_mp_profile(&saved, &v);
    const video_preset_t *p = &video_presets[VIDEO_PRESET_DEFAULT];
    CHECK(v.object_detail == p->object_detail && v.draw_distance == p->draw_distance && v.particles == p->particles && v.object_distance == p->object_distance);
    CHECK(v.object_shadows == p->object_shadows && v.reflection_armour == p->reflection_armour && v.cutscene_detail == p->cutscene_detail);
    CHECK(v.res_index == 2 && v.widescreen == 1 && v.hud_margin == 3 && v.age == 77 && v.crt_filter == VIDEO_CRT_TV);   /* the player's picture (FILTER, #155, too) */
    CHECK(v.frame_rate == VIDEO_FPS_CAP30);
    CHECK(!memcmp(&saved, &keep, sizeof(keep)));   /* the saved set is not touched */
    video_t again = v;
    video_mp_profile(&again, &again);   /* in place: the same */
    CHECK(!memcmp(&again, &v, sizeof(v)));
    video_t other = keep;   /* any saved quality gives the same quality knobs: no edge from a setting */
    video_apply_preset(&other, VIDEO_PRESET_PERFORMANCE);
    video_t w;
    video_mp_profile(&other, &w);
    CHECK(w.object_detail == v.object_detail && w.draw_distance == v.draw_distance && w.particles == v.particles && w.anti_aliasing == v.anti_aliasing);
}

int main(void) {
    starts();
    match();
    respawns();
    video();
    printf("mp_level: %d failures\n", failures);
    return failures != 0;
}
