/* Host test of src/mp_presets.h + src/mp_settings.h + the engine reads of the universal fields in src/mp_engine.h (lives, odd man out, last side standing, friendly fire
 * modes). docs/archive/multiplayer/MP_SETTINGS_INVENTORY.md. Run by tests/test_mp_engine.py. */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "mp_settings.h"
#include "mp_king.h"
#include "mp_ctf.h"
#include "mp_oddball.h"

static int failures;
#define CHECK(c, msg) do { if (!(c)) { failures++; fprintf(stderr, "FAIL %s:%d %s\n", __FILE__, __LINE__, msg); } } while (0)

static void presets(void) {
    mp_variant_t v;
    CHECK(MP_PRESET_COUNT == 26, "26 retail types");
    for (int i = 0; i < MP_PRESET_COUNT; i++) CHECK(mp_preset_names[i] && mp_preset_names[i][0], "named");
    mp_variant_preset(&v, MP_PRESET_ELIMINATION);
    CHECK(v.mode == MP_MODE_SLAYER && v.lives == 1 && v.score_to_win == 25 && v.respawn_time == 0 && v.goal_radar == MP_RADAR_MOTION_TRACKER, "Elimination");
    mp_variant_preset(&v, MP_PRESET_PHANTOMS);
    CHECK(v.always_invisible && !v.motion_sensor && v.kill_in_order && v.no_death_bonus && v.no_kill_penalty && v.goal_radar == MP_RADAR_NAV_POINT && v.radar_players == 2, "Phantoms");
    mp_variant_preset(&v, MP_PRESET_ENDURANCE);
    CHECK(v.lives == 5 && v.odd_man_out && v.respawn_time_growth == 300 && v.score_to_win == 10, "Endurance");
    mp_variant_preset(&v, MP_PRESET_ROCKETS);
    CHECK(v.weapon_set == 6 && v.generic_start_eq && v.score_to_win == 25, "Rockets");
    mp_variant_preset(&v, MP_PRESET_SNIPERS);
    CHECK(v.weapon_set == 4 && v.respawn_time_growth == 150 && v.generic_start_eq && v.score_to_win == 15, "Snipers");
    mp_variant_preset(&v, MP_PRESET_SLAYER_PRO);
    CHECK(v.no_death_bonus && v.no_kill_penalty && v.suicide_penalty == 450 && v.generic_start_eq && v.goal_radar == MP_RADAR_MOTION_TRACKER, "Slayer Pro");
    mp_variant_preset(&v, MP_PRESET_ACCUMULATION);
    CHECK(v.goal_radar == MP_RADAR_NONE && v.ball_count == 16 && v.ball_type == 1 && v.score_to_win == 5 * 1800 && v.vehicle_set == 1, "Accumulation");
    mp_variant_preset(&v, MP_PRESET_STALKER);
    CHECK(v.ball_type == 2 && v.ball_speed == 2 && v.ball_trait_with == 1 && v.ball_trait_without == 3 && v.score_to_win == 10 && v.goal_radar == MP_RADAR_MOTION_TRACKER, "Stalker");
    mp_variant_preset(&v, MP_PRESET_INVASION);
    CHECK(v.ctf_assault && v.lives == 5 && v.respawn_time == 0 && v.team_bound, "Invasion");
    mp_variant_preset(&v, MP_PRESET_IRON_CTF);
    CHECK(v.ctf_must_reset && v.health == 2.0f && v.vehicle_set == 4 && v.respawn_time == 450, "Iron CTF");
    mp_variant_preset(&v, MP_PRESET_RALLY);
    CHECK(v.mode == MP_MODE_RACE && v.race_type == 2 && v.score_to_win == 15 && v.suicide_penalty == 300, "Rally");
    mp_variant_preset(&v, MP_PRESET_TEAM_RALLY);
    CHECK(v.teams && v.score_to_win == 5, "Team Rally");
    mp_variant_preset(&v, MP_PRESET_TEAM_KING);
    CHECK(v.teams && v.king_moving && v.respawn_time == 300 && v.score_to_win == 3600, "Team King: two minutes in ticks");
    /* PC option defaults (game_variant_options_default) */
    mp_variant_preset(&v, MP_PRESET_SLAYER);
    CHECK(v.friendly_fire && v.friendly_fire_mode == MP_FF_ON && v.loadout == 0 && v.loadout_primary == 2 && v.loadout_secondary == 3 && v.radar_players == 0 && v.vehicle_set_team[1] == 2, "PC defaults");
}

