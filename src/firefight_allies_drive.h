/* FIREFIGHT, the allies' frame: reads the bots' actors, decides (src/firefight_allies.h), steers them through the campaign's own actor controls (gameplay.c move_actor: a goal walks the unit while it
 * still senses and shoots, GP_AI_HOLD stands and shoots, a target is sensed by gameplay.c itself), and runs the downed records. Host tested against the real gameplay.c by
 * tests/firefight_allies_drive_test.c. DEPARTURE, not OpenCE (no Firefight, no bots); the shooting, the sight, the death and the weapons are the campaign marine's.
 * The level calls ffa_frame once a game tick (or per frame with its dt) after gameplay_update; it acts on the results: a revived bot is respawned, the player stood up, a sound played. */
#ifndef DCE_FIREFIGHT_ALLIES_DRIVE_H
#define DCE_FIREFIGHT_ALLIES_DRIVE_H

#include "gameplay.h"
#include <sh4zam/shz_sh4zam.h>
#include "firefight_allies.h"
#include "dce_mem.h"

#define FFA_SIGHT_WU 30.0f   /* an enemy farther than this does not count for the decisions */
#define FFA_ARRIVE_WU 0.35f

static inline int ffa_enemy_faction(unsigned faction) { return faction == GP_COVENANT || faction == GP_FLOOD || faction == GP_SENTINEL; }

static inline float ffa_dist2d(const float a[3], const float b[3]) { const float dx = a[0] - b[0], dy = a[1] - b[1]; return shz_sqrtf(shz_vec2_magnitude_sqr(shz_vec2_init(dx, dy))); }

/* The nearest living enemy to a point, FFA_SIGHT_WU or 1e9 for none. */
static inline float ffa_nearest_enemy_pos(const gameplay_t *g, const float at[3], float pos[3]) {
    float best = 1.0e9f;
    if (pos) { pos[0] = at[0]; pos[1] = at[1]; pos[2] = at[2]; }
    for (int i = 0; i < GP_MAX_ACTORS; i++) {
        const gameplay_actor_t *e = &g->actors[i];
        if (!e->occupied || e->state == GP_DEAD || !ffa_enemy_faction(e->faction)) continue;
        const float d = ffa_dist2d(e->pos, at);
        if (d < best && d <= FFA_SIGHT_WU) { best = d; if (pos) { pos[0] = e->pos[0]; pos[1] = e->pos[1]; pos[2] = e->pos[2]; } }
    }
    return best;
}
static inline float ffa_nearest_enemy(const gameplay_t *g, const float at[3]) { return ffa_nearest_enemy_pos(g, at, NULL); }
/* #342 ATTACK: the living enemy nearest the bot of those within FFA_HUNT_WU of the player; 1 found (pos), 0 none. One pass over the actor slots, squared distances. */
static inline int ffa_hunt_enemy(const gameplay_t *g, const float player[3], const float bot[3], float pos[3]) {
    float best = 1.0e30f;
    int found = 0;
    for (int i = 0; i < GP_MAX_ACTORS; i++) {
        const gameplay_actor_t *e = &g->actors[i];
        if (!e->occupied || e->state == GP_DEAD || !ffa_enemy_faction(e->faction)) continue;
        const shz_vec2_t E = shz_vec2_init(e->pos[0], e->pos[1]);
        if (shz_vec2_distance_sqr(E, shz_vec2_init(player[0], player[1])) > FFA_HUNT_WU * FFA_HUNT_WU) continue;
        const float d = shz_vec2_distance_sqr(E, shz_vec2_init(bot[0], bot[1]));
        if (d < best) { best = d; found = 1; pos[0] = e->pos[0]; pos[1] = e->pos[1]; pos[2] = e->pos[2]; }
    }
    return found;
}

