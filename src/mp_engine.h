/* MULTIPLAYER game engine: Slayer and Team Slayer rules, pure and portable (no KOS), host tested by tests/mp_engine_test.c (tests/test_mp_engine.py).
 * Plan: docs/archive/multiplayer/MP_PORT_PLAN.md (slice S1). Tracker F15.
 *
 * OpenCE is the reference, 1:1 (paths relative to OPENCE_SOURCE):
 *   variants          game/game_engine.c:6214 build_game_variant_slayer, :6079 build_game_variant_team_slayer, :4148 game_variant_options_default
 *   team join         game/game_engine.c:7609 game_engine_player_added (team: next_team_index alternates 0/1; free for all: team = player slot)
 *   kill credit       game/game_statistics.c:100-230 (friendly = no killer or not an enemy team; multi-kill window 120 ticks; suicide counted)
 *   score + speed     game/game_engine_slayer.c slayer_engine_player_killed_player, update_speed_for_score, slayer_engine_adjust_score
 *   win               game/game_engine_slayer.c slayer_player_update (team score >= score_to_win)
 *   respawn timer     game/game_engine.c:5089 game_engine_player_killed (penalty + respawn_time, + suicide_penalty unless an enemy kill, at least 90 ticks)
 *   kill messages     game/game_engine.c:5089 (killed by player / self / friendly / unknown; killer: double, triple, multi, five in a row, every tenth)
 *   spawn gate        game/game_engine.c:9514 game_engine_should_spawn_player (countdown sounds 90 / 60 / 30 / 1, spawn tick game_time % 32 == player % 32)
 *   spawn rating      game/players.c:1279 find_best_starting_location_index (rating x sqrt(random)), game/game_engine.c:7670
 *                     game_engine_get_distance_rating_for_spawn, :3472 game_engine_get_friendly_bonus, :3569 match_game_type
 *   item respawn      game/game_engine.c:9045 game_engine_update_item_spawn (period: the row's spawn time, else the item collection's, else 30 s)
 *   grenades          game/game_engine.c:3094 game_engine_remap_equipment (5+ players keep a grenade pickup 55 %, 9+ 30 %), :9073 postspawn (5+: 2 max)
 *   friendly fire     game/game_engine.c:4260-4262 game_variant_options_default (friendly_fire ON; friendly_fire_penalty 0: the csmemset), :7654-7691
 *                     game_engine_friendly_damage; betrayal penalty :5088-5098 (a team kill sets the killer's penalty, friendly_fire_penalty x 30 ticks; it is
 *                     added to his respawn timer at his next death)
 * Port differences (no network, at most MP_MAX_PLAYERS in one machine): no quit players, no distributed client,
 * no lives / odd man out (Slayer uses neither). DEPARTURE in this mode is only the bots , which are players here like any other.
 * Math: SH4ZAM (shz_sqrtf, shz_powf, shz_vec3_distance). */
#ifndef MP_ENGINE_H
#define MP_ENGINE_H

#include <stdint.h>
#include <string.h>
#include "sh4zam/shz_sh4zam.h"
#include "dce_mem.h"

/* A match this console runs itself seats the player and 7 bots. A bench image
 * (MP_BENCH_BOTS, PARITYTEST names only) seats 15 offline; a network match keeps its cap. */
#if defined(MP_BENCH_BOTS) && MP_BENCH_BOTS
#define MP_LOCAL_PLAYERS 16
#else
#define MP_LOCAL_PLAYERS 8
#endif
/* The slot tables. A crossplay image also seats a PC host's native roster in them (level.c: a native player is a game slot; src/net/opence_players.h OPENCE_XP_PLAYERS, 16,
 * EXPERIMENTAL): its tables are 16 long, its own matches still seat MP_LOCAL_PLAYERS. Every other build is as it was, byte for byte. */
/* MP_LARGE_MATCH (off by default): the slot tables hold 32 players for a large network match.
 * Off, every table is as it was. */
#if defined(MP_LARGE_MATCH) && MP_LARGE_MATCH
#define MP_MAX_PLAYERS 32
#elif (defined(DCE_CHUPATHINGY_POC) && DCE_CHUPATHINGY_POC) || MP_LOCAL_PLAYERS > 8
#define MP_MAX_PLAYERS 16
#else
#define MP_MAX_PLAYERS MP_LOCAL_PLAYERS
#endif
/* A bit per game slot (bit p = player p): 8 bits where the tables hold 8, 16 where they hold 16. Every per-player mask the match keeps is this type, so a slot past 8 is never
 * dropped by a narrower one (Parity's send-back 2026-11-19: the guest's death-cry mask, the female-body mask, the teleporter mask). Wire masks keep their own width (NET_MAX_PLAYERS). */
#if MP_MAX_PLAYERS > 16
typedef uint32_t mp_player_mask_t;
#elif MP_MAX_PLAYERS > 8
typedef uint16_t mp_player_mask_t;
#else
typedef uint8_t mp_player_mask_t;
#endif
_Static_assert(MP_MAX_PLAYERS <= 8 * (int)sizeof(mp_player_mask_t), "a bit per game slot");
#define MP_HUMAN_NAME_CHARS 8        /* menu.h MENU_MP_NAME_LEN */
#define MP_TICKS_PER_SECOND 30       /* OpenCE TICKS_PER_SECOND */
#define MP_RESPAWN_MIN_TICKS 90      /* game_engine.c game_engine_player_killed: MAX(respawn_timer, 90) */
#define MP_MULTI_KILL_TICKS 120      /* game_statistics.c: assist_time = game_time - 120, the multi-kill window */
#define MP_ITEM_DEFAULT_PERIOD (30 * MP_TICKS_PER_SECOND)   /* game_engine_update_item_spawn: 30 s */
#define MP_NONE (-1)

