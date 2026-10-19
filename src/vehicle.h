/* Gameplay vehicles: the Warthog core of vehicles spec P-B2 (docs/VEHICLES.md, docs/plans/vehicles/SPEC.md D6 and D7).
 *
 * Portable and pointer-free in its state: no KOS, no PVR, the world comes in through a callback.  The data is vehicles.bin `DCVH` v1
 * (tools/assets/export_vehicles.py); vehicles_load only validates it and points the row tables into the caller's buffer.
 *
 * OpenCE (D:/Workspace-Claude/game-decomps/xbox/OpenCE/source) is authoritative: units/vehicles.c vehicle_update, update_human_jeep_physics,
 * slowly_stop_vehicle, update_suspension, compute_airborne_ticks, vehicle_new; physics/physics.c physics_update, physics_compute_new,
 * physics_update_new, compute_ground_plane, friction_evaluate; physics/physics_variables.c physics_variable_speed_update(_seek),
 * physics_variable_position_update(_seek).  Every place that departs from them says so and gives the Dreamcast reason next to the code.
 */
#ifndef VEHICLE_H
#define VEHICLE_H
#include <stddef.h>
#include <stdint.h>

#define VEHICLE_MAX 10                 /* P-A1: measured peak of concurrently created a30 vehicles (8) plus 2; table-full eviction covers the rest */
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
#define VEHICLE_MATERIAL_NONE 255
#define VEHICLE_DROP_MAX 8.0f          /* drop-to-ground of a created vehicle that is outside the simulation set: the one downward trace reaches this far */

/* ---- vehicles.bin rows (little endian, natural alignment; sizes asserted in vehicle.c and tests/test_export_vehicles.py) ---- */
typedef struct {
    char magic[4];
    uint16_t version, material_count, type_count, placement_count;
    uint32_t off_types, off_physics, off_points, off_powered, off_suspension, off_seats, off_placements, off_strings, off_camera_tracks, off_materials;
} dcvh_header_t;                                        /* 52 */
typedef struct {
    uint32_t vehi_tag, model_tag, antr_tag, phys_tag, coll_tag;
    uint8_t vehicle_type, type_flags, pad0[2];          /* type_flags bit 0: physics radius > 0 (the plane path of phase C) */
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
} dcvh_type_t;                                          /* 184 */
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
    int16_t camera_track, pad1;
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
    uint16_t bsp_mask, pad;
} dcvh_placement_t;                                     /* 44 */
typedef struct { float friction_scale, normal_k1_scale, normal_k0_scale, depth_scale, damp_fraction_scale; } dcvh_material_t;   /* 20; <= 0 means none */

#define DCVH_SEAT_DRIVER (1u << 2)
#define DCVH_SEAT_GUNNER (1u << 3)
#define DCVH_SEAT_REQUIRES_DRIVER (1u << 9)
#define DCVH_SEAT_NOT_ENTERABLE (1u << 31)
#define DCVH_TYPE_PHYS_OLD 1u
#define DCVH_PLACEMENT_NOT_PLACED 1u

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
    uint16_t type_count, placement_count, material_count, camera_track_count;
    uint32_t point_total, powered_total, susp_total, seat_total;
} vehicle_defs_t;

/* vehicles_load results */
enum { VEHICLE_LOAD_OK = 0, VEHICLE_LOAD_NULL = -1, VEHICLE_LOAD_ALIGN = -2, VEHICLE_LOAD_TRUNCATED = -3, VEHICLE_LOAD_MAGIC = -4,
       VEHICLE_LOAD_VERSION = -5, VEHICLE_LOAD_OFFSETS = -6, VEHICLE_LOAD_TABLES = -7, VEHICLE_LOAD_RANGE = -8, VEHICLE_LOAD_PHYSICS = -9 };
/* Validate a DCVH v1 blob (4 byte aligned, stays owned by the caller) and fill defs.  Anything else, a table past the end, a type whose rows are
 * out of range, or a simulated type without mass or ground depth is refused, like weapon.c weapon_defs_load. */
int vehicles_load(vehicle_defs_t *defs, const void *blob, size_t size);
/* 1 when the runtime simulates this type (v1: a jeep with the new mass point solver; the plane / fighter / scout / tank solvers and the
 * radius > 0 physics are phase C and stay kinematic). */
int vehicle_type_simulated(const dcvh_type_t *t);
/* The at-rest decision of physics_update_new, exposed for the tests. */
int vehicle_rest_test(int rest_points, int points, int ground_points, float lin_v2, float ang_v2, float lin_a2, float ang_a2);

