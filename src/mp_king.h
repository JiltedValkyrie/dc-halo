/* MULTIPLAYER King of the Hill rules (King, Crazy King, King Pro, Team King), OpenCE 1:1: game/game_engine_king.c and the variant builders of game/game_engine.c.
 * Spec and every line number: docs/archive/multiplayer/MP_MODE_KING.md. Pure and portable (no KOS, no level.c, no malloc, no printf), host tested by
 * tests/mp_king_test.c (tests/test_mp_engine.py). The wiring (call order, sounds, menu, HUD, bots, the hill boundary) is level.c's, listed at the end.
 *
 * Score is mirrored into mp_game_t so the shared code works unchanged: g->team_score[team] = hill ticks of the team (free for all: the slot), g->p[i].score =
 * time_on_hill (ticks), g->v.score_to_win = minutes * 1800 (ticks). A kill scores nothing (mp_variant_t.mode != MP_MODE_SLAYER: mp_player_killed). */
#ifndef MP_KING_H
#define MP_KING_H

#include <stdint.h>
#include <sh4zam/shz_sh4zam.h>
#include <string.h>
#include "mp_netgame.h"
#include "mp_presets.h"
#include "dce_mem.h"

#define MP_KING_FLAG_HILL 8          /* netgame flag type "hill" (export_netgame.py FLAG_TYPES); usage = the hill id (invader 'usage id' = team_index) */
#define MP_KING_MAX_HILLS 64         /* king.c: more ids is an error */
#define MP_KING_MAX_POINTS 12        /* find_netgame_flags maximum */
#define MP_KING_MOVE_TICKS 1800      /* HILL_MOVE_TIME: 1800 ticks = 60 SECONDS (the 30 s warning is 900 ticks) */
#define MP_KING_CONTROL_TICKS 300    /* HILL_CONTROL_TIME (10 s) */
#define MP_KING_MINUTE_TICKS 1800    /* score_to_win is in minutes; score is in ticks (30 per second) */
#define MP_KING_MAX_SOUNDS 16        /* one tick: at most 8 players x (warning, tick, end) is never reached; the cap drops the rest */

enum { MP_KING_KING = 0, MP_KING_CRAZY, MP_KING_PRO, MP_KING_TEAM };   /* the four builders */

/* matg multiplayer_information sounds, 0-based (game_engine_multiplayer_sounds.c:35-82). hill_move and countdown_timer_end are not queueable (played at once);
 * the others go through the announcer queue (mp_sound_queue_*). */
enum {
    MP_KING_SND_GAME_OVER = 1, MP_KING_SND_ONE_MINUTE = 2, MP_KING_SND_30_SECONDS = 3,
    MP_KING_SND_RED_MINUTE = 4, MP_KING_SND_RED_30 = 5, MP_KING_SND_BLUE_MINUTE = 6, MP_KING_SND_BLUE_30 = 7,
    MP_KING_SND_HILL_MOVE = 30, MP_KING_SND_TEAM_KING = 32, MP_KING_SND_KING = 36,
    MP_KING_SND_CONTESTED = 39, MP_KING_SND_CONTROLLED = 40, MP_KING_SND_COUNTDOWN_END = 42
};
enum { MP_KING_STR_ON_HILL = 0x9B, MP_KING_STR_TIME = 0x9E };   /* ui\multiplayer_game_text ids: "you are on the hill" message, the time column header */
enum { MP_KING_UNCONTROLLED = 0, MP_KING_CONTESTED, MP_KING_CONTROLLED };

typedef struct {
    /* load */
    uint8_t kind, moving, hill_count, point_count;   /* point_count: the current hill's flags (0: none, after find_hill) */
    int16_t hill[MP_KING_MAX_HILLS];                 /* hill ids (usage ids, NOT indexes), first seen order */
    uint8_t hull_count;                              /* 0: no hill (one dimension) */
    float hull[MP_KING_MAX_POINTS][2];               /* convex hull, counter-clockwise, 2D */
    float bottom, top, center[3];
    /* play */
    int16_t hill_id;                                 /* the current hill's id */
    int16_t hill_timer;
    uint8_t state;                                   /* MP_KING_* */
    mp_player_mask_t on_hill;                        /* bit per player, this tick (#544: 16 players in a crossplay build) */
    int8_t controller;                               /* team (free for all: player) holding it; MP_NONE */
    int16_t controlled_count;
    int32_t score_tick[MP_MAX_PLAYERS];              /* the tick of the team's last point: one per tick however many members are inside */
    /* out, cleared by mp_king_tick */
    uint8_t moved, nsound;                           /* hill moves this tick; sounds[0..nsound) */
    uint8_t sound[MP_KING_MAX_SOUNDS];
} mp_king_t;

