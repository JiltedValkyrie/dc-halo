/* OpenCE object functions (objfunc.h has the trace). Portable C, host tested by tests/objfunc_test.c. */
#include "objfunc.h"

#include <math.h>
#include <string.h>

#include <sh4zam/shz_sh4zam.h>
#include "dce_mem.h"

#define TABLE_SIZE 1024
#define TABLE_MASK (TABLE_SIZE - 1)

static uint8_t periodic_tables[OBJFUNC_WAVES][TABLE_SIZE];
static uint8_t transition_tables[OBJFUNC_TRANSITIONS][TABLE_SIZE];
static int tables_built;

/* HYPOTHESIS (objfunc.h): this port's own generator stands for real_random; fixed seed, so every run builds the same tables. */
static uint32_t rng_state;
static float rng_unit(void) {
    rng_state = rng_state * 1664525u + 1013904223u;
    return (float)(rng_state >> 8) * (1.0f / 16777216.0f);
}

/* periodic_function_build_variable_period_x_table :335-356 */
static void build_variable_x(float *x) {
    float sum = 0.0f;
    for (int i = 0; i < TABLE_SIZE; i++) {
        x[i] = sum;
        sum += rng_unit() * 0.25f + 0.25f +
               (cosf(8.2f * 3.1415927f * (float)i / TABLE_SIZE) + 1.0f) * rng_unit() +
               (cosf(10.2f * 3.1415927f * (float)i / TABLE_SIZE) + 1.0f) * rng_unit() +
               (cosf(14.6f * 3.1415927f * (float)i / TABLE_SIZE) + 1.0f) * rng_unit();
    }
    for (int i = 0; i < TABLE_SIZE; i++) x[i] /= sum;
}

static uint8_t pin_byte(float v) {   /* (byte)PIN((long)(result * 255.0f), 0, 255): truncation toward zero */
    long b = (long)(v * 255.0f);
    return (uint8_t)(b < 0 ? 0 : b > 255 ? 255 : b);
}

/* periodic_function_build_table :417-520 */
static void build_periodic(int type, uint8_t *table) {
    static float random_x[TABLE_SIZE], values[TABLE_SIZE];
    float minimum = 3.402823466e+38f, maximum = -3.402823466e+38f;
    build_variable_x(random_x);
    for (int i = 0; i < TABLE_SIZE; i++) {
        const float x = (float)i * 0.027343748f, rx = random_x[i] * 28.0f;
        float r;
        switch (type) {
        case OBJFUNC_WAVE_ONE: r = 1.0f; break;
        case OBJFUNC_WAVE_ZERO: r = 0.0f; break;
        case OBJFUNC_WAVE_COSINE: r = cosf(x * 6.2831855f); break;
        case OBJFUNC_WAVE_COSINE_VARIABLE: r = cosf(rx * 6.2831855f); break;
        case OBJFUNC_WAVE_SLIDE: r = fmodf(x, 1.0f); break;
        case OBJFUNC_WAVE_SLIDE_VARIABLE: r = fmodf(rx, 1.0f); break;
        case OBJFUNC_WAVE_DIAGONAL:
        case OBJFUNC_WAVE_DIAGONAL_VARIABLE:
            r = fmodf(type == OBJFUNC_WAVE_DIAGONAL ? x : rx, 1.0f);
            r = r < 0.5f ? r * 2.0f : 1.0f - (r - 0.5f) * 2.0f;
            break;
        case OBJFUNC_WAVE_NOISE: r = rng_unit(); break;
        case OBJFUNC_WAVE_JITTER:
        case OBJFUNC_WAVE_WANDER: {
            const float fast = cosf(x * 25.132742f), slow = cosf(x * 0.89759791f);
            r = (slow * fast + cosf(x * 43.9823f) * sinf(x * 1.5707964f)) * 0.5f + sinf(x * 3.1415927f) * cosf(x * 6.2831855f);
            break;
        }
        default:   /* spark */
            r = fmodf(rx, 1.0f);
            r *= r;
            break;
        }
        maximum = shz_fmaxf(maximum, r);
        minimum = shz_fminf(minimum, r);
        values[i] = r;
    }
    const int slide = type == OBJFUNC_WAVE_SLIDE || type == OBJFUNC_WAVE_SLIDE_VARIABLE;
    const float range = slide ? 0.0f : maximum - minimum;
    for (int i = 0; i < TABLE_SIZE; i++)
        table[i] = pin_byte(range != 0.0f ? (values[i] - minimum) / range : values[i]);
}

