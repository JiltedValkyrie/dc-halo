/* gcc -std=c11 -Wall -Wextra -Werror -Isrc -Ithird_party/SH4DER-PVR/third_party/sh4zam/include tests/impostor_test.c src/impostor.c -lm   [impostors.pak]
 * Card choice, view pick, card geometry; with an impostors.pak argument every blob in it must parse. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "env_levels.h"
#include "impostor.h"

static int failures;
#define CHECK(cond, ...) do { if (!(cond)) { failures++; printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static void put(uint8_t *b, unsigned off, const void *v, unsigned n) { memcpy(b + off, v, n); }

/* A blob like bake_impostors.py writes: two side views and one from above, 2 x 2 grid. */
static unsigned make_blob(uint8_t *b) {
    uint16_t version = 1, cels = 3, side = 256, grid = 2;
    float half = 0.8f, radius = 0.6f, cutoff = 5.0f, centre[3] = { 0, 0, 0.3f };
    uint32_t tex_offset = 160, tex_size = 64;
    const float cel[3][9] = {
        { 1, 0, 0,  0, -1, 0,  0, 0, 1 },   /* camera in front (+x): image right -y, up +z */
        { 0, 1, 0,  1, 0, 0,   0, 0, 1 },   /* camera on the left (+y) */
        { 0, 0, 1,  0, -1, 0,  1, 0, 0 },   /* camera above: up +x */
    };
    memset(b, 0, 256);
    memcpy(b, "DCIM", 4);
    put(b, 4, &version, 2); put(b, 6, &cels, 2); put(b, 8, &side, 2); put(b, 10, &grid, 2);
    b[12] = 0; b[13] = 7; b[14] = 9;
    put(b, 16, &half, 4); put(b, 20, &radius, 4); put(b, 24, &cutoff, 4); put(b, 28, centre, 12);
    put(b, 40, &tex_offset, 4); put(b, 44, &tex_size, 4);
    put(b, 48, cel, sizeof(cel));
    return 224;
}

static int near(float a, float b) { return fabsf(a - b) < 1e-4f; }

static void test_parse_and_pick(void) {
    uint8_t b[256];
    unsigned size = make_blob(b);
    impostor_t im;
    CHECK(impostor_parse(&im, b, size) == 0, "valid blob parses");
    CHECK(im.cels == 3 && im.side == 256 && im.grid == 2 && near(im.half, 0.8f) && near(im.cutoff0, 5.0f) &&
          near(im.centre[2], 0.3f), "header fields");
    CHECK(impostor_parse(&im, b, 47) < 0, "short blob refused");
    b[4] = 2;
    CHECK(impostor_parse(&im, b, size) < 0, "unknown version refused");
    b[4] = 1;
    uint32_t odd = 161;
    put(b, 40, &odd, 4);
    CHECK(impostor_parse(&im, b, size) < 0, "unaligned texture refused");
    make_blob(b);
    impostor_parse(&im, b, size);
    CHECK(impostor_pick(&im, (const float[3]){ 5, 0.5f, 1 }) == 0, "front");
    CHECK(impostor_pick(&im, (const float[3]){ 0.2f, 3, 0 }) == 1, "left");
    CHECK(impostor_pick(&im, (const float[3]){ 0.1f, 0.1f, 9 }) == 2, "above");
    float uv[4];
    impostor_uv(&im, 2, uv);
    CHECK(near(uv[0], 0) && near(uv[1], 0.5f) && near(uv[2], 0.5f) && near(uv[3], 1), "cell (0, 1) of a 2 x 2 grid");
}

static void test_card(void) {
    float q[4][3];
    const float centre[3] = { 0, 0, 10 }, up[3] = { 0, 1, 0 }, right[3] = { 1, 0, 0 };
    CHECK(impostor_card(centre, up, right, 1, 0, 0.0625f, q), "card in front");
    CHECK(near(q[0][0], -1) && near(q[0][1], 1) && near(q[3][0], 1) && near(q[3][1], -1) && near(q[0][2], 10),
          "upright: TL (-1, 1), BR (1, -1)");
    /* seen from above: the view's up (model forward) lies in the screen plane, rotated 90 degrees */
    const float up_side[3] = { -1, 0, 0 };
    impostor_card(centre, up_side, right, 1, 0, 0.0625f, q);
    CHECK(near(q[0][0], -1) && near(q[0][1], -1), "rolled: top-left corner follows the view's up, got %f %f", q[0][0], q[0][1]);
    /* up straight along the eye ray: right decides */
    const float up_ray[3] = { 0, 0, 1 }, right_down[3] = { 0, -1, 0 };
    impostor_card(centre, up_ray, right_down, 1, 0, 0.0625f, q);
    CHECK(near(q[1][0] - q[0][0], 0) && near(q[1][1] - q[0][1], -2), "top edge follows the view's right: %f %f",
          q[1][0] - q[0][0], q[1][1] - q[0][1]);
    /* bias: pulled 2 units toward the eye, shrunk to keep its size on screen */
    impostor_card(centre, up, right, 1, 2, 0.0625f, q);
    CHECK(near(q[0][2], 8) && near(q[3][0], 0.8f), "bias 2: depth 8, half 0.8; got %f %f", q[0][2], q[3][0]);
    CHECK(near(q[3][0] / q[3][2], 0.1f), "same screen size");
    const float behind[3] = { 0, 0, 0.05f };
    CHECK(!impostor_card(behind, up, right, 1, 0, 0.0625f, q), "inside the near plane: nothing");
}

