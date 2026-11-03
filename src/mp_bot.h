/* MULTIPLAYER bots: the brain of one bot (what it knows, which state it is in, where it goes, where it aims, when it fires). Pure and portable (no KOS),
 * host tested by tests/mp_bot_test.c (tests/test_mp_engine.py). Plan: docs/archive/multiplayer/MP_PORT_PLAN.md S3 + section 5; tracker F15.
 *
 * DEPARTURE (her ask 2026-11-02; Halo CE retail and OpenCE have no bots). The level owns the bodies (gameplay_actor_t slots), the world rays and the
 * movement; it fills mp_bot_world_t once a frame, calls mp_bot_think for each bot and acts on mp_bot_out_t, as FIREFIGHT does with ffa_step
 * (src/firefight_allies.h). Borrowed from OpenCE where it has a rule:
 *   - radar = the motion sensor rule: a unit shows when it fires or throws a grenade, or moves at |v|^2 >= motion_sensor_velocity_sensitivity, within
 *     motion_sensor_range, height ignored in multiplayer (interface/motion_sensor.c:1011 should_draw_object, :436 the 2D range test; both numbers from
 *     the hud globals tag, interface/hud_definitions.h:111; the bake writes them). A bot knows what the player's motion tracker would show.
 *   - firing positions held for a random time, then another (ai/action_fight.c:84-93 firing_position_timer; the FIREFIGHT bot's FFA_REPOS_* times).
 *   - retreat when hurt, back at a higher mark (ai/action_flee.c:124; FIREFIGHT's FFA_RETREAT_HEALTH / FFA_RETREAT_RESUME).
 * NO DISTANCE CAP (her rule): none of the campaign's gates applies. Sight = field of view + a clear ray, at any distance; firing = the held weapon's range
 * (a sniper rifle: the whole map). The campaign gates a match does NOT use: AI_AWAKE_RANGE (level.c), tick_dormancy (gameplay.c), the flat 18 wu sense()
 * reach with perception off (gameplay.c), GP_SENSE_BUDGET 4 (gameplay.c), FFA_SIGHT_WU / FFA_ENGAGE_WU 30 (firefight_allies_drive.h, firefight_allies.h).
 * Rays: the caller's budget (*rays, shared by the bots of a tick); a bot spends its rays on its current target first; mp_bots_think turns the first
 * bot each tick so no bot starves. Routes: one A* a tick for the whole match (mp_bots_plan_one), at most one a second per bot, at most
 * MP_BOT_PLAN_EXPAND closed nodes (a cut search walks to the node nearest the goal and plans again).
 * Active camouflage (Parity 2026-11-03): EYES never see an enemy whose camouflage is over half on (ai/actor_perception.c:4183, prop->active_camouflage =
 * active_camouflage > 0.5f at :4066: invisible when prop->enemy); the RADAR still shows it moving or firing, because in a game engine the tracker ignores
 * camouflage (interface/motion_sensor.c:1037 visible = game_engine_running() || !camouflaged).
 * Skill numbers (reaction, aim error and its redraw, field of view, retreat marks, strafe hold) are Scholar's, Lead accepted 2026-11-03, all HYPOTHESIS
 * (no OpenCE source: no bots), tuned on her boot against 7 bots. Default skill NORMAL. Aim: the chest on every skill (no head bias). Math: SH4ZAM. */
#ifndef MP_BOT_H
#define MP_BOT_H

#include <stdint.h>
#include <string.h>
#include "sh4zam/shz_sh4zam.h"
#include "mp_engine.h"
#include "mp_nav.h"

