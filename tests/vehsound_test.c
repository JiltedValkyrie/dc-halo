/* Host test of src/vehsound.c on top of the real src/sfx.c (hardware seam faked, as in tests/sfx_test.c and tests/ambient_test.c), the real
 * src/vehicle.c (vehicle_type_simulated) and a vehsfx.bin + sfx index that tests/test_vehicle_audio.py writes with tools/assets/vehicle_audio.py
 * and tools/assets/sfx_areas.py.
 *   gcc -std=gnu11 -Wall -Wextra -Werror -I src -I third_party/SH4DER-PVR/third_party/sh4zam/include tests/vehsound_test.c src/vehicle.c -lm -o out/vehsound_test.exe
 * Run: vehsound_test <fixture dir>   (a relative name: sfx.c keeps 64 byte path buffers)
 * Fixture (tests/test_vehicle_audio.py): area bspA holds block vehl0 (loop clips tags 301 302 303 305 = first bytes 45 46 47 49), area bspB holds vehl1
 * (tag 304 = 48). Palette types: 0 jeep (Warthog-like: unit a in = driver seat power, c in = engine hack, engine = function 2, clip A), 1 plane (Pelican-like: hover,
 * thrust, engine hack into functions 0 1 2; engine, wind, jet), 2 pod (no function, always audible), 3 fighter (Banshee-like: seat power, boost, engine hack),
 * 4 a type whose only clip is in vehl1. */
#undef NDEBUG
#include <assert.h>
#include <malloc.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define memalign(a, n) malloc(n)
#define SFX_HW_EXTERNAL 1
#define SFX_HW_HAS_FREQ 1

typedef uint32_t sfxhnd_t;
#define SFXHND_INVALID 0

enum { E_LOAD = 1, E_UNLOAD, E_STOP, E_STOPALL, E_CHFREE, E_UPDATE, E_LOOPPLAY, E_PLAY, E_CHALLOC, E_FREQ };
typedef struct { int type, a, b, c; } ev_t;
static ev_t ev[65536];
static int nev;
static void note(int type, int a, int b, int c) {
    assert(nev < 65536);
    ev[nev++] = (ev_t){type, a, b, c};
}
static int count_ev(int type) {
    int n = 0;
    for (int i = 0; i < nev; i++) n += ev[i].type == type;
    return n;
}

static struct { uint8_t first; size_t size; uint32_t rate; int live; } hn[512];
static uint32_t next_handle = 1;
static int next_chan = 40;
static int chan_vol[128], chan_pan[128], chan_hz[128];

static sfxhnd_t hw_load(const void *adpcm, size_t padded, uint32_t rate) {
    uint32_t h = next_handle++;
    hn[h].first = ((const uint8_t *)adpcm)[0];
    hn[h].size = padded;
    hn[h].rate = rate;
    hn[h].live = 1;
    note(E_LOAD, (int)h, (int)padded, 0);
    return h;
}
static void hw_unload(sfxhnd_t h) { assert(hn[h].live); hn[h].live = 0; note(E_UNLOAD, (int)h, 0, 0); }
static int hw_play(sfxhnd_t h, int vol, int pan) { assert(hn[h].live); note(E_PLAY, (int)h, vol, pan); return 3; }
static void hw_stop(int chan) { note(E_STOP, chan, 0, 0); }
static void hw_stop_all(void) { note(E_STOPALL, 0, 0, 0); }
static int hw_chn_alloc(void) { note(E_CHALLOC, next_chan, 0, 0); return next_chan++; }
static void hw_chn_free(int chan) { note(E_CHFREE, chan, 0, 0); }
static uint32_t test_reserved;   /* 9c FFVSND: the AICA bytes the "dialogue streams" hold, so a test can shrink sfx_budget_bytes */
static uint32_t hw_reserved_bytes(void) { return test_reserved; }
static float hw_duck(void) { return 1.0f; }
static int hw_loop_play(int chan, sfxhnd_t h, int vol, int pan, uint32_t rate, uint32_t loopend) {
    (void)loopend;
    assert(hn[h].live);
    chan_vol[chan] = vol; chan_pan[chan] = pan; chan_hz[chan] = (int)rate;
    note(E_LOOPPLAY, chan, (int)h, vol);
    return chan;
}
static void hw_chan_update(int chan, int vol, int pan) { chan_vol[chan] = vol; chan_pan[chan] = pan; note(E_UPDATE, chan, vol, pan); }
static void hw_chan_freq(int chan, int hz) { chan_hz[chan] = hz; note(E_FREQ, chan, hz, 0); }

static char root[64];
const char *map_root(void) { return root; }
int loading_read(FILE *file, long offset, void *data, size_t bytes) {
    if (fseek(file, offset, SEEK_SET)) return 0;
    return fread(data, 1, bytes, file) == bytes;
}
void loading_show(const char *a, const char *b) { (void)a; (void)b; }

#include "../src/sfx.c"
#include "../src/sndclass.c"
#include "../src/vehsound.c"

static char dir[64], bank[96];
static void use(const char *d) {
    snprintf(dir, sizeof(dir), "%s", d);
    snprintf(root, sizeof(root), "%s", d);
}
static void bank_path(const char *name) { snprintf(bank, sizeof(bank), "%s/sfx/%s", dir, name); }

static int near_f(float a, float b, float tol) { return fabsf(a - b) <= tol; }

/* ---- the function chain (objects.c object_compute_function_values) ---- */
static vehsnd_fn_t fn(uint16_t flags, int scale_by, float lower, float upper, int bounds, int turn_off) {
    vehsnd_fn_t f;
    memset(&f, 0, sizeof(f));
    f.flags = flags; f.scale_by = (int8_t)scale_by; f.lower = lower; f.upper = upper; f.bounds = (uint8_t)bounds; f.turn_off = (int8_t)turn_off;
    return f;
}

static void test_functions(void) {
    /* the Warthog: f0 headlights (a in), f2 engine (c in, always active, turns off with f0) */
    vehsnd_fn_t w[4] = { fn(0, 1, 0, 1, 0, -1), fn(0, 2, 0, 1, 0, -1), fn(VEHSND_FN_ALWAYS_ACTIVE, 3, 0, 1, 0, 0), fn(2, 4, 0, 0.18f, 2, -1) };
    w[1].wave = 1;   /* zero */
    vehsnd_fnstate_t st;
    float scale;
    memset(&st, 0, sizeof(st));
    float in_off[4] = {0, 0, 0.5f, 0};                       /* nobody in the driver seat: a in 0 */
    vehsound_eval_functions(w, 4, in_off, &st);
    assert(!vehsound_function_value(&st, 0, &scale) && scale == 0.0f);
    assert(!vehsound_function_value(&st, 2, &scale) && near_f(scale, 0.5f, 1e-6f));   /* flag 4 alone does not help: turn off with f0 */
    float in_on[4] = {1, 0, 0.5f, 0.5f};
    vehsound_eval_functions(w, 4, in_on, &st);
    assert(vehsound_function_value(&st, 0, &scale) && scale == 1.0f);
    assert(vehsound_function_value(&st, 2, &scale) && near_f(scale, 0.5f, 1e-6f));
    assert(!vehsound_function_value(&st, 1, &scale) && scale == 0.0f);   /* the zero wave */
    assert(vehsound_function_value(&st, 3, &scale) && near_f(scale, 0.09f, 1e-6f));   /* scale to fit 0..0.18 of 0.5 */
    assert(vehsound_function_value(&st, -1, &scale) && scale == 1.0f);   /* no function: audible at scale 1 */
    assert(!vehsound_function_value(&st, 7, &scale) && scale == 0.0f);   /* a function the object cannot have reads as off */

    /* clip and normalize: the Banshee contrail (0.1 .. 0.3 of c in, turn off with f0), flags 0: inactive at the lower bound */
    vehsnd_fn_t b[4] = { fn(0, 1, 0, 1, 0, -1), fn(0, 0, 0, 1, 0, -1), fn(0, 3, 0.1f, 0.3f, 1, 0), fn(0, 0, 0, 1, 0, -1) };
    float c0[4] = {1, 0, 0.2f, 0};
    memset(&st, 0, sizeof(st));
    vehsound_eval_functions(b, 4, c0, &st);
    assert(vehsound_function_value(&st, 2, &scale) && near_f(scale, 0.5f, 1e-5f));
    float c1[4] = {1, 0, 0.5f, 0};
    vehsound_eval_functions(b, 4, c1, &st);
    assert(vehsound_function_value(&st, 2, &scale) && near_f(scale, 1.0f, 1e-5f));    /* clipped to the upper bound, then normalized */
    float c2[4] = {1, 0, 0.05f, 0};
    vehsound_eval_functions(b, 4, c2, &st);
    assert(!vehsound_function_value(&st, 2, &scale) && near_f(scale, 0.0f, 1e-5f));   /* at or below the lower bound: off */
    float c3[4] = {1, 0, 0.1f + 0.00005f, 0};
    vehsound_eval_functions(b, 4, c3, &st);
    assert(!vehsound_function_value(&st, 2, &scale));                                 /* lower bound + epsilon (0.0001) counts as at it */

    /* transition curves, invert, add, scale result, the scale-by constant, outgoing references, additive */
    static const struct { int kind; float in, out; } curves[] = {
        {0, 0.25f, 0.25f}, {1, 0.25f, 0.5f}, {2, 0.0625f, 0.5f}, {3, 0.5f, 0.25f}, {4, 0.5f, 0.0625f}, {5, 0.5f, 0.5f}, {5, 0.25f, 0.14644661f}, {3, 2.0f, 1.0f} };
    for (unsigned i = 0; i < sizeof(curves) / sizeof(curves[0]); i++) {
        vehsnd_fn_t f[1] = { fn(0, 1, 0, 1, 0, -1) };
        f[0].transition = (uint8_t)curves[i].kind;
        float in[4] = { curves[i].in, 0, 0, 0 };
        memset(&st, 0, sizeof(st));
        vehsound_eval_functions(f, 1, in, &st);
        assert(near_f(st.outgoing[0], curves[i].out, 1e-4f));
    }
    vehsnd_fn_t g[4] = { fn(VEHSND_FN_INVERT, 1, 0, 1, 0, -1), fn(0, 0, 0, 1, 0, -1), fn(0, 0, 0, 1, 0, -1), fn(0, 6, 0, 1, 0, -1) };
    g[1].add = 2; g[1].scale_result = 3;                     /* (one + b in) clamped to 1, times c in */
    g[2].scale = 0.5f;
    float gi[4] = {0.25f, 0.5f, 0.5f, 0};
    memset(&st, 0, sizeof(st));
    vehsound_eval_functions(g, 4, gi, &st);
    assert(near_f(st.outgoing[0], 0.75f, 1e-6f));            /* invert */
    assert(near_f(st.outgoing[1], 0.5f, 1e-6f));             /* min(1 + 0.5, 1) x 0.5 */
    assert(near_f(st.outgoing[2], 0.5f, 1e-6f));             /* scale by 0.5 */
    assert(near_f(st.outgoing[3], 0.5f, 1e-6f));             /* scale by `b out` = f1, already computed this tick */
    gi[2] = 1.0f;
    vehsound_eval_functions(g, 4, gi, &st);
    assert(near_f(st.outgoing[3], 1.0f, 1e-6f));
    vehsnd_fn_t h[1] = { fn(VEHSND_FN_ADDITIVE, 0, 0, 1, 0, -1) };
    h[0].scale = 0.375f;
    float zero4[4] = {0, 0, 0, 0};
    memset(&st, 0, sizeof(st));
    float seen[4];
    for (int i = 0; i < 4; i++) { vehsound_eval_functions(h, 1, zero4, &st); seen[i] = st.outgoing[0]; }
    assert(near_f(seen[0], 0.375f, 1e-6f) && near_f(seen[1], 0.75f, 1e-6f) && near_f(seen[2], 0.125f, 1e-5f) && near_f(seen[3], 0.5f, 1e-5f));   /* fmod(out + last, 1) */
    vehsnd_fn_t big[1] = { fn(0, 1, 0, 1, 0, -1) };          /* more functions than the object holds are not computed */
    memset(&st, 0, sizeof(st));
    vehsound_eval_functions(big, 9, zero4, &st);
}

