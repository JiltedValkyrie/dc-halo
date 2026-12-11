/* MULTIPLAYER Oddball family rules (Oddball, Team Oddball, Reverse Tag, Accumulation, Juggernaut, Stalker), OpenCE 1:1: game/game_engine_oddball.c and the variant
 * builders of game/game_engine.c. Spec and every line number: docs/archive/multiplayer/MP_MODE_ODDBALL.md. Pure and portable (no KOS, no level.c, no malloc, no
 * printf), host tested by tests/mp_oddball_test.c (tests/test_mp_engine.py). Wiring (ball object, pickup, speed, camo, nav, bots, menu) is level.c's.
 *
 * Three ball types: 0 normal (the ball is a weapon object on the map, score by TIME), 1 magic (Reverse Tag, Accumulation: no object, the ball is handed by
 * KILLING, score by TIME), 2 terminator (Juggernaut, Stalker: handed by killing, score in POINTS). The level owns the ball OBJECTS of type 0 (a model each); this
 * header owns their state (where a ball lies, who holds it, touched) and, for types 1 / 2, the token (who is "it").
 * Score is mirrored: g->team_score[team] (free for all: the slot) and g->p[i].score = OpenCE's team / individual score, g->v.score_to_win = ticks (types 0, 1:
 * minutes x 1800) or points (type 2) so mp_tick's end check, mp_leader and mp_place work unchanged. */
#ifndef MP_ODDBALL_H
#define MP_ODDBALL_H

#include <stdint.h>
#include <string.h>
#include "mp_netgame.h"
#include "mp_presets.h"
#include "dce_mem.h"

#define MP_ODDBALL_MAX_BALLS 16          /* MAXIMUM_ODDBALLS: tokens of the magic / terminator types (Accumulation has 16) */
#define MP_ODDBALL_OBJECTS 4             /* ball OBJECTS a normal Oddball keeps (DEPARTURE: OpenCE allows 16; RAM, the menu offers 1; mp_oddball_load clamps) */
#define MP_ODDBALL_MINUTE_TICKS 1800     /* ODDBALL_SCORE_TICKS_PER_UNIT: the menu's score unit is minutes (types 0, 1) */
#define MP_ODDBALL_RESET_TICKS 1200      /* ODDBALL_UNTOUCHED_RESET_TICKS (40 s) */
#define MP_ODDBALL_WARNING_TICKS 150     /* ODDBALL_SCORE_WARNING_TICKS: a countdown sound every 5 s of own score */
#define MP_ODDBALL_SPAWN_TICKS 450       /* a type 0 ball i appears at 450 x (i + 1) ticks (15 s apart) */
#define MP_ODDBALL_START_TICKS 60        /* ODDBALL_START_ANNOUNCEMENT_TICKS */
#define MP_ODDBALL_RESET_SOUND_BALLS 2   /* ODDBALL_MAXIMUM_BALLS_FOR_RESET_SOUND */
#define MP_ODDBALL_MAX_SOUNDS 16
#define MP_ODDBALL_MAX_MSGS 8
#define MP_FLAG_BALL_SPAWN 2             /* netgame flag type "oddball ball spawn" (export_netgame.py FLAG_TYPES); usage = the ball index */

enum { MP_ODDBALL_ODDBALL = 0, MP_ODDBALL_TEAM, MP_ODDBALL_REVERSE_TAG, MP_ODDBALL_ACCUMULATION, MP_ODDBALL_JUGGERNAUT, MP_ODDBALL_STALKER };
enum { MP_BALL_NORMAL = 0, MP_BALL_MAGIC, MP_BALL_TERMINATOR };
enum { MP_ODDBALL_IGNORE = 0, MP_ODDBALL_TAKE };
enum { MP_TRAIT_NONE = 0, MP_TRAIT_INVISIBLE, MP_TRAIT_EXTRA_DAMAGE, MP_TRAIT_DAMAGE_RESISTANT };   /* game_engine_trait */

