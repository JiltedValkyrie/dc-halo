/* Host: gcc -std=gnu17 -O2 -ffast-math -Isrc -Ithird_party/SH4DER-PVR/third_party/sh4zam/include
 * tests/gameplay_test.c src/gameplay.c src/weapon.c src/collision.c -lm -o build/gameplay_test.exe
 * ./gameplay_test [assets_build/a10/weapons.bin [assets_build/c40/weapons.bin [assets_build/b30/weapons.bin]]] */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define AI_FIRE_IMPLEMENTATION   /* the burst state machine is tested as a unit (fire_machine) */
#include "gameplay.h"
#include "scorch_probe.h"
#include "weapon.h"
#include <math.h>
static unsigned hook_begin, hook_end;   /* F-FRAMETIME-CATCHUP: the tick hook's calls */
static void count_hook(unsigned step, int end) { (void)step; if (end) hook_end++; else hook_begin++; }

static int failures;
#define CHECK(c, ...) do { if (!(c)) { failures++; printf("FAIL: " __VA_ARGS__); puts(""); } } while (0)
static gameplay_t game;
static const float player[3] = {0, 0, 0}, enemy[3] = {3, 0, 0};
static const float eye[3] = {0, 0, .35f}, direction[3] = {1, 0, 0};
typedef struct { int blocked, traces, moves, shots, deaths, low_cover, melees, beams; float beam_from[3], beam_to[3]; uint32_t beam_id; } fixture_t;

static float world_trace(void *user, const float from[3], const float to[3], float radius) {
    fixture_t *f = user;
    (void)from; (void)radius;
    f->traces++;
    return f->blocked || (f->low_cover && to[2] < .3f) ? 0.01f : 1.0f;
}
static int world_move(void *user, float pos[3], const float delta[3]) {
    fixture_t *f = user;
    f->moves++;
    if (!f->blocked) for (int k = 0; k < 3; k++) pos[k] += delta[k];
    return f->blocked;
}
static void event(void *user, unsigned kind, uint32_t id, const float pos[3], const float to[3]) {
    fixture_t *f = user;
    (void)id;
    if (kind == GP_EVENT_ACTOR_BEAM) { f->beams++; f->beam_id = id; for (int k = 0; k < 3; k++) { f->beam_from[k] = pos[k]; f->beam_to[k] = to[k]; } }
    f->shots += kind == GP_EVENT_ACTOR_SHOT;
    f->deaths += kind == GP_EVENT_PLAYER_DEAD;
    f->melees += kind == GP_EVENT_ACTOR_MELEE;
}
static gameplay_world_t world(fixture_t *f) {
    gameplay_world_t w = {world_trace, world_move, event, f, NULL, NULL, NULL, NULL};
    return w;
}
static void ticks(unsigned n, const gameplay_world_t *w) {
    for (unsigned i = 0; i < n; i++) gameplay_update(&game, GP_STEP, player, w);
}

static void vitals(void) {
    gameplay_init(&game, 1, 1);
    gameplay_damage_player(&game, 125, NULL);
    CHECK(game.player.health == 75 && game.player.shield == 0, "shields absorb first");
    ticks(90, NULL);
    CHECK(game.player.shield == 0, "damage delays recharge");
    ticks(100, NULL);
    CHECK(game.player.shield > 50 && game.player.shield < 65, "recharge is time based: %f", game.player.shield);
    ticks(200, NULL);
    CHECK(game.player.shield == 100, "recharge clamps");
    game.player.invulnerable = 1;
    gameplay_damage_player(&game, 500, NULL);
    CHECK(!game.player.dead, "cutscene invulnerability");
    game.player.invulnerable = 0;
    fixture_t f = {0}; gameplay_world_t w = world(&f);
    gameplay_damage_player(&game, 500, &w);
    gameplay_damage_player(&game, 500, &w);
    CHECK(game.player.dead && game.player.health == 0 && f.deaths == 1, "death event once");
    ticks(300, NULL);
    CHECK(game.player.shield == 0, "dead player no regeneration");
    unsigned events = gameplay_take_events(&game);
    CHECK((events & GP_EVENT_PLAYER_DEAD) && gameplay_take_events(&game) == 0, "event latch consumed");
}

/* The campaign's held skull (her design 2026-11-14, level.c skull_held_apply): every hit on the player at the set share, the shield rush (no stun wait, twice the recharge),
 * the melee reach; (1, 0, 0) puts OpenCE's back: the share and the reach drop the moment the skull is put down. */
static void held_skull_item(void) {
    gameplay_init(&game, 1, 1);
    gameplay_set_player_held_item(0.5f, 0.0f, 0);
    gameplay_damage_player(&game, 40, NULL);
    CHECK(game.player.shield == 80 && game.player.health == 100, "held: half the damage (%f)", game.player.shield);
    gameplay_set_player_held_item(1.0f, 0.0f, 0);
    gameplay_damage_player(&game, 40, NULL);
    CHECK(game.player.shield == 40, "put down: the full damage again (%f)", game.player.shield);
    gameplay_set_player_held_item(0.0f, 0.0f, 0);   /* out of range: the OpenCE share */
    gameplay_damage_player(&game, 20, NULL);
    CHECK(game.player.shield == 20, "a bad share keeps 1 (%f)", game.player.shield);
    gameplay_init(&game, 1, 1);
    gameplay_damage_player(&game, 100, NULL);
    ticks(30, NULL);
    CHECK(game.player.shield == 0, "no rush: the stun waits");
    gameplay_init(&game, 1, 1);
    gameplay_set_player_held_item(1.0f, 0.0f, 1);
    gameplay_damage_player(&game, 100, NULL);
    ticks(30, NULL);
    const float rushed = game.player.shield;
    gameplay_set_player_held_item(1.0f, 0.0f, 0);
    CHECK(rushed > 45.0f && rushed < 55.0f, "the rush: no stun wait, twice the 1/120 a tick (%f after 30 ticks)", rushed);
    wpn_melee_t m; memset(&m, 0, sizeof(m));
    m.damage_sound = m.anim_sound = WPN_NONE; m.damage = m.response = WPN_NO_DAMAGE;
    m.damage_min = m.damage_lo = m.damage_hi = 100.0f; m.fp_ticks = 22; m.key_frame = 6;
    const float out_of_reach[3] = {1.3f, 0, 0};
    gameplay_world_t w = { NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL };
    gameplay_init(&game, 1, 31);
    int s = gameplay_spawn(&game, 1, 1, 1, GP_ELITE, GP_COVENANT, out_of_reach, 0);
    CHECK(gameplay_melee(&game, eye, direction, &m, 1.0f, &w).actor < 0, "OpenCE's 0.8 wu fan misses the elite at 1.3");
    gameplay_set_player_held_item(1.0f, 1.2f, 0);
    gameplay_melee_t r = gameplay_melee(&game, eye, direction, &m, 1.0f, &w);
    gameplay_set_player_held_item(1.0f, 0.0f, 0);
    CHECK(r.actor == s, "the skull's 1.2 wu fan reaches it (%d)", r.actor);
    CHECK(gameplay_melee(&game, eye, direction, &m, 1.0f, &w).actor < 0, "put down: 0.8 again");
}

static void shooting_and_persistence(void) {
    gameplay_init(&game, 1, 2);
    int a = gameplay_spawn(&game, 71, 2, 400, GP_ELITE, GP_COVENANT, enemy, 0);
    CHECK(a >= 0, "spawn elite");
    fixture_t f = {.blocked = 1}; gameplay_world_t w = world(&f);
    CHECK(gameplay_hitscan(&game, eye, direction, 50, 500, &w) == -1, "wall blocks player bullet");
    CHECK(game.actors[a].health == 110, "no damage behind wall");
    f.blocked = 0;
    float nonunit[3] = {10, 0, 0};
    CHECK(gameplay_hitscan(&game, eye, nonunit, 50, 40, &w) == a, "nonunit ray normalized");
    CHECK(game.actors[a].shield == 30 && game.actors[a].health == 110, "actor shield absorbs");
    game.actors[a].pos[1] = 1;
    gameplay_clear_actors(&game);
    a = gameplay_spawn(&game, 71, 2, 400, GP_ELITE, GP_COVENANT, enemy, 0);
    CHECK(a >= 0 && game.actors[a].shield == 30 && game.actors[a].pos[1] == 1, "unload restores damaged/moved actor");
    gameplay_suspend_actor(&game, a);
    CHECK(gameplay_living_count(&game, 2) == 0, "suspend frees residency");
    a = gameplay_spawn(&game, 71, 2, 400, GP_ELITE, GP_COVENANT, enemy, 0);
    CHECK(a >= 0 && game.actors[a].shield == 30 && game.actors[a].pos[1] == 1, "suspended actor state restored");
    game.actors[a].flags = GP_ACTOR_INVULNERABLE;   /* object_cannot_take_damage */
    gameplay_damage_actor(&game, a, 500, &w);
    CHECK(gameplay_living_count(&game, 2) == 1 && game.actors[a].shield == 30, "invulnerable actor takes no damage");
    game.actors[a].flags = 0;
    gameplay_damage_actor(&game, a, 500, &w);
    CHECK(gameplay_living_count(&game, 2) == 0, "dead encounter count");
    gameplay_clear_actors(&game);
    CHECK(gameplay_spawn(&game, 71, 2, 400, GP_ELITE, GP_COVENANT, enemy, 0) == GP_SPAWN_DEAD, "dead stays dead across BSP");
    float near[3] = {1, 0, 0};
    int ally = gameplay_spawn(&game, 72, 2, 401, GP_MARINE, GP_HUMAN, near, 0);
    a = gameplay_spawn(&game, 73, 2, 400, GP_GRUNT, GP_COVENANT, enemy, 0);
    CHECK(gameplay_hitscan(&game, eye, direction, 50, 50, &w) == ally, "nearest ally blocks enemy");
    CHECK(game.actors[ally].health == 100 && game.actors[a].health == 45, "friendly fire off");
    game.friendly_fire = 1;
    gameplay_hitscan(&game, eye, direction, 50, 50, &w);
    CHECK(game.actors[ally].health == 50, "friendly fire configurable");
    game.friendly_fire = 0; game.friendly_damage = 1; game.actors[ally].health = 100;
    gameplay_hitscan(&game, eye, direction, 50, 50, &w);
    CHECK(game.actors[ally].health < 100, "friendly damage (the campaign, game_engine_friendly_damage ALL) hurts the ally");
    game.friendly_damage = 0;
}

/* MULTIPLAYER (gameplay.h gameplay_mp_set, docs/archive/multiplayer/MP_PORT_PLAN.md S2): every player has his own faction; enemies by team; the damage hook sees each hit.
 * NULL (the campaign) leaves every relation as it was. */
static struct { int calls, victim, attacker; float amount; } mp_seen;
static void mp_damage_seen(void *user, int victim, int attacker, float amount) { (void)user; mp_seen.calls++; mp_seen.victim = victim; mp_seen.attacker = attacker; mp_seen.amount = amount; }
static float mp_trait_factor = 1.0f;
static int mp_trait_args[2];
static float mp_trait_seen(void *user, int victim, int attacker) { (void)user; mp_trait_args[0] = victim; mp_trait_args[1] = attacker; return mp_trait_factor; }
static void multiplayer_teams(void) {
    gameplay_init(&game, 1, 2);
    CHECK(gameplay_factions_hostile(&game, GP_PLAYER, GP_COVENANT) && !gameplay_factions_hostile(&game, GP_PLAYER, GP_HUMAN) &&
          !gameplay_factions_hostile(&game, GP_PLAYER, GP_MP_FACTION0), "no match: campaign relations, an MP faction is nobody's");
    gameplay_mp_t mp;
    memset(mp.team, -1, sizeof(mp.team));
    mp.damage = mp_damage_seen; mp.user = NULL; mp.damage_scale = 1.0f; mp.trait_scale = NULL;
    mp.team[GP_PLAYER] = 0;
    for (int i = 0; i < 7; i++) mp.team[GP_MP_FACTION0 + i] = (int8_t)(i + 1);   /* free for all: every slot its own team */
    gameplay_mp_set(&mp);
    CHECK(gameplay_factions_hostile(&game, GP_PLAYER, GP_MP_FACTION0) && gameplay_factions_hostile(&game, GP_MP_FACTION0 + 1, GP_MP_FACTION0 + 2), "free for all: all enemies");
    CHECK(!gameplay_factions_hostile(&game, GP_PLAYER, GP_COVENANT) && !gameplay_factions_hostile(&game, GP_MP_FACTION0, GP_MP_FACTION0), "match: campaign factions have no team; self no enemy");
    for (int i = 0; i < 7; i++) mp.team[GP_MP_FACTION0 + i] = (int8_t)((i + 1) & 1);   /* team game: player red, bots blue / red alternating */
    CHECK(!gameplay_factions_hostile(&game, GP_PLAYER, GP_MP_FACTION0 + 1) && gameplay_factions_hostile(&game, GP_PLAYER, GP_MP_FACTION0), "team game: team mate / enemy");
    float at[3] = {1, 0, 0};
    const int bot = gameplay_spawn(&game, 90, 2, 401, GP_MARINE, GP_HUMAN, at, 0);
    CHECK(bot >= 0, "bot actor");
    if (bot >= 0) {
        game.actors[bot].faction = GP_MP_FACTION0;   /* blue */
        fixture_t f = {0}; gameplay_world_t w = world(&f);
        mp_seen.calls = 0;
        gameplay_hitscan(&game, eye, direction, 50, 20, &w);
        CHECK(mp_seen.calls == 1 && mp_seen.victim == bot && mp_seen.attacker == -1 && mp_seen.amount > 0.0f, "hook: the player's hit on the bot");
        const float full = mp_seen.amount;
        game.actors[bot].health = 100.0f; game.actors[bot].shield = 0.0f;
        mp.damage_scale = 0.5f;   /* variant health 2: game_engine_get_damage_multiplier 1 / 2 (game_engine.c:7907) */
        gameplay_hitscan(&game, eye, direction, 50, 20, &w);
        CHECK(mp_seen.calls == 2 && mp_seen.amount > 0.0f && mp_seen.amount < full * 0.5f + 0.001f && mp_seen.amount > full * 0.5f - 0.001f, "damage_scale: every hit x the match multiplier");
        mp.damage_scale = 1.0f;
        mp.trait_scale = mp_trait_seen;   /* game_engine_get_damage_multiplier's traits (game_engine.c:7919-7928): the callback's product multiplies the hit; it is told victim and attacker */
        mp_trait_factor = 1.5f; mp_trait_args[0] = mp_trait_args[1] = -99;
        game.actors[bot].health = 100.0f; game.actors[bot].shield = 0.0f;
        gameplay_hitscan(&game, eye, direction, 50, 20, &w);
        CHECK(mp_seen.calls == 3 && mp_trait_args[0] == bot && mp_trait_args[1] == -1 && mp_seen.amount > full * 1.5f - 0.001f && mp_seen.amount < full * 1.5f + 0.001f, "trait_scale: x1.5 extra damage, told the victim and the attacker");
        mp_trait_factor = 0.5f;
        game.actors[bot].health = 100.0f; game.actors[bot].shield = 0.0f;
        gameplay_hitscan(&game, eye, direction, 50, 20, &w);
        CHECK(mp_seen.calls == 4 && mp_seen.amount > full * 0.5f - 0.001f && mp_seen.amount < full * 0.5f + 0.001f, "trait_scale: x0.5 damage resistant");
        mp.trait_scale = NULL;
        CHECK(gameplay_mp_get() == &mp, "gameplay_mp_get: the hook");
    }
    gameplay_mp_set(NULL);
    CHECK(!gameplay_factions_hostile(&game, GP_PLAYER, GP_MP_FACTION0) && gameplay_factions_hostile(&game, GP_PLAYER, GP_COVENANT), "match over: campaign relations back");
    /* NULL: hostile() equals the campaign friend_mask rule for every faction pair, before any match and after one, over random allegiance tables */
    int same = 1;
    for (int pass = 0; pass < 2; pass++) {
        if (pass) { gameplay_mp_set(&mp); gameplay_mp_set(NULL); }
        for (int t = 0; t < 64; t++) {
            gameplay_init(&game, 1, (uint32_t)t);
            for (unsigned a = 1; a < GP_FACTIONS; a++) for (unsigned b = a + 1; b < GP_FACTIONS; b++) if ((t * 7 + a * 3 + b) % 3 == 0) gameplay_set_allegiance(&game, a, b, 1);
            for (unsigned a = 0; a < GP_MP_FACTION_SLOTS; a++) for (unsigned b = 0; b < GP_MP_FACTION_SLOTS; b++) {
                const int want = a && b && a != b && a < GP_FACTIONS && b < GP_FACTIONS && !((game.friend_mask[a] >> b) & 1u);
                if (gameplay_factions_hostile(&game, a, b) != want) same = 0;
            }
        }
    }
    CHECK(same, "no match: hostile() = the campaign friend_mask table, every pair, before and after a match");
    gameplay_mp_set(&mp);
    gameplay_init(&game, 1, 2);
    CHECK(gameplay_factions_hostile(&game, GP_PLAYER, GP_COVENANT) && !gameplay_factions_hostile(&game, GP_PLAYER, GP_MP_FACTION0), "gameplay_init ends a match (hook NULL)");
}

static void body_vitality(void) {
    gameplay_init(&game, 1, 9);
    int slot = gameplay_spawn(&game, 1, 0, 400, GP_ELITE, GP_COVENANT, enemy, 0);
    CHECK(slot >= 0 && gameplay_actor_body_vitality(&game.actors[slot]) == 1.0f,
          "full body vitality");
    if (slot < 0) return;
    gameplay_damage_actor(&game, slot, 70, NULL); /* shield absorbs all damage */
    CHECK(gameplay_actor_body_vitality(&game.actors[slot]) == 1.0f,
          "shield damage leaves ai_strength unchanged");
    gameplay_damage_actor(&game, slot, 55, NULL);
    CHECK(gameplay_actor_body_vitality(&game.actors[slot]) == .5f,
          "ai_strength uses body health fraction");
    gameplay_damage_actor(&game, slot, 100, NULL);
    CHECK(gameplay_actor_body_vitality(&game.actors[slot]) == 0.0f,
          "dead actor has no body vitality");
    game.actors[slot].pos[1]=4.0f;
    gameplay_forget_actor(&game,1);
    slot=gameplay_spawn(&game,1,0,400,GP_ELITE,GP_COVENANT,enemy,0);
    CHECK(slot>=0 && game.actors[slot].pos[1]==0.0f && game.actors[slot].health==110.0f,
          "ai_erase then ai_place creates fresh actor at source start");
    gameplay_suspend_actor(&game,slot);
    gameplay_forget_actor(&game,1);
    slot=gameplay_spawn(&game,1,0,400,GP_ELITE,GP_COVENANT,enemy,0);
    CHECK(slot>=0 && game.persistent_count==1,
          "erasing dormant actor releases its persistent record");
    for (int i=0;i<GP_MAX_PERSISTENT+1;i++) {
        gameplay_forget_actor(&game,1);
        slot=gameplay_spawn(&game,1,0,400,GP_ELITE,GP_COVENANT,enemy,0);
        if (slot<0) break;
    }
    CHECK(slot>=0 && game.persistent_count==1,
          "repeated erase and place reuses persistent record");
}

/* #82: danger avoidance remains an armed actor action, never a remote-human ownership mark.
 * OpenCE ai/actor_type_elite.c:82 continues combat after ai/actions.c:4433 danger avoidance. */
static void danger_movement_and_fire(void) {
    for (int remote = 0; remote < 2; remote++) {
#if !DCE_MULTIPLAYER
        if (remote) break;
#endif
        gameplay_init(&game, 1, 3);
        game.player.invulnerable = 1;
        const float at[3] = { 10, 0, 0 };
        const int slot = gameplay_spawn(&game, 1, 0, 1, GP_ELITE, GP_COVENANT, at, 0);
        CHECK(slot >= 0, "danger fixture spawns");
        if (slot < 0) continue;
        gameplay_actor_t *a = &game.actors[slot];
        a->flags = remote ? 0 : GP_ACTOR_DANGER;
        a->ai_flags = remote ? GP_AI_REMOTE_HUMAN : 0;
        a->goal_valid = 1; a->goal[0] = 15; a->goal[1] = 3;
        fixture_t f = {0}; gameplay_world_t w = world(&f);
        ticks(180, &w);
        CHECK(a->pos[0] > at[0] + 1 && a->pos[1] > 1, "danger/remote fixture moves (%g, %g)", a->pos[0], a->pos[1]);
        CHECK(remote ? f.shots == 0 : f.shots > 0, "danger actor fires; a remote human never fires as AI (remote %d, shots %d)", remote, f.shots);
        gameplay_release(&game);
    }
}

static void ai(void) {
    gameplay_init(&game, 1, 3);
    gameplay_spawn(&game, 1, 0, 1, GP_ELITE, GP_COVENANT, enemy, 0);
    fixture_t f = {.blocked = 1}; gameplay_world_t w = world(&f);
    ticks(300, &w);
    CHECK(game.player.shield == 100 && !f.shots, "occluded AI cannot acquire/fire");
    f.blocked = 0;
    ticks(300, &w);
    CHECK(f.shots > 0 && game.player.shield < 100, "enemy senses and hurts player");
    f.blocked = 1;
    float shield = game.player.shield;
    ticks(30, &w);
    CHECK(game.player.shield == shield, "fire-time trace rejects newly closed door");
    f.blocked = 0; f.low_cover = 1;
    game.player.crouched = 1;
    int shots = f.shots;
    ticks(60, &w);
    CHECK(f.shots == shots, "crouched chest hidden by low cover blocks enemy fire");
    game.player.crouched = 0;
    ticks(60, &w);
    CHECK(f.shots > shots, "standing above low cover exposes player again");
    f.low_cover = 0;

    gameplay_init(&game, 1, 3);
    int grunt = gameplay_spawn(&game, 1, 1, 1, GP_GRUNT, GP_COVENANT, enemy, 0);
    float marine_pos[3] = {1, 0, 0};
    gameplay_spawn(&game, 2, 2, 2, GP_MARINE, GP_HUMAN, marine_pos, 0);
    f.blocked = 0;
    ticks(300, &w);
    CHECK(game.actors[grunt].health < 45, "marine attacks hostile actors");

    /* actors.c:2440 actor_customize_unit: an actor fights with its variant's weapon; crew without one never shoot */
    gameplay_init(&game, 1, 3);
    int unarmed = gameplay_spawn(&game, 1, 1, 1, GP_CREW, GP_HUMAN, marine_pos, 0);
    grunt = gameplay_spawn(&game, 2, 2, 2, GP_GRUNT, GP_COVENANT, enemy, 0);
    game.actors[grunt].cooldown = 1000;   /* the grunt holds its fire */
    CHECK(game.actors[unarmed].weapon == GP_NO_WEAPON && game.actors[grunt].weapon == GP_WEAPON_UNKNOWN, "default arming by kind");
    ticks(300, &w);
    CHECK(game.actors[grunt].health == 45, "unarmed crew never attack");
    game.actors[unarmed].weapon = 0;   /* crewman security pistol */
    ticks(300, &w);
    CHECK(game.actors[grunt].health < 45, "armed crew attack");
    game.actors[grunt].weapon = GP_NO_WEAPON; game.actors[grunt].cooldown = 0;
    float before = game.player.shield;
    ticks(300, &w);
    CHECK(game.player.shield == before, "an unarmed enemy does not shoot");

    gameplay_init(&game, 1, 4);
    float waypoints[2][3] = {{1, 0, 0}, {1, 1, 0}};
    int crew = gameplay_spawn(&game, 1, 1, 1, GP_CREW, GP_HUMAN, player, 0);
    CHECK(gameplay_set_waypoints(&game, crew, waypoints, 2), "authored route accepted");
    ticks(120, &w);
    CHECK(game.actors[crew].pos[0] > .8f && game.actors[crew].pos[1] > .8f, "crew follows authored route");
    unsigned waypoint = game.actors[crew].waypoint;
    gameplay_suspend_actor(&game, crew);
    crew = gameplay_spawn(&game, 1, 1, 1, GP_CREW, GP_HUMAN, player, 0);
    gameplay_set_waypoints(&game, crew, waypoints, 2);
    CHECK(game.actors[crew].waypoint == waypoint, "route progress survives residency eviction");
}

static void bounded_work_and_snapshot(void) {
    gameplay_init(&game, 3, 6);
    for (int i = 0; i < GP_MAX_ACTORS; i++) {
        float pos[3] = {10 + (float)i, 0, 0};
        CHECK(gameplay_spawn(&game, (uint32_t)i, 1, 1, GP_GRUNT, GP_COVENANT, pos, 0) >= 0, "bounded spawn %d", i);
    }
    CHECK(gameplay_spawn(&game, 999, 1, 1, GP_GRUNT, GP_COVENANT, enemy, 0) == GP_SPAWN_FULL, "capacity reported");
    fixture_t f = {.blocked = 1}; gameplay_world_t w = world(&f);
    gameplay_update(&game, GP_STEP, player, &w);
    CHECK(f.traces <= 4 && f.moves <= 16, "bounded sensing and collision");
    unsigned tick = game.tick;
    gameplay_update(&game, 30.0f, player, &w);
    CHECK(game.tick - tick == GP_MAX_STEPS && game.dropped_ticks == 1, "loading stall catchup capped");   /* 2 since PERF_PLAN phase 6 item 7 */
    {   /* F-FRAMETIME-CATCHUP: the halved cap (catchup_cap.h) runs half the ticks of a long frame and drops the rest; the hook sees each tick once; the full cap again afterwards */
        hook_begin = hook_end = 0;
        gameplay_tick_hook = count_hook;
        gameplay_step_cap = (GP_MAX_STEPS + 1u) / 2u;
        const unsigned tick_half = game.tick, drop_half = game.dropped_ticks;
        gameplay_update(&game, 30.0f, player, &w);
        CHECK(game.tick - tick_half == gameplay_step_cap && game.dropped_ticks == drop_half + 1u, "halved catch-up cap: %u ticks", gameplay_step_cap);
        CHECK(hook_begin == gameplay_step_cap && hook_end == gameplay_step_cap, "tick hook: once before and once after each tick");
        gameplay_tick_hook = NULL;
        gameplay_step_cap = 0;   /* a cap under 1 is read as 1: a tick a frame at least */
        const unsigned tick_zero = game.tick;
        gameplay_update(&game, 30.0f, player, &w);
        CHECK(game.tick - tick_zero == 1u, "cap 0 still runs one tick");
        gameplay_step_cap = 1000u;   /* above GP_MAX_STEPS is read as GP_MAX_STEPS */
        const unsigned tick_big = game.tick;
        gameplay_update(&game, 30.0f, player, &w);
        CHECK(game.tick - tick_big == GP_MAX_STEPS, "cap above the maximum runs the maximum");
        gameplay_step_cap = GP_MAX_STEPS;
    }
    static gameplay_t saved, result;   /* gameplay_copy is the checkpoint's one deep copy (the record pool is a pointer) */
    CHECK(gameplay_copy(&saved, &game) == 0 && saved.persistent != game.persistent, "checkpoint copy owns its records");
    ticks(10, &w);
    gameplay_copy(&result, &game);
    gameplay_copy(&game, &saved);
    ticks(10, &w);
    CHECK(gameplay_same(&game, &result), "checkpoint copy resumes deterministic RNG/state");
}

static void pickups_and_grenades(void) {
    gameplay_init(&game, 1, 7);
    gameplay_collected_t got;
    gameplay_spawn_pickup(&game, 1, 1, GP_PICKUP_HEALTH, 50, player);
    CHECK(!gameplay_collect(&game, player, 100, &got, NULL), "full health preserves pack");
    game.player.health = 30;
    CHECK(gameplay_collect(&game, player, 100, &got, NULL) && game.player.health == 80, "health pickup works");
    {
        /* players.c player_examine_nearby_objects: the kit sphere (0.17) touching the cyborg's (0.45 about the pelvis, 0.35 over the sole) */
        float high[3] = { player[0], player[1], player[2] + 1.0f };
        gameplay_spawn_pickup(&game, 91, 1, GP_PICKUP_HEALTH, 20, high);
        CHECK(!gameplay_collect(&game, player, 100, &got, NULL), "a kit 0.65 over the pelvis is out of reach");
        float wall[3] = { player[0] + 0.3f, player[1], player[2] + 0.8f };
        gameplay_spawn_pickup(&game, 90, 1, GP_PICKUP_HEALTH, 20, wall);
        CHECK(gameplay_collect(&game, player, 100, &got, NULL) && got.kind == GP_PICKUP_HEALTH && game.player.health == 100,
              "walking up to a wall kit takes it, no button and no jump");
    }
    gameplay_spawn_pickup(&game, 2, 1, GP_PICKUP_AMMO, 30, player);
    CHECK(gameplay_collect(&game, player, 12, &got, NULL) && got.amount == 12, "partial ammo pickup");
    gameplay_clear_actors(&game);
    CHECK(gameplay_spawn_pickup(&game, 1, 1, GP_PICKUP_HEALTH, 50, player) == GP_SPAWN_DEAD, "consumed pickup stays gone");
    int pickup = gameplay_spawn_pickup(&game, 2, 1, GP_PICKUP_AMMO, 30, player);
    CHECK(pickup >= 0 && game.pickups[pickup].amount == 18, "remaining ammo persists");
    fixture_t f = {.blocked = 1}; gameplay_world_t w = world(&f);
    CHECK(!gameplay_collect(&game, player, 100, &got, &w), "cannot collect through wall");

    gameplay_clear_actors(&game);
    gameplay_inventory_room_t room = {{0, 7}, {0, 7}, {0}};
    gameplay_spawn_pickup(&game, 3, 1, GP_PICKUP_AMMO + 0, 12, player);
    gameplay_spawn_pickup(&game, 4, 1, GP_PICKUP_AMMO + 1, 30, player);
    CHECK(gameplay_collect_inventory(&game, player, &room, &got, NULL) &&
          got.kind == GP_PICKUP_AMMO + 1 && got.amount == 7, "typed ammo uses matching weapon capacity");
    room.ammo[1] = room.weapon[1] = 0;
    gameplay_spawn_pickup(&game, 5, 1, GP_PICKUP_WEAPON + 1, 60, player);
    CHECK(!gameplay_collect_inventory(&game, player, &room, &got, NULL), "full duplicate weapon stays on ground");
    room.weapon[1] = 660;
    CHECK(gameplay_collect_inventory(&game, player, &room, &got, NULL) && got.kind == GP_PICKUP_WEAPON + 1,
          "unowned weapon can be picked up while loose ammo remains");

    gameplay_clear_actors(&game);
    float remote[3] = {50, 0, 0};
    for (unsigned i = 0; i < GP_MAX_PICKUPS; i++)
        CHECK(gameplay_spawn_pickup(&game, 100 + i, 0, GP_PICKUP_AMMO + 0, 12, remote) >= 0, "drop capacity %u", i);
    gameplay_update_pickup_residency(&game, player, 4.0f);
    CHECK(gameplay_spawn_pickup(&game, 200, 1, GP_PICKUP_HEALTH, 100, player) >= 0, "far drops free health pickup slot");
    gameplay_update_pickup_residency(&game, remote, 4.0f);
    int drops = 0;
    for (unsigned i = 0; i < GP_MAX_PICKUPS; i++) drops += game.pickups[i].occupied && game.pickups[i].model_tag == 0;
    CHECK(drops == GP_MAX_DROP_RESIDENT, "nearby drops restored while reserving authored pickup slots");
    CHECK(gameplay_spawn_pickup(&game, 201, 1, GP_PICKUP_HEALTH, 100, remote) >= 0,
          "crowded drops cannot block authored health pickup");
    gameplay_clear_actors(&game);
    gameplay_update_pickup_residency(&game, remote, 4.0f);
    CHECK(gameplay_collect(&game, remote, 5, &got, NULL) && got.amount == 5, "drop survives BSP unload");

    /* players.c:4330: a grenade pickup adds one, per type, up to the matg maximum count (4) */
    gameplay_clear_actors(&game);
    game.player.grenades = 3; game.player.plasma_grenades = 0;
    gameplay_spawn_pickup(&game, 300, 1, GP_PICKUP_GRENADE, 1, player);
    CHECK(gameplay_collect(&game, player, 0, &got, NULL) && game.player.grenades == 4 && got.kind == GP_PICKUP_GRENADE, "frag pickup adds one");
    gameplay_spawn_pickup(&game, 301, 1, GP_PICKUP_GRENADE, 1, player);
    CHECK(!gameplay_collect(&game, player, 0, &got, NULL) && game.player.grenades == 4, "frag pickup stops at four");
    game.pickups[0].occupied = 0;
    gameplay_spawn_pickup(&game, 302, 1, GP_PICKUP_GRENADE + 1, 1, player);
    CHECK(gameplay_collect(&game, player, 0, &got, NULL) && game.player.plasma_grenades == 1 && game.player.grenades == 4,
          "plasma grenades count separately");
    CHECK(gameplay_spawn_pickup(&game, 303, 1, GP_PICKUP_KINDS, 1, player) == GP_SPAWN_INVALID, "unknown pickup kind refused");
    room.ammo[3] = 2; room.ammo[1] = 0;
    gameplay_spawn_pickup(&game, 304, 1, GP_PICKUP_AMMO + 3, 30, player);
    CHECK(gameplay_collect_inventory(&game, player, &room, &got, NULL) && got.kind == GP_PICKUP_AMMO + 3 && got.amount == 2,
          "ammo room is per weapon kind");

}

/* W3: dropped weapons keep their magazine and battery; a carried kind is drained for ammo; the swap candidate is the nearest one. */
/* Powerups (OpenCE players.c :4398 player_handle_powerup_equipment, damage.c :531 object_double_charge_shield, :2043-2075, units.c :5621-5670, actor_perception.c :4181) */
static void powerups(void) {
    gameplay_init(&game, 1, 1);
    /* player_effects.c :1282: ownerless damage (a fall, a script) shows no damage arrow */
    { uint32_t serial = game.player.hit_serial; gameplay_damage_player(&game, 1.0f, NULL);
      CHECK(game.player.hit_serial == serial + 1 && game.player.hit_ownerless, "ownerless damage is flagged"); gameplay_init(&game, 1, 1); }
    gameplay_collected_t got;
    /* the over shield: refused above 100 %, otherwise the over charge climbs to 300 % in 60 ticks and then decays 0.074 % a tick */
    game.player.shield = 100.0f;
    gameplay_spawn_pickup(&game, 5, 1, GP_PICKUP_SHIELD, 1, player);
    CHECK(gameplay_collect(&game, player, 100, &got, NULL) && got.kind == GP_PICKUP_SHIELD && game.player.over_charging, "an over shield at full shield is taken and starts the over charge");
    ticks(30, NULL);
    CHECK(game.player.shield > 190.0f && game.player.shield < 210.0f, "the over charge adds 3.33 a tick (%f)", game.player.shield);
    ticks(40, NULL);
    CHECK(game.player.shield > 299.0f && !game.player.over_charging, "300 %% reached, the over charge ends (%f)", game.player.shield);
    ticks(300, NULL);
    CHECK(game.player.shield > 299.0f, "the campaign over shield does not decay (damage.c :2056, a game engine only) (%f)", game.player.shield);
    gameplay_set_overshield_decay(1);
    ticks(300, NULL);
    CHECK(game.player.shield > 270.0f && game.player.shield < 280.0f, "FIREFIGHT / OUTPOST keep the decay, 0.0741 a tick (%f)", game.player.shield);
    gameplay_set_overshield_decay(0);
    gameplay_spawn_pickup(&game, 6, 1, GP_PICKUP_SHIELD, 1, player);
    CHECK(!gameplay_collect(&game, player, 100, &got, NULL), "a second over shield above 100 %% is refused (object_double_charge_shield)");
    gameplay_damage_player(&game, 50.0f, NULL);
    CHECK(game.player.health == 100.0f && game.player.shield < 230.0f, "damage goes to the over shield, the body is untouched (%f %f)", game.player.health, game.player.shield);
    for (int k = 0; k < 40; k++) gameplay_damage_player(&game, 50.0f, NULL);
    CHECK(game.player.shield == 0.0f || game.player.shield < 100.0f, "the over shield can be shot away");
    /* one that starts over charging at 0 shield: 0.01 */
    gameplay_init(&game, 1, 1);
    game.player.shield = 0.0f;
    gameplay_spawn_pickup(&game, 7, 1, GP_PICKUP_SHIELD, 1, player);
    CHECK(gameplay_collect(&game, player, 100, &got, NULL) && game.player.shield == 1.0f, "an empty shield starts at 0.01 of the maximum");
    /* the camo: 45 s, the value climbs 1/120 a tick, above 0.5 enemies do not see the player, falls 1/120 after the timer */
    gameplay_init(&game, 1, 1);
    gameplay_spawn_pickup(&game, 8, 1, GP_PICKUP_CAMO, 39, player);
    CHECK(gameplay_collect(&game, player, 100, &got, NULL) && got.kind == GP_PICKUP_CAMO && got.amount == 39 && game.player.camo_ticks == GP_CAMO_TICKS, "the camo pickup sets the 45 s timer");
    ticks(61, NULL);
    CHECK(game.player.camo > 0.5f && game.player.camo < 0.55f, "the camo value climbs 1/120 a tick (%f)", game.player.camo);
    ticks(80, NULL);
    CHECK(game.player.camo == 1.0f, "and stops at 1");
    ticks(GP_CAMO_TICKS, NULL);
    CHECK(game.player.camo_ticks == 0 && game.player.camo < 1.0f, "the timer ends, the value starts to fall");
    ticks(130, NULL);
    CHECK(game.player.camo == 0.0f, "and reaches 0 in 4 s");
    gameplay_init(&game, 1, 1);
    game.player.camo_ticks = 10; game.player.over_charging = 1;
    game.player.dead = 1;
    ticks(1, NULL);
    CHECK(game.player.camo_ticks == 0 && !game.player.over_charging, "dying ends both");
}

static void weapons_on_ground(void) {
    gameplay_init(&game, 1, 7);
    gameplay_collected_t got;
    gameplay_inventory_room_t room;
    memset(&room, 0, sizeof(room));
    int slot = gameplay_spawn_weapon_pickup(&game, 0x20000001u, 0, 3, 0, 50, 128, player);
    CHECK(slot >= 0 && game.pickups[slot].amount == 1 && game.pickups[slot].loaded == 50 && game.pickups[slot].age_q == 128,
          "a dropped weapon with no spare rounds still exists (amount is reserve + 1)");
    CHECK(!gameplay_collect_inventory(&game, player, &room, &got, NULL), "two weapons carried: it stays on the ground");
    CHECK(gameplay_nearest_weapon(&game, player, 0.9f, &got, NULL) == slot && got.kind == GP_PICKUP_WEAPON + 3 && got.amount == 0 &&
          got.loaded == 50 && got.age_q == 128, "the swap candidate keeps its rounds and age");
    float far_off[3] = { 5, 0, 0 };
    CHECK(gameplay_nearest_weapon(&game, far_off, 0.9f, &got, NULL) < 0, "out of reach");
    room.weapon[3] = 1;
    CHECK(gameplay_collect_inventory(&game, player, &room, &got, NULL) && got.kind == GP_PICKUP_WEAPON + 3 && got.amount == 0 &&
          got.loaded == 50 && got.age_q == 128, "a free slot takes it whole");
    CHECK(!game.pickups[slot].occupied && gameplay_spawn_weapon_pickup(&game, 0x20000001u, 0, 3, 0, 50, 128, player) == GP_SPAWN_DEAD,
          "and it is gone for good");
    /* a placed weapon: a full magazine (GP_LOADED_FULL) and its spare rounds */
    slot = gameplay_spawn_pickup(&game, 0x30, 99, GP_PICKUP_WEAPON + 1, 180, player);
    CHECK(slot >= 0 && game.pickups[slot].loaded == GP_LOADED_FULL && game.pickups[slot].amount == 181, "placed weapon: reserve 180");
    memset(&room, 0, sizeof(room));
    room.carried[1] = 1; room.ammo[1] = 100;   /* weapons.c:1092: a carried kind is drained, the pickup stays */
    CHECK(gameplay_collect_inventory(&game, player, &room, &got, NULL) && got.kind == GP_PICKUP_AMMO + 1 && got.amount == 100 &&
          game.pickups[slot].occupied && game.pickups[slot].amount == 81, "a carried kind gives ammo up to the room");
    room.ammo[1] = 1000;
    CHECK(gameplay_collect_inventory(&game, player, &room, &got, NULL) && got.amount == 80 && !game.pickups[slot].occupied,
          "and goes when empty");
    /* a dropped weapon with rounds in the magazine drains them after the reserve */
    slot = gameplay_spawn_weapon_pickup(&game, 0x20000002u, 0, 1, 10, 30, 0, player);
    room.ammo[1] = 15;
    CHECK(gameplay_collect_inventory(&game, player, &room, &got, NULL) && got.amount == 15 && game.pickups[slot].amount == 1 &&
          game.pickups[slot].loaded == 25, "reserve first, then the magazine");
    /* drops are restored with their rounds after the BSP unloads */
    gameplay_clear_actors(&game);
    gameplay_update_pickup_residency(&game, player, 4.0f);
    int found = -1;
    for (int i = 0; i < GP_MAX_PICKUPS; i++) if (game.pickups[i].occupied && game.pickups[i].id == 0x20000002u) found = i;
    CHECK(found >= 0 && game.pickups[found].amount == 1 && game.pickups[found].loaded == 25 && game.pickups[found].kind == GP_PICKUP_WEAPON + 1,
          "a drop survives BSP unload with its magazine");
    CHECK(gameplay_spawn_weapon_pickup(&game, 5, 0, GP_WEAPON_KINDS, 0, 0, 0, player) == GP_SPAWN_INVALID, "unknown weapon kind refused");
    gameplay_remove_pickup(&game, found);
    CHECK(!game.pickups[found].occupied && (gameplay_take_events(&game) & GP_EVENT_PICKUP), "remove_pickup frees the slot");
    gameplay_update_pickup_residency(&game, player, 4.0f);
    int again = 0;
    for (int i = 0; i < GP_MAX_PICKUPS; i++) again |= game.pickups[i].occupied && game.pickups[i].id == 0x20000002u;
    CHECK(!again, "a removed drop is not restored");
}

/* ---- W4 projectile pool, against the real weapons.bin tables (argv[1] a10, argv[2] c40) ---- */
typedef struct { int floor, wall, traces; float floor_z, wall_x; } pfixture_t;

static float plane_trace(pfixture_t *f, const float a[3], const float b[3], float n[3]) {
    float best = 1.0f;
    n[0] = n[1] = 0.0f; n[2] = 1.0f;
    if (f->floor && a[2] > f->floor_z && b[2] <= f->floor_z) {
        float t = (a[2] - f->floor_z) / (a[2] - b[2]);
        if (t < best) { best = t; n[0] = 0; n[1] = 0; n[2] = 1; }
    }
    if (f->wall && a[0] < f->wall_x && b[0] >= f->wall_x) {
        float t = (f->wall_x - a[0]) / (b[0] - a[0]);
        if (t < best) { best = t; n[0] = -1; n[1] = 0; n[2] = 0; }
    }
    return best;
}
static float p_trace(void *user, const float a[3], const float b[3], float radius) {
    pfixture_t *f = user; float n[3];
    (void)radius; f->traces++;
    return plane_trace(f, a, b, n);
}
static float p_trace_n(void *user, const float a[3], const float b[3], float radius, float n[3]) {
    pfixture_t *f = user;
    (void)radius; f->traces++;
    return plane_trace(f, a, b, n);
}
static int p_explosions;
static int p_needles;   /* GP_EVENT_EXPLOSION with target[0] <= 0: a needle that went off alone (no area) */
static int p_needles_unit;   /* ... and target[0] -1: still stuck to a unit (no scorch) */
static float p_cutoff;
static float p_blast_dir[3];   /* the last area blast's scorch probe direction (target[1..2], scorch_dir_unpack): into the surface its projectile struck, down when none */
static uint32_t p_sounds[64];
static int p_sound_count;
static uint32_t p_body_id; static int p_body_count; static float p_body_dir[3];
static uint32_t p_explosion_id; static float p_explosion_pos[3];   /* the last GP_EVENT_EXPLOSION: its id (with GP_EXPLOSION_SKULL) and where */
static void p_event(void *user, unsigned kind, uint32_t id, const float pos[3], const float to[3]) {
    (void)user;
    if (kind == GP_EVENT_EXPLOSION) { p_explosion_id = id; memcpy(p_explosion_pos, pos, sizeof(p_explosion_pos)); }
    if (kind == GP_EVENT_EXPLOSION) { p_explosions++; if (to[0] > 0.0f) { p_cutoff = to[0]; scorch_dir_unpack(to + 1, p_blast_dir); } if (to[0] <= 0.0f) p_needles++; if (to[0] < 0.0f) p_needles_unit++; }   /* p_cutoff / p_blast_dir: the last area blast (a needle pop has none) */
    if (kind == GP_EVENT_BODY_IMPACT) { p_body_id = id; p_body_count++; memcpy(p_body_dir, to, sizeof(p_body_dir)); }
    if (kind == GP_EVENT_SOUND && p_sound_count < 64) p_sounds[p_sound_count++] = id;
}
static int p_heard(uint32_t sound) { for (int i = 0; i < p_sound_count; i++) if (p_sounds[i] == sound) return 1; return 0; }
static gameplay_world_t pworld(pfixture_t *f) {
    gameplay_world_t w = { p_trace, NULL, p_event, f, p_trace_n, NULL, NULL, NULL };
    return w;
}
static void bind_weapon_tables(void) {
    const wpn_projectile_def_t *defs; const wpn_response_t *resp; unsigned nd, nr;
    weapon_projectile_tables(&defs, &nd, &resp, &nr);
    gameplay_set_projectile_defs(defs, nd, resp, nr);
    gameplay_set_grenade_defs(weapon_grenade(0)->projectile_def, weapon_grenade(1)->projectile_def);
}
static unsigned def_of(unsigned kind, unsigned trigger) { return weapon_trigger(kind, trigger)->projectile_def; }
static int live_projectiles(void) {
    int n = 0;
    for (int i = 0; i < GP_MAX_PROJECTILES; i++) n += game.projectiles[i].active;
    return n;
}
static void pticks(unsigned n, const gameplay_world_t *w) {
    for (unsigned i = 0; i < n; i++) gameplay_update(&game, GP_STEP, player, w);
}
static float speed_of(const gameplay_projectile_t *p) { return sqrtf(p->vel[0] * p->vel[0] + p->vel[1] * p->vel[1] + p->vel[2] * p->vel[2]); }

static unsigned grenade_def_for_test(void) { return weapon_grenade(0)->projectile_def; }

/* Dreamcast safety net (gameplay.c grenade_lost, the user 2026-10-22): a player's grenade that falls with no ground below goes back to the player. */
static int returned_events;
static void r_event(void *user, unsigned kind, uint32_t id, const float pos[3], const float to[3]) {
    (void)user; (void)id; (void)pos; (void)to;
    if (kind == GP_EVENT_GRENADE_RETURNED) returned_events++;
}
static void grenade_given_back(void) {
    bind_weapon_tables();
    pfixture_t void_world = { .floor = 0 };
    gameplay_world_t w = { p_trace, NULL, r_event, &void_world, p_trace_n, NULL, NULL, NULL };
    gameplay_init(&game, 1, 5);
    game.player.grenades = 2;
    const float down[3] = { 0.3f, 0, -1 };
    returned_events = 0;
    CHECK(gameplay_throw_grenade(&game, eye, down) && game.player.grenades == 1, "thrown into the void");
    pticks(150, &w);
    CHECK(live_projectiles() == 0 && game.player.grenades == 2 && returned_events == 1, "it falls out of the world and comes back (%d left, %d events)",
          game.player.grenades, returned_events);
    pfixture_t floor_world = { .floor = 1, .floor_z = -0.5f };
    gameplay_world_t fw = { p_trace, NULL, r_event, &floor_world, p_trace_n, NULL, NULL, NULL };
    gameplay_init(&game, 1, 6);
    game.player.grenades = 2;
    returned_events = 0;
    CHECK(gameplay_throw_grenade(&game, eye, down) && game.player.grenades == 1, "thrown at a floor");
    pticks(150, &fw);
    CHECK(game.player.grenades == 1 && returned_events == 0, "a grenade that lands is not given back (%d, %d)", game.player.grenades, returned_events);
}

/* OpenCE collisions.c:583-641 media test, projectiles.c projectile_collision: a projectile crossing the water plane gets a media hit with the water material
 * (28): its response row decides (the frag grenade overpenetrates by default and bounces by chance), the effect and the splash sound go out as events. */
static float water_z;
static int water_events, water_sounds, water_mine, water_which = -1, water_def = -1;
static float water_at_z;
static int test_media(void *user, const float from[3], const float to[3], float *fraction, float normal[3]) {
    (void)user;
    if ((from[2] - water_z) * (to[2] - water_z) >= 0.0f || from[2] == to[2]) return 0;
    *fraction = (from[2] - water_z) / (from[2] - to[2]);
    normal[0] = normal[1] = 0.0f; normal[2] = from[2] > water_z ? 1.0f : -1.0f;
    return 1;
}
static void water_event(void *user, unsigned kind, uint32_t id, const float pos[3], const float to[3]) {
    (void)user; (void)to;
    if (kind == GP_EVENT_PROJECTILE_WATER && !water_events++) {
        water_def = (int)GP_WATER_DEF(id); water_which = (int)GP_WATER_WHICH(id); water_mine = (int)GP_WATER_MINE(id); water_at_z = pos[2];
    }
    if (kind == GP_EVENT_SOUND) water_sounds++;
}
static void projectile_water(void) {
    bind_weapon_tables();
    pfixture_t f = { .floor = 1, .floor_z = -0.9f };
    gameplay_world_t w = { p_trace, NULL, water_event, &f, p_trace_n, NULL, NULL, NULL };
    const float down[3] = { 0.3f, 0, -1 };
    water_z = -0.3f;
    gameplay_init(&game, 1, 8);
    game.player.grenades = 2;
    water_events = water_sounds = 0;
    CHECK(gameplay_throw_grenade(&game, eye, down), "frag thrown at the water");
    pticks(60, &w);
    CHECK(water_events == 0, "no media registered: the grenade falls through the water unseen (%d)", water_events);
    gameplay_set_media(test_media);
    gameplay_init(&game, 1, 8);
    game.player.grenades = 2;
    water_events = water_sounds = 0;
    CHECK(gameplay_throw_grenade(&game, eye, down), "frag thrown again");
    pticks(60, &w);
    CHECK(water_events >= 1, "the grenade crossing the water plane starts the water effect (%d)", water_events);
    CHECK(water_def == (int)grenade_def_for_test() && water_mine == 1, "the effect is the frag's, fired by the player (def %d mine %d)", water_def, water_mine);
    CHECK(water_which == 0 || water_which == 1, "the response's default or potential effect (%d)", water_which);
    CHECK(fabsf(water_at_z - water_z) < 0.01f, "at the plane (z %f)", water_at_z);
    CHECK(water_sounds >= 1, "the grenade's splash sound plays (%d)", water_sounds);
    gameplay_set_media(NULL);
}

/* #473 F-SKULLBASHER P4: the skull grenade. The real weapons.bin frag row (a10, b30 and c40 alike, read with tools: min 80, lo 120, hi 120, falloff 1.5, cutoff 2.5 wu, core 0.4, collision radius 0.0):
 * thrown while GP_SKULL_GRENADE is set it goes off on first contact (no 1.5 s arming), blasts twice as far (cutoff 5.0, falloff 3.0) for 0.75 of the damage (90 at the core), is nobody's danger, and its
 * explosion id carries GP_EXPLOSION_SKULL. With BOOM too the radius is still 2x, never 4x. */
typedef struct { float near_dmg, far_dmg, beyond_dmg; int boom_tick, live, left; uint32_t id; float z; } skull_run_t;
static skull_run_t skull_run(unsigned mask) {
    skull_run_t r = { 0, 0, 0, -1, 0, 0, 0, 0 };
    bind_weapon_tables();
    pfixture_t f = { .floor = 1, .floor_z = -0.5f };
    gameplay_world_t w = pworld(&f);
    gameplay_init(&game, 1, 6);
    gameplay_set_skulls(mask);
    game.player.grenades = 2;
    float near_feet[3] = { 0.8f, 0, -0.5f }, far_feet[3] = { 0, 4.0f, -0.5f }, beyond_feet[3] = { 0, -6.0f, -0.5f };
    int a = gameplay_spawn(&game, 20, 1, 1, GP_HUNTER, GP_COVENANT, near_feet, 0);
    int b = gameplay_spawn(&game, 21, 1, 1, GP_HUNTER, GP_COVENANT, far_feet, 0);
    int c = gameplay_spawn(&game, 22, 1, 1, GP_HUNTER, GP_COVENANT, beyond_feet, 0);
    game.actors[a].cooldown = game.actors[b].cooldown = game.actors[c].cooldown = 1000;
    const float e[3] = { 0, 0, 0.3f }, d[3] = { 0, 0, -1 };
    uint8_t live[GP_GREN_LIVE];
    CHECK(gameplay_throw_grenade(&game, e, d) && game.player.grenades == 1, "grenade thrown");
    r.live = gameplay_live_grenades(&game, live);
    p_explosions = 0;
    for (int t = 0; t < 120 && r.boom_tick < 0; t++) { pticks(1, &w); if (p_explosions) r.boom_tick = t; }
    r.near_dmg = 300.0f - game.actors[a].health; r.far_dmg = 300.0f - game.actors[b].health; r.beyond_dmg = 300.0f - game.actors[c].health;
    r.left = live_projectiles(); r.id = p_explosion_id; r.z = p_explosion_pos[2];
    gameplay_set_skulls(0);
    return r;
}
static void skull_grenade(void) {
    skull_run_t plain = skull_run(0), skull = skull_run(GP_SKULL_GRENADE), both = skull_run(GP_SKULL_GRENADE | GP_SKULL_BOOM);
    CHECK(plain.live == 1 && skull.live == 0 && both.live == 0, "a skull grenade is no danger to the AI; a plain one is (%d %d %d)", plain.live, skull.live, both.live);
    CHECK(plain.boom_tick >= 44, "a plain frag still waits for its arming (tick %d)", plain.boom_tick);
    CHECK(skull.boom_tick >= 0 && skull.boom_tick <= 8 && both.boom_tick >= 0 && both.boom_tick <= 8, "a skull grenade goes off on first contact, the floor 0.8 wu down (ticks %d %d)", skull.boom_tick, both.boom_tick);
    CHECK(skull.left == 0 && both.left == 0, "and is gone");
    CHECK((skull.id & GP_EXPLOSION_SKULL) && (both.id & GP_EXPLOSION_SKULL) && !(plain.id & GP_EXPLOSION_SKULL), "the explosion event says skull (bit 16): %x %x %x", plain.id, skull.id, both.id);
    CHECK((skull.id & 0xFFFFu) == grenade_def_for_test(), "the definition index is still the frag's (%u)", skull.id & 0xFFFFu);
    CHECK(fabsf(skull.z - (-0.5f + 0.05f)) < 0.02f, "the blast sits 0.05 wu off the floor, the collision radius 0 (z %f)", skull.z);
    CHECK(skull.near_dmg > 85.0f && skull.near_dmg <= 90.01f, "0.75 of the frag's 120 at the core: about 90 (%f)", skull.near_dmg);
    CHECK(skull.far_dmg > 55.0f && skull.far_dmg < skull.near_dmg, "4 wu out, inside the doubled cutoff 5.0, past the doubled falloff 3.0: less than the core, more than nothing (%f)", skull.far_dmg);
    CHECK(skull.beyond_dmg == 0.0f && both.beyond_dmg == 0.0f, "6 wu out is past 5.0: with Boom too still 2x, never 4x (%f %f)", skull.beyond_dmg, both.beyond_dmg);
    CHECK(fabsf(both.near_dmg - skull.near_dmg) < 0.5f && fabsf(both.far_dmg - skull.far_dmg) < 0.5f, "Boom adds nothing on top of a skull grenade (%f %f / %f %f)", both.near_dmg, skull.near_dmg, both.far_dmg, skull.far_dmg);
    CHECK(plain.far_dmg == 0.0f, "the plain frag does not reach 4 wu (%f)", plain.far_dmg);
    /* the water: it explodes on the surface, not 0.6 wu under it */
    pfixture_t f = { .floor = 1, .floor_z = -0.9f };
    gameplay_world_t w = pworld(&f);
    gameplay_set_media(test_media);
    water_z = -0.3f;
    gameplay_init(&game, 1, 8);
    gameplay_set_skulls(GP_SKULL_GRENADE);
    game.player.grenades = 1;
    const float e[3] = { 0, 0, 0.3f }, d[3] = { 0.3f, 0, -1 };
    p_explosions = 0;
    CHECK(gameplay_throw_grenade(&game, e, d), "thrown at the water");
    pticks(20, &w);
    CHECK(p_explosions == 1 && fabsf(p_explosion_pos[2] - (water_z + 0.05f)) < 0.02f, "it goes off on the water plane, 0.05 wu above it (z %f)", p_explosion_pos[2]);
    gameplay_set_media(NULL);
    gameplay_set_skulls(0);
    /* the throw sets the bit, the next projectile in the slot does not inherit it, and a pool wipe clears it */
    gameplay_init(&game, 1, 9);
    gameplay_set_skulls(GP_SKULL_GRENADE);
    game.player.grenades = 1;
    CHECK(gameplay_throw_grenade(&game, e, d), "thrown, a skull grenade");
    gameplay_set_skulls(0);
    uint8_t live[GP_GREN_LIVE];
    int marked = 0;
    for (int i = 0; i < GP_MAX_PROJECTILES; i++) marked += gameplay_projectile_is_skull(&game, i);
    CHECK(marked == 1 && !gameplay_projectile_is_skull(&game, -1) && !gameplay_projectile_is_skull(&game, GP_MAX_PROJECTILES), "level.c's draw accessor sees exactly the one (%d)", marked);
    CHECK(gameplay_live_grenades(&game, live) == 0, "it stays a skull grenade after the skull is put down");
    gameplay_projectiles_delete_all(&game);
    game.player.grenades = 1;
    CHECK(gameplay_throw_grenade(&game, e, d) && gameplay_live_grenades(&game, live) == 1, "a wipe forgets it: the next throw in the same slot is plain");
    gameplay_set_skulls(GP_SKULL_GRENADE);
    gameplay_projectiles_delete_all(&game);
    game.player.grenades = 0; game.player.plasma_grenades = 1; game.player.grenade_type = 1;
    CHECK(gameplay_throw_grenade(&game, e, d) && gameplay_live_grenades(&game, live) == 1, "the plasma grenade is never a skull grenade, the AI still sees it");
    gameplay_projectiles_delete_all(&game);
    game.player.grenades = 1; game.player.plasma_grenades = 0; game.player.grenade_type = 0;
    CHECK(gameplay_throw_grenade(&game, e, d), "a skull grenade again");
    gameplay_set_skulls(0);
    gameplay_skull_grenades_clear();
    CHECK(gameplay_live_grenades(&game, live) == 1, "a revert (gameplay_skull_grenades_clear) turns the ones in flight into plain grenades");
}

static void grenade_power(void) {   /* units.c:11950-11963: a grenade thrown early (the throw left before its key frame) flies at power x the throw speed + (1 - power) x 0.6..1.4 wu/s */
    bind_weapon_tables();
    gameplay_init(&game, 1, 3);
    game.player.grenades = 2; game.player.plasma_grenades = 0;
    const float e[3] = { 0, 0, 1 }, d[3] = { 1, 0, 0 };
    CHECK(gameplay_throw_grenade_power(&game, e, d, 0.5f) && game.player.grenades == 1, "an early release uses the grenade");
    CHECK(gameplay_throw_grenade_power(&game, e, d, 1.0f) && game.player.grenades == 0, "a full one too");
    float slow = -1.0f, full = -1.0f;
    for (int i = 0; i < GP_MAX_PROJECTILES; i++) if (game.projectiles[i].active) { const float s = speed_of(&game.projectiles[i]); if (slow < 0.0f) slow = s; else full = s; }
    CHECK(slow > 0.5f * 10.0f / 30.0f + 0.5f * 0.02f - 1e-4f && slow < 0.5f * 10.0f / 30.0f + 0.5f * 0.046666667f + 1e-4f, "half power: %f", slow);
    CHECK(fabsf(full - 10.0f / 30.0f) < 1e-4f, "full power is gameplay_throw_grenade's 10 wu/s: %f", full);
}

static void projectiles_a10(void) {
    bind_weapon_tables();
    pfixture_t f = { .floor = 1, .floor_z = -0.5f };
    gameplay_world_t w = pworld(&f);
    /* frag grenade: thrown at the cyborg's 10 wu/s, bounces, rests, goes off 0.5 s after (arming 1.5 s from the throw) */
    gameplay_init(&game, 1, 3);
    game.player.grenades = 2; game.player.plasma_grenades = 1;
    CHECK(gameplay_throw_grenade(&game, eye, direction) && game.player.grenades == 1, "frag thrown");
    const gameplay_projectile_t *g0 = &game.projectiles[0];
    CHECK(g0->active && fabsf(speed_of(g0) - 10.0f / 30.0f) < 1e-4f && g0->owner == -1, "thrown at 10 wu/s, owned by the player (%f)", speed_of(g0));
    float feet_enemy[3] = { 1.0f, 0, -0.5f };
    int hunter = gameplay_spawn(&game, 9, 1, 1, GP_HUNTER, GP_COVENANT, feet_enemy, 0);
    game.actors[hunter].cooldown = 1000;
    int armed_tick = -1, rest_tick = -1, boom_tick = -1;
    p_explosions = 0;
    for (int t = 0; t < 140 && boom_tick < 0; t++) {
        pticks(1, &w);
        if (rest_tick < 0 && (game.projectiles[0].flags & GP_PF_AT_REST)) rest_tick = t;
        if (armed_tick < 0 && game.projectiles[0].arming >= 1.0f) armed_tick = t;
        if (p_explosions) boom_tick = t;
    }
    CHECK(boom_tick > 0 && p_cutoff == 2.5f, "the frag explodes (tick %d, cutoff %f)", boom_tick, p_cutoff);
    CHECK(p_blast_dir[2] < -0.99f, "a frag at rest on the floor: its scorch probe points down into it (%f %f %f)", p_blast_dir[0], p_blast_dir[1], p_blast_dir[2]);
    CHECK(boom_tick >= 44, "not before it is armed (tick %d)", boom_tick);
    CHECK(game.actors[hunter].health < 300.0f || game.actors[hunter].shield < 100.0f, "and hurts what is near");
    CHECK(live_projectiles() == 0, "the grenade is gone");
    CHECK(gameplay_switch_grenade(&game) && game.player.grenade_type == 1, "switch to plasma grenades");
    CHECK(gameplay_throw_grenade(&game, eye, direction) && game.player.plasma_grenades == 0 && game.player.grenade_type == 0,
          "thrown plasma, then back to frags since the plasma ran out");

    /* explosion damage: 120 inside 1.5 wu, falling to 80 at the cutoff 2.5, nothing past it */
    gameplay_init(&game, 1, 4);
    float near_feet[3] = { 1.0f, 0, 0 }, mid_feet[3] = { 0, 1.8f, 0 }, far_feet[3] = { 0, -3.0f, 0 };
    int a = gameplay_spawn(&game, 20, 1, 1, GP_HUNTER, GP_COVENANT, near_feet, 0);
    int b = gameplay_spawn(&game, 21, 1, 1, GP_HUNTER, GP_COVENANT, mid_feet, 0);
    int c = gameplay_spawn(&game, 22, 1, 1, GP_HUNTER, GP_COVENANT, far_feet, 0);
    game.actors[a].cooldown = game.actors[b].cooldown = game.actors[c].cooldown = 1000;
    float blast[3] = { 0, 0, 0.3f }, down[3] = { 0, 0, -1 };
    int slot = gameplay_fire_projectile(&game, grenade_def_for_test(), blast, down, -1, GP_TARGET_NONE);
    CHECK(slot >= 0, "grenade spawned");
    game.projectiles[slot].vel[0] = game.projectiles[slot].vel[1] = game.projectiles[slot].vel[2] = 0;
    game.projectiles[slot].flags |= GP_PF_AT_REST | GP_PF_STOPPED;
    game.projectiles[slot].arming = 1.0f; game.projectiles[slot].timer = 0.999f;
    pfixture_t open = {0}; gameplay_world_t ow = pworld(&open);
    pticks(1, &ow);
    float da = 300.0f - game.actors[a].health, db = 300.0f - game.actors[b].health;
    CHECK(da > 100.0f && da <= 120.01f, "frag at 1 wu: about 120 (%f)", da);
    CHECK(db > 80.0f && db < 120.0f, "frag at 1.8 wu: between 80 and 120 (%f)", db);
    CHECK(game.actors[c].health == 300.0f, "nothing past the cutoff");
}

/* #390 (issue, v0.82 b2): a grenade blast hurts an enemy but the enemy does not acknowledge the player (target -2): it flinches, walks back to its spot and ignores the player.
 * OpenCE: the blast is damage from the player's unit, so actor_handle_damage -> actor_stimulus_damage (OpenCE ai/actor_stimulus.c:616) acknowledges the attacker at once.
 * The port's bullet, projectile and melee hits set target -1 (gameplay.c, owner -1); the blast did not. The player stands at the origin (gameplay_update's player), the blast 100 wu off:
 * out of sight reach (18 wu), so only the hit can acknowledge it. */
static void grenade_blast_ack(void) {
    bind_weapon_tables();
    pfixture_t open = {0};
    gameplay_world_t ow = pworld(&open);
    gameplay_init(&game, 1, 6);
    game.player.grenades = 1;
    const float blast_at[3] = { 100.0f, 0.0f, 0.3f }, feet[3] = { 101.0f, 0.0f, 0.0f }, down[3] = { 0.0f, 0.0f, -1.0f };
    int hunter = gameplay_spawn(&game, 30, 1, 1, GP_HUNTER, GP_COVENANT, feet, 0);
    game.actors[hunter].cooldown = 1000;
    game.actors[hunter].target = -2; game.actors[hunter].last_seen = 0.0f;
    int slot = gameplay_fire_projectile(&game, grenade_def_for_test(), blast_at, down, -1, GP_TARGET_NONE);
    CHECK(slot >= 0, "grenade spawned");
    game.projectiles[slot].vel[0] = game.projectiles[slot].vel[1] = game.projectiles[slot].vel[2] = 0;
    game.projectiles[slot].flags |= GP_PF_AT_REST | GP_PF_STOPPED;
    game.projectiles[slot].arming = 1.0f; game.projectiles[slot].timer = 0.999f;
    pticks(1, &ow);
    CHECK(game.actors[hunter].health < 300.0f, "the blast hurt the hunter (%f)", game.actors[hunter].health);
    CHECK(game.actors[hunter].target == -1 && game.actors[hunter].last_seen > 0.0f,
          "a hurt enemy acknowledges the player that threw the grenade (target %d, last_seen %f)", game.actors[hunter].target, game.actors[hunter].last_seen);
}
/* #385: the grenade is in the hand from the wind-up to the release (gameplay_actor_grenade_in_hand, the level holds its card at the left hand). */
static void grenade_in_hand_query(void) {
    gameplay_init(&game, 1, 7);
    float feet[3] = { 5.0f, 0.0f, 0.0f };
    int a = gameplay_spawn(&game, 41, 1, 1, GP_HUNTER, GP_COVENANT, feet, 0);
    int type = -1;
    CHECK(a >= 0, "spawned");
    CHECK(!gameplay_actor_grenade_in_hand(&game, a, &type), "no wind-up, no grenade in hand");
    game.gren[a].wind = 3; game.actors[a].grenade_type = 1;
    CHECK(gameplay_actor_grenade_in_hand(&game, a, &type) && type == 1, "the wind-up holds a plasma grenade in the hand (type %d)", type);
    const int st = game.actors[a].state;
    game.actors[a].state = GP_DEAD;
    CHECK(!gameplay_actor_grenade_in_hand(&game, a, &type), "a dead actor holds nothing");
    game.actors[a].state = st;
    game.gren[a].wind = 0;
    CHECK(!gameplay_actor_grenade_in_hand(&game, a, &type), "released: the grenade is the projectile now");
    game.gren[a].wind = 2; game.actors[a].grenade_type = GP_GRENADE_TYPES;
    CHECK(!gameplay_actor_grenade_in_hand(&game, a, &type), "no equipment type, no card");
    CHECK(!gameplay_actor_grenade_in_hand(&game, -1, &type) && !gameplay_actor_grenade_in_hand(&game, GP_MAX_ACTORS, &type), "a slot out of range is nothing");
}

/* #385 v2: a throw leaves the hand (the hand point, not the old 0.75 height), and a unit killed mid wind-up lets go of its grenade at once. */
static void grenade_hand_release(void) {
    bind_weapon_tables();
    pfixture_t open = {0};
    gameplay_world_t ow = pworld(&open);
    gameplay_init(&game, 1, 8);
    float feet[3] = { 100.0f, 0.0f, 0.0f };
    int h = gameplay_spawn(&game, 42, 1, 1, GP_HUNTER, GP_COVENANT, feet, 0);
    CHECK(h >= 0, "spawned");
    game.actors[h].cooldown = 1000; game.actors[h].grenade_type = 0;
    const float hand[3] = { 100.5f, 0.0f, 2.2f };
    const float fallback_z = feet[2] + game.actors[h].height * 0.75f;
    game.gren[h].wind = 1; game.gren[h].aim[0] = 0.0f; game.gren[h].aim[1] = 0.0f; game.gren[h].aim[2] = 0.0001f;
    gameplay_set_actor_grenade_hand(&game, h, hand);
    pticks(1, &ow);
    int found = -1;
    for (int i = 0; i < GP_MAX_PROJECTILES; i++) if (game.projectiles[i].active) found = i;
    CHECK(found >= 0 && game.gren[h].wind == 0, "the release made a grenade and ended the wind-up");
    if (found >= 0) {
        const float *p = game.projectiles[found].pos;
        const float dh = sqrtf((p[0]-hand[0])*(p[0]-hand[0]) + (p[1]-hand[1])*(p[1]-hand[1]) + (p[2]-hand[2])*(p[2]-hand[2]));
        const float df = sqrtf((p[0]-feet[0])*(p[0]-feet[0]) + (p[1]-feet[1])*(p[1]-feet[1]) + (p[2]-fallback_z)*(p[2]-fallback_z));
        CHECK(dh < 0.2f && dh < df, "the flying grenade starts at the hand, not at 0.75 height (to hand %f, to old point %f)", dh, df);
    }
    gameplay_init(&game, 1, 9);
    float feet2[3] = { 100.0f, 0.0f, 0.0f };
    int k = gameplay_spawn(&game, 43, 1, 1, GP_HUNTER, GP_COVENANT, feet2, 0);
    game.actors[k].cooldown = 1000; game.actors[k].grenade_type = 0;
    game.gren[k].wind = 9; game.gren[k].aim[0] = 0.0f; game.gren[k].aim[1] = 0.0f; game.gren[k].aim[2] = 0.0001f;
    gameplay_set_actor_grenade_hand(&game, k, hand);
    game.actors[k].state = GP_DEAD;
    pticks(1, &ow);
    CHECK(game.gren[k].wind == 0 && live_projectiles() == 1, "killed mid wind-up: the grenade leaves the hand at once, nothing hangs (%d live)", live_projectiles());
}

static void projectiles_bolts(void) {
    pfixture_t f = {0};
    gameplay_world_t w = pworld(&f);
    /* plasma rifle bolt: slows from 1.667 to 0.833 and disappears there; it never lasts more than about 50 world units */
    gameplay_init(&game, 1, 5);
    unsigned bolt = def_of(WPN_PLASMA_RIFLE, 0);
    int slot = gameplay_fire_projectile(&game, bolt, eye, direction, -1, GP_TARGET_NONE);
    CHECK(slot >= 0 && fabsf(speed_of(&game.projectiles[slot]) - 1.6666f) < 0.01f, "bolt at its initial velocity");
    int life = 0;
    while (game.projectiles[slot].active && life < 400) { pticks(1, &w); life++; }
    CHECK(!game.projectiles[slot].active && life > 20 && life < 120, "the bolt retires after %d ticks", life);
    /* an elite's shield takes the plasma bolt's damage (16..20) */
    gameplay_init(&game, 1, 6);
    float elite_feet[3] = { 8, 0, 0 };
    int e = gameplay_spawn(&game, 30, 1, 1, GP_ELITE, GP_COVENANT, elite_feet, 0);
    game.actors[e].cooldown = 1000;
    float chest[3] = { 0, 0, 0.3f };
    gameplay_fire_projectile(&game, bolt, chest, direction, -1, GP_TARGET_NONE);
    pticks(20, &w);
    float lost = 70.0f - game.actors[e].shield;
    CHECK(lost >= 10.0f && lost <= 14.1f, "the rifle bolt hits for 12..14, less where it has slowed (%f)", lost);   /* (1 - s) x 10 + roll x s */
    CHECK(live_projectiles() == 0, "and disappears on the elite (plasma bolts vanish)");
    /* trace budget: more projectiles than traces per tick: all still move, some a tick late, none without a trace */
    gameplay_init(&game, 1, 7);
    for (int i = 0; i < 24; i++) gameplay_fire_projectile(&game, bolt, eye, direction, -1, GP_TARGET_NONE);
    f.traces = 0;
    pticks(1, &w);
    CHECK(f.traces <= GP_PROJ_TRACE_BUDGET + 1, "at most %d traces in a tick (%d)", GP_PROJ_TRACE_BUDGET, f.traces);
    int deferred = 0;
    unsigned waited = 0;
    for (int i = 0; i < 24; i++) if (game.projectiles[i].deferred) { deferred++; waited |= 1u << i; }
    CHECK(deferred == 24 - GP_PROJ_TRACE_BUDGET, "%d projectiles wait (%d)", 24 - GP_PROJ_TRACE_BUDGET, deferred);
    pticks(1, &w);
    int starved = 0;
    for (int i = 0; i < 24; i++) starved += (waited >> i & 1u) && game.projectiles[i].deferred;
    CHECK(starved == 0, "the ones that waited go first next tick: none waits twice (%d)", starved);
    /* a full pool drops the oldest actor shot, never a player's */
    gameplay_init(&game, 1, 8);
    int ai = gameplay_spawn(&game, 31, 1, 1, GP_ELITE, GP_COVENANT, elite_feet, 0);
    for (int i = 0; i < GP_MAX_PROJECTILES; i++) gameplay_fire_projectile(&game, bolt, eye, direction, i < 8 ? -1 : ai, GP_TARGET_NONE);
    uint32_t oldest_ai = game.projectiles[8].serial;
    int extra = gameplay_fire_projectile(&game, bolt, eye, direction, -1, GP_TARGET_NONE);
    CHECK(extra == 8 && game.projectiles[8].serial > oldest_ai, "the oldest actor shot makes room (slot %d)", extra);
    for (int i = 0; i < GP_MAX_PROJECTILES; i++) game.projectiles[i].owner = -1;
    CHECK(gameplay_fire_projectile(&game, bolt, eye, direction, -1, GP_TARGET_NONE) == -1, "with only player shots the pool is full");
}

/* 53 VF2b: the sound of a projectile or hitscan impact is the material response's effect sound (projectiles.c :1731-1745): the row of the struck surface's material when the world
 * reports one (trace_m), the stone row otherwise; the response's behaviour row stays the stone row. */
static unsigned p_surface;
static float p_trace_m(void *user, const float a[3], const float b[3], float radius, unsigned *material, int *device) {
    pfixture_t *f = user;
    float n[3];
    const float fraction = plane_trace(f, a, b, n);
    (void)radius;
    *material = fraction < 1.0f ? p_surface : 255u;
    *device = -1;
    return fraction;
}
static uint32_t row_sound(unsigned def, unsigned material, int potential) {
    const wpn_projectile_def_t *defs; const wpn_response_t *resp; unsigned nd, nr;
    weapon_projectile_tables(&defs, &nd, &resp, &nr);
    const wpn_response_t *r = &resp[defs[def].response_index[material]];
    return potential ? r->potential_sound : r->default_sound;
}
static void impact_sounds(void) {
    bind_weapon_tables();
    pfixture_t f = { .wall = 1, .wall_x = 6.0f };
    gameplay_world_t w = pworld(&f);
    const unsigned pistol = def_of(WPN_PISTOL, 0), bolt = def_of(WPN_PLASMA_RIFLE, 0);
    const float muzzle[3] = { 0, 0, 0.15f };
    gameplay_shot_t shot;
    /* hitscan on a wall, the world has no material trace: the stone row (GP_MAT_STONE 2) */
    gameplay_init(&game, 1, 21);
    p_sound_count = 0;
    gameplay_hitscan_def(&game, pistol, muzzle, direction, -1, &w, &shot);
    const uint32_t stone = row_sound(pistol, 2, 0);
    CHECK(shot.hit_world, "the pistol round meets the wall");
    CHECK(stone == WPN_NONE ? p_sound_count == 0 : (p_sound_count == 1 && p_sounds[0] == stone), "a hitscan hit plays the stone row's sound (%u, %d sounds)", (unsigned)stone, p_sound_count);
    /* with a material trace, the struck surface's own row: dirt (0) */
    w.trace_m = p_trace_m;
    p_surface = 0;
    p_sound_count = 0;
    gameplay_hitscan_def(&game, pistol, muzzle, direction, -1, &w, &shot);
    const uint32_t dirt = row_sound(pistol, 0, 0);
    CHECK(dirt == WPN_NONE ? p_sound_count == 0 : (p_sound_count == 1 && p_sounds[0] == dirt), "on dirt the dirt row's sound plays (%u, %d sounds)", (unsigned)dirt, p_sound_count);
    if (dirt != WPN_NONE && stone != WPN_NONE) CHECK(dirt != stone, "dirt and stone sound different");
    /* an unknown material (255, a miss) falls back to the stone row */
    p_surface = 255;
    p_sound_count = 0;
    gameplay_hitscan_def(&game, pistol, muzzle, direction, -1, &w, &shot);
    CHECK(stone == WPN_NONE ? p_sound_count == 0 : (p_sound_count == 1 && p_sounds[0] == stone), "an unknown surface material uses the stone row");
    /* a plasma bolt flown into the wall: the response's effect sound at the hit, once, and the projectile still ends as before */
    w.trace_m = NULL;
    gameplay_init(&game, 1, 22);
    p_sound_count = 0;
    gameplay_fire_projectile(&game, bolt, muzzle, direction, -1, GP_TARGET_NONE);
    pticks(40, &w);
    const uint32_t bolt_stone = row_sound(bolt, 2, 0), bolt_potential = row_sound(bolt, 2, 1);
    int expected = (bolt_stone != WPN_NONE && p_heard(bolt_stone)) || (bolt_potential != WPN_NONE && p_heard(bolt_potential));
    CHECK((bolt_stone == WPN_NONE && bolt_potential == WPN_NONE) ? p_sound_count == 0 : expected, "the bolt's impact plays the response's sound (%d sounds)", p_sound_count);
    CHECK(live_projectiles() == 0, "and the bolt is gone");
    /* a shot into the open: no hit, no sound */
    f.wall_x = 1000.0f;
    gameplay_init(&game, 1, 23);
    p_sound_count = 0;
    gameplay_hitscan_def(&game, pistol, muzzle, direction, -1, &w, &shot);
    CHECK(!shot.hit_world && p_sound_count == 0, "a miss makes no impact sound");
    printf("  impact sound rows: pistol stone %u dirt %u, plasma rifle bolt stone %u / potential %u (%u = none)\n", (unsigned)stone, (unsigned)dirt, (unsigned)bolt_stone, (unsigned)bolt_potential, (unsigned)WPN_NONE);
}

/* GP_EVENT_BODY_IMPACT from collide() (a projectile, not a ray): a plasma bolt into a grunt sends its impact once, with the bolt's definition, the grunt's
 * material (11), the travel direction along the shot and a normal that faces the shooter (gameplay.c collide -> emit_body_impact; projectiles.c:1751-1783). */
static void body_impact_projectile(void) {
    bind_weapon_tables();
    pfixture_t f = { 0 };
    gameplay_world_t w = pworld(&f);
    gameplay_init(&game, 1, 31);
    const unsigned bolt = def_of(WPN_PLASMA_RIFLE, 0);
    int a = gameplay_spawn(&game, 42, 1, 1, GP_GRUNT, GP_COVENANT, enemy, 0);
    game.actors[a].cooldown = 1000;
    game.actors[a].health = 1000.0f;
    const float muzzle[3] = { 0, 0, 0.15f };
    p_body_count = 0;
    gameplay_fire_projectile(&game, bolt, muzzle, direction, -1, GP_TARGET_NONE);
    pticks(40, &w);
    CHECK(p_body_count == 1, "a plasma bolt into a grunt sends one body impact (%d events)", p_body_count);
    CHECK((p_body_id & 8191u) == bolt && (p_body_id >> 14 & 63u) == 11u, "the body impact names the bolt and the grunt material (id 0x%x)", (unsigned)p_body_id);
    CHECK(p_body_dir[0] > 0.99f, "the travel direction is along the shot (%f %f %f)", p_body_dir[0], p_body_dir[1], p_body_dir[2]);
    float n[3];
    gameplay_impact_normal(p_body_id, n);
    CHECK(n[0] < -0.5f, "the normal faces the shooter (%f)", n[0]);
    /* a frag grenade into the grunt sends the same event: no grenade exception (projectiles.c:1751-1783 runs for every projectile) */
    gameplay_init(&game, 1, 32);
    game.player.grenades = 2;
    a = gameplay_spawn(&game, 43, 1, 1, GP_GRUNT, GP_COVENANT, enemy, 0);
    game.actors[a].cooldown = 1000;
    game.actors[a].health = 1000.0f;
    p_body_count = 0;
    CHECK(gameplay_throw_grenade(&game, eye, direction), "a frag is thrown at the grunt");
    pticks(60, &w);
    CHECK(p_body_count >= 1 && (p_body_id & 8191u) == grenade_def_for_test() && (p_body_id >> 14 & 63u) == 11u,
          "the grenade's hit on the grunt sends its body impact (%d events, last id 0x%x)", p_body_count, (unsigned)p_body_id);   /* the grenade bounces off the grunt and hits again: one event per collision */
}

static void hitscan_defs(void) {
    pfixture_t f = {0};
    gameplay_world_t w = pworld(&f);
    gameplay_init(&game, 1, 9);
    float g1[3] = { 3, 0, 0 }, g2[3] = { 5, 0, 0 };
    int a = gameplay_spawn(&game, 40, 1, 1, GP_GRUNT, GP_COVENANT, g1, 0);
    int b = gameplay_spawn(&game, 41, 1, 1, GP_GRUNT, GP_COVENANT, g2, 0);
    game.actors[a].cooldown = game.actors[b].cooldown = 1000;
    game.actors[a].health = game.actors[b].health = 1000.0f;
    float muzzle[3] = { 0, 0, 0.15f };
    gameplay_shot_t shot;
    p_body_count = 0;
    int hit = gameplay_hitscan_def(&game, def_of(WPN_PISTOL, 0), muzzle, direction, -1, &w, &shot);
    CHECK(hit == a && shot.bodies == 1 && game.actors[a].health == 975.0f && game.actors[b].health == 1000.0f, "a pistol round stops at the first grunt");
    {   /* the blood: GP_EVENT_BODY_IMPACT with the pistol round, the grunt material (11), default effect, the travel direction (projectiles.c:1581-1616) */
        CHECK(p_body_count == 1 && (p_body_id & 8191u) == def_of(WPN_PISTOL, 0) && !(p_body_id >> 13 & 1u) && (p_body_id >> 14 & 63u) == 11u && p_body_dir[0] > 0.99f,
              "a body hit sends its impact effect (%d events, id 0x%x)", p_body_count, (unsigned)p_body_id);
        {   /* the encoded normal decodes to the hit's own normal (the real encoder, emit_body_impact -> gameplay_impact_normal) */
            float got[3];
            gameplay_impact_normal(p_body_id, got);
            CHECK(got[0] * shot.normal[0] + got[1] * shot.normal[1] + got[2] * shot.normal[2] > 0.99f && shot.normal[0] < -0.5f,
                  "the impact's normal decodes to the hit's normal (%f %f %f vs %f %f %f)", got[0], got[1], got[2], shot.normal[0], shot.normal[1], shot.normal[2]);
        }
    }
    hit = gameplay_hitscan_def(&game, def_of(WPN_RIFLE, 0), muzzle, direction, -1, &w, &shot);
    CHECK(hit == a && shot.bodies == 2 && game.actors[a].health == 965.0f && game.actors[b].health == 990.0f,
          "an assault rifle round goes through flesh (%f %f)", game.actors[a].health, game.actors[b].health);
    f.wall = 1; f.wall_x = 10.0f;
    hit = gameplay_hitscan_def(&game, def_of(WPN_RIFLE, 0), muzzle, direction, -1, &w, &shot);
    CHECK(shot.bodies == 2 && shot.hit_world && fabsf(shot.point[0] - 10.0f) < 0.01f, "after the grunts it ends in the wall");
    float other[3] = { 0, 1, 0.15f };
    hit = gameplay_hitscan_def(&game, def_of(WPN_PISTOL, 0), other, direction, -1, &w, &shot);
    CHECK(hit == -1 && shot.hit_world && fabsf(shot.point[0] - 10.0f) < 0.01f && shot.normal[0] < -0.9f, "a miss ends on the wall with its normal");
    /* range: the bullet's maximum range is 40 */
    f.wall_x = 100.0f;
    hit = gameplay_hitscan_def(&game, def_of(WPN_PISTOL, 0), other, direction, -1, &w, &shot);
    CHECK(hit == -1 && !shot.hit_world, "out of range");
}

/* W8: an actor with a projectile weapon shoots into the pool, at most three at a time, and the bolts hurt the player */
static void ai_projectiles(void) {
    gameplay_init(&game, 1, 13);
    float where[3] = { 6, 0, 0 };
    int a = gameplay_spawn(&game, 70, 1, 1, GP_GRUNT, GP_COVENANT, where, 3.14159f);
    game.actors[a].ai_trigger = weapon_def(WPN_PLASMA_PISTOL)->first_trigger;
    game.actors[a].weapon = WPN_PLASMA_PISTOL;
    game.actors[a].cooldown = 0;
    pfixture_t f = {0};
    gameplay_world_t w = pworld(&f);
    int seen = 0, most = 0;
    for (int t = 0; t < 400; t++) {
        pticks(1, &w);
        int n = 0;
        for (int i = 0; i < GP_MAX_PROJECTILES; i++) n += game.projectiles[i].active && game.projectiles[i].owner == a;
        if (n > most) most = n;
        seen |= n > 0;
    }
    CHECK(seen, "the grunt fires plasma bolts");
    CHECK(most >= 1 && most <= GP_AI_MAX_IN_FLIGHT, "never more than %d of its own in the air (%d)", GP_AI_MAX_IN_FLIGHT, most);
    CHECK(game.player.shield < 100.0f || game.player.health < 100.0f, "and they hurt the player (shield %f health %f)", game.player.shield, game.player.health);
    CHECK(game.actors[a].health == 45.0f, "an actor does not hurt itself");
}

static void projectiles_c40(void) {
    bind_weapon_tables();
    pfixture_t f = { .wall = 1, .wall_x = 6.0f };
    gameplay_world_t w = pworld(&f);
    /* rocket: area damage 300..330 inside 0.5 wu, 80 at the 2.0 wu cutoff, none beyond; the owner is not spared (flags 32) */
    gameplay_init(&game, 1, 10);
    float p1[3] = { 5.4f, 0.0f, 0 }, p2[3] = { 5.4f, 1.2f, 0 }, p3[3] = { 5.4f, -2.5f, 0 };
    int a = gameplay_spawn(&game, 50, 1, 1, GP_HUNTER, GP_COVENANT, p1, 0);
    int b = gameplay_spawn(&game, 51, 1, 1, GP_HUNTER, GP_COVENANT, p2, 0);
    int c = gameplay_spawn(&game, 52, 1, 1, GP_HUNTER, GP_COVENANT, p3, 0);
    game.actors[a].health = game.actors[b].health = game.actors[c].health = 1000.0f;
    game.actors[a].cooldown = game.actors[b].cooldown = game.actors[c].cooldown = 1000;
    float muzzle[3] = { 0, 0, 0.3f };
    p_explosions = 0;
    int slot = gameplay_fire_projectile(&game, def_of(WPN_ROCKET, 0), muzzle, direction, -1, GP_TARGET_NONE);
    CHECK(slot >= 0, "rocket fired");
    pticks(30, &w);
    CHECK(p_explosions == 1 && fabsf(p_cutoff - 2.0f) < 1e-4f && live_projectiles() == 0, "the rocket explodes on the wall (%d, %f)", p_explosions, p_cutoff);
    CHECK(p_blast_dir[2] < -0.99f, "the rocket struck the hunter beside the wall: no struck surface, the probe points down (%f)", p_blast_dir[2]);
    float dmg_a = 1000.0f - game.actors[a].health, dmg_b = 1000.0f - game.actors[b].health, dmg_c = 1000.0f - game.actors[c].health;
    CHECK(dmg_a > 250.0f, "a rocket at the wall hurts a hunter beside it (%f)", dmg_a);
    CHECK(dmg_b > 80.0f && dmg_b < dmg_a, "less farther off (%f)", dmg_b);
    CHECK(dmg_c == 0.0f, "nothing at 2.5 wu (%f)", dmg_c);
    {   /* a rocket on the wall 1.5 wu up (a door face high above the floor): the blast carries the direction into the wall it struck, not down */
        gameplay_init(&game, 1, 12);
        p_explosions = 0; p_blast_dir[0] = p_blast_dir[1] = p_blast_dir[2] = 0.0f;
        float high[3] = { 4.0f, 0.0f, 1.5f };
        CHECK(gameplay_fire_projectile(&game, def_of(WPN_ROCKET, 0), high, direction, -1, GP_TARGET_NONE) >= 0, "rocket fired");
        pticks(30, &w);
        CHECK(p_explosions == 1 && p_blast_dir[0] > 0.99f && fabsf(p_blast_dir[2]) < 0.01f, "a rocket on a wall: the blast carries the direction into it (%d, %f %f %f)",
              p_explosions, p_blast_dir[0], p_blast_dir[1], p_blast_dir[2]);
    }
    {   /* a plasma grenade thrown at the wall bounces off it (the stone response) and comes to rest on the floor: the last surface struck, down */
        pfixture_t room = { .floor = 1, .wall = 1, .floor_z = 0.0f, .wall_x = 6.0f };
        gameplay_world_t rw = pworld(&room);
        gameplay_init(&game, 1, 12);
        p_explosions = 0; p_blast_dir[0] = p_blast_dir[1] = p_blast_dir[2] = 0.0f;
        float side[3] = { 5.0f, 0.0f, 1.5f };
        const int pg = gameplay_fire_projectile(&game, weapon_grenade(1)->projectile_def, side, direction, -1, GP_TARGET_NONE);
        if (pg >= 0) game.projectiles[pg].vel[0] = 10.0f / 30.0f;   /* a throw's 10 wu/s (the definition's own speed is the thrower's) */
        int bounced = 0;
        for (int t = 0; t < 300 && !p_explosions; t++) {
            pticks(1, &rw);
            if (pg >= 0 && game.projectiles[pg].active && game.projectiles[pg].vel[0] < 0.0f) bounced = 1;
        }
        CHECK(pg >= 0 && bounced && p_explosions == 1 && p_blast_dir[2] < -0.99f, "a grenade off the wall at rest on the floor: the probe points down (bounced %d, %d, %f %f %f)",
              bounced, p_explosions, p_blast_dir[0], p_blast_dir[1], p_blast_dir[2]);
        /* stuck on the side of the wall (a door panel; collide's attach response on the world): the blast carries the direction into it, not down */
        gameplay_init(&game, 1, 12);
        p_explosions = 0; p_blast_dir[0] = p_blast_dir[1] = p_blast_dir[2] = 0.0f;
        const int sg = gameplay_fire_projectile(&game, grenade_def_for_test(), side, direction, -1, GP_TARGET_NONE);
        CHECK(sg >= 0, "grenade spawned");
        gameplay_projectile_t *sp = &game.projectiles[sg];
        sp->vel[0] = sp->vel[1] = sp->vel[2] = 0.0f;
        sp->flags |= GP_PF_ATTACHED | GP_PF_AT_REST | GP_PF_STOPPED; sp->attached = GP_TARGET_NONE;
        sp->into[0] = 1.0f; sp->into[1] = 0.0f; sp->into[2] = 0.0f;
        sp->arming = 1.0f; sp->timer = 0.999f;
        pfixture_t none = {0}; gameplay_world_t nw = pworld(&none);
        pticks(2, &nw);
        CHECK(p_explosions == 1 && p_blast_dir[0] > 0.99f && fabsf(p_blast_dir[2]) < 0.01f, "stuck on a wall: the blast carries the direction into it (%d, %f %f %f)",
              p_explosions, p_blast_dir[0], p_blast_dir[1], p_blast_dir[2]);
    }
    /* needler: needles stick in a hunter and the seventh makes one super explosion */
    gameplay_init(&game, 1, 11);
    float hp[3] = { 3, 0, 0 };
    int h = gameplay_spawn(&game, 60, 1, 1, GP_HUNTER, GP_COVENANT, hp, 0);
    game.actors[h].health = 1000.0f; game.actors[h].cooldown = 1000;
    pfixture_t open = {0}; gameplay_world_t ow = pworld(&open);
    unsigned needle = def_of(WPN_NEEDLER, 0);
    for (int i = 0; i < 7; i++) {
        float origin[3] = { 0, 0, 0.3f };
        gameplay_fire_projectile(&game, needle, origin, direction, -1, h);
    }
    pticks(30, &ow);
    int attached = 0;
    for (int i = 0; i < GP_MAX_PROJECTILES; i++) attached += game.projectiles[i].active && (game.projectiles[i].flags & GP_PF_ATTACHED) && game.projectiles[i].attached == h;
    CHECK(attached == 7, "seven needles are stuck in the hunter (%d)", attached);
    p_explosions = 0; p_sound_count = 0;
    pticks(60, &ow);
    CHECK(p_explosions >= 1 && fabsf(p_cutoff - 1.0f) < 1e-4f, "the super combine explosion has the needle's 1.0 wu radius (%d, %f)", p_explosions, p_cutoff);
    CHECK(p_blast_dir[2] < -0.99f, "stuck in a unit: no struck surface, the probe points down (%f)", p_blast_dir[2]);
    {   /* weapons.bin v6: the super detonation effect's sound replaces the detonation's (projectiles.c:1413 effect_definition_index) */
        const wpn_projectile_def_t *nd = weapon_projectile(needle);
        uint32_t super = wpn_projectile_super_sound(nd);
        CHECK(super != WPN_NONE && p_heard(super), "the needles' super detonation sound plays (%u)", (unsigned)super);
    }
    CHECK(1000.0f - game.actors[h].health >= 60.0f + 10.0f, "60 for the explosion and 10 per needle (%f)", 1000.0f - game.actors[h].health);
    CHECK(live_projectiles() == 0, "every needle is gone");
    /* the charged bolt homes: it bends toward its target (guided 0.506 rad/s) */
    gameplay_init(&game, 1, 12);
    float tg[3] = { 6, 3, 0 };
    int t = gameplay_spawn(&game, 61, 1, 1, GP_HUNTER, GP_COVENANT, tg, 0);
    game.actors[t].cooldown = 1000;
    float o[3] = { 0, 0, 0.3f };
    int s = gameplay_fire_projectile(&game, def_of(WPN_PLASMA_PISTOL, 1), o, direction, -1, t);
    CHECK(s >= 0, "charged bolt");
    pticks(10, &ow);
    CHECK(game.projectiles[s].active && game.projectiles[s].vel[1] > 0.005f, "it turned toward the target (vy %f)", game.projectiles[s].vel[1]);
}

/* ---- M4: the hit context, death and ping record, dying duration, animator state (docs/archive/feature/WEAPON_AUDIT.md M4) ---- */
typedef struct { int dead, pings, slot; unsigned kind_at_death, kind_at_ping; float ping_to[3]; } dfixture_t;

static void d_event(void *user, unsigned kind, uint32_t id, const float pos[3], const float to[3]) {
    dfixture_t *f = user;
    (void)id; (void)pos;
    if (kind == GP_EVENT_ACTOR_DEAD) { f->dead++; if (f->slot >= 0) f->kind_at_death = game.actors[f->slot].death_kind; }
    if (kind == GP_EVENT_ACTOR_PING) {
        f->pings++; memcpy(f->ping_to, to, sizeof(f->ping_to));
        if (f->slot >= 0) f->kind_at_ping = game.actors[f->slot].ping_kind;
    }
}
static gameplay_world_t dworld(dfixture_t *f) {
    gameplay_world_t w = { NULL, NULL, d_event, f, NULL, NULL, NULL, NULL };
    return w;
}
static int near3(const float v[3], float x, float y, float z, float e) {
    return fabsf(v[0] - x) < e && fabsf(v[1] - y) < e && fabsf(v[2] - z) < e;
}
/* a covenant actor of `kind` at (3,0,0) facing +x with its shots held back (cooldown), the player unhurtable */
static int death_actor(unsigned kind, dfixture_t *f) {
    gameplay_init(&game, 1, 31);
    game.player.invulnerable = 1;
    memset(f, 0, sizeof(*f));
    int s = gameplay_spawn(&game, 1, 1, 1, kind, GP_COVENANT, enemy, 0);
    game.actors[s].cooldown = 1000;
    f->slot = s;
    return s;
}
static void shoot(int s, float damage, unsigned hit_flags, const gameplay_world_t *w) {
    gameplay_hit_t h = { .dir = {1, 0, 0}, .point = {2.8f, 0, 0.35f}, .part = GP_PART_CHEST, .kind = GP_HIT_BULLET,
                         .flags = (uint8_t)hit_flags, .source = -1 };
    gameplay_damage_actor_ex(&game, s, damage, &h, w);
}

static void death_context(void) {
    dfixture_t f; gameplay_world_t w = dworld(&f);
    /* the kill carries its context, set before the event */
    int s = death_actor(GP_MARINE, &f);
    float chest[3] = {0, 0, 0.35f};
    CHECK(gameplay_hitscan_kind(&game, chest, direction, 50, 500, GP_HIT_MELEE, &w) == s, "melee ray hits");
    const gameplay_actor_t *a = &game.actors[s];
    CHECK(a->state == GP_DEAD && f.dead == 1, "killed, one event");
    CHECK(f.kind_at_death == GP_HIT_MELEE && a->death_kind == GP_HIT_MELEE, "death_kind is on the actor before GP_EVENT_ACTOR_DEAD (%u)", f.kind_at_death);
    CHECK(near3(a->death_dir, 1, 0, 0, 1e-4f), "death_dir is the ray (%f %f %f)", a->death_dir[0], a->death_dir[1], a->death_dir[2]);
    CHECK(a->death_part == GP_PART_CHEST && a->death_source == -1 && !a->death_hard, "chest band, the player, no hard kill (part %u)", a->death_part);
    CHECK(a->death_side == GP_SIDE_BACK, "a shot along the facing is BACK (%u)", a->death_side);
    CHECK(a->ping_kind == GP_PING_NONE && a->soft_age == 255 && a->hard_age == 255, "a kill clears the ping state");
    /* the height bands: the marine is 0.6 tall; head from 0.78, chest from 0.50 */
    static const struct { float z; unsigned part; } bands[] = { {0.52f, GP_PART_HEAD}, {0.40f, GP_PART_CHEST}, {0.15f, GP_PART_GUT}, {0.02f, GP_PART_GUT} };
    for (unsigned i = 0; i < sizeof(bands) / sizeof(bands[0]); i++) {
        s = death_actor(GP_MARINE, &f);
        float o[3] = {0, 0, bands[i].z};
        gameplay_hitscan(&game, o, direction, 50, 500, &w);
        CHECK(game.actors[s].state == GP_DEAD && game.actors[s].death_part == bands[i].part && game.actors[s].death_kind == GP_HIT_BULLET,
              "hit height %.2f -> part %u (got %u)", bands[i].z, bands[i].part, game.actors[s].death_part);
    }
    /* the side of the same +x shot for four facings (units.c:6629: signed angle of the direction to the forward) */
    static const struct { float yaw; unsigned side; } sides[] = { {0.0f, GP_SIDE_BACK}, {3.14159265f, GP_SIDE_FRONT}, {1.5707963f, GP_SIDE_LEFT}, {-1.5707963f, GP_SIDE_RIGHT} };
    for (unsigned i = 0; i < 4; i++) {
        s = death_actor(GP_MARINE, &f);
        game.actors[s].yaw = sides[i].yaw;
        gameplay_hitscan(&game, chest, direction, 50, 500, &w);
        CHECK(game.actors[s].death_side == sides[i].side, "yaw %.2f -> side %u (got %u)", sides[i].yaw, sides[i].side, game.actors[s].death_side);
    }
}

static void damage_sides_and_drop_delay(void) {
    /* cones: |a| < 0.785398 BACK, |a| > 2.159845 FRONT; a > 0 LEFT. a is the angle from the damage direction to the forward, so a damage
     * direction rotated CCW from the forward by 90 degrees (a = -90) hits the right side of a unit facing +x */
    float rad = 3.14159265f / 180.0f;
    struct { float deg; unsigned side; } rows[] = {
        {0, GP_SIDE_BACK}, {44, GP_SIDE_BACK}, {-44, GP_SIDE_BACK}, {46, GP_SIDE_RIGHT}, {-46, GP_SIDE_LEFT}, {90, GP_SIDE_RIGHT}, {-90, GP_SIDE_LEFT},
        {122, GP_SIDE_RIGHT}, {-122, GP_SIDE_LEFT}, {126, GP_SIDE_FRONT}, {-126, GP_SIDE_FRONT}, {180, GP_SIDE_FRONT} };
    for (unsigned i = 0; i < sizeof(rows) / sizeof(rows[0]); i++) {
        float d[3] = { cosf(rows[i].deg * rad), sinf(rows[i].deg * rad), 0.3f };   /* the z part is ignored */
        CHECK(gameplay_damage_side(d, 0.0f) == rows[i].side, "damage dir %g deg vs yaw 0 -> %u (got %u)", rows[i].deg, rows[i].side, gameplay_damage_side(d, 0.0f));
    }
    float zero[3] = {0, 0, 1};
    CHECK(gameplay_damage_side(zero, 1.0f) == GP_SIDE_BACK && gameplay_damage_side(NULL, 0.0f) == GP_SIDE_BACK,
          "no 2D direction: the angle stays 0, BACK (units.c:7151)");
    /* weapon_drop_delay_ticks: [n/4, n/2 + n/4), at least 1, 0 when instantaneous */
    gameplay_init(&game, 1, 5);
    int lo = 1000, hi = 0;
    for (int i = 0; i < 400; i++) { int d = (int)gameplay_weapon_drop_delay(&game, 60, 0); if (d < lo) lo = d; if (d > hi) hi = d; }
    CHECK(lo >= 15 && hi < 45 && hi - lo > 15, "drop delay for a 60 frame clip stays in [15, 45) (%d..%d)", lo, hi);
    CHECK(gameplay_weapon_drop_delay(&game, 60, 1) == 0, "instantaneous damage drops at once");
    CHECK(gameplay_weapon_drop_delay(&game, 0, 0) == 1 && gameplay_weapon_drop_delay(&game, 3, 0) == 1, "never below one tick");
}

static void null_wrapper_and_scripted_kill(void) {
    dfixture_t f; gameplay_world_t w = dworld(&f);
    int s = death_actor(GP_MARINE, &f);
    gameplay_set_actor_thresholds(&game, s, 0.1f, 0.5f, 0.7f, 9, 0);
    gameplay_damage_actor(&game, s, 60, &w);
    gameplay_actor_t *a = &game.actors[s];
    CHECK(a->health == 40 && a->state != GP_DEAD && f.pings == 0 && a->ping_serial == 0, "no context: damage counts, no ping");
    CHECK(a->current_body_damage > 0.59f && a->current_body_damage < 0.61f, "and the damage fraction still accumulates (%f)", a->current_body_damage);
    gameplay_damage_actor(&game, s, 10000, &w);
    CHECK(a->state == GP_DEAD && a->health == 0 && f.dead == 1 && a->target == -2, "the old wrapper still kills");
    CHECK(a->death_kind == GP_HIT_SCRIPTED && f.kind_at_death == GP_HIT_SCRIPTED, "a context-free kill is GP_HIT_SCRIPTED");
    CHECK(near3(a->death_dir, 0, 0, 0, 1e-6f) && a->death_part == GP_PART_GUT && a->death_source == GP_TARGET_NONE && a->death_flags == 0,
          "no direction, gut, no source");
    CHECK(a->death_side == GP_SIDE_BACK, "damage without a direction is BACK in OpenCE (angle 0, units.c:7151)");
    CHECK(a->death_hard == 1, "the accumulated damage (clamped 1.0) is over the 0.7 hard death threshold");
    /* the wrapper is exactly the NULL-context call */
    static gameplay_t one, two;   /* gameplay_copy: the record pool is a pointer */
    death_actor(GP_ELITE, &f); gameplay_damage_actor(&game, 0, 90, NULL); gameplay_copy(&one, &game);
    death_actor(GP_ELITE, &f); gameplay_damage_actor_ex(&game, 0, 90, NULL, NULL); gameplay_copy(&two, &game);
    CHECK(gameplay_same(&one, &two), "gameplay_damage_actor == _ex(NULL)");
    /* an encounter removed as killed (ai_kill of an encounter) is a scripted death too */
    s = death_actor(GP_GRUNT, &f);
    gameplay_remove_encounter(&game, 1, 1);
    CHECK(game.actors[s].state == GP_DEAD && game.actors[s].death_kind == GP_HIT_SCRIPTED && game.actors[s].death_side == GP_SIDE_BACK,
          "gameplay_remove_encounter(killed) records a scripted death");
    /* shield and body arithmetic is unchanged: shield first, the rest to the body */
    s = death_actor(GP_ELITE, &f);
    gameplay_damage_actor(&game, s, 90, &w);
    CHECK(game.actors[s].shield == 0 && game.actors[s].health == 90, "elite shield 70 then 20 body (%f %f)", game.actors[s].shield, game.actors[s].health);
}

static void damage_decay(void) {
    dfixture_t f; gameplay_world_t w = dworld(&f);
    int s = death_actor(GP_MARINE, &f);
    gameplay_set_actor_thresholds(&game, s, 0.9f, 0.95f, 0, 0, 0);   /* nothing pings */
    gameplay_actor_t *a = &game.actors[s];
    shoot(s, 50, 0, &w);
    CHECK(fabsf(a->current_body_damage - 0.5f) < 1e-6f && fabsf(a->recent_body_damage - 0.5f) < 1e-6f && a->body_decay_timer == 0,
          "50 of 100 health is 0.5 current and recent damage (%f %f)", a->current_body_damage, a->recent_body_damage);
    ticks(1, &w);
    CHECK(fabsf(a->current_body_damage - (0.5f - 1.0f / 60.0f)) < 1e-6f && a->recent_body_damage == 0.5f, "one tick later: current -1/60, recent untouched (%f)", a->current_body_damage);
    ticks(28, &w);
    CHECK(a->current_body_damage > 0.0f && a->current_body_damage < 0.02f, "still a little after 29 ticks (%f)", a->current_body_damage);
    ticks(2, &w);
    CHECK(a->current_body_damage == 0.0f, "gone after 31 ticks");
    ticks(28, &w);
    CHECK(a->recent_body_damage == 0.5f, "recent damage waits 60 ticks (tick 59: %f)", a->recent_body_damage);
    ticks(2, &w);
    CHECK(a->recent_body_damage < 0.5f && a->recent_body_damage > 0.46f, "then falls 1/60 per tick (tick 61: %f)", a->recent_body_damage);
    ticks(40, &w);
    CHECK(a->recent_body_damage == 0.0f && a->body_decay_timer == -1, "both zero: the decay stops");
    /* a new hit restarts the clock and adds on top */
    shoot(s, 30, 0, &w); ticks(10, &w); shoot(s, 30, 0, &w);
    CHECK(a->body_decay_timer == 0 && fabsf(a->current_body_damage - (0.6f - 10.0f / 60.0f)) < 1e-5f, "hits add and restart the timer (%f)", a->current_body_damage);
    /* the shield side: a shield hit is 1.0 whatever its size, falling 1/60 per tick */
    s = death_actor(GP_ELITE, &f);
    gameplay_set_actor_thresholds(&game, s, 0.9f, 0.95f, 0, 0, 0);
    a = &game.actors[s];
    shoot(s, 5, 0, &w);
    CHECK(a->current_shield_damage == 1.0f && a->current_body_damage == 0.0f && a->shield == 65, "a shield hit: shield damage 1.0, body untouched");
    ticks(59, &w);
    CHECK(a->current_shield_damage > 0.0f && a->current_shield_damage < 0.02f, "shield damage after 59 ticks (%f)", a->current_shield_damage);
    ticks(3, &w);
    CHECK(a->current_shield_damage == 0.0f && a->shield_decay_timer == -1, "and gone");
}

static void ping_classification(void) {
    dfixture_t f; gameplay_world_t w = dworld(&f);
    int s;
    /* marine, thresholds soft 0.1 hard 0.5 hard death 0.7 (the shape of the a10 bipeds: biped tag unit thresholds) */
    s = death_actor(GP_MARINE, &f); gameplay_set_actor_thresholds(&game, s, 0.1f, 0.5f, 0.7f, 9, 0);
    shoot(s, 5, 0, &w);
    CHECK(f.pings == 0 && game.actors[s].ping_kind == GP_PING_NONE, "0.05 damage is under the soft threshold");
    s = death_actor(GP_MARINE, &f); gameplay_set_actor_thresholds(&game, s, 0.1f, 0.5f, 0.7f, 9, 0);
    shoot(s, 15, 0, &w);
    CHECK(f.pings == 1 && f.kind_at_ping == GP_PING_SOFT && game.actors[s].ping_serial == 1, "0.15 over the soft threshold: a soft ping");
    CHECK(near3(f.ping_to, 1, 0, 0, 1e-4f) && game.actors[s].ping_side == GP_SIDE_BACK && game.actors[s].ping_part == GP_PART_CHEST
          && game.actors[s].ping_source == -1 && near3(game.actors[s].ping_dir, 1, 0, 0, 1e-4f), "the event carries the direction; side, part, source are on the actor");
    s = death_actor(GP_MARINE, &f); gameplay_set_actor_thresholds(&game, s, 0.1f, 0.5f, 0.7f, 9, 0);
    shoot(s, 55, 0, &w);
    CHECK(f.pings == 1 && f.kind_at_ping == GP_PING_HARD && game.actors[s].hard_age == 0, "0.55 over the hard threshold: a hard ping");
    /* kills: hard iff hard_death > 0 and current body damage over it */
    s = death_actor(GP_MARINE, &f); gameplay_set_actor_thresholds(&game, s, 0.1f, 0.5f, 0.7f, 9, 0);
    shoot(s, 60, 0, &w); shoot(s, 50, 0, &w);
    CHECK(game.actors[s].state == GP_DEAD && game.actors[s].death_hard == 1 && f.pings == 1, "0.6 then a killing blow: current 1.0 > 0.7, a hard kill");
    s = death_actor(GP_MARINE, &f); gameplay_set_actor_thresholds(&game, s, 0.1f, 0.5f, 0.7f, 9, 0);
    shoot(s, 60, 0, &w); ticks(40, &w); shoot(s, 50, 0, &w);
    CHECK(game.actors[s].state == GP_DEAD && game.actors[s].death_hard == 0, "the first hit decayed: current 0.5 < 0.7, a soft kill (%f)", game.actors[s].current_body_damage);
    s = death_actor(GP_MARINE, &f); gameplay_set_actor_thresholds(&game, s, 0.1f, 0.5f, 0.0f, 9, 0);
    shoot(s, 500, 0, &w);
    CHECK(game.actors[s].state == GP_DEAD && game.actors[s].death_hard == 0, "hard_death_threshold 0: never a hard kill");
    /* units.c:6618 force_hard_ping applies after the killed branch: a lethal hit that depletes the shield (UNIT_DAMAGE_AFTERMATH_ANIMATION_FLAGS_MASK
     * :771) or carries GP_HITF_FORCE_HARD is a hard kill whatever the hard death threshold */
    s = death_actor(GP_ELITE, &f); gameplay_set_actor_thresholds(&game, s, 0.1f, 0.5f, 0.0f, 9, 0);
    shoot(s, 500, 0, &w);   /* shield 70 depleted by the hit that kills */
    CHECK(game.actors[s].state == GP_DEAD && game.actors[s].death_hard == 1, "a shielded actor killed by a shield-depleting hit: a hard kill (threshold 0)");
    s = death_actor(GP_ELITE, &f); gameplay_set_actor_thresholds(&game, s, 0.1f, 0.5f, 0.7f, 9, 0);
    shoot(s, 500, 0, &w);
    CHECK(game.actors[s].death_hard == 1, "and with a threshold it was already a hard kill");
    s = death_actor(GP_ELITE, &f); gameplay_set_actor_thresholds(&game, s, 0.1f, 0.5f, 0.0f, 9, 0);
    shoot(s, 70, 0, &w);       /* the shield alone absorbs exactly: not depleted by a lethal blow */
    ticks(70, &w);
    shoot(s, 500, 0, &w);      /* the shield is already gone: no depletion on the killing hit */
    CHECK(game.actors[s].state == GP_DEAD && game.actors[s].death_hard == 0, "a bare body killed after the shield went: soft (no depletion on the lethal hit)");
    s = death_actor(GP_MARINE, &f); gameplay_set_actor_thresholds(&game, s, 0.1f, 0.5f, 0.0f, 9, 0);
    shoot(s, 500, GP_HITF_FORCE_HARD, &w);
    CHECK(game.actors[s].death_hard == 1, "force_hard_ping on a lethal hit: a hard kill");
    s = death_actor(GP_ELITE, &f); gameplay_set_actor_thresholds(&game, s, 0.1f, 0.5f, 0.0f, 9, 0);
    gameplay_damage_actor(&game, s, 10000, &w);   /* a scripted kill (hit NULL) keeps the soft row */
    CHECK(game.actors[s].state == GP_DEAD && game.actors[s].death_hard == 0 && game.actors[s].death_kind == GP_HIT_SCRIPTED, "a scripted kill is not forced hard");
    s = death_actor(GP_MARINE, &f); gameplay_set_actor_thresholds(&game, s, 0.1f, 0.5f, 0.7f, 9, 0);
    shoot(s, 500, 0, &w);
    CHECK(f.pings == 0 && game.actors[s].death_hard == 1 && game.actors[s].ping_kind == GP_PING_NONE, "a killing blow is a kill, not a ping");
    /* resists_pings vetoes the hard ping unless the damage pings resistant units */
    s = death_actor(GP_MARINE, &f); gameplay_set_actor_thresholds(&game, s, 0.1f, 0.5f, 0.7f, 9, GP_UNIT_RESISTS_PINGS);
    shoot(s, 55, 0, &w);
    CHECK(f.pings == 1 && f.kind_at_ping == GP_PING_SOFT, "resists_pings: the hard ping becomes a soft one");
    s = death_actor(GP_MARINE, &f); gameplay_set_actor_thresholds(&game, s, 0.1f, 0.5f, 0.7f, 9, GP_UNIT_RESISTS_PINGS);
    shoot(s, 55, GP_HITF_PINGS_RESISTANT, &w);
    CHECK(f.pings == 1 && f.kind_at_ping == GP_PING_HARD, "unless the damage pings resistant units");
    s = death_actor(GP_MARINE, &f); gameplay_set_actor_thresholds(&game, s, 0.1f, 0.5f, 0.7f, 9, GP_UNIT_IGNORE_HARD_PINGS);
    shoot(s, 55, 0, &w);
    CHECK(f.pings == 1 && f.kind_at_ping == GP_PING_SOFT, "ignore_hard_pings: soft only");
    s = death_actor(GP_MARINE, &f); gameplay_set_actor_thresholds(&game, s, 0.1f, 0.5f, 0.7f, 9, GP_UNIT_RESISTS_PINGS);
    shoot(s, 1, GP_HITF_FORCE_HARD, &w);
    CHECK(f.pings == 1 && f.kind_at_ping == GP_PING_HARD, "a forced hard ping beats the veto, whatever the amount");
    s = death_actor(GP_MARINE, &f); gameplay_set_actor_thresholds(&game, s, 0.1f, 0.5f, 0.7f, 9, 0);
    shoot(s, 55, GP_HITF_NO_PING, &w); shoot(s, 1, GP_HITF_SILENT, &w);
    CHECK(f.pings == 0, "does_not_ping_units / silent damage never pings");
    /* a threshold of 0 pings on any damage (OpenCE compares with >), an actor never given thresholds never pings */
    s = death_actor(GP_MARINE, &f); gameplay_set_actor_thresholds(&game, s, 0.0f, 0.9f, 0.0f, 0, 0);
    shoot(s, 1, 0, &w);
    CHECK(f.pings == 1 && f.kind_at_ping == GP_PING_SOFT, "soft threshold 0: one point of damage pings");
    s = death_actor(GP_MARINE, &f);
    shoot(s, 90, 0, &w);
    CHECK(f.pings == 0 && game.actors[s].health == 10 && game.actors[s].current_body_damage > 0.89f, "no thresholds: no ping, damage still counted");
    /* shield damage counts for the soft ping; a depleted shield forces a hard ping (jackal/elite: shield 70) */
    s = death_actor(GP_ELITE, &f); gameplay_set_actor_thresholds(&game, s, 0.5f, 0.9f, 0.0f, 0, 0);
    shoot(s, 20, 0, &w);
    CHECK(f.pings == 1 && f.kind_at_ping == GP_PING_SOFT && game.actors[s].current_body_damage == 0.0f, "a shield hit pings softly with no body damage");
    gameplay_ping_finished(&game, s, GP_PING_SOFT);
    shoot(s, 60, 0, &w);   /* 50 left in the shield: depleted */
    CHECK(f.pings == 2 && f.kind_at_ping == GP_PING_HARD && game.actors[s].shield == 0 && game.actors[s].health > 99, "the hit that depletes the shield is a hard ping (%d)", f.pings);
    ticks(65, &w);   /* the shield damage (1/60 per tick) and the body damage have fallen away */
    shoot(s, 5, 0, &w);
    CHECK(f.pings == 2, "and a later hit on the bare body, under the threshold, is not");
}

static void ping_gate(void) {
    dfixture_t f; gameplay_world_t w = dworld(&f);
    int s = death_actor(GP_MARINE, &f);
    gameplay_set_actor_thresholds(&game, s, 0.1f, 0.9f, 0.0f, 15, 0);
    gameplay_set_actor_soft_interrupt(&game, s, 9);
    shoot(s, 15, 0, &w);
    ticks(5, &w);
    shoot(s, 15, 0, &w);
    CHECK(f.pings == 1 && game.actors[s].health == 70, "soft: a second hit 5 ticks later is under the 9 tick gate, no new ping, the damage lands");
    ticks(5, &w);
    shoot(s, 15, 0, &w);
    CHECK(f.pings == 2 && game.actors[s].ping_serial == 2, "10 ticks after the first it pings again (:6630 frame_index <= interrupt)");
    gameplay_ping_finished(&game, s, GP_PING_SOFT);
    CHECK(game.actors[s].ping_kind == GP_PING_NONE, "finished clears ping_kind");
    shoot(s, 5, 0, &w);
    CHECK(f.pings == 3, "a finished overlay no longer blocks");
    /* hard: 15 ticks */
    s = death_actor(GP_MARINE, &f);
    gameplay_set_actor_thresholds(&game, s, 0.05f, 0.15f, 0.0f, 15, 0);   /* a hard ping needs the soft ping condition too (:6618) */
    shoot(s, 20, 0, &w);
    ticks(10, &w);
    shoot(s, 20, 0, &w);
    CHECK(f.pings == 1 && game.actors[s].health == 60, "hard: a hard ping 10 ticks after the last is under the 15 tick gate");
    ticks(6, &w);
    shoot(s, 20, 0, &w);
    CHECK(f.pings == 2 && f.kind_at_ping == GP_PING_HARD, "16 ticks after it is allowed (:6703 frame_index > interrupt)");
    gameplay_ping_finished(&game, s, GP_PING_HARD);
    shoot(s, 5, GP_HITF_FORCE_HARD, &w);
    CHECK(f.pings == 3, "a finished hard ping frees the gate");
}

static void dying_duration(void) {
    dfixture_t f; gameplay_world_t w = dworld(&f);
    gameplay_init(&game, 1, 41);
    game.player.invulnerable = 1;
    float pos[3];
    for (int i = 0; i < GP_MAX_ACTORS; i++) {
        pos[0] = 3 + 0.5f * (float)(i % 8); pos[1] = 2.0f * (float)(i / 8); pos[2] = 0;
        int s = gameplay_spawn(&game, 100 + (unsigned)i, 1, 1, GP_MARINE, GP_HUMAN, pos, 0);
        CHECK(s == i, "slot %d", i);
        game.actors[s].cooldown = 1000;
    }
    CHECK(game.actors[0].death_duration == GP_DEATH_DURATION_DEFAULT && GP_DEATH_DURATION_DEFAULT == 1.0f, "default dying time is the old second");
    float extra[3] = {-5, 0, 0};
    CHECK(gameplay_spawn(&game, 500, 1, 1, GP_MARINE, GP_HUMAN, extra, 0) == GP_SPAWN_FULL, "all 32 slots are busy");
    CHECK(!gameplay_set_death_duration(&game, 99, 1.0f) && !gameplay_set_death_duration(&game, 0, -1.0f), "bad slot or duration refused");
    CHECK(gameplay_set_death_duration(&game, 0, 2.0f), "set a 2 s dying time on slot 0");
    CHECK(!gameplay_danger_near_player(&game) && !gameplay_actor_dying(&game.actors[0]), "nothing dying yet");
    gameplay_damage_actor(&game, 0, 10000, &w);
    gameplay_damage_actor(&game, 1, 10000, &w);    /* slot 1 keeps the default */
    CHECK(gameplay_actor_dying(&game.actors[0]) && gameplay_danger_near_player(&game), "a dying unit is danger (units.c:2331)");
    ticks(25, &w);
    CHECK(gameplay_spawn(&game, 500, 1, 1, GP_MARINE, GP_HUMAN, extra, 0) == GP_SPAWN_FULL, "0.83 s: both bodies still hold their slots");
    ticks(10, &w);    /* 1.17 s: slot 1 (1 s) is done, slot 0 (2 s) is not */
    CHECK(gameplay_actor_death_done(&game.actors[1]) && !gameplay_actor_death_done(&game.actors[0]) && gameplay_actor_dying(&game.actors[0])
          && gameplay_danger_near_player(&game), "1.17 s: slot 1 is done, slot 0 still dying and still danger");
    CHECK(gameplay_spawn(&game, 500, 1, 1, GP_MARINE, GP_HUMAN, extra, 0) == 1, "the finished body's slot is reused, not the 2 s one");
    game.actors[1].cooldown = 1000;
    ticks(30, &w);    /* 2.17 s */
    CHECK(gameplay_actor_death_done(&game.actors[0]) && !gameplay_danger_near_player(&game), "2.17 s: slot 0 is done, no more danger");
    float more[3] = {-6, 0, 0};
    CHECK(gameplay_spawn(&game, 501, 1, 1, GP_MARINE, GP_HUMAN, more, 0) == 0, "and its slot is free for a new actor");
}

static void animator_state(void) {
    dfixture_t f; gameplay_world_t w = dworld(&f);
    int s = death_actor(GP_GRUNT, &f);
    gameplay_actor_t *a = &game.actors[s];
    CHECK(a->anim.base.anim == -1 && a->anim.overlay.anim == -1 && a->anim.blend.prev_anim == -1, "spawn: no clip anywhere");
    CHECK(a->anim.base.t == 0.0f && !a->anim.base.looping && !a->anim.base.done && a->anim.overlay.t == 0.0f
          && a->anim.blend.prev_t == 0.0f && a->anim.blend.index == 0 && a->anim.blend.count == 0, "spawn: zeroed state");
    a->anim.base.anim = 7; a->anim.base.t = 3.5f; a->anim.base.done = 1; a->anim.overlay.anim = 9; a->anim.blend.count = 6;
    static gameplay_t snapshot;
    gameplay_copy(&snapshot, &game);
    gameplay_damage_actor(&game, s, 9999, &w);
    gameplay_copy(&game, &snapshot);
    CHECK(game.actors[s].state != GP_DEAD && game.actors[s].anim.base.anim == 7 && game.actors[s].anim.base.t == 3.5f
          && game.actors[s].anim.overlay.anim == 9 && game.actors[s].anim.blend.count == 6, "a checkpoint copy keeps the animator and the pre-kill state");
    CHECK(gameplay_same(&snapshot, &game), "the copy is bitwise the same");
    gameplay_damage_actor(&game, s, 9999, &w);
    CHECK(game.actors[s].state == GP_DEAD && game.actors[s].anim.base.anim == 7, "gameplay.c leaves the animator to the level on a kill");
    ticks(40, &w);
    int again = gameplay_spawn(&game, 77, 1, 1, GP_MARINE, GP_COVENANT, enemy, 0);
    CHECK(again == s, "the dead body's slot is reused");
    a = &game.actors[again];
    CHECK(a->anim.base.anim == -1 && a->anim.base.t == 0.0f && !a->anim.base.done && a->anim.overlay.anim == -1 && a->anim.blend.count == 0
          && a->death_kind == 0 && a->death_age == 0.0f && a->ping_serial == 0 && a->current_body_damage == 0.0f && !a->ping_enabled,
          "slot reuse clears the animator, the death record and the damage state");
    printf("gameplay_actor_t %u bytes (animator %u), gameplay_hit_t %u\n", (unsigned)sizeof(gameplay_actor_t), (unsigned)sizeof(gameplay_animator_t), (unsigned)sizeof(gameplay_hit_t));
}

/* The fill sites of the hit context against the real a10 projectile tables: bullet, projectile, explosion, an actor's own shot */
static void hit_contexts_a10(void) {
    bind_weapon_tables();
    pfixture_t pf = {0};
    gameplay_world_t pw = pworld(&pf);
    float feet[3] = { 3, 0, 0 };
    float muzzle[3] = { 0, 0, 0.15f };
    /* hitscan definition (a pistol round): the ray, the player, the height band of the grunt (the tag's 0.55 standing height: 0.15 is the gut, 0.45 the head) */
    gameplay_init(&game, 1, 51);
    game.player.invulnerable = 1;
    int g1 = gameplay_spawn(&game, 1, 1, 1, GP_GRUNT, GP_COVENANT, feet, 0);
    game.actors[g1].cooldown = 1000; game.actors[g1].health = 1;
    CHECK(gameplay_hitscan_def(&game, def_of(WPN_PISTOL, 0), muzzle, direction, -1, &pw, NULL) == g1 && game.actors[g1].state == GP_DEAD, "pistol kills the grunt");
    const gameplay_actor_t *a = &game.actors[g1];
    CHECK(a->death_kind == GP_HIT_BULLET && a->death_source == -1 && near3(a->death_dir, 1, 0, 0, 1e-4f) && a->death_part == GP_PART_GUT && a->death_side == GP_SIDE_BACK,
          "hitscan_def: bullet from the player along +x into the gut (kind %u part %u side %u)", a->death_kind, a->death_part, a->death_side);
    gameplay_init(&game, 1, 52);
    g1 = gameplay_spawn(&game, 1, 1, 1, GP_GRUNT, GP_COVENANT, feet, 0);
    game.actors[g1].cooldown = 1000; game.actors[g1].health = 1;
    float high[3] = { 0, 0, 0.45f };
    gameplay_hitscan_def(&game, def_of(WPN_PISTOL, 0), high, direction, -1, &pw, NULL);
    CHECK(game.actors[g1].death_part == GP_PART_HEAD, "a round at 0.45 of a 0.55 grunt is a head hit (%u)", game.actors[g1].death_part);
    /* projectile impact (collide): the plasma rifle bolt's velocity is the direction */
    gameplay_init(&game, 1, 53);
    game.player.invulnerable = 1;
    g1 = gameplay_spawn(&game, 1, 1, 1, GP_GRUNT, GP_COVENANT, feet, 0);
    game.actors[g1].cooldown = 1000; game.actors[g1].health = 1;
    float chest[3] = { 0, 0, 0.30f };
    gameplay_fire_projectile(&game, def_of(WPN_PLASMA_RIFLE, 0), chest, direction, -1, GP_TARGET_NONE);
    pticks(30, &pw);
    a = &game.actors[g1];
    CHECK(a->state == GP_DEAD && a->death_kind == GP_HIT_PROJECTILE && a->death_source == -1 && near3(a->death_dir, 1, 0, 0, 1e-3f) && a->death_part == GP_PART_CHEST,
          "collide: a plasma bolt kills with GP_HIT_PROJECTILE, travel +x, chest (state %u kind %u part %u)", a->state, a->death_kind, a->death_part);
    /* area damage: away from the blast, no part */
    gameplay_init(&game, 1, 54);
    game.player.invulnerable = 1;
    float hunter_feet[3] = { 1.0f, 0, 0 };
    int h = gameplay_spawn(&game, 20, 1, 1, GP_HUNTER, GP_COVENANT, hunter_feet, 0);
    game.actors[h].cooldown = 1000; game.actors[h].health = 1;
    float blast[3] = { 0, 0, 0.3f }, down[3] = { 0, 0, -1 };
    int slot = gameplay_fire_projectile(&game, grenade_def_for_test(), blast, down, -1, GP_TARGET_NONE);
    game.projectiles[slot].vel[0] = game.projectiles[slot].vel[1] = game.projectiles[slot].vel[2] = 0;
    game.projectiles[slot].flags |= GP_PF_AT_REST | GP_PF_STOPPED;
    game.projectiles[slot].arming = 1.0f; game.projectiles[slot].timer = 0.999f;
    pticks(1, &pw);
    a = &game.actors[h];
    CHECK(a->state == GP_DEAD && a->death_kind == GP_HIT_EXPLOSION && a->death_part == GP_PART_GUT && a->death_dir[0] > 0.95f && a->death_dir[2] > 0.0f && a->death_dir[2] < 0.3f
          && a->death_source == -1, "area damage: GP_HIT_EXPLOSION, away from the blast (%f %f %f), gut (kind %u)", a->death_dir[0], a->death_dir[1], a->death_dir[2], a->death_kind);
    /* an actor's own hitscan roll: source is the shooter, the direction runs from it to the target */
    gameplay_init(&game, 1, 55);
    game.player.invulnerable = 1;
    float marine_feet[3] = { 2, 0, 0 };
    int elite = gameplay_spawn(&game, 1, 1, 1, GP_ELITE, GP_COVENANT, feet, 3.14159265f);
    int marine = gameplay_spawn(&game, 2, 2, 1, GP_MARINE, GP_HUMAN, marine_feet, 0);
    game.actors[marine].cooldown = 1000; game.actors[marine].health = 1;
    for (int t = 0; t < 600 && game.actors[marine].state != GP_DEAD; t++) pticks(1, &pw);
    a = &game.actors[marine];
    CHECK(a->state == GP_DEAD && a->death_kind == GP_HIT_BULLET && a->death_source == elite && a->death_dir[0] < -0.95f && a->death_side == GP_SIDE_FRONT &&
          (a->death_part == GP_PART_GUT || a->death_part == GP_PART_CHEST || a->death_part == GP_PART_HEAD),
          "attack(): the elite's bullet, source = its slot (%d), dir.x %f, side %u, part %u (the burst spreads the aim over the body)", a->death_source, a->death_dir[0], a->death_side, a->death_part);
}

static void death_and_ping_tests(void) {
    death_context(); damage_sides_and_drop_delay(); null_wrapper_and_scripted_kill(); damage_decay(); ping_classification(); ping_gate(); dying_duration(); animator_state();
}

/* ---- the voice events src/aivox.c feeds on: GP_EVENT_ACTOR_HURT / SIGHTED / SCREAM (docs/archive/audio/AUDIO.md, Vocals) ---- */
typedef struct { int blocked, hurt, dead, first, again, scream, shots; float recent, body, unseen; uint32_t id; } vfixture_t;
static float v_trace(void *user, const float from[3], const float to[3], float radius) {
    vfixture_t *f = user;
    (void)from; (void)to; (void)radius;
    return f->blocked ? 0.01f : 1.0f;
}
static int v_move(void *user, float pos[3], const float delta[3]) { (void)user; (void)pos; (void)delta; return 0; }   /* actors stand still */
static void v_event(void *user, unsigned kind, uint32_t id, const float pos[3], const float to[3]) {
    vfixture_t *f = user;
    (void)pos;
    if (kind == GP_EVENT_ACTOR_HURT) { f->hurt++; f->recent = to[0]; f->body = to[1]; f->id = id; }
    if (kind == GP_EVENT_ACTOR_DEAD) f->dead++;
    if (kind == GP_EVENT_ACTOR_SHOT) f->shots++;
    if (kind == GP_EVENT_ACTOR_SIGHTED) { if (to[0] == (float)GP_SIGHT_FIRST) f->first++; else if (to[0] == (float)GP_SIGHT_AGAIN) f->again++; f->unseen = to[1]; f->id = id; }
    if (kind == GP_EVENT_ACTOR_SCREAM) { f->scream++; f->id = id; CHECK(to[0] == (float)GP_SCREAM_GRENADE_ATTACHED, "scream type"); }
}
static gameplay_world_t vworld(vfixture_t *f) {
    gameplay_world_t w = { v_trace, v_move, v_event, f, NULL, NULL, NULL, NULL };
    return w;
}
static void vticks(unsigned n, const gameplay_world_t *w) {
    for (unsigned i = 0; i < n; i++) gameplay_update(&game, GP_STEP, player, w);
}

static void voice_events(void) {
    /* hurt: a hit that survives raises GP_EVENT_ACTOR_HURT with the recent body damage and this hit's share; the kill raises only DEAD */
    vfixture_t f = {0}; gameplay_world_t w = vworld(&f);
    gameplay_init(&game, 1, 71);
    game.player.invulnerable = 1;
    int g = gameplay_spawn(&game, 1, 1, 1, GP_GRUNT, GP_COVENANT, enemy, 0);
    game.actors[g].cooldown = 1.0e9f;
    gameplay_hit_t hit = { .dir = {1, 0, 0}, .point = {2.8f, 0, 0.2f}, .part = GP_PART_CHEST, .kind = GP_HIT_BULLET, .source = -1 };
    gameplay_damage_actor_ex(&game, g, 2.0f, &hit, &w);
    const gameplay_actor_t *a = &game.actors[g];
    CHECK(f.hurt == 1 && f.id == 1, "a surviving hit raises HURT (%d)", f.hurt);
    CHECK(f.body > 0.0f && f.body <= 1.0f && fabsf(f.recent - a->recent_body_damage) < 1e-6f && fabsf(f.recent - f.body) < 1e-6f,
          "HURT carries the recent body damage (%f) and this hit's share (%f)", f.recent, f.body);
    gameplay_damage_actor_ex(&game, g, 2.0f, &hit, &w);
    CHECK(f.hurt == 2 && f.recent > f.body * 1.5f, "the second hit: recent damage adds up (%f of %f)", f.recent, f.body);
    hit.flags = GP_HITF_SILENT;
    gameplay_damage_actor_ex(&game, g, 2.0f, &hit, &w);
    CHECK(f.hurt == 2, "a silent hit (_damage_silent_bit) makes no HURT");
    hit.flags = 0;
    gameplay_damage_actor_ex(&game, g, 1.0e6f, &hit, &w);
    CHECK(f.dead == 1 && f.hurt == 2 && a->state == GP_DEAD, "the kill raises DEAD, not HURT");
    gameplay_damage_actor_ex(&game, g, 2.0f, &hit, &w);
    CHECK(f.hurt == 2, "a corpse is not hurt");
    /* a shield hit on an elite (shield 70): HURT with no body share */
    gameplay_init(&game, 1, 72);
    game.player.invulnerable = 1;
    memset(&f, 0, sizeof(f));
    int e = gameplay_spawn(&game, 2, 1, 1, GP_ELITE, GP_COVENANT, enemy, 0);
    game.actors[e].cooldown = 1.0e9f;
    gameplay_damage_actor_ex(&game, e, 10.0f, &hit, &w);
    CHECK(f.hurt == 1 && f.body == 0.0f && f.recent == 0.0f, "a shield-only hit: HURT with no body damage (%f %f)", f.body, f.recent);
    /* a damage with no context (the legacy API) is still a hurt unit */
    gameplay_damage_actor(&game, e, 10.0f, &w);
    CHECK(f.hurt == 2, "gameplay_damage_actor raises HURT too");

    /* sighted: the tick an actor starts perceiving an enemy raises SIGHTED once; a short loss of sight raises nothing, a loss of 180
     * ticks and more raises it again as 'found' (found_enemy) */
    gameplay_init(&game, 1, 73);
    game.player.invulnerable = 1;
    memset(&f, 0, sizeof(f));
    float far_pos[3] = { 6, 0, 0 };
    int s = gameplay_spawn(&game, 3, 1, 1, GP_ELITE, GP_COVENANT, far_pos, 0);
    game.actors[s].cooldown = 1.0e9f;
    vticks(20, &w);
    CHECK(f.first == 1 && f.again == 0 && f.unseen == 65535.0f && f.id == 3, "first sight: one SIGHTED_FIRST (%d, %d, unseen %f)", f.first, f.again, f.unseen);
    CHECK(game.actors[s].seen_ever && game.actors[s].sighted, "the actor remembers");
    vticks(120, &w);
    CHECK(f.first == 1 && f.again == 0, "keeping an enemy in view raises nothing more");
    f.blocked = 1;
    vticks(100, &w);   /* last_seen runs out after 2 s (60 ticks), then 40 more ticks unseen: well under 180 */
    f.blocked = 0;
    vticks(20, &w);
    CHECK(f.again == 0, "seen again after a short loss: no event (%d)", f.again);
    f.blocked = 1;
    vticks(260, &w);
    f.blocked = 0;
    vticks(20, &w);
    CHECK(f.again == 1 && f.unseen >= (float)GP_SIGHT_LOST_TICKS, "seen again after 180+ ticks: SIGHTED_AGAIN (%d, unseen %f)", f.again, f.unseen);
    /* a shot at an unaware actor starts its sighting too (the hitscan sets last_seen) */
    gameplay_init(&game, 1, 74);
    game.player.invulnerable = 1;
    memset(&f, 0, sizeof(f));
    f.blocked = 1;
    int q = gameplay_spawn(&game, 4, 1, 1, GP_GRUNT, GP_COVENANT, enemy, 0);
    game.actors[q].cooldown = 1.0e9f;
    vticks(20, &w);
    CHECK(f.first == 0, "it cannot see the player through a wall");
    game.actors[q].last_seen = 2.0f; game.actors[q].target = -1;
    vticks(2, &w);
    CHECK(f.first == 1, "being hit makes it notice the player (%d)", f.first);
}

/* an attached projectile makes its actor scream every tick, until it dies or the projectile goes (needs the c40 weapons.bin: the needler) */
static void voice_scream(void) {
    bind_weapon_tables();
    vfixture_t f = {0}; gameplay_world_t w = vworld(&f);
    gameplay_init(&game, 1, 75);
    game.player.invulnerable = 1;
    float hp[3] = { 3, 0, 0 };
    int h = gameplay_spawn(&game, 5, 1, 1, GP_HUNTER, GP_COVENANT, hp, 0);
    game.actors[h].health = 1000.0f; game.actors[h].cooldown = 1.0e9f;
    float origin[3] = { 0, 0, 0.3f };
    gameplay_fire_projectile(&game, def_of(WPN_NEEDLER, 0), origin, direction, -1, h);
    vticks(10, &w);
    CHECK(f.scream == 0, "a needle in flight does not scream (%d)", f.scream);
    vticks(30, &w);
    int stuck = 0;
    for (int i = 0; i < GP_MAX_PROJECTILES; i++) stuck += game.projectiles[i].active && (game.projectiles[i].flags & GP_PF_ATTACHED) && game.projectiles[i].attached == h;
    CHECK(stuck == 1, "the needle sticks (%d)", stuck);
    CHECK(f.scream >= 5 && f.id == 5, "a stuck projectile: SCREAM every tick (%d events)", f.scream);
    int before = f.scream;
    gameplay_damage_actor(&game, h, 1.0e6f, &w);
    vticks(10, &w);
    CHECK(f.scream == before, "the dead do not scream (%d -> %d)", before, f.scream);
}

/* ---- stage 2: difficulty, vitality, the damage chain and the AI fire model, against the real weapons.bin v4 (a10, c40) ----
 * Expected values are computed from the loaded tables (rows, damage records, body materials), never typed in, except the OpenCE numbers
 * the digest quotes (the a10 matg rows, the plasma rifle bolt 12..14, the reference hit rates), which are asserted against the bin first. */
static int find_variant(unsigned gp_kind, float rof, float mod) {
    for (unsigned i = 0; i < wpn_variant_count(); i++) {
        const wpn_ai_fire_t *f = wpn_ai_fire_at(i);
        if (f->gp_kind == gp_kind && fabsf(f->rate_of_fire - rof) < 1e-4f && fabsf(f->weapon_damage_modifier - mod) < 1e-4f) return (int)i;
    }
    return -1;
}
/* an actor of weapons.bin variant `variant`, linked, holding its fire (cooldown), with the variant's trigger */
static int spawn_variant(int variant, uint32_t id, uint8_t faction, const float pos[3], float yaw) {
    const wpn_variant_t *v = wpn_variant_at((unsigned)variant);
    const wpn_ai_fire_t *f = wpn_ai_fire_at((unsigned)variant);
    int s = gameplay_spawn(&game, id, 1, 1, f->gp_kind, faction, pos, yaw);
    if (s < 0) return s;
    game.actors[s].cooldown = 1.0e9f;
    game.actors[s].variant_tag = v->variant_tag;
    game.actors[s].ai_trigger = v->ai_trigger;
    gameplay_set_actor_variant(&game, s, variant);
    return s;
}
static float shield_raw(void) { float pb, ps; gameplay_player_pools(&game, &pb, &ps); return (100.0f - game.player.shield) * ps / 100.0f; }
static float body_raw(void) { float pb, ps; gameplay_player_pools(&game, &pb, &ps); return (100.0f - game.player.health) * pb / 100.0f; }
#define NEAR(a, b, tol) (fabsf((a) - (b)) <= (tol))

static void combat_rows_and_pools(void) {
    static const float damage[4] = {0.3f, 1.0f, 1.4f, 1.8f}, enemy_vit[4] = {0.6f, 1.0f, 1.2f, 1.4f}, friend_vit[4] = {0.8f, 1.0f, 1.2f, 1.4f};
    static const float rof[4] = {0.8f, 1.0f, 1.2f, 1.5f}, perr[4] = {0.75f, 1.0f, 0.8f, 0.5f}, berr[4] = {1.25f, 1.0f, 0.8f, 0.5f};
    static const float newt[4] = {1.4f, 1.0f, 0.6f, 0.3f}, sep[4] = {1.2f, 1.0f, 0.8f, 0.5f}, recharge[4] = {0.5f, 1.0f, 1.5f, 2.0f};
    for (int d = 0; d < 4; d++) {
        CHECK(NEAR(wpn_difficulty(WPN_DIFF_ENEMY_DAMAGE, d), damage[d], 1e-6f) && NEAR(wpn_difficulty(WPN_DIFF_ENEMY_VITALITY, d), enemy_vit[d], 1e-6f) &&
              NEAR(wpn_difficulty(WPN_DIFF_FRIEND_VITALITY, d), friend_vit[d], 1e-6f) && NEAR(wpn_difficulty(WPN_DIFF_RATE_OF_FIRE, d), rof[d], 1e-6f) &&
              NEAR(wpn_difficulty(WPN_DIFF_PROJECTILE_ERROR, d), perr[d], 1e-6f) && NEAR(wpn_difficulty(WPN_DIFF_BURST_ERROR, d), berr[d], 1e-6f) &&
              NEAR(wpn_difficulty(WPN_DIFF_NEW_TARGET_DELAY, d), newt[d], 1e-6f) && NEAR(wpn_difficulty(WPN_DIFF_BURST_SEPARATION, d), sep[d], 1e-6f) &&
              NEAR(wpn_difficulty(WPN_DIFF_FRIEND_RECHARGE, d), recharge[d], 1e-6f), "the a10 matg rows at difficulty %d", d);
    }
    /* the player: cyborg 75 / 75 x the friend rows (60 / 75 / 90 / 105); the a10 Normal tutorial then sets 100 / 75 */
    const wpn_body_t *cyborg = wpn_player_body();
    CHECK(cyborg && cyborg->max_body == 75.0f && cyborg->max_shield == 75.0f && cyborg->shield_stun_time == 6.0f, "the cyborg is 75 / 75, stun 6 s");
    for (int d = 0; d < 4; d++) {
        gameplay_init(&game, (unsigned)d, 5);
        float pb, ps;
        gameplay_player_pools(&game, &pb, &ps);
        CHECK(NEAR(pb, 75.0f * friend_vit[d], 1e-4f) && NEAR(ps, 75.0f * friend_vit[d], 1e-4f), "player pools at %d: %f / %f", d, pb, ps);
    }
    gameplay_init(&game, 1, 5);
    CHECK(gameplay_set_player_max(&game, 100.0f, 75.0f) && !game.player.shield_off, "tutorial maximums accepted");
    float pb, ps;
    gameplay_player_pools(&game, &pb, &ps);
    CHECK(pb == 100.0f && ps == 75.0f, "tutorial pools 100 / 75 (%f %f)", pb, ps);
    gameplay_set_player_max(&game, 100.0f, 0.0f);
    gameplay_player_pools(&game, &pb, &ps);
    CHECK(game.player.shield_off && ps == 0.0f, "a shield maximum of 0 takes the shield away");
    CHECK(!gameplay_set_player_max(&game, -1.0f, 5.0f) && !gameplay_set_player_max(&game, NAN, 5.0f), "bad maximums refused");
    CHECK(gameplay_set_player_max(&game, -1.0f, -1.0f) && !game.player.shield_off, "(-1, -1) clears the maximums");
    gameplay_player_pools(&game, &pb, &ps);
    CHECK(pb == 75.0f && ps == 75.0f, "back to the cyborg's 75 / 75 (%f %f)", pb, ps);
    /* switched off: the old 100 / 100, every row 1.0 */
    gameplay_set_combat_tables(0);
    gameplay_init(&game, 3, 5);
    gameplay_player_pools(&game, &pb, &ps);
    CHECK(pb == 100.0f && ps == 100.0f, "tables off: 100 / 100 at any difficulty");
    gameplay_set_combat_tables(1);
    /* actors: variant vitality x the enemy rows; marines (the player's team) x the friend rows */
    int elite_minor = find_variant(GP_ELITE, 5.0f, 0.5f), grunt_major = find_variant(GP_GRUNT, 6.0f, 0.5f), grunt_minor = find_variant(GP_GRUNT, 5.0f, 0.5f);
    int marine = find_variant(GP_MARINE, 10.0f, 0.6f), elite_major = find_variant(GP_ELITE, 7.0f, 0.5f);
    CHECK(elite_minor >= 0 && grunt_major >= 0 && grunt_minor >= 0 && marine >= 0 && elite_major >= 0, "a10 variants found");
    if (elite_minor < 0 || grunt_major < 0 || grunt_minor < 0 || marine < 0 || elite_major < 0) return;
    for (int d = 0; d < 4; d++) {
        gameplay_init(&game, (unsigned)d, 6);
        float where[3] = {10, 0, 0};
        int e = spawn_variant(elite_minor, 1, GP_COVENANT, where, 0), em = spawn_variant(elite_major, 2, GP_COVENANT, where, 0);
        int gm = spawn_variant(grunt_major, 3, GP_COVENANT, where, 0), gn = spawn_variant(grunt_minor, 4, GP_COVENANT, where, 0);
        int m = spawn_variant(marine, 5, GP_HUMAN, where, 0);
        const gameplay_actor_t *a = game.actors;
        CHECK(NEAR(a[e].max_body, 100.0f * enemy_vit[d], 1e-3f) && NEAR(a[e].max_shield, 100.0f * enemy_vit[d], 1e-3f) &&
              a[e].health == a[e].max_body && a[e].shield == a[e].max_shield, "elite minor 100/100 x %.1f (%f %f)", enemy_vit[d], a[e].max_body, a[e].max_shield);
        CHECK(NEAR(a[em].max_body, 100.0f * enemy_vit[d], 1e-3f) && NEAR(a[em].max_shield, 150.0f * enemy_vit[d], 1e-3f), "elite major 100/150 x %.1f", enemy_vit[d]);
        CHECK(NEAR(a[gm].max_body, 60.0f * enemy_vit[d], 1e-3f) && a[gm].max_shield == 0.0f && NEAR(a[gn].max_body, 30.0f * enemy_vit[d], 1e-3f), "grunts 60 / 30 x %.1f", enemy_vit[d]);
        CHECK(NEAR(a[m].max_body, 60.0f * friend_vit[d], 1e-3f) && NEAR(a[m].max_shield, 45.0f * friend_vit[d], 1e-3f), "marine 60/45 x friend %.1f (%f %f)", friend_vit[d], a[m].max_body, a[m].max_shield);
        /* gameplay_actor_body_vitality stays a 0..1 fraction of the scaled maximum */
        gameplay_damage_actor(&game, gn, a[gn].max_body * 0.25f, NULL);
        CHECK(NEAR(gameplay_actor_body_vitality(&a[gn]), 0.75f, 1e-5f), "grunt body fraction after a quarter of its scaled maximum (%f)", gameplay_actor_body_vitality(&a[gn]));
        CHECK(NEAR(a[gn].current_body_damage, 0.25f, 1e-5f), "and the damage fraction divides by the scaled maximum (%f)", a[gn].current_body_damage);
    }
    /* a respawn after a suspend keeps the (scaled, absolute) health and links again */
    gameplay_init(&game, 3, 6);
    float where[3] = {10, 0, 0};
    int g1 = spawn_variant(grunt_major, 3, GP_COVENANT, where, 0);
    gameplay_damage_actor(&game, g1, 20.0f, NULL);
    float kept = game.actors[g1].health;
    gameplay_suspend_actor(&game, g1);
    g1 = spawn_variant(grunt_major, 3, GP_COVENANT, where, 0);
    CHECK(game.actors[g1].health == kept && NEAR(game.actors[g1].max_body, 84.0f, 1e-3f), "a restored actor keeps its health (%f), max %f", game.actors[g1].health, game.actors[g1].max_body);
    /* a health set before the link (CAMP_ACTOR_HEALTH, level.c) survives it */
    gameplay_init(&game, 1, 6);
    int g2 = gameplay_spawn(&game, 9, 1, 1, GP_GRUNT, GP_COVENANT, where, 0);
    game.actors[g2].health = 12.0f; game.actors[g2].variant_tag = wpn_variant_at((unsigned)grunt_major)->variant_tag;
    gameplay_set_actor_variant_tag(&game, g2, game.actors[g2].variant_tag);
    CHECK(game.actors[g2].health == 12.0f && game.actors[g2].max_body == 60.0f, "a scripted health is kept by the link");
    gameplay_init(&game, 1, 6);
    g2 = gameplay_spawn(&game, 9, 1, 1, GP_GRUNT, GP_COVENANT, where, 0);
    game.actors[g2].variant_tag = wpn_variant_at((unsigned)grunt_major)->variant_tag;
    ticks(1, NULL);
    CHECK(game.actors[g2].vlink == GP_VLINK_LINKED && game.actors[g2].max_body == 60.0f, "a variant tag set after the spawn links on the first update");
}

/* ---- one hit on the player: exact numbers per difficulty ---- */
static void player_hit_table(void) {
    pfixture_t pf = {0};
    gameplay_world_t pw = pworld(&pf);
    bind_weapon_tables();
    int marine = find_variant(GP_MARINE, 10.0f, 0.6f), elite_minor = find_variant(GP_ELITE, 5.0f, 0.5f), grunt_minor = find_variant(GP_GRUNT, 5.0f, 0.5f);
    const wpn_projectile_def_t *ar = weapon_projectile(def_of(WPN_RIFLE, 0));
    const wpn_projectile_def_t *pr = weapon_projectile(def_of(WPN_PLASMA_RIFLE, 0));
    const wpn_projectile_def_t *pp = weapon_projectile(def_of(WPN_PLASMA_PISTOL, 0));
    CHECK(ar && pr && pp, "a10 projectiles");
    if (!ar || !pr || !pp) return;
    float cs = wpn_material_modifier(pr, WPN_MAT_CYBORG_ENERGY_SHIELD), ca = wpn_material_modifier(pr, WPN_MAT_CYBORG);
    CHECK(cs == 2.0f && ca == 0.5f, "the plasma rifle bolt: cyborg shield x2.0, cyborg armor x0.5 (%f %f)", cs, ca);
    CHECK(pr->impact_lo == 12.0f && pr->impact_hi == 14.0f, "the plasma rifle bolt is 12..14 (%f %f)", pr->impact_lo, pr->impact_hi);
    CHECK(ar->impact_lo == 10.0f && ar->impact_hi == 10.0f, "the assault rifle bullet is 10");
    for (int d = 0; d < 4; d++) {
        float dmg = wpn_difficulty(WPN_DIFF_ENEMY_DAMAGE, d), pool = 75.0f * wpn_difficulty(WPN_DIFF_FRIEND_SHIELD, d);
        /* an elite's plasma rifle bolt (weapon damage modifier 0.5) on the shield: avg 13 x 0.5 x enemy damage x 2.0; Normal 13, Legendary 23.4 */
        double sum = 0; const int n = 120;
        float lo = 1e9f, hi = 0;
        for (int i = 0; i < n; i++) {
            gameplay_init(&game, (unsigned)d, 100 + (uint32_t)i);
            float where[3] = {1.2f, 0, 0};
            int e = spawn_variant(elite_minor, 1, GP_COVENANT, where, 3.14159f);
            game.actors[e].fire.damage_mod = wpn_ai_fire_at((unsigned)elite_minor)->weapon_damage_modifier;
            float muzzle[3] = {0.9f, 0, 0.35f}, aim[3] = {-1, 0, 0};
            gameplay_fire_projectile(&game, def_of(WPN_PLASMA_RIFLE, 0), muzzle, aim, e, GP_TARGET_NONE);
            pticks(3, &pw);
            float loss = shield_raw();
            sum += loss; if (loss < lo) lo = loss; if (loss > hi) hi = loss;
            if (i == 0) CHECK(game.player.health == 100.0f, "the shield took it all");
        }
        float mean = (float)(sum / n), expect = 13.0f * 0.5f * dmg * cs;
        CHECK(lo >= pr->impact_min * 0.5f * dmg * cs - 1e-3f && hi <= 14.0f * 0.5f * dmg * cs + 1e-3f, "bolt on the shield within the roll at %d (%f..%f)", d, lo, hi);
        CHECK(NEAR(mean, expect, expect * 0.04f), "elite minor bolt on the player's shield at %d: mean %f vs %f (percent of %f: %.1f)", d, mean, expect, pool, mean / pool * 100.0f);
        if (d == 1) CHECK(NEAR(expect, 13.0f, 1e-3f), "Normal: 13 on the shield");
        if (d == 3) CHECK(NEAR(expect, 23.4f, 1e-3f), "Legendary: 23.4 on the shield");
        /* without the shield (the tutorial's second part): the body takes avg 13 x 0.5 x enemy x 0.5: Normal 3.25 */
        sum = 0;
        for (int i = 0; i < n; i++) {
            gameplay_init(&game, (unsigned)d, 100 + (uint32_t)i);
            gameplay_set_player_max(&game, 75.0f, 0.0f);
            float where[3] = {1.2f, 0, 0};
            int e = spawn_variant(elite_minor, 1, GP_COVENANT, where, 3.14159f);
            game.actors[e].fire.damage_mod = 0.5f;
            float muzzle[3] = {0.9f, 0, 0.35f}, aim[3] = {-1, 0, 0};
            gameplay_fire_projectile(&game, def_of(WPN_PLASMA_RIFLE, 0), muzzle, aim, e, GP_TARGET_NONE);
            pticks(3, &pw);
            sum += body_raw();
        }
        mean = (float)(sum / n); expect = 13.0f * 0.5f * dmg * ca;
        CHECK(NEAR(mean, expect, expect * 0.04f), "elite minor bolt on the body at %d: mean %f vs %f", d, mean, expect);
        if (d == 1) CHECK(NEAR(expect, 3.25f, 1e-3f), "Normal: 3.25 on the body");
    }
    /* a grunt's plasma pistol bolt (modifier 0.5, avg 18): shield and body 0.6 each in the bin: Normal 5.4, Legendary 9.72 per hit */
    float ps = wpn_material_modifier(pp, WPN_MAT_CYBORG_ENERGY_SHIELD), pa = wpn_material_modifier(pp, WPN_MAT_CYBORG);
    for (int d = 0; d < 4; d += 3) {
        double sum = 0; const int n = 120;
        for (int i = 0; i < n; i++) {
            gameplay_init(&game, (unsigned)d, 300 + (uint32_t)i);
            float where[3] = {1.2f, 0, 0};
            int e = spawn_variant(grunt_minor, 1, GP_COVENANT, where, 3.14159f);
            game.actors[e].fire.damage_mod = 0.5f;
            float muzzle[3] = {0.9f, 0, 0.35f}, aim[3] = {-1, 0, 0};
            gameplay_fire_projectile(&game, def_of(WPN_PLASMA_PISTOL, 0), muzzle, aim, e, GP_TARGET_NONE);
            pticks(3, &pw);
            sum += shield_raw();
        }
        float mean = (float)(sum / n), expect = (pp->impact_lo + pp->impact_hi) * 0.5f * 0.5f * wpn_difficulty(WPN_DIFF_ENEMY_DAMAGE, d) * ps;
        CHECK(NEAR(mean, expect, expect * 0.05f), "grunt minor bolt on the shield at %d: %f vs %f (mods %f %f)", d, mean, expect, ps, pa);
        if (d == 1) CHECK(NEAR(expect, 5.4f, 0.2f), "Normal: about 5.4");
    }
    /* a hostile marine's assault rifle bullet (exact, 10 flat x 0.6): shield and body through the cyborg's materials; the legs take 0.8 */
    const wpn_body_t *bt = wpn_player_body();
    float arm = wpn_material_modifier(ar, WPN_MAT_CYBORG), asm_ = wpn_material_modifier(ar, WPN_MAT_CYBORG_ENERGY_SHIELD);
    for (int d = 0; d < 4; d++) {
        float dmg = wpn_difficulty(WPN_DIFF_ENEMY_DAMAGE, d);
        gameplay_init(&game, (unsigned)d, 400);
        float where[3] = {3, 0, 0};
        int m = spawn_variant(marine, 1, GP_COVENANT, where, 3.14159f);
        game.actors[m].fire.damage_mod = 0.6f;
        float torso[3] = {3, 0, 0.375f}, aim[3] = {-1, 0, 0};
        int mi = wpn_body_band_material(bt, WPN_VIEW_FRONT, 0.5f);
        const wpn_body_material_t *mat = wpn_body_material(bt, (unsigned)mi);
        gameplay_hitscan_def(&game, def_of(WPN_RIFLE, 0), torso, aim, m, &pw, NULL);
        float expect = 10.0f * 0.6f * dmg * mat->shield_mult * asm_;
        CHECK(NEAR(shield_raw(), expect, 1e-3f), "marine bullet on the shield at %d: %f vs %f", d, shield_raw(), expect);
        gameplay_init(&game, (unsigned)d, 401);
        gameplay_set_player_max(&game, 75.0f, 0.0f);
        m = spawn_variant(marine, 1, GP_COVENANT, where, 3.14159f);
        game.actors[m].fire.damage_mod = 0.6f;
        gameplay_hitscan_def(&game, def_of(WPN_RIFLE, 0), torso, aim, m, &pw, NULL);
        expect = 10.0f * 0.6f * dmg * mat->body_mult * arm;
        CHECK(NEAR(body_raw(), expect, 1e-3f), "marine bullet on the body at %d: %f vs %f", d, body_raw(), expect);
        /* the legs (below 0.345 of the height): body multiplier 0.8 */
        gameplay_init(&game, (unsigned)d, 402);
        gameplay_set_player_max(&game, 75.0f, 0.0f);
        m = spawn_variant(marine, 1, GP_COVENANT, where, 3.14159f);
        game.actors[m].fire.damage_mod = 0.6f;
        float low[3] = {3, 0, 0.12f};
        int li = wpn_body_band_material(bt, WPN_VIEW_FRONT, 0.12f / 0.75f);
        const wpn_body_material_t *leg = wpn_body_material(bt, (unsigned)li);
        gameplay_hitscan_def(&game, def_of(WPN_RIFLE, 0), low, aim, m, &pw, NULL);
        expect = 10.0f * 0.6f * dmg * leg->body_mult * arm;
        CHECK(leg->body_mult == 0.8f && NEAR(body_raw(), expect, 1e-3f), "marine bullet on the legs at %d: %f vs %f", d, body_raw(), expect);
    }
    /* Normal is not Legendary: the same elite bolt hurts 1.8 times as much on Legendary */
    CHECK(wpn_difficulty(WPN_DIFF_ENEMY_DAMAGE, 3) / wpn_difficulty(WPN_DIFF_ENEMY_DAMAGE, 1) == 1.8f, "Legendary / Normal = 1.8");
    /* falling and scripted damage: not scaled by the enemy-damage row nor by the friend vitality row (damage.c:842, :1186) */
    float first_health = 0, first_shield = 0;
    for (int d = 0; d < 4; d++) {
        gameplay_init(&game, (unsigned)d, 5);
        gameplay_damage_player(&game, 30.0f, NULL);
        if (d == 0) { first_health = game.player.health; first_shield = game.player.shield; }
        CHECK(game.player.health == first_health && game.player.shield == first_shield && NEAR(game.player.shield, 60.0f, 1e-3f) && game.player.health == 100.0f,
              "a 30 point fall takes 40 percent of the unscaled shield at %d (%f)", d, game.player.shield);
        gameplay_init(&game, (unsigned)d, 5);
        gameplay_damage_player(&game, 75.0f + 30.0f, NULL);
        CHECK(game.player.shield == 0.0f && NEAR(game.player.health, 60.0f, 1e-3f), "75 shield then 30 body, unscaled, at %d (%f)", d, game.player.health);
    }
}

/* ---- marines hit by covenant and by the player; covenant hit by covenant ---- */
static void ally_and_friendly_hits(void) {
    pfixture_t pf = {0};
    gameplay_world_t pw = pworld(&pf);
    bind_weapon_tables();
    int marine = find_variant(GP_MARINE, 10.0f, 0.6f), elite_minor = find_variant(GP_ELITE, 5.0f, 0.5f), grunt_minor = find_variant(GP_GRUNT, 5.0f, 0.5f);
    const wpn_projectile_def_t *ar = weapon_projectile(def_of(WPN_RIFLE, 0));
    float shield_loss[4], body_loss[4], player_loss_[4], grunt_loss[4];
    for (int d = 0; d < 4; d++) {
        /* an elite's AR-style bullet on a marine: scaled by the enemy-damage row like a shot at the player (damage.c:1526 tests the attacker) */
        gameplay_init(&game, (unsigned)d, 7);
        float mpos[3] = {3, 0, 0}, epos[3] = {8, 0, 0};
        int m = spawn_variant(marine, 1, GP_HUMAN, mpos, 0);
        int e = spawn_variant(elite_minor, 2, GP_COVENANT, epos, 3.14159f);
        game.actors[e].fire.damage_mod = 0.5f;
        float muzzle[3] = {8, 0, 0.2f}, aim[3] = {-1, 0, 0};
        float s0 = game.actors[m].shield, b0 = game.actors[m].health;
        gameplay_hitscan_def(&game, def_of(WPN_RIFLE, 0), muzzle, aim, e, &pw, NULL);
        shield_loss[d] = s0 - game.actors[m].shield; body_loss[d] = b0 - game.actors[m].health;
        /* the player's own bullet on a marine, with friendly fire on: no row at all */
        gameplay_init(&game, (unsigned)d, 8);
        game.friendly_fire = 1;
        m = spawn_variant(marine, 1, GP_HUMAN, mpos, 0);
        float eye_[3] = {0, 0, 0.2f}, fwd[3] = {1, 0, 0};
        s0 = game.actors[m].shield;
        gameplay_hitscan_def(&game, def_of(WPN_RIFLE, 0), eye_, fwd, -1, &pw, NULL);
        player_loss_[d] = s0 - game.actors[m].shield;
        /* a grunt hit by an elite (friendly fire): the enemy-damage row is multiplied in and divided out again (damage.c:1212-1218) */
        gameplay_init(&game, (unsigned)d, 9);
        game.friendly_fire = 1;
        float gpos[3] = {3, 0, 0};
        int gr = spawn_variant(grunt_minor, 1, GP_COVENANT, gpos, 0);
        e = spawn_variant(elite_minor, 2, GP_COVENANT, epos, 3.14159f);
        game.actors[e].fire.damage_mod = 0.5f;
        b0 = game.actors[gr].health;
        gameplay_hitscan_def(&game, def_of(WPN_RIFLE, 0), muzzle, aim, e, &pw, NULL);
        grunt_loss[d] = b0 - game.actors[gr].health;
    }
    for (int d = 0; d < 4; d++) {
        float row = wpn_difficulty(WPN_DIFF_ENEMY_DAMAGE, d);
        CHECK(shield_loss[1] > 0.0f && NEAR(shield_loss[d], shield_loss[1] * row, 1e-3f), "marine shield loss from an elite at %d = Normal x %.1f (%f)", d, row, shield_loss[d]);
        CHECK(body_loss[1] > 0.0f && NEAR(body_loss[d], body_loss[1] * row, 1e-3f), "marine body loss from an elite (shield leak) at %d = Normal x %.1f (%f)", d, row, body_loss[d]);
        CHECK(player_loss_[d] > 0.0f && NEAR(player_loss_[d], player_loss_[0], 1e-4f), "the player's bullet on a marine is unscaled at %d (%f)", d, player_loss_[d]);
        CHECK(grunt_loss[d] > 0.0f && NEAR(grunt_loss[d], grunt_loss[1], 1e-4f), "an elite's bullet on a grunt nets x1.0 at %d (%f)", d, grunt_loss[d]);
    }
    /* the player's bullet is 10 flat: (1 - leak) x 10 x the shield multiplier x the AR's modifier for the marine's shield material, on the shield
     * (the struck band at 0.2 / 0.6 of the marine), and the leak goes to the body */
    const wpn_ai_fire_t *mf = wpn_ai_fire_at((unsigned)marine);
    const wpn_body_t *mb = wpn_body_at(mf->body);
    const wpn_damage_def_t *def = wpn_projectile_damage(ar, WPN_DAMAGE_IMPACT);
    const wpn_body_material_t *mat = wpn_body_material(mb, (unsigned)wpn_body_band_material(mb, WPN_VIEW_BACK, 0.2f / 0.6f));
    float expect = (1.0f - mat->shield_leak) * 10.0f * mat->shield_mult * wpn_damage_material_modifier(def, mb->shield_material_type);
    CHECK(mb && mb->max_shield == 50.0f && mf->shield_vitality == 45.0f && mat->shield_leak == 0.2f, "marine: coll 50 / 50, variant 60 / 45, shield leak 0.2");
    CHECK(NEAR(player_loss_[1], expect, 1e-3f), "the player's bullet takes %f of a marine's shield (expected %f)", player_loss_[1], expect);
    /* the leak: damage that skips the shield goes to the body (0.2 of the elite's 10 x 0.5, through the body material struck at 0.2 / 0.6) */
    const wpn_body_material_t *front = wpn_body_material(mb, (unsigned)wpn_body_band_material(mb, WPN_VIEW_FRONT, 0.2f / 0.6f));
    float leak_expect = 10.0f * 0.5f * front->shield_leak * front->body_mult * wpn_damage_material_modifier(def, front->type);
    CHECK(body_loss[1] > 0.0f && NEAR(body_loss[1], leak_expect, 1e-3f), "a marine's body takes the leak: %f vs %f", body_loss[1], leak_expect);
}

/* ---- headshots (damage.c:1238-1268) ---- */
static int head_kill(unsigned weapon_kind, int variant, float z_fraction, float yaw, int *flagged, float *health) {
    pfixture_t pf = {0};
    gameplay_world_t pw = pworld(&pf);
    gameplay_init(&game, 1, 77);
    game.player.invulnerable = 1;
    float where[3] = {3, 0, 0};
    int a = spawn_variant(variant, 1, GP_COVENANT, where, yaw);
    gameplay_actor_t *act = &game.actors[a];
    float muzzle[3] = {0, 0, gameplay_actor_pill_height(act) * z_fraction};   /* the bands are fractions of the tag's standing height */
    float dir[3] = {1, 0, 0};
    gameplay_hitscan_def(&game, def_of(weapon_kind, 0), muzzle, dir, -1, &pw, NULL);
    *flagged = (act->death_flags & GP_HITF_KILLED_INSTANTLY) != 0;
    *health = act->health;
    return act->state == GP_DEAD;
}

static void headshots(void) {
    pfixture_t pf = {0};
    gameplay_world_t pw = pworld(&pf);
    bind_weapon_tables();
    int grunt_major = find_variant(GP_GRUNT, 6.0f, 0.5f), elite_minor = find_variant(GP_ELITE, 5.0f, 0.5f), marine = find_variant(GP_MARINE, 10.0f, 0.6f);
    int flagged;
    float health;
    /* a pistol round into a grunt's head from the front: dead at once, even with 60 points of body left; the same round into the gut is not */
    const wpn_body_t *gb = wpn_body_at(wpn_ai_fire_at((unsigned)grunt_major)->body);
    int hm = gb->head_material;
    CHECK(hm != 0xFF && (wpn_body_material(gb, (unsigned)hm)->flags & WPN_MATERIAL_HEAD), "the grunt has a head material");
    float head_z = 0.0f;   /* a fraction of the grunt: above the front head band's start */
    for (int i = 0; i < gb->band_count[WPN_VIEW_FRONT]; i++) if (gb->bands[WPN_VIEW_FRONT][i].material == hm) head_z = gb->bands[WPN_VIEW_FRONT][i].z_lo;
    CHECK(head_z > 0.5f && head_z < 0.9f, "the grunt's front head band starts at %f", head_z);
    CHECK(head_kill(WPN_PISTOL, grunt_major, head_z + 0.05f, 3.14159265f, &flagged, &health) && flagged && health == 0, "pistol headshot: an instant kill");
    CHECK(game.actors[0].death_flags & GP_HITF_KILLED_INSTANTLY, "recorded in the death flags");
    CHECK(!head_kill(WPN_PISTOL, grunt_major, 0.25f, 3.14159265f, &flagged, &health) && !flagged && health > 0, "pistol into the gut: just damage (%f)", health);
    CHECK(!head_kill(WPN_RIFLE, grunt_major, head_z + 0.05f, 3.14159265f, &flagged, &health), "an assault rifle head hit does not kill (no headshot flag on its bullet)");
    CHECK(!wpn_can_cause_headshots(weapon_projectile(def_of(WPN_RIFLE, 0))) && wpn_can_cause_headshots(weapon_projectile(def_of(WPN_PISTOL, 0))), "only the pistol bullet carries the flag");
    CHECK(!head_kill(WPN_PLASMA_RIFLE, grunt_major, head_z + 0.05f, 3.14159265f, &flagged, &health), "nor does a plasma bolt hit by hitscan (0x804 is the multiplayer bit)");
    /* the shield blocks it: the elite's head hit is a shield hit; with the shield gone the next head hit kills */
    gameplay_init(&game, 1, 78);
    game.player.invulnerable = 1;
    float where[3] = {3, 0, 0};
    int e = spawn_variant(elite_minor, 1, GP_COVENANT, where, 3.14159265f);
    const wpn_body_t *eb = wpn_body_at(wpn_ai_fire_at((unsigned)elite_minor)->body);
    float elite_head = 0.0f;
    for (int i = 0; i < eb->band_count[WPN_VIEW_FRONT]; i++) if (eb->bands[WPN_VIEW_FRONT][i].material == eb->head_material) elite_head = eb->bands[WPN_VIEW_FRONT][i].z_lo;
    float muzzle[3] = {0, 0, gameplay_actor_pill_height(&game.actors[e]) * (elite_head + 0.04f)}, dir[3] = {1, 0, 0};
    gameplay_hitscan_def(&game, def_of(WPN_PISTOL, 0), muzzle, dir, -1, &pw, NULL);
    CHECK(game.actors[e].state != GP_DEAD && game.actors[e].shield < game.actors[e].max_shield && game.actors[e].health == game.actors[e].max_body,
          "a pistol head hit on a shielded elite is stopped by the shield (shield %f)", game.actors[e].shield);
    game.actors[e].shield = 0.0f;
    gameplay_hitscan_def(&game, def_of(WPN_PISTOL, 0), muzzle, dir, -1, &pw, NULL);
    CHECK(game.actors[e].state == GP_DEAD && (game.actors[e].death_flags & GP_HITF_KILLED_INSTANTLY), "with the shield gone the head hit kills");
    /* a marine's shield leaks 0.2: the body gets damage, so a head hit kills through the shield */
    gameplay_init(&game, 1, 79);
    game.player.invulnerable = 1;
    int m = spawn_variant(marine, 1, GP_COVENANT, where, 3.14159265f);
    const wpn_body_t *mb = wpn_body_at(wpn_ai_fire_at((unsigned)marine)->body);
    float marine_head = 0.0f;
    for (int i = 0; i < mb->band_count[WPN_VIEW_FRONT]; i++) if (mb->bands[WPN_VIEW_FRONT][i].material == mb->head_material) marine_head = mb->bands[WPN_VIEW_FRONT][i].z_lo;
    float mmuzzle[3] = {0, 0, gameplay_actor_pill_height(&game.actors[m]) * (marine_head + 0.04f)};
    gameplay_hitscan_def(&game, def_of(WPN_PISTOL, 0), mmuzzle, dir, -1, &pw, NULL);
    CHECK(game.actors[m].state == GP_DEAD, "a marine's head hit kills through the leaking shield");
    /* never the player: a covenant pistol (a bullet that can headshot) on the cyborg's head does damage, not death */
    gameplay_init(&game, 1, 80);
    gameplay_set_player_max(&game, 75.0f, 0.0f);
    int e2 = spawn_variant(elite_minor, 1, GP_COVENANT, where, 3.14159265f);
    float over_head[3] = {3, 0, 0.74f}, back[3] = {-1, 0, 0};
    gameplay_hitscan_def(&game, def_of(WPN_PISTOL, 0), over_head, back, e2, &pw, NULL);
    CHECK(!game.player.dead && game.player.health < 100.0f && game.player.health > 0.0f, "a head hit on the player is damage only (%f)", game.player.health);
    /* a hit from behind a grunt: the baked bands have no head there (the methane tank covers it) */
    CHECK(!head_kill(WPN_PISTOL, grunt_major, head_z + 0.05f, 0.0f, &flagged, &health), "from behind the grunt's tank takes it (HYPOTHESIS of the bands, weapons.bin caveat)");
}

/* c40: the jackal's shield leaks everything on the head: a pistol or sniper head hit kills through it */
static void headshots_c40(void) {
    bind_weapon_tables();
    int jackal = -1;
    for (unsigned i = 0; i < wpn_variant_count(); i++) if (wpn_ai_fire_at(i)->gp_kind == GP_JACKAL && wpn_ai_fire_at(i)->shield_vitality > 100.0f) { jackal = (int)i; break; }
    CHECK(jackal >= 0, "c40 has a jackal");
    if (jackal < 0) return;
    const wpn_body_t *jb = wpn_body_at(wpn_ai_fire_at((unsigned)jackal)->body);
    const wpn_body_material_t *jh = wpn_body_material(jb, jb->head_material);
    CHECK(jh && jh->shield_leak == 1.0f, "the jackal's head leaks the whole shield (%f)", jh ? jh->shield_leak : -1.0f);
    float head_z = 0.0f;
    for (int i = 0; i < jb->band_count[WPN_VIEW_FRONT]; i++) if (jb->bands[WPN_VIEW_FRONT][i].material == jb->head_material) head_z = jb->bands[WPN_VIEW_FRONT][i].z_lo;
    int flagged;
    float health;
    CHECK(head_kill(WPN_PISTOL, jackal, head_z + 0.01f, 3.14159265f, &flagged, &health) && flagged, "pistol head hit kills a shielded jackal (band from %f)", head_z);
    if (weapon_trigger(WPN_SNIPER, 0)) {
        CHECK(head_kill(WPN_SNIPER, jackal, head_z + 0.01f, 3.14159265f, &flagged, &health) && flagged, "and so does the sniper rifle");
        CHECK(wpn_can_cause_headshots(weapon_projectile(def_of(WPN_SNIPER, 0))), "the sniper bullet carries the flag");
    } else puts("SKIP sniper head test: no sniper rifle in this weapons.bin");
}

/* ---- shield stun and recharge (damage.c:1009, :2080-2126), per difficulty ---- */
static void recharge_rules(void) {
    const wpn_body_t *cyborg = wpn_player_body();
    for (int d = 0; d < 4; d++) {
        float row = wpn_difficulty(WPN_DIFF_FRIEND_RECHARGE, d);
        gameplay_init(&game, (unsigned)d, 12);
        gameplay_damage_player(&game, 1000.0f, NULL);   /* far more than both pools: the shield is gone ... */
        game.player.health = 100.0f; game.player.dead = 0;   /* ... and the test keeps the unit alive */
        CHECK(game.player.shield == 0.0f && game.player.shield_stun == 180, "stun 6 s = 180 ticks (%u)", game.player.shield_stun);
        ticks(179, NULL);
        CHECK(game.player.shield == 0.0f, "no recharge during the stun at %d", d);
        /* a hit on the empty shield restarts the delay (damage.c:1009 shield_vitality == 0) */
        gameplay_damage_player(&game, 1.0f, NULL);
        CHECK(game.player.shield_stun == 180, "restarted by a hit while the shield is 0 (%u)", game.player.shield_stun);
        ticks(180, NULL);
        CHECK(game.player.shield == 0.0f, "still nothing at the end of the delay (the tick after it recharges)");
        ticks(1, NULL);
        float per_tick = cyborg->shield_recharge_velocity * row * 100.0f;
        CHECK(NEAR(game.player.shield, per_tick, 1e-4f), "then %f percent a tick at %d (%f)", per_tick, d, game.player.shield);
        ticks(1, NULL);
        CHECK(NEAR(game.player.shield, 2.0f * per_tick, 1e-4f), "linear");
        int full = 0;
        for (int t = 0; t < 2000 && game.player.shield < 100.0f; t++) { ticks(1, NULL); full = t + 2; }
        float seconds = (float)full / 30.0f;
        CHECK(NEAR(seconds, 4.0f / row, 0.12f), "a full recharge takes %f s at %d (OpenCE 8 / 4 / 2.67 / 2)", seconds, d);
    }
    /* every hit restarts the delay, not only the one that empties the shield */
    gameplay_init(&game, 1, 13);
    gameplay_damage_player(&game, 10.0f, NULL);
    ticks(100, NULL);
    CHECK(game.player.shield_stun == 80, "80 ticks of the delay left (%u)", game.player.shield_stun);
    gameplay_damage_player(&game, 10.0f, NULL);
    CHECK(game.player.shield_stun == 180, "a second hit restarts it");
    CHECK(NEAR(game.player.hurt_delay, 6.0f, 1e-3f), "hurt_delay mirrors it in seconds for the HUD");
    /* elite: stun 12 s, 1/300 of the maximum a tick x the enemy recharge row */
    for (int d = 0; d < 4; d += 3) {
        gameplay_init(&game, (unsigned)d, 14);
        float where[3] = {10, 0, 0};
        int e = spawn_variant(find_variant(GP_ELITE, 5.0f, 0.5f), 1, GP_COVENANT, where, 0);
        gameplay_actor_t *a = &game.actors[e];
        gameplay_damage_actor(&game, e, a->max_shield * 0.5f, NULL);
        CHECK(a->shield_stun == 360 && NEAR(a->shield, a->max_shield * 0.5f, 1e-3f), "elite stun 12 s (%u)", a->shield_stun);
        a->cooldown = 1.0e9f;
        ticks(360, NULL);
        CHECK(NEAR(a->shield, a->max_shield * 0.5f, 1e-3f), "no recharge during the stun");
        ticks(1, NULL);
        float expect = a->max_shield * 0.5f + a->max_shield / 300.0f * wpn_difficulty(WPN_DIFF_ENEMY_RECHARGE, d);
        CHECK(NEAR(a->shield, expect, 1e-3f), "then max / 300 x the enemy row at %d (%f vs %f)", d, a->shield, expect);
    }
}

/* ---- the fire model as a pure unit (src/ai_fire.h) ---- */
typedef struct { int clear; int calls; } lof_t;
static int lof_cb(void *user, const float to[3]) { lof_t *l = user; (void)to; l->calls++; return l->clear; }

static void fire_machine(void) {
    wpn_ai_fire_t p;
    memset(&p, 0, sizeof(p));
    p.rate_of_fire = 5.0f; p.projectile_error = 0.02f;
    p.first_burst_delay_lo = p.first_burst_delay_hi = 0.5f;
    p.burst_duration_lo = p.burst_duration_hi = 1.0f;
    p.burst_separation_lo = p.burst_separation_hi = 1.0f;
    p.burst_origin_radius = 0.3f; p.burst_return_lo = p.burst_return_hi = 0.2f;
    p.new_target_pattern_time = 5.0f;
    p.new_target = (wpn_ai_pattern_t){0.5f, 2.0f, 2.0f, 1.0f};
    ai_fire_t f; memset(&f, 0, sizeof(f));
    ai_fire_in_t in; memset(&in, 0, sizeof(in));
    in.p = &p; in.fire = 1;
    in.rows = (ai_fire_rows_t){1, 1, 1, 1, 1};
    in.target_ticks = 1000;
    in.head[2] = 0.3f; in.target[0] = 6.0f; in.target[2] = 0.3f;
    uint32_t rng = 12345u;
    lof_t lof = {1, 0};
    float aim[3];
    /* holding 15 ticks (0.5 s), then bursts of 30 ticks with a pull every 6, a pause of 30, and again */
    int pulls[200], n = 0;
    for (int t = 0; t < 200; t++) if (ai_fire_step(&f, &in, &rng, lof_cb, &lof, aim)) pulls[n++] = t;
    CHECK(n >= 8 && pulls[0] == 15, "the first pull comes when the 15 tick first burst delay is over (tick %d)", pulls[0]);
    CHECK(pulls[1] - pulls[0] == 6 && pulls[2] - pulls[1] == 6 && pulls[3] - pulls[2] == 6 && pulls[4] - pulls[3] == 6, "a pull every 30 / 5 = 6 ticks");
    CHECK(pulls[5] - pulls[4] > 30 && pulls[5] - pulls[4] < 45, "then the burst pause (%d ticks)", pulls[5] - pulls[4]);
    /* the rate: max(2, 30 / (rate x row)) */
    in.rows.rate_of_fire = 1.5f; p.rate_of_fire = 5.0f;
    memset(&f, 0, sizeof(f)); rng = 99u;
    n = 0;
    for (int t = 0; t < 60; t++) if (ai_fire_step(&f, &in, &rng, lof_cb, &lof, aim)) pulls[n++] = t;
    CHECK(n >= 3 && pulls[2] - pulls[1] == 4, "Legendary rate 7.5 / s: a pull every 4 ticks (%d)", n >= 3 ? pulls[2] - pulls[1] : -1);
    in.rows.rate_of_fire = 100.0f;
    memset(&f, 0, sizeof(f)); n = 0;
    for (int t = 0; t < 60; t++) if (ai_fire_step(&f, &in, &rng, lof_cb, &lof, aim)) pulls[n++] = t;
    CHECK(n >= 3 && pulls[2] - pulls[1] == 2, "never faster than every 2 ticks");
    /* (short)fast_ftol(30 / rate) rounds to nearest (cseries.h:335-343): rate 4 = 7.5 -> 8 ticks, 4.4 = 6.82 -> 7 (a truncation gave 7 and 6) */
    in.rows.rate_of_fire = 1.0f; p.rate_of_fire = 4.0f;
    memset(&f, 0, sizeof(f)); rng = 99u; n = 0;
    for (int t = 0; t < 60; t++) if (ai_fire_step(&f, &in, &rng, lof_cb, &lof, aim)) pulls[n++] = t;
    CHECK(n >= 3 && pulls[2] - pulls[1] == 8, "rate 4: rint(7.5) = a pull every 8 ticks (%d)", n >= 3 ? pulls[2] - pulls[1] : -1);
    p.rate_of_fire = 4.4f;
    memset(&f, 0, sizeof(f)); rng = 99u; n = 0;
    for (int t = 0; t < 60; t++) if (ai_fire_step(&f, &in, &rng, lof_cb, &lof, aim)) pulls[n++] = t;
    CHECK(n >= 3 && pulls[2] - pulls[1] == 7, "rate 4.4: rint(6.82) = a pull every 7 ticks (%d)", n >= 3 ? pulls[2] - pulls[1] : -1);
    p.rate_of_fire = 5.0f;
    in.rows.rate_of_fire = 1.0f;
    /* the weapon's own limit (items/weapons.c:1947-1993 can_fire_again, actor_combat.c:2382-2402): the AI pulls every 6 ticks and re-arms whether the weapon fired
     * or not; a weapon of 30 / 9 shots a second takes a pull 9 ticks after its shot at the earliest, so the pull at 6 is lost and the next shot is at 12 (was 9) */
    in.rof_initial = in.rof_final = 30.0f / 9.0f; in.rof_accel = in.rof_decel = 255;
    memset(&f, 0, sizeof(f)); n = 0;
    for (int t = 0; t < 80; t++) if (ai_fire_step(&f, &in, &rng, lof_cb, &lof, aim)) pulls[n++] = t;
    CHECK(n >= 3 && pulls[2] - pulls[1] == 12, "a slower weapon loses the pulls it cannot take: every 12 ticks (%d)", n >= 3 ? pulls[2] - pulls[1] : -1);
    /* her report 2026-11-05 (d20 elite major plasma rifle): AI 7 / s = a pull every 4 ticks, trigger 7 -> 10 / s ramping +0.019 a down tick, -0.133 an up tick:
     * three up ticks a pull keep the runtime rate at 0, 30 / 7 = 4.3 ticks, so every second pull is lost: a shot every 8 ticks (the old max(4, 3) gave 4) */
    p.rate_of_fire = 7.0f;
    in.rof_initial = 7.0f; in.rof_final = 10.0f; in.rof_accel = 5; in.rof_decel = 34;
    memset(&f, 0, sizeof(f)); n = 0;
    for (int t = 0; t < 80; t++) if (ai_fire_step(&f, &in, &rng, lof_cb, &lof, aim)) pulls[n++] = t;
    CHECK(n >= 3 && pulls[2] - pulls[1] == 8, "elite major plasma rifle: a shot every 8 ticks (%d)", n >= 3 ? pulls[2] - pulls[1] : -1);
    /* her d40 report 2026-11-05 (Elite Spec Ops with the plasma rifle "shoot every tick"): the d40 variant's numbers (actv rate 10, burst 0.75-1.1 s, pause 0.5-0.7 s,
     * moving pattern {0, 0.75, 0.75, 2}, new target {0.75, 1.5, 0.75, 2}) on the plasma rifle trigger (7 -> 10 / s, +5 / -34 per 255 a tick), 300 ticks on every difficulty
     * row (rate x 0.8 / 1 / 1.2 / 1.5), still and moving: at most 60 shots (the old max() model gave 10 a second inside a burst, about 180 here; the new model 26-45, the Easy moving row the most: its pause is x0.75), no gap under 4 ticks, a burst pause of 15+ */
    {
        wpn_ai_fire_t sp; memset(&sp, 0, sizeof(sp));
        sp.rate_of_fire = 10.0f; sp.projectile_error = 0.01309f; sp.first_burst_delay_hi = 0.25f;
        sp.target_track_fraction = 1.0f; sp.target_lead_fraction = 0.9f; sp.burst_origin_radius = 0.2f; sp.burst_origin_angle = 0.0873f;
        sp.burst_return_lo = 0.2f; sp.burst_return_hi = 0.3f; sp.burst_return_angle = 0.1396f;
        sp.burst_duration_lo = 0.75f; sp.burst_duration_hi = 1.1f; sp.burst_separation_lo = 0.5f; sp.burst_separation_hi = 0.7f;
        sp.new_target = (wpn_ai_pattern_t){0.75f, 1.5f, 0.75f, 2.0f}; sp.moving = (wpn_ai_pattern_t){0.0f, 0.75f, 0.75f, 2.0f};
        const float rate_row[4] = {0.8f, 1.0f, 1.2f, 1.5f};
        int worst_shots = 0, worst_gap = 999, longest_pause = 0;
        for (int moving = 0; moving < 2; moving++) for (int d = 0; d < 4; d++) {
            ai_fire_in_t si; memset(&si, 0, sizeof(si));
            si.p = &sp; si.fire = 1; si.moving = moving; si.target_ticks = 1000;
            si.rows = (ai_fire_rows_t){rate_row[d], 1, 1, 1, 1};
            si.rof_initial = 7.0f; si.rof_final = 10.0f; si.rof_accel = 5; si.rof_decel = 34;
            si.head[2] = 0.3f; si.target[0] = 6.0f; si.target[2] = 0.3f;
            ai_fire_t sf; memset(&sf, 0, sizeof(sf));
            uint32_t srng = 12345u + (uint32_t)(moving * 4 + d);
            int shots = 0, last = -1;
            for (int t = 0; t < 300; t++) {
                if (!ai_fire_step(&sf, &si, &srng, lof_cb, &lof, aim)) continue;
                if (last >= 0) { if (t - last < worst_gap) worst_gap = t - last; if (t - last > longest_pause) longest_pause = t - last; }
                last = t; shots++;
            }
            if (shots > worst_shots) worst_shots = shots;
        }
        CHECK(worst_shots <= 60, "Spec Ops plasma rifle: at most 60 shots in 300 ticks on every difficulty, still or moving (%d)", worst_shots);
        CHECK(worst_gap >= 4, "Spec Ops plasma rifle: never a shot under 4 ticks after the last (%d)", worst_gap);
        CHECK(longest_pause >= 15, "Spec Ops plasma rifle: a burst pause of 15+ ticks (%d)", longest_pause);
    }
    /* rate 0 (the trigger held every bursting tick): the needler ramps 3 -> 10 / s (+0.067 a tick): 10 ticks, then faster to 3 */
    p.rate_of_fire = 0.0f;
    in.rof_initial = 3.0f; in.rof_final = 10.0f; in.rof_accel = 17; in.rof_decel = 57;
    memset(&f, 0, sizeof(f)); n = 0;
    for (int t = 0; t < 60; t++) if (ai_fire_step(&f, &in, &rng, lof_cb, &lof, aim)) pulls[n++] = t;
    CHECK(n >= 6 && pulls[1] - pulls[0] > pulls[5] - pulls[4] && pulls[5] - pulls[4] == 3, "a held needler ramps up to a shot every 3 ticks (%d then %d)", n >= 6 ? pulls[1] - pulls[0] : -1, n >= 6 ? pulls[5] - pulls[4] : -1);
    p.rate_of_fire = 5.0f;
    in.rof_initial = in.rof_final = 0.0f; in.rof_accel = in.rof_decel = 0;
    in.min_interval = 0;
    /* a rate of 0: the trigger is down every tick and the weapon limits it; a weapon with no limit either takes 2 ticks a shot (F-AI-FIRE-FLOOR, ai_fire.h AIF_FLOOR_TICKS) */
    p.rate_of_fire = 0.0f;
    memset(&f, 0, sizeof(f)); n = 0;
    for (int t = 0; t < 40; t++) if (ai_fire_step(&f, &in, &rng, lof_cb, &lof, aim)) pulls[n++] = t;
    CHECK(n >= 5 && pulls[2] - pulls[1] == 2 && pulls[3] - pulls[2] == 2, "rate 0, no weapon limit: every 2 ticks (the floor)");
    p.rate_of_fire = 5.0f;
    /* a charging trigger (the Hunter's fuel rod, items/weapons.c:2920-3067, 3283, 3425; ai_fire.h header): rate 0 would pull every tick and the trigger rate
     * 10 / s every 3, but the weapon charges 37 ticks and then shoots once per cycle of charge + 1 + interval = 41 ticks while the trigger stays down; the first
     * press shoots nothing. A burst of 60 ticks holds it for one shot. Bounded by the weapon cycle, not by the rate. */
    p.rate_of_fire = 0.0f;
    p.first_burst_delay_lo = p.first_burst_delay_hi = 1.0f;
    p.burst_duration_lo = p.burst_duration_hi = 2.0f;
    p.burst_separation_lo = p.burst_separation_hi = 2.0f;
    in.min_interval = 3; in.charge_ticks = 37;
    memset(&f, 0, sizeof(f)); rng = 7u; n = 0;
    for (int t = 0; t < 600; t++) if (ai_fire_step(&f, &in, &rng, lof_cb, &lof, aim)) pulls[n++] = t;
    CHECK(n >= 4 && n <= 6, "Hunter fuel rod: one shot per 2 s burst cycle, %d in 20 s (not 10 a second)", n);
    CHECK(n >= 2 && pulls[1] - pulls[0] >= 110 && pulls[1] - pulls[0] <= 130, "its shots are one burst + one pause apart: 60 + 60 ticks (%d)", n >= 2 ? pulls[1] - pulls[0] : -1);
    CHECK(pulls[0] == 30 + 40, "the first shot is a whole 41 tick cycle into the first burst, not at its start (tick %d)", pulls[0]);
    /* a burst shorter than the cycle shoots nothing: the 41st tick is never reached (exactly 41 ticks is the first shot) */
    p.burst_duration_lo = p.burst_duration_hi = 40.0f / 30.0f;
    memset(&f, 0, sizeof(f)); rng = 7u; n = 0;
    for (int t = 0; t < 600; t++) if (ai_fire_step(&f, &in, &rng, lof_cb, &lof, aim)) pulls[n++] = t;
    CHECK(n == 0, "a trigger held 40 ticks, one short of the 41 tick cycle, fires nothing (%d)", n);
    p.burst_duration_lo = p.burst_duration_hi = 41.0f / 30.0f;
    memset(&f, 0, sizeof(f)); rng = 7u; n = 0;
    for (int t = 0; t < 600; t++) if (ai_fire_step(&f, &in, &rng, lof_cb, &lof, aim)) pulls[n++] = t;
    CHECK(n >= 1 && pulls[0] == 30 + 40, "a trigger held exactly 41 ticks fires once (%d)", n);
    /* a long burst shoots every cycle: 100 ticks = two shots, 41 ticks apart */
    p.burst_duration_lo = p.burst_duration_hi = 100.0f / 30.0f;
    memset(&f, 0, sizeof(f)); rng = 7u; n = 0;
    for (int t = 0; t < 135; t++) if (ai_fire_step(&f, &in, &rng, lof_cb, &lof, aim)) pulls[n++] = t;
    CHECK(n == 2 && pulls[1] - pulls[0] == 41, "a 100 tick burst: two shots a cycle (41 ticks) apart (%d)", n);
    p.burst_duration_lo = p.burst_duration_hi = 2.0f;
    /* the firing decision lost, or the line blocked, lets go of the trigger: the cycle starts over, nothing is shot for the released charge */
    memset(&f, 0, sizeof(f)); rng = 7u; n = 0;
    for (int t = 0; t < 120; t++) { in.fire = t < 60; if (ai_fire_step(&f, &in, &rng, lof_cb, &lof, aim)) pulls[n++] = t; }
    in.fire = 1;
    CHECK(n == 0, "the firing decision lost at tick 60, before the cycle ended (tick 70): no shot (%d)", n);
    memset(&f, 0, sizeof(f)); rng = 7u; n = 0;
    for (int t = 0; t < 120; t++) { in.fire = t < 80; if (ai_fire_step(&f, &in, &rng, lof_cb, &lof, aim)) pulls[n++] = t; }
    in.fire = 1;
    CHECK(n == 1 && pulls[0] == 70, "lost after the shot at tick 70: that one shot only (%d)", n);
    memset(&f, 0, sizeof(f)); rng = 7u; n = 0;
    for (int t = 0; t < 120; t++) { lof.clear = !(t >= 50 && t < 60); if (ai_fire_step(&f, &in, &rng, lof_cb, &lof, aim)) pulls[n++] = t; }
    lof.clear = 1;
    CHECK(n == 0, "a blocked line at ticks 50-59 lets go of the trigger (actors.c:2149): the cycle restarts and the burst ends first, no shot (%d); held on, the shot would come at tick 80", n);
    in.min_interval = 0; in.charge_ticks = 0;
    p.rate_of_fire = 5.0f;
    p.first_burst_delay_lo = p.first_burst_delay_hi = 0.5f;
    p.burst_duration_lo = p.burst_duration_hi = 1.0f;
    p.burst_separation_lo = p.burst_separation_hi = 1.0f;
    /* the new-target pattern: duration x0.5 (15 ticks), separation x2, rate x2 (3 ticks) */
    in.target_ticks = 0;
    memset(&f, 0, sizeof(f)); n = 0;
    for (int t = 0; t < 100; t++) if (ai_fire_step(&f, &in, &rng, lof_cb, &lof, aim)) pulls[n++] = t;
    CHECK(f.flags & AIF_F_NEW_TARGET, "a target younger than the pattern time starts the new target pattern");
    CHECK(n >= 4 && pulls[2] - pulls[1] == 3, "its rate modifier 2: a pull every 3 ticks (%d)", n >= 3 ? pulls[2] - pulls[1] : -1);
    in.target_ticks = 5 * 30;   /* the pattern lasts new_target_time x the difficulty's delay row */
    in.rows.new_target_delay = 0.3f;
    memset(&f, 0, sizeof(f)); n = 0;
    for (int t = 0; t < 40; t++) ai_fire_step(&f, &in, &rng, lof_cb, &lof, aim);
    CHECK(!(f.flags & AIF_F_NEW_TARGET), "Legendary's 0.3 new target delay: 150 ticks is already past 1.5 s of pattern");
    in.rows.new_target_delay = 1.0f; in.target_ticks = 1000;
    /* a blocked line of fire: nothing pulled, the burst timer waits */
    memset(&f, 0, sizeof(f)); rng = 5u;
    lof.clear = 0;
    n = 0;
    for (int t = 0; t < 120; t++) if (ai_fire_step(&f, &in, &rng, lof_cb, &lof, aim)) n++;
    CHECK(n == 0 && f.state == AIF_BURSTING, "blocked: no pull and the burst does not end");
    lof.clear = 1;
    for (int t = 0; t < 12; t++) if (ai_fire_step(&f, &in, &rng, lof_cb, &lof, aim)) n++;
    CHECK(n >= 1, "and fires when the line opens");
    /* no decision to fire: back to none, and the first burst delay again */
    in.fire = 0;
    ai_fire_step(&f, &in, &rng, lof_cb, &lof, aim);
    CHECK(f.state == AIF_NONE, "no fire decision: state none");
    in.fire = 1;
    ai_fire_step(&f, &in, &rng, lof_cb, &lof, aim);
    CHECK(f.state == AIF_HOLDING, "and holding again");
    /* the burst target: starts off the target by the origin radius and returns by the return length over the burst; deterministic */
    memset(&f, 0, sizeof(f)); rng = 321u;
    p.burst_origin_angle = 0.0f; p.burst_return_angle = 0.0f; p.target_track_fraction = 0.0f; p.target_lead_fraction = 0.0f;
    float first[3] = {0}, last[3] = {0}; int seen = 0;
    for (int t = 0; t < 70; t++) if (ai_fire_step(&f, &in, &rng, lof_cb, &lof, aim)) { if (!seen++) memcpy(first, aim, sizeof(first)); memcpy(last, aim, sizeof(last)); }
    float off0 = sqrtf((first[1] - in.target[1]) * (first[1] - in.target[1]) + (first[2] - in.target[2]) * (first[2] - in.target[2]));
    float off1 = sqrtf((last[1] - in.target[1]) * (last[1] - in.target[1]) + (last[2] - in.target[2]) * (last[2] - in.target[2]));
    CHECK(seen >= 3 && off0 > 0.2f && off0 < 0.31f && off1 < off0, "the burst starts %.3f off (radius 0.3) and comes back toward the target (%.3f)", off0, off1);
    CHECK(first[0] == 6.0f && fabsf(first[2] - 0.3f) < 1e-5f, "the offset is sideways (horizontal, perpendicular to the line to the target)");
    /* tracking: the burst origin moves toward the target's current position by the track fraction */
    float offset[2];
    for (int pass = 0; pass < 2; pass++) {
        memset(&f, 0, sizeof(f)); rng = 321u;
        p.target_track_fraction = pass ? 1.0f : 0.0f;
        float tgt[3] = {6, 0, 0.3f};
        memcpy(in.target, tgt, sizeof(tgt));
        seen = 0;
        for (int t = 0; t < 40; t++) {
            if (f.state == AIF_BURSTING) in.target[1] += 0.01f;   /* the target walks sideways while the burst runs */
            if (ai_fire_step(&f, &in, &rng, lof_cb, &lof, aim)) seen++;
        }
        offset[pass] = fabsf(aim[1] - in.target[1]);
        CHECK(seen > 0, "a burst ran (pass %d)", pass);
    }
    CHECK(offset[1] < 0.31f && offset[0] > offset[1] + 0.05f, "tracking 1.0 follows a walking target (%f), tracking 0 falls behind (%f)", offset[1], offset[0]);
    p.target_track_fraction = 0.0f;
    /* cone: an angle between the inner and the outer error */
    uint32_t r2 = 7u;
    int inside = 1;
    for (int i = 0; i < 200; i++) {
        shz_vec3_t v = ai_fire_cone(&r2, shz_vec3_init(1, 0, 0), 0.01f, 0.03f);
        float angle = atan2f(sqrtf(v.y * v.y + v.z * v.z), v.x);
        if (angle < 0.00995f || angle > 0.03005f) inside = 0;
    }
    CHECK(inside, "ai_fire_cone: the angle stays between the inner and the outer error");
    shz_vec3_t same = ai_fire_cone(&r2, shz_vec3_init(0, 1, 0), 0.0f, 0.0f);
    CHECK(same.y == 1.0f, "no error: no change");
}

/* ---- hit probability and damage per second through the engine: actor -> bolt / bullet -> the player's capsule ---- */
typedef struct { double shots, hits, damage; } mc_t;
static int mc_hurts, mc_shots;
static void mc_event(void *user, unsigned kind, uint32_t id, const float pos[3], const float to[3]) {
    (void)user; (void)id; (void)pos; (void)to;
    if (kind == GP_EVENT_ACTOR_SHOT) mc_shots++;
    if (kind == GP_EVENT_PLAYER_HURT) mc_hurts++;
}
/* `variant` shoots at a standing player `distance` wu away, 60 seeds x 40 s, in the steady pattern (the target is old) unless fresh */
static mc_t mc_run(int variant, uint8_t faction, float distance, int difficulty, int steady, int shield_phase) {
    mc_t r = {0, 0, 0};
    const int seeds = 60, ticks_n = 40 * 30;
    const wpn_variant_t *v = wpn_variant_at((unsigned)variant);
    pfixture_t pf = {0};
    gameplay_world_t w = pworld(&pf);
    w.event = mc_event;
    float feet[3] = {0, 0, 0};
    for (int s = 0; s < seeds; s++) {
        gameplay_init(&game, (unsigned)difficulty, 5000u + (uint32_t)s * 7919u);
        gameplay_set_player_max(&game, 1.0e4f, shield_phase ? 1.0e4f : 0.0f);
        float pos[3] = {distance, 0, 0};
        int a = gameplay_spawn(&game, 5, 1, 1, wpn_ai_fire_at((unsigned)variant)->gp_kind, faction, pos, 3.14159f);
        gameplay_actor_t *act = &game.actors[a];
        act->ai_flags = GP_AI_HOLD;
        act->variant_tag = v->variant_tag; act->ai_trigger = v->ai_trigger;
        gameplay_set_actor_variant(&game, a, variant);
        mc_shots = mc_hurts = 0;
        for (int t = 0; t < ticks_n; t++) {
            if (steady && t == 2) act->target_ticks = 60000;
            game.player.shield_stun = 65535;
            gameplay_update(&game, GP_STEP, feet, &w);
        }
        float pb, ps;
        gameplay_player_pools(&game, &pb, &ps);
        r.shots += mc_shots; r.hits += mc_hurts;
        r.damage += (100.0f - game.player.health) * pb / 100.0f + (shield_phase ? (100.0f - game.player.shield) * ps / 100.0f : 0.0f);
    }
    return r;
}

static void hit_rates(void) {
    bind_weapon_tables();
    int grunt_minor = find_variant(GP_GRUNT, 5.0f, 0.5f), elite_minor = find_variant(GP_ELITE, 5.0f, 0.5f), marine = find_variant(GP_MARINE, 10.0f, 0.6f);
    int grunt_major = find_variant(GP_GRUNT, 6.0f, 0.5f), elite_major = find_variant(GP_ELITE, 7.0f, 0.5f);
    /* The reference is a Monte Carlo of actor_combat.c's burst model (digest: tools scratch mc.py) against a player-sized rectangle,
     * |x| <= 0.20 and -0.50 <= z <= 0.32 around the aim point; the port's player is the capsule of body_hit (radius 0.20, 0.75 tall,
     * the aim point 0.44 up), a little smaller at the corners. Steady pattern, Normal. Tolerance +-0.08. */
    const struct { const char *name; int variant; float d[3]; float p[3]; } ref[] = {
        { "grunt minor plasma pistol", grunt_minor, {5, 10, 10.8f}, {0.39f, 0.34f, 0.32f} },
        { "elite minor plasma rifle", elite_minor, {5, 10, 12.9f}, {0.68f, 0.65f, 0.61f} },
        { "elite major plasma rifle", elite_major, {5, 10, 12.9f}, {0.93f, 0.88f, 0.83f} },
        { "grunt major plasma pistol", grunt_major, {5, 10, 11.9f}, {0.56f, 0.58f, 0.58f} },
        { "marine assault rifle", marine, {5, 10, 12.9f}, {0.75f, 0.65f, 0.55f} },
    };
    for (unsigned r = 0; r < sizeof(ref) / sizeof(ref[0]); r++)
        for (int k = 0; k < 3; k++) {
            mc_t m = mc_run(ref[r].variant, GP_COVENANT, ref[r].d[k], 1, 1, 1);
            float p = (float)(m.hits / m.shots);
            printf("  hit rate %-26s Normal d=%4.1f: %.2f (OpenCE reference %.2f, %.2f shots/s)\n", ref[r].name, ref[r].d[k], p, ref[r].p[k], m.shots / 60.0 / 40.0);
            CHECK(m.shots > 200 && NEAR(p, ref[r].p[k], 0.08f), "%s at %.1f wu: %.2f vs %.2f", ref[r].name, ref[r].d[k], p, ref[r].p[k]);
        }
    /* Legendary hits almost every time (reference elite minor .99, marine .95-1.00), Easy less than Normal for the same shooter */
    mc_t em = mc_run(elite_minor, GP_COVENANT, 10.0f, 0, 1, 1), nm = mc_run(elite_minor, GP_COVENANT, 10.0f, 1, 1, 1);
    mc_t lm = mc_run(elite_minor, GP_COVENANT, 10.0f, 3, 1, 1);
    printf("  elite minor at 10 wu, shield phase: dps Easy %.1f Normal %.1f Legendary %.1f, hit rate %.2f %.2f %.2f\n",
           em.damage / 60.0 / 40.0, nm.damage / 60.0 / 40.0, lm.damage / 60.0 / 40.0, em.hits / em.shots, nm.hits / nm.shots, lm.hits / lm.shots);
    CHECK(lm.hits / lm.shots > 0.9 && em.hits / em.shots < nm.hits / nm.shots && nm.hits / nm.shots < 0.75, "hit rate climbs with the difficulty");
    CHECK(lm.damage > nm.damage * 2.5 && nm.damage > em.damage * 3.5, "damage per second: Legendary > 2.5 x Normal > 8.75 x Easy (%.1f %.1f %.1f)", lm.damage, nm.damage, em.damage);
    /* the digest's complaint: Normal must not hurt like Legendary. The elite minor's bolt costs the shield 13 on Normal and 23.4 on Legendary, hits .62 / .94.
     * Its shot rate is the same on both (2026-11-05, ai_fire.h aif_weapon, items/weapons.c:1947-1993 + actor_combat.c:2382-2402): Legendary's faster AI pull
     * (every 3 ticks) meets the plasma rifle's 30 / 7 = 4.3 tick gate, so every other pull is lost, a shot every 6 ticks as on Normal (the old max() model fired
     * Legendary twice as often). The dps ratio is the product: 13 / 23.4 x .62 / .94 = .37 */
    CHECK(nm.damage / lm.damage > 0.28 && nm.damage / lm.damage < 0.45, "Normal != Legendary: dps ratio %.2f (about .37)", nm.damage / lm.damage);
    /* the body phase: the plasma rifle's bolt is worth 0.5 on the cyborg's armor (3.25 on Normal, not 11.7 as before) */
    mc_t nb = mc_run(elite_minor, GP_COVENANT, 10.0f, 1, 1, 0);
    printf("  elite minor at 10 wu, body phase, Normal: %.1f dps (shield phase %.1f)\n", nb.damage / 60.0 / 40.0, nm.damage / 60.0 / 40.0);
    CHECK(nb.damage < nm.damage * 0.35 && nb.damage > 0, "the body takes much less than the shield from plasma (%.1f vs %.1f)", nb.damage / 2400.0, nm.damage / 2400.0);
}

static void fight_determinism(void) {
    bind_weapon_tables();
    int elite_minor = find_variant(GP_ELITE, 5.0f, 0.5f), marine = find_variant(GP_MARINE, 10.0f, 0.6f), grunt_minor = find_variant(GP_GRUNT, 5.0f, 0.5f);
    pfixture_t pf = {0};
    gameplay_world_t w = pworld(&pf);
    w.event = mc_event;
    gameplay_init(&game, 2, 31);
    float p1[3] = {8, 1, 0}, p2[3] = {6, -1, 0}, p3[3] = {5, 2, 0};
    int e = spawn_variant(elite_minor, 1, GP_COVENANT, p1, 3.14159f), m = spawn_variant(marine, 2, GP_HUMAN, p2, 0), g1 = spawn_variant(grunt_minor, 3, GP_COVENANT, p3, 3.14159f);
    game.actors[e].cooldown = game.actors[m].cooldown = game.actors[g1].cooldown = 0.0f;
    for (int t = 0; t < 120; t++) pticks(1, &w);
    static gameplay_t saved, first;
    gameplay_copy(&saved, &game);
    mc_shots = mc_hurts = 0;
    for (int t = 0; t < 240; t++) pticks(1, &w);
    gameplay_copy(&first, &game);
    int shots_first = mc_shots, hurts_first = mc_hurts;
    gameplay_copy(&game, &saved);
    mc_shots = mc_hurts = 0;
    for (int t = 0; t < 240; t++) pticks(1, &w);
    CHECK(gameplay_same(&game, &first), "a fight in progress (bursts, bolts, shields) resumes bit for bit from a checkpoint copy");
    CHECK(mc_shots > 0 && mc_shots == shots_first && mc_hurts == hurts_first, "the fight had shots and the replay repeats them (%d, %d hurts)", mc_shots, mc_hurts);
    printf("sizeof gameplay_actor_t %u, gameplay_player_t %u, ai_fire_t %u, gameplay_t %u\n", (unsigned)sizeof(gameplay_actor_t), (unsigned)sizeof(gameplay_player_t), (unsigned)sizeof(ai_fire_t), (unsigned)sizeof(gameplay_t));
}

/* Allies read the Normal column of every AI row (game_globals.c:203): a marine fighting covenant shoots the same at any difficulty, the same
 * marine as an enemy of the player shoots 1.5 times as often on Legendary. */
static double shots_per_second(int variant, uint8_t faction, int difficulty) {
    pfixture_t pf = {0};
    gameplay_world_t w = pworld(&pf);
    w.event = mc_event;
    float feet[3] = {0, 4, 0};   /* off the marine's line to the elite: an allied marine does not fire through the player (friend pill, ai.c:2138) */
    double total = 0;
    for (int s = 0; s < 30; s++) {
        gameplay_init(&game, (unsigned)difficulty, 8000u + (uint32_t)s * 104729u);
        float mpos[3] = {5, 0, 0}, tpos[3] = {-6, 0, 0};
        int m = spawn_variant(variant, 1, faction, mpos, 0);
        int dummy = gameplay_spawn(&game, 2, 2, 1, GP_ELITE, GP_COVENANT, tpos, 0);   /* the marine's target: it cannot be killed and holds its fire */
        game.actors[dummy].flags = GP_ACTOR_INVULNERABLE; game.actors[dummy].cooldown = 1.0e9f;
        game.actors[m].cooldown = 0.0f; game.actors[m].ai_flags = GP_AI_HOLD;
        game.player.invulnerable = 1;
        mc_shots = 0;
        for (int t = 0; t < 40 * 30; t++) {
            if (t == 2) game.actors[m].target_ticks = 60000;
            gameplay_update(&game, GP_STEP, feet, &w);
        }
        total += mc_shots;
    }
    return total / 30.0 / 40.0;
}

static void ally_rows(void) {
    bind_weapon_tables();
    int marine = find_variant(GP_MARINE, 10.0f, 0.6f);
    double ally0 = shots_per_second(marine, GP_HUMAN, 0), ally3 = shots_per_second(marine, GP_HUMAN, 3);
    double enemy1 = shots_per_second(marine, GP_COVENANT, 1), enemy3 = shots_per_second(marine, GP_COVENANT, 3);
    printf("  marine shots/s: ally Easy %.2f Legendary %.2f; as an enemy of the player Normal %.2f Legendary %.2f\n", ally0, ally3, enemy1, enemy3);
    CHECK(ally0 > 1.0 && NEAR((float)ally0, (float)ally3, (float)ally0 * 0.06f), "an allied marine fires the same on Easy and Legendary");
    CHECK(NEAR((float)ally3, (float)enemy1, (float)enemy1 * 0.06f), "and at the Normal rate of an enemy marine");
    CHECK(enemy3 > enemy1 * 1.6, "an enemy marine fires much more on Legendary (%.2f vs %.2f)", enemy3, enemy1);
}

/* the player's velocity per tick, which the actors' shots lead (actor_combat.c:2196) */
static void player_velocity(void) {
    gameplay_init(&game, 1, 3);
    float feet[3] = {0, 0, 0};
    for (int t = 0; t < 40; t++) { feet[1] = 0.05f * (float)t; gameplay_update(&game, GP_STEP, feet, NULL); }
    CHECK(NEAR(game.player_vel[1], 0.05f, 0.004f) && NEAR(game.player_vel[0], 0.0f, 1e-4f), "a player walking 0.05 wu a tick: %f", game.player_vel[1]);
    feet[1] = 500.0f;   /* a teleport (a checkpoint, a cutscene) must not aim whole bursts at nothing */
    gameplay_update(&game, GP_STEP, feet, NULL);
    CHECK(fabsf(game.player_vel[1]) <= 0.2f * 1.0001f, "clamped at 0.2 wu a tick (%f)", game.player_vel[1]);
    for (int t = 0; t < 12; t++) gameplay_update(&game, GP_STEP, feet, NULL);
    CHECK(fabsf(game.player_vel[1]) < 0.001f, "and gone once it stands still");
}

/* GitHub #33 skulls in the core (Halo: DCE DEPARTURE, default OFF, the level passes the mask): MYTHIC doubles the body and shield of a hostile Grunt, Jackal or Elite and nobody else, BOOM stretches
 * an area damage to twice the radius, and the found-skull pickup is taken whole once. */
static void skull_effects(void) {
    int elite = find_variant(GP_ELITE, 5.0f, 0.5f), grunt = find_variant(GP_GRUNT, 5.0f, 0.5f), marine = find_variant(GP_MARINE, 10.0f, 0.6f);
    CHECK(elite >= 0 && grunt >= 0 && marine >= 0, "skull variants found");
    if (elite < 0 || grunt < 0 || marine < 0) return;
    const float where[3] = { 10, 0, 0 };
    gameplay_init(&game, 1, 6);
    gameplay_set_skulls(0);
    int e0 = spawn_variant(elite, 1, GP_COVENANT, where, 0), g0 = spawn_variant(grunt, 2, GP_COVENANT, where, 0), m0 = spawn_variant(marine, 3, GP_HUMAN, where, 0);
    const float eb = game.actors[e0].max_body, es = game.actors[e0].max_shield, gb = game.actors[g0].max_body, gs = game.actors[g0].max_shield, mb = game.actors[m0].max_body;
    gameplay_set_skulls(GP_SKULL_MYTHIC);
    int e1 = spawn_variant(elite, 11, GP_COVENANT, where, 0), g1 = spawn_variant(grunt, 12, GP_COVENANT, where, 0), m1 = spawn_variant(marine, 13, GP_HUMAN, where, 0);
    CHECK(NEAR(game.actors[e1].max_body, 2.0f * eb, 1e-4f) && NEAR(game.actors[e1].max_shield, 2.0f * es, 1e-4f), "MYTHIC: an Elite has twice the body and shield");
    CHECK(NEAR(game.actors[g1].max_body, 2.0f * gb, 1e-4f) && NEAR(game.actors[g1].max_shield, 2.0f * gs, 1e-4f), "MYTHIC: a Grunt has twice the body and shield");
    CHECK(NEAR(game.actors[m1].max_body, mb, 1e-4f), "MYTHIC: a Marine is unchanged");
    CHECK(NEAR(game.actors[e1].health, game.actors[e1].max_body, 1e-4f) && NEAR(game.actors[e1].shield, game.actors[e1].max_shield, 1e-4f), "MYTHIC: it starts full");
    gameplay_set_skulls(0);
    int e2 = spawn_variant(elite, 21, GP_COVENANT, where, 0);
    CHECK(NEAR(game.actors[e2].max_body, eb, 1e-4f), "the skull off: the numbers are the game's again");
    gameplay_set_skulls(0xFFu);
    int e3 = spawn_variant(elite, 31, GP_COVENANT, where, 0);
    CHECK(NEAR(game.actors[e3].max_body, 2.0f * eb, 1e-4f), "a mask keeps only the skulls the core knows (MYTHIC stays, nothing else changes)");
    /* a record restore with the skull toggled between runs: the saved health is kept but never above the recomputed maximum (the non-fresh branch of gameplay_set_actor_variant) */
    gameplay_set_skulls(GP_SKULL_MYTHIC);
    int r1 = spawn_variant(elite, 41, GP_COVENANT, where, 0);
    CHECK(r1 >= 0, "restore actor spawned");
    if (r1 >= 0) {
        game.actors[r1].health = 2.0f * eb;   /* full under MYTHIC */
        game.actors[r1].shield = 2.0f * es;
        game.actors[r1].from_record = 1;
        gameplay_set_skulls(0);               /* the run was saved with MYTHIC on, loaded with it off */
        gameplay_set_actor_variant(&game, r1, game.actors[r1].variant);
        CHECK(NEAR(game.actors[r1].max_body, eb, 1e-4f) && NEAR(game.actors[r1].health, eb, 1e-4f) && NEAR(game.actors[r1].shield, es, 1e-4f), "MYTHIC off after a save made with it on: health and shield are clamped to the normal maximum");
        game.actors[r1].health = 0.5f * eb;   /* hurt, then loaded with MYTHIC on */
        gameplay_set_skulls(GP_SKULL_MYTHIC);
        gameplay_set_actor_variant(&game, r1, game.actors[r1].variant);
        CHECK(NEAR(game.actors[r1].max_body, 2.0f * eb, 1e-4f) && NEAR(game.actors[r1].health, 0.5f * eb, 1e-4f), "MYTHIC on after a save made with it off: the saved health is kept, not topped up");
    }
    gameplay_set_skulls(0);
    /* the found-skull pickup: kind SKULL, amount = skull + 1, taken with the action button (never by walking into it), then spent for the run */
    gameplay_init(&game, 1, 7);
    gameplay_collected_t got;
    CHECK(gameplay_spawn_pickup(&game, 0x53000004u, 0, GP_PICKUP_SKULL, 5, player) >= 0, "the skull pickup spawns");
    CHECK(!gameplay_collect(&game, player, 0, &got, NULL), "walking into a skull takes nothing");
    const int near_slot = gameplay_nearest_skull(&game, player, 1.0f, NULL);
    CHECK(near_slot >= 0, "the action button finds it inside the reach");
    CHECK(gameplay_take_skull(&game, near_slot) == 4, "taking it gives the skull number");
    CHECK(gameplay_nearest_skull(&game, player, 1.0f, NULL) < 0 && gameplay_spawn_pickup(&game, 0x53000004u, 0, GP_PICKUP_SKULL, 5, player) == GP_SPAWN_DEAD, "taken: it is gone for the run");
    CHECK(gameplay_take_skull(&game, near_slot) < 0, "a slot that is empty gives nothing");
    CHECK(gameplay_spawn_pickup(&game, 0x53000005u, 0, GP_PICKUP_SKULL, 0, player) == GP_SPAWN_INVALID, "a skull pickup with no skull is refused");
    const float far_away[3] = { 5, 0, 0 };
    gameplay_spawn_pickup(&game, 0x53000006u, 0, GP_PICKUP_SKULL, 1, far_away);
    CHECK(gameplay_nearest_skull(&game, player, 1.0f, NULL) < 0, "out of reach it stays");
    {   /* a wall between the player and the skull: no pickup through it; a dead player takes nothing */
        fixture_t f = {.blocked = 1}; gameplay_world_t w = world(&f);
        gameplay_init(&game, 1, 7);
        gameplay_spawn_pickup(&game, 0x53000001u, 0, GP_PICKUP_SKULL, 2, player);
        CHECK(gameplay_nearest_skull(&game, player, 1.0f, &w) < 0, "not through a wall");
        game.player.dead = 1;
        CHECK(gameplay_nearest_skull(&game, player, 1.0f, NULL) < 0, "a dead player takes nothing");
    }
}

static void combat_a10(void) {
    player_velocity();
    combat_rows_and_pools();
    skull_effects();
    player_hit_table();
    ally_and_friendly_hits();
    headshots();
    recharge_rules();
    fire_machine();
    hit_rates();
    ally_rows();
    fight_determinism();
}

/* ---- AI melee (hunters, energy sword elites; ai/actions.c:2255, ai/action_charge.c:519, units/units.c:8881), against the b30 weapons.bin ---- */
enum { B30_ELITE_RIFLE = 2526, B30_HUNTER = 2532, B30_SWORD = 2827 };
static float player_loss(void) {   /* absolute tag damage the cyborg (75 shield, 75 body) has taken */
    return (100.0f - game.player.shield) * 0.75f + (100.0f - game.player.health) * 0.75f;
}
static int spawn_melee(uint32_t id, unsigned kind, uint32_t tag, const float at[3], float yaw) {
    int s = gameplay_spawn(&game, id, 1, 400, kind, GP_COVENANT, at, yaw);
    gameplay_set_actor_variant_tag(&game, s, tag);
    const wpn_variant_t *v = weapon_variant(tag);
    game.actors[s].variant_tag = tag;
    game.actors[s].weapon = GP_WEAPON_UNKNOWN;
    game.actors[s].ai_trigger = v ? v->ai_trigger : WPN_NO_TRIGGER;   /* level.c populate: the variant's weapon and first trigger */
    return s;
}
static void melee_ai(void) {
    int idx = gameplay_variant_index(B30_HUNTER);
    const wpn_ai_fire_t *hf = idx >= 0 ? wpn_ai_fire_at((unsigned)idx) : NULL;
    if (!hf || hf->melee_range != 4.0f) { puts("SKIP melee tests: the weapons.bin given is not b30's"); return; }
    bind_weapon_tables();
    /* hunter inside its melee range (4 wu) charges and strikes: the blow costs 35..45 (jpt characters\hunter\melee); it holds its fire so the
     * fuel rods do not mix into the damage */
    gameplay_init(&game, 1, 21);
    float at[3] = { 3.5f, 0, 0 };
    int h = spawn_melee(80, GP_HUNTER, B30_HUNTER, at, 3.14159f);
    CHECK(h >= 0 && game.actors[h].vlink == GP_VLINK_LINKED, "hunter linked");
    game.actors[h].cooldown = 1000;
    fixture_t f = {0}; gameplay_world_t w = world(&f);
    int charged = 0, swung = 0;
    float first_loss = 0.0f;
    for (int t = 0; t < 400 && !first_loss; t++) {
        ticks(1, &w);
        charged |= game.actors[h].melee_state == GP_MELEE_CHARGE;
        swung |= game.actors[h].melee_state == GP_MELEE_SWING;
        if (game.actors[h].melee_state == GP_MELEE_NONE && swung) first_loss = player_loss();
    }
    CHECK(charged && swung && f.melees >= 1, "the hunter charges, then swings (%d %d %d)", charged, swung, f.melees);
    CHECK(first_loss >= 30.0f && first_loss <= 50.0f, "the blow costs 35..45 and the player stood in the sphere (%f)", first_loss);
    CHECK(game.actors[h].melee_age == 0 && game.actors[h].vel[0] == 0.0f, "the swing is over");
    /* outside the 4 wu melee range it keeps shooting and never charges */
    gameplay_init(&game, 1, 22);
    float far_at[3] = { 8.0f, 0, 0 };
    h = spawn_melee(81, GP_HUNTER, B30_HUNTER, far_at, 3.14159f);
    fixture_t g = {0}; gameplay_world_t gw = world(&g);
    ticks(110, &gw);
    CHECK(g.melees == 0 && game.actors[h].melee_state == GP_MELEE_NONE, "no charge from 8 wu (%d)", g.melees);
    CHECK(g.shots > 0, "it fires its fuel rod gun instead (%d)", g.shots);
    /* the real attack() over b30's hunter: the fuel rod's charge cycle bounds its shots. Before attack() fed the charge (only the seated gunner did) it fired every 3 ticks of a burst */
    gameplay_init(&game, 1, 24);
    float rod_at[3] = { 12.0f, 0, 0 };
    h = spawn_melee(88, GP_HUNTER, B30_HUNTER, rod_at, 3.14159f);
    fixture_t rod = {0}; gameplay_world_t rw = world(&rod);
    int rod_shots = 0, rod_last = -1, rod_gap = 1000, one_shot_loss = -1, burst_start = -1, first_shot = -1;
    for (int t = 0; t < 300; t++) {
        ticks(1, &rw);
        if (burst_start < 0 && game.actors[h].fire.state == AIF_BURSTING) burst_start = t;
        if (rod.shots > rod_shots) {
            if (first_shot < 0) first_shot = t;
            if (rod_last >= 0 && t - rod_last < rod_gap) rod_gap = t - rod_last;
            rod_last = t; rod_shots = rod.shots;
        }
        if (one_shot_loss < 0 && player_loss() > 0.0f) one_shot_loss = (int)player_loss();
        game.player.health = game.player.shield = 100.0f;   /* the player stands in the fire for the count */
    }
    CHECK(rod_shots >= 1 && rod_shots <= 6, "b30's hunter fires 1..6 fuel rods in 10 s, not 10 a second (%d)", rod_shots);
    CHECK(rod_gap >= 41, "its fuel rods are at least a charge cycle (41 ticks) apart (%d)", rod_gap);
    CHECK(first_shot >= 0 && first_shot - burst_start == 40, "the first rod leaves on the 41st tick of the burst (%d after %d)", first_shot, burst_start);
    CHECK(one_shot_loss > 0 && one_shot_loss <= 80, "the arc reaches the player from 11 wu; one rod costs at most its 75 area damage, no kill from full health (%d of 150)", one_shot_loss);
    const wpn_trigger_def_t *rod_trigger = weapon_trigger_at(game.actors[h].ai_trigger);
    CHECK(rod_trigger && ai_fire_charge_ticks(hf, rod_trigger) == 37, "the hunter fuel rod charges 37 ticks in the AI model");
    wpn_trigger_def_t two_trigger;
    memset(&two_trigger, 0, sizeof(two_trigger));
    two_trigger.charging_ticks = 18;   /* the plasma pistol's first trigger: rate 0, fires on release */
    CHECK(ai_fire_charge_ticks(hf, &two_trigger) == 0, "a two-trigger weapon's charge stays out of the AI model: one pull, one shot");
    wpn_ai_fire_t pulsed = *hf;
    pulsed.rate_of_fire = 5.0f;   /* a pulsed variant never holds the trigger */
    CHECK(ai_fire_charge_ticks(&pulsed, rod_trigger) == 0, "a pulsed variant has no charge cycle");
    /* the sword elite has no trigger: it never shoots, closes from 6 wu (melee range 12) and cuts for 30..35 */
    gameplay_init(&game, 1, 23);
    float sw_at[3] = { 6.0f, 0, 0 };
    int e = spawn_melee(82, GP_ELITE, B30_SWORD, sw_at, 3.14159f);
    CHECK(e >= 0 && game.actors[e].vlink == GP_VLINK_LINKED, "sword elite linked");
    fixture_t k = {0}; gameplay_world_t kw = world(&k);
    float cut = 0.0f;
    for (int t = 0; t < 600 && !cut; t++) {
        ticks(1, &kw);
        if (k.melees && game.actors[e].melee_state == GP_MELEE_NONE) cut = player_loss();
    }
    CHECK(k.shots == 0, "the sword elite never fires a shot (%d)", k.shots);
    CHECK(k.melees >= 1 && cut >= 25.0f && cut <= 40.0f, "and its sword costs 30..35 (%d, %f)", k.melees, cut);
    /* a rifle elite melees only inside 1.75 wu, with the delay of its actor (normal: 4 s after the last charge tick) */
    gameplay_init(&game, 1, 24);
    float near_at[3] = { 1.5f, 0, 0 };
    int r = spawn_melee(83, GP_ELITE, B30_ELITE_RIFLE, near_at, 3.14159f);
    CHECK(r >= 0 && game.actors[r].vlink == GP_VLINK_LINKED, "rifle elite linked");
    fixture_t m = {0}; gameplay_world_t mw = world(&m);
    for (int t = 0; t < 120 && !m.melees; t++) ticks(1, &mw);   /* F-AI-SPEED: from the strike on (the delay runs from it, actions.c:2327) */
    CHECK(m.melees >= 1, "a rifle elite 1.5 wu away strikes (%d)", m.melees);
    int first = m.melees;
    ticks(60, &mw);
    CHECK(m.melees == first || game.player.dead, "and waits out its melee delay (%d vs %d)", m.melees, first);
    /* it strikes a hostile actor too, with the player gone */
    gameplay_init(&game, 1, 25);
    game.player.dead = 1;
    float hp[3] = { 3.0f, 0, 0 }, mp[3] = { 1.4f, 0, 0 };
    h = spawn_melee(84, GP_HUNTER, B30_HUNTER, hp, 3.14159f);
    game.actors[h].cooldown = 1000;
    int mar = gameplay_spawn(&game, 85, 2, 400, GP_MARINE, GP_HUMAN, mp, 0);
    game.actors[mar].cooldown = 1000;
    fixture_t n = {0}; gameplay_world_t nw = world(&n);
    ticks(300, &nw);
    CHECK(game.actors[mar].state == GP_DEAD || game.actors[mar].health < 70.0f, "the hunter's bash hurts a marine (%f)", game.actors[mar].health);
    /* a command list unit (OBEY) never charges */
    gameplay_init(&game, 1, 26);
    h = spawn_melee(86, GP_HUNTER, B30_HUNTER, at, 3.14159f);
    game.actors[h].ai_flags |= GP_AI_OBEY;
    fixture_t o = {0}; gameplay_world_t ow2 = world(&o);
    ticks(120, &ow2);
    CHECK(o.melees == 0, "an OBEY unit does not charge (%d)", o.melees);
}

/* ai_disregard (ai_script.c:4044, actor_perception.c:3806 prop->ignore): an ignored unit is nobody's target, one already targeted is let go. */
static void disregard(void) {
    gameplay_init(&game, 1, 3);
    int grunt = gameplay_spawn(&game, 1, 1, 400, GP_GRUNT, GP_COVENANT, enemy, 0);
    float marine_pos[3] = {1, 0, 0};
    int marine = gameplay_spawn(&game, 2, 2, 400, GP_MARINE, GP_HUMAN, marine_pos, 0);
    game.player.dead = 1;   /* no player to prefer */
    game.actors[grunt].cooldown = 1000;   /* the grunt holds its fire: the marine is never killed */
    game.actors[marine].cooldown = 1000;
    fixture_t f = {0}; gameplay_world_t w = world(&f);
    ticks(60, &w);
    CHECK(game.actors[marine].target == grunt, "the marine targets the grunt: %d", game.actors[marine].target);
    game.actors[grunt].ai_flags |= GP_AI_IGNORED;
    ticks(60, &w);
    CHECK(game.actors[marine].target == -2, "the target is let go once it is disregarded: %d", game.actors[marine].target);
    game.actors[marine].last_seen = 0;
    ticks(60, &w);
    CHECK(game.actors[marine].target == -2, "and nobody else is chosen: %d", game.actors[marine].target);
    game.actors[grunt].ai_flags &= (uint16_t)~GP_AI_IGNORED;
    ticks(60, &w);
    CHECK(game.actors[marine].target == grunt, "ai_disregard false: it is a target again: %d", game.actors[marine].target);
}

#if GP_ACTOR_CAMO
/* #140 campaign active camouflage: units.c:5657-5706 (1/120 a tick up while camouflaged, down after), :2815 (the bit goes at death), :7088 (a hit's camo damage),
 * actor_perception.c:4066 / :4181 (above 0.5 its enemies do not see it). */
static void active_camo(void) {
    gameplay_init(&game, 1, 3);
    int grunt = gameplay_spawn(&game, 1, 1, 400, GP_GRUNT, GP_COVENANT, enemy, 0);
    float marine_pos[3] = {1, 0, 0};
    int marine = gameplay_spawn(&game, 2, 2, 400, GP_MARINE, GP_HUMAN, marine_pos, 0);
    CHECK(game.actor_camo[grunt] == 0.0f && game.actor_camo_on[grunt] == 0, "a fresh slot has no camouflage");
    game.player.dead = 1;
    game.actors[grunt].cooldown = 1000; game.actors[marine].cooldown = 1000;
    game.actor_camo_on[grunt] = GP_CAMO_ACTIVE; game.actor_camo[grunt] = 1.0f;   /* what gameplay_set_actor_variant gives a stealth variant */
    fixture_t f = {0}; gameplay_world_t w = world(&f);
    ticks(60, &w);
    CHECK(game.actors[marine].target == -2, "a cloaked grunt is nobody's target: %d", game.actors[marine].target);
    CHECK(game.actor_camo[grunt] == 1.0f, "it stays at 1 (%f)", (double)game.actor_camo[grunt]);
    game.actor_camo[grunt] = 0.3f;   /* a hit took it down (units.c:7088) */
    ticks(1, &w);
    CHECK(fabsf(game.actor_camo[grunt] - (0.3f + 1.0f / 120.0f)) < 1e-6f, "it climbs 1/120 a tick (%f)", (double)game.actor_camo[grunt]);
    ticks(60, &w);
    CHECK(game.actors[marine].target == grunt, "under 0.5 the marine sees it: %d", game.actors[marine].target);
    ticks(60, &w);
    CHECK(game.actor_camo[grunt] == 1.0f, "back to 1 after 84 ticks (%f)", (double)game.actor_camo[grunt]);
    game.actor_camo_on[grunt] = 0;   /* not camouflaged: it falls 1/120 a tick to 0 */
    ticks(30, &w);
    CHECK(fabsf(game.actor_camo[grunt] - 0.75f) < 1e-4f, "it falls 1/120 a tick (%f)", (double)game.actor_camo[grunt]);
    game.actor_camo_on[grunt] = GP_CAMO_ACTIVE; game.actor_camo[grunt] = 1.0f;
    game.actors[grunt].state = GP_DEAD;   /* the bit goes at death: the body fades in */
    ticks(12, &w);
    CHECK(game.actor_camo_on[grunt] == 0 && fabsf(game.actor_camo[grunt] - 0.9f) < 1e-4f, "a dead stealth unit fades in (%u, %f)", game.actor_camo_on[grunt], (double)game.actor_camo[grunt]);
}
/* the actv flag through gameplay_set_actor_variant (ai/actors.c:2503-2517), on the a10 weapons.bin with one variant's flags set in memory (no stealth Elite on a10) */
static void active_camo_variant(void) {
    if (!wpn_variant_count()) return;
    wpn_variant_t *v = (wpn_variant_t *)wpn_variant_at(0);
    const uint16_t keep = v->actor_flags;
    const float at[3] = {4, 0, 0};
    gameplay_init(&game, 1, 3);
    v->actor_flags = WPN_AV_ACTIVE_CAMO;
    int s = spawn_variant(0, 7, GP_COVENANT, at, 0);
    CHECK(s >= 0 && game.actor_camo[s] == 1.0f && game.actor_camo_on[s] == GP_CAMO_ACTIVE, "an active camouflage variant spawns at 1");
    v->actor_flags = WPN_AV_SUPER_CAMO;
    s = spawn_variant(0, 8, GP_COVENANT, at, 0);
    CHECK(s >= 0 && game.actor_camo[s] == 1.0f && game.actor_camo_on[s] == (GP_CAMO_ACTIVE | GP_CAMO_SUPER), "super sets both bits");
    v->actor_flags = 0;
    s = spawn_variant(0, 9, GP_COVENANT, at, 0);
    CHECK(s >= 0 && game.actor_camo[s] == 0.0f && game.actor_camo_on[s] == 0, "no flag, no camouflage");
    v->actor_flags = keep;
}
#endif

/* ai_set_blind (ai_script.c:1707 -> encounter_set_blind; actor_perception.c:4007 / :4173): a blind actor acquires nothing by sight, and sight resumes the tick it is cleared. The flag is
 * the one src/ai.c mirrors from the encounter. A target it already had runs down with last_seen; an actor shot while blind still reacts (the damage path is not the visual one). */
static void blind(void) {
    gameplay_init(&game, 1, 3);
    int grunt = gameplay_spawn(&game, 1, 1, 400, GP_GRUNT, GP_COVENANT, enemy, 0);
    float marine_pos[3] = {1, 0, 0};
    int marine = gameplay_spawn(&game, 2, 2, 400, GP_MARINE, GP_HUMAN, marine_pos, 0);
    game.actors[grunt].cooldown = 1000;   /* nobody fires */
    game.actors[marine].cooldown = 1000;
    game.actors[grunt].ai_flags |= GP_AI_BLIND;
    fixture_t f = {0}; gameplay_world_t w = world(&f);
    ticks(60, &w);
    CHECK(game.actors[grunt].target == -2 && game.actors[grunt].last_seen <= 0.0f, "a blind grunt sees neither the player nor the marine: target %d", game.actors[grunt].target);
    CHECK(game.actors[marine].target == grunt, "the marine still sees the blind grunt: %d", game.actors[marine].target);
    game.actors[grunt].ai_flags &= (uint16_t)~GP_AI_BLIND;
    ticks(5, &w);
    CHECK(game.actors[grunt].target != -2 && game.actors[grunt].last_seen > 0.0f, "sight resumes when blind is cleared: target %d", game.actors[grunt].target);
    game.actors[grunt].ai_flags |= GP_AI_DEAF;   /* the port has no hearing model: deaf changes nothing it senses (nothing reads GP_AI_DEAF yet) */
    ticks(5, &w);
    CHECK(game.actors[grunt].target != -2, "deaf alone does not blind: %d", game.actors[grunt].target);
    game.actors[grunt].ai_flags |= GP_AI_BLIND;   /* what it already perceives runs down: last_seen counts down at GP_STEP and no sighting refreshes it */
    ticks(150, &w);
    CHECK(game.actors[grunt].target == -2 && game.actors[grunt].last_seen <= 0.0f, "the target it had is forgotten once blind: %d", game.actors[grunt].target);
}

/* vehicles spec P-B5: a unit in a vehicle seat (GP_AI_SEATED) is held where the seat is: it neither walks nor fires (docs/archive/feature/VEHICLES_SPEC.md D8), but it can be hit */
static void seated(void) {
    float start[3] = {3, 0, 0}, after[3];
    fixture_t free_run = {0}, held_run = {0};
    gameplay_world_t w;
    gameplay_init(&game, 1, 3);
    int free_grunt = gameplay_spawn(&game, 1, 1, 400, GP_GRUNT, GP_COVENANT, start, 0);
    w = world(&free_run);
    ticks(240, &w);
    memcpy(after, game.actors[free_grunt].pos, sizeof(after));
    CHECK(free_run.moves > 0 || free_run.shots > 0 || after[0] != start[0], "the control grunt moves or fires (%d moves %d shots)", free_run.moves, free_run.shots);
    gameplay_init(&game, 1, 3);
    int grunt = gameplay_spawn(&game, 1, 1, 400, GP_GRUNT, GP_COVENANT, start, 0);
    game.actors[grunt].ai_flags |= GP_AI_SEATED;
    w = world(&held_run);
    ticks(240, &w);
    CHECK(held_run.moves == 0 && held_run.shots == 0, "a seated unit neither walks nor fires (%d moves %d shots)", held_run.moves, held_run.shots);
    CHECK(game.actors[grunt].pos[0] == start[0] && game.actors[grunt].pos[1] == start[1] && game.actors[grunt].state != GP_DEAD, "and stays where the seat put it");
    CHECK((game.actors[grunt].ai_flags & GP_AI_SEATED), "the flag is the vehicle table's: gameplay_update does not clear it");
    float health = game.actors[grunt].health, shield = game.actors[grunt].shield;
    gameplay_damage_actor(&game, grunt, 5, &w);
    CHECK(game.actors[grunt].health < health || game.actors[grunt].shield < shield, "damage still applies to a rider");
    /* units.c:6746-6757 (OpenCE): a rider takes no hard ping (no clip, no state change); a soft ping still plays (units.c:6712) */
    dfixture_t df;
    gameplay_init(&game, 1, 3);
    grunt = gameplay_spawn(&game, 1, 1, 400, GP_GRUNT, GP_COVENANT, start, 0);
    game.actors[grunt].ai_flags |= GP_AI_SEATED;
    gameplay_set_actor_thresholds(&game, grunt, 0.1f, 0.5f, 0.7f, 9, 0);
    memset(&df, 0, sizeof(df)); df.slot = grunt;
    w = dworld(&df);
    shoot(grunt, 27, 0, &w);   /* 30 hp grunt: body 0.6, over the hard 0.5, under the kill 0.7 (a kill is no ping) */
    CHECK(df.pings == 0 && game.actors[grunt].ping_kind == GP_PING_NONE && game.actors[grunt].state != GP_DEAD, "a seated grunt hard hit, alive: no hard ping (%d pings)", df.pings);
    gameplay_init(&game, 1, 3);
    grunt = gameplay_spawn(&game, 1, 1, 400, GP_GRUNT, GP_COVENANT, start, 0);
    game.actors[grunt].ai_flags |= GP_AI_SEATED;
    gameplay_set_actor_thresholds(&game, grunt, 0.1f, 0.5f, 0.7f, 9, 0);
    memset(&df, 0, sizeof(df)); df.slot = grunt;
    w = dworld(&df);
    shoot(grunt, 15, 0, &w);
    CHECK(df.pings == 1 && df.kind_at_ping == GP_PING_SOFT, "a seated grunt soft hit: one soft ping (%d pings)", df.pings);
    gameplay_init(&game, 1, 3);
    grunt = gameplay_spawn(&game, 1, 1, 400, GP_GRUNT, GP_COVENANT, start, 0);
    gameplay_set_actor_thresholds(&game, grunt, 0.1f, 0.5f, 0.7f, 9, 0);
    memset(&df, 0, sizeof(df)); df.slot = grunt;
    w = dworld(&df);
    shoot(grunt, 27, 0, &w);
    CHECK(df.pings == 1 && df.kind_at_ping == GP_PING_HARD, "unseated control grunt: hard ping (%d pings)", df.pings);
}

/* CE fidelity G / V1: a seated unit that guns its vehicle (gameplay_set_gunner_ops) runs the combat fire model with the vehicle weapon's firing variant
 * (actor_combat.c:441) and hands the trigger and the burst aim to the level; a passenger (weapon_of 0) still never fires. Over c40's weapons.bin. */
static int g_pulls, g_calls, g_slot = -1;
static unsigned g_kind;
static float g_aim[3];
static int g_weapon_of(void *user, int slot, unsigned *kind, float muzzle[3]) {
    (void)user;
    if (slot != g_slot) return 0;
    *kind = g_kind;
    memcpy(muzzle, game.actors[slot].pos, 12); muzzle[2] += 0.8f;
    return 1;
}
static void g_fire(void *user, int slot, int pull, const float aim[3], float error) {
    (void)user; (void)error;
    if (slot != g_slot) return;
    g_calls++; g_pulls += pull;
    if (aim) memcpy(g_aim, aim, 12);
}
static void seated_gunner(void) {
    const gameplay_gunner_ops_t ops = { g_weapon_of, g_fire, NULL };   /* 9c P2: no passenger rule: a passenger never fires */
    unsigned turret = 0;
    for (unsigned i = 0; i < wpn_mount_count(); i++) {
        const wpn_def_t *d = weapon_def_any(wpn_mount_at(i)->weapon);
        if (d && wpn_mount_at(i)->marker_count[0] == 3) turret = wpn_mount_at(i)->weapon;   /* the c gun turret: three primary markers */
    }
    CHECK(turret >= WPN_TYPES && wpn_vehicle_ai_fire(turret), "c40 has the turret gun and its gunner's firing variant");
    if (turret < WPN_TYPES) return;
    bind_weapon_tables();
    fixture_t f = {0};
    gameplay_world_t w = world(&f);
    gameplay_init(&game, 1, 3);
    float start[3] = {6, 0, 0};
    g_slot = gameplay_spawn(&game, 1, 1, 400, GP_GRUNT, GP_COVENANT, start, 0);
    game.actors[g_slot].ai_flags |= GP_AI_SEATED;
    g_kind = turret; g_pulls = g_calls = 0;
    gameplay_set_gunner_ops(&ops);
    ticks(300, &w);
    CHECK(g_calls > 0 && g_pulls > 0, "the seated gunner pulls its vehicle's trigger (%d pulls in %d ticks)", g_pulls, g_calls);
    CHECK(f.shots == 0 && game.actors[g_slot].pos[0] == start[0], "and fires nothing of its own, nor walks (%d own shots)", f.shots);
    CHECK(fabsf(g_aim[0] - player[0]) < 2.0f && fabsf(g_aim[1] - player[1]) < 2.0f, "it aims at the player (%.2f %.2f)", g_aim[0], g_aim[1]);
    g_slot = -1; g_pulls = 0;
    gameplay_init(&game, 1, 3);
    int rider = gameplay_spawn(&game, 1, 1, 400, GP_GRUNT, GP_COVENANT, start, 0);
    game.actors[rider].ai_flags |= GP_AI_SEATED;
    fixture_t f2 = {0};
    w = world(&f2);
    ticks(300, &w);
    CHECK(g_pulls == 0 && f2.shots == 0, "a passenger (no gun) never fires");
    /* actors.c:1630, actor_combat.c:1350-1376, actor_perception.c:6700: a bombarding gunner keeps shelling near the last seen spot after the sight is lost; another one stops */
    for (int shell = 0; shell < 2; shell++) {
        fixture_t f3 = {0};
        w = world(&f3);
        gameplay_init(&game, 1, 3);
        g_slot = gameplay_spawn(&game, 1, 1, 400, GP_GRUNT, GP_COVENANT, start, 0);
        gameplay_actor_t *ga = &game.actors[g_slot];
        ga->ai_flags |= GP_AI_SEATED; ga->vlink = GP_VLINK_LINKED; ga->variant = 0;
        const wpn_ai_fire_t *vf = wpn_vehicle_ai_fire(turret);   /* the weapon's variant, b6 boot: matched 0 on the actor's */
        CHECK(vf->firing_tag != wpn_ai_fire_at(0)->firing_tag, "bombard: the weapon's variant is not the actor's");
        gameplay_set_bombard(shell ? vf->firing_tag : 0u, shell ? 7.0f : 0.0f);
        ticks(120, &w);
        float spot[3];
        memcpy(spot, ga->last_target, 12);
        f3.blocked = 1;
        ticks(60, &w);   /* the burst under way ends */
        g_pulls = 0;
        ticks(120, &w);
        if (shell) {
            const float d = sqrtf((g_aim[0] - spot[0]) * (g_aim[0] - spot[0]) + (g_aim[1] - spot[1]) * (g_aim[1] - spot[1]));
            CHECK(g_pulls > 0 && fabsf(d - 7.0f) < 3.0f, "bombard: pulls go on with no sight (%d), %.2f wu from the spot", g_pulls, d);
        } else CHECK(g_pulls == 0, "no bombard row: no pulls with no sight (%d)", g_pulls);
    }
    gameplay_set_bombard(0u, 0.0f);
    g_slot = -1;
    gameplay_set_gunner_ops(NULL);
}

/* 9c P2: units.c:7579 unit_clip_to_aiming_bounds over the seat frame (gameplay_seat_clip_aim), no assets */
static void seat_aim_clip(void) {
    gameplay_seat_fire_t s;
    memset(&s, 0, sizeof(s));
    s.forward[0] = 1.0f; s.left[1] = 1.0f; s.up[2] = 1.0f;
    s.bounds[0] = -1.5707963f; s.bounds[1] = 1.5707963f; s.bounds[2] = -0.3926991f; s.bounds[3] = 0.5235988f;   /* the marine W-passenger rifle class */
    s.aim = 1;
    const float from[3] = { 0, 0, 0 };
    float aim[3] = { 5.0f, 1.0f, 0.5f };
    CHECK(!gameplay_seat_clip_aim(&s, from, aim) && aim[0] == 5.0f && aim[1] == 1.0f && aim[2] == 0.5f, "inside the aiming screen: unchanged");
    float back[3] = { -5.0f, 0.01f, 0.0f };
    CHECK(gameplay_seat_clip_aim(&s, from, back) && fabsf(back[0]) < 1e-3f && fabsf(back[1] - 5.0f) < 1e-3f && fabsf(back[2]) < 1e-3f,
          "behind, a little left: yaw clipped to the left bound, the distance kept (%.3f %.3f %.3f)", back[0], back[1], back[2]);
    float high[3] = { 5.0f, 0.0f, 5.0f };
    const float len = sqrtf(50.0f);
    CHECK(gameplay_seat_clip_aim(&s, from, high) && fabsf(high[2] - len * 0.5f) < 1e-3f && fabsf(high[0] - len * 0.8660254f) < 1e-3f, "45 degrees up: clipped to the 30 degree bound");
    float low[3] = { 5.0f, 0.0f, -5.0f };
    CHECK(gameplay_seat_clip_aim(&s, from, low) && fabsf(low[2] + len * 0.3826834f) < 1e-3f, "45 degrees down: clipped to -22.5");
    s.aim = 0;
    float any[3] = { -5.0f, 0.0f, 0.0f };
    CHECK(!gameplay_seat_clip_aim(&s, from, any) && any[0] == -5.0f, "no aiming screen: never clipped (aiming_with_euler_screen FALSE)");
}

/* 9c P2: a seated unit that guns nothing fires its own weapon through the normal actor fire path when the level's passenger rule allows it (ai/actors.c:984 actor_get_weapon,
 * units.c:2399 unit_can_use_weapon), from the muzzle the level gives (the seat pose's hand), clipped to the seat's aiming screen. */
static int ps_allow = 1, ps_slot = -1;
static float ps_forward[3] = { -1.0f, 0.0f, 0.0f };
static uint8_t ps_aim;
static int ps_weapon_of(void *user, int slot, unsigned *kind, float muzzle[3]) { (void)user; (void)slot; (void)kind; (void)muzzle; return 0; }
static void ps_fire(void *user, int slot, int pull, const float aim[3], float error) { (void)user; (void)slot; (void)pull; (void)aim; (void)error; }
static int ps_passenger(void *user, int slot, gameplay_seat_fire_t *out) {
    (void)user;
    if (!ps_allow || slot != ps_slot) return 0;
    memset(out, 0, sizeof(*out));
    memcpy(out->muzzle, game.actors[slot].pos, 12); out->muzzle[2] += 1.0f;
    memcpy(out->forward, ps_forward, 12);
    out->left[0] = -ps_forward[1]; out->left[1] = ps_forward[0];
    out->up[2] = 1.0f;
    out->bounds[0] = -1.5707963f; out->bounds[1] = 1.5707963f; out->bounds[2] = -0.4f; out->bounds[3] = 0.5f;
    out->aim = ps_aim;
    return 1;
}
static void seated_passenger(void) {
    const gameplay_gunner_ops_t ops = { ps_weapon_of, ps_fire, ps_passenger };
    bind_weapon_tables();
    for (int round = 0; round < 3; round++) {
        gameplay_init(&game, 1, 13);
        float where[3] = { 6, 0, 0 };
        ps_slot = gameplay_spawn(&game, 70, 1, 1, GP_GRUNT, GP_COVENANT, where, 3.14159f);
        game.actors[ps_slot].ai_trigger = weapon_def(WPN_PLASMA_PISTOL)->first_trigger;
        game.actors[ps_slot].weapon = WPN_PLASMA_PISTOL;
        game.actors[ps_slot].cooldown = 0;
        game.actors[ps_slot].ai_flags |= GP_AI_SEATED;
        ps_allow = round != 1;
        ps_aim = round == 2;
        ps_forward[0] = round == 2 ? 1.0f : -1.0f;   /* round 2: the seat faces away from the player, its screen spans +-90 degrees */
        gameplay_set_gunner_ops(&ops);
        pfixture_t f = {0};
        gameplay_world_t w = pworld(&f);
        int shots = 0, near_muzzle = 1, sideways = 1;
        unsigned seen[GP_MAX_PROJECTILES] = {0};
        for (int t = 0; t < 400; t++) {
            pticks(1, &w);
            for (int i = 0; i < GP_MAX_PROJECTILES; i++) {
                const gameplay_projectile_t *p = &game.projectiles[i];
                if (!p->active || p->owner != ps_slot || seen[i] == p->serial + 1u) continue;
                seen[i] = p->serial + 1u; shots++;
                const float dz = p->prev[2] - (where[2] + 1.0f), dx = p->prev[0] - where[0];
                if (dx * dx + dz * dz > 1.5f * 1.5f) near_muzzle = 0;
                const float sp = speed_of(p);
                if (sp > 0.0f && p->vel[0] / sp < -0.35f) sideways = 0;   /* toward the player (-x) */
            }
        }
        if (round == 0) {
            CHECK(shots > 0, "a passenger whose seat can use its weapon fires it (%d shots)", shots);
            CHECK(near_muzzle, "from the seat's muzzle (1 wu over its feet here), not the standing chest");
            CHECK(game.actors[ps_slot].pos[0] == where[0], "and does not walk");
        } else if (round == 1) {
            CHECK(shots == 0, "a seat that cannot use the weapon: no shot (%d)", shots);
        } else {
            CHECK(shots > 0 && sideways, "the player behind the seat's aiming screen: the shots leave along its edge, never toward him (%d shots)", shots);
        }
    }
    ps_slot = -1;
    gameplay_set_gunner_ops(NULL);
}

/* ---- the player's melee fan (units.c:9037): gameplay_melee ---- */
typedef struct { float fraction; unsigned material; int device; } mworld_t;
static float m_trace_m(void *user, const float from[3], const float to[3], float radius, unsigned *material, int *device) {
    const mworld_t *m = user;
    (void)from; (void)to; (void)radius;
    *material = m->material; *device = m->device;
    return m->fraction;
}
static wpn_melee_t pistol_melee(void) {
    wpn_melee_t m; memset(&m, 0, sizeof(m));
    m.damage_sound = m.anim_sound = WPN_NONE; m.damage = m.response = WPN_NO_DAMAGE;
    m.damage_min = 40.0f; m.damage_lo = 50.0f; m.damage_hi = 60.0f; m.fp_ticks = 45; m.key_frame = 4;
    return m;
}
static float melee_loss(unsigned kind, unsigned faction, const float at[3], float scale, const wpn_melee_t *m, mworld_t *mw, int *actor_out) {
    gameplay_init(&game, 1, 31);
    int s = gameplay_spawn(&game, 1, 1, 1, kind, (uint8_t)faction, at, 0);
    float before = game.actors[s].health;
    gameplay_world_t w = { NULL, NULL, NULL, NULL, NULL, mw ? m_trace_m : NULL, NULL, NULL };
    w.user = mw;
    gameplay_melee_t r = gameplay_melee(&game, eye, direction, m, scale, &w);
    if (actor_out) *actor_out = r.actor == s ? s : r.actor;
    return before - game.actors[s].health;
}
/* F-PARITY-EVADE: the dive. OpenCE actions.c:3495 actor_action_try_to_dive starts the unit's animation impulse, the clip's frame info then moves and turns it (bipeds.c:3633-3764:
 * turn by dyaw first, then dx forward / dy left in the new frame; units.c:10432 the last frame's info is never applied). The clip's length and frame info are the level's (ops). */
typedef struct { int shots, dives, seen[64], nseen; unsigned kind; uint32_t id; float to[3], at[3]; } dive_fixture_t;
static unsigned dive_ticks_fn(void *user, int actor, unsigned kind) { (void)user; (void)actor; return kind == GP_DIVE_LEFT ? 12u : kind == GP_DIVE_FRONT ? 40u : 0u; }
static int dive_motion_fn(void *user, int actor, unsigned kind, unsigned frame, float out[3]) {
    dive_fixture_t *f = user;
    (void)actor; (void)kind;
    if (f->nseen < 64) f->seen[f->nseen++] = (int)frame;
    if (frame >= 11u) return 0;   /* the last frame has no info */
    out[0] = 0.10f; out[1] = 0.02f; out[2] = 0.10f;
    return 1;
}
static void dive_event(void *user, unsigned kind, uint32_t id, const float pos[3], const float to[3]) {
    dive_fixture_t *f = user;
    f->shots += kind == GP_EVENT_ACTOR_SHOT;
    if (kind == GP_EVENT_ACTOR_DIVE) { f->dives++; f->id = id; f->kind = (unsigned)to[2]; memcpy(f->to, to, sizeof(f->to)); memcpy(f->at, pos, sizeof(f->at)); }
}
static float dive_world_trace(void *user, const float from[3], const float to[3], float radius) { (void)user; (void)from; (void)to; (void)radius; return 1.0f; }
static int dive_world_move(void *user, float pos[3], const float delta[3]) { (void)user; for (int k = 0; k < 3; k++) pos[k] += delta[k]; return 0; }
static void ai_dive(void) {
    dive_fixture_t f = {0};
    gameplay_world_t w = { dive_world_trace, dive_world_move, dive_event, &f, NULL, NULL, NULL, NULL };
    gameplay_init(&game, 1, 77);
    int e = gameplay_spawn(&game, 1, 0, 1, GP_ELITE, GP_COVENANT, enemy, 3.14159f);
    gameplay_actor_t *a = &game.actors[e];
    gameplay_set_dive_ops(NULL);
    CHECK(!gameplay_actor_dive(&game, a, GP_DIVE_LEFT, &w) && gameplay_actor_diving(&game, a) == -1, "no ops: nobody dives");
    ticks(120, &w);
    CHECK(f.shots > 0, "the elite fights before the dive (%d shots)", f.shots);
    gameplay_dive_ops_t ops = { dive_ticks_fn, dive_motion_fn, &f };
    gameplay_set_dive_ops(&ops);
    CHECK(!gameplay_actor_dive(&game, a, GP_DIVE_BACK, &w) && !gameplay_actor_dive(&game, a, GP_DIVE_KINDS, &w), "a kind the actor has no clip for is refused (ticks 0), as is a kind out of range");
    a->melee_state = GP_MELEE_SWING;
    CHECK(!gameplay_actor_dive(&game, a, GP_DIVE_LEFT, &w), "a swing owns the body");
    a->melee_state = GP_MELEE_CHARGE;
    CHECK(!gameplay_actor_dive(&game, a, GP_DIVE_LEFT, &w), "and a charge does not dive (actions.c:4770)");
    a->melee_state = GP_MELEE_NONE;
    game.gren[e].wind = 3;
    CHECK(!gameplay_actor_dive(&game, a, GP_DIVE_LEFT, &w), "no dive in the wind-up of a throw");
    game.gren[e].wind = 0;
    a->dcrouch = GP_DCROUCH_DOWN;
    CHECK(!gameplay_actor_dive(&game, a, GP_DIVE_LEFT, &w), "a crouched actor does not dive (the stand seat's clips only)");
    a->dcrouch = 0;
    a->goal_valid = 1; a->goal[0] = 30.0f; a->goal[1] = 0.0f; a->goal[2] = 0.0f;
    const float yaw0 = a->yaw, x0 = a->pos[0], y0 = a->pos[1];
    const int shots0 = f.shots;
    int started = gameplay_actor_dive(&game, a, GP_DIVE_LEFT, &w);
    CHECK(started == 1 && f.dives == 1 && f.id == a->id && f.kind == GP_DIVE_LEFT, "the dive starts and says so (started %d dives %d id %u/%u kind %u)", started, f.dives, (unsigned)f.id, (unsigned)a->id, f.kind);
    CHECK(fabsf(f.to[0] - cosf(yaw0)) < 1e-3f && fabsf(f.to[1] - sinf(yaw0)) < 1e-3f && f.at[0] == x0, "the event carries the facing and the feet");
    CHECK(gameplay_actor_diving(&game, a) == GP_DIVE_LEFT && !a->goal_valid && !gameplay_actor_dive(&game, a, GP_DIVE_LEFT, &w), "diving, the goal dropped, no second dive on top");
    gameplay_t mid;
    memset(&mid, 0, sizeof(mid));
    ticks(5, &w);
    CHECK(gameplay_actor_dive_age(&game, a) == 5 && gameplay_actor_diving(&game, a) == GP_DIVE_LEFT, "five ticks in: the clip's frame 5");
    CHECK(gameplay_copy(&mid, &game) == 0 && gameplay_actor_diving(&mid, &mid.actors[e]) == GP_DIVE_LEFT && gameplay_actor_dive_age(&mid, &mid.actors[e]) == 5, "a checkpoint copy keeps the dive and its age");
    gameplay_release(&mid);
    ticks(7, &w);
    CHECK(gameplay_actor_diving(&game, a) == -1 && gameplay_actor_dive_age(&game, a) == 0, "the clip's 12th tick ends it");
    CHECK(f.shots == shots0, "no shot, no throw while it dives (%d -> %d)", shots0, f.shots);
    int in_order = f.nseen == 12;
    for (int k = 0; k < f.nseen && k < 12; k++) in_order &= f.seen[k] == k;
    CHECK(in_order, "the clip's frames 0..11 were read once each, in order (%d reads)", f.nseen);
    float yaw = yaw0, x = x0, y = y0;
    for (int k = 0; k < 11; k++) { yaw += 0.10f; x += 0.10f * cosf(yaw) - 0.02f * sinf(yaw); y += 0.10f * sinf(yaw) + 0.02f * cosf(yaw); }
    CHECK(fabsf(a->yaw - yaw) < 1e-3f && fabsf(a->pos[0] - x) < 1e-3f && fabsf(a->pos[1] - y) < 1e-3f, "the root motion: turn first, then forward / left in the new frame (%f %f %f vs %f %f %f)", a->pos[0], a->pos[1], a->yaw, x, y, yaw);
    ticks(120, &w);
    CHECK(f.shots > shots0, "and it fights again afterwards");
    CHECK(gameplay_actor_dive(&game, a, GP_DIVE_FRONT, &w) == 1, "a clip of 40 ticks starts");
    a->state = GP_DEAD;
    CHECK(gameplay_actor_diving(&game, a) == -1, "a dead actor does not dive");
    gameplay_set_dive_ops(NULL);
}

/* A dive and a charge are both the body's animation: the hunter of melee_ai, in reach, dives first; no charge starts under the clip (actor_move_animation_busy), it charges after. */
static void dive_melee(void) {
    int idx = gameplay_variant_index(B30_HUNTER);
    const wpn_ai_fire_t *hf = idx >= 0 ? wpn_ai_fire_at((unsigned)idx) : NULL;
    if (!hf || hf->melee_range != 4.0f) { puts("SKIP dive vs melee: the weapons.bin given is not b30's"); return; }
    bind_weapon_tables();
    dive_fixture_t f = {0};
    gameplay_world_t w = { dive_world_trace, dive_world_move, dive_event, &f, NULL, NULL, NULL, NULL };
    gameplay_dive_ops_t ops = { dive_ticks_fn, dive_motion_fn, &f };
    gameplay_set_dive_ops(&ops);
    gameplay_init(&game, 1, 21);
    float at[3] = { 3.5f, 0, 0 };
    int h = spawn_melee(80, GP_HUNTER, B30_HUNTER, at, 3.14159f);
    game.actors[h].cooldown = 1000;
    CHECK(h >= 0 && gameplay_actor_dive(&game, &game.actors[h], GP_DIVE_LEFT, &w) == 1, "the hunter in melee reach starts a dive");
    int started = 0;
    for (int t = 0; t < 12; t++) { ticks(1, &w); started |= game.actors[h].melee_state != GP_MELEE_NONE; }
    CHECK(!started && gameplay_actor_diving(&game, &game.actors[h]) == -1, "no charge, no swing under the dive clip (%d)", started);
    for (int t = 0; t < 200 && !started; t++) { ticks(1, &w); started |= game.actors[h].melee_state != GP_MELEE_NONE; }
    CHECK(started, "and it charges once the clip is over");
    gameplay_set_dive_ops(NULL);
}

static void melee_fan(void) {
    wpn_melee_t m = pistol_melee();
    const float near_hunter[3] = {0.6f, 0, 0}, far_hunter[3] = {1.6f, 0, 0};
    int actor = -2;
    float standing = melee_loss(GP_HUNTER, GP_COVENANT, near_hunter, 0.0f, &m, NULL, &actor);
    CHECK(actor >= 0 && standing > 0.0f, "a standing blow strikes the hunter in reach (loss %f)", standing);
    float running = melee_loss(GP_HUNTER, GP_COVENANT, near_hunter, 1.0f, &m, NULL, &actor);
    float airborne = melee_loss(GP_HUNTER, GP_COVENANT, near_hunter, 1.5f, &m, NULL, &actor);
    CHECK(standing / running > 0.6f && standing / running < 0.85f, "damage.c:1487 scale 0 is the lower bound 40, scale 1 is 50..60 (%f vs %f)", standing, running);
    CHECK(airborne > running + 3.0f, "the airborne scale 1.5 hits harder than a run (%f vs %f)", airborne, running);
    float miss = melee_loss(GP_HUNTER, GP_COVENANT, far_hunter, 1.0f, &m, NULL, &actor);
    CHECK(actor == -1 && miss == 0.0f, "an actor past 0.8 wu is not struck");
    float friend_loss = melee_loss(GP_MARINE, GP_HUMAN, near_hunter, 1.0f, &m, NULL, &actor);
    CHECK(actor >= 0 && friend_loss == 0.0f, "a friend is struck (it blocks) but takes no damage without friendly fire");
    /* the world stops the rays short: a wall at 0.3 of the way shadows the actor and gives its material for the sound */
    mworld_t wall = { 0.3f, 7u, -1 };
    float shadowed = melee_loss(GP_HUNTER, GP_COVENANT, near_hunter, 1.0f, &m, &wall, &actor);
    CHECK(actor == -1 && shadowed == 0.0f, "an actor behind a wall is not struck");
    gameplay_world_t w = { NULL, NULL, NULL, &wall, NULL, m_trace_m, NULL, NULL };
    gameplay_init(&game, 1, 31);
    gameplay_melee_t r = gameplay_melee(&game, eye, direction, &m, 1.0f, &w);
    CHECK(r.actor == -1 && r.device == -1 && r.hit && r.material == 7, "a wall gives its material (metal thick) and a hit");
    mworld_t door = { 0.5f, 0xFFu, 12 };
    w.user = &door;
    r = gameplay_melee(&game, eye, direction, &m, 1.0f, &w);
    CHECK(r.actor == -1 && r.device == 12 && r.hit, "a door struck with no actor in the way is reported");
    mworld_t open = { 1.0f, 0xFFu, -1 };
    w.user = &open;
    r = gameplay_melee(&game, eye, direction, &m, 1.0f, &w);
    CHECK(r.actor == -1 && r.device == -1 && !r.hit && r.material == 0xFFFFu, "open air strikes nothing");
    /* the nearest of two actors, a biped over a farther one (units.c:9143-9154) */
    gameplay_init(&game, 1, 31);
    int far_s = gameplay_spawn(&game, 1, 1, 1, GP_HUNTER, GP_COVENANT, (const float[3]){0.7f, 0, 0}, 0);
    int near_s = gameplay_spawn(&game, 2, 1, 1, GP_HUNTER, GP_COVENANT, (const float[3]){0.45f, 0, 0}, 0);
    float fh = game.actors[far_s].health, nh = game.actors[near_s].health;
    w.user = &open;
    r = gameplay_melee(&game, eye, direction, &m, 1.0f, &w);
    CHECK(r.actor == near_s && game.actors[near_s].health < nh && game.actors[far_s].health == fh, "the nearer actor takes the blow");
    CHECK(gameplay_melee(&game, eye, (const float[3]){0, 0, 0}, &m, 1.0f, &w).actor == -1, "a zero aim strikes nothing");
}

/* ---- PERF_PLAN phases 6 and 7: the PVS gate, the sheet-free sight ray, the friend-pill line of fire, the catch-up cap, dormancy ---- */
static int pvs_deny, pvs_activated, sight_calls;
static float sight_cb(void *user, const float a[3], const float b[3]) { (void)user; (void)a; (void)b; sight_calls++; return 1.0f; }
static int pvs_cb(void *user, int a, int b) { (void)user; (void)b; return !pvs_deny || (a == -2 && pvs_activated); }   /* -2: the players' combined PVS (dormancy), which a script-activated object's cluster joins (players.c:1797-1847); -1 (sight) never does */
static gameplay_world_t pvs_world(fixture_t *f) {
    gameplay_world_t w = { world_trace, world_move, event, f, NULL, NULL, sight_cb, pvs_cb };
    return w;
}

static void perf_fidelity(void) {
    /* 6.1: the PVS says no: no sight ray at all, the enemy never acquires */
    gameplay_init(&game, 1, 3);
    gameplay_spawn(&game, 1, 0, 1, GP_ELITE, GP_COVENANT, enemy, 0);
    fixture_t f = {0}; gameplay_world_t w = pvs_world(&f);
    pvs_deny = 1; sight_calls = 0;
    ticks(300, &w);
    CHECK(!f.shots && !sight_calls && game.player.shield == 100, "a denying PVS gate suppresses sight (%d rays, %d shots)", sight_calls, f.shots);
    /* 6.2 / 6.3: sight goes through trace_sight; the line of fire never traces the world (a world that blocks every ray, a sight ray that does
     * not: OpenCE's sight ignores the two-sided surfaces the world trace stops at, and ai_test_line_of_fire tests friend pills only) */
    pvs_deny = 0; f.blocked = 1; f.shots = 0;
    ticks(300, &w);
    CHECK(sight_calls > 0 && f.shots > 0, "sight by trace_sight, line of fire without the world (%d rays, %d shots)", sight_calls, f.shots);
    f.blocked = 0;

    /* 6.3: an ally on the line of fire blocks it (AI friend: a sphere of radius + 0.15 at feet + radius); off the line it does not */
    gameplay_init(&game, 1, 3);
    gameplay_spawn(&game, 1, 0, 1, GP_ELITE, GP_COVENANT, enemy, 0);
    float ally_pos[3] = { 2.5f, 0, 0 };   /* half a unit in front of the shooter: the burst's aim offsets cannot clear it */
    int ally = gameplay_spawn(&game, 2, 0, 2, GP_GRUNT, GP_COVENANT, ally_pos, 0);
    game.actors[ally].weapon = GP_NO_WEAPON;   /* the ally only stands there */
    game.actors[ally].radius = 0.5f;           /* a grunt's 0.16 wu sphere (top at 0.47 wu) lets the elite fire over its head, as OpenCE's would */
    fixture_t g2 = {0}; gameplay_world_t w2 = pvs_world(&g2);
    ticks(300, &w2);
    CHECK(!g2.shots && game.player.shield == 100, "an ally in the way blocks the line of fire (%d shots)", g2.shots);
    gameplay_init(&game, 1, 3);   /* afresh: a burst held by a blocked line keeps walking its aim (ai_fire_step), so the old one aims anywhere */
    gameplay_spawn(&game, 1, 0, 1, GP_ELITE, GP_COVENANT, enemy, 0);
    ally_pos[1] = 2.0f;
    ally = gameplay_spawn(&game, 2, 0, 2, GP_GRUNT, GP_COVENANT, ally_pos, 0);
    game.actors[ally].weapon = GP_NO_WEAPON; game.actors[ally].radius = 0.5f;
    ticks(300, &w2);
    CHECK(g2.shots > 0, "the ally out of the way: it fires");

    /* 6.7 [D]: a frame owing more than GP_MAX_STEPS ticks (2 campaign, 6 in the MP ELF) runs GP_MAX_STEPS and drops the rest; 0.2 s is 6 ticks, no drop in the MP build */
    gameplay_init(&game, 1, 3);
    unsigned tick = game.tick, dropped = game.dropped_ticks;
    gameplay_update(&game, GP_STEP * (float)(GP_MAX_STEPS + 4), player, NULL);
    CHECK(game.tick == tick + GP_MAX_STEPS && game.dropped_ticks == dropped + 1, "catch-up cap: %u ticks, %u dropped", game.tick - tick, game.dropped_ticks - dropped);

    /* 7: out of the player's PVS for 60 ticks (after the once-a-second desire refresh) the actor sleeps: it stops moving */
    gameplay_init(&game, 1, 4);
    float route[2][3] = { { 20, 0, 0 }, { 20, 20, 0 } }, start[3] = { 10, 0, 0 };
    int crew = gameplay_spawn(&game, 1, 1, 1, GP_CREW, GP_HUMAN, start, 0);
    gameplay_set_waypoints(&game, crew, route, 2);
    fixture_t g3 = {0}; gameplay_world_t w3 = pvs_world(&g3);
    pvs_deny = 1;
    ticks(29, &w3);
    CHECK(!game.actors[crew].dormant && game.actors[crew].dormant_desire == 0, "no desire before the refresh tick");
    ticks(59, &w3);   /* tick 30 sets the desire and counts the first of its 60 ticks */
    CHECK(!game.actors[crew].dormant && game.actors[crew].dormant_desire, "not before 60 ticks of desire");
    ticks(1, &w3);
    CHECK(game.actors[crew].dormant, "dormant after 60 ticks out of the PVS");
    float at = game.actors[crew].pos[0];
    ticks(20, &w3);
    CHECK(game.actors[crew].pos[0] == at && game.actors[crew].state == GP_IDLE, "a dormant actor does not move");
    gameplay_damage_actor(&game, crew, 1.0f, &w3);
    CHECK(!game.actors[crew].dormant && game.actors[crew].dormant_ticks == 0, "damage wakes it the same tick");
    ticks(1, &w3);
    CHECK(game.actors[crew].pos[0] != at, "awake again: it walks on");
    ticks(120, &w3);
    CHECK(game.actors[crew].dormant, "asleep again while still out of view");
    pvs_deny = 0;
    ticks(30, &w3);
    CHECK(!game.actors[crew].dormant, "PVS re-entry wakes it within the one-second refresh");
    /* fighting the player: it may not sleep (actors.c:3991-4003) */
    gameplay_init(&game, 1, 4);
    int elite = gameplay_spawn(&game, 1, 1, 1, GP_ELITE, GP_COVENANT, enemy, 0);
    game.actors[elite].cooldown = 1000;   /* holds its fire */
    game.actors[elite].target = -1; game.actors[elite].last_seen = 100.0f;
    pvs_deny = 1;
    ticks(200, &w3);
    CHECK(!game.actors[elite].dormant, "an actor fighting the player never sleeps");
    game.actors[elite].ai_flags |= GP_AI_FORCE_ACTIVE; game.actors[elite].last_seen = 0.0f; game.actors[elite].target = -2;
    ticks(200, &w3);
    CHECK(!game.actors[elite].dormant, "ai_force_active keeps it awake");
    /* F103a: object_pvs_activate puts the object's cluster into the dormancy PVS only: an actor outside the player's PVS stays awake while it is on */
    gameplay_init(&game, 1, 4);
    crew = gameplay_spawn(&game, 1, 1, 1, GP_CREW, GP_HUMAN, start, 0);
    pvs_deny = 1; pvs_activated = 1;
    ticks(300, &w3);
    CHECK(!game.actors[crew].dormant && !game.actors[crew].dormant_desire, "an activated object's PVS keeps the actor awake");
    pvs_activated = 0;
    ticks(300, &w3);
    CHECK(game.actors[crew].dormant, "activation cleared: it sleeps again");
    pvs_deny = 0;
    /* NULL coarse_vis: never dormant (the other tests run that way) */
    gameplay_init(&game, 1, 4);
    crew = gameplay_spawn(&game, 1, 1, 1, GP_CREW, GP_HUMAN, start, 0);
    fixture_t g4 = {0}; gameplay_world_t w4 = world(&g4);
    ticks(300, &w4);
    CHECK(!game.actors[crew].dormant && !game.actors[crew].dormant_desire, "no PVS gate: never dormant");
}

/* ---- the Flood, sentinel and monitor kinds (OpenCE team relations game/game_allegiance.c; actors types flood / infection / carrier / sentinel) ---- */
static void flood_relations(void) {
    gameplay_init(&game, 1, 41);
    /* game_allegiance_initialize_for_new_map: only a team's own diagonal is friendly (CONFIRMED), so every pair of teams is hostile until a script allies it */
    CHECK(gameplay_factions_hostile(&game, GP_FLOOD, GP_HUMAN) && gameplay_factions_hostile(&game, GP_HUMAN, GP_FLOOD), "the Flood are hostile to the player and the marines");
    CHECK(gameplay_factions_hostile(&game, GP_FLOOD, GP_COVENANT) && gameplay_factions_hostile(&game, GP_FLOOD, GP_SENTINEL), "and to the covenant and the sentinels");
    CHECK(gameplay_factions_hostile(&game, GP_SENTINEL, GP_HUMAN) && gameplay_factions_hostile(&game, GP_COVENANT, GP_HUMAN), "a sentinel is an enemy of the player until a script allies them");
    CHECK(!gameplay_factions_hostile(&game, GP_FLOOD, GP_FLOOD) && !gameplay_factions_hostile(&game, GP_SENTINEL, GP_SENTINEL), "a team is friendly to itself");
    CHECK(!gameplay_factions_hostile(&game, GP_NEUTRAL, GP_HUMAN) && !gameplay_factions_hostile(&game, GP_FLOOD, GP_NEUTRAL), "no team (the monitor, the wounded marines): nobody's enemy");
    CHECK(gameplay_set_allegiance(&game, GP_HUMAN, GP_SENTINEL, 1) && !gameplay_factions_hostile(&game, GP_HUMAN, GP_SENTINEL) && !gameplay_factions_hostile(&game, GP_SENTINEL, GP_HUMAN),
          "ai_allegiance makes a pair friendly, both ways (c10, c20 ally the player and the sentinels)");
    CHECK(gameplay_factions_hostile(&game, GP_FLOOD, GP_SENTINEL) && gameplay_factions_hostile(&game, GP_FLOOD, GP_HUMAN), "and nobody else");
    CHECK(gameplay_set_allegiance(&game, GP_HUMAN, GP_SENTINEL, 0) && gameplay_factions_hostile(&game, GP_HUMAN, GP_SENTINEL), "ai_allegiance_remove makes them enemies again");
    CHECK(!gameplay_set_allegiance(&game, GP_NEUTRAL, GP_HUMAN, 1) && !gameplay_set_allegiance(&game, GP_HUMAN, GP_HUMAN, 0) && !gameplay_set_allegiance(&game, GP_HUMAN, GP_FACTIONS, 1) &&
          !gameplay_set_allegiance(NULL, GP_HUMAN, GP_FLOOD, 1), "bad pairs are refused");
    CHECK(gameplay_faction_of_team(1) == GP_PLAYER && gameplay_faction_of_team(2) == GP_HUMAN && gameplay_faction_of_team(3) == GP_COVENANT &&
          gameplay_faction_of_team(4) == GP_FLOOD && gameplay_faction_of_team(5) == GP_SENTINEL && gameplay_faction_of_team(0) == GP_NEUTRAL && gameplay_faction_of_team(6) == GP_UNUSED6 && gameplay_faction_of_team(7) == GP_NEUTRAL,
          "OpenCE team indices map to the port's factions (the player has a team of its own, GP_PLAYER)");
    gameplay_set_allegiance(&game, GP_HUMAN, GP_FLOOD, 1);
    static gameplay_t saved;
    gameplay_copy(&saved, &game);
    CHECK(!gameplay_factions_hostile(&saved, GP_HUMAN, GP_FLOOD), "the allegiance is part of the snapshot");
    gameplay_init(&game, 1, 41);
    CHECK(gameplay_factions_hostile(&game, GP_HUMAN, GP_FLOOD), "and a new map starts from the default");
}

static gameplay_t checkpoint_copy;
/* The incident counter of the player's allegiance with the humans (game_allegiance.c game_allegiance_incident, ai_communication.c:5909-6012): a kill of an ally the player is seen to make is a
 * betrayal (+3) unless the victim's encounter saw an enemy lately (an accident, +1); 5 breaks the pair; a decay time (450 ticks at difficulty 1) without one forgets an incident. */
/* #358: the damage category rule of a kill of an ally (ai_communication.c:5953-5966; jpt categories: 2 bullet, 3 grenade, 4 high explosive, 9 vehicle). */
static void allegiance_categories(void) {
    CHECK(gameplay_allegiance_increment(1, 1, 2) == 3 && gameplay_allegiance_increment(0, 1, 2) == 1 && gameplay_allegiance_increment(1, 0, 2) == 0, "a bullet: betrayal 3, accident 1, unseen 0");
    CHECK(gameplay_allegiance_increment(1, 1, 3) == 1 && gameplay_allegiance_increment(0, 1, 3) == 0, "a grenade: never a betrayal, and an accident with one is unobserved");
    CHECK(gameplay_allegiance_increment(1, 1, 4) == 3 && gameplay_allegiance_increment(0, 1, 4) == 0, "high explosive: a betrayal counts, an accident is unobserved");
    CHECK(gameplay_allegiance_increment(1, 1, 9) == 3 && gameplay_allegiance_increment(0, 1, 9) == 0, "a vehicle: a betrayal counts, an accident is unobserved");
    CHECK(gameplay_allegiance_increment(1, 0, 3) == 0 && gameplay_allegiance_increment(0, 1, 0) == 1, "nobody saw it: nothing; no definition (category 0): the plain rule");
}

static void allegiance_incidents(void) {
    gameplay_init(&game, 1, 90);
    game.friendly_damage = 1;
    fixture_t f = {0}; gameplay_world_t w = world(&f);
    static const float witness[3] = { 5, 3, 0 }, front[3] = { 3, 0, 0 };
    gameplay_spawn(&game, 1, 1, 1, GP_MARINE, GP_HUMAN, witness, 0);
    int first = gameplay_spawn(&game, 2, 1, 1, GP_MARINE, GP_HUMAN, front, 0);
    CHECK(first >= 0 && !game.allegiance[0].active, "no record before the script");
    gameplay_hitscan(&game, eye, direction, 50, 1000, &w);
    CHECK(game.actors[first].state == GP_DEAD && game.allegiance[0].incidents == 0 && !gameplay_factions_hostile(&game, GP_PLAYER, GP_HUMAN), "a kill without a record is no incident");
    gameplay_init(&game, 1, 91);
    game.friendly_damage = 1;
    gameplay_allegiance_record(&game, GP_PLAYER, GP_HUMAN, 1);
    CHECK(game.allegiance[0].active && game.allegiance[0].decay_time == 450 && !gameplay_allegiance_broken(&game, 0), "ai_allegiance player human arms the counter (decay 450 at difficulty 1)");
    gameplay_allegiance_record(&game, GP_HUMAN, GP_SENTINEL, 1);
    gameplay_allegiance_record(&game, GP_PLAYER, GP_COVENANT, 1);
    CHECK(!game.allegiance[1].active, "no other pair has a record");
    int alone = gameplay_spawn(&game, 2, 1, 1, GP_MARINE, GP_HUMAN, front, 0);
    gameplay_hitscan(&game, eye, direction, 50, 1000, &w);
    CHECK(game.actors[alone].state == GP_DEAD && game.allegiance[0].incidents == 0, "a kill nobody saw counts nothing");
    gameplay_spawn(&game, 1, 1, 1, GP_MARINE, GP_HUMAN, witness, 0);
    int betrayed = gameplay_spawn(&game, 3, 1, 1, GP_MARINE, GP_HUMAN, front, 0);
    gameplay_hitscan(&game, eye, direction, 50, 1000, &w);
    CHECK(game.actors[betrayed].state == GP_DEAD && game.allegiance[0].incidents == 3 && game.allegiance[0].decay_left == 450 && !gameplay_allegiance_broken(&game, 0), "a witnessed kill of a calm marine is a betrayal, +3");
    game.enemy_seen[1] = game.tick + 1u;   /* the encounter saw an enemy just now */
    int crossfire = gameplay_spawn(&game, 4, 1, 1, GP_MARINE, GP_HUMAN, front, 0);
    gameplay_hitscan(&game, eye, direction, 50, 1000, &w);
    CHECK(game.actors[crossfire].state == GP_DEAD && game.allegiance[0].incidents == 4, "in a fight it is an accident, +1");
    ticks(449, &w);
    CHECK(game.allegiance[0].incidents == 4, "nothing is forgotten before the decay time");
    ticks(1, &w);
    CHECK(game.allegiance[0].incidents == 3 && game.allegiance[0].decay_left == 450, "a decay time forgets one incident");
    game.enemy_seen[1] = 0;
    int last = gameplay_spawn(&game, 5, 1, 1, GP_MARINE, GP_HUMAN, front, 0);
    gameplay_hitscan(&game, eye, direction, 50, 1000, &w);
    CHECK(game.actors[last].state == GP_DEAD && game.allegiance[0].incidents == 6 && gameplay_allegiance_broken(&game, 0), "past 5 the pair breaks");
    CHECK(gameplay_factions_hostile(&game, GP_PLAYER, GP_HUMAN) && gameplay_factions_hostile(&game, GP_HUMAN, GP_PLAYER), "and the marines are the player's enemies (the friendly bits are clear)");
    gameplay_copy(&checkpoint_copy, &game);
    CHECK(gameplay_allegiance_broken(&checkpoint_copy, 0) && checkpoint_copy.allegiance[0].incidents == 6, "the break is part of the snapshot");
    ticks(450u * 6u - 1u, &w);
    CHECK(gameplay_allegiance_broken(&game, 0) && game.allegiance[0].incidents == 1, "still broken until the last incident is forgotten");
    ticks(1, &w);
    CHECK(!gameplay_allegiance_broken(&game, 0) && game.allegiance[0].incidents == 0 && !gameplay_factions_hostile(&game, GP_PLAYER, GP_HUMAN), "the last one mends it");
    gameplay_allegiance_restore(&game, 0, 1, 1, 7, 100);   /* a loaded save */
    CHECK(game.allegiance[0].active && game.allegiance[0].broken && game.allegiance[0].incidents == 7 && game.allegiance[0].decay_left == 100 && game.allegiance[0].decay_time == 450, "restore sets the record back");
    gameplay_allegiance_record(&game, GP_HUMAN, GP_PLAYER, 0);   /* ai_allegiance_remove: the record goes */
    CHECK(!game.allegiance[0].active && !gameplay_allegiance_broken(&game, 0), "remove drops the record");
    gameplay_init(&game, 3, 92);
    gameplay_allegiance_record(&game, GP_SENTINEL, GP_PLAYER, 1);
    CHECK(game.allegiance[1].active && game.allegiance[1].decay_time == 2700 && !game.allegiance[0].active, "the sentinels have their own record (2700 at difficulty 3)");
}

/* ai_berserk (ai_script.c:1261 -> actor_perception.c:2968 actor_berserk): a script turns the emotion on for any unit, and it stays until the script turns it off; the Hunter's own
 * rule would end it as soon as the unit has no target (berserk_update). forced_to_charge follows (gameplay_actor_berserk). */
static void script_berserk(void) {
    gameplay_init(&game, 1, 95);
    int a = gameplay_spawn(&game, 1, 1, 1, GP_MARINE, GP_HUMAN, enemy, 0);
    CHECK(a >= 0 && !gameplay_actor_berserk(&game.actors[a]), "a marine is not berserk");
    gameplay_actor_script_berserk(&game.actors[a], 1);
    CHECK(gameplay_actor_berserk(&game.actors[a]) && (game.actors[a].ai_flags & GP_AI_FORCE_BERSERK), "ai_berserk true");
    fixture_t f = {0}; gameplay_world_t w = world(&f);
    ticks(120, &w);
    CHECK(gameplay_actor_berserk(&game.actors[a]), "and it stays with nobody to fight");
    gameplay_actor_script_berserk(&game.actors[a], 0);
    CHECK(!gameplay_actor_berserk(&game.actors[a]) && !(game.actors[a].ai_flags & GP_AI_FORCE_BERSERK), "ai_berserk false ends it");
}

static void flood_spawns(void) {
    gameplay_init(&game, 1, 42);
    static const struct { unsigned kind, faction; float health, shield, height, radius; int weapon; } t[] = {
        { GP_FLOODCOMBAT, GP_FLOOD, 100.0f, 0.0f, 0.60f, 0.18f, 0 },
        { GP_INFECTION, GP_FLOOD, 0.01f, 0.0f, 0.214f, 0.12f, 1 },
        { GP_CARRIER, GP_FLOOD, 50.0f, 0.0f, 0.70f, 0.20f, 1 },
        { GP_SENTINEL_K, GP_SENTINEL, 80.0f, 0.0f, 0.233f, 0.38f, 0 },
        { GP_MONITOR, GP_NEUTRAL, 200.0f, 100.0f, 0.182f, 0.20f, 1 },
    };
    for (unsigned i = 0; i < sizeof(t) / sizeof(t[0]); i++) {
        int s = gameplay_spawn(&game, 10 + i, 1, 1, (uint8_t)t[i].kind, (uint8_t)t[i].faction, enemy, 0);
        CHECK(s >= 0, "kind %u spawns", t[i].kind);
        if (s < 0) continue;
        const gameplay_actor_t *a = &game.actors[s];
        CHECK(a->health == t[i].health && a->shield == t[i].shield && a->max_body == t[i].health && a->max_shield == t[i].shield, "kind %u health %f shield %f", t[i].kind, a->health, a->shield);
        CHECK(a->height == t[i].height && a->radius == t[i].radius, "kind %u pill %f x %f", t[i].kind, a->height, a->radius);
        CHECK((a->weapon == GP_NO_WEAPON) == (t[i].weapon != 0), "kind %u default arming %u", t[i].kind, a->weapon);
        CHECK(gameplay_actor_body_vitality(a) == 1.0f, "kind %u full body vitality", t[i].kind);
    }
    CHECK(game.actors[1].aim_flags == GP_AIM_INCONSEQUENTIAL && game.actors[0].aim_flags == 0 && game.actors[3].aim_flags == 0, "only the infection form is inconsequential to the aim assist (unit flags 0xc7ca2 bit 19)");
    CHECK(game.actors[0].autoaim_width == 0.06f && game.actors[2].autoaim_width == 0.0f && game.actors[3].autoaim_width == 0.18f, "autoaim widths come from the biped tags");
    CHECK(gameplay_spawn(&game, 99, 1, 1, GP_KIND_LAST + 1, GP_FLOOD, enemy, 0) == GP_SPAWN_INVALID, "a kind past the monitor is refused");
    CHECK(gameplay_spawn(&game, 99, 1, 1, GP_FLOODCOMBAT, GP_FACTIONS, enemy, 0) == GP_SPAWN_INVALID, "so is a faction past the last one (unused6)");
    CHECK(gameplay_spawn(&game, 98, 1, 1, GP_MARINE, GP_UNUSED6, enemy, 0) >= 0, "a marine_suicidal spawns on the unused6 team");
    /* one hit kills an infection form (actv body vitality 0.01) */
    gameplay_damage_actor(&game, 1, 1.0f, NULL);
    CHECK(game.actors[1].state == GP_DEAD, "an infection form dies of any damage");
}

/* flood combat forms without the bin: a weaponless form still acquires its target, and a hovering sentinel never leaves its place */
static void flood_no_bin(void) {
    gameplay_init(&game, 1, 43);
    fixture_t f = {0}; gameplay_world_t w = world(&f);
    int form = gameplay_spawn(&game, 1, 1, 1, GP_FLOODCOMBAT, GP_FLOOD, enemy, 3.14159f);
    int marine = gameplay_spawn(&game, 2, 2, 2, GP_MARINE, GP_HUMAN, (const float[3]){ 8, 0, 0 }, 0);
    game.actors[form].weapon = GP_NO_WEAPON;
    game.actors[marine].cooldown = 1000;   /* the marine holds its fire */
    game.player.dead = 1;
    ticks(40, &w);
    CHECK(game.actors[form].target == marine, "a weaponless Flood form targets the marine (%d)", game.actors[form].target);
    CHECK(game.actors[marine].target == form, "and the marine the form (the Flood are enemies of the marines)");
    CHECK(gameplay_actor_melee_only(&game.actors[form]) && !gameplay_actor_melee_only(&game.actors[marine]), "melee_only is the weaponless Flood kinds");
    CHECK(game.actors[form].pos[0] < 8.0f && game.actors[form].pos[0] != enemy[0], "it walks toward its target instead of holding 4 wu off (%f)", game.actors[form].pos[0]);
    /* src/ai.c holds an engaged unit at its firing position (GP_AI_HOLD): a weaponless Flood form ignores that and keeps closing in, a gunner obeys it */
    gameplay_init(&game, 1, 43);
    game.player.dead = 1;
    form = gameplay_spawn(&game, 1, 1, 1, GP_FLOODCOMBAT, GP_FLOOD, enemy, 3.14159f);
    marine = gameplay_spawn(&game, 2, 2, 2, GP_MARINE, GP_HUMAN, (const float[3]){ 8, 0, 0 }, 0);
    int gunner = gameplay_spawn(&game, 3, 1, 1, GP_FLOODCOMBAT, GP_FLOOD, (const float[3]){ 3, 6, 0 }, 3.14159f);
    game.actors[form].weapon = GP_NO_WEAPON; game.actors[form].ai_flags |= GP_AI_HOLD;
    game.actors[gunner].ai_flags |= GP_AI_HOLD; game.actors[gunner].cooldown = 1000;   /* armed (default arming), holds its place and its fire */
    game.actors[marine].cooldown = 1000;
    ticks(90, &w);
    CHECK(game.actors[form].pos[0] > 4.0f && game.actors[form].pos[0] < 7.7f, "a weaponless form ignores GP_AI_HOLD and approaches the marine at 8 wu (%f)", game.actors[form].pos[0]);
    CHECK(game.actors[gunner].pos[0] == 3.0f && game.actors[gunner].pos[1] == 6.0f, "an armed one holds its place");
    /* an unarmed crewman still never fights (the old rule) */
    gameplay_init(&game, 1, 43);
    game.player.dead = 1;
    int crew = gameplay_spawn(&game, 1, 1, 1, GP_CREW, GP_HUMAN, (const float[3]){ 1, 0, 0 }, 0);
    int flood = gameplay_spawn(&game, 2, 2, 2, GP_FLOODCOMBAT, GP_FLOOD, (const float[3]){ 4, 0, 0 }, 0);
    game.actors[flood].weapon = GP_NO_WEAPON;
    ticks(40, &w);
    CHECK(game.actors[crew].target == -2 && game.actors[flood].target == crew, "the unarmed crewman does not acquire, the Flood form acquires him");
    /* the monitor never fights and cannot be hurt by the player */
    gameplay_init(&game, 1, 44);
    int monitor = gameplay_spawn(&game, 1, 1, 1, GP_MONITOR, GP_NEUTRAL, enemy, 0);
    fixture_t m = {0}; gameplay_world_t mw = world(&m);
    float e0[3] = { 0, 0, 0.1f };
    CHECK(gameplay_hitscan(&game, e0, direction, 50, 500, &mw) == monitor, "the monitor blocks a shot");
    CHECK(game.actors[monitor].health == 200.0f && game.actors[monitor].shield == 100.0f, "and takes no damage from the player");
    ticks(120, &mw);
    CHECK(m.shots == 0 && game.player.shield == 100.0f && game.actors[monitor].target == -2, "it never fights");
    /* a command list's order flies the monitor (monitor_fly: bipd tag max velocity 4.0 wu/s, acceleration 0.2, deceleration 0.25); sentinel and un-ordered monitor stay */
    {
        gameplay_init(&game, 1, 44);
        game.player.dead = 1;
        const float from[3] = { 0, 0, 1 }, to[3] = { 12, 6, 3 };
        int fly = gameplay_spawn(&game, 1, 1, 1, GP_MONITOR, GP_NEUTRAL, from, 0);
        int still = gameplay_spawn(&game, 2, 1, 1, GP_MONITOR, GP_NEUTRAL, (const float[3]){ 0, 20, 1 }, 0);
        int snt = gameplay_spawn(&game, 3, 1, 1, GP_SENTINEL_K, GP_SENTINEL, (const float[3]){ 0, 40, 1 }, 0);
        memcpy(game.actors[fly].goal, to, sizeof(to)); game.actors[fly].goal_valid = 1; game.actors[fly].ai_flags |= GP_AI_OBEY;
        memcpy(game.actors[snt].goal, to, sizeof(to)); game.actors[snt].goal_valid = 1; game.actors[snt].ai_flags |= GP_AI_OBEY;
        fixture_t ff = {0}; gameplay_world_t fw = world(&ff);
        float top = 0.0f, flown_yaw = 0.0f;
        for (int t = 0; t < 300; t++) {
            ticks(1, &fw);
            const float *v = game.actors[fly].vel, sp = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
            if (sp > top) top = sp;
            if (t == 100) flown_yaw = game.actors[fly].yaw;
            if (sp > 4.0f / 30.0f + 1.0e-4f) { CHECK(0, "the monitor never exceeds 4.0 wu/s (%f at tick %d)", sp * 30.0f, t); break; }
        }
        const float *p = game.actors[fly].pos;
        CHECK(fabsf(p[0] - to[0]) < 0.05f && fabsf(p[1] - to[1]) < 0.05f && fabsf(p[2] - to[2]) < 0.05f, "the monitor reaches the point of its order (%f %f %f)", p[0], p[1], p[2]);
        CHECK(top > 3.5f / 30.0f, "at its flying velocity (%f wu/s)", top * 30.0f);
        CHECK(fabsf(flown_yaw - atan2f(6.0f, 12.0f)) < 0.1f, "facing the way it flies (yaw %f)", flown_yaw);
        CHECK(game.actors[still].pos[0] == 0.0f && game.actors[still].pos[1] == 20.0f && game.actors[still].pos[2] == 1.0f, "a monitor with no order stays");
        CHECK(game.actors[snt].pos[0] == 0.0f && game.actors[snt].pos[1] == 40.0f && game.actors[snt].pos[2] == 1.0f, "and a sentinel with an order stays put (it hovers)");
    }
    /* the sentinel hovers: it fires from where it was placed, and a script's ai_allegiance silences it */
    gameplay_init(&game, 1, 45);
    float hover[3] = { 6, 2, 1.5f };
    int sentinel = gameplay_spawn(&game, 1, 1, 1, GP_SENTINEL_K, GP_SENTINEL, hover, 0);
    fixture_t sf = {0}; gameplay_world_t sw = world(&sf);
    ticks(240, &sw);
    CHECK(sf.shots > 0 && game.player.shield < 100.0f, "a hostile sentinel fires at the player (%d shots)", sf.shots);
    CHECK(sf.moves == 0 && game.actors[sentinel].pos[0] == hover[0] && game.actors[sentinel].pos[1] == hover[1] && game.actors[sentinel].pos[2] == hover[2],
          "and never moves (%d moves)", sf.moves);
    CHECK(fabsf(game.actors[sentinel].yaw - atan2f(-2.0f, -6.0f)) < 0.1f, "it turns to face the player (yaw %f)", game.actors[sentinel].yaw);
    gameplay_init(&game, 1, 45);
    gameplay_set_allegiance(&game, GP_PLAYER, GP_SENTINEL, 1);
    sentinel = gameplay_spawn(&game, 1, 1, 1, GP_SENTINEL_K, GP_SENTINEL, hover, 0);
    fixture_t af = {0}; gameplay_world_t aw = world(&af);
    ticks(240, &aw);
    CHECK(af.shots == 0 && game.player.shield == 100.0f && game.actors[sentinel].target == -2, "an allied sentinel (ai_allegiance player sentinel) does not fire (%d shots)", af.shots);
    /* sentinels fight the Flood */
    gameplay_init(&game, 1, 46);
    game.player.dead = 1;
    sentinel = gameplay_spawn(&game, 1, 1, 1, GP_SENTINEL_K, GP_SENTINEL, (const float[3]){ 3, 0, 1 }, 0);
    int target = gameplay_spawn(&game, 2, 2, 2, GP_FLOODCOMBAT, GP_FLOOD, (const float[3]){ 7, 0, 0 }, 0);
    game.actors[target].weapon = GP_NO_WEAPON; game.actors[target].cooldown = 1000;
    fixture_t ff = {0}; gameplay_world_t fw = world(&ff);
    ticks(240, &fw);
    CHECK(game.actors[sentinel].target == target && ff.shots > 0, "a sentinel targets and shoots a Flood form (%d shots)", ff.shots);
}

/* ---- the Flood melee, sentinel and carrier, against c40's weapons.bin (its palette holds every one of them) ---- */
enum { C40_SENTINEL = 2325, C40_INFECTION = 2619, C40_CARRIER = 2641, C40_ELITE_UNARMED = 2695, C40_HUMAN_UNARMED = 2704, C40_ELITE_RIFLE = 2666, C40_HUMAN_RIFLE = 2696 };
static int spawn_tag(uint32_t id, unsigned kind, unsigned faction, uint32_t tag, const float at[3], float yaw) {
    int s = gameplay_spawn(&game, id, 1, 400, (uint8_t)kind, (uint8_t)faction, at, yaw);
    if (s < 0) return s;
    gameplay_set_actor_variant_tag(&game, s, tag);
    const wpn_variant_t *v = weapon_variant(tag);
    game.actors[s].variant_tag = tag;
    game.actors[s].weapon = v && v->weapon_tag == WPN_NONE ? GP_NO_WEAPON : GP_WEAPON_UNKNOWN;
    game.actors[s].ai_trigger = v ? v->ai_trigger : WPN_NO_TRIGGER;
    return s;
}
/* a world that records the swings (with their drawn permutation), the deaths and the carrier bursts */
typedef struct { int melees, bursts, deaths; float perm, burst_count, burst_throw, burst_pos[3]; uint32_t burst_id; } pop_fixture_t;
static void pop_event(void *user, unsigned kind, uint32_t id, const float pos[3], const float to[3]) {
    pop_fixture_t *f = user;
    if (kind == GP_EVENT_ACTOR_MELEE) { f->melees++; f->perm = to[2]; }
    if (kind == GP_EVENT_ACTOR_DEAD) f->deaths++;
    if (kind == GP_EVENT_CARRIER_BURST) { f->bursts++; f->burst_count = to[0]; f->burst_throw = to[1]; memcpy(f->burst_pos, pos, sizeof(f->burst_pos)); f->burst_id = id; }
}
static int pop_move(void *user, float pos[3], const float delta[3]) { (void)user; for (int k = 0; k < 3; k++) pos[k] += delta[k]; return 0; }
static float pop_trace(void *user, const float from[3], const float to[3], float radius) { (void)user; (void)from; (void)to; (void)radius; return 1.0f; }
static gameplay_world_t pop_world(pop_fixture_t *f) {
    gameplay_world_t w = { pop_trace, pop_move, pop_event, f, NULL, NULL, NULL, NULL };
    return w;
}
/* the loss the cyborg (75 shield, 75 body) took, in tag units */
static float flood_loss(void) { return (100.0f - game.player.shield) * 0.75f + (100.0f - game.player.health) * 0.75f; }
static void flood_c40(void) {
    int idx = gameplay_variant_index(C40_ELITE_UNARMED);
    const wpn_ai_fire_t *ef = idx >= 0 ? wpn_ai_fire_at((unsigned)idx) : NULL;
    if (!ef || ef->berserk_melee_range != 14.0f) { puts("SKIP Flood tests: the weapons.bin given is not c40's"); return; }
    bind_weapon_tables();
    /* linking replaces the kind numbers with the variant's (actv body vitality), and the elite form takes its tag pill (standing collision height 0.7) */
    gameplay_init(&game, 1, 51);
    int e = spawn_tag(1, GP_FLOODCOMBAT, GP_FLOOD, C40_ELITE_UNARMED, (const float[3]){ 30, 0, 0 }, 0);
    int h = spawn_tag(2, GP_FLOODCOMBAT, GP_FLOOD, C40_HUMAN_UNARMED, (const float[3]){ 32, 0, 0 }, 0);
    int r = spawn_tag(3, GP_FLOODCOMBAT, GP_FLOOD, C40_ELITE_RIFLE, (const float[3]){ 34, 0, 0 }, 0);
    CHECK(e >= 0 && h >= 0 && r >= 0 && game.actors[e].vlink == GP_VLINK_LINKED && game.actors[h].vlink == GP_VLINK_LINKED, "the Flood variants link");
    CHECK(game.actors[e].height == 0.7f && game.actors[e].radius == 0.20f && game.actors[e].autoaim_width == 0.07f, "the elite form: 0.7 x 0.20 (%f x %f)", game.actors[e].height, game.actors[e].radius);
    CHECK(game.actors[h].height == 0.60f && game.actors[h].radius == 0.18f, "the human form: 0.6 x 0.18 (%f x %f)", game.actors[h].height, game.actors[h].radius);
    CHECK(fabsf(game.actors[e].max_body - 100.0f * wpn_difficulty_team(WPN_DIFF_ENEMY_VITALITY, 1, 1)) < 1e-3f && game.actors[e].weapon == GP_NO_WEAPON, "unarmed elite form: actv body vitality 100 (the collision model's 80 is replaced)");
    CHECK(fabsf(game.actors[r].max_body - 120.0f * wpn_difficulty_team(WPN_DIFF_ENEMY_VITALITY, 1, 1)) < 1e-3f && game.actors[r].weapon == GP_WEAPON_UNKNOWN, "and the rifle one 120");
    /* the unarmed elite form charges from its berserk melee range (14 wu), runs at the player and cuts for 12..16 (jpt floodcombat elite\melee) */
    gameplay_init(&game, 1, 52);
    e = spawn_tag(1, GP_FLOODCOMBAT, GP_FLOOD, C40_ELITE_UNARMED, (const float[3]){ 10, 0, 0 }, 3.14159f);
    fixture_t f = {0}; gameplay_world_t w = world(&f);
    int charged = 0, swung = 0;
    float loss = 0.0f;
    for (int t = 0; t < 900 && !loss; t++) {
        ticks(1, &w);
        charged |= game.actors[e].melee_state == GP_MELEE_CHARGE;
        swung |= game.actors[e].melee_state == GP_MELEE_SWING;
        if (swung && game.actors[e].melee_state == GP_MELEE_NONE) loss = flood_loss();
    }
    CHECK(charged && swung && f.melees >= 1, "the unarmed elite form charges from 10 wu, then swings (%d %d %d)", charged, swung, f.melees);
    CHECK(loss >= 10.0f && loss <= 18.0f, "its blow costs about 12..16 x the Normal enemy damage (%f)", loss);
    CHECK(f.shots == 0, "it never shoots (no weapon)");
    /* the human form's berserk melee range is 6 wu: from 8 wu it walks up first, and charges only inside 6 */
    gameplay_init(&game, 1, 53);
    h = spawn_tag(1, GP_FLOODCOMBAT, GP_FLOOD, C40_HUMAN_UNARMED, (const float[3]){ 8, 0, 0 }, 3.14159f);
    fixture_t g = {0}; gameplay_world_t gw = world(&g);
    ticks(10, &gw);
    CHECK(game.actors[h].melee_state == GP_MELEE_NONE && game.actors[h].pos[0] < 8.0f, "the human form, 8 wu off, closes in before it charges (x %f)", game.actors[h].pos[0]);
    float x = game.actors[h].pos[0];
    int charge_at = -1;
    for (int t = 0; t < 400 && charge_at < 0; t++) { ticks(1, &gw); if (game.actors[h].melee_state != GP_MELEE_NONE) charge_at = t; }
    CHECK(charge_at >= 0 && x > 6.0f - 0.2f, "and charges once inside 6 wu (it was at %f)", x);
    float human_loss = 0.0f;
    for (int t = 0; t < 600 && !human_loss; t++) { ticks(1, &gw); if (g.melees && game.actors[h].melee_state == GP_MELEE_NONE) human_loss = flood_loss(); }
    CHECK(human_loss >= 18.0f && human_loss <= 34.0f, "the human form's blow costs 20..30 (%f)", human_loss);
    /* a form with a rifle shoots, and melees only inside 1.75 wu (melee range, not the berserk range) */
    gameplay_init(&game, 1, 54);
    r = spawn_tag(1, GP_FLOODCOMBAT, GP_FLOOD, C40_ELITE_RIFLE, (const float[3]){ 6, 0, 0 }, 3.14159f);
    fixture_t k = {0}; gameplay_world_t kw = world(&k);
    ticks(150, &kw);
    CHECK(k.shots > 0 && k.melees == 0, "a Flood form with a rifle shoots from 6 wu and does not charge (%d shots, %d melees)", k.shots, k.melees);
    /* the infection form bites from 1.5 wu: 3 damage, once, then waits out its 3 s melee delay */
    gameplay_init(&game, 1, 55);
    int inf = spawn_tag(1, GP_INFECTION, GP_FLOOD, C40_INFECTION, (const float[3]){ 1.2f, 0, 0 }, 3.14159f);
    CHECK(inf >= 0 && game.actors[inf].vlink == GP_VLINK_LINKED && game.actors[inf].weapon == GP_NO_WEAPON, "the infection form links, weaponless");
    fixture_t n = {0}; gameplay_world_t nw = world(&n);
    float bite = 0.0f;
    for (int t = 0; t < 300 && !bite; t++) { ticks(1, &nw); if (n.melees && game.actors[inf].melee_state == GP_MELEE_NONE) bite = flood_loss(); }
    CHECK(n.melees == 1 && bite >= 2.0f && bite <= 4.0f, "the infection form bites for 3 (%d, %f)", n.melees, bite);
    int first = n.melees;
    ticks(40, &nw);   /* F-AI-SPEED: the swing (40 ticks) + 40 < 90 ticks of delay from the strike; at the form's clip speed it is back in reach before 100 */
    CHECK(n.melees == first, "and waits out its melee delay (%d vs %d)", n.melees, first);
    gameplay_init(&game, 1, 56);
    inf = spawn_tag(1, GP_INFECTION, GP_FLOOD, C40_INFECTION, (const float[3]){ 12, 0, 0 }, 3.14159f);
    fixture_t o = {0}; gameplay_world_t ow = world(&o);
    ticks(300, &ow);
    CHECK(game.actors[inf].pos[0] < 12.0f && game.actors[inf].pos[0] > 0.0f, "the infection form runs at the player (x %f)", game.actors[inf].pos[0]);
    /* the carrier charges inside 4.5 wu and swings (melee_attack_is_fatal, units.c:4433 sets the unit's state to dying at the strike, so the key frame reaches no
     * unit_cause_melee_damage, units.c:10372): it hurts no one until its swing ends, then it is destroyed (units.c:10421 unit_destroy): the body destroyed effect's
     * area damage (jpt charactersloodcarrierdoy destroyed, 40 / 70..85 inside 1 wu) and the burst of infection forms */
    gameplay_init(&game, 1, 57);
    int c = spawn_tag(1, GP_CARRIER, GP_FLOOD, C40_CARRIER, (const float[3]){ 3.0f, 0, 0 }, 3.14159f);
    CHECK(c >= 0 && game.actors[c].vlink == GP_VLINK_LINKED && game.actors[c].weapon == GP_NO_WEAPON && game.actors[c].max_body > 0.0f, "the carrier links, weaponless");
    pop_fixture_t q = {0}; gameplay_world_t qw = pop_world(&q);
    int dead_event = 0, burst_event = 0, swing_ticks = 0;
    float mid_swing_loss = -1.0f, peak = 0.0f;
    for (int t = 0; t < 900 && game.actors[c].state != GP_DEAD; t++) {
        ticks(1, &qw);
        unsigned events = gameplay_take_events(&game);
        dead_event |= !!(events & GP_EVENT_ACTOR_DEAD); burst_event |= !!(events & GP_EVENT_CARRIER_BURST);
        if (game.actors[c].melee_state == GP_MELEE_SWING) { swing_ticks++; if (game.actors[c].melee_age == 20) mid_swing_loss = flood_loss(); }
        if (flood_loss() > peak) peak = flood_loss();
    }
    CHECK(game.actors[c].state == GP_DEAD && dead_event && q.melees == 1, "the carrier dies in its swing (%d melees)", q.melees);
    CHECK(swing_ticks == 40 && mid_swing_loss == 0.0f, "after the whole 40 frame swing, the key frame hurting no one (%d ticks, loss %f)", swing_ticks, mid_swing_loss);
    CHECK(burst_event && q.bursts == 1 && q.burst_count >= GP_BURST_FORMS_MIN && q.burst_count <= GP_BURST_FORMS_MAX && fabsf(q.burst_throw - 0.1f) < 1e-6f, "one burst of 3 to 6 forms thrown at 3 wu/s (%d, %f, %f)", q.bursts, q.burst_count, q.burst_throw);
    CHECK(q.burst_pos[0] == game.actors[c].pos[0] && q.burst_pos[1] == game.actors[c].pos[1] && q.burst_id == 1, "at the carrier's feet");
    loss = peak;
    CHECK(loss >= 68.0f && loss <= 87.0f, "and the pop hurts the player 70..85 (%f)", loss);
    CHECK(gameplay_living_count(&game, 1) == 0, "it no longer counts as alive");
    ticks(300, &qw);
    CHECK(q.bursts == 1, "and bursts once (%d)", q.bursts);
    /* a carrier outside 4.5 wu stays out of it */
    gameplay_init(&game, 1, 58);
    c = spawn_tag(1, GP_CARRIER, GP_FLOOD, C40_CARRIER, (const float[3]){ 9.0f, 0, 0 }, 3.14159f);
    fixture_t u = {0}; gameplay_world_t uw = world(&u);
    ticks(30, &uw);
    CHECK(game.actors[c].melee_state == GP_MELEE_NONE && u.melees == 0, "no charge from 9 wu");
    /* a marine takes the Flood form's blow too */
    gameplay_init(&game, 1, 59);
    game.player.dead = 1;
    e = spawn_tag(1, GP_FLOODCOMBAT, GP_FLOOD, C40_ELITE_UNARMED, (const float[3]){ 3, 0, 0 }, 3.14159f);
    int mar = gameplay_spawn(&game, 2, 2, 400, GP_MARINE, GP_HUMAN, (const float[3]){ 1.0f, 0, 0 }, 0);
    game.actors[mar].cooldown = 1000;
    fixture_t v = {0}; gameplay_world_t vw = world(&v);
    ticks(300, &vw);
    CHECK(game.actors[mar].health < 100.0f || game.actors[mar].shield < game.actors[mar].max_shield || game.actors[mar].state == GP_DEAD, "a Flood form cuts a marine (%f)", game.actors[mar].health);
    (void)e;
    /* the sentinel fires its beam (a hitscan trigger of the c40 tags) from its place */
    gameplay_init(&game, 1, 60);
    float hover[3] = { 6, 1, 1.0f };
    int snt = spawn_tag(1, GP_SENTINEL_K, GP_SENTINEL, C40_SENTINEL, hover, 0);
    CHECK(snt >= 0 && game.actors[snt].vlink == GP_VLINK_LINKED && game.actors[snt].ai_trigger != WPN_NO_TRIGGER, "the sentinel links with its beam trigger");
    CHECK(fabsf(game.actors[snt].max_body - 80.0f * wpn_difficulty_team(WPN_DIFF_ENEMY_VITALITY, 1, 1)) < 1e-3f && game.actors[snt].max_shield == 0.0f, "actv 80 body, no shield (the collision model's 80 shield is replaced)");
    fixture_t s1 = {0}; gameplay_world_t sw1 = world(&s1);
    ticks(300, &sw1);
    CHECK(s1.shots > 0 && flood_loss() > 0.0f, "the sentinel's beam hurts the player (%d shots, loss %f)", s1.shots, flood_loss());
    CHECK(s1.moves == 0 && game.actors[snt].pos[0] == hover[0] && game.actors[snt].pos[2] == hover[2], "from where it hovers (%d moves)", s1.moves);
    /* its beam (OpenCE characters\sentineleam: a hitscan whose contrail is the visible ribbon): every shot raises one beam event from the muzzle to where the shot ended, never longer than the
     * projectile's 30 wu range, and by the actor that fired it */
    CHECK(s1.beams > 0 && s1.beams == s1.shots, "one beam a shot (%d beams, %d shots)", s1.beams, s1.shots);
    {
        float dx = s1.beam_to[0] - s1.beam_from[0], dy = s1.beam_to[1] - s1.beam_from[1], dz = s1.beam_to[2] - s1.beam_from[2];
        const float length = sqrtf(dx * dx + dy * dy + dz * dz);
        CHECK(length > 1.0f && length <= 30.01f && s1.beam_id == game.actors[snt].id, "the beam runs %f wu from the sentinel (id %lu)", length, (unsigned long)s1.beam_id);
        CHECK(fabsf(s1.beam_from[0] - hover[0]) < 1.0f && fabsf(s1.beam_from[2] - hover[2]) < 1.0f, "from the muzzle, at the sentinel (%f %f %f)", s1.beam_from[0], s1.beam_from[1], s1.beam_from[2]);
    }
}

/* ---- the melee attack permutation (model_animations.c:692 animation_choose_random_permutation_internal, units.c:10800), the charge rule and the pops ---- */
static void charge_rule(void) {
    gameplay_init(&game, 1, 61);
    static const struct { unsigned kind, faction; int unarmed, attacking, defending; } t[] = {
        { GP_FLOODCOMBAT, GP_FLOOD, 0, 1, 0 },   /* charge_in_attacking_mode: armed, it charges only while its platoon attacks */
        { GP_FLOODCOMBAT, GP_FLOOD, 1, 1, 1 },   /* and weaponless it charges whatever the platoon does (actions.c:2418-2423) */
        { GP_INFECTION, GP_FLOOD, 1, 1, 1 },     /* always_charge */
        { GP_CARRIER, GP_FLOOD, 1, 1, 1 },       /* always_charge */
        { GP_SENTINEL_K, GP_SENTINEL, 0, 0, 0 }, { GP_MONITOR, GP_NEUTRAL, 1, 0, 0 },
        { GP_ELITE, GP_COVENANT, 0, 0, 0 }, { GP_HUNTER, GP_COVENANT, 0, 0, 0 }, { GP_MARINE, GP_HUMAN, 0, 0, 0 }, { GP_CREW, GP_HUMAN, 1, 0, 0 },
    };
    for (unsigned i = 0; i < sizeof(t) / sizeof(t[0]); i++) {
        int s = gameplay_spawn(&game, 20 + i, 1, 1, (uint8_t)t[i].kind, (uint8_t)t[i].faction, enemy, 0);
        if (s < 0) continue;
        if (t[i].unarmed) game.actors[s].weapon = GP_NO_WEAPON; else if (t[i].kind != GP_SENTINEL_K) game.actors[s].weapon = GP_WEAPON_UNKNOWN;
        CHECK(gameplay_actor_charges(&game.actors[s], 0) == t[i].attacking, "kind %u charges while its platoon attacks: %d", t[i].kind, gameplay_actor_charges(&game.actors[s], 0));
        CHECK(gameplay_actor_charges(&game.actors[s], 1) == t[i].defending, "kind %u charges while its platoon defends: %d", t[i].kind, gameplay_actor_charges(&game.actors[s], 1));
    }
    CHECK(!gameplay_actor_charges(NULL, 0), "no actor, no charge");
}

/* one strike of a unit against the player; the swing's length, the tick of the blow and the permutation */
typedef struct { unsigned perm; int swing_ticks, blow_age; } strike_t;
static uint32_t mixed(unsigned seed) { return seed * 2654435761u; }   /* xorshift32 from a tiny seed starts near zero: the early draws of seeds 1, 2, 3 are all small */
static int one_strike(unsigned seed, unsigned kind, unsigned faction, uint32_t tag, float distance, strike_t *out) {
    gameplay_init(&game, 1, mixed(seed));
    int s = spawn_tag(90, kind, faction, tag, (const float[3]){ distance, 0, 0 }, 3.14159f);
    if (s < 0) return 0;
    game.actors[s].cooldown = 1000;
    pop_fixture_t f = {0}; gameplay_world_t w = pop_world(&f);
    memset(out, 0, sizeof(*out));
    out->blow_age = -1;
    int started = 0;
    for (int t = 0; t < 900; t++) {
        ticks(1, &w);
        const gameplay_actor_t *a = &game.actors[s];
        if (a->melee_state == GP_MELEE_SWING) {
            if (!started) { started = 1; out->perm = a->melee_perm; CHECK((unsigned)f.perm == out->perm && gameplay_actor_melee_perm(a) == out->perm, "the event and the actor carry one permutation (%f vs %u)", f.perm, out->perm); }
            out->swing_ticks++;
        }
        if (started && out->blow_age < 0 && flood_loss() > 0.0f) out->blow_age = a->melee_age;
        if (started && a->melee_state == GP_MELEE_NONE) return 1;
    }
    return 0;
}
static void permutations(const char *name, unsigned kind, unsigned faction, uint32_t tag, float distance, const unsigned frames[2], const unsigned keys[2]) {
    int seen[2] = { 0, 0 };
    unsigned first_pass[64] = { 0 };
    for (unsigned seed = 1; seed <= 60; seed++) {
        strike_t s;
        int ok = one_strike(seed, kind, faction, tag, distance, &s);
        CHECK(ok && s.perm < 2, "%s seed %u strikes (perm %u)", name, seed, s.perm);
        if (!ok || s.perm > 1) continue;
        seen[s.perm]++;
        first_pass[seed] = s.perm;
        CHECK((unsigned)s.swing_ticks == frames[s.perm], "%s seed %u perm %u: the swing is the clip's %u frames (%d)", name, seed, s.perm, frames[s.perm], s.swing_ticks);
        CHECK((unsigned)s.blow_age == keys[s.perm] + 1, "%s seed %u perm %u: the blow lands on key frame %u (age after the tick %d)", name, seed, s.perm, keys[s.perm], s.blow_age);
    }
    printf("  %s permutations over 60 seeds: %%0 x%d, %%1 x%d\n", name, seen[0], seen[1]);
    CHECK(seen[0] >= 20 && seen[1] >= 20, "%s: a 50%% pick draws both (%d / %d)", name, seen[0], seen[1]);
    for (unsigned seed = 1; seed <= 60; seed += 7) {   /* the stream is the gameplay one: the same seed draws the same permutation */
        strike_t s;
        if (one_strike(seed, kind, faction, tag, distance, &s)) CHECK(s.perm == first_pass[seed], "%s seed %u is deterministic", name, seed);
    }
}

/* the energy sword's class has two clips (b30's elite graph: 'stand sword melee%0' 28 frames key 15, weight 0.5; '%1' 35 frames key 13, weight 1.0) */
static void sword_permutation(void) {
    int idx = gameplay_variant_index(B30_SWORD);
    if (idx < 0) { puts("SKIP sword permutation tests: the weapons.bin given is not b30's"); return; }
    bind_weapon_tables();
    permutations("sword elite", GP_ELITE, GP_COVENANT, B30_SWORD, 1.0f, (const unsigned[2]){ 28, 35 }, (const unsigned[2]){ 15, 13 });
    strike_t s;
    CHECK(one_strike(5, GP_ELITE, GP_COVENANT, B30_ELITE_RIFLE, 1.0f, &s) && s.perm == 0 && s.swing_ticks == 40 && s.blow_age == 21, "a rifle elite has one clip, never a permutation (%u, %d, %d)", s.perm, s.swing_ticks, s.blow_age);
    CHECK(one_strike(5, GP_HUNTER, GP_COVENANT, B30_HUNTER, 1.0f, &s) && s.perm == 0 && s.swing_ticks == 61 && s.blow_age == 19, "and a hunter (%u, %d, %d)", s.perm, s.swing_ticks, s.blow_age);
}

/* the combat elite form's melee clip chain ('stand pistol melee%0' 51 frames key 16, weight 0.5; '%1' 37 frames key 16, weight 1.0) */
static void flood_permutation(void) {
    int idx = gameplay_variant_index(C40_ELITE_UNARMED);
    if (idx < 0) return;
    bind_weapon_tables();
    permutations("floodcombat elite", GP_FLOODCOMBAT, GP_FLOOD, C40_ELITE_UNARMED, 1.0f, (const unsigned[2]){ 51, 37 }, (const unsigned[2]){ 16, 16 });
    strike_t s;
    CHECK(one_strike(5, GP_FLOODCOMBAT, GP_FLOOD, C40_HUMAN_UNARMED, 1.0f, &s) && s.perm == 0 && s.swing_ticks == 50 && s.blow_age == 16, "the human form has one clip (%u, %d, %d)", s.perm, s.swing_ticks, s.blow_age);
}

/* a dead carrier / infection form pops at the end of its death clip, once (units.c:10421 unit_destroy), and the burst forms are thrown by gameplay_burst_form */
static int dead_actor(int slot) { return game.actors[slot].state == GP_DEAD; }
static void flood_pops(void) {
    int idx = gameplay_variant_index(C40_CARRIER);
    if (idx < 0) return;
    bind_weapon_tables();
    /* a carrier shot dead pops when its clip has run: 0.5 s here. The area damage 40 / 70..85 reaches the player at 0.9 wu and not the one at 3 wu; its team is hurt too */
    int counts[GP_BURST_FORMS_MAX + 1] = { 0 };
    for (unsigned seed = 1; seed <= 80; seed++) {
        gameplay_init(&game, 1, mixed(seed));
        int c = spawn_tag(1, GP_CARRIER, GP_FLOOD, C40_CARRIER, (const float[3]){ 0.9f, 0, 0 }, 3.14159f);
        int mate = spawn_tag(2, GP_FLOODCOMBAT, GP_FLOOD, C40_HUMAN_UNARMED, (const float[3]){ 0.9f, 0.3f, 0 }, 3.14159f);
        game.actors[mate].ai_flags |= GP_AI_BRAINDEAD;
        pop_fixture_t f = {0}; gameplay_world_t w = pop_world(&f);
        game.actors[c].ai_flags |= GP_AI_BRAINDEAD;
        gameplay_set_death_duration(&game, c, 0.5f);
        gameplay_damage_actor(&game, c, 1.0e6f, &w);
        CHECK(game.actors[c].state == GP_DEAD && f.deaths == 1 && f.bursts == 0 && flood_loss() == 0.0f, "seed %u: shot dead, no pop yet", seed);
        float mate_health = game.actors[mate].health;
        int popped_at = -1;
        for (int t = 0; t < 40 && popped_at < 0; t++) { ticks(1, &w); if (f.bursts) popped_at = t; }
        CHECK(popped_at >= 14 && popped_at <= 16, "seed %u: it pops when the 0.5 s clip has run (tick %d)", seed, popped_at);
        float loss = flood_loss();
        CHECK(loss >= 68.0f && loss <= 87.0f, "seed %u: 70..85 to the player (%f)", seed, loss);
        CHECK(game.actors[mate].health < mate_health || dead_actor(mate), "seed %u: its team is hurt too (jpt flags 32 spare no friend, damage.c:2529)", seed);
        CHECK(f.bursts == 1 && game.actors[c].pop_done && f.burst_id == 1, "seed %u: one burst event", seed);
        int n = (int)f.burst_count;
        CHECK(n >= GP_BURST_FORMS_MIN && n <= GP_BURST_FORMS_MAX && (float)n == f.burst_count, "seed %u: 3 to 6 forms (%f)", seed, f.burst_count);
        if (n >= 0 && n <= GP_BURST_FORMS_MAX) counts[n]++;
        ticks(60, &w);
        CHECK(f.bursts == 1, "seed %u: once", seed);
    }
    printf("  carrier bursts over 80 seeds: 3 x%d, 4 x%d, 5 x%d, 6 x%d\n", counts[3], counts[4], counts[5], counts[6]);
    CHECK(counts[3] > 5 && counts[4] > 5 && counts[5] > 5 && counts[6] > 5, "every count from 3 to 6 occurs (%d %d %d %d)", counts[3], counts[4], counts[5], counts[6]);
    /* a player at 3 wu is outside the cutoff */
    gameplay_init(&game, 1, 3);
    int far_c = spawn_tag(1, GP_CARRIER, GP_FLOOD, C40_CARRIER, (const float[3]){ 3.0f, 0, 0 }, 3.14159f);
    pop_fixture_t g = {0}; gameplay_world_t gw = pop_world(&g);
    game.actors[far_c].ai_flags |= GP_AI_BRAINDEAD;
    gameplay_set_death_duration(&game, far_c, 0.1f);
    gameplay_damage_actor(&game, far_c, 1.0e6f, &gw);
    ticks(30, &gw);
    CHECK(g.bursts == 1 && flood_loss() == 0.0f, "a carrier popping 3 wu away does not reach the player (%d, %f)", g.bursts, flood_loss());
    /* the throw: 0.3 along a random angle and 0.3 up, (forward * 0.5..1, 0.8..1.5) * 0.1 wu a tick */
    gameplay_init(&game, 1, 5);
    for (int i = 0; i < 100; i++) {
        float off[3], v[3];
        gameplay_burst_form(&game, off, v);
        float h = sqrtf(off[0] * off[0] + off[1] * off[1]), vh = sqrtf(v[0] * v[0] + v[1] * v[1]);
        CHECK(fabsf(h - 0.3f) < 1e-4f && off[2] == 0.3f && vh >= 0.05f - 1e-6f && vh <= 0.1f + 1e-6f && v[2] >= 0.08f - 1e-6f && v[2] <= 0.15f + 1e-6f, "burst form %d: offset %f up %f, throw %f / %f", i, h, off[2], vh, v[2]);
        CHECK(fabsf(off[0] * v[1] - off[1] * v[0]) < 1e-5f, "thrown along the placement angle");
    }

    /* the infection form pop: jpt! characters\flood_infection\body destroyed, radius 0.5 / 0.75, 1 damage, infection_form_pop (flags 4096): only other inconsequential
     * units. Easy and Normal (matg infection forms -0.4 / 0.0): every form inside the cutoff dies at once and the chain goes on; Hard and Impossible (0.5 / 1.0): one form
     * at most per pop. A marine and the player beside it are not touched. */
    for (unsigned difficulty = 0; difficulty < 4; difficulty++) {
        int one_hurt = 0, runs = 0;
        for (unsigned seed = 1; seed <= 40; seed++) {
            gameplay_init(&game, difficulty, mixed(seed));
            int a = spawn_tag(1, GP_INFECTION, GP_FLOOD, C40_INFECTION, (const float[3]){ 30.0f, 0, 0 }, 0);
            int b = spawn_tag(2, GP_INFECTION, GP_FLOOD, C40_INFECTION, (const float[3]){ 30.3f, 0, 0 }, 0);
            int c2 = spawn_tag(3, GP_INFECTION, GP_FLOOD, C40_INFECTION, (const float[3]){ 30.4f, 0.2f, 0 }, 0);
            int far_one = spawn_tag(4, GP_INFECTION, GP_FLOOD, C40_INFECTION, (const float[3]){ 30.0f, 3.0f, 0 }, 0);
            int mar = gameplay_spawn(&game, 5, 2, 400, GP_MARINE, GP_HUMAN, (const float[3]){ 30.2f, -0.2f, 0 }, 0);
            for (int k = 0; k < 5; k++) game.actors[k].ai_flags |= GP_AI_BRAINDEAD;   /* nothing for them to fight */
            gameplay_set_death_duration(&game, a, 0.1f);
            gameplay_set_death_duration(&game, b, 0.1f);
            gameplay_set_death_duration(&game, c2, 0.1f);
            pop_fixture_t f = {0}; gameplay_world_t w = pop_world(&f);
            gameplay_damage_actor(&game, a, 1.0f, &w);
            CHECK(dead_actor(a), "an infection form dies of any damage");
            for (int t = 0; t < 40 && !game.actors[a].pop_done; t++) ticks(1, &w);
            CHECK(game.actors[a].pop_done, "it pops at the end of its clip (difficulty %u)", difficulty);
            int hurt = dead_actor(b) + dead_actor(c2);
            if (difficulty <= 1) CHECK(hurt == 2, "difficulty %u: both neighbours inside 0.75 wu die at once (%d)", difficulty, hurt);
            else { CHECK(hurt <= 1, "difficulty %u: at most one form is struck by a pop (%d)", difficulty, hurt); one_hurt += hurt == 1; }
            runs++;
            ticks(200, &w);   /* the chain: a neighbour that died pops in its turn */
            CHECK(!dead_actor(far_one), "difficulty %u: the form 3 wu away lives (the pop reaches 0.75 wu)", difficulty);
            CHECK(game.actors[mar].health == 100.0f && !dead_actor(mar), "difficulty %u: a marine beside the pop is not touched (%f)", difficulty, game.actors[mar].health);
            CHECK(game.player.health == 100.0f && game.player.shield == 100.0f, "and the player");
        }
        if (difficulty >= 2) CHECK(one_hurt > 0, "difficulty %u: a pop does strike one neighbour most of the time (%d of %d)", difficulty, one_hurt, runs);
    }
}

/* ---- lane A, 2026-10-20 ---------------------------------------------------------------------------------------------------------------------------------------------
 * 1. the Flood body stops where the pills touch (gameplay.c contact_goal): it used to walk onto the player (closest 0.02 .. 0.05 wu);
 * 2. a hard ping ends a melee swing only when the ping has a clip (units.c:6833 unit_ping_animation, :7965 unit_animation_state_interruptable), and never the carrier's;
 * 3. the sentinel's shot volume (body_volume) and its death explosion (jpt! characters\sentinel\explosion).
 * ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------ */
static float flat_dist(const float a[3], const float b[3]) { return sqrtf((a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1])); }

/* the nearest, over n ticks, that actor `slot` comes to `other` (xy) */
static float closest_to(int slot, const float *other, int n, const gameplay_world_t *w) {
    float best = 1.0e9f;
    for (int t = 0; t < n; t++) {
        ticks(1, w);
        float d = flat_dist(game.actors[slot].pos, other);
        if (d < best) best = d;
    }
    return best;
}

/* without a weapons.bin: the weaponless forms close in on the player and stop at the touch of the pills (radius + 0.20), never on top of it */
static void flood_contact(void) {
    static const struct { unsigned kind; const char *name; float radius; } t[] = {
        { GP_FLOODCOMBAT, "combat form", 0.18f }, { GP_INFECTION, "infection form", 0.12f }, { GP_CARRIER, "carrier", 0.20f } };
    for (unsigned i = 0; i < sizeof(t) / sizeof(t[0]); i++) {
        gameplay_init(&game, 1, 70 + i);
        fixture_t f = {0}; gameplay_world_t w = world(&f);
        int s = gameplay_spawn(&game, 1, 1, 1, (uint8_t)t[i].kind, GP_FLOOD, (const float[3]){ 4, 0, 0 }, 3.14159f);
        game.actors[s].weapon = GP_NO_WEAPON;
        float touch = t[i].radius + GP_PLAYER_RADIUS, best = closest_to(s, player, 400, &w);
        CHECK(game.actors[s].target == -1 && best >= 0.25f, "%s: stops short of the player, closest %f", t[i].name, best);
        CHECK(best >= touch - 0.01f && best <= touch + 0.07f, "%s: at the touch of the pills %f (closest %f; the body stops within 0.05 wu of its goal)", t[i].name, touch, best);
        float at_rest[3];
        memcpy(at_rest, game.actors[s].pos, sizeof(at_rest));
        ticks(60, &w);
        CHECK(flat_dist(game.actors[s].pos, at_rest) < 0.02f && flat_dist(game.actors[s].pos, player) >= 0.25f, "%s: and stands there (%f)", t[i].name, flat_dist(game.actors[s].pos, player));
    }
    /* against a marine: the touch is the two radii (0.18 + 0.18) */
    gameplay_init(&game, 1, 73);
    fixture_t f = {0}; gameplay_world_t w = world(&f);
    game.player.dead = 1;
    int form = gameplay_spawn(&game, 1, 1, 1, GP_FLOODCOMBAT, GP_FLOOD, (const float[3]){ 4, 0, 0 }, 3.14159f);
    int marine = gameplay_spawn(&game, 2, 2, 2, GP_MARINE, GP_HUMAN, (const float[3]){ 9, 0, 0 }, 0);
    game.actors[form].weapon = GP_NO_WEAPON;
    game.actors[marine].cooldown = 1000;
    float best = 1.0e9f;
    for (int n = 0; n < 500; n++) { ticks(1, &w); float d = flat_dist(game.actors[form].pos, game.actors[marine].pos); if (d < best) best = d; }
    CHECK(game.actors[form].target == marine && best >= 0.25f && best >= 0.35f && best <= 0.43f, "against a marine: the touch 0.36, closest %f", best);
    /* an armed unit keeps its 4 wu: the keep distance of the weaponless form never reached it, the armed one's did and still does */
    gameplay_init(&game, 1, 74);
    fixture_t g = {0}; gameplay_world_t gw = world(&g);
    int gunner = gameplay_spawn(&game, 1, 1, 1, GP_MARINE, GP_COVENANT, (const float[3]){ 9, 0, 0 }, 3.14159f);
    game.actors[gunner].cooldown = 1000;
    ticks(500, &gw);
    CHECK(fabsf(game.actors[gunner].pos[0] - 4.0f) < 0.3f, "an armed unit walks to 4 wu and stops (x %f)", game.actors[gunner].pos[0]);
}

/* c40's weapons.bin: the same through the strike cycle. The swing's root motion cannot carry the body into the pill either */
static void flood_contact_strikes(void) {
    int idx = gameplay_variant_index(C40_HUMAN_UNARMED);
    if (idx < 0) { puts("SKIP Flood contact strikes: the weapons.bin given is not c40's"); return; }
    bind_weapon_tables();
    static const struct { unsigned kind; uint32_t tag; const char *name; } t[] = {
        { GP_FLOODCOMBAT, C40_HUMAN_UNARMED, "human form" }, { GP_FLOODCOMBAT, C40_ELITE_UNARMED, "elite form" }, { GP_INFECTION, C40_INFECTION, "infection form" } };
    for (unsigned i = 0; i < sizeof(t) / sizeof(t[0]); i++) {
        gameplay_init(&game, 1, 75 + i);
        game.player.invulnerable = 1;   /* keep fighting */
        int s = spawn_tag(1, t[i].kind, GP_FLOOD, t[i].tag, (const float[3]){ 3, 0, 0 }, 3.14159f);
        pop_fixture_t f = {0}; gameplay_world_t w = pop_world(&f);
        float touch = game.actors[s].radius + GP_PLAYER_RADIUS, best = closest_to(s, player, 700, &w);
        CHECK(f.melees >= 3, "%s: several swings in 23 s (%d)", t[i].name, f.melees);
        CHECK(best >= 0.25f && best >= touch - 0.01f, "%s: never inside the pill, closest %f (touch %f)", t[i].name, best, touch);
    }
}

/* ---- a hard ping and the melee swing ---- */
typedef struct { int melees, pings, hit_on_melee, hit_done, slot; unsigned t1, t2; const gameplay_world_t *self; } sp_fixture_t;
static int sp_answer, sp_queries, sp_side, sp_part;
static int sp_clip(void *user, int actor, unsigned kind, unsigned side, unsigned part) {
    (void)user; (void)actor;
    sp_queries++; sp_side = (int)side; sp_part = (int)part;
    return kind == GP_PING_HARD ? sp_answer : 1;
}
static void sp_event(void *user, unsigned kind, uint32_t id, const float pos[3], const float to[3]) {
    sp_fixture_t *f = user;
    (void)id; (void)pos; (void)to;
    if (kind == GP_EVENT_ACTOR_PING) f->pings++;
    if (kind == GP_EVENT_ACTOR_MELEE) {
        f->melees++;
        if (f->melees == 1) f->t1 = game.tick;
        if (f->melees == 2) f->t2 = game.tick;
        if (f->hit_on_melee && !f->hit_done) { f->hit_done = 1; shoot(f->slot, 1.0f, GP_HITF_FORCE_HARD, f->self); }   /* a hard ping in the tick the swing begins, from inside gameplay_update */
    }
}
/* the level's animator after a frame (level.c actor_advance): a hard ping clip runs 20 ticks and then gameplay_ping_finished frees it */
static void sp_animate(int slot, uint32_t *hard_since) {
    const gameplay_actor_t *a = &game.actors[slot];
    if (a->ping_kind != GP_PING_HARD) { *hard_since = 0; return; }
    if (!*hard_since) *hard_since = game.tick;
    if (game.tick - *hard_since >= 20) { gameplay_ping_finished(&game, slot, GP_PING_HARD); *hard_since = 0; }
}
enum { SP_NO_QUERY, SP_CLIP, SP_NO_CLIP };
typedef struct { int melees, pings, queries, swing_ticks, hard_frames, dead, side, part; float loss; unsigned hard_age, t1, t2; unsigned trace[256]; } sp_run_t;
static sp_run_t sp_go(unsigned kind, unsigned faction, uint32_t tag, const float at[3], int frame_ticks, int mode, int hit, unsigned total) {
    sp_run_t r;
    memset(&r, 0, sizeof(r));
    if (frame_ticks > (int)GP_MAX_STEPS) frame_ticks = (int)GP_MAX_STEPS;   /* F-ONE-TICK: campaign runs 1 tick a frame, a "2 tick frame" is no longer possible there */
    gameplay_init(&game, 1, 90);
    int s = spawn_tag(1, kind, faction, tag, at, 3.14159f);
    game.actors[s].cooldown = 1000;   /* no shots: the damage is the blow's */
    gameplay_set_actor_thresholds(&game, s, 0.0f, 0.5f, 0.0f, 15, 0);
    sp_fixture_t f = { .hit_on_melee = hit, .slot = s };
    gameplay_world_t w = { pop_trace, pop_move, sp_event, &f, NULL, NULL, NULL, NULL };
    f.self = &w;
    sp_queries = 0; sp_answer = mode == SP_CLIP; sp_side = sp_part = -1;
    gameplay_set_ping_clip_query(mode == SP_NO_QUERY ? NULL : sp_clip, NULL);
    uint32_t hard_since = 0;
    for (unsigned t = 0; t < total; t += (unsigned)frame_ticks) {
        gameplay_update(&game, GP_STEP * (float)frame_ticks, player, &w);   /* up to GP_MAX_STEPS ticks, then the animator once */
        sp_animate(s, &hard_since);
        const gameplay_actor_t *a = &game.actors[s];
        r.swing_ticks += a->melee_state == GP_MELEE_SWING ? frame_ticks : 0;
        r.hard_frames += a->ping_kind == GP_PING_HARD;
        if (game.tick < 256) r.trace[game.tick] = a->melee_state * 1000u + a->melee_age;
        if (flood_loss() > r.loss) r.loss = flood_loss();
    }
    gameplay_set_ping_clip_query(NULL, NULL);
    if (getenv("SP_DEBUG")) printf("  sp_go kind %u frame %d mode %d hit %d: melees %d (t1 %u t2 %u) pings %d swing %d loss %f dead %d\n", kind, frame_ticks, mode, hit, f.melees, f.t1, f.t2, f.pings, r.swing_ticks, r.loss, r.dead);
    r.melees = f.melees; r.pings = f.pings; r.queries = sp_queries; r.dead = game.actors[s].state == GP_DEAD;
    r.hard_age = game.actors[s].hard_age; r.side = sp_side; r.part = sp_part; r.t1 = f.t1; r.t2 = f.t2;
    return r;
}
/* the two batchings give one story: the same swing state on every even tick */
static void sp_same_story(const char *name, const sp_run_t *one, const sp_run_t *two, unsigned total) {
    unsigned differ = 0;
    for (unsigned t = 2; t < total && t < 256; t += 2) differ += one->trace[t] != two->trace[t];
    CHECK(differ == 0 && one->loss == two->loss && one->melees == two->melees && one->pings == two->pings,
          "%s: 1 tick and 2 tick frames agree (%u even ticks differ, loss %f vs %f, melees %d vs %d, pings %d vs %d)", name, differ, one->loss, two->loss, one->melees, two->melees, one->pings, two->pings);
}

static void ping_vs_swing(void) {
    int idx = gameplay_variant_index(C40_HUMAN_UNARMED);
    if (idx < 0) { puts("SKIP ping vs swing: the weapons.bin given is not c40's"); return; }
    bind_weapon_tables();
    const float near_by[3] = { 1.0f, 0, 0 };
    /* the unarmed human form swings 50 frames (key 15, 20..30 damage) from 1 wu; a hard ping in the tick it begins */
    for (int frame = 1; frame <= (GP_MAX_STEPS < 2 ? 1 : 2); frame++) {   /* F-ONE-TICK: campaign has no 2 tick frame */
        sp_run_t base = sp_go(GP_FLOODCOMBAT, GP_FLOOD, C40_HUMAN_UNARMED, near_by, frame, SP_NO_QUERY, 0, 58);
        CHECK(base.melees == 1 && base.pings == 0 && base.loss >= 18.0f && base.loss <= 34.0f && abs(base.swing_ticks - 50) <= 2, "baseline, %d tick frames: one swing of 50 frames, the blow lands (%d, %f, %d)", frame, base.melees, base.loss, base.swing_ticks);
        sp_run_t none = sp_go(GP_FLOODCOMBAT, GP_FLOOD, C40_HUMAN_UNARMED, near_by, frame, SP_NO_CLIP, 1, 58);
        CHECK(none.queries >= 1 && none.melees == 1, "no clip, %d tick frames: the animator is asked in the tick of the damage (%d)", frame, none.queries);
        CHECK(none.pings == 0 && none.hard_frames == 0 && none.hard_age == 255, "a hard ping with no clip is dropped whole: no event, no ping state, no interrupt gate (%d, %d, %u)", none.pings, none.hard_frames, none.hard_age);
        CHECK(abs(none.swing_ticks - 50) <= 2 && none.loss == base.loss, "and the swing runs its 50 frames to the blow (%d ticks, loss %f vs %f)", none.swing_ticks, none.loss, base.loss);
        sp_run_t clip = sp_go(GP_FLOODCOMBAT, GP_FLOOD, C40_HUMAN_UNARMED, near_by, frame, SP_CLIP, 1, 58);
        CHECK(clip.pings == 1 && clip.swing_ticks == 0 && clip.loss == 0.0f && clip.melees == 1, "a ping with a clip ends the swing in its tick: no blow (%d pings, %d swing ticks, loss %f)", clip.pings, clip.swing_ticks, clip.loss);
        CHECK(clip.hard_frames * frame >= 19 && clip.hard_frames * frame <= 24, "and the hard ping state runs its 20 ticks (%d frames)", clip.hard_frames);
        sp_run_t def = sp_go(GP_FLOODCOMBAT, GP_FLOOD, C40_HUMAN_UNARMED, near_by, frame, SP_NO_QUERY, 1, 58);
        CHECK(def.pings == 1 && def.swing_ticks == 0 && def.loss == 0.0f && def.queries == 0, "with no animation query every actor has a clip, as before (%d, %d, %f)", def.pings, def.swing_ticks, def.loss);
    }
    {
        sp_run_t a1 = sp_go(GP_FLOODCOMBAT, GP_FLOOD, C40_HUMAN_UNARMED, near_by, 1, SP_NO_CLIP, 1, 58), a2 = sp_go(GP_FLOODCOMBAT, GP_FLOOD, C40_HUMAN_UNARMED, near_by, 2, SP_NO_CLIP, 1, 58);
        sp_same_story("no clip", &a1, &a2, 58);
        sp_run_t b1 = sp_go(GP_FLOODCOMBAT, GP_FLOOD, C40_HUMAN_UNARMED, near_by, 1, SP_CLIP, 1, 58), b2 = sp_go(GP_FLOODCOMBAT, GP_FLOOD, C40_HUMAN_UNARMED, near_by, 2, SP_CLIP, 1, 58);
        sp_same_story("clip", &b1, &b2, 58);
    }
    /* the carrier's swing is its dying state (units.c:4431-4436): a hard ping, clip or not, is not accepted, and it pops at the end of its 40 frames */
    for (int frame = 1; frame <= (GP_MAX_STEPS < 2 ? 1 : 2); frame++) {   /* F-ONE-TICK: campaign has no 2 tick frame */
        sp_run_t c = sp_go(GP_CARRIER, GP_FLOOD, C40_CARRIER, near_by, frame, SP_CLIP, 1, 80);
        CHECK(c.pings == 0 && c.hard_frames == 0 && c.hard_age == 255, "carrier, %d tick frames: the hard ping is refused (%d, %d)", frame, c.pings, c.hard_frames);
        CHECK(c.dead && c.melees == 1 && abs(c.swing_ticks - 40) <= 2, "its swing is not interrupted and it dies at the end of it (%d, %d ticks)", c.dead, c.swing_ticks);
    }
    sp_run_t c1 = sp_go(GP_CARRIER, GP_FLOOD, C40_CARRIER, near_by, 1, SP_CLIP, 1, 80), c2 = sp_go(GP_CARRIER, GP_FLOOD, C40_CARRIER, near_by, 2, SP_CLIP, 1, 80);
    sp_same_story("carrier", &c1, &c2, 80);
}

/* b30's hunter: no clip for a front / chest hard ping, so its 61 frame swing goes on and the blow (35..45) lands; the query gets the side and part of the hit */
static void hunter_ping_swing(void) {
    int idx = gameplay_variant_index(B30_HUNTER);
    if (idx < 0) { puts("SKIP hunter ping: the weapons.bin given is not b30's"); return; }
    bind_weapon_tables();
    const float near_by[3] = { 1.5f, 0, 0 };
    for (int frame = 1; frame <= (GP_MAX_STEPS < 2 ? 1 : 2); frame++) {   /* F-ONE-TICK: campaign has no 2 tick frame */
        /* 66 ticks: the first swing ends at tick 63 and the hunter's melee delay is short, a second one begins at 68 */
        sp_run_t none = sp_go(GP_HUNTER, GP_COVENANT, B30_HUNTER, near_by, frame, SP_NO_CLIP, 1, 66);
        CHECK(none.melees == 1 && none.pings == 0 && abs(none.swing_ticks - 61) <= 2 && none.loss >= 30.0f && none.loss <= 50.0f, "hunter, no clip, %d tick frames: the swing runs 61 frames and the blow costs 35..45 (%d, %d ticks, %f)", frame, none.melees, none.swing_ticks, none.loss);
        CHECK(none.side == GP_SIDE_FRONT && none.part == GP_PART_CHEST, "the query is asked the hit's side and part (%d, %d)", none.side, none.part);
        /* with a clip: the swing ends in the tick of the ping and nothing lands while the 20 tick ping runs */
        sp_run_t clip = sp_go(GP_HUNTER, GP_COVENANT, B30_HUNTER, near_by, frame, SP_CLIP, 1, 20);
        CHECK(clip.pings == 1 && clip.swing_ticks == 0 && clip.loss == 0.0f && clip.melees == 1, "hunter, clip, %d tick frames: the swing ends and there is no blow (%d, %d, %f)", frame, clip.pings, clip.swing_ticks, clip.loss);
        /* its charge goes on, but unit_melee_attack_begin refuses a unit in the hard ping state (units.c:4385): the next swing is the tick after the ping was freed (tick 22) */
        sp_run_t again = sp_go(GP_HUNTER, GP_COVENANT, B30_HUNTER, near_by, frame, SP_CLIP, 1, 30);
        CHECK(again.melees == 2 && again.t2 == again.t1 + 21, "and the next strike waits for the ping to end: swings at %u and %u", again.t1, again.t2);
    }
    sp_run_t a1 = sp_go(GP_HUNTER, GP_COVENANT, B30_HUNTER, near_by, 1, SP_NO_CLIP, 1, 66), a2 = sp_go(GP_HUNTER, GP_COVENANT, B30_HUNTER, near_by, 2, SP_NO_CLIP, 1, 66);
    sp_same_story("hunter no clip", &a1, &a2, 66);
    sp_run_t b1 = sp_go(GP_HUNTER, GP_COVENANT, B30_HUNTER, near_by, 1, SP_CLIP, 1, 30), b2 = sp_go(GP_HUNTER, GP_COVENANT, B30_HUNTER, near_by, 2, SP_CLIP, 1, 30);
    sp_same_story("hunter clip", &b1, &b2, 30);
}

/* ---- the sentinel: the shot volume (body_volume) and the death explosion ---- */
static void sentinel_volume(void) {
    gameplay_init(&game, 1, 80);
    game.player.invulnerable = 1;
    float hover[3] = { 5, 0, 1.0f };   /* pos is the CENTRE of the model: it spans -0.20 .. +0.23 about it, 0.52 wide */
    int s = gameplay_spawn(&game, 1, 1, 1, GP_SENTINEL_K, GP_SENTINEL, hover, 0);
    game.actors[s].ai_flags |= GP_AI_BRAINDEAD;
    fixture_t f = {0}; gameplay_world_t w = world(&f);
    static const struct { float dz, dy; int hit; } rows[] = {
        { 0.00f, 0.00f, 1 }, { 0.20f, 0.00f, 1 }, { -0.19f, 0.00f, 1 }, { 0.00f, 0.20f, 1 }, { 0.00f, -0.20f, 1 },   /* inside the model */
        { 0.34f, 0.00f, 0 }, { -0.30f, 0.00f, 0 }, { 0.60f, 0.00f, 0 }, { -0.45f, 0.00f, 0 }, { 0.00f, 0.32f, 0 },   /* a hand above, below, beside: the old 0.38 wide, -0.53 .. +0.76 blob hit every one of these */
    };
    for (unsigned i = 0; i < sizeof(rows) / sizeof(rows[0]); i++) {
        float o[3] = { 0, rows[i].dy, hover[2] + rows[i].dz };
        int hit = gameplay_hitscan(&game, o, direction, 50, 1.0f, &w) == s;
        CHECK(hit == rows[i].hit, "sentinel shot at dz %.2f dy %.2f: %s (expected %s)", rows[i].dz, rows[i].dy, hit ? "hit" : "miss", rows[i].hit ? "hit" : "miss");
    }
    CHECK(game.actors[s].height == 0.233f && game.actors[s].radius == 0.38f, "the pill numbers the other modules read are unchanged (%f x %f)", game.actors[s].height, game.actors[s].radius);
    /* the other bodies keep their pill: a marine's feet shot is as before */
    int m = gameplay_spawn(&game, 2, 2, 2, GP_MARINE, GP_HUMAN, (const float[3]){ 7, 0, 0 }, 0);
    float low[3] = { 0, 0, 0.05f }, high[3] = { 0, 0, 0.55f };
    CHECK(gameplay_hitscan(&game, low, direction, 50, 1.0f, &w) == m && gameplay_hitscan(&game, high, direction, 50, 1.0f, &w) == m, "a marine is hit at the feet and at the head as before");
}

static float raw_loss(void) { return shield_raw() + body_raw(); }   /* absolute tag damage the player took, whatever the pools */
static void sentinel_pop_test(void) {
    /* unit flag bit 1: destroyed after dying. jpt characters\sentinel\explosion: 0.3 / 1.0 wu, lower 30, upper 60..60: (1 - s) 30 + 60 s with s 1 inside 0.3 falling to 0 at 1.0
     * (damage.c:1487). The Normal enemy damage row scales all of them alike, so the rows are tested as ratios of the first. */
    static const struct { float x, ratio; } rows[] = { { 0.2f, 1.0f }, { 0.65f, 0.75f }, { 0.95f, 0.535f }, { 1.5f, 0.0f } };
    float full = 0.0f;
    for (unsigned i = 0; i < sizeof(rows) / sizeof(rows[0]); i++) {
        gameplay_init(&game, 1, 81);
        float at[3] = { rows[i].x, 0, 0.275f };   /* the player's centre is 0.275 above his feet */
        int s = gameplay_spawn(&game, 1, 1, 1, GP_SENTINEL_K, GP_SENTINEL, at, 0);
        game.actors[s].ai_flags |= GP_AI_BRAINDEAD;
        fixture_t f = {0}; gameplay_world_t w = world(&f);
        gameplay_damage_actor(&game, s, 1.0e6f, &w);
        CHECK(game.actors[s].state == GP_DEAD && !game.actors[s].pop_done && raw_loss() == 0.0f, "x %.2f: shot dead, no explosion yet", rows[i].x);
        ticks(20, &w);
        CHECK(!game.actors[s].pop_done && raw_loss() == 0.0f, "x %.2f: none while the dying clip runs", rows[i].x);
        ticks(15, &w);
        float loss = raw_loss();
        if (i == 0) { full = loss; CHECK(game.actors[s].pop_done && loss >= 50.0f && loss <= 75.0f, "x %.2f: inside 0.3 wu the full 60 x the enemy row (%f)", rows[i].x, loss); }
        else CHECK(game.actors[s].pop_done && fabsf(loss - full * rows[i].ratio) <= 0.03f * full, "x %.2f: %.3f of the full blow %f (got %f)", rows[i].x, rows[i].ratio, full, loss);
        ticks(60, &w);
        CHECK(raw_loss() == loss, "x %.2f: once", rows[i].x);
    }
    /* nobody is spared (jpt flags 32, damage.c:2523-2533 tests only the owner / friends bits): the other sentinel and an allied player are hurt */
    gameplay_init(&game, 1, 82);
    int s = gameplay_spawn(&game, 1, 1, 1, GP_SENTINEL_K, GP_SENTINEL, (const float[3]){ 0.2f, 0, 0.275f }, 0);
    int mate = gameplay_spawn(&game, 2, 1, 1, GP_SENTINEL_K, GP_SENTINEL, (const float[3]){ 0.4f, 0.2f, 0.275f }, 0);
    game.actors[s].ai_flags |= GP_AI_BRAINDEAD; game.actors[mate].ai_flags |= GP_AI_BRAINDEAD;
    gameplay_set_allegiance(&game, GP_PLAYER, GP_SENTINEL, 1);
    fixture_t f = {0}; gameplay_world_t w = world(&f);
    gameplay_damage_actor(&game, s, 1.0e6f, &w);
    ticks(40, &w);
    CHECK(game.actors[s].pop_done && raw_loss() > 0.0f && game.actors[mate].health < game.actors[mate].max_body, "an allied player and the other sentinel are hurt (%f)", raw_loss());
}

/* ---- the per-shot mesh test hook (gameplay_set_body_test; docs/archive/feature/ENEMY_BEHAVIOUR.md J0 / J1 / H1): GP_BODY_TESTS_PER_TICK hits a tick reach it,
 * the rest take the height bands, the stats roll over per tick, and the material the hook returns decides the damage ---- */
static unsigned body_calls;
static int body_answer;
static int body_hook(void *user, int slot, unsigned body, const float origin[3], const float dir[3], float length) {
    (void)user; (void)slot; (void)body; (void)origin; (void)dir; (void)length;
    body_calls++;
    return body_answer;
}
static void body_test_cap(void) {
    if (gameplay_variant_index(B30_HUNTER) < 0) { puts("SKIP body test cap: the weapons.bin given is not b30's"); return; }
    bind_weapon_tables();
    gameplay_init(&game, 1, 23);
    float at[3] = { 3.0f, 0, 0 };
    int h = spawn_melee(90, GP_HUNTER, B30_HUNTER, at, 3.14159f);
    game.actors[h].cooldown = 1000;
    fixture_t f = {0}; gameplay_world_t w = world(&f);
    const float from[3] = { 0, 0, 0.5f }, dir[3] = { 1, 0, 0 };
    gameplay_set_body_test(body_hook);
    body_calls = 0; body_answer = 1;   /* `shield`: body damage multiplier 0 (characters\hunter\hunter) */
    float before = game.actors[h].health;
    for (int i = 0; i < 6; i++) gameplay_hitscan(&game, from, dir, 10.0f, 5.0f, &w);
    CHECK(body_calls == GP_BODY_TESTS_PER_TICK, "%u hits of 6 reach the mesh test in one tick", body_calls);
    ticks(1, &w);
    body_answer = 1;
    float mid = game.actors[h].health;
    gameplay_hitscan(&game, from, dir, 10.0f, 5.0f, &w);
    unsigned tested, capped;
    gameplay_body_test_stats(&tested, &capped);
    CHECK(tested == GP_BODY_TESTS_PER_TICK && capped == 2, "the last tick's stats: %u tested, %u capped", tested, capped);
    CHECK(game.actors[h].health == mid, "a hit the mesh test puts on the shield material does no body damage (%g -> %g)", mid, game.actors[h].health);
    CHECK(before > mid, "the two capped hits took the bands (armour) and hurt (%g -> %g)", before, mid);
    body_answer = -1;   /* no answer: the bands */
    gameplay_hitscan(&game, from, dir, 10.0f, 5.0f, &w);
    CHECK(game.actors[h].health < mid, "no answer from the mesh: the bands decide (%g -> %g)", mid, game.actors[h].health);
    gameplay_set_body_test(NULL);
}

/* ---- J2a, the Jackal's defensive crouch (docs/archive/feature/ENEMY_BEHAVIOUR.md "J2a"; actor_perception.c:3581-3680, :1625-1690, :3956-3988, action_fight.c:107-193,
 * actor_moving.c:3161-3170, :3431-3451, actor_looking.c:1868-1919, actor_stimulus.c:1099-1124), against the b30 weapons.bin v7 defense rows ---- */
#ifndef JACKAL_CROUCH
#define JACKAL_CROUCH 1
#endif
static int find_defense_variant(unsigned gp_kind, float min_crouch) {
    for (unsigned i = 0; i < wpn_variant_count(); i++) {
        const wpn_ai_fire_t *f = wpn_ai_fire_at(i);
        const wpn_defense_t *d = wpn_defense_of(f);
        if (f->gp_kind == gp_kind && d && NEAR(d->min_crouch_time, min_crouch, 1e-4f)) return (int)i;
    }
    return -1;
}
/* a Jackal at `at` facing the player (the origin), armed (its plasma pistol), holding its fire */
static int spawn_jackal(int variant, uint32_t id, const float at[3]) {
    int j = spawn_variant(variant, id, GP_COVENANT, at, shz_atan2f(-at[1], -at[0]));
    if (j >= 0) game.actors[j].weapon = GP_WEAPON_UNKNOWN;
    return j;
}
static void aim_at(const float at[3]) { gameplay_set_player_aim(&game, at); }
/* a crouch that starts now: the threat looks away until the Jackal stands, then at it until it crouches. -1 when either never happens. */
static int crouch_fresh(gameplay_actor_t *a, const gameplay_world_t *w, const float toward[3], const float away[3]) {
    aim_at(away);
    int n = 0;
    while ((a->dcrouch & GP_DCROUCH_WANT) && n < 400) { ticks(1, w); n++; }
    if (a->dcrouch & GP_DCROUCH_WANT) return -1;
    aim_at(toward);
    n = 0;
    while (!(a->dcrouch & GP_DCROUCH_WANT) && n < 40) { ticks(1, w); n++; }
    return (a->dcrouch & GP_DCROUCH_WANT) ? n : -1;
}
static void jackal_crouch(void) {
    int minor = find_defense_variant(GP_JACKAL, 1.0f), major = find_defense_variant(GP_JACKAL, 3.0f);
    if (minor < 0 || major < 0) { puts("SKIP jackal crouch: the weapons.bin given has no v7 Jackal defense rows"); return; }
    const wpn_defense_t *dm = wpn_defense_of(wpn_ai_fire_at((unsigned)minor));
    CHECK(dm->crouch_type == WPN_CROUCH_HIDE_BEHIND_SHIELD && NEAR(dm->stationary_facing_angle, 0.5235988f, 1e-4f) && NEAR(dm->change_facing_stand_time, 5.0f, 1e-4f) &&
          NEAR(dm->hide_shield_fraction, 0.8f, 1e-5f) && (dm->flags & (WPN_DEFENSE_TRY_NOT_TO_MOVE | WPN_DEFENSE_CANNOT_MOVE_CROUCHING | WPN_DEFENSE_FIXED_CROUCH_FACING)) == 7u,
          "the jackal minor defense row is its actr's");
    CHECK(wpn_ai_fire_at((unsigned)minor)->combat_range_cwu == 600, "its combat range upper bound, 6 wu (%u)", wpn_ai_fire_at((unsigned)minor)->combat_range_cwu);
    bind_weapon_tables();
    fixture_t f = {0}; gameplay_world_t w = world(&f);
    const float at[3] = { 5, 0, 0 }, toward[3] = { 1, 0, 0 }, away[3] = { -1, 0, 0 };

    gameplay_init(&game, 1, 31);
    int j = spawn_jackal(minor, 900, at);
    aim_at(toward);
    ticks(40, &w);
    gameplay_actor_t *a = &game.actors[j];
    if (!JACKAL_CROUCH) {   /* the kill switch: the actors stand as before, whatever the data says */
        CHECK(a->dcrouch == 0, "JACKAL_CROUCH 0: no defensive crouch (%u)", a->dcrouch);
        return;
    }
    CHECK((a->dcrouch & (GP_DCROUCH_WANT | GP_DCROUCH_DOWN)) == (GP_DCROUCH_WANT | GP_DCROUCH_DOWN),
          "shield up and the player aims at it: the Jackal crouches behind its shield (%u)", a->dcrouch);
    CHECK(a->dcrouch & GP_DCROUCH_FIXED, "standing still and aligned: its facing is fixed (%u)", a->dcrouch);
    /* the minor holds a crouch 1 s (30 ticks), then stands the tick the threat stops facing it (min stand 0.01 s: (short)0.3 = 0) */
    CHECK(crouch_fresh(a, &w, toward, away) >= 0, "a fresh crouch");
    aim_at(away);
    ticks(25, &w);
    CHECK(a->dcrouch & GP_DCROUCH_WANT, "still crouched inside its 1 s minimum (%u)", a->dcrouch);
    ticks(8, &w);
    CHECK(!(a->dcrouch & GP_DCROUCH_WANT), "the threat looks away: it stands after the minimum (%u)", a->dcrouch);
    /* hide behind shield needs the shield above the threshold (0.01) */
    aim_at(toward);
    a->shield = 0.0f; a->shield_stun = 10000;
    ticks(10, &w);
    CHECK(!(a->dcrouch & GP_DCROUCH_WANT), "no shield: no hiding behind it (%u)", a->dcrouch);
    a->shield = a->max_shield; a->shield_stun = 0;
    ticks(20, &w);
    CHECK((a->dcrouch & (GP_DCROUCH_WANT | GP_DCROUCH_FIXED)) == (GP_DCROUCH_WANT | GP_DCROUCH_FIXED), "the shield is back: crouched again (%u)", a->dcrouch);
    /* crouch try not to move: a crouching Jackal with a visible threat halts instead of walking to its position */
    a->goal_valid = 1; a->goal[0] = 9.0f; a->goal[1] = 0.0f; a->goal[2] = 0.0f;
    float x0 = a->pos[0];
    ticks(5, &w);
    CHECK(a->pos[0] == x0, "crouched behind its shield it does not walk to its firing position (%g -> %g)", x0, a->pos[0]);
    a->flags |= GP_ACTOR_DANGER;   /* src/ai.c danger_escape: a vehicle's or a grenade's way (actions.c:4433 handle_danger_avoidance runs before the fight action's crouch) */
    ticks(5, &w);
    CHECK(a->pos[0] > x0 + 0.05f, "a danger goal outranks the crouch halt: it walks out (%g -> %g)", x0, a->pos[0]);
    a->flags &= (uint8_t)~GP_ACTOR_DANGER;
    a->goal_valid = 0;
    /* the fixed facing: the target 45 degrees out of the 30 degree cone -> it stands for its change facing stand time (5 s) */
    a->pos[0] = 3.5355f; a->pos[1] = -3.5355f;
    const float diag[3] = { 0.7071f, -0.7071f, 0 };
    aim_at(diag);
    ticks(12, &w);
    CHECK(!(a->dcrouch & (GP_DCROUCH_WANT | GP_DCROUCH_FIXED)) && a->dcrouch_timer > 100 && a->dcrouch_timer <= 150,
          "the aim left the facing cone: it stands to turn, 5 s (%u, %u ticks)", a->dcrouch, a->dcrouch_timer);

    /* the major holds its crouch 3 s */
    gameplay_init(&game, 1, 32);
    j = spawn_jackal(major, 901, at);
    a = &game.actors[j];
    aim_at(toward);
    ticks(40, &w);
    CHECK(a->dcrouch & GP_DCROUCH_WANT, "the major crouches too (%u)", a->dcrouch);
    CHECK(crouch_fresh(a, &w, toward, away) >= 0, "a fresh crouch of the major");
    aim_at(away);
    ticks(85, &w);
    CHECK(a->dcrouch & GP_DCROUCH_WANT, "the major is still crouched 85 ticks on (3 s minimum) (%u)", a->dcrouch);
    ticks(8, &w);
    CHECK(!(a->dcrouch & GP_DCROUCH_WANT), "and stands after it (%u)", a->dcrouch);

    /* only the modelled kind: an Elite (`low shields`; since F-GRUNT-PANIC a panic row, none in a bin from before) never takes the Jackal's crouch */
    int elite = -1;
    for (unsigned i = 0; i < wpn_variant_count() && elite < 0; i++) if (wpn_ai_fire_at(i)->gp_kind == GP_ELITE) elite = (int)i;
    if (elite >= 0) {
        gameplay_init(&game, 1, 33);
        int e = spawn_variant(elite, 902, GP_COVENANT, at, 3.14159f);
        game.actors[e].weapon = GP_WEAPON_UNKNOWN;
        aim_at(toward);
        ticks(40, &w);
        CHECK(gameplay_actor_defense(&game.actors[e]) == NULL && game.actors[e].dcrouch == 0, "an Elite has no shield-crouch row and never crouches (%u)", game.actors[e].dcrouch);
    }
    /* OpenCE jackal_decide_action has no berserk or grenade handler, and the Jackal variants carry no grenades: pinned */
    const wpn_variant_t *vm = wpn_variant_at((unsigned)minor), *vM = wpn_variant_at((unsigned)major);
    CHECK(vm->grenade_max == 0 && vM->grenade_max == 0 && wpn_ai_fire_at((unsigned)minor)->grenade_chance == 0.0f,
          "the Jackals carry no grenades and never throw one");
}

/* ---- J2b: a cowering Jackal (src/ai.c sets GP_DCROUCH_COWER, tests/ai_test.c jackal_cover) crouches standing still and never shoots
 * (action_guard.c control: stationary_crouch TRUE while cower, shoot_at_target only post combat :893-899); the J2a kill switch leaves that crouch alone ---- */
static void jackal_cower(void) {
    int minor = find_defense_variant(GP_JACKAL, 1.0f);
    if (minor < 0) { puts("SKIP jackal cower: the weapons.bin given has no v7 Jackal defense rows"); return; }
    bind_weapon_tables();
    fixture_t f = {0}; gameplay_world_t w = world(&f);
    const float at[3] = { 5, 0, 0 }, away[3] = { -1, 0, 0 };
    gameplay_init(&game, 1, 34);
    int j = spawn_jackal(minor, 903, at);
    gameplay_actor_t *a = &game.actors[j];
    a->cooldown = 0.0f;
    aim_at(away);   /* no threat facing it: no defensive crouch, only the cower's */
    a->dcrouch = GP_DCROUCH_COWER;
    ticks(90, &w);
    CHECK((a->dcrouch & (GP_DCROUCH_COWER | GP_DCROUCH_DOWN)) == (GP_DCROUCH_COWER | GP_DCROUCH_DOWN) && !(a->dcrouch & GP_DCROUCH_WANT),
          "a cowering Jackal crouches (%u)", a->dcrouch);
    CHECK(f.shots == 0 && a->vis == 0 && a->fire.state == AIF_NONE, "and never shoots (%d shots)", f.shots);
    a->dcrouch = GP_DCROUCH_SEEK | GP_DCROUCH_PANIC;   /* J2c: a panicked flee (standing still here: crouched) never shoots either (action_flee.c:456-461) */
    ticks(60, &w);
    CHECK(f.shots == 0 && a->vis == 0 && (a->dcrouch & GP_DCROUCH_DOWN), "a panicked flee never shoots (%d shots, %u)", f.shots, a->dcrouch);
    a->dcrouch = 0;   /* src/ai.c ends the panic */
    ticks(120, &w);
    CHECK(!(a->dcrouch & GP_DCROUCH_DOWN) && f.shots > 0, "out of the cower it stands and fights (%u, %d shots)", a->dcrouch, f.shots);
}

/* ---- H2: the Hunter's berserk (docs/archive/feature/ENEMY_BEHAVIOUR.md "H2"; actor_type_hunter.c:53-115, actions.c:1281-1303, :1672-1705, :3158-3176, :2283-2304,
 * actor_perception.c:2968-3010, :3336-3344, :3365-3380, action_charge.c:373-378), against the b30 weapons.bin hunter row ---- */
#ifndef HUNTER_BERSERK
#define HUNTER_BERSERK 1
#endif
static int spawn_hunter(int variant, uint32_t id, const float at[3]) {
    int j = spawn_variant(variant, id, GP_COVENANT, at, shz_atan2f(-at[1], -at[0]));
    if (j >= 0) game.actors[j].weapon = GP_WEAPON_UNKNOWN;
    return j;
}
static void hunter_berserk(void) {
    int idx = gameplay_variant_index(B30_HUNTER);
    if (idx < 0) { puts("SKIP hunter berserk: the weapons.bin given is not b30's"); return; }
    const wpn_ai_fire_t *p = wpn_ai_fire_at((unsigned)idx);
    if (!p->berserk_threshold_pc) { puts("SKIP hunter berserk: the b30 weapons.bin predates the H2 berserk bytes (re-export it)"); return; }
    CHECK(p->berserk_threshold_pc == 25 && p->berserk_grenade_pc == 70 && p->berserk_amount_pm == 1 && p->berserk_range_lo_dwu == 40 && p->berserk_range_hi_dwu == 20 &&
          NEAR(p->berserk_melee_range, 9.0f, 1e-4f) && NEAR(p->melee_range, 4.0f, 1e-4f) && NEAR(p->berserk_melee_abort_range, 10.0f, 1e-4f),
          "the hunter's berserk numbers (actr: 0.25, 0.7, 0.001; actv: 4 / 2 wu, melee 4 / berserk 9, abort 10)");
    bind_weapon_tables();
    fixture_t f = {0}; gameplay_world_t w = world(&f);
    const float at[3] = { 6, 0, 0 };

    /* damage: body above a quarter does nothing; a hit that leaves it under a quarter makes it berserk (no roll) */
    gameplay_init(&game, 1, 41);
    int j = spawn_hunter(idx, 950, at);
    gameplay_actor_t *a = &game.actors[j];
    ticks(2, &w);
    a->health = 0.5f * a->max_body;
    gameplay_damage_actor(&game, j, 0.1f * a->max_body, &w);
    CHECK(!gameplay_actor_berserk(a), "a hunter hit at half its body is not berserk (%g / %g)", a->health, a->max_body);
    a->health = 0.3f * a->max_body;
    gameplay_damage_actor(&game, j, 0.1f * a->max_body, &w);
    if (!HUNTER_BERSERK) {   /* the kill switch: no berserk, whatever the data says */
        CHECK(!gameplay_actor_berserk(a) && !gameplay_actor_charges(a, 0), "HUNTER_BERSERK 0: no berserk (%g)", a->health / a->max_body);
        return;
    }
    CHECK(a->state != GP_DEAD && gameplay_actor_berserk(a) && (a->ping_flags & GP_UNIT_IGNORE_HARD_PINGS) && gameplay_actor_charges(a, 0) && gameplay_actor_charges(a, 1),
          "under a quarter body it goes berserk: it charges and ignores hard pings (%g, %u)", a->health / a->max_body, a->ping_flags);
    /* the berserk melee: from 9 wu with no delay; the same hunter calm stays out of its 4 wu melee range */
    a->cooldown = 1.0e9f;
    int charged = -1;
    for (int t = 0; t < 30 && charged < 0; t++) { ticks(1, &w); if (a->melee_state != GP_MELEE_NONE) charged = t; }
    CHECK(charged >= 0, "6 wu off, berserk: it starts a melee charge (berserk melee range 9 wu)");
    gameplay_init(&game, 1, 42);
    j = spawn_hunter(idx, 951, at);
    a = &game.actors[j];
    int calm = 0;
    for (int t = 0; t < 30; t++) { memcpy(a->pos, at, sizeof(a->pos)); ticks(1, &w); calm |= a->melee_state != GP_MELEE_NONE; }   /* F-AI-SPEED: held at 6 wu (2.32 wu/s walks it inside 4 wu) */
    CHECK(!calm && !gameplay_actor_berserk(a), "6 wu off, calm: no melee (melee range 4 wu)");
    /* the abort: a berserk charge whose target is past the berserk melee abort range (10 wu) ends */
    a->ping_flags |= GP_UNIT_BERSERK;
    for (int t = 0; t < 30 && a->melee_state == GP_MELEE_NONE; t++) ticks(1, &w);
    CHECK(a->melee_state == GP_MELEE_CHARGE, "berserk again: it charges");
    a->pos[0] = 12.0f;
    ticks(1, &w);
    CHECK(a->melee_state == GP_MELEE_NONE, "12 wu off the target: the berserk charge aborts (%d)", a->melee_state);
    /* the end: no combat status (its target is gone) */
    game.player.dead = 1; a->target = -2; a->last_seen = 0.0f;
    ticks(2, &w);
    CHECK(!gameplay_actor_berserk(a) && !(a->ping_flags & GP_UNIT_IGNORE_HARD_PINGS), "no target: the berserk ends (%u)", a->ping_flags);

    /* an attached delayed projectile: within the upper berserk firing range (2 wu) of its visible target, 0.7 a decision; 3 wu off never */
    for (int pass = 0; pass < 2; pass++) {
        gameplay_init(&game, 1, 43 + pass);
        const float close_at[3] = { pass ? 3.0f : 1.5f, 0, 0 };
        j = spawn_hunter(idx, 952, close_at);
        a = &game.actors[j];
        a->cooldown = 1.0e9f;
        gameplay_projectile_t *pr = &game.projectiles[GP_MAX_PROJECTILES - 1];
        int went = 0;
        for (int t = 0; t < 30 && !went; t++) {
            memset(pr, 0, sizeof(*pr));
            pr->active = 1; pr->flags = GP_PF_ATTACHED | GP_PF_WILL_SUPER; pr->attached = (int16_t)j; pr->action = GP_PA_NONE;
            pr->target = pr->ignore = pr->owner = GP_TARGET_NONE; pr->def = 0; pr->timer = 0.0f;
            memcpy(pr->pos, a->pos, sizeof(pr->pos));
            memcpy(a->pos, close_at, sizeof(a->pos));   /* F-AI-SPEED: held at 1.5 / 3 wu (the hunter's clip speed closes 3 wu in 30 ticks) */
            ticks(1, &w);
            went = gameplay_actor_berserk(a);
            if (went) break;
        }
        memset(pr, 0, sizeof(*pr));
        if (pass) CHECK(!went, "a stuck needle 3 wu from the target: no berserk");
        else CHECK(went, "a stuck needle 1.5 wu from the target: berserk (0.7 a decision)");
    }
}

/* GP_EVENT_BODY_IMPACT's normal: octahedral 6+6 bits in id 20-31 come back within a few degrees, both hemispheres */
static void body_impact_normal(void) {
    const float ns[4][3] = { { 0, 0, 1 }, { 0.6f, -0.8f, 0 }, { -0.48f, 0.6f, -0.64f }, { 0, 0, -1 } };
    for (int i = 0; i < 4; i++) {
        const float *n = ns[i];
        const float s = fabsf(n[0]) + fabsf(n[1]) + fabsf(n[2]);
        float u = n[0] / s, v = n[1] / s;
        if (n[2] < 0.0f) { const float ou = u; u = copysignf(1.0f - fabsf(v), u); v = copysignf(1.0f - fabsf(ou), v); }
        const uint32_t id = (uint32_t)((u * 0.5f + 0.5f) * 63.0f + 0.5f) << 20 | (uint32_t)((v * 0.5f + 0.5f) * 63.0f + 0.5f) << 26;
        float out[3];
        gameplay_impact_normal(id, out);
        CHECK(out[0] * n[0] + out[1] * n[1] + out[2] * n[2] > 0.99f, "impact normal %d round trip (%f %f %f)", i, out[0], out[1], out[2]);
    }
}

/* OpenCE projectile_handle_parent_destroyed (items/projectiles.c:435-449), reached from object_destroy's notify of the children (objects/damage.c:610-652):
 * a needle stuck to a DESTROYED unit (the carrier, a destroyed-after-dying kind) is detached and goes off on the next ticks, alone: no super combine (seven
 * needles would make one) and no attached damage. A needle stuck to a DEAD unit (the hunter) stays on the body: object_deplete_body only sets the dead bit
 * (damage.c:555-568). The fuse is unchanged: a stuck needle goes off 22.5 ticks (0.75 s) after it sticks (items/projectiles.c:547-561, :695-723). */
static int needle_stuck_on(int h) {
    int n = 0;
    for (int i = 0; i < GP_MAX_PROJECTILES; i++) n += game.projectiles[i].active && (game.projectiles[i].flags & GP_PF_ATTACHED) && game.projectiles[i].attached == h;
    return n;
}
static void needle_parent_death(void) {
    bind_weapon_tables();
    const unsigned needle = def_of(WPN_NEEDLER, 0);
    const uint32_t super = wpn_projectile_super_sound(weapon_projectile(needle));
    const float origin[3] = { 0, 0, 0.3f };
    pfixture_t open = {0}; gameplay_world_t ow = pworld(&open);
    /* the hunter: one needle, the fuse, and its death in between */
    gameplay_init(&game, 1, 12);
    float hp[3] = { 3, 0, 0 };
    int h = gameplay_spawn(&game, 60, 1, 1, GP_HUNTER, GP_COVENANT, hp, 0);
    game.actors[h].health = 1000.0f; game.actors[h].cooldown = 1000;
    gameplay_fire_projectile(&game, needle, origin, direction, -1, h);
    p_explosions = 0; p_needles = 0; p_needles_unit = 0;
    unsigned stuck_at = 0, boom_at = 0, on_dead = 0;
    for (unsigned t = 1; t < 150 && !boom_at; t++) {
        pticks(1, &ow);
        if (!stuck_at && needle_stuck_on(h)) { stuck_at = t; gameplay_damage_actor(&game, h, 1.0e6f, &ow); }
        if (stuck_at && t == stuck_at + 5) on_dead = needle_stuck_on(h);
        if (p_explosions && !boom_at) boom_at = t;
    }
    CHECK(stuck_at > 0 && game.actors[h].state == GP_DEAD, "the needle sticks and the hunter dies (%u)", stuck_at);
    CHECK(on_dead == 1, "a dead hunter keeps its needle on its body (%u)", on_dead);
    CHECK(boom_at > 0 && boom_at - stuck_at >= 22 && boom_at - stuck_at <= 24, "the fuse is 0.75 s after the stick (%u ticks)", boom_at - stuck_at);
    CHECK(p_needles == 1, "one needle, one detonation with no area (%d)", p_needles);
    CHECK(p_needles_unit == 1, "stuck to the living-then-dead hunter at its fuse: target[2] says unit, no scorch (%d)", p_needles_unit);
    pticks(10, &ow);
    CHECK(live_projectiles() == 0, "the needle is gone after its fuse");
    /* the carrier: seven needles stuck, then it is destroyed (the kill): all seven go off alone on the next ticks, no super */
    gameplay_init(&game, 1, 13);
    float cp[3] = { 3, 0, 0 };
    int c = spawn_tag(1, GP_CARRIER, GP_FLOOD, C40_CARRIER, cp, 0.0f);
    CHECK(c >= 0, "the carrier spawns (%d)", c);
    if (c < 0) return;
    game.actors[c].health = 1000.0f; game.actors[c].cooldown = 1000; game.actors[c].ai_flags |= GP_AI_BRAINDEAD;
    for (int i = 0; i < 7; i++) gameplay_fire_projectile(&game, needle, origin, direction, -1, c);
    p_explosions = 0; p_needles = 0; p_needles_unit = 0; p_sound_count = 0;
    for (unsigned t = 0; t < 150 && needle_stuck_on(c) < 7; t++) pticks(1, &ow);
    CHECK(needle_stuck_on(c) == 7, "seven needles stick in the carrier (%d)", needle_stuck_on(c));
    gameplay_damage_actor(&game, c, 1.0e6f, &ow);
    CHECK(needle_stuck_on(c) == 0, "the destroyed carrier lets go of its needles at once (%d)", needle_stuck_on(c));
    CHECK(p_explosions == 0, "none has gone off yet (%d)", p_explosions);
    pticks(12, &ow);
    CHECK(live_projectiles() == 0, "every detached needle is gone (%d)", live_projectiles());
    CHECK(p_needles == 7 && p_explosions == 7, "seven needle detonations, none with the area (%d, %d)", p_needles, p_explosions);
    CHECK(p_needles_unit == 0, "detached needles are not stuck to a unit: their scorch may land (%d)", p_needles_unit);
    CHECK(!p_heard(super), "no super detonation sound: the parent is gone (%u)", (unsigned)super);
}

/* AI grenades (OpenCE ai/actions.c :3258-3352, actor_combat.c :805-999; the variant numbers come from weapons.bin v13): a marine whose target has 3 enemies about it throws a frag; an Elite never throws. a10's bin. */
static int grenade_projectiles_of(unsigned def) {
    int n = 0;
    for (int i = 0; i < GP_MAX_PROJECTILES; i++) n += game.projectiles[i].active && game.projectiles[i].def == def;
    return n;
}
static void grenade_ai(void) {
    const uint32_t MARINE = 2408, ELITE = 2412;   /* a10: marine_armored assault rifle, elite minor plasma rifle */
    int mi = gameplay_variant_index(MARINE), ei = gameplay_variant_index(ELITE);
    const wpn_ai_fire_t *mf = mi >= 0 ? wpn_ai_fire_at((unsigned)mi) : NULL, *ef = ei >= 0 ? wpn_ai_fire_at((unsigned)ei) : NULL;
    if (!mf || !ef || mf->grenade_stimulus != 1.0f || mf->grenade_velocity <= 0.0f) { puts("SKIP grenade AI tests: not a10's v13 weapons.bin"); return; }
    CHECK((fabsf(mf->grenade_min_enemies - 3.0f) < 1e-3f) && (fabsf(mf->grenade_enemy_radius - 3.5f) < 1e-3f) && (fabsf(mf->grenade_range_lo - 3.0f) < 1e-3f) && (fabsf(mf->grenade_range_hi - 14.0f) < 1e-3f) &&
          (fabsf(mf->grenade_collateral_radius - 5.0f) < 1e-3f) && (fabsf(mf->grenade_velocity - 0.2333333f) < 1e-3f), "the marine's grenade numbers are the actv's");
    CHECK(ef->grenade_stimulus == 0.0f, "an Elite's stimulus is never");
    bind_weapon_tables();
    const unsigned frag = weapon_grenade(0)->projectile_def;
    int thrown_marine = 0, thrown_elite = 0;
    for (int variant = 0; variant < 2; variant++) {
        gameplay_init(&game, 1, 31 + (unsigned)variant);
        float at[3] = { 0, 0, 0 };
        int s = gameplay_spawn(&game, 90, 1, 400, variant ? GP_ELITE : GP_MARINE, variant ? GP_COVENANT : GP_HUMAN, at, 0.0f);
        const uint32_t tag = variant ? ELITE : MARINE;
        gameplay_set_actor_variant_tag(&game, s, tag);
        game.actors[s].variant_tag = tag;
        game.actors[s].grenade_type = 0; game.actors[s].grenades = 2;
        game.actors[s].cooldown = 1000;
        float p[3] = { 9.0f, 0, 0 };
        for (int k = 0; k < 3; k++) {   /* three Covenant grunts bunched at 9 wu: the marine's enemies (or, for the Elite, the player's allies he would not throw at) */
            float q[3] = { p[0] + 0.6f * (float)k, 0.3f * (float)k, 0 };
            int e = gameplay_spawn(&game, 91 + (unsigned)k, 1, 400, GP_GRUNT, variant ? GP_HUMAN : GP_COVENANT, q, 3.14159f);
            if (e >= 0) game.actors[e].cooldown = 1000;
        }
        fixture_t f = {0}; gameplay_world_t w = world(&f);
        int saw = 0;
        for (int t = 0; t < 900; t++) {
            ticks(1, &w);
            if (grenade_projectiles_of(frag)) saw = 1;
        }
        if (variant) thrown_elite = saw; else thrown_marine = saw;
    }
    printf("grenade AI: marine threw %d, elite threw %d\n", thrown_marine, thrown_elite);
    CHECK(thrown_marine, "a marine with three enemies bunched at 9 wu throws a frag within 30 s");
    CHECK(!thrown_elite, "an Elite never throws (stimulus never)");
}

/* damage.c :1765-1789: the melee jpt `lethal to the unsuspecting` kills a biped that looks away (a10's bin): the same blow on one that faces the player does not. */
static void backstab(void) {
    const wpn_melee_t *pm = weapon_melee(WPN_PISTOL);
    if (!pm || pm->damage == WPN_NO_DAMAGE || !wpn_damage_at(pm->damage) || wpn_damage_at(pm->damage)->side_effect != WPN_SIDE_EFFECT_LETHAL_TO_THE_UNSUSPECTING) { puts("SKIP backstab: not a v5+ weapons.bin"); return; }
    bind_weapon_tables();
    const float at[3] = { 0.6f, 0, 0 };
    float result[2];
    for (int facing = 0; facing < 2; facing++) {   /* the player stands at the origin and strikes along +x: yaw 0 looks along +x (away), pi looks back at him */
        gameplay_init(&game, 1, 41);
        int s = gameplay_spawn(&game, 1, 1, 1, GP_ELITE, GP_COVENANT, at, facing ? 3.14159f : 0.0f);
        const float before = game.actors[s].health + game.actors[s].shield;
        gameplay_world_t w = { NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL };
        gameplay_melee(&game, eye, direction, pm, 1.0f, &w);
        result[facing] = game.actors[s].state == GP_DEAD ? before : before - game.actors[s].health - game.actors[s].shield;
    }
    CHECK(result[0] > result[1] + 10.0f, "a blow from behind kills outright, one from the front only hurts (%f vs %f)", result[0], result[1]);
}

/* damage.c:923, :1222, :1824: a script's effect through its cyborg modifiers. */
static void player_damage_scaled(void) {
    gameplay_t game;
    gameplay_init(&game, 1, 7);
    float body, shield;
    gameplay_player_pools(&game, &body, &shield);
    gameplay_damage_player_scaled(&game, 500.0f, 0.5f, 0.0f, NULL);   /* the pulse: shield empty, body untouched however large */
    CHECK(game.player.shield <= 0.0f && game.player.health == 100.0f && !game.player.dead);
    gameplay_init(&game, 1, 7);
    gameplay_damage_player_scaled(&game, 10.0f, 0.5f, 1.0f, NULL);    /* half of it counts against the shield */
    CHECK(shield > 5.0f && fabsf(game.player.shield - 100.0f * (shield - 5.0f) / shield) < 0.01f && game.player.health == 100.0f);
    gameplay_init(&game, 1, 7);
    gameplay_damage_player_scaled(&game, shield * 2.0f + body * 0.25f, 0.5f, 1.0f, NULL);   /* the excess of the scaled shield damage reaches the body (:937) */
    CHECK(game.player.shield <= 0.0f && game.player.health < 100.0f && !game.player.dead);
}

/* F-OUTPOST-BOT-LOOT: a bot (an actor) restocks the grenades of its own type from a drop, up to GP_GRENADE_MAX, and refuses the other type and a full belt (gameplay.c gameplay_actor_take_pickup). */
static void bot_grenade_loot(void) {
    gameplay_init(&game, 1, 77);
    float at[3] = { 0, 0, 0 };
    int s = gameplay_spawn(&game, 91, 1, 400, GP_MARINE, GP_HUMAN, at, 0.0f);
    gameplay_actor_t *a = &game.actors[s];
    a->grenades = 1; a->grenade_type = 0;
    int k = gameplay_spawn_pickup(&game, 0x5001u, 0, GP_PICKUP_GRENADE + 0, 2, at);
    CHECK(k >= 0 && gameplay_actor_take_pickup(&game, s, k) == 2 && a->grenades == 3 && !game.pickups[k].occupied, "frag drop: 2 taken, 3 frags, the drop is gone");
    k = gameplay_spawn_pickup(&game, 0x5002u, 0, GP_PICKUP_GRENADE + 1, 2, at);
    CHECK(k >= 0 && gameplay_actor_take_pickup(&game, s, k) == 0 && a->grenades == 3 && game.pickups[k].occupied, "a plasma drop is not for a frag bot");
    k = gameplay_spawn_pickup(&game, 0x5003u, 0, GP_PICKUP_GRENADE + 0, 3, at);
    CHECK(k >= 0 && gameplay_actor_take_pickup(&game, s, k) == 1 && a->grenades == GP_GRENADE_MAX && game.pickups[k].occupied && game.pickups[k].amount == 2, "room for one: the cap, 2 stay on the floor");
    CHECK(gameplay_actor_take_pickup(&game, s, k) == 0 && a->grenades == GP_GRENADE_MAX, "a full belt takes nothing");
    a->grenade_type = GP_NO_WEAPON; a->grenades = 0;
    CHECK(gameplay_actor_take_pickup(&game, s, k) == 0 && a->grenades == 0, "a bot with no grenade type takes none");
}

/* #470 (her 2026-11-23, real DC: "the frag sticks to enemies like plasma"): weapons.bin holds ATTACH on the plasma grenade only (7 rows, potential response against units); the frag's 33 materials are reflect or
 * overpenetrate (water, leaves) and its tag names no attached detonation. A frag thrown at a unit of every kind must never end GP_PF_ATTACHED, on any tick; the plasma on an elite is the control (it does). */
static int grenade_stuck_on_unit(unsigned kind, unsigned faction, int plasma) {
    bind_weapon_tables();
    vfixture_t f = {0}; gameplay_world_t w = vworld(&f);
    gameplay_init(&game, 1, 75);
    game.player.invulnerable = 1;
    float at[3] = { 1.4f, 0, 0 };
    int h = gameplay_spawn(&game, 5, 1, 1, kind, faction, at, 0);
    game.actors[h].health = 1.0e6f; game.actors[h].cooldown = 1.0e9f;
    game.player.grenades = 2; game.player.plasma_grenades = 2; game.player.grenade_type = plasma ? 1u : 0u;
    if (!gameplay_throw_grenade(&game, eye, direction)) return -1;
    int stuck = 0;
    for (unsigned t = 0; t < 120; t++) {
        vticks(1, &w);
        for (int i = 0; i < GP_MAX_PROJECTILES; i++) stuck += game.projectiles[i].active && (game.projectiles[i].flags & GP_PF_ATTACHED) && game.projectiles[i].attached == h;
    }
    return stuck;
}
static void frag_never_attaches(void) {
    static const struct { unsigned kind, faction; const char *name; } units[] = {
        { GP_GRUNT, GP_COVENANT, "grunt" }, { GP_JACKAL, GP_COVENANT, "jackal" }, { GP_ELITE, GP_COVENANT, "elite" }, { GP_HUNTER, GP_COVENANT, "hunter" },
        { GP_MARINE, GP_HUMAN, "marine" }, { GP_CARRIER, GP_FLOOD, "carrier" }, { GP_MONITOR, GP_SENTINEL, "monitor" },
    };
    for (unsigned i = 0; i < sizeof units / sizeof units[0]; i++) {
        const int stuck = grenade_stuck_on_unit(units[i].kind, units[i].faction, 0);
        CHECK(stuck == 0, "a frag thrown at a %s never attaches (%d tick(s) attached)", units[i].name, stuck);
    }
    CHECK(grenade_stuck_on_unit(GP_ELITE, GP_COVENANT, 1) > 0, "control: the plasma grenade sticks to an elite");
}

int main(int argc, char **argv) {
    player_damage_scaled();
    bot_grenade_loot();
    vitals(); held_skull_item(); shooting_and_persistence(); multiplayer_teams(); body_vitality(); ai(); danger_movement_and_fire(); ai_dive(); bounded_work_and_snapshot(); pickups_and_grenades(); powerups(); weapons_on_ground(); seat_aim_clip();
    death_and_ping_tests(); voice_events(); disregard();
#if GP_ACTOR_CAMO
    active_camo();
#endif
    blind(); seated(); melee_fan(); perf_fidelity(); body_impact_normal();
    flood_relations(); allegiance_incidents(); allegiance_categories(); script_berserk(); flood_spawns(); flood_no_bin(); charge_rule(); flood_contact(); sentinel_volume(); sentinel_pop_test();
    if (argc > 1 && weapon_defs_load_file(argv[1]) == 0) { grenade_ai(); frag_never_attaches(); backstab(); grenade_given_back(); projectile_water(); skull_grenade(); grenade_power(); projectiles_a10(); grenade_blast_ack(); grenade_in_hand_query(); grenade_hand_release(); projectiles_bolts(); hitscan_defs(); body_impact_projectile(); impact_sounds(); ai_projectiles(); seated_passenger(); hit_contexts_a10(); combat_a10();
#if GP_ACTOR_CAMO
        active_camo_variant();
#endif
    }
    else puts("SKIP projectile tests: no a10 weapons.bin given");
    if (argc > 2 && weapon_defs_load_file(argv[2]) == 0) { projectiles_c40(); seated_gunner(); voice_scream(); headshots_c40(); flood_c40(); flood_permutation(); flood_pops(); flood_contact_strikes(); ping_vs_swing(); needle_parent_death(); }
    else puts("SKIP c40 projectile tests: no c40 weapons.bin given");
    if (argc > 3 && weapon_defs_load_file(argv[3]) == 0) { melee_ai(); dive_melee(); sword_permutation(); hunter_ping_swing(); body_test_cap(); jackal_crouch(); jackal_cower(); hunter_berserk(); }
    else puts("SKIP AI melee tests: no b30 weapons.bin given");
    printf("gameplay state %u bytes; %s\n", (unsigned)sizeof(gameplay_t), failures ? "FAILED" : "ok");
    return failures != 0;
}
