/* Host fuzz of src/controls.c (tests/test_controls_fuzz.py, gcc -fsanitize=undefined -fsanitize-trap=all) after the 11-14 changes (CLASSIC + MOUSE, the wheel debounce, the rod layer and filter, dual-analog pads, hot-plug, mouse + rod together).
 * Runs the level.c order per frame: effective map, overlay, controls_eval, (rod ON) controls_rod_apply. Checks: values finite and 0..1, mouse_look finite, no action pressed on two
 * consecutive frames, a rod melee at most every ROD_LOCKOUT, nothing held / pressed / released after everything is let go for 1 s, wheel steps +-1 only. UBSan trap build. */
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "controls.h"

static unsigned long long rng = 88172645463325253ull;
static unsigned rnd(void) { rng ^= rng << 13; rng ^= rng >> 7; rng ^= rng << 17; return (unsigned)(rng >> 32); }
static int chance(int pct) { return (int)(rnd() % 100) < pct; }

static int fails;
#define CHECK(c, ...) do { if (!(c)) { if (fails < 40) { printf("FAIL %s:%d ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } fails++; } } while (0)

typedef struct { int pad, kbd, mouse, rod, second; } devices_t;

static void random_input(controls_input_t *in, const devices_t *d, controls_wheel_t *wheel, int quiet) {
    memset(in, 0, sizeof(*in));
    in->have_pad = d->pad || d->rod; in->have_keyboard = d->kbd; in->have_mouse = d->mouse; in->have_rod = d->rod;
    if (in->have_pad && !quiet) {
        in->pad = rnd() & ((1u << 10) - 1);
        in->lx = (int8_t)rnd(); in->ly = (int8_t)rnd();
        if (chance(30)) in->lx = chance(50) ? -128 : 127;   /* the edges */
        in->ltrig = (uint8_t)rnd(); in->rtrig = (uint8_t)rnd();
        if (d->second) { in->rx = (int8_t)rnd(); in->ry = (int8_t)rnd(); in->second_stick = 1; }
    }
    if (d->kbd && !quiet)
        for (int i = 0; i < 4; i++) { unsigned k = 0x04 + rnd() % 0x62; in->keys[k >> 3] |= (uint8_t)(1u << (k & 7)); }
    int raw_wheel = 0;
    if (d->mouse && !quiet) {
        in->mouse_buttons = (uint8_t)(rnd() & 15);
        in->mouse_dx = (float)((int)(rnd() % 4001) - 2000); in->mouse_dy = (float)((int)(rnd() % 4001) - 2000);
        if (chance(20)) raw_wheel = (int)(rnd() % 9) - 4;
    }
    in->wheel = d->mouse ? controls_wheel_step(wheel, raw_wheel, 1.0f / 30.0f) : 0;
    if (d->rod) {
        in->rod_raw[0] = (int8_t)rnd(); in->rod_raw[1] = (int8_t)rnd(); in->rod_raw[2] = (int8_t)rnd(); in->rod_reel = (uint8_t)rnd();
        if (quiet) { in->rod_raw[0] = 0; in->rod_raw[1] = 11; in->rod_raw[2] = 0; in->rod_reel = 0; }
    }
}

