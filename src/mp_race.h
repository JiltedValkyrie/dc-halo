/* MULTIPLAYER Race / Rally / Team Race / Team Rally rules, OpenCE 1:1: game/game_engine_race.c and the builders of game/game_engine.c:6902-7028. Spec and every
 * line number: docs/archive/multiplayer/MP_MODE_RACE.md. Pure and portable (no KOS, no level.c, no malloc, no printf), host tested by tests/mp_race_test.c
 * (tests/test_mp_engine.py). The level owns the flag markers, the vehicles (type-4 flags; on foot in v1) and the lap line; this header owns the lap state.
 * Score is mirrored: g->team_score[t] = laps of team t (free for all: of the slot), g->p[i].score = laps*33 + flags this lap (teams: the team's laps),
 * g->v.score_to_win = laps to win. DEPARTURE: race_team_can_win_game (a team that cannot win loses) is not ported, offline bots never quit. Race ends the match itself (g->over) on the lap that reaches it, like race_complete_lap's end_game. */
#ifndef MP_RACE_H
#define MP_RACE_H

#include <stdint.h>
#include <sh4zam/shz_sh4zam.h>
#include <string.h>
#include "mp_netgame.h"
#include "mp_presets.h"
#include "dce_mem.h"

#define MP_RACE_MAX_FLAGS 32            /* lap_completed_value is a 32 bit mask (team_index >= 32: ignored) */
#define MP_RACE_FLAG_TRACK 3            /* netgame flag type: race track */
#define MP_RACE_FLAG_VEHICLE 4          /* netgame flag type: race vehicle (the level's) */
#define MP_RACE_FOOT_RADIUS 1.5f        /* player on foot: find_netgame_flag radius, z window 0.6 */
#define MP_RACE_FOOT_Z 0.6f
#define MP_RACE_VEH_RADIUS 2.5f         /* vehicle bounding sphere centre: radius 2.5, any height (z window 0.0) */
#define MP_RACE_LAP_POINTS 33           /* race_player_score: laps * 33 + flags touched this lap */
#define MP_RACE_MAX_SOUNDS 16
#define MP_RACE_MAX_MSGS 24

enum { MP_RACE_NORMAL = 0, MP_RACE_ANY_ORDER = 1, MP_RACE_RALLY = 2 };   /* race_type (1 has no retail builder) */
enum { MP_RACE_TEAM_MIN = 0, MP_RACE_TEAM_MAX, MP_RACE_TEAM_SUM };
enum { MP_RACE_KIND_RACE = 0, MP_RACE_KIND_RALLY, MP_RACE_KIND_TEAM_RACE, MP_RACE_KIND_TEAM_RALLY };

/* matg multiplayer_information sounds, 0-based: the two countdown ones are immediate (played to the local player at once) */
enum { MP_RACE_SND_GAME_OVER = 1, MP_RACE_SND_RACE = 20, MP_RACE_SND_WARTHOG = 23, MP_RACE_SND_COUNTDOWN_TIMER = 26, MP_RACE_SND_TEAM_RACE = 34, MP_RACE_SND_COUNTDOWN_END = 42 };
/* ui\multiplayer_game_text string ids (game_engine_race.c) */
enum {
    MP_RACE_STR_YOU_FLAG = 0xA7, MP_RACE_STR_ALLY_FLAG, MP_RACE_STR_ENEMY_FLAG, MP_RACE_STR_YOU_LAP, MP_RACE_STR_ALLY_LAP, MP_RACE_STR_ENEMY_LAP,
    MP_RACE_STR_BEST_LAP, MP_RACE_STR_PLACE_1_FLAG, MP_RACE_STR_PLACE_N_FLAGS, MP_RACE_STR_PLACE_DONE, MP_RACE_STR_PLACE_LAP,
    MP_RACE_STR_HEADER_LAPS = 25, MP_RACE_STR_HEADER_FLAGS = 178
};

typedef struct { uint8_t str; uint8_t to; int16_t a, b; } mp_race_msg_t;   /* string id, players who see it, lap number / hundredths of a second */

typedef struct {
    uint8_t type, team_scoring, nflags, rally_slot;   /* rally_slot: the flag slot a Rally lap needs now, 0xFF none */
    uint8_t first[MP_MAX_PLAYERS];                    /* first_flag slot per player, 0xFF none */
    uint8_t slot_index[MP_RACE_MAX_FLAGS];            /* netgame flag index of slot s (slots are in unique team_index order) */
    uint32_t done_mask;                               /* lap_completed_value */
    uint32_t bits[MP_MAX_PLAYERS];                    /* lap_bit_vector: flags touched this lap */
    uint16_t laps[MP_MAX_PLAYERS];
    int32_t lap_start[MP_MAX_PLAYERS];                /* multiplayer_special: the tick this lap began */
    int32_t last_lap[MP_MAX_PLAYERS], best_lap[MP_MAX_PLAYERS];   /* ticks, 0 none */
    uint16_t team_laps[MP_MAX_PLAYERS];
    uint8_t nsound, nmsg;                             /* out: ADDed by the touches; the level reads them and calls mp_race_flush */
    uint8_t sound[MP_RACE_MAX_SOUNDS];
    /* out: the players who hear it: OpenCE plays both to the toucher only */
    mp_player_mask_t sound_to[MP_RACE_MAX_SOUNDS];
    mp_race_msg_t msg[MP_RACE_MAX_MSGS];
} mp_race_t;

