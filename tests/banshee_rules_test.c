/* VEHICLES B piece 2: the AI Banshee's combat flight (src/vehicle.c fighter_tick / fighter_pick) checked tick by tick against the OpenCE rules of docs/archive/feature/VEHICLES.md
 * "Banshee combat and damage" (OpenCE traced there, file:line). tests/banshee_combat_test.c measures the flight in aggregate (distance, counts); this harness checks
 * every transition against the rule that allows it, with its own bookkeeping (it never reads fly_charge):
 *   S1 a strafing charge starts only when engaged, more than `ai charge repeat timeout` (9 s = 270 ticks) after the last tick of the previous charge, the target farther
 *      than the firing variant's melee range (17 wu) and in sight (actions.c:2362-2402); and it does start within a tick once all of that holds.
 *   S2 a charge flies at the target (its goal is the target every tick) and ends only inside `ai strafing abort range` (5.5), inside twice it while facing away
 *      (dot < 0.5), or when the target is lost (actions.c:2449-2492); the port's stuck end (8 blocked ticks, its stand-in for unable_to_advance) is counted apart, and no charge may end on the avoidance ray (follow-up B).
 *   F1 every firing position taken is inside the 80 wu driver range (actor_firing_position.c:1797), is not inside 8 wu while more than 45 degrees off the heading
 *      (:1290-1340), has a clear 3D line from the ship (:589) and, engaged, a line of sight to the target (:827), and no other fighter holds it.
 *   F2 a position is chosen again only when the timer ran out (90 + (slot & 7) ticks engaged, 240 + (slot & 7) searching), 15 ticks after arriving within
 *      `ai destination radius` (5 wu, actors.c:1485), when stuck, or when the avoidance ray dropped it.
 *   M1 a flying driver never stops (actor_moving.c:2226-2243, 3251-3270); with nowhere to go it flies 3 wu ahead along its facing (a straight line).
 *   W1 the fire hook is on exactly while engaged with the target within the 35 wu maximum firing distance.
 * Real files: assets_build/a30 vehicles.bin (the Banshee's tag numbers) + vehpaths.bin. Synthetic world: a floor at z = 0, an optional pillar, a sight function that blocks
 * listed positions. Prints "UNPROVEN ..." lines for what a host harness cannot settle. vehicle.c is included, not linked.
 *   banshee_rules_test <vehicles.bin> <vehpaths.bin> */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/vehicle.c"

static int failures, checks;
#define CHECK(cond, ...) do { checks++; if (!(cond)) { failures++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static void *slurp(const char *path, size_t *size) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    *size = (size_t)ftell(f);
    fseek(f, 0, SEEK_SET);
    void *p = malloc(*size + 64);
    uintptr_t a = ((uintptr_t)p + 3) & ~(uintptr_t)3;
    if (fread((void *)a, 1, *size, f) != *size) { fclose(f); return NULL; }
    fclose(f);
    return (void *)a;
}

#define BANSHEE 1
static vehicle_defs_t defs;
static vehicles_t vs;

/* ---- the synthetic world: a floor at z = 0 and an optional vertical pillar (a disc of radius pillar_r around pillar_xy, up to z 200) ---- */
static float pillar_xy[2], pillar_r;
static int world_trace_fn(void *ctx, const float a[3], const float b[3], float radius, vehicle_hit_t *out) {
    (void)ctx;
    float best = 2.0f, n[3] = { 0, 0, 1 };
    const float da = a[2] - radius, db = b[2] - radius;
    if (da >= 0.0f && db < 0.0f) best = da / (da - db);
    if (pillar_r > 0.0f) {   /* ray (2D) against the disc */
        const float dx = b[0] - a[0], dy = b[1] - a[1], fx = a[0] - pillar_xy[0], fy = a[1] - pillar_xy[1], r = pillar_r + radius;
        const float A = dx * dx + dy * dy, B = 2.0f * (fx * dx + fy * dy), C = fx * fx + fy * fy - r * r, disc = B * B - 4.0f * A * C;
        if (A > 1e-12f && disc >= 0.0f && C > 0.0f) {
            const float t = (-B - sqrtf(disc)) / (2.0f * A);
            if (t >= 0.0f && t <= 1.0f && t < best) {
                best = t;
                const float hx = fx + dx * t, hy = fy + dy * t, l = sqrtf(hx * hx + hy * hy);
                n[0] = hx / l; n[1] = hy / l; n[2] = 0.0f;
            }
        }
    }
    if (best > 1.0f) return 0;
    out->fraction = best; memcpy(out->normal, n, 12); out->material = 0;
    return 1;
}
static const vehicle_world_t world = { world_trace_fn, NULL };
static int world_clear(const float a[3], const float b[3]) { vehicle_hit_t h; return !world_trace_fn(NULL, a, b, 0.0f, &h); }

