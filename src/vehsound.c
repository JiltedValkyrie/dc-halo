#include "vehsound.h"
#include "asset_open.h"
#include "sndclass.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sh4zam/shz_sh4zam.h>
#include "sfx.h"
#include "sndmath.h"
#include "loading.h"
#include "dce_mem.h"

/* Vehicle sound. What OpenCE does and what is kept (docs/archive/audio/AUDIO.md, "Vehicle sound"):
 *  - objects.c attachments_new :3272-3370: every lsnd attachment of a vehicle tag is a game_looping_sound with the attachment's marker and its
 *    primary scale function (function reference - 1, NONE = always audible at scale 1: object_get_function_value :1556-1560). An empty marker
 *    name is the object's node 0 origin (object_get_marker_by_name :1979-1996).
 *  - game_sound.c update_potentially_audible_looping_sound :1183-1300: the sound is serviced while its function is active; scale = the
 *    function's output; a track starts with its fade-in when the track has the flag and stops with its fade-out.
 *  - objects.c object_compute_function_values :5144-5290: the function chain, evaluated in order each tick (vehsound_eval_functions).
 *  - vehicles.c vehicle_export_function_values :608-790 and units.c unit_export_function_values :1130-1215: the incoming values a..d
 *    (vehsound_mode_value). update_human_plane_physics :1480-1560 (hover, thrust of a plane), update_alien_fighter_physics_new :934-1040 (thrust of
 *    a fighter), compute_airborne_ticks :895-925.
 *  - sound_manager.c update_channel_for_looping_sound :2882-3080: gain = track gain x ((one - zero) x scale + zero) x gain modifier x permutation
 *    gain, pitch = ((one - zero) x scale + zero), limited by limit_pitch :1648 against the last pitch; played by the pitch range whose natural pitch
 *    the baker picked (rate = pitch / natural pitch). source_audible :3263-3300: past the snd's maximum distance the sound is cut, with the
 *    2.0 s fade out and 0.5 s fade back in of sound_inaudible_fade_out_time / _back_in_time (the same constants as ambient.c); gain follows min/d
 *    beyond the minimum distance; pan 0.75 x the horizontal direction against the listener's right (sndmath.h).
 *  - sound_manager.c :3429-3445: while a dialogue line plays the other sounds duck to 0.7 (as ambient.c).
 *  - actor types (the sentinel's biped, DCVF version 3 rows of vehicle_type VEHSND_VT_ACTOR; src/sentinel_hum.h): the same attachments_new and function chain, the incoming values from
 *    objects.c :2362 (alive), units.c :1154 (aiming change) and bipeds.c :982 (flying speed), handed over by level.c; they share the voices like the machines.
 * Departures (Dreamcast hardware, or the port having no state for it; none is a source-evidenced behaviour):
 *  - VEHSND_VOICES (2) loop voices in all: the AICA has SFX_MAX_LOOPS 10, ambient.c keeps 6, the held weapon charge 1 and the scripted sfx loop 1 (#363). The (vehicle, attachment) pairs with the highest
 *    gain win; a pair that already sounds counts 30% more so two near-equal ones do not swap. OpenCE has no global cap.
 *  - one track per lsnd, one pitch range of one version per sound, mono, no start / end sound (the baker, tools/assets/vehicle_audio.py).
 *  - no cluster PAS gate, no obstruction or occlusion; the listener is the camera the level hands over.
 *  - a path ship (Pelican, dropships, Banshees, lifepods) has no solver, so its speed, seat power, hover and thrust are derived from its motion
 *    (vehsound_sample, vehsound_update): HYPOTHESIS, the values OpenCE's flight physics would reach under the recorded controls are not
 *    traced. The transition curves are analytic (OpenCE samples 8 bit tables). */

#define MAX_STATES VEHSND_MAX_SOURCES
#define MAX_CAND (VEHSND_MAX_SOURCES * VEHSND_MAX_ATT)
#define MACHINE_REACH_MARGIN 8.0f     /* a machine farther than its loops' maximum distance + this keeps no state this frame */
#define TIER_WEIGHT 64.0f             /* a tier outranks any gain (gains stay far below it) */
#define OLD_TIER 3                    /* a version 1 or 2 file: every attachment is a vehicle engine (sound_classes.c priority 3) */
#define MAX_STEPS 4
#define RANGE_FADE_IN_TICKS 15.0f     /* 0.5 s: back into hearing (sound_inaudible_fade_back_in_time) */
#define RANGE_FADE_OUT_TICKS 60.0f    /* 2.0 s: out of hearing (sound_inaudible_fade_out_time) */
#define DUCK_GAIN 0.7f
#define DUCK_DOWN 0.03f
#define DUCK_UP 0.007f
#define MUTE_STEP 0.125f
#define HYSTERESIS 1.3f
#define START_GAIN 0.004f
#define KEEP_GAIN 0.002f
#define REAL_EPSILON 0.0001f          /* math/real_math.h _real_epsilon */
#define HOVER_STEP 0.05f              /* vehicles.c :1522 interpolate_scalar(&hover, factor * seat_power, 0.05) */
/* Halo: DCE DEPARTURE, the Warthog horn (no CE source: Halo 2 sound\vehicles\warthog\warthog_horn, tools/assets/vehicle_audio.py HORN_SNDS). The horn is the
 * play blocks of the sfx index: vehh1 the one-shot "in", vehh0 the loop. HYPOTHESIS, not traced: gain, min and max distance (the lsnd's
 * distance words are not decoded). The loop is one more candidate of the vehicle voices with the tier HORN_TIER (above a vehicle engine's 3). */
#define HORN_IN_BLOCK "vehh1"     /* the one-shot "in" clip */
#define HORN_LOOP_BLOCK "vehh0"   /* the loop clip (a block is loops or one-shots, sfx_areas.py) */
#define HORN_IN_TAG 0x4F570000u       /* the "in" clip's tag (vehicle_audio.py HORN_TAG_BASE + 0): sfx_play takes its resident permutation, as a gameplay one-shot */
#define HORN_SERIAL 0x20000001u       /* the candidate's identity: no vehicle, machine (0x80000000 | object) or actor (0x40000000 | id) has it */
#define HORN_TIER 5
#define HORN_IN_TICKS 8               /* the "in" clip is 0.24 s (7.2 ticks): the loop starts after it */
#define HORN_GAIN 0.9f                /* HYPOTHESIS */
#define HORN_MIN_DIST 5.0f            /* HYPOTHESIS: distance_law minimum, as the vehicle loops' min_dist */
#define HORN_MAX_DIST 30.0f           /* HYPOTHESIS: past this the horn is silent */

_Static_assert(sizeof(vehsnd_header_t) == 36 && sizeof(vehsnd_type_t) == 20 && sizeof(vehsnd_fn_t) == 24 && sizeof(vehsnd_att_t) == 56 &&
               sizeof(vehsnd_loop_t) == 8 && sizeof(vehsnd_shot_t) == 24 && sizeof(vehsnd_mach_t) == 8, "DCVF row sizes");

typedef struct {
    float act, range;            /* function active fade, hearing range fade */
    float pitch;                 /* last pitch (OpenCE pitch units), for limit_pitch */
    float scale;                 /* the function's output this tick */
    uint8_t audible, in_range, init;
} att_state_t;

typedef struct {
    uint32_t serial;
    uint8_t inuse, used, have_prev;
    float hover, thrust;         /* derived for a path ship */
    float prev_r[9];
    float spin;                  /* rad/tick this frame, from the pose change */
    vehsnd_fnstate_t fn;
    att_state_t att[VEHSND_MAX_ATT];
} vstate_t;

typedef struct { int chan; uint32_t serial; int att; } voice_t;

typedef struct {
    int src, att;                /* source index in this frame's list, attachment within the type */
    int tier;
    uint32_t serial;
    int entry;                   /* sfx entry id of the loop clip */
    float eff;                   /* gain before ducking: track x scale x distance x fades */
    float pos[3];
    int pan, pitch256;
} cand_t;

