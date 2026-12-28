/* MULTIPLAYER bots: the brain of one bot (what it knows, which state it is in, where it goes, where it aims, when it fires). Pure and portable (no KOS),
 * host tested by tests/mp_bot_test.c (tests/test_mp_engine.py). Plan: docs/archive/multiplayer/MP_PORT_PLAN.md S3 + section 5; tracker F15.
 *
 * DEPARTURE (2026-11-02; Halo CE retail and OpenCE have no bots). The level owns the bodies (gameplay_actor_t slots), the world rays and the
 * movement; it fills mp_bot_world_t once a frame, calls mp_bot_think for each bot and acts on mp_bot_out_t, as FIREFIGHT does with ffa_step
 * (src/firefight_allies.h). Borrowed from OpenCE where it has a rule:
 *   - radar = the motion sensor rule: a unit shows when it fires or throws a grenade, or moves at |v|^2 >= motion_sensor_velocity_sensitivity, within
 *     motion_sensor_range, height ignored in multiplayer (interface/motion_sensor.c:1011 should_draw_object, :436 the 2D range test; both numbers from
 *     the hud globals tag, interface/hud_definitions.h:111; the bake writes them). A bot knows what the player's motion tracker would show.
 *   - firing positions held for a random time, then another (ai/action_fight.c:84-93 firing_position_timer; the FIREFIGHT bot's FFA_REPOS_* times).
 *   - retreat when hurt, back at a higher mark (ai/action_flee.c:124; FIREFIGHT's FFA_RETREAT_HEALTH / FFA_RETREAT_RESUME).
 * NO DISTANCE CAP: none of the campaign's gates applies. Sight = field of view + a clear ray, at any distance; firing = the held weapon's range
 * (a sniper rifle: the whole map). The campaign gates a match does NOT use: AI_AWAKE_RANGE (level.c), tick_dormancy (gameplay.c), the flat 18 wu sense()
 * reach with perception off (gameplay.c), GP_SENSE_BUDGET 4 (gameplay.c), FFA_SIGHT_WU / FFA_ENGAGE_WU 30 (firefight_allies_drive.h, firefight_allies.h).
 * Rays: the caller's budget (*rays, shared by the bots of a tick); a bot spends its rays on its current target first; mp_bots_think turns the first
 * bot each tick so no bot starves. Routes: one A* a tick for the whole match (mp_bots_plan_one), at most one a second per bot, at most
 * MP_BOT_PLAN_EXPAND closed nodes (a cut search walks to the node nearest the goal and plans again).
 * Active camouflage (Parity 2026-11-03): EYES never see an enemy whose camouflage is over half on (ai/actor_perception.c:4183, prop->active_camouflage =
 * active_camouflage > 0.5f at :4066: invisible when prop->enemy); the RADAR still shows it moving or firing, because in a game engine the tracker ignores
 * camouflage (interface/motion_sensor.c:1037 visible = game_engine_running() || !camouflaged).
 * Skill numbers (reaction, aim error and its redraw, field of view, retreat marks, strafe hold) are Scholar's, Lead accepted 2026-11-03, all HYPOTHESIS
 * (no OpenCE source: no bots), tuned on hardware boot against 7 bots. Default skill NORMAL. Aim: the chest on every skill (no head bias). Math: SH4ZAM. */
#ifndef MP_BOT_H
#define MP_BOT_H

#include <stdint.h>
#include <string.h>
#include "sh4zam/shz_sh4zam.h"
#include "mp_engine.h"
#include "mp_nav.h"
#include "weapon.h"   /* WPN_* (the personas' weapon_pref) */
#include "mp_bot_style.h"   /* #169 S2: the personas' pickup / dwell / range rows */
#include "dce_mem.h"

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
#define MP_BOT_NODE_WU 1.0f          /* an item under the bot's feet, and the bot at its goal node (the dwell test), count this near (2D) */
#define MP_BOT_STEP_WU 0.15f         /* a route node counts as reached this near on foot (2D): OpenCE actor_moving.c 2145-2150 (0.25 when thwarted, not kept) */
#define MP_BOT_DRIVE_NODE_WU 3.0f    /* #209: ... by a bot at the wheel (a Warthog at speed passes a node 1 wu off; HYPOTHESIS) */
#define MP_BOT_RIDE_FAR_WU 30.0f     /* #209: a vehicle farther than this is no roam goal (HYPOTHESIS) */
#define MP_BOT_CLIMB_Z 0.25f         /* #227 CLIMB: a node at the end of a ladder link is reached only this near in height too (HYPOTHESIS) */
#define MP_BOT_PAD_LADDER 2u         /* a walk link whose pad has this bit is a ladder */
#define MP_BOT_REACH_Z 1.0f          /* a route node is reached only this near in height (wu) */
#define MP_BOT_CLIMB_TICKS 180       /* #227 CLIMB (b8, Lead): 6 s on one ladder link with no arrival: the route is dropped and planned again (HYPOTHESIS) */
#if defined(WPN_PC_KINDS) && WPN_PC_KINDS >= 2
#define MP_BOT_ITEM_BITS 128         /* Halo PC maps: MP_ITEMS_MAX (112) + MP_BOT_FLIP_ROWS (16) = 128 (four words); vanilla stays 96 */
#else
#define MP_BOT_ITEM_BITS 96          /* items_done covers w->item[0..95], three words: MP_ITEMS_MAX (mp_items.h, 72) must fit (level.c _Static_assert) */
#endif
#define MP_BOT_GRENADE_MIN_WU 6.0f   /* grenade throws between these (HYPOTHESIS) */
#define MP_BOT_GRENADE_MAX_WU 18.0f
#define MP_BOT_GRENADE_TICKS 180     /* one throw every 6 s at most (HYPOTHESIS) */
#define MP_BOT_DANGER_TICKS 45.0f    /* a grenade's danger line: its position to 45 ticks along its velocity (actor_perception.c:4913-4929) */
#define MP_BOT_ESCAPE_WU 3.5f        /* a bot within the danger radius + 3.5 of that line steers away (actions.c:4530-4532 within_escape_radius) */
#define MP_BOT_NOTICE_TICKS 30   /* ticks it perceives a grenade first (actor_perception.c:5421) */
#define MP_BOT_NOTICE_WU 8.0f    /* perceived only this near, in sight (actor_perception.c:5069) */
#define MP_BOT_DANGERS_MAX 8     /* live grenades a bot looks at (level.c MP_LEVEL_DANGERS) */
#define MP_BOT_AVOID_TICKS 30        /* ... for 1 s (Lead 2026-11-03; HYPOTHESIS for action_avoid's run), and again while it is still that near */
#define MP_BOT_GRENADE_COS 0.8660254f /* a throw only with the facing within 30 degrees of it (ACTOR_GRENADE_THROW_MINIMUM_COSINE, actions.c:318) */
#define MP_BOT_NEAR_TRIES 3          /* #40 cause 6 (mp_bot_nearest_seen): a plan's end nodes are the nearest of this many the bot's ray reaches */
#define MP_BOT_NEAR_Z 0.5f           /* wu over feet and node for that ray: the bake's link ray height (tools/assets/mp_nav_bake.py CHEST) */
#define MP_BOT_PLAN_TICKS 30        /* a bot plans at most once a second; a failed plan is retried (or the goal given up) after this */
#define MP_BOT_UNREACH_TICKS 150    /* #227 (b8, Lead): a plan with no route (a void, a ladder the graph lacks) turns the hunt and the type's objective off this long (5 s): it roams */
#define MP_BOT_OFF_LEVEL_D2 1.0e4f   /* added to a start node's distance squared when it is
                                      * more than MP_BOT_REACH_Z above or below the feet */
#define MP_BOT_PLAN_EXPAND 256       /* closed-node cap of one A* (Senior 2026-11-03; Junior measures the ms on hardware) */

enum { MP_BOT_SPAWN, MP_BOT_ROAM, MP_BOT_ENGAGE, MP_BOT_RETREAT, MP_BOT_DEAD };
enum { MP_SKILL_EASY, MP_SKILL_NORMAL, MP_SKILL_HEROIC, MP_SKILL_LEGENDARY, MP_SKILL_COUNT };
enum { MP_ITEM_WEAPON, MP_ITEM_POWER, MP_ITEM_HEALTH, MP_ITEM_AMMO, MP_ITEM_FLIP, MP_ITEM_RIDE };   /* AMMO: an ammo pack, wpn = its gun; wanted only by a bot that is low on that gun (F-MP-BOT-AMMO).
                                                                                     * FLIP (#207, a bot feature): a vehicle on its side or back; respawn_tick = the match player + 1 that claimed it (0 none).
                                                                                     * RIDE (#209): an upright vehicle with a free seat, the same row and claim */
enum { MP_SEAT_FOOT, MP_SEAT_DRIVE, MP_SEAT_RIDE };   /* #209 mp_bot_self_t.seat: on foot, at the wheel, in a gun or passenger seat */
#define MP_BOT_AMMO_VALUE 150u       /* a low bot's want of an ammo pack of one of its guns (HYPOTHESIS: above a weapon 80, under a power item 200) */

/* Bot fire, aim and panic numbers. Near human values, set by hand; there is no OpenCE
 * counterpart. The aim error is an angle in degrees: it grows with the range and with the
 * target's speed, the skill and the persona's accuracy scale it, and a panic doubles it. A
 * fresh aim can miss outright. Shots come in bursts with pauses. A grenade throw has its own
 * error. */
#define MP_BOT_DEG_TO_RAD 0.01745329f    /* one degree in radians */
/* the NORMAL skill's aim_error: the skill multiplies the angle by aim_error / this */
#define MP_BOT_AIM_SKILL_REF 0.08f
#define MP_BOT_AIM_BASE_DEG 1.5f          /* the error at point blank */
#define MP_BOT_AIM_RANGE_DEG 0.25f        /* more per wu of range: 10 wu adds 2.5 degrees */
/* more per wu a second of the target's speed: a runner at 5 wu/s adds 4 degrees */
#define MP_BOT_AIM_SPEED_DEG 0.8f
#define MP_BOT_AIM_MAX_DEG 14.0f          /* the angle stops growing here */
#define MP_BOT_MISS_CHANCE 0.06f          /* a fresh aim misses this often ... */
/* ... by this much sideways (a chest is about 0.4 wu across) */
#define MP_BOT_MISS_WU 1.2f
#define MP_BOT_PANIC_AIM_MUL 2.0f         /* the aim error while panicking */
#define MP_BOT_BURST_MIN_TICKS 12         /* a burst of fire lasts 0.4 s to 1 s */
#define MP_BOT_BURST_MAX_TICKS 30
#define MP_BOT_PAUSE_MIN_TICKS 10         /* then no fire for 0.33 s to 0.8 s */
#define MP_BOT_PAUSE_MAX_TICKS 24
#define MP_BOT_GRENADE_ERR_DEG 4.0f       /* the error of a throw */
#define MP_BOT_GRENADE_POOR_CHANCE 0.3f   /* this share of throws is poor: the error grows by ... */
#define MP_BOT_GRENADE_POOR_DEG 12.0f     /* ... this many degrees */
/* a drop of this much health (of 1) in one tick starts a panic */
#define MP_BOT_PANIC_HIT 0.2f
#define MP_BOT_PANIC_SHIELD 0.25f         /* or a hit with the shield under this */
#define MP_BOT_PANIC_TICKS 30             /* 1 s of panic: strafe away, back off, aim worse */
#define MP_BOT_PANIC_BACK_WU 1.0f         /* a panic also steps this far back from the target */
#define MP_BOT_PERCENT_SCALE 0.01f        /* a percent (0 to 100) as a fraction */
#define MP_BOT_HALF_CHANCE 0.5f           /* a fair coin: a draw under this picks the first side */
#define MP_BOT_DIR_MIN_WU 1.0e-3f         /* a step shorter than this has no direction */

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

/* Personalities (hardware note 5; Scholar's table, docs/archive/multiplayer/MP_BOT_PERSONALITIES.md, Lead GO 2026-11-03; HYPOTHESIS, no OpenCE source: no bots).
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
 *                 Ranger's sniper is left out while mp_bot_gun.h refuses the sniper (he falls to the pistol, as the table says).
 * Quirks (F-MP-BOT-QUIRKS, docs/archive/multiplayer/MP_BOT_QUIRKS_DESIGN.md; flavour only, never a new skill; all HYPOTHESIS):
 *   walk_pct      %: of the run speed while no target (ROAM / SPAWN); 100 = runs (0 reads as 100)
 *   teabag        most crouch pairs after a kill (3 .. teabag drawn per kill; 0 = never): only within MP_BOT_TEABAG_START_WU of the corpse, and only when safe
 *   hop           %: a strafe segment or a chase leg starts with a hop (jump a lot); the strafe segments are also a third as long
 *   hold          x15 ticks a retreat stays after the shield is back (a coward holds its cover)
 *   notice_pct    %: of the skill's react / notice ticks (a byte; the skill still sets the base, so difficulty is unchanged)
 *   flags         MP_Q_RECKLESS: the teabag ignores the safety gate; MP_Q_CHARGE: closes to melee, no standoff, no strafe; MP_Q_FLANK, MP_Q_OBJECTIVE: phase 2, unread;
 *                 MP_Q_ROCKETHOP: with the rocket in hand in a fight it hops every MP_BOT_ROCKET_HOP_MIN .. MAX ticks (#169 S5) */
#define MP_PERSONA_NONE 0xFF        /* no persona: the skill row alone (every field neutral) */
#define MP_PERSONA_COUNT 14
#define MP_Q_RECKLESS 1u
#define MP_Q_CHARGE 2u
#define MP_Q_FLANK 4u               /* phase 2: no code reads it yet */
#define MP_Q_OBJECTIVE 8u           /* phase 2: no code reads it yet (the bot has no objective input) */
#define MP_Q_ROCKETHOP 16u
/* #169 S5 (Scholar's human-bot spec item 3, her 'hopping around looking for losers to blow up with rockets'; HYPOTHESIS, no bots in OpenCE): the rocket's own splash
 * hurts its shooter, so no rocket shot at a target under MP_BOT_ROCKET_MIN_WU (it backs off to it); a rocket hopper hops 0.7 .. 1.1 s apart in the fight. */
