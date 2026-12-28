/* Gameplay vehicles: the Warthog core of vehicles spec P-B2 (docs/archive/feature/VEHICLES.md, docs/archive/feature/VEHICLES_SPEC.md D6 and D7).
 *
 * Portable and pointer-free in its state: no KOS, no PVR, the world comes in through a callback.  The data is vehicles.bin `DCVH` v1
 * (tools/assets/export_vehicles.py); vehicles_load only validates it and points the row tables into the caller's buffer.
 *
 * OpenCE (<OpenCE checkout>/source) is authoritative: units/vehicles.c vehicle_update, update_human_jeep_physics,
 * slowly_stop_vehicle, update_suspension, compute_airborne_ticks, vehicle_new; physics/physics.c physics_update, physics_compute_new,
 * physics_update_new, compute_ground_plane, friction_evaluate; physics/physics_variables.c physics_variable_speed_update(_seek),
 * physics_variable_position_update(_seek).  Every place that departs from them says so and gives the Dreamcast reason next to the code.
 */
#ifndef VEHICLE_H
#define VEHICLE_H
#include <stddef.h>
#include <stdint.h>
#include "chasecam.h"

#define VEHICLE_MAX 36                 /* CE fidelity G0 (docs/archive/feature/VEHICLES.md "Caps"): the most vehicle placements one structure BSP holds, b40_a 35 (14 turrets, 10 ghosts, 3 wraiths, 2 hogs, 2 banshees,
                                        * 2 dropships, scorpion, pelican), plus 1; OpenCE keeps every created object alive, so no shipped BSP evicts. Was 10 (P-A1: a30 peak 8 + 2) */
#define VEHICLES_T_MAX_BYTES 13312     /* vehicles_t is copied whole into every checkpoint (SPEC D11): RAM, two copies (live + checkpoint); was 4 KB at VEHICLE_MAX 10, 12 KB until 9c P3
                                        * (vehicle_ai_t, 996 B: 11,980 -> 12,976 B with 9c P1's ignore rows and the Ghost's hover_level already in; 9c TREADS + 8 B a vehicle: 13,264 B) */
#define VEHICLE_MAX_POINTS 32          /* OpenCE MAXIMUM_MASS_POINTS_PER_PHYSICS */
#define VEHICLE_MAX_SEATS 16           /* P-B1: Pelican 12 seats, c_dropship 14 */
#define VEHICLE_MAX_SUSPENSION 8       /* units/vehicles.c update_suspension keeps the first 8 */
#define VEHICLE_SIM_RADIUS 60.0f       /* wu: DC adaptation 6, no PVR activity model; a vehicle farther from the focus than this only coasts down */
#define VEHICLE_MAX_AWAKE 2            /* DC adaptation (D13): at most this many vehicles run physics in one tick (occupied first, then the nearest) */
#define VEHICLE_TRACE_BUDGET 140       /* DC adaptation (D13, P-B6): world traces one frame may spend on vehicles; once a tick would not fit, the unoccupied vehicles hold their pose. 140 = 4 vehicle ticks x 34: two awake vehicles at the measured 2 ticks per 16 fps frame all run; a slow catch-up frame holds the unoccupied ones */
#define VEHICLE_TICK_TRACES 34         /* the most traces one awake vehicle makes in a tick (P-B2 measured at most 30; the test asserts 34) */
#define VEHICLE_SWEEP_PASSES 1         /* OpenCE physics_update_new runs 4; DC adaptation 4 (CPU) keeps 1 */
#define VEHICLE_AIR_SETTLE_TICKS 60    /* a gated-out vehicle that is not on the ground keeps simulating this long so it never floats (D6) */
#define VEHICLE_STOP_TIME 15           /* vehicles.c vehicle_update: stop_time = 15 when the physics reports rest */
#define VEHICLE_STEP (1.0f / 30.0f)
#define VEHICLE_MAX_STEPS 4
#define VEHICLE_GRAVITY 0.0035651792f  /* global_gravity, wu/tick^2 (physics.c; 3.2086 wu/s^2) */
void vehicle_set_gravity_scale(float scale);   /* the arena's gravity (FIREFIGHT TERMINUS; DEPARTURE): the weight, the suspension's spring and a wreck's fall scale together; 1.0 elsewhere */
float vehicle_gravity_scale(void);
#define VEHICLE_G (VEHICLE_GRAVITY * vehicle_gravity_scale())
#define VEHICLE_MATERIAL_NONE 255
#define VEHICLE_DROP_MAX 8.0f          /* drop-to-ground of a created vehicle that is outside the simulation set: the one downward trace reaches this far */

/* ---- vehicles.bin rows (little endian, natural alignment; sizes asserted in vehicle.c and tests/test_export_vehicles.py) ---- */
typedef struct {
    char magic[4];
    uint16_t version, material_count, type_count, placement_count;
    uint32_t off_types, off_physics, off_points, off_powered, off_suspension, off_seats, off_placements, off_strings, off_camera_tracks, off_materials;
    uint32_t off_spheres;                               /* v2 (CE fidelity F): the hull spheres, the last table of a v2 file */
} dcvh_header_t;                                        /* 56: the v2 header, and the head of the v3 one */
typedef struct {
    dcvh_header_t v2;
    uint32_t off_driver;                                /* v3 (VEHICLES P4): the AI driver numbers, one dcvh_driver_t per type, the last table */
} dcvh_header_v3_t;                                     /* 60 */
typedef struct {
    dcvh_header_v3_t v3;
    uint32_t off_aim;                                   /* v4 (9c AIM): the aiming screen of each type, one dcvh_aim_t per type, the last table */
} dcvh_header_v4_t;                                     /* 64 */
#define DCVH_VERSION 4
#define DCVH_VERSION_MIN 2                              /* a v2 file still loads: it has no driver table (defs->drivers NULL, every AI driver number 0, OpenCE's "unset");
                                                         * a v2 or v3 file has no aim table (defs->aims NULL: no gun turns, as before 9c AIM) */
/* v3: the vehi fields OpenCE's ground driver reads (ai/actor_moving.c actor_move_update :3184-3248, actor_path_input_new :543-552); radians and wu as the tag */
typedef struct { float sideslip, steering_max, throttle_max, oversteer_lo, oversteer_hi, pathfinding_radius; } dcvh_driver_t;   /* 24 */
/* v4 (9c AIM): the vehicle's own aiming screen, the gun turret overlay (tools/assets/convert_anims.py vehicle_aim). OpenCE units.c:2637 unit_new sets the `stand` seat and,
 * with a NULL weapon label, the LAST weapon class that has a weapon type (units.c:8192 unit_set_or_test_seat_and_weapon_label); the idle states' aiming screen is that
 * class' animations[25] (units.c:10098 / :10772-10800); units.c:11528-11603 applies it with models/model_animations.c:1756 aiming_screen_apply at the aiming vector relative
 * to the object. The counts and deltas are the class' animation_aiming_screen_bounds (model_animation_definitions.h:115: negative = right yaw, down pitch). */
typedef struct {
    int16_t clip;                                       /* DCN2 clip of the aim-still overlay in the baked vehicle graph, -1 none */
    uint8_t yaw_neg, yaw_pos, pitch_neg, pitch_pos;     /* frame counts: grid width yaw_neg + yaw_pos + 1, height pitch_neg + pitch_pos + 1 */
    uint8_t pad[2];
    float yaw_neg_delta, yaw_pos_delta, pitch_neg_delta, pitch_pos_delta;   /* radians per frame */
} dcvh_aim_t;                                           /* 24 */
typedef struct {
    uint32_t vehi_tag, model_tag, antr_tag, phys_tag, coll_tag;
    uint8_t vehicle_type, type_flags;                   /* type_flags bit 0: physics radius > 0 (the plane path of phase C) */
    uint8_t door_open, door_close;                      /* work item F: the DCN2 clip (+ 1, 0 none) of the unit seat animation slot 27 (opening) / 28 (closing): unit_open / unit_close */
    uint32_t vehicle_flags, unit_flags;
    float max_fwd, max_rev, accel, decel;               /* wu/tick */
    float turn_left, turn_right;                        /* radians; left is positive */
    float wheel_circumference, turn_rate, blur_speed;   /* turn_rate rad/s */
    float slide_max_left, slide_max_right, slide_accel, slide_decel;
    float flip_min, flip_max, bounding_radius;
    float bounding_offset[3], seat_accel_scale[3];
    float powered_seat_up, powered_seat_down;           /* seconds */
    uint16_t first_point, point_count, first_powered, powered_count, first_susp, susp_count, first_seat, seat_count;
    int16_t steering_clip, ground_speed_clip;
    float steer_yaw_bound;
    uint16_t steer_frames, speed_frames;
    int16_t marker_engine, marker_headlight, marker_taillight, icon_text;   /* icon_text: the object's `hud text message index`, a string of the globals' alternate icon text (the vehicle's name in the enter prompt), -1 none */
    float lod_cutoff[5];
    /* v2 (CE fidelity F, docs/archive/feature/VEHICLES.md "Banshee combat and damage"; tools/assets/export_vehicles.py damage_and_ai): the body (coll resistance, unit) and the AI pilot's numbers */
    float body_vitality;                                /* coll `maximum body vitality`; 0: no body damage at all (damage.c:1202-1220 inverse maximum 0: the campaign Warthog) */
    float body_destroyed_threshold;                     /* coll; < 0: object_destroy once the body falls below it (damage.c:1354) */
    float child_damage_fraction;                        /* the unit's `rider damage fraction`: damage.c:1613 pass-through (1 - jpt vehicle_passthrough_penalty) x this */
    uint32_t coll_flags;                                /* coll resistance flags, DCVH_RESIST_* */
    float hull_body_mult;                               /* `body damage multiplier` of the hull material (the indirect damage material, else material 0) */
    uint16_t hull_material, first_sphere, sphere_count, accel_milli;   /* hull_material: OpenCE material type 0..32, 0xFFFF none; accel_milli: the object's `acceleration scale` x 1000 (damage.c:1046-1117; was a zero pad, an older file reads 0: no knock) */
    float ai_destination_radius, ai_avoidance_distance, ai_strafing_stop_range, ai_charge_repeat_time;   /* vehi ai fields: wu, wu, wu, seconds */
    float ai_fire_range, ai_combat_lo, ai_combat_hi, ai_melee_range;  /* the first weapon's actor firing parameters (actor_combat.c:441): wu; 0 none */
} dcvh_type_t;                                          /* 244 */
typedef struct { float pos[3], radius; } dcvh_sphere_t; /* 16: a hull sphere in the model frame (the coll `pathfinding spheres` at the bind pose) */
/* damage.c:240 _damage_resistance_* bits of coll_flags */
#define DCVH_RESIST_TAKES_BODY_DAMAGE_FOR_CHILDREN (1u << 1)
#define DCVH_RESIST_CHILDREN_TAKE_AREA_DAMAGE (1u << 3)
#define DCVH_RESIST_ONLY_HURT_BY_EXPLOSIVES (1u << 5)
#define DCVH_RESIST_ONLY_HURT_WHILE_OCCUPIED (1u << 6)
typedef struct {
    float mass, moment_scale, com[3], density, gravity_scale, ground_friction, ground_depth, ground_damp, ground_k1, ground_k0;
    float water_friction, water_depth, water_density, air_friction, xx, yy, zz, radius;
    float inertia[9], inertia_inverse[9];
} dcvh_physics_t;                                       /* 152 */
typedef struct {
    int8_t powered_index, node;
    uint16_t flags;
    float mass;                                         /* the tag's runtime `mass` (physics.c mass_point_definition->mass), not the relative share */
    float position[3], forward[3], up[3];
    float radius;
    uint8_t friction_type, pad[3];                      /* 0 point, 1 forward, 2 left, 3 up */
    float friction_par, friction_perp;
} dcvh_point_t;                                         /* 60 */
typedef struct { uint32_t flags; float antigrav_strength, offset, height, damp, k1, k0; } dcvh_powered_t;   /* 28; bit 0 ground friction */
typedef struct { int16_t point_index, clip; float extension, compression; } dcvh_susp_t;                    /* 12 */
typedef struct {
    char label[32], marker[32], camera_marker[32];
    int16_t marker_index, icon_text;                    /* icon_text: the seat's `hud text message index` ("drive", "ride", "man the gun" in the enter prompt), -1 none */
    uint32_t flags;
    float yaw_rate, pitch_rate, pitch_autolevel, pitch_min, pitch_max, yaw_min, yaw_max;
    int16_t camera_track;
    uint16_t ai_kinds;                                  /* 9c P3: bit k = an actor biped of campaign kind k (gameplay.h GP_*) has this seat's label in its animation graph's units block
                                                         * (units.c:2962 unit_has_animation_to_enter_seat -> unit_set_or_test_seat_and_weapon_label :8151); was a zero pad, so an older
                                                         * vehicles.bin reads 0: no actor enters any seat on its own (scripted boarding does not read it) */
    uint32_t weapon_tag;
    float enter_offset[3];
} dcvh_seat_t;                                          /* 152 */
typedef struct {
    uint16_t block_index, type;
    int16_t name_index;
    uint16_t flags;                                     /* bit 0: not placed (created by script) */
    int16_t variant, team;
    float pos[3], rot[3];                               /* rot: yaw, pitch, roll radians */
    float body_vitality;
    uint16_t bsp_mask, mp_spawn_flags;          /* mp_spawn_flags: Halo PC retail multiplayer spawn flags (0 on Xbox/H2) */
} dcvh_placement_t;                                     /* 44 */
typedef struct { float friction_scale, normal_k1_scale, normal_k0_scale, depth_scale, damp_fraction_scale; } dcvh_material_t;   /* 20; <= 0 means none */