int main(int argc, char **argv) {
    const long frames_total = argc > 1 ? atol(argv[1]) : 200000;   /* 3 seeds x 3,000,000 frames ran clean on 2026-11-14 after the two fixes */
    controls_map_t maps[CONTROLS_SCHEMES];
    for (int s = 0; s < CONTROLS_SCHEMES; s++) controls_scheme_defaults(&maps[s], s);
    controls_state_t st; controls_state_reset(&st);
    controls_rod_t rod; controls_rod_reset(&rod);
    controls_wheel_t wheel; memset(&wheel, 0, sizeof(wheel));
    devices_t d = { 1, 0, 0, 0, 0 };
    int scheme = SCHEME_CLASSIC, rod_on = 0, quiet = 0, remapped[CONTROLS_SCHEMES] = { 0 };
    uint32_t pressed_prev = 0;
    float since_melee = 10.0f;
    int8_t rest[3] = { 0, 11, 0 }; int use_rest = 0;
    const float dt = 1.0f / 30.0f;
    for (long f = 0; f < frames_total; f++) {
        if (f % 97 == 0) {   /* hot-plug, scheme, ON / OFF, a remap: any combination, mid-run */
            d.pad = chance(80); d.kbd = chance(30); d.mouse = chance(50); d.rod = chance(30); d.second = chance(30);
            if (d.rod) d.second = 0;   /* a rod is a pad whose second-stick channels are its accelerometer: controls_rod_filter zeroes them */
            if (!d.rod) controls_rod_reset(&rod);
            scheme = (int)(rnd() % CONTROLS_SCHEMES); rod_on = chance(50); use_rest = chance(50);
            if (chance(10)) {   /* REMAP: any input on any action, then the sanitiser the save uses */
                for (int k = 0; k < 4; k++) controls_bind(&maps[scheme], (int)(rnd() % ACT_COUNT), (int)(rnd() % CONTROLS_SLOTS), rnd() % 0x400);
                controls_map_sanitize(&maps[scheme]);
                remapped[scheme] = 1;
            }
            if (chance(20)) controls_state_reset(&st);
        }
        quiet = (f % 97) >= 60;   /* the last 37 frames of each block: everything let go (1.2 s) */
        controls_input_t in;
        static controls_input_t last;
        const int single = (f / 97) & 1;   /* every second block: ONE input changes a frame (a hand), so an action pressed twice in a row is a double action, not two inputs */
        if (single && !quiet && (f % 97)) {
            in = last;
            in.have_pad = d.pad || d.rod; in.have_keyboard = d.kbd; in.have_mouse = d.mouse; in.have_rod = d.rod;
            switch (rnd() % 6) {
            case 0: if (in.have_pad) in.pad ^= 1u << (rnd() % 10); break;
            case 1: if (d.kbd) { unsigned k = 0x04 + rnd() % 0x62; in.keys[k >> 3] ^= (uint8_t)(1u << (k & 7)); } break;
            case 2: if (d.mouse) in.mouse_buttons ^= (uint8_t)(1u << (rnd() % 4)); break;
            case 3: if (in.have_pad) { in.lx = (int8_t)rnd(); in.ly = (int8_t)rnd(); } break;
            case 4: if (d.rod) in.rod_reel = (uint8_t)rnd(); break;
            case 5: if (in.have_pad) { in.ltrig = (uint8_t)rnd(); } break;
            }
            in.wheel = d.mouse ? controls_wheel_step(&wheel, chance(10) ? (int)(rnd() % 9) - 4 : 0, 1.0f / 30.0f) : 0;
            if (d.rod) { in.rod_raw[0] = 0; in.rod_raw[1] = 11; in.rod_raw[2] = 0; if (chance(3)) in.rod_raw[0] = 120; }   /* a still rod, now and then a flick */
            if (!d.second) { in.rx = in.ry = 0; in.second_stick = 0; }
        } else
            random_input(&in, &d, &wheel, quiet);
        last = in;
        CHECK(in.wheel >= -1 && in.wheel <= 1, "wheel %d", in.wheel);
        if (in.have_rod) {
            controls_rod_step(&rod, &in, dt);
            controls_rod_filter(&in);
        }
        const controls_map_t *map = controls_effective_map(maps, scheme, &in);
        controls_out_t co;
        controls_eval(map, controls_overlay_map(scheme, &in), &in, &st, dt, &co);
        if (rod_on) controls_rod_apply(&co, &in, use_rest ? rest : NULL);
        for (int a = 0; a < ACT_COUNT; a++)
            CHECK(isfinite(co.value[a]) && co.value[a] >= 0.0f && co.value[a] <= 1.0f, "f%ld scheme %d action %d value %g", f, scheme, a, (double)co.value[a]);
        CHECK(isfinite(co.mouse_look[0]) && isfinite(co.mouse_look[1]), "mouse_look");
        const uint32_t again = co.pressed & pressed_prev;
        /* one hand, pad / rod only, not the frame after a hot-plug or scheme switch: an action pressed on two frames in a row is a double action (with a keyboard or mouse in,
         * or after a random REMAP, two inputs on one action are two presses) */
        CHECK(!single || d.kbd || d.mouse || remapped[scheme] || (f % 97) <= 1 || !again, "f%ld scheme %d rod_on %d pressed twice in a row: %08x", f, scheme, rod_on, (unsigned)again);
        pressed_prev = co.pressed;
        since_melee += dt;
        if (rod_on && in.rod_melee) { CHECK(since_melee >= ROD_LOCKOUT - 1e-4f, "rod melee after %g s", (double)since_melee); since_melee = 0.0f; }
        if (in.have_rod) for (int i = 0; i < 3; i++) CHECK(isfinite(in.rod_g[i]) && fabsf(in.rod_g[i]) <= 128.5f, "rod g %g", (double)in.rod_g[i]);
        if (quiet && (f % 97) >= 92) {   /* 1 s after letting go: nothing stuck */
            CHECK(!co.held && !co.pressed && !co.released, "f%ld scheme %d rod_on %d rest %d dev p%d k%d m%d r%d stuck held %08x pressed %08x released %08x", f, scheme, rod_on, use_rest, d.pad, d.kbd, d.mouse, d.rod,
                  (unsigned)co.held, (unsigned)co.pressed, (unsigned)co.released);
        }
    }
    printf("controls_fuzz: %ld frames, %d failures\n", frames_total, fails);
    return fails != 0;
}