#define MP_BOT_ROCKET_MIN_WU 5.0f
#define MP_BOT_ROCKET_HOP_MIN 21
#define MP_BOT_ROCKET_HOP_MAX 33
#define MP_BOT_TEABAG_START_WU 8.0f  /* a kill this near the bot is worth the walk to the corpse */
#define MP_BOT_TEABAG_NEAR_WU 1.5f   /* the toggles start this close to the corpse (2D) */
#define MP_BOT_TEABAG_HALF_TICKS 6   /* down 6 ticks, up 6 ticks per pair */
#define MP_BOT_TEABAG_COOL_TICKS 600 /* 20 s from a kill that started a sequence to the next one */
#define MP_BOT_TEABAG_GIVEUP_TICKS 240 /* 8 s: the walk to the corpse and the whole sequence end by then */
#define MP_BOT_BLIND_TICKS 20        /* CLOWN: 0.7 s without a new target after a hit it did not see coming */
#define MP_BOT_BLIND_REARM_TICKS 150
#define MP_BOT_HOP_COOL_TICKS 45     /* a hop at most every 1.5 s */
#define MP_BOT_MELEE_WU 1.5f         /* MP_Q_CHARGE closes to this and stays */
#define MP_BOT_SWORD_WU 0.8f         /* a bot with the sword closes to this: in its blade's reach */
#define MP_PREF_NONE 0xFF
#define MP_BOT_POWER_EARLY_TICKS 300   /* 10 s (Scholar: leaders go back to the pad 10 s before it returns) */
#define MP_BOT_FOLLOW_WU 4.0f          /* a follower closer than this to its mate holds */
#define MP_BOT_WANDER_TRIES 8          /* random nodes drawn for one inside roam_radius, else the anchor */
#define MP_BOT_SEEK_AGGR 60            /* #228 SEEK: a persona this aggressive (no camper, no VULTURE) heads for the enemy side with no target: Zealot, Ultra, Tango, Teabagger, Jumper, Zerger */
#define MP_BOT_POWER_FIRST_WU 30.0f    /* #233: a hunt takes a wanted power item first when it is nearer than the hunt point or within this */
/* Issue #40 (Parity b2, bloodgulch: 2 of 7 bots stood 2+ min in one spot). HYPOTHESIS numbers, no OpenCE source (no bots). */
#define MP_BOT_WATCH_TICKS 150         /* a cautious persona (aggression < 50) that lost sight holds and watches this long (5 s), then hunts: the radar kept the target known for ever */
#define MP_BOT_STUCK_TICKS 60          /* alive, not SPAWN, and no 0.5 wu of progress for 2 s: a stand-still (mp_bot_stuck) */
#define MP_BOT_STUCK_WU 0.5f
#define MP_BOT_WALL_HOLD_TICKS 150      /* #40: a chase that was BLOCKED stands and fires this long (5 s) before it walks at the target again: the target is where no route goes (a deck above, a pocket below) */
#define MP_BOT_PUSH_TICKS 60           /* #256 (2026-11-10, 1 s; 2026-11-14: 2 s, bots and enemies alike): a walk pushing against something with no 0.5 wu of progress for 2 s is BLOCKED (MP_BOT_STUCK_TICKS names a hold) */
#define MP_BOT_UNSTICK_TRIES 8         /* #256: the random ways an unstick tries, 45 degrees apart from a random start */
#define MP_BOT_UNSTICK_TICKS 20        /* a blocked walk: the route and goal are dropped and it walks 2 wu for 0.67 s (mp_bot_unstick_kind: over, under, around), then plans again */
enum { MP_UNSTICK_HOP, MP_UNSTICK_CROUCH, MP_UNSTICK_AROUND };   /* #169 S1: the recoveries of a life in turn (a player hops a lip, crouches under a pipe, then turns away) */
static inline unsigned mp_bot_unstick_kind(unsigned stuck_n) { return stuck_n ? (stuck_n - 1u) % 3u : MP_UNSTICK_AROUND; }
enum { MP_STUCK_NONE, MP_STUCK_BLOCKED, MP_STUCK_FOLLOW, MP_STUCK_WATCH, MP_STUCK_HOLD };   /* why it stood still (the level's BOT stuck row); only BLOCKED is a fault it recovers from */
enum { MP_STICK_NONE, MP_STICK_FOLLOW, MP_STICK_LEAD };

typedef struct {
    uint8_t aggression, roam_radius, accuracy, retreat_hp, grenade_rate, power_timer, stick, camper;
    uint8_t pref[4];
    uint8_t walk_pct, teabag, hop, hold, notice_pct, flags;   /* the quirks (above) */
} mp_bot_persona_t;   /* 18 B */

/* Row i of the table (rodata, no state), NULL past it (MP_PERSONA_NONE). */
static inline const mp_bot_persona_t *mp_bot_persona_row(unsigned i) {
    static const mp_bot_persona_t rows[MP_PERSONA_COUNT] = {
        /* aggr roam acc  ret  gren pow stick camp  pref                                                              walk tea hop hold notice flags */
        { 90, 60,  90,  20,  30,  1, MP_STICK_NONE,   0, { WPN_ROCKET, WPN_SHOTGUN, WPN_PISTOL, WPN_PLASMA_RIFLE }, 100, 0, 0, 0, 100, MP_Q_ROCKETHOP }, /* 1 Zealot: hunts, close range */
        { 60, 40,  80,  50,  40,  1, MP_STICK_LEAD,   0, { WPN_PISTOL, WPN_ROCKET, WPN_PLASMA_RIFLE, WPN_RIFLE }, 100, 0, 0, 0, 100, 0 },            /* 2 Ultra: mid range, leads */
        { 40, 20,  85,  60,  20,  1, MP_STICK_NONE,   1, { WPN_PISTOL, WPN_PLASMA_RIFLE, MP_PREF_NONE, MP_PREF_NONE }, 100, 0, 0, 0, 100, 0 },       /* 3 Ranger: high ground camper */
        { 80, 50, 120,  30,  70,  0, MP_STICK_FOLLOW, 0, { WPN_SHOTGUN, WPN_RIFLE, MP_PREF_NONE, MP_PREF_NONE }, 100, 0, 0, 0, 100, 0 },             /* 4 Bravo: charges, sprays */
        { 50, 35, 100,  50,  50,  0, MP_STICK_FOLLOW, 0, { WPN_PISTOL, WPN_NEEDLER, WPN_PLASMA_PISTOL, MP_PREF_NONE }, 100, 0, 0, 0, 100, 0 },       /* 5 Echo: kites */
        { 30, 70, 130,  70,  60,  0, MP_STICK_NONE,   0, { WPN_PLASMA_PISTOL, MP_PREF_NONE, MP_PREF_NONE, MP_PREF_NONE }, 100, 0, 0, 0, 100, 0 },    /* 6 Kilo: whatever is nearest, wanders */
        { 70, 45, 110,  40,  80,  1, MP_STICK_NONE,   0, { WPN_ROCKET, WPN_SNIPER, MP_PREF_NONE, MP_PREF_NONE }, 100, 0, 0, 0, 100, MP_Q_ROCKETHOP },  /* 7 Tango: splash */
        /* the quirk personas (Scholar's names, docs/archive/multiplayer/MP_BOT_QUIRKS_DESIGN.md; Ranger is the one camper) */
        { 30, 60, 100,  40,  20,  0, MP_STICK_NONE,   0, { WPN_PISTOL, WPN_RIFLE, MP_PREF_NONE, MP_PREF_NONE },                 55, 0, 0, 0, 100, 0 },                /* 8 Walker: strolls the lane, calm until shot */
        { 65, 45,  95,  45,  30,  0, MP_STICK_NONE,   0, { WPN_PISTOL, WPN_PLASMA_RIFLE, MP_PREF_NONE, MP_PREF_NONE },          100, 5, 0, 0, 100, 0 },               /* 9 Teabagger: competent, taunts only when safe */
        { 60, 55, 120,  40,  30,  0, MP_STICK_NONE,   0, { WPN_SHOTGUN, WPN_PISTOL, MP_PREF_NONE, MP_PREF_NONE },               100, 0, 70, 0, 100, 0 },              /* 10 Jumper: jittery, hops, bad aim */
        { 20, 30, 100,  80,  50,  0, MP_STICK_NONE,   0, { WPN_PISTOL, WPN_NEEDLER, MP_PREF_NONE, MP_PREF_NONE },               100, 0, 0, 4, 100, 0 },               /* 11 Coward: breaks early, holds cover 2 s, back at full shield */
        { 100, 70, 110,  0,  10,  0, MP_STICK_NONE,   0, { WPN_SHOTGUN, WPN_ROCKET, MP_PREF_NONE, MP_PREF_NONE },               100, 0, 0, 0, 100, MP_Q_CHARGE | MP_Q_ROCKETHOP }, /* 12 Zerger: charges, never retreats */
        { 55, 40, 100,  35,  30,  0, MP_STICK_NONE,   0, { WPN_PISTOL, MP_PREF_NONE, MP_PREF_NONE, MP_PREF_NONE },              100, 0, 0, 0, 100, MP_Q_OBJECTIVE },  /* 13 Objective Hog: tunnel vision (phase 2: flag unread, plays a plain hunter) */
        { 25, 100, 135,  30,  40,  0, MP_STICK_NONE,   0, { MP_PREF_NONE, MP_PREF_NONE, MP_PREF_NONE, MP_PREF_NONE },            100, 5, 0, 0, 250, MP_Q_RECKLESS },   /* 14 Clown: oblivious and arrogant */
    };
    return i < MP_PERSONA_COUNT ? &rows[i] : NULL;
}
_Static_assert(MP_STYLE_ROWS == MP_PERSONA_COUNT, "one style row a persona (mp_bot_style.h)");
#define MP_BOT_VULTURE_NEAR_WU 4.0f    /* #169 S2: a VULTURE watches the power spot from a node 4..12 wu off it (not on it), the highest */
#define MP_BOT_VULTURE_FAR_WU 12.0f
#define MP_BOT_STEAL_WU 3.0f           /* #169 S6: the enemy this near the watched power spot the tick its item goes took it */
#define MP_BOT_STEAL_TICKS 300         /* #169 S6: a VULTURE hunts the taker first this long (10 s; Scholar: she kills the holder within 10 s) */

typedef struct {   /* one player of the match (the human or a bot), by player index */
    float pos[3], vel[3];   /* feet; wu a second */
    int8_t team;            /* mp team; FFA: the player's own index */
    uint8_t alive, firing;  /* firing: trigger held or a grenade throw running (motion_sensor.c:1018) */
    uint8_t camo;           /* active camouflage > 0.5 (actor_perception.c:4066) */
    uint8_t noise;          /* the held weapon's firing noise, an OpenCE ai sound volume (MP_SOUND_*: weapon_definitions.h:126 firing_noise, weapons.c:2870) */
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
    uint16_t id;            /* 1 and up, one per grenade spawn, never reused soon; 0 none */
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
    uint8_t stuck_watch;                      /* #40: 1 the bodies really move (the level): mp_bot_stuck watches the progress; 0 (the brain's host tests with still bodies) never */
    uint8_t kit[2];                           /* #560: the match's spawn guns (mp_loadout.h; 0xFF none): a bot knows them as well as the Halo CE kit (the strange-gun test) */
} mp_bot_world_t;

typedef struct {   /* the bot's own body, the level's numbers */
    float facing[3];        /* unit look vector */
    float health, shield;   /* 0..1 */
    float range, fight;     /* held weapon: firing range and the range it likes to fight from, wu */
    uint8_t grenades;       /* frags in hand (0 while a throw runs) */
    uint8_t hurt;           /* body damage this tick (current_body_damage > 0): no throw (actions.c:3326-3331) */
    uint8_t gun[2];         /* WPN_* in hand and holstered (MP_PREF_NONE a free slot): the ammo it asks for (mp_bot_inv.h) */
    uint8_t low;            /* 0 fine, 1 both guns under a magazine, 2 both dry: walks to ammo, a dry fight is broken off (mp_bot_inv.h mp_inv_low) */
    uint8_t carry;          /* holds the flag, the ball or a hill token: a teabag never starts or goes on (the level's mode state fills it) */
    uint8_t seat;           /* #209 MP_SEAT_*: the level's seat of its body */
    uint8_t hold;           /* #229: at the wheel, a mate walks to its vehicle: it waits (no move, no stuck watch) */
} mp_bot_self_t;

typedef struct {
    uint8_t state, skill;
    int8_t self, target;
    uint8_t target_eyes, need_route, route_n, route_i;
    uint8_t route_more, plan_failed;  /* the route stops short of goal_node (cut at MP_BOT_ROUTE or by the expansion cap); the last plan found no route */
    int16_t goal_node, goal_item, skip_item;   /* skip_item: the item whose route failed, passed over until a plan succeeds */
    float goal_pos[3];              /* the goal goal_node was found for (mp_nav_nearest only when it moves) */
    int32_t plan_tick;              /* no plan before this tick */
    int32_t unreach_until;          /* #227: no hunt, no objective before this tick (mp_bot_no_route) */
    float known[3];                 /* the target's last sensed position */
    float aim_err[3];
    float strafe;
    int32_t known_tick, eyes_tick, react_tick, state_tick, repos_tick, grenade_tick;
    uint8_t persona;                /* mp_bot_personas row, MP_PERSONA_NONE (the level sets it after mp_bot_init) */
    int8_t follow;                  /* Team Slayer: the mate it follows (mp_bots_think), MP_NONE */
    int16_t anchor;                 /* nav node its wander centres on (set at each spawn), MP_NAV_NONE */
    uint32_t items_done[MP_BOT_ITEM_BITS / 32];   /* Lead ruling B: bit i = it stood on w->item[i] (a bot takes nothing, the item stays for the human); not
                                                   * wanted again until the spot refills (mp_bots_item_refill). Kept across its deaths: spot state, not unit state */
    uint32_t items_unreach[MP_BOT_ITEM_BITS / 32];   /* #40 cause 5: bit i = its plan to w->item[i] found no route (one-way drops); not wanted again this life
                                                      * (skip_item alone forgot it on the next plan, so two such items took turns) */
    uint32_t rng;
    uint16_t dry_ticks;             /* ticks of a dry retreat with no ammo, gun or pack to walk to (MP_BOT_DRY_GIVEUP_TICKS)  */
    uint8_t gun[2], low;            /* the level's mp_bot_self_t.gun / low of this tick (mp_bot_think): ammo asked for, how badly */
    uint8_t seat, carry;            /* #209: mp_bot_self_t.seat / carry of this tick (the padding before avoid_tick: no byte more) */
    int32_t avoid_tick;             /* steering away from a grenade until this tick (mp_bot_avoid) */
    int32_t notice_tick;            /* a target known by radar or hearing only is not turned to before this tick */
    float avoid_from[3];            /* the nearest point of its danger line */
    /* quirks (mp_bot_killed / mp_bot_teabag, mp_bot_think): 12 + 24 + 1 = 37 B, 40 with the alignment */
    float tb_pos[3];                /* the corpse it teabags */
    int32_t tb_tick, tb_end, tb_cool;   /* the tick the toggles began (-1 still walking to the corpse); the sequence is over by here; no new sequence before here */
    int32_t hold_until, hop_tick, blind_until, wall_until;   /* wall_until: #40, no hunt walk before this tick (a BLOCKED chase) */
    uint8_t tb_n;                   /* crouch pairs still to do (0 = no sequence) */
    uint8_t stuck_why;              /* #40: MP_STUCK_* of the stand-still now (NONE while it makes progress); stuck_n: blocked recoveries this life */
    uint8_t stuck_n, stuck_walk;    /* stuck_walk: ticks it walked since the last progress (a hold before a walk does not count) */
    uint8_t unstick_kind;           /* #256: MP_UNSTICK_* of the walk now (a hop or crouch whose way is shut turns AROUND) */
    float stuck_ref[2];            /* where the last 0.5 wu of progress ended, and when */
    int32_t stuck_tick, unstick_until;
    int32_t dwell_until;            /* #169 S2: it stands at the wander node it reached until here (0: not stopped there yet) */
    float unstick_dir[2];
    float local_ref[2];             /* #40 cause 2 (mp_bot_local_blocked): where the short fight move's last MP_BOT_LOCAL_TICKS window began, when, the last tick it was asked */
    int32_t local_tick, local_last, side_until;   /* side_until: a back-off into a wall sidesteps until here */
    int32_t climb_tick;             /* #227 CLIMB: the tick its current ladder link began (0: not on one) */
    uint8_t local_kind, local_flips;   /* MP_LOCAL_* being watched; windows in a row with no progress (0 after one with progress) */
    int16_t watch_item;             /* #169 S6: the power item a VULTURE watches (mp_bot_set_anchor), -1 none */
    uint8_t watch_present;          /* its present of the last tick */
    int8_t steal;                   /* the enemy that took it (mp_bot_steal), MP_NONE; hunted first until steal_until */
    int32_t steal_until;
    /* Fire rhythm, panic and grenade error. */
    /* the burst of fire under way ends here, 0 when none is under way */
    int32_t burst_until;
    /* no fire before this tick, after a burst */
    int32_t pause_until;
    int32_t panic_until;                /* panicking until this tick */
    float last_health;                  /* the health of the last tick (a drop starts a panic) */
    int8_t panic_side;                  /* -1 or 1: the side a panic strafes to */
    /* the error of the grenade throw in hand, added to where the target was known */
    float throw_off[3];
    int16_t route_from;             /* the node its route starts from (the first link's near end) */
    uint16_t shut[MP_NAV_SHUT];     /* route links it was BLOCKED on this life, link index + 1 */
    uint16_t route[MP_BOT_ROUTE];
    uint16_t seen_id;               /* mp_danger_t.id of the grenade it is timing, 0 none */
    uint16_t seen_tick;             /* the low 16 bits of the tick it first perceived seen_id */
} mp_bot_t;