/* matg multiplayer_information sounds, 0-based (game_engine_multiplayer_sounds.c:35-82). hill_move and countdown_timer_end are not queueable. */
enum {
    MP_ODDBALL_SND_PLAY_BALL = 0, MP_ODDBALL_SND_GAME_OVER = 1, MP_ODDBALL_SND_ONE_MINUTE = 2, MP_ODDBALL_SND_30_SECONDS = 3,
    MP_ODDBALL_SND_RED_MINUTE = 4, MP_ODDBALL_SND_RED_30 = 5, MP_ODDBALL_SND_BLUE_MINUTE = 6, MP_ODDBALL_SND_BLUE_30 = 7,
    MP_ODDBALL_SND_ODDBALL = 19, MP_ODDBALL_SND_HILL_MOVE = 30, MP_ODDBALL_SND_TEAM_ODDBALL = 33, MP_ODDBALL_SND_COUNTDOWN_END = 42
};
/* ui\multiplayer_game_text string ids (game_engine_oddball.c:197-209); 154 "Score" and 158 "Time" are the score column headers */
enum {
    MP_ODDBALL_STR_SCORE = 0x9A, MP_ODDBALL_STR_PLACE_SCORE = 0x9B, MP_ODDBALL_STR_TIME = 0x9E, MP_ODDBALL_STR_YOU_ARE_IT = 0x9F, MP_ODDBALL_STR_ALLY_IS_IT = 0xA0,
    MP_ODDBALL_STR_ENEMY_IS_IT = 0xA1
};

typedef struct { uint8_t str; uint8_t to; int16_t a, b; } mp_oddball_msg_t;   /* string id, bit mask of the players who see it, its numbers (a "%s" name is the subject's) */
typedef struct { uint8_t str; int16_t a, b; } mp_oddball_state_t;               /* a player's state line this tick (str 0: none) */

typedef struct {
    /* the rules (variant) */
    uint8_t kind, type, ball_count, speed_with_ball, trait_with_ball, trait_without_ball;
    /* load */
    int16_t spawn[MP_ODDBALL_OBJECTS];     /* netgame flag index of ball i's spawn; -2: the first player start */
    /* play: the balls */
    int16_t timer[MP_ODDBALL_OBJECTS];         /* ball_spawn_timer: ticks to its appearance (type 0), 0 once it is out (and always for the magic / terminator tokens) */
    int8_t owner[MP_ODDBALL_MAX_BALLS];        /* current_ball_owner: player, MP_NONE */
    uint8_t touched[MP_ODDBALL_OBJECTS];       /* away from its spawn: taken since the last reset */
    uint16_t created;                          /* bit i: ball i's object exists (type 0) */
    uint16_t stowed;                           /* bit p: the level says player p's ball is put away (a driver or gunner seat, units.c:7684-7692): not the current weapon, so no time, no speed, no depower (:655-678) */
    int32_t last_owned[MP_ODDBALL_OBJECTS];
    float pos[MP_ODDBALL_OBJECTS][3];          /* where it lies / is drawn: the holder's position while held */
    /* play: the players */
    uint16_t time_with_ball[MP_MAX_PLAYERS], carrier_kills[MP_MAX_PLAYERS], kills_as_carrier[MP_MAX_PLAYERS];
    mp_oddball_state_t state[MP_MAX_PLAYERS];
    /* out: the kill call and mp_oddball_tick ADD to sound[] / msg[] (kill hook before the tick, as in OpenCE); the level reads them after the tick and calls
     * mp_oddball_flush. depower, appeared, reset, speed, state are recomputed by each tick. */
    uint8_t nsound, nmsg, depower;             /* depower: bit mask of the holders whose active camo drops (game_engine_player_depower_active_camo) */
    uint16_t appeared, reset;                  /* balls made / put back this tick (bit i) */
    uint8_t sound[MP_ODDBALL_MAX_SOUNDS];
    mp_oddball_msg_t msg[MP_ODDBALL_MAX_MSGS];
} mp_oddball_t;

/* ---- the six builders (game_engine.c:6445 Oddball, :6314 Team Oddball, :6351 Reverse Tag, :6388 Accumulation, :6424 Juggernaut, :6460 Stalker) ---- */

static inline int mp_oddball_type(int kind) { return kind <= MP_ODDBALL_TEAM ? MP_BALL_NORMAL : kind <= MP_ODDBALL_ACCUMULATION ? MP_BALL_MAGIC : MP_BALL_TERMINATOR; }
static inline int mp_oddball_default_balls(int kind) { return kind == MP_ODDBALL_ACCUMULATION ? 16 : 1; }
static inline int mp_oddball_generic_start_eq(int kind) { return kind == MP_ODDBALL_TEAM; }
/* the menu's score row (1, 2, 5, 10, 15: minutes for types 0 / 1, points for type 2) -> the variant's score_to_win (ticks or points) */
static inline int32_t mp_oddball_score_to_win(int kind, int units) { return mp_oddball_type(kind) == MP_BALL_TERMINATOR ? units : units * MP_ODDBALL_MINUTE_TICKS; }

