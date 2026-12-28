/* MULTIPLAYER match glue (docs/archive/multiplayer/MP_PORT_PLAN.md S5; tracker F15): the match state level_multiplayer owns, between the rules (mp_engine.h,
 * OpenCE game/game_engine.c, game_engine_slayer.c, game_statistics.c) and the combat (gameplay.c gameplay_mp_set). Pure and portable (no KOS): host tested by
 * tests/mp_level_test.c (tests/test_mp_engine.py). MP ELF only (B1 option A): the campaign build never includes it.
 *
 * Players: slot 0 the human (gameplay faction GP_PLAYER, gameplay.c victim / attacker -1), slots 1..bots the bots (faction GP_MP_FACTION0 + slot - 1, one
 * gameplay actor slot each, bound when the level spawns it). The hook is the match's: gameplay_mp_set(&m->hook) after EVERY gameplay_init of the match
 * (campaign_begin_state clears it), gameplay_mp_set(NULL) at the end of the match and before the struct is freed. */
#ifndef MP_LEVEL_H
#define MP_LEVEL_H

#include <stdint.h>
#include <string.h>
#include "mp_engine.h"
#include "mp_netgame.h"
#include "gameplay.h"
#include "weapon.h"
#include "dce_mem.h"

#define MP_BOT_VARIANT_TAG 0u    /* the bots' actor variant row of an MP weapons.bin (tools/assets/export_weapons.py MP_BOT_VARIANT_TAG; Lead ruling 2026-11-03 "A1 as data"): tag 0 sorts first = variant index 0 */
#if defined(WPN_PC_KINDS) && WPN_PC_KINDS >= 2
#define MP_LEVEL_MAX_STARTS 96  /* Halo PC maps: Danger Canyon has 86 Slayer starts (43 Red + 43 Blue), Ice Fields 66; vanilla stays 64 */
#else
#define MP_LEVEL_MAX_STARTS 64  /* Slayer starts kept at load (BG 16, HEH 28, Midship 48 of their 71 / 67 / 48 rows); more are dropped with a note */
#endif

typedef struct {
    mp_game_t game;
    gameplay_mp_t hook;                     /* gameplay.c's view: team of every faction, the damage callback, the damage scale */
    mp_attackers_t att[MP_MAX_PLAYERS];     /* unit_record_damage rows of each player's current unit */
    int8_t actor_of[MP_MAX_PLAYERS];        /* the gameplay actor slot of a bot's unit; -1 none (dead, or the human) */
    int8_t player_of_actor[GP_MAX_ACTORS];  /* the reverse map; -1 not a match player */
    mp_start_t start[MP_LEVEL_MAX_STARTS];  /* the starts of the match's game type (match_game_type, game_engine.c:3670), in scenario order */
    uint8_t starts;
    uint8_t dropped_starts;                 /* starts of the game type past MP_LEVEL_MAX_STARTS (the load prints it) */
} mp_match_t;

/* Senior note 4 (2026-11-03): the bots' row is really in this weapons.bin (export_weapons mp_bot_rows: variant 0 carries MP_BOT_VARIANT_TAG and no trigger) and
 * the bot actor linked to it. A weapons.bin without the row (a solo map's, an old bake) has some actor variant at index 0, which would link without a word. */
static inline int mp_bot_row_linked(const wpn_variant_t *v0, int vlink) {
    return v0 && v0->variant_tag == MP_BOT_VARIANT_TAG && v0->ai_trigger == WPN_NO_TRIGGER && vlink == GP_VLINK_LINKED;
}

static inline int mp_faction_of(int player) { return player == 0 ? GP_PLAYER : GP_MP_FACTION0 + player - 1; }

/* game_engine_get_damage_multiplier (game_engine.c:7907): 1 / PIN(variant health, 0.25, 4). */
static inline float mp_damage_multiplier(float health) {
    if (health < 0.25f) health = 0.25f;
    if (health > 4.0f) health = 4.0f;
    return 1.0f / health;
}

/* gameplay index (-1 the human, an actor slot, GP_TARGET_NONE / anything else: no player) -> match player, MP_NONE. */
static inline int mp_match_player(const mp_match_t *m, int who) {
    if (who == -1) return 0;
    if (who >= 0 && who < GP_MAX_ACTORS) return m->player_of_actor[who];
    return MP_NONE;
}

/* gameplay.c's damage callback: the hit is recorded on the victim player's attackers (units.c:6385 unit_record_damage, ADAPTATION 2 in the plan: raw amount). */
static inline void mp_match_on_damage(void *user, int victim, int attacker, float amount) {
    mp_match_t *m = (mp_match_t *)user;
    const int v = mp_match_player(m, victim);
    if (v == MP_NONE || v >= m->game.count) return;
    const int a = mp_match_player(m, attacker);
    mp_record_damage(&m->att[v], a, amount, m->game.tick);   /* own damage too (a grenade at his feet): his own row makes the death a suicide (unit_record_damage keeps it) */
}