/* Slayer / Team Slayer byte-identical to what mp_variant_slayer built before the new fields: every old field is the same, every new field is zero */
static void slayer_unchanged(void) {
    for (int teams = 0; teams < 2; teams++) {
        mp_variant_t old, p;
        mp_variant_slayer(&old, teams);
        mp_variant_preset(&p, teams ? MP_PRESET_TEAM_SLAYER : MP_PRESET_SLAYER);
        CHECK(old.teams == p.teams && old.motion_sensor == p.motion_sensor && old.friendly_navpoints == p.friendly_navpoints && old.no_death_bonus == p.no_death_bonus &&
              old.no_kill_penalty == p.no_kill_penalty && old.kill_in_order == p.kill_in_order && old.score_to_win == p.score_to_win && old.respawn_time == p.respawn_time &&
              old.respawn_time_growth == p.respawn_time_growth && old.suicide_penalty == p.suicide_penalty && old.time_limit_min == p.time_limit_min &&
              old.betrayal_penalty == p.betrayal_penalty && old.friendly_fire == p.friendly_fire && old.health == p.health && old.mode == p.mode, "the preset equals mp_variant_slayer");
        CHECK(old.lives == 0 && !old.odd_man_out && !old.no_shields && !old.always_invisible && !old.infinite_grenades && !old.generic_start_eq && old.goal_radar == 0 &&
              old.weapon_set == 0 && old.vehicle_set == 0 && old.friendly_fire_mode == MP_FF_ON && old.king_moving == 0 && old.ball_type == 0 && !old.ctf_assault, "mp_variant_slayer: the new fields are zero");
    }
}

static void rows_resolve(void) {
    /* every field of every retail type is on its list */
    int bad = 0;
    for (int id = 0; id < MP_PRESET_COUNT; id++) {
        mp_variant_t v;
        mp_variant_preset(&v, id);
        for (int f = 0; f < MP_SET_COUNT; f++) {
            if (!mp_setting_count(&v, f)) continue;
            const int idx = mp_setting_get(&v, f);
            if (idx < 0) { bad++; fprintf(stderr, "  preset %s field %d has no list index\n", mp_preset_names[id], f); }
        }
    }
    CHECK(bad == 0, "every field of every retail type is on its spinner list");
}

static void roundtrip(void) {
    /* for each retail type, each row, each index: set -> get -> same, and nothing else changes except the intended field */
    int bad = 0;
    for (int id = 0; id < MP_PRESET_COUNT; id++) {
        mp_variant_t base;
        mp_variant_preset(&base, id);
        for (int f = 0; f < MP_SET_COUNT; f++) {
            const int n = mp_setting_count(&base, f);
            for (int i = 0; i < n; i++) {
                mp_variant_t v = base;
                if (!mp_setting_set(&v, f, i)) { bad++; continue; }
                if (mp_setting_get(&v, f) != i) { bad++; fprintf(stderr, "  %s field %d idx %d reads %d\n", mp_preset_names[id], f, i, mp_setting_get(&v, f)); }
            }
            mp_variant_t v = base;
            CHECK(!mp_setting_set(&v, f, n) && !mp_setting_set(&v, f, -1) && memcmp(&v, &base, sizeof(v)) == 0, "an index off the list changes nothing");
        }
    }
    CHECK(bad == 0, "set then get returns the index");
}

