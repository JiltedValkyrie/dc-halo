/* FIREFIGHT, the allies: the state of the match's players (the human, up to three Chief bots), who is downed, who revives whom, and what a bot wants to do this frame
 * (docs: <patches>/d2_allies_plan.md). Portable (no KOS), host tested by tests/firefight_allies_test.c. DEPARTURE, not OpenCE: OpenCE has no Firefight, no downed state, no bots.
 * The level owns the actors and the world: it fills the inputs (positions, health, who is crouched), calls ffa_step once a frame, and acts on the answers (spawn the revived body, send a
 * bot to a goal, play the sounds). Slot 1..3 = players 2..4: REEF (Blue), KILN (Red), QUILL (White); array index slot - 1 (src/firefight_bots.h has their names, colours and lines). */
#ifndef DCE_FIREFIGHT_ALLIES_H
#define DCE_FIREFIGHT_ALLIES_H

#include <math.h>
#include <stdint.h>
#include <string.h>
#include <sh4zam/shz_sh4zam.h>
#include "firefight_revive.h"
#include "firefight_players.h"   /* PLAYERS: ffa_bots_for, the HALOFIRE flag helpers (portable, no SH4ZAM) */
#include "firefight_heal.h"   /* the bots and the packs: their walk and their getting out of a seat for one (Halo: DCE DEPARTURE) */
#include "firefight_nogo.h"   /* OUTPOST M2: the arena's no-go cells (ffa_set_nogo) */
#include "firefight_allies_skills.h"   /* OUTPOST O3: ffa_t.skill, all zero = today's bot */
#include "dce_mem.h"

/* the orders (src/firefight_chat_data.h defines the real ones; this is the same layout for a build without that header) */
#if defined(__has_include)
#if __has_include("firefight_chat_data.h")
#include "firefight_chat_data.h"
#endif
#endif
#ifndef FFB_ORDERS_DEFINED
#define FFB_ORDERS_DEFINED 1
enum { FFB_FOLLOW_LOOSE, FFB_FOLLOW_NORMAL, FFB_FOLLOW_TIGHT, FFB_FOLLOW_FAR };
enum { FFB_STANCE_NORMAL, FFB_STANCE_COVER, FFB_STANCE_HOLD, FFB_STANCE_PUSH };
enum { FFB_DRIVE_NONE, FFB_DRIVE_DRIVE, FFB_DRIVE_PICK_UP, FFB_DRIVE_GUNNER, FFB_DRIVE_STOP, FFB_DRIVE_GET_OUT };
typedef struct { uint8_t follow, stance, vehicle; float revive_first_until; } ffb_orders_t;
#endif

#define FFA_BOTS 3
#define FFA_FOLLOW_NORMAL_WU 6.0f /* how far from the player a bot stays, by order FFB_FOLLOW_* (the lead's 6-10 wu; TIGHT 3 and FAR 14 are 83's) */
#define FFA_REVIVE_SAFE_WU 4.0f   /* a bot goes to revive when no enemy is this close to the body, unless revive_first_until is in the future */
#define FFA_BOT_FLEE_HEALTH 0.25f /* ... and gives up when its own health is below this with an enemy within FFA_BOT_FLEE_WU */
#define FFA_BOT_FLEE_WU 3.0f
/* Bot tactics (B1). Halo: DCE DEPARTURE (no Firefight, no bots in OpenCE); the movement is borrowed from the campaign actor: it holds a firing position for a random time and then picks another
 * (ai/action_fight.c:84-93 firing_position_timer, :198-260 actor_active_select_firing_position / combat_position_time bounds), and a hurt one leaves the fight for a position away from the danger
 * (ai/action_flee.c:124,154 flee_firing_position_index). The numbers are HYPOTHESES: OpenCE reads them from the actor tag, a bot has none. */
#define FFA_ENGAGE_WU 30.0f       /* an enemy this near makes the bot fight instead of just follow */
#define FFA_FIGHT_WU 10.0f        /* the range it fights from: it walks to this far from the nearest enemy, no closer than FFA_TOO_CLOSE_WU */
#define FFA_TOO_CLOSE_WU 4.0f
#define FFA_LEASH_EXTRA_WU 12.0f  /* how far past its follow distance a bot may go to the fight (COVER: FFA_COVER_MAX_WU from the player; ATTACK hunts, ffa_bot_hunt) */
/* #342 (11-14: the chat orders do what they say; Halo: DCE DEPARTURE, OpenCE has no squad orders, nothing of OpenCE's changes). COVER ME stays at the player's back; ATTACK goes and searches. */
#define FFA_COVER_FOLLOW_WU 3.5f  /* COVER ME: its point is this far behind the player (his look), the bots 45 degrees apart */
#define FFA_COVER_MAX_WU 6.0f     /* ... never farther from him than this, the hide spots too */
#define FFA_COVER_SLACK_WU 1.5f   /* ... it walks once it is this far off its point */
#define FFA_COVER_ENGAGE_WU 15.0f /* ... and walks to no fight farther than this from him (it still shoots from where it is) */
#define FFA_HUNT_WU 40.0f         /* ATTACK: an enemy within this of the player is hunted */
#define FFA_HUNT_CLOSE_WU 6.0f    /* ... walked to this far off, then gameplay.c move_actor's own chase and fire */
#define FFA_HUNT_SWEEP_WU 6.0f    /* ... none: its last-seen point, then 4 points this far round it (twice as far round the player when none was seen) */
#define FFA_HUNT_LEG_S 5.0f       /* ... a sweep point not reached by then is given up */
#define FFA_HUNT_QUIET_S 10.0f    /* ... no enemy within FFA_HUNT_WU this long: the order is over, it follows */
#define FFA_HUNT_MAX_S 60.0f      /* ... over after this whatever */
enum { FFA_HUNT_IDLE, FFA_HUNT_ON, FFA_HUNT_DONE };
enum { FFA_HUNT_OVER_NONE, FFA_HUNT_OVER_CLEAR, FFA_HUNT_OVER_TIME };
#define FFA_STRAFE_WU 2.5f        /* one sidestep */
#define FFA_REPOS_MIN_S 1.5f      /* a strafe or a crouched stand lasts this to FFA_REPOS_MAX_S */
#define FFA_REPOS_MAX_S 3.5f
#define FFA_STRAFE_MAX_S 4.0f     /* a sidestep that has not arrived by now (a prop in the way) is given up */
#define FFA_RETREAT_HEALTH 0.40f  /* health + shield fraction at which it falls back to the player ... */
#define FFA_RETREAT_RESUME 0.65f  /* ... and goes back to the fight at this (the shield recharges) */
#define FFA_RETREAT_WU 20.0f      /* only with an enemy this near */
#define FFA_PICKUP_HEALTH 0.80f   /* B4: a bot with less health than this fraction goes for a health pack, one with less shield than FFA_PICKUP_SHIELD for a shield pack (her playtest 2: it never did; the packs were not resident beyond 4 wu of the player, FFA_PACK_RESIDENT_WU) ... */
#define FFA_PICKUP_SHIELD 0.50f
#define FFA_PACK_RESIDENT_WU 16.0f   /* health and shield packs stay on the floor this far from the player in FIREFIGHT (gameplay_t.pickup_pack_range) */
#define FFA_PICKUP_NEAR_WU 4.0f   /* ... with no enemy within FFA_PICKUP_CALM_WU, or a pack this near and no enemy within FFA_PICKUP_CLOSE_ENEMY_WU: a grab in the middle of a fight */
#define FFA_PICKUP_CLOSE_ENEMY_WU 6.0f
#define FFA_PICKUP_CALM_WU 15.0f
#define FFA_PICKUP_SEEK_WU 15.0f  /* ... within this of the bot and within the leash of the player */
#define FFA_PICKUP_TAKE_WU 0.7f   /* and takes it this near */
/* The level's eyes (set with ffa_set_env; NULL: the bots steer straight and find no cover, as before). route: the waypoints from a point to another through the map's portals (69's ff_route: n > 0 points in order,
 * 0 the same cluster or the open arena, -1 no route); los: 1 when the segment between two points is clear of the world (level.c coll_trace). */