/* The starts of game type `type` (match_game_type over each row's four types, game_engine.c:3670; a start that does not match rates 0 in OpenCE and never
 * wins find_best_starting_location_index, so leaving it out picks the same start). Returns the count kept.
 * force (#219, the type plays with FORCE TEAM SPAWNS: Team Slayer, mp_types.h): OpenCE keeps every start and game_engine_force_team_spawns (game_engine.c:3575-3608)
 * then rates the CTF starts of the player's own team only (:7724-7731 match_game_type(ctf), :3612-3621 team_index). Loading only the type's starts dropped
 * every CTF-only start (Blood Gulch: 38 CTF, 16 Slayer), so the force never found a team start and any team spawned anywhere. The red / blue CTF starts load
 * first (the forced rating reads only them), then the type's own (used when a map has no CTF start for both teams); one row each, cap MP_LEVEL_MAX_STARTS. */
static inline int mp_match_team_ctf_start(const mp_netgame_t *ng, unsigned i) {
    return (ng->start[i].team == 0 || ng->start[i].team == 1) && mp_match_game_type(MP_GT_CTF, 4, ng->start[i].types);
}
static inline unsigned mp_match_load_starts_forced(mp_match_t *m, const mp_netgame_t *ng, int type, int force) {
    m->starts = m->dropped_starts = 0;
    for (int pass = force ? 0 : 1; pass < 2; pass++)
        for (unsigned i = 0; i < ng->h->starts; i++) {
            const int team_ctf = force && mp_match_team_ctf_start(ng, i);
            if (pass == 0 ? !team_ctf : team_ctf || !mp_match_game_type(type, 4, ng->start[i].types)) continue;
            if (m->starts < MP_LEVEL_MAX_STARTS) m->start[m->starts++] = mp_netgame_start(ng, (int)i);
            else if (m->dropped_starts < 255) m->dropped_starts++;
        }
    return m->starts;
}
static inline unsigned mp_match_load_starts(mp_match_t *m, const mp_netgame_t *ng, int type) { return mp_match_load_starts_forced(m, ng, type, 0); }

/* A Halo 2 arena. Halo 2's start search (retail 0x0014EF00, decomp notes h2_mp_start_choice.md)
 * reads no game type, so every start is kept and marked for every game type (MP_GT_ALL). No
 * force pass: with no types there are no team CTF starts to put first. The spawn-time rating
 * runs as on any map. Past MP_LEVEL_MAX_STARTS the rest are dropped, as on any map (the bake
 * already keeps the starts furthest apart where a map needs it). Returns the count kept. */
static inline unsigned mp_match_load_starts_any_type(mp_match_t *m, const mp_netgame_t *ng) {
    m->starts = 0;
    m->dropped_starts = 0;
    for (unsigned i = 0; i < ng->h->starts; i++) {
        if (m->starts == MP_LEVEL_MAX_STARTS) {
            if (m->dropped_starts < UINT8_MAX)
                m->dropped_starts++;
            continue;
        }
        mp_start_t s = mp_netgame_start(ng, (int)i);
        s.types[0] = MP_GT_ALL;
        s.types[1] = MP_GT_NONE;
        s.types[2] = MP_GT_NONE;
        s.types[3] = MP_GT_NONE;
        m->start[m->starts++] = s;
    }
    return m->starts;
}

/* A new match of any game type: `variant` is the type's builder output (v.mode, v.teams; mp_king.h ...); mp_match_begin below is this with Slayer / Team Slayer.
 * Slayer (teams 0) or Team Slayer (1) with the OpenCE builder's variant, `bots` bots (0..7) after the human, the human on team `own` (team game).
 * score_to_win > 0 replaces the variant's (the menu's SCORE row: 10 / 15 / 25 / 50). The starts are not touched (mp_match_load_starts). */
static inline void mp_match_begin_variant(mp_match_t *m, const mp_variant_t *variant, unsigned bots, int own, int32_t score_to_win) {
    const uint8_t starts = m->starts, dropped = m->dropped_starts;
    mp_start_t keep[MP_LEVEL_MAX_STARTS];
    dce_memcpy(keep, m->start, sizeof(keep));
    dce_memset(m, 0, sizeof(*m));
    dce_memcpy(m->start, keep, sizeof(keep));
    m->starts = starts; m->dropped_starts = dropped;
    mp_variant_t v = *variant;
    if (score_to_win > 0) v.score_to_win = score_to_win;
    if (bots > MP_LOCAL_PLAYERS - 1) bots = MP_LOCAL_PLAYERS - 1;
    int8_t team[MP_MAX_PLAYERS];
    mp_teams_fill(team, bots + 1, own & 1);
    mp_game_init(&m->game, &v, bots + 1, team);
    for (int f = 0; f < GP_MP_FACTION_SLOTS; f++) m->hook.team[f] = -1;
    for (int p = 0; p < m->game.count; p++) {
        m->hook.team[mp_faction_of(p)] = m->game.p[p].team;
        m->actor_of[p] = -1;
        mp_attackers_clear(&m->att[p]);
    }
    dce_memset(m->player_of_actor, 0xff, sizeof(m->player_of_actor));
    m->hook.damage = mp_match_on_damage;
    m->hook.user = m;
    m->hook.damage_scale = mp_damage_multiplier(v.health);
    m->hook.infinite_grenades = v.infinite_grenades;
}

