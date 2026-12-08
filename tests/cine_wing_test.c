/* Host test for src/cine_wing.h (a baked cutscene Banshee's wingtip ribbons; tests/test_cine_wing.py builds and runs it).
 * gcc -std=gnu17 -Wall -Wextra -Werror -Isrc -Ithird_party/SH4DER-PVR/third_party/sh4zam/include tests/cine_wing_test.c -lm */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "cine_wing.h"

static int failures;
#define CHECK(c, ...) do { if (!(c)) { failures++; printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

/* a Banshee flying along +x at `speed` wu/s with its wingtips 2 wu apart in y, one tick of the scene = 1/30 s */
static void tips_at(float x, float tips[2][3]) {
    tips[0][0] = tips[1][0] = x; tips[0][1] = -1.0f; tips[1][1] = 1.0f; tips[0][2] = tips[1][2] = 5.0f;
}

int main(void) {
    cine_wing_t w;
    float tips[2][3];
    memset(&w, 0, sizeof(w));

    /* the boost curve: nothing at or below LO, full at LO + RANGE, linear between */
    CHECK(cine_wing_boost(0.0f) == 0.0f && cine_wing_boost(CINE_WING_SPEED_LO) == 0.0f, "a hovering Banshee leaves no smoke");
    CHECK(fabsf(cine_wing_boost(CINE_WING_SPEED_LO + 0.5f * CINE_WING_SPEED_RANGE) - 0.5f) < 1e-5f, "half way is half");
    CHECK(cine_wing_boost(CINE_WING_SPEED_LO + CINE_WING_SPEED_RANGE) == 1.0f && cine_wing_boost(1000.0f) == 1.0f, "clipped at 1");

    /* a fresh slot has no history yet: boost 0, every history point on the tips */
    tips_at(0.0f, tips);
    CHECK(cine_wing_step(&w, 1, 100, tips) == 0.0f, "a fresh slot starts at 0");
    for (int t = 0; t < 2; t++) for (int k = 0; k <= ENERGY_TRAIL_MAX_SEGS; k++) CHECK(w.pt[t][k][1] == tips[t][1] && w.pt[t][k][0] == 0.0f, "history starts on the tip");

    /* 12 wu/s (0.4 wu a tick): the full ribbon after one tick; a history point every ENERGY_SPEC_WING.step ticks, the oldest moves along */
    float x = 0.0f;
    for (uint32_t tick = 101; tick <= 101 + 64; tick++) {
        x += 0.4f;
        tips_at(x, tips);
        const float c = cine_wing_step(&w, 0, tick, tips);
        CHECK(fabsf(c - 1.0f) < 1e-4f, "12 wu/s is the full boost, got %f at tick %u", c, (unsigned)tick);
    }
    CHECK(w.pt[0][0][0] > w.pt[0][ENERGY_TRAIL_MAX_SEGS][0] + 5.0f, "the history is a trail behind the head: newest %f, oldest %f", w.pt[0][0][0], w.pt[0][ENERGY_TRAIL_MAX_SEGS][0]);
    CHECK(w.head[0][0] == x && w.head[1][0] == x, "the head is the tip now");
    CHECK(w.pt[0][0][1] == -1.0f && w.pt[1][0][1] == 1.0f, "each wing keeps its own side");

    /* the same scene tick again (a frame between two ticks): nothing moves, the boost stays */
    float before = w.pt[0][0][0];
    tips_at(x + 0.1f, tips);
    CHECK(fabsf(cine_wing_step(&w, 0, 101 + 64, tips) - 1.0f) < 1e-4f && w.pt[0][0][0] == before, "no step on the same tick");

    /* a slow drift (2 wu/s, under LO): no smoke */
    tips_at(x + 0.4f, tips);
    cine_wing_step(&w, 0, 101 + 65, tips);
    x += 0.4f;
    for (uint32_t tick = 101 + 66; tick < 101 + 70; tick++) { x += 2.0f / 30.0f; tips_at(x, tips); cine_wing_step(&w, 0, tick, tips); }
    CHECK(w.c == 0.0f, "2 wu/s is below the smoke threshold, got %f", w.c);

    /* a teleport (a MOVE or a cut: 40 wu in one tick) restarts the history on the new place, never a streak across the map */
    tips_at(x + 40.0f, tips);
    CHECK(cine_wing_step(&w, 0, 101 + 70, tips) == 0.0f, "a jump is not flight");
    for (int t = 0; t < 2; t++) for (int k = 0; k <= ENERGY_TRAIL_MAX_SEGS; k++) CHECK(w.pt[t][k][0] == x + 40.0f, "the history restarted at the new place");

    /* the scene restarts (the tick goes back): the slot restarts */
    x += 40.0f;
    tips_at(x + 0.4f, tips);
    cine_wing_step(&w, 0, 101 + 71, tips);
    tips_at(x, tips);
    CHECK(cine_wing_step(&w, 0, 5, tips) == 0.0f && w.tick == 5, "a scene that began again restarts the ribbon");

    /* a step of several ticks (a frame skipped) is judged per tick: 3 ticks at 12 wu/s = 1.2 wu is still flight */
    tips_at(x + 1.2f, tips);
    CHECK(fabsf(cine_wing_step(&w, 0, 8, tips) - 1.0f) < 1e-4f, "3 ticks of 12 wu/s");

    if (failures) { printf("cine_wing_test: %d failures\n", failures); return 1; }
    printf("cine_wing_test: ok\n");
    return 0;
}