static void tables(void) {
    mp_variant_t v;
    mp_variant_preset(&v, MP_PRESET_SLAYER);
    CHECK(mp_setting_count(&v, MP_SET_SCORE) == 11 && mp_setting_value(&v, MP_SET_SCORE, 0) == 5 && mp_setting_value(&v, MP_SET_SCORE, 10) == 500 && mp_setting_value(&v, MP_SET_SCORE, 5) == 75, "Slayer kills list 5..500 (11)");
    CHECK(mp_setting_get(&v, MP_SET_SCORE) == 2, "Slayer 15 kills = index 2");
    CHECK(mp_setting_count(&v, MP_SET_MOVING_HILL) == 0 && mp_setting_count(&v, MP_SET_ASSAULT) == 0 && mp_setting_count(&v, MP_SET_DEATH_BONUS) == 2, "rows follow the game type");
    mp_setting_set(&v, MP_SET_SCORE, 4);
    CHECK(v.score_to_win == 50, "Slayer score 50");
    mp_setting_set(&v, MP_SET_DEATH_BONUS, 1); mp_setting_set(&v, MP_SET_KILL_PENALTY, 1); mp_setting_set(&v, MP_SET_KILL_IN_ORDER, 0);
    CHECK(v.no_death_bonus && v.no_kill_penalty && v.kill_in_order, "Slayer rules: index 1 = OFF for bonus / penalty, index 0 = ON for kill in order");
    /* lives, health, timers */
    mp_setting_set(&v, MP_SET_LIVES, 2); CHECK(v.lives == 3, "lives index 2 = 3");
    mp_setting_set(&v, MP_SET_HEALTH, 5); CHECK(v.health == 4.0f && mp_setting_get(&v, MP_SET_HEALTH) == 5, "health index 5 = 4.0");
    mp_setting_set(&v, MP_SET_HEALTH, 0); CHECK(v.health == 0.5f, "health 0.5");
    mp_setting_set(&v, MP_SET_RESPAWN, 3); mp_setting_set(&v, MP_SET_SUICIDE, 1); mp_setting_set(&v, MP_SET_RESPAWN_GROWTH, 2);
    CHECK(v.respawn_time == 450 && v.suicide_penalty == 150 && v.respawn_time_growth == 300, "respawn 450 / suicide 150 / growth 300 ticks");
    mp_setting_set(&v, MP_SET_SHIELDS, 1); mp_setting_set(&v, MP_SET_INVISIBLE, 0); mp_setting_set(&v, MP_SET_INFINITE_GRENADES, 0); mp_setting_set(&v, MP_SET_ODD_MAN_OUT, 0); mp_setting_set(&v, MP_SET_START_EQ, 1);
    CHECK(v.no_shields && v.always_invisible && v.infinite_grenades && v.odd_man_out && v.generic_start_eq, "flag rows");
    mp_setting_set(&v, MP_SET_VEHICLE_SET, 4); mp_setting_set(&v, MP_SET_WEAPON_SET, 10); mp_setting_set(&v, MP_SET_RADAR, 2);
    CHECK(v.vehicle_set == 4 && v.vehicle_set_team[0] == 4 && v.weapon_set == 10 && v.goal_radar == 2, "vehicle / weapon / radar rows");
    mp_setting_set(&v, MP_SET_FRIENDLY_FIRE, MP_FF_OFF);
    CHECK(!v.friendly_fire && v.friendly_fire_mode == MP_FF_OFF, "friendly fire off keeps the old bool in step");
    /* King */
    mp_variant_preset(&v, MP_PRESET_KING);
    CHECK(mp_setting_count(&v, MP_SET_SCORE) == 5 && mp_setting_get(&v, MP_SET_SCORE) == 1, "King: minutes 1 2 5 10 15, 2 = index 1");
    mp_setting_set(&v, MP_SET_SCORE, 3); CHECK(v.score_to_win == 10 * 1800, "King 10 minutes in ticks");
    mp_setting_set(&v, MP_SET_MOVING_HILL, 0); CHECK(v.king_moving, "moving hill index 0 = ON");
    /* Oddball */
    mp_variant_preset(&v, MP_PRESET_ODDBALL);
    CHECK(mp_setting_count(&v, MP_SET_BALL_COUNT) == 16 && mp_setting_value(&v, MP_SET_BALL_COUNT, 15) == 16 && mp_setting_get(&v, MP_SET_BALL_COUNT) == 0, "ball count 1..16");
    CHECK(mp_setting_value(&v, MP_SET_BALL_SPEED, 0) == 1 && mp_setting_value(&v, MP_SET_BALL_SPEED, 1) == 0 && mp_setting_value(&v, MP_SET_BALL_SPEED, 2) == 2, "speed list order normal, slow, faster -> 1, 0, 2");
    CHECK(mp_setting_get(&v, MP_SET_BALL_SPEED) == 1, "Oddball's value 0 is the list's second entry (slow)");
    mp_setting_set(&v, MP_SET_BALL_TYPE, 2);
    CHECK(v.ball_type == 2 && v.score_to_win == 2, "ball type terminator: the 2 minutes become 2 points");
    mp_setting_set(&v, MP_SET_BALL_TYPE, 0);
    CHECK(v.score_to_win == 2 * 1800, "and back to minutes");
    mp_variant_preset(&v, MP_PRESET_JUGGERNAUT);
    CHECK(mp_setting_get(&v, MP_SET_SCORE) == 3 && v.score_to_win == 10, "Juggernaut 10 points = index 3");
    mp_setting_set(&v, MP_SET_BALL_TRAIT_WITH, 3); mp_setting_set(&v, MP_SET_BALL_TRAIT_WITHOUT, 1);
    CHECK(v.ball_trait_with == 3 && v.ball_trait_without == 1, "traits");
    /* CTF */
    mp_variant_preset(&v, MP_PRESET_CTF);
    CHECK(mp_setting_count(&v, MP_SET_TEAMS) == 0 && mp_setting_count(&v, MP_SET_SCORE) == 5 && mp_setting_value(&v, MP_SET_SCORE, 1) == 3, "CTF: teams fixed, captures 1 3 5 10 15");
    mp_setting_set(&v, MP_SET_SINGLE_FLAG, 4); CHECK(v.ctf_single_flag == 9000, "single flag 5 minutes = 9000 ticks");
    mp_setting_set(&v, MP_SET_ASSAULT, 0); mp_setting_set(&v, MP_SET_FLAG_MUST_RESET, 0); mp_setting_set(&v, MP_SET_FLAG_AT_HOME, 0);
    CHECK(v.ctf_assault && v.ctf_must_reset && v.ctf_at_home, "CTF rows");
    /* Race */
    mp_variant_preset(&v, MP_PRESET_RACE);
    CHECK(mp_setting_count(&v, MP_SET_SCORE) == 6 && mp_setting_value(&v, MP_SET_SCORE, 5) == 25 && mp_setting_get(&v, MP_SET_SCORE) == 1, "Race laps 1 3 5 10 15 25");
    mp_setting_set(&v, MP_SET_RACE_TYPE, 1); mp_setting_set(&v, MP_SET_TEAM_SCORING, 2);
    CHECK(v.race_type == 1 && v.race_team_scoring == 2, "race rows");
}

