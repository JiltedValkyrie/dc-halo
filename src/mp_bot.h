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
#include "weapon.h"   /* WPN_* (the personas' weapon_pref) */

#define MP_BOT_ROUTE 48              /* route nodes a bot keeps (a longer route is planned again from where it stops) */
#define MP_BOT_EYE_WU 0.62f          /* eye above the feet (standing camera height, HYPOTHESIS from the cyborg tag) */
#define MP_BOT_MEMORY_TICKS 150      /* a target not sensed for 5 s is forgotten (HYPOTHESIS) */
#define MP_BOT_FIRE_FRESH_TICKS 6    /* fire only at what the eyes saw this recently (radar alone never fires) */
#define MP_BOT_FIRE_COS 0.985f       /* ... and only when the look is within about 10 degrees of the aim point */
#define MP_BOT_SWITCH 0.7f           /* a new target must be this much nearer than the current one */
#define MP_BOT_SPAWN_TICKS 15        /* 0.5 s look around after a spawn (HYPOTHESIS) */
#define MP_BOT_DRY_GIVEUP_TICKS 450   /* both guns dry and nothing to reach for this long (15 s): the retreat is given up, it roams and fights on (items still count in its roam score) */
#define MP_BOT_RETREAT_SEEK_WU 12.0f /* a retreat goes to a node this near, the one farthest from the threat */
#define MP_BOT_TOO_CLOSE_WU 4.0f     /* FFA_TOO_CLOSE_WU */
#define MP_BOT_STRAFE_WU 2.5f        /* FFA_STRAFE_WU */
#define MP_BOT_NODE_WU 1.0f          /* a route node counts as reached this near (2D) */
#define MP_BOT_ITEM_BITS 64          /* items_done covers w->item[0..63]: MP_ITEMS_MAX (mp_items.h) */
#define MP_BOT_GRENADE_MIN_WU 6.0f   /* grenade throws between these (HYPOTHESIS) */
#define MP_BOT_GRENADE_MAX_WU 18.0f
#define MP_BOT_GRENADE_TICKS 180     /* one throw every 6 s at most (HYPOTHESIS) */
#define MP_BOT_DANGER_TICKS 45.0f    /* a grenade's danger line: its position to 45 ticks along its velocity (actor_perception.c:4913-4929) */
#define MP_BOT_ESCAPE_WU 3.5f        /* a bot within the danger radius + 3.5 of that line steers away (actions.c:4530-4532 within_escape_radius) */
#define MP_BOT_AVOID_TICKS 30        /* ... for 1 s (Lead 2026-11-03; HYPOTHESIS for action_avoid's run), and again while it is still that near */
#define MP_BOT_GRENADE_COS 0.8660254f /* a throw only with the facing within 30 degrees of it (ACTOR_GRENADE_THROW_MINIMUM_COSINE, actions.c:318) */
#define MP_BOT_PLAN_TICKS 30         /* a bot plans at most once a second; a failed plan is retried (or the goal given up) after this */
#define MP_BOT_PLAN_EXPAND 256       /* closed-node cap of one A* (Senior 2026-11-03; Junior measures the ms on hardware) */

enum { MP_BOT_SPAWN, MP_BOT_ROAM, MP_BOT_ENGAGE, MP_BOT_RETREAT, MP_BOT_DEAD };
enum { MP_SKILL_EASY, MP_SKILL_NORMAL, MP_SKILL_HEROIC, MP_SKILL_LEGENDARY, MP_SKILL_COUNT };
enum { MP_ITEM_WEAPON, MP_ITEM_POWER, MP_ITEM_HEALTH, MP_ITEM_AMMO };   /* AMMO: an ammo pack, wpn = its gun; wanted only by a bot that is low on that gun (F-MP-BOT-AMMO) */
#define MP_BOT_AMMO_VALUE 150u       /* a low bot's want of an ammo pack of one of its guns (HYPOTHESIS: above a weapon 80, under a power item 200) */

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

/* Personalities (her note 5; Scholar's table, docs/archive/multiplayer/MP_BOT_PERSONALITIES.md, Lead GO 2026-11-03; HYPOTHESIS, no OpenCE source: no bots).
 * A persona is flavour on top of the skill row, never a new skill: the skill stays the difficulty. Its fields:
 *   aggression    %: at 50 and over a bot that lost sight chases to where it last sensed the enemy, under it holds and watches; the target memory is
 *                 MP_BOT_MEMORY_TICKS x (1 + 3 x aggression)
 *   roam_radius   wu: wander nodes are drawn within this of the anchor (the spawn's node; a camper's anchor is the highest node that near)
 *   accuracy      %: of the skill's aim error (90 = 0.9 x, better)
 *   retreat_hp    %: health with the shield down at which it breaks off (EASY +10, LEGENDARY -10); back when the shield is at the skill's retreat_resume;
 *                 0 = never retreats
 *   grenade_rate  %: chance a fight opens with a grenade; otherwise the first throw waits MP_BOT_GRENADE_TICKS
 *   power_timer   1: walks to a power item MP_BOT_POWER_EARLY_TICKS before it comes back
 *   stick         Team Slayer: 1 follows the nearest mate (a leader first), 2 leads
 *   pref          WPN_* most wanted first (x3, x2, x1.5, x1.25 on the item's value). Scholar's grenade entries (frag, plasma grenade) are grenade_rate's;
 *                 Ranger's sniper is left out while mp_bot_gun.h refuses the sniper (he falls to the pistol, as the table says). */
