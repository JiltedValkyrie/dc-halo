/* OpenCE object functions and the periodic / transition functions they use. Portable C (no KOS / PVR), host tested by tests/objfunc_test.c
 * (tests/test_objfunc.py). Shared by the dynamic lights (dynlight.c), the attachments' emitters (fx.c, phase B1) and the texture animation
 * (texanim.h, phase C): one copy of the OpenCE code.
 *
 * CONFIRMED (OpenCE source):
 *   math/periodic_functions.c periodic_function_evaluate :227-268    1024 byte table per type, index = time x 25.6 (& 1023), lerp to the
 *                                                                    next entry, slide types wrap; `one` returns 1 without a table
 *   math/periodic_functions.c periodic_function_build_table :417-520 the table values: x = index x 0.027343748 (28 cycles in the table),
 *                                                                    normalized to 0..1 by the table's min / max (not the slides), x 255
 *   math/periodic_functions.c transition_function_evaluate :270-310 / build :357-415  the 6 transition tables (linear exact, others x 255)
 *   objects/objects.c object_compute_function_values :5154-5290    the per object chain (see objfunc_compute)
 *   objects/objects.c OBJECT_INCOMING_FUNCTION_GET_VALUE :87-92    reference 1-4 = a..d in, 5-8 = a..d out, else 0
 *   objects/objects.c object_get_function_value :1548-1580          NONE = 1 and active; a valid index = the value and its active flag
 * HYPOTHESIS: the random tables (cosine / diagonal wave / slide variable period, noise, spark) use OpenCE's formulas but a fixed seed of this
 * port's own generator (real_random's sequence at table build time is not reproduced): same character, not the same samples. The transition
 * index uses floor where OpenCE's fast_ftol(scaled - 0.5) rounds to nearest under the x87 default (the same entry). */
#ifndef OBJFUNC_H
#define OBJFUNC_H

#include <stdint.h>

#define OBJFUNC_MAX 4                 /* NUMBER_OF_OUTGOING_OBJECT_FUNCTIONS: only the first 4 are computed (objects.c:5465-5473) */
#define OBJFUNC_RECORD_BYTES 64       /* on-disk record (tools/assets/export_dynamic_lights.py pack_object_function) */

enum {   /* periodic_functions.c :102-117 (Invader WaveFunction) */
    OBJFUNC_WAVE_ONE, OBJFUNC_WAVE_ZERO, OBJFUNC_WAVE_COSINE, OBJFUNC_WAVE_COSINE_VARIABLE, OBJFUNC_WAVE_DIAGONAL, OBJFUNC_WAVE_DIAGONAL_VARIABLE,
    OBJFUNC_WAVE_SLIDE, OBJFUNC_WAVE_SLIDE_VARIABLE, OBJFUNC_WAVE_NOISE, OBJFUNC_WAVE_JITTER, OBJFUNC_WAVE_WANDER, OBJFUNC_WAVE_SPARK,
    OBJFUNC_WAVES
};
enum { OBJFUNC_TRANSITION_LINEAR, OBJFUNC_TRANSITION_EARLY, OBJFUNC_TRANSITION_VERY_EARLY, OBJFUNC_TRANSITION_LATE, OBJFUNC_TRANSITION_VERY_LATE,
       OBJFUNC_TRANSITION_COSINE, OBJFUNC_TRANSITIONS };
enum { OBJFUNC_F_INVERT = 1, OBJFUNC_F_ADDITIVE = 2, OBJFUNC_F_ALWAYS_ACTIVE = 4 };   /* object_definitions.h :44-50 */
enum { OBJFUNC_BOUNDS_CLIP, OBJFUNC_BOUNDS_CLIP_NORMALIZE, OBJFUNC_BOUNDS_SCALE_TO_FIT };

/* struct object_function_definition (object_definitions.h :86-115), the fields the chain reads. The runtime_* reciprocals are the map's
 * own cached values (Invader "inverse period / step / sawtooth / bounds"). References: 0 none, 1..4 a..d in, 5..8 a..d out. */
typedef struct {
    uint32_t flags;                 /* OBJFUNC_F_* */
    float inverse_period;           /* runtime_one_over_period */
    int8_t scale_period_by, wave, scale_function_by, wobble_wave;
    float wobble_period, wobble_magnitude, square_threshold;
    int16_t step_count;
    int8_t map_to, pad;
    float inverse_step, inverse_sawtooth;
    int8_t add, scale_result, bounds_mode, turn_off;   /* turn_off: -1 none, else an outgoing function index */
    float lower, upper, inverse_bounds, scale_by;
} objfunc_def_t;

/* object.outgoing_function_values / functions_active_flags */
typedef struct { float out[OBJFUNC_MAX]; uint8_t active; } objfunc_state_t;

/* periodic_function_evaluate(type, t). An unknown type reads as `one` (the port's guard). */
float objfunc_periodic(int type, float t);
/* transition_function_evaluate(type, v): v clamped to 0..1. An unknown type reads as linear. */
float objfunc_transition(int type, float v);

/* The 64 byte record -> definition (little endian; layout in objfunc.c). */
void objfunc_def_read(const uint8_t *record, objfunc_def_t *out);

/* object_compute_function_values for one object: count definitions (at most OBJFUNC_MAX), abs_index = the object's absolute datum index
 * (its phase: 57 x index), game_ticks = game_time_get(), incoming a..d. The state carries the outgoing values between calls (the additive
 * flag adds to the previous value); zero it when the object is made. */
void objfunc_compute(const objfunc_def_t *defs, int count, uint32_t abs_index, uint32_t game_ticks, const float incoming[4], objfunc_state_t *st);

/* object_get_function_value: function -1 (NONE) = 1 and active; 0..3 = the outgoing value and its active flag; anything else 0, inactive.
 * Returns the active flag. */
int objfunc_value(const objfunc_state_t *st, int function, float *value);

/* devices.c device_export_function_values :273-350: a device's incoming value for one function mode (Invader DeviceIn order: 0 none, 1 power,
 * 2 change in power, 3 position, 4 change in position, 5 locked, 6 delay). `locked` is the caller's finished value of the _device_function_locked
 * rule (it reads the device groups and machine flags); max_*_velocity are the definition's runtime_maximum_power_velocity /
 * runtime_maximum_powered_position_velocity (per tick). Mode 0 or unknown returns 0 (the caller keeps the object's own incoming value then). */
enum { OBJFUNC_DEVICE_NONE, OBJFUNC_DEVICE_POWER, OBJFUNC_DEVICE_CHANGE_IN_POWER, OBJFUNC_DEVICE_POSITION, OBJFUNC_DEVICE_CHANGE_IN_POSITION,
       OBJFUNC_DEVICE_LOCKED, OBJFUNC_DEVICE_DELAY };
typedef struct {
    float power, power_velocity, position, position_velocity, max_power_velocity, max_position_velocity, delay_ticks, delay_max, locked;
} objfunc_device_t;
float objfunc_device_input(int mode, const objfunc_device_t *d);

#endif