#define MP_BOT_ROUTE 48              /* route nodes a bot keeps (a longer route is planned again from where it stops) */
#define MP_BOT_EYE_WU 0.62f          /* eye above the feet (standing camera height, HYPOTHESIS from the cyborg tag) */
#define MP_BOT_MEMORY_TICKS 150      /* a target not sensed for 5 s is forgotten (HYPOTHESIS) */
#define MP_BOT_FIRE_FRESH_TICKS 6    /* fire only at what the eyes saw this recently (radar alone never fires) */
#define MP_BOT_FIRE_COS 0.985f       /* ... and only when the look is within about 10 degrees of the aim point */
#define MP_BOT_SWITCH 0.7f           /* a new target must be this much nearer than the current one */
#define MP_BOT_SPAWN_TICKS 15        /* 0.5 s look around after a spawn (HYPOTHESIS) */
#define MP_BOT_RETREAT_SEEK_WU 12.0f /* a retreat goes to a node this near, the one farthest from the threat */
#define MP_BOT_TOO_CLOSE_WU 4.0f     /* FFA_TOO_CLOSE_WU */
#define MP_BOT_STRAFE_WU 2.5f        /* FFA_STRAFE_WU */
#define MP_BOT_NODE_WU 1.0f          /* a route node counts as reached this near (2D) */
#define MP_BOT_GRENADE_MIN_WU 6.0f   /* grenade throws between these (HYPOTHESIS) */
#define MP_BOT_GRENADE_MAX_WU 18.0f
#define MP_BOT_GRENADE_TICKS 180     /* one throw every 6 s at most (HYPOTHESIS) */
#define MP_BOT_PLAN_TICKS 30         /* a bot plans at most once a second; a failed plan is retried (or the goal given up) after this */
#define MP_BOT_PLAN_EXPAND 256       /* closed-node cap of one A* (Senior 2026-11-03; Junior measures the ms on hardware) */

enum { MP_BOT_SPAWN, MP_BOT_ROAM, MP_BOT_ENGAGE, MP_BOT_RETREAT, MP_BOT_DEAD };
enum { MP_SKILL_EASY, MP_SKILL_NORMAL, MP_SKILL_HEROIC, MP_SKILL_LEGENDARY, MP_SKILL_COUNT };
enum { MP_ITEM_WEAPON, MP_ITEM_POWER, MP_ITEM_HEALTH };

typedef struct {
    int16_t react_ticks, aim_ticks;     /* first shot after a fresh sighting; the aim error is drawn again this often */
    int16_t repos_min, repos_max;       /* a strafe (firing position) is held this many ticks (action_fight.c:84-93 firing_position_timer) */
    float aim_error, fov_cos;           /* radians, either way; half angle of view */
    float retreat_at, retreat_resume;   /* (health + shield) / 2 below retreat_at with a target: retreat; back at retreat_resume (action_flee.c:124) */
} mp_bot_skill_t;

/* Scholar's numbers, Lead accepted 2026-11-03, HYPOTHESIS (no OpenCE source). NORMAL = the FIREFIGHT bot's FFA_RETREAT_* and FFA_REPOS_* values. */
static inline mp_bot_skill_t mp_bot_skill(int skill) {
    mp_bot_skill_t s;
    switch (skill) {
    case MP_SKILL_EASY:      s.react_ticks = 24; s.aim_ticks = 15; s.repos_min = 45; s.repos_max = 105; s.aim_error = 0.140f; s.fov_cos = 0.500f; s.retreat_at = 0.50f; s.retreat_resume = 0.80f; break;   /* 0.8 s, 60 deg */
    case MP_SKILL_HEROIC:    s.react_ticks = 10; s.aim_ticks = 8;  s.repos_min = 30; s.repos_max = 75;  s.aim_error = 0.050f; s.fov_cos = 0.174f; s.retreat_at = 0.30f; s.retreat_resume = 0.55f; break;   /* 0.33 s, 80 */
    case MP_SKILL_LEGENDARY: s.react_ticks = 7;  s.aim_ticks = 6;  s.repos_min = 24; s.repos_max = 60;  s.aim_error = 0.035f; s.fov_cos = 0.000f; s.retreat_at = 0.25f; s.retreat_resume = 0.50f; break;   /* 0.23 s, 90; presses */
    default:                 s.react_ticks = 15; s.aim_ticks = 10; s.repos_min = 45; s.repos_max = 105; s.aim_error = 0.080f; s.fov_cos = 0.342f; s.retreat_at = 0.40f; s.retreat_resume = 0.65f; break;   /* NORMAL: 0.5 s, 70 */
    }
    return s;
}

typedef struct {   /* one player of the match (the human or a bot), by player index */
    float pos[3], vel[3];   /* feet; wu a second */
    int8_t team;            /* mp team; FFA: the player's own index */
    uint8_t alive, firing;  /* firing: trigger held or a grenade throw running (motion_sensor.c:1018) */
    uint8_t camo;           /* active camouflage > 0.5 (actor_perception.c:4066) */
} mp_body_t;

