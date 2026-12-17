/* MULTIPLAYER Capture the Flag rules (CTF, CTF Pro, Iron CTF; the flag slot table is kept generic for Invasion), OpenCE 1:1: game/game_engine_ctf.c and the
 * variant builders of game/game_engine.c. Spec and every line number: docs/archive/multiplayer/MP_MODE_CTF.md. Pure and portable (no KOS, no level.c, no
 * malloc, no printf), host tested by tests/mp_ctf_test.c (tests/test_mp_engine.py). Wiring (flag object, pickup scan, camo, nav points, bots, menu) is level.c's.
 *
 * The level owns the flag OBJECTS (a model each); this header owns their STATE: where a flag lies, who carries it, whether it is away from home (OpenCE's
 * `handled` bit). The level tells the logic what happened (touch, death) and draws what the logic says (c->pos, c->carrier).
 * Score is mirrored: g->team_score[t] = captures, g->p[i].score = flag_scores, g->v.score_to_win = captures to win. */
#ifndef MP_CTF_H
#define MP_CTF_H

#include <stdint.h>
#include <sh4zam/shz_sh4zam.h>
#include <string.h>
#include "mp_netgame.h"
#include "mp_presets.h"
#include "dce_mem.h"

#define MP_CTF_RETURN_TICKS 510      /* CTF_FLAG_RETURN_TIME (17 s) */
#define MP_CTF_WARNING_TICKS 600     /* CTF_WARNING_SOUND_INTERVAL (20 s) */
#define MP_CTF_FAILURE_TICKS 120     /* ctf_flag_failure_sound: at most one per 120 ticks */
#define MP_CTF_CAPTURE_DIST2 1.0f    /* ctf_position_near_flag: within 1.0 wu (squared) */
#define MP_CTF_MAX_SOUNDS 16
#define MP_CTF_MAX_MSGS 8

enum { MP_CTF_CTF = 0, MP_CTF_PRO, MP_CTF_IRON };
enum { MP_CTF_IGNORE = 0, MP_CTF_TAKE, MP_CTF_RETURN };   /* mp_ctf_touch results: the player carries it now / the flag went home / nothing */

/* matg multiplayer_information sounds, 0-based (game_engine_multiplayer_sounds.c:35-82). flag_failure is not queueable (played at once, to a local player). */
enum {
    MP_CTF_SND_GAME_OVER = 1, MP_CTF_SND_BLUE_HAS_FLAG = 8, MP_CTF_SND_BLUE_RETURNED = 9, MP_CTF_SND_BLUE_SCORE = 10,
    MP_CTF_SND_RED_HAS_FLAG = 11, MP_CTF_SND_RED_RETURNED = 12, MP_CTF_SND_RED_SCORE = 13,
    MP_CTF_SND_START = 22, MP_CTF_SND_FLAG_FAILURE = 28, MP_CTF_SND_BLUE_TEAM_CTF = 37, MP_CTF_SND_RED_TEAM_CTF = 38   /* the single flag game's swap (#542) */
};
/* ui\multiplayer_game_text string ids (game_engine_ctf.c:192-209) */
enum {
    MP_CTF_STR_SCORES = 140, MP_CTF_STR_YOU_SCORED, MP_CTF_STR_ENEMY_SCORED, MP_CTF_STR_ALLY_SCORED, MP_CTF_STR_YOU_RETURNED,
    MP_CTF_STR_ENEMY_HAS_FLAG, MP_CTF_STR_ENEMY_RETURNED, MP_CTF_STR_ALLY_HAS_FLAG, MP_CTF_STR_ALLY_RETURNED,
    MP_CTF_STR_YOUR_FLAG_RETURNED, MP_CTF_STR_ENEMY_FLAG_RETURNED, MP_CTF_STR_TIME_EXPIRED, MP_CTF_STR_OFFENSE, MP_CTF_STR_DEFENSE, MP_CTF_STR_SCORE
};

/* msg.a: the player the line is about (the grabber, the returner) for the flag lines; the scores for the capture lines */
typedef struct { uint8_t str; uint8_t to; int16_t a, b; } mp_ctf_msg_t;   /* string id, bit mask of the players who see it, the two numbers some strings print */