static void test_modes(void) {
    vehsnd_in_t in;
    memset(&in, 0, sizeof(in));
    in.max_fwd = 0.255f; in.max_rev = 0.1f; in.speed = 0.1275f; in.vel_forward = 0.1275f; in.vel_mag = 0.255f; in.hover = 0.4f; in.thrust = 0.8f;
    assert(near_f(vehsound_mode_value(VEHSND_VEH_SPEED_ABSOLUTE, &in), 0.5f, 1e-5f));
    assert(near_f(vehsound_mode_value(VEHSND_VEH_SPEED_FORWARD, &in), 0.5f, 1e-5f));
    assert(vehsound_mode_value(VEHSND_VEH_SPEED_BACKWARD, &in) == 0.0f);
    in.speed = -0.05f;
    assert(near_f(vehsound_mode_value(VEHSND_VEH_SPEED_ABSOLUTE, &in), 0.05f / 0.255f, 1e-5f));   /* over the larger of the two maxima */
    assert(vehsound_mode_value(VEHSND_VEH_SPEED_FORWARD, &in) == 0.0f);
    assert(near_f(vehsound_mode_value(VEHSND_VEH_SPEED_BACKWARD, &in), 0.5f, 1e-5f));
    in.speed = 0.5f;                                          /* over the maximum: pinned to 1 */
    assert(vehsound_mode_value(VEHSND_VEH_SPEED_FORWARD, &in) == 1.0f);
    assert(vehsound_mode_value(VEHSND_VEH_HOVER, &in) == 0.4f && vehsound_mode_value(VEHSND_VEH_THRUST, &in) == 0.8f);
    in.flags = VEH_F_BRAKE;
    assert(vehsound_mode_value(VEHSND_VEH_JUMP, &in) == 1.0f && vehsound_mode_value(VEHSND_VEH_CROUCH, &in) == 0.0f);
    in.flags = VEH_F_CROUCH | VEH_F_HOVER;
    assert(vehsound_mode_value(VEHSND_VEH_JUMP, &in) == 0.0f && vehsound_mode_value(VEHSND_VEH_CROUCH, &in) == 1.0f);
    /* the speed blend ("engine hack"): half the ground speed and half the commanded speed on the ground, only the commanded speed 5 ticks airborne */
    in.speed = 0.0f; in.vel_forward = 0.255f; in.airborne_ticks = 0;
    assert(near_f(vehsound_mode_value(VEHSND_VEH_ENGINE_HACK, &in), 0.5f, 1e-5f));   /* blend (0 x 0.2 + 1) x 0.5 */
    in.airborne_ticks = 5;
    assert(near_f(vehsound_mode_value(VEHSND_VEH_ENGINE_HACK, &in), 0.0f, 1e-5f));   /* blend 1: the commanded speed is 0 */
    in.speed = 0.1275f; in.airborne_ticks = 255;
    assert(near_f(vehsound_mode_value(VEHSND_VEH_ENGINE_HACK, &in), 0.5f, 1e-5f));
    in.speed = 0.255f; in.vel_forward = -0.1275f; in.airborne_ticks = 1;              /* blend 0.6 */
    assert(near_f(vehsound_mode_value(VEHSND_VEH_ENGINE_HACK, &in), 0.5f * 0.4f + 1.0f * 0.6f, 1e-5f));
    /* boost: (|v| / forward x thrust - 0.05) / 0.85 */
    in.vel_mag = 0.255f; in.thrust = 0.9f;
    assert(near_f(vehsound_mode_value(VEHSND_VEH_BOOST, &in), (0.9f - 0.05f) / 0.85f, 1e-5f));
    in.thrust = 0.01f;
    assert(vehsound_mode_value(VEHSND_VEH_BOOST, &in) == 0.0f);                       /* negative: pinned to 0 */
    assert(vehsound_mode_value(32, &in) == 0.0f && vehsound_mode_value(0, &in) == 0.0f);   /* a mode nobody implements reads 0 (the baker refuses to emit one) */
}

static void test_limit_pitch(void) {
    assert(vehsound_limit_pitch(2.0f, 1.0f, 0.0f) == 2.0f);                           /* maximum bend 0: none */
    assert(vehsound_limit_pitch(2.0f, 2.0f, 1.1f) == 2.0f);
    assert(near_f(vehsound_limit_pitch(2.0f, 1.0f, 1.1f), 1.1f, 1e-6f));              /* up by at most old x bend */
    assert(near_f(vehsound_limit_pitch(1.05f, 1.0f, 1.1f), 1.05f, 1e-6f));
    assert(near_f(vehsound_limit_pitch(0.5f, 1.0f, 1.25f), 0.8f, 1e-6f));             /* down by at most old / bend */
    assert(near_f(vehsound_limit_pitch(0.9f, 1.0f, 1.25f), 0.9f, 1e-6f));
}

static dcvh_type_t type_of(int vtype, float fwd, float rev, float turn_rate) {
    dcvh_type_t t;
    memset(&t, 0, sizeof(t));
    t.vehicle_type = (uint8_t)vtype; t.max_fwd = fwd; t.max_rev = rev; t.turn_rate = turn_rate;
    t.point_count = 1;                                        /* vehicle_type_simulated: a jeep with mass points and no old physics */
    return t;
}