static uint8_t *vs_blob;
static const vehsnd_type_t *vs_types;
static const vehsnd_att_t *vs_atts;
static const vehsnd_fn_t *vs_fns;
static const vehsnd_loop_t *vs_loops;
static uint32_t vs_type_rows, vs_att_rows, vs_loop_rows, vs_block_rows;
static const vehsnd_shot_t *vs_shots;           /* version 2: two rows per type (suspension, crash), NULL in a version 1 file */
static const vehsnd_mach_t *vs_machs;           /* version 3: the placed machines with a sound */
static uint32_t vs_mach_rows;                   /* the rows of the machine table: machines and controls (vs_mach_n), then actor types (vs_actor_n) */
static uint32_t vs_mach_n, vs_actor_n;
static const char *vs_names;                    /* the block names (inside vs_blob): vehsound_preload_actors reads them after the load */
static int vs_actor_loops;                      /* vehsound_set_actors: the actor loops come after the weapons, best effort (FIREFIGHT) */
static int vs_old_tiers;                        /* a version 1 or 2 file */
static uint32_t vs_block_first[64];            /* first sfx entry of a bank block, ~0u not resident */
static uint32_t vs_type_mask;                   /* FFVEH4: vehsound_set_types; 0 = the area rule */
static uint32_t vs_loaded_bytes;                /* what the last vehsound_load made resident; 0 after a refused load */
void vehsound_set_types(uint32_t mask) { vs_type_mask = mask; }
void vehsound_set_actors(int on) { vs_actor_loops = on != 0; }
static int vs_no_vehicles;                      /* #45: vehsound_set_no_vehicles, this BSP has no vehicle: its loops load, no vehicle one-shot and no horn */
void vehsound_set_no_vehicles(int on) { vs_no_vehicles = on != 0; }
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
static int vs_defer_shots;                      /* MULTIPLAYER (F15.aica): vehsound_defer_shots, the one-shots come last (vehsound_preload_shots) like a FIREFIGHT run's */
void vehsound_defer_shots(int on) { vs_defer_shots = on != 0; }
#define VS_DEFER vs_defer_shots
#else
#define VS_DEFER 0
#endif
/* An arena's own loops, one block for each imported vehicle (the Wraith): loaded
 * last, each only when it fits. The Banshee (vehl2) loads early with the other loops. */
static const char *const vs_late_blocks[] = { "vehl3" };
#define VS_LATE_COUNT ((uint32_t)(sizeof(vs_late_blocks) / sizeof(vs_late_blocks[0])))
static int vs_is_late_block(const char *name) {
    for (uint32_t k = 0; k < VS_LATE_COUNT; k++) {
        if (!strncmp(name, vs_late_blocks[k], 16))
            return 1;
    }
    return 0;
}
#define MASKED (vs_type_mask || vs_actor_loops)   /* FIREFIGHT: the loops are chosen by type, not by the area ("ff" is in no BSP) */
uint32_t vehsound_loaded_bytes(void) { return vs_loaded_bytes; }
static float vs_marker_pos[VEHSND_MAX_TYPES][VEHSND_MAX_ATT][3];
static vstate_t vs_states[MAX_STATES];
static cand_t vs_cand[MAX_CAND];                /* static: 336 rows are too many for the Dreamcast stack */
/* chan -1 = free. A zero-filled table would read as "channel 0 is mine" and vehsound_shutdown / vehsound_voice_count would act on it before any load. */
static voice_t vs_voices[VEHSND_VOICES] = {{-1, 0, -1}, {-1, 0, -1}};
static float vs_acc, vs_duck, vs_mute, vs_mute_goal;
static int vs_paused, vs_ready;
static int vs_horn_in = -1, vs_horn_loop = -1;   /* entry ids of the "in" and the loop clips; -1 = not resident (no horn) */
static int vs_horn_want, vs_horn_ticks;   /* held this frame (vehsound_horn), ticks since the press */
static float vs_horn_pos[3];

/* Machines and controls (DCVF version 3, docs/archive/audio/AUDIO.md "Machine and control loops"): the same attachments_new and function chain, the incoming values from
 * devices.c device_export_function_values :273-345; they share the 2 voices with the vehicles, ranked by the class priority first (sound_manager.c :2138-2166).
 * The marker offset of a machine's attachment is not applied (the loop sits at the placement origin). */

/* ---- the pieces ------------------------------------------------------------------------------------------------------------------------------ */
/* math/periodic_functions.c transition_function_build_table :357-415 (analytic here; OpenCE samples these into 8 bit tables). */
static float vs_transition(int kind, float v) {
    v = shz_clampf(v, 0.0f, 1.0f);
    switch (kind) {
    case 1: return shz_sqrtf(v);                        /* early */
    case 2: return shz_sqrtf(shz_sqrtf(v));             /* very early */
    case 3: return v * v;                               /* late */
    case 4: { float q = v * v; return q * q; }          /* very late */
    case 5: return (shz_sinf(v * 3.1415927f - 1.5707964f) + 1.0f) * 0.5f;   /* cosine */
    default: return v;                                  /* linear */
    }
}

static float vs_function_input(const float incoming[4], const vehsnd_fnstate_t *st, int ref) {
    /* objects.c OBJECT_INCOMING_FUNCTION_GET_VALUE :89-92: 1-4 incoming, 5-8 outgoing, anything else 0 */
    if (ref >= 1 && ref <= 4) return incoming[ref - 1];
    if (ref >= 5 && ref <= 8) return st->outgoing[ref - 5];
    return 0.0f;
}

void vehsound_eval_functions(const vehsnd_fn_t *f, int count, const float incoming[4], vehsnd_fnstate_t *st) {
    if (count > VEHSND_MAX_FN) count = VEHSND_MAX_FN;
    for (int i = 0; i < count; i++, f++) {
        int active = 1;
        float value = f->wave == 0 ? 1.0f : 0.0f;       /* periodic_function_evaluate: one = 1; zero = a table of zeros */
        if (f->scale_by) value *= vs_function_input(incoming, st, f->scale_by);
        if (f->flags & VEHSND_FN_INVERT) value = 1.0f - value;
        if (f->add) {
            value += vs_function_input(incoming, st, f->add);
            if (value > 1.0f) value = 1.0f;
        }
        if (f->scale_result) value *= vs_function_input(incoming, st, f->scale_result);
        float output = vs_transition(f->transition, value);
        if (f->scale > 0.0f) output *= f->scale;
        const float range = f->upper - f->lower;
        if (f->bounds == 2) {                            /* scale to fit bounds */
            output = output * range + f->lower;
            if (f->lower + REAL_EPSILON >= output) active = (f->flags & VEHSND_FN_ALWAYS_ACTIVE) != 0;
        } else {
            if (f->lower + REAL_EPSILON >= output) {
                output = f->lower;
                active = (f->flags & VEHSND_FN_ALWAYS_ACTIVE) != 0;
            }
            if (output > f->upper) output = f->upper;
            if (f->bounds == 1 && range > 0.0f) output = (output - f->lower) * shz_invf(range);   /* clip and normalize */
        }
        if (f->turn_off >= 0 && f->turn_off < VEHSND_MAX_FN && !(st->active >> f->turn_off & 1u)) active = 0;
        if (f->flags & VEHSND_FN_ADDITIVE) output = shz_fmodf(output + st->outgoing[i], 1.0f);
        st->outgoing[i] = output;
        if (active) st->active |= (uint8_t)(1u << i); else st->active &= (uint8_t)~(1u << i);
    }
}

int vehsound_function_value(const vehsnd_fnstate_t *st, int function, float *scale) {
    if (function < 0) { *scale = 1.0f; return 1; }      /* object_get_function_value: NONE = always audible at scale 1 */
    if (function >= VEHSND_MAX_FN) { *scale = 0.0f; return 0; }
    *scale = st->outgoing[function];
    return (st->active >> function & 1u) != 0;
}

