/* Host: gcc -std=gnu17 -O2 -ffast-math -Isrc -Ithird_party/sh4zam/include
 * tests/gameplay_test.c src/gameplay.c -lm -o build/gameplay_test.exe */
#include <stdio.h>
#include <string.h>
#include "gameplay.h"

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
    gameplay_world_t w = {world_trace, world_move, event, f};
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
    CHECK(game.tick - tick == 4 && game.dropped_ticks == 1, "loading stall catchup capped");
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
    gameplay_spawn_pickup(&game, 2, 1, GP_PICKUP_AMMO, 30, player);
    CHECK(gameplay_collect(&game, player, 12, &got, NULL) && got.amount == 12, "partial ammo pickup");
    gameplay_clear_actors(&game);
    CHECK(gameplay_spawn_pickup(&game, 1, 1, GP_PICKUP_HEALTH, 50, player) == GP_SPAWN_DEAD, "consumed pickup stays gone");
    int pickup = gameplay_spawn_pickup(&game, 2, 1, GP_PICKUP_AMMO, 30, player);
    CHECK(pickup >= 0 && game.pickups[pickup].amount == 18, "remaining ammo persists");
    fixture_t f = {.blocked = 1}; gameplay_world_t w = world(&f);
    CHECK(!gameplay_collect(&game, player, 100, &got, &w), "cannot collect through wall");

    gameplay_clear_actors(&game);
    gameplay_inventory_room_t room = {{0, 7}, {0, 7}};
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

    gameplay_clear_actors(&game);
    int actor = gameplay_spawn(&game, 1, 1, 1, GP_GRUNT, GP_COVENANT, enemy, 0);
    game.actors[actor].cooldown = 100;
    game.player.grenades = 1;
    CHECK(gameplay_throw_grenade(&game, eye, direction) && !game.player.grenades, "grenade consumes inventory");
    CHECK(!gameplay_throw_grenade(&game, eye, direction), "empty inventory cannot throw");
    gameplay_grenade_t *p = &game.grenades[0];
    memcpy(p->pos, enemy, sizeof(p->pos)); p->pos[2] += .2f; p->fuse = .01f;
    ticks(1, &w);
    CHECK(game.actors[actor].health == 45, "wall blocks explosion");
    game.player.grenades = 1; gameplay_throw_grenade(&game, eye, direction);
    memcpy(p->pos, enemy, sizeof(p->pos)); p->pos[2] += .2f; p->fuse = .01f;
    f.blocked = 0; ticks(1, &w);
    CHECK(game.actors[actor].state == GP_DEAD, "grenade damages actor");
    CHECK(gameplay_take_events(&game) & GP_EVENT_EXPLOSION, "explosion event");
}

int main(void) {
    vitals(); shooting_and_persistence(); body_vitality(); ai(); bounded_work_and_snapshot(); pickups_and_grenades();
    printf("gameplay state %u bytes; %s\n", (unsigned)sizeof(gameplay_t), failures ? "FAILED" : "ok");
    return failures != 0;
}