static void test_sample(void) {
    dcvh_type_t jeep = type_of(1, 0.255f, 0.1f, 3.1415927f), plane = type_of(3, 0.5f, 0.1f, 3.1415927f), fighter = type_of(5, 0.22f, 0.03f, 0.003f);
    vehicle_t v;
    vehsnd_in_t in;
    memset(&v, 0, sizeof(v));
    v.driver = -1;
    v.forward[0] = 1.0f; v.vel[0] = 0.1f; v.vel[1] = 0.1f;
    v.speed = 0.12f; v.seat_power[0] = 0.4f; v.seat_power[1] = 0.2f; v.airborne_ticks = 3; v.flags = VEH_F_BRAKE;
    vehsound_sample(&jeep, &v, &in);                          /* the solver's own numbers */
    assert(!in.kinematic && in.speed == 0.12f && in.seat_power[0] == 0.4f && in.seat_power[1] == 0.2f && in.airborne_ticks == 3 && in.flags == VEH_F_BRAKE);
    assert(near_f(in.vel_forward, 0.1f, 1e-6f) && near_f(in.vel_mag, 0.14142136f, 1e-6f) && in.max_fwd == 0.255f && in.max_rev == 0.1f && in.vehicle_type == 1);
    vehsound_sample(&plane, &v, &in);                         /* a path ship: speed from the motion, airborne, no power until scripted */
    assert(in.kinematic && near_f(in.speed, 0.1f, 1e-6f) && in.airborne_ticks == 255 && in.seat_power[0] == 0.0f);
    v.path_state = VEH_PATH_PLAY;
    vehsound_sample(&plane, &v, &in);
    assert(in.seat_power[0] == 1.0f);                         /* under a recording: its crew is flying it */
    v.path_state = VEH_PATH_NONE; v.flags = VEH_F_HOVER;
    vehsound_sample(&plane, &v, &in);
    assert(in.seat_power[0] == 1.0f && (in.flags & VEH_F_HOVER));   /* holding at the end of a recording */
    v.flags = 0;
    vehsound_sample(&plane, &v, &in);
    assert(in.seat_power[0] == 0.0f);
    v.driver = 0;
    vehsound_sample(&plane, &v, &in);
    assert(in.seat_power[0] == 1.0f);                         /* the player at the controls */
    v.driver = -1; v.path_state = VEH_PATH_PLAY;
    vehsound_sample(&fighter, &v, &in);
    assert(in.seat_power[0] == 0.0f);                         /* a Banshee flies only with its pilot, a path alone is not a crew */
    v.pilot = VEH_PILOT_SEATED;
    vehsound_sample(&fighter, &v, &in);
    assert(in.seat_power[0] == 1.0f && near_f(in.turn_rate_raw, 0.003f * 180.0f / 3.1415927f, 1e-4f));
    v.pilot = VEH_PILOT_LOST;
    vehsound_sample(&fighter, &v, &in);
    assert(in.seat_power[0] == 0.0f);                         /* the pilot is gone: no power */
}

/* F-CINE-BANSHEE-AUDIO: the scene ship has a placement and no vehicle_t. vehsound_sample_path is the path branch of vehsound_sample on the same numbers, vehsound_track_ship the velocity
 * from two scene frames (src/level.c cine_ship_update). */
static void test_path_sample(void) {
    dcvh_type_t fighter = type_of(5, 0.22f, 0.03f, 0.003f), plane = type_of(3, 0.5f, 0.1f, 3.1415927f);
    const float forward[3] = { 0.6f, 0.8f, 0.0f }, vel[3] = { 0.12f, 0.05f, -0.01f };
    vehicle_t v;
    vehsnd_in_t a, b;
    memset(&v, 0, sizeof(v));
    memcpy(v.forward, forward, sizeof(forward)); memcpy(v.vel, vel, sizeof(vel));
    v.driver = 0;                                             /* vehsound_sample: a crew member at the controls = seat power 1 */
    vehsound_sample(&fighter, &v, &a);
    vehsound_sample_path(&fighter, forward, vel, 1, &b);
    assert(memcmp(&a, &b, sizeof(a)) == 0);                   /* the same inputs, field for field */
    vehsound_sample(&plane, &v, &a);
    vehsound_sample_path(&plane, forward, vel, 1, &b);
    assert(memcmp(&a, &b, sizeof(a)) == 0);
    v.driver = -1;
    vehsound_sample(&fighter, &v, &a);
    vehsound_sample_path(&fighter, forward, vel, 0, &b);      /* not powered: both loops of a Banshee turn off with function 0 */
    assert(memcmp(&a, &b, sizeof(a)) == 0 && b.seat_power[0] == 0.0f && b.kinematic && b.airborne_ticks == 255);
    assert(near_f(b.vel_forward, 0.6f * 0.12f + 0.8f * 0.05f, 1e-6f) && b.speed == b.vel_forward && b.max_fwd == 0.22f && b.vehicle_type == 5);
    /* the Banshee's engine reads function 3 = incoming d = the engine hack: |forward speed| / maximum at 255 airborne ticks; half the maximum speed = 0.5 */
    const float fast[3] = { 0.11f, 0.0f, 0.0f }, east[3] = { 1.0f, 0.0f, 0.0f };
    vehsound_sample_path(&fighter, east, fast, 1, &b);
    assert(near_f(vehsound_mode_value(VEHSND_VEH_ENGINE_HACK, &b), 0.5f, 1e-5f));
    const float back[3] = { -0.11f, 0.0f, 0.0f };
    vehsound_sample_path(&fighter, east, back, 1, &b);
    assert(near_f(vehsound_mode_value(VEHSND_VEH_ENGINE_HACK, &b), 0.5f, 1e-5f));   /* the absolute value: a backward drift sounds the same */

    vehsnd_track_t tr;
    memset(&tr, 0, sizeof(tr));
    const float p0[3] = { 10.0f, 0.0f, 5.0f }, p1[3] = { 10.1f, 0.0f, 5.0f }, p2[3] = { 10.5f, 0.0f, 5.0f };
    vehsound_track_ship(&tr, p0, 100.0f, 0.22f);
    assert(tr.live && tr.vel[0] == 0.0f && tr.vel[1] == 0.0f && tr.vel[2] == 0.0f && tr.tick == 100.0f);   /* the first frame knows no motion */
    vehsound_track_ship(&tr, p1, 101.0f, 0.22f);
    assert(near_f(tr.vel[0], 0.1f, 1e-5f) && tr.pos[0] == p1[0]);                                         /* wu per tick */
    vehsound_track_ship(&tr, p2, 101.1f, 0.22f);
    assert(near_f(tr.vel[0], 0.1f, 1e-5f) && tr.pos[0] == p1[0] && tr.tick == 101.0f);                   /* closer than a quarter tick: sample and velocity stay */
    vehsound_track_ship(&tr, p2, 103.0f, 0.22f);
    assert(near_f(tr.vel[0], 0.2f, 1e-5f) && tr.pos[0] == p2[0] && tr.tick == 103.0f);                   /* two ticks, 0.4 wu */
    const float far[3] = { 60.0f, 0.0f, 5.0f };
    vehsound_track_ship(&tr, far, 104.0f, 0.22f);
    assert(tr.vel[0] == 0.0f && tr.pos[0] == 60.0f && tr.live);                                           /* a cut: 49.5 wu in one tick is no flight (limit 4 x the maximum speed) */
    const float near2[3] = { 60.8f, 0.0f, 5.0f };
    vehsound_track_ship(&tr, near2, 105.0f, 0.22f);
    assert(near_f(tr.vel[0], 0.8f, 1e-5f));                                                               /* exactly at the limit 4 x 0.22 = 0.88: still flight */
    const float over[3] = { 61.8f, 0.0f, 5.0f };
    vehsound_track_ship(&tr, over, 106.0f, 0.22f);
    assert(tr.vel[0] == 0.0f);                                                                            /* 1.0 wu in a tick > 0.88: a cut */
    vehsound_track_ship(&tr, p0, 50.0f, 0.22f);
    assert(tr.vel[0] == 0.0f && tr.tick == 50.0f && tr.pos[0] == p0[0]);                                  /* the scene restarted (the clock went back) */
    memset(&tr, 0, sizeof(tr));
    vehsound_track_ship(&tr, p0, 0.0f, 0.0f);
    vehsound_track_ship(&tr, p1, 1.0f, 0.0f);
    assert(near_f(tr.vel[0], 0.1f, 1e-5f));                                                               /* a type without a maximum speed: the limit is 4 wu per tick */
    memset(&tr, 0, sizeof(tr));
    vehsound_track_ship(&tr, p0, 0.0f, -0.22f);
    vehsound_track_ship(&tr, near2, 1.0f, -0.22f);                                                        /* 55.3 wu in a tick: a cut for -0.22 as for 0.22 */
    assert(tr.vel[0] == 0.0f);
    const float step08[3] = { 10.8f, 0.0f, 5.0f };
    vehsound_track_ship(&tr, p0, 2.0f, -0.22f);
    vehsound_track_ship(&tr, step08, 3.0f, -0.22f);
    assert(near_f(tr.vel[0], 0.8f, 1e-5f));                                                               /* 0.8 wu in a tick is under 4 x |-0.22| = 0.88: flight */
    const float step10[3] = { 11.8f, 0.0f, 5.0f };
    vehsound_track_ship(&tr, step10, 4.0f, -0.22f);
    assert(tr.vel[0] == 0.0f);                                                                            /* 1.0 wu is over 0.88: a cut (the sign must not fall back to the 4 wu limit of a type without a speed) */
}

