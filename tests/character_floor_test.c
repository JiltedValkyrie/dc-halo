/* Host test of the character near floor (level.c draw_models character_floor, user rulings 2026-10-22: "never show that up close"): a non-hero
 * character's far head (convert_models.py CHARACTER_FLOOR) read by src/model_tier.h, the OpenCE far switch at each model's own super-low cutoff
 * (models.c:1059-1063, the bounding sphere's projected diameter), src/impostor.c floor_near, and the retired character LOD rule (placement_lod.h).
 * decide() is draw_models' order: impostor_choose, then OpenCE's switch for a model with far_pixels (not when the list is full), then the
 * editor / character LOD rule with `character` off for a character with a floor. */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "impostor.h"
#include "model_tier.h"
#include "placement_lod.h"

static int failures;
#define CHECK(cond) do { if (!(cond)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #cond); failures++; } } while (0)

#define FOCAL (320.0f / 0.70020753821f)   /* level.c focal: 320 / tan(35 degrees) */

static void put32(uint8_t *d, unsigned at, uint32_t v) { memcpy(d + at, &v, 4); }
static void putf(uint8_t *d, unsigned at, float v) { memcpy(d + at, &v, 4); }
static void put16(uint8_t *d, unsigned at, int16_t v) { memcpy(d + at, &v, 2); }

/* A far head as convert_models writes it: one word per permutation, all -1, far_pixels and radius first. */
static model_tier_t floor_table(uint8_t *blob, unsigned size, unsigned perms, float far_pixels, float radius) {
    memset(blob, 0, size);
    put32(blob, 88, 128);
    put32(blob, 92, perms | 1u << 16);
    putf(blob, 128, far_pixels);
    putf(blob, 132, radius);
    for (unsigned p = 0; p < perms; p++) put16(blob, 136 + 2 * p, -1);
    return model_tier_table(blob, size, perms);
}

typedef struct { int all_cards, always_far, pressure, list_full, latch, cinema, lod; uint32_t spent; } frame_t;

static int decide(const model_tier_t *t, float depth, int has_card, const frame_t *f) {
    const int lod_far = model_tier_far(t, FOCAL, 1.0f, depth, 0);
    const int char_floor = t->far_pixels > 0.0f;
    impostor_choice_t c;
    memset(&c, 0, sizeof(c));
    c.has_card = has_card;
    c.locked = f->cinema;   /* a cutscene character (not a card actor) */
    c.animated = 1;
    c.list_full = f->list_full;
    c.pressure = f->pressure;
    c.radius_px = FOCAL * t->radius / depth;
    c.distance_sq = depth * depth;
    c.spent = f->spent;
    c.budget = 12000;
    c.lod_pixels = f->cinema ? 0.0f : 96.0f;
    c.card_pixels = f->cinema ? 0.0f : 6.0f;
    c.card_distance = f->cinema ? 0.0f : 9.0f;
    c.actor = 1;
    c.all_cards = f->all_cards;
    c.always_far = f->always_far;
    c.keep_far = f->cinema;
    c.floor_near = char_floor && !lod_far;
    int mode = impostor_choose(&c);
    if (t->far_pixels > 0.0f && !c.list_full && (mode == IMPOSTOR_DRAW_NEAR || mode == IMPOSTOR_DRAW_FAR))
        mode = lod_far ? IMPOSTOR_DRAW_FAR : IMPOSTOR_DRAW_NEAR;
    placement_lod_in_t in = { .mode = mode, .lod = f->lod, .exempt = 0, .character = !char_floor,
                              .auto_low = f->latch || depth > 12.0f, .list_full = f->list_full };
    return placement_lod_mode(&in);
}

