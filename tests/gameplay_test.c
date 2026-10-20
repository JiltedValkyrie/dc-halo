/* Host: gcc -std=gnu17 -O2 -ffast-math -Isrc -Ithird_party/sh4zam/include
 * tests/gameplay_test.c src/gameplay.c src/weapon.c src/collision.c -lm -o build/gameplay_test.exe
 * ./gameplay_test [assets_build/a10/weapons.bin [assets_build/c40/weapons.bin]] */
#include <stdio.h>
#include <string.h>
#define AI_FIRE_IMPLEMENTATION   /* the burst state machine is tested as a unit (fire_machine) */
#include "gameplay.h"
#include "weapon.h"
#include <math.h>

static int failures;
#define CHECK(c, ...) do { if (!(c)) { failures++; printf("FAIL: " __VA_ARGS__); puts(""); } } while (0)
static gameplay_t game;
static const float player[3] = {0, 0, 0}, enemy[3] = {3, 0, 0};
static const float eye[3] = {0, 0, .35f}, direction[3] = {1, 0, 0};
typedef struct { int blocked, traces, moves, shots, deaths, low_cover; } fixture_t;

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
    (void)id; (void)pos; (void)to;
    f->shots += kind == GP_EVENT_ACTOR_SHOT;
    f->deaths += kind == GP_EVENT_PLAYER_DEAD;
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
    gameplay_t saved = game;
    ticks(10, &w);
    gameplay_t result = game;
    game = saved;
    ticks(10, &w);
    CHECK(memcmp(&game, &result, sizeof(game)) == 0, "checkpoint copy resumes deterministic RNG/state");
}