#define MP_PERSONA_NONE 0xFF        /* no persona: the skill row alone (every field neutral) */
#define MP_PERSONA_COUNT 7
#define MP_PREF_NONE 0xFF
#define MP_BOT_POWER_EARLY_TICKS 300   /* 10 s (Scholar: leaders go back to the pad 10 s before it returns) */
#define MP_BOT_FOLLOW_WU 4.0f          /* a follower closer than this to its mate holds */
#define MP_BOT_WANDER_TRIES 8          /* random nodes drawn for one inside roam_radius, else the anchor */
enum { MP_STICK_NONE, MP_STICK_FOLLOW, MP_STICK_LEAD };

typedef struct {
    uint8_t aggression, roam_radius, accuracy, retreat_hp, grenade_rate, power_timer, stick, camper;
    uint8_t pref[4];
} mp_bot_persona_t;   /* 12 B */

/* Row i of the table (rodata, no state), NULL past it (MP_PERSONA_NONE). */
static inline const mp_bot_persona_t *mp_bot_persona_row(unsigned i) {
    static const mp_bot_persona_t rows[MP_PERSONA_COUNT] = {
        /* aggr roam acc  ret  gren pow stick camp  pref */
        { 90, 60,  90,  20,  30,  1, MP_STICK_NONE,   0, { WPN_ROCKET, WPN_SHOTGUN, WPN_PISTOL, WPN_PLASMA_RIFLE } },          /* 1 Zealot: hunts, close range */
        { 60, 40,  80,  50,  40,  1, MP_STICK_LEAD,   0, { WPN_PISTOL, WPN_ROCKET, WPN_PLASMA_RIFLE, WPN_RIFLE } },            /* 2 Ultra: mid range, leads */
        { 40, 20,  85,  60,  20,  1, MP_STICK_NONE,   1, { WPN_PISTOL, WPN_PLASMA_RIFLE, MP_PREF_NONE, MP_PREF_NONE } },       /* 3 Ranger: high ground camper */
        { 80, 50, 120,  30,  70,  0, MP_STICK_FOLLOW, 0, { WPN_SHOTGUN, WPN_RIFLE, MP_PREF_NONE, MP_PREF_NONE } },             /* 4 Bravo: charges, sprays */
        { 50, 35, 100,  50,  50,  0, MP_STICK_FOLLOW, 0, { WPN_PISTOL, WPN_NEEDLER, WPN_PLASMA_PISTOL, MP_PREF_NONE } },       /* 5 Echo: kites */
        { 30, 70, 130,  70,  60,  0, MP_STICK_NONE,   0, { WPN_PLASMA_PISTOL, MP_PREF_NONE, MP_PREF_NONE, MP_PREF_NONE } },    /* 6 Kilo: whatever is nearest, wanders */
        { 70, 45, 110,  40,  80,  1, MP_STICK_NONE,   0, { WPN_ROCKET, WPN_SHOTGUN, MP_PREF_NONE, MP_PREF_NONE } },            /* 7 Tango: splash */
    };
    return i < MP_PERSONA_COUNT ? &rows[i] : NULL;
}

typedef struct {   /* one player of the match (the human or a bot), by player index */
    float pos[3], vel[3];   /* feet; wu a second */
    int8_t team;            /* mp team; FFA: the player's own index */
    uint8_t alive, firing;  /* firing: trigger held or a grenade throw running (motion_sensor.c:1018) */
    uint8_t camo;           /* active camouflage > 0.5 (actor_perception.c:4066) */
    uint8_t noise;          /* the held weapon's firing noise, an OpenCE ai sound volume (MP_SOUND_*: weapon_definitions.h:126 firing_noise, weapons.c:2813) */
} mp_body_t;

typedef struct {
    float pos[3];
    uint8_t kind, present, value;   /* value: how much a bot wants it (0: not at all); the caller weighs it, a persona's weapon_pref scales it */
    uint8_t wpn;                    /* WPN_* of a weapon (MP_ITEM_WEAPON / MP_ITEM_POWER), MP_PREF_NONE otherwise */
    int32_t respawn_tick;           /* while not present: the tick it comes back (0: unknown); a power_timer persona goes to it MP_BOT_POWER_EARLY_TICKS before */
} mp_item_t;

typedef struct {   /* a live grenade (the level: gameplay_mp_dangers) */
    float pos[3], vel[3];   /* wu, wu a tick */
    float radius;           /* its blast radius (the detonation's jpt cutoff; DEPARTURE: OpenCE reads the projectile's danger_radius, not exported) */
    int8_t stuck;           /* the match player it is stuck to, MP_NONE loose (handle_danger_avoidance skips a grenade attached to the actor itself, actions.c:4433-4460) */
} mp_danger_t;