#define DCVH_SEAT_DRIVER (1u << 2)
#define DCVH_SEAT_GUNNER (1u << 3)
#define DCVH_SEAT_REQUIRES_DRIVER (1u << 9)
#define DCVH_SEAT_NOT_ENTERABLE (1u << 31)
#define DCVH_SEAT_INVISIBLE (1u << 0)   /* OpenCE unit_definitions.h _unit_seat_invisible_bit: the rider is not drawn (units.c:10479); read for multiplayer riders only (level.c sync_actor_models) */
#define DCVH_TYPE_PHYS_OLD 1u
#define DCVH_PLACEMENT_NOT_PLACED 1u

/* A seat marker in the vehicle MODEL frame at rest (the model's bind pose; the DCMD marker table row composed with its node's bind matrix):
 * pos and the marker's axes as the COLUMNS of r (column major, the layout of shz_mat3x3_t and of anim_mat_t's first nine floats). */
typedef struct { uint8_t ok; float pos[3]; float r[9]; } vehicle_marker_t;

/* ---- vehpaths.bin 'DCVQ' v1 and the DCVP paths in it (P-C2, tools/assets/recorded_paths.py pack_paths / encode_path are the writers) ---- */
typedef struct { char magic[4]; uint16_t version, count; } dcvq_header_t;                                    /* 8 */
typedef struct { uint16_t name_index, recording; uint32_t offset, size; } dcvq_row_t;                         /* 12 */
typedef struct { char magic[4]; uint16_t version, stride; uint32_t ticks, keys, flags; float start[3]; } dcvp_header_t;   /* 32 */
typedef struct { int16_t d[3]; int16_t q[4]; } dcvp_key_t;                                                    /* 14: dx dy dz in 1/128 wu, w i j k * 32767 */
#define DCVP_FLAG_HOLD 1u
#define VEHICLE_PATH_SNAP 1.5f   /* wu: a play that starts farther than this from the path's first pose translates the path (the dynamics are translation invariant); below it the one tick of motion before pose(0) is not an offset */

typedef struct {
    const uint8_t *blob;
    size_t size;
    const dcvh_type_t *types;
    const dcvh_physics_t *physics;
    const dcvh_point_t *points;
    const dcvh_powered_t *powered;
    const dcvh_susp_t *suspension;
    const dcvh_seat_t *seats;
    const dcvh_placement_t *placements;
    const float (*camera_tracks)[27];                    /* 9 control points x (i, j, k) */
    const dcvh_material_t *materials;
    const dcvh_sphere_t *spheres;                       /* v2: the hull spheres (dcvh_type_t.first_sphere / sphere_count) */
    const dcvh_driver_t *drivers;                       /* v3: one row per type (vehicle_ai.c); NULL for a v2 file */
    const dcvh_aim_t *aims;                             /* v4 (9c AIM): one row per type; NULL for a v2 / v3 file */
    uint32_t sphere_total;
    uint16_t type_count, placement_count, material_count, camera_track_count;
    uint32_t point_total, powered_total, susp_total, seat_total;
    /* P-C2 (vehicle_paths_load): the baked paths of the scripted ships; none = every non simulated type stays where the scenario puts it */
    const dcvq_row_t *path_rows;
    const uint8_t *path_blob;
    size_t path_size;
    uint16_t path_count;
    uint32_t kinematic_mask;                            /* bit t: palette type t has a placement some path belongs to (the Pelican): created, moved by its path, drawn */
    const vehicle_marker_t *seat_markers;               /* the caller's seat markers, VEHICLE_MAX_SEATS per palette type (a cargo seat's pose); NULL: the carrier's model origin */
    uint32_t armed_mask;                                /* CE fidelity G / V1: bit t = palette type t has a weapon (weapons.bin v6 mount; the level sets it). A fixed type (the gun
                                                         * turret) with its bit is enterable by the player (units.c :1486: nothing in OpenCE keeps the player off a turret) */
} vehicle_defs_t;

/* vehicles_load results */
enum { VEHICLE_LOAD_OK = 0, VEHICLE_LOAD_NULL = -1, VEHICLE_LOAD_ALIGN = -2, VEHICLE_LOAD_TRUNCATED = -3, VEHICLE_LOAD_MAGIC = -4,
       VEHICLE_LOAD_VERSION = -5, VEHICLE_LOAD_OFFSETS = -6, VEHICLE_LOAD_TABLES = -7, VEHICLE_LOAD_RANGE = -8, VEHICLE_LOAD_PHYSICS = -9 };
/* Validate a DCVH v1 blob (4 byte aligned, stays owned by the caller) and fill defs.  Anything else, a table past the end, a type whose rows are
 * out of range, or a simulated type without mass or ground depth is refused, like weapon.c weapon_defs_load. */
int vehicles_load(vehicle_defs_t *defs, const void *blob, size_t size);
/* 1 when the runtime simulates this type on the new mass point solver (radius <= 0): the human jeep (the Warthog) and, since CE fidelity G / V4 piece G1,
 * the alien scout (the Ghost: units/vehicles.c update_alien_scout_physics, docs/archive/feature/GHOST_DESIGN.md). The plane / fighter / tank / boat solvers and
 * the radius > 0 physics stay kinematic. */
#define DCVH_VEHICLE_HUMAN_TANK 0                       /* 9c P5b: units/vehicles.c _vehicle_type_human_tank (the Scorpion) */
#define DCVH_VEHICLE_HUMAN_JEEP 1
#define DCVH_VEHICLE_ALIEN_SCOUT 4
int vehicle_type_simulated(const dcvh_type_t *t);
/* VEHICLES B: a type whose OpenCE physics pushes and hurts living bipeds (physics/physics.c:2232 physics_update -> physics_compute_unit_collisions :1298, new physics only,
 * radius <= 0): the simulated types, and the alien fighter (the Banshee, units/vehicles.c :2395 update_alien_fighter_physics_new) which the port flies kinematically.
 * The Pelican and c_dropship (human plane, radius > 0: physics_update_old, no unit pass) and the lifepods (alien fighter, old physics) are not. */
#define DCVH_VEHICLE_ALIEN_FIGHTER 5
int vehicle_runs_over(const dcvh_type_t *t);
/* work item J2b (a50): the covenant gun turret, vehicle_type 6 (units/vehicles.c :179 _vehicle_type_turret, update_turret_physics :1811 is physics_update over its four mass points and
 * nothing else). The port has no turret physics: the turret is a FIXED vehicle, created at its placement, dropped on the floor under it once (vehicle_create) and never moved, with one
 * gunner seat a squad unit takes (ai_go_to_vehicle) and the player does not (no turret weapon or projectile in weapons.bin, docs/archive/feature/VEHICLES.md "Gun turrets"). */
#define DCVH_VEHICLE_TURRET 6
int vehicle_type_fixed(const dcvh_type_t *t);
/* Dreamcast adaptation (not OpenCE, which keeps every object alive): a50 places 14 turrets in its one exterior BSP beside the ships, and the table had VEHICLE_MAX 10 slots when this rule was made
 * (CE fidelity G0 raised it to 36; the rule stays: a far turret costs a slot, a sound source and a draw for nothing). A fixed vehicle exists only while the focus (the player) is within VEHICLE_FIXED_NEAR wu of its placement and goes (vehicle_destroy: the object lives on, as in
 * another BSP) beyond VEHICLE_FIXED_FAR, so the table never thrashes through its eviction rule (pick_eviction + the level's reconcile would evict and re-create every frame). The gap between the
 * two is a hysteresis. A gunner that sat in a far turret stands beside it when the turret comes back (its seat reservation went with the slot); the units that far are not resident anyway.
 * Returns 1 for every other type, and 1 when there is no focus yet. `live`: the placement has a vehicle now. */
#define VEHICLE_FIXED_NEAR 80.0f
#define VEHICLE_FIXED_FAR 110.0f
/* The at-rest decision of physics_update_new, exposed for the tests. */
int vehicle_rest_test(int rest_points, int points, int ground_points, float lin_v2, float ang_v2, float lin_a2, float ang_a2);

/* ---- runtime state: the checkpointed part, no pointers ---- */
enum { VEH_F_HOVER = 1u << 1, VEH_F_CROUCH = 1u << 2, VEH_F_BRAKE = 1u << 3, VEH_F_UPEND = 1u << 4,   /* vehicle datum flag bits */
       VEH_F_NO_COLLISIONS = 1u << 5 };   /* object flag _object_no_collisions_bit (objects.c object_scripting_set_collideable): nothing in the port reads it yet, see vehicle_set_collideable */
typedef struct {
    float com[3], forward[3], up[3], vel[3], ang[3];    /* object.position is the centre of mass (physics_instance_new); vel wu/tick, ang rad/tick */
    float speed, slide, turn, wheel, steering_angle;
    float throttle_i, throttle_j, facing[3];            /* the last driver control (unit_update) */
    float seat_power[2];
    float hover_level;                                  /* vehicle_datum.hover (alien scout only, G1): 0..1, the fraction of powered mass points antigraving x max(up.k, 0.4), moved 0.1 a tick */
    uint32_t flags;
    uint32_t serial;                                    /* creation order, for table-full eviction */
    uint16_t type, placement, stop_time, airborne_ticks;
    int16_t on_ground_ticks;
    uint8_t susp[VEHICLE_MAX_SUSPENSION];               /* update_suspension low-passed bytes, visual only */
    uint8_t susp_goal[VEHICLE_MAX_SUSPENSION];          /* the last unfiltered shift, so the coast-down keeps filtering without new rays */
    uint8_t upending_type, upending_ticks, ground_points, air_ticks;   /* air_ticks: ticks simulated by the mid-air rule while gated out */
    int8_t driver;                                      /* -1 none, 0 player, 1.. actor slot + 1 */
    int8_t gunner;
    uint8_t at_rest, enterable, created, parent;        /* parent: VEHICLE index + 1 of the carrier, 0 none */
    int8_t parent_seat;
    uint8_t seat_phase, seat_ticks;                     /* the player's seat state machine (vehicle_enter, VEHICLE_PHASE_*): the enter / exit clip ticks left */
    uint8_t rider[VEHICLE_MAX_SEATS];                   /* 0 empty, 1 player, 2 actor, 3 cargo vehicle (P-C2: rider_actor is its vehicle slot + 1) */
    uint8_t rider_actor[VEHICLE_MAX_SEATS];
    uint16_t rider_spawn[VEHICLE_MAX_SEATS];            /* P-C3: spawn id + 1 of an encounter unit that vehicle_ride_load seated (rider 2 with rider_actor 0 until the unit is resident), 0 none */
    /* P-C2: a scripted ship follows a baked path (recording_play_and_hover / _delete) */
    uint8_t path_state, path_mode;                      /* VEH_PATH_*; mode 0 hover at the end, 1 delete (the play call) */
    uint16_t path_index, path_tick, path_key;           /* index + 1 into defs->path_rows (0 none), the next tick to apply, the key the cursor stands on */
    float path_kpos[3], path_off[3];                    /* the cursor key's position (before the offset), the translation of the whole path */
    uint8_t pilot, pilot_seat;                          /* P-C4: VEH_PILOT_*; the seat the pilot of a fighter holds (valid while pilot != 0) */
    /* work item F: unit_open / unit_close (units.c unit_animation_set_state opening / closing). The clip plays once from frame 0, one frame a tick, and holds its last frame (units.c:10466
     * `--frame_index`); the pose blends in from the pose the previous state left over 6 ticks (units.c:10080 unit_animation_compute_interpolation_frame_count). */
    uint8_t door_state, door_prev;                      /* VEH_DOOR_*: the current and the previous state */
    uint16_t door_tick, door_prev_tick;                 /* ticks the current state has run (its frame), and how long the previous one had run when it was left */
    uint8_t driver_seat, gunner_seat;                   /* work item E: seat index + 1 of the driver / gunner seat a NON-player unit holds (0 none); `driver` / `gunner` is then its actor slot + 1, or
                                                         * VEHICLE_RESERVED_SLOT while a boarded squad unit is not resident (vehicle_ride_bind keeps it true) */
    /* CE fidelity F (docs/archive/feature/VEHICLES.md "Banshee combat and damage"): the body, and the AI pilot of a fighter (vehicle_fighter_*) */
    float body;                                         /* object.body_vitality: 1 full, depleted below 0 (damage.c:1269 / :1346); VEH_F_DAMAGED while it is not 1 */
    float fly_goal[3];                                  /* where the AI pilot flies now: a go to point, a firing position, the target (strafing), or 3 wu ahead (actor_moving.c:2214) */
    float fly_radius;                                   /* the live command list's `set radius` (action_obey.c), 0 none */
    int16_t fly_list, fly_pos;                          /* the live command list (scenario command list index, -1 none); the firing position held (candidate id, -1 none) */
    int16_t fly_discard[2];                             /* the positions it left last (actor_discard_firing_position, actor_firing_position.c:1078; id + 1, 0 none) */
    uint16_t fly_timer, fly_charge;                     /* ticks to the next firing position choice; ticks since the last strafing charge (actions.c:2370 last_vehicle_charge_time) */
    uint8_t fly_atom, fly_mode, fly_stuck, fly_pad;     /* the list's next atom; VEH_FLY_*; ticks the sweep was blocked in a row */
    /* 9c P1 (riders get out): bit s = the AI rider of seat s got the eviction stimulus (ai/ai.c:876 ai_try_vehicle_eviction(.., TRUE) -> ai/actor_stimulus.c:926
     * actor_stimulus_vehicle_eviction, actors.h:616 stimuli.vehicle_eviction). Its next decision reads and clears it (ai/actions.c:4214 / :4241). RAM checkpoint only (the table is
     * copied whole); the disk save does not write it: OpenCE keeps it at most one tick. */
    uint16_t evict, evict_pad;
    /* 9c TREADS: vehicle.left_tread / right_tread (units/vehicles.c:1887-1898 update_human_tank_physics: the tread distance, wu, kept in [0, wheel circumference)); a tank only.
     * The vehicle exports them as `left / right tread position` = tread / wheel circumference (:716-722), which the Scorpion's tread shaders scroll by (texanim.h).
     * RAM checkpoint (the table is copied whole); the disk save does not write it (a loaded game starts the treads at 0: visual only). */
    float tread[2];
} vehicle_t;
/* CE fidelity F: vehicle_t.flags bits (above the datum bits; the save writes the conditional fields only when they are set, so a SAVE_VERSION 6 file reads unchanged) */
#define VEH_F_DAMAGED (1u << 6)                         /* body != 1: the save writes `body` */
#define VEH_F_FLY_LIST (1u << 7)                        /* a live command list flies the fighter: the save writes fly_list, fly_atom, fly_radius */
#define VEH_F_DEAD (1u << 8)                            /* the body was depleted (damage.c:569 object_deplete_body: _object_dead_bit); no more damage */
#define VEH_F_PLAYER_FLOWN (1u << 9)                    /* the player drove this alien fighter (his driver seat, vehicle_player_fighter_pass); when he leaves it loses its antigrav and falls (seat_power 0) */
/* OpenCE _object_outside_of_map_bit (objects.c:2079): alive, parked outside current BSP. */
#define VEH_F_OUTSIDE_BSP (1u << 10)
static inline int vehicle_outside_bsp(const vehicle_t *v) {
    return (v->flags & VEH_F_OUTSIDE_BSP) != 0u;
}
enum { VEH_FLY_NONE = 0, VEH_FLY_LIST = 1, VEH_FLY_FIGHT = 2, VEH_FLY_STRAFE = 3 };
enum { VEH_DOOR_IDLE = 0, VEH_DOOR_OPENING = 1, VEH_DOOR_CLOSING = 2 };
#define VEHICLE_DOOR_BLEND_TICKS 6                      /* units.c:10074-10097 unit_animation_compute_interpolation_frame_count: every state change but idle <-> turn blends over 6 ticks */
#define VEHICLE_RESERVED_SLOT 99                        /* v->driver / v->gunner of a seat held by a reserved (spawn id) rider that has no actor slot right now: any value >= 0 but 0 (the player) */

