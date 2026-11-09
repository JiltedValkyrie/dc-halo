/* MULTIPLAYER custom game settings: every field of OpenCE's gametype editor as a spinner (docs/archive/multiplayer/MP_SETTINGS_INVENTORY.md S1, S3). One call set for the
 * menu and the save: how many values a row has for this game type, what the current index is, set an index, the number behind an index. The tables are OpenCE's
 * (interface/ui_widget_event_handler_functions.c :3590-3990, :5140-5250, :5420, :5547). Pure and portable (no KOS), host tested by tests/mp_settings_test.c. The
 * wording of each row and value is Gouache's and Scholar's; this header holds numbers only.
 *
 * Index order is the editor's list order (so a saved index means the same thing to the Xbox editor). A row that does not apply to the game type has count 0 (the menu hides
 * it). mp_setting_value gives the number: ticks for the timers, tenths for health (5 = 0.5), minutes / kills / captures / laps / points for the score row (the variant holds
 * the time types' score in ticks: mp_setting_set converts), 0 / 1 for an on / off row (value 1 = the option is ON, whatever the index order). Setting an index outside the
 * list does nothing and returns 0. */
#ifndef MP_SETTINGS_H
#define MP_SETTINGS_H

#include <stdint.h>
#include <string.h>
#include "mp_presets.h"

enum {
    /* universal: PLAYER screen */
    MP_SET_LIVES = 0, MP_SET_HEALTH, MP_SET_SHIELDS, MP_SET_RESPAWN, MP_SET_RESPAWN_GROWTH, MP_SET_ODD_MAN_OUT, MP_SET_INVISIBLE, MP_SET_SUICIDE,
    /* ITEM screen */
    MP_SET_INFINITE_GRENADES, MP_SET_VEHICLE_SET, MP_SET_WEAPON_SET, MP_SET_START_EQ,
    /* INDICATOR screen */
    MP_SET_RADAR, MP_SET_RADAR_OTHERS, MP_SET_FRIENDS_ON_SCREEN,
    /* RULES screens */
    MP_SET_TEAMS, MP_SET_SCORE,
    MP_SET_DEATH_BONUS, MP_SET_KILL_IN_ORDER, MP_SET_KILL_PENALTY,                                  /* Slayer */
    MP_SET_MOVING_HILL,                                                                              /* King */
    MP_SET_BALL_TRAIT_WITH, MP_SET_BALL_TRAIT_WITHOUT, MP_SET_BALL_SPEED, MP_SET_BALL_TYPE, MP_SET_BALL_RANDOM_START, MP_SET_BALL_COUNT,   /* Oddball */
    MP_SET_ASSAULT, MP_SET_SINGLE_FLAG, MP_SET_FLAG_MUST_RESET, MP_SET_FLAG_AT_HOME,                /* CTF */
    MP_SET_TEAM_SCORING, MP_SET_RACE_TYPE,                                                          /* Race */
    /* PC extras */
    MP_SET_FRIENDLY_FIRE, MP_SET_RADAR_PLAYERS, MP_SET_NO_MAP_WEAPONS, MP_SET_VEHICLE_RESPAWN,   /* #203: game_engine.h:255 vehicle_respawn_time */
    MP_SET_COUNT
};

static const uint16_t mp_set_ticks[4] = { 0, 150, 300, 450 };                    /* respawn, growth, suicide: 0 / 5 / 10 / 15 s */
static const uint8_t mp_set_lives[4] = { 0, 1, 3, 5 };                           /* 0 = unlimited */
static const uint8_t mp_set_health[6] = { 5, 10, 15, 20, 30, 40 };               /* tenths: 0.5 ... 4.0 */
static const uint16_t mp_set_kills[11] = { 5, 10, 15, 25, 50, 75, 100, 150, 200, 250, 500 };
static const uint8_t mp_set_minutes[5] = { 1, 2, 5, 10, 15 };                    /* King, Oddball (type 2: points) */
static const uint8_t mp_set_captures[5] = { 1, 3, 5, 10, 15 };
static const uint8_t mp_set_laps[6] = { 1, 3, 5, 10, 15, 25 };
static const uint16_t mp_set_single_flag[6] = { 0, 1800, 3600, 5400, 9000, 18000 };   /* off, then 1 / 2 / 3 / 5 / 10 minutes */
static const uint8_t mp_set_ball_speed[3] = { 1, 0, 2 };                         /* list order normal, slow, faster -> OpenCE's value */