typedef int (*ffa_route_fn)(void *user, const float from[3], const float to[3], float out[][3], int max);
typedef int (*ffa_los_fn)(void *user, const float from[3], const float to[3]);
#define FFA_PATH_MAX 6
#define FFA_PH_STRAFE 0
#define FFA_PH_STAND 1
#define FFA_PH_ADVANCE 2
#define FFA_PH_HIDE 3
#define FFA_REPATH_S 0.5f         /* a bot asks the route at most this often, and when its goal moved FFA_REPATH_WU */
#define FFA_REPATH_WU 2.0f
#define FFA_WAYPOINT_WU 1.0f      /* a waypoint is reached this near */
typedef struct { float timer; float goal[3]; int8_t side; uint8_t retreat, phase, peek_ok, cover_ok, path_n, path_i; uint16_t count; float peek[3], path[FFA_PATH_MAX][3], path_goal[2], repath; int8_t nogo_side;
                 float hunt_since, hunt_quiet, hunt_leg, hunt_seen[2]; uint8_t hunt, hunt_seen_ok, hunt_sweep, hunt_over; } ffa_tac_t;   /* one bot: the reposition timer, the strafe goal, the side, retreating, strafe (0), crouched stand (1) or walking to the fight (2); OUTPOST M2: the side it goes round a shaft (ff_nogo_steer); #342 ATTACK's hunt (FFA_HUNT_*: the clocks, the last-seen point, the sweep point, the ending the level reads in hunt_over) */
#define FFA_REVIVE_FALLBACK_S 12.0f /* the player has been downed this long (FFV_DOWNED_SECONDS - downed_left) with an enemy still at the body: the picked bot goes anyway (a wave 10 swarm on the corpse) */

enum { FFA_ABSENT, FFA_ALIVE, FFA_DOWNED, FFA_DEAD };   /* a bot's state; the player's is ffa_t.player_state (ALIVE, DOWNED, DEAD) */
enum { FFA_E_BOT_DOWN, FFA_E_BOT_REVIVED, FFA_E_REVIVING, FFA_E_BOT_KILL, FFA_E_FRIENDLY_FIRE, FFA_E_PLAYER_DOWN, FFA_E_PLAYER_REVIVED, FFA_E_PLAYER_DEAD, FFA_E_BOT_DEAD };
/* event(user, kind, slot, arg): slot 1..3 the bot (0 the player); arg: FFA_E_REVIVING the progress, BOT_KILL 1 for a headshot, FRIENDLY_FIRE the damage to the friend */
typedef void (*ffa_event_fn)(void *user, unsigned kind, int slot, float arg);

typedef struct {
    uint8_t state;         /* FFA_* */
    int16_t actor;         /* the gameplay actor slot, -1 none */
    uint8_t crouched;      /* the level sets it: the bot is standing in a circle and crouched (gameplay_actor_t dcrouch DOWN) */
    uint8_t boarding;      /* the level sets it each tick before ffa_frame: the bot is walking to a vehicle seat (ff_veh.board); the foot plans (follow, tactics, packs, route) leave it alone */
    float pos[3];
    float health, shield;  /* 0..100 percent, the level's copy for the HUD and the decisions */
} ffa_bot_t;

typedef struct {
    uint8_t players;       /* 1..4 */
    uint8_t player_state;  /* FFA_ALIVE, FFA_DOWNED, FFA_DEAD */
    uint8_t player_crouched;
    float player_pos[3];
    ffa_bot_t bot[FFA_BOTS];
    ffb_orders_t orders[FFA_BOTS];   /* 83's chat sets them; read-only here */
    ffv_t player_v, bot_v[FFA_BOTS]; /* the downed records (the circle on the ground around each body) */
    uint8_t reviving[FFA_BOTS + 1];  /* who is reviving whom this frame: index 0 the player's body, 1..3 the bots'; the value is the reviver (0 the player, 1..3 a bot), 0xFF nobody */
    ffa_tac_t tac[FFA_BOTS];         /* the bots' tactics (ffa_bot_tactics) */
    ffhl_t heal[FFA_BOTS];           /* the bots and the packs (firefight_heal.h: ffa_bot_pickup on foot, the seat plan in a vehicle) */
    ffa_route_fn route;              /* the level's route through the portals, NULL none (ffa_set_env) */
    const ff_nogo_t *nogo;           /* OUTPOST M2: the arena's no-go cells (firefight_nogo.h; ffa_set_nogo after ffa_init), the bots' picks keep off them; NULL none */
    ffa_los_fn los;                  /* the level's line of sight, NULL none */
    void *env_user;
    ffa_event_fn event;
    void *user;
    ffs_bot_t skill[FFA_BOTS];       /* OUTPOST O3: each slot's skill numbers (ffs_resolve after ffa_init); zero = today's */
    float player_revive_time;        /* OUTPOST O9: the player's revive time factor (MED BAY), 0 = 1 */
    uint8_t regroup[FFA_BOTS];       /* 1: a FOLLOW order is fresh (the chat's FFC_REGROUP_S; the level sets it each tick): no tactics, the bot walks to the player */
    float player_aim[2];             /* #342: the player's look, xy unit (ffa_frame from gameplay_t.player_aim; zero none): COVER ME stands at his back */
} ffa_t;

