/* Host test of src/model_tier.h: the hero detail tier table, the near geometry OBJECT DETAIL picks (user rulings 2026-10-20, 2026-10-21) and the
 * OpenCE far switch of a Halo LOD table. */
#include <stdio.h>
#include <string.h>
#include "model_tier.h"

static int failures;
#define CHECK(cond) do { if (!(cond)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #cond); failures++; } } while (0)

static void put32(uint8_t *d, unsigned at, uint32_t v) { memcpy(d + at, &v, 4); }
static void putf(uint8_t *d, unsigned at, float v) { memcpy(d + at, &v, 4); }
static void put16(uint8_t *d, unsigned at, int16_t v) { memcpy(d + at, &v, 2); }

int main(void) {
    uint8_t blob[160];
    memset(blob, 0, sizeof(blob));
    /* no table: the header padding is zero in every blob built without tiers */
    model_tier_t t = model_tier_table(blob, sizeof(blob), 1);
    CHECK(t.rows == NULL);
    CHECK(model_tier_geom(&t, 0, MODEL_TIER_FIDELITY, 0, 4) == 0);
    CHECK(!model_tier_far(&t, 457.0f, 1.0f, 100.0f, 0));

    /* hands table (two per row): perm 0 balanced 2, fidelity 3; perm 1 balanced none, fidelity 9 (out of range) */
    put32(blob, 88, 128); put32(blob, 92, 2);
    put16(blob, 128, 2); put16(blob, 130, 3); put16(blob, 132, -1); put16(blob, 134, 9);
    t = model_tier_table(blob, sizeof(blob), 2);
    CHECK(t.rows == blob + 128 && t.words == 2 && t.far_pixels == 0.0f);
    CHECK(model_tier_geom(&t, 0, MODEL_TIER_PERFORMANCE, 0, 4) == 0);   /* Performance: lod0 */
    CHECK(model_tier_geom(&t, 0, MODEL_TIER_BALANCED, 0, 4) == 2);
    CHECK(model_tier_geom(&t, 0, MODEL_TIER_FIDELITY, 0, 4) == 3);
    CHECK(model_tier_geom(&t, 0, MODEL_TIER_XTREME, 0, 4) == 3);        /* past the row: its last geometry */
    CHECK(model_tier_geom(&t, 0, 7, 0, 4) == 0);                        /* an unknown tier reads as lod0 */
    CHECK(model_tier_geom(&t, 1, MODEL_TIER_BALANCED, 1, 4) == 1);      /* -1: lod0 */
    CHECK(model_tier_geom(&t, 1, MODEL_TIER_FIDELITY, 1, 4) == 1);      /* past the geometries: lod0 */
    CHECK(!model_tier_far(&t, 457.0f, 1.0f, 100.0f, 0));                /* no far rule in a hands table */

    /* a table that does not fit, a count that is not the permutations, a misaligned offset: none */
    CHECK(model_tier_table(blob, sizeof(blob), 3).rows == NULL);
    CHECK(model_tier_table(blob, 132, 2).rows == NULL);
    put32(blob, 88, 130);
    CHECK(model_tier_table(blob, sizeof(blob), 2).rows == NULL);
    put32(blob, 88, 64);
    CHECK(model_tier_table(blob, sizeof(blob), 2).rows == NULL);       /* inside the header */
    CHECK(model_tier_table(blob, 90, 2).rows == NULL);                 /* blob shorter than the header */

    /* Chief table (Halo LODs, three per row): far_pixels 50, radius 0.45, one permutation: balanced 2, fidelity 3, xtreme 4 */
    memset(blob, 0, sizeof(blob));
    put32(blob, 88, 128); put32(blob, 92, 1u | 3u << 16);
    putf(blob, 128, 50.0f); putf(blob, 132, 0.45f);
    put16(blob, 136, 2); put16(blob, 138, 3); put16(blob, 140, 4);
    t = model_tier_table(blob, sizeof(blob), 1);
    CHECK(t.rows == blob + 136 && t.words == 3);
    CHECK(model_tier_geom(&t, 0, MODEL_TIER_PERFORMANCE, 0, 5) == 0);
    CHECK(model_tier_geom(&t, 0, MODEL_TIER_BALANCED, 0, 5) == 2);
    CHECK(model_tier_geom(&t, 0, MODEL_TIER_FIDELITY, 0, 5) == 3);
    CHECK(model_tier_geom(&t, 0, MODEL_TIER_XTREME, 0, 5) == 4);
    CHECK(model_tier_table(blob, 141, 1).rows == NULL);                /* the last row cut short */
    put32(blob, 92, 1u | 4u << 16);
    CHECK(model_tier_table(blob, sizeof(blob), 1).rows == NULL);       /* more geometries per row than tiers */
    put32(blob, 92, 1u | 3u << 16);
    /* the far switch: diameter = focal * 2 * radius * scale / depth against 50 px; focal 457 -> 8.2 wu */
    CHECK(!model_tier_far(&t, 457.0f, 1.0f, 8.0f, 0));
    CHECK(model_tier_far(&t, 457.0f, 1.0f, 8.5f, 0));
    CHECK(model_tier_far(&t, 457.0f, 1.0f, -8.5f, 0));                 /* |depth| */
    CHECK(!model_tier_far(&t, 457.0f, 1.0f, 8.5f, 1));                 /* a movie star in a cinematic: REAL_MAX */
    CHECK(!model_tier_far(&t, 457.0f, 2.0f, 8.5f, 0));                 /* twice the scale, twice the diameter */
    CHECK(!model_tier_far(&t, 457.0f, 1.0f, 0.0f, 0));                 /* depth clamped to 0.1 */
    putf(blob, 128, 0.0f);
    t = model_tier_table(blob, sizeof(blob), 1);
    CHECK(t.rows != NULL && !model_tier_far(&t, 457.0f, 1.0f, 100.0f, 0));   /* no cutoff: never far */

    if (failures) return 1;
    printf("model tier ok\n");
    return 0;
}