/* how many values the row has for this variant (0: not on this game type's screens) */
static inline int mp_setting_count(const mp_variant_t *v, int f) {
    switch (f) {
    case MP_SET_LIVES: return 4;
    case MP_SET_HEALTH: return 6;
    case MP_SET_SHIELDS: case MP_SET_ODD_MAN_OUT: case MP_SET_INVISIBLE: case MP_SET_INFINITE_GRENADES: case MP_SET_START_EQ: case MP_SET_RADAR_OTHERS:
    case MP_SET_FRIENDS_ON_SCREEN: case MP_SET_NO_MAP_WEAPONS: return 2;
    case MP_SET_RESPAWN: case MP_SET_RESPAWN_GROWTH: case MP_SET_SUICIDE: case MP_SET_VEHICLE_RESPAWN: return 4;
    case MP_SET_VEHICLE_SET: return 5;
    case MP_SET_WEAPON_SET: return 11;                  /* the Xbox sets; the PC's covenant / classic / heavy are v2 (DEPARTURE) */
    case MP_SET_RADAR: case MP_SET_RADAR_PLAYERS: return 3;
    case MP_SET_TEAMS: return v->mode == MP_MODE_CTF ? 0 : 2;   /* CTF has teams fixed on */
    case MP_SET_SCORE: return v->mode == MP_MODE_SLAYER ? 11 : v->mode == MP_MODE_KING ? 5 : v->mode == MP_MODE_ODDBALL ? 5 : v->mode == MP_MODE_CTF ? 5 : v->mode == MP_MODE_RACE ? 6 : 0;
    case MP_SET_DEATH_BONUS: case MP_SET_KILL_IN_ORDER: case MP_SET_KILL_PENALTY: return v->mode == MP_MODE_SLAYER ? 2 : 0;
    case MP_SET_MOVING_HILL: return v->mode == MP_MODE_KING ? 2 : 0;
    case MP_SET_BALL_TRAIT_WITH: case MP_SET_BALL_TRAIT_WITHOUT: return v->mode == MP_MODE_ODDBALL ? 4 : 0;
    case MP_SET_BALL_SPEED: return v->mode == MP_MODE_ODDBALL ? 3 : 0;
    case MP_SET_BALL_TYPE: return v->mode == MP_MODE_ODDBALL ? 3 : 0;
    case MP_SET_BALL_RANDOM_START: return v->mode == MP_MODE_ODDBALL ? 2 : 0;
    case MP_SET_BALL_COUNT: return v->mode == MP_MODE_ODDBALL ? 16 : 0;
    case MP_SET_ASSAULT: case MP_SET_FLAG_MUST_RESET: case MP_SET_FLAG_AT_HOME: return v->mode == MP_MODE_CTF ? 2 : 0;
    case MP_SET_SINGLE_FLAG: return v->mode == MP_MODE_CTF ? 6 : 0;
    case MP_SET_TEAM_SCORING: case MP_SET_RACE_TYPE: return v->mode == MP_MODE_RACE ? 3 : 0;
    case MP_SET_FRIENDLY_FIRE: return 4;
    default: return 0;
    }
}

/* the number behind an index (see the header comment); -1 for an index off the list */
static inline int32_t mp_setting_value(const mp_variant_t *v, int f, int idx) {
    if (idx < 0 || idx >= mp_setting_count(v, f)) return -1;
    switch (f) {
    case MP_SET_LIVES: return mp_set_lives[idx];
    case MP_SET_HEALTH: return mp_set_health[idx];
    case MP_SET_RESPAWN: case MP_SET_RESPAWN_GROWTH: case MP_SET_SUICIDE: return mp_set_ticks[idx];
    case MP_SET_SHIELDS: case MP_SET_ODD_MAN_OUT: case MP_SET_INVISIBLE: case MP_SET_INFINITE_GRENADES: case MP_SET_RADAR_OTHERS:
    case MP_SET_FRIENDS_ON_SCREEN: case MP_SET_TEAMS: case MP_SET_DEATH_BONUS: case MP_SET_KILL_IN_ORDER: case MP_SET_KILL_PENALTY: case MP_SET_MOVING_HILL:
    case MP_SET_BALL_RANDOM_START: case MP_SET_ASSAULT: case MP_SET_FLAG_MUST_RESET: case MP_SET_FLAG_AT_HOME: case MP_SET_NO_MAP_WEAPONS:
        return idx == 0;   /* the editor lists ON first for all of these: value 1 = the option is on (SHIELDS: shields on; DEATH_BONUS: bonus on; KILL_PENALTY: penalty on) */
    case MP_SET_SCORE:
        return v->mode == MP_MODE_SLAYER ? mp_set_kills[idx] : v->mode == MP_MODE_CTF ? mp_set_captures[idx] : v->mode == MP_MODE_RACE ? mp_set_laps[idx] : mp_set_minutes[idx];
    case MP_SET_BALL_SPEED: return mp_set_ball_speed[idx];
    case MP_SET_BALL_COUNT: return idx + 1;
    case MP_SET_SINGLE_FLAG: return mp_set_single_flag[idx];
    default: return idx;   /* start equipment (1 = generic), vehicle set, vehicle respawn (x 30 s), weapon set, radar, traits, ball type, team scoring, race type, friendly fire, radar players: the index is the value */
    }
}

