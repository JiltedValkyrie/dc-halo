/* Host test for the CE fidelity F half of src/gameplay.c (docs/VEHICLES.md "Banshee combat and damage"): the vehicles in the combat world through
 * gameplay_set_vehicle_ops. A fake vehicle (one hull sphere) stands for vehicle.c; the damage numbers are OpenCE objects/damage.c:
 *   - a shot that meets the hull damages the vehicle (object_damage_body: x body multiplier, / the scaled maximum, x the material modifier), not what is behind it;
 *   - a shot on a seated rider of a vehicle that takes body damage for its children goes to the vehicle, the rider is not hurt (:1517-1543, :1815-1848);
 *     without that bit the rider is hurt as before;
 *   - only_hurt_while_occupied: no driver, no body damage (:1179);
 *   - an area blast damages the hull and never a rider unless the vehicle passes area damage to its children (objects.c:1843-1850, damage.c:2600);
 *   - the pass-through (1 - jpt penalty) x child_damage_fraction reaches an AI driver with its shield bypassed (:1588-1630).
 * Host: gcc -std=gnu17 -O2 -Isrc -Ithird_party/sh4zam/include -Dmemalign(a,n)=malloc(n) tests/vehicle_damage_test.c src/gameplay.c src/weapon.c src/collision.c -lm
 *   vehicle_damage_test <weapons.bin> */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "gameplay.h"
#include "weapon.h"

