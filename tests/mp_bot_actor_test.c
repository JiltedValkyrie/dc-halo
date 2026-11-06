/* Host test of the MULTIPLAYER bot actor on a built MP weapons.bin (Lead ruling 2026-11-03 "A1 as data"; tools/assets/export_weapons.py mp_bot_rows):
 * the loader takes the synthetic variant (tag 0, index 0), gameplay_set_actor_variant(slot, 0) links it to cyborg_mp's body (75 / 75 at normal: the match runs
 * at normal, the other difficulty rows scale an actor's vitality), the shield path is the human's, and the match's team table alone says who is hostile.
 * An enemy's hit lands. Friendly fire (Lead ruling 2026-11-03: ON, OpenCE's default variant options, game/game_engine.c:4151-4153, :7654-7691): the level
 * sets gameplay_t.friendly_damage from the variant (mp_variant_t.friendly_fire 1), so a team mate's round hurts; off (the flag 0) it does not, both pinned.
 * mp_bot_row_linked (Senior note 4): the level's one serial row a match; true on an MP weapons.bin, false on a solo one (its index 0 is a real actor variant).
 * Run by tests/test_mp_engine.py: ./t <MP weapons.bin> prints "mp_bot_actor: 0 failures"; ./t <solo weapons.bin> solo prints "mp_bot_actor solo: 0 failures". */
#include <stdio.h>
#include <string.h>
#include "gameplay.h"
#include "weapon.h"
#include "mp_level.h"

static int failures;
#define CHECK(c, msg) do { if (!(c)) { failures++; fprintf(stderr, "FAIL %s:%d %s\n", __FILE__, __LINE__, msg); } } while (0)

static gameplay_t game;
static int seen_calls, seen_victim, seen_attacker;
static void seen(void *user, int victim, int attacker, float amount) { (void)user; (void)amount; seen_calls++; seen_victim = victim; seen_attacker = attacker; }
static float trace_clear(void *user, const float from[3], const float to[3], float radius) { (void)user; (void)from; (void)to; (void)radius; return 1.0f; }
static int move_free(void *user, float pos[3], const float delta[3]) { (void)user; for (int k = 0; k < 3; k++) pos[k] += delta[k]; return 0; }
static void ev(void *user, unsigned kind, uint32_t actor, const float pos[3], const float target[3]) { (void)user; (void)kind; (void)actor; (void)pos; (void)target; }

static int spawn_bot(int p, float x) {
    const float at[3] = { x, 0.0f, 0.0f };
    /* gameplay_spawn takes campaign factions only (faction < GP_PLAYER): spawn human, then the match faction before the link (its rows read the faction) */
    const int s = gameplay_spawn(&game, 1000u + (uint32_t)p, 0, 0, GP_MARINE, GP_HUMAN, at, 3.14159265f);
    if (s >= 0) { game.actors[s].faction = (uint8_t)(GP_MP_FACTION0 + p - 1); gameplay_set_actor_variant(&game, s, 0); game.actors[s].ai_flags |= GP_AI_BRAINDEAD; }
    return s;
}