/* ---- the four builders (game_engine.c:6152 King, :6015 Crazy King, :6497 King Pro, :6528 Team King), plus game_variant_options_default: the rows of mp_presets.h ---- */

static inline void mp_variant_king(mp_variant_t *v, int kind) { mp_variant_preset(v, MP_PRESET_KING + kind); }   /* mp_presets.h: the OpenCE rows */
static inline int mp_king_moving(int kind) { return kind == MP_KING_CRAZY || kind == MP_KING_TEAM; }
static inline int mp_king_generic_start_eq(int kind) { return kind == MP_KING_PRO; }   /* the starting equipment: generic (Pro) or the map's */
/* the menu's SCORE row: minutes (1, 2, 5, 10, 15) -> the variant's score_to_win ticks (pass to mp_match_begin_variant as score_to_win) */
static inline int32_t mp_king_minutes_to_ticks(int minutes) { return (int32_t)minutes * MP_KING_MINUTE_TICKS; }

/* the sound at the start of the game (king.c:362-371) */
static inline int mp_king_start_sound(int kind) { return kind == MP_KING_TEAM ? MP_KING_SND_TEAM_KING : MP_KING_SND_KING; }
static inline int mp_king_start_sound_v(const mp_variant_t *v) { return v->teams ? MP_KING_SND_TEAM_KING : MP_KING_SND_KING; }   /* the variant's own (teams on) */

/* ---- find_hill (game_engine_king.c:929-1009) ---- */

/* 2D convex hull by gift wrapping from the lowest-y point, counter-clockwise (math/geometry.c:711 convex_hull2d). Returns the hull size, 0 when the points
 * are in one dimension (collinear, or all the same). Collinear points on an edge are dropped (the inside test does not care: HYPOTHESIS for which of them
 * OpenCE keeps, not traced). out: room for n points. */
static inline unsigned mp_king_hull(const float (*pt)[2], unsigned n, float (*out)[2]) {
    if (n < 3) return 0;
    unsigned lo = 0;
    for (unsigned i = 1; i < n; i++) if (pt[i][1] < pt[lo][1] || (pt[i][1] == pt[lo][1] && pt[i][0] < pt[lo][0])) lo = i;
    int dim2 = 0;   /* points_dimension2d == 2: some point off the line lo -> first distinct point */
    unsigned first = n;
    for (unsigned i = 0; i < n; i++) if (pt[i][0] != pt[lo][0] || pt[i][1] != pt[lo][1]) { first = i; break; }
    if (first == n) return 0;
    for (unsigned i = 0; i < n && !dim2; i++) {
        const float cr = (pt[first][0] - pt[lo][0]) * (pt[i][1] - pt[lo][1]) - (pt[first][1] - pt[lo][1]) * (pt[i][0] - pt[lo][0]);
        if (cr != 0.0f) dim2 = 1;
    }
    if (!dim2) return 0;
    unsigned count = 0, cur = lo;
    do {
        out[count][0] = pt[cur][0]; out[count][1] = pt[cur][1]; count++;
        unsigned next = cur == 0 ? 1 : 0;
        for (unsigned i = 0; i < n; i++) {
            if (i == cur) continue;
            const float ax = pt[next][0] - pt[cur][0], ay = pt[next][1] - pt[cur][1];
            const float bx = pt[i][0] - pt[cur][0], by = pt[i][1] - pt[cur][1];
            const float cr = ax * by - ay * bx;
            if (cr < 0.0f || (cr == 0.0f && shz_vec2_magnitude_sqr(shz_vec2_init(bx, by)) > shz_vec2_magnitude_sqr(shz_vec2_init(ax, ay)))) next = i;   /* i is right of cur->next, or collinear and farther */
            else if (ax == 0.0f && ay == 0.0f) next = i;
        }
        cur = next;
    } while (cur != lo && count < n);
    return count;
}

