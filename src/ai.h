/* Scenario AI orders for the campaign: command lists, scripted stances, squads, platoons and firing positions.
 *
 * Source of truth (<OpenCE checkout>/source/ai/): action_obey.c (the command list executor: begin :1674,
 * perform :2502, end :1325, individual_perform :2802), ai_script.c (the hs functions: ai_migrate :2558, ai_defend :1204, ai_command_list
 * :3923, ai_magically_see_encounter :3689, ai_command_list_status :4354), encounters.c (squad migration, platoon rules and maneuvers,
 * follow), actor_firing_position.c (firing groups). The port keeps the shape of these and drops what it has no use for (vehicles, swarms,
 * vocalisation, animations); every difference is listed in docs/archive/campaign/CAMPAIGN_RUNTIME.md ("AI").
 *
 * Data comes from campaign/ai.bin (tools/assets/convert_ai.py). The state is value only and is saved with the checkpoint. A unit is a
 * campaign spawn; only the units that have an actor (gameplay.c, the 32 nearest the player) are run. */
#ifndef AI_H
#define AI_H

#include <stdint.h>
#include "ai_nav.h"
#include "campaign.h"
#include "gameplay.h"

/* command list atoms, tools/assets/convert_ai.py ATOMS order */
enum { AI_ATOM_PAUSE, AI_ATOM_GO_TO, AI_ATOM_GO_TO_AND_FACE, AI_ATOM_MOVE_DIRECTION, AI_ATOM_LOOK, AI_ATOM_ANIMATION_MODE, AI_ATOM_CROUCH,
       AI_ATOM_SHOOT, AI_ATOM_GRENADE, AI_ATOM_VEHICLE, AI_ATOM_RUNNING_JUMP, AI_ATOM_TARGETED_JUMP, AI_ATOM_SCRIPT, AI_ATOM_ANIMATE,
       AI_ATOM_RECORDING, AI_ATOM_ACTION, AI_ATOM_VOCALIZE, AI_ATOM_TARGETING, AI_ATOM_INITIATIVE, AI_ATOM_WAIT, AI_ATOM_LOOP, AI_ATOM_DIE,
       AI_ATOM_MOVE_IMMEDIATE, AI_ATOM_LOOK_RANDOM, AI_ATOM_LOOK_PLAYER, AI_ATOM_LOOK_OBJECT, AI_ATOM_SET_RADIUS, AI_ATOM_TELEPORT,
       AI_ATOM_NONE = 255 };
enum { AI_WAIT_ALERTED, AI_WAIT_VISIBLE_ENEMY, AI_WAIT_TOLD_TO_ADVANCE };      /* ai_scenario_definitions.h :240 */
enum { AI_GO_TO_STOP_AT_POINT, AI_GO_TO_KEEP_MOVING };                         /* :148 */
#define AI_LOOP_UNTIL_TOLD_TO_ADVANCE 1                                        /* :132 */
#define AI_MAX_LOOPS 10                                                        /* action_obey.c:279 OBEY_MAXIMUM_LOOP_COUNT */

enum { AI_STATE_NONE, AI_STATE_SEARCHING, AI_STATE_GUARDING, AI_STATE_FLEEING };
enum { AI_SQUAD_NEVER_SEARCH = 2, AI_SQUAD_TIMER_STARTS_IMMEDIATELY = 4, AI_SQUAD_DELAY_FOREVER = 8, AI_SQUAD_MAGIC_SIGHT_AFTER_TIMER = 16,
       AI_SQUAD_AUTOMATIC_MIGRATION = 32 };   /* ai_scenario_definitions.h :28 */
enum { AI_PLATOON_FLEE_UPON_MANEUVER = 1, AI_PLATOON_ADVANCING = 2, AI_PLATOON_INITIALLY_DEFENDING = 4 };   /* :49 */
enum { AI_RULE_NEVER, AI_RULE_75_STRENGTH, AI_RULE_50_STRENGTH, AI_RULE_25_STRENGTH, AI_RULE_ANYBODY_DEAD, AI_RULE_25_DEAD, AI_RULE_50_DEAD,
       AI_RULE_75_DEAD, AI_RULE_ALL_BUT_ONE_DEAD, AI_RULE_ALL_DEAD };   /* :57 */