/* scenario game type values (scenario_definitions.h player_starting_location.game_types; game_engine.h game_engine_type and :630 the "all" values) */
enum { MP_GT_NONE = 0, MP_GT_CTF, MP_GT_SLAYER, MP_GT_ODDBALL, MP_GT_KING, MP_GT_RACE, MP_GT_ALL = 12, MP_GT_ALL_NON_TEAM, MP_GT_ALL_NORMAL };

/* the kill feed / state messages (game_engine.c message ids, by meaning; the HUD maps them to text) */
enum {
    MP_MSG_NONE = 0,
    MP_MSG_KILLED_BY_PLAYER, MP_MSG_KILLED_BY_FRIENDLY, MP_MSG_KILLED_BY_SELF, MP_MSG_KILLED_BY_UNKNOWN,   /* to the dead player */
    MP_MSG_KILLED_ENEMY, MP_MSG_DOUBLE_KILL, MP_MSG_TRIPLE_KILL, MP_MSG_MULTI_KILL, MP_MSG_FIVE_IN_ROW, MP_MSG_TEN_IN_ROW,   /* to the killer */
    MP_MSG_KILLED_FRIENDLY                                                                                                 /* to a team killer */
};

/* countdown sounds of the spawn gate (game_engine_should_spawn_player, local players only) */
enum { MP_SND_NONE = 0, MP_SND_COUNTDOWN, MP_SND_RESPAWN };

typedef struct {
    uint8_t teams;                    /* universal_variant.teams: Team Slayer */
    uint8_t motion_sensor;            /* _game_variant_draw_object_in_motion_sensor_bit */
    uint8_t friendly_navpoints;       /* _game_variant_allow_friendly_navpoints_bit */
    uint8_t no_death_bonus, no_kill_penalty, kill_in_order;   /* slayer_variant (kill_in_order: not offered; kept 0) */
    int32_t score_to_win;
    int32_t respawn_time, respawn_time_growth, suicide_penalty;   /* ticks */
    int32_t time_limit_min;           /* game_variant_options.time_limit: 0 none */
    int32_t betrayal_penalty;         /* game_variant_options.friendly_fire_penalty x TICKS_PER_SECOND (game_engine.c:5216); 0 by default (:4147 csmemset) */
    uint8_t friendly_fire;            /* game_variant_options.friendly_fire: a team mate's hit does damage (game_engine.c:4262 _friendly_fire_on, :7654 game_engine_friendly_damage) */
    float health;
    uint8_t mode;                     /* MP_MODE_*: whose rules run (0 = Slayer, what mp_variant_slayer's memset gives) */
    uint8_t team_bound;               /* a player spawns only at the starts of his own team (ctf_test_flag: game_engine_test_flag(0), CTF) */
    /* The universal variant's other fields (docs/archive/multiplayer/MP_SETTINGS_INVENTORY.md S1; mp_settings.h holds the spinner tables, mp_presets.h the 26 retail
     * presets). Zero is Slayer's old behaviour for every one of them, so a Slayer variant built before they existed plays the same. */
    uint8_t lives;                    /* 0 unlimited (game_engine_player_is_out_of_lives :5744) */
    uint8_t odd_man_out;              /* game_engine_player_is_odd_man_out :5711 */
    uint8_t no_shields, always_invisible, infinite_grenades, generic_start_eq;   /* the universal variant's flag bits (spawn code: the level) */
    uint8_t goal_radar;               /* MP_RADAR_*: 0 motion tracker, 1 nav point, 2 none */
    uint8_t weapon_set;               /* 0 normal ... 10 no grenades (mp_settings.h MP_WEAPONS_*) */
    uint8_t vehicle_set;              /* 0 default, 1 none, 2 warthog, 3 ghost, 4 tank */
    uint8_t no_map_weapons;           /* PC: map weapon spawns off */
    uint8_t auto_balance;             /* PC: not offered offline (DEPARTURE) */
    uint8_t radar_players;            /* PC: 0 all, 1 friends, 2 none (other players on the motion tracker) */
    uint8_t friendly_fire_mode;       /* PC: MP_FF_* (friendly_fire above is the same in short: mode != off; set both with mp_variant_set_friendly_fire) */
    uint16_t vehicle_respawn;         /* PC: seconds, 0 never; never set here, always 0 = the Xbox game (#203 REMOVED, 2026-11-09) */
    uint8_t vehicle_set_team[2];      /* PC: a team's vehicles: a vehicle set, 0xFE the map's placements, 0xFF the counts below */
    uint8_t vehicle_count[6];         /* PC: warthog, ghost, scorpion, rocket warthog, banshee, gun turret (0..4 each) */
    uint8_t loadout, loadout_primary, loadout_secondary;   /* PC: 0 category (weapon set), 1 custom; MP_LOADOUT_WEAPON_* */
    /* the game type's own rules */
    uint8_t king_moving;
    uint8_t ball_type, ball_count, ball_speed, ball_trait_with, ball_trait_without, ball_random_start;   /* Oddball family (OpenCE's values: speed 0 slow-by-default ... see mp_oddball.h) */
    uint8_t ctf_assault, ctf_at_home, ctf_must_reset;
    uint16_t ctf_single_flag;         /* ticks; 0 off (single flag is out of v1) */
    uint8_t race_type, race_team_scoring;
    uint8_t force_team_spawns;        /* #98 OpenCE Teamplay FORCE TEAM SPAWNS (game_engine.h:287-291 game_variant_options.force_team_spawns, 0 by default: :4255 csmemset) */
} mp_variant_t;