static void test_choose(void) {
    impostor_choice_t c = { .has_card = 1, .radius_px = 60, .budget = 1000 };
    CHECK(impostor_choose(&c) == IMPOSTOR_DRAW_NEAR, "big and cheap: near mesh");
    c.animated = 1; c.distance_sq = 15.0f * 15.0f;
    CHECK(impostor_choose(&c) == IMPOSTOR_DRAW_NEAR, "posed marine at 15 world units keeps mesh");
    c.distance_sq = 15.01f * 15.01f;
    CHECK(impostor_choose(&c) == IMPOSTOR_DRAW_CARD, "posed marine beyond 15 world units uses card");
    c.animated = 0;
    CHECK(impostor_choose(&c) == IMPOSTOR_DRAW_CARD, "object beyond 15 world units uses card");
    c.locked = 1;
    CHECK(impostor_choose(&c) == IMPOSTOR_DRAW_NEAR, "distance cannot flatten cinematic hero or space geometry");
    c.locked = 0; c.has_card = 0;
    CHECK(impostor_choose(&c) == IMPOSTOR_DRAW_NEAR, "missing distant card retains mesh fallback");
    c.has_card = 1; c.distance_sq = 0;
    c.force_card = 1;
    CHECK(impostor_choose(&c) == IMPOSTOR_DRAW_CARD, "Card request (REPRESENTATION 2 / byte 29 == 2): card even nearby");
    c.locked = 1;
    CHECK(impostor_choose(&c) == IMPOSTOR_DRAW_NEAR, "moving hero keeps mesh despite card policy");
    c.locked = 0; c.has_card = 0;
    CHECK(impostor_choose(&c) == IMPOSTOR_DRAW_NONE, "required missing card never falls back to mesh");
    c.force_card = 0; c.has_card = 1;
    c.radius_px = 40;
    CHECK(impostor_choose(&c) == IMPOSTOR_DRAW_FAR, "under the LOD size: far mesh");
    c.radius_px = 2;
    CHECK(impostor_choose(&c) == IMPOSTOR_DRAW_CARD, "small on screen: card");
    c.animated = 1;
    CHECK(impostor_choose(&c) == IMPOSTOR_DRAW_FAR, "an animating biped keeps its mesh");
    c.animated = 0; c.radius_px = 60; c.spent = 1001;
    CHECK(impostor_choose(&c) == IMPOSTOR_DRAW_CARD, "budget spent: the farther objects go flat");
    c.spent = 200; c.pressure = 1;
    CHECK(impostor_choose(&c) == IMPOSTOR_DRAW_NEAR, "pressure: the nearest keep their near mesh");
    c.spent = 300;
    CHECK(impostor_choose(&c) == IMPOSTOR_DRAW_FAR, "pressure: half the budget, far after a quarter");
    c.spent = 600;
    CHECK(impostor_choose(&c) == IMPOSTOR_DRAW_CARD, "pressure: card after half");
    c.spent = 0; c.pressure = 0; c.beyond_mesh = 1;
    CHECK(impostor_choose(&c) == IMPOSTOR_DRAW_CARD, "past MODEL_FAR: card");
    c.has_card = 0;
    CHECK(impostor_choose(&c) == IMPOSTOR_DRAW_NONE, "past MODEL_FAR without a card: not drawn (old rule)");
    c.beyond_mesh = 0; c.pressure = 1;
    CHECK(impostor_choose(&c) == IMPOSTOR_DRAW_FAR, "no card, pressure: far unless a hero (old rule)");
    c.hero = 1; c.spent = 400;
    CHECK(impostor_choose(&c) == IMPOSTOR_DRAW_NEAR, "no card hero under pressure: near until half the full budget");
    c.list_full = 1;
    CHECK(impostor_choose(&c) == IMPOSTOR_DRAW_NONE, "list full, no card: dropped (old rule)");
    c.has_card = 1;
    CHECK(impostor_choose(&c) == IMPOSTOR_DRAW_CARD, "list full with a card: card instead of nothing");
    c.locked = 1;
    CHECK(impostor_choose(&c) == IMPOSTOR_DRAW_NONE, "locked never a card");
    c.list_full = 0; c.radius_px = 1;
    CHECK(impostor_choose(&c) == IMPOSTOR_DRAW_NEAR, "locked: near at any size");
}