typedef struct { uint32_t first_atom, atom_count, first_point, point_count; } ai_list_t;
typedef struct { uint8_t type, modifier; int16_t command, point1, point2; float p1, p2; } ai_atom_t;
typedef struct { float pos[3]; } ai_point_t;
typedef struct { uint32_t first_squad, squad_count, first_platoon, platoon_count, first_position, position_count, flags, pad; } ai_encounter_t;
typedef struct { int16_t platoon, maneuver_to; uint32_t flags; float delay; uint8_t initial, ret; uint16_t major_upgrade; uint32_t mask[7]; } ai_squad_t;   /* major_upgrade: the squad's `major upgrade` (ai_scenario_definitions.h: 0 normal, 1 few, 2 many, 3 none, 4 all) + 1; 0 in an older file: no upgrade */
typedef struct { uint32_t flags; uint8_t defend_rule, maneuver_rule; uint16_t pad; } ai_platoon_t;
typedef struct { float pos[3]; uint8_t group, pad; int16_t cluster; } ai_position_t;
enum { AI_MASK_ATTACKING, AI_MASK_ATTACKING_SEARCH, AI_MASK_ATTACKING_GUARD, AI_MASK_DEFENDING, AI_MASK_DEFENDING_SEARCH, AI_MASK_DEFENDING_GUARD,
       AI_MASK_PURSUING };

typedef struct { uint32_t first_participant, participant_count; } ai_conversation_t;
typedef struct { uint32_t encounter; uint8_t optional, pad[3]; } ai_participant_t;   /* encounter 0xffffffff: a disembodied voice */
/* DCAI version 2: per conversation (convert_ai.py). flags: the scenario's ai_conversation flags (AI_CONV_KEEP_TRYING); trigger_distance, run_to: wu, 0 none. A version 1 file has none. */
typedef struct { uint32_t flags; float trigger_distance, run_to; } ai_gate_t;
#define AI_CONV_KEEP_TRYING (1u << 6)   /* _ai_conversation_keep_trying_to_play_bit (ai_communication.c:596) */

typedef struct {
    void *storage;
    void *aligned;   /* #491: the conversation, participant and gate tables, copied to a 4 byte aligned block (ai_load) */
    uint32_t list_count, atom_count, point_count, encounter_count, squad_count, platoon_count, position_count, spawn_list_count;
    uint32_t conversation_count, participant_count;
    const ai_list_t *lists;
    const ai_atom_t *atoms;
    const ai_point_t *points;
    const ai_encounter_t *encounters;
    const ai_squad_t *squads;
    const ai_platoon_t *platoons;
    const ai_position_t *positions;
    const int16_t *spawn_lists;   /* per campaign spawn id: the command list it starts with, -1 none */
    const ai_conversation_t *conversations;
    const ai_participant_t *participants;
    const ai_gate_t *gates;   /* conversation_count rows, NULL for a version 1 file */
    uint32_t bombard_tag;     /* version 3: the firing actv of the map's bombarding variant (b40's wraith pilot), range 0: none */
    float bombard_range;
    float bombard_super_ballistic;   /* version 4 (#272): the same variant's `super ballistic range` (actor_combat.c:1881-1886): a target farther away is lobbed, 0 never */
} ai_data_t;

int ai_load(ai_data_t *d, const char *path);          /* 0 ok; a damaged or missing file leaves d empty (the AI then only does what gameplay.c does) */
void ai_free(ai_data_t *d);

/* ---- state (saved with the checkpoint) ---- */
enum { AI_CL_TOLD = 1, AI_CL_WAITING = 2, AI_CL_FINISHED = 4, AI_CL_DEST = 8, AI_CL_FACE = 16, AI_CL_ARRIVED = 32 };
#define AI_NO_LIST (-1)
typedef struct {
    int16_t list;            /* scenario command list, AI_NO_LIST none */
    uint8_t cur;             /* current atom, 255: none yet (simple_control->current_command_index NONE) */
    uint8_t flags;           /* AI_CL_*: told to advance, waiting for the advance notification, finished, a destination is set */
    int16_t pause;           /* ticks (simple_control->pause_timer) */
    uint8_t loops, pad;
    float dest[3], face[3], radius;
    int32_t last_tick;       /* the last game tick a list ran (actor->state.last_command_list_time; status 1 for 150 ticks after) */
    int16_t stuck;           /* ticks on the current go to */
} ai_cl_t;

enum { AI_U_BRAINDEAD = 1, AI_U_FREE = 2, AI_U_HELD = 4, AI_U_PLAYFIGHT = 8, AI_U_WAKE_SIGHT = 16, AI_U_IGNORED = 32,
       AI_U_BOARD = 64, AI_U_IMPERVIOUS = 128 };   /* AI_U_IMPERVIOUS: unit_impervious */   /* AI_U_BOARD (work item E): the unit walks to a vehicle seat (actions.c actor_action_try_to_enter_vehicle -> _actor_action_vehicle): ai_update steers it to the spot
                             * ai_world_t.board_dest answers and runs no command list, firing position or chase for it; the flag clears itself when board_dest has no walk for the unit */