/* find_hill for k->hill_id: the first 12 hill flags of the id in tag order; k->point_count / hull / bottom / top / center. point_count 0: the id has no flag. */
static inline void mp_king_find_hill(mp_king_t *k, const mp_netgame_t *ng) {
    float pt[MP_KING_MAX_POINTS][3];
    unsigned n = 0;
    for (unsigned i = 0; i < ng->h->flags && n < MP_KING_MAX_POINTS; i++) {
        const mp_netgame_flag_t *f = &ng->flag[i];
        if (f->type != MP_KING_FLAG_HILL || f->usage != k->hill_id) continue;
        pt[n][0] = f->pos[0]; pt[n][1] = f->pos[1]; pt[n][2] = f->pos[2];
        n++;
    }
    k->point_count = (uint8_t)n;
    k->hull_count = 0;
    if (n == 0) return;
    float xy[MP_KING_MAX_POINTS][2];
    float lo[3], hi[3];
    for (int a = 0; a < 3; a++) lo[a] = hi[a] = pt[0][a];
    for (unsigned i = 0; i < n; i++) {
        for (int a = 0; a < 3; a++) { if (pt[i][a] < lo[a]) lo[a] = pt[i][a]; if (pt[i][a] > hi[a]) hi[a] = pt[i][a]; }
        xy[i][0] = pt[i][0]; xy[i][1] = pt[i][1];
    }
    if (n == 1) {   /* a 2 x 2 wu square around the point (:882-896) */
        const float x = pt[0][0], y = pt[0][1];
        k->hull[0][0] = x - 1.0f; k->hull[0][1] = y - 1.0f;
        k->hull[1][0] = x + 1.0f; k->hull[1][1] = y - 1.0f;
        k->hull[2][0] = x + 1.0f; k->hull[2][1] = y + 1.0f;
        k->hull[3][0] = x - 1.0f; k->hull[3][1] = y + 1.0f;
        k->hull_count = 4;
    } else {
        k->hull_count = (uint8_t)mp_king_hull((const float (*)[2])xy, n, k->hull);
    }
    if (!k->hull_count) { k->point_count = 0; return; }   /* "failed to find hill": no area */
    k->bottom = lo[2] - 0.1f;
    k->top = hi[2] + 0.8f;
    for (int a = 0; a < 3; a++) k->center[a] = (lo[a] + hi[a]) * 0.5f;
}

/* player_inside_hill (:927-957): z in [bottom, top] and every hull edge has the point on its left or on it (geometry.c:883-912). pos: the unit's sphere centre. */
static inline int mp_king_inside(const mp_king_t *k, const float pos[3]) {
    if (!k->hull_count || pos[2] < k->bottom || pos[2] > k->top) return 0;
    for (unsigned i = 0; i < k->hull_count; i++) {
        const float *a = k->hull[i], *b = k->hull[(i + 1) % k->hull_count];
        if ((b[0] - a[0]) * (pos[1] - a[1]) - (b[1] - a[1]) * (pos[0] - a[0]) < 0.0f) return 0;
    }
    return 1;
}

/* ---- load (king_engine_initialize_for_new_map :399-453) ---- */

/* Hills of the map, then hill 0. Returns 1 when hill id 0 has an area (a map without one has no King: the OpenCE assert; 12 baked CE maps have it, Midship
 * has no hill flag). The game `g` must be begun with mp_variant_king(kind) (mp_match_begin_variant). */
static inline int mp_king_load(mp_king_t *k, const mp_netgame_t *ng, int kind) {
    dce_memset(k, 0, sizeof(*k));
    k->kind = (uint8_t)kind;
    k->moving = (uint8_t)mp_king_moving(kind);
    k->controller = MP_NONE;
    for (int i = 0; i < MP_MAX_PLAYERS; i++) k->score_tick[i] = -1;   /* below game_time 0 */
    for (unsigned i = 0; i < ng->h->flags; i++) {
        const mp_netgame_flag_t *f = &ng->flag[i];
        if (f->type != MP_KING_FLAG_HILL) continue;
        unsigned j = 0;
        while (j < k->hill_count && k->hill[j] != f->usage) j++;
        if (j < k->hill_count) continue;
        if (k->hill_count >= MP_KING_MAX_HILLS) break;
        k->hill[k->hill_count++] = f->usage;
    }
    k->hill_id = 0;   /* the start hill is always id 0, also for a moving hill (:440) */
    k->hill_timer = MP_KING_MOVE_TICKS;
    mp_king_find_hill(k, ng);
    return k->point_count != 0;
}

/* The same from a (possibly edited) variant: the moving hill is the variant's row. */
static inline int mp_king_load_variant(mp_king_t *k, const mp_netgame_t *ng, const mp_variant_t *v) {
    const int ok = mp_king_load(k, ng, MP_KING_KING);
    k->moving = v->king_moving;
    return ok;
}

/* ---- per tick ---- */

static inline void mp_king_sound(mp_king_t *k, int id) { if (k->nsound < MP_KING_MAX_SOUNDS) k->sound[k->nsound++] = (uint8_t)id; }

/* find_next_hill (:1070-1090): a random start in the list, the first id from there that differs from the current one; the same id when none differs. */
static inline int16_t mp_king_next_hill(const mp_king_t *k, float (*rnd)(void *), void *user) {
    if (!k->hill_count) return k->hill_id;
    unsigned start = (unsigned)(rnd(user) * (float)k->hill_count);
    if (start >= k->hill_count) start = k->hill_count - 1;
    for (unsigned i = 0; i < k->hill_count; i++) {
        const int16_t id = k->hill[(start + i) % k->hill_count];
        if (id != k->hill_id) return id;
    }
    return k->hill_id;
}

