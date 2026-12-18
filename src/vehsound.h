/* Vehicle sound: the looping sounds OpenCE attaches to vehicles (engines, the dropship, the Pelican's wind and jets, the Banshee, the lifepod) and,
 * since DCVF version 3, to machines, controls and light fixtures (doors, klaxons, holo displays: docs/archive/audio/AUDIO.md "Machine and control loops"), which
 * share the same voices.
 * Data: sfx/vehsfx.bin 'DCVF' (tools/assets/vehicle_audio.py), clips: the sfx index's "play" blocks vehl<n> (loops) and vehs0 (one-shots).
 * OpenCE: objects/objects.c attachments_new :3272-3370 + object_compute_function_values :5144-5290 + object_get_function_value :1548-1580,
 * sound/game_sound.c game_looping_sound_new :357-395 + update_potentially_audible_looping_sound :1183-1300, sound/sound_manager.c
 * update_channel_for_looping_sound :2882-3080 + limit_pitch :1648; docs/archive/audio/AUDIO.md "Vehicle sound".
 *
 * Portable: no KOS, no PVR. The level samples each vehicle (vehsound_sample) and hands the poses to vehsound_update once per frame.
 * Dreamcast adaptation: the AICA has SFX_MAX_LOOPS (10) loop voices, ambient.c keeps 6, the held weapon charge 1 and the scripted sfx loop 1 (#363), so vehicles and machines share VEHSND_VOICES (2): the
 * higher sound class priority first (sound_manager.c sound_preempts_sound: the attachment's `tier`), then the loudest (source, attachment) pairs win. */
#ifndef HALO_VEHSOUND_H
#define HALO_VEHSOUND_H

#include <stdint.h>
#include "ambient.h"
#include "vehicle.h"

#define VEHSND_VOICES 2          /* loop voices left by SFX_MAX_LOOPS 10 - ambient 6 - weapon charge 1 - scripted loop 1 */
#define VEHSND_MAX_ATT 4         /* sound attachments simulated per vehicle (the Pelican has three) */
#define VEHSND_MAX_FN 4          /* NUMBER_OF_OUTGOING_OBJECT_FUNCTIONS */
#define VEHSND_MAX_TYPES 32      /* the vehicle palette rows (level.c VEHICLE_TYPES_MAX 12: d40 has 11) then the machine types of the map (at most 8 on the Alpha maps) */
#define VEHSND_MAX_MACHINE_SRC 48   /* machines handed to vehsound_update in one frame (the a50 holo room has 34 within earshot) */
#define VEHSND_MAX_SOURCES (VEHICLE_MAX + VEHSND_MAX_MACHINE_SRC)
#define VEHSND_VT_MACHINE 0xFF   /* vehsnd_type_t.vehicle_type of a machine type: modes[i][2] is the device mode of incoming value i (VEHSND_DEV_*) */
#define VEHSND_VT_ACTOR 0xFE     /* ... of an actor type (the sentinel's biped): modes[i] = [object, unit, biped] enum indices of incoming value i (VEHSND_OBJ_ / _UNIT_ / _BIPED_), docs/archive/audio/AUDIO.md "Sentinel hum" */

/* ---- vehsfx.bin rows (little endian; sizes asserted in vehsound.c and tests/test_vehicle_audio.py) ---- */
typedef struct { char magic[4]; uint16_t version, type_count, att_count, fn_count, loop_count, block_count; uint32_t off_types, off_atts, off_fns, off_loops, off_blocks; } vehsnd_header_t;   /* 36 */
typedef struct { uint8_t modes[4][3]; uint16_t att_first; uint8_t att_count, fn_count; uint16_t fn_first; uint8_t vehicle_type, pad; } vehsnd_type_t;                                   /* 20 */
typedef struct { uint16_t flags; uint8_t wave, transition, bounds; int8_t scale_by, add, scale_result, turn_off; uint8_t pad[3]; float lower, upper, scale; } vehsnd_fn_t;            /* 24 */
typedef struct {
    uint32_t lsnd;
    int16_t loop, marker;
    int8_t function;
    uint8_t track_flags;
    uint8_t tier, sclass;        /* sclass: the sound class index + 1 (src/sndclass.h; 0: a vehicle engine; version 3 only). tier: the sound class priority (sound_classes.c: vehicle_engine 3, device_door 2, device_machinery / computers 1); a version 1 or 2 file has none: 3 */
    float gain, zero_gain, one_gain, natural_pitch, zero_pitch, one_pitch, min_dist, max_dist, fade_in, fade_out, max_bend;
} vehsnd_att_t;                                                                                                                                                                   /* 56 */
typedef struct { uint16_t block, entry, rate, pad; } vehsnd_loop_t;
/* version 3: one row per placed machine, control or light fixture with a sound: its object name (the devices.h id) and the type row that holds its attachments */
typedef struct { uint32_t object; uint16_t type, pad; } vehsnd_mach_t;
/* version 2: two per type, [2 type] the vehi suspension sound, [2 type + 1] its crash sound (vehicles.c update_suspension :1729, create_crashing_effects :1795) */
typedef struct { uint32_t tag; float gain, zero_gain, one_gain, min_dist, max_dist; } vehsnd_shot_t;                                                                                                              /* 8 */