/* ---- the ops: a target, firing positions, a sight that blocks the listed position ids ---- */
static int think = 1;
static float target[3];
static vehicle_fly_cand_t cands[64];
static int cand_n;
static int blind[64], blind_n;   /* position ids from which the target is not in sight */
static int op_atom(void *u, int list, int index, vehicle_fly_atom_t *out) { (void)u; (void)list; (void)index; (void)out; return 0; }
static int op_target(void *u, int slot, float pos[3]) { (void)u; (void)slot; memcpy(pos, target, 12); return think; }
static int op_positions(void *u, int slot, int engaged, vehicle_fly_cand_t *out, int max) {
    (void)u; (void)slot; (void)engaged;
    const int n = cand_n < max ? cand_n : max;
    memcpy(out, cands, sizeof(cands[0]) * (size_t)n);
    return n;
}
static int blind_at(const float p[3]) {
    for (int i = 0; i < cand_n; i++) if (cands[i].pos[0] == p[0] && cands[i].pos[1] == p[1] && cands[i].pos[2] == p[2])
        for (int k = 0; k < blind_n; k++) if (blind[k] == cands[i].id) return 1;
    return 0;
}
static float op_sight(void *u, const float from[3], const float to[3]) {
    (void)u;
    if (blind_at(from) || blind_at(to)) return 0.0f;
    return world_clear(from, to) ? 1.0f : 0.0f;
}
static const vehicle_fighter_ops_t ops = { op_atom, op_target, op_positions, op_sight, NULL };

static float dist3(const float a[3], const float b[3]) { return sqrtf((a[0]-b[0])*(a[0]-b[0]) + (a[1]-b[1])*(a[1]-b[1]) + (a[2]-b[2])*(a[2]-b[2])); }
static int slot_fn(void *user, unsigned spawn) { (void)user; return spawn == 41 ? 7 : spawn == 43 ? 9 : -1; }
static int banshee_placement(int which) {
    int seen = 0;
    for (unsigned k = 0; k < defs.placement_count; k++) if (defs.placements[k].type == BANSHEE && seen++ == which) return (int)k;
    return -1;
}
static int make_banshee(int which, const float pos[3], unsigned spawn) {
    const int vi = vehicle_create(&vs, &defs, &world, banshee_placement(which), pos, (const float[3]){ 0, 0, 0 }, 0);
    const uint16_t sp = (uint16_t)spawn;
    vehicle_ride_load(&vs, &defs, vi, 1u, &sp, 1);
    vehicle_ride_bind(&vs, slot_fn, NULL);
    return vi;
}
static const vehicle_fly_cand_t *cand_of(int id) { for (int i = 0; i < cand_n; i++) if (cands[i].id == id) return &cands[i]; return NULL; }

typedef struct {
    int ticks, strafes, strafe_ticks, picks, fire_ticks;
    int s1_bad_start, s1_late, s2_bad_goal, s2_bad_end, s2_overstay, s2_port_end, s2_rule_end, s2_ray_end, scrape_ticks, blocked_stops;
    int f1_range, f1_heading, f1_line, f1_sight, f1_held, f2_bad_reselect, m1_stops, w1_bad;
    float closest, hull_low, fight_low;   /* hull_low: the lowest hull sphere bottom over the floor (z 0) on any charge tick */
} tally_t;

