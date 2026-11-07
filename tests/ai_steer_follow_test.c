/* The steering of a unit that FOLLOWS a body (src/ai.c steer_follow: the Flood's chase and charge at the player), over a synthetic world (no assets):
 *   1. a moving player must not reset the stuck machinery: a Flood form rubbing a wall builds its detour and its strikes while the player runs about (the key of the
 *      plan used to be the exact float bytes of last_target, so a player in motion made a new key every few ticks and each one cleared the strikes, the stuck window and
 *      the detour in progress);
 *   2. a unit that has given up on a body tries again once the body has moved;
 *   3. the plans (ai_nav_path, the A* over the portals) are made when the body changes cluster, not whenever it moves: counted for several Flood forms.
 *
 *   gcc -std=gnu17 -O2 -Wall -Wextra -Werror -Isrc -Ithird_party/sh4zam/include -Dmemalign\(a,n\)=malloc\(n\) tests/ai_steer_follow_test.c src/ai.c src/ai_nav.c
 *       src/campaign.c src/gameplay.c src/weapon.c src/collision.c -lm
 *   ai_steer_follow_test
 * With AI_STEER_VERBOSE=1 it prints what it measured. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ai.h"
#include "ai_nav.h"

static int failures;
#define CHECK(c, ...) do { if (!(c)) { failures++; printf("FAIL: " __VA_ARGS__); puts(""); } } while (0)

extern unsigned ai_nav_path_calls;   /* src/ai_nav.c: searches made so far */

#define BODY_R 0.2f
/* ---- the synthetic world: one wall, x 5.0 .. 5.2, y -1.0 .. 1.0 (a body's centre keeps BODY_R off it); the floor is flat at z 0 ---- */
static int wall_on;
static int in_wall(float x, float y) { return wall_on && x > 5.0f - BODY_R && x < 5.2f + BODY_R && y > -1.0f - BODY_R && y < 1.0f + BODY_R; }
static float w_trace(void *user, const float a[3], const float b[3], float radius) { (void)user; (void)a; (void)b; (void)radius; return 1.0f; }
static int w_move(void *user, float pos[3], const float delta[3]) {
    (void)user;
    float nx = pos[0] + delta[0], ny = pos[1] + delta[1];
    int blocked = 0;
    if (in_wall(nx, ny)) {   /* slide along the face that still lets the body through */
        blocked = 1;
        if (!in_wall(nx, pos[1])) ny = pos[1];
        else if (!in_wall(pos[0], ny)) nx = pos[0];
        else { nx = pos[0]; ny = pos[1]; }
    }
    pos[0] = nx; pos[1] = ny;
    return blocked;
}
static const gameplay_world_t combat = { .trace = w_trace, .move = w_move };
static float ai_trace_cb(void *user, const float a[3], const float b[3]) { return w_trace(user, a, b, 0.0f); }
static float ai_body_cb(void *user, const float a[3], const float b[3]) {   /* the fraction of a straight walk the body gets through (level.c's answer, here by 0.1 wu steps) */
    (void)user;
    float dx = b[0] - a[0], dy = b[1] - a[1], length = sqrtf(dx * dx + dy * dy);
    if (length < 1.0e-4f) return 1.0f;
    int steps = (int)(length / 0.1f) + 1;
    for (int i = 1; i <= steps; i++) {
        float f = (float)i / (float)steps;
        if (in_wall(a[0] + dx * f, a[1] + dy * f)) return (float)(i - 1) / (float)steps;
    }
    return 1.0f;
}

/* ---- a nav of two clusters split at x = 5 with one portal in the middle of the split (used by the counting scenario) ---- */
static ai_nav_portal_t portals[1] = { { 0, 1, { 5.0f, 0.0f, 0.0f } } };
static int cluster_at(void *user, const float p[3]) { (void)user; return p[0] < 5.0f ? 0 : 1; }
static ai_nav_t nav = { portals, 1, 2, cluster_at, NULL, NULL };