float vehsound_limit_pitch(float desired, float old, float bend) {
    if (bend == 0.0f || desired == old) return desired;
    if (desired > old) return desired < old * bend ? desired : old * bend;
    return desired > old * shz_invf(bend) ? desired : old * shz_invf(bend);
}

float vehsound_mode_value(int mode, const vehsnd_in_t *in) {
    const float fwd = in->max_fwd > 0.0f ? in->max_fwd : 1.0e-6f, rev = in->max_rev > 0.0f ? in->max_rev : 1.0e-6f;
    const float maximum = fwd > rev ? fwd : rev;
    float r = 0.0f;
    switch (mode) {
    case VEHSND_VEH_SPEED_ABSOLUTE: r = shz_fabsf(in->speed) / maximum; break;
    case VEHSND_VEH_SPEED_FORWARD: r = (in->speed < 0.0f ? 0.0f : in->speed) / fwd; break;
    case VEHSND_VEH_SPEED_BACKWARD: r = shz_fabsf(in->speed > 0.0f ? 0.0f : in->speed) / rev; break;
    case VEHSND_VEH_CROUCH: r = (in->flags >> 2 & 1u) ? 1.0f : 0.0f; break;
    case VEHSND_VEH_JUMP: r = (in->flags >> 3 & 1u) ? 1.0f : 0.0f; break;
    case VEHSND_VEH_HOVER: r = in->hover; break;
    case VEHSND_VEH_THRUST: r = in->thrust; break;
    case VEHSND_VEH_ENGINE_HACK: {                      /* the speed blend: the ground speed on the ground, the commanded speed in the air */
        const float dot_speed = shz_fabsf(in->vel_forward) / maximum, forward_value = shz_fabsf(in->speed) / fwd;
        const float blend = shz_clampf(((float)in->airborne_ticks * 0.2f + 1.0f) * 0.5f, 0.0f, 1.0f);
        r = shz_lerpf(dot_speed, forward_value, blend);
        break;
    }
    case VEHSND_VEH_BOOST: r = (in->vel_mag / fwd * in->thrust - 0.05f) * (1.0f / (0.9f - 0.05f)); break;
    default: break;                                     /* the baker refuses a sound function that reads any other mode */
    }
    return shz_clampf(r, 0.0f, 1.0f);
}

float vehsound_device_mode_value(int mode, const vehsnd_in_t *in) {
    float r = 0.0f;
    switch (mode) {
    case VEHSND_DEV_POWER: r = in->dev_power; break;
    case VEHSND_DEV_CHANGE_IN_POWER: r = in->dev_power_change; break;
    case VEHSND_DEV_POSITION: r = in->dev_position; break;
    case VEHSND_DEV_CHANGE_IN_POSITION: r = in->dev_position_change; break;
    case VEHSND_DEV_DELAY: r = in->dev_delay; break;
    default: break;                                     /* locked and none: 0 (the baker refuses a chain that reads locked) */
    }
    return shz_clampf(r, 0.0f, 1.0f);
}

void vehsound_sample(const dcvh_type_t *t, const vehicle_t *v, vehsnd_in_t *o) {
    dce_memset(o, 0, sizeof(*o));
    o->max_fwd = shz_fabsf(t->max_fwd);
    o->max_rev = shz_fabsf(t->max_rev);
    o->vehicle_type = t->vehicle_type;
    o->flags = v->flags;
    o->turn_rate_raw = t->turn_rate * (180.0f / 3.14159265f);   /* the exporter converts the tag's number as degrees; a fighter's code divides by the number itself */
    shz_vec3_t forward = shz_vec3_init(v->forward[0], v->forward[1], v->forward[2]), vel = shz_vec3_init(v->vel[0], v->vel[1], v->vel[2]);
    o->vel_forward = shz_vec3_dot(vel, forward);
    o->vel_mag = shz_vec3_magnitude(vel);   /* zero-safe for a parked vehicle: shz_sqrtf inside (tests/test_zero_vector.py) */
    if (vehicle_type_simulated(t)) {
        o->seat_power[0] = v->seat_power[0];
        o->seat_power[1] = v->seat_power[1];
        o->speed = v->speed;
        o->airborne_ticks = (uint8_t)v->airborne_ticks;
        return;
    }
    /* a path ship: no solver speed, no seat power */
    o->kinematic = 1;
    o->speed = o->vel_forward;
    o->airborne_ticks = 255;                            /* compute_airborne_ticks :895-925: it never touches the ground */
    o->seat_power[0] = (v->driver >= 0 || v->pilot == VEH_PILOT_SEATED ||
                        (t->vehicle_type != 5 && (v->path_state == VEH_PATH_PLAY || (v->flags & VEH_F_HOVER)))) ? 1.0f : 0.0f;
}

void vehsound_sample_path(const dcvh_type_t *t, const float forward[3], const float vel[3], int powered, vehsnd_in_t *o) {
    dce_memset(o, 0, sizeof(*o));
    o->max_fwd = shz_fabsf(t->max_fwd);
    o->max_rev = shz_fabsf(t->max_rev);
    o->vehicle_type = t->vehicle_type;
    o->turn_rate_raw = t->turn_rate * (180.0f / 3.14159265f);   /* as vehsound_sample */
    const shz_vec3_t f = shz_vec3_init(forward[0], forward[1], forward[2]), v = shz_vec3_init(vel[0], vel[1], vel[2]);
    o->vel_forward = shz_vec3_dot(v, f);
    o->vel_mag = shz_vec3_magnitude(v);
    o->kinematic = 1;                                   /* the path branch of vehsound_sample: speed = the forward part of the velocity, never on the ground */
    o->speed = o->vel_forward;
    o->airborne_ticks = 255;
    o->seat_power[0] = powered ? 1.0f : 0.0f;
}

void vehsound_track_ship(vehsnd_track_t *t, const float pos[3], float tick, float max_fwd) {
    if (!t->live || tick < t->tick) {                   /* first frame, or the scene restarted: no motion known */
        dce_memset(t->vel, 0, sizeof(t->vel));
    } else {
        const float dt = tick - t->tick;
        if (dt < VEHSND_SHIP_MIN_TICKS) return;         /* too close to the last sample: keep it (position and tick stay) */
        const shz_vec3_t d = shz_vec3_init(pos[0] - t->pos[0], pos[1] - t->pos[1], pos[2] - t->pos[2]);
        const float top = shz_fabsf(max_fwd);   /* the sign is ignored, as vehsound_sample_path does */
        const float reach = VEHSND_SHIP_JUMP * (top > 0.0f ? top : 1.0f) * dt;
        if (shz_vec3_magnitude_sqr(d) > reach * reach) dce_memset(t->vel, 0, sizeof(t->vel));
        else {
            const float k = shz_invf(dt);
            t->vel[0] = d.x * k; t->vel[1] = d.y * k; t->vel[2] = d.z * k;
        }
    }
    dce_memcpy(t->pos, pos, sizeof(t->pos));
    t->tick = tick;
    t->live = 1;
}

/* update_human_plane_physics :1517-1524 and update_alien_fighter_physics_new :1017-1033 for a ship that has no solver. Flag 1 (the hover hold) skips
 * the whole physics block in OpenCE, so hover and thrust keep their last values. */
