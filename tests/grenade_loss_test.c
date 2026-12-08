/* Host: the GRENADE LOST diagnostics (gameplay.c grenade_trail_push / gameplay_last_grenade_loss).
 *   gcc -std=gnu17 -O2 -Isrc -Ithird_party/SH4DER-PVR/third_party/sh4zam/include "-Dmemalign(a,n)=malloc(n)" tests/grenade_loss_test.c src/gameplay.c src/weapon.c src/collision.c -lm
 *   ./grenade_loss_test assets_build/a10/weapons.bin
 * A frag grenade thrown into an empty world (every trace misses) falls without end: the safety net gives it back and the trail names its last eight ticks, oldest first. With a floor
 * under it the net never fires and the grenade goes off on its fuse. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "gameplay.h"
#include "weapon.h"

static int failures;
#define CHECK(c, ...) do { if (!(c)) { failures++; printf("FAIL: " __VA_ARGS__); puts(""); } } while (0)
static gameplay_t game;
typedef struct { int floor, returned, exploded; gameplay_grenade_loss_t loss; } fx_t;

static float trace_n(void *user, const float a[3], const float b[3], float radius, float n[3]) {
    fx_t *f = user; (void)radius;
    if (f->floor && a[2] > 0.0f && b[2] <= 0.0f) { n[0] = n[1] = 0; n[2] = 1; return a[2] / (a[2] - b[2]); }
    return 1.0f;
}
static float trace(void *user, const float a[3], const float b[3], float radius) { float n[3]; return trace_n(user, a, b, radius, n); }
static int move(void *user, float pos[3], const float delta[3]) { (void)user; for (int k = 0; k < 3; k++) pos[k] += delta[k]; pos[2] = pos[2] < 0.0f ? 0.0f : pos[2]; return 0; }   /* a flat floor at z 0 under the units */
static void event(void *user, unsigned kind, uint32_t id, const float pos[3], const float to[3]) {
    fx_t *f = user; (void)id; (void)pos; (void)to;
    if (kind == GP_EVENT_GRENADE_RETURNED) { f->returned++; f->loss = *gameplay_last_grenade_loss(); }
    if (kind == GP_EVENT_EXPLOSION) f->exploded++;
}

static void run(fx_t *f) {
    gameplay_world_t w = { trace, move, event, f, trace_n, NULL, NULL, NULL };
    const float eye[3] = { 0, 0, 5.0f }, dir[3] = { 1, 0, 0 }, feet[3] = { 0, 0, 0 };
    gameplay_init(&game, 1, 5);
    game.player.grenades = 2; game.player.grenade_type = 0;
    CHECK(gameplay_throw_grenade(&game, eye, dir) == 1, "the grenade is thrown");
    for (int t = 0; t < 400; t++) gameplay_update(&game, GP_STEP, feet, &w);
}

int main(int argc, char **argv) {
    if (argc < 2 || weapon_defs_load_file(argv[1])) { puts("SKIP grenade_loss_test: no weapons.bin given"); return 0; }
    const wpn_projectile_def_t *defs; const wpn_response_t *resp; unsigned nd, nr;
    weapon_projectile_tables(&defs, &nd, &resp, &nr);
    gameplay_set_projectile_defs(defs, nd, resp, nr);
    gameplay_set_grenade_defs(weapon_grenade(0)->projectile_def, weapon_grenade(1)->projectile_def);
    fx_t f = {0};
    run(&f);
    CHECK(f.returned == 1, "a grenade in the void is given back once (%d)", f.returned);
    CHECK(game.player.grenades == 2, "and the player has it again (%u)", (unsigned)game.player.grenades);
    const gameplay_grenade_loss_t *l = &f.loss;
    CHECK(l->count == GP_GRENADE_TRAIL, "the trail holds %d ticks (%u)", GP_GRENADE_TRAIL, (unsigned)l->count);
    CHECK(l->type == 0 && l->tick > 0, "the type and the tick are recorded");
    for (unsigned i = 1; i < l->count; i++) CHECK(l->s[i].pos[2] < l->s[i - 1].pos[2], "oldest first: the grenade falls (sample %u)", i);
    CHECK(l->count && l->s[l->count - 1].vel[2] < -0.15f, "the last sample falls faster than the net's limit (%f)", l->count ? l->s[l->count - 1].vel[2] : 0.0f);
    CHECK(l->count && l->s[0].hit_kind == 0 && l->s[l->count - 1].hit_kind == 0, "nothing was met in the void");
    memset(&f, 0, sizeof(f));
    f.floor = 1;
    run(&f);
    CHECK(f.returned == 0, "with a floor the net never fires (%d)", f.returned);
    CHECK(f.exploded >= 1, "and the grenade goes off (%d)", f.exploded);
    /* grenades near bodies (the head-volume change, 9962f23): at a unit's feet, over its head, rolling past it, beside a marine. The grenade must go off on its fuse or stay in the world:
     * never vanish, never be given back. Frag and plasma; grunt, jackal, elite, marine 2 wu away, the throw line 0 or 0.1 wu to either side of the unit's axis. */
    static const unsigned kinds[4] = { GP_GRUNT, GP_JACKAL, GP_ELITE, GP_MARINE };
    static const float aim_z[5] = { 0.0f, 0.2f, 0.45f, 0.62f, 0.8f };   /* the throw's aim height: feet, gut, head, over the head */
    for (int type = 0; type < 2; type++)
        for (int k = 0; k < 4; k++)
            for (int aim = 0; aim < 5; aim++)
                for (int side = 0; side < 3; side++) {
                    memset(&f, 0, sizeof(f));
                    f.floor = 1;
                    gameplay_world_t w = { trace, move, event, &f, trace_n, NULL, NULL, NULL };
                    const float feet[3] = { 0, 0, 0 };
                    const float where[3] = { 2.0f, (float)(side - 1) * 0.1f, 0.0f };
                    const float eye[3] = { 0, 0, 0.62f };
                    gameplay_init(&game, 1, 9);
                    game.player.grenades = 2; game.player.plasma_grenades = 2; game.player.grenade_type = (uint8_t)type;
                    gameplay_spawn(&game, 1, 1, 1, (uint8_t)kinds[k], k == 3 ? GP_HUMAN : GP_COVENANT, where, 3.14159265f);
                    game.actors[0].cooldown = 1.0e9f;
                    const float d[3] = { where[0] - eye[0], where[1] - eye[1], aim_z[aim] - eye[2] };
                    CHECK(gameplay_throw_grenade(&game, eye, d) == 1, "thrown");
                    int active_end = 0;
                    for (int t = 0; t < 300; t++) gameplay_update(&game, GP_STEP, feet, &w);
                    for (int i = 0; i < GP_MAX_PROJECTILES; i++) active_end += game.projectiles[i].active;
                    CHECK(f.returned == 0 && (f.exploded >= 1 || active_end >= 1), "type %d kind %u aim %d side %d: the grenade vanished (returned %d exploded %d active %d)", type, kinds[k], aim, side, f.returned, f.exploded, active_end);
                }
    printf("grenade_loss_test: %s\n", failures ? "FAILED" : "ok");
    return failures != 0;
}