enum { VEHSND_FN_INVERT = 1, VEHSND_FN_ADDITIVE = 2, VEHSND_FN_ALWAYS_ACTIVE = 4 };   /* object function flags (object_definitions.h) */
enum { VEHSND_TRACK_FADE_IN = 1, VEHSND_TRACK_FADE_OUT = 2 };

/* The mode enums of the tags (halotags UnitFunctionIn / VehicleFunctionIn); the baker refuses a sound function that reads any other. */
/* The tag enum DeviceIn (devices/devices.c device_export_function_values :273-345); the baker refuses a chain that reads `locked`. */
enum { VEHSND_DEV_NONE = 0, VEHSND_DEV_POWER = 1, VEHSND_DEV_CHANGE_IN_POWER = 2, VEHSND_DEV_POSITION = 3, VEHSND_DEV_CHANGE_IN_POSITION = 4, VEHSND_DEV_LOCKED = 5, VEHSND_DEV_DELAY = 6 };
enum { VEHSND_UNIT_NONE = 0, VEHSND_UNIT_DRIVER_SEAT_POWER = 1, VEHSND_UNIT_GUNNER_SEAT_POWER = 2, VEHSND_UNIT_AIMING_CHANGE = 3 };
/* the actor rows: ObjectFunctionIn `alive` (objects.c :2362), UnitFunctionIn `aiming change` (units.c :1154, above), BipedFunctionIn `flying velocity` (bipeds.c :982) */
enum { VEHSND_OBJ_NONE = 0, VEHSND_OBJ_ALIVE = 18 };   /* the tag enum's order: ... region 7 = 17, alive = 18, compass = 19 (tests/test_sentinel_hum.py reads it from the schema) */
enum { VEHSND_BIPED_NONE = 0, VEHSND_BIPED_FLYING_VELOCITY = 1 };
enum { VEHSND_VEH_NONE = 0, VEHSND_VEH_SPEED_ABSOLUTE = 1, VEHSND_VEH_SPEED_FORWARD = 2, VEHSND_VEH_SPEED_BACKWARD = 3, VEHSND_VEH_CROUCH = 11, VEHSND_VEH_JUMP = 12,
       VEHSND_VEH_HOVER = 33, VEHSND_VEH_THRUST = 34, VEHSND_VEH_ENGINE_HACK = 35, VEHSND_VEH_BOOST = 36 };

/* What the functions read of a vehicle, in the units of the OpenCE vehicle datum (wu/tick). */
typedef struct {
    float seat_power[2];         /* unit.seat_power: driver, gunner */
    float speed;                 /* vehicle.speed, signed */
    float vel_forward;           /* dot(translational velocity, forward) */
    float vel_mag;               /* |translational velocity| */
    float hover, thrust;         /* vehicle.hover / vehicle.thrust (planes and fighters; the sound state fills them when the level cannot) */
    float max_fwd, max_rev;      /* the type's maximum speeds (definition->unknown2f8 / 2fc) */
    float turn_rate_raw;         /* a fighter's turn rate as the tag stores it (definition->unknown314), 0 none */
    uint32_t flags;              /* vehicle.flags: bit 1 hover hold, 2 crouch, 3 jump (handbrake) */
    uint8_t airborne_ticks;
    uint8_t vehicle_type;        /* Invader order: 1 jeep, 3 plane, 5 fighter */
    uint8_t kinematic;           /* moved by a baked path, not by the solver: hover / thrust / seat power are derived from its motion */
    uint8_t pad;
    float dev_power, dev_power_change, dev_position, dev_position_change, dev_delay;   /* a machine: the device datum (devices.h devices_function_inputs), each 0..1 */
    float actor_alive, actor_aim_change, actor_fly;   /* an actor (the sentinel): alive 0 / 1, the aiming change and the flying speed 0..1 (src/sentinel_hum.h) */
} vehsnd_in_t;

