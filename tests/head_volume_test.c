/* Host: the shot volume of every biped kind against its own collision model (Halo: DCE, gameplay.c "The shot volume").
 *   gcc -std=gnu17 -O2 -Isrc -Ithird_party/SH4DER-PVR/third_party/sh4zam/include tests/head_volume_test.c src/gameplay.c src/weapon.c src/collision.c -lm
 *   ./head_volume_test assets_build/a10/weapons.bin [assets_build/c40/weapons.bin [assets_build/b30/weapons.bin]]
 * OpenCE tests a shot against the unit's collision model, which stands as tall as the drawn model (`top`), and reads the struck material from the model's z.
 * weapons.bin's height bands are fractions of the biped tag's standing collision height. A pistol shot at the visible head must hit, read the head band and kill
 * (the pistol's damage can cause headshots, damage.c:1238-1268); a shot well above the model must not. The numbers below are tag facts
 * (tools/assets/probe_head_volumes.py prints them, tests/test_head_volume.py pins them to the tags). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "gameplay.h"
#include "weapon.h"

static int failures, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { failures++; printf("FAIL: " __VA_ARGS__); puts(""); } } while (0)

typedef struct { int floor, wall, traces; float floor_z, wall_x; } pfixture_t;
static float p_trace(void *user, const float a[3], const float b[3], float radius) { (void)user; (void)a; (void)b; (void)radius; return 1.0f; }
static float p_trace_n(void *user, const float a[3], const float b[3], float radius, float n[3]) { (void)user; (void)a; (void)b; (void)radius; n[0] = n[1] = 0; n[2] = 1; return 1.0f; }
static void p_event(void *user, unsigned kind, uint32_t id, const float pos[3], const float to[3]) { (void)user; (void)kind; (void)id; (void)pos; (void)to; }
static gameplay_world_t pworld(pfixture_t *f) {
    gameplay_world_t w = { p_trace, NULL, p_event, f, p_trace_n, NULL, NULL, NULL };
    return w;
}
static gameplay_t game;

/* kind, the biped tag's standing collision height, the collision model's top, name */
typedef struct { unsigned kind; float stand, top; const char *name; int head_kill; } unit_t;
static const unit_t units[] = {
    { GP_MARINE, 0.64f, 0.637f, "marine", 1 }, { GP_GRUNT, 0.55f, 0.600f, "grunt", 1 }, { GP_JACKAL, 0.60f, 0.643f, "jackal", 1 },
    { GP_ELITE, 0.80f, 0.787f, "elite", 1 }, { GP_HUNTER, 0.80f, 0.973f, "hunter", 0 }, { GP_FLOODCOMBAT, 0.60f, 0.637f, "flood combat", 0 },
};

static unsigned pistol_def(void) { return weapon_trigger(WPN_PISTOL, 0)->projectile_def; }

static void bind_tables(void) {
    const wpn_projectile_def_t *defs; const wpn_response_t *resp; unsigned nd, nr;
    weapon_projectile_tables(&defs, &nd, &resp, &nr);
    gameplay_set_projectile_defs(defs, nd, resp, nr);
}

static int spawn_variant(int variant, const float pos[3], float yaw) {
    const wpn_variant_t *v = wpn_variant_at((unsigned)variant);
    const wpn_ai_fire_t *f = wpn_ai_fire_at((unsigned)variant);
    int s = gameplay_spawn(&game, 1, 1, 1, f->gp_kind, GP_COVENANT, pos, yaw);
    if (s < 0) return s;
    game.actors[s].cooldown = 1.0e9f;
    game.actors[s].variant_tag = v->variant_tag;
    game.actors[s].ai_trigger = v->ai_trigger;
    gameplay_set_actor_variant(&game, s, variant);
    return s;
}

/* one pistol round from the origin along +x at height z into the unit 3 wu away (facing the shooter); 1 when the ray struck the unit (gameplay_hitscan_def's answer) */
static int shoot(int variant, float z, int bare, int *dead, int *instant) {
    pfixture_t pf = {0};
    gameplay_world_t pw = pworld(&pf);
    gameplay_init(&game, 1, 77);
    game.player.invulnerable = 1;
    float where[3] = { 3, 0, 0 }, muzzle[3] = { 0, 0, z }, dir[3] = { 1, 0, 0 };
    int s = spawn_variant(variant, where, 3.14159265f);
    if (s < 0) return -1;
    gameplay_actor_t *a = &game.actors[s];
    if (bare) a->shield = 0.0f;   /* an elite's shield takes the whole hit (its head leaks none, damage.c:865): the headshot rule needs damage to reach the body */
    int got = gameplay_hitscan_def(&game, pistol_def(), muzzle, dir, -1, &pw, NULL);
    *dead = a->state == GP_DEAD;
    *instant = (a->death_flags & GP_HITF_KILLED_INSTANTLY) != 0;
    return got == s;
}