typedef struct {
    float move_to[3], aim_at[3];
    uint8_t move, aim, fire, grenade;
    uint8_t crouch, hop;   /* quirks: hold the crouch this tick (a teabag); ask the body for one hop (the level checks the room) */
    uint8_t jump;          /* one forward jump over a lip (the level checks the head room) */
    int8_t climb;          /* #227 CLIMB: +1 / -1 on a ladder link going up / down (the level gives the mover the look up / down), 0 not */
} mp_bot_out_t;

static inline float mp_bot_rand(mp_bot_t *b) {   /* xorshift32, [0, 1) */
    uint32_t x = b->rng ? b->rng : 0x9e3779b9u;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    b->rng = x;
    return (float)(x >> 8) * (1.0f / 16777216.0f);
}

static inline void mp_bot_init(mp_bot_t *b, int self, int skill, uint32_t seed) {
    dce_memset(b, 0, sizeof(*b));
    b->self = (int8_t)self;
    b->skill = (uint8_t)(skill >= 0 && skill < MP_SKILL_COUNT ? skill : MP_SKILL_NORMAL);
    b->target = MP_NONE;
    b->persona = MP_PERSONA_NONE;
    b->follow = MP_NONE;
    b->anchor = MP_NAV_NONE;
    b->goal_node = MP_NAV_NONE;
    b->goal_item = -1;
    b->skip_item = -1;
    b->watch_item = -1;
    b->steal = MP_NONE;
    b->route_from = MP_NAV_NONE;
    b->goal_pos[0] = 3.4e38f;
    b->state = MP_BOT_DEAD;
    b->strafe = 1.0f;
    b->rng = seed ? seed : 1u;
}

static inline shz_vec3_t mp_bot_v(const float p[3]) { return shz_vec3_init(p[0], p[1], p[2]); }
static inline shz_vec3_t mp_bot_eye(const float p[3]) { return shz_vec3_init(p[0], p[1], p[2] + MP_BOT_EYE_WU); }

static inline const mp_bot_persona_t *mp_bot_persona(const mp_bot_t *b) { return mp_bot_persona_row(b->persona); }
static inline const mp_bot_style_t *mp_bot_style(const mp_bot_t *b) { return mp_bot_style_row(b->persona); }   /* #169 S2, NULL with no persona */
static inline unsigned mp_bot_seat_pref(const mp_bot_t *b) { const mp_bot_seat_t *s = mp_bot_seat_row(b->persona); return s ? s->seat : MP_SEATPREF_ANY; }   /* #229 */

/* How long a target not sensed is still known: MP_BOT_MEMORY_TICKS, x (1 + 3 x aggression) with a persona. */
static inline int32_t mp_bot_memory(const mp_bot_t *b) {
    const mp_bot_persona_t *p = mp_bot_persona(b);
    return p ? MP_BOT_MEMORY_TICKS + MP_BOT_MEMORY_TICKS * 3 * (int32_t)p->aggression / 100 : MP_BOT_MEMORY_TICKS;
}

/* The Halo CE kind a gun plays like in the bots' kind rules (rocket splash, power items,
 * persona preferences): a Halo 2 gun its stand-in, a Halo CE gun itself. */
static inline unsigned mp_bot_kind_ce(unsigned kind) {
#if WPN_H2_KINDS
    return weapon_h2_standin(kind);
#else
    return kind;
#endif
}

/* The persona's weight on an item of weapon kind wpn: x3, x2, x1.5, x1.25 by its place in pref, 1 otherwise (and with no persona). */
static inline float mp_bot_pref_mul(const mp_bot_persona_t *p, unsigned wpn) {
    static const float mul[4] = { 3.0f, 2.0f, 1.5f, 1.25f };
    if (!p || wpn == MP_PREF_NONE) return 1.0f;
    const unsigned ce = mp_bot_kind_ce(wpn);
    for (int k = 0; k < 4; k++)
        if (p->pref[k] == ce)
            return mul[k];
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

/* The skill's reaction / notice ticks x the persona's notice_pct (a byte, 255 at most): a clown sees late; the skill still sets the base, so the difficulty is unchanged. */
static inline int32_t mp_bot_react(const mp_bot_t *b) {
    const int32_t t = mp_bot_skill(b->skill).react_ticks;
    const mp_bot_persona_t *p = mp_bot_persona(b);
    if (!p || !p->notice_pct || p->notice_pct == 100) return t;
    return t * p->notice_pct / 100;
}

static inline int mp_bot_q(const mp_bot_t *b, unsigned flag) {
    const mp_bot_persona_t *p = mp_bot_persona(b);
    return p && (p->flags & flag);
}

/* Walking speed in %: a walker strolls while it has no target (the level multiplies its step). */
static inline unsigned mp_bot_speed_pct(const mp_bot_t *b) {
    const mp_bot_persona_t *p = mp_bot_persona(b);
    return p && p->walk_pct && b->target == MP_NONE ? p->walk_pct : 100u;
}

/* The level, when this bot killed a player (mp_level_died, F-MP-BOT-QUIRKS): a teabagger with the corpse within MP_BOT_TEABAG_START_WU starts a sequence of
 * 3 .. teabag pairs; none within MP_BOT_TEABAG_COOL_TICKS of the last one. A counter and a position, no other state. */
static inline void mp_bot_killed(mp_bot_t *b, const float me[3], const float victim[3], int32_t tick) {
    const mp_bot_persona_t *p = mp_bot_persona(b);
    if (!p || p->teabag < 3 || tick < b->tb_cool) return;
    if (shz_vec2_distance_sqr(shz_vec2_init(me[0], me[1]), shz_vec2_init(victim[0], victim[1])) > MP_BOT_TEABAG_START_WU * MP_BOT_TEABAG_START_WU || shz_fabsf(me[2] - victim[2]) > 2.0f * MP_BOT_EYE_WU) return;
    unsigned n = 3u + (unsigned)(mp_bot_rand(b) * (float)(p->teabag - 2));
    if (n > p->teabag) n = p->teabag;
    b->tb_n = (uint8_t)n;
    b->tb_tick = -1;
    dce_memcpy(b->tb_pos, victim, sizeof(b->tb_pos));
    b->tb_end = tick + MP_BOT_TEABAG_GIVEUP_TICKS;
    b->tb_cool = tick + MP_BOT_TEABAG_COOL_TICKS;
}

/* Hearing a shot (OpenCE: weapons.c:2870 ai_handle_unit_effect(owner, shooting, the trigger's firing_noise) -> ai.c:1433 -> actors.c:4041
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
    const float len = shz_vec3_magnitude(d);   /* zero-safe (tests/test_zero_vector.py) */
    if (len > 1.0f && shz_vec3_dot(d, mp_bot_v(s->facing)) < mp_bot_skill(b->skill).fov_cos * len) return 0;
    (*rays)--;
    const float pa[3] = { a.x, a.y, a.z }, pe[3] = { e.x, e.y, e.z };
    return w->los(w->user, pa, pe) != 0;
}

/* #169 S6 (Scholar's VULTURE, her addendum: she waits near the power spot, another player takes it, she kills the holder within 10 s): the tick the watched
 * item goes, the nearest living enemy within MP_BOT_STEAL_WU of the spot took it. It becomes the target, known there but not seen yet (the notice delay of a
 * heard one), and mp_bot_sense keeps it over a nearer enemy until steal_until, its death or the bot's. HYPOTHESIS (no bots in OpenCE); the brain's own state. */
static inline void mp_bot_steal(mp_bot_t *b, const mp_bot_world_t *w) {
    if (b->steal != MP_NONE && (w->tick >= b->steal_until || !mp_bot_is_enemy(w, b, b->steal))) b->steal = MP_NONE;
    if (b->watch_item < 0 || b->watch_item >= w->item_count) return;
    const mp_item_t *it = &w->item[b->watch_item];
    const int went = b->watch_present && !it->present;
    b->watch_present = it->present;
    if (!went) return;
    int pick = MP_NONE;
    float best = MP_BOT_STEAL_WU * MP_BOT_STEAL_WU;
    for (int j = 0; j < w->count; j++)
        if (mp_bot_is_enemy(w, b, j)) { const float d = shz_vec3_distance_sqr(mp_bot_v(w->body[j].pos), mp_bot_v(it->pos)); if (d <= best) { best = d; pick = j; } }
    if (pick == MP_NONE) return;
    b->steal = (int8_t)pick; b->steal_until = w->tick + MP_BOT_STEAL_TICKS;
    if (b->target != pick) { b->target = (int8_t)pick; b->target_eyes = 0; b->react_tick = INT32_MAX; b->notice_tick = w->tick + mp_bot_react(b); b->eyes_tick = w->tick - MP_BOT_MEMORY_TICKS - 1; }
    dce_memcpy(b->known, w->body[pick].pos, sizeof(b->known));
    b->known_tick = w->tick;
}

/* What the bot knows this tick: keeps or switches its target. */
static inline void mp_bot_sense(mp_bot_t *b, const mp_bot_world_t *w, const mp_bot_self_t *s, int *rays) {
    const float *me = w->body[b->self].pos;
    int best = MP_NONE, best_eyes = 0;
    float best_d = 3.4e38f, cur_d = 3.4e38f;
    int cur_sensed = 0, cur_eyes = 0, steal_sensed = 0, steal_eyes = 0;
    for (int pass = 0; pass < 2; pass++)   /* the current target (and a VULTURE's taker) first: it gets the rays */
        for (int j = 0; j < w->count; j++) {
            if ((pass == 0) != (j == b->target || j == b->steal) || !mp_bot_is_enemy(w, b, j)) continue;
            const int eyes = mp_bot_sees(w, b, s, j, rays);
            if (!eyes && !mp_bot_on_radar(w, me, &w->body[j]) && !mp_bot_hears(w, b, s, &w->body[j])) continue;
            const float d = shz_vec3_distance(mp_bot_v(me), mp_bot_v(w->body[j].pos)) + (eyes ? 0.0f : 1.0e6f);   /* seen beats heard */
            if (j == b->target) { cur_sensed = 1; cur_eyes = eyes; cur_d = d; }
            if (j == b->steal) { steal_sensed = 1; steal_eyes = eyes; }
            if (d < best_d) { best_d = d; best = j; best_eyes = eyes; }
        }
    const int fresh_target = b->target == MP_NONE || !mp_bot_is_enemy(w, b, b->target) || w->tick - b->known_tick > mp_bot_memory(b);
    int pick = MP_NONE, eyes = 0;
    if (cur_sensed && !(best != b->target && best_d < cur_d * MP_BOT_SWITCH)) { pick = b->target; eyes = cur_eyes; }
    else if (best != MP_NONE) { pick = best; eyes = best_eyes; }
    if (steal_sensed) { pick = b->steal; eyes = steal_eyes; }   /* #169 S6: the taker over a nearer enemy */
    if (pick == MP_NONE) {
        if (fresh_target) b->target = MP_NONE;   /* forgotten (or dead): nothing known */
        return;
    }
    const int changed = pick != b->target || fresh_target;
    if (eyes && (changed || w->tick - b->eyes_tick > MP_BOT_MEMORY_TICKS)) b->react_tick = w->tick + mp_bot_react(b);
    else if (changed) {   /* heard / radar only: no shot until the eyes find it, and no turn toward it until it is noticed (OpenCE acknowledgement: a new prop is
                           * unacknowledged -> becoming_acknowledged for its reaction time, actor_perception.c:1460-1475; ADAPT: the skill's react_ticks, Parity 11-03) */
        b->react_tick = INT32_MAX;
        b->notice_tick = w->tick + mp_bot_react(b);
    }
    if (changed && !eyes) b->eyes_tick = w->tick - MP_BOT_MEMORY_TICKS - 1;
    if (changed) {   /* a new fight: a persona opens it with a grenade grenade_rate % of the time */
        const mp_bot_persona_t *p = mp_bot_persona(b);
        if (p && mp_bot_rand(b) * 100.0f >= (float)p->grenade_rate && b->grenade_tick < w->tick + MP_BOT_GRENADE_TICKS) b->grenade_tick = w->tick + MP_BOT_GRENADE_TICKS;
    }
    b->target = (int8_t)pick;
    dce_memcpy(b->known, w->body[pick].pos, sizeof(b->known));
    b->known_tick = w->tick;
    b->target_eyes = (uint8_t)eyes;
    if (eyes) b->eyes_tick = w->tick;
}