/* VIDEO MORE object detail: High is the old fixed thresholds (and an unset choice), Med and Low switch sooner. */
static void test_detail_levels(void) {
    const impostor_detail_t *lo = &impostor_detail_levels[0], *med = &impostor_detail_levels[1],
                            *hi = &impostor_detail_levels[2];
    CHECK(hi->lod_pixels < 0.01f && hi->card_pixels == 3 && hi->card_distance > 1e8f && !hi->all_cards && !hi->always_far, "fidelity: near mesh at any size or range, cards only by budget");
    CHECK(med->lod_pixels == 64 && med->card_pixels == 4 && med->card_distance == 12, "medium thresholds");
    CHECK(lo->lod_pixels == 96 && lo->card_pixels == 6 && lo->card_distance == 9, "performance thresholds");
    CHECK(lo->all_cards && lo->always_far && !med->all_cards && !med->always_far, "only performance forces actor cards and the lowest LOD");
    /* the Chief's reflection quality rides on the preset (src/env_levels.h, docs/archive/campaign/CAMPAIGN_PRESENTATION.md "Preset mapping") */
    CHECK(lo->env_level == ENV_LEVEL_VISOR && med->env_level == ENV_LEVEL_TESS && hi->env_level == ENV_LEVEL_FULL, "env level per preset: visor, tessellated visor, full");
    for (int i = 0; i < IMPOSTOR_DETAIL_LEVELS; i++)
        CHECK(impostor_detail_levels[i].env_level >= ENV_LEVEL_VISOR && impostor_detail_levels[i].env_level <= ENV_LEVELS, "env level %d in range", i);
    const impostor_detail_t *levels[3] = { lo, med, hi };
    int far_at_60[3], card_at_3px[3], card_at_10wu[3], card_at_13wu[3];
    for (int i = 0; i < 3; i++) {
        impostor_choice_t c = { .has_card = 1, .radius_px = 60, .budget = 1000, .lod_pixels = levels[i]->lod_pixels,
                                .card_pixels = levels[i]->card_pixels, .card_distance = levels[i]->card_distance,
                                .all_cards = levels[i]->all_cards, .always_far = levels[i]->always_far };
        far_at_60[i] = impostor_choose(&c) == IMPOSTOR_DRAW_FAR;
        c.radius_px = 3.5f;
        card_at_3px[i] = impostor_choose(&c) == IMPOSTOR_DRAW_CARD;
        c.radius_px = 200; c.distance_sq = 10 * 10;
        card_at_10wu[i] = impostor_choose(&c) == IMPOSTOR_DRAW_CARD;
        c.distance_sq = 13 * 13;
        card_at_13wu[i] = impostor_choose(&c) == IMPOSTOR_DRAW_CARD;
    }
    CHECK(far_at_60[0] && far_at_60[1] && !far_at_60[2], "60 px: far mesh on low and medium, near on high");
    CHECK(card_at_3px[0] && card_at_3px[1] && !card_at_3px[2], "3.5 px: card on low and medium only");
    CHECK(card_at_10wu[0] && !card_at_10wu[1] && !card_at_10wu[2], "10 wu: card on low only");
    CHECK(card_at_13wu[0] && card_at_13wu[1] && !card_at_13wu[2], "13 wu: card on low and medium");
    /* Performance: an actor with a card is a card at any range; one without, or a prop, the lowest LOD. Fidelity keeps LOD0 until the budget says otherwise. */
    impostor_choice_t p = { .has_card = 1, .actor = 1, .radius_px = 200, .budget = 1000, .all_cards = 1, .always_far = 1 };
    CHECK(impostor_choose(&p) == IMPOSTOR_DRAW_CARD, "performance: actor with a card, close and big, still a card");
    p.has_card = 0;
    CHECK(impostor_choose(&p) == IMPOSTOR_DRAW_FAR, "performance: actor without a card, lowest LOD");
    p.has_card = 1; p.actor = 0;
    CHECK(impostor_choose(&p) == IMPOSTOR_DRAW_FAR, "performance: a prop with a card, lowest LOD (never LOD0)");
    p.actor = 1; p.force_mesh = 1;
    CHECK(impostor_choose(&p) == IMPOSTOR_DRAW_FAR, "performance: mesh-forced actor, lowest LOD");
    p.force_mesh = 0; p.locked = 1;
    CHECK(impostor_choose(&p) == IMPOSTOR_DRAW_NEAR, "performance: locked hero keeps the near mesh");
    impostor_choice_t f = { .has_card = 1, .actor = 1, .radius_px = 5, .budget = 1000, .lod_pixels = hi->lod_pixels,
                            .card_pixels = hi->card_pixels, .card_distance = hi->card_distance, .distance_sq = 200 * 200 };
    CHECK(impostor_choose(&f) == IMPOSTOR_DRAW_NEAR, "fidelity: far away but affordable, still LOD0");
    f.spent = 600;
    CHECK(impostor_choose(&f) == IMPOSTOR_DRAW_FAR, "fidelity: budget half spent, far mesh");
    f.spent = 1001;
    CHECK(impostor_choose(&f) == IMPOSTOR_DRAW_CARD, "fidelity: budget spent, card");
    /* A shooter past the mesh range is still drawn, on any quality: card with one, else the far mesh. */
    impostor_choice_t s = { .has_card = 1, .actor = 1, .shooter = 1, .beyond_mesh = 1, .radius_px = 2, .budget = 1000 };
    CHECK(impostor_choose(&s) == IMPOSTOR_DRAW_CARD, "shooter beyond range with a card: card");
    s.has_card = 0;
    CHECK(impostor_choose(&s) == IMPOSTOR_DRAW_FAR, "shooter beyond range without a card: far mesh");
    s.shooter = 0;
    CHECK(impostor_choose(&s) == IMPOSTOR_DRAW_NONE, "same actor not shooting: culled as before");
    impostor_choice_t c = { .has_card = 1, .radius_px = 40, .budget = 1000, .force_mesh = 1, .lod_pixels = 30 };
    CHECK(impostor_choose(&c) == IMPOSTOR_DRAW_NEAR, "force_mesh obeys the chosen LOD size too");
    c.has_card = 0; c.force_mesh = 0; c.distance_sq = 10 * 10; c.card_distance = 9;
    CHECK(impostor_choose(&c) == IMPOSTOR_DRAW_NEAR, "no card: the card distance does not drop the mesh");
}

