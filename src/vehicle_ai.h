/* The AI ground driver of a vehicle (VEHICLES P4, docs/VEHICLES.md "AI ground drivers"): an actor in the driver seat of a Ghost or a Wraith drives it.
 *
 * OpenCE (D:/Workspace-Claude/game-decomps/xbox/OpenCE/source) is authoritative:
 *   ai/actors.c :1588-1636 actor_input_update: the driver type from the vehi flags (bit 11 ai driver enable, 12 flying, 13 nondirectional, 14 hovering;
 *     the bits are named at ai/actors.c :356-365); a driver without bit 11, or with bit 11 and neither 12 nor 13 (the Warthog, flags 3281), is
 *     `unknown`: a passenger (:1632 vehicle_passenger = type <= unknown) whose actor_move_update gives no movement (actor_moving.c :3266-3275).
 *   ai/actor_moving.c :3015 actor_move_update (:3184-3248 the vehicle block: hovering ground recovery, nondirectional free movement within
 *     ai_sideslip_distance, the steering / throttle / oversteer numbers), :2387 actor_move_calculate_movement (free and forward throttle, the
 *     facing gate, the destination tolerance, the stopping distances :2646-2675, the steering clamp and oversteer :2706-2826), :2931
 *     actor_move_calculate_free, :1110 actor_get_stopping_distances; ai/actors.c :1473 actor_destination_tolerance, :1421 actor_clear_output.
 *   ai/actor_firing_position.c :1800 a driver's firing positions reach 80 wu; :1290 the heading evaluator is for directional drivers only (:1923),
 *     so a ground driver scores its positions like a foot unit.
 *   ai/actions.c :2361-2400 the vehicle charge: directional flying drivers only, so a ground driver never charges.
 *   ai/actors.c :4133 actor_unit_control -> units/units.c unit_control :11799 (throttle and facing copied) -> unit_update :5546-5568 (the vehicle takes
 *     its driver's throttle and desired facing); units.c :8348-8395 unit_update_driver_and_gunner: the Ghost's driver seat has the gunner flag, so the
 *     driver is also its gunner and fires through the V1 gunner path (gameplay.c gunner_attack); nothing here fires.
 *
 * Portable: no KOS, no level state. The math (vehicle_ai_move) is a pure function; vehicle_ai_frame owns the per vehicle driver memory (not
 * checkpointed, see vehicle_ai_reset) and writes vehicle_control_t rows. */
#ifndef VEHICLE_AI_H
#define VEHICLE_AI_H
#include <stdint.h>
#include "vehicle.h"

/* ai/actors.h :169-173 actor_vehicle_driver_type, in OpenCE's order. Values from 16 up are reserved for opt-in Dreamcast DEPARTURE kinds (a Firefight bot
 * driving a Warthog: a directional ground driver OpenCE does not have). Nothing in the campaign produces them: vehicle_ai_driver_kind is OpenCE's rule,
 * and a departure kind can only come from a hook a mode installs (vehicle_ai_set_kind_hook). No departure kind is implemented: vehicle_ai_move treats
 * any value it does not know as `unknown` (no movement). */
enum {
    VAI_DRIVER_NONE = 0,
    VAI_DRIVER_UNKNOWN = 1,                 /* a driver whose vehicle has no AI driving: a passenger (the campaign Warthog) */
    VAI_DRIVER_HOVERING_GROUND = 2,
    VAI_DRIVER_NONDIRECTIONAL_GROUND = 3,   /* the Ghost (vehi flags 10693) and the Wraith (10437) */
    VAI_DRIVER_DIRECTIONAL_FLYING = 4,      /* the Banshee: flown by vehicle.c's fighter pilot (vehicle_fighter_*), not here */
    VAI_DRIVER_DEPARTURE_FIRST = 16         /* reserved: opt-in departure kinds start here; none exists */
};
#define VAI_FLAG_DRIVER_ENABLE (1u << 11)
#define VAI_FLAG_DRIVER_FLYING (1u << 12)
#define VAI_FLAG_DRIVER_NONDIRECTIONAL (1u << 13)
#define VAI_FLAG_DRIVER_HOVERING (1u << 14)

/* actor_input_update :1601-1620 for the unit in the driver seat */
int vehicle_ai_driver_kind(const dcvh_type_t *t);
/* A mode that wants a departure kind (none does yet) installs a hook: it gets the OpenCE kind and returns the kind to use. NULL (the default, and the
 * campaign) = the OpenCE kind unchanged. */
typedef int (*vehicle_ai_kind_hook_t)(void *user, const vehicle_t *v, int opence_kind);
void vehicle_ai_set_kind_hook(vehicle_ai_kind_hook_t hook, void *user);
int vehicle_ai_kind_of(const vehicle_defs_t *defs, const vehicle_t *v);