static void vs_derive_flight(vstate_t *st, const vehsnd_in_t *in) {
    if (in->flags & VEH_F_HOVER) return;
    const float seat = in->seat_power[0];
    if (in->vehicle_type == 3 && in->max_fwd > 0.0f) {
        float throttle = shz_clampf(in->speed, 0.0f, in->max_fwd) / in->max_fwd;
        throttle *= throttle;
        float factor = !(in->flags & VEH_F_CROUCH) ? ((in->flags & VEH_F_BRAKE) ? 1.0f : 0.75f) : 0.25f;
        factor *= 1.0f - throttle;
        st->hover = approach(st->hover, factor * seat, HOVER_STEP);
        st->thrust = throttle * seat;
    } else if (in->vehicle_type == 5 && in->turn_rate_raw > 0.0f) {
        const float spin = st->spin * shz_invf(in->turn_rate_raw);
        float delta;
        if (spin > st->thrust) {
            const float k = 1.0f - st->thrust;
            delta = shz_clampf(k * k * 0.2f, 0.01f, 0.05f);
            if (spin - st->thrust < delta) delta = spin - st->thrust;
        } else {
            delta = -(st->thrust * st->thrust * 0.05f > 0.005f ? st->thrust * st->thrust * 0.05f : 0.005f);
            if (spin - st->thrust > delta) delta = spin - st->thrust;
        }
        st->thrust = shz_clampf(st->thrust + delta, 0.0f, 1.0f);
    }
}

static void vs_model_to_world(const vehsnd_source_t *s, const float local[3], float out[3]) {
    shz_vec3_t l = shz_vec3_init(local[0], local[1], local[2]);
    out[0] = s->origin[0] + shz_vec3_dot(shz_vec3_init(s->r[0], s->r[1], s->r[2]), l);
    out[1] = s->origin[1] + shz_vec3_dot(shz_vec3_init(s->r[3], s->r[4], s->r[5]), l);
    out[2] = s->origin[2] + shz_vec3_dot(shz_vec3_init(s->r[6], s->r[7], s->r[8]), l);
}

/* ---- one 30 Hz tick of one vehicle's state ---- */
static void vs_state_tick(vstate_t *st, const vehsnd_type_t *ty, const vehsnd_in_t *src_in) {
    vehsnd_in_t in = *src_in;
    if (in.kinematic) {
        vs_derive_flight(st, &in);
        in.hover = st->hover;
        in.thrust = st->thrust;
    }
    float incoming[4];
    for (int i = 0; i < 4; i++) {                       /* object, unit, vehicle write the same slot; the vehicle's wins (nothing here sets two) */
        float v = 0.0f;
        if (ty->vehicle_type == VEHSND_VT_MACHINE) {    /* a device: its own mode of incoming value i (devices.c device_export_function_values) */
            incoming[i] = vehsound_device_mode_value(ty->modes[i][2], &in);
            continue;
        }
        if (ty->vehicle_type == VEHSND_VT_ACTOR) {      /* a biped: object, unit and biped modes of incoming value i */
            incoming[i] = vehsound_actor_mode_value(ty->modes[i], &in);
            continue;
        }
        if (ty->modes[i][1] == VEHSND_UNIT_DRIVER_SEAT_POWER) v = in.seat_power[0];
        else if (ty->modes[i][1] == VEHSND_UNIT_GUNNER_SEAT_POWER) v = in.seat_power[1];
        if (ty->modes[i][2]) v = vehsound_mode_value(ty->modes[i][2], &in);
        incoming[i] = v;
    }
    vehsound_eval_functions(&vs_fns[ty->fn_first], ty->fn_count, incoming, &st->fn);
    for (unsigned a = 0; a < ty->att_count; a++) {
        const vehsnd_att_t *at = &vs_atts[ty->att_first + a];
        att_state_t *as = &st->att[a];
        float scale = 1.0f;
        const int audible = at->function >= 0 && (unsigned)at->function >= ty->fn_count ? 0 : vehsound_function_value(&st->fn, at->function, &scale);
        const int fade_in = (at->track_flags & VEHSND_TRACK_FADE_IN) && at->fade_in > 0.0f;
        if (!as->init) {
            as->act = (audible && !fade_in) ? 1.0f : 0.0f;
            as->range = 0.0f;
            as->pitch = (at->one_pitch - at->zero_pitch) * scale + at->zero_pitch;
            as->init = 1;
        }
        const float up = fade_in ? shz_invf(at->fade_in * 30.0f) : 1.0f, down = at->fade_out > 0.0f ? shz_invf(at->fade_out * 30.0f) : 1.0f;
        as->act = approach(as->act, audible ? 1.0f : 0.0f, audible ? up : down);
        as->range = approach(as->range, as->in_range ? 1.0f : 0.0f, as->in_range ? 1.0f / RANGE_FADE_IN_TICKS : 1.0f / RANGE_FADE_OUT_TICKS);
        as->scale = scale;
        as->audible = (uint8_t)audible;
        as->pitch = vehsound_limit_pitch((at->one_pitch - at->zero_pitch) * scale + at->zero_pitch, as->pitch, at->max_bend);
    }
}

static vstate_t *vs_state_for(uint32_t serial) {
    vstate_t *free_slot = NULL;
    for (int i = 0; i < MAX_STATES; i++) {
        if (vs_states[i].inuse && vs_states[i].serial == serial) return &vs_states[i];
        if (!vs_states[i].inuse && !free_slot) free_slot = &vs_states[i];
    }
    if (!free_slot) return NULL;
    dce_memset(free_slot, 0, sizeof(*free_slot));
    free_slot->inuse = 1;
    free_slot->serial = serial;
    return free_slot;
}

/* ---- voices ---- */
static int vs_loop_entry(int loop) {
    if (loop < 0 || (uint32_t)loop >= vs_loop_rows) return -1;
    const vehsnd_loop_t *l = &vs_loops[loop];
    if (l->block >= vs_block_rows || vs_block_first[l->block] == ~0u) return -1;
    return (int)(vs_block_first[l->block] + l->entry);
}

#if defined(SERIAL_VERBOSE) && SERIAL_VERBOSE
static vehsnd_probe_t vs_probe;
void vehsound_probe(uint32_t serial, vehsnd_probe_t *out) {
    *out = vs_probe; out->ready = (uint8_t)vs_ready; out->paused = (uint8_t)vs_paused; out->mute = vs_mute; out->duck = vs_duck;
    out->has_state = out->audible = out->in_range = 0; out->act = out->range = out->scale = out->pitch = 0.0f;
    for (int i = 0; i < MAX_STATES; i++)
        if (vs_states[i].inuse && vs_states[i].serial == serial) {
            const att_state_t *a = &vs_states[i].att[0];
            out->has_state = 1; out->audible = a->audible; out->in_range = a->in_range; out->act = a->act; out->range = a->range; out->scale = a->scale; out->pitch = a->pitch;
        }
}
#define VS_PROBE(x) (x)
static int vs_voice_rows;   /* #202 (Lead): a loop voice that starts or stops, one serial row each, 24 a boot */
#define VS_VOICE_ROW(...) do { if (vs_voice_rows < 24) { vs_voice_rows++; printf(__VA_ARGS__); } } while (0)
#else
#define VS_PROBE(x) ((void)0)
#define VS_VOICE_ROW(...) ((void)0)
#endif

static voice_t *vs_voice_of(uint32_t serial, int att) {
    for (int i = 0; i < VEHSND_VOICES; i++)
        if (vs_voices[i].chan >= 0 && vs_voices[i].serial == serial && vs_voices[i].att == att) return &vs_voices[i];
    return NULL;
}

static void vs_voice_release(voice_t *v) {
    if (v->chan >= 0) VS_VOICE_ROW("VEHSND voice stop: serial %08lx att %d chan %d\n", (unsigned long)v->serial, v->att, v->chan);
    if (v->chan >= 0) sfx_loop_stop(v->chan);   /* ramps to 0, then keys off */
    v->chan = -1;
    v->serial = 0;
    v->att = -1;
}

/* ---- public ---- */
static void vs_free_tables(void) {
    free(vs_blob);
    vs_blob = NULL;
    vs_types = NULL; vs_atts = NULL; vs_fns = NULL; vs_loops = NULL; vs_shots = NULL; vs_machs = NULL;
    vs_type_rows = vs_att_rows = vs_loop_rows = vs_block_rows = vs_mach_rows = vs_mach_n = vs_actor_n = 0;
    vs_names = NULL;
}