static void one_bin(const char *path) {
    if (weapon_defs_load_file(path)) { printf("SKIP %s\n", path); return; }
    bind_tables();
    if (!weapon_trigger(WPN_PISTOL, 0)) { printf("SKIP %s: no pistol\n", path); return; }
    for (unsigned u = 0; u < sizeof(units) / sizeof(units[0]); u++) {
        int variant = -1;
        for (unsigned i = 0; i < wpn_variant_count() && variant < 0; i++) {
            const wpn_ai_fire_t *f = wpn_ai_fire_at(i);
            if (f->gp_kind == units[u].kind && f->body != 0xFFFFu && wpn_body_at(f->body) && wpn_body_at(f->body)->standing_height > 0.0f &&
                (units[u].kind != GP_FLOODCOMBAT || wpn_body_at(f->body)->standing_height < 0.65f)) variant = (int)i;
        }
        if (variant < 0) continue;   /* this map has no such unit */
        const wpn_body_t *bt = wpn_body_at(wpn_ai_fire_at((unsigned)variant)->body);
        const unit_t *un = &units[u];
        CHECK(bt->standing_height > un->stand - 1e-4f && bt->standing_height < un->stand + 1e-4f, "%s: the bin's standing height %f is the table's %f (%s)", un->name, bt->standing_height, un->stand, path);
        int dead, instant;
        /* the body: a gut shot hits */
        CHECK(shoot(variant, un->stand * 0.30f, 0, &dead, &instant) == 1, "%s: a shot at the gut hits (%s)", un->name, path);
        /* the model's own top: the shot lands on the unit, 0.02 under its highest point */
        CHECK(shoot(variant, un->top - 0.02f, 0, &dead, &instant) == 1, "%s: a shot 0.02 under the model's top (%f) hits (%s)", un->name, un->top, path);
        /* well above: through the air, 0.12 over the model */
        CHECK(shoot(variant, un->top + 0.12f, 0, &dead, &instant) == 0, "%s: a shot 0.12 over the model's top misses (%s)", un->name, path);
        /* the head band, read against the tag's standing height: the first, the middle and the last 0.005 of it */
        int head = bt->head_material;
        if (head < 0 || head >= 255) continue;
        float lo = 0.0f, hi = 0.0f;   /* the head band of the front view, fractions of the standing height; the last band reaches the model's top */
        for (int b = 0; b < bt->band_count[WPN_VIEW_FRONT]; b++)
            if (bt->bands[WPN_VIEW_FRONT][b].material == head) {
                lo = bt->bands[WPN_VIEW_FRONT][b].z_lo;
                hi = b + 1 < bt->band_count[WPN_VIEW_FRONT] ? bt->bands[WPN_VIEW_FRONT][b + 1].z_lo : un->top / un->stand;
                break;
            }
        if (hi > un->top / un->stand) hi = un->top / un->stand;
        if (!(hi > lo)) { CHECK(!un->head_kill, "%s: the front view has a head band (%s)", un->name, path); continue; }   /* a hunter's head is armour from the front */
        const float zs[3] = { (lo + 0.005f / un->stand) * un->stand, 0.5f * (lo + hi) * un->stand, (hi - 0.02f / un->stand) * un->stand };
        for (int k = 0; k < 3; k++) {
            int r = shoot(variant, zs[k], un->kind == GP_ELITE, &dead, &instant);
            CHECK(r == 1, "%s: a shot at z %.3f (head band %.3f .. %.3f of %.2f, point %d) hits (%s)", un->name, zs[k], lo, hi, un->stand, k, path);
            if (un->head_kill) CHECK(dead && instant, "%s: and it is a headshot kill (z %.3f dead %d instant %d, %s)", un->name, zs[k], dead, instant, path);
        }
    }
}

int main(int argc, char **argv) {
    if (argc < 2) { puts("SKIP head_volume_test: no weapons.bin given"); return 0; }
    for (int i = 1; i < argc; i++) one_bin(argv[i]);
    printf("head_volume_test: %d checks, %s\n", checks, failures ? "FAILED" : "ok");
    return failures != 0;
}