typedef struct {
    uint8_t in_game, alive;
    int8_t team;
    int32_t respawn_timer, respawn_penalty;   /* ticks */
    float speed;                              /* player_datum.speed_multiplier */
    int32_t score;                            /* slayer_globals.individual_score */
    uint16_t kills, deaths, suicides, betrayals;
    uint16_t assists;                         /* statistics.assists[0] (game_statistics.c:205-222, mp_record_assists) */
    uint8_t kills_in_a_row, multiple_kills;
    int32_t last_kill_tick;                   /* MP_NONE: none */
    int32_t death_time;                       /* player_datum.death_time: the tick of his last death (odd man out compares it) */
} mp_player_t;

typedef struct {
    mp_variant_t v;
    mp_player_t p[MP_MAX_PLAYERS];
    int32_t team_score[MP_MAX_PLAYERS];       /* slayer_globals.team_score: team index (free for all: the slot) */
    int32_t betrayal[MP_MAX_PLAYERS];         /* game_engine_betrayal_penalty (game_engine.c:5087): ticks added to the player's next respawn timer */
    const char *name[MP_MAX_PLAYERS];         /* a network match: each player's name, this console's in row 0; NULL offline (mp_hud_name) */
#if defined(DCE_CHUPATHINGY_POC) && DCE_CHUPATHINGY_POC
    mp_player_mask_t dreamcast;               /* a native crossplay match: bit p = player p is a Dreamcast console (src/xp_name.h: its name ended "(F)" / "(M)"; this console's own bit too). The carnage report and the scoreboard draw "DC" after the name */
#endif
    uint8_t count;                            /* players in the game, slots 0..count-1 */
    uint8_t over;                             /* game_engine_end_game called */
    uint8_t bot_row[MP_LOCAL_PLAYERS - 1];    /* #169 S0: name row k draws mp_hud_bot_names[bot_row[k] - 1] (mp_hud_bot_draw); 0 = row k itself */
    int32_t tick;                             /* game_time */
    char human[MP_HUMAN_NAME_CHARS + 1];      /* player 0's name (the CUSTOMISE NAME; OpenCE: the profile name); empty: mp_hud.h MP_HUD_HUMAN_NAME */
} mp_game_t;

/* mp_variant_t.mode. Only SLAYER scores a kill (slayer_engine_player_killed_player); the other types score by their own rules (mp_king.h ...). */
#define MP_MODE_SLAYER 0
#define MP_MODE_KING 1
#define MP_MODE_CTF 2
#define MP_MODE_ODDBALL 3
#define MP_MODE_RACE 4

/* ---- variants ---- */

/* build_game_variant_slayer (teams 0) / build_game_variant_team_slayer (teams 1), plus game_variant_options_default (no time limit). */
static inline void mp_variant_slayer(mp_variant_t *v, int teams) {
    dce_memset(v, 0, sizeof(*v));
    v->teams = teams ? 1 : 0;
    v->motion_sensor = 1;
    v->friendly_navpoints = 1;
    v->health = 1.0f;
    v->friendly_fire = 1;   /* game_variant_options_default (game_engine.c:4262): ON; betrayal_penalty 0 (:4147) */
    v->suicide_penalty = 300;
    v->respawn_time = teams ? 300 : 0;
    v->score_to_win = teams ? 50 : 15;
}

/* ---- the game ---- */

/* game_engine_initialize_for_new_map + game_engine_player_added for slots 0..count-1. team: the teams of a team game (0 red, 1 blue), NULL: OpenCE's join order
 * (next_team_index alternating from 0). Free for all: team = the slot. initialize_player_multiplayer_data: speed 1. */
static inline void mp_game_init(mp_game_t *g, const mp_variant_t *v, unsigned count, const int8_t *team) {
    dce_memset(g, 0, sizeof(*g));
    g->v = *v;
    if (count > MP_MAX_PLAYERS) count = MP_MAX_PLAYERS;
    g->count = (uint8_t)count;
    for (unsigned i = 0; i < count; i++) {
        mp_player_t *p = &g->p[i];
        p->in_game = 1;
        p->team = (int8_t)(v->teams ? (team ? (team[i] & 1) : (int)(i % 2)) : (int)i);
        p->speed = 1.0f;
        p->last_kill_tick = MP_NONE;
    }
}

/* the team split the menu asks for: the player (slot 0) on `own`, the bots alternating from the other team, so the sides differ by at most one (OpenCE's join
 * order with the first join on `own`; own 0 gives exactly next_team_index). */
static inline void mp_teams_fill(int8_t *team, unsigned count, int own) {
    for (unsigned i = 0; i < count && i < MP_MAX_PLAYERS; i++) team[i] = (int8_t)((own + (int)i) & 1);
}

static inline int mp_enemies(const mp_game_t *g, int a, int b) { return g->p[a].team != g->p[b].team; }   /* game_team_is_enemy over player teams */

static inline int32_t mp_score(const mp_game_t *g, int i, int team_score) {   /* slayer_get_score */
    return team_score ? g->team_score[g->p[i].team] : g->p[i].score;
}