typedef struct {
    uint8_t kind, assault, flag_must_reset, flag_at_home_to_score;
    int16_t slot_flag[2];            /* netgame flag index each slot reads */
    float home[2][3];                /* the slot's position: where flag object t stands and where team t captures */
    /* per flag object t (owner team t) */
    uint8_t handled[2];              /* away from home: touched by an enemy and not reset yet */
    int8_t carrier[2];               /* player, MP_NONE */
    float pos[2][3];                 /* where it lies (home at start; the death position when dropped); the carrier's while carried: the level draws it there */
    int32_t last_owned[2];
    uint8_t warn[2];                 /* team t's flag is taken */
    int32_t warn_ticks[2];
    int32_t next_fail, next_fail_far[MP_MAX_PLAYERS];
    /* out: a player not on this console touched in vain (network match: its console plays the
     * failure sound); flush clears */
    mp_player_mask_t fail_to;
    int8_t carrying[MP_MAX_PLAYERS]; /* the owner team of the flag the player carries, MP_NONE */
    uint16_t flag_scores[MP_MAX_PLAYERS], flag_grabs[MP_MAX_PLAYERS], flag_returns[MP_MAX_PLAYERS];
    /* out: the touch / death calls and mp_ctf_tick ADD to them in OpenCE's order (item scan, player update, engine update); the level reads them after the tick and
     * calls mp_ctf_flush. depower is recomputed by each tick. */
    uint8_t nsound, nmsg;
    /* the carriers whose active camo drops to 0.5 (game_engine_player_depower_active_camo) */
    mp_player_mask_t depower;
    uint8_t sound[MP_CTF_MAX_SOUNDS];
    mp_ctf_msg_t msg[MP_CTF_MAX_MSGS];
} mp_ctf_t;

/* ---- the builders (game_engine.c:6762 CTF, :6627 CTF Pro, :6697 Iron CTF), plus game_variant_options_default ---- */

static inline void mp_variant_ctf(mp_variant_t *v, int kind) { mp_variant_preset(v, kind == MP_CTF_CTF ? MP_PRESET_CTF : kind == MP_CTF_PRO ? MP_PRESET_CTF_PRO : MP_PRESET_IRON_CTF); }   /* mp_presets.h */
static inline int mp_ctf_generic_start_eq(int kind) { return kind == MP_CTF_PRO; }
static inline int mp_ctf_start_sound(void) { return MP_CTF_SND_START; }

/* the level has read this tick's sounds and messages */
static inline void mp_ctf_flush(mp_ctf_t *c) { c->nsound = c->nmsg = c->fail_to = 0; }

static inline void mp_ctf_sound(mp_ctf_t *c, int id) { if (c->nsound < MP_CTF_MAX_SOUNDS) c->sound[c->nsound++] = (uint8_t)id; }
static inline void mp_ctf_message(mp_ctf_t *c, int str, unsigned to, int a, int b) {
    if (to && c->nmsg < MP_CTF_MAX_MSGS) { mp_ctf_msg_t *m = &c->msg[c->nmsg++]; m->str = (uint8_t)str; m->to = (uint8_t)to; m->a = (int16_t)a; m->b = (int16_t)b; }
}

/* bit masks of the match's players: team t, all but p, ... */
static inline unsigned mp_ctf_team_mask(const mp_game_t *g, int team, int except) {
    unsigned m = 0;
    for (int i = 0; i < g->count; i++) if (g->p[i].team == team && i != except) m |= 1u << i;
    return m;
}

/* ---- load (ctf_engine_initialize_for_new_map :451-568) ---- */

/* The flag slots: the first CTF netgame flag of team index t (usage id) is slot t (assault: (t + 1) % 2). 1 when both teams have one; 0: "failed to find one of
 * the ctf flags" (Midship has none: CTF is not offered there). `g` has been begun with mp_variant_ctf. */