static inline void mp_variant_oddball(mp_variant_t *v, int kind) { mp_variant_preset(v, MP_PRESET_ODDBALL + kind); }   /* mp_presets.h: the OpenCE rows */

/* ---- load (oddball_engine_initialize_for_new_map :687-734) ---- */

/* the level has read this tick's sounds and messages */
static inline void mp_oddball_flush(mp_oddball_t *o) { o->nsound = o->nmsg = 0; }

/* player_datum.speed_multiplier now: 1 without a ball; holding one, 0.75 (slow) / 1 (normal) / 1.25 (faster) by speed_with_ball (:761-772: any value but 1 and 2 is slow) */
static inline float mp_oddball_speed(const mp_oddball_t *o, int player) {
    int held = 0;
    for (int i = 0; i < o->ball_count; i++) held |= o->owner[i] == player;
    if (player >= 0 && player < MP_MAX_PLAYERS && (o->stowed >> player & 1u)) held = 0;
    return !held ? 1.0f : o->speed_with_ball == 1 ? 1.0f : o->speed_with_ball == 2 ? 1.25f : 0.75f;
}
static inline int mp_oddball_timer(const mp_oddball_t *o, int ball) { return ball < MP_ODDBALL_OBJECTS ? o->timer[ball] : 0; }

static inline void mp_oddball_sound(mp_oddball_t *o, int id) { if (o->nsound < MP_ODDBALL_MAX_SOUNDS) o->sound[o->nsound++] = (uint8_t)id; }
static inline void mp_oddball_message(mp_oddball_t *o, int str, unsigned to, int a, int b) {
    if (to && o->nmsg < MP_ODDBALL_MAX_MSGS) { mp_oddball_msg_t *m = &o->msg[o->nmsg++]; m->str = (uint8_t)str; m->to = (uint8_t)to; m->a = (int16_t)a; m->b = (int16_t)b; }
}
static inline unsigned mp_oddball_team_mask(const mp_game_t *g, int team, int except) {   /* free for all: a player's team is his slot */
    unsigned m = 0;
    for (int i = 0; i < g->count; i++) if (g->p[i].team == team && i != except) m |= 1u << i;
    return m;
}
static inline unsigned mp_oddball_all_but(const mp_game_t *g, int player) {
    unsigned m = 0;
    for (int i = 0; i < g->count; i++) if (i != player) m |= 1u << i;
    return m;
}

/* find_position_for_ball (:505-592), with random_start off: the spawn flag whose usage is the ball's index (first in tag order); none: the random(0, count)-th
 * spawn flag; no spawn flag at all: the first player start (-2). */
static inline int16_t mp_oddball_find_spawn(const mp_netgame_t *ng, int ball, float (*rnd)(void *), void *user) {
    unsigned count = 0;
    for (unsigned i = 0; i < ng->h->flags; i++) {
        if (ng->flag[i].type != MP_FLAG_BALL_SPAWN) continue;
        if (ng->flag[i].usage == ball) return (int16_t)i;
        count++;
    }
    if (!count) return -2;
    unsigned pick = (unsigned)(rnd(user) * (float)count);
    if (pick >= count) pick = count - 1;
    for (unsigned i = 0; i < ng->h->flags; i++)
        if (ng->flag[i].type == MP_FLAG_BALL_SPAWN && pick-- == 0) return (int16_t)i;
    return -2;
}

static inline void mp_oddball_spawn_pos(const mp_oddball_t *o, const mp_netgame_t *ng, int ball, float out[3]) {
    out[0] = out[1] = out[2] = 0.0f;
    if (o->spawn[ball] >= 0) dce_memcpy(out, ng->flag[o->spawn[ball]].pos, sizeof(float) * 3);
    else if (ng->h->starts) dce_memcpy(out, ng->start[0].pos, sizeof(float) * 3);
}

/* A new match. `balls` 1..16 (the menu's ball count; mp_oddball_default_balls). Returns the bit mask of the ball spawn indexes 0 / 1 the map lacks (OpenCE warns;
 * the level logs "ball spawn 0/1 missing" once); 0 = both there. The game `g` was begun with mp_variant_oddball(kind). */
