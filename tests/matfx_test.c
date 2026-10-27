/* Host test for src/matfx.c (tests/test_matfx.py writes the fixtures with tools/assets/export_matfx.py pack_matfx and runs this).
 * The particles go into a real fx pool (src/fx.c).
 *   matfx_test.exe <good.bin> <truncated.bin> <bad_index.bin> */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "fx.h"
#include "matfx.h"
#include "vehicle_fx_density.h"

static int failures;
#define CHECK(c, ...) do { if (!(c)) { failures++; printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

/* fixture (tests/test_matfx.py): foot 0 = a biped foot, foot 1 = the vehicle foot of vehi tag 1234, part bitmap tag 777 */
enum { VEHI = 1234, BITMAP = 777, WATER = 28, DIRT = 0, METAL = 7, SAND = 1 };

static fx_t fx;
static int vis = 1, vis_calls;
static int visible(const float p[3]) { (void)p; vis_calls++; return vis; }
static const float EYE[3] = { 0, 0, 0.6f }, UP[3] = { 0, 0, 1 }, ORIGIN[3] = { 0, 0, 0.01f };

static unsigned live_particles(uint32_t tag) {
    unsigned n = 0;
    for (unsigned i = 0; i < FX_MAX; i++) n += fx.p[i].live && fx.p[i].tag == tag;
    return n;
}

static void restart(int tier) {
    fx_init(&fx);
    matfx_reset();
    matfx_set_tier(tier);
    matfx_set_visible_fn(visible);
    matfx_frame(EYE, 1);
    vis = 1; vis_calls = 0;
}

static void load_tests(char **argv) {
    CHECK(matfx_load("no such file.bin") == -1 && !matfx_loaded(), "a missing file loaded");
    CHECK(matfx_load(argv[2]) == -1 && !matfx_loaded(), "a truncated file loaded");
    CHECK(matfx_load(argv[3]) == -1 && !matfx_loaded(), "a recipe index past the table loaded");
    CHECK(matfx_load(argv[1]) == 0 && matfx_loaded(), "good file refused");
    CHECK(matfx_vehicle_foot(VEHI) == 1 && matfx_vehicle_foot(99) == -1, "vehicle foot %d %d", matfx_vehicle_foot(VEHI), matfx_vehicle_foot(99));
}

static void helper_tests(void) {
    /* effects.c effect_evaluate_function_integral */
    CHECK(matfx_distribution_integral(0, 0.0f) == 1.0f && matfx_distribution_integral(0, -1.0f) == 0.0f, "start");
    CHECK(matfx_distribution_integral(1, 0.5f) == 0.0f && matfx_distribution_integral(1, 1.0f) == 1.0f, "end");
    CHECK(fabsf(matfx_distribution_integral(2, 0.25f) - 0.25f) < 1e-6f, "constant");
    CHECK(fabsf(matfx_distribution_integral(3, 0.5f) - 0.25f) < 1e-6f, "buildup");
    CHECK(fabsf(matfx_distribution_integral(4, 0.5f) - 0.75f) < 1e-6f, "falloff");
    CHECK(fabsf(matfx_distribution_integral(5, 0.5f) - 0.5f) < 1e-6f && matfx_distribution_integral(5, 1.0f) == 1.0f, "quadratic");
    /* rgb_colors_interpolate: rgb lerp, hsv short path (red -> green through yellow), hsv long path (through blue / magenta) */
    const float red[3] = { 1, 0, 0 }, green[3] = { 0, 1, 0 };
    float c[3];
    matfx_tint(0, red, green, 0.5f, c);
    CHECK(fabsf(c[0] - 0.5f) < 1e-5f && fabsf(c[1] - 0.5f) < 1e-5f && c[2] == 0.0f, "rgb lerp %.3f %.3f %.3f", c[0], c[1], c[2]);
    matfx_tint(1, red, green, 0.5f, c);
    CHECK(fabsf(c[0] - 1.0f) < 1e-5f && fabsf(c[1] - 1.0f) < 1e-5f && fabsf(c[2]) < 1e-5f, "hsv short: yellow, %.3f %.3f %.3f", c[0], c[1], c[2]);
    matfx_tint(3, red, green, 0.5f, c);
    CHECK(fabsf(c[0]) < 1e-5f && fabsf(c[1] - 1.0f) > 0.5f && fabsf(c[2] - 1.0f) < 1e-5f, "hsv long: blue side, %.3f %.3f %.3f", c[0], c[1], c[2]);
    CHECK(matfx_count_scale(3) == 1.0f && matfx_count_scale(0) < matfx_count_scale(1) && matfx_count_scale(1) < matfx_count_scale(2) &&
          matfx_count_scale(9) == 1.0f && matfx_count_scale(-2) == matfx_count_scale(0), "tier count scale");
}

