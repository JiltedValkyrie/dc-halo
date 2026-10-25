/* Host test for src/vehfx.c (tests/test_vehfx.py writes the fixture with tools/assets/export_vehfx.py pack_vehfx and runs this).
 *   vehfx_test.exe <good.bin> <truncated.bin> <bad_effect_index.bin> [real vehfx.bin of a map] */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "vehfx.h"

static int failures;
#define CHECK(c, ...) do { if (!(c)) { failures++; printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

int main(int argc, char **argv) {
    if (argc < 4) { printf("usage: vehfx_test good.bin truncated.bin bad_effect_index.bin [vehfx.bin]\n"); return 2; }
    CHECK(vehfx_load("no such file.bin") == -1 && !vehfx_loaded(), "a missing file loaded");
    CHECK(vehfx_load(argv[2]) == -1 && !vehfx_loaded(), "a truncated file loaded");
    CHECK(vehfx_load(argv[3]) == -1 && !vehfx_loaded(), "an effect index past the table loaded");
    CHECK(vehfx_load(argv[1]) == 0 && vehfx_loaded() && vehfx_vehicle_count() == 2, "good file refused");
    const vehfx_vehicle_t *v = vehfx_vehicle(400);
    CHECK(v && v->depleted == 0 && v->destroyed == VEHFX_NONE && v->damaged == 1 && fabsf(v->damaged_threshold - 0.5f) < 1e-6f, "vehicle 400");
    CHECK(vehfx_vehicle(999) == NULL, "a type with no row (the Warthog) has none");
    vehfx_effect_t e;
    CHECK(vehfx_effect(0, &e) && e.tag == 900 && e.has_blast && e.blast.falloff == 1.5f && e.blast.cutoff == 2.5f && e.blast.lower == 55.0f && e.blast.lo == 55.0f &&
          e.blast.hi == 65.0f && e.blast.flags == 0 && e.sound == 77 && e.visual == 3.5f && e.shock == 8.0f, "effect 0 (the death explosion)");
    CHECK(vehfx_effect(1, &e) && e.tag == 901 && !e.has_blast && e.sound == VEHFX_NO_TAG, "effect 1 (no blast, no sound)");
    CHECK(!vehfx_effect(2, &e), "an effect past the table");
    vehfx_free();
    CHECK(!vehfx_loaded() && vehfx_vehicle(400) == NULL && vehfx_vehicle_count() == 0 && !vehfx_effect(0, &e), "free left tables");
    if (argc > 4) {   /* a real map's file: every effect's blast is sane */
        CHECK(vehfx_load(argv[4]) == 0, "the real file loads");
        for (unsigned i = 0; vehfx_effect(i, &e); i++) {
            CHECK(!e.has_blast || (e.blast.cutoff > e.blast.falloff && e.blast.falloff > 0.0f && e.blast.hi >= e.blast.lo && e.blast.lo >= 0.0f), "real effect %u blast radii and damage", i);
            if (e.has_blast) CHECK(e.blast.cutoff == 2.5f && e.blast.lower == 55.0f, "the death explosion's numbers");
        }
        vehfx_free();
    }
    printf(failures ? "FAILED (%d)\n" : "vehfx_test: ok\n", failures);
    return failures != 0;
}