/* ---- marines walking to a seat (work item E, ai_go_to_vehicle, docs/archive/feature/VEHICLES.md "Marines boarding") ---- */
#define VEHICLE_BOARD_MAX 16                            /* the Pelican has 12 rider seats, the Warthog 3 */
#define VEHICLE_LOST_MAX 16                             /* riders of a destroyed vehicle waiting for the level to delete their units */
typedef struct {
    uint16_t spawn;                                     /* campaign spawn id + 1 of the unit walking, 0 a free row (the unit may not be resident: it is waited for) */
    int8_t vehicle, seat;                               /* the table slot of the vehicle and the seat index within its type */
    uint16_t age;                                       /* ticks since the order (a Dreamcast backstop, VEHICLE_BOARD_MAX_TICKS) */
    uint16_t window;                                    /* ticks since the stuck window began (state_data->stuck_detection_time, 150 ticks) */
    uint8_t stuck, failures;                            /* stuck_detection_counter (8 ends the walk), pathfinding_failures (50 ends it; impromptu: 5) */
    uint16_t attempt_q;                                 /* 9c P3, an impromptu walk (vehicle_board_impromptu): state_data->attempt_distance in 1/8 wu, VEHICLE_ATTEMPT_UNLIMITED none; was a zero pad */
    float point[2];                                     /* stuck_detection_point */
    float dest[3];                                      /* where it walks to: the floor under the seat marker, valid when has_dest */
    uint8_t has_dest, impromptu;
    uint16_t seat_q;                                    /* last distance to the seat in 1/8 wu, 0 not yet known (was a pad) */
                /* impromptu: state_data->impromptu (9c P3, action_vehicle_setup_impromptu); 0 a scripted walk (ai_go_to_vehicle) */
} vehicle_board_t;                                      /* 36 */
#define VEHICLE_ATTEMPT_UNLIMITED 0xFFFFu

/* ---- 9c P3: the AI's own vehicle state (OpenCE ai/ai_globals.h struct ai_globals.enterable_vehicles, units/unit_definitions.h unit.fake_encounter_index / fake_squad_index,
 * ai/actors.h actor.meta.prevehicle_encounter_index / _squad_index / stored_prevehicle_encounter; docs/archive/feature/VEHICLES.md "AI boarding vehicles on their own (9c P3)").
 * Keyed by the PLACEMENT (dcvh_placement_t index), not the table slot: OpenCE's object keeps its fake encounter and its enterable slot while it exists, and the port destroys and
 * recreates a vehicle with its BSP; an entry outlives its vehicle as OpenCE's does (vehicle_try_and_get then fails and the slot is skipped). */
#define VEHICLE_ENTERABLE_MAX 16       /* DREAMCAST ADAPTATION (RAM, two copies): OpenCE MAXIMUM_AI_ENTERABLE_VEHICLES is 32 (ai_globals.h :69); the shipped scripts hold at most 13 at once
                                        * (b40: 10 Ghosts + 3 turrets; c40 11 turrets; d20 2). A slot past the cap is refused as OpenCE refuses its 33rd (ai_script.c :1755 error, nothing set) */
#define VEHICLE_ENTERABLE_ACTORS 6     /* ai_globals.h :42 ai_indices[6], MAXIMUM_AI_INDICES_PER_ENTERABLE_VEHICLE */
#define VEHICLE_ENTERABLE_RADIUS 8.0f  /* ai_script.c :1765: a new slot's radius */
#define VEHICLE_ENTERABLE_NONE_KIND 0x8000u   /* kinds: a type the script named that has no port kind (engineer, assassin, player, none, mounted weapon): the mask is set and matches nobody */
#define VEHICLE_ENTERABLE_NONE_FACTION 0x80u  /* factions: likewise a team with no port faction */
typedef struct {
    uint16_t placement1;                                /* placement + 1, 0 a free row (rows 0 .. enterable_count - 1 are used, in OpenCE's slot order) */
    uint16_t kinds;                                     /* actor_type_bitmask as port kinds: bit GP_* | VEHICLE_ENTERABLE_NONE_KIND (0: any type) */
    uint8_t factions, count;                            /* team_bitmask as port factions: bit GP_HUMAN .. (0: any team); ai_indices_count */
    uint16_t pad;
    float radius;                                       /* wu; the actor's body within radius of the vehicle origin may board, the walk ends past radius + 3 */
    uint32_t ai[VEHICLE_ENTERABLE_ACTORS];              /* ai references (campaign.h encoding: kind << 30 | child << 16 | encounter) */
} vehicle_enterable_t;                                  /* 36 */
#define VEHICLE_FAKE_MAX 40            /* DREAMCAST ADAPTATION (RAM): fake encounters held at once, one per vehicle that has one (OpenCE: a field of every unit). b40 names 31 vehicles in its
                                        * 43 ai_vehicle_encounter calls, c40 12, d40 2. A call past the cap does nothing (counted in fake_refused) */
typedef struct { uint16_t placement1, encounter; uint8_t squad, pad; } vehicle_fake_t;   /* 6: unit.fake_encounter_index / fake_squad_index of one placement */
#define VEHICLE_MIGRATED_MAX 24        /* riders whose encounter a fake encounter replaced (actor.meta.stored_prevehicle_encounter): the most AI riders seated at once in the shipped scripts is
                                        * below this (b40: 31 single seat vehicles, never all resident); a rider past the cap is not migrated (counted in fake_refused) */
typedef struct { uint16_t spawn1, encounter; uint8_t squad, pad; } vehicle_migrated_t;   /* 6: spawn id + 1 (0 free), prevehicle_encounter_index / prevehicle_squad_index */
#define VEHICLE_AI_SLOTS 32            /* == gameplay.h GP_MAX_ACTORS (level.c asserts it): per actor slot state of the impromptu entry */
typedef struct {
    vehicle_enterable_t enterable[VEHICLE_ENTERABLE_MAX];
    vehicle_fake_t fake[VEHICLE_FAKE_MAX];
    vehicle_migrated_t migrated[VEHICLE_MIGRATED_MAX];
    uint8_t certain[VEHICLE_AI_SLOTS];                  /* actor->state.certain_combat_timer per actor slot, saturating at 255 (only >= 60 is read, actions.c :3875) */
    uint16_t enterable_count;                           /* ai_globals->enterable_vehicle_count */
    uint16_t fake_refused;                              /* diagnostics: fake encounter / migration rows refused by the caps */
} vehicle_ai_t;                                         /* 996 */
typedef struct { int16_t spawn, slot; } vehicle_lost_t; /* spawn id + 1 (0 none) and actor slot + 1 (0 none) of a unit that rode a vehicle that was deleted */
/* 9c P1: ai/actions.c:4232-4233 actor->emotions.vehicle_ignore_index / vehicle_ignore_time = game_time + 180 after an AI exit; actor_action_allowed_to_enter_vehicle (:3771) refuses that
 * vehicle until then. OpenCE keeps one pair per actor; the port keys the row by the unit's spawn id (actor slots are reused) and names the vehicle by its creation serial (a table slot is
 * reused by the next vehicle, OpenCE's object index carries a salt). */
#define VEHICLE_IGNORE_MAX 16
#define VEHICLE_IGNORE_TICKS 180
typedef struct { uint16_t spawn, pad; uint32_t serial, until; } vehicle_ignore_t;   /* spawn id + 1 (0 a free row), the vehicle's serial, vs->tick it ends at */
/* physics.c:1136-1139 for every unit, not only the player: the units that left a vehicle in the last 90 ticks (units.c:3245-3246 last_vehicle_index / game_time_at_last_vehicle_exit), keyed by the
 * unit's spawn id and the vehicle's SERIAL (a reused table slot is another vehicle), with the tick the grace ends. In vehicles_t, so vehicles_init clears it and the checkpoint copies it:
 * 6 rows of 6 B = 36 of the 40 B VEHICLES_T_MAX_BYTES had left (13,272 -> 13,308 of 13,312). */
#define VEHICLE_EXIT_MAX 6
typedef struct { uint16_t spawn, serial, until; } vehicle_exit_t;   /* spawn id + 1 (0 a free row), the low 16 bits of the vehicle's serial, the low 16 bits of the tick the grace ends (a signed 16 bit compare: the window is 90 ticks) */
typedef struct {
    vehicle_t v[VEHICLE_MAX];
    uint32_t tick, serial_next;
    uint32_t evictions, create_refused;                 /* the audit counters of the table-full rule */
    uint32_t budget_skips;                              /* vehicle ticks that held their pose because the frame's trace budget was spent (D13) */
    int16_t last_evicted_placement;                     /* -1 none */
    int16_t last_exit_vehicle;                          /* the vehicle the player left last (units.c last_vehicle_index), -1 none */
    uint32_t last_exit_tick;                            /* game_time_at_last_vehicle_exit: the 90 tick grace of the run-over rule (D14, not used yet) */
    int8_t has_focus;
    float focus[3];                                     /* where the simulation set is centred (the player), set by vehicles_update */
    int16_t pilot_kill[4];                              /* P-C4: vehicle slots whose flight ended with `the pilot dies` (VEH_REC_PILOT_DIES), -1 free; the level kills the pilot (vehicle_pop_pilot_kill) */
    int16_t rider_kill[4];                              /* 53 VF1: vehicle slots whose body was depleted (vehicle_damage), -1 free; the level kills every seated unit (vehicle_pop_rider_kill, damage.c:583-601 object_deplete_body unit_kill) */
    int16_t gone[4];                                    /* P-C2: placements whose recording_play_and_delete ended (the vehicle is destroyed), -1 free; the level reads and clears them (vehicle_pop_gone) */
    vehicle_board_t board[VEHICLE_BOARD_MAX];           /* work item E: units walking to a seat (the checkpoint keeps them with the table) */
    vehicle_lost_t lost[VEHICLE_LOST_MAX];              /* work item E: the riders of a vehicle object_delete removed (objects.c object_delete_recursive deletes the children too) */
    vehicle_ignore_t ignore[VEHICLE_IGNORE_MAX];        /* 9c P1: units that got out and will not board that vehicle again for 180 ticks (RAM checkpoint; the disk save does not write it) */
    vehicle_exit_t exited[VEHICLE_EXIT_MAX];            /* the run-over grace of the units that left a vehicle (RAM checkpoint; the disk save does not write it) */
    vehicle_ai_t ai;                                    /* 9c P3: enterable slots, fake encounters, migrated riders (RAM checkpoint; the disk save does not write it, as it writes no ai_migrate) */
} vehicles_t;
typedef char vehicles_t_must_fit_checkpoint[(sizeof(vehicles_t) <= VEHICLES_T_MAX_BYTES) ? 1 : -1];