typedef struct {
    const mp_body_t *body; int count;
    const mp_danger_t *danger; int danger_count;   /* live grenades, NULL / 0 none */
    const mp_item_t *item; int item_count;
    const mp_nav_t *nav;                      /* NULL: steer straight at goals */
    float radar_range, radar_speed2;          /* hud globals motion_sensor_range, motion_sensor_velocity_sensitivity */
    float hearing;                            /* the bots' actv hearing distance, wu (actor_definitions.h:95 perception.hearing_distance: the weapons.bin
                                               * perception row of the bots' variant); 0 = deaf */
    int (*los)(void *user, const float a[3], const float b[3]);   /* 1 when the segment is clear of the world (level: coll_trace) */
    void *user;
    int32_t tick;
} mp_bot_world_t;

typedef struct {   /* the bot's own body, the level's numbers */
    float facing[3];        /* unit look vector */
    float health, shield;   /* 0..1 */
    float range, fight;     /* held weapon: firing range and the range it likes to fight from, wu */
    uint8_t grenades;       /* frags in hand (0 while a throw runs) */
    uint8_t hurt;           /* body damage this tick (current_body_damage > 0): no throw (actions.c:3326-3331) */
    uint8_t gun[2];         /* WPN_* in hand and holstered (MP_PREF_NONE a free slot): the ammo it asks for (mp_bot_inv.h) */
    uint8_t low;            /* 0 fine, 1 both guns under a magazine, 2 both dry: walks to ammo, a dry fight is broken off (mp_bot_inv.h mp_inv_low) */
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
    uint8_t persona;                /* mp_bot_personas row, MP_PERSONA_NONE (the level sets it after mp_bot_init) */
    int8_t follow;                  /* Team Slayer: the mate it follows (mp_bots_think), MP_NONE */
    int16_t anchor;                 /* nav node its wander centres on (set at each spawn), MP_NAV_NONE */
    uint32_t items_done[MP_BOT_ITEM_BITS / 32];   /* Lead ruling B: bit i = it stood on w->item[i] (a bot takes nothing, the item stays for the human); not
                                                   * wanted again until the spot refills (mp_bots_item_refill). Kept across its deaths: spot state, not unit state */
    uint32_t rng;
    uint16_t dry_ticks;             /* ticks of a dry retreat with no ammo, gun or pack to walk to (MP_BOT_DRY_GIVEUP_TICKS)  */
    uint8_t gun[2], low;            /* the level's mp_bot_self_t.gun / low of this tick (mp_bot_think): ammo asked for, how badly */
    int32_t avoid_tick;             /* steering away from a grenade until this tick (mp_bot_avoid) */
    int32_t notice_tick;            /* a target known by radar or hearing only is not turned to before this tick */
    float avoid_from[3];            /* the nearest point of its danger line */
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
    b->persona = MP_PERSONA_NONE;
    b->follow = MP_NONE;
    b->anchor = MP_NAV_NONE;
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

static inline const mp_bot_persona_t *mp_bot_persona(const mp_bot_t *b) { return mp_bot_persona_row(b->persona); }

/* How long a target not sensed is still known: MP_BOT_MEMORY_TICKS, x (1 + 3 x aggression) with a persona. */
static inline int32_t mp_bot_memory(const mp_bot_t *b) {
    const mp_bot_persona_t *p = mp_bot_persona(b);
    return p ? MP_BOT_MEMORY_TICKS + MP_BOT_MEMORY_TICKS * 3 * (int32_t)p->aggression / 100 : MP_BOT_MEMORY_TICKS;
}

/* The persona's weight on an item of weapon kind wpn: x3, x2, x1.5, x1.25 by its place in pref, 1 otherwise (and with no persona). */
static inline float mp_bot_pref_mul(const mp_bot_persona_t *p, unsigned wpn) {
    static const float mul[4] = { 3.0f, 2.0f, 1.5f, 1.25f };
    if (!p || wpn == MP_PREF_NONE) return 1.0f;
    for (int k = 0; k < 4; k++)
        if (p->pref[k] == wpn) return mul[k];
    return 1.0f;
}

/* Retreat with a persona: the shield down and the health under retreat_hp (EASY +10, LEGENDARY -10; 0 never); held until the shield is back at the
 * skill's retreat_resume. Without one: the skill's marks on (health + shield) / 2. */
static inline int mp_bot_retreats(const mp_bot_t *b, const mp_bot_self_t *s, int retreating) {
    const mp_bot_skill_t sk = mp_bot_skill(b->skill);
    const mp_bot_persona_t *p = mp_bot_persona(b);
    if (s->low >= 2 && b->dry_ticks < MP_BOT_DRY_GIVEUP_TICKS) return 1;   /* both guns dry: no fight to stay in, ammo first (retreat looks for it); with nothing to reach it gives up */
    if (!p) {
        const float vit = (s->health + s->shield) * 0.5f;
        return vit < sk.retreat_at || (retreating && vit < sk.retreat_resume);
    }
    if (!p->retreat_hp) return 0;
    int hp = p->retreat_hp + (b->skill == MP_SKILL_EASY ? 10 : b->skill == MP_SKILL_LEGENDARY ? -10 : 0);
    if (retreating) return s->shield < sk.retreat_resume;
    return s->shield <= 0.0f && s->health * 100.0f < (float)hp;
}

/* Hearing a shot (OpenCE: weapons.c:2813 ai_handle_unit_effect(owner, shooting, the trigger's firing_noise) -> ai.c:1433 -> actors.c:4041
 * actors_handle_unit_effect -> actor_perception.c:2601 actor_audibility_at_point, line_of_sight 0; heard = known, never seen, actors.c:3497).
 * The farthest a sound of `volume` is heard: hearing_distance, x 0.8 when it comes from behind the facing, x 0.7 alert (actor state.mode 2) / x 0.4 (mode 1),
 * x 0.2 quiet / 0.45 medium / 0.7 shout (loud x 1). Silent: never (ai.c:1444 volume > 0). */
enum { MP_SOUND_SILENT = 0, MP_SOUND_MEDIUM, MP_SOUND_LOUD, MP_SOUND_SHOUT, MP_SOUND_QUIET };   /* OpenCE ai sound volumes (actors.c:404-414) */
#define MP_BOT_HEAR_CLUSTER_WU 40.0f   /* actors.c:4080-4087: only the clusters within 40 wu sound distance of the source hear it */
#define MP_BOT_HEARING_WU 40.0f   /* the bots' hearing distance: every shipped infantry actr's (marines, grunts, jackals, elites; the a10 / a30 actr tags,
                                    * docs/archive/feature/PERCEPTION.md). DEPARTURE: the bot row has no actr (export_weapons.mp_bot_rows), an MP map has none */