static inline void mp_variant_race(mp_variant_t *v, int kind) { mp_variant_preset(v, MP_PRESET_RACE + kind); }   /* mp_presets.h: the OpenCE rows */

/* ---- load (race_engine_initialize_for_new_map :1479) ---- */

/* a random track flag other than `old` (new_rally_flag); one flag only: that one */
static inline int mp_race_new_rally(const mp_race_t *r, int old, float (*rnd)(void *), void *user) {
    if (r->nflags == 0) return 0xFF;
    if (r->nflags == 1) return 0;
    for (int tries = 0; tries < 64; tries++) {
        int s = (int)(rnd(user) * r->nflags);
        if (s >= r->nflags) s = r->nflags - 1;
        if (s < 0) s = 0;
        if (s != old) return s;
    }
    return (old + 1) % r->nflags;
}

/* The track flags (type 3) in team_index order (the netgame flag's usage); a duplicate index gets a free one (race_flags_make_unique: ADAPT, the free index
 * is marked used), index >= 32 ignored. Returns the number of flags (0: the map has no track, no lap can ever be made). */
static inline int mp_race_load_rules(mp_race_t *r, const mp_netgame_t *ng, int race_type, int team_scoring, float (*rnd)(void *), void *user) {
    dce_memset(r, 0, sizeof(*r));
    r->type = (uint8_t)race_type;
    r->team_scoring = (uint8_t)team_scoring;
    r->rally_slot = 0xFF;
    dce_memset(r->first, 0xFF, sizeof(r->first));
    uint32_t used = 0;
    int idx[MP_RACE_MAX_FLAGS], src[MP_RACE_MAX_FLAGS];
    int n = 0;
    for (int i = 0; i < ng->h->flags; i++) {   /* the first flag of each index keeps it */
        const mp_netgame_flag_t *f = &ng->flag[i];
        if (f->type != MP_RACE_FLAG_TRACK || f->usage < 0 || f->usage >= MP_RACE_MAX_FLAGS || (used >> f->usage & 1u)) continue;
        used |= 1u << f->usage;
        idx[n] = f->usage; src[n++] = i;
    }
    for (int i = 0; i < ng->h->flags && n < MP_RACE_MAX_FLAGS; i++) {   /* a duplicate: a free index */
        const mp_netgame_flag_t *f = &ng->flag[i];
        if (f->type != MP_RACE_FLAG_TRACK || f->usage < 0 || f->usage >= MP_RACE_MAX_FLAGS) continue;
        int seen = 0;
        for (int j = 0; j < n; j++) seen |= src[j] == i;
        if (seen) continue;
        int free_idx = 0;
        while (free_idx < MP_RACE_MAX_FLAGS && (used >> free_idx & 1u)) free_idx++;
        if (free_idx >= MP_RACE_MAX_FLAGS) break;
        used |= 1u << free_idx;
        idx[n] = free_idx; src[n++] = i;
    }
    for (int a = 1; a < n; a++) {   /* slots in index order */
        const int ki = idx[a], ks = src[a];
        int b = a - 1;
        while (b >= 0 && idx[b] > ki) { idx[b + 1] = idx[b]; src[b + 1] = src[b]; b--; }
        idx[b + 1] = ki; src[b + 1] = ks;
    }
    r->nflags = (uint8_t)n;
    for (int s = 0; s < n; s++) { r->slot_index[s] = (uint8_t)src[s]; r->done_mask |= (s == 31) ? 0x80000000u : (1u << s); }
    if (race_type == MP_RACE_RALLY) r->rally_slot = (uint8_t)mp_race_new_rally(r, 0xFF, rnd, user);
    else if (race_type == MP_RACE_NORMAL) for (int i = 0; i < MP_MAX_PLAYERS; i++) r->first[i] = n ? 0 : 0xFF;
    return n;
}
static inline int mp_race_load_variant(mp_race_t *r, const mp_netgame_t *ng, const mp_variant_t *v, float (*rnd)(void *), void *user) {
    return mp_race_load_rules(r, ng, v->race_type, v->race_team_scoring, rnd, user);
}

/* ---- touch, lap, score (:629-784, :528-599) ---- */

