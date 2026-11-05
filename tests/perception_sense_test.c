/* Host: gcc -std=gnu17 -O2 -Isrc -Ithird_party/sh4zam/include -Dmemalign(a,n)=malloc(n) tests/perception_sense_test.c src/gameplay.c src/weapon.c src/collision.c -lm
 * Enemy perception stage 1 in gameplay.c sense() (src/perception.h, docs/archive/feature/PERCEPTION.md): flag OFF the flat 18 wu all round (byte for byte as before: the same actor, the same player, the
 * same ticks give the same target and sighting timer); flag ON the actor tag's distances, cone and knowledge factor. The weapons.bin v14 rows are injected (gameplay_set_perception_rows). */
#include <stdio.h>
#include <string.h>
#define AI_FIRE_IMPLEMENTATION
#include "gameplay.h"
#include "weapon.h"

static int failures;
#define CHECK(c, ...) do { if (!(c)) { failures++; printf("FAIL: " __VA_ARGS__); puts(""); } } while (0)
static gameplay_t game;
typedef struct { int traces; } fixture_t;
static float world_trace(void *user, const float from[3], const float to[3], float radius) { (void)from; (void)to; (void)radius; ((fixture_t *)user)->traces++; return 1.0f; }
static int world_move(void *user, float pos[3], const float delta[3]) { (void)user; for (int k = 0; k < 3; k++) pos[k] += delta[k]; return 0; }
static void event(void *user, unsigned kind, uint32_t id, const float pos[3], const float to[3]) { (void)user; (void)kind; (void)id; (void)pos; (void)to; }
static gameplay_world_t world(fixture_t *f) { gameplay_world_t w = {world_trace, world_move, event, f, NULL, NULL, NULL, NULL}; return w; }

static wpn_percep_t grunt_row(void) {
    wpn_percep_t p;
    memset(&p, 0, sizeof(p));
    p.max_vision = 40.0f; p.central_angle = 0.873f; p.max_angle = 1.222f; p.peripheral_angle = 2.094f; p.peripheral_distance = 6.0f;
    p.time_combat = 0.6f; p.time_guard = 1.4f; p.time_non_combat = 2.0f;
    return p;
}

/* One elite at `at` facing `yaw`, the player at the origin; 40 ticks (every actor is visited every GP_MAX_ACTORS / 4 ticks). Returns the actor's target (-1 the player, -2 none). */
static int target_after_ticks(const float at[3], float yaw, int perception, const wpn_percep_t *row, int ticks) {
    gameplay_init(&game, 1, 1);
    gameplay_set_perception(perception);
    gameplay_set_perception_rows(row, row ? 1 : 0);
    int a = gameplay_spawn(&game, 1, 0, 400, GP_ELITE, GP_COVENANT, at, yaw);
    CHECK(a >= 0, "spawn");
    const float player[3] = { 0, 0, 0 };
    fixture_t f = {0};
    gameplay_world_t w = world(&f);
    for (int i = 0; i < ticks; i++) gameplay_update(&game, GP_STEP, player, &w);
    return game.actors[a].target;
}
static int target_after(const float at[3], float yaw, int perception, const wpn_percep_t *row) { return target_after_ticks(at, yaw, perception, row, 40); }