static inline void mp_match_begin(mp_match_t *m, int teams, unsigned bots, int own, int32_t score_to_win) {
    mp_variant_t v;
    mp_variant_slayer(&v, teams);
    mp_match_begin_variant(m, &v, bots, own, score_to_win);
}

/* A bot's unit was made in actor slot `slot` (player_spawn); a fresh unit has no attackers. */
static inline void mp_match_bind(mp_match_t *m, int player, int slot) {
    if (player <= 0 || player >= m->game.count || slot < 0 || slot >= GP_MAX_ACTORS) return;
    if (m->actor_of[player] >= 0) m->player_of_actor[m->actor_of[player]] = -1;
    m->actor_of[player] = (int8_t)slot;
    m->player_of_actor[slot] = (int8_t)player;
    mp_attackers_clear(&m->att[player]);
    mp_spawned(&m->game, player);
}

/* The human spawned (his unit is the gameplay player). */
static inline void mp_match_human_spawned(mp_match_t *m) {
    mp_attackers_clear(&m->att[0]);
    mp_spawned(&m->game, 0);
}

/* This tick's respawns (OpenCE game/players.c:4928-4942, players_update with a game engine running): every player without a unit asks
 * game_engine_should_spawn_player (mp_should_spawn: the timer, the tick % 32 gate); a yes runs player_spawn, whose start is
 * find_best_starting_location_index (players.c:1433, mp_pick_start). No start rates above 0: the spawn fails and respawn_timer = 1 (players.c:4942), asked
 * again next tick. A spawn is seen by the next player's rating in the same tick (OpenCE makes the unit at once): pos / alive are copied and the new unit
 * added. pos / alive: MP_MAX_PLAYERS rows each, by player index (rows past the match count are ignored): the units' origins now. who[k] / start[k]: the k-th spawn (start: index into m->start); the level makes the unit (the human:
 * mp_match_human_spawned, a bot: an actor, then mp_match_bind). *human_sound: the human's countdown sound (MP_SND_*). Returns the spawn count. */
static inline unsigned mp_match_respawns(mp_match_t *m, const float (*pos)[3], const uint8_t *alive, float (*rnd)(void *), void *user,
                                         int8_t who[MP_MAX_PLAYERS], uint8_t start[MP_MAX_PLAYERS], int *human_sound) {
    float lpos[MP_MAX_PLAYERS][3];
    uint8_t lalive[MP_MAX_PLAYERS];
    unsigned n = 0;
    const int count = m->game.count < MP_MAX_PLAYERS ? m->game.count : MP_MAX_PLAYERS;
    dce_memcpy(lpos, pos, sizeof(lpos));
    dce_memcpy(lalive, alive, sizeof(lalive));
    if (human_sound) *human_sound = MP_SND_NONE;
    for (int i = 0; i < count; i++) {
        if (m->game.p[i].alive) continue;
        int snd = MP_SND_NONE;
        const int yes = mp_should_spawn(&m->game, i, i == 0 ? &snd : NULL);
        if (i == 0 && human_sound) *human_sound = snd;
        if (!yes) continue;
        const int k = mp_pick_start(&m->game, i, m->start, m->starts, (const float (*)[3])lpos, lalive, NULL, rnd, user);
        if (k == MP_NONE) { m->game.p[i].respawn_timer = 1; continue; }   /* player_spawn made no unit */
        who[n] = (int8_t)i; start[n] = (uint8_t)k; n++;
        dce_memcpy(lpos[i], m->start[k].pos, sizeof(lpos[i]));
        lalive[i] = 1;
    }
    return n;
}

/* Player `dead` died; `blow`: gameplay's attacker of the killing hit (-1 the human, an actor slot, else none). The kill goes to the best attacker
 * (game_statistics_record_kill), then the score, speed, statistics and respawn timer (mp_player_killed). The dead unit's slot is freed from the map. */
static inline mp_kill_msgs_t mp_match_died(mp_match_t *m, int dead, int blow, int *credited) {
    const int killer = mp_match_player(m, blow);
    const int who = mp_credit_kill(&m->game, &m->att[dead < 0 || dead >= MP_MAX_PLAYERS ? 0 : dead], killer, dead);
    if (credited) *credited = who;
    if (dead >= 0 && dead < MP_MAX_PLAYERS) mp_record_assists(&m->game, &m->att[dead], killer, dead, who);   /* game_statistics.c:205-222, before the rows clear */
    const mp_kill_msgs_t msgs = mp_player_killed(&m->game, who, dead);
    if (dead > 0 && dead < m->game.count && m->actor_of[dead] >= 0) { m->player_of_actor[m->actor_of[dead]] = -1; m->actor_of[dead] = -1; }
    if (dead >= 0 && dead < m->game.count) mp_attackers_clear(&m->att[dead]);
    return msgs;
}

#endif