static inline float mp_bot_hear_distance(float hearing, unsigned volume, int behind, int mode) {
    if (volume == MP_SOUND_SILENT || volume > MP_SOUND_QUIET || hearing <= 0.0f) return 0.0f;
    float d = hearing;
    if (behind) d *= 0.8f;
    if (mode == 2) d *= 0.7f;
    else if (mode == 1) d *= 0.4f;
    if (volume == MP_SOUND_QUIET) d *= 0.2f;
    else if (volume == MP_SOUND_MEDIUM) d *= 0.45f;
    else if (volume == MP_SOUND_SHOUT) d *= 0.7f;
    return d;
}
/* An enemy's shot this tick heard by bot b. ADAPTATIONS: the straight distance from the bot's eye (the disc has no cluster sound distances: OpenCE takes the
 * larger of the two, so a shot behind a wall may be heard a little farther here); no deafening locations (scenario data not exported); the bot's mode
 * (HYPOTHESIS: the port's bot has no actor state): a target = combat (3, x 1), else alert (2, x 0.7). */
static inline int mp_bot_hears(const mp_bot_world_t *w, const mp_bot_t *b, const mp_bot_self_t *s, const mp_body_t *e) {
    if (w->hearing <= 0.0f || !e->firing) return 0;
    const shz_vec3_t d = shz_vec3_sub(mp_bot_v(e->pos), mp_bot_eye(w->body[b->self].pos));
    const float dist2 = shz_vec3_magnitude_sqr(d);
    const float reach = mp_bot_hear_distance(w->hearing, e->noise, shz_vec3_dot(d, mp_bot_v(s->facing)) < 0.0f, b->target != MP_NONE ? 3 : 2);
    return dist2 < reach * reach && dist2 < MP_BOT_HEAR_CLUSTER_WU * MP_BOT_HEAR_CLUSTER_WU;
}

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
    const float len = shz_sqrtf(shz_vec3_magnitude_sqr(d));   /* zero-safe (tests/test_zero_vector.py) */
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
            if (!eyes && !mp_bot_on_radar(w, me, &w->body[j]) && !mp_bot_hears(w, b, s, &w->body[j])) continue;
            const float d = shz_vec3_distance(mp_bot_v(me), mp_bot_v(w->body[j].pos)) + (eyes ? 0.0f : 1.0e6f);   /* seen beats heard */
            if (j == b->target) { cur_sensed = 1; cur_eyes = eyes; cur_d = d; }
            if (d < best_d) { best_d = d; best = j; best_eyes = eyes; }
        }
    const int fresh_target = b->target == MP_NONE || !mp_bot_is_enemy(w, b, b->target) || w->tick - b->known_tick > mp_bot_memory(b);
    int pick = MP_NONE, eyes = 0;
    if (cur_sensed && !(best != b->target && best_d < cur_d * MP_BOT_SWITCH)) { pick = b->target; eyes = cur_eyes; }
    else if (best != MP_NONE) { pick = best; eyes = best_eyes; }
    if (pick == MP_NONE) {
        if (fresh_target) b->target = MP_NONE;   /* forgotten (or dead): nothing known */
        return;
    }
    const int changed = pick != b->target || fresh_target;
    if (eyes && (changed || w->tick - b->eyes_tick > MP_BOT_MEMORY_TICKS)) b->react_tick = w->tick + mp_bot_skill(b->skill).react_ticks;
    else if (changed) {   /* heard / radar only: no shot until the eyes find it, and no turn toward it until it is noticed (OpenCE acknowledgement: a new prop is
                           * unacknowledged -> becoming_acknowledged for its reaction time, actor_perception.c:1460-1475; ADAPT: the skill's react_ticks, Parity 11-03) */
        b->react_tick = INT32_MAX;
        b->notice_tick = w->tick + mp_bot_skill(b->skill).react_ticks;
    }
    if (changed && !eyes) b->eyes_tick = w->tick - MP_BOT_MEMORY_TICKS - 1;
    if (changed) {   /* a new fight: a persona opens it with a grenade grenade_rate % of the time */
        const mp_bot_persona_t *p = mp_bot_persona(b);
        if (p && mp_bot_rand(b) * 100.0f >= (float)p->grenade_rate && b->grenade_tick < w->tick + MP_BOT_GRENADE_TICKS) b->grenade_tick = w->tick + MP_BOT_GRENADE_TICKS;
    }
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
    uint16_t *const full = work->route;   /* the work's buffer, not 2 KB of stack (Parity 11-03) */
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