typedef struct { float pos[3]; uint8_t kind, present, value, pad; } mp_item_t;   /* value: how much this bot wants it (0: not at all); the caller weighs it */

typedef struct {
    const mp_body_t *body; int count;
    const mp_item_t *item; int item_count;
    const mp_nav_t *nav;                      /* NULL: steer straight at goals */
    float radar_range, radar_speed2;          /* hud globals motion_sensor_range, motion_sensor_velocity_sensitivity */
    int (*los)(void *user, const float a[3], const float b[3]);   /* 1 when the segment is clear of the world (level: coll_trace) */
    void *user;
    int32_t tick;
} mp_bot_world_t;

typedef struct {   /* the bot's own body, the level's numbers */
    float facing[3];        /* unit look vector */
    float health, shield;   /* 0..1 */
    float range, fight;     /* held weapon: firing range and the range it likes to fight from, wu */
    uint8_t grenades;
} mp_bot_self_t;

typedef struct {
    uint8_t state, skill;
    int8_t self, target;
    uint8_t target_eyes, need_route, route_n, route_i;
    uint8_t route_more, plan_failed;  /* the route stops short of goal_node (cut at MP_BOT_ROUTE or by the expansion cap); the last plan found no route */
    int16_t goal_node, goal_item, skip_item;   /* skip_item: the item whose route failed, passed over until a plan succeeds */
    float goal_pos[3];              /* the goal goal_node was found for (mp_nav_nearest only when it moves) */
    int32_t plan_tick;              /* no plan before this tick */
    float known[3];                 /* the target's last sensed position */
    float aim_err[3];
    float strafe;
    int32_t known_tick, eyes_tick, react_tick, state_tick, repos_tick, grenade_tick;
    uint32_t rng;
    uint16_t route[MP_BOT_ROUTE];
} mp_bot_t;

typedef struct {
    float move_to[3], aim_at[3];
    uint8_t move, aim, fire, grenade;
} mp_bot_out_t;

static inline float mp_bot_rand(mp_bot_t *b) {   /* xorshift32, [0, 1) */
    uint32_t x = b->rng ? b->rng : 0x9e3779b9u;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    b->rng = x;
    return (float)(x >> 8) * (1.0f / 16777216.0f);
}

static inline void mp_bot_init(mp_bot_t *b, int self, int skill, uint32_t seed) {
    memset(b, 0, sizeof(*b));
    b->self = (int8_t)self;
    b->skill = (uint8_t)(skill >= 0 && skill < MP_SKILL_COUNT ? skill : MP_SKILL_NORMAL);
    b->target = MP_NONE;
    b->goal_node = MP_NAV_NONE;
    b->goal_item = -1;
    b->skip_item = -1;
    b->goal_pos[0] = 3.4e38f;
    b->state = MP_BOT_DEAD;
    b->strafe = 1.0f;
    b->rng = seed ? seed : 1u;
}

static inline shz_vec3_t mp_bot_v(const float p[3]) { return shz_vec3_init(p[0], p[1], p[2]); }
static inline shz_vec3_t mp_bot_eye(const float p[3]) { return shz_vec3_init(p[0], p[1], p[2] + MP_BOT_EYE_WU); }

static inline int mp_bot_is_enemy(const mp_bot_world_t *w, const mp_bot_t *b, int j) {
    return j >= 0 && j < w->count && j != b->self && w->body[j].alive && w->body[j].team != w->body[b->self].team;
}

/* Radar: what the motion tracker shows (motion_sensor.c:1011, :436); camouflage does not hide it in a game engine (:1036). */
static inline int mp_bot_on_radar(const mp_bot_world_t *w, const float me[3], const mp_body_t *e) {
    const float dx = e->pos[0] - me[0], dy = e->pos[1] - me[1];
    if (shz_vec2_magnitude_sqr(shz_vec2_init(dx, dy)) > w->radar_range * w->radar_range) return 0;
    return e->firing || shz_vec3_magnitude_sqr(mp_bot_v(e->vel)) >= w->radar_speed2;
}