static inline int mp_ctf_load(mp_ctf_t *c, const mp_netgame_t *ng, int kind, int assault) {
    dce_memset(c, 0, sizeof(*c));
    c->kind = (uint8_t)kind;
    c->assault = (uint8_t)assault;
    c->flag_must_reset = kind == MP_CTF_IRON;
    c->flag_at_home_to_score = kind == MP_CTF_PRO;
    int ok = 1;
    for (int t = 0; t < 2; t++) {
        int found = -1;
        for (unsigned i = 0; i < ng->h->flags && found < 0; i++)
            if (ng->flag[i].type == MP_FLAG_CTF && ng->flag[i].usage == t) found = (int)i;
        const int slot = assault ? (t + 1) % 2 : t;
        c->slot_flag[slot] = (int16_t)found;
        if (found < 0) { ok = 0; continue; }
        dce_memcpy(c->home[slot], ng->flag[found].pos, sizeof(c->home[slot]));
    }
    for (int t = 0; t < 2; t++) {   /* create_the_flag: object t at slot t, owner t */
        dce_memcpy(c->pos[t], c->home[t], sizeof(c->pos[t]));
        c->carrier[t] = MP_NONE;
    }
    for (int i = 0; i < MP_MAX_PLAYERS; i++) c->carrying[i] = MP_NONE;
    return ok;
}

static inline float mp_ctf_dist2(const float a[3], const float b[3]) {
    const float x = a[0] - b[0], y = a[1] - b[1], z = a[2] - b[2];
    return shz_mag_sqr3f(x, y, z);
}

/* Marks the starts a team may not use: for each start of the CTF type with team index red / blue, normal CTF: farther from its own team's slot flag than from the
 * other's = bad (team index 3, which no player has: never used); assault the opposite. A start of another team index is warned in OpenCE and never used: 3 too.
 * Returns the count marked bad. Call once after mp_match_load_starts (the starts it kept are the CTF ones). */
static inline unsigned mp_ctf_filter_starts(const mp_ctf_t *c, mp_start_t *start, unsigned n) {
    unsigned bad = 0;
    for (unsigned i = 0; i < n; i++) {
        mp_start_t *s = &start[i];
        if (!mp_match_game_type(MP_GT_CTF, 4, s->types)) continue;
        if (s->team != 0 && s->team != 1) { s->team = 3; bad++; continue; }
        const int own = s->team % 2;
        const float d_own = mp_ctf_dist2(s->pos, c->home[own]), d_other = mp_ctf_dist2(s->pos, c->home[1 - own]);
        if (c->assault ? d_own < d_other : d_own > d_other) { s->team = 3; bad++; }
    }
    return bad;
}

/* The same from a (possibly edited) variant: assault, must reset and flag at home are the variant's rows. (single flag is out of v1: ctf_single_flag is kept, not read.) */
static inline int mp_ctf_load_variant(mp_ctf_t *c, const mp_netgame_t *ng, const mp_variant_t *v) {
    const int ok = mp_ctf_load(c, ng, MP_CTF_CTF, v->ctf_assault);
    c->flag_must_reset = v->ctf_must_reset;
    c->flag_at_home_to_score = v->ctf_at_home;
    return ok;
}

/* ---- events ---- */

static inline void mp_ctf_reset_flag(mp_ctf_t *c, int t, int32_t tick) {   /* ctf_reset_flag (:1420-1435) + game_engine_flag_reset */
    c->warn[t] = 0; c->warn_ticks[t] = 0;
    if (c->carrier[t] != MP_NONE) { c->carrying[c->carrier[t]] = MP_NONE; c->carrier[t] = MP_NONE; }
    dce_memcpy(c->pos[t], c->home[t], sizeof(c->pos[t]));
    c->last_owned[t] = tick;
    c->handled[t] = 0;
}

static inline int mp_ctf_local(int player) { return player == 0; }   /* the human is slot 0: the only local player (sounds "for a local player") */

static inline void mp_ctf_failure(mp_ctf_t *c, const mp_game_t *g, int player) {   /* ctf_flag_failure_sound (:1306-1321) */
    if (!mp_ctf_local(player)) {
        if (g->tick > c->next_fail_far[player]) {
            c->fail_to |= (mp_player_mask_t)(1u << player);
            c->next_fail_far[player] = g->tick + MP_CTF_FAILURE_TICKS;
        }
        return;
    }
    if (g->tick > c->next_fail) { mp_ctf_sound(c, MP_CTF_SND_FLAG_FAILURE); c->next_fail = g->tick + MP_CTF_FAILURE_TICKS; }
}