/* ---- runtime state: the checkpointed part, no pointers ---- */
enum { VEH_F_HOVER = 1u << 1, VEH_F_CROUCH = 1u << 2, VEH_F_BRAKE = 1u << 3, VEH_F_UPEND = 1u << 4 };   /* vehicle datum flag bits */
typedef struct {
    float com[3], forward[3], up[3], vel[3], ang[3];    /* object.position is the centre of mass (physics_instance_new); vel wu/tick, ang rad/tick */
    float speed, slide, turn, wheel, steering_angle;
    float throttle_i, throttle_j, facing[3];            /* the last driver control (unit_update) */
    float seat_power[2];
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
    uint8_t rider[VEHICLE_MAX_SEATS];                   /* 0 empty, 1 player, 2 actor */
    uint8_t rider_actor[VEHICLE_MAX_SEATS];
} vehicle_t;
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
} vehicles_t;
typedef char vehicles_t_must_fit_4k[(sizeof(vehicles_t) <= 4096) ? 1 : -1];

/* The driver's control, copied by unit_update only while the vehicle has a driver (no driver = zero throttle). */
typedef struct {
    float throttle_i, throttle_j;                       /* forward and strafe, the target speeds in wu/tick as OpenCE (|throttle| <= 1) */
    float facing[3];                                    /* desired_facing_vector (world); steering follows the LOOK vector, not a stick */
    uint32_t flags;
} vehicle_control_t;
#define VEHICLE_CTL_JUMP 1u                             /* the handbrake: _unit_control_jump_bit */
#define VEHICLE_CTL_CROUCH 2u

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
/* OpenCE vehicle_new: the centre of mass is raised by bounding_radius * 0.5 and physics settles the vehicle.  pos / rot NULL = the placement's.
 * Returns the slot, -1 (table full and nothing evictable, or a bad placement; counted in create_refused, the caller retries), -2 (that placement is
 * already live: object_create on a live name is a no-op).  When the table is full the oldest vehicle that has no occupant, is no carrier, has no
 * bit in `protect` (the caller's pending script waits) is evicted first (last_evicted_placement tells which).  A vehicle created outside the
 * simulation set (D13) is dropped to the ground with one downward trace and starts at rest. */
int vehicle_create(vehicles_t *vs, const vehicle_defs_t *defs, const vehicle_world_t *world, int placement, const float pos[3], const float rot[3],
                   uint32_t protect);
void vehicle_destroy(vehicles_t *vs, int vi);
int vehicle_find_placement(const vehicles_t *vs, int placement);   /* slot or -1 */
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

/* ---- pose and level of detail (P-B3, docs/VEHICLES.md "Placement and drawing") ----
 * OpenCE: objects/objects.c object_compute_node_matrices (the node chain starts at translation(object.position) * rotation(forward, up) *
 * translation(-physics.center_of_mass) * translation(origin_offset); origin_offset is zero for every a30 palette vehicle, so it is not baked),
 * units/vehicles.c vehicle_preprocess_node_orientations (the overlays) and models/model_animations.c aiming_screen_apply (the steering grid). */
typedef struct {
    float origin[3];                                    /* the model origin in world space: com - F * center_of_mass */
    float r[9];                                         /* row major model -> world, the columns are forward, left, up (level.c placement_t.r) */
    int16_t steer_clip, speed_clip;                     /* DCN2 clip indices of the baked vehicle graph, -1 none */
    float steer_frame;                                  /* the steering grid cell, fractional: neg + clamp(turn / yaw_delta, -neg, pos); the clip is drawn at this frame */
    float speed_value;                                  /* wheel / wheel_circumference: the ground-speed overlay frame is value * frame_count */
    uint8_t susp_count;
    int16_t susp_clip[VEHICLE_MAX_SUSPENSION];
    float susp_value[VEHICLE_MAX_SUSPENSION];           /* 0..1, 0xff = 1 as OpenCE: the overlay frame is value * (frame_count - 1) */
} vehicle_pose_t;
void vehicle_node_pose(const vehicle_defs_t *defs, const vehicle_t *v, vehicle_pose_t *out);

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


/* ---- driver mode (P-B4, docs/VEHICLES.md "Driver mode") ----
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

/* A seat marker in the vehicle MODEL frame at rest (the model's bind pose; the DCMD marker table row composed with its node's bind matrix):
 * pos and the marker's axes as the COLUMNS of r (column major, the layout of shz_mat3x3_t and of anim_mat_t's first nine floats). */