static inline unsigned mp_oddball_load_rules(mp_oddball_t *o, const mp_netgame_t *ng, int type, int balls, int speed, int trait_with, int trait_without,
                                             float (*rnd)(void *), void *user) {
    dce_memset(o, 0, sizeof(*o));
    o->type = (uint8_t)type;
    if (balls < 1) balls = 1;
    if (balls > MP_ODDBALL_MAX_BALLS) balls = MP_ODDBALL_MAX_BALLS;
    if (type == MP_BALL_NORMAL && balls > MP_ODDBALL_OBJECTS) balls = MP_ODDBALL_OBJECTS;
    o->ball_count = (uint8_t)balls;
    o->speed_with_ball = (uint8_t)speed;
    o->trait_with_ball = (uint8_t)trait_with;
    o->trait_without_ball = (uint8_t)trait_without;
    unsigned missing = 0;
    for (int t = 0; t < 2; t++) {
        int found = 0;
        for (unsigned i = 0; i < ng->h->flags; i++) found |= ng->flag[i].type == MP_FLAG_BALL_SPAWN && ng->flag[i].usage == t;
        if (!found) missing |= 1u << t;
    }
    for (int i = 0; i < MP_ODDBALL_MAX_BALLS; i++) o->owner[i] = MP_NONE;
    for (int i = 0; i < MP_ODDBALL_OBJECTS; i++) o->spawn[i] = -2;
    if (o->type == MP_BALL_NORMAL) {
        for (int i = 0; i < balls; i++) {
            o->timer[i] = MP_ODDBALL_SPAWN_TICKS * (i + 1);   /* 15 s x (i + 1), :716-720 */
            o->spawn[i] = mp_oddball_find_spawn(ng, i, rnd, user);
        }
    }
    return missing;
}

/* A new match of retail kind `kind` (the table values of OpenCE's builders). */
static inline unsigned mp_oddball_load(mp_oddball_t *o, const mp_netgame_t *ng, int kind, int balls, float (*rnd)(void *), void *user) {
    const mp_preset_t *r = &mp_presets[MP_PRESET_ODDBALL + kind];
    const unsigned missing = mp_oddball_load_rules(o, ng, mp_oddball_type(kind), balls, r->ball_speed, r->ball_trait_with, r->ball_trait_without, rnd, user);
    o->kind = (uint8_t)kind;
    return missing;
}
/* The same from a (possibly edited) variant: ball type, count, speed and the two traits are its rows. */
static inline unsigned mp_oddball_load_variant(mp_oddball_t *o, const mp_netgame_t *ng, const mp_variant_t *v, float (*rnd)(void *), void *user) {
    return mp_oddball_load_rules(o, ng, v->ball_type, v->ball_count, v->ball_speed, v->ball_trait_with, v->ball_trait_without, rnd, user);
}

/* ---- scoring (oddball_add_score :440-484) ---- */

static inline int mp_oddball_accumulates(const mp_oddball_t *o) { return o->type != MP_BALL_TERMINATOR; }   /* accumulate_score_by_time */

static inline void mp_oddball_add_score(mp_oddball_t *o, mp_game_t *g, int player) {
    const int t = g->p[player].team;
    g->p[player].score++;
    g->team_score[t]++;
    const int32_t left = g->v.score_to_win - g->team_score[t];
    if (left == 900) mp_oddball_sound(o, g->v.teams ? (t ? MP_ODDBALL_SND_BLUE_30 : MP_ODDBALL_SND_RED_30) : MP_ODDBALL_SND_30_SECONDS);   /* in points mode these never match a 10 point game (parity) */
    if (left == 1800) mp_oddball_sound(o, g->v.teams ? (t ? MP_ODDBALL_SND_BLUE_MINUTE : MP_ODDBALL_SND_RED_MINUTE) : MP_ODDBALL_SND_ONE_MINUTE);
    if (g->team_score[t] >= g->v.score_to_win && !g->over) { g->over = 1; mp_oddball_sound(o, MP_ODDBALL_SND_GAME_OVER); }
}

/* balls a player holds (player_ball_count) */
static inline int mp_oddball_held(const mp_oddball_t *o, int player) {
    int n = 0;
    for (int i = 0; i < o->ball_count; i++) n += o->owner[i] == player;
    return n;
}
/* the trait of a player now (oddball_test_trait :1151-1166): with the ball, or without; a ball put away (stowed) is no owner (:655-678) */
static inline int mp_oddball_trait(const mp_oddball_t *o, int player) {
    const int stowed = player >= 0 && player < MP_MAX_PLAYERS && (o->stowed >> player & 1u);
    return !stowed && mp_oddball_held(o, player) ? o->trait_with_ball : o->trait_without_ball;
}

/* ---- events from the level ---- */