unsigned vehsound_machine_count(void) { return vs_ready ? vs_mach_n : 0; }
unsigned vehsound_actor_count(void) { return vs_ready ? vs_actor_n : 0; }

static int vs_row_type(uint32_t key, uint8_t vehicle_type) {
    if (!vs_ready) return -1;
    for (uint32_t i = 0; i < vs_mach_rows; i++)
        if (vs_machs[i].object == key && vs_types[vs_machs[i].type].vehicle_type == vehicle_type) return vs_machs[i].type;
    return -1;
}
int vehsound_machine_type(uint32_t tag) { return vs_row_type(tag, VEHSND_VT_MACHINE); }
int vehsound_actor_type(uint32_t model_tag) { return vs_row_type(model_tag, VEHSND_VT_ACTOR); }

/* An actor type's incoming value: OpenCE writes the slot from the object function (objects.c :2362 alive), then the unit's (units.c :1154 aiming change), then the biped's (bipeds.c :982 flying
 * speed); a mode that is `none` leaves it. */
float vehsound_actor_mode_value(const uint8_t modes[3], const vehsnd_in_t *in) {
    float r = 0.0f;
    if (modes[0] == VEHSND_OBJ_ALIVE) r = in->actor_alive;
    if (modes[1] == VEHSND_UNIT_AIMING_CHANGE) r = in->actor_aim_change;
    if (modes[2] == VEHSND_BIPED_FLYING_VELOCITY) r = in->actor_fly;
    return shz_clampf(r, 0.0f, 1.0f);   /* the baker refuses a sound function that reads any other mode */
}

int vehsound_machine_reach(unsigned type, const float cam[3], const float pos[3]) {
    if (!vs_ready || type >= vs_type_rows) return 0;
    const vehsnd_type_t *ty = &vs_types[type];
    float reach = 0.0f;
    for (unsigned a = 0; a < ty->att_count; a++) {
        const vehsnd_att_t *at = &vs_atts[ty->att_first + a];
        if (at->loop >= 0 && at->max_dist > reach) reach = at->max_dist;
    }
    return distance3(cam, pos) <= reach + MACHINE_REACH_MARGIN;
}

static int vs_tier(const vehsnd_att_t *at) { return vs_old_tiers ? OLD_TIER : at->tier; }

void vehsound_shutdown(void) {
    for (int i = 0; i < VEHSND_VOICES; i++) {
        if (vs_voices[i].chan >= 0) sfx_loop_kill(vs_voices[i].chan);
        vs_voices[i].chan = -1;
        vs_voices[i].serial = 0;
        vs_voices[i].att = -1;
    }
    vs_free_tables();
    dce_memset(vs_states, 0, sizeof(vs_states));
    vs_ready = 0;
    vs_acc = 0.0f;
    vs_horn_in = vs_horn_loop = -1;
    vs_horn_want = vs_horn_ticks = 0;
}

static int vs_section_ok(size_t size, uint32_t off, uint32_t count, size_t row) {
    return off >= sizeof(vehsnd_header_t) && off <= size && (off & 3u) == 0 && (size_t)count * row <= size - off;
}

/* The suspension and crash one-shots: pinned like the weapons (sfx_play plays resident clips only); a tag many types share loads once. With a mask, the masked types'
 * only (FFVEH4). Returns the bytes they made resident. */
static uint32_t vs_preload_shots(void) {
    if (!vs_shots) return 0;
    const uint32_t before = sfx_resident_bytes();
    for (uint32_t i = 0; i < 2u * vs_type_rows; i++) {
        if (MASKED && (i / 2u >= 32u || !(vs_type_mask >> (i / 2u) & 1u))) continue;   /* actor loops alone (mask 0): no vehicle one-shot at all */
        uint32_t tag = vs_shots[i].tag, earlier = 0;
        for (uint32_t k = 0; k < i; k++) if (vs_shots[k].tag == tag) earlier = 1;
        if (tag != 0xFFFFFFFFu && !earlier) sfx_preload(tag);
    }
    return sfx_resident_bytes() - before;
}

#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
/* A block name is 16 characters; the copy keeps its NUL too. */
#define VS_LATE_NAME_BUF 17
/* The first late block the last preload refused, as its name; empty when none. */
static char vs_late_refused[VS_LATE_NAME_BUF];
/* One late block (row `i` of the table's block names): whole, only when the AICA budget keeps
 * `headroom` bytes free afterwards. *bytes is what it made resident. */
static int vs_preload_late_row(uint32_t i, uint32_t headroom, uint32_t *bytes) {
    char name[17];
    dce_memcpy(name, vs_names + 16 * (size_t)i, 16);
    name[16] = 0;
    sfx_block_t blk;
    const int index = sfx_block_find(name, &blk);
    if (index < 0 || !sfx_block_in_area((uint32_t)index))
        return VEHSND_LATE_NONE;
    const uint32_t before = sfx_resident_bytes();
    sfx_set_preload_headroom(headroom);
    const int loaded = sfx_preload_block(blk.first, blk.count) > 0;
    sfx_set_preload_headroom(0);
    if (!loaded) {
        if (!vs_late_refused[0])
            dce_memcpy(vs_late_refused, name, sizeof(name));
        return VEHSND_LATE_REFUSED;
    }
    vs_block_first[i] = blk.first;
    *bytes = sfx_resident_bytes() - before;
    vs_loaded_bytes += *bytes;
    return VEHSND_LATE_LOADED;
}

/* The blocks of the arena's own loops, after every other sound. LOADED: at least one made room
 * and none was refused; REFUSED: one did not fit (the others stay); *bytes is the total. */
int vehsound_preload_late(uint32_t headroom, uint32_t *bytes) {
    *bytes = 0;
    vs_late_refused[0] = 0;
    int state = VEHSND_LATE_NONE;
    if (!vs_ready || !vs_names)
        return state;
    for (uint32_t i = 0; i < vs_block_rows; i++) {
        if (!vs_is_late_block(vs_names + 16 * (size_t)i))
            continue;
        uint32_t got = 0;
        const int row = vs_preload_late_row(i, headroom, &got);
        *bytes += got;
        if (row == VEHSND_LATE_REFUSED)
            state = VEHSND_LATE_REFUSED;
        else if (row == VEHSND_LATE_LOADED && state == VEHSND_LATE_NONE)
            state = VEHSND_LATE_LOADED;
    }
    return state;
}
/* The late block the last vehsound_preload_late refused, NULL when none. */
const char *vehsound_late_refused(void) {
    return vs_late_refused[0] ? vs_late_refused : NULL;
}
#endif

uint32_t vehsound_preload_shots(void) {
    if (!vs_ready || !(MASKED || VS_DEFER)) return 0;   /* the area rule (mask 0) preloaded them in vehsound_load */
    const uint32_t bytes = vs_preload_shots();
    vs_loaded_bytes += bytes;
    return bytes;
}

/* One loop entry resident (its block's base recorded for vs_loop_entry); 0 when the sfx index does not know it or the AICA budget has no room. */
static int vs_preload_loop(const char *names, const vehsnd_loop_t *l) {
    char name[17];
    dce_memcpy(name, names + 16 * (size_t)l->block, 16);
    name[16] = 0;
    sfx_block_t blk;
    if (sfx_block_find(name, &blk) < 0 || l->entry >= blk.count || sfx_preload_block(blk.first + l->entry, 1) <= 0) return 0;
    vs_block_first[l->block] = blk.first;   /* the block's base: vs_loop_entry adds the entry; an entry not loaded plays nothing */
    return 1;
}