static __attribute__((noinline)) int parse_ng(const void *b, uint32_t len, mp_netgame_t *ng) { return mp_netgame_parse(b, len, ng); }
uint32_t g_buf[(20 + 28 + 6 * 20) / 4 + 2];
static void load_from_variant(void) {
    extern uint32_t g_buf[];
    uint32_t *buf = g_buf;
    memset(buf, 0, sizeof(uint32_t) * ((20 + 28 + 6 * 20) / 4 + 2));
    mp_netgame_header_t *hd = (mp_netgame_header_t *)buf;
    memcpy(hd->magic, "MPG1", 4); hd->version = 1; hd->flags = 6; hd->starts = 1;
    mp_netgame_flag_t *f = (mp_netgame_flag_t *)((uint8_t *)buf + 20 + 28);
    const struct { int16_t type, usage; float x; } rows[6] = { { MP_FLAG_CTF, 0, 0 }, { MP_FLAG_CTF, 1, 100 }, { MP_KING_FLAG_HILL, 0, 5 }, { MP_KING_FLAG_HILL, 0, 6 }, { MP_KING_FLAG_HILL, 0, 7 }, { MP_FLAG_BALL_SPAWN, 0, 9 } };
    for (int i = 0; i < 6; i++) { f[i].type = rows[i].type; f[i].usage = rows[i].usage; f[i].pos[0] = rows[i].x; f[i].pos[1] = (float)(i % 3); }
    mp_netgame_t ng;
    CHECK(parse_ng(buf, 20 + 28 + 6 * 20, &ng) == 0, "test netgame parses");
    mp_variant_t v;
    mp_king_t k;
    mp_variant_preset(&v, MP_PRESET_KING);
    mp_setting_set(&v, MP_SET_MOVING_HILL, 0);
    mp_king_load_variant(&k, &ng, &v);
    CHECK(k.moving, "King: the moving hill row is read");
    mp_setting_set(&v, MP_SET_MOVING_HILL, 1);
    mp_king_load_variant(&k, &ng, &v);
    CHECK(!k.moving, "and off");
    mp_ctf_t c;
    mp_variant_preset(&v, MP_PRESET_CTF);
    mp_setting_set(&v, MP_SET_FLAG_MUST_RESET, 0); mp_setting_set(&v, MP_SET_FLAG_AT_HOME, 0); mp_setting_set(&v, MP_SET_ASSAULT, 0);
    CHECK(mp_ctf_load_variant(&c, &ng, &v) && c.flag_must_reset && c.flag_at_home_to_score && c.assault && c.slot_flag[0] == 1, "CTF: must reset, flag at home and assault are read (assault swaps the slots)");
    mp_oddball_t o;
    mp_variant_preset(&v, MP_PRESET_STALKER);
    mp_oddball_load_variant(&o, &ng, &v, NULL, NULL);
    CHECK(o.type == 2 && o.speed_with_ball == 2 && o.trait_with_ball == 1 && o.trait_without_ball == 3, "Oddball: type, speed and traits are read");
    mp_variant_preset(&v, MP_PRESET_ACCUMULATION);
    mp_oddball_load_variant(&o, &ng, &v, NULL, NULL);
    CHECK(o.ball_count == 16 && o.type == 1, "Accumulation: 16 balls");
    mp_variant_preset(&v, MP_PRESET_ODDBALL);
    mp_setting_set(&v, MP_SET_BALL_COUNT, 9);
    float half(void *u);
    mp_oddball_load_variant(&o, &ng, &v, half, NULL);
    CHECK(o.ball_count == MP_ODDBALL_OBJECTS, "a normal Oddball keeps at most 4 ball objects");
}
float half(void *u) { (void)u; return 0.5f; }