/* OUTPOST (Halo: DCE DEPARTURE, docs/archive/outpost/OUTPOST.md 3.1): match slot k (bot k + 1) holds a roster bot of the player's team. outpost_team.h ot_apply fills these before a run; NULL / 0 / -1 is today's three companions.
 * Weak, so the header-only users (level.c, the host tests) share one copy and need no definition. ffa_slot_id is the roster row (outpost_save.h numbering, REEF 0), ffa_team_cap the bots the team has (-1: PLAYERS decides). */
#include "firefight_slots.h"
static inline const char *ffa_name(int slot) { static const char *const n[4] = { "YOU", "REEF", "KILN", "QUILL" }; if (slot >= 1 && slot <= 3 && ffa_slot_callsign[slot - 1]) return ffa_slot_callsign[slot - 1]; return slot >= 0 && slot <= 3 ? n[slot] : "?"; }
/* the armour colour, ARGB (the names in the chat use the same) and the RGB 0..1 a change colour takes */
static inline uint32_t ffa_argb(int slot) { static const uint32_t c[4] = { 0xff6b7a3cu, 0xff4f8cffu, 0xffe05050u, 0xfff0f0f0u }; if (slot >= 1 && slot <= 3 && ffa_slot_callsign[slot - 1] && ffa_slot_argb[slot - 1]) return ffa_slot_argb[slot - 1]; return slot >= 0 && slot <= 3 ? c[slot] : 0xffffffffu; }
static inline void ffa_rgb(int slot, float out[3]) { const uint32_t c = ffa_argb(slot); out[0] = (float)((c >> 16) & 0xff) / 255.0f; out[1] = (float)((c >> 8) & 0xff) / 255.0f; out[2] = (float)(c & 0xff) / 255.0f; }

static inline void ffa_event(ffa_t *a, unsigned kind, int slot, float arg) { if (a->event) a->event(a->user, kind, slot, arg); }

static inline void ffa_init(ffa_t *a, unsigned players) {
    ffa_event_fn ev = a->event; void *user = a->user;
    ffa_route_fn route = a->route; ffa_los_fn los = a->los; void *env_user = a->env_user;
    dce_memset(a, 0, sizeof(*a));
    a->event = ev; a->user = user; a->route = route; a->los = los; a->env_user = env_user;
    a->players = (uint8_t)(players < 1 ? 1 : players > 4 ? 4 : players);
    for (unsigned i = 0; i < FFA_BOTS; i++) ffhl_init(&a->heal[i]);
    a->player_state = FFA_ALIVE;
    for (unsigned i = 0; i < FFA_BOTS; i++) { a->bot[i].actor = -1; a->bot[i].state = i < ffa_bots_for(a->players) ? FFA_ALIVE : FFA_ABSENT; a->bot[i].health = a->bot[i].shield = 100.0f; a->orders[i].follow = FFB_FOLLOW_NORMAL; a->orders[i].stance = FFB_STANCE_NORMAL; }
    dce_memset(a->reviving, 0xFF, sizeof(a->reviving));
}

static inline unsigned ffa_alive_bots(const ffa_t *a) { unsigned n = 0; for (unsigned i = 0; i < FFA_BOTS; i++) n += a->bot[i].state == FFA_ALIVE; return n; }
/* The bots that can really come: ALIVE and with an actor (a bot whose row got no actor slot is a ghost, firefight_allies_drive.h ffa_ghost_step). */
static inline unsigned ffa_standing_bots(const ffa_t *a) { unsigned n = 0; for (unsigned i = 0; i < FFA_BOTS; i++) n += a->bot[i].state == FFA_ALIVE && a->bot[i].actor >= 0; return n; }

/* The player died: downed when a friend can still come (a bot is alive), else dead. 1 = downed (the level keeps the run going), 0 = dead (the run ends as before). */
static inline int ffa_player_died(ffa_t *a, const float pos[3]) {
    if (a->player_state != FFA_ALIVE) return a->player_state == FFA_DOWNED;
    if (ffa_alive_bots(a) == 0) { a->player_state = FFA_DEAD; ffa_event(a, FFA_E_PLAYER_DEAD, 0, 0.0f); return 0; }
    a->player_state = FFA_DOWNED;
    ffv_start(&a->player_v, pos);
    ffa_event(a, FFA_E_PLAYER_DOWN, 0, 0.0f);
    return 1;
}

/* A bot died (its corpse stays where it fell): downed when the player or another bot can still come, else dead. */
static inline int ffa_bot_died(ffa_t *a, unsigned slot, const float pos[3]) {
    if (slot < 1 || slot > FFA_BOTS) return 0;
    ffa_bot_t *b = &a->bot[slot - 1];
    if (b->state != FFA_ALIVE) return b->state == FFA_DOWNED;
    dce_memcpy(b->pos, pos, sizeof(b->pos));
    b->crouched = 0;
    unsigned other_bots = 0;
    for (unsigned i = 0; i < FFA_BOTS; i++) other_bots += i + 1 != slot && a->bot[i].state == FFA_ALIVE;
    if (a->player_state != FFA_ALIVE && other_bots == 0) { b->state = FFA_DEAD; ffa_event(a, FFA_E_BOT_DEAD, (int)slot, 0.0f); return 0; }
    b->state = FFA_DOWNED;
    ffv_start(&a->bot_v[slot - 1], pos);
    ffa_event(a, FFA_E_BOT_DOWN, (int)slot, 0.0f);
    return 1;
}