/* slayer update_speed_for_score */
static inline void mp_speed_for_score(mp_game_t *g, int dead, int killer) {
    mp_player_t *k = &g->p[killer], *d = &g->p[dead];
    if (!g->v.no_kill_penalty) {
        k->speed -= 0.02f;
        if (k->speed >= 1.0f) { k->speed -= 0.15000001f; if (k->speed < 1.0f) k->speed = 1.0f; }
        if (k->speed < 0.89999998f) k->speed = 0.89999998f;
    }
    if (!g->v.no_death_bonus) {
        d->speed += 0.1f;
        if (d->speed <= 1.0f) { d->speed += 0.1f; if (d->speed > 1.0f) d->speed = 1.0f; }
        if (d->speed > 1.5f) d->speed = 1.5f;
    }
}

typedef struct { uint8_t to_dead, to_killer; } mp_kill_msgs_t;

/* A player died. killer: the credited player (the best attacker of game_statistics_record_kill) or MP_NONE (a fall, the world, a non-player). Runs the
 * statistics, slayer_engine_player_killed_player, then game_engine_player_killed's respawn timer and messages. Returns the two messages. */
static inline mp_kill_msgs_t mp_player_killed(mp_game_t *g, int killer, int dead) {
    mp_kill_msgs_t m = { MP_MSG_NONE, MP_MSG_NONE };
    if (dead < 0 || dead >= g->count) return m;
    if (killer >= g->count) killer = MP_NONE;
    mp_player_t *d = &g->p[dead];
    const int same = killer == dead;
    const int friendly = killer == MP_NONE || !mp_enemies(g, dead, killer);   /* game_statistics.c */
    /* statistics of the dead (game_statistics.c) */
    if (same) d->suicides++;
    d->deaths++;
    d->kills_in_a_row = 0;
    d->last_kill_tick = MP_NONE;
    d->multiple_kills = 0;
    d->alive = 0;
    d->death_time = g->tick;
    /* the credited player's statistics */
    if (killer != MP_NONE) {
        mp_player_t *k = &g->p[killer];
        if (!friendly) {
            k->kills++;
            if (k->kills_in_a_row < 255) k->kills_in_a_row++;
            if (k->last_kill_tick != MP_NONE && k->last_kill_tick >= g->tick - MP_MULTI_KILL_TICKS) { if (k->multiple_kills < 255) k->multiple_kills++; }
            else k->multiple_kills = 1;
            k->last_kill_tick = g->tick;
        } else if (!same) {
            k->betrayals++;
        }
    }
    /* slayer_engine_player_killed_player */
    if (killer != MP_NONE && g->v.mode == MP_MODE_SLAYER) {
        mp_player_t *k = &g->p[killer];
        if (!friendly) {
            mp_speed_for_score(g, dead, killer);
            g->team_score[k->team] += 1; k->score += 1;
        } else {
            g->team_score[k->team] -= 1; k->score -= 1;
        }
    }
    /* game_engine_player_killed: the respawn timer */
    const int player_kill = !friendly && killer != MP_NONE && !same;
    d->respawn_timer = d->respawn_penalty + g->v.respawn_time;
    if (g->v.respawn_time_growth > 0) {
        d->respawn_penalty += g->v.respawn_time_growth;
        if (d->respawn_penalty > g->v.respawn_time_growth * 5) d->respawn_penalty = g->v.respawn_time_growth * 5;
        if (player_kill) {
            mp_player_t *k = &g->p[killer];
            k->respawn_penalty -= g->v.respawn_time_growth;
            if (k->respawn_penalty < 0) k->respawn_penalty = 0;
        }
    }
    if (!player_kill) d->respawn_timer += g->v.suicide_penalty;
    d->respawn_timer += g->betrayal[dead];   /* game_engine.c:5207-5217: his own waiting penalty, then the team killer's new one */
    g->betrayal[dead] = 0;
    if (friendly && killer != MP_NONE && !same && g->v.teams) g->betrayal[killer] = g->v.betrayal_penalty;
    if (d->respawn_timer < MP_RESPAWN_MIN_TICKS) d->respawn_timer = MP_RESPAWN_MIN_TICKS;
    /* messages */
    if (killer == MP_NONE) m.to_dead = MP_MSG_KILLED_BY_UNKNOWN;
    else if (same) m.to_dead = MP_MSG_KILLED_BY_SELF;
    else m.to_dead = friendly ? MP_MSG_KILLED_BY_FRIENDLY : MP_MSG_KILLED_BY_PLAYER;
    if (m.to_dead == MP_MSG_KILLED_BY_FRIENDLY) m.to_killer = MP_MSG_KILLED_FRIENDLY;
    else if (m.to_dead == MP_MSG_KILLED_BY_PLAYER) {
        const mp_player_t *k = &g->p[killer];
        if (k->multiple_kills >= 4) m.to_killer = MP_MSG_MULTI_KILL;
        else if (k->multiple_kills == 3) m.to_killer = MP_MSG_TRIPLE_KILL;
        else if (k->multiple_kills == 2) m.to_killer = MP_MSG_DOUBLE_KILL;
        else if (k->kills_in_a_row == 5) m.to_killer = MP_MSG_FIVE_IN_ROW;
        else m.to_killer = (k->kills_in_a_row % 5) ? MP_MSG_KILLED_ENEMY : MP_MSG_TEN_IN_ROW;   /* OpenCE: every multiple of 5 but 5 itself */
    }
    return m;
}

/* ---- who gets the kill (units/units.c:6385 unit_record_damage, game/game_statistics.c:100-230 game_statistics_record_kill) ---- */

#define MP_ATTACKERS 4               /* units.h MAXIMUM_ATTACKERS_PER_UNIT */
#define MP_CREDIT_RECENT_TICKS 180   /* game_statistics.c: recent_kill_time = game_time - 180 */