typedef struct { uint8_t ok; float pos[3]; float r[9]; } vehicle_marker_t;
/* The model-frame point `local` in the world (model origin = com - F * center_of_mass, vehicle_node_pose). */
void vehicle_model_to_world(const vehicle_defs_t *defs, const vehicle_t *v, const float local[3], float out[3]);
/* unit_get_seat_entrance_point: entry = seat marker * (enter animation root, baked as enter_offset), exit = the seat marker. Both in the world.
 * Returns 0 for a seat the Chief cannot enter (DCVH_SEAT_NOT_ENTERABLE, no marker). */
int vehicle_seat_points(const vehicle_defs_t *defs, const vehicle_t *v, int seat, const vehicle_marker_t *marker, float entry[3], float seat_pos[3]);

/* unit_nearby_seat_result */
enum { VEHICLE_SEAT_NONE = 0, VEHICLE_SEAT_OCCUPIED = 1, VEHICLE_SEAT_AVAILABLE = 2 };
#define VEHICLE_ENTER_DISTANCE 1.0f        /* units.c unit_find_nearby_seat: min(entry, seat) distance to the unit's bounding sphere centre must be below this */
#define VEHICLE_ENTER_FAR_SCALE 1.5f       /* a non-driver seat after a driver seat is measured 1.5 times as far */
#define VEHICLE_FLIP_MIN_UP_Z 0.70710678f  /* cos(pi/2 - minimum_vehicle_flipping_angle); matg player control block of a30: 45 degrees */
#define VEHICLE_EXAMINE_SPEED2 0.01f       /* wu^2/tick^2: the player's and the vehicle's (rad/tick) squared speed must be below this */
/* unit_find_nearby_seat for the player. markers: one per seat of the vehicle's type (seat index within the type). `centre` is the player's bounding
 * sphere centre. Returns VEHICLE_SEAT_NONE / AVAILABLE and the seat (index within the type) and its distance. An occupied seat is never offered:
 * OpenCE only offers it when the occupant is an AI actor that ai_try_vehicle_eviction accepts, and the port has no eviction (a player or script
 * occupant is never stolen, P-B5 owns actor riders). */
int vehicle_find_seat(const vehicle_defs_t *defs, const vehicle_t *v, const vehicle_marker_t markers[], const float centre[3], int *seat, float *distance);
/* player_examine_nearby_vehicle: a live, enterable vehicle that is upright, not turning fast, with a player who is nearly still, and a seat in
 * reach becomes an ENTER_VEHICLE offer (through vehicle_action_offer). The un-flip action is not modelled (F13). Returns 1 when the offer was taken. */
int vehicle_examine_player(const vehicle_defs_t *defs, const vehicle_t *v, int object, const vehicle_marker_t markers[], const float centre[3],
                           float player_speed2, vehicle_action_t *action);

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
 * seat, the right, above it, then the seat itself. The lateral candidates lie beyond the seat's side of the vehicle by the body radius, so the
 * player never lands inside the hull (vehicles are not solids for on-foot units in v1, adaptation 12). Returns 0 when nothing fits. */
typedef struct {
    int (*fit)(void *ctx, const float point[3], float feet[3]);
    void *ctx;
    float radius;                      /* the body's radius */
} vehicle_body_t;
int vehicle_exit_position(const vehicle_defs_t *defs, const vehicle_t *v, int seat, const vehicle_marker_t *marker, const float hint[3], const vehicle_body_t *body,
                          float out[3]);

/* The following camera. camera_track_splut: pitch -> the camera track's offset (uniform_cubic_spline_vector3d over a window of four control
 * points, evaluated here as the cubic Hermite segment of the same interpolating cubic, so it uses shz_vec3_cubic_hermite). track < 0 or out of range: zero. */
void vehicle_camera_offset(const vehicle_defs_t *defs, int track, float pitch, float out[3]);
typedef struct { float focus[3], distance, forward[3], position[3]; } vehicle_cam_t;
/* following_camera_update + observer_postcheck for a vehicle seat: yaw / pitch are the player's facing, `cam_marker` the seat's camera marker (NULL or
 * !ok: the vehicle's centre of mass, units.c unit_get_camera_position). The camera sits at the track offset turned by the facing's heading, looking along
 * the facing. world (may be NULL) pulls the distance in along one trace of radius VEHICLE_CAMERA_RADIUS (observer_check_penetration, reduced: see
 * VEHICLES.md). */
#define VEHICLE_CAMERA_RADIUS 0.1f
#define VEHICLE_CAMERA_SAFE 0.02f          /* observer_check_penetration's safe_distance */
void vehicle_camera(const vehicle_defs_t *defs, const vehicle_t *v, int seat, const vehicle_marker_t *cam_marker, float yaw, float pitch,
                    const vehicle_world_t *world, vehicle_cam_t *out);

/* ---- script ops and gameplay flow (P-B5, docs/VEHICLES.md "Scripts") ----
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

#endif