/* One live vehicle for one frame. serial (vehicle_t.serial) is the identity of its sound state across frames. */
typedef struct {
    uint32_t serial;
    uint16_t type;               /* vehicle palette index = the vehsfx.bin type row */
    float origin[3];             /* the model origin in world space (vehicle_pose_t.origin) */
    float r[9];                  /* row major model -> world (vehicle_pose_t.r) */
    vehsnd_in_t in;
} vehsnd_source_t;

/* The model-frame position of a DCMD marker of a palette type (level.c vehicle_marker + the node's bind pose); returns 0 when there is none. */
typedef int (*vehsound_marker_fn)(void *user, unsigned type, int marker_index, float out[3]);

/* Reads the table and preloads this BSP's loop blocks (sfx_preload_block, after sfx_enter_area). 0 on success, -1 when there is no table, it is
 * refused, or it names no sound for this BSP (silence; every other call is then a no-op). */
int vehsound_load(const char *path, vehsound_marker_fn marker_local, void *user);
/* FFVEH4 (Halo: DCE DEPARTURE, OUTPOST FIREFIGHT only): FIREFIGHT's area ("ff") is in no BSP, so the vehicle loop blocks (vehl<n>) are never "in the area" and
 * vehsound_load had nothing to play. A mask set here (bit t = palette type t, the types FIREFIGHT makes) makes the next vehsound_load preload the loop ENTRIES those
 * types' attachments use, whatever their block's area, and only those (b30's vehl0 also holds the Pelican's, the Banshee's and the dropship's loops: 157,956 B for all,
 * the Warthog's `low` alone is about 10.6 KB). 0 (the default, the campaign) = the area rule, unchanged.
 * 9c FFVSND: with a mask vehsound_load makes the loop entries resident and NOT the one-shots: FIREFIGHT calls it before every other preload (the engine loop is
 * gameplay and never gives way: a FIREFIGHT run's weapon, projectile and response sounds fill the AICA budget on c40 / d40 and left the loops no room), then
 * vehsound_preload_shots after them for the masked types' suspension / crash one-shots, best effort. */
void vehsound_set_types(uint32_t mask);
/* #45 (d40b-e: 75 KB of suspension / crash one-shots and the horn resident with no vehicle in the BSP): on, the next vehsound_load makes this BSP's loop blocks resident
 * (machines, the sentinels) and no vehicle one-shot and no horn (no object of this BSP can play them: OpenCE plays them from a vehicle object). The caller sets it per load. */
void vehsound_set_no_vehicles(int on);
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
void vehsound_defer_shots(int on);      /* MULTIPLAYER: vehsound_load leaves the one-shots (like a mask does) for vehsound_preload_shots, called after the other sounds (F15.aica) */
#else
#define vehsound_defer_shots(on) ((void)0)
#endif
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
enum {
    VEHSND_LATE_NONE,
    VEHSND_LATE_LOADED,
    VEHSND_LATE_REFUSED
};
/* An arena's own loop blocks (vehl2 the Banshee's, vehl3 the Wraith's): each loaded after every
 * other sound, whole, when `headroom` AICA bytes stay free; *bytes is what they made resident.
 * REFUSED when any block did not fit. */
int vehsound_preload_late(uint32_t headroom, uint32_t *bytes);
/* The arena loop block the last vehsound_preload_late refused ("vehl2"), NULL when none. */
const char *vehsound_late_refused(void);
#endif
uint32_t vehsound_preload_shots(void);  /* with a mask: the masked types' impulse one-shots; the bytes it made resident (0 without a mask or a loaded table) */
uint32_t vehsound_loaded_bytes(void);   /* the sfx bytes the last vehsound_load (+ vehsound_preload_shots) made resident (its serial line); 0 after a refused load */
/* The machine and control tags that have a sound (version 3): how many, the type row of a tag (the tag index campaign/devfx.bin rows carry; -1 none), and whether a
 * machine of that type at `pos` can reach the listener at `cam` with any loop (the level hands only those: the room of 34 holo displays costs only its near ones). */