/* king_calculate_hill_state (:959-1068). Only the sounds read it: it never gates scoring. */
static inline void mp_king_hill_state(mp_king_t *k, const mp_game_t *g) {
    int red = 0, blue = 0, total = 0, who = MP_NONE;
    for (int i = 0; i < g->count; i++) {
        if (!(k->on_hill >> i & 1)) continue;
        total++; who = i;
        if (g->p[i].team) blue++; else red++;
    }
    int side = MP_NONE, contested = 0;
    if (g->v.teams) { contested = red && blue; side = red ? 0 : blue ? 1 : MP_NONE; }
    else { contested = total > 1; side = total == 1 ? who : MP_NONE; }
    if (contested) {
        k->state = MP_KING_CONTESTED;
        if (k->controlled_count > MP_KING_CONTROL_TICKS) mp_king_sound(k, MP_KING_SND_CONTESTED);
        k->controlled_count = 0;
        k->controller = MP_NONE;
    } else if (side == MP_NONE) {
        k->state = MP_KING_UNCONTROLLED;
        k->controlled_count = 0;
        k->controller = MP_NONE;
    } else {
        if (k->state == MP_KING_CONTROLLED && k->controller == side) k->controlled_count++;
        else k->controlled_count = 0;
        k->state = MP_KING_CONTROLLED;
        k->controller = (int8_t)side;
    }
    if (k->controlled_count == MP_KING_CONTROL_TICKS) mp_king_sound(k, MP_KING_SND_CONTROLLED);
}

/* One game tick, before mp_tick: king_engine_player_update for every player in slot order, then king_engine_update once (game_engine.c:4928-4955).
 * pos[i]: player i's unit sphere centre (wu); alive[i]: the player has a unit. rnd: 0..1 (the match's random). k->sound[0..nsound) / k->moved are this tick's
 * outputs. Ends the game (g->over) at score_to_win; nothing scores once it is over (game_engine_can_score). */
static inline void mp_king_tick(mp_king_t *k, mp_game_t *g, const mp_netgame_t *ng, const float (*pos)[3], const uint8_t *alive, float (*rnd)(void *), void *user) {
    k->nsound = 0; k->moved = 0;
    const int32_t win = g->v.score_to_win;
    k->on_hill = 0;
    for (int i = 0; i < g->count; i++) {   /* A: king_engine_player_update */
        mp_player_t *p = &g->p[i];
        if (!alive[i] || g->over || !mp_king_inside(k, pos[i])) continue;   /* game_engine_can_score per player (king.c:466): a player earlier in the loop may end the game */
        k->on_hill |= (mp_player_mask_t)(1u << i);
        p->score++;   /* time_on_hill */
        const int t = p->team;
        if (k->score_tick[t] < g->tick) {   /* once per tick per team, however many members are inside */
            g->team_score[t]++;
            k->score_tick[t] = g->tick;
            const int32_t s = g->team_score[t], left = win - s;
            const int tm = g->v.teams;
            if (left == 900) mp_king_sound(k, tm ? (t ? MP_KING_SND_BLUE_30 : MP_KING_SND_RED_30) : MP_KING_SND_30_SECONDS);
            if (left == 1800) mp_king_sound(k, tm ? (t ? MP_KING_SND_BLUE_MINUTE : MP_KING_SND_RED_MINUTE) : MP_KING_SND_ONE_MINUTE);
            if (s > 0 && s % 150 == 0 && s < win) mp_king_sound(k, MP_KING_SND_COUNTDOWN_END);
            if (s >= win) { g->over = 1; mp_king_sound(k, MP_KING_SND_GAME_OVER); }
        }
    }
    /* B: king_engine_update */
    if (!g->over && k->moving && --k->hill_timer == 0) {
        k->hill_timer = MP_KING_MOVE_TICKS;
        unsigned tries = 0;   /* ADAPT: OpenCE repeats until a hill has an area (king.c:795-808); the port stops after MP_KING_MAX_HILLS tries (a map whose other hills have no area ends on the current one) */
        do {
            k->hill_id = mp_king_next_hill(k, rnd, user);
            mp_king_find_hill(k, ng);
            mp_king_sound(k, MP_KING_SND_HILL_MOVE);
            k->moved++;
        } while (!k->point_count && ++tries < MP_KING_MAX_HILLS);
    }
    mp_king_hill_state(k, g);
}

/* The crown nav point: 1 and *out the position for player i when the hill has an area and he is not on it (goal_matches_player :771-778; z + 0.63). */
static inline int mp_king_nav(const mp_king_t *k, int i, float out[3]) {
    if (!k->point_count || (k->on_hill >> i & 1)) return 0;
    out[0] = k->center[0]; out[1] = k->center[1]; out[2] = k->center[2] + 0.63f;
    return 1;
}

/* The score as a time: mp_time_string (mp_engine.h), shared with Oddball. */
static inline void mp_king_time_string(int32_t ticks, char out[8]) { mp_time_string(ticks, out); }

#endif