static void foot_tests(void) {
    /* water, the run event, the player's feet, Xtreme: 10 particles at once (distribution start, duration 0), straight up the normal */
    restart(3);
    matfx_foot(0, 1, WATER, ORIGIN, UP, 1);
    CHECK(matfx_live() == 1 && live_particles(BITMAP) == 0, "the effect waits for the update: live %u particles %u", matfx_live(), live_particles(BITMAP));
    matfx_update(&fx, 0.1f);
    CHECK(live_particles(BITMAP) == 10 && matfx_stats()->particles == 10, "water burst: %u particles", live_particles(BITMAP));
    CHECK(matfx_live() == 0, "a zero duration one-event effect ends after its particles");
    CHECK(vis_calls >= 1, "the PVS test runs");
    int up_ok = 1, tint_ok = 1, fade_ok = 1;
    for (unsigned i = 0; i < FX_MAX; i++) {
        const fx_particle_t *p = &fx.p[i];
        if (!p->live || p->tag != BITMAP) continue;
        float speed = sqrtf(p->vel[0] * p->vel[0] + p->vel[1] * p->vel[1] + p->vel[2] * p->vel[2]);
        if (fabsf(speed - 0.5f) > 1e-3f || p->vel[2] < 0.499f || fabsf(p->pos[2] - 0.01f) > 1e-5f) up_ok = 0;   /* cone 0: along forward = normal */
        if (p->alpha < 0.25f - 1e-4f || p->alpha > 0.75f + 1e-4f || p->rgb[2] < 0.5f - 1e-4f || p->rgb[2] > 1.0f + 1e-4f) tint_ok = 0;
        if (!(p->flags & FX_FADE_TIMES) || p->fade_out != 0.5f || p->life < 1.5f || p->life > 2.0f || p->grav != 3.0f || p->drag_k != 0.25f ||
            fabsf(p->size0 - 0.1f * 0.75f) > 1e-5f || fabsf(p->size1 - 0.1f * 2.75f) > 1e-5f || (p->flags & FX_ADDITIVE)) fade_ok = 0;
        if (!(p->bitmap == 0 || p->bitmap == 1)) fade_ok = 0;
    }
    CHECK(up_ok, "velocity / position of the burst");
    CHECK(tint_ok, "tint between the bounds");
    CHECK(fade_ok, "part fields on the sprite");

    /* no recipe: dirt under a foot (only water has a foot effect in Halo CE) */
    restart(3);
    matfx_foot(0, 1, DIRT, ORIGIN, UP, 1);
    CHECK(matfx_stats()->no_recipe == 1 && matfx_live() == 0, "dirt foot made an effect");
    matfx_foot(0, 1, 40, ORIGIN, UP, 1);
    matfx_foot(5, 1, WATER, ORIGIN, UP, 1);
    CHECK(matfx_stats()->no_recipe == 3 && matfx_live() == 0, "bad material / foot index");

    /* tiers: an actor's feet only from index 2; the player always; below Xtreme the count shrinks */
    restart(1);
    matfx_foot(0, 1, WATER, ORIGIN, UP, 0);
    CHECK(matfx_stats()->tier_skip == 1 && matfx_live() == 0, "actor feet at tier 1");
    restart(2);
    matfx_foot(0, 1, WATER, ORIGIN, UP, 0);
    CHECK(matfx_live() == 1, "actor feet at tier 2");
    unsigned total = 0;
    for (int k = 0; k < 40; k++) {
        restart(0);
        matfx_foot(0, 1, WATER, ORIGIN, UP, 1);
        matfx_update(&fx, 0.0f);
        total += live_particles(BITMAP);
    }
    CHECK(total >= 40 * 10 / 4 - 30 && total <= 40 * 10 / 4 + 30, "tier 0 keeps a quarter on average: %u of 400", total);

    /* outside the PVS: deleted at its first update, nothing spawned */
    restart(3);
    matfx_foot(0, 1, WATER, ORIGIN, UP, 1);
    vis = 0;
    matfx_update(&fx, 0.0f);
    CHECK(matfx_live() == 0 && live_particles(BITMAP) == 0 && matfx_stats()->invisible == 1, "invisible effect spawned");
}