/* A player touches flag object `flag` (the level's nearby-item scan: the unit's sphere reaches the flag; forced autopickup). Returns MP_CTF_TAKE: he carries it now
 * (c->carrying / c->carrier, the level draws it on him), MP_CTF_RETURN: it went home (he does not take it), MP_CTF_IGNORE. ctf_engine_allow_pick_up (:401-423) and
 * ctf_weapon_pickup (:743-804). A dead player, a flag already carried, or a player who carries one already is ignored (H for the last: not traced). */
static inline int mp_ctf_touch(mp_ctf_t *c, mp_game_t *g, int player, int flag) {
    if (player < 0 || player >= g->count || flag < 0 || flag > 1) return MP_CTF_IGNORE;
    if (!g->p[player].alive || c->carrier[flag] != MP_NONE || c->carrying[player] != MP_NONE) return MP_CTF_IGNORE;
    const int can_score = !g->over, team = g->p[player].team;
    if (flag == team) {   /* his own flag */
        if (!c->handled[flag]) return MP_CTF_IGNORE;   /* at home: allow_pick_up is FALSE */
        if (c->flag_must_reset) { mp_ctf_failure(c, g, player); return MP_CTF_IGNORE; }   /* Iron CTF: only the failure sound, the 17 s run on */
        if (!can_score) return MP_CTF_IGNORE;
        c->flag_returns[player]++;
        mp_ctf_message(c, MP_CTF_STR_YOU_RETURNED, 1u << player, player, 0);   /* ctf_show_touch_return */
        mp_ctf_message(c, MP_CTF_STR_ALLY_RETURNED, mp_ctf_team_mask(g, team, player), player, 0);
        mp_ctf_message(c, MP_CTF_STR_ENEMY_RETURNED, mp_ctf_team_mask(g, 1 - team, -1), player, 0);
        mp_ctf_sound(c, team ? MP_CTF_SND_BLUE_RETURNED : MP_CTF_SND_RED_RETURNED);
        mp_ctf_reset_flag(c, flag, g->tick);
        return MP_CTF_RETURN;
    }
    if (!c->handled[flag] && can_score) {   /* the enemy flag, first touch */
        c->flag_grabs[player]++;
        if (!c->assault) { c->warn[flag] = 1; c->warn_ticks[flag] = 0; }
        mp_ctf_message(c, MP_CTF_STR_ALLY_HAS_FLAG, mp_ctf_team_mask(g, team, player), player, 0);   /* ctf_show_grab */
        mp_ctf_message(c, MP_CTF_STR_ENEMY_HAS_FLAG, mp_ctf_team_mask(g, 1 - team, -1), player, 0);
        mp_ctf_sound(c, team ? MP_CTF_SND_BLUE_HAS_FLAG : MP_CTF_SND_RED_HAS_FLAG);
    }
    c->handled[flag] = 1;
    c->carrier[flag] = (int8_t)player;
    c->carrying[player] = (int8_t)flag;
    c->last_owned[flag] = g->tick;
    return MP_CTF_TAKE;
}

/* A player died at `pos` (unit_died: unit_drop_inventory_weapons). A carried flag lies there, still away from home, returnable. */
static inline void mp_ctf_unit_died(mp_ctf_t *c, int player, const float pos[3]) {
    if (player < 0 || player >= MP_MAX_PLAYERS || c->carrying[player] == MP_NONE) return;
    const int f = c->carrying[player];
    c->carrying[player] = MP_NONE;
    c->carrier[f] = MP_NONE;
    dce_memcpy(c->pos[f], pos, sizeof(c->pos[f]));   /* last_owned stops being refreshed: the 17 s run from the last carried tick */
}

/* ---- per tick (game_engine.c:4928-4955, :8010-8110) ---- */