/* Eyes: field of view and one ray, any distance. Spends one ray from *rays when the enemy is in view. */
static inline int mp_bot_sees(const mp_bot_world_t *w, const mp_bot_t *b, const mp_bot_self_t *s, int j, int *rays) {
    if (!w->los || *rays <= 0 || w->body[j].camo) return 0;   /* camouflaged enemy: invisible (actor_perception.c:4183) */
    const shz_vec3_t a = mp_bot_eye(w->body[b->self].pos), e = mp_bot_eye(w->body[j].pos);
    const shz_vec3_t d = shz_vec3_sub(e, a);
    const float len = shz_vec3_magnitude(d);
    if (len > 1.0f && shz_vec3_dot(d, mp_bot_v(s->facing)) < mp_bot_skill(b->skill).fov_cos * len) return 0;
    (*rays)--;
    const float pa[3] = { a.x, a.y, a.z }, pe[3] = { e.x, e.y, e.z };
    return w->los(w->user, pa, pe) != 0;
}

/* What the bot knows this tick: keeps or switches its target. */
static inline void mp_bot_sense(mp_bot_t *b, const mp_bot_world_t *w, const mp_bot_self_t *s, int *rays) {
    const float *me = w->body[b->self].pos;
    int best = MP_NONE, best_eyes = 0;
    float best_d = 3.4e38f, cur_d = 3.4e38f;
    int cur_sensed = 0, cur_eyes = 0;
    for (int pass = 0; pass < 2; pass++)   /* the current target first: it gets the rays */
        for (int j = 0; j < w->count; j++) {
            if ((pass == 0) != (j == b->target) || !mp_bot_is_enemy(w, b, j)) continue;
            const int eyes = mp_bot_sees(w, b, s, j, rays);
            if (!eyes && !mp_bot_on_radar(w, me, &w->body[j])) continue;
            const float d = shz_vec3_distance(mp_bot_v(me), mp_bot_v(w->body[j].pos)) + (eyes ? 0.0f : 1.0e6f);   /* seen beats heard */
            if (j == b->target) { cur_sensed = 1; cur_eyes = eyes; cur_d = d; }
            if (d < best_d) { best_d = d; best = j; best_eyes = eyes; }
        }
    const int fresh_target = b->target == MP_NONE || !mp_bot_is_enemy(w, b, b->target) || w->tick - b->known_tick > MP_BOT_MEMORY_TICKS;
    int pick = MP_NONE, eyes = 0;
    if (cur_sensed && !(best != b->target && best_d < cur_d * MP_BOT_SWITCH)) { pick = b->target; eyes = cur_eyes; }
    else if (best != MP_NONE) { pick = best; eyes = best_eyes; }
    if (pick == MP_NONE) {
        if (fresh_target) b->target = MP_NONE;   /* forgotten (or dead): nothing known */
        return;
    }
    const int changed = pick != b->target || fresh_target;
    if (eyes && (changed || w->tick - b->eyes_tick > MP_BOT_MEMORY_TICKS)) b->react_tick = w->tick + mp_bot_skill(b->skill).react_ticks;
    else if (changed) b->react_tick = INT32_MAX;   /* heard only: no shot until the eyes find it */
    if (changed && !eyes) b->eyes_tick = w->tick - MP_BOT_MEMORY_TICKS - 1;
    b->target = (int8_t)pick;
    memcpy(b->known, w->body[pick].pos, sizeof(b->known));
    b->known_tick = w->tick;
    b->target_eyes = (uint8_t)eyes;
    if (eyes) b->eyes_tick = w->tick;
}

/* The route to a goal: asks for a plan when the goal node changes (mp_bot_plan, the caller's A* budget); until then it steers straight. */
static inline void mp_bot_go(mp_bot_t *b, const mp_bot_world_t *w, const float goal[3], mp_bot_out_t *o) {
    o->move = 1;
    memcpy(o->move_to, goal, sizeof(o->move_to));
    if (!w->nav || !w->nav->node_count) return;
    if (goal[0] != b->goal_pos[0] || goal[1] != b->goal_pos[1] || goal[2] != b->goal_pos[2]) {   /* goal moved: find its node (cached otherwise) */
        memcpy(b->goal_pos, goal, sizeof(b->goal_pos));
        const int gn = mp_nav_nearest(w->nav, goal);
        if (gn != b->goal_node) { b->goal_node = (int16_t)gn; b->need_route = 1; }   /* the old route is kept until the new one lands */
    }
    const float *me = w->body[b->self].pos;
    while (b->route_i < b->route_n) {
        const float *p = w->nav->nodes[b->route[b->route_i]].pos;
        if (shz_vec2_distance_sqr(shz_vec2_init(p[0], p[1]), shz_vec2_init(me[0], me[1])) > MP_BOT_NODE_WU * MP_BOT_NODE_WU) break;
        b->route_i++;
    }
    if (b->route_i < b->route_n) memcpy(o->move_to, w->nav->nodes[b->route[b->route_i]].pos, sizeof(o->move_to));
    else if (b->route_more) { b->route_more = 0; b->need_route = 1; }   /* the route stopped short: plan the rest */
}