/* the menu's row, current index (-1: the variant's value is not on the list, e.g. a time limit style score) */
static inline int mp_setting_get(const mp_variant_t *v, int f) {
    const int n = mp_setting_count(v, f);
    if (!n) return -1;
    switch (f) {
    case MP_SET_SHIELDS: return v->no_shields ? 1 : 0;                 /* 0 shields ON, 1 OFF */
    case MP_SET_ODD_MAN_OUT: return v->odd_man_out ? 0 : 1;            /* 0 ON, 1 OFF */
    case MP_SET_INVISIBLE: return v->always_invisible ? 0 : 1;
    case MP_SET_INFINITE_GRENADES: return v->infinite_grenades ? 0 : 1;
    case MP_SET_START_EQ: return v->generic_start_eq ? 1 : 0;          /* 0 the map's, 1 generic */
    case MP_SET_RADAR_OTHERS: return v->motion_sensor ? 0 : 1;
    case MP_SET_FRIENDS_ON_SCREEN: return v->friendly_navpoints ? 0 : 1;
    case MP_SET_NO_MAP_WEAPONS: return v->no_map_weapons ? 0 : 1;
    case MP_SET_TEAMS: return v->teams ? 0 : 1;
    case MP_SET_DEATH_BONUS: return v->no_death_bonus ? 1 : 0;
    case MP_SET_KILL_IN_ORDER: return v->kill_in_order ? 0 : 1;
    case MP_SET_KILL_PENALTY: return v->no_kill_penalty ? 1 : 0;
    case MP_SET_MOVING_HILL: return v->king_moving ? 0 : 1;
    case MP_SET_BALL_RANDOM_START: return v->ball_random_start ? 0 : 1;
    case MP_SET_ASSAULT: return v->ctf_assault ? 0 : 1;
    case MP_SET_FLAG_MUST_RESET: return v->ctf_must_reset ? 0 : 1;
    case MP_SET_FLAG_AT_HOME: return v->ctf_at_home ? 0 : 1;
    default: break;
    }
    int32_t cur;
    switch (f) {
    case MP_SET_LIVES: cur = v->lives; break;
    case MP_SET_HEALTH: cur = (int32_t)(v->health * 10.0f + 0.5f); break;
    case MP_SET_RESPAWN: cur = v->respawn_time; break;
    case MP_SET_RESPAWN_GROWTH: cur = v->respawn_time_growth; break;
    case MP_SET_SUICIDE: cur = v->suicide_penalty; break;
    case MP_SET_VEHICLE_SET: cur = v->vehicle_set; break;
    case MP_SET_WEAPON_SET: cur = v->weapon_set; break;
    case MP_SET_RADAR: cur = v->goal_radar; break;
    case MP_SET_SCORE: cur = (v->mode == MP_MODE_KING || (v->mode == MP_MODE_ODDBALL && v->ball_type != 2)) ? v->score_to_win / MP_MINUTE_TICKS : v->score_to_win; break;
    case MP_SET_BALL_TRAIT_WITH: cur = v->ball_trait_with; break;
    case MP_SET_BALL_TRAIT_WITHOUT: cur = v->ball_trait_without; break;
    case MP_SET_BALL_SPEED: cur = v->ball_speed; break;
    case MP_SET_BALL_TYPE: cur = v->ball_type; break;
    case MP_SET_BALL_COUNT: cur = v->ball_count; break;
    case MP_SET_SINGLE_FLAG: cur = v->ctf_single_flag; break;
    case MP_SET_TEAM_SCORING: cur = v->race_team_scoring; break;
    case MP_SET_RACE_TYPE: cur = v->race_type; break;
    case MP_SET_FRIENDLY_FIRE: cur = v->friendly_fire_mode; break;
    case MP_SET_RADAR_PLAYERS: cur = v->radar_players; break;
    case MP_SET_VEHICLE_RESPAWN: cur = v->vehicle_respawn / 30; break;   /* index = seconds / 30: never, 30, 60, 90 s */
    default: return -1;
    }
    for (int i = 0; i < n; i++) if (mp_setting_value(v, f, i) == cur) return i;
    return -1;
}