/* Every friend is down or dead: nobody can revive anybody (the player downed or dead, no bot standing): the run is over at once. */
static inline int ffa_all_lost(const ffa_t *a) { return a->player_state != FFA_ALIVE && ffa_standing_bots(a) == 0; }

/* The nearest living bot to a body (the one that goes to revive it); -1 none. unsafe[i]: 1 when bot i must not go (too hurt with an enemy on it). */
static inline int ffa_pick_reviver(const ffa_t *a, const float body[3], const uint8_t unsafe[FFA_BOTS]) {
    int best = -1;
    float bd = 1.0e30f;
    for (int i = 0; i < FFA_BOTS; i++) {
        if (a->bot[i].state != FFA_ALIVE || a->bot[i].actor < 0 || (unsafe && unsafe[i])) continue;   /* an actor-less bot cannot walk */
        float d = shz_vec2_distance_sqr(shz_vec2_init(a->bot[i].pos[0], a->bot[i].pos[1]), shz_vec2_init(body[0], body[1]));
        if (ffs_has(&a->skill[i], FFS_F_REVIVE_BOTS)) d *= 0.25f;   /* O3: a MEDIC heads for the downed first (it counts as half as far) */
        if (d < bd) { bd = d; best = i; }
    }
    return best;
}

/* One frame of dt seconds. The inputs are in the record (positions, crouched flags, player_pos); the outputs: the events fired through the callback and the per-body results (FFV_EV_*).
 * results[0] the player's body, results[1..3] the bots'. A revived body is ALIVE again here (the level respawns the actor / stands the player up); an expired body is DEAD. */
static inline void ffa_step(ffa_t *a, float dt, int results[FFA_BOTS + 1]) {
    for (unsigned i = 0; i <= FFA_BOTS; i++) results[i] = FFV_EV_NONE;
    dce_memset(a->reviving, 0xFF, sizeof(a->reviving));
    for (unsigned body = 0; body <= FFA_BOTS; body++) {
        ffv_t *v = body == 0 ? &a->player_v : &a->bot_v[body - 1];
        const int downed = body == 0 ? a->player_state == FFA_DOWNED : a->bot[body - 1].state == FFA_DOWNED;
        int reviver = 0, crouched = 0, who = 0xFF;
        if (downed) {
            if (body != 0 && a->player_state == FFA_ALIVE && a->player_crouched && ffv_inside(v, a->player_pos)) { reviver = crouched = 1; who = 0; }
            for (unsigned i = 0; i < FFA_BOTS && !reviver; i++)
                if (i + 1 != body && a->bot[i].state == FFA_ALIVE && a->bot[i].crouched && ffv_inside(v, a->bot[i].pos)) { reviver = crouched = 1; who = (int)i + 1; }
            a->reviving[body] = (uint8_t)who;   /* before the event: the callback reads it (who is reviving: 0 the player, 1..3 a bot) */
            if (reviver && v->progress <= 0.0f) ffa_event(a, FFA_E_REVIVING, body == 0 ? 0 : (int)body, 0.0f);
        }
        const float time = who == 0 ? ffs_or(a->player_revive_time, 1.0f) : who >= 1 && who <= FFA_BOTS ? ffs_revive_time(&a->skill[who - 1]) : 1.0f;   /* O3 / O9: MEDIC, MED BAY, affinity T4 */
        const int ev = ffv_step_rate(v, dt, reviver, crouched, 1.0f / time);
        if (!downed) continue;
        if (ev == FFV_EV_REVIVED) {
            results[body] = ev;
            if (body == 0) { a->player_state = FFA_ALIVE; ffa_event(a, FFA_E_PLAYER_REVIVED, 0, 0.0f); }
            else { a->bot[body - 1].state = FFA_ALIVE; ffa_event(a, FFA_E_BOT_REVIVED, (int)body, 0.0f); }
        } else if (ev == FFV_EV_EXPIRED) {
            results[body] = ev;
            if (body == 0) { a->player_state = FFA_DEAD; ffa_event(a, FFA_E_PLAYER_DEAD, 0, 0.0f); }
            else { a->bot[body - 1].state = FFA_DEAD; ffa_event(a, FFA_E_BOT_DEAD, (int)body, 0.0f); }
        }
    }
}

/* ---- what a living bot wants this frame ---- */
enum { FFA_WANT_FOLLOW, FFA_WANT_GO_REVIVE, FFA_WANT_REVIVE, FFA_WANT_HOLD,
       FFA_WANT_ADVANCE, FFA_WANT_STRAFE, FFA_WANT_RETREAT,   /* walk to plan.goal and shoot on the way (B1) */
       FFA_WANT_FIGHT,                                        /* stand and shoot, crouched when plan.cover_crouch */
       FFA_WANT_PICKUP,                                       /* walk to a health or shield pack (B4, ffa_bot_pickup) */
       FFA_WANT_HUNT };                                       /* #342 ATTACK: walk to plan.goal, there no HOLD (gameplay.c chases and shoots) */
typedef struct {
    float pos[3];
    float health_fraction;          /* 0..1 of its own health + shield, each as a percent over 200 (a bot with no shield tops out at 0.5) */
    float fit;                      /* 0..1 of its own health + shield over their maxima (a bot with no shield reaches 1): the tactics use this */
    float enemy_distance;           /* to the nearest living enemy it can see, 1e9 none */
    float enemy_near_body;          /* the nearest living enemy to the downed body, 1e9 none */
    float enemy_pos[3];             /* where that enemy is (xy) */
    float clock;                    /* the director clock, seconds (revive_first_until is on it) */
    float enemy_near_bots[FFA_BOTS];/* O3 MEDIC: the nearest living enemy to each downed bot's body, 1e9 none (read only for a bot with FFS_F_REVIVE_BOTS) */
    int hunt_ok;                    /* #342 ATTACK: 1 = hunt_pos is the living enemy nearest the bot of those within FFA_HUNT_WU of the player (scanned only for an ATTACK bot); 0 none */
    float hunt_pos[3];
} ffa_bot_view_t;
typedef struct {
    int want;                       /* FFA_WANT_* */
    float goal[3];                  /* where to stand (FOLLOW: a point FFA_follow_wu from the player on the bot's side; GO_REVIVE / REVIVE: the body) */
    float follow_wu;                /* the distance the follow order keeps */
    int crouch;                     /* REVIVE: crouch in the circle */
    int cover_crouch;               /* FIGHT: shoot crouched (B1) */
    int at_back;                    /* #342 COVER ME: goal is its point at the player's back, back_yaw the way it watches there */
    float back_yaw;
} ffa_bot_plan_t;