/* The driver's control, copied by unit_update only while the vehicle has a driver (no driver = zero throttle). */
typedef struct {
    float throttle_i, throttle_j;                       /* forward and strafe, the target speeds in wu/tick as OpenCE (|throttle| <= 1) */
    float facing[3];                                    /* desired_facing_vector (world); steering follows the LOOK vector, not a stick */
    uint32_t flags;
} vehicle_control_t;
#define VEHICLE_CTL_JUMP 1u                             /* the handbrake: _unit_control_jump_bit */
#define VEHICLE_CTL_CROUCH 2u
/* A bot in the fighter's driver seat flies it (level.c mp_level_vehicle_ctl). The driver is an
 * actor, not the player. */
#define VEHICLE_CTL_FLY 4u

/* World access for the solver, supplied by the caller.  A sphere of `radius` (0 = a point) sweeps from a to b; return 1 on a hit with fraction in
 * [0,1) and the unit surface normal facing the mover; fraction 1 and return 0 on a miss.  A trace that starts inside solid reports a miss (coll_trace) or fraction 0; the solver copes with both. */
typedef struct {
    float fraction;
    float normal[3];
    uint8_t material;                                   /* OpenCE material type 0..31, VEHICLE_MATERIAL_NONE unknown */
} vehicle_hit_t;
typedef struct {
    int (*trace)(void *ctx, const float a[3], const float b[3], float radius, vehicle_hit_t *out);
    void *ctx;
} vehicle_world_t;

void vehicles_init(vehicles_t *vs);
/* work item J2b: whether a placement of a fixed type (a gun turret) should exist now, see VEHICLE_FIXED_NEAR */
int vehicle_fixed_wanted(const vehicles_t *vs, const vehicle_defs_t *defs, const dcvh_placement_t *pl, int live);
/* OpenCE vehicle_new: the centre of mass is raised by bounding_radius * 0.5 and physics settles the vehicle.  pos / rot NULL = the placement's.
 * Returns the slot, -1 (table full and nothing evictable, or a bad placement; counted in create_refused, the caller retries), -2 (that placement is
 * already live: object_create on a live name is a no-op).  When the table is full the oldest vehicle that has no occupant, is no carrier, has no
 * bit in `protect` (the caller's pending script waits) is evicted first (last_evicted_placement tells which).  A vehicle created outside the
 * simulation set (D13) is dropped to the ground with one downward trace and starts at rest. */
int vehicle_create(vehicles_t *vs, const vehicle_defs_t *defs, const vehicle_world_t *world, int placement, const float pos[3], const float rot[3],
                   uint32_t protect);
void vehicle_destroy(vehicles_t *vs, int vi);
int vehicle_find_placement(const vehicles_t *vs, int placement);   /* slot or -1 */
/* unit_open (open 1) / unit_close (open 0) of a created vehicle (units.c :5436 / :5448 -> unit_animation_set_state, which does nothing when the state does not change, :10551). */
void vehicle_door(vehicles_t *vs, int vi, int open);
/* object_set_collideable (objects.c :763): the _object_no_collisions_bit. The port's kinematic ships (dropship, Pelican, Banshee, pods) have no collision geometry in the player's, the AI's or the
 * Warthog's world at all, and a30's BSP vehicle floor / ceiling are 0 (the vehicles.c :2677 consumer), so the bit has no reader yet: it is kept, checkpointed with the table, for the day a
 * vehicle collides with something (vehicle_collideable). */
void vehicle_set_collideable(vehicles_t *vs, int vi, int collideable);
int vehicle_collideable(const vehicle_t *v);
void vehicle_wake(vehicles_t *vs, int vi);                         /* clears the at-rest state (enter, create, a script push) */
/* One 30 Hz tick of every created vehicle.  ctl may be NULL.  focus (the player's position) may be NULL: no radius gate.  Returns the number of
 * world traces made (the budget gate: at most 34 per awake Warthog tick). */
int vehicles_update(vehicles_t *vs, const vehicle_defs_t *defs, const vehicle_world_t *world, const vehicle_control_t ctl[VEHICLE_MAX], const float focus[3]);
/* The same tick under the frame's trace budget (D13, P-B6, a Dreamcast CPU adaptation, not OpenCE): *budget is the traces left this frame.  The player's
 * vehicle (a driver, or the player in a seat) always runs and is charged; every other vehicle that would run physics is held (its pose stays, counted in
 * budget_skips) when fewer than VEHICLE_TICK_TRACES are left.  budget NULL = unlimited, the plain vehicles_update. */
int vehicles_update_budget(vehicles_t *vs, const vehicle_defs_t *defs, const vehicle_world_t *world, const vehicle_control_t ctl[VEHICLE_MAX], const float focus[3],
                           int *budget);
/* Fixed-step driver in the style of gameplay_update: accumulates dt, runs up to VEHICLE_MAX_STEPS ticks, drops the rest.  Returns the ticks run.
 * One call is one frame: the ticks share one VEHICLE_TRACE_BUDGET. */
int vehicles_advance(vehicles_t *vs, const vehicle_defs_t *defs, const vehicle_world_t *world, const vehicle_control_t ctl[VEHICLE_MAX], const float focus[3],
                     float dt, float *accum, int *traces);
/* OpenCE object PVS deactivation (objects/objects.c:4615-4650, object_deactivate :1215-1228): bit i set = slot i is out of the players' combined PVS and runs
 * no physics (it holds its pose, mid-air too, until its cluster is seen again). A driven vehicle ignores the bit (the actor's unit leaves automatic deactivation
 * off, ai/actors.c:3691). The level sets it; it is derived state, not in vehicles_t or the checkpoint. 0 = every vehicle active (the old behaviour). */
void vehicles_set_pvs_inactive(uint64_t mask);

/* ---- pose and level of detail (P-B3, docs/archive/feature/VEHICLES.md "Placement and drawing") ----
 * OpenCE: objects/objects.c object_compute_node_matrices (the node chain starts at translation(object.position) * rotation(forward, up) *
 * translation(-physics.center_of_mass) * translation(origin_offset); origin_offset is zero for every a30 palette vehicle, so it is not baked),
 * units/vehicles.c vehicle_preprocess_node_orientations (the overlays) and models/model_animations.c aiming_screen_apply (the steering grid). */
typedef struct {
    float origin[3];                                    /* the model origin in world space: com - F * center_of_mass */
    float r[9];                                         /* row major model -> world, the columns are forward, left, up (level.c placement_t.r) */
    int16_t steer_clip, speed_clip;                     /* DCN2 clip indices of the baked vehicle graph, -1 none */
    float steer_frame;                                  /* the steering grid cell, fractional: neg + clamp(turn / yaw_delta, -neg, pos); the clip is drawn at this frame */
    float speed_value;                                  /* wheel / wheel_circumference: the ground-speed overlay frame is value * frame_count */
    int16_t door_clip, door_prev_clip;                  /* work item F: the base clip of the door state (-1: none, the model's default node orientations) and of the state before it */
    float door_frame, door_prev_frame;                  /* whole ticks; the clip holds its last frame past its end */
    float door_blend;                                   /* weight of the clip against the previous pose, (tick + 1) / 6, 1 when the blend is over */
    uint8_t susp_count;
    int16_t susp_clip[VEHICLE_MAX_SUSPENSION];
    float susp_value[VEHICLE_MAX_SUSPENSION];           /* 0..1, 0xff = 1 as OpenCE: the overlay frame is value * (frame_count - 1) */
    /* 9c AIM: the gun turret's aiming screen cell (vehicle_aim_pose; vehicle_node_pose leaves aim_clip -1): the four grid frames and the two fractions of aiming_screen_apply */
    int16_t aim_clip;
    int16_t aim_frame[4];                               /* frame_index00, 10, 01, 11 (models/model_animations.c:1862-1865) */
    float aim_yaw_fraction, aim_pitch_fraction;
    int16_t fire_clip;                                  /* optional vehicle recoil/fire overlay clip (e.g. Shade Turret `stand fixed gt fire-1`), -1 none */
    float fire_frame;
#if WPN_PC_KINDS == 2 && defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
    int16_t raise_clip, hover_clip;                     /* Shade Turret object overlays: `stand fixed raise` (frame), `stand fixed hover` (scale) */
    float raise_frame, hover_frame, hover_scale;
#endif
} vehicle_pose_t;
void vehicle_node_pose(const vehicle_defs_t *defs, const vehicle_t *v, vehicle_pose_t *out);
/* 9c AIM: models/model_animations.c:1756-1866 aiming_screen_apply's cell for the type's aiming screen (defs->aims) at yaw / pitch, the aiming vector relative to the vehicle
 * (radians: yaw left positive, pitch up positive; units.c:11552-11571 matrix4x3_inverse_transform_normal + euler_angles2d_from_vector3d). Writes aim_clip (-1 when the type
 * has no aiming screen, or the grid would be skipped) and the cell into out; the rest of out is untouched. Returns 1 when an overlay is to be applied. */
int vehicle_aim_pose(const vehicle_defs_t *defs, const vehicle_t *v, float yaw, float pitch, vehicle_pose_t *out);

/* The mesh the pose is drawn with: the vehicle models carry two geometries (near = the Halo-64 policy slot `low`, far). */
enum { VEHICLE_LOD_NONE, VEHICLE_LOD_NEAR, VEHICLE_LOD_FAR };
#define VEHICLE_NEAR_SLOT 1                             /* the OpenCE detail slot index the near mesh stands for (convert_models.py vehicle_slots: low) */
/* OpenCE models/models.c render_model, kept as far as the port has geometry for: nothing below detail_cutoff_pixels[0] (the projected diameter of the
 * bounding sphere in pixels of a 640 wide frame), the near mesh from detail_cutoff_pixels[VEHICLE_NEAR_SLOT] up, the far one between.  DC departures:
 * an occupied vehicle (the player's) is never culled and always near; under list pressure an unoccupied one is the far mesh at any size. */
int vehicle_lod(const dcvh_type_t *t, float pixels, int occupied, int pressure);
/* The seat index (0-based within the type) of the first driver seat, -1 none. */
int vehicle_driver_seat(const vehicle_defs_t *defs, int type);
/* 1 when anything sits in the vehicle: a driver, a gunner or a rider (the awake rule and the near-LOD rule). */
int vehicle_occupied(const vehicle_t *v);

/* A read-only look at the ground contact of one vehicle at its current pose (the same adapter the solver uses), for tests and diagnostics. */
typedef struct {
    float depth[VEHICLE_MAX_POINTS];                    /* signed: > 0 in contact, <= 0 the gap to a surface within the probe reach */
    uint8_t contact[VEHICLE_MAX_POINTS];
    float force[3], torque[3];                          /* what the solver would sum this tick (gravity included) */
    int contacts, traces, points;
} vehicle_probe_t;
int vehicle_probe(const vehicle_defs_t *defs, const vehicle_t *v, const vehicle_world_t *world, vehicle_probe_t *out);
/* World position of a mass point of a vehicle at its current pose. */
void vehicle_point_world(const vehicle_defs_t *defs, const vehicle_t *v, int point, float out[3]);


/* ---- driver mode (P-B4, docs/archive/feature/VEHICLES.md "Driver mode") ----
 * OpenCE: game/players.c player_examine_nearby_vehicle, player_set_action_result, player_handle_action; units/units.c unit_find_nearby_seat,
 * unit_get_seat_entrance_point, unit_can_enter_seat, unit_enter_seat, unit_try_and_exit_seat, unit_exit_seat_end, unit_get_camera_position;
 * camera/following_camera.c following_camera_update, camera_track_splut; camera/observer.c observer_postcheck; math/real_math.h
 * uniform_cubic_spline(_vector3d). */