static inline int mp_bot_plan_due(const mp_bot_t *b, int32_t tick) { return b->need_route && tick >= b->plan_tick; }

/* One A* for this bot (mp_bots_plan_one: one a tick for the match). Returns the route length or -1; on -1 the old route stays and plan_failed is set. */
static inline int mp_bot_plan(mp_bot_t *b, const mp_bot_world_t *w, mp_nav_work_t *work, int teleports) {
    b->need_route = 0;
    b->plan_tick = w->tick + MP_BOT_PLAN_TICKS;
    if (!w->nav || b->goal_node < 0) return -1;
    const int from = mp_nav_nearest(w->nav, w->body[b->self].pos);
    uint16_t full[MP_NAV_MAX];
    const int n = mp_nav_route_capped(w->nav, work, from, b->goal_node, teleports, full, MP_NAV_MAX, MP_BOT_PLAN_EXPAND);
    if (n < 0) { b->plan_failed = 1; return -1; }
    b->plan_failed = 0;
    b->skip_item = -1;
    b->route_i = 0;
    b->route_n = (uint8_t)(n < MP_BOT_ROUTE ? n : MP_BOT_ROUTE);
    b->route_more = (uint8_t)(work->partial || n > MP_BOT_ROUTE);
    memcpy(b->route, full, (size_t)b->route_n * sizeof(b->route[0]));
    return n;
}

/* Roam goal: the item it wants most for the walk (value over distance), else a random node; kept until reached or gone. */
static inline void mp_bot_roam(mp_bot_t *b, const mp_bot_world_t *w, mp_bot_out_t *o) {
    const float *me = w->body[b->self].pos;
    if (b->goal_item >= 0 && (b->goal_item >= w->item_count || !w->item[b->goal_item].present)) b->goal_item = -1;
    const int give_up = b->plan_failed && w->tick >= b->plan_tick;   /* no route a second ago: another goal */
    if (give_up) {
        b->plan_failed = 0;
        if (b->goal_item >= 0) { b->skip_item = b->goal_item; b->goal_item = -1; }
    }
    if (b->goal_item < 0) {
        float best = 0.0f;
        for (int i = 0; i < w->item_count; i++) {
            const mp_item_t *it = &w->item[i];
            if (!it->present || !it->value || i == b->skip_item) continue;
            const float score = (float)it->value / (1.0f + shz_vec3_distance(mp_bot_v(me), mp_bot_v(it->pos)) * 0.1f);
            if (score > best) { best = score; b->goal_item = (int16_t)i; }
        }
    }
    if (b->goal_item >= 0) { mp_bot_go(b, w, w->item[b->goal_item].pos, o); return; }
    if (w->nav && w->nav->node_count) {
        if (b->goal_node < 0 || give_up || (b->route_i >= b->route_n && !b->need_route && !b->route_more)) {   /* reached, never had or cannot reach a wander node: another */
            const int n = (int)(mp_bot_rand(b) * (float)w->nav->node_count) % w->nav->node_count;
            mp_bot_go(b, w, w->nav->nodes[n].pos, o);
        } else mp_bot_go(b, w, w->nav->nodes[b->goal_node].pos, o);
    }
}