int main(void) {
    uint8_t blob[192];

    /* the table: words 1, head 8, rows -1 keep lod0 at every tier */
    model_tier_t t = floor_table(blob, sizeof(blob), 13, 30.0f, 0.40f);
    CHECK(t.rows == blob + 136 && t.words == 1 && t.far_pixels == 30.0f && t.radius == 0.40f);
    for (unsigned tier = MODEL_TIER_PERFORMANCE; tier <= MODEL_TIER_XTREME; tier++)
        CHECK(model_tier_geom(&t, 12, tier, 5, 20) == 5);
    CHECK(model_tier_cinematic(&t, MODEL_TIER_FIDELITY, FOCAL, 1.0f, 3.0f, 0) == MODEL_TIER_FIDELITY);   /* not a Halo LOD ladder */
    CHECK(model_tier_table(blob, 136 + 2 * 12, 13).rows == NULL);   /* the last row cut short */

    /* the floor distance per model: focal * 2 * radius / cutoff (OpenCE detail_cutoff_pixels[1], the bipd bounding radius) */
    static const struct { const char *name; float px, radius, wu; } models[] = {
        { "marine", 30.0f, 0.40f, 12.2f }, { "elite", 50.0f, 0.44f, 8.0f }, { "grunt", 50.0f, 0.48f, 8.8f }, { "jackal", 50.0f, 0.45f, 8.2f },
    };
    for (unsigned i = 0; i < sizeof(models) / sizeof(models[0]); i++) {
        t = floor_table(blob, sizeof(blob), 2, models[i].px, models[i].radius);
        const float edge = FOCAL * 2.0f * models[i].radius / models[i].px;
        printf("%-7s cutoff %2.0f px  radius %.2f  floor %.2f wu\n", models[i].name, models[i].px, models[i].radius, edge);
        CHECK(fabsf(edge - models[i].wu) < 0.06f);
        CHECK(!model_tier_far(&t, FOCAL, 1.0f, edge - 0.05f, 0));
        CHECK(model_tier_far(&t, FOCAL, 1.0f, edge + 0.05f, 0));
        CHECK(!model_tier_far(&t, FOCAL, 1.0f, -(edge - 0.05f), 0));   /* the depth's absolute value */
        CHECK(!model_tier_far(&t, FOCAL, 1.0f, edge + 5.0f, 1));      /* a movie star in a cinematic: never */
    }

    /* the hold band: within 0.25 wu of the edge a character keeps last frame's state; outside it the plain switch (model_tier_far_hold) */
    {
        t = floor_table(blob, sizeof(blob), 2, 30.0f, 0.40f);
        const float edge = FOCAL * 2.0f * 0.40f / 30.0f;
        CHECK(!model_tier_far_hold(&t, FOCAL, 1.0f, edge + 0.2f, 0, 0, 0.25f));    /* was near: stays near just past the edge */
        CHECK(model_tier_far_hold(&t, FOCAL, 1.0f, edge + 0.2f, 0, 1, 0.25f));     /* was far: stays far */
        CHECK(model_tier_far_hold(&t, FOCAL, 1.0f, edge - 0.2f, 0, 1, 0.25f));     /* was far: stays far just inside the edge */
        CHECK(!model_tier_far_hold(&t, FOCAL, 1.0f, edge - 0.2f, 0, 0, 0.25f));    /* was near: near */
        CHECK(model_tier_far_hold(&t, FOCAL, 1.0f, edge + 0.3f, 0, 0, 0.25f));     /* past the band: far whatever it was */
        CHECK(!model_tier_far_hold(&t, FOCAL, 1.0f, edge - 0.3f, 0, 1, 0.25f));    /* inside the band: near whatever it was */
        for (float z = 1.0f; z < 40.0f; z += 0.37f) {   /* hold 0: model_tier_far exactly, any state */
            CHECK(model_tier_far_hold(&t, FOCAL, 1.0f, z, 0, 0, 0.0f) == model_tier_far(&t, FOCAL, 1.0f, z, 0));
            CHECK(model_tier_far_hold(&t, FOCAL, 1.0f, z, 0, 1, 0.0f) == model_tier_far(&t, FOCAL, 1.0f, z, 0));
        }
        CHECK(!model_tier_far_hold(&t, FOCAL, 1.0f, edge + 5.0f, 1, 1, 0.25f));    /* a movie star in a cinematic: never */
        /* a camera jittering 0.2 wu across the edge flips nothing once it is in a state: 20 frames, no change after the first */
        int state = 0, flips = 0;
        for (int i = 0; i < 20; i++) {
            const int far = model_tier_far_hold(&t, FOCAL, 1.0f, edge + (i & 1 ? 0.2f : -0.2f), 0, state, 0.25f);
            flips += far != state;
            state = far;
        }
        CHECK(flips == 0);
        state = 0; flips = 0;   /* the plain switch flips on every frame */
        for (int i = 0; i < 20; i++) {
            const int far = model_tier_far(&t, FOCAL, 1.0f, edge + (i & 1 ? 0.2f : -0.2f), 0);
            flips += far != state;
            state = far;
        }
        CHECK(flips == 19 || flips == 20);
    }

    /* the marine through draw_models' order */
    t = floor_table(blob, sizeof(blob), 13, 30.0f, 0.40f);
    const frame_t performance = { .all_cards = 1, .always_far = 1 };
    const frame_t crowded = { .all_cards = 1, .always_far = 1, .pressure = 1, .latch = 1, .spent = 11000 };
    const frame_t hangar = { .cinema = 1, .latch = 1 };   /* a10's hangar: 20 marines, the 5000 triangle latch on */
    for (float d = 1.0f; d < 12.1f; d += 0.5f) {
        CHECK(decide(&t, d, 1, &performance) == IMPOSTOR_DRAW_NEAR);   /* no Performance card, no always_far inside the floor */
        CHECK(decide(&t, d, 0, &performance) == IMPOSTOR_DRAW_NEAR);
        CHECK(decide(&t, d, 1, &crowded) == IMPOSTOR_DRAW_NEAR);       /* no pressure, budget or latch far inside the floor */
        CHECK(decide(&t, d, 0, &hangar) == IMPOSTOR_DRAW_NEAR);        /* the latch is retired for a character with a floor */
    }
    CHECK(decide(&t, 12.4f, 1, &performance) == IMPOSTOR_DRAW_CARD);   /* past the floor the port's rules again: the Performance card */
    CHECK(decide(&t, 12.4f, 0, &performance) == IMPOSTOR_DRAW_FAR);
    CHECK(decide(&t, 12.4f, 0, &hangar) == IMPOSTOR_DRAW_FAR);         /* OpenCE's super low */
    {   /* a full list still drops it */
        frame_t full = hangar;
        full.list_full = 1;
        CHECK(decide(&t, 3.0f, 0, &full) == IMPOSTOR_DRAW_FAR);       /* keep_far: the lowest mesh */
        full = performance;
        full.list_full = 1;
        CHECK(decide(&t, 3.0f, 1, &full) == IMPOSTOR_DRAW_CARD);
    }
    {   /* the editor's pins stay the user's: LOW inside the floor is far, HIGH past it near */
        frame_t pinned = hangar;
        pinned.lod = PLOD_LOW;
        CHECK(decide(&t, 3.0f, 0, &pinned) == IMPOSTOR_DRAW_FAR);
        pinned.lod = PLOD_HIGH;
        CHECK(decide(&t, 20.0f, 0, &pinned) == IMPOSTOR_DRAW_NEAR);
    }

    /* without a far head (cutoff 0: crewman, pilot, flood bodies) nothing changes: the port's rules and the character LOD rule */
    memset(blob, 0, sizeof(blob));
    t = model_tier_table(blob, sizeof(blob), 13);
    t.radius = 0.40f;   /* decide() reads it for radius_px only */
    CHECK(decide(&t, 3.0f, 1, &performance) == IMPOSTOR_DRAW_CARD);
    CHECK(decide(&t, 3.0f, 0, &performance) == IMPOSTOR_DRAW_FAR);
    CHECK(decide(&t, 3.0f, 0, &hangar) == IMPOSTOR_DRAW_FAR);          /* the latch, as before */
    CHECK(decide(&t, 3.0f, 0, &(frame_t){ .cinema = 1 }) == IMPOSTOR_DRAW_NEAR);

    /* impostor_choose alone: floor_near keeps a forced card and the mesh range */
    impostor_choice_t c;
    memset(&c, 0, sizeof(c));
    c.floor_near = 1; c.has_card = 1; c.force_card = 1; c.budget = 12000;
    CHECK(impostor_choose(&c) == IMPOSTOR_DRAW_CARD);
    c.force_card = 0; c.beyond_mesh = 1;
    CHECK(impostor_choose(&c) == IMPOSTOR_DRAW_CARD);
    c.has_card = 0;
    CHECK(impostor_choose(&c) == IMPOSTOR_DRAW_NONE);
    c.beyond_mesh = 0; c.force_mesh = 1; c.always_far = 1; c.pressure = 1;
    CHECK(impostor_choose(&c) == IMPOSTOR_DRAW_NEAR);

    if (failures) return 1;
    printf("character floor ok\n");
    return 0;
}