/* ---- the runtime ---- */
static ambient_view_t view = {{0, 0, 0}, {1, 0, 0}, 0, 0, 0, 0
#if OCEAN_GALLERY
    , 0   /* sea_gain 0 = unset (full), as before the field existed (F-OCEAN-GALLERY) */
#endif
};
static int ticks;
static void run(const vehsnd_source_t *s, int n, int frames) {
    for (int i = 0; i < frames; i++) { vehsound_update(1.0f / 30.0f, &view, s, n); ticks++; }
}
static vehsnd_source_t mk(uint32_t serial, unsigned type, float x, float y, float z) {
    vehsnd_source_t s;
    memset(&s, 0, sizeof(s));
    s.serial = serial; s.type = (uint16_t)type;
    s.origin[0] = x; s.origin[1] = y; s.origin[2] = z;
    s.r[0] = s.r[4] = s.r[8] = 1.0f;
    s.in.vehicle_type = 1;
    s.in.max_fwd = 0.255f; s.in.max_rev = 0.1f;
    return s;
}
static void fly(vehsnd_source_t *s, float speed, int vehicle_type, float fwd) {
    s->in.vehicle_type = (uint8_t)vehicle_type; s->in.kinematic = 1; s->in.airborne_ticks = 255;
    s->in.speed = s->in.vel_forward = s->in.vel_mag = speed; s->in.max_fwd = fwd; s->in.max_rev = 0.1f; s->in.seat_power[0] = 1.0f;
}
/* the channel a clip (first byte = tag & 255) was started on by the most recent E_LOOPPLAY of it, -1 none */
static int chan_of(int first) {
    for (int i = nev - 1; i >= 0; i--)
        if (ev[i].type == E_LOOPPLAY && hn[ev[i].b].first == (uint8_t)first) return ev[i].a;
    return -1;
}
static int chan_live(int chan) {   /* started and not freed since */
    for (int i = nev - 1; i >= 0; i--) {
        if (ev[i].type == E_CHFREE && ev[i].a == chan) return 0;
        if (ev[i].type == E_CHALLOC && ev[i].a == chan) return 1;
    }
    return 0;
}
static int near_i(int a, int b, int tol) {
    if (abs(a - b) > tol) { printf("got %d, want %d +- %d\n", a, b, tol); return 0; }
    return 1;
}
enum { CLIP_A = 45, CLIP_B = 46, CLIP_C = 47, CLIP_D = 48, CLIP_E = 49 };   /* tags 301..305 (first byte of the clip) */

static void begin(const char *d, const char *area, const char *bankname) {
    use(d);
    nev = 0;
    assert(sfx_init() == 0 && sfx_enter_area(area) == 0);
    bank_path(bankname);
}