int main(void) {
    const wpn_percep_t row = grunt_row();
    const float near_ahead[3] = { 10, 0, 0 }, far_ahead[3] = { 30, 0, 0 }, close[3] = { 3, 0, 0 };
    const float facing_player = 3.14159265f, facing_away = 0.0f;
    /* flag OFF: the flat 18 wu, all round, whatever the row says (the replay of today's behaviour) */
    CHECK(target_after(near_ahead, facing_player, 0, &row) == -1, "off: 10 wu, facing the player");
    CHECK(target_after(near_ahead, facing_away, 0, &row) == -1, "off: 10 wu behind its back is still seen (no cone)");
    CHECK(target_after(far_ahead, facing_player, 0, &row) == -2, "off: 30 wu is out of the flat 18 wu");
    CHECK(target_after(near_ahead, facing_player, 0, NULL) == -1, "off, no rows");
    /* flag ON, no row for the variant: the flat sensing as well */
    CHECK(target_after(near_ahead, facing_away, 1, NULL) == -1, "on without a row: flat sensing");
    /* flag ON with the grunt row: an idle actor looks 16 wu (0.4 x 40) inside its cone. A full sighting of an idle actor runs on its non combat time (2 s: global_acknowledgement_speeds
     * [noncombat][full] = noncombat, actor_perception.c:1105); each visit stands for GP_MAX_ACTORS / GP_SENSE_BUDGET ticks, so 2 s need 64 ticks of unbroken sight. */
    CHECK(target_after_ticks(near_ahead, facing_player, 1, &row, 40) == -2, "on: 10 wu ahead of an idle actor is not acknowledged after 1.3 s");
    CHECK(target_after_ticks(near_ahead, facing_player, 1, &row, 120) == -1, "on: it is after the non combat time");
    CHECK(target_after(near_ahead, facing_away, 1, &row) == -2, "on: the player behind it is not seen");
    CHECK(target_after_ticks(far_ahead, facing_player, 1, &row, 120) == -2, "on: 30 wu is beyond an idle actor's 16 wu");
    CHECK(target_after_ticks(close, facing_away, 1, &row, 120) == -2, "on: even 3 wu behind its back (past the peripheral angle) is not seen");
    /* unmistakable (inside 6 wu): [noncombat][unmistakable] = the combat time (0.6 s, 24 ticks of visits) where a full sighting needs 2 s */
    const float four[3] = { 4, 0, 0 };
    CHECK(target_after_ticks(four, facing_player, 1, &row, 40) == -1, "on: 4 wu ahead (unmistakable) is acknowledged after 1.3 s");
    /* a PARTIAL sighting of an idle actor (full 11.2, partial 16): [noncombat][partial] = never, however long */
    const float partial[3] = { 14, 0, 0 };
    CHECK(target_after_ticks(partial, facing_player, 1, &row, 300) == -2, "on: a partial sighting of an idle actor never acknowledges");
    wpn_percep_t marine = row;
    marine.time_non_combat = 0.0f;
    CHECK(target_after_ticks(near_ahead, facing_player, 1, &marine, 40) == -1, "on: a non combat time of 0 acknowledges a full sighting at once");
    CHECK(target_after_ticks(partial, facing_player, 1, &marine, 300) == -2, "on: ... but never a partial one");
    /* a wider reach: a sentry that looks 100 wu: idle 0.4 x 100 = 40, full 28: 20 wu ahead is a full sighting, 35 wu a partial one */
    wpn_percep_t far_eyes = row;
    far_eyes.max_vision = 100.0f;
    const float twenty[3] = { 20, 0, 0 }, thirty_five[3] = { 35, 0, 0 };
    CHECK(target_after_ticks(twenty, facing_player, 1, &far_eyes, 120) == -1, "on: a 100 wu look sees 20 wu ahead after its time");
    CHECK(target_after_ticks(thirty_five, facing_player, 1, &far_eyes, 300) == -2, "on: 35 wu ahead is only partial for an idle actor: never");
    /* a slot reused by a new actor starts its awareness again (1.3 s on the first actor, then 1.3 s on the second must not add up to the 2 s) */
    {
        gameplay_init(&game, 1, 1);
        gameplay_set_perception(1);
        gameplay_set_perception_rows(&row, 1);
        const float player[3] = { 0, 0, 0 };
        fixture_t f = {0};
        gameplay_world_t w = world(&f);
        int first = gameplay_spawn(&game, 1, 0, 400, GP_ELITE, GP_COVENANT, near_ahead, facing_player);
        for (int i = 0; i < 40; i++) gameplay_update(&game, GP_STEP, player, &w);
        CHECK(game.actors[first].target == -2, "reuse: the first actor has not acknowledged yet");
        gameplay_suspend_actor(&game, first);
        int second = gameplay_spawn(&game, 2, 0, 400, GP_ELITE, GP_COVENANT, near_ahead, facing_player);
        CHECK(second == first, "reuse: the new actor takes the freed slot");
        for (int i = 0; i < 40; i++) gameplay_update(&game, GP_STEP, player, &w);
        CHECK(game.actors[second].target == -2, "reuse: the new actor does not inherit the old awareness");
        for (int i = 0; i < 80; i++) gameplay_update(&game, GP_STEP, player, &w);
        CHECK(game.actors[second].target == -1, "reuse: it acknowledges after its own awareness time");
    }
    /* stage 2b: the target it fights is a sphere. Acknowledged ahead, then turned away (the player 10 wu behind its back): it keeps the player; a fresh actor facing away does not get him */
    {
        gameplay_init(&game, 1, 1);
        gameplay_set_perception(1);
        gameplay_set_perception_rows(&row, 1);
        const float player[3] = { 0, 0, 0 };
        fixture_t f = {0};
        gameplay_world_t w = world(&f);
        int a = gameplay_spawn(&game, 1, 0, 400, GP_ELITE, GP_COVENANT, near_ahead, facing_player);
        for (int i = 0; i < 120; i++) gameplay_update(&game, GP_STEP, player, &w);
        CHECK(game.actors[a].target == -1, "sphere: acknowledged ahead");
        for (int i = 0; i < 60; i++) { game.actors[a].yaw = facing_away; gameplay_update(&game, GP_STEP, player, &w); }
        CHECK(game.actors[a].target == -1 && game.actors[a].last_seen > 0.0f, "sphere: it keeps the player it fights with its back turned");
    }
    printf("perception_sense: %s\n", failures ? "FAILED" : "ok");
    return failures != 0;
}
