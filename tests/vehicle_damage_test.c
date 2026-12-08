/* Host test for the CE fidelity F half of src/gameplay.c (docs/archive/feature/VEHICLES.md "Banshee combat and damage"): the vehicles in the combat world through
 * gameplay_set_vehicle_ops. A fake vehicle (one hull sphere) stands for vehicle.c; the damage numbers are OpenCE objects/damage.c:
 *   - a shot that meets the hull damages the vehicle (object_damage_body: x body multiplier, / the scaled maximum, x the material modifier), not what is behind it;
 *   - a shot on a seated rider of a vehicle that takes body damage for its children goes to the vehicle, the rider is not hurt (:1517-1543, :1815-1848);
 *     without that bit the rider is hurt as before;
 *   - only_hurt_while_occupied: no driver, no body damage (:1179);
 *   - an area blast damages the hull and never a rider unless the vehicle passes area damage to its children (objects.c:1987-1994, damage.c:2616);
 *   - the pass-through (1 - jpt penalty) x child_damage_fraction reaches an AI driver with its shield bypassed (:1588-1630).
 *   - 53 VF1, the death blast: a body that this hit depletes runs the jpt of the vehicle's body depleted effect (damage.c:1362-1384 object_deplete_body, effects.c:1739-1759
 *     area_of_effect_cause_damage: radius 1.5 / 2.5, damage 55..65, flags 0 = the owner and friends are hurt too), once, with GP_EVENT_VEHICLE_DEATH; a type with no effect
 *     (the Warthog) or a hit that does not deplete blasts nothing.
 * Host: gcc -std=gnu17 -O2 -Isrc -Ithird_party/SH4DER-PVR/third_party/sh4zam/include -Dmemalign(a,n)=malloc(n) tests/vehicle_damage_test.c src/gameplay.c src/weapon.c src/collision.c -lm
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
static int depleted_result, has_blast = 1, death_calls, dead;   /* dead: the fake body was depleted (vehicle.c: VEH_F_DEAD, not hittable any more) */
static uint32_t blast_flags;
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
static int f_info(void *user, int v, gameplay_vehicle_info_t *out) { (void)user; if (v != 0 || dead) return 0; *out = info; out->driver = (int16_t)pilot; return 1; }
static int f_damage(void *user, int v, float fraction) { (void)user; (void)v; damage_calls++; damage_sum += fraction; if (depleted_result) dead = 1; return depleted_result; }
static int f_death(void *user, int v, gameplay_vehicle_blast_t *out) {
    (void)user; (void)v;
    death_calls++;
    if (!has_blast) return 0;
    memcpy(out->pos, hull, sizeof(out->pos));
    out->falloff = 1.5f; out->cutoff = 2.5f; out->lower = 55.0f; out->lo = 55.0f; out->hi = 65.0f; out->flags = blast_flags;
    return 1;
}
static int f_seat_of(void *user, int slot) { (void)user; return slot == pilot ? 0 : -1; }
static float f_distance(void *user, int v, const float p[3]) {
    (void)user; (void)v;
    if (dead) return -1.0f;
    const float d = sqrtf((p[0] - hull[0]) * (p[0] - hull[0]) + (p[1] - hull[1]) * (p[1] - hull[1]) + (p[2] - hull[2]) * (p[2] - hull[2])) - hull_r;
    return d > 0.0f ? d : 0.0f;
}
static int accel_calls;
static float accel_last[3];
static int f_accelerate(void *user, int v, const float a[3]) { (void)user; (void)v; accel_calls++; memcpy(accel_last, a, sizeof(accel_last)); return 1; }
static const gameplay_vehicle_ops_t ops = { f_ray, f_info, f_damage, f_seat_of, f_distance, 1, f_death, f_accelerate };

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
    accel_calls = 0;
    damage_calls = 0; damage_sum = 0.0f; depleted_result = 0; has_blast = 1; death_calls = 0; blast_flags = 0; dead = 0;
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
    CHECK(damage_calls == 0 && shot.hit_world, "an empty Banshee blocks the shot but takes nothing (damage.c:1188)");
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
    float jpt_accel = 0.0f;   /* damage.c :1085-1113: the hull is shoved by the damage effect's instantaneous acceleration x the object's scale / 30, direction + 0.45 up */
    for (unsigned slot = 0; slot < 4; slot++) { const wpn_damage_def_t *dd = wpn_projectile_damage(d, slot); if (dd && dd->instantaneous_acceleration > jpt_accel) jpt_accel = dd->instantaneous_acceleration; }
    if (jpt_accel > 0.0f && reach < d->area_cutoff) CHECK(accel_calls == 0, "a hull with acceleration scale 0 is not shoved");
    reset(0x42u, 1);
    info.accel_scale = 0.3f;
    hull[0] = 8.0f; hull[1] = 2.5f; hull[2] = 1.5f;   /* out of the projectile's way, well inside the blast */
    gameplay_fire_projectile(&game, (unsigned)blast_def, at, down, -1, GP_TARGET_NONE);
    for (int k = 0; k < 30; k++) gameplay_update(&game, GP_STEP, (const float[3]){ 0, 0, 0 }, &world);
    printf("  blast knock: jpt acceleration %.3f, %d shoves\n", jpt_accel, accel_calls);
    if (jpt_accel > 0.0f && 2.5f - hull_r - 0.3f < d->area_cutoff) {
        CHECK(accel_calls >= 1 && accel_last[2] > 0.0f, "the blast shoves the hull (%d calls, up %.5f)", accel_calls, accel_last[2]);
        CHECK(sqrtf(accel_last[0] * accel_last[0] + accel_last[1] * accel_last[1] + accel_last[2] * accel_last[2]) <= jpt_accel * 0.3f * 0.0333334f * 2.0f + 1e-5f, "no more than the jpt's number x 0.3 / 30 (x2 if it detonates)");
    }
    reset(0x42u | 0x08u, 1);   /* the bit: the rider takes the blast too */
    hull[0] = 8.0f; hull[1] = 5.0f; hull[2] = 1.5f;
    game.actors[pilot].pos[0] = 8.0f; game.actors[pilot].pos[2] = 0.5f;
    gameplay_fire_projectile(&game, (unsigned)blast_def, at, down, -1, GP_TARGET_NONE);
    for (int k = 0; k < 30; k++) gameplay_update(&game, GP_STEP, (const float[3]){ 0, 0, 0 }, &world);
    CHECK(game.actors[pilot].health < hp || game.actors[pilot].shield < sp, "with children-take-area-damage the rider takes it");
}

