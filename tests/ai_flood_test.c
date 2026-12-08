/* Host test: src/ai.c and src/gameplay.c running together on the Flood against the player (lane C, 2026-10-20).
 *   gcc -std=gnu17 -O2 -Wall -Wextra -Werror -Isrc -Ithird_party/SH4DER-PVR/third_party/sh4zam/include -Dmemalign\(a,n\)=malloc\(n\)
 *       tests/ai_flood_test.c src/ai.c src/ai_nav.c src/campaign.c src/gameplay.c src/weapon.c src/collision.c -lm
 *   ./ai_flood_test assets_build/c40/weapons.bin
 *
 * What it proves (OpenCE ai/actions.c:2411-2441, actor_perception.c:3365-3379, action_charge.c, action_fight.c:211): an engaged Flood form is in the CHARGE
 * action, not the FIGHT action, so it never walks to a firing position; before the change src/ai.c sent every engaged unit to its firing position (goal_valid,
 * which gameplay.c move_actor takes before the chase) and a weaponless form 15 wu away never came within its charge range. The scenario: the player stands at
 * the origin, the unit starts 14 wu away, its encounter's only firing position is 6 wu to the side of the start (so a unit that goes there stays out of reach).
 * A covenant grunt and a defending combat form with a gun (the fight action) must still go to the firing position and hold it. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ai.h"
#include "weapon.h"

static int failures;
#define CHECK(c, ...) do { if (!(c)) { failures++; printf("FAIL: " __VA_ARGS__); puts(""); } } while (0)

enum { C40_INFECTION = 2619, C40_CARRIER = 2641, C40_ELITE_UNARMED = 2695, C40_HUMAN_UNARMED = 2704, C40_HUMAN_RIFLE = 2696 };

/* one encounter: squad 0 in platoon 0 (attacking), squad 1 in platoon 1 (initially defending); every mask is firing group 0; one firing position */
static const ai_squad_t squads[] = {
    { 0, -1, 0, 0.0f, AI_STATE_GUARDING, 0, 0, { 0x1, 0x1, 0x1, 0x1, 0x1, 0x1, 0 } },
    { 1, -1, 0, 0.0f, AI_STATE_GUARDING, 0, 0, { 0x1, 0x1, 0x1, 0x1, 0x1, 0x1, 0 } },
};
static const ai_platoon_t platoons[] = { { 0, AI_RULE_NEVER, 0, 0 }, { AI_PLATOON_INITIALLY_DEFENDING, AI_RULE_NEVER, 0, 0 } };
static ai_position_t positions[1];
static const ai_encounter_t encounters[] = { { 0, 2, 0, 2, 0, 1, 0, 0 } };
static const int16_t spawn_lists[] = { -1 };

static ai_data_t data(void) {
    ai_data_t d;
    memset(&d, 0, sizeof(d));
    d.storage = (void *)1;   /* never freed here */
    d.encounter_count = 1; d.squad_count = 2; d.platoon_count = 2; d.position_count = 1; d.spawn_list_count = 1;
    d.encounters = encounters; d.squads = squads; d.platoons = platoons; d.positions = positions; d.spawn_lists = spawn_lists;
    return d;
}

static campaign_t campaign;
static campaign_spawn_t spawns[1];
static gameplay_t game;
static ai_state_t state;
static ai_data_t d;
static const float player_feet[3] = { 0, 0, 0 };

typedef struct { int melees, shots, moves; } fixture_t;
static float world_trace(void *user, const float from[3], const float to[3], float radius) { (void)user; (void)from; (void)to; (void)radius; return 1.0f; }
static int world_move(void *user, float pos[3], const float delta[3]) {
    fixture_t *f = user;
    f->moves++;
    for (int k = 0; k < 3; k++) pos[k] += delta[k];
    return 0;
}
static void world_event(void *user, unsigned kind, uint32_t id, const float pos[3], const float to[3]) {
    fixture_t *f = user;
    (void)id; (void)pos; (void)to;
    f->melees += kind == GP_EVENT_ACTOR_MELEE;
    f->shots += kind == GP_EVENT_ACTOR_SHOT;
}

static void bind_weapon_tables(void) {
    const wpn_projectile_def_t *defs; const wpn_response_t *resp; unsigned nd, nr;
    weapon_projectile_tables(&defs, &nd, &resp, &nr);
    gameplay_set_projectile_defs(defs, nd, resp, nr);
    gameplay_set_grenade_defs(weapon_grenade(0)->projectile_def, weapon_grenade(1)->projectile_def);
}