/* ---- the scenario ---- */
#define MAX_FORMS 8
static campaign_t campaign;
static campaign_spawn_t spawns[MAX_FORMS];
static gameplay_t game;
static ai_state_t state;
static ai_squad_t squads[2];
static ai_encounter_t enc[1];
static ai_platoon_t platoons[2];
static ai_position_t position[1];

static ai_data_t synthetic(void) {
    memset(squads, 0, sizeof(squads));
    for (int s = 0; s < 2; s++) {
        squads[s].platoon = (int16_t)s; squads[s].maneuver_to = -1; squads[s].initial = AI_STATE_GUARDING;
        for (int k = 0; k < 7; k++) squads[s].mask[k] = 1u;
    }
    enc[0] = (ai_encounter_t){ 0, 2, 0, 2, 0, 1, 0, 0 };
    platoons[0] = (ai_platoon_t){ 0, AI_RULE_NEVER, 0, 0 };
    platoons[1] = (ai_platoon_t){ AI_PLATOON_INITIALLY_DEFENDING, AI_RULE_NEVER, 0, 0 };
    position[0] = (ai_position_t){ { -50.0f, 0.0f, 0.0f }, 0, 0, 0 };   /* far away: a charging unit has no firing position anyway */
    ai_data_t d;
    memset(&d, 0, sizeof(d));
    d.storage = (void *)1;
    d.encounter_count = 1; d.squad_count = 2; d.platoon_count = 2; d.position_count = 1;
    d.encounters = enc; d.squads = squads; d.platoons = platoons; d.positions = position;
    return d;
}

typedef struct {
    unsigned longest_detour, detour_ticks, hold_ticks, hold_events, plans;
    float lateral, closest, final_x, final_dist, worst_final;   /* worst_final: the farthest any form ends from the player */
} result_t;

/* `forms` weaponless Flood combat forms start in a row at x 2.5 (y spread), the player moves by `player(t, out)`; the unit's target is refreshed every tick, as sense() does for a moving player. */
typedef void (*player_fn)(unsigned t, float out[3]);
static result_t run(unsigned forms, int with_nav, int with_wall, player_fn player, unsigned ticks) {
    result_t r = { .closest = 1.0e9f };
    ai_data_t d = synthetic();
    wall_on = with_wall;
    memset(&campaign, 0, sizeof(campaign));
    memset(spawns, 0, sizeof(spawns));
    for (unsigned i = 0; i < forms; i++) { spawns[i].id = i; spawns[i].encounter = 0; spawns[i].squad = 0; spawns[i].platoon = 0; }
    campaign.state.spawn_active[0] = (1u << forms) - 1u;
    campaign.spawns = spawns; campaign.spawn_count = forms;
    gameplay_init(&game, 1, 777);
    game.player.invulnerable = 1;
    float P[3];
    player(0, P);
    for (unsigned i = 0; i < forms; i++) {
        float at[3] = { 2.5f - 0.3f * (float)(i % 3), -1.5f + 0.5f * (float)i, 0.0f };
        int slot = gameplay_spawn(&game, i, 0, 100, GP_FLOODCOMBAT, GP_FLOOD, at, 0.0f);
        if (slot != (int)i) { CHECK(0, "spawn %u -> %d", i, slot); return r; }
        game.actors[slot].weapon = GP_NO_WEAPON;
    }
    ai_reset(&state, &campaign, &d);
    for (unsigned i = 0; i < forms; i++) ai_apply_actor(&state, i, &game.actors[i]);
    ai_world_t w = { NULL, with_nav ? &nav : NULL, ai_trace_cb, &combat, ai_body_cb, NULL };
    float start_y = game.actors[0].pos[1];
    unsigned run_now = 0;
    unsigned plans0 = ai_nav_path_calls;
    for (unsigned t = 0; t < ticks; t++) {
        player(t, P);
        for (unsigned i = 0; i < forms; i++) {
            gameplay_actor_t *a = &game.actors[i];
            a->target = -1; a->last_seen = 6.0f;
            a->last_target[0] = P[0]; a->last_target[1] = P[1]; a->last_target[2] = P[2] + 0.44f;
        }
        ai_update(&state, &d, &campaign, &game, &w);
        gameplay_update(&game, GP_STEP, P, &combat);
        const gameplay_actor_t *a = &game.actors[0];
        /* a goal that is not the player: a detour or a portal. In the wall scenario (no nav) it can only be a detour. */
        int off = a->goal_valid && (fabsf(a->goal[0] - a->last_target[0]) > 0.05f || fabsf(a->goal[1] - a->last_target[1]) > 0.05f);
        if (off) { r.detour_ticks++; run_now++; if (run_now > r.longest_detour) r.longest_detour = run_now; } else run_now = 0;
        if (a->ai_flags & GP_AI_HOLD) { r.hold_ticks++; }
        float lateral = fabsf(a->pos[1] - start_y);
        if (lateral > r.lateral) r.lateral = lateral;
        for (unsigned i = 0; i < forms; i++) {
            const gameplay_actor_t *b = &game.actors[i];
            float dd = sqrtf((b->pos[0] - P[0]) * (b->pos[0] - P[0]) + (b->pos[1] - P[1]) * (b->pos[1] - P[1]));
            if (dd < r.closest) r.closest = dd;
        }
    }
    r.plans = ai_nav_path_calls - plans0;
    r.final_x = game.actors[0].pos[0];
    r.final_dist = sqrtf((game.actors[0].pos[0] - P[0]) * (game.actors[0].pos[0] - P[0]) + (game.actors[0].pos[1] - P[1]) * (game.actors[0].pos[1] - P[1]));
    for (unsigned i = 0; i < forms; i++) {
        const float *q = game.actors[i].pos, dd = sqrtf((q[0] - P[0]) * (q[0] - P[0]) + (q[1] - P[1]) * (q[1] - P[1]));
        if (dd > r.worst_final) r.worst_final = dd;
    }
    return r;
}