static void test_runtime(const char *d) {
    /* a Warthog: audible only with a driver, scale = the speed blend, gain 0.6 x scale law, pitch 1 + scale played by the 1.25 range */
    begin(d, "bspA", "vehsfx.bin");
    assert(vehsound_load(bank, NULL, NULL) == 0 && vehsound_voice_count() == 0);
    assert(count_ev(E_LOAD) == 6);                            /* vehl0: four clips resident; vehl1 is another area's; + the horn's two (vehh1, vehh0: any area) */
    vehsnd_source_t w = mk(11, 0, 2.0f, 0.0f, 0.0f);
    w.in.seat_power[0] = 1.0f; w.in.speed = w.in.vel_forward = 0.1275f; w.in.vel_mag = 0.1275f;
    run(&w, 1, 3);
    assert(vehsound_voice_count() == 1 && chan_of(CLIP_A) >= 0);   /* started at once: the track fades in from 0, not silent forever */
    run(&w, 1, 80);
    int ch = chan_of(CLIP_A);
    assert(near_i(chan_vol[ch], 152, 4));                     /* to_volume(0.6), quantised to 4 */
    assert(near_i(chan_pan[ch], 192, 8));                     /* 2 wu to the right, inside the 3 wu minimum distance: 0.75 x 2/3 of full pan */
    assert(near_i(chan_hz[ch], 8000 * 308 / 256, 1));         /* pitch 1 + 0.5 over the 1.25 range = 1.2 of the clip's rate, quantised to 4/256 */
    w.in.speed = w.in.vel_forward = 0.255f; w.in.vel_mag = 0.255f;   /* full speed: scale 1, pitch 2 */
    run(&w, 1, 4);
    assert(near_i(chan_hz[ch], 8000 * 1.6f, 100));   // the 4/256 pitch quantum is up to 2/256 of 8000 Hz = 62 Hz
    w.in.speed = w.in.vel_forward = 0.0f; w.in.vel_mag = 0.0f;       /* parked, engine still on: scale 0, pitch 1 over 1.25 */
    run(&w, 1, 4);
    assert(near_i(chan_hz[ch], 8000 * 0.8f, 100));
    /* nobody at the wheel: the chain turns off, the track fades out over its 1 s, the voice ramps to 0 and the channel is freed */
    w.in.seat_power[0] = 0.0f;
    run(&w, 1, 20);
    assert(chan_vol[ch] > 0 && chan_vol[ch] < 152 && vehsound_voice_count() == 1);
    run(&w, 1, 40);
    assert(vehsound_voice_count() == 0 && !chan_live(ch));
    /* back in the seat: it starts again */
    w.in.seat_power[0] = 1.0f;
    run(&w, 1, 3);
    assert(vehsound_voice_count() == 1);
    ch = chan_of(CLIP_A);
    /* the vehicle is destroyed: its sound state and voice go with it */
    run(NULL, 0, 1);
    assert(vehsound_voice_count() == 0);
    for (int i = 0; i < 6; i++) vehsound_update(1.0f / 30.0f, &view, NULL, 0);
    assert(!chan_live(ch));
    /* F-CINE-BANSHEE-AUDIO: a scene ship is a source like any other (vehsound_sample_path): the scene does not power it = silent; powered = it sounds; the first update that no longer
     * hands it over frees the voice at once (src/level.c cine_ship_sounding runs that one vehicle_sound_frame with count 0 after the last ship is gone) */
    const dcvh_type_t scene_type = type_of(1, 0.255f, 0.1f, 0.0f);
    const float east_axis[3] = { 1.0f, 0.0f, 0.0f }, cruise[3] = { 0.1275f, 0.0f, 0.0f };
    vehsnd_source_t scene_ship = mk(0x10000000u | 7u, 0, 2.0f, 0.0f, 0.0f);
    vehsound_sample_path(&scene_type, east_axis, cruise, 0, &scene_ship.in);
    run(&scene_ship, 1, 20);
    assert(vehsound_voice_count() == 0);
    vehsound_sample_path(&scene_type, east_axis, cruise, 1, &scene_ship.in);
    run(&scene_ship, 1, 3);
    assert(vehsound_voice_count() == 1 && chan_of(CLIP_A) >= 0);
    ch = chan_of(CLIP_A);
    run(NULL, 0, 1);
    assert(vehsound_voice_count() == 0);
    for (int i = 0; i < 6; i++) vehsound_update(1.0f / 30.0f, &view, NULL, 0);
    assert(!chan_live(ch));
    vehsound_shutdown();
    sfx_shutdown();

    /* a Pelican (plane): engine always on, wind with hover, jet with thrust; two voices for three attachments */
    begin(d, "bspA", "vehsfx.bin");
    assert(vehsound_load(bank, NULL, NULL) == 0);
    vehsnd_source_t p = mk(21, 1, 10.0f, 0.0f, 0.0f);
    fly(&p, 0.25f, 3, 0.5f);                                  /* half the maximum speed */
    run(&p, 1, 110);
    assert(vehsound_voice_count() == 2);
    int engine = chan_of(CLIP_B), wind = chan_of(CLIP_C), jet = chan_of(CLIP_E);
    assert(engine >= 0 && wind >= 0 && jet < 0);              /* the jet is the quietest of the three */
    assert(near_i(chan_vol[engine], 188, 4));                 /* 0.75 at full fade */
    assert(near_i(chan_hz[engine], (int)(8000 * (1.0f + 0.8f * 0.5f) / 1.2f), 100));   /* speed blend 0.5 (airborne): pitch 1.4 over the 1.2 range */
    /* hover settles at 0.75 x (1 - throttle) with throttle = (speed / max)^2 = 0.25: 0.5625; gain 0.6 x (0.01 + 0.99 x hover) x (3 / 10) */
    float wind_gain = 0.6f * (0.01f + 0.99f * 0.5625f) * 0.3f;
    assert(near_i(chan_vol[wind], (int)(255 * wind_gain + 0.5f), 6));
    /* a pod closer to its (large) minimum distance than the others are to theirs beats the wind: louder pairs win the two voices */
    vehsnd_source_t both[2] = { p, mk(22, 2, 40.0f, 0.0f, 0.0f) };
    run(both, 2, 60);
    int pod = chan_of(CLIP_A);
    assert(pod >= 0 && vehsound_voice_count() == 2 && chan_live(pod) && chan_live(engine));
    for (int i = 0; i < 4; i++) vehsound_update(1.0f / 30.0f, &view, both, 2);
    assert(chan_vol[pod] > chan_vol[engine] || chan_vol[pod] > 200);
    /* the pod leaves: its voice stops, the wind comes back */
    nev = 0;
    run(&p, 1, 80);
    assert(!chan_live(pod) && vehsound_voice_count() == 2 && chan_of(CLIP_C) >= 0);
    /* dialogue ducks everything to 0.7, down at 0.03 per tick */
    view.dialogue = 1;
    run(&p, 1, 20);
    assert(near_i(chan_vol[engine], (int)(255 * 0.75f * 0.7f + 0.5f), 6));   /* the engine kept its voice through the pod's coming and going */
    view.dialogue = 0;
    run(&p, 1, 80);
    assert(near_i(chan_vol[engine], 188, 6));
    /* beyond the sound's maximum distance (75 wu for the engine): the range fade takes 2 s, then the voice stops */
    view.cam[0] = -200.0f;
    run(&p, 1, 20);
    assert(vehsound_voice_count() == 2);
    run(&p, 1, 80);
    assert(vehsound_voice_count() == 0);
    view.cam[0] = 0.0f;
    run(&p, 1, 40);
    assert(vehsound_voice_count() >= 1);                      /* back into hearing: fades in again */
    /* pause: silent at once, the loops keep their channel; resume ramps back */
    int e2 = chan_of(CLIP_B);
    vehsound_set_paused(1);
    assert(chan_vol[e2] == 0);
    vehsound_update(1.0f / 30.0f, &view, &p, 1);              /* paused: nothing runs */
    assert(chan_vol[e2] == 0);
    vehsound_set_paused(0);
    run(&p, 1, 12);
    assert(chan_vol[e2] > 100);
    vehsound_shutdown();
    assert(!chan_live(e2));                                   /* every loop keyed off and freed before sfx_shutdown */
    assert(vehsound_voice_count() == 0);
    sfx_shutdown();

    /* a Banshee (fighter): thrust follows the turning, the contrail is audible only while it turns; the engine needs the pilot */
    begin(d, "bspA", "vehsfx.bin");
    assert(vehsound_load(bank, NULL, NULL) == 0);
    vehsnd_source_t b = mk(31, 3, 20.0f, 0.0f, 0.0f);
    fly(&b, 0.22f, 5, 0.22f);
    b.in.turn_rate_raw = 0.1726f;
    run(&b, 1, 70);
    assert(chan_of(CLIP_B) >= 0);                             /* the engine plays at full speed, the contrail does not: not turning, thrust 0 */
    assert(vehsound_voice_count() == 1);
    float angle = 0.0f;
    for (int i = 0; i < 120; i++) {                           /* 0.1 rad per tick: spin 0.58 of the turn rate */
        angle += 0.1f;
        b.r[0] = cosf(angle); b.r[1] = -sinf(angle); b.r[3] = sinf(angle); b.r[4] = cosf(angle);
        vehsound_update(1.0f / 30.0f, &view, &b, 1);
    }
    assert(vehsound_voice_count() == 2 && chan_of(CLIP_C) >= 0);   /* thrust rose, the contrail function is active */
    b.in.seat_power[0] = 0.0f;                                /* the pilot is gone: the cockpit function is off and both turn off with it */
    run(&b, 1, 120);
    assert(vehsound_voice_count() == 0);
    vehsound_shutdown();
    sfx_shutdown();

    /* a pod: no function at all, audible at scale 1 */
    begin(d, "bspA", "vehsfx.bin");
    assert(vehsound_load(bank, NULL, NULL) == 0);
    vehsnd_source_t q = mk(41, 2, 30.0f, 0.0f, 0.0f);
    run(&q, 1, 90);
    assert(vehsound_voice_count() == 1 && near_i(chan_vol[chan_of(CLIP_A)], 255, 4));
    vehsound_shutdown();
    sfx_shutdown();

    /* the other area: only its own block is resident; the types whose clips are not here are silent */
    begin(d, "bspB", "vehsfx.bin");
    assert(vehsound_load(bank, NULL, NULL) == 0 && count_ev(E_LOAD) == 3);   /* the horn's two clips and bspB's vehl1 */
    vehsnd_source_t pl = mk(51, 1, 10.0f, 0.0f, 0.0f);
    fly(&pl, 0.25f, 3, 0.5f);
    vehsnd_source_t o = mk(52, 4, 10.0f, 0.0f, 0.0f);
    vehsnd_source_t two[2] = { pl, o };
    run(two, 2, 90);
    assert(vehsound_voice_count() == 1 && chan_of(CLIP_D) >= 0);
    vehsound_shutdown();
    sfx_shutdown();

    /* FFVEH4: FIREFIGHT's area "ff" is in no BSP: no loop block is in it, so the area rule loads nothing (53's finding); the type mask loads exactly the
     * loop entries of the masked types (the jeep, type 0: clip A of vehl0), not the rest of the block (clips B C E) nor vehl1 (clip D) */
    use(d);
    nev = 0;
    assert(sfx_init() == 0);
    (void)sfx_enter_area("ff");
    bank_path("vehsfx.bin");
    assert(vehsound_load(bank, NULL, NULL) == -1 && count_ev(E_LOAD) == 0);
    vehsound_set_types(1u << 0);
    assert(vehsound_load(bank, NULL, NULL) == 0 && count_ev(E_LOAD) == 1 && vehsound_loaded_bytes() > 0);   /* a mask: no horn */
    vehsnd_source_t jeep = mk(61, 0, 3.0f, 0.0f, 0.0f), other = mk(62, 4, 3.0f, 0.0f, 0.0f);
    jeep.in.seat_power[0] = 1.0f; jeep.in.speed = jeep.in.vel_forward = jeep.in.vel_mag = 0.1275f;   /* driven (by a bot or the player: the same vehicle_t, HOGDRV) */
    vehsnd_source_t pair[2] = { jeep, other };
    run(pair, 2, 60);
    assert(chan_of(CLIP_A) >= 0 && chan_of(CLIP_D) < 0);
    vehsound_set_types(0);
    vehsound_shutdown();
    sfx_shutdown();

    /* 9c FFVSND (her 2nd playtest, build 513: the Warthog drove silent): a FIREFIGHT run's weapon, projectile, response and melee sounds fill the AICA budget on
     * c40 / d40, and the loops, loaded after them, found no room. Here the budget holds one clip. Loaded after another pinned sound (the old order) the masked load
     * is refused and reports 0 B; loaded first (the level's FIREFIGHT order) the jeep's loop is resident, plays, and the later preload is what does not fit. */
    use(d);
    nev = 0;
    assert(sfx_init() == 0);
    (void)sfx_enter_area("ff");
    bank_path("vehsfx.bin");
    test_reserved = SFX_AICA_POOL_BYTES - SFX_MARGIN_BYTES - 64;   /* sfx_budget_bytes() = 64: one fixture clip */
    assert(sfx_budget_bytes() == 64);
    assert(sfx_preload(302) == 1 && sfx_resident_bytes() == 64);  /* clip B, pinned: the weapons' place */
    vehsound_set_types(1u << 0);
    assert(vehsound_load(bank, NULL, NULL) == -1 && vehsound_loaded_bytes() == 0 && vehsound_preload_shots() == 0);
    sfx_shutdown();
    use(d);
    nev = 0;
    assert(sfx_init() == 0);
    (void)sfx_enter_area("ff");
    assert(vehsound_load(bank, NULL, NULL) == 0 && vehsound_loaded_bytes() == 64);   /* first: the engine loop has its room */
    assert(sfx_preload(302) == -1);                                                   /* the preload after it is what gives way */
    vehsnd_source_t hog = mk(63, 0, 3.0f, 0.0f, 0.0f);
    hog.in.seat_power[0] = 1.0f; hog.in.speed = hog.in.vel_forward = hog.in.vel_mag = 0.1275f;
    run(&hog, 1, 30);
    assert(chan_of(CLIP_A) >= 0 && vehsound_voice_count() == 1);
    test_reserved = 0;
    vehsound_set_types(0);
    vehsound_shutdown();
    sfx_shutdown();

    /* 9c FFVSND: with a mask the load leaves the one-shots to vehsound_preload_shots (the level calls it after the weapons): the jeep's suspension (tag 302, clip B)
     * loads there, the unmasked type 4's (tag 304, clip D) does not; without a mask the load keeps preloading them itself (the campaign, unchanged) */
    use(d);
    nev = 0;
    assert(sfx_init() == 0);
    (void)sfx_enter_area("ff");
    bank_path("vehsfx_shots.bin");
    vehsound_set_types(1u << 0);
    assert(vehsound_load(bank, NULL, NULL) == 0 && count_ev(E_LOAD) == 1);   /* clip A: the loop only (a mask: no horn) */
    const uint32_t loop_bytes = vehsound_loaded_bytes();
    assert(vehsound_preload_shots() == 64 && count_ev(E_LOAD) == 2 && vehsound_loaded_bytes() == loop_bytes + 64);
    vehsound_set_types(0);
    vehsound_shutdown();
    sfx_shutdown();
    begin(d, "bspA", "vehsfx_shots.bin");
    assert(vehsound_load(bank, NULL, NULL) == 0 && count_ev(E_LOAD) == 7);   /* vehl0's four clips (B among them) and type 4's clip D, + the horn's two (no mask) */
    assert(vehsound_preload_shots() == 0 && count_ev(E_LOAD) == 7);
    assert(vehsound_horn_loaded());
    vehsound_shutdown();
    sfx_shutdown();
    /* #45: a BSP with no vehicle (d40b: its machines and the sentinels' hum and laser): the area's loops all load, no one-shot (clip D) and no horn */
    begin(d, "bspA", "vehsfx_shots.bin");
    vehsound_set_no_vehicles(1);
    assert(vehsound_load(bank, NULL, NULL) == 0 && count_ev(E_LOAD) == 4 && !vehsound_horn_loaded());   /* vehl0's four clips */
    assert(vehsound_preload_shots() == 0 && count_ev(E_LOAD) == 4);
    vehsound_set_no_vehicles(0);
    vehsound_shutdown();
    sfx_shutdown();
    begin(d, "bspA", "vehsfx_shots.bin");   /* the flag cleared (level.c after its load): the next BSP with a vehicle has its one-shots and the horn again */
    assert(vehsound_load(bank, NULL, NULL) == 0 && count_ev(E_LOAD) == 7 && vehsound_horn_loaded());
    vehsound_shutdown();
    sfx_shutdown();
}