/* player_action_result (game/players.h), in the OpenCE order: player_set_action_result lets the HIGHER value win. */
enum { VEH_ACT_RELOAD, VEH_ACT_PICKUP_POWERUP, VEH_ACT_PICKUP_WEAPON, VEH_ACT_EXIT_VEHICLE, VEH_ACT_SWAP_GRENADES, VEH_ACT_SWAP_POWERUP, VEH_ACT_SWAP_WEAPON,
       VEH_ACT_ADD_WEAPON, VEH_ACT_ENTER_VEHICLE, VEH_ACT_EVICT_VEHICLE, VEH_ACT_TOUCH_DEVICE, VEH_ACT_FLIP_VEHICLE };
typedef struct { int result, object, seat; float distance; } vehicle_action_t;   /* the player's current proposal; distance = player to object, for the tie rule */
void vehicle_action_reset(vehicle_action_t *a);
/* player_set_action_result: flip always wins; an equal result wins when it is nearer; a higher result wins. Returns 1 when it took the proposal. */
int vehicle_action_offer(vehicle_action_t *a, int result, int object, int seat, float distance);

/* The model-frame point `local` in the world (model origin = com - F * center_of_mass, vehicle_node_pose). */
void vehicle_model_to_world(const vehicle_defs_t *defs, const vehicle_t *v, const float local[3], float out[3]);
/* The same transform as a 3x4 row major matrix (world = m * (x y z 1)): columns forward, left, up, then the model origin. */
void vehicle_model_matrix(const vehicle_defs_t *defs, const vehicle_t *v, float m[12]);
/* unit_get_seat_entrance_point: entry = seat marker * (enter animation root, baked as enter_offset), exit = the seat marker. Both in the world.
 * Returns 0 for a seat the Chief cannot enter (DCVH_SEAT_NOT_ENTERABLE, no marker). */
int vehicle_seat_points(const vehicle_defs_t *defs, const vehicle_t *v, int seat, const vehicle_marker_t *marker, float entry[3], float seat_pos[3]);

/* unit_nearby_seat_result */
enum { VEHICLE_SEAT_NONE = 0, VEHICLE_SEAT_OCCUPIED = 1, VEHICLE_SEAT_AVAILABLE = 2 };
#define VEHICLE_ENTER_DISTANCE 1.0f        /* units.c unit_find_nearby_seat: min(entry, seat) distance to the unit's bounding sphere centre must be below this */
#define VEHICLE_ENTER_FAR_SCALE 1.5f       /* a non-driver seat after a driver seat is measured 1.5 times as far */
#define VEHICLE_FLIP_MIN_UP_Z 0.70710678f  /* cos(pi/2 - minimum_vehicle_flipping_angle); matg player control block of a30: 45 degrees */
#define VEHICLE_EXAMINE_SPEED2 0.01f       /* wu^2/tick^2: the player's and the vehicle's (rad/tick) squared speed must be below this */
/* 9c P1: what the level knows about the units aboard, for the player who looks at a seat (the port's vehicle table has no teams).
 * evictable: bit s = seat s holds an AI actor that ai/ai.c:876 ai_try_vehicle_eviction(occupant, player, FALSE) accepts (the entrant is a player and NOT an enemy of the actor's team).
 * enemy_aboard: a unit of a team hostile to the player rides this vehicle: units.c:2993 unit_can_enter_seat is FALSE for a player at every seat (the occupant of a seat is still
 * reported, so a friendly rider's seat can still be evicted). NULL = nobody evictable, no enemy aboard.
 * refused (multiplayer only, #577): seat flags (DCVH_SEAT_DRIVER / DCVH_SEAT_GUNNER) of the seats this entrant may not take; a Halo 2 flag or ball carrier (Halo 2 function_c92c0). */
typedef struct { uint32_t evictable; uint8_t enemy_aboard, refused; } vehicle_entrant_t;
/* units.c:2993 unit_can_enter_seat for the player plus the eviction test of unit_find_nearby_seat (units.c:5232-5252), for one seat of the type, without the reach test:
 * VEHICLE_SEAT_AVAILABLE (the seat may be entered now), VEHICLE_SEAT_OCCUPIED (taken by an evictable AI rider), VEHICLE_SEAT_NONE. */
int vehicle_seat_state(const vehicle_defs_t *defs, const vehicle_t *v, int seat, const vehicle_entrant_t *entrant);
/* unit_find_nearby_seat for the player. markers: one per seat of the vehicle's type (seat index within the type). `centre` is the player's bounding
 * sphere centre. Returns VEHICLE_SEAT_NONE / OCCUPIED / AVAILABLE and the seat (index within the type) and its distance. An occupied seat is offered only
 * when its occupant is an AI actor that ai_try_vehicle_eviction accepts (entrant->evictable; 9c P1), any seat, the driver's too; a player or script occupant
 * that is no actor (a cargo vehicle, a reserved squad unit that is not resident) is never offered. vehicle_find_seat is the NULL entrant. */
int vehicle_find_seat(const vehicle_defs_t *defs, const vehicle_t *v, const vehicle_marker_t markers[], const float centre[3], int *seat, float *distance);
int vehicle_find_seat_for(const vehicle_defs_t *defs, const vehicle_t *v, const vehicle_marker_t markers[], const float centre[3], const vehicle_entrant_t *entrant,
                          int *seat, float *distance);
/* player_examine_nearby_vehicle: a live, enterable vehicle that is upright, not turning fast, with a player who is nearly still, and a seat in
 * reach becomes an ENTER_VEHICLE offer, or EVICT_VEHICLE for an occupied seat (players.c :4117-4155, through vehicle_action_offer). A tipped vehicle is
 * the FLIP_VEHICLE offer. Returns 1 when the offer was taken. vehicle_examine_player is the NULL entrant. */
int vehicle_examine_player(const vehicle_defs_t *defs, const vehicle_t *v, int object, const vehicle_marker_t markers[], const float centre[3],
                           float player_speed2, vehicle_action_t *action);
int vehicle_examine_player_for(const vehicle_defs_t *defs, const vehicle_t *v, int object, const vehicle_marker_t markers[], const float centre[3],
                               float player_speed2, const vehicle_entrant_t *entrant, vehicle_action_t *action);
/* players.c:1961 ai_try_vehicle_eviction(occupant, player, TRUE): the AI rider of `seat` gets the eviction stimulus (vehicle_t.evict). Returns 0 when the seat holds no actor. */
int vehicle_evict_request(vehicles_t *vs, int vi, int seat);
/* 9c P1, rider_ejection (units/bipeds.c:537, an hs global, TRUE by default; no map script sets it) in biped_update (:4252-4256): every biped seated in a vehicle whose up.k < 0 and
 * that is on the ground (_object_on_ground_bit, physics.c:1653: a mass point on the ground, the port's ground_points) leaves at once (unit_exit_seat_end, no exit clip). */
int vehicle_ejects_riders(const vehicle_t *v);
/* actor_action_handle_vehicle_exit (ai/actions.c:4185) is the level's (it knows the props); this is its bookkeeping: the unit `spawn` left vehicle vi, it ignores it for
 * VEHICLE_IGNORE_TICKS (:4232). vehicle_ignored: actor_action_allowed_to_enter_vehicle (:3771), 1 while that window runs. */
void vehicle_ignore_set(vehicles_t *vs, unsigned spawn, int vi);
void vehicle_exit_note(vehicles_t *vs, unsigned spawn, int vi);                    /* a unit left vehicle vi now: 90 ticks of grace from its run-over damage (physics.c:1136-1139) */
int vehicle_exit_graced(const vehicles_t *vs, unsigned spawn, int vi);              /* 1 inside that grace for vehicle vi (the same vehicle, by serial) */
void vehicle_exit_expire(vehicles_t *vs);                                                     /* frees the rows whose window ended (vehicles_update_budget, every tick) */
int vehicle_ignored(const vehicles_t *vs, unsigned spawn, int vi);
/* CE fidelity G / V2 un-flip (game/players.c :4161-4168 the FLIP_VEHICLE offer, :1962-1991 the action, units/vehicles.c :2500-2561 the upending torque):
 * a vehicle that is not upright (up.z <= VEHICLE_FLIP_MIN_UP_Z), not upending, not dead and has no driver is offered to the player whose bounding sphere
 * touches its own (objects_in_sphere of the player's bounding sphere: the cyborg's radius 0.45, matg player unit of every map). vehicle_flip sets the
 * upending bit and the approach type (players.c `approach_type` is vehicle_datum `upending_type`: both byte 5 of the vehicle part, vehicle_datum.h :28
 * / players.c :380), records the last vehicle exit (unit.last_vehicle_index, game_time_at_last_vehicle_exit) and wakes it; vehicle_tick then spins it
 * for up to 30 ticks while up.z <= 0.9 at the type's flip_min .. flip_max (`minimum` / `maximum flipping angular velocity`). Dreamcast: only the
 * simulated types (the Warthog) take the offer: a kinematic ship has no physics to roll. Returns 1 when the flip began. */
#define VEHICLE_PLAYER_BOUNDING_RADIUS 0.45f
int vehicle_flip(vehicles_t *vs, const vehicle_defs_t *defs, int vi, const float player_origin[3]);

/* CE fidelity G / V2 run-over: physics/physics.c :1298 physics_compute_unit_collisions (every vehicle whose physics runs looks for bipeds in its bounding
 * sphere) and :1059 physics_compute_biped_collision (the biped's physics pill against the vehicle's collision model; on contact the biped is accelerated
 * by 0.5 (normalize(normalize(biped - vehicle centre) + 0.8 up) * max(|v|, 0.1) + v) and moved 2x that, then damaged by matg `vehicle collision damage`
 * unless it left this vehicle less than 90 ticks ago or the vehicle is slow: |v| <= 1/15 wu/tick and |v - biped v|^2 <= 1/900). Portable part: the
 * contact and the numbers; the level moves and damages the units. DREAMCAST ADAPTATION: the collision model is the coll's pathfinding spheres (the hull
 * spheres of DCVH v2, phase F): contact = the pill (base .. base + height up, grown by width) touches a sphere; collision_fix_pill is the level's mover. */
#define VEHICLE_RUNOVER_SLOW 0.06666667f      /* physics.c :1145 vehicle_speed > 1/15 wu/tick */
#define VEHICLE_RUNOVER_RELATIVE2 0.0011111111f   /* physics.c :1149 the relative speed squared */
#define VEHICLE_RUNOVER_GRACE 90               /* physics.c :1143 ticks after leaving that vehicle */
typedef struct {
    float accel[3];                            /* the biped's new velocity part (biped_accelerate), wu/tick */
    float move[3];                             /* base += accel * 2 (the pill is moved there, collision_fix_pill) */
    uint8_t damage;                            /* 1: cause the vehicle collision damage (the speed rule; the caller adds the 90 tick grace) */
} vehicle_runover_t;
/* 1 when vehicle vi (created, vehicle_runs_over, moving: not at rest, no parent) is in contact with the pill; base = the pill's bottom centre (feet + width). */
int vehicle_runover(const vehicles_t *vs, const vehicle_defs_t *defs, int vi, const float base[3], float height, float width, const float biped_vel[3],
                    vehicle_runover_t *out);

/* the seat state machine of the player (units.c unit_enter_seat, unit_try_and_exit_seat, unit_exit_seat_end) */
enum { VEHICLE_PHASE_SEATED = 0, VEHICLE_PHASE_ENTERING = 1, VEHICLE_PHASE_EXITING = 2, VEHICLE_PHASE_EXIT_DONE = 3 };
/* the seat (index within the type) the player occupies, -1 when not in this vehicle */
int vehicle_player_seat(const vehicle_t *v);
/* unit_enter_seat for the player: rider[seat] = 1, the driver / gunner slot for those seats, the enter clip runs for `enter_ticks` (the player drives
 * from the first tick: units.c unit_update copies a PLAYER driver's control even while the entering state runs). Returns 0 when refused (bad vehicle,
 * a seat the Chief cannot enter, a taken seat or driver slot, the player already seated). Wakes the vehicle. */
int vehicle_enter(vehicles_t *vs, const vehicle_defs_t *defs, int vi, int seat, int enter_ticks);
/* unit_try_and_exit_seat for a biped: only when the unit is not busy (not entering or exiting), then the exit clip runs for `exit_ticks`.
 * The player keeps the controls until it ends. Returns 1 when the exit began. A zero tick exit is VEHICLE_PHASE_EXIT_DONE at once. */
int vehicle_exit_request(vehicles_t *vs, int vi, int exit_ticks);
/* unit_exit_seat_end: the player leaves now (the end of the exit clip, death, a teleport). Clears the seat and the driver / gunner slots and records
 * last_exit_vehicle / last_exit_tick. */
void vehicle_exit_finish(vehicles_t *vs, int vi);

/* Where the Chief lands. `fit` is the caller's body test: it gets a world point near the seat and returns 1 with the feet position on the floor under
 * it when the body fits there. Candidates in order: hint (the exit clip's last root offset in the seat marker frame, NULL for none), the left of the
 * seat, the right, above it, then (hull set) left and right beside the bounding sphere, then the seat itself. The lateral candidates lie beyond the seat's
 * side of the vehicle by the body radius; a vehicle with a solid hull (VEHICLES B: Pelican, c_dropship, Banshee) also needs the fit to refuse a spot
 * inside it (level.c vehicle_exit_fit). Returns 0 when nothing fits. */
