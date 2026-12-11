/* #588 Halo 2 arena damage: shots to kill a Spartan (body 45, shield 70, the arena's weapons.bin vitals) with each Halo 2 gun, through gameplay.c's damage
 * chain (a match bot's shot on the human, the human's cyborg_mp body), against Halo 2's own rule (damage.cpp function_d9110: the shield takes the damage
 * times its armor multiplier, the overflow goes back through that multiplier to the body, the body takes it times the body multiplier). Halo 2 numbers:
 * the arena tags (tools/assets/h2_weapon.py on zanzibar.map). One rocket fired straight at the human must kill (impact 150 + explosion 200).
 * Host: gcc -std=gnu17 -O2 -DDCE_MULTIPLAYER=1 -Isrc -I<sh4zam>/include tests/h2_arena_damage_test.c src/gameplay.c src/weapon.c src/collision.c -lm
 * ./h2_arena_damage_test <a multiplayer host's weapons.bin with the Halo 2 kinds> */
#include <stdio.h>
#include <string.h>
#include "gameplay.h"
#include "weapon.h"

static int failures;
#define CHECK(c, ...) do { if (!(c)) { failures++; printf("FAIL: " __VA_ARGS__); puts(""); } } while (0)
static gameplay_t game;
static gameplay_mp_t match;
static const float human[3] = { 0, 0, 0 };

static float open_trace(void *user, const float from[3], const float to[3], float radius) { (void)user; (void)from; (void)to; (void)radius; return 1.0f; }
static int still(void *user, float pos[3], const float delta[3]) { (void)user; (void)pos; (void)delta; return 0; }
static void quiet(void *user, unsigned kind, uint32_t id, const float pos[3], const float to[3]) { (void)user; (void)kind; (void)id; (void)pos; (void)to; }
static const gameplay_world_t world = { open_trace, still, quiet, NULL, NULL, NULL, NULL, NULL };

/* Halo 2's rounds to kill: damage d a round, shield / body armor multipliers sm / bm, against 70 shield and 45 body */
static int h2_rounds(float d, float sm, float bm) {
    float shield = 70.0f, body = 45.0f;
    for (int n = 1; n < 1000; n++) {
        float raw = d;
        if (shield > 0.0f) {
            const float s = raw * sm;
            if (s < shield) { shield -= s; raw = 0.0f; }
            else { raw = sm > 0.0001f ? (s - shield) / sm : 0.0f; shield = 0.0f; }
        }
        body -= raw * bm;
        if (body <= 0.0f) return n;
    }
    return -1;
}

/* a fresh match: the human at the origin with the arena's vitals, one bot `range` wu in front of it at chest height */
static int setup(float range) {
    const wpn_h2_vitals_t *v = weapon_h2_vitals();
    gameplay_init(&game, 1, 7);
    memset(&match, 0, sizeof match);
    memset(match.team, -1, sizeof match.team);
    match.team[GP_PLAYER] = 0; match.team[GP_MP_FACTION0] = 1; match.damage_scale = 1.0f;
    gameplay_mp_set(&match);
    gameplay_set_player_max(&game, v->max_body, v->max_shield);
    gameplay_set_arena_vitals(v->shield_recharge_per_tick, v->shield_stun_seconds, v->body_recharge_per_tick, v->body_stun_seconds);
    memcpy(game.player_pos, human, sizeof human);
    const float at[3] = { range, 0, 0 };
    const int bot = gameplay_spawn(&game, 77, 0, 0, GP_ELITE, GP_HUMAN, at, 3.14159265f);
    if (bot >= 0) { game.actors[bot].faction = GP_MP_FACTION0; game.actors[bot].ai_flags |= GP_AI_BRAINDEAD; }   /* a match bot: no campaign AI, it only shoots when told */
    return bot;
}

/* rounds of hitscan kind `kind` (each `pellets` traces) until the human dies */
static int our_rounds(unsigned kind, float range, unsigned pellets) {
    const int bot = setup(range);
    if (bot < 0) return -2;
    const wpn_trigger_def_t *t = weapon_trigger(kind, 0);
    const float muzzle[3] = { range - 0.3f, 0, 0.35f }, dir[3] = { -1, 0, 0 };
    for (int n = 1; n < 200; n++) {
        for (unsigned p = 0; p < pellets; p++) gameplay_hitscan_def(&game, t->projectile_def, muzzle, dir, bot, &world, NULL);
        if (game.player.dead) return n;
    }
    return -1;
}