static inline float ffa_follow_wu(unsigned follow) {
    switch (follow) { case FFB_FOLLOW_TIGHT: return 3.0f; case FFB_FOLLOW_LOOSE: return 8.0f; case FFB_FOLLOW_FAR: return 14.0f; default: return FFA_FOLLOW_NORMAL_WU; }
}

/* slot 1..3. reviver_slot: the bot ffa_pick_reviver chose for the player's body (-1 none). The player's body is the only one a bot revives on its own account; a downed bot is the player's to revive. */
static inline void ffa_bot_decide(const ffa_t *a, unsigned slot, const ffa_bot_view_t *in, int reviver_slot, ffa_bot_plan_t *out) {
    const ffb_orders_t *o = &a->orders[slot - 1];
    dce_memset(out, 0, sizeof(*out));
    out->want = FFA_WANT_FOLLOW;
    out->follow_wu = ffa_follow_wu(o->follow);
    dce_memcpy(out->goal, a->player_pos, sizeof(out->goal));
    if (o->stance == FFB_STANCE_COVER) {   /* #342 COVER ME: close, at his back, the bots 45 degrees apart; no look yet: the plain follow */
        out->follow_wu = FFA_COVER_FOLLOW_WU;
        const shz_vec2_t aim = shz_vec2_init(a->player_aim[0], a->player_aim[1]);
        if (shz_vec2_magnitude_sqr(aim) > 0.25f) {
            static const float spread[3] = { 0.0f, 0.7853982f, -0.7853982f };
            out->back_yaw = shz_atan2f(-aim.y, -aim.x) + spread[(slot - 1) % 3u];
            const shz_sincos_t sc = shz_sincosf(out->back_yaw);
            out->goal[0] = a->player_pos[0] + sc.cos * FFA_COVER_FOLLOW_WU; out->goal[1] = a->player_pos[1] + sc.sin * FFA_COVER_FOLLOW_WU;
            out->at_back = 1;
        }
    }
    if (o->stance == FFB_STANCE_HOLD) { out->want = FFA_WANT_HOLD; dce_memcpy(out->goal, in->pos, sizeof(out->goal)); }
    if (a->player_state == FFA_DOWNED && reviver_slot == (int)slot - 1) {
        const int forced = o->revive_first_until > in->clock;
        const int hurt = in->health_fraction < FFA_BOT_FLEE_HEALTH && in->enemy_distance < FFA_BOT_FLEE_WU;
        const float downed_for = FFV_DOWNED_SECONDS - a->player_v.downed_left;   /* the record's own countdown: no second timer */
        if ((in->enemy_near_body >= FFA_REVIVE_SAFE_WU || forced || downed_for >= FFA_REVIVE_FALLBACK_S) && !hurt) {
            dce_memcpy(out->goal, a->player_v.pos, sizeof(out->goal));
            out->want = shz_vec2_distance_sqr(shz_vec2_init(in->pos[0], in->pos[1]), shz_vec2_init(a->player_v.pos[0], a->player_v.pos[1])) <= FFV_RADIUS * FFV_RADIUS * 0.64f ? FFA_WANT_REVIVE : FFA_WANT_GO_REVIVE;   /* inside 0.8 of the radius: stop and crouch */
            out->crouch = out->want == FFA_WANT_REVIVE;
        }
    }
    /* O3 MEDIC: a downed bot's body too (the nearest, safe, not its own), when the bot is free (following, not the player's reviver) and not hurt with an enemy on it */
    if (out->want == FFA_WANT_FOLLOW && ffs_has(&a->skill[slot - 1], FFS_F_REVIVE_BOTS) && !(in->health_fraction < FFA_BOT_FLEE_HEALTH && in->enemy_distance < FFA_BOT_FLEE_WU)) {
        int best = -1;
        float bd = 1.0e30f;
        for (unsigned j = 0; j < FFA_BOTS; j++) {
            if (j + 1 == slot || a->bot[j].state != FFA_DOWNED || in->enemy_near_bots[j] < FFA_REVIVE_SAFE_WU) continue;
            const float d = shz_vec2_distance_sqr(shz_vec2_init(in->pos[0], in->pos[1]), shz_vec2_init(a->bot_v[j].pos[0], a->bot_v[j].pos[1]));
            if (d < bd) { bd = d; best = (int)j; }
        }
        if (best >= 0) {
            dce_memcpy(out->goal, a->bot_v[best].pos, sizeof(out->goal));
            out->want = bd <= FFV_RADIUS * FFV_RADIUS * 0.64f ? FFA_WANT_REVIVE : FFA_WANT_GO_REVIVE;
            out->crouch = out->want == FFA_WANT_REVIVE;
        }
    }
}

/* A repeatable 0..1 from a bot and a count, so the strafe times differ by bot and by turn and the host test sees the same run every time. */
static inline float ffa_hash01(unsigned slot, unsigned n) {
    uint32_t h = (slot * 0x9E3779B1u) ^ (n * 0x85EBCA6Bu);
    h ^= h >> 15; h *= 0x2C1B3C6Du; h ^= h >> 12; h *= 0x297A2D39u; h ^= h >> 15;
    return (float)(h & 0xffffu) / 65535.0f;
}