typedef struct {
    int (*fit)(void *ctx, const float point[3], float feet[3]);
    void *ctx;
    float radius;                      /* the body's radius */
    int hull;                          /* VEHICLES B: 1 when the vehicle's hull is solid (vehcoll.pak parts): two more candidates beside its bounding sphere, before the seat */
} vehicle_body_t;
int vehicle_exit_position(const vehicle_defs_t *defs, const vehicle_t *v, int seat, const vehicle_marker_t *marker, const float hint[3], const vehicle_body_t *body,
                          float out[3]);

/* unit_exit_seat_end's speed, wu/s: objects.c:2205-2206 object_detach takes the vehicle's velocity; units.c:10450-10463 adds the exit clip's root step of its last frame, turned by the seated unit's frame.
 * root_step: that step in the seat marker's frame, wu/tick, NULL when no clip played. */
void vehicle_exit_velocity(const vehicle_defs_t *defs, const vehicle_t *v, const vehicle_marker_t *marker, const float root_step[3], float out[3]);

/* The following camera. camera_track_splut: pitch -> the camera track's offset (uniform_cubic_spline_vector3d over a window of four control
 * points, evaluated here as the cubic Hermite segment of the same interpolating cubic, so it uses shz_vec3_cubic_hermite). track < 0 or out of range: zero. */
void vehicle_camera_offset(const vehicle_defs_t *defs, int track, float pitch, float out[3]);
typedef struct { float focus[3], distance, forward[3], position[3]; } vehicle_cam_t;
/* following_camera_update + observer_postcheck for a vehicle seat: yaw / pitch are the player's facing, `cam_marker` the seat's camera marker (NULL or
 * !ok: the vehicle's centre of mass, units.c unit_get_camera_position). The camera sits at the track offset turned by the facing's heading, looking along
 * the facing. world (may be NULL) pulls the distance in along one trace of radius VEHICLE_CAMERA_RADIUS (observer_check_penetration, reduced: see
 * docs/archive/feature/VEHICLES.md). */
#define VEHICLE_CAMERA_RADIUS 0.1f
#define VEHICLE_CAMERA_SAFE 0.02f          /* observer_check_penetration's safe_distance */
void vehicle_camera(const vehicle_defs_t *defs, const vehicle_t *v, int seat, const vehicle_marker_t *cam_marker, float yaw, float pitch,
                    const vehicle_world_t *world, vehicle_cam_t *out);
/* The same camera in the two halves OpenCE has, so the observer smoothing (chasecam.h) can sit between them. vehicle_camera_command =
 * following_camera_update's command (the focus base: COM or the seat's camera marker; the track offset; the distance max(depth, 0.6); the vehicle's
 * velocity). vehicle_camera_place = observer_postcheck for a (smoothed) focus, offset and distance: the offset turned by the facing's heading, one
 * penetration trace when the distance is not 0, the camera backed off along the facing. vehicle_camera is the two in a row (no smoothing). */
void vehicle_camera_command(const vehicle_defs_t *defs, const vehicle_t *v, int seat, const vehicle_marker_t *cam_marker, float pitch, chasecam_cmd_t *out);
void vehicle_camera_place(const float focus[3], const float offset[3], float distance, float yaw, float pitch, const vehicle_world_t *world, vehicle_cam_t *out);

/* ---- scripted ships and cargo (P-C2, docs/archive/feature/VEHICLES.md "Pelican") ----
 * OpenCE: cutscene/recorded_animations.c recorded_animation_play_internal, recorded_animations_update (the end of a thread: hs_object_destroy or vehicle_hover(TRUE)),
 * recorded_animation_time; hs/hs_library_external.c vehicle_hover; units/vehicles.c update_human_plane_physics (flag 1 hover), vehicle_update (:2465, a parented
 * vehicle skips its physics); units/units.c unit_scripting_enter_vehicle, unit_enter_seat (object_attach_to_marker), unit_exit_seat_end. */
enum { VEH_PATH_NONE = 0, VEH_PATH_PLAY = 1 };           /* a ship that holds its pose after the end of a path is VEH_F_HOVER with no path (OpenCE: vehicle flag 1) */
enum { VEH_REC_HOVER = 0, VEH_REC_DELETE = 1, VEH_REC_PILOT_DIES = 2 };   /* 2 (P-C4): a Banshee flight of a command list that ends with `die`: the path ends, the pilot dies, the ship falls */
/* P-C4 (docs/archive/feature/VEHICLES.md "Banshees"): the pilot of an AI flown fighter. vehicle_ride_load seats him in the driver seat (the only seat; driver and gunner flags in the tag) of a
 * fighter type; when he leaves the seat (dead, erased, unloaded) the ship has no power: its path stops and kinematic_pass drops it ballistically (global_gravity, the velocity it had,
 * one sphere sweep per tick until it touches the world, then it rests). OpenCE: a vehicle with no driver has seat_power 0, so update_alien_fighter_physics_new gives it no antigrav
 * force; the port has no mass points for it (no tumble, no bounce, no crash damage). */
enum { VEH_PILOT_NONE = 0, VEH_PILOT_SEATED = 1, VEH_PILOT_LOST = 2 };
#define VEHICLE_WRECK_FLOOR_NZ 0.7f   /* a wreck rests on a surface whose normal is at least this upright (about 45 degrees), else it slides on */
#define VEHICLE_WRECK_RADIUS 0.6f   /* the sphere swept by a falling wreck: the centre of mass of the Banshee stands 0.6 wu above its hull's lowest point */
/* The slot of the next vehicle whose flight ended with the pilot's death, -1 none (the level kills the actor in the driver seat; the ship is already falling). */
int vehicle_pop_pilot_kill(vehicles_t *vs);
/* 53 VF1: the next vehicle slot whose body was depleted since the last call, -1 none (the level kills its riders). OpenCE damage.c:583-601: object_deplete_body kills every seated biped
 * of a vehicle (unit_kill; a player too unless deathless), not only a fighter's pilot. */
int vehicle_pop_rider_kill(vehicles_t *vs);
/* Who sits in vehicle `v`: the actor slots of the driver, the gunner and the actor riders (deduplicated, at most VEHICLE_MAX_SEATS + 2) in `actors`, returns their count;
 * *player = 1 when the player sits in it (driver, gunner or rider). A reserved (not resident) rider is not an actor slot and is skipped. */
int vehicle_seated(const vehicle_t *v, int actors[VEHICLE_MAX_SEATS + 2], int *player);
/* One-shot vehicle sounds (vehicles.c update_suspension / create_crashing_effects): kind VEHICLE_SOUND_*, scale 0..1 the impulse scale. Cosmetic, not
 * checkpointed; drained by the level each frame (1 while an event was popped). */
enum { VEHICLE_SOUND_SUSPENSION = 0, VEHICLE_SOUND_CRASH = 1 };
typedef struct { int16_t vehicle; uint8_t kind, pad; float scale; } vehicle_sound_event_t;
int vehicle_pop_sound_event(vehicle_sound_event_t *out);
void vehicle_sound_events_clear(void);

/* Slip events (vehicles.c create_slipping_effects): a mass point on the ground slipping faster than 0.03 wu/tick. event 9 / 10 (the point's
 * `metallic` flag), material the ground material, pos the contact point, forward the effect's forward (not unit), scale 0..1. Cosmetic: the
 * level drains them each frame into src/matfx.c; 4 ticks x the awake vehicles x 9 points fit, the rest of a tick is dropped. */
#define VEHICLE_SLIP_RING (VEHICLE_MAX_STEPS * VEHICLE_MAX_AWAKE * 9)
typedef struct { int16_t vehicle; uint8_t event, material; float pos[3], forward[3], scale; } vehicle_slip_event_t;
int vehicle_pop_slip_event(vehicle_slip_event_t *out);
void vehicle_slip_events_clear(void);
/* Validate a vehpaths.bin blob (4 byte aligned, owned by the caller) against the already loaded defs and fill the path fields.  0 or a VEHICLE_LOAD_* code. */
int vehicle_paths_load(vehicle_defs_t *defs, const void *blob, size_t size);
/* Row index of the path of (scenario object name, recording), -1 none. */
int vehicle_path_find(const vehicle_defs_t *defs, int name_index, int recording);
/* 1 when the palette type is moved by baked paths (defs->kinematic_mask). */
int vehicle_type_kinematic(const vehicle_defs_t *defs, unsigned type);
/* The ticks of a path row, and where it starts (the object position after its first tick, before any translation). */
int vehicle_path_ticks(const vehicle_defs_t *defs, int row);
int vehicle_path_start(const vehicle_defs_t *defs, int row, float out[3]);
/* recording_play_and_hover / _and_delete: starts the path of this vehicle's scenario object `name_index` and `recording` at tick 0 (it ends the hold; the first tick applies
 * pose(0)).  Returns the recording's length in ticks, 0 when there is no such vehicle or path (nothing starts). */
int vehicle_record_play(vehicles_t *vs, const vehicle_defs_t *defs, int vi, int recording, int mode);
void vehicle_record_head_start(vehicles_t *vs, const vehicle_defs_t *defs, int vi, int ticks);   /* the path from `ticks` in (a recording a cinematic's wake started) */
/* vehicle_hover: flag 1 of the vehicle datum.  A held ship keeps its pose (a path that is playing counts its ticks but does not move it). */
void vehicle_set_hover(vehicles_t *vs, int vi, int on);
/* recorded_animation_time: ticks left of the playing recording, 0 when none (or no vehicle). */
int vehicle_recording_time(const vehicles_t *vs, const vehicle_defs_t *defs, int vi);
/* The placement of the next ship whose recording_play_and_delete ended since the last call, -1 none. */
int vehicle_pop_gone(vehicles_t *vs);
/* unit_scripting_enter_vehicle of a vehicle into a carrier's seat: the first seat with this label hash that is not filled becomes the cargo seat, the cargo is parented
 * (it follows the seat marker and skips its physics).  Returns the seat, -1 when refused (a dead slot, the same slot, a loop, no free seat). */
int vehicle_cargo_load(vehicles_t *vs, const vehicle_defs_t *defs, int carrier, int cargo, unsigned label_hash);
/* unit_exit_seat_end of a cargo vehicle: parent cleared, the seat freed, the vehicle woken where it hangs. */
void vehicle_cargo_unload(vehicles_t *vs, int cargo);

/* ---- script ops and gameplay flow (P-B5, docs/archive/feature/VEHICLES.md "Scripts") ----
 * OpenCE: units/units.c unit_scripting_vehicle_test_seat_list, unit_scripting_enter_vehicle, unit_scripting_exit_vehicle, unit_scripting_unit_riders,
 * unit_set_enterable_by_player, unit_seat_filled, unit_enter_seat, unit_exit_seat_end; hs/hs_library_external.c hs_object_teleport / hs_object_orient,
 * hs_trigger_volume_test_objects; units/vehicles.c vehicle_moving_near_any_player; game/game.c game_safe_to_save. */
/* The label hash of a seat row (campaign.h campaign_label_hash over the seat's label): how the package names a seat. */
unsigned vehicle_seat_hash(const dcvh_seat_t *row);
/* unit_scripting_vehicle_test_seat_list over the players list: some seat whose label equals the text (the hash of it) holds the player. Exact label, not a
 * substring ("driver" does not match "w-driver"); only vehicle_unload and vehicle_load_magic use the substring rule (phase C). */
int vehicle_test_seat_list_players(const vehicle_defs_t *defs, const vehicle_t *v, unsigned label_hash);
/* unit_scripting_enter_vehicle's seat choice: the first seat, in the tag's order, whose label hash is `label_hash`, that is not filled (no rider, and the driver /
 * gunner slot free) and that the unit may use (the player: not a seat the Chief has no enter clip for; an actor: any seat, DC adaptation: the baker only knows
 * the Chief's graph). -1 when there is none. */
int vehicle_script_seat(const vehicle_defs_t *defs, const vehicle_t *v, unsigned label_hash, int for_player);
/* unit_enter_seat for an actor (GP_AI_SEATED, level.c): rider[seat] = 2, the driver / gunner slot is the actor slot + 1, the vehicle wakes. Returns 0 when refused. */
int vehicle_enter_actor(vehicles_t *vs, const vehicle_defs_t *defs, int vi, int seat, int actor_slot);
/* the seat an actor slot occupies in this vehicle, -1 none */
int vehicle_actor_seat(const vehicle_t *v, int actor_slot);
/* unit_exit_seat_end for the actor in `seat` (the player: vehicle_exit_finish) */
void vehicle_exit_actor(vehicles_t *vs, int vi, int seat);
/* units seated in the vehicle (unit_scripting_unit_riders lists the children that have a seat) */
int vehicle_rider_count(const vehicle_t *v);

