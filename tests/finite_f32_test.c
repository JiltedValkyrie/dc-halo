/* Host test for the NaN / infinity checks of savegame.c getf, chunkvis.c chunkvis_parse, dmgtarget.c dmgt_load, dynlight.c finite_all and jet_glow.c range_or, built with the GAME's float flags
 * (-ffast-math: -ffinite-math-only, under which isfinite() and `v == v` fold to 1 and `!(x >= 0)` becomes `0 > x`, so the old checks accepted a NaN). One source file included per build:
 *   cc -std=gnu17 -O2 -ffast-math -ffp-contract=fast -fno-math-errno -Isrc -Ithird_party/SH4DER-PVR/third_party/sh4zam/include -DWHICH=1..5 tests/finite_f32_test.c [src/objfunc.c] -lm
 * WHICH 1 savegame, 2 chunkvis, 3 dmgtarget, 4 dynlight (link src/objfunc.c too), 5 jet_glow. Bad values are bit patterns (a quiet NaN, a signalling NaN, +inf, -inf) so no constant can be folded at compile time. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
/* newlib (the KOS libc) defines these as the GCC builtins, which -ffinite-math-only folds to constants; mingw's own macros test the bits at run time and would hide the bug. */
#undef isfinite
#undef isnan
#undef isinf
#define isfinite(x) __builtin_isfinite(x)
#define isnan(x) __builtin_isnan(x)
#define isinf(x) __builtin_isinf(x)
#if WHICH == 1
#include "../src/savegame.c"
#elif WHICH == 2
#include "../src/chunkvis.c"
#elif WHICH == 3
#include "../src/dmgtarget.c"
#elif WHICH == 5
#include "../src/jet_glow.c"
#else
#include "../src/dynlight.c"
#endif

static int failed;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); failed = 1; } } while (0)

static const uint32_t BAD[] = { 0x7fc00000u, 0x7f800001u, 0xffc00000u, 0x7f800000u, 0xff800000u };   /* qNaN, sNaN, -qNaN, +inf, -inf */
__attribute__((unused)) static const uint32_t GOOD[] = { 0x00000000u, 0x80000000u, 0x3f800000u, 0xc2c80000u, 0x7f7fffffu, 0x00000001u };   /* 0, -0, 1, -100, FLT_MAX, smallest denormal */
#define NBAD ((int)(sizeof BAD / sizeof *BAD))
#define NGOOD ((int)(sizeof GOOD / sizeof *GOOD))

__attribute__((unused)) static float as_float(uint32_t u) { float f; memcpy(&f, &u, 4); return f; }