static void test_force_mesh(void) {
    impostor_choice_t c = { .has_card = 1, .radius_px = 60, .budget = 1000, .force_mesh = 1 };
    /* The card rules are off: a posed object far away, a small one, a spent budget all keep a mesh. */
    c.distance_sq = 40.0f * 40.0f;
    CHECK(impostor_choose(&c) == IMPOSTOR_DRAW_NEAR, "force_mesh: beyond the card distance still a near mesh");
    c.radius_px = 2;
    CHECK(impostor_choose(&c) == IMPOSTOR_DRAW_FAR, "force_mesh: tiny on screen is the far mesh, never a card");
    c.radius_px = 60; c.spent = 1001;
    CHECK(impostor_choose(&c) == IMPOSTOR_DRAW_FAR, "force_mesh: budget spent is the far mesh, never a card");
    c.spent = 0; c.pressure = 1;
    CHECK(impostor_choose(&c) == IMPOSTOR_DRAW_FAR, "force_mesh: pressure thins it like an object without a card");
    c.hero = 1;
    CHECK(impostor_choose(&c) == IMPOSTOR_DRAW_NEAR, "force_mesh: a hero keeps its near mesh under pressure");
    c.hero = 0; c.pressure = 0;
    /* The mesh range of the port still applies. */
    c.beyond_mesh = 1;
    CHECK(impostor_choose(&c) == IMPOSTOR_DRAW_NONE, "force_mesh: past the mesh range it is not drawn, not carded");
    c.beyond_mesh = 0;
    /* A full vertex list wins: no room for a mesh, and the override forbids the card replacement. */
    c.list_full = 1;
    CHECK(impostor_choose(&c) == IMPOSTOR_DRAW_NONE, "list_full beats force_mesh: nothing, not a card");
    c.force_mesh = 0;
    CHECK(impostor_choose(&c) == IMPOSTOR_DRAW_CARD, "list_full without force_mesh keeps the card replacement");
    c.force_mesh = 1; c.list_full = 0;
    /* A model without an atlas is no different. */
    c.has_card = 0;
    CHECK(impostor_choose(&c) == IMPOSTOR_DRAW_NEAR, "force_mesh without an atlas: near mesh");
    /* force_card wins over force_mesh (level.c never sets both: a vehicle placement marked mesh is not force_card); locked still means a near mesh. */
    c.has_card = 1; c.force_card = 1;
    CHECK(impostor_choose(&c) == IMPOSTOR_DRAW_CARD, "force_card beats force_mesh");
    c.has_card = 0;
    CHECK(impostor_choose(&c) == IMPOSTOR_DRAW_NONE, "force_card with no atlas: not drawn, never a mesh");
    c.force_card = 0; c.locked = 1; c.list_full = 0;
    CHECK(impostor_choose(&c) == IMPOSTOR_DRAW_NEAR, "locked + force_mesh: near mesh");
    c.list_full = 1;
    CHECK(impostor_choose(&c) == IMPOSTOR_DRAW_NONE, "locked + list_full + force_mesh: dropped");
    /* A cutscene character is locked to its mesh, and OpenCE drops no object for a vertex budget: with room left in the list it keeps its far mesh. */
    impostor_choice_t k = { .locked = 1, .list_full = 1, .keep_far = 1, .radius_px = 60, .budget = 1000 };
    CHECK(impostor_choose(&k) == IMPOSTOR_DRAW_FAR, "locked + list_full + keep_far: far mesh, not dropped");
    k.has_card = 1;
    CHECK(impostor_choose(&k) == IMPOSTOR_DRAW_FAR, "a locked object never becomes a card, keep_far or not");
    k.keep_far = 0;
    CHECK(impostor_choose(&k) == IMPOSTOR_DRAW_NONE, "without keep_far the share spent drops it");
    k.keep_far = 1; k.list_full = 0;
    CHECK(impostor_choose(&k) == IMPOSTOR_DRAW_NEAR, "keep_far changes nothing while the share has room");
    /* force_card with no atlas and a full list: still nothing, never a mesh or a card. */
    impostor_choice_t v = { .force_card = 1, .list_full = 1, .radius_px = 60, .budget = 1000 };
    CHECK(impostor_choose(&v) == IMPOSTOR_DRAW_NONE, "force_card, no atlas, list full: nothing");
    v.has_card = 1;
    CHECK(impostor_choose(&v) == IMPOSTOR_DRAW_CARD, "force_card with its atlas: card even with a full list");
}