/* set the row to an index. 1 = done, 0 = not on this game type's screen or an index off the list (nothing changed). */
static inline int mp_setting_set(mp_variant_t *v, int f, int idx) {
    if (idx < 0 || idx >= mp_setting_count(v, f)) return 0;
    const int32_t val = mp_setting_value(v, f, idx);
    switch (f) {
    case MP_SET_LIVES: v->lives = (uint8_t)val; break;
    case MP_SET_HEALTH: v->health = (float)val / 10.0f; break;
    case MP_SET_SHIELDS: v->no_shields = idx == 1; break;
    case MP_SET_RESPAWN: v->respawn_time = val; break;
    case MP_SET_RESPAWN_GROWTH: v->respawn_time_growth = val; break;
    case MP_SET_ODD_MAN_OUT: v->odd_man_out = idx == 0; break;
    case MP_SET_INVISIBLE: v->always_invisible = idx == 0; break;
    case MP_SET_SUICIDE: v->suicide_penalty = val; break;
    case MP_SET_INFINITE_GRENADES: v->infinite_grenades = idx == 0; break;
    case MP_SET_VEHICLE_SET: v->vehicle_set = (uint8_t)idx; v->vehicle_set_team[0] = v->vehicle_set_team[1] = (uint8_t)idx; break;
    case MP_SET_WEAPON_SET: v->weapon_set = (uint8_t)idx; break;
    case MP_SET_START_EQ: v->generic_start_eq = idx == 1; break;
    case MP_SET_RADAR: v->goal_radar = (uint8_t)idx; break;
    case MP_SET_RADAR_OTHERS: v->motion_sensor = idx == 0; break;
    case MP_SET_FRIENDS_ON_SCREEN: v->friendly_navpoints = idx == 0; break;
    case MP_SET_TEAMS: v->teams = idx == 0; break;
    case MP_SET_SCORE:
        v->score_to_win = (v->mode == MP_MODE_KING || (v->mode == MP_MODE_ODDBALL && v->ball_type != 2)) ? val * MP_MINUTE_TICKS : val;
        break;
    case MP_SET_DEATH_BONUS: v->no_death_bonus = idx == 1; break;
    case MP_SET_KILL_IN_ORDER: v->kill_in_order = idx == 0; break;
    case MP_SET_KILL_PENALTY: v->no_kill_penalty = idx == 1; break;
    case MP_SET_MOVING_HILL: v->king_moving = idx == 0; break;
    case MP_SET_BALL_TRAIT_WITH: v->ball_trait_with = (uint8_t)idx; break;
    case MP_SET_BALL_TRAIT_WITHOUT: v->ball_trait_without = (uint8_t)idx; break;
    case MP_SET_BALL_SPEED: v->ball_speed = (uint8_t)val; break;
    case MP_SET_BALL_TYPE: {   /* a change of the ball type keeps the score's number and changes its unit (minutes <-> points) */
        const int was_time = v->ball_type != 2;
        const int32_t units = was_time ? v->score_to_win / MP_MINUTE_TICKS : v->score_to_win;
        v->ball_type = (uint8_t)idx;
        v->score_to_win = idx != 2 ? units * MP_MINUTE_TICKS : units;
        break;
    }
    case MP_SET_BALL_RANDOM_START: v->ball_random_start = idx == 0; break;
    case MP_SET_BALL_COUNT: v->ball_count = (uint8_t)val; break;
    case MP_SET_ASSAULT: v->ctf_assault = idx == 0; break;
    case MP_SET_SINGLE_FLAG: v->ctf_single_flag = (uint16_t)val; break;
    case MP_SET_FLAG_MUST_RESET: v->ctf_must_reset = idx == 0; break;
    case MP_SET_FLAG_AT_HOME: v->ctf_at_home = idx == 0; break;
    case MP_SET_TEAM_SCORING: v->race_team_scoring = (uint8_t)idx; break;
    case MP_SET_RACE_TYPE: v->race_type = (uint8_t)idx; break;
    case MP_SET_FRIENDLY_FIRE: mp_variant_set_friendly_fire(v, idx); break;
    case MP_SET_RADAR_PLAYERS: v->radar_players = (uint8_t)idx; break;
    case MP_SET_NO_MAP_WEAPONS: v->no_map_weapons = idx == 0; break;
    case MP_SET_VEHICLE_RESPAWN: v->vehicle_respawn = (uint16_t)(idx * 30); break;
    default: return 0;
    }
    return 1;
}

#endif