#if WHICH == 1
static void run(void) {
    for (int i = 0; i < NBAD + NGOOD; i++) {
        const uint32_t u = i < NBAD ? BAD[i] : GOOD[i - NBAD];
        uint8_t b[4] = { (uint8_t)u, (uint8_t)(u >> 8), (uint8_t)(u >> 16), (uint8_t)(u >> 24) };
        reader_t r = { b, 4, 0, 0 };
        const float v = getf(&r);
        if (i < NBAD) CHECK(r.bad == 1 && v == 0.0f, "save float %08x accepted (bad %d)", (unsigned)u, r.bad);
        else CHECK(r.bad == 0, "save float %08x refused", (unsigned)u);
    }
}
#elif WHICH == 2
static uint32_t buffer[16];
static int parse(uint32_t cell, uint32_t ox, uint32_t oy, int with_band, uint32_t lo, uint32_t hi) {
    uint8_t *d = (uint8_t *)buffer;
    memset(buffer, 0, sizeof buffer);
    memcpy(d, "DCVS", 4);
    const uint32_t version = 1, chunks = 1, one = 1, cells = with_band ? 1u : 0u;
    memcpy(d + 4, &version, 4); memcpy(d + 8, &chunks, 4); memcpy(d + 12, &cell, 4); memcpy(d + 16, &ox, 4); memcpy(d + 20, &oy, 4);
    memcpy(d + 24, &one, 4); memcpy(d + 28, &one, 4); memcpy(d + 32, &cells, 4);
    size_t size = 40 + 2 * 4;   /* two column offsets */
    if (with_band) { memcpy(d + 44, &one, 4); memcpy(d + 48, &lo, 4); memcpy(d + 52, &hi, 4); size += 8 + 4; }
    chunkvis_t v;
    const int rc = chunkvis_parse(&v, d, size, 1);
    chunkvis_free(&v);
    return rc;
}
static void run(void) {
    const uint32_t two = 0x40000000u, zero = 0u;
    CHECK(parse(two, zero, zero, 0, 0, 0) == 0, "a valid header was refused (%d)", parse(two, zero, zero, 0, 0, 0));
    for (int i = 0; i < NBAD; i++) {
        CHECK(parse(BAD[i], zero, zero, 0, 0, 0) == -4, "cell size %08x accepted", (unsigned)BAD[i]);
        CHECK(parse(two, BAD[i], zero, 0, 0, 0) == -4, "origin x %08x accepted", (unsigned)BAD[i]);
        CHECK(parse(two, zero, BAD[i], 0, 0, 0) == -4, "origin y %08x accepted", (unsigned)BAD[i]);
    }
    const uint32_t lo = 0xbf800000u, hi = 0x3f800000u;   /* -1 .. 1 */
    CHECK(parse(two, zero, zero, 1, lo, hi) == 0, "a valid band was refused (%d)", parse(two, zero, zero, 1, lo, hi));
    for (int i = 0; i < NBAD; i++) {
        CHECK(parse(two, zero, zero, 1, BAD[i], hi) == -8, "band low %08x accepted", (unsigned)BAD[i]);
        CHECK(parse(two, zero, zero, 1, lo, BAD[i]) == -8, "band high %08x accepted", (unsigned)BAD[i]);
    }
}
#elif WHICH == 3
static int load_row(uint32_t x, uint32_t y, uint32_t z, uint32_t radius, uint32_t max_body) {
    const char *path = "finite_f32_targets.bin";
    FILE *f = fopen(path, "wb");
    uint32_t head[3] = { 0x54444344u, 1u, 1u }, row[8] = { 7u, x, y, z, radius, max_body, 0u, 0u };   /* "DCDT", version 1, one row */
    fwrite(head, 4, 3, f); fwrite(row, 4, 8, f); fclose(f);
    const int rc = dmgt_load(path);
    remove(path);
    return rc;
}
static int load_with(uint32_t x, uint32_t y, uint32_t z) { return load_row(x, y, z, 0x3f800000u, 0x3f800000u); }   /* radius 1, max_body 1 */
static void run(void) {
    CHECK(load_row(0u, 0u, 0u, 0x3f800000u, 0u) == 0, "a target with max_body 0 was refused");
    CHECK(load_with(0x3f800000u, 0u, 0xc2c80000u) == 0, "a valid target was refused");
    for (int i = 0; i < NBAD; i++) {
        CHECK(load_with(BAD[i], 0u, 0u) == -1, "target x %08x accepted", (unsigned)BAD[i]);
        CHECK(load_with(0u, BAD[i], 0u) == -1, "target y %08x accepted", (unsigned)BAD[i]);
        CHECK(load_with(0u, 0u, BAD[i]) == -1, "target z %08x accepted", (unsigned)BAD[i]);
        CHECK(load_row(0u, 0u, 0u, BAD[i], 0x3f800000u) == -1, "target radius %08x accepted", (unsigned)BAD[i]);
        CHECK(load_row(0u, 0u, 0u, 0x3f800000u, BAD[i]) == -1, "target max_body %08x accepted", (unsigned)BAD[i]);
    }
}
#elif WHICH == 5
static void run(void) {
    jet_glow_tune_t d, t;
    jet_glow_defaults(&d);
    for (int i = 0; i < NBAD; i++) {
        t = d; t.opacity = as_float(BAD[i]); t.size = as_float(BAD[i]); t.tint[1] = as_float(BAD[i]);
        CHECK(jet_glow_clamp(&t) == 0, "tuner %08x: no change reported", (unsigned)BAD[i]);
        CHECK(t.opacity == d.opacity && t.size == d.size && t.tint[1] == 1.0f, "tuner %08x kept", (unsigned)BAD[i]);
    }
    t = d; t.opacity = 7.0f;
    CHECK(jet_glow_clamp(&t) == 0 && t.opacity == 1.0f, "a finite tuner out of range is clamped");
    t = d;
    CHECK(jet_glow_clamp(&t) == 1, "the defaults are unchanged");
}
#else
static void run(void) {
    for (int i = 0; i < NBAD; i++) {
        float v[4] = { 1.0f, 2.0f, as_float(BAD[i]), 3.0f };
        CHECK(finite_all(v, 4) == 0, "light float %08x accepted", (unsigned)BAD[i]);
    }
    for (int i = 0; i < NGOOD; i++) {
        float v[3] = { 1.0f, as_float(GOOD[i]), -2.0f };
        CHECK(finite_all(v, 3) == 1, "light float %08x refused", (unsigned)GOOD[i]);
    }
}
#endif

int main(void) {
    run();
    puts(failed ? "finite_f32: FAIL" : "finite_f32: ok");
    return failed;
}