/* Runs `ticks` ticks of fighter vi (and any other fighter alive) and checks every rule above on vi. engaged = think == 1. */
static void run(int vi, int ticks, tally_t *s, void (*move_target)(int tick)) {
    vehicle_t *v = &vs.v[vi];
    const dcvh_type_t *t = &defs.types[v->type];
    const int charge_ticks = (int)(t->ai_charge_repeat_time * 30.0f);
    const int reselect = (think == 1 ? 90 : 240) + (vi & 7);
    int since_charge = 100000;   /* our own clock: ticks since the last tick spent in a charge (the port counts the current tick too: >= 270 here is its > 270) */
    int since_blocked = 100000;
    const float accept = t->ai_fire_range > 1.5f ? t->ai_fire_range : 1.5f;   /* actions.c:2468 at_destination: action_charge.c:773 accept radius MAX(1.5, weapon max range) */
    const int recover = (int)(t->max_fwd / (t->accel > 1e-6f ? t->accel : 1e-6f)) + 1;   /* ticks from a stop back to full speed */
    int prev_mode = v->fly_mode, prev_pos = v->fly_pos, prev_timer = v->fly_timer, eligible_prev = 0, warm = 0;
    float prev_com[3];
    memcpy(prev_com, v->com, 12);
    s->closest = 1e9f;
    s->hull_low = 1e9f;
    s->fight_low = 1e9f;
    for (int k = 0; k < ticks; k++) {
        if (move_target) move_target(k);
        const float before[3] = { v->com[0], v->com[1], v->com[2] };
        const float d_before = dist3(before, target);
        const int stuck_before = v->fly_stuck;
        /* would the avoidance ray fire this tick (the port's ray, every 4 ticks, ai avoidance distance ahead)? */
        float far[3] = { v->com[0] + v->forward[0] * t->ai_avoidance_distance, v->com[1] + v->forward[1] * t->ai_avoidance_distance, v->com[2] + v->forward[2] * t->ai_avoidance_distance };
        const int ray_tick = ((vs.tick + 1u + (uint32_t)vi) % FIGHTER_LOOKAHEAD_TICKS) == 0;   /* vehicles_update counts the tick before the fighters fly */
        const int ray_blocked = ray_tick && v->fly_mode == VEH_FLY_FIGHT && !world_clear(v->com, far);   /* the ray looks only while fighting (follow-up B: a charge does not */
        const int engaged = think == 1;
        const int eligible = engaged && v->fly_mode == VEH_FLY_FIGHT && since_charge >= charge_ticks && d_before > t->ai_melee_range && d_before > accept && op_sight(NULL, v->com, target) >= 0.999f;
        vehicles_update(&vs, &defs, &world, NULL, NULL);
        s->ticks++;
        const int mode = v->fly_mode;
        /* S1 */
        if (mode == VEH_FLY_STRAFE && prev_mode != VEH_FLY_STRAFE) {
            s->strafes++;
            if (!(engaged && since_charge >= charge_ticks && d_before > t->ai_melee_range && d_before > accept)) { s->s1_bad_start++; printf("  S1? since %d dist %.2f\n", since_charge, d_before); }
        }
        if (eligible_prev && eligible && prev_mode == VEH_FLY_FIGHT && mode != VEH_FLY_STRAFE) s->s1_late++;   /* eligible two ticks running and still no charge */
        eligible_prev = eligible && mode != VEH_FLY_STRAFE;
        /* S2 */
        if (mode == VEH_FLY_STRAFE) {
            s->strafe_ticks++;
            since_charge = 0;
            if (dist3(v->fly_goal, target) > 1e-4f) s->s2_bad_goal++;
            if (d_before < t->ai_strafing_stop_range && prev_mode == VEH_FLY_STRAFE) s->s2_overstay++;
            for (unsigned k = 0; k < t->sphere_count; k++) {
                float c[3];
                vehicle_model_to_world(&defs, v, defs.spheres[t->first_sphere + k].pos, c);
                if (c[2] - defs.spheres[t->first_sphere + k].radius < s->hull_low) s->hull_low = c[2] - defs.spheres[t->first_sphere + k].radius;
            }
            s->scrape_ticks += v->fly_stuck > 0;
        } else if (since_charge < 100000) since_charge++;
        if (prev_mode == VEH_FLY_STRAFE && mode != VEH_FLY_STRAFE) {
            const float to[3] = { target[0] - before[0], target[1] - before[1], target[2] - before[2] };
            float l = sqrtf(to[0] * to[0] + to[1] * to[1] + to[2] * to[2]), facing = 1.0f;
            if (l > 1e-4f) facing = (v->forward[0] * to[0] + v->forward[1] * to[1] + v->forward[2] * to[2]) / l;   /* the forward of this tick's start is close enough: 1 tick of turn */
            const int rule = !engaged || d_before < accept || d_before < t->ai_strafing_stop_range || (d_before < 2.0f * t->ai_strafing_stop_range && facing < 0.55f);
            const int port = stuck_before > FIGHTER_STUCK_TICKS || ray_blocked;
            if (rule) s->s2_rule_end++;
            if (port && !rule) { s->s2_port_end++; s->s2_ray_end += ray_blocked && stuck_before <= FIGHTER_STUCK_TICKS; }
            else if (!rule) { s->s2_bad_end++; printf("  S2? dist %.2f facing %.2f stuck %d ray %d/%d\n", d_before, facing, stuck_before, ray_tick, ray_blocked); }
        }
        /* F1 / F2 */
        if (mode == VEH_FLY_FIGHT && (int)v->fly_timer > prev_timer && v->fly_timer >= (uint16_t)(reselect - 1)) {   /* the timer was set again: a choice was made */
            s->picks++;
            const int allowed = prev_timer <= 1 || prev_pos < 0 || stuck_before > FIGHTER_STUCK_TICKS || prev_mode != VEH_FLY_FIGHT;
            if (!allowed && warm) s->f2_bad_reselect++;
            if (v->fly_pos >= 0 && v->fly_pos != prev_pos) {
                const vehicle_fly_cand_t *c = cand_of(v->fly_pos);
                if (c) {
                    const float dist = dist3(before, c->pos);
                    if (dist >= VEHICLE_FIGHTER_DRIVER_RANGE) s->f1_range++;
                    if (dist < 8.0f && dist > 1e-3f) {
                        const float align = ((c->pos[0] - before[0]) * v->forward[0] + (c->pos[1] - before[1]) * v->forward[1] + (c->pos[2] - before[2]) * v->forward[2]) / dist;
                        if (align < 0.6f) s->f1_heading++;   /* the pick saw the heading one tick earlier: 0.6, not 0.707 */
                    }
                    if (!world_clear(before, c->pos)) s->f1_line++;
                    if (engaged && op_sight(NULL, c->pos, target) < 0.999f) s->f1_sight++;
                    for (int j = 0; j < VEHICLE_MAX; j++)
                        if (j != vi && vs.v[j].created && vs.v[j].fly_mode == VEH_FLY_FIGHT && vs.v[j].fly_pos == v->fly_pos) s->f1_held++;
                }
            }
            warm = 1;
        }
        /* M1 */
        const float moved = dist3(prev_com, v->com);
        if (k > 60 && moved < 0.05f && mode != VEH_FLY_NONE) { if (v->fly_stuck || since_blocked <= recover) s->blocked_stops++; else s->m1_stops++; }   /* within the re-acceleration after a contact: the port's point ray contact (adaptation 2) kills the velocity into the floor */
        since_blocked = v->fly_stuck ? 0 : since_blocked + 1;
        if (mode == VEH_FLY_FIGHT || mode == VEH_FLY_STRAFE)
            for (unsigned q = 0; q < t->sphere_count; q++) {
                float c[3];
                vehicle_model_to_world(&defs, v, defs.spheres[t->first_sphere + q].pos, c);
                if (c[2] - defs.spheres[t->first_sphere + q].radius < s->fight_low) s->fight_low = c[2] - defs.spheres[t->first_sphere + q].radius;
            }
        /* W1 */
        float tp[3], dot;
        const int fire = vehicle_fighter_wants_fire(&vs, &defs, vi, tp, &dot);
        const int should = engaged && dist3(v->com, target) <= t->ai_fire_range;
        s->fire_ticks += fire;
        if (fire != should) s->w1_bad++;
        const float d_after = dist3(v->com, target);
        if (d_after < s->closest) s->closest = d_after;
        memcpy(prev_com, v->com, 12);
        prev_mode = mode; prev_pos = v->fly_pos; prev_timer = v->fly_timer;
    }
}