unsigned vehsound_machine_count(void);
int vehsound_machine_type(uint32_t tag);
int vehsound_machine_reach(unsigned type, const float cam[3], const float pos[3]);   /* a machine or an actor type */
/* The actor types (version 3 rows of vehicle_type VEHSND_VT_ACTOR; the machine table's `object` is the unit's MODEL tag, the one campaign spawn rows carry as model_tag): how many, and the
 * type row of a model tag (-1 none). Their inputs are vehsnd_in_t's actor_* (src/sentinel_hum.h); a source's serial is 0x40000000 | the actor's id. */
unsigned vehsound_actor_count(void);
int vehsound_actor_type(uint32_t model_tag);
float vehsound_actor_mode_value(const uint8_t modes[3], const vehsnd_in_t *in);   /* object_export_function_values, unit_export_function_values, biped_export_function_values: the later one writes the slot */
/* FIREFIGHT (Halo: DCE DEPARTURE): with this set the next vehsound_load makes NO actor loop resident (the loops of the masked vehicle types as before); vehsound_preload_actors then
 * reads them best effort, after the weapons (a clip that does not fit the AICA budget is skipped: that hum is silent). Without it (the campaign) the area rule loads them with the block. */
void vehsound_set_actors(int on);
uint32_t vehsound_preload_actors(void);   /* the bytes it made resident (0 without the flag, a table or an actor row); added to vehsound_loaded_bytes */
/* devices.c device_export_function_values for one DeviceIn mode; `locked` reads 0 (no chain of a shipped tag reads it, the baker refuses one). */
float vehsound_device_mode_value(int mode, const vehsnd_in_t *in);
/* Stops every loop at once and frees the table. Call before sfx_shutdown. Safe without load and twice. */
void vehsound_shutdown(void);
/* A one-shot of a vehicle (vehicle_pop_sound_event): kind VEHICLE_SOUND_SUSPENSION / _CRASH of the type, impulse scale 0..1, at pos (the vehicle's
 * bounding centre: object_impulse_sound_new on the object). No-op without a version 2 table or a sound for the kind. */
void vehsound_play_shot(unsigned type, int kind, float scale, const float pos[3], const ambient_view_t *view);
/* Halo: DCE DEPARTURE, the Warthog horn (no CE source; Halo 2 lsnd sound\vehicles\warthog\warthog_horn, docs/archive/audio/AUDIO.md "Vehicle sound: the horn"). Called once per
 * frame before vehsound_update: want = the horn is held this frame (the driver's ZOOM, level.c), pos = where it sounds. The press plays the "in" clip once; while
 * held, the loop is a voice candidate after it (it takes a vehicle voice). Nothing when the sfx index has no vehh0 / vehh1 block (no Halo 2 disc at the bake). */
void vehsound_horn(int want, const float pos[3]);
/* Halo: DCE DEPARTURE horn gate, the one rule for who may honk (level.c vehicle_seated_input, and the zoom press that the driver's horn takes from the
 * script zoom latch): the driver of a Warthog (DCVH_VEHICLE_HUMAN_JEEP), seated (not entering or leaving), alive, not in a cutscene. Pure, host tested. */
static inline int vehicle_horn_gate(int vehicle_type, int seat_phase, int driver, int entered_now, int dead, int cinema) {
    return vehicle_type == DCVH_VEHICLE_HUMAN_JEEP && seat_phase == VEHICLE_PHASE_SEATED && driver && !entered_now && !dead && !cinema;
}
int vehsound_horn_loaded(void);   /* 1 when the horn's clips are resident */
/* Pause: every voice silent now (the loops keep their phase), back with a short ramp on resume. */
void vehsound_set_paused(int paused);
/* Once per frame: dt real seconds, the listener (cam, right, dialogue), the live vehicles and the machines in earshot (count <= VEHSND_MAX_SOURCES; a machine
 * source has a machine type row, serial 0x80000000 | object, origin and r of the placement). Runs the 30 Hz state for the time that has passed
 * (at most 4 ticks), picks the voices, sends the loop updates. */
