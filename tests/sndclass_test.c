/* Host test (dc-halo-vehicles, 2026-10-30): src/sndclass.c, hs sound_class_set_gain (OpenCE sound/sound_classes.c sound_class_set_gain :435, sound_classes_update).
 * strstr over the class names, the pin to 0..1, the linear approach over the ticks (gain += ticks / left * (desired - gain)), an instant set, a reset. */
#include <stdio.h>
#include <string.h>
#include <math.h>
#include "../src/sndclass.c"

static int failed;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); failed = 1; } } while (0)
#define NEAR(a, b) (fabsf((a) - (b)) < 1.0e-4f)

int main(void) {
    sndclass_reset();
    CHECK(NEAR(sndclass_gain(SNDCLASS_VEHICLE_ENGINE), 1.0f) && !strcmp(sndclass_name(SNDCLASS_VEHICLE_ENGINE), "vehicle_engine"), "engine class");
    sndclass_set_gain("vehicle", 0.0f, 0);                    /* a50 mission_a50: both vehicle classes at once, instantly (at the next update) */
    CHECK(NEAR(sndclass_gain(SNDCLASS_VEHICLE_ENGINE), 1.0f), "no update yet: unchanged");
    sndclass_update(1);
    CHECK(NEAR(sndclass_gain(SNDCLASS_VEHICLE_ENGINE), 0.0f) && NEAR(sndclass_gain(22), 0.0f), "vehicle matches vehicle_collision and vehicle_engine");
    CHECK(NEAR(sndclass_gain(4), 1.0f) && NEAR(sndclass_gain(32), 1.0f), "weapon_fire and music are not vehicle");
    sndclass_set_gain("vehicle", 1.0f, 2);                    /* back up over 2 ticks */
    sndclass_update(1);
    CHECK(NEAR(sndclass_gain(SNDCLASS_VEHICLE_ENGINE), 0.5f), "half way after 1 of 2 ticks (%.3f)", (double)sndclass_gain(SNDCLASS_VEHICLE_ENGINE));
    sndclass_update(1);
    CHECK(NEAR(sndclass_gain(SNDCLASS_VEHICLE_ENGINE), 1.0f), "there after 2");
    sndclass_set_gain("vehicle_engine", 0.25f, 150);          /* ini_hangar_initial: 5 s */
    sndclass_update(75);
    CHECK(NEAR(sndclass_gain(SNDCLASS_VEHICLE_ENGINE), 0.625f) && NEAR(sndclass_gain(22), 1.0f), "engine only, half way (%.3f)", (double)sndclass_gain(SNDCLASS_VEHICLE_ENGINE));
    sndclass_update(200);
    CHECK(NEAR(sndclass_gain(SNDCLASS_VEHICLE_ENGINE), 0.25f), "past the time: the desired gain");
    sndclass_set_gain("vehicle_engine", 7.0f, 0); sndclass_update(1);
    CHECK(NEAR(sndclass_gain(SNDCLASS_VEHICLE_ENGINE), 1.0f), "pinned to 1");
    sndclass_set_gain("", 0.5f, 0); sndclass_update(1);       /* "" matches every class with a name (game_engine.c:4863) */
    CHECK(NEAR(sndclass_gain(4), 0.5f) && NEAR(sndclass_gain(2), 1.0f), "the empty string hits every named class, not an unused slot");
    sndclass_reset();
    CHECK(NEAR(sndclass_gain(4), 1.0f) && NEAR(sndclass_gain(999), 1.0f), "reset; out of range is 1");
    /* sndclass_frame (level.c ambient_frame): real seconds become 30 Hz steps once per frame, whatever the frame rate */
    unsigned amb = 0;
    for (unsigned i = 0; i < SNDCLASS_COUNT; i++) if (!strcmp(sndclass_name(i), "ambient_nature")) amb = i;
    CHECK(amb > 0, "ambient_nature has an index");
    sndclass_set_gain("ambient", 0.0f, 30);                   /* ambient_nature, ambient_machinery, ambient_computers: one second down */
    for (int i = 0; i < 15; i++) sndclass_frame(1.0f / 30.0f);   /* half a second at 30 fps */
    CHECK(NEAR(sndclass_gain(amb), 0.5f), "half way after 15 frames of 1/30 (%.3f)", (double)sndclass_gain(amb));
    sndclass_reset(); sndclass_set_gain("ambient", 0.0f, 30);
    for (int i = 0; i < 30; i++) sndclass_frame(1.0f / 60.0f);   /* the same half second at 60 fps */
    CHECK(NEAR(sndclass_gain(amb), 0.5f), "half way after 30 frames of 1/60 (%.3f)", (double)sndclass_gain(amb));
    sndclass_frame(5.0f);                                      /* a stall: at most a second of the ramp */
    CHECK(NEAR(sndclass_gain(amb), 0.0f), "there after the stall");
    sndclass_frame(0.0f); sndclass_frame(-1.0f);
    CHECK(NEAR(sndclass_gain(amb), 0.0f), "no time, no step");
    /* a scene saves the desired gains and gives them back (the campaign script's own mutes survive it) */
    sndclass_reset(); sndclass_set_gain("vehicle", 0.0f, 0); sndclass_update(1);
    { float saved[SNDCLASS_COUNT]; sndclass_save(saved);
      sndclass_set_gain("", 0.0f, 0); sndclass_update(1);
      CHECK(NEAR(sndclass_gain(4), 0.0f), "the scene mutes everything");
      sndclass_restore(saved, 15); sndclass_update(15);
      CHECK(NEAR(sndclass_gain(4), 1.0f) && NEAR(sndclass_gain(SNDCLASS_VEHICLE_ENGINE), 0.0f), "back to the script's: weapons up, vehicles still muted"); }
    sndclass_reset();
    printf("sndclass: %s\n", failed ? "FAILED" : "passed");
    return failed;
}