/* Retreat goal: a health item if one is up, else the node within MP_BOT_RETREAT_SEEK_WU farthest from the threat. */
static inline void mp_bot_retreat(mp_bot_t *b, const mp_bot_world_t *w, mp_bot_out_t *o) {
    const float *me = w->body[b->self].pos;
    int pack = -1;
    float best = 3.4e38f;
    for (int i = 0; i < w->item_count; i++) {
        if (!w->item[i].present || w->item[i].kind != MP_ITEM_HEALTH) continue;
        const float d = shz_vec3_distance_sqr(mp_bot_v(me), mp_bot_v(w->item[i].pos));
        if (d < best) { best = d; pack = i; }
    }
    if (pack >= 0) { mp_bot_go(b, w, w->item[pack].pos, o); return; }
    if (w->nav && w->nav->node_count) {
        int far_node = -1;
        float far_d = -1.0f;
        for (int i = 0; i < w->nav->node_count; i++) {
            const float *p = w->nav->nodes[i].pos;
            if (shz_vec3_distance_sqr(mp_bot_v(me), mp_bot_v(p)) > MP_BOT_RETREAT_SEEK_WU * MP_BOT_RETREAT_SEEK_WU) continue;
            const float d = shz_vec3_distance_sqr(mp_bot_v(b->known), mp_bot_v(p));
            if (d > far_d) { far_d = d; far_node = i; }
        }
        if (far_node >= 0) { mp_bot_go(b, w, w->nav->nodes[far_node].pos, o); return; }
    }
    const shz_vec3_t away = shz_vec3_normalize_safe(shz_vec3_sub(mp_bot_v(me), mp_bot_v(b->known)));   /* no graph: straight away */
    const float goal[3] = { me[0] + away.x * MP_BOT_RETREAT_SEEK_WU, me[1] + away.y * MP_BOT_RETREAT_SEEK_WU, me[2] };
    mp_bot_go(b, w, goal, o);
}

/* Aim at the target (with this skill's error), fire and throw when allowed. Shared by ENGAGE and RETREAT (a retreat fires back). */
static inline float mp_bot_aim_fire(mp_bot_t *b, const mp_bot_world_t *w, const mp_bot_self_t *s, mp_bot_out_t *o) {
    const float *me = w->body[b->self].pos;
    const float d = shz_vec3_distance(mp_bot_v(me), mp_bot_v(b->known));
    const mp_bot_skill_t sk = mp_bot_skill(b->skill);
    if ((w->tick + b->self) % sk.aim_ticks == 0 || (b->aim_err[0] == 0.0f && b->aim_err[1] == 0.0f && b->aim_err[2] == 0.0f)) {
        const float e = sk.aim_error * d;   /* small angle: error distance = angle x range */
        for (int k = 0; k < 3; k++) b->aim_err[k] = (mp_bot_rand(b) * 2.0f - 1.0f) * e;
    }
    o->aim = 1;
    for (int k = 0; k < 3; k++) o->aim_at[k] = b->known[k] + b->aim_err[k];
    o->aim_at[2] += MP_BOT_EYE_WU * 0.6f;   /* the chest, every skill (no head bias) */
    const int fresh = w->tick - b->eyes_tick <= MP_BOT_FIRE_FRESH_TICKS;
    if (fresh && d <= s->range && w->tick >= b->react_tick) {
        const shz_vec3_t to = shz_vec3_sub(mp_bot_v(o->aim_at), mp_bot_eye(me));
        const float len = shz_vec3_magnitude(to);
        o->fire = len < 0.01f || shz_vec3_dot(to, mp_bot_v(s->facing)) >= MP_BOT_FIRE_COS * len;
    }
    if (fresh && s->grenades && d >= MP_BOT_GRENADE_MIN_WU && d <= MP_BOT_GRENADE_MAX_WU && w->tick >= b->grenade_tick && w->tick >= b->react_tick) {
        o->grenade = 1;
        b->grenade_tick = w->tick + MP_BOT_GRENADE_TICKS;
    }
    return d;
}

static inline void mp_bot_engage(mp_bot_t *b, const mp_bot_world_t *w, const mp_bot_self_t *s, mp_bot_out_t *o) {
    const float *me = w->body[b->self].pos;
    const float d = mp_bot_aim_fire(b, w, s, o);
    const int fresh = w->tick - b->eyes_tick <= MP_BOT_FIRE_FRESH_TICKS;
    if (!fresh || d > s->range || d > s->fight * 1.5f) { mp_bot_go(b, w, b->known, o); return; }   /* hunt: to where it was last sensed */
    const shz_vec3_t to = shz_vec3_normalize_safe(shz_vec3_sub(mp_bot_v(b->known), mp_bot_v(me)));
    if (d < MP_BOT_TOO_CLOSE_WU) {   /* back off */
        o->move = 1;
        o->move_to[0] = me[0] - to.x * 2.0f; o->move_to[1] = me[1] - to.y * 2.0f; o->move_to[2] = me[2];
        return;
    }
    if (w->tick >= b->repos_tick) {   /* hold a strafe for a random time, then the other way or the same (action_fight.c:84-93) */
        b->strafe = mp_bot_rand(b) < 0.5f ? -1.0f : 1.0f;
        const mp_bot_skill_t sk = mp_bot_skill(b->skill);
        b->repos_tick = w->tick + sk.repos_min + (int32_t)(mp_bot_rand(b) * (float)(sk.repos_max - sk.repos_min));
    }
    o->move = 1;   /* sidestep across the line of fire */
    o->move_to[0] = me[0] - to.y * b->strafe * MP_BOT_STRAFE_WU;
    o->move_to[1] = me[1] + to.x * b->strafe * MP_BOT_STRAFE_WU;
    o->move_to[2] = me[2];
}