static inline int mp_bot_item_done(const mp_bot_t *b, int i) {
    return (unsigned)i < MP_BOT_ITEM_BITS && (b->items_done[(unsigned)i >> 5] >> ((unsigned)i & 31u) & 1u);
}
/* The level, when spot i refills (mp_item_refill): every bot may want it again. */
static inline void mp_bots_item_refill(mp_bot_t *bots, int n, int i) {
    if ((unsigned)i >= MP_BOT_ITEM_BITS) return;
    for (int k = 0; k < n; k++) bots[k].items_done[(unsigned)i >> 5] &= ~(1u << ((unsigned)i & 31u));
}
/* Every present item under the bot's feet (MP_BOT_NODE_WU in 2D, and its height within MP_BOT_EYE_WU of the feet: a pickup on the floor above or
 * below is not touched, Parity 2026-11-03, Hang 'Em High / Midship) is done for it; its goal item among them is dropped. */
static inline void mp_bot_items_touch(mp_bot_t *b, const mp_bot_world_t *w) {
    const float *me = w->body[b->self].pos;
    const int n = w->item_count < MP_BOT_ITEM_BITS ? w->item_count : MP_BOT_ITEM_BITS;
    for (int i = 0; i < n; i++) {
        const float *p = w->item[i].pos;
        if (!w->item[i].present || shz_fabsf(p[2] - me[2]) > MP_BOT_EYE_WU ||
            shz_vec2_distance_sqr(shz_vec2_init(p[0], p[1]), shz_vec2_init(me[0], me[1])) > MP_BOT_NODE_WU * MP_BOT_NODE_WU) continue;
        b->items_done[(unsigned)i >> 5] |= 1u << ((unsigned)i & 31u);
        if (b->goal_item == i) b->goal_item = -1;
    }
}

/* An ammo pack for one of this bot's guns, while it is low (F-MP-BOT-AMMO): the level fills value 0 for ammo, the bot's need makes it wanted. */
static inline int mp_bot_ammo_wanted(const mp_bot_t *b, const mp_item_t *it) {
    return it->kind == MP_ITEM_AMMO && b->low && (it->wpn == b->gun[0] || it->wpn == b->gun[1]);
}

/* Is item i worth walking to: not done, and up, or (a power_timer persona) a power item back within MP_BOT_POWER_EARLY_TICKS. */
static inline int mp_bot_item_wanted(const mp_bot_t *b, const mp_bot_world_t *w, int i) {
    const mp_item_t *it = &w->item[i];
    if ((!it->value && !mp_bot_ammo_wanted(b, it)) || mp_bot_item_done(b, i)) return 0;
    if (it->present) return 1;
    const mp_bot_persona_t *p = mp_bot_persona(b);
    const int32_t left = it->respawn_tick - w->tick;
    return p && p->power_timer && it->kind == MP_ITEM_POWER && it->respawn_tick && left >= 0 && left <= MP_BOT_POWER_EARLY_TICKS;
}

/* Where a bot wanders around: the spawn's node, or for a camper the highest node within roam_radius of the spawn (Scholar: the base roof, the tombstones). */
static inline void mp_bot_set_anchor(mp_bot_t *b, const mp_bot_world_t *w) {
    b->anchor = MP_NAV_NONE;
    if (!w->nav || !w->nav->node_count || b->self < 0 || b->self >= w->count) return;
    const float *me = w->body[b->self].pos;
    const mp_bot_persona_t *p = mp_bot_persona(b);
    if (p && p->camper) {
        const float r2 = (float)p->roam_radius * (float)p->roam_radius;
        float top = -3.4e38f;
        for (int i = 0; i < w->nav->node_count; i++) {
            const float *q = w->nav->nodes[i].pos;
            if (q[2] > top && shz_vec3_distance_sqr(mp_bot_v(me), mp_bot_v(q)) <= r2) { top = q[2]; b->anchor = (int16_t)i; }
        }
    }
    if (b->anchor < 0) b->anchor = (int16_t)mp_nav_nearest(w->nav, me);
}