static void report(const char *name, const tally_t *s) {
    printf("%s: %d ticks, %d strafes (%d ticks), %d choices, %d fire ticks, closest %.1f wu | S1 bad %d late %d | S2 goal %d end %d overstay %d | ends: rule %d port %d (avoidance ray %d) | hull low %.2f (whole fight %.2f) scrape ticks %d blocked stops %d | "
           "F1 range %d heading %d line %d sight %d held %d | F2 %d | M1 %d | W1 %d\n", name, s->ticks, s->strafes, s->strafe_ticks, s->picks, s->fire_ticks, s->closest,
           s->s1_bad_start, s->s1_late, s->s2_bad_goal, s->s2_bad_end, s->s2_overstay, s->s2_rule_end, s->s2_port_end, s->s2_ray_end, s->strafes ? s->hull_low : 0.0f, s->fight_low, s->scrape_ticks, s->blocked_stops, s->f1_range, s->f1_heading, s->f1_line, s->f1_sight, s->f1_held,
           s->f2_bad_reselect, s->m1_stops, s->w1_bad);
    CHECK(s->s1_bad_start == 0, "%s: S1 a charge started against the rule %d times", name, s->s1_bad_start);
    CHECK(s->s1_late == 0, "%s: S1 eligible for a charge and none started (%d ticks)", name, s->s1_late);
    CHECK(s->s2_bad_goal == 0, "%s: S2 a charge did not fly at the target (%d ticks)", name, s->s2_bad_goal);
    CHECK(s->s2_bad_end == 0, "%s: S2 a charge ended with no rule (%d)", name, s->s2_bad_end);
    CHECK(s->s2_overstay == 0, "%s: S2 a charge went on inside the abort range (%d ticks)", name, s->s2_overstay);
    CHECK(s->s2_ray_end == 0, "%s: S2 the avoidance ray ended %d charges (OpenCE: only the distance rules or unable_to_advance)", name, s->s2_ray_end);
    CHECK(s->f1_range + s->f1_heading + s->f1_line + s->f1_sight + s->f1_held == 0, "%s: F1 a firing position broke a rule", name);
    CHECK(s->f2_bad_reselect == 0, "%s: F2 a choice off the timer / arrival / stuck rule (%d)", name, s->f2_bad_reselect);
    CHECK(s->m1_stops == 0, "%s: M1 the ship stopped (%d ticks)", name, s->m1_stops);
    CHECK(s->w1_bad == 0, "%s: W1 the fire hook disagreed with engaged + 35 wu (%d ticks)", name, s->w1_bad);
}