static void vehicle_tests(void) {
    const float near[3] = { 3, 0, 0 }, far[3] = { 30, 0, 0 }, fwd[3] = { 0.866f, 0, 0.5f };
    /* tier gating: 0 nothing; 1 the ridden vehicle; 2 + within 10 wu; 3 all */
    restart(0);
    matfx_vehicle(1, 9, DIRT, near, fwd, 1.0f, 1);
    CHECK(matfx_live() == 0 && matfx_stats()->tier_skip == 1, "tier 0 tyres");
    restart(1);
    matfx_vehicle(1, 9, DIRT, near, fwd, 1.0f, 0);
    matfx_vehicle(1, 9, DIRT, near, fwd, 1.0f, 1);
    CHECK(matfx_live() == 1 && matfx_stats()->tier_skip == 1, "tier 1: only the ridden one");
    restart(2);
    matfx_vehicle(1, 9, DIRT, near, fwd, 1.0f, 0);
    matfx_vehicle(1, 9, DIRT, far, fwd, 1.0f, 0);
    CHECK(matfx_live() == 1 && matfx_stats()->tier_skip == 1, "tier 2: within 10 wu");
    restart(3);
    matfx_vehicle(1, 9, DIRT, far, fwd, 1.0f, 0);
    CHECK(matfx_live() == 1, "tier 3: every vehicle");

    /* event 0 is never skipped (skip 0.99), the count scales with scale_a (count bit 5 + delta bit 6: 8 x 0.5 = 4); event 1 spreads 10
     * particles evenly over its 1 s duration (distribution constant) */
    restart(3);
    matfx_vehicle(1, 9, DIRT, near, fwd, 0.5f, 1);
    matfx_update(&fx, 0.0f);
    CHECK(live_particles(BITMAP) == 4, "event 0 at scale 0.5: %u", live_particles(BITMAP));
    matfx_update(&fx, 0.5f);
    unsigned half = live_particles(BITMAP) - 4;
    CHECK(half >= 4 && half <= 6, "half of event 1 after 0.5 s: %u", half);
    matfx_update(&fx, 0.6f);
    CHECK(live_particles(BITMAP) == 14 && matfx_live() == 0, "event 1 complete: %u, live %u", live_particles(BITMAP), matfx_live());
    /* metallic event 10 on metal: event 1 always skipped (skip 1): the effect ends after event 0 */
    restart(3);
    matfx_vehicle(1, 10, METAL, near, fwd, 1.0f, 1);
    matfx_update(&fx, 0.0f);
    CHECK(live_particles(BITMAP) == 3 && matfx_live() == 0, "skipped event: %u particles, live %u", live_particles(BITMAP), matfx_live());
    /* VEHICLE PARTICLES (src/vehicle_fx_density.h): a tyre effect makes its share of OpenCE's count, rounded half up and never 0 while OpenCE's count is above 0; the same effect at 100 % is untouched */
    vehicle_fx_set_percent(25);
    restart(3);
    matfx_vehicle(1, 10, METAL, near, fwd, 1.0f, 1);
    matfx_update(&fx, 0.0f);
    CHECK(live_particles(BITMAP) == 1, "metal event at 25 %%: %u of 3", live_particles(BITMAP));
    restart(3);
    matfx_vehicle(1, 9, DIRT, near, fwd, 1.0f, 1);
    matfx_update(&fx, 0.0f);
    CHECK(live_particles(BITMAP) == 2, "dirt event 0 at 25 %%: %u of 8", live_particles(BITMAP));
    vehicle_fx_set_percent(50);
    restart(3);
    matfx_vehicle(1, 9, DIRT, near, fwd, 1.0f, 1);
    matfx_update(&fx, 0.0f);
    CHECK(live_particles(BITMAP) == 4, "dirt event 0 at 50 %%: %u of 8", live_particles(BITMAP));
    vehicle_fx_set_percent(100);
    restart(3);
    matfx_vehicle(1, 10, METAL, near, fwd, 1.0f, 1);
    matfx_update(&fx, 0.0f);
    CHECK(live_particles(BITMAP) == 3, "metal event at 100 %%: %u of 3", live_particles(BITMAP));
    /* a material the vehicle foot has no effect for, and no material at all (255): the default dust, the dirt row (MATFX_MATERIAL_DUST); water never */
    restart(3);
    matfx_vehicle(1, 9, SAND, near, fwd, 1.0f, 1);
    CHECK(matfx_live() == 1 && matfx_stats()->no_recipe == 0 && matfx_stats()->dust_default == 1, "sand without recipe: default dust");
    matfx_vehicle(1, 9, 255, near, fwd, 1.0f, 1);
    matfx_vehicle(1, 10, SAND, near, fwd, 1.0f, 1);   /* metallic event on a material without a row: the dirt row of event 9 */
    CHECK(matfx_live() == 3 && matfx_stats()->dust_default == 3, "no material / metallic: default dust, live %u", matfx_live());
    matfx_vehicle(1, 9, WATER, near, fwd, 1.0f, 1);
    CHECK(matfx_live() == 3 && matfx_stats()->no_recipe == 1, "no dust on water");

    /* a full table recycles the oldest */
    restart(3);
    for (int i = 0; i < MATFX_LIVE + 1; i++) matfx_vehicle(1, 9, DIRT, near, fwd, 1.0f, 1);
    CHECK(matfx_live() == MATFX_LIVE && matfx_stats()->recycled == 1, "recycle: live %u recycled %u", matfx_live(), matfx_stats()->recycled);
}