/* The card residency policy (impostor.c) that level.c resolve_card_requests / cinematic_card_complete apply. */
static impostor_card_state_t st(int card, int mesh, int atlas, unsigned need, unsigned have) {
    impostor_card_state_t s = { card, mesh, atlas, need, have };
    return s;
}

static void test_card_policy(void) {
    impostor_card_state_t s;
    s = st(0, 0, IMPOSTOR_ATLAS_UNTRIED, 0, 0);
    CHECK(impostor_card_verdict(&s) == IMPOSTOR_CARD_NONE, "no request: nothing to settle");
    CHECK(!impostor_card_mesh_skippable(&s), "no request: mesh textures are needed");
    /* x10 a10b crewman: card actors beside mesh actors, atlas and every clip resident. The old predicate returned 0
     * here, which aborted the scene; it is simply resident and its mesh textures stay. */
    s = st(1, 1, IMPOSTOR_ATLAS_RESIDENT, 9, 9);
    CHECK(impostor_card_resident(&s) && impostor_card_verdict(&s) == IMPOSTOR_CARD_OK, "mixed card+mesh, resident: ok");
    CHECK(!impostor_card_mesh_skippable(&s), "mixed: mesh textures stay resident");
    s.mesh_requested = 0;
    CHECK(impostor_card_mesh_skippable(&s), "card only and resident: mesh textures can be skipped");
    s.clips_resident = 8;
    CHECK(!impostor_card_resident(&s) && impostor_card_verdict(&s) == IMPOSTOR_CARD_DEGRADE,
          "one clip short: degrade to the mesh, never abort");
    CHECK(!impostor_card_mesh_skippable(&s), "degraded: mesh textures load");
    CHECK(strstr(impostor_card_reason(&s), "clip"), "reason names the clips");
    s.mesh_requested = 1;
    CHECK(impostor_card_verdict(&s) == IMPOSTOR_CARD_DEGRADE, "mixed with a clip short: degrade");
    s = st(1, 0, IMPOSTOR_ATLAS_NO_ROW, 0, 0);
    CHECK(impostor_card_verdict(&s) == IMPOSTOR_CARD_DEGRADE && strstr(impostor_card_reason(&s), "row"),
          "no atlas row (excluded model): degrade, reason says so");
    static const int failure_states[] = { IMPOSTOR_ATLAS_UNTRIED, IMPOSTOR_ATLAS_NO_PAK, IMPOSTOR_ATLAS_NO_ROW,
                                          IMPOSTOR_ATLAS_BAD, IMPOSTOR_ATLAS_VRAM };
    for (unsigned i = 0; i < sizeof(failure_states) / sizeof(failure_states[0]); i++) {
        s = st(1, 0, failure_states[i], 0, 0);
        CHECK(impostor_card_verdict(&s) == IMPOSTOR_CARD_DEGRADE, "atlas state %d: degrade", failure_states[i]);
        CHECK(impostor_card_reason(&s)[0] && strcmp(impostor_card_reason(&s), "resident"),
              "atlas state %d has a reason", failure_states[i]);
    }
    s = st(1, 0, IMPOSTOR_ATLAS_VRAM, 9, 9);
    CHECK(impostor_card_verdict(&s) == IMPOSTOR_CARD_DEGRADE, "clips alone do not make a card resident");
    /* Hero without scripted atlases: the static atlas exists, its clips never do. */
    s = st(1, 0, IMPOSTOR_ATLAS_RESIDENT, 3, 0);
    CHECK(impostor_card_verdict(&s) == IMPOSTOR_CARD_DEGRADE, "hero with unbaked clips: degrade");
    /* A model without a clip graph needs only the static atlas (grunts, props). */
    s = st(1, 0, IMPOSTOR_ATLAS_RESIDENT, 0, 0);
    CHECK(impostor_card_verdict(&s) == IMPOSTOR_CARD_OK, "no clip graph: static atlas is enough");
    /* Vehicles follow the same rule as every model: a mesh by default (an atlas alone asks for nothing), Card is a request,
     * and a Card request without its atlas degrades to the mesh (no hide), the scene goes on. */
    s = st(0, 0, IMPOSTOR_ATLAS_RESIDENT, 0, 0);
    CHECK(impostor_card_verdict(&s) == IMPOSTOR_CARD_NONE && !impostor_card_mesh_skippable(&s),
          "vehicle on Default with a resident atlas: a mesh, its textures load");
    s = st(0, 0, IMPOSTOR_ATLAS_NO_ROW, 0, 0);
    CHECK(impostor_card_verdict(&s) == IMPOSTOR_CARD_NONE && !impostor_card_mesh_skippable(&s),
          "vehicle on Default without an atlas: a mesh, nothing to settle");
    s = st(1, 0, IMPOSTOR_ATLAS_RESIDENT, 0, 0);
    CHECK(impostor_card_verdict(&s) == IMPOSTOR_CARD_OK && impostor_card_mesh_skippable(&s), "vehicle set to Card with atlas");
    s = st(1, 1, IMPOSTOR_ATLAS_RESIDENT, 0, 0);
    CHECK(!impostor_card_mesh_skippable(&s), "a vehicle card beside a Model instance keeps its mesh textures");
    s = st(1, 0, IMPOSTOR_ATLAS_VRAM, 0, 0);
    CHECK(impostor_card_verdict(&s) == IMPOSTOR_CARD_DEGRADE && !impostor_card_mesh_skippable(&s),
          "vehicle set to Card without atlas (VRAM): degrade to the mesh");
    s = st(1, 0, IMPOSTOR_ATLAS_NO_ROW, 0, 0);
    CHECK(impostor_card_verdict(&s) == IMPOSTOR_CARD_DEGRADE && strstr(impostor_card_reason(&s), "row"),
          "vehicle set to Card without an atlas row: degrade, reason says so");
    /* Per-placement representation after the verdict: only a degraded request is cleared. */
    CHECK(impostor_card_representation(2, IMPOSTOR_CARD_DEGRADE) == 0, "degraded: card request cleared");
    CHECK(impostor_card_representation(2, IMPOSTOR_CARD_OK) == 2, "resident: card request kept");
    CHECK(impostor_card_representation(2, IMPOSTOR_CARD_NONE) == 2, "no verdict: representation unchanged");
    CHECK(impostor_card_representation(1, IMPOSTOR_CARD_DEGRADE) == 1, "mesh request is never touched");
    CHECK(impostor_card_representation(0, IMPOSTOR_CARD_DEGRADE) == 0, "default stays default");
}