/* One game tick, before mp_tick: A the flag objects (auto return), B every player (capture), C the end and the warning sounds. pos[i] / alive[i]: the units. */
static inline void mp_ctf_tick(mp_ctf_t *c, mp_game_t *g, const float (*pos)[3], const uint8_t *alive) {
    c->depower = 0;
    const int can_score = !g->over;
    for (int t = 0; t < 2; t++) {   /* A: ctf_engine_weapon_update */
        if (c->carrier[t] != MP_NONE) { c->last_owned[t] = g->tick; dce_memcpy(c->pos[t], pos[c->carrier[t]], sizeof(c->pos[t])); continue; }
        if (g->tick - c->last_owned[t] > MP_CTF_RETURN_TICKS) {
            if (c->handled[t]) {   /* ctf_show_untouched_return */
                mp_ctf_sound(c, t ? MP_CTF_SND_BLUE_RETURNED : MP_CTF_SND_RED_RETURNED);
                mp_ctf_message(c, MP_CTF_STR_YOUR_FLAG_RETURNED, mp_ctf_team_mask(g, t, -1), 0, 0);
                mp_ctf_message(c, MP_CTF_STR_ENEMY_FLAG_RETURNED, mp_ctf_team_mask(g, 1 - t, -1), 0, 0);
            }
            mp_ctf_reset_flag(c, t, g->tick);
        }
    }
    for (int i = 0; i < g->count; i++) {   /* B: ctf_engine_player_update */
        const int f = c->carrying[i];
        if (f == MP_NONE) continue;
        c->depower |= (mp_player_mask_t)(1u << i);
        if (!alive[i] || !can_score) continue;
        const int team = g->p[i].team;
        if (mp_ctf_dist2(pos[i], c->home[team]) > MP_CTF_CAPTURE_DIST2) continue;
        const int at_home = c->flag_at_home_to_score ? !c->handled[team] : 1;
        if (!at_home) { mp_ctf_failure(c, g, i); continue; }
        c->flag_scores[i]++;   /* ctf_award_capture */
        g->team_score[team]++;
        g->p[i].score = c->flag_scores[i];
        mp_ctf_message(c, MP_CTF_STR_YOU_SCORED, 1u << i, g->team_score[team], g->team_score[1 - team]);   /* ctf_show_capture */
        mp_ctf_message(c, MP_CTF_STR_ALLY_SCORED, mp_ctf_team_mask(g, team, i), g->team_score[team], g->team_score[1 - team]);
        mp_ctf_message(c, MP_CTF_STR_ENEMY_SCORED, mp_ctf_team_mask(g, 1 - team, -1), g->team_score[1 - team], g->team_score[team]);
        mp_ctf_sound(c, team ? MP_CTF_SND_BLUE_SCORE : MP_CTF_SND_RED_SCORE);
        mp_ctf_reset_flag(c, f, g->tick);   /* ctf_player_drop_flag: the carrier loses it, it is home at once */
    }
    for (int t = 0; t < 2; t++) {   /* C: ctf_engine_update */
        if (g->team_score[t] >= g->v.score_to_win && !g->over) { g->over = 1; mp_ctf_sound(c, MP_CTF_SND_GAME_OVER); }
    }
    for (int t = 0; t < 2; t++) {   /* ctf_sound_update_warning */
        if (!c->warn[t]) continue;
        if (c->warn_ticks[t] > MP_CTF_WARNING_TICKS) { mp_ctf_sound(c, t == 0 ? MP_CTF_SND_BLUE_HAS_FLAG : MP_CTF_SND_RED_HAS_FLAG); c->warn_ticks[t] = 0; }
        c->warn_ticks[t]++;
    }
}

/* The nav points (F15.mode9): flag t's icon is at c->pos[t] for the other team's players except its carrier; the carrier sees the "default" capture icon at his own
 * slot position +0.5 in y. 1 and *out when player i sees flag t's icon. */
static inline int mp_ctf_nav_flag(const mp_ctf_t *c, const mp_game_t *g, int i, int t, float out[3]) {
    if (g->p[i].team == t || c->carrier[t] == i) return 0;
    dce_memcpy(out, c->pos[t], sizeof(float) * 3);
    return 1;
}
static inline int mp_ctf_nav_capture(const mp_ctf_t *c, const mp_game_t *g, int i, float out[3]) {
    if (c->carrying[i] == MP_NONE) return 0;
    dce_memcpy(out, c->home[g->p[i].team], sizeof(float) * 3);
    out[1] += 0.5f;
    return 1;
}

#endif