static void hitscan_guns(void) {
    static const struct { unsigned kind; const char *name; float d, sm, bm, range; } guns[] = {   /* the Halo 2 tags: damage, shield / body multiplier */
        { WPN_CE_TYPES + 0, "battle rifle", 6.0f, 1.0f, 1.0f, 3.0f }, { WPN_CE_TYPES + 1, "magnum", 8.0f, 1.0f, 1.0f, 3.0f },
        { WPN_CE_TYPES + 2, "smg", 4.75f, 1.0f, 1.0f, 3.0f }, { WPN_CE_TYPES + 4, "sniper rifle", 45.0f, 2.0f, 1.0f, 3.0f },
        { WPN_CE_TYPES + 8, "carbine", 11.0f, 1.0f, 1.0f, 3.0f }, { WPN_CE_TYPES + 10, "beam rifle", 45.0f, 2.0f, 1.0f, 3.0f },
    };
    for (unsigned i = 0; i < sizeof guns / sizeof guns[0]; i++) {
        const int want = h2_rounds(guns[i].d, guns[i].sm, guns[i].bm), got = our_rounds(guns[i].kind, guns[i].range, 1);
        printf("%-14s Halo 2 %2d rounds, ours %2d\n", guns[i].name, want, got);
        CHECK(got == want, "%s: %d rounds, Halo 2 %d", guns[i].name, got, want);
    }
    /* the shotgun: 10 pellets of 16.5 inside 5 wu kill at once; at 7 wu each pellet falls toward 5.0 and one shot no longer does */
    const unsigned sg = WPN_CE_TYPES + 3;
    const unsigned pellets = (unsigned)weapon_trigger(sg, 0)->projectiles_per_shot;
    const int near = our_rounds(sg, 3.0f, pellets), far = our_rounds(sg, 7.0f, pellets);
    printf("shotgun        %u pellets, %d shot(s) at 3 wu, %d at 7 wu\n", pellets, near, far);
    CHECK(pellets == 10, "shotgun pellets %u, Halo 2 10", pellets);
    CHECK(near == 1 && far == 2, "shotgun: %d at 3 wu (Halo 2 1), %d at 7 wu (Halo 2 2)", near, far);
}

/* projectile guns: rounds until the human dies, each round flown to its end */
static int our_projectile_rounds(unsigned kind, unsigned trigger, float range) {
    const int bot = setup(range);
    if (bot < 0) return -2;
    const wpn_trigger_def_t *t = weapon_trigger(kind, trigger);
    const float muzzle[3] = { range - 0.3f, 0, 0.35f }, dir[3] = { -1, 0, 0 };
    for (int n = 1; n < 200; n++) {
        gameplay_fire_projectile_from(&game, t->projectile_def, muzzle, dir, bot, GP_TARGET_NONE, &world);
        for (int k = 0; k < 120; k++) gameplay_update(&game, GP_STEP, human, &world);
        if (game.player.dead) return n;
    }
    return -1;
}

static void projectile_guns(void) {
    static const struct { unsigned kind; const char *name; float d, sm, bm; } guns[] = {
        { WPN_CE_TYPES + 5, "plasma rifle", 10.0f, 1.5f, 0.35f }, { WPN_CE_TYPES + 7, "plasma pistol", 7.0f, 1.5f, 0.35f },
    };
    for (unsigned i = 0; i < sizeof guns / sizeof guns[0]; i++) {
        const int want = h2_rounds(guns[i].d, guns[i].sm, guns[i].bm), got = our_projectile_rounds(guns[i].kind, 0, 2.0f);
        printf("%-14s Halo 2 %2d rounds, ours %2d\n", guns[i].name, want, got);
        CHECK(got == want, "%s: %d rounds, Halo 2 %d", guns[i].name, got, want);
    }
    /* the overcharged bolt: 1.0 at x500 on the shield empties it; Halo 2 passes 430 / 500 to the body, so the human lives (OpenCE's undivided 430 killed) */
    setup(2.0f);
    {
        const int bot = 0;
        const float muzzle[3] = { 1.7f, 0, 0.35f }, dir[3] = { -1, 0, 0 };
        gameplay_fire_projectile_from(&game, weapon_trigger(WPN_CE_TYPES + 7, 1)->projectile_def, muzzle, dir, bot, GP_TARGET_NONE, &world);
        for (int k = 0; k < 120; k++) gameplay_update(&game, GP_STEP, human, &world);
        printf("overcharge     shield %.1f %%, body %.1f %%, dead %d\n", (double)game.player.shield, (double)game.player.health, game.player.dead);
        CHECK(!game.player.dead && game.player.shield <= 0.0f && game.player.health > 90.0f, "the overcharged bolt empties the shield and leaves the body (body %.1f %%)", (double)game.player.health);
    }
    /* one rocket at the human: impact 150 then the explosion's 200 at its centre (shield x0.5, body x1.0) */
    const int rocket = our_projectile_rounds(WPN_CE_TYPES + 9, 0, 6.0f);
    printf("rocket         ours %d to kill (Halo 2 1)\n", rocket);
    CHECK(rocket == 1, "one rocket straight at the human kills it (%d)", rocket);
}

int main(int argc, char **argv) {
    if (argc < 2 || weapon_defs_load_file(argv[1]) != 0) { puts("SKIP: no multiplayer weapons.bin given"); return 0; }
    const wpn_h2_vitals_t *v = weapon_h2_vitals();
    if (!v || v->max_body <= 0.0f) { puts("SKIP: the weapons.bin has no Halo 2 arena"); return 0; }
    const wpn_projectile_def_t *defs; const wpn_response_t *resp; unsigned nd, nr;
    weapon_projectile_tables(&defs, &nd, &resp, &nr);
    gameplay_set_projectile_defs(defs, nd, resp, nr);
    weapon_h2_arena_damage(1);
    hitscan_guns();
    projectile_guns();
    printf("h2_arena_damage_test: %s\n", failures ? "FAILED" : "ok");
    return failures != 0;
}