/* A wander node: with a persona one within roam_radius of the anchor (MP_BOT_WANDER_TRIES draws, else the anchor itself), without one any node. */
static inline int mp_bot_wander_node(mp_bot_t *b, const mp_bot_world_t *w) {
    const int count = w->nav->node_count;
    const mp_bot_persona_t *p = mp_bot_persona(b);
    if (!p || b->anchor < 0 || b->anchor >= count) return (int)(mp_bot_rand(b) * (float)count) % count;
    const float r2 = (float)p->roam_radius * (float)p->roam_radius;
    const float *a = w->nav->nodes[b->anchor].pos;
    for (int t = 0; t < MP_BOT_WANDER_TRIES; t++) {
        const int n = (int)(mp_bot_rand(b) * (float)count) % count;
        if (shz_vec3_distance_sqr(mp_bot_v(a), mp_bot_v(w->nav->nodes[n].pos)) <= r2) return n;
    }
    return b->anchor;
}

/* Roam goal: a Team Slayer follower keeps to its mate; else the item it wants most for the walk (value x the persona's pref over distance), else a
 * wander node; kept until reached or gone. */
static inline void mp_bot_roam(mp_bot_t *b, const mp_bot_world_t *w, mp_bot_out_t *o) {
    const float *me = w->body[b->self].pos;
    if (b->follow >= 0 && b->follow < w->count && w->body[b->follow].alive) {
        const float *m = w->body[b->follow].pos;
        if (shz_vec3_distance_sqr(mp_bot_v(me), mp_bot_v(m)) <= MP_BOT_FOLLOW_WU * MP_BOT_FOLLOW_WU) return;   /* close enough: holds, covers */
        if (shz_vec3_distance_sqr(mp_bot_v(m), mp_bot_v(b->goal_pos)) <= MP_BOT_FOLLOW_WU * MP_BOT_FOLLOW_WU * 0.25f) mp_bot_go(b, w, b->goal_pos, o);   /* the mate moved little: same goal, no node search */
        else mp_bot_go(b, w, m, o);
        b->goal_item = -1;
        return;
    }
    const mp_bot_persona_t *p = mp_bot_persona(b);
    if (b->goal_item >= 0 && (b->goal_item >= w->item_count || !mp_bot_item_wanted(b, w, b->goal_item))) b->goal_item = -1;
    const int give_up = b->plan_failed && w->tick >= b->plan_tick;   /* no route a second ago: another goal */
    if (give_up) {
        b->plan_failed = 0;
        if (b->goal_item >= 0) { b->skip_item = b->goal_item; b->goal_item = -1; }
    }
    if (b->goal_item < 0) {
        float best = 0.0f;
        for (int i = 0; i < w->item_count; i++) {
            const mp_item_t *it = &w->item[i];
            if (i == b->skip_item || !mp_bot_item_wanted(b, w, i)) continue;
            const float value = it->value ? (float)it->value : (float)MP_BOT_AMMO_VALUE;   /* value 0 and wanted: an ammo pack */
            const float score = value * mp_bot_pref_mul(p, it->wpn) / (1.0f + shz_vec3_distance(mp_bot_v(me), mp_bot_v(it->pos)) * 0.1f);
            if (score > best) { best = score; b->goal_item = (int16_t)i; }
        }
    }
    if (b->goal_item >= 0) { mp_bot_go(b, w, w->item[b->goal_item].pos, o); return; }
    if (w->nav && w->nav->node_count) {
        if (b->goal_node < 0 || give_up || (b->route_i >= b->route_n && !b->need_route && !b->route_more)) {   /* reached, never had or cannot reach a wander node: another */
            const int n = mp_bot_wander_node(b, w);
            mp_bot_go(b, w, w->nav->nodes[n].pos, o);
        } else mp_bot_go(b, w, w->nav->nodes[b->goal_node].pos, o);
    }
}