/* The bot's actor: orders it to a goal on the ground (the unit walks and shoots), or to stand (HOLD: shoots from there), crouched or not. */
static inline void ffa_steer(gameplay_actor_t *b, const ffa_bot_plan_t *plan, const float player[3], float dt) {
    int go = 0;
    float goal[3] = { plan->goal[0], plan->goal[1], b->pos[2] };
    switch (plan->want) {
    case FFA_WANT_FOLLOW: {
        if (plan->at_back) { go = ffa_dist2d(b->pos, plan->goal) > FFA_COVER_SLACK_WU; break; }   /* #342 COVER ME: to its point at his back once it is off it */
        const float d = ffa_dist2d(b->pos, player);
        if (d > plan->follow_wu + 1.0f) {   /* too far: walk to a point on the line to the player, follow_wu * 0.8 short of him */
            const float keep = plan->follow_wu * 0.8f, dx = b->pos[0] - player[0], dy = b->pos[1] - player[1], inv = d > 1.0e-4f ? 1.0f / d : 0.0f;
            goal[0] = player[0] + dx * inv * keep; goal[1] = player[1] + dy * inv * keep;
            go = 1;
        }
        break;
    }
    case FFA_WANT_GO_REVIVE: go = 1; break;
    case FFA_WANT_HUNT: go = ffa_dist2d(b->pos, plan->goal) > 1.0f; break;   /* #342 ATTACK: to the enemy or the sweep point; there no HOLD below, gameplay.c chases and shoots */
    case FFA_WANT_ADVANCE: case FFA_WANT_STRAFE: case FFA_WANT_RETREAT: case FFA_WANT_PICKUP: go = 1; break;   /* B1: the tactics' point, shooting on the way */
    default: break;   /* HOLD, REVIVE: stand */
    }
    b->goal_valid = (uint8_t)go;
    if (go) { b->goal[0] = goal[0]; b->goal[1] = goal[1]; b->goal[2] = goal[2]; }
    /* standing: shoots from where it is; walking: the goal wins; a hunt never holds (chases what it senses) */
    if (go || plan->want == FFA_WANT_HUNT) b->ai_flags &= (uint16_t)~GP_AI_HOLD; else b->ai_flags |= GP_AI_HOLD;
    if (plan->want == FFA_WANT_FOLLOW && plan->at_back && !go && (b->last_seen <= 0.0f || b->target == -2)) {   /* #342 COVER ME, nothing to shoot: it watches his back (gameplay.c face_target turns it to a target) */
        float turn = plan->back_yaw - b->yaw;
        while (turn > 3.14159265f) turn -= 6.2831853f;
        while (turn < -3.14159265f) turn += 6.2831853f;
        const float step = 5.2359878f * dt;   /* gameplay.c GP_TURN_STEP: 300 degrees a second */
        b->yaw += turn > step ? step : turn < -step ? -step : turn;
    }
    if (plan->crouch || plan->cover_crouch) b->dcrouch |= (uint8_t)(GP_DCROUCH_HELD | GP_DCROUCH_DOWN); else b->dcrouch &= (uint8_t)~(GP_DCROUCH_HELD | GP_DCROUCH_DOWN);
}

/* B4 (Halo: DCE DEPARTURE; OpenCE actors take no packs, players.c:4595): the walk to a health or shield pack, by firefight_heal.h ffhl_foot (hardware boot 2026-10-25: the old rule went only with no enemy
 * within 15 wu, so in a wave it almost never did, and it re-decided every frame). The level's packs as ffhl rows; the bot's state in a->heal (committed walk, cooldowns, a walk out of a seat).
 * A FOLLOW or RETREAT plan becomes PICKUP; a revive or a HOLD order neither starts nor keeps a walk (ffhl_foot ends it at once, so a bot out of a seat boards again). Taken at FFHL_TAKE_WU (gameplay_actor_take_pickup); the player's
 * own pickup loop shares the packs: whoever reaches one first. */