/* lives, odd man out, the last side standing */
static void respawn_all(mp_game_t *g) { for (int i = 0; i < g->count; i++) mp_spawned(g, i); }
static void lives(void) {
    mp_variant_t v; mp_game_t g;
    mp_variant_preset(&v, MP_PRESET_ELIMINATION);
    mp_game_init(&g, &v, 3, NULL);   /* free for all: 3 teams */
    respawn_all(&g);
    mp_tick(&g);
    CHECK(!g.over && mp_lives_left(&g, 0) == 1, "Elimination: all alive, one life each");
    mp_player_killed(&g, 1, 0);
    CHECK(mp_lives_left(&g, 0) == 0 && mp_player_out_of_lives(&g, 0), "dead with no lives left: out");
    int sound;
    g.tick = 1000;
    CHECK(!mp_should_spawn(&g, 0, &sound), "an out-of-lives player does not respawn");
    mp_tick(&g);
    CHECK(!g.over, "two players still stand");
    mp_player_killed(&g, 1, 2);
    mp_tick(&g);
    CHECK(g.over, "one player left: the game ends (multiple_teams_alive)");
    /* Team Slayer with lives: a team is out when all its players are */
    mp_variant_preset(&v, MP_PRESET_TEAM_SLAYER);
    v.lives = 1;
    mp_game_init(&g, &v, 4, NULL);   /* 0 red, 1 blue, 2 red, 3 blue */
    respawn_all(&g);
    mp_player_killed(&g, 1, 0);
    mp_tick(&g);
    CHECK(!g.over, "red still has player 2");
    mp_player_killed(&g, 1, 2);
    mp_tick(&g);
    CHECK(g.over, "red is out: blue wins");
    /* unlimited lives and no odd man out never end this way, and a single player never does */
    mp_variant_preset(&v, MP_PRESET_SLAYER);
    mp_game_init(&g, &v, 2, NULL);
    respawn_all(&g);
    mp_player_killed(&g, 1, 0);
    mp_tick(&g);
    CHECK(!g.over && !mp_player_out_of_lives(&g, 0) && mp_lives_left(&g, 0) == MP_NONE, "Slayer: unlimited lives");
    mp_variant_preset(&v, MP_PRESET_ELIMINATION);
    mp_game_init(&g, &v, 1, NULL);
    respawn_all(&g);
    mp_player_killed(&g, MP_NONE, 0);
    mp_tick(&g);
    CHECK(!g.over, "one player in the game: no end by this rule");
}