static void test_pak(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) { CHECK(0, "cannot open %s", path); return; }
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t *d = malloc((size_t)size);
    CHECK(d && fread(d, 1, (size_t)size, f) == (size_t)size, "read pak");
    fclose(f);
    uint32_t count;
    memcpy(&count, d + 4, 4);
    CHECK(!memcmp(d, "DCIP", 4) && count > 0, "pak header");
    for (uint32_t i = 0; i < count; i++) {
        uint32_t row[3];
        memcpy(row, d + 8 + 12 * i, 12);
        impostor_t im;
        CHECK(row[1] % 32 == 0 && row[1] + row[2] <= (uint32_t)size, "entry %u in bounds", i);
        CHECK(impostor_parse(&im, d + row[1], row[2]) == 0, "entry %u (tag %u) parses", i, row[0]);
        CHECK(im.tex_offset + im.tex_size <= row[2], "entry %u texture inside its blob", i);
        float len = sqrtf(im.cel[0][0] * im.cel[0][0] + im.cel[0][1] * im.cel[0][1] + im.cel[0][2] * im.cel[0][2]);
        CHECK(near(len, 1), "entry %u unit view direction", i);
    }
    free(d);
}

static void test_motion(void) {
    uint8_t b[512] = {0};
    uint16_t head[] = {1, 2, 2, 8};
    uint32_t offsets[] = {128, 32, 88, 0, 0};
    memcpy(b, "DCIA", 4); memcpy(b + 4, head, 8); memcpy(b + 12, offsets, 20);
    float roots[] = {0,0,0,1, 1,2,3, 0,0,0,-1, 5,6,7};
    float poses[] = {0,1, 0,0,0, 1,2, 1,2,3};
    memcpy(b + 32, roots, sizeof(roots)); memcpy(b + 88, poses, sizeof(poses));
    uint8_t *atlas = b + 128;
    memcpy(atlas, "DCIM", 4);
    uint16_t dimensions[] = {1, 8, 512, 16};
    memcpy(atlas + 4, dimensions, 8); atlas[13] = 7; atlas[14] = 10;
    float half = 1; memcpy(atlas + 16, &half, 4);
    uint32_t texture[] = {352, 89430}; memcpy(atlas + 40, texture, 8);
    impostor_motion_t motion;
    CHECK(impostor_motion_parse(&motion, b, 480) == 0, "motion metadata parses without texture");
    impostor_sample_t sample;
    impostor_motion_sample(&motion, .25f, &sample);
    CHECK(near(sample.translation[0], 2) && near(sample.translation[2], 4), "source-rate root interpolation");
    CHECK(near(sample.rotation[3], 1), "opposite quaternion signs interpolate without collapse");
    CHECK(sample.first_cell == 0 && near(sample.half, 1), "first limb sample before midpoint");
    impostor_motion_sample(&motion, .5f, &sample);
    CHECK(sample.first_cell == 8 && near(sample.centre[2], 3), "next limb sample at midpoint");
    impostor_motion_sample(&motion, -10, &sample);
    CHECK(near(sample.translation[0], 1) && sample.first_cell == 0, "negative time clamps to start");
    impostor_motion_sample(&motion, 100, &sample);
    CHECK(near(sample.translation[0], 5) && sample.first_cell == 8, "completion clamps to final pose");
    roots[10] = 0; roots[9] = 1;
    memcpy(b + 32, roots, sizeof(roots));
    impostor_motion_sample(&motion, .5f, &sample);
    CHECK(near(sample.rotation[2], sqrtf(.5f)) && near(sample.rotation[3], sqrtf(.5f)), "root turning quaternion");
    CHECK(impostor_motion_parse(&motion, b, 479) < 0, "truncated metadata refused");
    b[8] = 33;
    CHECK(impostor_motion_parse(&motion, b, sizeof(b)) < 0, "too many poses refused");
    b[8] = 2; b[20] = 0xff;
    CHECK(impostor_motion_parse(&motion, b, sizeof(b)) < 0, "bad pose offset refused");
    b[20] = 88;
    float invalid = NAN; memcpy(b + 32, &invalid, 4);
    CHECK(impostor_motion_parse(&motion, b, sizeof(b)) < 0, "nonfinite root refused");
    CHECK(impostor_crc32("123456789", 9) == 0xcbf43926u, "standard CRC32 matches bake graph identity");
}