/* Retreat goal: a health item if one is up, else the node within MP_BOT_RETREAT_SEEK_WU farthest from the threat. */
static inline void mp_bot_retreat(mp_bot_t *b, const mp_bot_world_t *w, mp_bot_out_t *o) {
    const float *me = w->body[b->self].pos;
    int pack = -1;
    float best = 3.4e38f;
    for (int pass = 0; pass < 3 && pack < 0; pass++) {   /* a low bot: its ammo, then (both dry) any gun it takes, then health */
        if (pass == 0 && !b->low) continue;
        if (pass == 1 && b->low < 2) continue;
        for (int i = 0; i < w->item_count; i++) {
            const mp_item_t *it = &w->item[i];
            if (!it->present || mp_bot_item_done(b, i)) continue;
            if (pass == 0 ? !mp_bot_ammo_wanted(b, it) : pass == 1 ? !((it->kind == MP_ITEM_WEAPON || it->kind == MP_ITEM_POWER) && it->value) : it->kind != MP_ITEM_HEALTH) continue;
            const float d = shz_vec3_distance_sqr(mp_bot_v(me), mp_bot_v(it->pos));
            if (d < best) { best = d; pack = i; }
        }
    }
    if (pack >= 0) { b->dry_ticks = 0; mp_bot_go(b, w, w->item[pack].pos, o); return; }
    if (b->low >= 2 && b->dry_ticks < MP_BOT_DRY_GIVEUP_TICKS) b->dry_ticks++;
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
    if (w->tick < b->notice_tick && !b->target_eyes) return d;   /* not noticed yet: no aim, no shot, no throw (the body keeps its own heading) */
    if ((w->tick + b->self) % sk.aim_ticks == 0 || (b->aim_err[0] == 0.0f && b->aim_err[1] == 0.0f && b->aim_err[2] == 0.0f)) {
        const mp_bot_persona_t *p = mp_bot_persona(b);
        const float e = sk.aim_error * d * (p ? (float)p->accuracy * 0.01f : 1.0f);   /* small angle: error distance = angle x range; a persona's accuracy % */
        for (int k = 0; k < 3; k++) b->aim_err[k] = (mp_bot_rand(b) * 2.0f - 1.0f) * e;
    }
    o->aim = 1;
    for (int k = 0; k < 3; k++) o->aim_at[k] = b->known[k] + b->aim_err[k];
    o->aim_at[2] += MP_BOT_EYE_WU * 0.6f;   /* the chest, every skill (no head bias) */
    const int fresh = w->tick - b->eyes_tick <= MP_BOT_FIRE_FRESH_TICKS;
    if (fresh && d <= s->range && w->tick >= b->react_tick) {
        const shz_vec3_t to = shz_vec3_sub(mp_bot_v(o->aim_at), mp_bot_eye(me));
        const float len = shz_sqrtf(shz_vec3_magnitude_sqr(to));
        o->fire = len < 0.01f || shz_vec3_dot(to, mp_bot_v(s->facing)) >= MP_BOT_FIRE_COS * len;
    }
    if (fresh && s->grenades && !s->hurt && d >= MP_BOT_GRENADE_MIN_WU && d <= MP_BOT_GRENADE_MAX_WU && w->tick >= b->grenade_tick && w->tick >= b->react_tick) {
        /* actions.c:3312, :3326-3331 try_to_throw: the facing within 30 degrees of the throw (flat, as gameplay.c grenade_consider); not until then */
        const shz_vec2_t to = shz_vec2_init(b->known[0] - me[0], b->known[1] - me[1]), face = shz_vec2_init(s->facing[0], s->facing[1]);
        const float len2 = shz_vec2_magnitude_sqr(to), fl2 = shz_vec2_magnitude_sqr(face), dot = shz_vec2_dot(to, face);
        if (dot > 0.0f && dot * dot >= MP_BOT_GRENADE_COS * MP_BOT_GRENADE_COS * len2 * fl2) o->grenade = 1;
    }
    if (o->grenade) {
        b->grenade_tick = w->tick + MP_BOT_GRENADE_TICKS;
    }
    return d;
}

