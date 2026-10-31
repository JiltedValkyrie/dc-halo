/* Balanced cutscene Chief (level.c chief_balanced_pick): HIGH at every distance (CHIEF_HIGH_ALWAYS 1, her word 2026-10-30), or with CHIEF_HIGH_ALWAYS 0 the older rule: HIGH within 5 wu, MEDIUM beyond, hysteresis to 5.5 wu.
 * The block of level.c is included as it is. */
#include <stdint.h>
#include <stdio.h>
#define MODEL_TIER_PERFORMANCE 0
#define MODEL_TIER_BALANCED 1
#define MODEL_TIER_FIDELITY 2
#define MODEL_TIER_XTREME 3
#include "chief_tier_block.h"

static int failures;
#define CHECK(c, ...) do { if (!(c)) { failures++; printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

int main(void) {
    chief_cine_near = 1;
#if CHIEF_HIGH_ALWAYS
    CHECK(chief_balanced_pick(1, 10.0f * 10.0f, MODEL_TIER_BALANCED) == MODEL_TIER_FIDELITY, "10 wu: high");
    CHECK(chief_balanced_pick(1, 40.0f * 40.0f, MODEL_TIER_BALANCED) == MODEL_TIER_FIDELITY, "40 wu: high");
    CHECK(chief_balanced_pick(1, 1.0f, MODEL_TIER_PERFORMANCE) == MODEL_TIER_PERFORMANCE && chief_balanced_pick(1, 1.0f, MODEL_TIER_FIDELITY) == MODEL_TIER_FIDELITY &&
          chief_balanced_pick(1, 1.0f, MODEL_TIER_XTREME) == MODEL_TIER_XTREME, "only a medium pick is raised");
    CHECK(chief_balanced_pick(0, 1.0f, MODEL_TIER_BALANCED) == MODEL_TIER_BALANCED, "key 0 (no tiers): the pick is kept");
    chief_cine_near = 0;
    CHECK(chief_balanced_pick(1, 1.0f, MODEL_TIER_BALANCED) == MODEL_TIER_BALANCED, "not the Balanced preset: untouched");
    printf(failures ? "chief_tier: FAILED\n" : "chief_tier: ok\n");
    return failures != 0;
#endif
    CHECK(chief_balanced_pick(1, 10.0f * 10.0f, MODEL_TIER_BALANCED) == MODEL_TIER_BALANCED, "10 wu: medium");
    CHECK(chief_balanced_pick(1, 4.9f * 4.9f, MODEL_TIER_BALANCED) == MODEL_TIER_FIDELITY, "4.9 wu: high");
    CHECK(chief_balanced_pick(1, 5.2f * 5.2f, MODEL_TIER_BALANCED) == MODEL_TIER_FIDELITY, "5.2 wu: still high (hysteresis)");
    CHECK(chief_balanced_pick(1, 5.6f * 5.6f, MODEL_TIER_BALANCED) == MODEL_TIER_BALANCED, "5.6 wu: back to medium");
    CHECK(chief_balanced_pick(1, 5.2f * 5.2f, MODEL_TIER_BALANCED) == MODEL_TIER_BALANCED, "5.2 wu coming from medium: stays medium (no pop)");
    CHECK(chief_balanced_pick(2, 1.0f, MODEL_TIER_BALANCED) == MODEL_TIER_FIDELITY, "a second Chief has its own state");
    CHECK(chief_balanced_pick(0, 1.0f, MODEL_TIER_BALANCED) == MODEL_TIER_BALANCED, "key 0 (no tiers): the pick is kept");
    CHECK(chief_balanced_pick(1, 1.0f, MODEL_TIER_PERFORMANCE) == MODEL_TIER_PERFORMANCE && chief_balanced_pick(1, 1.0f, MODEL_TIER_FIDELITY) == MODEL_TIER_FIDELITY &&
          chief_balanced_pick(1, 1.0f, MODEL_TIER_XTREME) == MODEL_TIER_XTREME, "only a medium pick is raised");
    chief_cine_near = 0;
    CHECK(chief_balanced_pick(1, 1.0f, MODEL_TIER_BALANCED) == MODEL_TIER_BALANCED, "not the Balanced preset: untouched");
    printf(failures ? "chief_tier: FAILED\n" : "chief_tier: ok\n");
    return failures != 0;
}