/* ---- squads in a dropship (P-C3, docs/archive/feature/VEHICLES.md "Dropships and riders") ----
 * OpenCE: units/units.c vehicle_scripting_find_available_seats, vehicle_scripting_load_magic (the units of the object list, in list order, take the first free seat of the
 * substring match), vehicle_scripting_unload (every unit parented to the vehicle whose seat label contains the substring: unit_try_and_exit_seat), unit_enter_seat,
 * unit_exit_seat_end.  A seat mask (bit n = the n'th seat of the type) is the compiled form of the substring (the compiler knows the labels).  The squads are encounter
 * units that may not be resident (the level keeps 32 actors): a ride is reserved by SPAWN id and bound to an actor slot while the unit is resident. */
typedef struct { int8_t seat; int16_t spawn; int16_t slot; } vehicle_unloaded_t;   /* spawn -1: a seated actor that is no squad unit; slot -1: not bound to an actor */
/* vehicle_scripting_load_magic: the spawns, in order, take the free seats of the mask in tag order (a seat that is filled, or a driver / gunner seat, is not available: the port
 * binds only passengers).  A spawn that already rides leaves its seat first (unit_exit_seat_end).  Returns the number seated; the rest stay where they are. */
int vehicle_ride_load(vehicles_t *vs, const vehicle_defs_t *defs, int vi, unsigned mask, const uint16_t *spawns, int count);
/* Dreamcast adaptation (docs/archive/feature/VEHICLES.md "Squads larger than the seats"): the units of a vehicle_ride_load list that hold NO seat of any vehicle, when the carrier is a kinematic ship that
 * flies squads (a dropship or a Pelican, not a fighter's pilot seat). OpenCE leaves such a unit where ai_place put it and units.c / physics let it fall to the ground and fight; the port
 * has no gravity for actors (level.c actor_move snaps 0.4 wu), so one that starts in the air of the ship's start would stay there alive and out of reach for ever. The level erases
 * these (campaign_erase_spawn). Writes up to `max` spawn ids to `out`, returns the count. */
int vehicle_ride_overflow(const vehicles_t *vs, const vehicle_defs_t *defs, int vi, const uint16_t *spawns, int count, uint16_t *out, int max);
/* Called every frame by the level: the actor slot of a reserved spawn (>= 0), -1 when the unit is not resident yet, -2 when it is gone (dead, erased): that seat is freed. */
typedef int (*vehicle_ride_slot_fn)(void *user, unsigned spawn);
void vehicle_ride_bind(vehicles_t *vs, vehicle_ride_slot_fn slot_of, void *user);
/* vehicle_scripting_unload: the seats of the mask, in tag order, are emptied; every one that held an actor (a squad unit, bound or not) is reported. Returns the count. */
int vehicle_ride_unload(vehicles_t *vs, int vi, unsigned mask, vehicle_unloaded_t *out, int max);
/* The spawn ids that hold a reserved seat (the level keeps those units resident). Returns the count written. */
int vehicle_ride_spawns(const vehicles_t *vs, uint16_t *out, int max);

/* ---- marines boarding (work item E, docs/archive/feature/VEHICLES.md "Marines boarding") ----
 * OpenCE: ai/ai_script.c ai_scripting_go_to_vehicle(_internal :4500, _override) and ai_scripting_going_to_vehicle :2078, ai/actions.c actor_action_try_to_enter_vehicle :3713,
 * ai/action_vehicle.c (action_vehicle_setup_specific :707, action_vehicle_perform :775, action_vehicle_evaluate_seat :261, action_vehicle_desirable :211),
 * units/units.c vehicle_scripting_find_available_seats :5252, unit_enter_seat.  A unit that is ordered walks (src/ai.c steer, AI_U_BOARD) to the floor under its seat, and
 * takes the seat when it is within VEHICLE_BOARD_RANGE of the seat marker.  DC departures (docs/archive/feature/VEHICLES.md): no facing test and no enter clip (the marines' seat clips are not
 * baked): the unit appears in the seat; the walk ends after VEHICLE_BOARD_MAX_TICKS at the latest. */
#define VEHICLE_BOARD_RANGE 0.7f                        /* action_vehicle_evaluate_seat: within_range = distance_to_seat < 0.7 (2D, to the seat marker here) */
#define VEHICLE_BOARD_STUCK_WINDOW 150                  /* action_vehicle_perform: the stuck check runs every 150 ticks ... */
#define VEHICLE_BOARD_STUCK_DISTANCE2 25.0f             /* ... and counts when the unit moved less than 5 wu (distance squared < 25) */
#define VEHICLE_BOARD_STUCK_LIMIT 8                     /* ... 8 counts end the walk (vehicle_entry_failed) */
#define VEHICLE_BOARD_FAILURE_LIMIT 50                  /* pathfinding_failures above this end the walk (impromptu: 5) */
#define VEHICLE_BOARD_MAX_TICKS 3600                    /* DC backstop, not OpenCE: a walk that has not ended in two minutes ends (no script may wait for ever on a port path that circles) */
#define VEHICLE_BOARD_DEST_SLACK 0.4f                   /* DC: the walk destination follows a moving seat marker only when it drifted this far (wu); 0.4 + the 0.15 wu arrival stays inside VEHICLE_BOARD_RANGE */
#define VEHICLE_BOARD_FLOOR_DROP 12.0f                  /* DC adaptation: how far under the seat marker the floor is looked for (OpenCE's entry points are on the floor already: action_vehicle_find_destination traces 4 wu) */
typedef struct { uint16_t spawn; float dist2; } vehicle_board_cand_t;   /* a living, placed unit of the ai reference: its spawn id and its squared distance to the vehicle origin (ai_script.c :4543) */
/* ai_go_to_vehicle / ai_go_to_vehicle_override: the units, nearest first and those already going to a vehicle last (:4491), take the seats of `mask` (bit n = the n'th seat of the
 * type whose lower case label holds the script's text, the compiler resolves it) that nobody holds and nobody walks to, one seat each, in tag order.  Without `override` the loop
 * stops at the first unit that is already going (:4560).  A unit that sits in a vehicle is skipped (action_vehicle_setup_specific needs vehicle_index NONE), a vehicle that lies on
 * its side (up.k < 0.5) takes nobody (action_vehicle_desirable).  Returns the number of units sent. */
int vehicle_board_order(vehicles_t *vs, const vehicle_defs_t *defs, int vi, unsigned mask, const vehicle_board_cand_t *cands, int count, int override);
/* the row of a unit that walks to a seat, -1 none */
int vehicle_board_find(const vehicles_t *vs, unsigned spawn);
/* ai_going_to_vehicle: the units whose action is the vehicle action with this vehicle (:2089), -1 vi counts none */
int vehicle_board_count(const vehicles_t *vs, int vi);
/* where the unit walks to (the floor under its seat); 0 when it does not walk or has no spot yet */
int vehicle_board_dest(const vehicles_t *vs, unsigned spawn, float out[3]);
/* the spawn ids that walk (the level keeps those units resident like the seated ones) */
int vehicle_board_spawns(const vehicles_t *vs, uint16_t *out, int max);
/* the order ends without the seat (the unit died, was erased, was given another order) */
void vehicle_board_cancel(vehicles_t *vs, unsigned spawn);
/* The level's answers about a walking unit. actor: 1 the unit is resident and alive (pos = its feet), 0 it is not resident (the walk waits), -1 it is gone. floor: the floor point under a
 * world point (the unit's feet height), 1 found. done: the row ended, seated 1 when the unit took the seat (it is now a reserved rider: vehicle_ride_bind), 0 when the walk failed. */
typedef struct {
    int (*actor)(void *user, unsigned spawn, float pos[3]);
    int (*floor)(void *user, const float point[3], float out[3]);
    void (*done)(void *user, unsigned spawn, int seated);
} vehicle_board_ops_t;
/* action_vehicle_perform for every row, one 30 Hz tick */
void vehicle_board_step(vehicles_t *vs, const vehicle_defs_t *defs, const vehicle_board_ops_t *ops, void *user);
/* unit_scripting_enter_vehicle of a unit that is named by its spawn (the gunner): the first free seat whose label hash matches is reserved for the spawn at once (bound to an actor
 * slot by vehicle_ride_bind while the unit is resident).  Returns the seat, -1 when none is free. A spawn that rides leaves its seat first. */
int vehicle_ride_reserve(vehicles_t *vs, const vehicle_defs_t *defs, int vi, unsigned label_hash, unsigned spawn);
/* object_delete of a vehicle deletes its children (objects.c object_delete_recursive): the riders are queued for the level (vehicle_pop_lost) and the vehicle is destroyed; the
 * rows that walk to it end.  Returns the riders queued. */
int vehicle_delete(vehicles_t *vs, int vi);
/* The next unit that rode a deleted vehicle (out->spawn / out->slot hold id + 1, 0 none), 0 when the queue is empty. */
int vehicle_pop_lost(vehicles_t *vs, vehicle_lost_t *out);

/* ---- 9c P3: ai_vehicle_enterable_*, ai_vehicle_encounter and the impromptu entry (docs/archive/feature/VEHICLES.md "AI boarding vehicles on their own (9c P3)") ----
 * OpenCE: ai/ai_script.c ai_scripting_find_vehicle_enterable :1733 (a new slot: radius 8, no masks), _vehicle_enterable_distance :1774 (radius =), _team :1797 (team bit |=),
 * _actor_type :1821 (type bit |=), _actors :1845 (one more ai index, 6 at most), _disable :1889 (the slot goes, the last one takes its place); "the default state for newly placed
 * vehicles" is no slot at all. A placement < 0 or past the table is ignored (hs NONE). */
void vehicle_enterable_distance(vehicles_t *vs, int placement, float radius);
void vehicle_enterable_faction(vehicles_t *vs, int placement, int faction);   /* a port faction 0..5 (GP_NEUTRAL .. GP_UNUSED6), or < 0: a team with no port faction (VEHICLE_ENTERABLE_NONE_FACTION) */
void vehicle_enterable_kind(vehicles_t *vs, int placement, int kind);         /* a port kind 0..10 (GP_CREW .. GP_MONITOR), or < 0: an actor type with no port kind (VEHICLE_ENTERABLE_NONE_KIND) */
void vehicle_enterable_actors(vehicles_t *vs, int placement, uint32_t ref);
void vehicle_enterable_disable(vehicles_t *vs, int placement);
const vehicle_enterable_t *vehicle_enterable_find(const vehicles_t *vs, int placement);   /* the slot of a placement, NULL none */
/* ai_scripting_vehicle_encounter :3063: the placement's fake encounter / squad (the caller resolved the reference: encounter < 0 = NONE, which clears it). Returns the PREVIOUS
 * fake encounter (-1 none): the caller moves the riders of this vehicle that are in it into the new one (:3146-3164). */
int vehicle_fake_set(vehicles_t *vs, int placement, int encounter, int squad);
/* unit.fake_encounter_index of a placement: 1 and *encounter / *squad, 0 none */
int vehicle_fake_get(const vehicles_t *vs, int placement, unsigned *encounter, unsigned *squad);
/* actor.meta.stored_prevehicle_encounter: store (once) the encounter and squad a rider had before its vehicle's fake encounter took it (actors.c :1678-1689); 0 when the table is full */
int vehicle_migrated_store(vehicles_t *vs, unsigned spawn, unsigned encounter, unsigned squad);
/* the stored row of a spawn: 1 and its prevehicle encounter / squad, 0 none; _clear forgets it */
int vehicle_migrated_get(const vehicles_t *vs, unsigned spawn, unsigned *encounter, unsigned *squad);
void vehicle_migrated_clear(vehicles_t *vs, unsigned spawn);
/* whether a unit (by spawn) holds a seat of any vehicle, reserved or bound */
int vehicle_unit_rides(const vehicles_t *vs, unsigned spawn);

/* One actor asking actor_action_handle_vehicle_entry (ai/actions.c :3787) the enterable branch (:3875-3975). The level fills it from the resident actor. */
typedef struct {
    uint16_t spawn;                                     /* campaign spawn id */
    uint8_t kind, faction;                              /* GP_* kind and faction */
    uint16_t encounter;                                 /* actor->meta.encounter_index / squad_index / platoon_index now (migration included) */
    uint8_t squad, platoon;
    uint8_t prefers_passenger;                          /* actv _actor_variant_definition_prefer_passenger_seat_bit (actor_definitions.h :72) */
    uint8_t pad[3];
    float pos[3];                                       /* actor->input.position.body_position (the port's feet point); no facing: the port's boarding has no facing test */
} vehicle_ai_actor_t;
/* actor_action_allowed_to_enter_vehicle (:3771): NULL = always allowed; the level passes 9c P1's vehicle_ignored (emotions.vehicle_ignore_index / _time, the 180 ticks after an exit). */
typedef int (*vehicle_ignored_fn)(const vehicles_t *vs, unsigned spawn, int vi);
/* The best enterable vehicle for the actor (:3875-3975): its slot (or -1), and the attempt / continue distances (radius + 3 / + 6, or unlimited for an unlimited radius). The caller has
 * already applied the actor rules (helps players first, the 45 tick check, the 60 ticks of certain combat, not obeying a command list, not fleeing in panic). Slots in OpenCE order; a slot's
 * vehicle must exist (vehicle_try_and_get), be allowed (ignored NULL or 0), be nearer than the best so far and within its radius (squared, 3D, from the vehicle origin); team, actor type
 * and ai index filters as :3913-3966. */