int main(int argc, char **argv) {
    if (argc < 2 || weapon_defs_load_file(argv[1]) != 0) { printf("mp_bot_actor: weapons.bin not loaded (%s)\n", argc > 1 ? argv[1] : "no path"); return 1; }
    if (argc > 2 && !strcmp(argv[2], "solo")) {   /* a solo weapons.bin: its index 0 links an actor, but it is not the bots' row */
        gameplay_init(&game, 1, 7);
        const float at[3] = { 3.0f, 0.0f, 0.0f };
        const int s = gameplay_spawn(&game, 1000u, 0, 0, GP_MARINE, GP_HUMAN, at, 0.0f);
        if (s >= 0) gameplay_set_actor_variant(&game, s, 0);
        CHECK(s >= 0 && !mp_bot_row_linked(wpn_variant_at(0), game.actors[s].vlink), "solo weapons.bin: no bot row (the level's NOT linked row)");
        printf("mp_bot_actor solo: %d failures\n", failures);
        return failures != 0;
    }
    const wpn_projectile_def_t *defs; const wpn_response_t *responses; unsigned def_count, response_count;   /* level.c bind_projectile_tables */
    weapon_projectile_tables(&defs, &def_count, &responses, &response_count);
    gameplay_set_projectile_defs(defs, def_count, responses, response_count);
    const wpn_variant_t *v0 = wpn_variant_at(0);
    const wpn_ai_fire_t *f0 = wpn_ai_fire_at(0);
    CHECK(v0 && v0->variant_tag == 0 && v0->ai_trigger == WPN_NO_TRIGGER && gameplay_variant_index(0) == 0, "the bot row: tag 0, index 0, no trigger");
    CHECK(f0 && wpn_body_at(f0->body) && f0->gp_kind == GP_MARINE, "its fire row: a body (cyborg_mp), marine kind");
    const wpn_body_t *b = f0 ? wpn_body_at(f0->body) : NULL;
    for (int diff = 0; diff < 4; diff++) {   /* the difficulty rows must not reach a match bot (the human's vitality is not scaled either) */
        gameplay_init(&game, diff, 7);
        gameplay_mp_t mp;
        memset(mp.team, -1, sizeof(mp.team));
        mp.damage = seen; mp.user = NULL; mp.damage_scale = 1.0f; mp.trait_scale = NULL;
        mp.team[GP_PLAYER] = 0; mp.team[GP_MP_FACTION0] = 1; mp.team[GP_MP_FACTION0 + 1] = 1; mp.team[GP_MP_FACTION0 + 2] = 0;   /* human red, bots 1, 2 blue, bot 3 red */
        gameplay_mp_set(&mp);
        const int s1 = spawn_bot(1, 3.0f), s2 = spawn_bot(2, 6.0f), s3 = spawn_bot(3, 9.0f);
        CHECK(s1 >= 0 && s2 >= 0 && s3 >= 0, "three bot actors");
        if (s1 < 0 || s2 < 0 || s3 < 0) break;
        const gameplay_actor_t *a1 = &game.actors[s1];
        CHECK(a1->vlink == GP_VLINK_LINKED && a1->variant == 0 && mp_bot_row_linked(wpn_variant_at(0), a1->vlink), "linked to the bot row (the level's linked row)");
        if (diff == 1) printf("mp_bot_actor: body %.0f / %.0f, bot %.1f / %.1f at normal\n", b ? b->max_body : -1.0f, b ? b->max_shield : -1.0f, a1->max_body, a1->max_shield);
        if (b && diff == 1) CHECK(a1->max_body == b->max_body && a1->max_shield == b->max_shield, "75 / 75 at normal (the match's difficulty)");
        CHECK(gameplay_factions_hostile(&game, GP_PLAYER, a1->faction) && !gameplay_factions_hostile(&game, a1->faction, game.actors[s2].faction), "teams from the match table only");
        gameplay_world_t w = { trace_clear, move_free, ev, NULL, NULL, NULL, NULL, NULL };
        const float eye[3] = { 0.0f, 0.0f, 0.35f }, dir[3] = { 1.0f, 0.0f, 0.0f };
        seen_calls = 0;
        const float sh = a1->shield, hp = a1->health;
        gameplay_hitscan(&game, eye, dir, 50.0f, 20.0f, &w);   /* the human (red) shoots bot 1 (blue) */
        CHECK(seen_calls == 1 && seen_victim == s1 && seen_attacker == -1 && a1->shield < sh && a1->health == hp, "enemy hit: the shield first (the human's path)");
        const wpn_trigger_def_t *t = weapon_trigger(WPN_RIFLE, 0);
        if (t && t->projectile_def != WPN_NO_PROJECTILE) {
            gameplay_shot_t shot;
            const float from[3] = { 6.0f - 0.5f, 0.0f, 0.35f }, back[3] = { -1.0f, 0.0f, 0.0f };
            seen_calls = 0;
            const float sh1 = a1->shield, hp1 = a1->health;
            gameplay_hitscan_def(&game, t->projectile_def, from, back, s2, &w, &shot);   /* bot 2 (blue) shoots its team mate bot 1 */
            CHECK(seen_calls == 0 && a1->shield == sh1 && a1->health == hp1, "team mate, friendly fire off: no damage");
            mp_variant_t var;
            mp_variant_slayer(&var, 1);
            game.friendly_damage = var.friendly_fire;   /* what level_multiplayer sets: the variant's ON (the ruling) */
            gameplay_hitscan_def(&game, t->projectile_def, from, back, s2, &w, &shot);
            CHECK(var.friendly_fire == 1 && seen_calls >= 1 && seen_attacker == s2 && (a1->shield < sh1 || a1->health < hp1), "team mate, friendly fire on (the default): damage");
            game.friendly_damage = 0;
            game.actors[s1].shield = sh1; game.actors[s1].health = hp1; seen_calls = 0;
            game.actors[s2].faction = (uint8_t)(GP_MP_FACTION0 + 2);   /* bot 2 moves aside: bot 3 (red) at 9 shoots back through where it stood */
            game.actors[s2].pos[1] = 5.0f;
            const float from3[3] = { 9.0f - 0.5f, 0.0f, 0.35f };
            seen_calls = 0;
            gameplay_hitscan_def(&game, t->projectile_def, from3, back, s3, &w, &shot);   /* bot 3 (red) shoots bot 1 (blue) */
            CHECK(seen_calls == 1 && seen_victim == s1 && seen_attacker == s3 && (a1->shield < sh1 || a1->health < hp1), "enemy bot: damage, shield first path");
        } else CHECK(0, "the map's assault rifle trigger");
        gameplay_mp_set(NULL);
    }
    printf("mp_bot_actor: %d failures\n", failures);
    return failures != 0;
}