/* a marker offset is applied in the model frame: the engine of a vehicle turned a quarter circle sits 4 wu to its left, here 4 wu nearer the listener */
static int marker_calls, marker_last_type, marker_last_index;
static int marker_cb(void *user, unsigned type, int index, float out[3]) {
    (void)user;
    marker_calls++; marker_last_type = (int)type; marker_last_index = index;
    out[0] = 0.0f; out[1] = 4.0f; out[2] = 0.0f;
    return 1;
}

/* Halo: DCE DEPARTURE horn (vehsound_horn; the fixture's play block vehh0: entry 0 the one-shot "in" = first byte 0, entry 1 the loop = first byte 1):
 * the press plays "in" once, the loop starts HORN_IN_TICKS (8) after it while held and takes a vehicle voice, the release stops it and frees the voice. */
static void test_horn(const char *d) {
    begin(d, "bspA", "vehsfx.bin");
    assert(vehsound_load(bank, NULL, NULL) == 0);
    assert(vehsound_horn_loaded());                           /* vehh0 resident: both clips */
    const float at[3] = {2.0f, 0.0f, 0.0f};
    int plays = count_ev(E_PLAY), loops = count_ev(E_LOOPPLAY);
    vehsound_horn(0, at);                                     /* not held: nothing */
    run(NULL, 0, 3);
    assert(count_ev(E_PLAY) == plays && count_ev(E_LOOPPLAY) == loops && vehsound_voice_count() == 0);
    vehsound_horn(1, at);                                     /* the press: "in" at once, the loop not yet */
    run(NULL, 0, 1);
    assert(count_ev(E_PLAY) == plays + 1 && count_ev(E_LOOPPLAY) == loops && vehsound_voice_count() == 0);
    run(NULL, 0, 4);                                          /* 5 ticks: still before the loop */
    assert(count_ev(E_LOOPPLAY) == loops && vehsound_voice_count() == 0);
    run(NULL, 0, 4);                                          /* 9 ticks: the loop starts, on a vehicle voice */
    assert(count_ev(E_LOOPPLAY) == loops + 1 && vehsound_voice_count() == 1);
    int ch = chan_of(1);
    assert(ch >= 0 && chan_live(ch));
    run(NULL, 0, 60);                                         /* held on: one "in", the loop keeps playing */
    assert(count_ev(E_PLAY) == plays + 1 && count_ev(E_LOOPPLAY) == loops + 1 && vehsound_voice_count() == 1 && chan_live(ch));
    vehsound_horn(0, at);                                     /* let go: the loop ramps out and frees its voice */
    run(NULL, 0, 40);
    assert(vehsound_voice_count() == 0 && !chan_live(ch));
    vehsound_horn(1, at);                                     /* a second press: "in" again */
    run(NULL, 0, 1);
    assert(count_ev(E_PLAY) == plays + 2);
    vehsound_horn(0, at);
    run(NULL, 0, 2);
    vehsound_shutdown();
    sfx_shutdown();
}

/* The horn's gate (src/vehsound.h vehicle_horn_gate, the rule level.c uses for the driver's horn and for the zoom it takes from the script latch): real enum values. */
static void test_horn_gate(void) {
    const int jeep = DCVH_VEHICLE_HUMAN_JEEP;
    assert(vehicle_horn_gate(jeep, VEHICLE_PHASE_SEATED, 1, 0, 0, 0) == 1);          /* the Warthog's driver, seated, alive, no cutscene */
    assert(vehicle_horn_gate(DCVH_VEHICLE_HUMAN_TANK, VEHICLE_PHASE_SEATED, 1, 0, 0, 0) == 0);   /* another vehicle type: no horn */
    assert(vehicle_horn_gate(DCVH_VEHICLE_ALIEN_SCOUT, VEHICLE_PHASE_SEATED, 1, 0, 0, 0) == 0);
    assert(vehicle_horn_gate(jeep, VEHICLE_PHASE_ENTERING, 1, 0, 0, 0) == 0);
    assert(vehicle_horn_gate(jeep, VEHICLE_PHASE_EXITING, 1, 0, 0, 0) == 0);
    assert(vehicle_horn_gate(jeep, VEHICLE_PHASE_EXIT_DONE, 1, 0, 0, 0) == 0);
    assert(vehicle_horn_gate(jeep, VEHICLE_PHASE_SEATED, 0, 0, 0, 0) == 0);         /* a passenger or gunner seat */
    assert(vehicle_horn_gate(jeep, VEHICLE_PHASE_SEATED, 1, 1, 0, 0) == 0);         /* the frame the player enters */
    assert(vehicle_horn_gate(jeep, VEHICLE_PHASE_SEATED, 1, 0, 1, 0) == 0);         /* dead */
    assert(vehicle_horn_gate(jeep, VEHICLE_PHASE_SEATED, 1, 0, 0, 1) == 0);         /* a cutscene */
}

/* Out of range the horn is silent and its count holds: walking back in while held plays "in" once at the first audible frame, then the loop after 8 audible ticks. */
static void test_horn_range(const char *d) {
    begin(d, "bspA", "vehsfx.bin");
    assert(vehsound_load(bank, NULL, NULL) == 0);
    const float near[3] = {2.0f, 0.0f, 0.0f}, far[3] = {500.0f, 0.0f, 0.0f};
    const int plays = count_ev(E_PLAY), loops = count_ev(E_LOOPPLAY);
    vehsound_horn(1, far);                                    /* held out of range for 30 ticks: nothing */
    run(NULL, 0, 30);
    assert(count_ev(E_PLAY) == plays && count_ev(E_LOOPPLAY) == loops && vehsound_voice_count() == 0);
    vehsound_horn(1, near);                                   /* walked in, still held: "in" now, the loop not yet */
    run(NULL, 0, 1);
    assert(count_ev(E_PLAY) == plays + 1 && count_ev(E_LOOPPLAY) == loops && vehsound_voice_count() == 0);
    vehsound_horn(1, near); run(NULL, 0, 4);                  /* 5 audible ticks */
    assert(count_ev(E_LOOPPLAY) == loops && vehsound_voice_count() == 0);
    vehsound_horn(1, near); run(NULL, 0, 4);                  /* 9 audible ticks: the loop starts */
    assert(count_ev(E_LOOPPLAY) == loops + 1 && vehsound_voice_count() == 1);
    vehsound_horn(1, far);                                    /* out of range again while held: the loop is not picked, its voice frees */
    run(NULL, 0, 40);
    assert(vehsound_voice_count() == 0 && count_ev(E_PLAY) == plays + 1);
    vehsound_horn(1, near); run(NULL, 0, 1);                  /* back in: the count is kept (already past 8), the loop restarts at once, "in" not replayed */
    assert(count_ev(E_LOOPPLAY) == loops + 2 && vehsound_voice_count() == 1 && count_ev(E_PLAY) == plays + 1);
    vehsound_horn(0, near);
    run(NULL, 0, 40);
    vehsound_shutdown();
    sfx_shutdown();
}

/* Pause stops the horn loop (a ramp, the voice freed) and nothing starts while paused; resume with the horn still held restarts the loop at once. */
static void test_horn_pause(const char *d) {
    begin(d, "bspA", "vehsfx.bin");
    assert(vehsound_load(bank, NULL, NULL) == 0);
    const float at[3] = {2.0f, 0.0f, 0.0f};
    vehsound_horn(1, at);
    run(NULL, 0, 10);
    const int ch = chan_of(1), loops = count_ev(E_LOOPPLAY), plays = count_ev(E_PLAY);
    assert(vehsound_voice_count() == 1 && ch >= 0 && chan_live(ch));
    vehsound_set_paused(1);
    assert(vehsound_voice_count() == 0 && !chan_live(ch));    /* stopped, not only muted */
    vehsound_horn(1, at);
    run(NULL, 0, 20);                                         /* paused: no update runs */
    assert(count_ev(E_LOOPPLAY) == loops && count_ev(E_PLAY) == plays && vehsound_voice_count() == 0);
    vehsound_set_paused(0);
    vehsound_horn(1, at);
    run(NULL, 0, 1);
    assert(count_ev(E_LOOPPLAY) == loops + 1 && vehsound_voice_count() == 1 && count_ev(E_PLAY) == plays);   /* resumed: the loop, no second "in" */
    vehsound_horn(0, at);
    run(NULL, 0, 40);
    vehsound_shutdown();
    sfx_shutdown();
}

/* A map change (vehsound_shutdown, then a load): the horn's count and hold go with the old map; a hold that is still set does not sound on the new one. */
static void test_horn_reload(const char *d) {
    begin(d, "bspA", "vehsfx.bin");
    assert(vehsound_load(bank, NULL, NULL) == 0);
    const float at[3] = {2.0f, 0.0f, 0.0f};
    vehsound_horn(1, at);
    run(NULL, 0, 10);
    assert(vehsound_voice_count() == 1);
    vehsound_shutdown();
    sfx_shutdown();
    assert(vehsound_voice_count() == 0 && !vehsound_horn_loaded());
    begin(d, "bspA", "vehsfx.bin");
    assert(vehsound_load(bank, NULL, NULL) == 0 && vehsound_horn_loaded());
    const int plays = count_ev(E_PLAY), loops = count_ev(E_LOOPPLAY);
    run(NULL, 0, 3);                                          /* the stale hold is cleared by the load: nothing sounds */
    assert(count_ev(E_PLAY) == plays && count_ev(E_LOOPPLAY) == loops && vehsound_voice_count() == 0);
    vehsound_horn(1, at);
    run(NULL, 0, 1);
    assert(count_ev(E_PLAY) == plays + 1 && count_ev(E_LOOPPLAY) == loops);   /* a new press: "in" at once, the count from zero */
    run(NULL, 0, 8);
    assert(count_ev(E_LOOPPLAY) == loops + 1);
    vehsound_horn(0, at);
    run(NULL, 0, 40);
    vehsound_shutdown();
    sfx_shutdown();
}