/* transition_function_build_table :357-415 */
static void build_transition(int type, uint8_t *table) {
    for (int i = 0; i < TABLE_SIZE; i++) {
        const float v = (float)i * (1.0f / (TABLE_SIZE - 1));
        float r;
        switch (type) {
        case OBJFUNC_TRANSITION_EARLY: r = sqrtf(v); break;
        case OBJFUNC_TRANSITION_VERY_EARLY: r = sqrtf(sqrtf(v)); break;
        case OBJFUNC_TRANSITION_LATE: r = v * v; break;
        case OBJFUNC_TRANSITION_VERY_LATE: r = v * v * v * v; break;
        case OBJFUNC_TRANSITION_COSINE: r = (sinf(v * 3.1415927f - 1.5707964f) + 1.0f) * 0.5f; break;
        default: r = v; break;
        }
        table[i] = pin_byte(r);
    }
}

static void build_tables(void) {
    rng_state = 0x48414c4fu;   /* 'HALO' */
    for (int t = 0; t < OBJFUNC_WAVES; t++) build_periodic(t, periodic_tables[t]);
    for (int t = 0; t < OBJFUNC_TRANSITIONS; t++) build_transition(t, transition_tables[t]);
    tables_built = 1;
}

float objfunc_periodic(int type, float time) {
    if (type == OBJFUNC_WAVE_ONE || type < 0 || type >= OBJFUNC_WAVES) return 1.0f;
    if (!tables_built) build_tables();
    time *= 25.6f;
    const float fraction = shz_fmodf(time, 1.0f);
    const long whole = (long)(time - fraction);
    const unsigned index = (unsigned)whole & TABLE_MASK;
    const uint8_t *table = periodic_tables[type];
    float first = (float)table[index] * (1.0f / 255.0f);
    float second = (float)table[(index + 1) & TABLE_MASK] * (1.0f / 255.0f);
    if (type == OBJFUNC_WAVE_SLIDE || type == OBJFUNC_WAVE_SLIDE_VARIABLE) {
        if (first > 0.75f && second < 0.25f) second += 1.0f;
        const float r = (1.0f - fraction) * first + second * fraction;
        return r > 1.0f ? r - 1.0f : r;
    }
    return (1.0f - fraction) * first + second * fraction;
}

float objfunc_transition(int type, float v) {
    v = shz_saturatef(v);
    if (type == OBJFUNC_TRANSITION_LINEAR || type < 0 || type >= OBJFUNC_TRANSITIONS) return v;
    if (!tables_built) build_tables();
    const float scaled = v * (float)(TABLE_SIZE - 1);
    const float fraction = shz_fmodf(scaled, 1.0f);
    const int index = (int)shz_floorf(scaled);
    const uint8_t *table = transition_tables[type];
    if (index >= TABLE_SIZE - 1) return (float)table[TABLE_SIZE - 1] * (1.0f / 255.0f);
    return (float)table[index] * (1.0f / 255.0f) * (1.0f - fraction) + (float)table[index + 1] * (1.0f / 255.0f) * fraction;
}

/* Record layout (little endian, 64 bytes):
 *   0 u32 flags | 4 f32 inverse_period | 8 i8 scale_period_by | 9 i8 wave | 10 i8 scale_function_by | 11 i8 wobble_wave
 *  12 f32 wobble_period | 16 f32 wobble_magnitude | 20 f32 square_threshold | 24 i16 step_count | 26 i8 map_to | 27 pad
 *  28 f32 inverse_step | 32 f32 inverse_sawtooth | 36 i8 add | 37 i8 scale_result | 38 i8 bounds_mode | 39 i8 turn_off (-1 none)
 *  40 f32 lower | 44 f32 upper | 48 f32 inverse_bounds | 52 f32 scale_by | 56..63 zero */
void objfunc_def_read(const uint8_t *r, objfunc_def_t *o) {
    dce_memset(o, 0, sizeof(*o));
    dce_memcpy(&o->flags, r + 0, 4);
    dce_memcpy(&o->inverse_period, r + 4, 4);
    o->scale_period_by = (int8_t)r[8];
    o->wave = (int8_t)r[9];
    o->scale_function_by = (int8_t)r[10];
    o->wobble_wave = (int8_t)r[11];
    dce_memcpy(&o->wobble_period, r + 12, 4);
    dce_memcpy(&o->wobble_magnitude, r + 16, 4);
    dce_memcpy(&o->square_threshold, r + 20, 4);
    dce_memcpy(&o->step_count, r + 24, 2);
    o->map_to = (int8_t)r[26];
    dce_memcpy(&o->inverse_step, r + 28, 4);
    dce_memcpy(&o->inverse_sawtooth, r + 32, 4);
    o->add = (int8_t)r[36];
    o->scale_result = (int8_t)r[37];
    o->bounds_mode = (int8_t)r[38];
    o->turn_off = (int8_t)r[39];
    dce_memcpy(&o->lower, r + 40, 4);
    dce_memcpy(&o->upper, r + 44, 4);
    dce_memcpy(&o->inverse_bounds, r + 48, 4);
    dce_memcpy(&o->scale_by, r + 52, 4);
}