/* effects.c effect_allowed_by_environment :2595 and material_effects.c :182 (src/water.h answers the query; here a flat sea below z = 5) */
static int sea(const float p[3]) { return p[2] < 5.0f; }

static void water_tests(void) {
    const float under[3] = { 0, 0, 1 }, air[3] = { 0, 0, 9 };
    restart(3);
    matfx_set_water_fn(NULL);
    CHECK(matfx_foot_material(under, DIRT) == DIRT && matfx_underwater(under) == 0 && matfx_stats()->water_tests == 0, "no water fn: the floor material, no query");
    matfx_set_water_fn(sea);
    CHECK(matfx_foot_material(under, DIRT) == WATER && matfx_stats()->mat28 == 1 && matfx_stats()->under == 1, "under water: material 28 (mat28 %u under %u)",
          matfx_stats()->mat28, matfx_stats()->under);
    CHECK(matfx_foot_material(under, WATER) == WATER && matfx_stats()->mat28 == 1, "28 stays 28, not counted as an override");
    CHECK(matfx_foot_material(air, METAL) == METAL && matfx_stats()->water_tests == 3 && matfx_stats()->under == 2, "in air: the floor material");
    /* the foot's walk event: material 3 = a recipe of one `air only` row, material 4 = one `water only` row (5 particles each) */
    restart(3);
    matfx_foot(0, 0, 3, air, UP, 1);
    matfx_update(&fx, 0.1f);
    CHECK(live_particles(BITMAP) == 5 && matfx_stats()->env_air == 0, "air only row in air: %u", live_particles(BITMAP));
    restart(3);
    matfx_foot(0, 0, 4, air, UP, 1);
    matfx_update(&fx, 0.1f);
    CHECK(live_particles(BITMAP) == 0 && matfx_stats()->env_water == 1, "water only row in air: %u particles, skipped %u", live_particles(BITMAP), matfx_stats()->env_water);
    restart(3);
    matfx_foot(0, 0, 3, under, UP, 1);
    matfx_update(&fx, 0.1f);
    CHECK(live_particles(BITMAP) == 0 && matfx_stats()->env_air == 1, "air only row under water: %u particles, skipped %u", live_particles(BITMAP), matfx_stats()->env_air);
    restart(3);
    matfx_foot(0, 0, 4, under, UP, 1);
    matfx_update(&fx, 0.1f);
    CHECK(live_particles(BITMAP) == 5 && matfx_stats()->under == 1 && matfx_stats()->water_tests == 1, "water only row under water: %u particles, %u query", live_particles(BITMAP), matfx_stats()->water_tests);
    /* one query per effect started, none per update */
    matfx_update(&fx, 0.1f);
    matfx_update(&fx, 0.1f);
    CHECK(matfx_stats()->water_tests == 1, "a running effect asks again: %u", matfx_stats()->water_tests);
    matfx_set_water_fn(NULL);
}