static void test_markers(const char *d) {
    begin(d, "bspA", "vehsfx_marker.bin");
    assert(vehsound_load(bank, marker_cb, NULL) == 0);
    assert(marker_calls == 1 && marker_last_type == 0 && marker_last_index == 7);   /* asked once, for the one attachment that names a marker */
    vehsnd_source_t w = mk(61, 0, 10.0f, 0.0f, 0.0f);
    w.in.seat_power[0] = 1.0f; w.in.speed = w.in.vel_forward = 0.1275f; w.in.vel_mag = 0.1275f;
    w.r[0] = 0.0f; w.r[1] = -1.0f; w.r[3] = 1.0f; w.r[4] = 0.0f;   /* model +y points along world -x */
    run(&w, 1, 80);
    int ch = chan_of(CLIP_A);
    assert(ch >= 0);
    assert(near_i(chan_vol[ch], 77, 4));                      /* the sound is at x = 6, not 10: 3 / 6 of 0.6 */
    assert(near_i(chan_pan[ch], 224, 8));                     /* fully to the right beyond the minimum distance */
    vehsound_shutdown();
    sfx_shutdown();
}

/* ---- machines and controls (DCVF version 3: tests/test_vehicle_audio.py machine_model) ---- */
static vehsnd_source_t mk_machine(uint32_t object, unsigned type, float x) {
    vehsnd_source_t s;
    memset(&s, 0, sizeof(s));
    s.serial = 0x80000000u | object; s.type = (uint16_t)type;
    s.origin[0] = x; s.r[0] = s.r[4] = s.r[8] = 1.0f;
    s.in.dev_power = 1.0f;
    return s;
}

static int started_since(int mark, int first) {   /* a loop of that clip (first byte) was started after event `mark` */
    for (int i = mark; i < nev; i++)
        if (ev[i].type == E_LOOPPLAY && hn[ev[i].b].first == (uint8_t)first) return 1;
    return 0;
}

static void test_machines(const char *d) {
    begin(d, "bspA", "vehsfx_mach.bin");
    assert(vehsound_load(bank, NULL, NULL) == 0);
    assert(vehsound_machine_count() == 2 && vehsound_machine_type(900) == 5 && vehsound_machine_type(901) == 6 && vehsound_machine_type(902) == -1);
    const float cam[3] = {0, 0, 0}, in_reach[3] = {12.5f, 0, 0}, out_of_reach[3] = {13.5f, 0, 0};
    assert(vehsound_machine_reach(5, cam, in_reach) && !vehsound_machine_reach(5, cam, out_of_reach) && !vehsound_machine_reach(99, cam, in_reach));   /* max distance 5 + 8 */
    vehsnd_in_t in;
    memset(&in, 0, sizeof(in));
    in.dev_power = 1.0f; in.dev_position = 0.4f; in.dev_position_change = 2.0f; in.dev_delay = 0.25f;
    assert(near_f(vehsound_device_mode_value(VEHSND_DEV_POWER, &in), 1.0f, 1e-6f) && near_f(vehsound_device_mode_value(VEHSND_DEV_POSITION, &in), 0.4f, 1e-6f));
    assert(near_f(vehsound_device_mode_value(VEHSND_DEV_CHANGE_IN_POSITION, &in), 1.0f, 1e-6f));      /* clamped to 0..1 */
    assert(near_f(vehsound_device_mode_value(VEHSND_DEV_LOCKED, &in), 0.0f, 1e-6f) && near_f(vehsound_device_mode_value(VEHSND_DEV_DELAY, &in), 0.25f, 1e-6f));

    /* an airlock door at 2 wu: silent while it rests, its loop (clip B, gain = the change in position x the distance law) while it moves, off with its fade when it stops */
    vehsnd_source_t door = mk_machine(1, 5, 2.0f);
    run(&door, 1, 6);
    assert(vehsound_voice_count() == 0);                                                              /* b in = 0: the function is below its lower bound, inactive */
    door.in.dev_position = 0.3f; door.in.dev_position_change = 0.6f;
    run(&door, 1, 4);
    int ch = chan_of(CLIP_B);
    assert(ch >= 0 && vehsound_voice_count() == 1);
    run(&door, 1, 30);                                                                                /* the loop volume ramps 4 a tick */
    assert(near_i(chan_vol[ch], 69, 6));                                                              /* 0.6 x 0.9 / 2 = 0.27 */
    float out[4];
    assert(vehsound_function_outputs(0x80000001u, out) && near_f(out[1], 0.6f, 1e-4f));
    door.in.dev_power = 0.0f;                                                                         /* depowered: the chain turns off with function 2 (c in = power) */
    run(&door, 1, 40);
    assert(vehsound_voice_count() == 0 && !chan_live(ch));
    door.in.dev_power = 1.0f; door.in.dev_position_change = 0.0f;
    run(&door, 1, 40);
    assert(vehsound_voice_count() == 0);
    /* out of reach: no state at all */
    vehsnd_source_t far_door = mk_machine(2, 5, 40.0f);
    far_door.in.dev_position_change = 1.0f;
    run(&far_door, 1, 10);
    assert(vehsound_voice_count() == 0 && !vehsound_function_outputs(0x80000002u, out));
    vehsound_shutdown();
    sfx_shutdown();

    /* the class priority decides before the gain (sound_manager.c sound_preempts_sound): two vehicle sounds (tier 3) keep both voices against a louder door (tier 2) */
    begin(d, "bspA", "vehsfx_mach.bin");
    assert(vehsound_load(bank, NULL, NULL) == 0);
    vehsnd_source_t mix[3] = { mk(31, 2, 190.0f, 0.0f, 0.0f), mk(32, 2, 190.0f, 5.0f, 0.0f), mk_machine(3, 5, 1.0f) };
    mix[2].in.dev_position_change = 1.0f;
    run(mix, 2, 100);                                                                                 /* the pods fade in (2 s) and hold both voices */
    assert(vehsound_voice_count() == 2 && chan_of(CLIP_A) >= 0);
    int mark = nev;
    run(mix, 3, 40);                                                                                  /* a door at 1 wu, 3.4 times louder, joins: tier 2 < 3 */
    assert(vehsound_voice_count() == 2 && !started_since(mark, CLIP_B));
    run(&mix[2], 1, 20);                                                                              /* the pods are gone: the door takes a voice */
    assert(started_since(mark, CLIP_B) && vehsound_voice_count() == 1);
    /* the door (tier 2) against a klaxon (tier 1) and a second door: the doors win both voices, the louder klaxon waits */
    vehsnd_source_t pair[3] = { mk_machine(4, 5, 1.0f), mk_machine(5, 5, 3.0f), mk_machine(6, 6, 0.9f) };
    for (int i = 0; i < 3; i++) pair[i].in.dev_position_change = 1.0f;
    pair[2].in.dev_power = 1.0f;
    run(pair, 3, 60);
    assert(vehsound_voice_count() == 2 && chan_of(CLIP_C) < 0);
    pair[0].in.dev_position_change = 0.0f; pair[1].in.dev_position_change = 0.0f;                     /* both doors stop: the klaxon gets its voice */
    run(pair, 3, 60);
    assert(chan_of(CLIP_C) >= 0 && vehsound_voice_count() == 1);
    vehsound_shutdown();
    sfx_shutdown();
}

/* ---- actor types: the sentinel's two hum loops (DCVF version 3 rows of vehicle_type 0xFE, tests/test_vehicle_audio.py actor_model: type 7, model tag 7777; laser = clip B on f1
 * (aiming change), engine = clip C on f2 (flying velocity, always active), both off with f3 (alive)) ---- */
static vehsnd_source_t mk_actor(uint32_t id, unsigned type, float x) {
    vehsnd_source_t s;
    memset(&s, 0, sizeof(s));
    s.serial = 0x40000000u | id; s.type = (uint16_t)type;
    s.origin[0] = x; s.r[0] = s.r[4] = s.r[8] = 1.0f;
    s.in.actor_alive = 1.0f;
    return s;
}