enum { AI_U2_PREFERRED = 1, AI_U2_NO_MELEE = 2, AI_U2_BERSERK = 4 };   /* ai_prefer_target */
typedef struct {
    ai_cl_t cl;
    uint16_t encounter;      /* the unit's current encounter, squad and platoon: they start as the spawn row's and migration changes them */
    uint8_t squad, platoon;
    uint8_t flags;           /* AI_U_* */
    uint8_t flags2;          /* AI_U2_* */
    uint8_t state;           /* AI_STATE_* */
    int16_t position;        /* chosen firing position (index in the encounter's list), -1 none */
    uint16_t reselect;       /* ticks until the firing position is chosen again */
    int16_t avoid;           /* a firing position the unit could not reach: not chosen again (-1 none) */
    int16_t discarded[3];    /* WP7: the three before it, and the positions it left on its own: OpenCE keeps four discards per actor
                              * (actors.h NUMBER_OF_DISCARDED_FIRING_POSITIONS_PER_ACTOR, actor_firing_position.c:1078 actor_discard_firing_position),
                              * one slot only made two unreachable positions take turns for ever */
    uint16_t stall;          /* ticks the distance to the firing position has not shrunk */
    float last_distance;
    int32_t release_tick;    /* AI_U_HELD: the tick the squad delay ends, -1 never (delay forever) */
} ai_unit_t;

#define AI_MAX_PAIRS 24
typedef struct { uint32_t a, b; int32_t until; } ai_pair_t;          /* ai_magically_see_encounter a b: a's units know b's until `until` */
enum { AI_SENSE_BLIND = 1, AI_SENSE_DEAF = 2 };
typedef struct {
    uint8_t defending;       /* platoon bits for the first 8 platoons of an encounter (the a10 maximum is 5) */
    uint8_t maneuvering;     /* platoon bits: ai_retreat / the maneuver rule fired */
    uint8_t follow;          /* encounter->follow_target_type: 0 none, 1 ai_follow_target_players, 2 ai_follow_target_ai (follow_ref) */
    uint8_t playfight;
    uint8_t rule_done;       /* platoon bits whose defend rule already fired */
    uint8_t maneuver_off;    /* platoon bits ai_maneuver_enable switched off (platoon->maneuver_disable) */
    uint8_t senses;          /* AI_SENSE_*: encounter->blind / encounter->deaf (ai_set_blind / ai_set_deaf); the byte that was struct padding, so the state does not grow */
    uint8_t force_active;    /* ai_force_active (ai_script.c:1588 encounter->force_active): its actors never go dormant (PERF_PLAN phase 7) */
    uint32_t dormant_off[2]; /* squads 0..63: squad->disable_dormant (ai_allow_dormant false, ai_script.c:1363) */
    uint32_t auto_flip[2];   /* squads 0..63: the squad's automatic_migration_target differs from its definition bit (ai_automatic_migration_target, ai_script.c:1462) */
    uint16_t link[3];        /* ai_link_activation (encounters.c:1418 encounter_link_activation): up to 3 linked encounters, encounter + 1, 0 none */
    int32_t pvs_until;       /* the tick until which the encounter counts as active: an actor of it wanted to be awake (in the players' PVS) at tick - ENCOUNTER_REMAIN_ACTIVE_TIME (150, encounters.c:334) */
    uint32_t follow_ref;     /* encounter->follow_target_ai_index (ai_follow_target_ai, ai_script.c:1581): the ai reference whose living actors the squads follow, when follow == 2 */
    float follow_distance;   /* encounter->follow_target_distance (ai_follow_distance, ai_script.c:1508): the tolerance of the follow migration (encounters.c:3862); 0 unset, 2 wu */
} ai_encounter_state_t;
/* J2c: the panic types src/ai.c raises (OpenCE actions.c:264 _actor_panic_*; 4 has no name in the source: J2b's no-cover fallback) and the forced flee
 * (action_flee.c:343-395 forced_flee_ticks = 6 x 30) */
enum { AI_PANIC_DAMAGE = 1, AI_PANIC_FRIEND_KILLED = 3, AI_PANIC_NO_COVER = 4, AI_PANIC_PLATOON = 6, AI_PANIC_LEADER_KILLED = 8, AI_PANIC_ATTACHED = 10, AI_PANIC_INITIAL_FLEE = 13 };   /* 13: actions.c:984-991 an initial fleeing state */
#define AI_PANIC_FORCED_TICKS 180
typedef struct {
    int32_t flee_failed;     /* last_flee_failed_time + 1, 0 none (actions.c:1707-1775 skips a panic for 7 ticks after a failed flee) */
    uint16_t cower;          /* ticks of the panicked cower left (action_guard.c:297-303 rand(cowering time) x 30) */
    uint8_t type;            /* the panic flee's panic type (actions.c:264 _actor_panic_*), 0 none */
    uint8_t forced;          /* forced_flee_ticks (action_flee.c:343-395: 6 s when forced) */
    uint8_t pending;         /* stimuli.panic_type of the next decision, the highest raised (actor_stimulus.c) */
    uint8_t stationary;      /* flee_stationary_ticks of a blind panic (action_flee.c:374-378) */
    uint8_t pad[2];
} ai_panic_t;
/* The per-spawn tables (unit[], service[]) are one heap block of `rows` entries, sized by ai_reset to the campaign's spawn rows rounded up to 32 (package rows plus the runtime
 * rows), not to CAMPAIGN_MAX_SPAWNS: a10 / a30 / b30 hold 256 rows, a50 736, c10 1280 (DREAMCAST ADAPTATION, RAM: docs/archive/campaign/CAMPAIGN_RUNTIME.md "Spawn tables sized at load").
 * The struct holds pointers: never copy it with `=`; ai_state_copy is the one deep copy (the checkpoint), ai_state_release frees the block. */