/* damage.c :1588-1630: a hull with no body vitality (Warthog, Scorpion, turret) still stops the shot and passes its rider damage fraction to a player aboard (his shield not bypassed) */
static int shooter(void) { return gameplay_spawn(&game, 10, 1, 400, GP_ELITE, GP_COVENANT, (const float[3]){ -1.0f, 0.0f, 0.0f }, 0.0f); }   /* a covenant shot from behind the eye: not the player, whose own shots skip his vehicle */
static void test_hull_passthrough(void) {
    gameplay_shot_t shot;
    const float eye[3] = { 0.0f, 0.0f, 0.5f }, ahead[3] = { 1.0f, 0.0f, 0.0f };
    reset(0x28u, 1);
    pilot = -1; game.player_pos[0] = 100.0f; game.player_pos[1] = 100.0f; game.player_pos[2] = 0.0f;   /* the player is aboard (a flag), not at the muzzle */                                              /* nobody AI drives it */
    info.faction = GP_PLAYER_FACTION; info.max_body = 0.0f; info.child_fraction = 0.18f; info.player_aboard = 1; info.driver = -1;
    const float shield0 = game.player.shield, health0 = game.player.health;
    gameplay_hitscan_def(&game, (unsigned)hitscan_def, eye, ahead, shooter(), &world, &shot);
    CHECK(shot.hit_world && fabsf(shot.point[0] - 4.0f) < 0.05f, "the hull of a vehicle with no body vitality stops the shot (x %.2f)", shot.point[0]);
    CHECK(damage_calls == 0, "and takes no body damage (maximum 0)");
    CHECK(game.player.shield < shield0 || game.player.health < health0, "the player aboard takes the rider fraction (shield %.2f -> %.2f)", shield0, game.player.shield);
    { const wpn_projectile_def_t *pd = weapon_projectile((unsigned)hitscan_def); for (unsigned sl = 0; sl < 4; sl++) { const wpn_damage_def_t *dd = wpn_projectile_damage(pd, sl); if (dd) printf("  hitscan slot %u: passthrough penalty %.2f\n", sl, dd->vehicle_passthrough_penalty); } }
    const float taken = (shield0 - game.player.shield) + (health0 - game.player.health);
    const wpn_projectile_def_t *d = weapon_projectile((unsigned)hitscan_def);
    CHECK(taken > 0.0f && taken <= d->impact_hi * 0.18f * 3.0f, "about 0.18 of the shot, not all of it (%.3f percent)", taken);
    reset(0x28u, 1);
    pilot = -1; game.player_pos[0] = 100.0f; game.player_pos[1] = 100.0f; game.player_pos[2] = 0.0f;   /* the player is aboard (a flag), not at the muzzle */
    info.faction = GP_PLAYER_FACTION; info.max_body = 0.0f; info.child_fraction = 0.18f; info.player_aboard = 0;
    const float s1 = game.player.shield;
    gameplay_hitscan_def(&game, (unsigned)hitscan_def, eye, ahead, shooter(), &world, &shot);
    CHECK(shot.hit_world && game.player.shield == s1, "nobody aboard: the hull absorbs it and nobody is hurt");
    reset(0x28u, 1);
    pilot = -1; game.player_pos[0] = 100.0f; game.player_pos[1] = 100.0f; game.player_pos[2] = 0.0f;   /* the player is aboard (a flag), not at the muzzle */
    info.faction = GP_PLAYER_FACTION; info.max_body = 0.0f; info.child_fraction = 0.0f; info.player_aboard = 1;
    const float s2 = game.player.shield;
    gameplay_hitscan_def(&game, (unsigned)hitscan_def, eye, ahead, shooter(), &world, &shot);
    CHECK(game.player.shield == s2, "a rider fraction of 0 passes nothing");
}