static inline int mp_race_popcount(uint32_t b) { int n = 0; while (b) { n += (int)(b & 1u); b >>= 1; } return n; }

static inline void mp_race_sound(mp_race_t *r, int id, int player) {
    if (r->nsound >= MP_RACE_MAX_SOUNDS)
        return;
    r->sound_to[r->nsound] = (mp_player_mask_t)(1u << player);
    r->sound[r->nsound++] = (uint8_t)id;
}
static inline void mp_race_message(mp_race_t *r, int str, unsigned to, int a, int b) {
    if (to && r->nmsg < MP_RACE_MAX_MSGS) { mp_race_msg_t *m = &r->msg[r->nmsg++]; m->str = (uint8_t)str; m->to = (uint8_t)to; m->a = (int16_t)a; m->b = (int16_t)b; }
}
/* the level reads sound[]/msg[] after the tick, then clears them */
static inline void mp_race_flush(mp_race_t *r) { r->nsound = 0; r->nmsg = 0; }

/* the team a player counts for: his own slot when free for all */
static inline int mp_race_team(const mp_game_t *g, int i) { return g->v.teams ? g->p[i].team : i; }

static inline int mp_race_can_touch(const mp_race_t *r, const mp_game_t *g, int i, int slot) {
    if (slot < 0 || slot >= r->nflags || r->laps[i] >= g->v.score_to_win) return 0;
    if (r->type == MP_RACE_RALLY && slot != r->rally_slot) return 0;
    if (r->bits[i] == r->done_mask) return slot == r->first[i];   /* every flag of this lap touched: only the first (the finish line) counts */
    if (r->bits[i] >> slot & 1u) return 0;
    if (r->type == MP_RACE_NORMAL) {   /* in order: any lower untouched flag blocks */
        const uint32_t lower = (1u << slot) - 1u;
        if ((r->bits[i] & lower) != lower) return 0;
    }
    return 1;
}

static inline unsigned mp_race_mates(const mp_game_t *g, int i) {
    unsigned m = 0;
    for (int j = 0; j < g->count; j++) if (j != i && g->p[j].in_game && g->v.teams && g->p[j].team == g->p[i].team) m |= 1u << j;
    return m;
}
static inline unsigned mp_race_enemies(const mp_game_t *g, int i) {
    unsigned m = 0;
    for (int j = 0; j < g->count; j++) if (j != i && g->p[j].in_game && !(g->v.teams && g->p[j].team == g->p[i].team)) m |= 1u << j;
    return m;
}

static inline void mp_race_complete_lap(mp_race_t *r, mp_game_t *g, int i) {
    const int rally = r->type == MP_RACE_RALLY;
    const int lap_time = g->tick - r->lap_start[i];
    r->bits[i] = 0;
    r->last_lap[i] = lap_time;
    mp_race_sound(r, MP_RACE_SND_COUNTDOWN_END, i);
    const int n = r->laps[i] + 1, secs = lap_time * 10 / 3 > 32767 ? 32767 : lap_time * 10 / 3;   /* hundredths of a second (the "%.2f" argument), capped at 327.67 */
    mp_race_message(r, rally ? MP_RACE_STR_YOU_FLAG : MP_RACE_STR_YOU_LAP, 1u << i, n, secs);
    mp_race_message(r, rally ? MP_RACE_STR_ALLY_FLAG : MP_RACE_STR_ALLY_LAP, mp_race_mates(g, i), n, secs);
    mp_race_message(r, rally ? MP_RACE_STR_ENEMY_FLAG : MP_RACE_STR_ENEMY_LAP, mp_race_enemies(g, i), n, secs);
    if (!rally && (r->best_lap[i] == 0 || lap_time < r->best_lap[i])) {
        r->best_lap[i] = lap_time;
        mp_race_message(r, MP_RACE_STR_BEST_LAP, 1u << i, n, secs);
    }
    r->laps[i]++;
    r->lap_start[i] = g->tick;
    const int t = mp_race_team(g, i);
    int score = 0, have = 0;
    for (int j = 0; j < g->count; j++) {
        if (!g->p[j].in_game || mp_race_team(g, j) != t) continue;
        const int l = r->laps[j];
        if (r->team_scoring == MP_RACE_TEAM_MAX) score = have ? (l > score ? l : score) : l;
        else if (r->team_scoring == MP_RACE_TEAM_SUM) score += l;
        else score = have ? (l < score ? l : score) : l;
        have = 1;
    }
    if (score > r->team_laps[t]) r->team_laps[t] = (uint16_t)score;
    g->team_score[t] = r->team_laps[t];
    if (r->team_laps[t] >= g->v.score_to_win) g->over = 1;   /* end_game */
}