/* The sentinel hum loops of a FIREFIGHT run (vehsound_set_actors), after the weapons and the vehicle clips: each entry only when the AICA budget still has room for it. */
uint32_t vehsound_preload_actors(void) {
    if (!vs_ready || !vs_actor_loops || !vs_actor_n || !vs_names) return 0;
    const uint32_t before = sfx_resident_bytes();
    for (uint32_t t = 0; t < vs_type_rows; t++) {
        if (vs_types[t].vehicle_type != VEHSND_VT_ACTOR) continue;
        for (unsigned a = 0; a < vs_types[t].att_count; a++) {
            const int loop = vs_atts[vs_types[t].att_first + a].loop;
            if (loop >= 0) vs_preload_loop(vs_names, &vs_loops[loop]);
        }
    }
    const uint32_t after = sfx_resident_bytes(), bytes = after > before ? after - before : 0;   /* a preload can evict an unpinned clip: never a wrapped difference */
    vs_loaded_bytes += bytes;
    return bytes;
}

int vehsound_load(const char *path, vehsound_marker_fn marker_local, void *user) {
    vs_loaded_bytes = 0;
    vehsound_shutdown();
    for (int i = 0; i < VEHSND_VOICES; i++) { vs_voices[i].chan = -1; vs_voices[i].att = -1; }
    vs_duck = 1.0f; vs_mute = vs_mute_goal = 1.0f; vs_paused = 0; vs_acc = 0.0f;
    vs_horn_in = vs_horn_loop = -1; vs_horn_want = vs_horn_ticks = 0;
    dce_memset(vs_marker_pos, 0, sizeof(vs_marker_pos));
    if (!path) return -1;
    FILE *f = sh4der_asset_fopen(path, "rb");
    if (!f) return -1;
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (size < (long)sizeof(vehsnd_header_t) || size > 64 * 1024 || !(vs_blob = malloc((size_t)size + 4))) { fclose(f); vs_free_tables(); return -1; }
    int ok = loading_read(f, 0, vs_blob, (size_t)size);
    fclose(f);
    if (!ok) goto fail;
    vehsnd_header_t h;
    dce_memcpy(&h, vs_blob, sizeof(h));
    if (memcmp(h.magic, "DCVF", 4) || h.version < 1 || h.version > 3 || h.type_count > VEHSND_MAX_TYPES || h.block_count > 64) goto fail;
    uint32_t off_shots = 0, off_mach = 0, mach_count = 0;
    vs_old_tiers = h.version < 3;
    if (h.version >= 2) {   /* the sixth offset follows the version 1 header; version 3 adds the machine table (offset, count) */
        const size_t head = sizeof(h) + (h.version == 3 ? 12 : 4);
        if ((size_t)size < head) goto fail;
        dce_memcpy(&off_shots, vs_blob + sizeof(h), 4);
        if (off_shots < head || !vs_section_ok((size_t)size, off_shots, 2u * h.type_count, sizeof(vehsnd_shot_t))) goto fail;
        if (h.version == 3) {
            dce_memcpy(&off_mach, vs_blob + sizeof(h) + 4, 4);
            dce_memcpy(&mach_count, vs_blob + sizeof(h) + 8, 4);
            if (off_mach < head || mach_count > 4096 || !vs_section_ok((size_t)size, off_mach, mach_count, sizeof(vehsnd_mach_t))) goto fail;
        }
    }
    if (!vs_section_ok((size_t)size, h.off_types, h.type_count, sizeof(vehsnd_type_t)) || !vs_section_ok((size_t)size, h.off_atts, h.att_count, sizeof(vehsnd_att_t)) ||
        !vs_section_ok((size_t)size, h.off_fns, h.fn_count, sizeof(vehsnd_fn_t)) || !vs_section_ok((size_t)size, h.off_loops, h.loop_count, sizeof(vehsnd_loop_t)) ||
        !vs_section_ok((size_t)size, h.off_blocks, h.block_count, 16))
        goto fail;
    vs_types = (const vehsnd_type_t *)(vs_blob + h.off_types);
    vs_atts = (const vehsnd_att_t *)(vs_blob + h.off_atts);
    vs_fns = (const vehsnd_fn_t *)(vs_blob + h.off_fns);
    vs_loops = (const vehsnd_loop_t *)(vs_blob + h.off_loops);
    vs_shots = off_shots ? (const vehsnd_shot_t *)(vs_blob + off_shots) : NULL;
    vs_machs = off_mach ? (const vehsnd_mach_t *)(vs_blob + off_mach) : NULL;
    vs_mach_rows = mach_count;
    vs_mach_n = vs_actor_n = 0;
    for (uint32_t i = 0; i < mach_count; i++) {   /* a row names a machine type or an actor type, never a vehicle's */
        if (vs_machs[i].type >= h.type_count) goto fail;
        const uint8_t vt = ((const vehsnd_type_t *)(vs_blob + h.off_types))[vs_machs[i].type].vehicle_type;
        if (vt != VEHSND_VT_MACHINE && vt != VEHSND_VT_ACTOR) goto fail;
        if (vt == VEHSND_VT_MACHINE) vs_mach_n++; else vs_actor_n++;
    }
    vs_type_rows = h.type_count; vs_att_rows = h.att_count; vs_loop_rows = h.loop_count; vs_block_rows = h.block_count;
    for (uint32_t i = 0; i < vs_type_rows; i++) {
        const vehsnd_type_t *t = &vs_types[i];
        if (t->att_count > VEHSND_MAX_ATT || t->fn_count > VEHSND_MAX_FN || (uint32_t)t->att_first + t->att_count > vs_att_rows ||
            (uint32_t)t->fn_first + t->fn_count > h.fn_count)
            goto fail;
        for (unsigned a = 0; a < t->att_count; a++) {
            const vehsnd_att_t *at = &vs_atts[t->att_first + a];
            if (at->loop < -1 || (at->loop >= 0 && (uint32_t)at->loop >= vs_loop_rows) || at->function < -1 || at->function >= (int)t->fn_count) goto fail;
            if (!(at->natural_pitch > 0.0f) || !(at->max_dist >= 0.0f) || !(at->min_dist >= 0.0f)) goto fail;
        }
        for (unsigned k = 0; k < t->fn_count; k++) {
            const vehsnd_fn_t *fn = &vs_fns[t->fn_first + k];
            if (fn->scale_by < 0 || fn->scale_by > 8 || fn->add < 0 || fn->add > 8 || fn->scale_result < 0 || fn->scale_result > 8 || fn->turn_off >= (int)t->fn_count) goto fail;
        }
    }
    for (uint32_t i = 0; i < vs_loop_rows; i++)
        if (vs_loops[i].block >= vs_block_rows) goto fail;
    for (uint32_t i = 0; i < vs_block_rows; i++) vs_block_first[i] = ~0u;
    /* this BSP's loop blocks: the sfx index names them (vehl<n>); one sequential read each, pinned until the next sfx_enter_area */
    const char *names = (const char *)(vs_blob + h.off_blocks);
    vs_names = names;
    int resident = 0;
    const uint32_t bytes_before = sfx_resident_bytes();
    if (MASKED) {   /* FFVEH4: the loop entries of the masked types only, in any area (the actor loops: vehsound_preload_actors, after the weapons) */
        for (uint32_t t = 0; t < vs_type_rows && t < 32; t++) {
            if (!(vs_type_mask >> t & 1u)) continue;
            for (unsigned a = 0; a < vs_types[t].att_count; a++) {
                const int loop = vs_atts[vs_types[t].att_first + a].loop;
                if (loop >= 0) resident += vs_preload_loop(names, &vs_loops[loop]);
            }
        }
    }
    for (uint32_t i = 0; i < vs_block_rows && !MASKED; i++) {
        char name[17];
        dce_memcpy(name, names + 16 * (size_t)i, 16);
        name[16] = 0;
        sfx_block_t blk;
        if (VS_DEFER && vs_is_late_block(name))
            continue;
        int bi = sfx_block_find(name, &blk);
        if (bi >= 0 && sfx_block_in_area((uint32_t)bi) && sfx_preload_block(blk.first, blk.count) > 0) {
            vs_block_first[i] = blk.first;
            resident++;
        }
    }
    if (!resident && !(vs_actor_loops && vs_actor_n)) goto fail;   /* no vehicle of this BSP has a clip: nothing to play (the sentinels' come later, vehsound_preload_actors) */
    if (!MASKED && !VS_DEFER && !vs_no_vehicles) vs_preload_shots();                    /* 9c FFVSND: with a mask the loops come first and the one-shots last (vehsound_preload_shots) */
    if (marker_local)
        for (uint32_t i = 0; i < vs_type_rows; i++)
            for (unsigned a = 0; a < vs_types[i].att_count; a++) {
                const int m = vs_atts[vs_types[i].att_first + a].marker;
                if (m >= 0) marker_local(user, i, m, vs_marker_pos[i][a]);
            }
    {   /* Halo: DCE DEPARTURE horn: its two clips by name, both or none (a missing block = no horn, the game runs silent of it) */
        sfx_block_t hi, hl;
        /* not with a mask or the actor loops (FIREFIGHT, Halo: DCE DEPARTURE): the horn's 1.3 KB of "in" would take the one clip the AICA budget leaves
         * for a sentinel hum (vehsound_preload_actors runs after this load); the Warthog's horn is a campaign sound there (docs/archive/audio/AUDIO.md) */
        /* both blocks are found before either is preloaded: a set with one block missing keeps the other's AICA bytes free. A budget that holds "in" but not
         * the loop still leaves "in" resident (no unload here); the horn then stays off (vs_horn_loop < 0 below) and the bytes are the known residual. */
        if (!MASKED && !vs_no_vehicles && sfx_block_find(HORN_IN_BLOCK, &hi) >= 0 && hi.count == 1 && sfx_block_find(HORN_LOOP_BLOCK, &hl) >= 0 && hl.count == 1 &&
            sfx_preload_block(hi.first, 1) == 1 && sfx_preload_block(hl.first, 1) == 1) {
            vs_horn_in = (int)hi.first;
            vs_horn_loop = (int)hl.first;
        }
    }
    vs_loaded_bytes = sfx_resident_bytes() - bytes_before;
    vs_ready = 1;
    return 0;
fail:
    vs_free_tables();
    return -1;
}