static void ring(int n, float radius, float z, int first_id) {
    for (int i = 0; i < n; i++) {
        const float a = 6.2831853f * (float)i / (float)n;
        vehicle_fly_cand_t *c = &cands[cand_n++];
        c->pos[0] = radius * cosf(a); c->pos[1] = radius * sinf(a); c->pos[2] = z; c->id = (int16_t)(first_id + i); c->pad = 0;
    }
}
static void circle_target(int tick) { const float a = (float)tick * 0.01f; target[0] = 15.0f * cosf(a); target[1] = 15.0f * sinf(a); target[2] = 1.0f; }

int main(int argc, char **argv) {
    if (argc < 3) { printf("usage: banshee_rules_test <vehicles.bin> <vehpaths.bin>\n"); return 2; }
    size_t vsize, psize;
    void *vblob = slurp(argv[1], &vsize), *pblob = slurp(argv[2], &psize);
    if (!vblob || !pblob || vehicles_load(&defs, vblob, vsize) != VEHICLE_LOAD_OK || vehicle_paths_load(&defs, pblob, psize) != VEHICLE_LOAD_OK) { printf("cannot load the inputs\n"); return 2; }
    vehicle_set_fighter_ops(&ops);
    tally_t s;

    /* A: engaged, a still target, three rings (near 12 wu, mid 30, far 70: the far one only inside the 80 wu range from some places), a pillar, two blind positions */
    vehicles_init(&vs);
    cand_n = 0; ring(8, 12.0f, 15.0f, 100); ring(12, 30.0f, 25.0f, 200); ring(8, 70.0f, 30.0f, 300);
    blind_n = 2; blind[0] = 203; blind[1] = 209;
    pillar_xy[0] = 20.0f; pillar_xy[1] = -20.0f; pillar_r = 4.0f;
    target[0] = 0; target[1] = 0; target[2] = 1; think = 1;
    int vi = make_banshee(0, (const float[3]){ -60, 0, 25 }, 41);
    memset(&s, 0, sizeof(s));
    run(vi, 3600, &s, NULL);
    report("A engaged, still target", &s);
    /* a run starts only from beyond the weapon range (35 wu, actions.c:2468): from the 18 / 39 wu rings fewer than one per 9 s; S1 late 0 above proves none was missed */
    CHECK(s.strafes >= 2, "A: strafing runs when eligible (%d in two minutes)", s.strafes);

    /* B: engaged, a moving target (15 wu circle) */
    vehicles_init(&vs);
    vi = make_banshee(0, (const float[3]){ -60, 0, 25 }, 41);
    memset(&s, 0, sizeof(s));
    run(vi, 3600, &s, circle_target);
    report("B engaged, moving target", &s);

    /* C: searching (no target): the guard evaluator, 240 tick choices, never a charge, no fire */
    vehicles_init(&vs);
    pillar_r = 0.0f;
    think = 0;
    vi = make_banshee(0, (const float[3]){ -60, 0, 25 }, 41);
    memset(&s, 0, sizeof(s));
    run(vi, 2400, &s, NULL);
    report("C searching", &s);
    CHECK(s.strafes == 0 && s.fire_ticks == 0, "C: searching never charges or fires (%d / %d)", s.strafes, s.fire_ticks);

    /* D: no firing positions: 3 wu ahead along the facing, a straight line at full speed */
    vehicles_init(&vs);
    cand_n = 0; think = 0;
    vi = make_banshee(0, (const float[3]){ -60, 0, 25 }, 41);
    vehicle_t *v = &vs.v[vi];
    const float f0[3] = { v->forward[0], v->forward[1], v->forward[2] };
    for (int k = 0; k < 120; k++) vehicles_update(&vs, &defs, &world, NULL, NULL);
    const float dotf = f0[0] * v->forward[0] + f0[1] * v->forward[1] + f0[2] * v->forward[2];
    printf("D nowhere to go: heading kept %.4f, speed %.3f of %.3f\n", dotf, v->speed, defs.types[v->type].max_fwd);
    CHECK(dotf > 0.999f && fabsf(v->speed - defs.types[v->type].max_fwd) < 1e-4f, "D: M1 3 wu ahead: a straight line at full speed (dot %.4f, speed %.3f)", dotf, v->speed);

    /* E: two fighters of one encounter, engaged: F1 'held' is checked on both */
    vehicles_init(&vs);
    cand_n = 0; ring(12, 30.0f, 25.0f, 200); blind_n = 0; think = 1;
    const int a = make_banshee(0, (const float[3]){ -60, 0, 25 }, 41), b = make_banshee(1, (const float[3]){ -60, 6, 25 }, 43);
    (void)b;
    memset(&s, 0, sizeof(s));
    run(a, 1800, &s, NULL);
    report("E two fighters", &s);

    printf("RESULT strafe ends (follow-up B): the avoidance ray no longer ends a charge (OpenCE actions.c:2449-2492, action_charge.c:764-782); a run ends on the 5.5 / 11 wu "
           "rules, or on the stuck count (8 blocked ticks: the port's stand-in for unable_to_advance). 'hull low' and 'scrape ticks' show how close the hull gets to the floor "
           "on a run: the port's flight is a point ray 0.6 wu short of a surface, OpenCE's mass points and antigrav keep the ship off it\n");
    printf("UNPROVEN real firing positions: level.c vf_positions feeds ai.bin firing positions (encounter floor points) as 3D goals with no altitude; whether OpenCE flies a "
           "Banshee to the floor point (path_3d to the position) or above it is not traced; fly_step has no ground clearance beyond the 0.6 wu stop short\n");
    printf("UNPROVEN obstacle avoidance: OpenCE actor_move_vector_avoidance is not ported (one 8 wu ray every 4 ticks instead); flight among real BSP walls, scenery and other ships is "
           "only covered by banshee_route_test.c on a30_a\n");
    printf("UNPROVEN evaluator details: a driver's `flying` evaluation context (straight 3D distances) and a searching driver on the guard evaluator are HYPOTHESES (docs/archive/feature/VEHICLES.md "
           "adaptation 5); the 64-candidate and 6-ray caps; the weights match the port's reading of the evaluators, not a recorded OpenCE run\n");
    printf("UNPROVEN timing: the 90 / 240 tick reselect is the port's squad rule (ai.c), not traced to an OpenCE firing position timer for drivers\n");
    printf("UNPROVEN shots: the Banshee bolt / fuel rod (phase G) and whether the pilot fires only in the strafing situation (action_charge.c:111) are outside this harness\n");
    printf("%d checks, %d failures\n", checks, failures);
    printf(failures ? "FAILED\n" : "ok\n");
    return failures ? 1 : 0;
}