static void test_motion_pak(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) { CHECK(0, "cannot open motion pack"); return; }
    fseek(f, 0, SEEK_END); long size = ftell(f); fseek(f, 0, SEEK_SET);
    uint8_t *data = malloc((size_t)size);
    if (!data) { fclose(f); CHECK(0, "motion pack allocation"); return; }
    CHECK(fread(data, 1, (size_t)size, f) == (size_t)size, "read motion pack");
    fclose(f);
    uint32_t count; memcpy(&count, data + 4, 4);
    CHECK(!memcmp(data, "DCSP", 4), "motion pack magic");
    for (uint32_t i = 0; i < count; i++) {
        uint32_t row[3]; memcpy(row, data + 8 + i * 12, 12);
        impostor_motion_t motion;
        CHECK(row[1] + row[2] <= (uint32_t)size, "motion blob bounds");
        int parsed = impostor_motion_parse(&motion, data + row[1], row[2]);
        CHECK(parsed == 0, "motion clip %u parses", row[0]);
        if (parsed) continue;
        CHECK(motion.texture_offset + motion.atlas.tex_size <= row[2], "motion texture bounds");
        for (unsigned frame = 0; frame < motion.frames; frame++) {
            impostor_sample_t sample;
            impostor_motion_sample(&motion, (float)frame + .5f, &sample);
            CHECK(sample.first_cell + motion.atlas.cels <= (unsigned)motion.atlas.grid * motion.atlas.grid,
                  "pose/view fits atlas");
        }
    }
    free(data);
}