void vehsound_horn(int want, const float pos[3]) {
    vs_horn_want = want != 0;
    if (pos) dce_memcpy(vs_horn_pos, pos, sizeof(vs_horn_pos));
}

int vehsound_horn_loaded(void) { return vs_ready && vs_horn_in >= 0 && vs_horn_loop >= 0; }

void vehsound_play_shot(unsigned type, int kind, float scale, const float pos[3], const ambient_view_t *view) {
    if (!vs_ready || !vs_shots || type >= vs_type_rows || kind < 0 || kind > 1 || vs_paused) return;
    const vehsnd_shot_t *sh = &vs_shots[2u * type + (unsigned)kind];
    if (sh->tag == 0xFFFFFFFFu) return;
    float d = distance3(view->cam, pos);
    if (sh->max_dist > 0.0f && d > sh->max_dist) return;
    /* object_impulse_sound_new at the impulse scale: the sound's scale modifiers lerp the gain (sound_manager.c, as the loops' zero / one gain) */
    float s = shz_saturatef(scale);
    float g = sh->gain * ((sh->one_gain - sh->zero_gain) * s + sh->zero_gain) * distance_law(d, sh->min_dist) * vs_duck * vs_mute;
    int vol = to_volume(g);
    if (vol > 0) sfx_play(sh->tag, vol, pan_toward(view->cam, view->right, pos, sh->min_dist));
}

void vehsound_set_paused(int p) {
    if (!vs_ready) return;
    p = p != 0;
    if (p == vs_paused) return;
    vs_paused = p;
    if (p) {   /* silent now, phase kept */
        vs_mute = vs_mute_goal = 0.0f;
        /* the horn loop stops (sfx_loop_stop ramps it out, the voice is freed): a mute would leave it keyed on. The "in" one-shot (0.24 s) is not stopped:
         * its channel is reused by the next one-shot, so it cannot be named safely; it finishes through the pause. On resume a still-held horn restarts the loop. */
        for (int i = 0; i < VEHSND_VOICES; i++)
            if (vs_voices[i].chan >= 0 && vs_voices[i].serial == HORN_SERIAL) vs_voice_release(&vs_voices[i]);
        for (int i = 0; i < VEHSND_VOICES; i++)
            if (vs_voices[i].chan >= 0) sfx_loop_set(vs_voices[i].chan, 0, 128);
        /* vehsound_update does not run while paused: run the ramp of the loops already told to stop out now */
        for (int i = 0; i < 2 + 255 / SFX_LOOP_RAMP_STEP + 2 && sfx_loop_update() > 0; i++) {}
    } else {
        vs_mute_goal = 1.0f;
        vs_acc = 0.0f;
    }
}

uint32_t vehsound_voice_count(void) {
    uint32_t n = 0;
    for (int i = 0; i < VEHSND_VOICES; i++) n += vs_voices[i].chan >= 0;
    return n;
}