/* The link from node `from` to node `to`, or NULL; the node's own links (a few) */
static inline const mp_nav_link_t *mp_bot_link_between(const mp_nav_t *nav, unsigned from,
                                                       unsigned to) {
    if (from >= nav->node_count || to >= nav->node_count) return NULL;
    const mp_nav_node_t *n = &nav->nodes[from];
    for (unsigned k = n->first; k < (unsigned)n->first + n->count && k < nav->link_count; k++) {
        if (nav->links[k].to == to) return &nav->links[k];
    }
    return NULL;
}

/* #227 CLIMB: 1 when the route link from -> to is a ladder link (walk link, pad bit 1) */
static inline int mp_bot_climb_link(const mp_nav_t *nav, unsigned from, unsigned to) {
    const mp_nav_link_t *l = mp_bot_link_between(nav, from, to);
    if (!l) return 0;
    return l->kind == MP_LINK_WALK && (l->pad & MP_BOT_PAD_LADDER);
}

/* A plain walk link's node, 2D near the body but over MP_BOT_REACH_Z above or below its feet:
 * the body stands on another level and cannot walk up or down to it. Drops, jumps and ladders
 * keep their own arrival rule. */
static inline int mp_bot_other_level(const mp_nav_t *nav, const mp_bot_t *b, const float node[3],
                                     const float me[3]) {
    if (shz_fabsf(node[2] - me[2]) <= MP_BOT_REACH_Z) return 0;
    if (b->route_i == 0) return 1;
    const unsigned from = b->route[b->route_i - 1];
    const mp_nav_link_t *l = mp_bot_link_between(nav, from, b->route[b->route_i]);
    if (!l) return 0;
    return l->kind == MP_LINK_WALK && !(l->pad & MP_BOT_PAD_LADDER);
}

/* The route to a goal: asks for a plan when the goal node changes (mp_bot_plan, the caller's A* budget); until then it steers straight. */
static inline void mp_bot_go(mp_bot_t *b, const mp_bot_world_t *w, const float goal[3], mp_bot_out_t *o) {
    o->move = 1;
    dce_memcpy(o->move_to, goal, sizeof(o->move_to));
    if (!w->nav || !w->nav->node_count) return;
    if (goal[0] != b->goal_pos[0] || goal[1] != b->goal_pos[1] || goal[2] != b->goal_pos[2]) {   /* goal moved: find its node (cached otherwise) */
        dce_memcpy(b->goal_pos, goal, sizeof(b->goal_pos));
        const int gn = mp_nav_nearest(w->nav, goal);
        if (gn != b->goal_node) { b->goal_node = (int16_t)gn; b->need_route = 1; }   /* the old route is kept until the new one lands */
    }
    const float *me = w->body[b->self].pos;
    while (b->route_i < b->route_n) {
        const float *p = w->nav->nodes[b->route[b->route_i]].pos;
        const int climb = b->route_i > 0 && mp_bot_climb_link(w->nav, b->route[b->route_i - 1], b->route[b->route_i]);
        const float reach = b->seat == MP_SEAT_DRIVE ? MP_BOT_DRIVE_NODE_WU : climb ? MP_BOT_NODE_WU : MP_BOT_STEP_WU;   /* on a ladder the body is held at its face, off the shaft's xy */
        if (shz_vec2_distance_sqr(shz_vec2_init(p[0], p[1]), shz_vec2_init(me[0], me[1])) > reach * reach) break;
        if (mp_bot_other_level(w->nav, b, p, me)) {
            b->need_route = 1;   /* under or over the node: plan again from where it stands */
            break;
        }
        if (climb && shz_fabsf(p[2] - me[2]) > MP_BOT_CLIMB_Z) break;   /* #227 CLIMB: a ladder's ends lie above each other */
        b->route_i++;
    }
    if (b->route_i < b->route_n) dce_memcpy(o->move_to, w->nav->nodes[b->route[b->route_i]].pos, sizeof(o->move_to));
    else if (b->route_more) { b->route_more = 0; b->need_route = 1; }   /* the route stopped short: plan the rest */
}

static inline int mp_bot_plan_due(const mp_bot_t *b, int32_t tick) { return b->need_route && tick >= b->plan_tick; }

/* #40 cause 6: the node a plan starts or ends at. mp_nav_nearest has no wall test, so beside a wall it could pick a node on the far side (the route then walked into the
 * wall). The nearest of MP_BOT_NEAR_TRIES (mp_nav_nearest's metric) the world ray reaches at MP_BOT_NEAR_Z, else the nearest; a node at p takes no ray. At most
 * MP_BOT_NEAR_TRIES rays, only at a plan (one a tick for the match).
 * feet: p is a body's feet, and a node within MP_BOT_REACH_Z of their height comes first (a
 * node it stands under or over is not reached, mp_bot_other_level, so a route from there
 * never starts). */
static inline int mp_bot_node_seen(const mp_bot_world_t *w, const float p[3], int feet) {
    int best[MP_BOT_NEAR_TRIES], n = 0;
    float bd[MP_BOT_NEAR_TRIES];
    for (int i = 0; i < w->nav->node_count; i++) {
        const float *q = w->nav->nodes[i].pos;
        const float dz = q[2] - p[2];
        const shz_vec3_t v = shz_vec3_init(q[0] - p[0], q[1] - p[1], dz * MP_NAV_Z_WEIGHT);
        float d = shz_vec3_magnitude_sqr(v);
        if (feet && shz_fabsf(dz) > MP_BOT_REACH_Z)
            d += MP_BOT_OFF_LEVEL_D2;
        if (n == MP_BOT_NEAR_TRIES && d >= bd[n - 1]) continue;
        int k = n < MP_BOT_NEAR_TRIES ? n++ : n - 1;
        for (; k > 0 && bd[k - 1] > d; k--) { bd[k] = bd[k - 1]; best[k] = best[k - 1]; }
        bd[k] = d; best[k] = i;
    }
    if (!n) return MP_NAV_NONE;
    if (!w->los || bd[0] < 1.0e-6f) return best[0];
    const float a[3] = { p[0], p[1], p[2] + MP_BOT_NEAR_Z };
    for (int k = 0; k < n; k++) {
        const float *q = w->nav->nodes[best[k]].pos;
        const float c[3] = { q[0], q[1], q[2] + MP_BOT_NEAR_Z };
        if (w->los(w->user, a, c)) return best[k];
    }
    return best[0];
}

static inline int mp_bot_nearest_seen(const mp_bot_world_t *w, const float p[3]) {
    return mp_bot_node_seen(w, p, 0);
}

/* One A* for this bot (mp_bots_plan_one: one a tick for the match). Returns the route length or -1; on -1 the old route stays and plan_failed is set. */
static inline int mp_bot_plan(mp_bot_t *b, const mp_bot_world_t *w, mp_nav_work_t *work, int teleports) {
    b->need_route = 0;
    b->plan_tick = w->tick + MP_BOT_PLAN_TICKS;
    if (!w->nav || b->goal_node < 0) return -1;
    const int from = mp_bot_node_seen(w, w->body[b->self].pos, 1);
    const int to = b->goal_pos[0] < 3.0e38f ? mp_bot_nearest_seen(w, b->goal_pos) : b->goal_node;   /* goal_node stays mp_nav_nearest's: mp_bot_go's change test */
    uint16_t *const full = work->route;   /* the work's buffer, not 2 KB of stack (Parity 11-03) */
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
    dce_memcpy(work->shut, b->shut, sizeof(work->shut));
#endif
    const int n = mp_nav_route_capped(w->nav, work, from, to, teleports, full, MP_NAV_MAX, MP_BOT_PLAN_EXPAND);
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
    dce_memset(work->shut, 0, sizeof(work->shut));
#endif
    if (n < 0) { b->plan_failed = 1; return -1; }
    b->plan_failed = 0;
    b->skip_item = -1;
    b->route_from = (int16_t)from;
    b->route_i = 0;
    b->route_n = (uint8_t)(n < MP_BOT_ROUTE ? n : MP_BOT_ROUTE);
    b->route_more = (uint8_t)(work->partial || n > MP_BOT_ROUTE);
    dce_memcpy(b->route, full, (size_t)b->route_n * sizeof(b->route[0]));
    return n;
}