static int failures, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { failures++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static gameplay_t game;
static float floor_trace(void *user, const float from[3], const float to[3], float radius) {
    (void)user; (void)radius;
    if (from[2] >= 0.0f && to[2] < 0.0f) return from[2] / (from[2] - to[2]);
    return 1.0f;
}
static int no_move(void *user, float pos[3], const float delta[3]) { (void)user; (void)pos; (void)delta; return 0; }
static void no_event(void *user, unsigned kind, uint32_t id, const float pos[3], const float to[3]) { (void)user; (void)kind; (void)id; (void)pos; (void)to; }
static const gameplay_world_t world = { floor_trace, no_move, no_event, NULL, NULL, NULL, NULL, NULL };

/* the fake vehicle */
static float hull[3] = { 5.0f, 0.0f, 0.5f }, hull_r = 1.0f;
static gameplay_vehicle_info_t info;
static int pilot = -1, damage_calls;
static float damage_sum;
static int f_ray(void *user, const float from[3], const float dir[3], float max_dist, float radius, int skip, float *dist, float normal[3]) {
    (void)user;
    if (skip == 0) return -1;
    float m[3] = { from[0] - hull[0], from[1] - hull[1], from[2] - hull[2] };
    const float r = hull_r + radius, b = m[0] * dir[0] + m[1] * dir[1] + m[2] * dir[2], c = m[0] * m[0] + m[1] * m[1] + m[2] * m[2] - r * r;
    if (b > 0.0f && c > 0.0f) return -1;
    const float disc = b * b - c;
    if (disc < 0.0f) return -1;
    float s = -b - sqrtf(disc);
    if (s < 0.0f) s = 0.0f;
    if (s >= max_dist) return -1;
    *dist = s;
    normal[0] = -dir[0]; normal[1] = -dir[1]; normal[2] = -dir[2];
    return 0;
}
static int f_info(void *user, int v, gameplay_vehicle_info_t *out) { (void)user; if (v != 0) return 0; *out = info; out->driver = (int16_t)pilot; return 1; }
static int f_damage(void *user, int v, float fraction) { (void)user; (void)v; damage_calls++; damage_sum += fraction; return 0; }
static int f_seat_of(void *user, int slot) { (void)user; return slot == pilot ? 0 : -1; }
static float f_distance(void *user, int v, const float p[3]) {
    (void)user; (void)v;
    const float d = sqrtf((p[0] - hull[0]) * (p[0] - hull[0]) + (p[1] - hull[1]) * (p[1] - hull[1]) + (p[2] - hull[2]) * (p[2] - hull[2])) - hull_r;
    return d > 0.0f ? d : 0.0f;
}
static const gameplay_vehicle_ops_t ops = { f_ray, f_info, f_damage, f_seat_of, f_distance, 1 };

static int hitscan_def = -1, blast_def = -1;
static void find_defs(void) {
    for (unsigned i = 0; i < weapon_projectile_count(); i++) {
        const wpn_projectile_def_t *d = weapon_projectile(i);
        if (!d) continue;
        if (hitscan_def < 0 && d->impact_hi > 0.0f && d->area_cutoff <= 0.0f && d->v0 > 10.0f) hitscan_def = (int)i;
        if (blast_def < 0 && d->area_cutoff > 1.0f && d->timer_delta_lo == 0.0f && d->timer_delta_hi == 0.0f && d->arming_delta == 0.0f) blast_def = (int)i;
    }
}

static void reset(unsigned flags, int driven) {
    gameplay_init(&game, 1, 1);
    memset(&info, 0, sizeof(info));
    info.max_body = 100.0f; info.body_mult = 1.0f; info.child_fraction = 0.0f; info.resist_flags = flags; info.material = 7;   /* the Banshee coll */
    info.faction = GP_COVENANT; info.driven = (uint8_t)driven;
    damage_calls = 0; damage_sum = 0.0f;
    hull[0] = 5.0f; hull[1] = 0.0f; hull[2] = 0.5f;
    const float seat[3] = { 30.0f, 0.0f, 0.0f };
    pilot = gameplay_spawn(&game, 9, 1, 400, GP_ELITE, GP_COVENANT, seat, 0.0f);
    game.actors[pilot].ai_flags |= GP_AI_SEATED;
}

static void test_shots(void) {
    gameplay_shot_t shot;
    const float eye[3] = { 0.0f, 0.0f, 0.5f }, ahead[3] = { 1.0f, 0.0f, 0.0f };
    /* the hull in front of the pilot: the shot stops on the hull */
    reset(0x42u, 1);
    game.actors[pilot].pos[0] = 6.0f;
    const float hp = game.actors[pilot].health;
    const int first = gameplay_hitscan_def(&game, (unsigned)hitscan_def, eye, ahead, -1, &world, &shot);
    CHECK(first == -1 && damage_calls == 1 && damage_sum > 0.0f && shot.hit_world && fabsf(shot.point[0] - 4.0f) < 0.05f,
          "the hull stops the bullet at x %.2f and takes %.4f of its body", shot.point[0], damage_sum);
    CHECK(game.actors[pilot].health == hp, "the pilot behind it is not hit");
    const wpn_projectile_def_t *d = weapon_projectile((unsigned)hitscan_def);
    CHECK(damage_sum <= d->impact_hi / 100.0f * 3.0f + 1e-4f, "about one shot's damage over the maximum 100 (%.4f, impact up to %.1f)", damage_sum, d->impact_hi);
    /* the pilot in the open (the hull elsewhere): a hit on him goes to the vehicle (takes body damage for children), he is not hurt */
    reset(0x42u, 1);
    hull[0] = 50.0f;
    game.actors[pilot].pos[0] = 5.0f;
    const float sh = game.actors[pilot].shield;
    gameplay_hitscan_def(&game, (unsigned)hitscan_def, eye, ahead, -1, &world, &shot);
    CHECK(damage_calls == 1 && game.actors[pilot].health == hp && game.actors[pilot].shield == sh, "a shot on the seated pilot is the Banshee's body damage (%d calls)", damage_calls);
    /* without the bit, the rider is hurt as before */
    reset(0x40u, 1);
    hull[0] = 50.0f;
    game.actors[pilot].pos[0] = 5.0f;
    gameplay_hitscan_def(&game, (unsigned)hitscan_def, eye, ahead, -1, &world, &shot);
    CHECK(damage_calls == 0 && (game.actors[pilot].shield < sh || game.actors[pilot].health < hp), "no takes-body-for-children bit: the rider takes the hit");
    /* only hurt while occupied: nobody drives, no body damage */
    reset(0x42u, 0);
    gameplay_hitscan_def(&game, (unsigned)hitscan_def, eye, ahead, -1, &world, &shot);
    CHECK(damage_calls == 0 && shot.hit_world, "an empty Banshee blocks the shot but takes nothing (damage.c:1179)");
    /* friendly fire off: a covenant shot on a covenant Banshee does nothing */
    reset(0x42u, 1);
    const float from[3] = { 0.0f, 0.0f, 0.5f };
    const int elite = gameplay_spawn(&game, 10, 1, 400, GP_ELITE, GP_COVENANT, (const float[3]){ -1.0f, 0.0f, 0.0f }, 0.0f);
    gameplay_hitscan_def(&game, (unsigned)hitscan_def, from, ahead, elite, &world, &shot);
    CHECK(damage_calls == 0, "an ally's shot does not hurt the hull");
    /* pass-through: a hull with a rider damage fraction gives the driver his share, shield bypassed */
    reset(0x40u, 1);
    info.child_fraction = 0.5f;
    game.actors[pilot].pos[0] = 30.0f;
    const float s0 = game.actors[pilot].shield, h0 = game.actors[pilot].health;
    gameplay_hitscan_def(&game, (unsigned)hitscan_def, eye, ahead, -1, &world, &shot);
    CHECK(damage_calls == 1 && game.actors[pilot].shield == s0 && game.actors[pilot].health < h0, "the driver takes the pass-through on the body, his shield bypassed (%.1f -> %.1f)",
          h0, game.actors[pilot].health);
}

static void test_blast(void) {
    if (blast_def < 0) { printf("  no timerless blast projectile in this weapons.bin: area test skipped\n"); return; }
    const wpn_projectile_def_t *d = weapon_projectile((unsigned)blast_def);
    reset(0x42u, 1);
    hull[0] = 8.0f; hull[2] = 1.5f;
    game.actors[pilot].pos[0] = 8.0f; game.actors[pilot].pos[2] = 0.5f;
    const float hp = game.actors[pilot].health, sp = game.actors[pilot].shield;
    const float at[3] = { 8.0f, 0.3f, 0.2f }, down[3] = { 0.0f, 0.0f, -1.0f };
    hull[1] = 5.0f;   /* out of the projectile's way while it flies, inside the blast */
    gameplay_fire_projectile(&game, (unsigned)blast_def, at, down, -1, GP_TARGET_NONE);
    for (int k = 0; k < 30; k++) gameplay_update(&game, GP_STEP, (const float[3]){ 0, 0, 0 }, &world);
    const float reach = 5.0f - hull_r - 0.3f;
    if (reach < d->area_cutoff) CHECK(damage_calls >= 1, "the blast reaches the hull (cutoff %.2f, %d calls)", d->area_cutoff, damage_calls);
    CHECK(game.actors[pilot].health == hp && game.actors[pilot].shield == sp, "and never the rider under it (no children-take-area-damage bit)");
    reset(0x42u | 0x08u, 1);   /* the bit: the rider takes the blast too */
    hull[0] = 8.0f; hull[1] = 5.0f; hull[2] = 1.5f;
    game.actors[pilot].pos[0] = 8.0f; game.actors[pilot].pos[2] = 0.5f;
    gameplay_fire_projectile(&game, (unsigned)blast_def, at, down, -1, GP_TARGET_NONE);
    for (int k = 0; k < 30; k++) gameplay_update(&game, GP_STEP, (const float[3]){ 0, 0, 0 }, &world);
    CHECK(game.actors[pilot].health < hp || game.actors[pilot].shield < sp, "with children-take-area-damage the rider takes it");
}

int main(int argc, char **argv) {
    if (argc < 2 || weapon_defs_load_file(argv[1]) != 0) { printf("usage: vehicle_damage_test <weapons.bin>\n"); return 2; }
    find_defs();
    if (hitscan_def < 0) { printf("no hitscan projectile\n"); return 2; }
    const wpn_projectile_def_t *defs; const wpn_response_t *resp; unsigned nd, nr;
    weapon_projectile_tables(&defs, &nd, &resp, &nr);
    gameplay_set_projectile_defs(defs, nd, resp, nr);
    gameplay_set_vehicle_ops(&ops);
    test_shots();
    test_blast();
    gameplay_set_vehicle_ops(NULL);
    printf("%d checks, %d failures\n", checks, failures);
    printf(failures ? "FAILED\n" : "ok\n");
    return failures ? 1 : 0;
}