/* The vehi numbers actor_move_update and actor_get_stopping_distances read. */
typedef struct {
    float steering_max, throttle_max, oversteer_lo, oversteer_hi, sideslip, destination_radius;
    float max_fwd, accel;                   /* definition->maximum_forward_speed, speed_acceleration */
} vehicle_ai_tag_t;
void vehicle_ai_tag_of(const vehicle_defs_t *defs, unsigned type, vehicle_ai_tag_t *out);

#define VAI_BEGIN_MOVE_COSINE 0.8660254f    /* actor_moving.c :2416 minimum_facing_dot, and (HYPOTHESIS, as gameplay.c GP_BEGIN_MOVE_ANGLE) the actr begin moving angle beyond 0.8 wu */

/* One tick of actor_move_update's vehicle block + actor_move_calculate_movement for a ground driver, 2D (move_in_3d FALSE). */
typedef struct {
    float position[3];                      /* actor->input.position.body_position: the vehicle's centre of mass here */
    float facing[3];                        /* actor->input.facing_vector: the vehicle's forward (unit_get_facing_vector), flattened by the caller or here */
    float forward_speed;                    /* translational velocity . forward (actor_get_stopping_distances) */
    float up[3], up_k;                      /* vehicle up and up.k (the hovering recovery) */
    float hover;                            /* vehicle_t.hover_level */
    int airborne_ticks;
    int has_destination;                    /* a path destination (the port: a straight line to it, see vehicle_ai.c) */
    float destination[3];
    int keep_moving;                        /* destination_orders.keep_moving */
    int has_aim;                            /* moving_forced_by_aiming: the driver faces its combat target while it moves (HYPOTHESIS, vehicle_ai.c) */
    float aim[3];                           /* moving_forced_aim_direction (need not be unit) */
    float begin_move_cosine;                /* the actr's runtime_begin_movement_angle_cosine (0: VAI_BEGIN_MOVE_COSINE) */
} vehicle_ai_in_t;
typedef struct { float oversteer; } vehicle_ai_state_t;   /* actor->control.face_exactly_oversteer_angle */
typedef struct {
    float throttle[2];                      /* actor->output.throttle i (forward), j (left) */
    float facing[3];                        /* actor->output.facing_vector (unit, k 0) */
    uint8_t moving, complete, thwarted, face_exactly, free_movement, allow_jump;
} vehicle_ai_out_t;
void vehicle_ai_move(int kind, const vehicle_ai_tag_t *tag, const vehicle_ai_in_t *in, vehicle_ai_state_t *st, vehicle_ai_out_t *out);

/* ---- the frame: every vehicle with an actor in its driver seat ---- */
#define VAI_RESELECT_ENGAGED 90             /* ticks between firing position choices: the port's squad rule (ai.c squad_tick), as vehicle.c fighter_tick */
#define VAI_RESELECT_SEARCH 240
#define VAI_PICK_TRACES 6                   /* DREAMCAST (CPU): rays one firing position choice may spend, as vehicle.c FIGHTER_PICK_TRACES */
#define VAI_DRIVER_RANGE 80.0f              /* actor_firing_position.c :1800 */
#define VAI_MAX_CANDIDATES 64
typedef struct {
    float goal[3];
    int16_t pos, discard[2];                /* the firing position held (candidate id, -1 none); the ones it left (id + 1, 0 none) */
    uint16_t timer;                         /* ticks to the next choice */
    uint8_t has_goal, order, arrived, pad;  /* order: an explicit go to (vehicle_ai_go_to) instead of the firing positions; arrived: movement_complete held */
    uint32_t serial;                        /* the vehicle this memory belongs to (a reused slot starts fresh) */
    vehicle_ai_state_t move;
} vehicle_ai_driver_t;
/* Clears every driver's memory (a BSP load, a checkpoint revert): Dreamcast (the vehicles_t checkpoint has 644 B left): the memory is not checkpointed,
 * the driver picks a firing position again on its next tick. */
void vehicle_ai_reset(void);
/* The driver of vehicle vi drives to `point` (stops within ai_destination_radius); NULL ends the order (back to the firing positions). */
void vehicle_ai_go_to(const vehicles_t *vs, int vi, const float point[3]);
const vehicle_ai_driver_t *vehicle_ai_driver(int vi);
/* For every created vehicle whose driver is an actor (vehicle_driver_actor) and whose kind is a ground kind: ctl[vi] = throttle + facing. ops: the AI's
 * view of the level (the same as the fighter pilot's: target, firing positions, sight); NULL = no target, no positions (an explicit go to still drives).
 * Returns the world traces made (the firing position choice; at most VAI_PICK_TRACES x 2 a choice). Never touches a player driven or unknown kind vehicle. */
int vehicle_ai_frame(const vehicles_t *vs, const vehicle_defs_t *defs, const vehicle_fighter_ops_t *ops, const vehicle_world_t *world, vehicle_control_t ctl[VEHICLE_MAX]);

#endif