/* Type 0: a player touches the lying ball `ball` (the nearby-item scan and the DC pickup rule are the level's; oddball_weapon_pickup :875-909). A player who holds a ball
 * already cannot take another (no flag-weapon twice). MP_ODDBALL_TAKE: he holds it now. */
static inline int mp_oddball_touch(mp_oddball_t *o, const mp_game_t *g, int player, int ball) {
    if (o->type != MP_BALL_NORMAL || player < 0 || player >= g->count || !g->p[player].alive) return MP_ODDBALL_IGNORE;
    if (ball < 0 || ball >= o->ball_count || !(o->created >> ball & 1) || o->owner[ball] != MP_NONE) return MP_ODDBALL_IGNORE;
    if (mp_oddball_held(o, player)) return MP_ODDBALL_IGNORE;
    o->touched[ball] = 1;
    o->owner[ball] = (int8_t)player;
    o->last_owned[ball] = g->tick;
    return MP_ODDBALL_TAKE;
}

/* A player died at `pos`. killer: the credited player or MP_NONE. Type 0: a held ball drops there (units.c:2839-2851), the 40 s run on. Types 1 / 2: the token passes
 * (oddball_engine_player_killed_player :1041-1134) and the kill may score. Call after mp_player_killed for every death, a suicide too. */
static inline void mp_oddball_player_killed(mp_oddball_t *o, mp_game_t *g, int killer, int dead, const float pos[3]) {
    if (dead < 0 || dead >= g->count) return;
    if (o->type == MP_BALL_NORMAL) {
        for (int i = 0; i < o->ball_count; i++)
            if (o->owner[i] == dead) { o->owner[i] = MP_NONE; dce_memcpy(o->pos[i], pos, sizeof(o->pos[i])); }   /* last_owned stops refreshing */
        return;
    }
    if (killer < 0 || killer >= g->count) killer = MP_NONE;
    const int friendly = killer == MP_NONE || g->p[killer].team == g->p[dead].team;   /* friendly_fire: a team kill or a suicide */
    if (killer != MP_NONE && !friendly) {
        const int terminator = o->type == MP_BALL_TERMINATOR;
        if (mp_oddball_held(o, dead)) {
            o->carrier_kills[killer]++;
            if (terminator && !g->over) mp_oddball_add_score(o, g, killer);
        } else if (mp_oddball_held(o, killer)) {
            o->kills_as_carrier[killer]++;
            if (terminator && !g->over) mp_oddball_add_score(o, g, killer);
        } else {
            int available = 0;   /* ball_available: a ball whose timer ran out and that nobody holds */
            for (int i = 0; i < o->ball_count; i++) available |= mp_oddball_timer(o, i) == 0 && o->owner[i] == MP_NONE;
            if (available) mp_oddball_add_score(o, g, killer);
        }
        if (g->p[killer].alive) {
            int capture = MP_NONE;
            for (int i = 0; i < o->ball_count; i++) {
                if (mp_oddball_timer(o, i) == 0 && capture == MP_NONE && o->owner[i] == MP_NONE) capture = i;
                if (o->owner[i] == dead) { capture = i; break; }   /* the dead player's ball wins the search */
            }
            if (capture != MP_NONE) {
                mp_oddball_message(o, MP_ODDBALL_STR_ALLY_IS_IT, mp_oddball_team_mask(g, g->p[killer].team, killer), killer, 0);   /* the killer himself gets none */
                mp_oddball_message(o, MP_ODDBALL_STR_ENEMY_IS_IT, mp_oddball_all_but(g, killer) & ~mp_oddball_team_mask(g, g->p[killer].team, killer), killer, 0);
                o->owner[capture] = (int8_t)killer;
            }
        }
    }
    for (int i = 0; i < o->ball_count; i++) if (o->owner[i] == dead) o->owner[i] = MP_NONE;   /* a suicide / team kill leaves the ball free */
}

/* ---- per tick (game_engine.c:4928-4955, :8010-8110) ---- */

/* One game tick, before mp_tick: A the ball objects, B every player, D the start call and the spawn timers. pos[i]: the players' unit positions (a held ball is at its
 * holder), spawn positions come from ng. mp_oddball_speed(o, i), o->state[i], o->depower, o->sound[], o->msg[] are this tick's outputs. */