typedef struct { int8_t player; float damage; int32_t tick; } mp_attacker_t;   /* unit_attacker: player index (every attacker of a match is a player here), damage, time stamp */
typedef struct { mp_attacker_t a[MP_ATTACKERS]; } mp_attackers_t;

static inline void mp_attackers_clear(mp_attackers_t *u) {   /* a new unit: every stamp NONE */
    for (int i = 0; i < MP_ATTACKERS; i++) { u->a[i].player = MP_NONE; u->a[i].damage = 0.0f; u->a[i].tick = MP_NONE; }
}

/* unit_record_damage (the part the kill reads): the attacker's row gets the damage and the time; a new attacker takes a free row, else replaces the oldest row
 * but the one with the most damage. attacker: a player slot. Damage with no player (a fall, the world) is not recorded here (HYPOTHESIS: OpenCE's
 * object-index match for it, units.c:6416-6426, is not traced to a caller; the kill rule below needs only the players' rows). */
static inline void mp_record_damage(mp_attackers_t *u, int attacker, float amount, int32_t tick) {
    if (attacker == MP_NONE) return;
    int found = 0;
    for (int i = 0; i < MP_ATTACKERS; i++) {
        mp_attacker_t *r = &u->a[i];
        if (r->player == attacker) { r->tick = tick; r->damage += amount; found = 1; }
    }
    if (found) return;
    int best = MP_NONE;
    for (int i = 0; i < MP_ATTACKERS; i++) if (u->a[i].tick == MP_NONE) { best = i; break; }
    if (best == MP_NONE) {
        int keep = 0;
        for (int i = 1; i < MP_ATTACKERS; i++) if (u->a[i].damage > u->a[keep].damage) keep = i;
        for (int i = 0; i < MP_ATTACKERS; i++) if (i != keep && (best == MP_NONE || u->a[i].tick < u->a[best].tick)) best = i;
    }
    u->a[best].player = (int8_t)attacker; u->a[best].damage = amount; u->a[best].tick = tick;
}

/* game_statistics_record_kill's credited player for the death of `dead` by `killer` (the killing blow's player, MP_NONE: a fall, the world), the loop kept as
 * OpenCE has it: the killer's row (matched by player index, an empty row matches MP_NONE) counts; a death with no enemy killer (a fall, a suicide, a team kill)
 * also lets any row "of an enemy" count; a row counts when its unsigned stamp is past game_time - 180 (an empty row's NONE stamp always is) and it has the most
 * damage. OpenCE passes the row's PLAYER index as the team to game_team_is_enemy (kept: in free for all the two are the same; an empty row's NONE is an
 * enemy of every team). No row: the killer's row, else the killer. Returns the credited player (MP_NONE: no one). */
static inline int mp_credit_row(const mp_game_t *g, const mp_attackers_t *u, int killer, int dead, int *killer_row_out) {
    const int dead_team = g->p[dead].team;
    const int friendly = killer == MP_NONE || g->p[killer].team == dead_team;
    const uint32_t recent = (uint32_t)(g->tick - MP_CREDIT_RECENT_TICKS);
    int killer_row = MP_NONE, best = MP_NONE;
    float best_damage = -3.4028235e38f;   /* REAL_MIN as OpenCE uses it: the lowest float */
    for (int i = 0; i < MP_ATTACKERS; i++) {
        const mp_attacker_t *r = &u->a[i];
        if (r->player == killer) killer_row = i;
        const int enemy_row = r->player < 0 || r->player >= MP_MAX_PLAYERS || r->player != dead_team;   /* game_team_is_enemy(dead team, row player index) */
        if ((killer_row == i || (friendly && enemy_row)) && (uint32_t)r->tick > recent && r->damage > best_damage) { best = i; best_damage = r->damage; }
    }
    if (killer_row_out) *killer_row_out = killer_row;
    return best == MP_NONE ? killer_row : best;   /* :166-167: no candidate, the killer's row (no window) */
}
static inline int mp_credit_kill(const mp_game_t *g, const mp_attackers_t *u, int killer, int dead) {
    if (dead < 0 || dead >= (int)g->count) return MP_NONE;   /* not a player of the match */
    if (killer < MP_NONE || killer >= (int)g->count) killer = MP_NONE;   /* an unknown killer counts as none (a fall) */
    const int best = mp_credit_row(g, u, killer, dead, NULL);
    if (best != MP_NONE) return u->a[best].player;
    return killer;
}

/* game_statistics.c:173-177, :205-222: the assists of the death of `dead` (call before mp_attackers_clear; killer and credited as mp_credit_kill took them).
 * assist damage = 0.4 x the credited row's damage (no row: none, so no assist); every row that is the killer's or did more than that, of a player who is not
 * the credited one and is an enemy of the dead, gets one assist. No time window on the assisters (only the credit's pick has one). */
static inline void mp_record_assists(mp_game_t *g, const mp_attackers_t *u, int killer, int dead, int credited) {
    if (dead < 0 || dead >= (int)g->count) return;
    if (killer < MP_NONE || killer >= (int)g->count) killer = MP_NONE;
    int killer_row;
    const int best = mp_credit_row(g, u, killer, dead, &killer_row);
    if (best == MP_NONE) return;
    const float assist_damage = u->a[best].damage * 0.4f;
    if (!(assist_damage > 0.0f)) return;
    for (int i = 0; i < MP_ATTACKERS; i++) {
        const int who = u->a[i].player;
        if ((i == killer_row || u->a[i].damage > assist_damage) && who >= 0 && who < (int)g->count && who != credited && mp_enemies(g, dead, who))
            g->p[who].assists++;
    }
}