/* The level's route and line of sight (see the typedefs). Kept across ffa_init. */
static inline void ffa_set_env(ffa_t *a, ffa_route_fn route, ffa_los_fn los, void *user) { a->route = route; a->los = los; a->env_user = user; }
/* OUTPOST M2 (INDEX VAULT: "Fall = death, like the campaign"; Halo: DCE DEPARTURE, the bots are the port's): the arena's no-go cells (NULL: none). Cleared by ffa_init: set it after. */
static inline void ffa_set_nogo(ffa_t *a, const ff_nogo_t *n) { a->nogo = n; }
static inline int ffa_nogo_blocks(const ffa_t *a, const float from[3], float tx, float ty) { return ff_nogo_blocks(a->nogo, from, tx, ty); }
/* A body that died down a kill volume's shaft (ff_nogo_fell) is dead for good: no downed body is left down there for a friend's revive walk (which ignores the no-go cells) to go after. */
static inline int ffa_fell_lost(const ffa_t *a, const float p[3]) { return ff_nogo_fell(a->nogo, p); }
static inline void ffa_bot_lost(ffa_t *a, unsigned slot, const float pos[3]) {
    if (slot < 1 || slot > FFA_BOTS || a->bot[slot - 1].state != FFA_ALIVE) return;
    ffa_bot_t *b = &a->bot[slot - 1];
    dce_memcpy(b->pos, pos, sizeof(b->pos));
    b->crouched = 0;
    b->state = FFA_DEAD;
    ffa_event(a, FFA_E_BOT_DEAD, (int)slot, 0.0f);
}
static inline void ffa_player_lost(ffa_t *a) {
    if (a->player_state != FFA_ALIVE) return;
    a->player_state = FFA_DEAD;
    ffa_event(a, FFA_E_PLAYER_DEAD, 0, 0.0f);
}

/* B3. A spot hidden from the enemy: sampled round the bot at 3 and 5 wu in 8 directions, inside the leash of the player, walkable from the bot in a straight line, and with no line of sight to the enemy at
 * crouch height. The nearest wins. 1 found (out = the spot), 0 none (no los callback, or nothing hides). Up to 32 traces, asked once per hide, not per tick. */
static inline int ffa_find_cover(const ffa_t *a, const float B[3], const float E[3], const shz_vec2_t P, float leash, float out[3]) {
    if (!a->los) return 0;
    static const float dir[8][2] = { { 1.0f, 0.0f }, { 0.70711f, 0.70711f }, { 0.0f, 1.0f }, { -0.70711f, 0.70711f }, { -1.0f, 0.0f }, { -0.70711f, -0.70711f }, { 0.0f, -1.0f }, { 0.70711f, -0.70711f } };
    const float lift = 0.5f;   /* a crouched eye */
    const float from[3] = { B[0], B[1], B[2] + lift }, foe[3] = { E[0], E[1], B[2] + lift };
    for (int ring = 0; ring < 2; ring++) {
        const float r = ring ? 5.0f : 3.0f;
        int best = -1;
        for (int k = 0; k < 8; k++) {
            const float c[3] = { B[0] + dir[k][0] * r, B[1] + dir[k][1] * r, B[2] + lift };
            if (shz_vec2_distance_sqr(shz_vec2_init(c[0], c[1]), P) > leash * leash) continue;
            if (ffa_nogo_blocks(a, B, c[0], c[1])) continue;   /* OUTPOST M2: never a hide spot over a kill volume */
            if (!a->los(a->env_user, from, c)) continue;      /* not reachable in a straight line */
            if (a->los(a->env_user, c, foe)) continue;         /* the enemy sees it */
            best = k;
            break;
        }
        if (best >= 0) { out[0] = B[0] + dir[best][0] * r; out[1] = B[1] + dir[best][1] * r; out[2] = B[2]; return 1; }
    }
    return 0;
}

/* #342 ATTACK (11-14: "goes and searches for enemies", not next to the player; Halo: DCE DEPARTURE, OpenCE has no squad orders). On a plain FOLLOW plan of a PUSH bot: the nearest enemy within
 * FFA_HUNT_WU of the player (ffa_frame's scan: in->hunt_ok / hunt_pos) is walked to FFA_HUNT_CLOSE_WU off, then gameplay.c move_actor chases and shoots it (no HOLD); none: the last-seen point, then 4 sweep points
 * round it (one line of sight each, clear floor, inside the hunt circle). Over (t->hunt_over: the level puts the chat's stance back to NORMAL and logs it) after FFA_HUNT_QUIET_S with no enemy or FFA_HUNT_MAX_S;
 * then the normal stance until a new order. A revive, a pack, a fresh FOLLOW and a hurt bot's retreat keep their plans (0: the normal tactics). Cost: no trace while it sees an enemy, one per sweep point. */
