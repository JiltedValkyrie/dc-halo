/* Host test of src/model_tier.h: the hero detail tier table and the near geometry OBJECT DETAIL picks (user ruling 2026-10-20). */
#include <stdio.h>
#include <string.h>
#include "model_tier.h"

static int failures;
#define CHECK(cond) do { if (!(cond)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #cond); failures++; } } while (0)

static void put32(uint8_t *d, unsigned at, uint32_t v) { memcpy(d + at, &v, 4); }
static void put16(uint8_t *d, unsigned at, int16_t v) { memcpy(d + at, &v, 2); }

int main(void) {
    uint8_t blob[160];
    memset(blob, 0, sizeof(blob));
    /* no table: the header padding is zero in every blob built without tiers */
    CHECK(model_tier_table(blob, sizeof(blob), 1) == NULL);
    CHECK(model_tier_geom(NULL, 0, MODEL_TIER_FIDELITY, 0, 4) == 0);

    /* two permutations at 128: perm 0 balanced 2, fidelity 3; perm 1 balanced none, fidelity 9 (out of range) */
    put32(blob, 88, 128); put32(blob, 92, 2);
    put16(blob, 128, 2); put16(blob, 130, 3); put16(blob, 132, -1); put16(blob, 134, 9);
    const uint8_t *t = model_tier_table(blob, sizeof(blob), 2);
    CHECK(t == blob + 128);
    CHECK(model_tier_geom(t, 0, MODEL_TIER_PERFORMANCE, 0, 4) == 0);   /* Performance: lod0 */
    CHECK(model_tier_geom(t, 0, MODEL_TIER_BALANCED, 0, 4) == 2);
    CHECK(model_tier_geom(t, 0, MODEL_TIER_FIDELITY, 0, 4) == 3);
    CHECK(model_tier_geom(t, 0, 7, 0, 4) == 0);                        /* an unknown tier reads as lod0 */
    CHECK(model_tier_geom(t, 1, MODEL_TIER_BALANCED, 1, 4) == 1);      /* -1: lod0 */
    CHECK(model_tier_geom(t, 1, MODEL_TIER_FIDELITY, 1, 4) == 1);      /* past the geometries: lod0 */

    /* a table that does not fit, a count that is not the permutations, a misaligned offset: none */
    CHECK(model_tier_table(blob, sizeof(blob), 3) == NULL);
    CHECK(model_tier_table(blob, 132, 2) == NULL);
    put32(blob, 88, 130);
    CHECK(model_tier_table(blob, sizeof(blob), 2) == NULL);
    put32(blob, 88, 64);
    CHECK(model_tier_table(blob, sizeof(blob), 2) == NULL);            /* inside the header */
    CHECK(model_tier_table(blob, 90, 2) == NULL);                      /* blob shorter than the header */

    if (failures) return 1;
    printf("model tier ok\n");
    return 0;
}