/* 53 VF1: a vehicle death effect (objects/damage.c object_deplete_body: effect_new_from_object): foot 2 of the fixture, event 0, keyed by the effect tag 9000. Not gated by the tier,
 * at most MATFX_DEATH_LIVE at once (the third replaces the oldest). */
static void death_tests(void) {
    enum { DEATH = 9000 };
    restart(0);   /* the lowest tier: a death still plays */
    CHECK(matfx_effect(DEATH, ORIGIN, UP) == 1 && matfx_live() == 1 && matfx_stats()->deaths == 1, "a death effect starts at tier 0 (live %u)", matfx_live());
    CHECK(matfx_effect(1234, ORIGIN, UP) == 0 && matfx_effect(555, ORIGIN, UP) == 0, "a tag that is no death effect (the vehicle's own, an unknown one) starts nothing: it has no event 0 / material 0 recipe or foot");
    restart(3);
    matfx_effect(DEATH, ORIGIN, UP);
    matfx_update(&fx, 0.1f);
    CHECK(live_particles(BITMAP) == 10 && matfx_live() == 0, "its burst: %u particles, then it ends", live_particles(BITMAP));
    restart(3);
    matfx_effect(DEATH, ORIGIN, UP);
    matfx_effect(DEATH, ORIGIN, UP);
    CHECK(matfx_live() == 2 && matfx_stats()->death_recycled == 0, "two live death effects");
    matfx_effect(DEATH, ORIGIN, UP);
    CHECK(matfx_live() == 2 && matfx_stats()->death_recycled == 1 && matfx_stats()->deaths == 3, "the third replaces the oldest: live %u recycled %u", matfx_live(), matfx_stats()->death_recycled);
    float far[3] = { 40, 0, 0.01f };
    restart(3);
    matfx_effect(DEATH, far, UP);
    matfx_vehicle(1, 9, DIRT, ORIGIN, UP, 1.0f, 1);
    matfx_effect(DEATH, ORIGIN, UP);
    matfx_effect(DEATH, ORIGIN, UP);
    CHECK(matfx_live() == 3, "a slip effect is not a death effect: it keeps its slot (live %u)", matfx_live());
}

int main(int argc, char **argv) {
    if (argc < 4) { printf("usage: matfx_test good.bin truncated.bin bad_index.bin\n"); return 2; }
    load_tests(argv);
    helper_tests();
    foot_tests();
    vehicle_tests();
    death_tests();
    water_tests();
    matfx_free();
    CHECK(!matfx_loaded() && matfx_vehicle_foot(VEHI) == -1, "free left tables");
    matfx_foot(0, 1, WATER, ORIGIN, UP, 1);   /* unloaded: nothing, no crash */
    matfx_update(&fx, 0.1f);
    printf(failures ? "FAILED (%d)\n" : "matfx_test: ok\n", failures);
    return failures != 0;
}