/* OBJECT_INCOMING_FUNCTION_GET_VALUE (objects.c :87-92) */
static float function_input(const float incoming[4], const objfunc_state_t *st, int ref) {
    if (ref >= 1 && ref <= 4) return incoming[ref - 1];
    if (ref >= 5 && ref <= 8) return st->out[ref - 5];
    return 0.0f;
}

#define REAL_EPSILON 0.0001f   /* _real_epsilon (cseries real_math.h) */

/* object_compute_function_values (objects.c :5154-5290), line for line */
void objfunc_compute(const objfunc_def_t *f, int count, uint32_t abs_index, uint32_t ticks, const float incoming[4], objfunc_state_t *st) {
    const float huh = (float)(57u * abs_index + ticks) * 0.033333335f;
    if (count > OBJFUNC_MAX) count = OBJFUNC_MAX;
    for (int i = 0; i < count; i++, f++) {
        int active = 1;
        float period = f->inverse_period;
        if (f->scale_period_by) {
            const float v = function_input(incoming, st, f->scale_period_by);
            if (v > 0.0f) period = period / v;
        }
        float value = objfunc_periodic(f->wave, huh * period);
        if (f->scale_function_by) value *= function_input(incoming, st, f->scale_function_by);
        if (f->flags & OBJFUNC_F_INVERT) value = 1.0f - value;
        if (f->wobble_magnitude != 0.0f)
            value += 2.0f * f->wobble_magnitude * (objfunc_periodic(f->wobble_wave, huh * f->wobble_period) - 0.5f);
        if (f->square_threshold != 0.0f) value = value > f->square_threshold ? 1.0f : 0.0f;
        if (f->step_count > 1) value = shz_floorf((float)f->step_count * value) * f->inverse_step;
        if (f->inverse_sawtooth > 0.0f) value = shz_fmodf(value, f->inverse_sawtooth);
        if (f->add) {
            value += function_input(incoming, st, f->add);
            value = shz_fminf(value, 1.0f);
        }
        if (f->scale_result) value *= function_input(incoming, st, f->scale_result);
        float output = objfunc_transition(f->map_to, value);
        if (f->scale_by > 0.0f) output *= f->scale_by;
        if (f->bounds_mode == OBJFUNC_BOUNDS_SCALE_TO_FIT) {
            output = shz_fmaf(output, f->upper - f->lower, f->lower);
            if (f->lower + REAL_EPSILON >= output) active = (f->flags & OBJFUNC_F_ALWAYS_ACTIVE) != 0;
        } else {
            if (f->lower + REAL_EPSILON >= output) {
                output = f->lower;
                active = (f->flags & OBJFUNC_F_ALWAYS_ACTIVE) != 0;
            }
            if (output > f->upper) output = f->upper;
            if (f->bounds_mode == OBJFUNC_BOUNDS_CLIP_NORMALIZE) output = (output - f->lower) * f->inverse_bounds;
        }
        if (f->turn_off >= 0 && f->turn_off < OBJFUNC_MAX && !(st->active >> f->turn_off & 1u)) active = 0;
        if (f->flags & OBJFUNC_F_ADDITIVE) output = shz_fmodf(output + st->out[i], 1.0f);
        st->out[i] = output;
        if (active) st->active |= (uint8_t)(1u << i);
        else st->active &= (uint8_t)~(1u << i);
    }
}

float objfunc_device_input(int mode, const objfunc_device_t *d) {
    switch (mode) {
    case OBJFUNC_DEVICE_POWER: return d->power;
    case OBJFUNC_DEVICE_CHANGE_IN_POWER:
        return d->power_velocity != 0.0f && d->max_power_velocity > 0.0f ? shz_fabsf(d->power_velocity) / d->max_power_velocity : 0.0f;
    case OBJFUNC_DEVICE_POSITION: return d->position;
    case OBJFUNC_DEVICE_CHANGE_IN_POSITION:
        return d->position_velocity != 0.0f && d->max_position_velocity > 0.0f ? shz_fabsf(d->position_velocity) / d->max_position_velocity : 0.0f;
    case OBJFUNC_DEVICE_LOCKED: return d->locked;
    case OBJFUNC_DEVICE_DELAY:
        return d->delay_max <= 0.0f || d->delay_ticks == d->delay_max ? 0.0f : d->delay_ticks / d->delay_max;
    default: return 0.0f;
    }
}

int objfunc_value(const objfunc_state_t *st, int function, float *value) {
    if (function < 0) { *value = 1.0f; return 1; }
    if (function >= OBJFUNC_MAX) { *value = 0.0f; return 0; }
    *value = st->out[function];
    return (st->active >> function & 1u) != 0;
}