static inline void mp_bot_engage(mp_bot_t *b, const mp_bot_world_t *w, const mp_bot_self_t *s, mp_bot_out_t *o) {
    const float *me = w->body[b->self].pos;
    const float d = mp_bot_aim_fire(b, w, s, o);
    const int fresh = w->tick - b->eyes_tick <= MP_BOT_FIRE_FRESH_TICKS;
    if (!fresh || d > s->range || d > s->fight * 1.5f) {
        const mp_bot_persona_t *p = mp_bot_persona(b);
        if (!fresh && p && p->aggression < 50) return;   /* lost sight, a cautious persona: holds and watches where it was */
        mp_bot_go(b, w, b->known, o);   /* hunt: to where it was last sensed */
        return;
    }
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
/* Squared distance from p to the danger line of d, and its nearest point (point_to_line_distance_squared3d, actions.c:4517-4521; the segment, so a grenade flying away is not run from). */
static inline float mp_bot_danger_line2(const float p[3], const mp_danger_t *d, shz_vec3_t *near) {
    const shz_vec3_t a = mp_bot_v(d->pos), seg = shz_vec3_scale(mp_bot_v(d->vel), MP_BOT_DANGER_TICKS), ap = shz_vec3_sub(mp_bot_v(p), a);
    const float l2 = shz_vec3_magnitude_sqr(seg);
    const float t = l2 > 1.0e-8f ? shz_clampf(shz_vec3_dot(ap, seg) / l2, 0.0f, 1.0f) : 0.0f;
    *near = shz_vec3_add(a, shz_vec3_scale(seg, t));
    return shz_vec3_distance_sqr(mp_bot_v(p), *near);
}

/* DEPARTURE (OpenCE has no bots; its actors' rule, actions.c:4433-4788 handle_danger_avoidance -> action_avoid): a grenade the bot can see (the perception's line of
 * sight, actor_perception.c:5069-5100) whose danger line passes within its radius + 3.5 wu sends it straight away from the line's nearest point for MP_BOT_AVOID_TICKS;
 * it keeps aiming and firing. Not modelled: the dive (actor_action_try_to_dive), the escape direction search (find_escape_from_danger), the "grenade!" call. */
static inline void mp_bot_avoid(mp_bot_t *b, const mp_bot_world_t *w, mp_bot_out_t *o) {
    const float *me = w->body[b->self].pos;
    if (w->tick >= b->avoid_tick) {
        for (int i = 0; i < w->danger_count; i++) {
            const mp_danger_t *d = &w->danger[i];
            if (d->stuck == b->self) continue;
            shz_vec3_t near;
            const float r = d->radius + MP_BOT_ESCAPE_WU;
            if (mp_bot_danger_line2(me, d, &near) >= r * r) continue;
            const shz_vec3_t eye = mp_bot_eye(me);
            const float from[3] = { eye.x, eye.y, eye.z };
            if (w->los && !w->los(w->user, from, d->pos)) continue;
            b->avoid_tick = w->tick + MP_BOT_AVOID_TICKS;
            b->avoid_from[0] = near.x; b->avoid_from[1] = near.y; b->avoid_from[2] = near.z;
            break;
        }
    }
    if (w->tick >= b->avoid_tick) return;
    shz_vec2_t away = shz_vec2_init(me[0] - b->avoid_from[0], me[1] - b->avoid_from[1]);
    if (shz_vec2_magnitude_sqr(away) < 1.0e-6f) away = shz_vec2_init(b->strafe * (me[1] - b->known[1]), b->strafe * (b->known[0] - me[0]));   /* on the line: sideways to the target */
    if (shz_vec2_magnitude_sqr(away) < 1.0e-6f) away = shz_vec2_init(1.0f, 0.0f);
    away = shz_vec2_normalize(away);
    o->move = 1;
    o->move_to[0] = me[0] + away.x * MP_BOT_ESCAPE_WU; o->move_to[1] = me[1] + away.y * MP_BOT_ESCAPE_WU; o->move_to[2] = me[2];
}

static inline void mp_bot_think(mp_bot_t *b, const mp_bot_world_t *w, const mp_bot_self_t *s, int *rays, mp_bot_out_t *o) {
    memset(o, 0, sizeof(*o));
    if (b->self < 0 || b->self >= w->count) return;
    if (!w->body[b->self].alive) {
        b->state = MP_BOT_DEAD; b->target = MP_NONE; b->route_n = b->route_i = 0; b->need_route = b->route_more = b->plan_failed = 0;
        b->goal_node = MP_NAV_NONE; b->goal_item = b->skip_item = -1;
        return;
    }
    if (b->state == MP_BOT_DEAD) { b->state = MP_BOT_SPAWN; b->state_tick = w->tick; b->goal_pos[0] = 3.4e38f; mp_bot_set_anchor(b, w); }
    b->gun[0] = s->gun[0]; b->gun[1] = s->gun[1]; b->low = s->low;
    if (s->low < 2) b->dry_ticks = 0;
    mp_bot_items_touch(b, w);
    mp_bot_sense(b, w, s, rays);
    const int target = b->target != MP_NONE;
    int next = b->state;
    if (b->state == MP_BOT_SPAWN && !target && w->tick - b->state_tick < MP_BOT_SPAWN_TICKS) next = MP_BOT_SPAWN;
    else if (!target) next = MP_BOT_ROAM;
    else if (mp_bot_retreats(b, s, b->state == MP_BOT_RETREAT)) next = MP_BOT_RETREAT;
    else next = MP_BOT_ENGAGE;
    if (next != b->state) { b->state = (uint8_t)next; b->state_tick = w->tick; b->goal_item = -1; }
    switch (b->state) {
    case MP_BOT_ROAM: mp_bot_roam(b, w, o); break;
    case MP_BOT_ENGAGE: mp_bot_engage(b, w, s, o); break;
    case MP_BOT_RETREAT: mp_bot_aim_fire(b, w, s, o); mp_bot_retreat(b, w, o); break;
    default: break;   /* SPAWN: stand and look */
    }
    mp_bot_avoid(b, w, o);
}

/* Team Slayer: each follower persona takes the nearest living mate, a leader persona's bot first (Scholar: Ultra leads, Bravo and Echo follow the nearest
 * mate); the human counts as a mate. FFA has no mates (team = the player's own index), so nobody follows. */
static inline void mp_bots_follow(mp_bot_t *bots, int n, const mp_bot_world_t *w) {
    for (int i = 0; i < n; i++) {
        mp_bot_t *b = &bots[i];
        const mp_bot_persona_t *p = mp_bot_persona(b);
        b->follow = MP_NONE;
        if (!p || p->stick != MP_STICK_FOLLOW || b->self < 0 || b->self >= w->count) continue;
        const float *me = w->body[b->self].pos;
        float best = 3.4e38f;
        for (int j = 0; j < w->count; j++) {
            if (j == b->self || !w->body[j].alive || w->body[j].team != w->body[b->self].team) continue;
            int lead = 0;
            for (int k = 0; k < n; k++)
                if (bots[k].self == j) { const mp_bot_persona_t *q = mp_bot_persona(&bots[k]); lead = q && q->stick == MP_STICK_LEAD; break; }
            const float d = shz_vec3_distance_sqr(mp_bot_v(me), mp_bot_v(w->body[j].pos)) - (lead ? 1.0e30f : 0.0f);   /* a leader beats any distance */
            if (d < best) { best = d; b->follow = (int8_t)j; }
        }
    }
}

/* All bots of a frame. The first bot moves on by the budget each tick, so a short ray budget is shared out over the ticks (Senior 2026-11-03: no
 * starvation; 7 bots, 2 rays: every bot gets a ray within 4 ticks). */
static inline void mp_bots_think(mp_bot_t *bots, int n, const mp_bot_world_t *w, const mp_bot_self_t *selves, int rays, mp_bot_out_t *outs) {
    if (n <= 0) return;
    mp_bots_follow(bots, n, w);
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