static void odd_man_out(void) {
    mp_variant_t v; mp_game_t g;
    mp_variant_preset(&v, MP_PRESET_ENDURANCE);
    mp_game_init(&g, &v, 3, NULL);
    respawn_all(&g);
    g.tick = 100; mp_player_killed(&g, 2, 0);
    g.tick = 200; mp_player_killed(&g, 2, 1);
    CHECK(mp_player_odd_man_out(&g, 1) && !mp_player_odd_man_out(&g, 0), "the player who died last is the odd man out");
    int sound;
    g.tick = 1000;
    CHECK(!mp_should_spawn(&g, 1, &sound), "the odd man out waits");
    g.p[0].respawn_timer = 1;
    CHECK(mp_should_spawn(&g, 0, &sound) || g.p[0].respawn_timer == 0, "the other one respawns on the timer");
    /* same tick: the highest slot is the odd man out */
    mp_game_init(&g, &v, 3, NULL);
    respawn_all(&g);
    g.tick = 50; mp_player_killed(&g, 2, 0); mp_player_killed(&g, 2, 1);
    CHECK(mp_player_odd_man_out(&g, 1) && !mp_player_odd_man_out(&g, 0), "a tie goes to the higher slot");
    /* off: nobody */
    mp_variant_preset(&v, MP_PRESET_SLAYER);
    mp_game_init(&g, &v, 3, NULL);
    respawn_all(&g);
    mp_player_killed(&g, 2, 1);
    CHECK(!mp_player_odd_man_out(&g, 1), "option off: no odd man out");
}

static void friendly(void) {
    mp_variant_t v;
    mp_variant_preset(&v, MP_PRESET_TEAM_SLAYER);
    CHECK(mp_friendly_damage(&v, 0) == MP_FRIENDLY_DAMAGE_ALL, "on: all");
    mp_variant_set_friendly_fire(&v, MP_FF_OFF);
    CHECK(mp_friendly_damage(&v, 1) == MP_FRIENDLY_DAMAGE_NONE, "off: none");
    mp_variant_set_friendly_fire(&v, MP_FF_SHIELDS_ONLY);
    CHECK(mp_friendly_damage(&v, 0) == MP_FRIENDLY_DAMAGE_SHIELDS && v.friendly_fire, "shields only");
    mp_variant_set_friendly_fire(&v, MP_FF_EXPLOSIVES_ONLY);
    CHECK(mp_friendly_damage(&v, 1) == MP_FRIENDLY_DAMAGE_ALL && mp_friendly_damage(&v, 0) == MP_FRIENDLY_DAMAGE_NONE, "explosives only");
}

static void vehicle_respawn(void) {
    /* #203: VEHICLE RESPAWN never / 30 / 60 / 90 s (game_engine.h:255 vehicle_respawn_time, seconds); every retail type is NEVER (the Xbox default) */
    int never = 1;
    for (int id = 0; id < MP_PRESET_COUNT; id++) { mp_variant_t v; mp_variant_preset(&v, id); never &= v.vehicle_respawn == 0 && mp_setting_get(&v, MP_SET_VEHICLE_RESPAWN) == 0; }
    CHECK(never, "every retail type: vehicle respawn NEVER");
    mp_variant_t v;
    mp_variant_preset(&v, 0);
    CHECK(mp_setting_count(&v, MP_SET_VEHICLE_RESPAWN) == 4 && mp_setting_set(&v, MP_SET_VEHICLE_RESPAWN, 2) && v.vehicle_respawn == 60, "index 2 = 60 s");
    CHECK(mp_setting_set(&v, MP_SET_VEHICLE_RESPAWN, 3) && v.vehicle_respawn == 90 && mp_setting_set(&v, MP_SET_VEHICLE_RESPAWN, 0) && v.vehicle_respawn == 0, "90 s, then never");
}

int main(void) {
    presets(); slayer_unchanged(); rows_resolve(); roundtrip(); tables(); load_from_variant(); lives(); odd_man_out(); friendly(); vehicle_respawn();
    printf("mp_settings: variant %u bytes, %d fields\n", (unsigned)sizeof(mp_variant_t), MP_SET_COUNT);
    printf("mp_settings: %d failures\n", failures);
    return failures != 0;
}
