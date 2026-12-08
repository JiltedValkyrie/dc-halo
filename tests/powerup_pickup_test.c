/* Host test: the world pickups of over shield, active camo, health and frag grenades (gameplay.c gameplay_collect_inventory, the contact path).
 *   gcc -std=gnu17 -O2 -ffast-math -Isrc -Ithird_party/SH4DER-PVR/third_party/sh4zam/include tests/powerup_pickup_test.c src/gameplay.c src/weapon.c src/collision.c -lm -o build/powerup_pickup_test.exe
 * OpenCE: players.c:4595 player_examine_nearby_objects hands over a health / shield / camo powerup whose bounding sphere touches the unit's (objects.c:2378),
 * with no sight test and no button: the cyborg's 0.45 about the pelvis plus the object's radius (health 0.17, over shield 0.10; a10 tags). Our stand-in
 * centre is the pill's middle (gameplay_collect_inventory). This pins the contact: a pickup inside the reach is taken once and consumed, one outside is not. */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "collision.h"
#include "gameplay.h"

static int failures;
#define CHECK(c, ...) do { if (!(c)) { failures++; printf("FAIL: " __VA_ARGS__); puts(""); } } while (0)

static float no_trace(void *u, const float a[3], const float b[3], float r) { (void)u; (void)a; (void)b; (void)r; return 1.0f; }
static int no_move(void *u, float p[3], const float d[3]) { (void)u; (void)p; (void)d; return 0; }
static void no_event(void *u, unsigned kind, uint32_t id, const float *a, const float *b) { (void)u; (void)kind; (void)id; (void)a; (void)b; }

static gameplay_t game;
static gameplay_world_t world_of(void) {
    gameplay_world_t w = { no_trace, no_move, no_event, NULL, NULL, NULL, NULL, NULL };
    return w;
}

/* The centre the contact test measures from: the feet plus the pill's middle (gameplay_collect_inventory). */
static void centre_of(const float feet[3], float c[3]) {
    c[0] = feet[0]; c[1] = feet[1]; c[2] = feet[2] + COLL_RADIUS + 0.5f * COLL_HEAD;
}

/* A pickup placed `dist` from the centre along +x (so the sphere test is the only test). */
static void place(const float feet[3], float dist, float out[3]) {
    float c[3];
    centre_of(feet, c);
    out[0] = c[0] + dist; out[1] = c[1]; out[2] = c[2];
}

static void reset(void) {
    memset(&game, 0, sizeof game);
    gameplay_init(&game, 1, 33);
    game.player.health = game.player.shield = 100.0f;
    game.player.grenades = game.player.plasma_grenades = 0;
    game.player.camo_ticks = 0;
    game.player.over_charging = 0;
    game.player.shield_stun = 0;
}

int main(void) {
    const float feet[3] = { 0.0f, 0.0f, 0.0f };
    const gameplay_world_t w = world_of();
    gameplay_collected_t got;
    gameplay_inventory_room_t room;
    memset(&room, 0, sizeof room);
    float near[3], far[3];

    /* over shield: taken inside the reach (0.45 + 0.10), consumed, the state the pickup sets */
    reset();
    place(feet, 0.30f, near);
    CHECK(gameplay_spawn_pickup(&game, 0x51u, 0, GP_PICKUP_SHIELD, 1, near) >= 0, "shield spawns");
    game.player.shield = 50.0f;   /* under 100: the pickup is wanted */
    CHECK(gameplay_collect_inventory(&game, feet, &room, &got, &w) && got.kind == GP_PICKUP_SHIELD, "over shield inside the reach is taken");
    CHECK(game.player.over_charging == 1, "over shield sets over charging");
    CHECK(!game.pickups[0].occupied, "over shield is consumed");
    CHECK(!gameplay_collect_inventory(&game, feet, &room, &got, &w), "a consumed over shield is not taken twice");

    /* over shield: a far one is not taken */
    reset();
    place(feet, 1.0f, far);
    gameplay_spawn_pickup(&game, 0x52u, 0, GP_PICKUP_SHIELD, 1, far);
    CHECK(!gameplay_collect_inventory(&game, feet, &room, &got, &w), "a shield outside the reach is not taken");
    CHECK(game.pickups[0].occupied, "a shield outside the reach stays on the floor");

    /* over shield at full shield: the pickup's own gate (shield above 100 refuses) is the only refusal */
    reset();
    place(feet, 0.30f, near);
    gameplay_spawn_pickup(&game, 0x53u, 0, GP_PICKUP_SHIELD, 1, near);
    game.player.shield = 150.0f;   /* over-charged already: refused by the pickup's gate, not by the reach */
    CHECK(!gameplay_collect_inventory(&game, feet, &room, &got, &w), "an over shield above full shield is refused");

    /* active camo: taken inside the reach, camo_ticks set, consumed */
    reset();
    place(feet, 0.30f, near);
    CHECK(gameplay_spawn_pickup(&game, 0x54u, 0, GP_PICKUP_CAMO, 1, near) >= 0, "camo spawns");
    CHECK(gameplay_collect_inventory(&game, feet, &room, &got, &w) && got.kind == GP_PICKUP_CAMO, "camo inside the reach is taken");
    CHECK(game.player.camo_ticks == GP_CAMO_TICKS, "camo sets the camo timer (%u)", (unsigned)game.player.camo_ticks);
    CHECK(!game.pickups[0].occupied, "camo is consumed");

    /* camo: far is not taken */
    reset();
    place(feet, 1.0f, far);
    gameplay_spawn_pickup(&game, 0x55u, 0, GP_PICKUP_CAMO, 1, far);
    CHECK(!gameplay_collect_inventory(&game, feet, &room, &got, &w) && game.player.camo_ticks == 0, "camo outside the reach is not taken");

    /* health: taken inside the reach while under full health */
    reset();
    place(feet, 0.30f, near);
    game.player.health = 40.0f;
    gameplay_spawn_pickup(&game, 0x56u, 0, GP_PICKUP_HEALTH, 50, near);
    CHECK(gameplay_collect_inventory(&game, feet, &room, &got, &w) && got.kind == GP_PICKUP_HEALTH && game.player.health == 90.0f,
          "health inside the reach is taken (40 -> 90)");

    /* frag grenade: a line-of-sight pickup, taken inside 0.55 wu */
    reset();
    place(feet, 0.30f, near);
    gameplay_spawn_pickup(&game, 0x57u, 0, GP_PICKUP_GRENADE, 1, near);
    CHECK(gameplay_collect_inventory(&game, feet, &room, &got, &w) && game.player.grenades == 1, "frag grenade inside 0.55 wu is taken");

    /* the camo fade of the first person gun (level.c draw_viewmodel): 1 with no camo, the minimum at the pickup, back to 1 as it runs out */
    CHECK(gameplay_camo_view_alpha(0, 0.15f) == 1.0f, "no camo: the gun is drawn whole (alpha 1)");
    CHECK(fabsf(gameplay_camo_view_alpha(GP_CAMO_TICKS, 0.15f) - 0.15f) < 1e-6f, "at the pickup the gun is at the minimum");
    CHECK(fabsf(gameplay_camo_view_alpha(GP_CAMO_TICKS / 2, 0.15f) - 0.575f) < 1e-3f, "halfway the gun is halfway back");
    CHECK(gameplay_camo_view_alpha(GP_CAMO_TICKS * 3, 0.15f) < 0.15001f, "a timer past the full value is clamped to the minimum");

    if (failures) {
        printf("powerup_pickup_test: %d FAILED\n", failures);
        return 1;
    }
    printf("powerup_pickup_test: ok\n");
    return 0;
}