typedef struct {
    ai_unit_t *unit;         /* rows units, by spawn id */
    uint8_t *service;        /* rows entries, inside the same block */
    uint32_t rows;
    ai_encounter_state_t encounter[CAMPAIGN_MAX_ENCOUNTERS];
    ai_pair_t magic[AI_MAX_PAIRS];
    int32_t tick;
    /* The actor timeslice (OpenCE actors.c:1381-1419 actor_get_timeslice, PERF_PLAN phase 8): service[] = actor->meta.service_timer per unit;
     * service_last / service_now = ai_globals->last_highest_service_timer / current_highest_service_timer. */
    uint8_t service_last, service_now;
    uint8_t inactive;        /* ai_globals->ai_active == FALSE (work item F, AI_OP_ACTIVE): zero = active, so a zeroed state is the OpenCE default (ai_initialize_for_new_map sets ai_active TRUE) */
    /* J2b: emotions.last_active_cover_seeking_time per actor slot (actions.c:1820-1825), the tick of the last cover attempt, 0 none. By slot, not by unit row: the
     * unit table has rows for every spawn (up to 1280, twice with the checkpoint) and no spare bytes; a slot's next actor may wait out a stale stamp (under 1 s). */
    int32_t cover_last[GP_MAX_ACTORS];
    /* J2c: the panic of the actor in each slot (OpenCE stimuli.panic_type, the flee state's panic_type / forced_flee_ticks / flee_stationary_ticks, the
     * guard's cower_ticks, last_flee_failed_time), by slot as cover_last; dead_seen: the slots whose death src/ai.c has already told the living about. */
    ai_panic_t panic[GP_MAX_ACTORS];
    uint32_t dead_seen;
} ai_state_t;
/* Copies every field of src into dst, the unit and service tables included, into dst's own block (made or resized to src's rows): 0, or -1 when that block cannot be
 * allocated (dst is then unchanged). dst and src never share a block. */
int ai_state_copy(ai_state_t *dst, const ai_state_t *src);
/* Frees the block; the state is empty (rows 0) until the next ai_reset. */
void ai_state_release(ai_state_t *s);

/* path waypoints and line of sight, supplied by the level (BSP clusters, collision) */
typedef struct {
    void *user;
    const ai_nav_t *nav;                                                     /* NULL: units walk straight */
    float (*trace)(void *user, const float from[3], const float to[3]);      /* 1 when clear (gameplay_world_t.trace) */
    const gameplay_world_t *combat;                                          /* the level's combat world, so a scripted death (AI_ATOM_DIE) emits GP_EVENT_ACTOR_DEAD
                                                                              * (body, death clip, weapon drop); NULL: the kill is recorded without the level's events */
    /* WP7: the fraction (1: all of it) of the straight walk `from` -> `to` (same height, AI_PATH_LIFT over the feet) that the BODY gets through; level.c answers it with
     * the real actor move (OpenCE's collision_move_pill: the climb over lips and the slide). The corner skip, the stuck detour and the unreachable-position penalty of the steering ask this
     * instead of a point ray (OpenCE smooths a path with a 0.3 wu pill, path_smoothing.c:587). Last member so the older positional initialisers stay valid;
     * NULL: no corner is ever skipped, no detour is probed, a unit walks every portal centre in turn. */
    float (*body_trace)(void *user, const float from[3], const float to[3]);
    /* work item E: where the unit of campaign spawn `spawn` walks to as a boarding marine (the floor under its seat): 1 with dest filled, 2 it has a walk but no spot yet (it stands),
     * 0 it has no walk. NULL: nobody boards. */
    int (*board_dest)(void *user, uint32_t spawn, float dest[3]);
} ai_world_t;
/* OpenCE actor_perception.c:4785-4880 actor_perception_assess_vehicle_danger: the vehicle whose danger zone holds `pos` (a ground vehicle moving faster than sqrt(0.0011111) wu/tick, its bounding
 * radius + 10 wu from the body): 1 with out = origin x y z, velocity x y z (wu/tick), danger radius (the vehicle's bounding radius); the nearest one. Registered as ai_set_body_trace_actor is (no
 * ai_world_t member: every positional initialiser would break); the `user` is the ai_world_t's. NULL (the default): no danger zones. */