/* One frame of one bot. *rays: the sight rays left this tick (shared by all bots; the caller refills it each tick). */
static inline void mp_bot_think(mp_bot_t *b, const mp_bot_world_t *w, const mp_bot_self_t *s, int *rays, mp_bot_out_t *o) {
    memset(o, 0, sizeof(*o));
    if (b->self < 0 || b->self >= w->count) return;
    if (!w->body[b->self].alive) {
        b->state = MP_BOT_DEAD; b->target = MP_NONE; b->route_n = b->route_i = 0; b->need_route = b->route_more = b->plan_failed = 0;
        b->goal_node = MP_NAV_NONE; b->goal_item = b->skip_item = -1;
        return;
    }
    if (b->state == MP_BOT_DEAD) { b->state = MP_BOT_SPAWN; b->state_tick = w->tick; b->goal_pos[0] = 3.4e38f; }
    mp_bot_sense(b, w, s, rays);
    const float vit = (s->health + s->shield) * 0.5f;
    const int target = b->target != MP_NONE;
    int next = b->state;
    if (b->state == MP_BOT_SPAWN && !target && w->tick - b->state_tick < MP_BOT_SPAWN_TICKS) next = MP_BOT_SPAWN;
    else if (!target) next = MP_BOT_ROAM;
    else if (vit < mp_bot_skill(b->skill).retreat_at || (b->state == MP_BOT_RETREAT && vit < mp_bot_skill(b->skill).retreat_resume)) next = MP_BOT_RETREAT;
    else next = MP_BOT_ENGAGE;
    if (next != b->state) { b->state = (uint8_t)next; b->state_tick = w->tick; b->goal_item = -1; }
    switch (b->state) {
    case MP_BOT_ROAM: mp_bot_roam(b, w, o); break;
    case MP_BOT_ENGAGE: mp_bot_engage(b, w, s, o); break;
    case MP_BOT_RETREAT: mp_bot_aim_fire(b, w, s, o); mp_bot_retreat(b, w, o); break;
    default: break;   /* SPAWN: stand and look */
    }
}

/* All bots of a frame. The first bot moves on by the budget each tick, so a short ray budget is shared out over the ticks (Senior 2026-11-03: no
 * starvation; 7 bots, 2 rays: every bot gets a ray within 4 ticks). */
static inline void mp_bots_think(mp_bot_t *bots, int n, const mp_bot_world_t *w, const mp_bot_self_t *selves, int rays, mp_bot_out_t *outs) {
    if (n <= 0) return;
    const int first = (int)(((uint32_t)w->tick * (uint32_t)(rays > 0 ? rays : 1)) % (uint32_t)n);
    for (int k = 0; k < n; k++) {
        const int i = (first + k) % n;
        mp_bot_think(&bots[i], w, &selves[i], &rays, &outs[i]);
    }
}

/* The match's one A* this tick: the first due bot from a turning start. Returns the bot index planned, or -1. */
static inline int mp_bots_plan_one(mp_bot_t *bots, int n, const mp_bot_world_t *w, mp_nav_work_t *work, int teleports) {
    if (n <= 0) return -1;
    const int first = (int)((uint32_t)w->tick % (uint32_t)n);
    for (int k = 0; k < n; k++) {
        const int i = (first + k) % n;
        if (mp_bot_plan_due(&bots[i], w->tick)) { mp_bot_plan(&bots[i], w, work, teleports); return i; }
    }
    return -1;
}

#endif