/* ---- lives, odd man out, the last side standing (game_engine.c:5879-5925, :6903 multiple_teams_alive, :5565 game_engine_should_end_game) ---- */

/* no unit and as many deaths as he has lives (lives 0: unlimited) */
static inline int mp_player_out_of_lives(const mp_game_t *g, int i) {
    return g->v.lives > 0 && !g->p[i].alive && g->p[i].deaths >= g->v.lives;
}
/* lives left (0 unlimited is reported as MP_NONE): lives - deaths, the HUD's count (game_engine.c:1111-1161) */
static inline int mp_lives_left(const mp_game_t *g, int i) {
    if (g->v.lives <= 0) return MP_NONE;
    const int left = g->v.lives - (int)g->p[i].deaths;
    return left < 0 ? 0 : left;
}
/* odd man out: with the option on, the dead player who died LAST waits for good (ties: the highest slot) while the others respawn */
static inline int mp_player_odd_man_out(const mp_game_t *g, int i) {
    if (!g->v.odd_man_out || g->p[i].alive) return 0;
    for (int j = 0; j < g->count; j++) {
        if (j == i || g->p[j].alive || !g->p[j].in_game) continue;
        if (g->p[j].death_time > g->p[i].death_time || (g->p[j].death_time == g->p[i].death_time && i < j)) return 0;
    }
    return 1;
}
/* multiple_teams_alive: false when everyone still in the fight is on one team (a player counts with a unit, or when he is neither odd man out nor out of lives).
 * One player in the game: true (the match never ends by this). */
static inline int mp_multiple_teams_alive(const mp_game_t *g) {
    int in_game = 0;
    for (int i = 0; i < g->count; i++) in_game += g->p[i].in_game;
    if (in_game <= 1) return 1;
    int team = MP_NONE;
    for (int i = 0; i < g->count; i++) {
        if (!g->p[i].in_game) continue;
        if (!(g->p[i].alive || (!mp_player_odd_man_out(g, i) && !mp_player_out_of_lives(g, i)))) continue;
        if (g->p[i].team != team) {
            if (team != MP_NONE) return 1;
            team = g->p[i].team;
        }
    }
    return 0;
}

/* friendly fire modes (game_engine.h:168) and what a team mate's hit does (game_engine_friendly_damage :7684-7691) */
enum { MP_FF_ON = 0, MP_FF_OFF, MP_FF_SHIELDS_ONLY, MP_FF_EXPLOSIVES_ONLY };
enum { MP_FRIENDLY_DAMAGE_NONE = 0, MP_FRIENDLY_DAMAGE_SHIELDS, MP_FRIENDLY_DAMAGE_ALL };
static inline void mp_variant_set_friendly_fire(mp_variant_t *v, int mode) { v->friendly_fire_mode = (uint8_t)mode; v->friendly_fire = mode != MP_FF_OFF; }
static inline int mp_friendly_damage(const mp_variant_t *v, int explosive) {
    switch (v->friendly_fire_mode) {
    case MP_FF_ON: return MP_FRIENDLY_DAMAGE_ALL;
    case MP_FF_SHIELDS_ONLY: return MP_FRIENDLY_DAMAGE_SHIELDS;
    case MP_FF_EXPLOSIVES_ONLY: return explosive ? MP_FRIENDLY_DAMAGE_ALL : MP_FRIENDLY_DAMAGE_NONE;
    default: return MP_FRIENDLY_DAMAGE_NONE;
    }
}

/* game_engine_should_spawn_player for one dead player this tick (the caller has no unit for it). *sound: the countdown sound for a local player (MP_SND_*).
 * 1: spawn now (player_spawn). The gate: after tick 3 a player spawns only on the tick game_time % 32 == slot % 32. */
static inline int mp_should_spawn(mp_game_t *g, int i, int *sound) {
    mp_player_t *p = &g->p[i];
    int spawn;
    if (sound) *sound = MP_SND_NONE;
    if (!p->in_game || g->over) return 0;
    if (p->deaths == 0) spawn = 1;
    else if (mp_player_out_of_lives(g, i) || mp_player_odd_man_out(g, i)) spawn = 0;   /* game_engine_should_spawn_player :5744, :5711 (the timer does not run) */
    else if (p->respawn_timer > 0) {
        if (sound) {
            if (p->respawn_timer == 90 || p->respawn_timer == 60 || p->respawn_timer == 30) *sound = MP_SND_COUNTDOWN;
            else if (p->respawn_timer == 1) *sound = MP_SND_RESPAWN;
        }
        p->respawn_timer--;
        spawn = p->respawn_timer == 0;
    } else spawn = 1;
    if (spawn && g->tick > 3 && (g->tick % 32) != (i % 32)) spawn = 0;
    return spawn;
}

/* player_spawn succeeded (game_engine_postspawn_player_update's state part). */
static inline void mp_spawned(mp_game_t *g, int i) { g->p[i].alive = 1; }

/* slayer_player_update for every player, then the clock. The speed drifts back to 1 when the variant has no penalty / bonus; a team (or the player's own
 * score, free for all) at score_to_win ends the game. The time limit (minutes, 0 none) ends it too (game_engine_should_end_game). */