typedef int (*ai_vehicle_danger_fn)(void *user, const float pos[3], float out[7]);
void ai_set_vehicle_danger(ai_vehicle_danger_fn fn);
/* 1 (every image): units notice a live grenade and dive or walk out of its zone
 * (OpenCE actions.c:4432). 0: they ignore grenades (tests). */
void ai_set_grenade_flee(int on);
/* 0 (the default): a unit's grenade walk is checked by two point rays (a wall ray and a
 * floor ray under its end), as the multiplayer bots do. 1: by the mover's walk probe
 * (DEBUG RENDER GRENADE PROBE). */
void ai_set_grenade_probe(int on);
/* #441 DEBUG > AI > AI DETOUR MEMO (dev images, session only): a stuck unit takes the detour another unit found at the same spot (0.25 wu cell, same waypoint, same kind) for 30 s instead of probing the six
 * headings again; off = the rings, byte for byte. Stats: answers with a detour, answers 'none', stores. A Dreamcast departure (docs/plans/FEATURE_GAPS.md F-AI-PERF-441). */
void ai_set_detour_memo(int on);
void ai_detour_memo_stats(uint32_t out[3]);
/* #441 DEBUG > AI > AI UNREACHABLE (dev images, session only): a firing position a unit gave up on counts as unreachable for its kind for 150 ticks (OpenCE actor_perception_unreachable, actor_perception.c:3691-3710,
 * :4351-4355); pick_position skips it, and a unit whose every position is marked holds instead of walking at the target. Off = today, byte for byte. Stats: marked, skipped, holds. */
void ai_set_unreachable(int on);
void ai_set_infection_swarm(int on);   /* #441 DEBUG AI INFECTION SWARM (default off = today): the infection form walks at its target in a direct vector, no path, no probe (OpenCE actor_type_infection.c:643-657) */
void ai_set_detour_budget(int on);   /* #441 DEBUG AI DETOUR BUDGET (default off = today): at most DETOUR_BUDGET detour rings (two body probes each) a tick over all units; a unit over it holds and its search goes on next tick */
uint32_t ai_detour_deferred(void);   /* detour rings put off a tick by the budget */
void ai_set_skip_async(int on);   /* #441 DEBUG AI SKIP ASYNC (default off = today): the corner skip's body probe is a job the level runs a few mover calls a tick (as the pick's); the unit walks its leg until the answer comes */
void ai_skip_async_stats(uint32_t out[4]);   /* started, applied (the waypoint was skipped), blocked (kept), stale (the unit had moved on: asked again) */
void ai_unreachable_stats(uint32_t out[3]);
void ai_set_grenade_stagger(int on);   /* #122 F-GRENADE-STAGGER: 1 (default) the staggered heading-first grenade walk, 0 the OpenCE timing (host tests) */
/* OpenCE biped mover (src/actor_mover.c): the same walk question as ai_world_t.body_trace asked for ONE actor, so level.c can answer it with a stateless probe of that actor's own
 * biped row (pill radius, slope limit: biped_get_physics_pill, bipeds.c:665). Registered here and not as a member (every positional ai_world_t initialiser would break); used
 * instead of body_trace (same user) when set, and body_trace stays the gate "a body trace is supplied". NULL (the default): body_trace. */
typedef float (*ai_body_trace_actor_fn)(void *user, const gameplay_actor_t *a, const float from[3], const float to[3]);
void ai_set_body_trace_actor(ai_body_trace_actor_fn fn);
/* #122: the body probe as a job the level runs a few mover calls a tick (ai.c ASYNC PICK). start: a handle >= 0, -1 when it cannot (ask body_trace now), -2 when every job is busy
 * (ask again later); from / to as body_trace's; caller AI_PROBE_* for the HITCHM row. poll: 1 answered (reach filled, the handle is spent), 0 still walking, -1 an unknown handle.
 * cancel: the answer is not wanted. pump: runs the jobs, oldest first, for `calls` mover calls. ai_update pumps AI_PROBE_TICK_CALLS a tick. NULL (the default): every probe is immediate. */