static void test_actors(const char *d) {
    begin(d, "bspA", "vehsfx_actor.bin");
    assert(vehsound_load(bank, NULL, NULL) == 0);
    assert(vehsound_actor_count() == 1 && vehsound_machine_count() == 2);                       /* the machines are counted apart from the actors */
    assert(vehsound_actor_type(7777) == 7 && vehsound_machine_type(7777) == -1 && vehsound_actor_type(900) == -1 && vehsound_machine_type(900) == 5 && vehsound_actor_type(1) == -1);
    vehsnd_in_t in;
    memset(&in, 0, sizeof(in));
    in.actor_alive = 1.0f; in.actor_aim_change = 0.4f; in.actor_fly = 0.7f;
    const uint8_t m_none[3] = { 0, 0, 0 }, m_alive[3] = { VEHSND_OBJ_ALIVE, 0, 0 }, m_aim[3] = { 0, VEHSND_UNIT_AIMING_CHANGE, 0 }, m_fly[3] = { 0, 0, VEHSND_BIPED_FLYING_VELOCITY },
                  m_all[3] = { VEHSND_OBJ_ALIVE, VEHSND_UNIT_AIMING_CHANGE, VEHSND_BIPED_FLYING_VELOCITY }, m_other[3] = { 4, 4, 0 };
    assert(near_f(vehsound_actor_mode_value(m_alive, &in), 1.0f, 1e-6f) && near_f(vehsound_actor_mode_value(m_aim, &in), 0.4f, 1e-6f) && near_f(vehsound_actor_mode_value(m_fly, &in), 0.7f, 1e-6f));
    assert(vehsound_actor_mode_value(m_none, &in) == 0.0f && vehsound_actor_mode_value(m_other, &in) == 0.0f);   /* a mode the runtime does not compute reads 0 (the baker refuses it) */
    assert(near_f(vehsound_actor_mode_value(m_all, &in), 0.7f, 1e-6f));                                              /* object, then unit, then biped writes the slot */
    in.actor_fly = 3.0f; in.actor_aim_change = -1.0f;
    assert(vehsound_actor_mode_value(m_fly, &in) == 1.0f && vehsound_actor_mode_value(m_aim, &in) == 0.0f);        /* clamped 0..1 */
    const float cam[3] = { 0, 0, 0 }, near_pos[3] = { 15.5f, 0, 0 }, far_pos[3] = { 16.5f, 0, 0 };
    assert(vehsound_machine_reach(7, cam, near_pos) && !vehsound_machine_reach(7, cam, far_pos));                  /* maximum distance 8 + the 8 wu margin */

    /* a sentinel that hovers still: the engine hums (always active while alive), the laser is silent (its function is below its lower bound) */
    vehsnd_source_t s = mk_actor(5, 7, 2.0f);
    run(&s, 1, 40);
    assert(chan_of(CLIP_C) >= 0 && chan_of(CLIP_B) < 0 && vehsound_voice_count() == 1);
    float out[4];
    assert(vehsound_function_outputs(0x40000005u, out) && near_f(out[1], 0.0f, 1e-6f) && near_f(out[3], 1.0f, 1e-6f));
    /* it turns and flies: the laser joins, both follow their inputs */
    s.in.actor_aim_change = 0.6f; s.in.actor_fly = 0.5f;
    run(&s, 1, 40);
    assert(chan_of(CLIP_B) >= 0 && vehsound_voice_count() == 2);
    assert(vehsound_function_outputs(0x40000005u, out) && near_f(out[1], 0.6f, 1e-4f) && near_f(out[2], 0.5f, 1e-4f));
    const int laser = chan_of(CLIP_B), engine = chan_of(CLIP_C);
    assert(laser >= 0 && engine >= 0 && chan_vol[laser] > 0 && chan_vol[engine] > 0);
    assert(chan_hz[laser] > 0 && chan_hz[engine] > 0 && chan_hz[laser] != chan_hz[engine]);                        /* pitch 1 -> 1.5 and 1 -> 1.3 by the scales: not the same note */
    /* it dies: alive 0 turns both off (turn off with f3), the 1 s fade runs out, both voices go */
    s.in.actor_alive = 0.0f;
    run(&s, 1, 90);
    assert(vehsound_voice_count() == 0 && !chan_live(laser) && !chan_live(engine));
    /* out of reach: no state at all */
    vehsnd_source_t far_s = mk_actor(6, 7, 40.0f);
    run(&far_s, 1, 10);
    assert(vehsound_voice_count() == 0 && !vehsound_function_outputs(0x40000006u, out));
    vehsound_shutdown();
    sfx_shutdown();

    /* two voices for four loops: the nearest sentinel's laser and engine win, the farther one is silent (the vehicle path's rule, gain then distance) */
    begin(d, "bspA", "vehsfx_actor.bin");
    assert(vehsound_load(bank, NULL, NULL) == 0);
    vehsnd_source_t two[2] = { mk_actor(7, 7, 6.0f), mk_actor(8, 7, 2.0f) };
    for (int i = 0; i < 2; i++) { two[i].in.actor_aim_change = 0.6f; two[i].in.actor_fly = 1.0f; }
    run(two, 2, 90);
    assert(vehsound_voice_count() == 2 && count_ev(E_LOOPPLAY) == 2 && chan_of(CLIP_B) >= 0 && chan_of(CLIP_C) >= 0);
    two[1].in.actor_alive = 0.0f;                                                                                    /* the near one dies: the far one is heard */
    run(two, 2, 120);
    assert(vehsound_voice_count() == 2 && count_ev(E_LOOPPLAY) == 4);
    vehsound_shutdown();
    sfx_shutdown();

    /* FIREFIGHT's order: the actor loops are not part of vehsound_load (the area "ff" has no block) and come with vehsound_preload_actors, after the weapons, each when it fits */
    use(d);
    nev = 0;
    assert(sfx_init() == 0);
    (void)sfx_enter_area("ff");
    bank_path("vehsfx_actor.bin");
    vehsound_set_actors(1);
    assert(vehsound_load(bank, NULL, NULL) == 0 && count_ev(E_LOAD) == 0 && vehsound_loaded_bytes() == 0 && vehsound_actor_count() == 1);
    assert(vehsound_preload_actors() == 128 && count_ev(E_LOAD) == 2 && vehsound_loaded_bytes() == 128 && vehsound_preload_shots() == 0);   /* clips B and C; no vehicle one-shot */
    s = mk_actor(9, 7, 2.0f);
    s.in.actor_aim_change = 0.6f; s.in.actor_fly = 0.5f;
    run(&s, 1, 60);
    assert(chan_of(CLIP_B) >= 0 && chan_of(CLIP_C) >= 0 && vehsound_voice_count() == 2);
    vehsound_set_actors(0);
    vehsound_shutdown();
    sfx_shutdown();
    /* the budget holds one clip: the laser (first) is resident, the engine does not fit and is silent; nothing else is lost */
    use(d);
    nev = 0;
    assert(sfx_init() == 0);
    (void)sfx_enter_area("ff");
    test_reserved = SFX_AICA_POOL_BYTES - SFX_MARGIN_BYTES - 64;
    assert(sfx_budget_bytes() == 64);
    vehsound_set_actors(1);
    assert(vehsound_load(bank, NULL, NULL) == 0);
    assert(vehsound_preload_actors() == 64 && count_ev(E_LOAD) == 1);   /* a mask: no horn; the laser is the one clip that fits */
    s = mk_actor(9, 7, 2.0f);
    s.in.actor_aim_change = 0.6f; s.in.actor_fly = 0.5f;
    run(&s, 1, 60);
    assert(chan_of(CLIP_B) >= 0 && chan_of(CLIP_C) < 0 && vehsound_voice_count() == 1);
    test_reserved = 0;
    vehsound_set_actors(0);
    vehsound_shutdown();
    sfx_shutdown();
    /* without the flag the preload does nothing (the campaign: the area rule loaded the block with the load) */
    begin(d, "bspA", "vehsfx_actor.bin");
    assert(vehsound_load(bank, NULL, NULL) == 0 && vehsound_preload_actors() == 0);
    vehsound_shutdown();
    sfx_shutdown();
}

static void test_refusals(const char *d) {
    const char *bad[] = { "vehsfx_trunc.bin", "vehsfx_magic.bin", "vehsfx_loop.bin", "vehsfx_align.bin", "vehsfx_att.bin", "vehsfx_machbad.bin", "vehsfx_actorbad.bin", "no_such_file.bin" };
    for (unsigned i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) {
        begin(d, "bspA", bad[i]);
        assert(vehsound_load(bank, NULL, NULL) == -1);
        vehsnd_source_t w = mk(1, 0, 2.0f, 0.0f, 0.0f);
        w.in.seat_power[0] = 1.0f;
        run(&w, 1, 5);                                        /* a refused bank is silence, never a crash */
        assert(vehsound_voice_count() == 0);
        vehsound_shutdown();
        sfx_shutdown();
    }
    begin(d, "bspA", "vehsfx.bin");                           /* an area with none of the bank's blocks: nothing to play */
    sfx_enter_area("bspC");
    assert(vehsound_load(bank, NULL, NULL) == -1);
    vehsound_shutdown();
    sfx_shutdown();
    assert(vehsound_load(NULL, NULL, NULL) == -1);
    vehsound_update(0.1f, &view, NULL, 0);
    vehsound_set_paused(1);
    vehsound_shutdown();
    vehsound_shutdown();
}

int main(int argc, char **argv) {
    assert(argc == 2);
    assert(vehsound_voice_count() == 0);   /* before any load no voice reads as channel 0 (a zero-filled table would)
                                            and vehsound_shutdown must not kill a channel it never started */
    vehsound_shutdown();
    assert(count_ev(E_STOP) == 0 && count_ev(E_STOPALL) == 0);
    test_functions();
    test_modes();
    test_limit_pitch();
    test_sample();
    test_path_sample();
    test_runtime(argv[1]);
    test_horn(argv[1]);
    test_horn_gate();
    test_horn_range(argv[1]);
    test_horn_pause(argv[1]);
    test_horn_reload(argv[1]);
    test_markers(argv[1]);
    test_machines(argv[1]);
    test_actors(argv[1]);
    test_refusals(argv[1]);
    for (uint32_t h = 1; h < next_handle; h++) assert(!hn[h].live);   /* nothing leaked */
    puts("vehsound_test: ok");
    return 0;
}