typedef struct {
    int position_ever;      /* the unit held a firing position at some tick while it perceived the player (before that, guarding, it may hold one) */
    int engaged_ticks;      /* ticks it perceived its target */
    float closest, final_distance, final_to_position;
    float loss;             /* the most tag damage the player had taken at any tick (shield and body recharge/decay later): the cyborg has 75 shield and 75 body */
    fixture_t f;
} result_t;

/* One unit against the player for `ticks` ticks. kind/faction/tag: the spawn (tag 0: no variant); squad: 0 attacking, 1 defending platoon; start: where it stands. */
static result_t run(unsigned kind, unsigned faction, uint32_t tag, unsigned squad, const float start[3], int ticks, int cooldown_off) {
    result_t r = { .closest = 1.0e9f };
    memset(&campaign, 0, sizeof(campaign));
    memset(spawns, 0, sizeof(spawns));
    spawns[0].id = 0; spawns[0].encounter = 0; spawns[0].squad = squad; spawns[0].platoon = squad; spawns[0].bsp = 0;
    campaign.state.spawn_active[0] |= 1u;
    campaign.spawns = spawns; campaign.spawn_count = 1;
    gameplay_init(&game, 1, 77);
    int slot = gameplay_spawn(&game, 0, 0, 400, (uint8_t)kind, (uint8_t)faction, start, 3.14159f);
    if (slot < 0) { CHECK(0, "spawn kind %u", kind); return r; }
    if (tag) {
        gameplay_set_actor_variant_tag(&game, slot, tag);
        const wpn_variant_t *v = weapon_variant(tag);
        game.actors[slot].variant_tag = tag;
        game.actors[slot].weapon = v && v->weapon_tag == WPN_NONE ? GP_NO_WEAPON : GP_WEAPON_UNKNOWN;
        game.actors[slot].ai_trigger = v ? v->ai_trigger : WPN_NO_TRIGGER;
    }
    (void)cooldown_off;
    ai_reset(&state, &campaign, &d);
    fixture_t *f = &r.f;
    gameplay_world_t cw = { world_trace, world_move, world_event, f, NULL, NULL, NULL, NULL };
    ai_world_t aw = { 0 };
    aw.combat = &cw;
    for (int t = 0; t < ticks; t++) {
        ai_update(&state, &d, &campaign, &game, &aw);
        const gameplay_actor_t *a = &game.actors[slot];
        int engaged = a->target == -1 && a->last_seen > 0.0f;   /* what ai_update just acted on */
        r.engaged_ticks += engaged;
        if (engaged && state.unit[0].position >= 0) r.position_ever = 1;
        gameplay_update(&game, GP_STEP, player_feet, &cw);
        float dx = a->pos[0], dy = a->pos[1], dist = sqrtf(dx * dx + dy * dy);
        float loss = (100.0f - game.player.shield) * 0.75f + (100.0f - game.player.health) * 0.75f;
        if (loss > r.loss) r.loss = loss;
        if (dist < r.closest) r.closest = dist;
        r.final_distance = dist;
        r.final_to_position = sqrtf((a->pos[0] - positions[0].pos[0]) * (a->pos[0] - positions[0].pos[0]) + (a->pos[1] - positions[0].pos[1]) * (a->pos[1] - positions[0].pos[1]));
        if (game.player.dead) break;
    }
    return r;
}