/* Camera inside a placed model's box (level.c: a far scenery pod the camera stands in keeps its near mesh). Placement as level.c: world = M * local * scale + pos,
 * M[row][col] = r[3 * row + col]. The a30 pod_of_death: yaw -1.4179, box x -1.37..2.09, y +-0.71, z -0.07..1.14, start at model (0.90, 0.02). */
static void test_camera_inside(void) {
    const float lo[3] = { -1.37f, -0.71f, -0.07f }, hi[3] = { 2.09f, 0.71f, 1.14f };
    float c = cosf(-1.417931f), s = sinf(-1.417931f);
    const float r[9] = { c, -s, 0,  s, c, 0,  0, 0, 1 }, pos[3] = { 31.4845f, -102.5677f, 58.6557f };
    float local[3] = { 0.90f, 0.02f, 0.62f }, cam[3];
    for (int j = 0; j < 3; j++) cam[j] = r[3 * j] * local[0] + r[3 * j + 1] * local[1] + r[3 * j + 2] * local[2] + pos[j];
    CHECK(impostor_camera_inside(r, pos, 1.0f, lo, hi, cam), "start is inside the pod box");
    float out[3] = { cam[0] + 3.0f, cam[1], cam[2] }; CHECK(!impostor_camera_inside(r, pos, 1.0f, lo, hi, out), "3 wu east is outside");
    float high[3] = { cam[0], cam[1], cam[2] + 2.0f }; CHECK(!impostor_camera_inside(r, pos, 1.0f, lo, hi, high), "above the box is outside");
    local[0] = 2.3f;   /* past the open end */
    for (int j = 0; j < 3; j++) cam[j] = r[3 * j] * local[0] + r[3 * j + 1] * local[1] + r[3 * j + 2] * local[2] + pos[j];
    CHECK(!impostor_camera_inside(r, pos, 1.0f, lo, hi, cam), "past the open end is outside");
    local[0] = 0.9f; local[1] = 0.9f;   /* beyond the side wall */
    for (int j = 0; j < 3; j++) cam[j] = r[3 * j] * local[0] + r[3 * j + 1] * local[1] + r[3 * j + 2] * local[2] + pos[j];
    CHECK(!impostor_camera_inside(r, pos, 1.0f, lo, hi, cam), "beyond the side wall is outside");
    CHECK(!impostor_camera_inside(r, pos, 0.0f, lo, hi, cam), "zero scale is never inside");
}

int main(int argc, char **argv) {
    for (int preset = 0; preset < 4; preset++) {
        impostor_choice_t enemy = { .actor=1, .keep_far=1, .beyond_mesh=1, .has_card=1,
            .all_cards=preset==0, .list_full=1, .budget=1000 };
        CHECK(impostor_choose(&enemy)==IMPOSTOR_DRAW_FAR,"live enemy beyond mesh reach keeps source far mesh on every preset");
    }
    test_parse_and_pick();
    test_card();
    test_choose();
    test_detail_levels();
    test_force_mesh();
    test_card_policy();
    test_motion();
    test_camera_inside();
    if (argc > 1) test_pak(argv[1]);
    if (argc > 2) test_motion_pak(argv[2]);
    if (failures) { printf("%d failures\n", failures); return 1; }
    printf("impostor ok\n");
    return 0;
}