static inline int mp_bot_item_done(const mp_bot_t *b, int i) {
    return (unsigned)i < MP_BOT_ITEM_BITS && ((b->items_done[(unsigned)i >> 5] | b->items_unreach[(unsigned)i >> 5]) >> ((unsigned)i & 31u) & 1u);
}
/* The level, when spot i refills (mp_item_refill): every bot may want it again. */
static inline void mp_bots_item_refill(mp_bot_t *bots, int n, int i) {
    if ((unsigned)i >= MP_BOT_ITEM_BITS) return;
    for (int k = 0; k < n; k++) bots[k].items_done[(unsigned)i >> 5] &= ~(1u << ((unsigned)i & 31u));
}
/* #207: the level, when row i's vehicle is up again: no bot remembers it, reached or unreachable (a vehicle flipped later is a new goal). */
static inline void mp_bots_item_forget(mp_bot_t *bots, int n, int i) {
    if ((unsigned)i >= MP_BOT_ITEM_BITS) return;
    mp_bots_item_refill(bots, n, i);
    for (int k = 0; k < n; k++) bots[k].items_unreach[(unsigned)i >> 5] &= ~(1u << ((unsigned)i & 31u));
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

/* #169 S4: the sniper is a goal only for a persona that prefers it (mp_bot_inv.h takes it only then) */
static inline int mp_bot_gun_ok(const mp_bot_t *b, const mp_item_t *it) {
    const mp_bot_persona_t *p = mp_bot_persona(b);
    return it->kind == MP_ITEM_RIDE || it->wpn != WPN_SNIPER || it->kind == MP_ITEM_AMMO || mp_bot_pref_mul(p, WPN_SNIPER) > 1.0f;   /* in its pref list (#229: a ride row's wpn is its free seats) */
}
/* Is item i worth walking to: not done, and up, or (a power_timer persona) a power item back within MP_BOT_POWER_EARLY_TICKS. */
static inline int mp_bot_item_wanted(const mp_bot_t *b, const mp_bot_world_t *w, int i) {
    const mp_item_t *it = &w->item[i];
    if (b->seat || (!it->value && !mp_bot_ammo_wanted(b, it)) || mp_bot_item_done(b, i) || !mp_bot_gun_ok(b, it)) return 0;   /* #209: no pickup from a seat */
    if (it->kind == MP_ITEM_RIDE && (b->carry || !mp_bot_seat_fits(mp_bot_seat_pref(b), it->wpn))) return 0;   /* #209: a carrier stays on foot (HYPOTHESIS); #229: the seat its persona boards for */
    if (it->kind == MP_ITEM_FLIP || it->kind == MP_ITEM_RIDE) return it->present && (!it->respawn_tick || it->respawn_tick == b->self + 1);   /* #207: one bot a vehicle, the claimer */
    if (it->present) return 1;
    const mp_bot_persona_t *p = mp_bot_persona(b);
    const mp_bot_style_t *st = mp_bot_style(b);
    const int32_t left = it->respawn_tick - w->tick;
    return p && (p->power_timer || st->pick == MP_PICK_RUSH) && it->kind == MP_ITEM_POWER && it->respawn_tick && left >= 0 && left <= MP_BOT_POWER_EARLY_TICKS;
}

/* Where a bot wanders around: the spawn's node, or for a camper the highest node within roam_radius of the spawn (Scholar: the base roof, the tombstones). */
static inline void mp_bot_set_anchor(mp_bot_t *b, const mp_bot_world_t *w) {
    b->anchor = MP_NAV_NONE;
    b->watch_item = -1;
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
    const mp_bot_style_t *st = mp_bot_style(b);
    if (b->anchor < 0 && p && st->pick == MP_PICK_VULTURE) {   /* #169 S2: the power spot nearest within twice its roam, watched from the highest node 4..12 wu off it */
        const float r2 = 4.0f * (float)p->roam_radius * (float)p->roam_radius;
        int pw = -1;
        float pd = r2;
        for (int i = 0; i < w->item_count; i++)
            if (w->item[i].kind == MP_ITEM_POWER) { const float d = shz_vec3_distance_sqr(mp_bot_v(me), mp_bot_v(w->item[i].pos)); if (d <= pd) { pd = d; pw = i; } }
        if (pw >= 0) { b->watch_item = (int16_t)pw; b->watch_present = w->item[pw].present; }   /* #169 S6: mp_bot_steal watches it go */
        float top = -3.4e38f;
        for (int i = 0; pw >= 0 && i < w->nav->node_count; i++) {
            const float *q = w->nav->nodes[i].pos, d = shz_vec3_distance_sqr(mp_bot_v(q), mp_bot_v(w->item[pw].pos));
            if (q[2] > top && d >= MP_BOT_VULTURE_NEAR_WU * MP_BOT_VULTURE_NEAR_WU && d <= MP_BOT_VULTURE_FAR_WU * MP_BOT_VULTURE_FAR_WU) { top = q[2]; b->anchor = (int16_t)i; }
        }
    }
    if (b->anchor < 0) b->anchor = (int16_t)mp_nav_nearest(w->nav, me);
}

/* #228 SEEK (her Blood Gulch log: 24 BOT stuck rows, the bots piled in their base and never crossed): with no target and no item a pushing persona
 * (aggression MP_BOT_SEEK_AGGR and over, no camper, no VULTURE nest) heads for the enemy side in aggression % of its picks: of MP_BOT_WANDER_TRIES random
 * nodes the one nearest the living enemies' mean position (a team game: their side; FFA: where the others are). The route takes the nav's ladders and
 * warps. HYPOTHESIS (no bots in OpenCE). -1: no seek (the home wander). */
static inline int mp_bot_seek_node(mp_bot_t *b, const mp_bot_world_t *w) {
    const mp_bot_persona_t *p = mp_bot_persona(b);
    const mp_bot_style_t *st = mp_bot_style(b);
    if (!p || p->camper || p->aggression < MP_BOT_SEEK_AGGR || st->pick == MP_PICK_VULTURE || mp_bot_rand(b) * 100.0f >= (float)p->aggression) return -1;
    shz_vec3_t c = shz_vec3_init(0.0f, 0.0f, 0.0f);
    int n = 0;
    for (int j = 0; j < w->count; j++)
        if (mp_bot_is_enemy(w, b, j)) { c = shz_vec3_add(c, mp_bot_v(w->body[j].pos)); n++; }
    if (!n) return -1;
    c = shz_vec3_scale(c, shz_invf((float)n));
    const int count = w->nav->node_count;
    int best = -1;
    float bd = 3.4e38f;
    for (int t = 0; t < MP_BOT_WANDER_TRIES; t++) {
        const int k = (int)(mp_bot_rand(b) * (float)count) % count;
        const float d = shz_vec3_distance_sqr(c, mp_bot_v(w->nav->nodes[k].pos));
        if (d < bd) { bd = d; best = k; }
    }
    return best;
}

/* A wander node: a seeker's (mp_bot_seek_node); with a persona one within roam_radius of the anchor (MP_BOT_WANDER_TRIES draws, else the anchor itself), without one any node. */
static inline int mp_bot_wander_node(mp_bot_t *b, const mp_bot_world_t *w) {
    const int count = w->nav->node_count;
    const mp_bot_persona_t *p = mp_bot_persona(b);
    const int seek = mp_bot_seek_node(b, w);
    if (seek >= 0) return seek;
    if (!p || b->anchor < 0 || b->anchor >= count) return (int)(mp_bot_rand(b) * (float)count) % count;
    const float r2 = (float)p->roam_radius * (float)p->roam_radius;
    const float *a = w->nav->nodes[b->anchor].pos;
    for (int t = 0; t < MP_BOT_WANDER_TRIES; t++) {
        const int n = (int)(mp_bot_rand(b) * (float)count) % count;
        if (shz_vec3_distance_sqr(mp_bot_v(a), mp_bot_v(w->nav->nodes[n].pos)) <= r2) return n;
    }
    return b->anchor;
}

/* #227 (her Boarding Action log: 24 BOT stuck rows, route 0/0 plan_failed 1, a bot chasing her across a void): a goal with no route is never kept */
static inline void mp_bot_no_route(mp_bot_t *b, int32_t tick) { b->plan_failed = 0; b->unreach_until = tick + MP_BOT_UNREACH_TICKS; }
static inline int mp_bot_unreachable(const mp_bot_t *b, int32_t tick) { return tick < b->unreach_until; }

/* The last plan, made for the item it walks to, gives no way there: none found, or the capped
 * search stopped where the bot stands (an item on a ledge only a jump reaches). */
static inline int mp_bot_item_no_route(const mp_bot_t *b, const mp_bot_world_t *w) {
    if (b->need_route || b->goal_item < 0)
        return 0;
    const int no_step = b->route_n == 0 && b->route_more;
    if (!b->plan_failed && !no_step)
        return 0;
    const float *p = w->item[b->goal_item].pos;
    return p[0] == b->goal_pos[0] && p[1] == b->goal_pos[1] && p[2] == b->goal_pos[2];
}

/* Roam goal: a Team Slayer follower keeps to its mate; else the item it wants most for the walk (value x the persona's pref over distance), else a
 * wander node; kept until reached or gone. */
static inline void mp_bot_roam(mp_bot_t *b, const mp_bot_world_t *w, mp_bot_out_t *o) {
    const float *me = w->body[b->self].pos;
    const int called = b->goal_item >= 0 && b->goal_item < w->item_count && w->item[b->goal_item].kind == MP_ITEM_RIDE && mp_bot_item_wanted(b, w, b->goal_item);   /* #229: a mate's horn */
    if (!called && b->follow >= 0 && b->follow < w->count && w->body[b->follow].alive) {
        const float *m = w->body[b->follow].pos;
        if (shz_vec3_distance_sqr(mp_bot_v(me), mp_bot_v(m)) <= MP_BOT_FOLLOW_WU * MP_BOT_FOLLOW_WU) return;   /* close enough: holds, covers */
        if (shz_vec3_distance_sqr(mp_bot_v(m), mp_bot_v(b->goal_pos)) <= MP_BOT_FOLLOW_WU * MP_BOT_FOLLOW_WU * 0.25f) mp_bot_go(b, w, b->goal_pos, o);   /* the mate moved little: same goal, no node search */
        else mp_bot_go(b, w, m, o);
        b->goal_item = -1; b->dwell_until = 0;
        return;
    }
    const mp_bot_persona_t *p = mp_bot_persona(b);
    const mp_bot_style_t *st = mp_bot_style(b);
    if (b->goal_item >= 0 && (b->goal_item >= w->item_count || !mp_bot_item_wanted(b, w, b->goal_item))) b->goal_item = -1;
    const int item_lost = mp_bot_item_no_route(b, w);   /* no way to the item: another at once */
    const int give_up = item_lost || (b->plan_failed && w->tick >= b->plan_tick);
    if (give_up) {
        mp_bot_no_route(b, w->tick);
        if (item_lost) {
            b->route_more = 0;
            b->plan_tick = w->tick;   /* the next goal plans now, not a second later */
        }
        if (b->goal_item >= 0) {
            if (b->goal_item < MP_BOT_ITEM_BITS) b->items_unreach[(unsigned)b->goal_item >> 5] |= 1u << ((unsigned)b->goal_item & 31u);
            b->skip_item = b->goal_item; b->goal_item = -1;
        }
    }
    if (b->goal_item < 0) {
        float best = 0.0f;
        for (int i = 0; i < w->item_count; i++) {
            const mp_item_t *it = &w->item[i];
            if (i == b->skip_item || !mp_bot_item_wanted(b, w, i)) continue;
            const float d = shz_vec3_distance(mp_bot_v(me), mp_bot_v(it->pos));
            const int gun = it->kind == MP_ITEM_WEAPON || it->kind == MP_ITEM_POWER, rush = st && st->pick == MP_PICK_RUSH;
            if (gun && st && st->pick == MP_PICK_OPPORTUNIST && d > (float)st->near_wu * (it->kind == MP_ITEM_POWER ? 2.0f : 1.0f)) continue;   /* #169 S2: only what is near */
            if (it->kind == MP_ITEM_RIDE && d > MP_BOT_RIDE_FAR_WU) continue;
            const float value = (it->value ? (float)it->value : (float)MP_BOT_AMMO_VALUE) * (rush && it->kind == MP_ITEM_POWER ? 2.0f : 1.0f);   /* value 0 and wanted: an ammo pack; RUSH: power x2 */
            const float score = value * (it->kind == MP_ITEM_RIDE ? 1.0f : mp_bot_pref_mul(p, it->wpn)) / (1.0f + d * (rush ? 0.04f : 0.1f));   /* RUSH crosses the map for it */
            if (score > best) { best = score; b->goal_item = (int16_t)i; }
        }
        const int g = b->goal_item;
        if (g >= 0 && g < MP_BOT_ITEM_BITS && st && st->pick == MP_PICK_SOMETIMES && (w->item[g].kind == MP_ITEM_WEAPON || w->item[g].kind == MP_ITEM_POWER) &&
            mp_bot_rand(b) * 100.0f < (float)st->ignore_pct) {   /* #169 S2: this gun lies until its spot refills (mp_bots_item_refill); one roll a refill */
            b->items_done[(unsigned)g >> 5] |= 1u << ((unsigned)g & 31u);
            b->goal_item = -1;
        }
    }
    if (b->goal_item >= 0) { b->dwell_until = 0; mp_bot_go(b, w, w->item[b->goal_item].pos, o); return; }
    if (w->nav && w->nav->node_count) {
        const int there = b->goal_node >= 0 && b->goal_node < w->nav->node_count && b->route_i >= b->route_n && !b->need_route && !b->route_more &&
            shz_vec2_distance_sqr(shz_vec2_init(me[0], me[1]), shz_vec2_init(w->nav->nodes[b->goal_node].pos[0], w->nav->nodes[b->goal_node].pos[1])) <= MP_BOT_NODE_WU * MP_BOT_NODE_WU;
        if (there && !give_up && st && st->dwell) {   /* #169 S2 (her profile: she stops 3-4 s; a camper sits its nest crouched): stand a while (the stuck watch names it HOLD) */
            if (!b->dwell_until) b->dwell_until = w->tick + (int32_t)st->dwell * 30 + (int32_t)(mp_bot_rand(b) * 30.0f);
            if (w->tick < b->dwell_until) { o->crouch = st->dwell >= MP_STYLE_NEST_S; return; }
        }
        b->dwell_until = 0;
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
            if (pass == 0 ? !mp_bot_ammo_wanted(b, it) : pass == 1 ? !((it->kind == MP_ITEM_WEAPON || it->kind == MP_ITEM_POWER) && it->value && mp_bot_gun_ok(b, it)) : it->kind != MP_ITEM_HEALTH) continue;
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

/* One tick of a teabag (mp_bot_killed set it up): walk to the corpse, then MP_BOT_TEABAG_HALF_TICKS crouched, as many standing, tb_n pairs, in place. The safe gate
 * (no target, nothing carried, not hurt, not retreating) is checked every tick and ends the sequence; MP_Q_RECKLESS skips it (the clown teabags under fire). The crouch
 * is the body's existing defensive-crouch pose (the level sets o->crouch on the actor); aim and fire from the state machine stay. */
static inline void mp_bot_teabag(mp_bot_t *b, const mp_bot_world_t *w, const mp_bot_self_t *s, mp_bot_out_t *o) {
    if (!b->tb_n) return;
    if (w->tick >= b->tb_end || (!mp_bot_q(b, MP_Q_RECKLESS) && (b->target != MP_NONE || s->carry || s->hurt || b->state == MP_BOT_RETREAT))) { b->tb_n = 0; return; }
    const float *me = w->body[b->self].pos;
    const int near = shz_vec2_distance_sqr(shz_vec2_init(me[0], me[1]), shz_vec2_init(b->tb_pos[0], b->tb_pos[1])) <= MP_BOT_TEABAG_NEAR_WU * MP_BOT_TEABAG_NEAR_WU;
    if (b->tb_tick < 0) {
        if (!near) { mp_bot_go(b, w, b->tb_pos, o); return; }
        b->tb_tick = w->tick;
    }
    const int32_t half = (w->tick - b->tb_tick) / MP_BOT_TEABAG_HALF_TICKS;
    if (half >= 2 * (int32_t)b->tb_n) { b->tb_n = 0; return; }
    o->crouch = (uint8_t)!(half & 1);
    o->move = 0;
}

/* A jumper's hop: at most one roll every MP_BOT_HOP_COOL_TICKS, hop % of them ask the body for a hop (the level checks the room above and ahead). */
static inline void mp_bot_hop_roll(mp_bot_t *b, int32_t tick, mp_bot_out_t *o) {
    const mp_bot_persona_t *p = mp_bot_persona(b);
    const int rocket = mp_bot_kind_ce(b->gun[0]) == WPN_ROCKET;
    /* every 0.7 .. 1.1 s */
    if (p && (p->flags & MP_Q_ROCKETHOP) && rocket && tick >= b->hop_tick) {
        b->hop_tick = tick + MP_BOT_ROCKET_HOP_MIN + (int32_t)(mp_bot_rand(b) * (float)(MP_BOT_ROCKET_HOP_MAX - MP_BOT_ROCKET_HOP_MIN));
        o->hop = 1;
        return;
    }
    if (!p || !p->hop || tick < b->hop_tick) return;
    b->hop_tick = tick + MP_BOT_HOP_COOL_TICKS;
    if (mp_bot_rand(b) * 100.0f < (float)p->hop) o->hop = 1;
}

/* 1 while the bot is panicking at this tick. */
static inline int mp_bot_panicking(const mp_bot_t *b, int32_t tick) {
    return tick < b->panic_until;
}

/* The target's speed in wu a second; 0 with no target. */
static inline float mp_bot_target_speed(const mp_bot_t *b, const mp_bot_world_t *w) {
    if (b->target == MP_NONE || b->target < 0 || b->target >= w->count) {
        return 0.0f;
    }
    return shz_vec3_magnitude(mp_bot_v(w->body[b->target].vel));
}

/* The aim error of a fresh aim, in wu per axis. The angle in degrees grows with the range and
 * the target's speed, up to a cap. The skill and the persona's accuracy scale the distance it
 * lands at. `strange` is the gun factor. A panic multiplies. */
static inline float mp_bot_aim_span_wu(const mp_bot_t *b, const mp_bot_world_t *w,
                                       float d, float strange) {
    const mp_bot_persona_t *p = mp_bot_persona(b);
    float deg = MP_BOT_AIM_BASE_DEG + MP_BOT_AIM_RANGE_DEG * d
                + MP_BOT_AIM_SPEED_DEG * mp_bot_target_speed(b, w);
    deg = shz_fminf(deg, MP_BOT_AIM_MAX_DEG);
    const float skill = mp_bot_skill(b->skill).aim_error * (1.0f / MP_BOT_AIM_SKILL_REF);
    const float acc = p ? (float)p->accuracy * MP_BOT_PERCENT_SCALE : 1.0f;
    const float panic = mp_bot_panicking(b, w->tick) ? MP_BOT_PANIC_AIM_MUL : 1.0f;
    return d * deg * MP_BOT_DEG_TO_RAD * skill * acc * strange * panic;
}

/* A fresh aim draws its error: a random offset inside the span, and a small chance of a miss
 * by MP_BOT_MISS_WU sideways. */
static inline void mp_bot_draw_aim_error(mp_bot_t *b, const mp_bot_world_t *w, float d,
                                         float strange) {
    const float span = mp_bot_aim_span_wu(b, w, d, strange);
    for (int k = 0; k < 3; k++) {
        b->aim_err[k] = (mp_bot_rand(b) * 2.0f - 1.0f) * span;
    }
    if (mp_bot_rand(b) < MP_BOT_MISS_CHANCE) {
        const int axis = mp_bot_rand(b) < MP_BOT_HALF_CHANCE ? 0 : 1;
        b->aim_err[axis] += (mp_bot_rand(b) < MP_BOT_HALF_CHANCE ? -1.0f : 1.0f) * MP_BOT_MISS_WU;
    }
}

/* A burst of fire, then a pause. Returns 1 when the trigger may be held this tick. A new burst
 * starts when the last pause is over. */
static inline int mp_bot_burst_ok(mp_bot_t *b, int32_t tick) {
    if (tick < b->pause_until) {
        return 0;
    }
    if (b->burst_until == 0) {
        b->burst_until = tick + MP_BOT_BURST_MIN_TICKS
            + (int32_t)(mp_bot_rand(b) * (float)(MP_BOT_BURST_MAX_TICKS - MP_BOT_BURST_MIN_TICKS));
        return 1;
    }
    if (tick < b->burst_until) {
        return 1;
    }
    b->burst_until = 0;
    b->pause_until = tick + MP_BOT_PAUSE_MIN_TICKS
        + (int32_t)(mp_bot_rand(b) * (float)(MP_BOT_PAUSE_MAX_TICKS - MP_BOT_PAUSE_MIN_TICKS));
    return 0;
}

/* The error of a grenade throw in hand. A good throw is MP_BOT_GRENADE_ERR_DEG; a poor one
 * (MP_BOT_GRENADE_POOR_CHANCE) adds MP_BOT_GRENADE_POOR_DEG. The level adds throw_off to where
 * the target was known when it releases the throw. */
static inline void mp_bot_throw_error(mp_bot_t *b, float d) {
    float deg = MP_BOT_GRENADE_ERR_DEG;
    if (mp_bot_rand(b) < MP_BOT_GRENADE_POOR_CHANCE) {
        deg += MP_BOT_GRENADE_POOR_DEG;
    }
    const float span = d * deg * MP_BOT_DEG_TO_RAD;
    b->throw_off[0] = (mp_bot_rand(b) * 2.0f - 1.0f) * span;
    b->throw_off[1] = (mp_bot_rand(b) * 2.0f - 1.0f) * span;
    b->throw_off[2] = 0.0f;
}

/* Aim at the target (with this skill's error), fire and throw when allowed.
 * Shared by ENGAGE and RETREAT (a retreat fires back). */
static inline float mp_bot_aim_fire(mp_bot_t *b, const mp_bot_world_t *w, const mp_bot_self_t *s, mp_bot_out_t *o) {
    const float *me = w->body[b->self].pos;
    const float d = shz_vec3_distance(mp_bot_v(me), mp_bot_v(b->known));
    const mp_bot_skill_t sk = mp_bot_skill(b->skill);
    if (w->tick < b->notice_tick && !b->target_eyes) return d;   /* not noticed yet: no aim, no shot, no throw (the body keeps its own heading) */
    if ((w->tick + b->self) % sk.aim_ticks == 0 || (b->aim_err[0] == 0.0f && b->aim_err[1] == 0.0f && b->aim_err[2] == 0.0f)) {
        const mp_bot_persona_t *p = mp_bot_persona(b);
        const float strange = p && b->gun[0] != WPN_RIFLE && b->gun[0] != WPN_PISTOL && b->gun[0] != w->kit[0] && b->gun[0] != w->kit[1] &&
                              mp_bot_pref_mul(p, b->gun[0]) == 1.0f ? 1.5f : 1.0f;   /* #230: a gun it picked up and does not prefer (not the spawn kit: #560 a Halo 2 arena's own too): x1.5 */
        mp_bot_draw_aim_error(b, w, d, strange);
    }
    o->aim = 1;
    for (int k = 0; k < 3; k++) o->aim_at[k] = b->known[k] + b->aim_err[k];
    o->aim_at[2] += MP_BOT_EYE_WU * 0.6f;   /* the chest, every skill (no head bias) */
    const int fresh = w->tick - b->eyes_tick <= MP_BOT_FIRE_FRESH_TICKS;
    const int splash = mp_bot_kind_ce(b->gun[0]) == WPN_ROCKET && d < MP_BOT_ROCKET_MIN_WU;
    /* not inside its own splash */
    if (fresh && d <= s->range && w->tick >= b->react_tick && !splash
        && mp_bot_burst_ok(b, w->tick)) {
        const shz_vec3_t to = shz_vec3_sub(mp_bot_v(o->aim_at), mp_bot_eye(me));
        const float len = shz_vec3_magnitude(to);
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
        mp_bot_throw_error(b, d);
    }
    return d;
}

/* A panic starts on a health drop of MP_BOT_PANIC_HIT in one tick, or on a hit with the shield
 * under MP_BOT_PANIC_SHIELD, and lasts MP_BOT_PANIC_TICKS from the last such hit. The first
 * panic of a run picks the strafe side. Called once a tick, before the state moves. */
static inline void mp_bot_panic_check(mp_bot_t *b, const mp_bot_world_t *w,
                                       const mp_bot_self_t *s) {
    const float drop = b->last_health - s->health;
    b->last_health = s->health;
    const int hit_hard = drop >= MP_BOT_PANIC_HIT;
    const int low_shield = s->hurt && s->shield < MP_BOT_PANIC_SHIELD;
    if (!hit_hard && !low_shield) {
        return;
    }
    if (!mp_bot_panicking(b, w->tick)) {
        b->panic_side = mp_bot_rand(b) < MP_BOT_HALF_CHANCE ? -1 : 1;
    }
    b->panic_until = w->tick + MP_BOT_PANIC_TICKS;
}

/* Panic move: strafe to the panic side and step back from the target. Writes the move. */
static inline void mp_bot_panic_move(mp_bot_t *b, const mp_bot_world_t *w, mp_bot_out_t *o) {
    const float *me = w->body[b->self].pos;
    const float dx = b->known[0] - me[0];
    const float dy = b->known[1] - me[1];
    const float len = shz_vec2_magnitude(shz_vec2_init(dx, dy));
    float ux = 1.0f;
    float uy = 0.0f;
    if (len > MP_BOT_DIR_MIN_WU) {
        const float inv = shz_invf(len);
        ux = dx * inv;
        uy = dy * inv;
    }
    const float side = (float)b->panic_side * MP_BOT_STRAFE_WU;
    o->move = 1;
    o->move_to[0] = me[0] - uy * side - ux * MP_BOT_PANIC_BACK_WU;
    o->move_to[1] = me[1] + ux * side - uy * MP_BOT_PANIC_BACK_WU;
    o->move_to[2] = me[2];
}

/* #40 cause 2 (Junior's bot log read: the sidestep 2.5 wu, the back-off 2 wu and the grenade run 3.5 wu steer straight, no wall check, no stuck rule short of
 * MP_BOT_STUCK_TICKS): a progress watch, no ray. A short fight move held for MP_BOT_LOCAL_TICKS that gained under MP_BOT_LOCAL_WU is blocked; the caller turns it.
 * A new kind of move, or one not asked last tick, starts a fresh window. Halo: DCE DEPARTURE (OpenCE has no bots; its actors pick a firing position by path, which
 * the bots' short moves do not). Still bodies (stuck_watch 0, the brain's host tests): never blocked. */
#define MP_BOT_LOCAL_TICKS 10   /* 1/3 s */
#define MP_BOT_LOCAL_WU 0.2f    /* under a quarter of the walk in that time (2.25 wu/s x 1/3 s = 0.75 wu) */
enum { MP_LOCAL_NONE, MP_LOCAL_STRAFE, MP_LOCAL_BACK, MP_LOCAL_AVOID };
static inline int mp_bot_local_blocked(mp_bot_t *b, const mp_bot_world_t *w, uint8_t kind) {
    if (!w->stuck_watch) return 0;
    const float *me = w->body[b->self].pos;
    const int fresh = kind != b->local_kind || w->tick - b->local_last > 1;
    b->local_last = w->tick;
    if (fresh) {
        if (kind != b->local_kind) b->local_flips = 0;
        b->local_kind = kind; b->local_tick = w->tick; b->local_ref[0] = me[0]; b->local_ref[1] = me[1];
        return 0;
    }
    if (w->tick - b->local_tick < MP_BOT_LOCAL_TICKS) return 0;
    const int blocked = shz_vec2_distance_sqr(shz_vec2_init(me[0], me[1]), shz_vec2_init(b->local_ref[0], b->local_ref[1])) < MP_BOT_LOCAL_WU * MP_BOT_LOCAL_WU;
    b->local_tick = w->tick; b->local_ref[0] = me[0]; b->local_ref[1] = me[1];
    if (!blocked) b->local_flips = 0;
    else if (b->local_flips < 255) b->local_flips++;
    return blocked;
}

/* #233 (her Blood Gulch match: 'Valkyrie is just running across the map instead of bum-rushing her favourite weapon'): a hunt walked at the last sensed
 * point and never looked at an item. Now a RUSH persona, or one whose pref gun lies there, takes a wanted power item that is up and not in its hands first,
 * when it is nearer than the hunt point or within MP_BOT_POWER_FIRST_WU. The item index, -1 none. HYPOTHESIS (no bots in OpenCE). */
static inline int mp_bot_power_first(mp_bot_t *b, const mp_bot_world_t *w, const float to[3]) {
    const mp_bot_persona_t *p = mp_bot_persona(b);
    const mp_bot_style_t *st = mp_bot_style(b);
    if (!p) return -1;
    const float *me = w->body[b->self].pos;
    const float hunt = shz_vec3_distance(mp_bot_v(me), mp_bot_v(to));
    int best = -1;
    float bd = 3.4e38f;
    for (int i = 0; i < w->item_count; i++) {
        const mp_item_t *it = &w->item[i];
        if (it->kind != MP_ITEM_POWER || !it->present || i == b->skip_item || it->wpn == b->gun[0] || it->wpn == b->gun[1] || !mp_bot_item_wanted(b, w, i)) continue;
        if (st->pick != MP_PICK_RUSH && !(mp_bot_pref_mul(p, it->wpn) > 1.0f)) continue;
        const float d = shz_vec3_distance(mp_bot_v(me), mp_bot_v(it->pos));
        if ((d < hunt || d <= MP_BOT_POWER_FIRST_WU) && d < bd) { bd = d; best = i; }
    }
    return best;
}

static inline void mp_bot_engage(mp_bot_t *b, const mp_bot_world_t *w, const mp_bot_self_t *s, mp_bot_out_t *o) {
    const float *me = w->body[b->self].pos;
    const float d = mp_bot_aim_fire(b, w, s, o);
    const int fresh = w->tick - b->eyes_tick <= MP_BOT_FIRE_FRESH_TICKS;
    mp_bot_hop_roll(b, w->tick, o);
    /* a zerger: straight at where it was sensed, to melee reach, no standoff, no back-off, no
     * strafe (inside its rocket's splash it backs off and strafes as the rest, no freeze).
     * A bot with the sword in hand closes in the same way. */
    const int sword = b->gun[0] == WPN_H2_ENERGY_SWORD;
    const int rocket = mp_bot_kind_ce(b->gun[0]) == WPN_ROCKET;
    const int in_splash = rocket && d < MP_BOT_ROCKET_MIN_WU;
    if ((sword || mp_bot_q(b, MP_Q_CHARGE)) && !in_splash) {
        const float stop = sword ? MP_BOT_SWORD_WU : MP_BOT_MELEE_WU;
        if (d > stop && w->tick >= b->wall_until)
            mp_bot_go(b, w, b->known, o);
        return;
    }
    /* Hit hard or low shield: strafe off the line and step back, aiming worse. */
    if (mp_bot_panicking(b, w->tick) && !in_splash) {
        mp_bot_panic_move(b, w, o);
        return;
    }
    if (!fresh || d > s->range || d > s->fight * 1.5f) {
        const mp_bot_persona_t *p = mp_bot_persona(b);
        const int32_t lost = w->tick - (b->eyes_tick > b->state_tick ? b->eyes_tick : b->state_tick);
        if (!fresh && p && p->aggression < 50 && lost < MP_BOT_WATCH_TICKS) return;   /* lost sight, a cautious persona: holds and watches where it was, for MP_BOT_WATCH_TICKS (#40) */
        if (b->plan_failed && w->tick >= b->plan_tick) {
            if (b->goal_item >= 0 && b->goal_item < MP_BOT_ITEM_BITS) {   /* #233: no way to that power item: not again this life, the hunt goes on */
                b->items_unreach[(unsigned)b->goal_item >> 5] |= 1u << ((unsigned)b->goal_item & 31u);
                b->goal_item = -1; b->plan_failed = 0;
            } else mp_bot_no_route(b, w->tick);
        }
        if (mp_bot_unreachable(b, w->tick)) { mp_bot_roam(b, w, o); return; }   /* #227: no way to it (across a void): roam, items, fire if it shows */
        const int pw = mp_bot_power_first(b, w, b->known);
        b->goal_item = (int16_t)pw;
        if (pw >= 0) { mp_bot_go(b, w, w->item[pw].pos, o); return; }   /* #233: the power gun first, then the hunt */
        if (d > MP_BOT_MELEE_WU && w->tick >= b->wall_until) mp_bot_go(b, w, b->known, o);   /* hunt: to where it was last sensed, and stop at melee reach (issue #18: not onto it, into its body); not while a BLOCKED chase stands (wall_until) */
        return;
    }
    const shz_vec3_t to = shz_vec3_normalize_safe(shz_vec3_sub(mp_bot_v(b->known), mp_bot_v(me)));
    const int avoiding = w->tick < b->avoid_tick;   /* mp_bot_avoid steers this tick: its own watch */
    /* back off (out of the rocket's splash) */
    const float too_close = rocket ? MP_BOT_ROCKET_MIN_WU : MP_BOT_TOO_CLOSE_WU;
    if (d < too_close && w->tick >= b->side_until) {
        if (!avoiding && mp_bot_local_blocked(b, w, MP_LOCAL_BACK)) b->side_until = w->tick + 3 * MP_BOT_LOCAL_TICKS;   /* #40: backed into a wall: sidestep for 1 s */
        else {
            o->move = 1;
            o->move_to[0] = me[0] - to.x * 2.0f; o->move_to[1] = me[1] - to.y * 2.0f; o->move_to[2] = me[2];
            return;
        }
    }
    if (w->tick >= b->repos_tick) {   /* hold a strafe for a random time, then the other way or the same (action_fight.c:84-93) */
        b->strafe = mp_bot_rand(b) < 0.5f ? -1.0f : 1.0f;
        const mp_bot_skill_t sk = mp_bot_skill(b->skill);
        int32_t span = sk.repos_min + (int32_t)(mp_bot_rand(b) * (float)(sk.repos_max - sk.repos_min));
        const mp_bot_persona_t *jp = mp_bot_persona(b);
        if (jp && jp->hop) span = span / 3 + 1;   /* a jumper jitters: a third of the strafe segment */
        b->repos_tick = w->tick + span;
        b->local_kind = MP_LOCAL_NONE;   /* a new strafe: a fresh watch */
    }
    if (!avoiding && mp_bot_local_blocked(b, w, MP_LOCAL_STRAFE)) b->strafe = -b->strafe;   /* #40: a wall on this side: the other way */
    if (b->local_kind == MP_LOCAL_STRAFE && b->local_flips >= 2) { o->move = 0; return; }   /* walled both ways: stands and fires until the next strafe */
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

/* The grenade this bot is timing, -1 none. One at a time, as OpenCE's one danger zone
 * (actor->danger_zone): the clock stays on its grenade while that one is within MP_BOT_NOTICE_WU;
 * otherwise the first grenade within it that the bot sees (one ray) takes the clock from this tick.
 * A grenade stuck to the bot itself is not perceived (actions.c:4433-4460). The clock does not
 * stop when the bot loses sight of its grenade, only when the grenade is out of range. */
static inline int mp_bot_noticed_near(const mp_bot_t *b, const mp_bot_world_t *w, const float me[3],
                                      int near[MP_BOT_DANGERS_MAX], int *timed) {
    int count = 0;
    *timed = -1;
    const int cap = w->danger_count < MP_BOT_DANGERS_MAX ? w->danger_count : MP_BOT_DANGERS_MAX;
    for (int i = 0; i < cap; i++) {
        const mp_danger_t *d = &w->danger[i];
        const float reach = MP_BOT_NOTICE_WU * MP_BOT_NOTICE_WU;
        if (d->stuck == b->self) continue;
        if (shz_vec3_distance_sqr(mp_bot_v(me), mp_bot_v(d->pos)) > reach) continue;
        if (b->seen_id != 0 && d->id == b->seen_id) *timed = i;
        near[count++] = i;
    }
    return count;
}

static inline int mp_bot_seen_danger(mp_bot_t *b, const mp_bot_world_t *w) {
    const float *me = w->body[b->self].pos;
    int near[MP_BOT_DANGERS_MAX], timed;
    const int count = mp_bot_noticed_near(b, w, me, near, &timed);
    if (timed >= 0) return timed;
    const shz_vec3_t eye = mp_bot_eye(me);
    const float from[3] = { eye.x, eye.y, eye.z };
    for (int k = 0; k < count; k++) {
        const mp_danger_t *d = &w->danger[near[k]];
        if (w->los && !w->los(w->user, from, d->pos)) continue;
        b->seen_id = d->id;
        b->seen_tick = (uint16_t)w->tick;
        return near[k];
    }
    b->seen_id = 0;
    return -1;
}

/* A grenade the bot has perceived for MP_BOT_NOTICE_TICKS (within MP_BOT_NOTICE_WU, in sight:
 * actor_perception.c:5069-5100, 5421) whose danger line passes within its radius + 3.5 wu sends it
 * straight away from the line's nearest point for MP_BOT_AVOID_TICKS, if it still sees it; it
 * keeps aiming and firing. DEPARTURE: OpenCE has no bots; its actors' rule is actions.c:4433-4788
 * handle_danger_avoidance -> action_avoid. The notice roll (notice_projectile_chance,
 * actor_perception.c:6226-6230) is 1.0. Not modelled: the dive (actor_action_try_to_dive), the
 * escape direction search (find_escape_from_danger), the "grenade!" call. */
static inline void mp_bot_avoid(mp_bot_t *b, const mp_bot_world_t *w, mp_bot_out_t *o) {
    const float *me = w->body[b->self].pos;
    const int seen = mp_bot_seen_danger(b, w);
    const int noticed = seen >= 0 && (uint16_t)(w->tick - b->seen_tick) >= MP_BOT_NOTICE_TICKS;
    if (w->tick >= b->avoid_tick && noticed) {
        const mp_danger_t *d = &w->danger[seen];
        shz_vec3_t near;
        const float r = d->radius + MP_BOT_ESCAPE_WU;
        const shz_vec3_t eye = mp_bot_eye(me);
        const float from[3] = { eye.x, eye.y, eye.z };
        const int in_line = mp_bot_danger_line2(me, d, &near) < r * r;
        if (in_line && (!w->los || w->los(w->user, from, d->pos))) {
            b->avoid_tick = w->tick + MP_BOT_AVOID_TICKS;
            b->avoid_from[0] = near.x;
            b->avoid_from[1] = near.y;
            b->avoid_from[2] = near.z;
        }
    }
    if (w->tick >= b->avoid_tick) return;
    shz_vec2_t away = shz_vec2_init(me[0] - b->avoid_from[0], me[1] - b->avoid_from[1]);
    if (shz_vec2_magnitude_sqr(away) < 1.0e-6f) away = shz_vec2_init(b->strafe * (me[1] - b->known[1]), b->strafe * (b->known[0] - me[0]));   /* on the line: sideways to the target */
    if (shz_vec2_magnitude_sqr(away) < 1.0e-6f) away = shz_vec2_init(1.0f, 0.0f);
    away = shz_vec2_normalize(away);
    mp_bot_local_blocked(b, w, MP_LOCAL_AVOID);   /* #40: running into a wall: turn 90 degrees one way, then the other, then straight away again */
    const float turn = b->local_flips % 3u == 1u ? 1.0f : b->local_flips % 3u == 2u ? -1.0f : 0.0f;
    if (turn != 0.0f) away = shz_vec2_init(-away.y * turn, away.x * turn);
    o->move = 1;
    o->move_to[0] = me[0] + away.x * MP_BOT_ESCAPE_WU; o->move_to[1] = me[1] + away.y * MP_BOT_ESCAPE_WU; o->move_to[2] = me[2];
}

/* #40 stand-still watch, after the state's own steering. No 0.5 wu of progress for MP_BOT_STUCK_TICKS: stuck_why says why (the level's row). A walk that goes nowhere (a
 * wall between it and its route's node: mp_nav_nearest is a straight-line nearest node) is BLOCKED: the route and the goal are dropped (an item goal is skipped until a plan
 * succeeds) and it walks MP_BOT_UNSTICK_TICKS, then plans to a new goal. #169 S1 (Scholar's human-bot spec item 1, her profile: about 15 hops a 100 s of walking): the
 * recoveries of a life take turns, the way it was going with a hop (a lip, a step: the level checks the room, mp_level_hop_room), the way it was going crouched
 * (a pipe, a low gap: the crouch capsule), then one random way (as before). A hold the brain chose (a follower beside its mate, a cautious watch, a teabag) is
 * named, not changed. Halo: DCE DEPARTURE (OpenCE has no bots); the FIREFIGHT bots' own stuck detour is src/ai.c's (ai_chase_steer). */
/* #256 (2026-11-10: a bot pushing against something goes a random way after about 1 s, "as long as it is not a cliff"): 1 when a 2 wu walk along unit
 * `dir` is open at `h` wu above the feet and has floor under 1 and 2 wu (a ray through the feet height hits: mp_level_hop_room's ledge test). No los (the brain
 * without a world): 1. Up to 3 rays, once a recovery. */
#define MP_BOT_OPEN_HIGH_WU 0.45f   /* chest: a wall, a crate, a vehicle shut it; a lip under it does not (the hop) */
#define MP_BOT_OPEN_LOW_WU 0.2f     /* knees: a pipe or a beam above it does not shut it (the crouch) */
static inline int mp_bot_way_open_to(const mp_bot_world_t *w, const float me[3], shz_vec2_t dir,
                                     float h, float floor_top, float floor_low) {
    if (!w->los) return 1;
    const float a[3] = { me[0], me[1], me[2] + h }, e[3] = { me[0] + dir.x * 2.0f, me[1] + dir.y * 2.0f, me[2] + h };
    if (!w->los(w->user, a, e)) return 0;
    for (int k = 1; k <= 2; k++) {
        const float x = me[0] + dir.x * (float)k, y = me[1] + dir.y * (float)k;
        const float from[3] = { x, y, me[2] + floor_top }, to[3] = { x, y, me[2] - floor_low };
        if (w->los(w->user, from, to)) return 0;   /* nothing under it: a ledge */
    }
    return 1;
}
static inline int mp_bot_way_open(const mp_bot_world_t *w, const float me[3], shz_vec2_t dir,
                                  float h) {
    return mp_bot_way_open_to(w, me, dir, h, 0.5f, 0.25f);
}

/* The jump's top lifts the feet about 0.69 wu (2.1 wu/s up against 3.21 wu/s^2): a lip under
 * MP_BOT_JUMP_CLEAR_WU with the way open above it and a floor on top is jumped, not hopped.
 * The floor may also be lower (a parapet at a step down): MP_BOT_JUMP_DOWN_WU below the feet,
 * or as low as the point the bot walks to, at most a drop link's fall (mp_nav_bake DROP_MAX). */
#define MP_BOT_JUMP_CLEAR_WU 0.75f
#define MP_BOT_JUMP_FLOOR_WU 1.0f   /* the floor ahead is looked for from this high down */
#define MP_BOT_JUMP_DOWN_WU 1.0f    /* ... to this far below the feet */
#define MP_BOT_JUMP_DROP_WU 3.25f   /* ... or to the target's floor, never deeper than this */
#define MP_BOT_JUMP_LAND_WU 0.25f   /* under the target point */
static inline int mp_bot_jump_open(const mp_bot_world_t *w, const float me[3], shz_vec2_t dir,
                                   float to_z) {
    if (!w->los)
        return 0;   /* no rays: no lip to see, the old hop */
    const float to_floor = me[2] - to_z + MP_BOT_JUMP_LAND_WU;
    const float low = shz_fminf(shz_fmaxf(to_floor, MP_BOT_JUMP_DOWN_WU), MP_BOT_JUMP_DROP_WU);
    return mp_bot_way_open_to(w, me, dir, MP_BOT_JUMP_CLEAR_WU, MP_BOT_JUMP_FLOOR_WU, low);
}
/* The route is walked to its end: no node left, none to plan. */
static inline int mp_bot_route_done(const mp_bot_t *b) {
    return b->route_i >= b->route_n && !b->route_more && !b->need_route;
}

/* The route link it walks now is shut for its plans this life (a body could not walk it):
 * the newest of MP_NAV_SHUT, an older one opens again. */
static inline void mp_bot_shut_link(mp_bot_t *b, const mp_bot_world_t *w) {
    if (!w->nav || b->route_i >= b->route_n)
        return;
    const int from = b->route_i ? b->route[b->route_i - 1] : b->route_from;
    if (from < 0)
        return;
    const mp_nav_link_t *l = mp_bot_link_between(w->nav, (unsigned)from, b->route[b->route_i]);
    if (!l)
        return;
    const uint16_t k = (uint16_t)(l - w->nav->links + 1);
    for (unsigned i = 0; i < MP_NAV_SHUT; i++)
        if (b->shut[i] == k)
            return;
    for (unsigned i = MP_NAV_SHUT - 1u; i > 0; i--)
        b->shut[i] = b->shut[i - 1];
    b->shut[0] = k;
}

/* Item i is not wanted again this life (cleared at the next spawn). */
static inline void mp_bot_item_unreach(mp_bot_t *b, int i) {
    b->items_unreach[(unsigned)i >> 5] |= 1u << ((unsigned)i & 31u);
}

static inline void mp_bot_stuck(mp_bot_t *b, const mp_bot_world_t *w, mp_bot_out_t *o) {
    const float *me = w->body[b->self].pos;
    if (!w->stuck_watch) return;
    if (w->tick < b->unstick_until) {
        o->move = 1;
        o->crouch = b->unstick_kind == MP_UNSTICK_CROUCH;
        o->move_to[0] = me[0] + b->unstick_dir[0] * 2.0f; o->move_to[1] = me[1] + b->unstick_dir[1] * 2.0f; o->move_to[2] = me[2];
        return;
    }
    if (b->state == MP_BOT_SPAWN || o->climb || shz_vec2_distance_sqr(shz_vec2_init(me[0], me[1]), shz_vec2_init(b->stuck_ref[0], b->stuck_ref[1])) > MP_BOT_STUCK_WU * MP_BOT_STUCK_WU) {   /* a climb moves in z only: MP_BOT_CLIMB_TICKS watches it */
        b->stuck_ref[0] = me[0]; b->stuck_ref[1] = me[1]; b->stuck_tick = w->tick; b->stuck_why = MP_STUCK_NONE; b->stuck_walk = 0;
        return;
    }
    if (!o->move) {
        if (w->tick - b->stuck_tick >= MP_BOT_STUCK_TICKS) b->stuck_why = b->follow != MP_NONE && b->state == MP_BOT_ROAM ? MP_STUCK_FOLLOW : b->state == MP_BOT_ENGAGE ? MP_STUCK_WATCH : MP_STUCK_HOLD;
        return;
    }
    if (b->stuck_why != MP_STUCK_NONE && b->stuck_why != MP_STUCK_BLOCKED) b->stuck_why = MP_STUCK_NONE;   /* the hold ended: it walks again */
    if (++b->stuck_walk < MP_BOT_PUSH_TICKS) return;
    b->stuck_walk = 0;
    b->stuck_why = MP_STUCK_BLOCKED;
    if (b->stuck_n < 255) b->stuck_n++;
    mp_bot_shut_link(b, w);
    if (b->state == MP_BOT_ENGAGE) b->wall_until = w->tick + MP_BOT_WALL_HOLD_TICKS;   /* #40 (her three recorded matches: 50 of 72 BOT stuck rows were a chase, route 0/0): the walk at the target found no route, each recovery cleared the failed plan and the bot walked at the wall again, 22 recoveries a match; it now holds and fires 5 s */
    if (b->goal_item >= 0 && b->goal_item < w->item_count && b->goal_item < MP_BOT_ITEM_BITS) {
        const float *ip = w->item[b->goal_item].pos;
        if (shz_vec2_distance_sqr(shz_vec2_init(ip[0], ip[1]), shz_vec2_init(me[0], me[1])) <= 4.0f * MP_BOT_NODE_WU * MP_BOT_NODE_WU)   /* it stands at the spot but cannot touch it (a height
            * the touch refuses): done for it until it refills, as a touch, or every bot of the match comes back to it */
            b->items_done[(unsigned)b->goal_item >> 5] |= 1u << ((unsigned)b->goal_item & 31u);
        else if (mp_bot_route_done(b))
            mp_bot_item_unreach(b, b->goal_item);   /* at its node, not at it */
        b->skip_item = b->goal_item;
    }
    b->goal_item = -1; b->goal_node = MP_NAV_NONE; b->goal_pos[0] = 3.4e38f;
    b->route_n = b->route_i = 0; b->need_route = b->route_more = b->plan_failed = 0;
    b->repos_tick = w->tick;   /* a blocked strafe turns */
    unsigned kind = mp_bot_unstick_kind(b->stuck_n);
    const shz_vec2_t way = shz_vec2_init(o->move_to[0] - me[0], o->move_to[1] - me[1]);
    const float len = shz_vec2_magnitude(way);
    shz_vec2_t dir = shz_vec2_init(0.0f, 0.0f);
    int open = 0;
    int jump = 0;
    if (kind != MP_UNSTICK_AROUND && len > 0.05f) {   /* over / under: the way it was going, when that way is open above a lip (hop) or under a pipe (crouch) */
        dir = shz_vec2_scale(way, 1.0f / len);
        jump = mp_bot_jump_open(w, me, dir, o->move_to[2]);   /* a lip under the jump's top: on either turn */
        if (jump)
            kind = MP_UNSTICK_HOP;
        const float h = kind == MP_UNSTICK_HOP ? MP_BOT_OPEN_HIGH_WU : MP_BOT_OPEN_LOW_WU;
        open = jump || mp_bot_way_open(w, me, dir, h);
    }
    if (!open) {   /* #256: one random way that is open and has floor (never off a ledge) */
        kind = MP_UNSTICK_AROUND;
        const float start = mp_bot_rand(b) * 6.2831853f;
        for (int t = 0; t < MP_BOT_UNSTICK_TRIES && !open; t++) {
            const shz_sincos_t d = shz_sincosf(start + (float)t * (6.2831853f / MP_BOT_UNSTICK_TRIES));
            dir = shz_vec2_init(d.cos, d.sin);
            open = mp_bot_way_open(w, me, dir, MP_BOT_OPEN_HIGH_WU);
        }
    }
    b->stuck_tick = w->tick;   /* the next second counts from here */
    if (!open) { o->move = 0; return; }   /* boxed in on every side, or ledges all round: it stands this second and tries again */
    b->unstick_kind = (uint8_t)kind;
    b->unstick_dir[0] = dir.x; b->unstick_dir[1] = dir.y;
    b->unstick_until = w->tick + MP_BOT_UNSTICK_TICKS;
    o->move = 1;
    /* one hop as it sets off (the level lifts it only with room over the head and a floor ahead) */
    o->hop = kind == MP_UNSTICK_HOP && !jump;
    o->jump = (uint8_t)jump;   /* or one forward jump over the lip */
    o->crouch = kind == MP_UNSTICK_CROUCH;
    o->move_to[0] = me[0] + dir.x * 2.0f; o->move_to[1] = me[1] + dir.y * 2.0f; o->move_to[2] = me[2];
}

/* F-MP-NAV-CROUCH runtime half (b7, Lead): 1 while the bot walks a route link the bake marks low (a WALK link with PAD bit 0: a low beam, the Blood Gulch flag rooms,
 * mp_nav_bake). Look only: a bot's body is one sphere on the mover (OpenCE bipeds.c:664 biped_get_physics_pill: only the player has the pill height), so the beam never
 * stops it; crouched, its head no longer walks through the beam. Speed unchanged. Only a step of its route (move_to = the next node), never a fight step; the first
 * link of a plan has no node before it here (the route starts after the plan's start node): stands there. Scans the node's own links (a few). */
static inline int mp_bot_low_link(const mp_bot_t *b, const mp_bot_world_t *w, const mp_bot_out_t *o) {
    if (!w->nav || b->route_i == 0 || b->route_i >= b->route_n) return 0;
    const unsigned from = b->route[b->route_i - 1], to = b->route[b->route_i];
    if (from >= w->nav->node_count || to >= w->nav->node_count) return 0;
    const float *p = w->nav->nodes[to].pos;
    if (o->move_to[0] != p[0] || o->move_to[1] != p[1] || o->move_to[2] != p[2]) return 0;
    const mp_nav_node_t *n = &w->nav->nodes[from];
    for (unsigned k = n->first; k < (unsigned)n->first + n->count && k < w->nav->link_count; k++)
        if (w->nav->links[k].to == to) return w->nav->links[k].kind == MP_LINK_WALK && (w->nav->links[k].pad & 1u);
    return 0;
}

/* A route link the bake marks JUMP is a floor step the body cannot walk up. At the step's near
 * node, or once the walk has pressed on the step for MP_BOT_STEP_PRESS_TICKS, with the step's
 * top still above the feet, the bot jumps toward the next node, at most every
 * MP_BOT_STEP_COOL_TICKS. The bake checked the link's floor and chest ray, so there is no
 * way-open test here (a ramp beyond the step would shut mp_bot_jump_open's 2 wu ray). The level
 * jumps (mp_level_bot_jump) and steers in the air along unstick_dir. Only a step of its route,
 * never a fight step. */
#define MP_BOT_STEP_JUMP_WU 1.5f     /* jump only this near the node (2D) */
#define MP_BOT_STEP_PRESS_TICKS 6    /* ticks of walk with no 0.5 wu of progress */
#define MP_BOT_STEP_AT_WU 0.35f      /* at the step's near node: this near (2D) */
#define MP_BOT_STEP_COOL_TICKS 20    /* a step jump again after this long, if it did not get up */
#define MP_BOT_STEP_RISE_MIN_WU 0.15f   /* the node must be this far above the feet */
#define MP_BOT_STEP_MIN_WU 0.05f     /* nearer than this (2D) there is no way to jump along */
/* The node the route link walked now starts at, or MP_NAV_NONE. */
static inline int mp_bot_link_from(const mp_bot_t *b) {
    return b->route_i ? (int)b->route[b->route_i - 1] : (int)b->route_from;
}

static inline int mp_bot_step_link(const mp_bot_t *b, const mp_bot_world_t *w) {
    if (!w->nav || b->route_i >= b->route_n)
        return 0;
    const int from = mp_bot_link_from(b);
    if (from < 0 || (unsigned)from >= w->nav->node_count)
        return 0;
    const mp_nav_link_t *l = mp_bot_link_between(w->nav, (unsigned)from, b->route[b->route_i]);
    return l && l->kind == MP_LINK_JUMP;
}

/* 1 when the body stands at the step's near node (2D), so the step face is right ahead. */
static inline int mp_bot_at_step(const mp_bot_t *b, const mp_bot_world_t *w) {
    const float *at = w->nav->nodes[mp_bot_link_from(b)].pos;
    const float *me = w->body[b->self].pos;
    const shz_vec2_t off = shz_vec2_init(at[0] - me[0], at[1] - me[1]);
    return shz_vec2_magnitude_sqr(off) <= MP_BOT_STEP_AT_WU * MP_BOT_STEP_AT_WU;
}

static inline void mp_bot_step_jump(mp_bot_t *b, const mp_bot_world_t *w, mp_bot_out_t *o) {
    if (!o->move || o->climb || w->tick < b->hop_tick || !mp_bot_step_link(b, w))
        return;
    if (b->stuck_walk < MP_BOT_STEP_PRESS_TICKS && !mp_bot_at_step(b, w))
        return;
    const float *p = w->nav->nodes[b->route[b->route_i]].pos;
    const float *me = w->body[b->self].pos;
    if (o->move_to[0] != p[0] || o->move_to[1] != p[1] || p[2] - me[2] < MP_BOT_STEP_RISE_MIN_WU)
        return;
    const shz_vec2_t way = shz_vec2_init(p[0] - me[0], p[1] - me[1]);
    const float len = shz_vec2_magnitude(way);
    if (len > MP_BOT_STEP_JUMP_WU || len < MP_BOT_STEP_MIN_WU)
        return;
    const shz_vec2_t dir = shz_vec2_scale(way, shz_invf(len));
    b->hop_tick = w->tick + MP_BOT_STEP_COOL_TICKS;
    b->unstick_dir[0] = dir.x;
    b->unstick_dir[1] = dir.y;
    o->jump = 1;
}

/* #227 CLIMB runtime (b8, Lead; Junior's ladder bake 6571984d): on a ladder link of its route with height still to go, the bot pushes into the ladder face (the shaft node's xy:
 * the climbable surfaces' centre; its links are all ladder links) and the level gives the mover a look up or down: OpenCE's mover takes a climbable surface the biped faces as
 * its ground (bipeds.c:2841 support rule) and moves along that wall by the aim projected on it, the z x5 (bipeds.c:2503-2531, bipmove.c wall branch); with a level aim the
 * projection is nothing and the body stands. No shot, grenade or hop on the ladder (bots only). MP_BOT_CLIMB_TICKS on one link: the route is dropped, the hunt and the type's
 * objective rest MP_BOT_UNREACH_TICKS (#227 roam) and it plans again. The same answer called twice a tick (the level calls it again after a type's goal step). */
static inline int mp_bot_shaft(const mp_nav_t *nav, unsigned n) {
    const mp_nav_node_t *s = &nav->nodes[n];
    for (unsigned k = s->first; k < (unsigned)s->first + s->count && k < nav->link_count; k++) if (!(nav->links[k].pad & 2u)) return 0;
    return s->count > 0;
}

static inline void mp_bot_climb(mp_bot_t *b, const mp_bot_world_t *w, mp_bot_out_t *o) {
    o->climb = 0;
    if (!o->move || !w->nav || b->route_i == 0 || b->route_i >= b->route_n) { b->climb_tick = 0; return; }
    const unsigned from = b->route[b->route_i - 1], to = b->route[b->route_i];
    if (!mp_bot_climb_link(w->nav, from, to)) { b->climb_tick = 0; return; }
    const float *p = w->nav->nodes[to].pos, *me = w->body[b->self].pos;
    if (o->move_to[0] != p[0] || o->move_to[1] != p[1] || shz_fabsf(p[2] - me[2]) <= MP_BOT_CLIMB_Z) { b->climb_tick = 0; return; }
    if (!b->climb_tick) b->climb_tick = w->tick ? w->tick : 1;
    else if (w->tick - b->climb_tick >= MP_BOT_CLIMB_TICKS) {
        b->climb_tick = 0; b->route_n = b->route_i = 0; b->route_more = 0; b->need_route = 1;
        mp_bot_no_route(b, w->tick);
        return;
    }
    const float *f = mp_bot_shaft(w->nav, to) ? p : w->nav->nodes[from].pos;
    o->move_to[0] = f[0]; o->move_to[1] = f[1];
    o->climb = p[2] > me[2] ? 1 : -1;
    o->fire = o->grenade = o->hop = o->jump = 0;
}

static inline void mp_bot_think(mp_bot_t *b, const mp_bot_world_t *w, const mp_bot_self_t *s, int *rays, mp_bot_out_t *o) {
    dce_memset(o, 0, sizeof(*o));
    if (b->self < 0 || b->self >= w->count) return;
    if (!w->body[b->self].alive) {
        b->state = MP_BOT_DEAD; b->target = MP_NONE; b->route_n = b->route_i = 0; b->need_route = b->route_more = b->plan_failed = 0; b->unreach_until = 0;
        b->goal_node = MP_NAV_NONE; b->goal_item = b->skip_item = -1;
        dce_memset(b->items_unreach, 0, sizeof(b->items_unreach));   /* a new spawn: another place, other routes */
        dce_memset(b->shut, 0, sizeof(b->shut));
        b->tb_n = 0; b->hold_until = 0; b->wall_until = 0; b->climb_tick = 0;   /* a death ends a teabag, a cover hold, a wall hold and a climb */
        b->stuck_why = MP_STUCK_NONE; b->stuck_n = 0; b->unstick_until = 0; b->dwell_until = 0;
        b->steal = MP_NONE;   /* #169 S6: a death ends the hunt for the taker */
        return;
    }
    if (b->state == MP_BOT_DEAD) {
        b->state = MP_BOT_SPAWN; b->state_tick = w->tick; b->goal_pos[0] = 3.4e38f; mp_bot_set_anchor(b, w);
        /* A new life starts calm. */
        b->last_health = s->health;
        b->panic_until = 0;
        b->stuck_ref[0] = w->body[b->self].pos[0]; b->stuck_ref[1] = w->body[b->self].pos[1]; b->stuck_tick = w->tick;   /* #40: the 2 s count from the spawn */
    }
    b->gun[0] = s->gun[0]; b->gun[1] = s->gun[1]; b->low = s->low; b->seat = s->seat; b->carry = s->carry;
    if (s->low < 2) b->dry_ticks = 0;
    if (!b->seat) mp_bot_items_touch(b, w);
    mp_bot_steal(b, w);
    if (b->target == MP_NONE && s->hurt && mp_bot_q(b, MP_Q_RECKLESS) && (!b->blind_until || w->tick >= b->blind_until + MP_BOT_BLIND_REARM_TICKS)) b->blind_until = w->tick + MP_BOT_BLIND_TICKS;   /* a clown hit from nowhere looks the other way a moment */
    if (!(b->target == MP_NONE && w->tick < b->blind_until)) mp_bot_sense(b, w, s, rays);
    mp_bot_panic_check(b, w, s);   /* a hard hit or a low shield starts a panic */
    const int target = b->target != MP_NONE;
    int next = b->state;
    if (b->state == MP_BOT_SPAWN && !target && w->tick - b->state_tick < MP_BOT_SPAWN_TICKS) next = MP_BOT_SPAWN;
    else if (!target) next = MP_BOT_ROAM;
    else if (mp_bot_retreats(b, s, b->state == MP_BOT_RETREAT)) next = MP_BOT_RETREAT;
    else next = MP_BOT_ENGAGE;
    if (b->state == MP_BOT_RETREAT && next != MP_BOT_RETREAT && target) {   /* a coward holds its cover a while after the shield is back */
        const mp_bot_persona_t *p = mp_bot_persona(b);
        if (p && p->hold) {
            if (!b->hold_until) b->hold_until = w->tick + (int32_t)p->hold * 15;
            if (w->tick < b->hold_until) next = MP_BOT_RETREAT; else b->hold_until = 0;
        }
    }
    if (next != b->state) { b->state = (uint8_t)next; b->state_tick = w->tick; b->goal_item = -1; b->dwell_until = 0; }
    switch (b->state) {
    case MP_BOT_ROAM: mp_bot_roam(b, w, o); break;
    case MP_BOT_ENGAGE: mp_bot_engage(b, w, s, o); break;
    case MP_BOT_RETREAT: mp_bot_aim_fire(b, w, s, o); mp_bot_retreat(b, w, o); break;
    default: break;   /* SPAWN: stand and look */
    }
    if (b->seat) o->grenade = 0;   /* #209: no throw from a seat (as a guest's: mp_level_remote_passenger_fire) */
    /* a gun or passenger seat: it aims and fires, the driver moves it */
    if (b->seat == MP_SEAT_RIDE || (b->seat == MP_SEAT_DRIVE && s->hold)) {
        o->move = 0;
        o->crouch = 0;
        o->hop = 0;
        o->jump = 0;
        o->climb = 0;
        b->stuck_ref[0] = w->body[b->self].pos[0];
        b->stuck_ref[1] = w->body[b->self].pos[1];
        b->stuck_tick = w->tick;
        return;
    }
    mp_bot_teabag(b, w, s, o);
    mp_bot_climb(b, w, o);
    mp_bot_step_jump(b, w, o);
    mp_bot_stuck(b, w, o);
    mp_bot_avoid(b, w, o);
    if (o->move && !(w->tick < b->unstick_until && b->unstick_kind == MP_UNSTICK_CROUCH)) o->crouch = 0;   /* a bot that walks (a grenade to run from) stands; #169 S1: the crouched recovery walk stays down */
    if (o->move && mp_bot_low_link(b, w, o)) o->crouch = 1;   /* F-MP-NAV-CROUCH: under a low beam (look only) */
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
    for (int i = 0; i < n; i++)   /* #40: two followers that took each other would both hold for ever: the first of the pair roams, the other follows it */
        for (int k = i + 1; k < n; k++)
            if (bots[i].follow >= 0 && bots[i].follow == bots[k].self && bots[k].follow == bots[i].self) bots[i].follow = MP_NONE;
}

/* All bots of a frame. The first bot moves on by the budget each tick, so a short ray budget is shared out over the ticks (Senior 2026-11-03: no
 * starvation; 7 bots, 2 rays: every bot gets a ray within 4 ticks). */
/* #40: with more bots than rays a bot spends at most one ray a tick (its current target first, mp_bot_sense): the first bot's view of a crowd ate the whole budget, so with 8 bots
 * and 4 rays (the turn then starts at 0 or 4 only) bots 2, 3, 6, 7 never saw anyone. Now each tick serves the next `rays` bots in a row: 7 bots, 4 rays, every bot sees within 2 ticks. */
static inline void mp_bots_think(mp_bot_t *bots, int n, const mp_bot_world_t *w, const mp_bot_self_t *selves, int rays, mp_bot_out_t *outs) {
    if (n <= 0) return;
    mp_bots_follow(bots, n, w);
    const int first = (int)(((uint32_t)w->tick * (uint32_t)(rays > 0 ? rays : 1)) % (uint32_t)n);
    const int cap = n > rays ? 1 : rays;
    for (int k = 0; k < n; k++) {
        const int i = (first + k) % n;
        int mine = rays < cap ? rays : cap;
        const int had = mine;
        mp_bot_think(&bots[i], w, &selves[i], &mine, &outs[i]);
        rays -= had - mine;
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