static inline void mp_tick(mp_game_t *g) {
    if (g->over) return;
    for (int i = 0; i < g->count; i++) {
        mp_player_t *p = &g->p[i];
        if (g->v.no_kill_penalty && p->speed > 1.0f) { p->speed -= 0.00011111111f; if (p->speed < 1.0f) p->speed = 1.0f; }
        if (g->v.no_death_bonus && p->speed < 1.0f) { p->speed += 0.000011111111f; if (p->speed > 1.0f) p->speed = 1.0f; }
        if (mp_score(g, i, 1) >= g->v.score_to_win) g->over = 1;
    }
    if (g->v.time_limit_min > 0 && g->tick >= g->v.time_limit_min * 60 * MP_TICKS_PER_SECOND) g->over = 1;
    if ((g->v.lives > 0 || g->v.odd_man_out) && !mp_multiple_teams_alive(g)) g->over = 1;   /* game_engine_should_end_game (call after this tick's spawns: a player is without a unit until then) */
    g->tick++;
}

/* The winning team (team game) or player (free for all) by score; MP_NONE on a tie at the top. */
static inline int mp_leader(const mp_game_t *g) {
    int best = MP_NONE, tie = 0;
    int32_t top = 0;
    const int n = g->v.teams ? 2 : g->count;
    for (int t = 0; t < n; t++) {
        const int32_t s = g->team_score[t];
        if (best == MP_NONE || s > top) { best = t; top = s; tie = 0; }
        else if (s == top) tie = 1;
    }
    return tie ? MP_NONE : best;
}

/* The place of a player (0 first) by individual or team score, with ties sharing the place (game_engine_get_place: the count of better scores). */
static inline int mp_place(const mp_game_t *g, int i, int team_score) {
    int place = 0;
    const int32_t s = mp_score(g, i, team_score);
    if (team_score && g->v.teams) {
        for (int t = 0; t < 2; t++) if (t != g->p[i].team && g->team_score[t] > s) place++;
        return place;
    }
    for (int j = 0; j < g->count; j++) if (j != i && g->p[j].in_game && mp_score(g, j, team_score) > s) place++;
    return place;
}

/* The score as a time (ticks_to_unicode_time_string, game/game_engine.c:3803): "m:ss". DEPARTURE (Lead 11-04, her "Tied with a time?"): OpenCE prints a BLANK for 0 minutes (" :05"), which
 * reads as a bug on the Dreamcast; the port prints "0:05". 1:05, 10:00 as OpenCE. out: 8 bytes. */
static inline void mp_time_string(int32_t ticks, char out[8]) {
    int32_t s = ticks / MP_TICKS_PER_SECOND, m = s / 60;
    s %= 60;
    unsigned n = 0;
    if (m >= 100) m = 99;
    if (m >= 10) out[n++] = (char)('0' + m / 10);
    out[n++] = (char)('0' + m % 10);
    out[n++] = ':';
    out[n++] = (char)('0' + s / 10);
    out[n++] = (char)('0' + s % 10);
    out[n] = 0;
}

/* ---- spawn points ---- */

/* match_game_type with a game engine running (game_engine.c:3670). */
static inline int mp_match_game_type(int type, unsigned count, const int16_t *types) {
    int r = 0;
    for (unsigned k = 0; k < count; k++) {
        const int e = types[k];
        r |= e == type;
        if (e == MP_GT_ALL) r = 1;
        else if (e == MP_GT_ALL_NON_TEAM) r |= type != MP_GT_CTF;
        else if (e == MP_GT_ALL_NORMAL) r |= type != MP_GT_CTF && type != MP_GT_RACE;
    }
    return r;
}

typedef struct { float pos[3]; float facing; int16_t team; int16_t types[4]; } mp_start_t;   /* player_starting_location, the fields the rating reads */

/* game_engine_get_distance_rating_for_spawn: every other living player (unit) near the point lowers it. pos[i]: the units' origins, alive[i] the unit exists. */
static inline float mp_distance_rating(const mp_game_t *g, int player, const float pt[3], const float (*pos)[3], const uint8_t *alive) {
    float rating = 1.0f;
    const shz_vec3_t at = shz_vec3_init(pt[0], pt[1], pt[2]);
    for (int j = 0; j < g->count; j++) {
        if (!alive[j]) continue;
        const float d = shz_vec3_distance(shz_vec3_init(pos[j][0], pos[j][1], pos[j][2]), at);
        const int enemy = g->p[j].team != g->p[player].team;
        if (!g->v.teams || enemy || !(d > 0.25f)) {
            if (d < 0.25f) rating = 0.0f;
            else if (d < 1.0f) rating *= 0.1f;
            if (enemy) {
                if (d < 2.0f) rating = 0.0f;
                else if (!(d > 5.0f)) rating = (d - 2.0f) * rating * 0.33333334f;
            }
        }
    }
    return rating;
}

/* game_engine_get_friendly_bonus (team games): living team mates 1..6 wu away raise it, 1..10. ADAPTATION: shz_powf (SH4ZAM, pow2(p log2 x)) is within about 4 % of
 * OpenCE's pow over 0.1..1 (host test); the rating is multiplied by sqrt(random) right after, so the pick keeps OpenCE's rule, not its last bit. */