static inline void ffa_bot_packs(const gameplay_t *g, ffhl_pack_t packs[GP_MAX_PICKUPS]) {
    for (int k = 0; k < GP_MAX_PICKUPS; k++) {
        const gameplay_pickup_t *p = &g->pickups[k];
        packs[k].pos[0] = p->pos[0]; packs[k].pos[1] = p->pos[1]; packs[k].pos[2] = p->pos[2];
        packs[k].live = p->occupied;
        packs[k].kind = (uint8_t)(p->kind == GP_PICKUP_HEALTH ? FFHL_PACK_HEALTH : p->kind == GP_PICKUP_SHIELD ? FFHL_PACK_SHIELD :
                                  p->kind >= GP_PICKUP_GRENADE && p->kind < GP_PICKUP_GRENADE + GP_GRENADE_TYPES ? FFHL_PACK_GRENADE + (p->kind - GP_PICKUP_GRENADE) : 0);
    }
}
static inline void ffa_heal_bot(const gameplay_actor_t *act, float enemy_d, ffhl_bot_t *hb) {
    hb->pos[0] = act->pos[0]; hb->pos[1] = act->pos[1]; hb->pos[2] = act->pos[2];
    hb->health = act->health; hb->max_body = act->max_body; hb->shield = act->shield; hb->max_shield = act->max_shield; hb->enemy_d = enemy_d;
    hb->grenades = act->grenades; hb->grenade_type = act->grenade_type < GP_GRENADE_TYPES ? act->grenade_type : 0xffu;   /* GP_NO_WEAPON: no grenades to restock */
}
static inline void ffa_bot_pickup(gameplay_t *g, ffa_t *a, unsigned slot, gameplay_actor_t *act, const ffa_bot_view_t *v, ffa_bot_plan_t *plan, float dt) {
    if (slot < 1 || slot > FFA_BOTS) return;
    ffhl_pack_t packs[GP_MAX_PICKUPS];
    ffa_bot_packs(g, packs);
    ffhl_bot_t hb;
    ffa_heal_bot(act, v->enemy_distance, &hb);
    const int can_walk = plan->want == FFA_WANT_FOLLOW || plan->want == FFA_WANT_RETREAT;   /* a HOLD order or a revive neither starts nor keeps a walk (ffhl_foot ends it) */
    const int k = ffhl_foot(&a->heal[slot - 1], &hb, packs, GP_MAX_PICKUPS, a->player_pos, plan->follow_wu + FFA_LEASH_EXTRA_WU, can_walk, dt);
    if (k < 0) return;
    if (ffa_dist2d(g->pickups[k].pos, act->pos) < FFHL_TAKE_WU) { gameplay_actor_take_pickup(g, (int)(act - g->actors), k); return; }
    plan->want = FFA_WANT_PICKUP;
    plan->goal[0] = g->pickups[k].pos[0]; plan->goal[1] = g->pickups[k].pos[1]; plan->goal[2] = g->pickups[k].pos[2];
}

/* The bot that goes to the downed player's body, -1 none (the player is not down, or nobody can). The nearest living bot that is not too hurt with an enemy on it (ffa_pick_reviver); a bot sitting in a vehicle
 * (GP_AI_SEATED, HOGDRV) counts as unsafe while another living bot is on foot and fit, so the ones on the ground go first and a driver is asked to climb out only when nobody else can (src/firefight_hog.h
 * reads the same pick: ffh_bot_t.reviver). Pure: ffa_frame and the vehicle seat plan call it with the same arguments and get the same bot. */