int vehicle_impromptu_pick(const vehicles_t *vs, const vehicle_ai_actor_t *a, vehicle_ignored_fn ignored, float *attempt, float *cont);
/* action_vehicle_setup_impromptu (ai/action_vehicle.c :942) for that vehicle: action_vehicle_desirable (:211, not dead :224, origin within the continue distance, |v|^2 <= 1/3600 wu^2/tick^2,
 * up.k >= 0.5), action_vehicle_find_impromptu_seat (:643, the best action_vehicle_evaluate_seat weight :261: 10 / (d + 1), + 3.5 for a gunner seat, or for a non-gunner seat when the
 * variant prefers passenger seats; d = the 2D distance to the seat marker), then unit_has_animation_to_enter_seat of THAT seat only (the kind bit of dcvh_seat_t.ai_kinds): no second
 * choice. A seat that is filled (unit_seat_filled) or that another unit already walks to is not a candidate (DREAMCAST ADAPTATION: the port reserves a seat for one walker; OpenCE lets a
 * farther friendly walk to a seat a nearer one heads for and lets the first to arrive take it, :331-366). Returns the seat or -1. */
int vehicle_impromptu_seat(const vehicles_t *vs, const vehicle_defs_t *defs, int vi, const vehicle_ai_actor_t *a, float cont);
/* The walk of an impromptu entry: a board row (state_data->impromptu, attempt distance) the boarding step runs like ai_go_to_vehicle's, with the impromptu rules of action_vehicle_perform
 * (:775): the vehicle origin must stay within the ATTEMPT distance of the unit (desirable with already_attempting_entry TRUE reads attempt_start_distance, :234), more than 5 path
 * failures end it. Returns the row or -1 (the unit already walks or rides, the seat is taken, the table is full). */
int vehicle_board_impromptu(vehicles_t *vs, const vehicle_defs_t *defs, int vi, int seat, unsigned spawn, float attempt);
/* action_vehicle.c:326-360: a closer unit takes the seat; a farther impromptu walker's row ends on the next vehicle_board_step (its done callback). Call before vehicle_board_impromptu. */
void vehicle_board_yield(vehicles_t *vs, const vehicle_defs_t *defs, int vi, int seat, const float pos[3]);
/* actor->state.certain_combat_timer (actor_perception.c :1601-1608): +1 a tick while the slot's actor is engaged (combat_status >= certain; the port: a target perceived now), else 0 */
void vehicle_ai_certain_tick(vehicles_t *vs, int slot, int engaged);
int vehicle_ai_certain(const vehicles_t *vs, int slot);
#define VEHICLE_IMPROMPTU_PERIOD 46    /* actions.c :3813: a check is skipped while last_vehicle_check_time + 45 >= now, so one runs every 46 ticks */
#define VEHICLE_IMPROMPTU_COMBAT 60    /* actions.c :3875: certain_combat_timer < 60 returns */
#define VEHICLE_IMPROMPTU_FAILURES 5   /* action_vehicle.c :908: pathfinding failures of an impromptu walk */
#define VEHICLE_IMPROMPTU_STILL2 (1.0f / 3600.0f)   /* action_vehicle.c :244 */

/* unit_set_enterable_by_player */
void vehicle_set_enterable(vehicles_t *vs, int vi, int enterable);
/* hs_object_teleport -> hs_object_orient: the vehicle (a carried one is detached) is reset (velocities zero, not at rest) and set to the flag's position
 * (object.position is the centre of mass) and facing (the flag's yaw and pitch, upright). A seated player is NOT moved here (the level lets him out first). */
void vehicle_teleport(vehicles_t *vs, int vi, const float pos[3], float yaw, float pitch);
/* object.bounding_sphere_center: the type's bounding offset in the model frame, in the world */
void vehicle_bounding_centre(const vehicle_defs_t *defs, const vehicle_t *v, float out[3]);
/* vehicle_moving_near_any_player for ONE player who has no parent object: some vehicle's bounding sphere centre closer than 10 wu to `centre` (the player's
 * bounding sphere centre) with a speed of at least 1/30 wu per tick. A player seated in a vehicle never trips it: the caller does not ask then. */
#define VEHICLE_NEAR_SAVE_DISTANCE2 100.0f
#define VEHICLE_MOVING_SPEED2 (1.0f / 900.0f)
int vehicle_moving_near(const vehicles_t *vs, const vehicle_defs_t *defs, const float centre[3]);

/* ---- CE fidelity F (item 12): Banshee combat and damage (docs/archive/feature/VEHICLES.md "Banshee combat and damage") ----
 * OpenCE: objects/damage.c object_cause_damage :1430 (the damaged list of the object and its parents :1517-1543, children never in it), object_damage_body
 * :1158-1253 (only_hurt_while_occupied :1179, the inverse maximum :1193-1211, the material modifier :1222), :1338-1368 (destroyed threshold, object_deplete_body),
 * object_deplete_body :550-600 (dead bit, unit_kill of every seated biped), :1588-1630 (pass-through to the driver and player riders, not for area damage);
 * objects/objects.c :1843-1850 (an attached child has no cluster: objects_in_sphere never finds a rider), damage.c :2600-2615 (children_take_area_damage). */
/* A created, living vehicle whose type has a body (body_vitality > 0) and hull spheres. Scope of phase F: the Banshee (a30's only coll with a body); a vehicle
 * with body 0 (the campaign Warthog, the Pelican, the dropships) neither takes damage nor blocks shots in the port yet (phase G widens it). */
int vehicle_hittable(const vehicle_defs_t *defs, const vehicle_t *v);
/* The hull hit volume: the nearest hull sphere of a hittable vehicle on the segment from + dir * [0, max_dist] (dir a unit vector), each sphere grown by
 * `radius` (a projectile's collision radius). skip: a slot not tested (the shooter's own vehicle), -1 none. Returns the slot and *dist / normal (unit, away
 * from the struck sphere's centre), -1 for none. DREAMCAST ADAPTATION: OpenCE's collision_test_vector walks the coll BSP of every node (CPU); the port tests
 * the coll tag's own pathfinding spheres (11 on the Banshee), so a shot through a gap between them misses and the struck material is always the hull's. */
int vehicle_hull_ray(const vehicles_t *vs, const vehicle_defs_t *defs, const float from[3], const float dir[3], float max_dist, float radius, int skip,
                     float *dist, float normal[3]);
/* Distance from `point` to the nearest hull sphere surface of vehicle vi (0 inside one); -1 when it is not hittable. Area damage measures to it. */
float vehicle_hull_distance(const vehicles_t *vs, const vehicle_defs_t *defs, int vi, const float point[3]);
/* 1 when a driver sits in it: the player at the wheel, an AI driver, or the seated pilot of a fighter (units.c unit.driver_object_index, damage.c:1188). */
int vehicle_driven(const vehicle_t *v);
/* The actor slot of the AI driver (the bound pilot of a fighter, or an actor in the driver seat), -1 none: the pass-through target of damage.c:1628. */
int vehicle_driver_actor(const vehicle_t *v);
/* object_damage_body of a vehicle: the body loses `fraction` (the caller already divided by the difficulty scaled maximum and applied the material modifier,
 * damage.c:1220-1231). Below 0 it dies (object_deplete_body): VEH_F_DEAD, the pilot of a fighter is lost (the ship falls: fall_tick) and queued in pilot_kill
 * (the level kills him: unit_kill); a vehicle with body_destroyed_threshold < 0 below it is destroyed (vehicle_delete). Returns 1 when this call depleted the
 * body, 0 else (no effect on a dead or unhittable vehicle, or a fraction that is not > 0). */
int vehicle_damage(vehicles_t *vs, const vehicle_defs_t *defs, int vi, float fraction);
/* units/vehicles.c :447 vehicle_accelerate, called by objects/damage.c :1085-1113 for a damage effect with an `instantaneous acceleration`: the acceleration (wu/tick, already x the
 * damage's number x the object's `acceleration scale` / 30, direction + 0.45 up) is added to the translational velocity, and the angular velocity gets pi x (up x acceleration), so a blast
 * shoves a vehicle and tips it. Nothing for a vehicle the port moves on a script (kinematic ships) or fixes in place (a turret); a simulated one wakes. 1 when applied. */
int vehicle_accelerate(vehicles_t *vs, const vehicle_defs_t *defs, int vi, const float accel[3]);

/* The AI pilot of a fighter (12b). OpenCE: ai/action_obey.c (a command list; at its end the action is none :539-541 and the actor searches / fights), ai/actor_moving.c
 * :2226-2243 (a flying driver with no path moves 3 wu ahead along its facing: it never stops), :3251 (moves in 3D, all turns allowed), ai/actor_firing_position.c
 * :1744 actor_select_firing_position (a driver's range 80 wu), pre_evaluator_global :1310-1340 (heading within 30 wu), pre_evaluator_attack :2664 (attack and combat
 * range), post_evaluator_global :589 (the flying 3D line, path_3d_available), post_evaluator_attack :827 (line of sight to the target), ai/actions.c :2362-2402 /
 * :2449-2492 (the vehicle strafing charge: every ai_charge_repeat_time, a flying driver farther than its melee range with a clear line flies at the target until
 * within ai_strafing_stop_range, or twice it while it no longer faces it), units/vehicles.c :2395-2412 (the Banshee's physics radius is -1: the NEW fighter law,
 * update_alien_fighter_physics_new :936; the port flies it with the same kinematic law as the P-C4 bake, recorded_paths.py _flight_tick). */
#define VEHICLE_FIGHTER_LIST_BASE 900                   /* convert_campaign.py BANSHEE_RECORDING_BASE: a fighter's "recording" is this + its scenario command list */
#define VEHICLE_FIGHTER_DRIVER_RANGE 80.0f              /* actor_firing_position.c :1797 maximum_allowable_range of a vehicle driver */
#define VEHICLE_FIGHTER_AHEAD 3.0f                      /* actor_moving.c :2236 the point a driver with no path flies at */
#define VEHICLE_FIGHTER_ARRIVE 0.12f                    /* recorded_paths.py BANSHEE_ARRIVE: the smallest go to tolerance */
#define VEHICLE_FIGHTER_MAX_CANDIDATES 64
enum { VEH_ATOM_END = 0, VEH_ATOM_GO_TO = 1, VEH_ATOM_SET_RADIUS = 2, VEH_ATOM_DIE = 3, VEH_ATOM_OTHER = 4 };
typedef struct { uint8_t kind, keep_moving, pad[2]; float point[3], radius; } vehicle_fly_atom_t;
typedef struct { float pos[3]; int16_t id, pad; } vehicle_fly_cand_t;   /* a firing position: where, and its index in the pilot's encounter */
/* What the AI flight needs from the level (ai.bin, the actors, the BSP). user: the ops' own. All may be NULL except atom for vehicle_fighter_command. */
typedef struct {
    int (*atom)(void *user, int list, int index, vehicle_fly_atom_t *out);                 /* the index-th atom of scenario command list `list`; 0 past its end */
    int (*target)(void *user, int pilot_slot, float pos[3]);                               /* 1: the pilot knows a combat target (its body centre); 0 none; -1 the pilot does not
                                                                                             * think now (dormant, braindead, the AI off): the ship holds its flight and slows (no input) */
    int (*positions)(void *user, int pilot_slot, int engaged, vehicle_fly_cand_t *out, int max);   /* the firing positions of the pilot's squad mask (attacking when engaged, else search) */
    float (*sight)(void *user, const float from[3], const float to[3]);                    /* line of sight clear fraction (1 clear) */
    void *user;
} vehicle_fighter_ops_t;
/* NULL (the default): no AI flight; a piloted fighter keeps the P-C4 behaviour (baked paths, hover at the end). */
void vehicle_set_fighter_ops(const vehicle_fighter_ops_t *ops);
/* ai_command_list of a fighter's pilot, flown live (the P-C4 bake flew the same law offline; a live list starts from wherever the ship is, so a list that follows a free
 * flight is not a translated path). Returns 1 when it started (ops set, a fighter with a seated pilot, the list has an atom), 0 else (the caller plays the baked path). */
int vehicle_fighter_command(vehicles_t *vs, const vehicle_defs_t *defs, int vi, int list);
/* G's firing glue (phase G, weapons.bin v6 vehicle weapons): 1 while the AI pilot of fighter vi has a combat target within the firing variant's maximum firing distance
 * (dcvh_type_t.ai_fire_range, the banshee pilot actv: 35 wu); target = the target's centre (also written out of range, 0 returned: a burst under way keeps shooting at it), *aim_dot = forward . unit(target - com) (the guns are fixed: the caller decides the
 * cone). 0 when not AI flown, no target, out of range, dead. A strafing run (VEH_FLY_STRAFE) is actions.c's _actor_special_fire_situation_strafing (action_charge.c:111). */
int vehicle_fighter_wants_fire(const vehicles_t *vs, const vehicle_defs_t *defs, int vi, float target[3], float *aim_dot);

#endif