void vehsound_update(float dt, const ambient_view_t *view, const vehsnd_source_t *src, int count);

/* The functions' inputs from the vehicle datum. A solver vehicle (the Warthog) reads its own speed, flags and seat power; a path ship
 * (vehicle_type_simulated is false: Pelican, dropships, Banshees, lifepods) has no solver: its speed is the forward part of the path's velocity,
 * it counts as airborne, and its seat power is 1 while it is under script control (a path plays or it holds) or has a pilot, else 0. */
void vehsound_sample(const dcvh_type_t *type, const vehicle_t *v, vehsnd_in_t *out);

/* A baked scene's ship (the cutscene Banshee, F-CINE-BANSHEE-AUDIO): no vehicle_t, no solver, the placement only. DEPARTURE: the recorded path replaces the physics, so the
 * inputs come from the motion of the placement. The function table of a Banshee (read from the baked type rows, tag banshee / banshee_cinematic): a = driver seat power,
 * b = speed, c = boost, d = engine hack; function 0 = a (inactive at 0), the contrail (function 2) = c clipped to 0.1..0.3 and off with function 0, the engine (function 3, always
 * active) = d and off with function 0. So a cutscene Banshee needs seat power 1 (powered) or both loops are silent, its engine follows the forward speed over the type's
 * maximum, its contrail follows the speed x the thrust that vs_derive_flight takes from the turning of the placement. */
typedef struct { float pos[3], vel[3], tick; uint8_t live; } vehsnd_track_t;   /* vel: wu per tick, from the position change between two scene frames */
#define VEHSND_SHIP_JUMP 4.0f      /* a move longer than this many maximum speeds per tick is a cut of the scene (a new shot, a respawned object), not flight: velocity 0 */
#define VEHSND_SHIP_MIN_TICKS 0.25f   /* scene frames closer than this keep the last velocity (a 60 Hz frame is 0.5 tick; the position noise of a tiny step would be divided by it) */
/* One scene frame of one ship: pos = the placement's position, tick = the scene clock x 30, max_fwd = the type's maximum speed (wu/tick, sign ignored). */
void vehsound_track_ship(vehsnd_track_t *t, const float pos[3], float tick, float max_fwd);
/* vehsound_sample for a ship that has only a placement: forward = the world forward axis of its placement, vel = the tracked velocity, powered = the seat power (1: the scene flies it). */
void vehsound_sample_path(const dcvh_type_t *type, const float forward[3], const float vel[3], int powered, vehsnd_in_t *out);

/* ---- the pieces, exposed for the host test ---- */
typedef struct { float outgoing[VEHSND_MAX_FN]; uint8_t active; } vehsnd_fnstate_t;   /* object.outgoing_function_values / functions_active_flags */
float vehsound_mode_value(int vehicle_mode, const vehsnd_in_t *in);                    /* vehicle_export_function_values for one mode */
/* object_compute_function_values: every function in order. incoming[4] = a..d in. */
void vehsound_eval_functions(const vehsnd_fn_t *fns, int count, const float incoming[4], vehsnd_fnstate_t *state);
/* object_get_function_value: function -1 = always audible at scale 1, else the function's output and active flag. Returns the active flag. */
int vehsound_function_value(const vehsnd_fnstate_t *state, int function, float *scale);
/* sound_manager.c limit_pitch: desired pitch, old pitch, maximum bend (0 = none). */
float vehsound_limit_pitch(float desired, float old, float maximum_bend);
/* The loop voices in use (tests, debug). */
uint32_t vehsound_voice_count(void);
#if defined(SERIAL_VERBOSE) && SERIAL_VERBOSE
/* #202 probe (PARITYTEST only): the last vehsound_update, the step that drops a vehicle's loop. */
typedef struct { uint8_t ready, paused, has_state, audible, in_range; uint16_t sources, typed, entries, cand, picked, start_fail; float best_eff, mute, duck, act, range, scale, pitch; } vehsnd_probe_t;
void vehsound_probe(uint32_t serial, vehsnd_probe_t *out);   /* serial: the vehicle whose first attachment's state (function scale, active and range fades) fills the row */
#endif

/* A live vehicle's outgoing function values A..D (CE fidelity Phase C, texanim.h); 0 when it has no sound state. */
int vehsound_function_outputs(uint32_t serial, float out[4]);

#endif