/* the player on the far side of the wall, moving along it (a step every tick: last_target is new every tick) */
static void behind_wall_moving(unsigned t, float out[3]) { out[0] = 8.0f; out[1] = 0.45f * sinf((float)t * 0.045f); out[2] = 0.0f; }
static void behind_wall_still(unsigned t, float out[3]) { (void)t; out[0] = 8.0f; out[1] = 0.0f; out[2] = 0.0f; }
/* the player behind the wall, then (tick 400) a long step to the far side of its end */
static void behind_then_away(unsigned t, float out[3]) { out[0] = 8.0f; out[1] = t < 400 ? 0.0f : 5.0f; out[2] = 0.0f; }
/* the player running back and forth across the x = 5 split of the two clusters and up and down: ~2.5 wu a second */
static void running(unsigned t, float out[3]) { out[0] = 5.5f + 2.5f * sinf((float)t * 0.03f); out[1] = 3.0f * sinf((float)t * 0.021f); out[2] = 0.0f; }

int main(void) {
    int verbose = getenv("AI_STEER_VERBOSE") != NULL;
    /* 1. the wall: the player directly behind it, still and moving. The form walks into the wall, is stuck, and probes round it; the detour has to survive the player's
     *    steps (it is a goal of its own for up to DETOUR_TICKS = 40). */
    result_t still = run(1, 0, 1, behind_wall_still, 600);
    result_t moving = run(1, 0, 1, behind_wall_moving, 600);
    if (verbose) printf("wall, player still : longest detour %u ticks, %u detour ticks, hold %u, lateral %.2f, closest %.2f\n", still.longest_detour, still.detour_ticks, still.hold_ticks, still.lateral, still.closest);
    if (verbose) printf("wall, player moving: longest detour %u ticks, %u detour ticks, hold %u, lateral %.2f, closest %.2f\n", moving.longest_detour, moving.detour_ticks, moving.hold_ticks, moving.lateral, moving.closest);
    CHECK(still.longest_detour >= 10 && still.lateral > 0.5f, "a still player: the stuck form walks a detour (%u ticks, %.2f wu aside)", still.longest_detour, still.lateral);
    CHECK(moving.longest_detour >= 10, "a moving player: the detour still lasts (longest %u ticks; it was 1 tick, reset by every new key)", moving.longest_detour);
    CHECK(moving.lateral > 0.5f, "and the form gets away from the wall face (%.2f wu aside)", moving.lateral);
    CHECK(moving.detour_ticks * 3 >= still.detour_ticks && moving.detour_ticks > 20, "about as much detouring as with a still player (%u vs %u ticks)", moving.detour_ticks, still.detour_ticks);
    /* F-AI-SPEED: at the combat form's clip speed (1.86 wu/s, was 0.85) the detour reaches round the wall end before the third stuck count: it gets there, or gives up */
    CHECK((moving.hold_ticks > 0 || moving.closest < 1.0f) && (still.hold_ticks > 0 || still.closest < 1.0f),
          "stuck three times in a row it gives up (GP_AI_HOLD), unless the detour got it round (hold %u, %u ticks; closest %.2f, %.2f)", moving.hold_ticks, still.hold_ticks, moving.closest, still.closest);

    /* a form that gave up behind the wall goes on when the player has moved far (the 5 wu step: past the wall's end) */
    result_t away = run(1, 0, 1, behind_then_away, 900);
    if (verbose) printf("wall, player steps away at tick 400: ends %.2f wu from the player (hold %u ticks)\n", away.final_dist, away.hold_ticks);
    CHECK(away.final_dist < 1.0f, "and when the player has stepped away it follows round the wall's end (%.2f wu from it after 30 s)", away.final_dist);

    /* 2. the cost: several forms chase a running player over a two cluster nav. The plans are made at the start and when the player changes cluster, not every step. */
    unsigned forms = 6;
    result_t cost = run(forms, 1, 0, running, 900);
    if (verbose) printf("running player, %u forms, 900 ticks: %u plans (%.1f per form), closest %.2f\n", forms, cost.plans, (double)cost.plans / (double)forms, cost.closest);
    CHECK(cost.plans <= forms * 20, "plans: %u for %u forms over 900 ticks (one per start, one per change of the player's cluster); a plan every step was %u", cost.plans, forms, forms * 900);
    CHECK(cost.plans >= forms, "every form planned at least once (%u)", cost.plans);

    /* 3. F-HITCH-PROBES: the corner skip's probe budget (4 a tick). A crowd that plans in the same tick goes over it: the rest keep their leg a tick or a few (never more
     *    than SKIP_MAX_WAIT before they probe anyway) and every form still ends where it ends without a budget. */
    ai_set_skip_budget(0);
    const uint32_t d0 = ai_skip_deferred();
    result_t free_run = run(MAX_FORMS, 1, 0, behind_wall_still, 600);
    const uint32_t d_free = ai_skip_deferred() - d0;
    ai_set_skip_budget(4);
    const uint32_t d1 = ai_skip_deferred();
    result_t budget_run = run(MAX_FORMS, 1, 0, behind_wall_still, 600);
    const uint32_t d_budget = ai_skip_deferred() - d1;
    if (verbose) printf("crowd of %u, 600 ticks: deferred %u (no budget %u), worst end %.2f wu (no budget %.2f), closest %.2f / %.2f, plans %u / %u\n", MAX_FORMS, (unsigned)d_budget,
                        (unsigned)d_free, budget_run.worst_final, free_run.worst_final, budget_run.closest, free_run.closest, budget_run.plans, free_run.plans);
    CHECK(d_free == 0, "no budget: nothing deferred (%u)", (unsigned)d_free);
    CHECK(d_budget > 0, "the crowd went over 4 a tick: some skips deferred (%u)", (unsigned)d_budget);
    CHECK(fabsf(budget_run.worst_final - free_run.worst_final) < 0.5f, "every form ends where it ends without a budget (worst %.2f vs %.2f wu)", budget_run.worst_final, free_run.worst_final);

    printf("ai_steer_follow_test %s\n", failures ? "FAILED" : "ok");
    return failures != 0;
}