static inline int ffa_bot_hunt(const ffa_t *a, unsigned slot, const ffa_bot_view_t *in, float dt, ffa_tac_t *t, ffa_bot_plan_t *out) {
    if (a->orders[slot - 1].stance != FFB_STANCE_PUSH) { t->hunt = FFA_HUNT_IDLE; t->hunt_over = FFA_HUNT_OVER_NONE; return 0; }
    if (t->hunt == FFA_HUNT_IDLE) { t->hunt = FFA_HUNT_ON; t->hunt_since = t->hunt_quiet = t->hunt_leg = 0.0f; t->hunt_seen_ok = t->hunt_sweep = 0; t->hunt_over = FFA_HUNT_OVER_NONE; }
    if (t->hunt != FFA_HUNT_ON) return 0;
    t->hunt_since += dt;
    if (in->hunt_ok) { t->hunt_seen[0] = in->hunt_pos[0]; t->hunt_seen[1] = in->hunt_pos[1]; t->hunt_seen_ok = 1; t->hunt_quiet = t->hunt_leg = 0.0f; t->hunt_sweep = 0; }
    else t->hunt_quiet += dt;
    if (t->hunt_quiet >= FFA_HUNT_QUIET_S || t->hunt_since >= FFA_HUNT_MAX_S) {
        t->hunt = FFA_HUNT_DONE; t->hunt_over = (uint8_t)(t->hunt_quiet >= FFA_HUNT_QUIET_S ? FFA_HUNT_OVER_CLEAR : FFA_HUNT_OVER_TIME);
        return 0;
    }
    if (out->want != FFA_WANT_FOLLOW || a->regroup[slot - 1] || t->retreat || (in->fit < FFA_RETREAT_HEALTH && in->enemy_distance < FFA_RETREAT_WU)) return 0;
    const shz_vec2_t B = shz_vec2_init(in->pos[0], in->pos[1]);
    shz_vec2_t g = B;
    if (in->hunt_ok) {
        const shz_vec2_t E = shz_vec2_init(in->hunt_pos[0], in->hunt_pos[1]);
        if (shz_vec2_distance_sqr(B, E) > (FFA_HUNT_CLOSE_WU + 1.0f) * (FFA_HUNT_CLOSE_WU + 1.0f)) g = shz_vec2_add(E, shz_vec2_scale(shz_vec2_normalize_safe(shz_vec2_sub(B, E)), FFA_HUNT_CLOSE_WU));
    } else {
        static const float dir[4][2] = { { 1.0f, 0.0f }, { 0.0f, 1.0f }, { -1.0f, 0.0f }, { 0.0f, -1.0f } };
        const shz_vec2_t P = shz_vec2_init(a->player_pos[0], a->player_pos[1]), C = t->hunt_seen_ok ? shz_vec2_init(t->hunt_seen[0], t->hunt_seen[1]) : P;
        const float r = t->hunt_seen_ok ? FFA_HUNT_SWEEP_WU : 2.0f * FFA_HUNT_SWEEP_WU;
        while (t->hunt_sweep <= 4) {   /* 0 the last-seen point, 1..4 round it; the bots start the round at different points */
            if (t->hunt_sweep == 0) {
                if (!t->hunt_seen_ok) { t->hunt_sweep++; continue; }
                g = C;
            } else {
                const unsigned k = (t->hunt_sweep + slot) & 3u;
                g = shz_vec2_add(C, shz_vec2_scale(shz_vec2_init(dir[k][0], dir[k][1]), r));
                if (t->hunt_leg == 0.0f) {   /* a new sweep point: inside the hunt circle, on clear floor, in sight of the centre */
                    const float c3[3] = { C.x, C.y, in->pos[2] + 0.5f }, g3[3] = { g.x, g.y, in->pos[2] + 0.5f };
                    if (shz_vec2_distance_sqr(g, P) > FFA_HUNT_WU * FFA_HUNT_WU || ffa_nogo_blocks(a, c3, g.x, g.y) || (a->los && !a->los(a->env_user, c3, g3))) { t->hunt_sweep++; continue; }
                }
            }
            if (shz_vec2_distance_sqr(B, g) < 1.5f * 1.5f || t->hunt_leg >= FFA_HUNT_LEG_S) { t->hunt_sweep++; t->hunt_leg = 0.0f; continue; }
            t->hunt_leg += dt;
            break;
        }
        if (t->hunt_sweep > 4) g = B;   /* swept: it waits there for the quiet time */
    }
    out->want = FFA_WANT_HUNT; out->goal[0] = g.x; out->goal[1] = g.y; out->goal[2] = in->pos[2];
    return 1;
}

/* B1 + B3. Called by ffa_frame on a plan that is plain FOLLOW; it may turn it into ADVANCE (walk to the fight), STRAFE (a sidestep), FIGHT (stand and shoot, crouched when COVER or in the crouched half of
 * the cycle) or RETREAT (fall back when hurt). The COVER stance peeks and hides: it walks to a hidden spot (ffa_find_cover) and crouches there for the reposition time, then steps back to where it was
 * and shoots (Halo: DCE DEPARTURE; the unit that leaves cover to attack is OpenCE's ai/action_uncover.c, HYPOTHESIS for the timings). A hurt bot hides the same way if it can, else falls back behind the player.
 * Cheap: a handful of 2D vector operations per bot per tick, on the nearest-enemy scan the frame already made. HOLD, the revive plans and a bot with no enemy within FFA_ENGAGE_WU are left alone (FOLLOW:
 * the old behaviour). #342: PUSH (ATTACK) is ffa_bot_hunt's; when the hunt leaves the plan (over, a hurt bot) it fights as NORMAL. COVER keeps within FFA_COVER_MAX_WU of the player and walks to no fight
 * farther than FFA_COVER_ENGAGE_WU from him. */