/* race_touch_flag: player i touches flag slot `slot`; 1 when it counted */
static inline int mp_race_touch(mp_race_t *r, mp_game_t *g, int i, int slot, float (*rnd)(void *), void *user) {
    if (!mp_race_can_touch(r, g, i, slot)) return 0;
    mp_race_sound(r, MP_RACE_SND_COUNTDOWN_TIMER, i);
    if (r->first[i] == 0xFF) r->first[i] = (uint8_t)slot;
    if (r->type == MP_RACE_RALLY) {
        mp_race_complete_lap(r, g, i);
        r->rally_slot = (uint8_t)mp_race_new_rally(r, slot, rnd, user);
    } else if (r->bits[i] == r->done_mask) {
        mp_race_complete_lap(r, g, i);
    } else {
        r->bits[i] |= 1u << slot;
    }
    return 1;
}

/* find_netgame_flag for one position: the closest track slot within `radius` (z window `zwin`, 0 any height), or -1 */
static inline int mp_race_find(const mp_race_t *r, const mp_netgame_t *ng, const float pos[3], float radius, float zwin) {
    int best = -1;
    float bd = radius * radius;
    for (int s = 0; s < r->nflags; s++) {
        const mp_netgame_flag_t *f = &ng->flag[r->slot_index[s]];
        const float dx = pos[0] - f->pos[0], dy = pos[1] - f->pos[1], dz = pos[2] - f->pos[2];
        if (zwin > 0.0f && (dz > zwin || dz < -zwin)) continue;
        const float d = shz_mag_sqr3f(dx, dy, dz);   /* distance_squared3d <= radius^2 AND |dz| <= height (game_engine.c:5603-5644) */
        if (d <= bd) { bd = d; best = s; }
    }
    return best;
}

/* The score as race_player_score (:1154) */
static inline void mp_race_mirror(const mp_race_t *r, mp_game_t *g) {
    for (int i = 0; i < g->count; i++) {
        if (!g->p[i].in_game) continue;
        g->p[i].score = g->v.teams ? r->team_laps[mp_race_team(g, i)] : r->laps[i] * MP_RACE_LAP_POINTS + mp_race_popcount(r->bits[i]);
        if (!g->v.teams) g->team_score[i] = r->laps[i];
    }
}

/* Speed catch-up (build_player_speeds :820): a player on foot behind the leader runs faster. Rally counts a third of the laps behind. */
static inline float mp_race_speed(const mp_race_t *r, const mp_game_t *g, int i) {
    int top = 0;
    for (int j = 0; j < g->count; j++) if (g->p[j].in_game && r->laps[j] > top) top = r->laps[j];
    int behind = top - r->laps[i];
    if (r->type == MP_RACE_RALLY) behind /= 3;
    return behind >= 2 ? 1.2f : behind >= 1 ? 1.1f : 1.0f;
}

/* One tick (race_player_update for each player with a unit). pos[i]: the unit's position (a vehicle: its centre); in_vehicle[i]: 1 when he sits in a race
 * vehicle (may be NULL: all on foot). */
static inline void mp_race_tick(mp_race_t *r, mp_game_t *g, const mp_netgame_t *ng, const float (*pos)[3], const uint8_t *alive, const uint8_t *in_vehicle,
                                float (*rnd)(void *), void *user) {
    for (int i = 0; i < g->count && !g->over; i++) {
        if (!g->p[i].in_game || !alive[i]) continue;
        const int veh = in_vehicle && in_vehicle[i];
        const int s = veh ? mp_race_find(r, ng, pos[i], MP_RACE_VEH_RADIUS, 0.0f) : mp_race_find(r, ng, pos[i], MP_RACE_FOOT_RADIUS, MP_RACE_FOOT_Z);
        if (s >= 0) mp_race_touch(r, g, i, s, rnd, user);
    }
    mp_race_mirror(r, g);
}

/* the HUD's lap line: the lap he is on (1..total) */
static inline int mp_race_lap_of(const mp_race_t *r, const mp_game_t *g, int i) {
    const int l = r->laps[i] + 1;
    return l > g->v.score_to_win ? g->v.score_to_win : l;
}

/* the flag slot player i needs next, for a bot's nav goal and the HUD marker (-1: none) */
static inline int mp_race_next_slot(const mp_race_t *r, int i) {
    if (r->type == MP_RACE_RALLY) return r->rally_slot == 0xFF ? -1 : r->rally_slot;
    if (r->bits[i] == r->done_mask) return r->first[i] == 0xFF ? -1 : r->first[i];
    for (int s = 0; s < r->nflags; s++) {
        if (r->bits[i] >> s & 1u) continue;
        return s;   /* in order: the lowest untouched; any order: the same is a valid goal */
    }
    return -1;
}
static inline const float *mp_race_slot_pos(const mp_race_t *r, const mp_netgame_t *ng, int slot) { return ng->flag[r->slot_index[slot]].pos; }

#endif