typedef int (*ai_probe_start_fn)(void *user, const gameplay_actor_t *a, const float from[3], const float to[3], int caller);
typedef int (*ai_probe_poll_fn)(void *user, int handle, float *reach);
typedef void (*ai_probe_cancel_fn)(void *user, int handle);
typedef void (*ai_probe_pump_fn)(void *user, int calls);
void ai_set_body_probe_async(ai_probe_start_fn start, ai_probe_poll_fn poll, ai_probe_cancel_fn cancel, ai_probe_pump_fn pump);
#define AI_PROBE_TICK_CALLS 1   /* mover calls of the probe jobs a tick (Dreamcast: ~1.5 ms each, worst a50 call ~5 ms) */
#define AI_PROBE_WAITS 4        /* answers the AI waits for at once (the level's job pool, AMOVE_PROBE_JOBS) */
/* F-HITCH-PROBES: the corner skip's body probes a tick (0: no budget; default 4, ai.c SKIP_BUDGET), the skips deferred so far, and which steering question the probe in flight answers. */
void ai_set_skip_budget(int per_tick);
uint32_t ai_skip_deferred(void);
enum { AI_PROBE_OTHER, AI_PROBE_SKIP, AI_PROBE_DETOUR, AI_PROBE_REACH, AI_PROBE_PICK, AI_PROBE_DIVE, AI_PROBE_CALLERS };   /* #122: PICK pick_position's reach test, DIVE danger_dive's sides */
/* #122: the danger and pick body probes a tick (0: no budget; default AI_STEER_BUDGET), and the probes the budget deferred so far. */
void ai_set_steer_budget(int per_tick);
uint32_t ai_steer_deferred(void);
/* CROWD PROBES (DEPARTURE perf, F-CROWD-PROBES): 1 = a unit that follows a body and is within 1 wu of it is not stuck (no strike, no detour search). Default 0; the campaign sets 1. */
void ai_set_near_body_rule(int on);
/* F-D40-RUN-FREEZE (DEPARTURE perf): a bit per actor slot that does not walk this update (level.c run_freeze_frame). Such a unit plans no path, picks no
 * firing position and dodges nothing (no probes); it holds and faces its target, a command list still runs. Default 0. */
void ai_set_hold_mask(uint32_t mask);
extern int ai_probe_caller;
#define AI_PATH_LIFT 0.40f     /* the height over the feet at which ai.c hands the body walk its two points (they are at one height; the callee drops them to the feet) */
/* FIREFIGHT / OUTPOST: the campaign chase steering for a unit the level drives (ai.c steer_follow): 1 while a->goal is a waypoint or a detour, 0 on the last leg. */
int ai_chase_steer(const ai_world_t *w, gameplay_actor_t *a, int slot, const float dest[3]);
void ai_chase_forget(int slot);

int ai_reset(ai_state_t *s, const campaign_t *c, const ai_data_t *d);        /* a new campaign: every unit as its spawn row; sizes the unit tables to the campaign's rows (0, or -1: no memory, empty state) */