/* 53 VF1: the events of the death test */
static int death_events;
static float death_pos[3], death_to[3];
static uint32_t death_id;
static void capture_event(void *user, unsigned kind, uint32_t id, const float pos[3], const float to[3]) {
    (void)user;
    if (kind == GP_EVENT_VEHICLE_DEATH) { death_events++; death_id = id; memcpy(death_pos, pos, sizeof(death_pos)); memcpy(death_to, to, sizeof(death_to)); }
}
static const gameplay_world_t death_world = { floor_trace, no_move, capture_event, NULL, NULL, NULL, NULL, NULL };

static float pools(int slot) { return game.actors[slot].health + game.actors[slot].shield; }

static void test_death_blast(void) {
    gameplay_shot_t shot;
    const float eye[3] = { 0.0f, 0.0f, 0.5f }, ahead[3] = { 1.0f, 0.0f, 0.0f };
    /* a hit that depletes the body: the blast at the vehicle, once. A friend (covenant, as the vehicle) 1.0 wu from the epicentre, one at 2.2 wu (scale 0.3), one past the cutoff,
     * and a human: flags 0 hurts every one inside the cutoff, at most 65, never below the lower bound 55 inside the cutoff. */
    reset(0x40u, 1);
    depleted_result = 1;
    game.actors[pilot].pos[0] = 40.0f;
    const float near_pos[3] = { 5.0f, 1.0f, 0.0f }, mid_pos[3] = { 5.0f, 2.2f, 0.0f }, far_pos[3] = { 5.0f, 3.0f, 0.0f }, hum_pos[3] = { 5.0f, -1.2f, 0.0f };
    const int a = gameplay_spawn(&game, 20, 1, 400, GP_ELITE, GP_COVENANT, near_pos, 0.0f);
    const int b = gameplay_spawn(&game, 21, 1, 400, GP_ELITE, GP_COVENANT, mid_pos, 0.0f);
    const int c = gameplay_spawn(&game, 22, 1, 400, GP_ELITE, GP_COVENANT, far_pos, 0.0f);
    const int h = gameplay_spawn(&game, 23, 1, 400, GP_ELITE, GP_HUMAN, hum_pos, 0.0f);
    const float pa = pools(a), pb = pools(b), pc = pools(c), ph = pools(h);
    death_events = 0;
    gameplay_hitscan_def(&game, (unsigned)hitscan_def, eye, ahead, -1, &death_world, &shot);
    CHECK(death_events == 1 && death_id == 0 && fabsf(death_pos[0] - 5.0f) < 1e-4f && death_to[0] == 2.5f && death_to[1] == 1.5f,
          "GP_EVENT_VEHICLE_DEATH once: id %u at x %.2f, cutoff %.2f falloff %.2f (%d events)", (unsigned)death_id, death_pos[0], death_to[0], death_to[1], death_events);
    CHECK(death_calls == 1, "the type's death data is asked once (%d)", death_calls);
    CHECK(pools(a) < pa, "the friend 1.0 wu away is hurt: flags 0 spare nobody (%.1f -> %.1f)", pa, pools(a));
    CHECK(pools(h) < ph, "the human 1.2 wu away too (%.1f -> %.1f)", ph, pools(h));
    /* damage = (1 - s) * lower + random(lo, hi) * s with s 1 inside the falloff and 0 at the cutoff (damage.c:2564-2586, weapons damage_amount): the jpt's lower bound is 55, so the
     * one at 2.2 wu (s about 0.2) still takes 55 to 57 and the near one 55 to 65: both in [55, 65] */
    CHECK(pb - pools(b) >= 54.9f && pb - pools(b) <= 65.1f && pa - pools(a) >= 54.9f && pa - pools(a) <= 65.1f, "both take 55 to 65 (%.2f at 2.2 wu, %.2f near)", pb - pools(b), pa - pools(a));
    CHECK(pools(c) == pc, "past the 2.5 cutoff nobody is hurt");
    /* the damage spans 55 to 65 at full scale: no more than the upper bound (as a percent of the pools, which are scaled; the nearest loses more than the 2.2 wu one) */
    /* the second hit: the body is already depleted in the real table (f_damage returns 0 for a dead one), so no second blast */
    depleted_result = 0;
    death_events = 0;
    gameplay_hitscan_def(&game, (unsigned)hitscan_def, eye, ahead, -1, &death_world, &shot);
    CHECK(death_events == 0, "a hit that does not deplete the body blasts nothing");
    /* the jpt flags: does not hurt friends (bit 3) spares the covenant ally, still hurts the human; does not hurt the owner (bit 0) is the driver, not here */
    reset(0x40u, 1);
    depleted_result = 1; blast_flags = 8u;
    game.actors[pilot].pos[0] = 40.0f;
    const int fa = gameplay_spawn(&game, 20, 1, 400, GP_ELITE, GP_COVENANT, near_pos, 0.0f);
    const int fh = gameplay_spawn(&game, 23, 1, 400, GP_ELITE, GP_HUMAN, hum_pos, 0.0f);
    const float p1 = pools(fa), p2 = pools(fh);
    gameplay_hitscan_def(&game, (unsigned)hitscan_def, eye, ahead, -1, &death_world, &shot);
    CHECK(pools(fa) == p1 && pools(fh) < p2, "flags bit 3 spare the friend, not the enemy (%.1f, %.1f)", pools(fa) - p1, pools(fh) - p2);
    /* a type with no blast (the Warthog): nothing happens, no event */
    reset(0x40u, 1);
    depleted_result = 1; has_blast = 0;
    game.actors[pilot].pos[0] = 40.0f;
    const int wa = gameplay_spawn(&game, 20, 1, 400, GP_ELITE, GP_COVENANT, near_pos, 0.0f);
    const float p3 = pools(wa);
    death_events = 0;
    gameplay_hitscan_def(&game, (unsigned)hitscan_def, eye, ahead, -1, &death_world, &shot);
    CHECK(death_events == 0 && pools(wa) == p3, "a vehicle type with no death effect blasts nothing (%d events)", death_events);
    /* the owner: the driver, an actor in the sphere with the owner bit set in the jpt is spared, without it hurt */
    reset(0x42u, 1);
    depleted_result = 1;
    game.actors[pilot].ai_flags &= (uint8_t)~GP_AI_SEATED;   /* a driver standing in the sphere: the blast finds him as an actor */
    game.actors[pilot].pos[0] = 5.0f; game.actors[pilot].pos[1] = 1.0f; game.actors[pilot].pos[2] = 0.0f;
    const float p4 = pools(pilot);
    gameplay_hitscan_def(&game, (unsigned)hitscan_def, eye, ahead, -1, &death_world, &shot);
    CHECK(pools(pilot) < p4 || game.actors[pilot].state == GP_DEAD, "flags 0: the owner (the driver) is hurt by his own vehicle's blast (%.1f -> %.1f)", p4, pools(pilot));
    reset(0x42u, 1);
    depleted_result = 1; blast_flags = 1u;
    game.actors[pilot].ai_flags &= (uint8_t)~GP_AI_SEATED;
    game.actors[pilot].pos[0] = 5.0f; game.actors[pilot].pos[1] = 1.0f; game.actors[pilot].pos[2] = 0.0f;
    const float p5 = pools(pilot);
    gameplay_hitscan_def(&game, (unsigned)hitscan_def, eye, ahead, -1, &death_world, &shot);
    CHECK(pools(pilot) == p5, "flags bit 0 spare the owner");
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
    test_hull_passthrough();
    test_death_blast();
    gameplay_set_vehicle_ops(NULL);
    printf("%d checks, %d failures\n", checks, failures);
    printf(failures ? "FAILED\n" : "ok\n");
    return failures ? 1 : 0;
}