static inline int ffa_reviver(const gameplay_t *g, const ffa_t *a) {
    if (a->player_state != FFA_DOWNED) return -1;
    uint8_t unsafe[FFA_BOTS] = { 0, 0, 0 }, seated[FFA_BOTS] = { 0, 0, 0 };
    int fit_on_foot = 0;
    for (unsigned i = 0; i < FFA_BOTS; i++) {
        const ffa_bot_t *b = &a->bot[i];
        if (b->state != FFA_ALIVE || b->actor < 0 || b->actor >= GP_MAX_ACTORS) continue;
        unsafe[i] = b->health + b->shield < FFA_BOT_FLEE_HEALTH * 200.0f && ffa_nearest_enemy(g, b->pos) < FFA_BOT_FLEE_WU;
        seated[i] = (g->actors[b->actor].ai_flags & GP_AI_SEATED) != 0;
        fit_on_foot |= !unsafe[i] && !seated[i];
    }
    if (fit_on_foot)
        for (unsigned i = 0; i < FFA_BOTS; i++) if (seated[i]) unsafe[i] = 1;
    return ffa_pick_reviver(a, a->player_v.pos, unsafe);
}

/* B3b. The bot's goal through the map: every FFA_REPATH_S (or when the goal moved FFA_REPATH_WU) the level's route is asked from the bot to the goal; the actor walks to the next waypoint, then the next,
 * then the goal. No route callback, 0 (the same cluster / the open arena) or -1 (none): straight at the goal, as before. */
static inline void ffa_route_goal(const ffa_t *a, ffa_tac_t *t, gameplay_actor_t *act, float dt) {
    if (!act->goal_valid || !a->route) { t->path_n = t->path_i = 0; return; }
    t->repath -= dt;
    if (t->repath <= 0.0f || ffa_dist2d(act->goal, (float[3]){ t->path_goal[0], t->path_goal[1], 0.0f }) > FFA_REPATH_WU) {
        const int n = a->route(a->env_user, act->pos, act->goal, t->path, FFA_PATH_MAX);
        t->path_n = (uint8_t)(n > 0 ? (n > FFA_PATH_MAX ? FFA_PATH_MAX : n) : 0);
        t->path_i = 0;
        t->path_goal[0] = act->goal[0]; t->path_goal[1] = act->goal[1];
        t->repath = FFA_REPATH_S;
    }
    while (t->path_i < t->path_n && ffa_dist2d(act->pos, t->path[t->path_i]) < FFA_WAYPOINT_WU) t->path_i++;
    if (t->path_i < t->path_n) { act->goal[0] = t->path[t->path_i][0]; act->goal[1] = t->path[t->path_i][1]; act->goal[2] = act->pos[2]; }
}

/* OUTPOST M2 (INDEX VAULT: "Fall = death, like the campaign"; Halo: DCE DEPARTURE, the bots are the port's). After the plan and the route: every walk the actor will make this tick goes through
 * ff_nogo_steer: its goal (the follow, a route's waypoint, a pack, a tactics point, a revive walk to a body) or, with no goal and no HOLD (PUSH's chase), gameplay.c move_actor's own chase to
 * last_target (it closes on it beyond 4 wu). A goal on the lip is pulled back to clear floor, a line over the shaft becomes a side step round it (the side kept per bot), and only when nothing
 * is clear does the bot stand and shoot (HOLD). Nothing happens without no-go cells (every free-play arena). */
#define FFA_CHASE_WU 4.0f   /* gameplay.c move_actor: a chase closes on last_target beyond this */
static inline void ffa_nogo_walk(const ffa_t *a, ffa_tac_t *t, gameplay_actor_t *act, int to_body) {
    if (!a->nogo) return;
    float goal[2];
    if (act->goal_valid) { goal[0] = act->goal[0]; goal[1] = act->goal[1]; }
    else if (!(act->ai_flags & GP_AI_HOLD) && ffa_dist2d(act->pos, act->last_target) > FFA_CHASE_WU) { goal[0] = act->last_target[0]; goal[1] = act->last_target[1]; }
    else { t->nogo_side = 0; return; }
    const int was_goal = act->goal_valid;
    const int how = ff_nogo_steer(a->nogo, act->pos, goal, to_body && was_goal, &t->nogo_side);
    if (how == FFNG_HOLD) { act->goal_valid = 0; act->ai_flags |= GP_AI_HOLD; return; }
    if (how == FFNG_STRAIGHT && !was_goal && goal[0] == act->last_target[0] && goal[1] == act->last_target[1]) return;   /* the chase is clear: gameplay.c's own */
    act->goal_valid = 1; act->goal[0] = goal[0]; act->goal[1] = goal[1]; act->goal[2] = act->pos[2];
    act->ai_flags &= (uint16_t)~GP_AI_HOLD;
}