/* CAMP_AI ops (value of the event) */
enum { AI_OP_MAGIC_SEE, AI_OP_MAGIC_SEE_PLAYERS, AI_OP_TRY_FIGHT, AI_OP_TRY_FIGHT_PLAYER, AI_OP_TRY_FIGHT_NOTHING, AI_OP_BRAINDEAD, AI_OP_PLAYFIGHT,
       AI_OP_FORCE_ACTIVE, AI_OP_FREE, AI_OP_MIGRATE, AI_OP_DEFEND, AI_OP_ATTACK, AI_OP_RETREAT, AI_OP_FOLLOW, AI_OP_TIMER_EXPIRE,
       AI_OP_COMMAND_LIST, AI_OP_ADVANCE, AI_OP_COMMAND_LIST_UNIT,
       AI_OP_DISREGARD,         /* ai_disregard (ai_script.c:4044 ai_scripting_ignore): extra 0 / 1, the units are ignored by every actor's perception (_unit_ignored_by_actors_bit, actor_perception.c:3806) */
       AI_OP_MANEUVER_ENABLE,   /* ai_maneuver_enable (ai_script.c:1232): extra 0 / 1, platoon->maneuver_disable = !extra; a disabled platoon does not maneuver (encounters.c:3940) */
       AI_OP_LAND,              /* the dropship interim (vehicles spec P-A5): not an OpenCE order; ai_land puts the squad at a cutscene flag (aux), the stand-in for unloading a dropship */
       AI_OP_ACTIVE,            /* hs `ai` (ai.c:556 ai_globals_ai_active): the ref is unused, extra 0 / 1; while off, ai_update does nothing and every actor is frozen (ai.c:1946-1969) */
       AI_OP_AUTO_MIGRATION,    /* ai_automatic_migration_target (ai_script.c:1462): extra 0 / 1, squad->automatic_migration_target of every squad of the reference (work item J2a) */
       AI_OP_RENEW,             /* ai_renew (ai_script.c:3353): the living actors of the reference get full body and shield vitality (work item J2a) */
       AI_OP_ALLOW_DORMANT,     /* ai_allow_dormant (ai_script.c:1363): extra 0 / 1, squad->disable_dormant = !extra for the squads of the reference (work item J2a) */
       AI_OP_SET_BLIND,         /* ai_set_blind (ai_script.c:1707 -> encounters.c:1097 encounter_set_blind): extra 0 / 1, the reference's ENCOUNTER (ai_reference & 0xffff, a squad or platoon reference means its encounter) cannot see */
       AI_OP_SET_DEAF,          /* ai_set_deaf (ai_script.c:1681 -> encounters.c:1107 encounter_set_deaf): extra 0 / 1, the encounter hears nothing */
       AI_OP_SPAWN_ACTOR,       /* ai_spawn_actor (ai_script.c:3013): one more unit in the reference's squad; the level makes it (campaign_dynamic_spawn_actor, ai_place_clone), ai_op ignores it */
       AI_OP_TELEPORT,          /* object_teleport of a named biped (a free actor, campaign_maps FREE_ACTORS; hs_object_teleport, hs_library_external.c:1052): the units of the reference go to
                                 * cutscene flag `aux` (ai_teleport); the level calls it, ai_op ignores it */
       AI_OP_FOLLOW_DISTANCE,   /* ai_follow_distance (ai_script.c:1508 -> encounter->follow_target_distance, :1521): extra = the float bits of the distance in wu, stored
                                 * per encounter (a & 0xffff) as ai_encounter_state_t.follow_distance; the follow migration's tolerance (encounters.c:3862) */
       AI_OP_LINK_ACTIVATION,   /* ai_link_activation (ai_script.c:3732): the encounter of the reference stays active while the encounter in `extra` is (encounters.c:4147-4159) */
       AI_OP_TELEPORT_START,    /* ai_teleport_to_starting_location (extra 0) / _if_unsupported (extra 1) (ai_script.c:4102): every unit of the reference goes to its squad's starting location (the spawn row's position and
                                 * facing), the unsupported variant only a unit with no floor under it; the level calls it, ai_op ignores it */
       AI_OP_IMPERVIOUS,        /* unit_impervious of (ai_actors ref) (unit_scripting_commands.c:225): extra 0 / 1, the units show no ping reaction to a hit */
       AI_OP_PREFER_TARGET,     /* ai_prefer_target of (ai_actors ref) (ai_script.c:4073): extra 0 / 1, the units are preferred targets of their enemies (_unit_preferred_target_bit) */
       AI_OP_NO_MELEE,          /* object_set_melee_attack_inhibited of (list_get (ai_actors ref) n) (damage.c:809, _object_melee_attack_inhibited_bit): extra bit 0 = inhibited, bits 8.. = n + 1; the level sets it on that unit's row */
       AI_OP_BERSERK,           /* ai_berserk of an ai reference (ai_script.c:1261, actor_perception.c:2968): extra 0 / 1; the emotion stays on until the script turns it off */
       AI_OP_FOLLOW_AI,         /* ai_follow_target_ai (ai_script.c:1556): the reference's encounter (a & 0xffff) follows the living actors of the ai reference in `extra` (encounters.c:3648
                                 * _follow_target_ai); extra CAMPAIGN_NONE = no follow target (_follow_target_none, :1576) */
       AI_OP_COUNT };   /* tools/assets/convert_campaign.py AI_OPS */
/* ai_place made unit `spawn` (a campaign spawn row) anew: its scenario squad, platoon and starting command list, and its squad delay. */
void ai_place_unit(ai_state_t *s, const ai_data_t *d, const campaign_t *c, uint32_t spawn);
/* A unit made by another unit's destruction (campaign.h runtime rows; OpenCE actors.c:2866 actors_spawn_from_unit -> actor_create_for_unit into the carrier's encounter and squad):
 * the squad's start state, no command list and no squad delay (those belong to a starting location placed by ai_place). */
void ai_place_spawned(ai_state_t *s, const ai_data_t *d, const campaign_t *c, uint32_t spawn);
/* The unit state of a runtime row ai_spawn_actor cloned from package row `parent`: encounters.c:3129 encounter_place_actor -> actor_place at that starting location, so the squad's
 * initial state and the location's command list (as ai_place_unit gives the parent), no squad delay (the delay belongs to encounter_create). */
void ai_place_clone(ai_state_t *s, const ai_data_t *d, const campaign_t *c, uint32_t spawn, uint32_t parent);
/* a and b are ai references (campaign.h encoding), `extra` an on/off flag, a command list, or (list | (n + 1) << 16) for _UNIT. */
/* AI_OP_LAND: every living member of the ai reference goes to the landing spot of the cutscene flag (campaign_spawn_start_pos): a resident actor, a
 * suspended one (its persistent record) and, through c->landing, one that is not resident yet. Writes c->landing, so it is not part of ai_op (c is const there). */
void ai_land(const ai_state_t *s, campaign_t *c, gameplay_t *g, uint32_t ref, uint32_t flag);
/* AI_OP_TELEPORT: every living unit of the reference is put exactly on cutscene flag `flag` (position and facing): its spawn row (where it starts from now on), its resident actor
 * and its persistent record. A unit that does not exist is not moved (OpenCE: hs_object_teleport of NONE does nothing). The row's BSP is not changed. Writes c->spawns. */