static inline void mp_oddball_tick(mp_oddball_t *o, mp_game_t *g, const mp_netgame_t *ng, const float (*pos)[3], const uint8_t *alive, float (*rnd)(void *), void *user) {
    (void)rnd; (void)user;
    o->depower = 0;
    o->appeared = o->reset = 0;
    if (o->type == MP_BALL_NORMAL) {   /* A: oddball_engine_weapon_update */
        for (int i = 0; i < o->ball_count; i++) {
            if (!(o->created >> i & 1)) continue;
            if (o->owner[i] != MP_NONE) { o->last_owned[i] = g->tick; dce_memcpy(o->pos[i], pos[o->owner[i]], sizeof(o->pos[i])); continue; }
            if (g->tick - o->last_owned[i] > MP_ODDBALL_RESET_TICKS) {
                /* oddball_show_reset's "ball was reset" message (touched balls only) has no text in OpenCE's fallback table: o->reset says which balls it was, the level may skip it */
                if (o->ball_count <= MP_ODDBALL_RESET_SOUND_BALLS) mp_oddball_sound(o, MP_ODDBALL_SND_HILL_MOVE);
                mp_oddball_spawn_pos(o, ng, i, o->pos[i]);   /* reset_ball */
                o->last_owned[i] = g->tick;
                o->touched[i] = 0;
                o->reset |= (uint16_t)(1u << i);
            }
        }
    }
    for (int p = 0; p < g->count; p++) {   /* B: oddball_engine_player_update */
        o->state[p].str = 0;
        const int held = (o->stowed >> p & 1u) ? 0 : mp_oddball_held(o, p);   /* oddball.c:655-678: the owner counts only while the ball is the current weapon */
        if (held > 0) {
            if (o->trait_with_ball != MP_TRAIT_INVISIBLE) o->depower |= (uint8_t)(1u << p);
        }
        if (!g->over && mp_oddball_accumulates(o) && held > 0) {
            for (int k = 0; k < held; k++) {   /* oddball_add_time_with_ball */
                if (o->type == MP_BALL_NORMAL) {
                    o->state[p].str = MP_ODDBALL_STR_PLACE_SCORE;   /* "%s (%d seconds)": the place name, the team's seconds */
                    o->state[p].a = (int16_t)mp_place(g, p, 1);
                    o->state[p].b = (int16_t)(g->team_score[g->p[p].team] / MP_TICKS_PER_SECOND);
                }
                o->time_with_ball[p]++;
                mp_oddball_add_score(o, g, p);
            }
        }
        if (o->type != MP_BALL_NORMAL && held > 0) o->state[p].str = MP_ODDBALL_STR_YOU_ARE_IT;
        if (o->type == MP_BALL_NORMAL && held > 0) {   /* holding the flag-weapon: a countdown sound every 5 s of own score */
            const int32_t s = g->p[p].score;
            if (s > 0 && s % MP_ODDBALL_WARNING_TICKS == 0 && s < g->v.score_to_win) mp_oddball_sound(o, MP_ODDBALL_SND_COUNTDOWN_END);
        }
        (void)alive;
    }
    /* D: oddball_engine_update */
    if (g->tick == MP_ODDBALL_START_TICKS) mp_oddball_sound(o, g->v.teams ? MP_ODDBALL_SND_TEAM_ODDBALL : MP_ODDBALL_SND_ODDBALL);
    for (int i = 0; o->type == MP_BALL_NORMAL && i < o->ball_count; i++) {
        if (o->timer[i] > 0 && --o->timer[i] == 0) {   /* create_the_ball */
            mp_oddball_sound(o, MP_ODDBALL_SND_PLAY_BALL);
            o->created |= (uint16_t)(1u << i);
            o->appeared |= (uint16_t)(1u << i);
            mp_oddball_spawn_pos(o, ng, i, o->pos[i]);
            o->last_owned[i] = g->tick;
            o->touched[i] = 0;
        }
    }
}

/* The nav points (F15.mode9): type 0: ball i's icon at o->pos[i] for everyone but its holder; types 1 / 2: the "it" icon at the holder's position for everyone but him. */
static inline int mp_oddball_nav(const mp_oddball_t *o, int viewer, int ball, const float (*pos)[3], float out[3]) {
    if (ball >= o->ball_count || o->owner[ball] == viewer) return 0;
    if (o->type == MP_BALL_NORMAL) {
        if (!(o->created >> ball & 1)) return 0;
        dce_memcpy(out, o->pos[ball], sizeof(float) * 3);
        return 1;
    }
    if (o->owner[ball] == MP_NONE) return 0;
    dce_memcpy(out, pos[o->owner[ball]], sizeof(float) * 3);
    return 1;
}

#endif