/* One tick. results[0..3] as ffa_step. player_alive: the human can be a reviver (not downed, not dead); player_crouched: the crouch control is held. */
static inline void ffa_frame(gameplay_t *g, ffa_t *a, float dt, float clock, int player_crouched, int results[FFA_BOTS + 1]) {
    dce_memcpy(a->player_pos, g->player_pos, sizeof(a->player_pos));
    { const shz_vec2_t aim = shz_vec2_normalize_safe(shz_vec2_init(g->player_aim[0], g->player_aim[1])); a->player_aim[0] = aim.x; a->player_aim[1] = aim.y; }   /* #342 COVER ME */
    a->player_crouched = (uint8_t)(player_crouched && a->player_state == FFA_ALIVE);
    /* the bots' records from their actors */
    for (unsigned i = 0; i < FFA_BOTS; i++) {
        ffa_bot_t *b = &a->bot[i];
        if (b->state == FFA_ABSENT || b->actor < 0 || b->actor >= GP_MAX_ACTORS) continue;
        const gameplay_actor_t *act = &g->actors[b->actor];
        if (b->state == FFA_ALIVE) {
            if (!act->occupied || act->state == GP_DEAD) {
                const float *at = act->occupied ? act->pos : b->pos;
                if (ffa_fell_lost(a, at)) ffa_bot_lost(a, i + 1, at);   /* OUTPOST M2: fell into a kill volume's shaft: dead, no downed body down there for a friend to walk in after */
                else ffa_bot_died(a, i + 1, at);
                continue;
            }
            dce_memcpy(b->pos, act->pos, sizeof(b->pos));
            b->health = act->max_body > 0.0f ? act->health * 100.0f / act->max_body : 100.0f;
            b->shield = act->max_shield > 0.0f ? act->shield * 100.0f / act->max_shield : 0.0f;
            b->crouched = (act->dcrouch & GP_DCROUCH_DOWN) != 0;
        }
    }
    /* the human died this tick */
    if (g->player.dead && a->player_state == FFA_ALIVE) ffa_player_died(a, g->player_pos);
    /* who goes to the player's body, then each living bot's plan */
    const int reviver = ffa_reviver(g, a);
    const float enemy_near_body = a->player_state == FFA_DOWNED ? ffa_nearest_enemy(g, a->player_v.pos) : 1.0e9f;
    float enemy_near_bots[FFA_BOTS];   /* O3 MEDIC: only scanned when a medic is in the squad and a bot is down */
    int medic = 0;
    for (unsigned i = 0; i < FFA_BOTS; i++) medic |= a->bot[i].state == FFA_ALIVE && ffs_has(&a->skill[i], FFS_F_REVIVE_BOTS);
    for (unsigned i = 0; i < FFA_BOTS; i++) enemy_near_bots[i] = medic && a->bot[i].state == FFA_DOWNED ? ffa_nearest_enemy(g, a->bot_v[i].pos) : 1.0e9f;
    for (unsigned i = 0; i < FFA_BOTS; i++) {
        ffa_bot_t *b = &a->bot[i];
        if (b->state != FFA_ALIVE || b->actor < 0) continue;
        gameplay_actor_t *act = &g->actors[b->actor];
        if (act->ai_flags & GP_AI_SEATED) {   /* HOGDRV: a bot in a vehicle seat is the seat's (level.c holds it at the marker, b->pos follows it above); its seat plan is
                                               * src/firefight_hog.h (ffh_assign: a reviver gets out first), so no foot plan fights the seat. FFVEH0 (d2): a crouch held when it
                                               * boarded is dropped, or ffa_step would count it as reviving from the seat when the vehicle stops in a downed body's circle */
            b->crouched = 0;
            act->dcrouch &= (uint8_t)~(GP_DCROUCH_HELD | GP_DCROUCH_DOWN);
            continue;
        }
        if (b->boarding) { b->crouched = 0; continue; }   /* walking to a seat: level.c sets its goal after this frame (9c, playtest 2 item 17), no plan of ours may touch it */
        ffa_bot_view_t view;
        dce_memcpy(view.pos, b->pos, sizeof(view.pos));
        view.health_fraction = (b->health + b->shield) / 200.0f;
        view.fit = act->max_body + act->max_shield > 0.0f ? (act->health + act->shield) / (act->max_body + act->max_shield) : 1.0f;
        view.enemy_distance = ffa_nearest_enemy_pos(g, b->pos, view.enemy_pos);
        view.enemy_near_body = enemy_near_body;
        view.clock = clock;
        dce_memcpy(view.enemy_near_bots, enemy_near_bots, sizeof(view.enemy_near_bots));
        view.hunt_ok = a->orders[i].stance == FFB_STANCE_PUSH && ffa_hunt_enemy(g, a->player_pos, b->pos, view.hunt_pos);   /* #342: only an ATTACK bot scans */
        ffa_bot_plan_t plan;
        ffa_bot_decide(a, i + 1, &view, reviver, &plan);
        ffa_bot_pickup(g, a, i + 1, act, &view, &plan, dt);   /* before the tactics: a pack in the middle of a fight turns the plan into PICKUP, which the tactics then leave alone */
        ffa_bot_tactics(a, i + 1, &view, dt, &a->tac[i], &plan);
        ffa_steer(act, &plan, g->player_pos, dt);
        ffa_route_goal(a, &a->tac[i], act, dt);
        ffa_nogo_walk(a, &a->tac[i], act, plan.want == FFA_WANT_GO_REVIVE);   /* OUTPOST M2: round INDEX VAULT's shaft, never over it */
        b->crouched = (uint8_t)plan.crouch;   /* it is in the circle and held crouched this tick */
    }
    ffa_step(a, dt, results);
    /* a downed bot's actor stays dead (its corpse is the downed body); a revived bot is the level's to respawn */
}