void vehsound_update(float dt, const ambient_view_t *view, const vehsnd_source_t *src, int count) {
    VS_PROBE(vs_probe.sources = (uint16_t)count);
    if (!vs_ready || !view || vs_paused) return;
    vs_acc += dt;
    int steps = (int)(vs_acc * 30.0f + 0.001f);            /* 1/30 s added thirty times must give thirty ticks */
    if (steps <= 0) return;
    VS_PROBE((vs_probe.typed = vs_probe.entries = vs_probe.start_fail = 0, vs_probe.best_eff = 0.0f));
    vs_acc = steps > MAX_STEPS ? 0.0f : vs_acc - (float)steps / 30.0f;
    if (steps > MAX_STEPS) steps = MAX_STEPS;
    const float duck_goal = view->dialogue ? DUCK_GAIN : 1.0f;
    vs_duck = approach(vs_duck, duck_goal, (duck_goal < vs_duck ? DUCK_DOWN : DUCK_UP) * (float)steps);
    vs_mute = approach(vs_mute, vs_mute_goal, MUTE_STEP * (float)steps);
    // the class gains move in sndclass_frame (level.c ambient_frame), once per frame for every sound the sfx module plays

    for (int i = 0; i < MAX_STATES; i++) vs_states[i].used = 0;
    cand_t *cand = vs_cand;
    int n = 0;
    for (int si = 0; si < count && si < VEHSND_MAX_SOURCES; si++) {
        const vehsnd_source_t *s = &src[si];
        if (s->type >= vs_type_rows) continue;
        const vehsnd_type_t *ty = &vs_types[s->type];
        if (!ty->att_count) continue;
        VS_PROBE(vs_probe.typed++);
        if ((ty->vehicle_type == VEHSND_VT_MACHINE || ty->vehicle_type == VEHSND_VT_ACTOR) && !vehsound_machine_reach(s->type, view->cam, s->origin)) continue;   /* out of every loop's reach: no state this frame */
        vstate_t *st = vs_state_for(s->serial);
        if (!st) continue;
        st->used = 1;
        if (st->have_prev) {                            /* |omega| per tick from the pose change: the three axes move by omega x axis, so sum |d axis|^2 = 2 |omega|^2 */
            float sum = 0.0f;
            for (int row = 0; row < 3; row++)
                sum += shz_vec3_magnitude_sqr(shz_vec3_sub(shz_vec3_init(s->r[3 * row], s->r[3 * row + 1], s->r[3 * row + 2]),
                                                           shz_vec3_init(st->prev_r[3 * row], st->prev_r[3 * row + 1], st->prev_r[3 * row + 2])));
            st->spin = shz_sqrtf(sum * 0.5f) * shz_invf((float)steps);
        } else st->spin = 0.0f;
        dce_memcpy(st->prev_r, s->r, sizeof(st->prev_r));
        st->have_prev = 1;
        float pos[VEHSND_MAX_ATT][3], d[VEHSND_MAX_ATT];
        for (unsigned a = 0; a < ty->att_count; a++) {
            const vehsnd_att_t *at = &vs_atts[ty->att_first + a];
            vs_model_to_world(s, s->type < VEHSND_MAX_TYPES ? vs_marker_pos[s->type][a] : vs_marker_pos[0][0], pos[a]);
            d[a] = distance3(view->cam, pos[a]);
            st->att[a].in_range = at->loop >= 0 && d[a] <= at->max_dist;
        }
        for (int k = 0; k < steps; k++) vs_state_tick(st, ty, &s->in);
        for (unsigned a = 0; a < ty->att_count && n < MAX_CAND; a++) {
            const vehsnd_att_t *at = &vs_atts[ty->att_first + a];
            const att_state_t *as = &st->att[a];
            const int entry = vs_loop_entry(at->loop);
            if (entry < 0) continue;
            VS_PROBE(vs_probe.entries++);
            float g = at->gain * ((at->one_gain - at->zero_gain) * as->scale + at->zero_gain);
            if (g < 0.0f) g = 0.0f;
            g *= distance_law(d[a], at->min_dist) * as->act * as->range;   // the class gain (hs sound_class_set_gain) is applied once, by sfx.c, to every one shot and loop
            cand_t *c = &cand[n++];
            c->src = si; c->att = (int)a; c->serial = s->serial; c->entry = entry; c->eff = g; c->tier = vs_tier(at);
            dce_memcpy(c->pos, pos[a], sizeof(c->pos));
            c->pan = pan_toward(view->cam, view->right, pos[a], at->min_dist);
            const int q = (int)(as->pitch * shz_invf(at->natural_pitch) * (float)SFX_PITCH_ONE + 0.5f);
            c->pitch256 = q < SFX_PITCH_MIN ? SFX_PITCH_MIN : q > SFX_PITCH_MAX ? SFX_PITCH_MAX : q;
        }
    }
    /* Halo: DCE DEPARTURE horn (vehsound_horn): the press plays "in" once, then the loop is a candidate while held (tier HORN_TIER, serial HORN_SERIAL).
     * The count runs only while the horn is audible (gh > 0): out of range it holds, so walking back in while held starts the loop again. "in" is played on
     * the first audible frame of a press (vs_horn_ticks == 0), so a press made out of range sounds when the player comes into range. */
    if (!vs_horn_want || vs_horn_in < 0 || vs_horn_loop < 0) vs_horn_ticks = 0;
    else {
        const float dh = distance3(view->cam, vs_horn_pos);
        const float gh = dh < HORN_MAX_DIST ? HORN_GAIN * distance_law(dh, HORN_MIN_DIST) : 0.0f;
        const int ph = pan_toward(view->cam, view->right, vs_horn_pos, HORN_MIN_DIST);
        if (gh > 0.0f) {
            if (vs_horn_ticks == 0) sfx_play(HORN_IN_TAG, to_volume(gh * vs_duck * vs_mute), ph);   /* "in": once per press */
            vs_horn_ticks += steps;
            if (vs_horn_ticks >= HORN_IN_TICKS && n < MAX_CAND) {
                cand_t *c = &cand[n++];
                c->src = -1; c->att = 0; c->serial = HORN_SERIAL; c->entry = vs_horn_loop; c->eff = gh; c->tier = HORN_TIER;
                dce_memcpy(c->pos, vs_horn_pos, sizeof(c->pos));
                c->pan = ph; c->pitch256 = SFX_PITCH_ONE;
            }
        }
    }
    for (int i = 0; i < MAX_STATES; i++)                // a vehicle that is gone (destroyed, erased, a BSP switch) takes its state with it
        if (vs_states[i].inuse && !vs_states[i].used) dce_memset(&vs_states[i], 0, sizeof(vs_states[i]));

    /* the best VEHSND_VOICES: the higher tier (sound class priority, sound_manager.c sound_preempts_sound), then by gain; a pair that already sounds counts 30% more so two near-equal ones do not swap */
    int pick[VEHSND_VOICES], picked = 0;
    float score[MAX_CAND];
    for (int i = 0; i < n; i++) score[i] = (float)cand[i].tier * TIER_WEIGHT + cand[i].eff * (vs_voice_of(cand[i].serial, cand[i].att) ? HYSTERESIS : 1.0f);
    for (int k = 0; k < VEHSND_VOICES; k++) {
        int best = -1;
        for (int i = 0; i < n; i++) {
            int taken = 0;
            for (int q = 0; q < picked; q++) taken |= pick[q] == i;
            const float floor_gain = vs_voice_of(cand[i].serial, cand[i].att) ? KEEP_GAIN : START_GAIN;
            if (!taken && cand[i].eff > floor_gain && (best < 0 || score[i] > score[best])) best = i;
        }
        if (best >= 0) pick[picked++] = best;
    }
#if defined(SERIAL_VERBOSE) && SERIAL_VERBOSE
    vs_probe.cand = (uint16_t)n; vs_probe.picked = (uint16_t)picked;
    for (int i = 0; i < n; i++) if (cand[i].eff > vs_probe.best_eff) vs_probe.best_eff = cand[i].eff;
#endif
    for (int i = 0; i < VEHSND_VOICES; i++) {           // voices whose pair was not picked (or whose vehicle is gone) stop
        if (vs_voices[i].chan < 0) continue;
        int in = 0;
        for (int q = 0; q < picked; q++) in |= cand[pick[q]].serial == vs_voices[i].serial && cand[pick[q]].att == vs_voices[i].att;
        if (!in) vs_voice_release(&vs_voices[i]);
    }
    for (int q = 0; q < picked; q++) {
        const cand_t *c = &cand[pick[q]];
        const int vol = to_volume(c->eff * vs_duck * vs_mute);
        voice_t *v = vs_voice_of(c->serial, c->att);
        if (!v) {
            for (int i = 0; i < VEHSND_VOICES && !v; i++)
                if (vs_voices[i].chan < 0) v = &vs_voices[i];
            if (!v) continue;
            const int chan = sfx_loop_start((uint32_t)c->entry, vol, c->pan);
            if (chan < 0) { VS_PROBE(vs_probe.start_fail++); continue; }   // no loop slot or channel yet (a stopping loop still holds one): next frame
            v->chan = chan; v->serial = c->serial; v->att = c->att;
            VS_VOICE_ROW("VEHSND voice start: serial %08lx type %u att %d tier %d entry %d chan %d gain %.3f vol %d pitch %d\n", (unsigned long)c->serial, c->src >= 0 ? (unsigned)src[c->src].type : 0xFFu, c->att, c->tier, c->entry, chan, (double)c->eff, vol, c->pitch256);
        }
        sfx_loop_set(v->chan, vol, c->pan);
        sfx_loop_set_pitch(v->chan, c->pitch256);
    }
    sfx_loop_update();
}

/* CE fidelity Phase C (texanim.h): a live vehicle's outgoing object function values A..D (object.outgoing_function_values: the shader sources
 * and the Pelican's thruster fade read them, render_objects.c:690-692). 1 and out filled while this vehicle has a sound state (a type with sound
 * attachments, the table loaded); else 0. */
int vehsound_function_outputs(uint32_t serial, float out[4]) {
    if (!vs_ready) return 0;
    for (int i = 0; i < MAX_STATES; i++)
        if (vs_states[i].inuse && vs_states[i].serial == serial) {
            for (int k = 0; k < VEHSND_MAX_FN; k++) out[k] = vs_states[i].fn.outgoing[k];
            return 1;
        }
    return 0;
}