void ai_teleport(const ai_state_t *s, campaign_t *c, gameplay_t *g, uint32_t ref, uint32_t flag_word);   /* flag_word: flag | (n + 1) << 16 for the nth living unit of the reference, flag alone for all */
void ai_op(ai_state_t *s, const ai_data_t *d, const campaign_t *c, gameplay_t *g, int op, uint32_t a, uint32_t b, uint32_t extra);
/* ai_command_list_status of a reference (ai_script.c:4354): the highest status of its units: 0 none, 1 finished or none, 2 waiting for
 * the advance, 3 running. */
int ai_command_list_status(const ai_state_t *s, const ai_data_t *d, const campaign_t *c, uint32_t ref);
/* ai_status (ai_script.c:2988 ai_scripting_status): the highest ai_scripting_assess_status (:4578) of the living units of a reference: 0 none or dead, 1 idle, 2 combat mode without
 * combat status, 3 no real target, 4 a target not visible, 5 a visible enemy, 6 shooting at it. */
int ai_status(const ai_state_t *s, const campaign_t *c, const gameplay_t *g, uint32_t ref);
/* ai_conversation (ai_communication.c:5528): whether the conversation can begin, i.e. every participant that is not optional has a living unit in
 * its encounter (a voice with no body always has). 1: it plays; 5: unable to begin (the ai_conversation_status value, :2570). */
int ai_conversation_begin(const ai_state_t *s, const ai_data_t *d, const campaign_t *c, uint32_t conversation);
/* Does unit `index` (a campaign spawn) belong to reference `ref` now (migration included)? */
int ai_member(const ai_state_t *s, uint32_t index, uint32_t ref);

/* encounter->blind / ->deaf of every encounter as two bit arrays (encounter n = bit n), for the save (save_t.blind / .deaf); _set loads them into a fresh state. */
void ai_senses_get(const ai_state_t *s, uint32_t blind[CAMPAIGN_MAX_ENCOUNTERS / 32], uint32_t deaf[CAMPAIGN_MAX_ENCOUNTERS / 32]);
void ai_senses_set(ai_state_t *s, const uint32_t blind[CAMPAIGN_MAX_ENCOUNTERS / 32], const uint32_t deaf[CAMPAIGN_MAX_ENCOUNTERS / 32]);

/* One 30 Hz game tick. Runs the resident units; the campaign and gameplay state are read, actors are steered. */
void ai_update(ai_state_t *s, const ai_data_t *d, const campaign_t *c, gameplay_t *g, const ai_world_t *w);
/* ai_go_to_vehicle sent the unit to a seat (on), or its walk ended (off): AI_U_BOARD. The squad and command list state stay as they were and carry on afterwards. */
void ai_set_boarding(ai_state_t *s, uint32_t spawn, int on);
/* 9c P3, ai_vehicle_encounter (ai/ai_script.c :3063): the encounter and squad an ai reference names as a vehicle's fake encounter (an encounter reference: squad 0; a platoon: its first
 * squad, else 0; a squad: that squad). 0 and -1 / -1 when the reference is NONE or invalid (the vehicle's fake encounter becomes NONE). */
int ai_vehicle_target(const ai_data_t *d, uint32_t ref, int *encounter, int *squad);
/* The unit's encounter, squad and platoon now (migration included); 0 for a row outside the table. */
int ai_unit_group(const ai_state_t *s, uint32_t spawn, unsigned *encounter, unsigned *squad, unsigned *platoon);
/* actors.c :1638-1675 actor_input_update: whether a rider of a vehicle whose fake encounter is (encounter, squad) moves into it: another encounter, or another squad of it unless the
 * encounter follows (follow_target_type > 0) and both squads are automatic migration targets. */
int ai_vehicle_should_migrate(const ai_state_t *s, const ai_data_t *d, uint32_t spawn, unsigned encounter, unsigned squad);
/* actor_change_encounter: the unit becomes a unit of that squad of that encounter (the same reset as ai_migrate's). */
void ai_change_encounter(ai_state_t *s, const ai_data_t *d, gameplay_t *g, uint32_t spawn, unsigned encounter, unsigned squad);
/* The steering of ai_update for one actor, for a caller that owns the destination (the boarding walk of work item E drives it through ai_world_t.board_dest; tests/ai_walk_test.c). Sets
 * the actor's goal toward `dest` through the nav portals, with the stuck detour. Returns 1 when the unit has given up (stuck GIVE_UP_STRIKES times in a row). */
int ai_walk_to(const ai_world_t *w, gameplay_actor_t *a, int slot, const float dest[3]);
/* Mirrors the unit flags to a freshly created actor (populate_actors). */
void ai_apply_actor(const ai_state_t *s, uint32_t spawn, gameplay_actor_t *a);
/* A unit whose squad delay has not ended has no actor at all (populate_actors skips it): no one sees, hits or hears it. */
int ai_unit_held(const ai_state_t *s, uint32_t spawn);

#endif
