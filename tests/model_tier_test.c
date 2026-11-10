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
    CHECK(model_tier_cinematic(&t, MODEL_TIER_BALANCED, 457.0f, 1.0f, 1.0f, 1) == MODEL_TIER_BALANCED);   /* the cinematic rule is Halo LODs only */

    /* a table that does not fit, a count that is not the permutations, a misaligned offset: none */
    CHECK(model_tier_table(blob, sizeof(blob), 3).rows == NULL);
    CHECK(model_tier_table(blob, 132, 2).rows == NULL);
    put32(blob, 88, 130);
    CHECK(model_tier_table(blob, sizeof(blob), 2).rows == NULL);
    put32(blob, 88, 64);
    CHECK(model_tier_table(blob, sizeof(blob), 2).rows == NULL);       /* inside the header */
    CHECK(model_tier_table(blob, 90, 2).rows == NULL);                 /* blob shorter than the header */

    /* the Chief riding a gameplay vehicle or dead: Halo's low at every setting; a cinematic keeps its pick (user ruling 2026-10-24) */
    CHECK(model_tier_rider(MODEL_TIER_XTREME, 1, 0) == MODEL_TIER_PERFORMANCE);
    CHECK(model_tier_rider(MODEL_TIER_BALANCED, 1, 0) == MODEL_TIER_PERFORMANCE);
    CHECK(model_tier_rider(MODEL_TIER_FIDELITY, 1, 1) == MODEL_TIER_FIDELITY);
    CHECK(model_tier_rider(MODEL_TIER_FIDELITY, 0, 0) == MODEL_TIER_FIDELITY);
    for (unsigned t = MODEL_TIER_PERFORMANCE; t <= MODEL_TIER_XTREME; t++) CHECK(model_tier_rider(t, 1, 0) == MODEL_TIER_PERFORMANCE);   /* a FIREFIGHT Chief bot (seated_or_dead argument true): low at every OBJECT DETAIL */
    for (unsigned t = MODEL_TIER_PERFORMANCE; t <= MODEL_TIER_XTREME; t++) CHECK(model_tier_rider(t, 0, 0) == t);              /* the player's own body keeps its tier */
    {   /* the Chief bots and the enemies: the far mesh only at MODEL_TIER_FAR_MIN_WU and past it, never up close (her rule 2026-10-25), 0.5 .. 40 wu; the plain far switch of a Chief-like table
         * (far below 60 px, radius 0.5 wu) goes far from about 5 wu, so the minimum is what holds it back between */
        uint8_t blob[200] = { 0 };
        model_tier_t t = { blob, 3, 60.0f, 0.5f, { 0.0f, 0.0f, 0.0f }, 0 };
        int plain_far_inside = 0, allowed_far = 0;
        for (float d = 0.5f; d <= 40.0f; d += 0.5f) {
            const int plain = model_tier_far(&t, 320.0f, 1.0f, d, 0);
            const int allowed = plain && model_tier_far_allowed(d * d);   /* what level.c asks of a bot: the OpenCE switch AND the minimum distance */
            if (d < MODEL_TIER_FAR_MIN_WU) { CHECK(!allowed); plain_far_inside |= plain; }
            else if (plain) { CHECK(allowed); allowed_far = 1; }
            CHECK(model_tier_rider(MODEL_TIER_XTREME, 1, 0) == MODEL_TIER_PERFORMANCE);   /* near: always low */
        }
        CHECK(plain_far_inside);   /* the test has teeth: the plain switch does go far inside the minimum */
        CHECK(allowed_far);        /* and far is still used at distance */
        CHECK(!model_tier_far_allowed(12.1f * 12.1f) && model_tier_far_allowed(12.2f * 12.2f) && model_tier_far_allowed(40.0f * 40.0f) && !model_tier_far_allowed(0.0f));
    }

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
    /* a table without the ladder (an older pak): every Chief keeps OBJECT DETAIL (the star is capped at the setting too) */
    CHECK(model_tier_cinematic(&t, MODEL_TIER_BALANCED, 457.0f, 1.0f, 1.0f, 1) == MODEL_TIER_BALANCED);
    CHECK(model_tier_cinematic(&t, MODEL_TIER_BALANCED, 457.0f, 1.0f, 1.0f, 0) == MODEL_TIER_BALANCED);

    /* Chief table with the ladder (MODEL_TIER_LADDER, a 20 B head): far 50, radius 0.45, cutoffs 120 / 250 / 400 (the cyborg's medium, high,
     * super high slots), one permutation: balanced 2, fidelity 3, xtreme 4 */
    memset(blob, 0, sizeof(blob));
    put32(blob, 88, 128); put32(blob, 92, 1u | (3u | MODEL_TIER_LADDER) << 16);
    putf(blob, 128, 50.0f); putf(blob, 132, 0.45f); putf(blob, 136, 120.0f); putf(blob, 140, 250.0f); putf(blob, 144, 400.0f);
    put16(blob, 148, 2); put16(blob, 150, 3); put16(blob, 152, 4);
    t = model_tier_table(blob, sizeof(blob), 1);
    CHECK(t.rows == blob + 148 && t.words == 3 && t.far_pixels == 50.0f && t.radius == 0.45f);
    CHECK(t.ladder[0] == 120.0f && t.ladder[1] == 250.0f && t.ladder[2] == 400.0f);
    CHECK(model_tier_geom(&t, 0, MODEL_TIER_XTREME, 0, 5) == 4);
    /* OpenCE's ladder on the diameter 457 * 2 * 0.45 / depth: 411 px at 1 wu, 274 at 1.5, 137 at 3, 82 at 5 */
    CHECK(model_tier_cinematic(&t, MODEL_TIER_XTREME, 457.0f, 1.0f, 1.0f, 0) == MODEL_TIER_XTREME);
    CHECK(model_tier_cinematic(&t, MODEL_TIER_XTREME, 457.0f, 1.0f, 1.5f, 0) == MODEL_TIER_FIDELITY);
    CHECK(model_tier_cinematic(&t, MODEL_TIER_FIDELITY, 457.0f, 1.0f, 1.0f, 0) == MODEL_TIER_FIDELITY);       /* capped at the setting: super high is Xtreme's */
    CHECK(model_tier_cinematic(&t, MODEL_TIER_BALANCED, 457.0f, 1.0f, 1.0f, 0) == MODEL_TIER_BALANCED);       /* Balanced cutscene: medium, never high */
    CHECK(model_tier_cinematic(&t, MODEL_TIER_BALANCED, 457.0f, 1.0f, 1.5f, 0) == MODEL_TIER_BALANCED);
    CHECK(model_tier_cinematic(&t, MODEL_TIER_XTREME, 457.0f, 1.0f, 3.0f, 0) == MODEL_TIER_BALANCED);         /* the ladder, not the setting */
    CHECK(model_tier_cinematic(&t, MODEL_TIER_FIDELITY, 457.0f, 1.0f, 5.0f, 0) == MODEL_TIER_PERFORMANCE);    /* below medium: Halo's low */
    CHECK(model_tier_cinematic(&t, MODEL_TIER_XTREME, 457.0f, 1.0f, -1.0f, 0) == MODEL_TIER_XTREME);          /* |depth| */
    CHECK(model_tier_cinematic(&t, MODEL_TIER_XTREME, 457.0f, 2.0f, 2.0f, 0) == MODEL_TIER_XTREME);           /* twice the scale */
    CHECK(model_tier_cinematic(&t, MODEL_TIER_XTREME, 457.0f, 1.0f, 50.0f, 1) == MODEL_TIER_XTREME);          /* a movie star: REAL_MAX at any size, up to the setting */
    CHECK(model_tier_cinematic(&t, MODEL_TIER_BALANCED, 457.0f, 1.0f, 50.0f, 1) == MODEL_TIER_BALANCED);      /* Balanced star: medium */
    CHECK(model_tier_cinematic(&t, MODEL_TIER_FIDELITY, 457.0f, 1.0f, 50.0f, 1) == MODEL_TIER_FIDELITY);      /* Fidelity star: high */
    CHECK(model_tier_cinematic(&t, MODEL_TIER_PERFORMANCE, 457.0f, 1.0f, 1.0f, 1) == MODEL_TIER_PERFORMANCE); /* Performance keeps lod0 */
    CHECK(model_tier_table(blob, 153, 1).rows == NULL);                /* the row cut short behind the longer head */
    put32(blob, 92, 1u | (3u | 0x200u) << 16);
    CHECK(model_tier_table(blob, sizeof(blob), 1).rows == NULL);       /* 0x200 (MODEL_TIER_NEAR_WU) only on a one-word far head */
    put32(blob, 92, 1u | MODEL_TIER_LADDER << 16);
    CHECK(model_tier_table(blob, sizeof(blob), 1).rows == NULL);       /* a ladder without Halo LOD rows */
    put32(blob, 92, 1u | (3u | MODEL_TIER_LADDER) << 16);
    putf(blob, 140, 90.0f);                                            /* high below medium: not a ladder */
    t = model_tier_table(blob, sizeof(blob), 1);
    CHECK(t.rows != NULL && t.ladder[0] == 0.0f);
    CHECK(model_tier_cinematic(&t, MODEL_TIER_FIDELITY, 457.0f, 1.0f, 1.0f, 0) == MODEL_TIER_FIDELITY);

    /* character tier side paks: OBJECT DETAIL -> the pak its level loads (Xtreme takes Fidelity's: no super high), a row by tag */
    CHECK(model_tier_pak_tier(MODEL_TIER_PERFORMANCE) == MODEL_TIER_PAK_NONE);
    CHECK(model_tier_pak_tier(MODEL_TIER_BALANCED) == MODEL_TIER_PAK_BALANCED);
    CHECK(model_tier_pak_tier(MODEL_TIER_FIDELITY) == MODEL_TIER_PAK_FIDELITY);
    CHECK(model_tier_pak_tier(MODEL_TIER_XTREME) == MODEL_TIER_PAK_FIDELITY);
    CHECK(model_tier_pak_tier(7) == MODEL_TIER_PAK_NONE);
    CHECK(model_tier_pak_name(MODEL_TIER_PAK_NONE) == NULL);
    CHECK(!strcmp(model_tier_pak_name(MODEL_TIER_PAK_BALANCED), "models_b.pak"));
    CHECK(!strcmp(model_tier_pak_name(MODEL_TIER_PAK_FIDELITY), "models_f.pak"));
    {
        const uint32_t rows[2 * MODEL_TIER_PAK_WORDS] = { 420, 64, 1000, 0xABCD, 777, 1088, 50, 0x1234 };
        CHECK(model_tier_pak_find(rows, 2, 420) == 0);
        CHECK(model_tier_pak_find(rows, 2, 777) == 1);
        CHECK(model_tier_pak_find(rows, 2, 64) == -1);    /* an offset is not a tag */
        CHECK(model_tier_pak_find(rows, 1, 777) == -1);   /* past the count */
        CHECK(model_tier_pak_find(NULL, 0, 420) == -1);
    }

    /* the Jackal's far head (convert_models.py CHARACTER_NEAR_WU, her ruling 2026-11-10): one word per permutation | MODEL_TIER_NEAR_WU, far_pixels, radius */
    {
        uint8_t jk[160];
        memset(jk, 0, sizeof(jk));
        put32(jk, 88, 128); put32(jk, 92, 2u | ((1u | MODEL_TIER_NEAR_WU) << 16));
        putf(jk, 128, 30.0f); putf(jk, 132, 0.45f); put16(jk, 136, -1); put16(jk, 138, -1);
        model_tier_t w = model_tier_table(jk, sizeof(jk), 2);
        CHECK(w.rows == jk + 136 && w.words == 1 && w.near_wu && w.far_pixels == 30.0f && w.radius == 0.45f);
        CHECK(model_tier_geom(&w, 0, MODEL_TIER_XTREME, 5, 9) == 5);   /* no near tier geometry: lod0 (Halo's super low) at every OBJECT DETAIL */
        put32(jk, 92, 2u | (1u << 16));
        CHECK(!model_tier_table(jk, sizeof(jk), 2).near_wu);           /* the plain far head: the pixel switch as before */
        put32(jk, 92, 2u | ((3u | MODEL_TIER_LADDER | MODEL_TIER_NEAR_WU) << 16));
        CHECK(model_tier_table(jk, sizeof(jk), 2).rows == NULL);       /* only a far head carries it, never a Halo LOD ladder */
        put32(jk, 92, 2u | (MODEL_TIER_NEAR_WU << 16));
        CHECK(model_tier_table(jk, sizeof(jk), 2).rows == NULL);       /* nor a hands table (no head) */
        put32(jk, 92, 2u | (0x400u << 16));
        CHECK(model_tier_table(jk, sizeof(jk), 2).rows == NULL);       /* an unknown flag: none */
    }
    /* the switch: 4 / 5 / 6 / 7 wu by OBJECT DETAIL, an unknown tier as Xtreme, held within `hold` of the edge */
    CHECK(model_tier_near_wu(MODEL_TIER_PERFORMANCE) == 4.0f && model_tier_near_wu(MODEL_TIER_BALANCED) == 5.0f);
    CHECK(model_tier_near_wu(MODEL_TIER_FIDELITY) == 6.0f && model_tier_near_wu(MODEL_TIER_XTREME) == 7.0f && model_tier_near_wu(9) == 7.0f);
    CHECK(!model_tier_far_wu_hold(4.9f, MODEL_TIER_BALANCED, 0, 0.25f) && !model_tier_far_wu_hold(5.2f, MODEL_TIER_BALANCED, 0, 0.25f));   /* near stays near inside edge + hold */
    CHECK(model_tier_far_wu_hold(5.3f, MODEL_TIER_BALANCED, 0, 0.25f));
    CHECK(model_tier_far_wu_hold(4.8f, MODEL_TIER_BALANCED, 1, 0.25f) && !model_tier_far_wu_hold(4.7f, MODEL_TIER_BALANCED, 1, 0.25f));   /* far stays far down to edge - hold */
    CHECK(!model_tier_far_wu_hold(3.9f, MODEL_TIER_PERFORMANCE, 0, 0.0f) && model_tier_far_wu_hold(4.1f, MODEL_TIER_PERFORMANCE, 0, 0.0f));
    CHECK(!model_tier_far_wu_hold(6.9f, MODEL_TIER_XTREME, 0, 0.0f) && model_tier_far_wu_hold(7.1f, MODEL_TIER_XTREME, 0, 0.0f));

    if (failures) return 1;
    printf("model tier ok\n");
    return 0;
}