static inline void ffa_bot_tactics_pick(const ffa_t *a, unsigned slot, const ffa_bot_view_t *in, float dt, ffa_tac_t *t, ffa_bot_plan_t *out) {
    if (ffa_bot_hunt(a, slot, in, dt, t, out)) return;
    const unsigned stance = a->orders[slot - 1].stance == FFB_STANCE_PUSH ? FFB_STANCE_NORMAL : a->orders[slot - 1].stance;
    const int engaged = in->enemy_distance <= FFA_ENGAGE_WU;
    if (out->want != FFA_WANT_FOLLOW || stance == FFB_STANCE_HOLD || !engaged || a->regroup[slot - 1]) { t->retreat = 0; t->timer = 0.0f; t->phase = 0; t->peek_ok = t->cover_ok = 0; return; }
    const shz_vec2_t P = shz_vec2_init(a->player_pos[0], a->player_pos[1]), B = shz_vec2_init(in->pos[0], in->pos[1]), E = shz_vec2_init(in->enemy_pos[0], in->enemy_pos[1]);
    const ffs_bot_t *sk = &a->skill[slot - 1];   /* O3: the skill's ranges (zero: the constants) */
    const float fight_wu = ffs_fight_wu(sk, FFA_FIGHT_WU), close_wu = ffs_too_close_wu(sk, FFA_TOO_CLOSE_WU), strafe_wu = ffs_strafe_wu(sk, FFA_STRAFE_WU);
    const int flank = ffs_has(sk, FFS_F_FLANK);
    const float leash = stance == FFB_STANCE_COVER ? FFA_COVER_MAX_WU : out->follow_wu + ffs_leash_extra_wu(sk, FFA_LEASH_EXTRA_WU);
    if (t->retreat) { if (in->fit >= FFA_RETREAT_RESUME) t->retreat = 0; }
    else if (in->fit < FFA_RETREAT_HEALTH && in->enemy_distance < FFA_RETREAT_WU) {
        t->retreat = 1;
        t->cover_ok = (uint8_t)ffa_find_cover(a, in->pos, in->enemy_pos, P, leash + 6.0f, t->goal);   /* once, as the retreat starts */
    }
    if (t->retreat) {   /* a hidden spot if there is one, else behind the player: the point 2 wu past him from the enemy */
        const shz_vec2_t to_p = shz_vec2_normalize_safe(shz_vec2_sub(P, E)), g = t->cover_ok ? shz_vec2_init(t->goal[0], t->goal[1]) : shz_vec2_add(P, shz_vec2_scale(to_p, 2.0f));
        out->goal[0] = g.x; out->goal[1] = g.y;
        if (shz_vec2_distance_sqr(B, g) < 1.5f * 1.5f) { out->want = FFA_WANT_FIGHT; out->cover_crouch = 1; } else out->want = FFA_WANT_RETREAT;
        return;
    }
    if (shz_vec2_distance_sqr(B, P) > leash * leash) return;   /* too far from the player: plain FOLLOW brings it back */
    const float d = shz_vec2_distance(B, E);
    const shz_vec2_t away = shz_vec2_normalize_safe(shz_vec2_sub(B, E));
    const int cycling = stance == FFB_STANCE_COVER && a->los && t->peek_ok;   /* a hide spot is up to 5 wu off the fight position: the range test has that much more slack */
    const int far_for_cover = stance == FFB_STANCE_COVER && shz_vec2_distance_sqr(E, P) > FFA_COVER_ENGAGE_WU * FFA_COVER_ENGAGE_WU;   /* #342: COVER ME walks to no far fight */
    if ((!far_for_cover && (d > fight_wu + (cycling ? 11.0f : 5.0f) || t->phase == FFA_PH_ADVANCE)) || d < close_wu) {   /* to the fight range: from far, or backing off from too near; keeps going until it is there */
        shz_vec2_t g = shz_vec2_add(E, shz_vec2_scale(away, fight_wu));
        if (shz_vec2_distance(g, P) > leash) g = shz_vec2_add(P, shz_vec2_scale(shz_vec2_normalize_safe(shz_vec2_sub(g, P)), leash));   /* never past the leash */
        if (t->phase == FFA_PH_ADVANCE && ((d <= fight_wu + 1.5f && d >= close_wu + 1.0f) || shz_vec2_distance_sqr(B, g) < 0.6f * 0.6f)) { t->phase = FFA_PH_STAND; t->timer = 0.0f; t->peek_ok = 0; }   /* there (or at the leash) */
        else {
            out->goal[0] = g.x; out->goal[1] = g.y;
            out->want = FFA_WANT_ADVANCE;
            t->phase = FFA_PH_ADVANCE; t->peek_ok = 0;
            return;
        }
    }
    t->timer -= dt;
    if (stance == FFB_STANCE_COVER && a->los) {   /* hide, peek, hide ... */
        if (t->timer <= 0.0f) {
            t->count++;
            t->timer = shz_lerpf(FFA_REPOS_MIN_S, FFA_REPOS_MAX_S, ffa_hash01(slot, t->count));
            if (t->phase == FFA_PH_HIDE) t->phase = FFA_PH_STAND;   /* back out to where it was and shoot */
            else {
                t->peek[0] = in->pos[0]; t->peek[1] = in->pos[1]; t->peek_ok = 1;
                t->phase = ffa_find_cover(a, in->pos, in->enemy_pos, P, leash, t->goal) ? FFA_PH_HIDE : FFA_PH_STAND;
            }
        }
        const float *to = t->phase == FFA_PH_HIDE ? t->goal : t->peek_ok ? t->peek : NULL;
        if (to && shz_vec2_distance_sqr(B, shz_vec2_init(to[0], to[1])) > 0.6f * 0.6f) { out->goal[0] = to[0]; out->goal[1] = to[1]; out->want = FFA_WANT_STRAFE; }
        else { out->want = FFA_WANT_FIGHT; out->cover_crouch = 1; }
        return;
    }
    if (t->timer <= 0.0f || (t->phase == FFA_PH_STRAFE && shz_vec2_distance_sqr(B, shz_vec2_init(t->goal[0], t->goal[1])) < 0.5f * 0.5f)) {   /* the next position: sidestep one way (until it gets there), then a crouched stand, then the other way */
        t->count++;
        t->timer = shz_lerpf(FFA_REPOS_MIN_S, FFA_REPOS_MAX_S, ffa_hash01(slot, t->count));
        t->phase = stance == FFB_STANCE_COVER ? FFA_PH_STAND : (uint8_t)(t->phase == FFA_PH_STRAFE && !flank ? FFA_PH_STAND : FFA_PH_STRAFE);   /* O3 RUNNER: strafe after strafe, the same way round */
        if (t->phase == FFA_PH_STRAFE) {
            t->timer = FFA_STRAFE_MAX_S;
            if (!flank || t->side == 0) t->side = t->side >= 0 ? -1 : 1;
            for (int tries = 0; tries < 2; tries++) {
                const shz_vec2_t perp = shz_vec2_init(-away.y * (float)t->side, away.x * (float)t->side), g = shz_vec2_add(B, shz_vec2_scale(perp, strafe_wu));
                t->goal[0] = g.x; t->goal[1] = g.y;
                if (shz_vec2_distance_sqr(g, P) <= leash * leash) break;
                t->side = (int8_t)-t->side;   /* the leash: the other way */
            }
        }
    }
    if (t->phase == FFA_PH_STRAFE) { out->want = FFA_WANT_STRAFE; out->goal[0] = t->goal[0]; out->goal[1] = t->goal[1]; }
    else { out->want = FFA_WANT_FIGHT; out->cover_crouch = 1; }
}

/* ffa_bot_tactics_pick, then OUTPOST M2's rule: a move (ADVANCE, STRAFE, RETREAT) whose goal or straight line meets a kill volume (ffa_nogo_blocks) is not walked: the bot fights from where it stands,
 * crouched, and a strafe or advance picks again next time (the phase back to the crouched stand). Nothing changes without a kill volume (every free-play arena). */
static inline void ffa_bot_tactics(const ffa_t *a, unsigned slot, const ffa_bot_view_t *in, float dt, ffa_tac_t *t, ffa_bot_plan_t *out) {
    ffa_bot_tactics_pick(a, slot, in, dt, t, out);
    if (!a->nogo || (out->want != FFA_WANT_ADVANCE && out->want != FFA_WANT_STRAFE && out->want != FFA_WANT_RETREAT) || !ffa_nogo_blocks(a, in->pos, out->goal[0], out->goal[1])) return;
    out->want = FFA_WANT_FIGHT; out->cover_crouch = 1;
    if (t->phase == FFA_PH_STRAFE || t->phase == FFA_PH_ADVANCE) { t->phase = FFA_PH_STAND; t->timer = 0.0f; }
}

#endif