static inline float mp_friendly_bonus(const mp_game_t *g, int player, const float pt[3], const float (*pos)[3], const uint8_t *alive) {
    float r = 0.0f;
    const shz_vec3_t at = shz_vec3_init(pt[0], pt[1], pt[2]);
    for (int j = 0; j < g->count; j++) {
        if (!alive[j] || g->p[j].team != g->p[player].team) continue;   /* OpenCE counts the player too: his own unit is none while he waits */
        const float d = shz_vec3_distance(shz_vec3_init(pos[j][0], pos[j][1], pos[j][2]), at);
        const float base = 1.0f - (d - 1.0f) * 0.2f;   /* 0 at d = 6: OpenCE's pow(0, 0.6) = 0; shz_powf (log2 / exp2 on the SH-4) never sees 0 */
        if (d >= 1.0f && d <= 6.0f && base > 0.0f) r += shz_powf(base, 0.6f);
    }
    if (r > 3.0f) r = 3.0f;
    return r * 3.0f + 1.0f;
}

/* the start game type a mode matches (match_game_type over the start's four types) */
static inline int mp_mode_start_type(int mode) {
    return mode == MP_MODE_KING ? MP_GT_KING : mode == MP_MODE_CTF ? MP_GT_CTF : mode == MP_MODE_ODDBALL ? MP_GT_ODDBALL : MP_GT_SLAYER;
}

/* game_engine_force_team_spawns (game_engine.c:3575-3608): a team game other than CTF with FORCE TEAM SPAWNS on spawns its red / blue players as CTF does, at the CTF
 * starts of their own team, when both teams have one. starts / n: every start of the map. */
static inline int mp_force_team_spawns(const mp_game_t *g, int player, const mp_start_t *starts, unsigned n) {
    const int team = g->p[player].team;
    if (!g->v.teams || g->v.mode == MP_MODE_CTF || !g->v.force_team_spawns || (team != 0 && team != 1)) return 0;
    int has[2] = { 0, 0 };
    for (unsigned k = 0; k < n; k++)
        if ((starts[k].team == 0 || starts[k].team == 1) && mp_match_game_type(MP_GT_CTF, 4, starts[k].types)) has[starts[k].team] = 1;
    return has[0] && has[1];
}

/* game_engine_get_starting_location_rating + default_starting_location_rate_function (Slayer, King, Oddball: game_engine_test_flag(0) is FALSE, any team's start; CTF: team_bound;
 * force: mp_force_team_spawns, CTF's starts and team rule). near_vehicle: the start has a vehicle on it (nearby_vehicle; the caller tests it, 0 when it has none). */
static inline float mp_start_rating_forced(const mp_game_t *g, int player, const mp_start_t *s, const float (*pos)[3], const uint8_t *alive, int near_vehicle, int force) {
    if (!mp_match_game_type(force ? MP_GT_CTF : mp_mode_start_type(g->v.mode), 4, s->types) || near_vehicle) return 0.0f;   /* game_engine.c:7724-7731 */
    if ((g->v.team_bound || force) && s->team != g->p[player].team) return 0.0f;   /* default_starting_location_rate_function: team_index != player's team (game_engine.c:3612-3617) */
    float r = mp_distance_rating(g, player, s->pos, pos, alive);
    if (r > 0.0f && g->v.teams) r *= mp_friendly_bonus(g, player, s->pos, pos, alive);
    return r;
}
static inline float mp_start_rating(const mp_game_t *g, int player, const mp_start_t *s, const float (*pos)[3], const uint8_t *alive, int near_vehicle) {
    return mp_start_rating_forced(g, player, s, pos, alive, near_vehicle, 0);
}

/* find_best_starting_location_index: the best rating x sqrt(random) wins (a later equal one does not). rnd(user) gives [0, 1) (real_random_range).
 * near_vehicle may be NULL. MP_NONE when no start rates above 0. */
static inline int mp_pick_start(const mp_game_t *g, int player, const mp_start_t *starts, unsigned n, const float (*pos)[3], const uint8_t *alive,
                                const uint8_t *near_vehicle, float (*rnd)(void *), void *user) {
    int best = MP_NONE;
    float best_r = 0.0f;
    const int force = mp_force_team_spawns(g, player, starts, n);
    for (unsigned k = 0; k < n; k++) {
        float r = mp_start_rating_forced(g, player, &starts[k], pos, alive, near_vehicle ? near_vehicle[k] : 0, force);
        r *= shz_sqrtf(rnd(user));   /* pow(random, 0.5) */
        if (r > best_r) { best_r = r; best = (int)k; }
    }
    return best;
}

/* ---- items ---- */

/* game_engine_update_item_spawn's period (ticks): the row's spawn time (s), else the item collection's, else 30 s. */
static inline int32_t mp_item_period(int spawn_time_s, int collection_spawn_time_s) {
    if (spawn_time_s) return spawn_time_s * MP_TICKS_PER_SECOND;
    if (collection_spawn_time_s) return collection_spawn_time_s * MP_TICKS_PER_SECOND;
    return MP_ITEM_DEFAULT_PERIOD;
}

/* A new item of the row is made on this tick (game_time % period == 0; tick 0 places every item at the start). */
static inline int mp_item_due(int32_t tick, int32_t period) { return period > 0 && tick % period == 0; }

/* game_engine_remap_equipment for a grenade pickup: kept with 5+ players only when the random roll is at most 0.55 (9+: 0.3). roll in [0, 1). */
static inline int mp_grenade_pickup_kept(unsigned players, float roll) {
    if (players >= 9) return !(roll > 0.3f);
    if (players >= 5) return !(roll > 0.55f);
    return 1;
}

/* game_engine_postspawn_player_update: the most grenades of a kind a spawning player gets (the globals' maximum, 2 with 5+ players, 1 with 9+). */
static inline int mp_spawn_grenade_max(unsigned players, int globals_max) {
    if (players >= 9) return 1;
    if (players >= 5) return 2;
    return globals_max;
}

#endif