int main(int argc, char **argv) {
    if (argc < 2 || weapon_defs_load_file(argv[1]) != 0) { puts("SKIP: no c40 weapons.bin given"); return 0; }
    int idx = gameplay_variant_index(C40_ELITE_UNARMED);
    const wpn_ai_fire_t *ef = idx >= 0 ? wpn_ai_fire_at((unsigned)idx) : NULL;
    if (!ef || ef->berserk_melee_range != 14.0f) { puts("SKIP: the weapons.bin given is not c40's"); return 0; }
    bind_weapon_tables();
    d = data();
    const float start[3] = { 14.0f, 0.0f, 0.0f };
    positions[0] = (ai_position_t){ { 14.0f, 6.0f, 0.0f }, 0, 0, 0 };

    /* the unarmed human form (berserk melee range 6): it must walk at the player, not to the firing position 6 wu off its start, then charge and cut (jpt 20 / 20..30) */
    result_t r = run(GP_FLOODCOMBAT, GP_FLOOD, C40_HUMAN_UNARMED, 0, start, 900, 0);
    CHECK(r.engaged_ticks > 100, "the form perceives the player (%d ticks)", r.engaged_ticks);
    CHECK(!r.position_ever, "a weaponless combat form never holds a firing position");
    CHECK(r.f.melees >= 1 && r.loss >= 18.0f, "and it closes in and cuts (%d swings, loss %.1f, closest %.2f)", r.f.melees, r.loss, r.closest);
    CHECK(r.f.shots == 0, "it has nothing to shoot with");
    /* its platoon defending changes nothing: weaponless is charge whatever the platoon does (actions.c:2418-2423) */
    r = run(GP_FLOODCOMBAT, GP_FLOOD, C40_HUMAN_UNARMED, 1, start, 900, 0);
    CHECK(!r.position_ever && r.f.melees >= 1, "a defending platoon's weaponless form charges too (%d swings)", r.f.melees);

    /* the unarmed elite form (berserk range 14) */
    r = run(GP_FLOODCOMBAT, GP_FLOOD, C40_ELITE_UNARMED, 0, start, 600, 0);
    CHECK(!r.position_ever && r.f.melees >= 1 && r.loss >= 10.0f, "the unarmed elite form cuts (%d swings, loss %.1f)", r.f.melees, r.loss);

    /* the infection form (always_charge, berserk melee range 1.5): bites for 3 */
    r = run(GP_INFECTION, GP_FLOOD, C40_INFECTION, 0, start, 1500, 0);
    CHECK(!r.position_ever && r.f.melees >= 1 && r.loss >= 2.0f, "the infection form reaches the player and bites (%d swings, loss %.1f, closest %.2f)", r.f.melees, r.loss, r.closest);
    r = run(GP_INFECTION, GP_FLOOD, C40_INFECTION, 1, start, 1500, 0);
    CHECK(!r.position_ever && r.f.melees >= 1, "always_charge: a defending platoon's infection form too (%d swings)", r.f.melees);

    /* the carrier (always_charge, suicidal): it walks up, swings and bursts. 14 wu at 0.46 wu/s: 31 s + the 40 frame swing */
    r = run(GP_CARRIER, GP_FLOOD, C40_CARRIER, 0, start, 1500, 0);
    CHECK(!r.position_ever && r.f.melees == 1 && game.actors[0].state == GP_DEAD, "the carrier charges, swings once and dies (%d swings, state %u)", r.f.melees, game.actors[0].state);
    CHECK(r.loss >= 60.0f, "its pop hurts the player 70..85 (loss %.1f)", r.loss);

    /* a combat form with a gun in an attacking platoon is in the charge action: no firing position, it shoots from inside its weapon range (maximum_firing_range 12) */
    result_t armed = run(GP_FLOODCOMBAT, GP_FLOOD, C40_HUMAN_RIFLE, 0, (const float[3]){ 24.0f, 0.0f, 0.0f }, 900, 0);
    CHECK(!armed.position_ever, "an armed combat form of an attacking platoon never takes the firing position");
    CHECK(armed.f.shots > 0 && armed.closest < 12.5f && armed.closest > 4.0f, "it comes inside its weapon range and shoots from there (%d shots, closest %.2f)", armed.f.shots, armed.closest);
    /* the same form in a platoon that defends: the fight action, the firing position */
    armed = run(GP_FLOODCOMBAT, GP_FLOOD, C40_HUMAN_RIFLE, 1, start, 900, 0);
    CHECK(armed.position_ever && armed.final_to_position < 0.4f, "a defending armed combat form goes to its firing position and holds it (%.2f off)", armed.final_to_position);

    /* the covenant, unchanged: a grunt goes to the position and holds it (and does not melee) */
    positions[0] = (ai_position_t){ { 10.0f, 4.0f, 0.0f }, 0, 0, 0 };
    r = run(GP_GRUNT, GP_COVENANT, 0, 0, start, 900, 0);
    CHECK(r.position_ever && r.final_to_position < 0.4f && r.f.melees == 0, "a grunt still holds its firing position (%.2f off, %d swings)", r.final_to_position, r.f.melees);

    printf("ai_flood_test %s\n", failures ? "FAILED" : "ok");
    return failures != 0;
}