/* A bot that is ALIVE in the record but has no actor: its row was made when all GP_MAX_ACTORS slots were taken (16 live enemies, the other bots, carrier forms, dying bodies).
 * The level asks for its row again every FFA_GHOST_RETRY_S; after FFA_GHOST_DOWN_S without a slot it is downed where it stood (ffa_bot_died), so the chat, the report and
 * the player's revive see a normal down, and ffa_pick_reviver / ffa_all_lost never count it meanwhile. One ffa_ghost_step per bot per frame, after the actor refresh. */
#define FFA_GHOST_RETRY_S 0.5f
#define FFA_GHOST_DOWN_S 2.0f
enum { FFA_GHOST_NONE, FFA_GHOST_RETRY, FFA_GHOST_DOWN };
typedef struct { float lost[FFA_BOTS], retry[FFA_BOTS]; } ffa_ghost_t;
static inline int ffa_ghost_step(ffa_ghost_t *g, const ffa_t *a, unsigned i, float dt) {
    if (i >= FFA_BOTS) return FFA_GHOST_NONE;
    const ffa_bot_t *b = &a->bot[i];
    if (b->state != FFA_ALIVE || b->actor >= 0) { g->lost[i] = g->retry[i] = 0.0f; return FFA_GHOST_NONE; }
    g->lost[i] += dt; g->retry[i] += dt;
    if (g->lost[i] >= FFA_GHOST_DOWN_S) { g->lost[i] = g->retry[i] = 0.0f; return FFA_GHOST_DOWN; }
    if (g->retry[i] >= FFA_GHOST_RETRY_S) { g->retry[i] = 0.0f; return FFA_GHOST_RETRY; }
    return FFA_GHOST_NONE;
}

#endif