static void pickups_and_grenades(void) {
    gameplay_init(&game, 1, 7);
    gameplay_collected_t got;
    gameplay_spawn_pickup(&game, 1, 1, GP_PICKUP_HEALTH, 50, player);
    CHECK(!gameplay_collect(&game, player, 100, &got, NULL), "full health preserves pack");
    game.player.health = 30;
    CHECK(gameplay_collect(&game, player, 100, &got, NULL) && game.player.health == 80, "health pickup works");
    {
        float wall[3] = { player[0], player[1], player[2] + 0.8f };
        gameplay_spawn_pickup(&game, 90, 1, GP_PICKUP_HEALTH, 20, wall);
        CHECK(!gameplay_collect(&game, player, 100, &got, NULL), "wall kit is not a walk-over");
        CHECK(gameplay_wall_kit(&game, player, 0, &got, NULL) && got.kind == GP_PICKUP_HEALTH, "wall kit offered");
        CHECK(gameplay_wall_kit(&game, player, 1, &got, NULL) && game.player.health == 100, "action takes the wall kit");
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

    /* players.c:4229: a grenade pickup adds one, per type, up to the matg maximum count (4) */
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
    room.carried[1] = 1; room.ammo[1] = 100;   /* weapons.c:1080: a carried kind is drained, the pickup stays */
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
static float p_cutoff;
static void p_event(void *user, unsigned kind, uint32_t id, const float pos[3], const float to[3]) {
    (void)user; (void)id; (void)pos;
    if (kind == GP_EVENT_EXPLOSION) { p_explosions++; p_cutoff = to[0]; }
}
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
    int hit = gameplay_hitscan_def(&game, def_of(WPN_PISTOL, 0), muzzle, direction, -1, &w, &shot);
    CHECK(hit == a && shot.bodies == 1 && game.actors[a].health == 975.0f && game.actors[b].health == 1000.0f, "a pistol round stops at the first grunt");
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
    float dmg_a = 1000.0f - game.actors[a].health, dmg_b = 1000.0f - game.actors[b].health, dmg_c = 1000.0f - game.actors[c].health;
    CHECK(dmg_a > 250.0f, "a rocket at the wall hurts a hunter beside it (%f)", dmg_a);
    CHECK(dmg_b > 80.0f && dmg_b < dmg_a, "less farther off (%f)", dmg_b);
    CHECK(dmg_c == 0.0f, "nothing at 2.5 wu (%f)", dmg_c);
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
    p_explosions = 0;
    pticks(60, &ow);
    CHECK(p_explosions >= 1 && fabsf(p_cutoff - 1.0f) < 1e-4f, "the super combine explosion has the needle's 1.0 wu radius (%d, %f)", p_explosions, p_cutoff);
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

/* ---- M4: the hit context, death and ping record, dying duration, animator state (docs/WEAPON_AUDIT.md M4) ---- */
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
    /* the side of the same +x shot for four facings (units.c:6593: signed angle of the direction to the forward) */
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
          "no 2D direction: the angle stays 0, BACK (units.c:7115)");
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
    CHECK(a->death_side == GP_SIDE_BACK, "damage without a direction is BACK in OpenCE (angle 0, units.c:7115)");
    CHECK(a->death_hard == 1, "the accumulated damage (clamped 1.0) is over the 0.7 hard death threshold");
    /* the wrapper is exactly the NULL-context call */
    gameplay_t one, two;
    death_actor(GP_ELITE, &f); gameplay_damage_actor(&game, 0, 90, NULL); one = game;
    death_actor(GP_ELITE, &f); gameplay_damage_actor_ex(&game, 0, 90, NULL, NULL); two = game;
    CHECK(memcmp(&one, &two, sizeof(one)) == 0, "gameplay_damage_actor == _ex(NULL)");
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
    /* units.c:6582 force_hard_ping applies after the killed branch: a lethal hit that depletes the shield (UNIT_DAMAGE_AFTERMATH_ANIMATION_FLAGS_MASK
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
    CHECK(gameplay_actor_dying(&game.actors[0]) && gameplay_danger_near_player(&game), "a dying unit is danger (units.c:2322)");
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
    gameplay_t snapshot = game;
    gameplay_damage_actor(&game, s, 9999, &w);
    game = snapshot;
    CHECK(game.actors[s].state != GP_DEAD && game.actors[s].anim.base.anim == 7 && game.actors[s].anim.base.t == 3.5f
          && game.actors[s].anim.overlay.anim == 9 && game.actors[s].anim.blend.count == 6, "a checkpoint copy keeps the animator and the pre-kill state");
    CHECK(memcmp(&snapshot, &game, sizeof(game)) == 0, "the copy is bitwise the same");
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
    /* hitscan definition (a pistol round): the ray, the player, the height band of the grunt (0.38 tall: 0.15 is the gut, 0.33 the head) */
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
    float high[3] = { 0, 0, 0.33f };
    gameplay_hitscan_def(&game, def_of(WPN_PISTOL, 0), high, direction, -1, &pw, NULL);
    CHECK(game.actors[g1].death_part == GP_PART_HEAD, "a round at 0.33 of a 0.38 grunt is a head hit (%u)", game.actors[g1].death_part);
    /* projectile impact (collide): the plasma rifle bolt's velocity is the direction */
    gameplay_init(&game, 1, 53);
    game.player.invulnerable = 1;
    g1 = gameplay_spawn(&game, 1, 1, 1, GP_GRUNT, GP_COVENANT, feet, 0);
    game.actors[g1].cooldown = 1000; game.actors[g1].health = 1;
    float chest[3] = { 0, 0, 0.25f };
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

/* ---- the voice events src/aivox.c feeds on: GP_EVENT_ACTOR_HURT / SIGHTED / SCREAM (docs/AUDIO.md, Vocals) ---- */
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
    /* falling and scripted damage: not scaled by the enemy-damage row nor by the friend vitality row (damage.c:836, :1186) */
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
        /* an elite's AR-style bullet on a marine: scaled by the enemy-damage row like a shot at the player (damage.c:1510 tests the attacker) */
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
        /* a grunt hit by an elite (friendly fire): the enemy-damage row is multiplied in and divided out again (damage.c:1203-1209) */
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

/* ---- headshots (damage.c:1229-1252) ---- */
static int head_kill(unsigned weapon_kind, int variant, float z_fraction, float yaw, int *flagged, float *health) {
    pfixture_t pf = {0};
    gameplay_world_t pw = pworld(&pf);
    gameplay_init(&game, 1, 77);
    game.player.invulnerable = 1;
    float where[3] = {3, 0, 0};
    int a = spawn_variant(variant, 1, GP_COVENANT, where, yaw);
    gameplay_actor_t *act = &game.actors[a];
    float muzzle[3] = {0, 0, act->height * z_fraction};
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
    float muzzle[3] = {0, 0, game.actors[e].height * (elite_head + 0.04f)}, dir[3] = {1, 0, 0};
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
    float mmuzzle[3] = {0, 0, game.actors[m].height * (marine_head + 0.04f)};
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

/* ---- shield stun and recharge (damage.c:1003, :2080-2126), per difficulty ---- */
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
        /* a hit on the empty shield restarts the delay (damage.c:1003 shield_vitality == 0) */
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
    in.rows.rate_of_fire = 1.0f;
    /* the weapon's own limit */
    in.min_interval = 9;
    memset(&f, 0, sizeof(f)); n = 0;
    for (int t = 0; t < 80; t++) if (ai_fire_step(&f, &in, &rng, lof_cb, &lof, aim)) pulls[n++] = t;
    CHECK(n >= 3 && pulls[2] - pulls[1] == 9, "a slower weapon limits the pull rate");
    in.min_interval = 0;
    /* a rate of 0: every tick (the weapon limits it) */
    p.rate_of_fire = 0.0f;
    memset(&f, 0, sizeof(f)); n = 0;
    for (int t = 0; t < 40; t++) if (ai_fire_step(&f, &in, &rng, lof_cb, &lof, aim)) pulls[n++] = t;
    CHECK(n >= 5 && pulls[2] - pulls[1] == 1, "rate 0: every tick");
    p.rate_of_fire = 5.0f;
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
    CHECK(lm.damage > nm.damage * 4.0 && nm.damage > em.damage * 3.5, "damage per second: Legendary > 4 x Normal > 14 x Easy (%.1f %.1f %.1f)", lm.damage, nm.damage, em.damage);
    /* the digest's complaint: Normal must not hurt like Legendary. The elite minor's bolt costs the shield 13 on Normal and 23.4 on Legendary
     * and fires 2.6 / 5.0 times a second: its shield-phase dps ratio is the product of the three */
    CHECK(nm.damage / lm.damage < 0.25, "Normal != Legendary: dps ratio %.2f", nm.damage / lm.damage);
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
    gameplay_t saved = game;
    mc_shots = mc_hurts = 0;
    for (int t = 0; t < 240; t++) pticks(1, &w);
    gameplay_t first = game;
    int shots_first = mc_shots, hurts_first = mc_hurts;
    game = saved;
    mc_shots = mc_hurts = 0;
    for (int t = 0; t < 240; t++) pticks(1, &w);
    CHECK(memcmp(&game, &first, sizeof(game)) == 0, "a fight in progress (bursts, bolts, shields) resumes bit for bit from a checkpoint copy");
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

static void combat_a10(void) {
    player_velocity();
    combat_rows_and_pools();
    player_hit_table();
    ally_and_friendly_hits();
    headshots();
    recharge_rules();
    fire_machine();
    hit_rates();
    ally_rows();
    fight_determinism();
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
    game.actors[grunt].ai_flags &= (uint8_t)~GP_AI_IGNORED;
    ticks(60, &w);
    CHECK(game.actors[marine].target == grunt, "ai_disregard false: it is a target again: %d", game.actors[marine].target);
}

/* vehicles spec P-B5: a unit in a vehicle seat (GP_AI_SEATED) is held where the seat is: it neither walks nor fires (docs/plans/vehicles/SPEC.md D8), but it can be hit */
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
}

/* ---- the player's melee fan (units.c:8996): gameplay_melee ---- */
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
static void melee_fan(void) {
    wpn_melee_t m = pistol_melee();
    const float near_hunter[3] = {0.6f, 0, 0}, far_hunter[3] = {1.6f, 0, 0};
    int actor = -2;
    float standing = melee_loss(GP_HUNTER, GP_COVENANT, near_hunter, 0.0f, &m, NULL, &actor);
    CHECK(actor >= 0 && standing > 0.0f, "a standing blow strikes the hunter in reach (loss %f)", standing);
    float running = melee_loss(GP_HUNTER, GP_COVENANT, near_hunter, 1.0f, &m, NULL, &actor);
    float airborne = melee_loss(GP_HUNTER, GP_COVENANT, near_hunter, 1.5f, &m, NULL, &actor);
    CHECK(standing / running > 0.6f && standing / running < 0.85f, "damage.c:1471 scale 0 is the lower bound 40, scale 1 is 50..60 (%f vs %f)", standing, running);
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
    /* the nearest of two actors, a biped over a farther one (units.c:9099-9110) */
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
static int pvs_deny, sight_calls;
static float sight_cb(void *user, const float a[3], const float b[3]) { (void)user; (void)a; (void)b; sight_calls++; return 1.0f; }
static int pvs_cb(void *user, int a, int b) { (void)user; (void)a; (void)b; return !pvs_deny; }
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

    /* 6.7 [D]: a 0.2 s frame runs 2 ticks (GP_MAX_STEPS) and drops the rest */
    gameplay_init(&game, 1, 3);
    unsigned tick = game.tick, dropped = game.dropped_ticks;
    gameplay_update(&game, 0.2f, player, NULL);
    CHECK(game.tick == tick + 2 && game.dropped_ticks == dropped + 1, "catch-up cap: %u ticks, %u dropped", game.tick - tick, game.dropped_ticks - dropped);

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
    pvs_deny = 0;
    /* NULL coarse_vis: never dormant (the other tests run that way) */
    gameplay_init(&game, 1, 4);
    crew = gameplay_spawn(&game, 1, 1, 1, GP_CREW, GP_HUMAN, start, 0);
    fixture_t g4 = {0}; gameplay_world_t w4 = world(&g4);
    ticks(300, &w4);
    CHECK(!game.actors[crew].dormant && !game.actors[crew].dormant_desire, "no PVS gate: never dormant");
}

int main(int argc, char **argv) {
    vitals(); shooting_and_persistence(); body_vitality(); ai(); bounded_work_and_snapshot(); pickups_and_grenades(); weapons_on_ground();
    death_and_ping_tests(); voice_events(); disregard(); seated(); melee_fan(); perf_fidelity();
    if (argc > 1 && weapon_defs_load_file(argv[1]) == 0) { projectiles_a10(); projectiles_bolts(); hitscan_defs(); ai_projectiles(); hit_contexts_a10(); combat_a10(); }
    else puts("SKIP projectile tests: no a10 weapons.bin given");
    if (argc > 2 && weapon_defs_load_file(argv[2]) == 0) { projectiles_c40(); voice_scream(); headshots_c40(); }
    else puts("SKIP c40 projectile tests: no c40 weapons.bin given");
    printf("gameplay state %u bytes; %s\n", (unsigned)sizeof(gameplay_t), failures ? "FAILED" : "ok");
    return failures != 0;
}
