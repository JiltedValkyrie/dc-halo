/* Host test for src/ai.c: gcc -std=gnu17 -O2 -Wall -Wextra -Werror -Isrc -Ithird_party/sh4zam/include -Dmemalign\(a,n\)=malloc\(n\)
 *   tests/ai_test.c src/ai.c src/ai_nav.c src/campaign.c src/gameplay.c src/weapon.c src/collision.c -lm */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ai.h"

static int failed;
#define CHECK(test) do { if (!(test)) { fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #test); ++failed; } } while (0)

/* ---- a small scenario: encounter 0 "left" (squads 0 a, 1 b, platoon 0) and encounter 1 "right" (squad 0) ---- */
static const ai_list_t lists[] = {
    { 0, 5, 0, 2 },    /* 0: go to p0, wait until told, then pause 0.1 and a loop that holds until told */
    { 5, 2, 2, 0 },    /* 1: pause 0.1 s, loop (until told to advance) back to it */
    { 7, 1, 2, 0 },    /* 2: die */
};
static const ai_atom_t atoms[] = {
    { AI_ATOM_SET_RADIUS, 0, -1, -1, -1, 0.2f, 0 },
    { AI_ATOM_GO_TO, AI_GO_TO_KEEP_MOVING, -1, 0, -1, 0, 0 },
    { AI_ATOM_GO_TO_AND_FACE, AI_GO_TO_STOP_AT_POINT, -1, 1, 0, 0, 0 },
    { AI_ATOM_WAIT, AI_WAIT_TOLD_TO_ADVANCE, -1, -1, -1, 0, 0 },
    { AI_ATOM_PAUSE, 0, -1, -1, -1, 0.1f, 0 },
    { AI_ATOM_PAUSE, 0, -1, -1, -1, 0.1f, 0 },
    { AI_ATOM_LOOP, AI_LOOP_UNTIL_TOLD_TO_ADVANCE, 0, -1, -1, 0, 0 },
    { AI_ATOM_DIE, 0, -1, -1, -1, 0, 0 },
};
static const ai_point_t points[] = { { { 3, 0, 0 } }, { { 3, 3, 0 } } };
static const ai_encounter_t encounters[] = {
    { 0, 2, 0, 1, 0, 3, 0, 0 },    /* left: squads 0-1, platoon 0, positions 0-2 */
    { 2, 1, 1, 1, 3, 1, 0, 0 },    /* right: squad 2, platoon 1, position 3 */
};
static const ai_squad_t squads[] = {
    { 0, -1, 0, 0.0f, AI_STATE_GUARDING, 0, 0, { 0x1, 0x1, 0x1, 0x1, 0x1, 0x1, 0 } },   /* a: group a (bit 0) */
    { 0, 0, AI_SQUAD_DELAY_FOREVER, 0.0f, AI_STATE_NONE, 0, 0, { 0x2, 0x2, 0x2, 0x2, 0x2, 0x2, 0 } },   /* b: group b, held forever */
    { 0, -1, 0, 0.0f, AI_STATE_NONE, 0, 0, { 0, 0, 0, 0, 0, 0, 0 } },
};
static const ai_platoon_t platoons[] = { { AI_PLATOON_INITIALLY_DEFENDING, AI_RULE_50_DEAD, 0, 0 }, { 0, AI_RULE_NEVER, 0, 0 } };
static const ai_position_t positions[] = {
    { { 10, 0, 0 }, 0, 0, 0 }, { { 20, 0, 0 }, 0, 0, 0 }, { { 30, 0, 0 }, 1, 0, 0 },   /* left: a, a, b */
    { { 50, 0, 0 }, 0, 0, 0 },
};
static const int16_t spawn_lists[] = { 1, -1, -1, -1, -1 };
/* conversations: 0 needs a unit of encounter 0, 1 only a voice and an optional unit of encounter 1, 2 needs a unit of encounter 1 */
static const ai_conversation_t conversations[] = { { 0, 1 }, { 1, 2 }, { 3, 1 } };
static const ai_participant_t participants[] = { { 0, 0, { 0 } }, { 0xffffffffu, 0, { 0 } }, { 1, 1, { 0 } }, { 1, 0, { 0 } } };

static ai_data_t data(void) {
    ai_data_t d;
    memset(&d, 0, sizeof(d));
    d.storage = (void *)1;   /* never freed here */
    d.list_count = 3; d.atom_count = 8; d.point_count = 2; d.encounter_count = 2; d.squad_count = 3; d.platoon_count = 2; d.position_count = 4;
    d.spawn_list_count = 5;
    d.lists = lists; d.atoms = atoms; d.points = points; d.encounters = encounters; d.squads = squads; d.platoons = platoons;
    d.positions = positions; d.spawn_lists = spawn_lists;
    d.conversation_count = 3; d.participant_count = 4; d.conversations = conversations; d.participants = participants;
    return d;
}

static campaign_t campaign;
static campaign_spawn_t spawns[5];
static gameplay_t game;
static ai_state_t state;

/* spawns: 0,1 left/a; 2 left/b; 3 left/a; 4 right */
static void setup(void) {
    memset(&campaign, 0, sizeof(campaign));
    memset(spawns, 0, sizeof(spawns));
    static const unsigned enc[5] = { 0, 0, 0, 0, 1 }, sq[5] = { 0, 0, 1, 0, 2 };
    for (unsigned i = 0; i < 5; i++) {
        spawns[i].id = i; spawns[i].encounter = enc[i]; spawns[i].squad = sq[i]; spawns[i].platoon = 0; spawns[i].bsp = 0;
        campaign.state.spawn_active[0] |= 1u << i;
    }
    campaign.spawns = spawns; campaign.spawn_count = 5;
    gameplay_init(&game, 1, 1);
    for (unsigned i = 0; i < 5; i++) {
        float pos[3] = { (float)i * 5.0f, 0, 0 };
        int slot = gameplay_spawn(&game, i, (uint16_t)spawns[i].encounter, 100, GP_MARINE, GP_HUMAN, pos, 0);
        CHECK(slot >= 0);
    }
}

/* Walks every actor with a goal toward it at most `step` per tick, as gameplay.c move_actor would. */
static void walk(float step) {
    for (int k = 0; k < GP_MAX_ACTORS; k++) {
        gameplay_actor_t *a = &game.actors[k];
        if (!a->occupied || !a->goal_valid) continue;
        float dx = a->goal[0] - a->pos[0], dy = a->goal[1] - a->pos[1], d = sqrtf(dx * dx + dy * dy);
        if (d < 0.0025f) continue;
        float m = d < step ? d : step;
        a->pos[0] += dx / d * m; a->pos[1] += dy / d * m; a->state = GP_MOVE;
    }
}

static void ticks(const ai_data_t *d, int n, float step) {
    for (int i = 0; i < n; i++) { ai_update(&state, d, &campaign, &game, NULL); walk(step); }
}

static int dead_events;
static void count_dead_event(void *user, unsigned kind, uint32_t id, const float pos[3], const float target[3]) {
    (void)user; (void)id; (void)pos; (void)target;
    if (kind == GP_EVENT_ACTOR_DEAD) dead_events++;
}

int main(int argc, char **argv) {
    ai_data_t d = data();

    if (argc > 1) {   /* the real a10 file: the tables fill it exactly, every spawn row has its list, squads and positions are in range */
        ai_data_t real;
        CHECK(ai_load(&real, argv[1]) == 0);
        if (real.storage) {
            CHECK(real.list_count == 124 && real.encounter_count == 39 && real.spawn_list_count == 233);
            unsigned with_list = 0;
            for (uint32_t i = 0; i < real.spawn_list_count; i++) with_list += real.spawn_lists[i] >= 0;
            CHECK(with_list > 10 && with_list < 80);
            for (uint32_t i = 0; i < real.atom_count; i++) CHECK(real.atoms[i].type <= AI_ATOM_TELEPORT || real.atoms[i].type == AI_ATOM_NONE);
            for (uint32_t e = 0; e < real.encounter_count; e++) {
                const ai_encounter_t *enc = &real.encounters[e];
                CHECK(enc->first_squad + enc->squad_count <= real.squad_count && enc->first_position + enc->position_count <= real.position_count);
                CHECK(enc->first_platoon + enc->platoon_count <= real.platoon_count);
            }
            printf("real ai.bin: %u lists, %u atoms, %u squads, %u firing positions, %u spawn lists\n", real.list_count, real.atom_count,
                   real.squad_count, real.position_count, with_list);
            ai_free(&real);
        }
        ai_data_t missing;
        CHECK(ai_load(&missing, "does-not-exist.bin") == -1 && !missing.storage);
    }

    if (argc > 2) {   /* a second real file (a30, vehicles spec P-A4): the same invariants without a10's counts; every spawn of its package has a row */
        ai_data_t real;
        CHECK(ai_load(&real, argv[2]) == 0);
        if (real.storage) {
            CHECK(real.encounter_count == 22 && real.spawn_list_count == 250 && real.list_count > 0 && real.squad_count > 0);
            for (uint32_t i = 0; i < real.atom_count; i++) CHECK(real.atoms[i].type <= AI_ATOM_TELEPORT || real.atoms[i].type == AI_ATOM_NONE);
            for (uint32_t e = 0; e < real.encounter_count; e++) {
                const ai_encounter_t *enc = &real.encounters[e];
                CHECK(enc->first_squad + enc->squad_count <= real.squad_count && enc->first_position + enc->position_count <= real.position_count);
                CHECK(enc->first_platoon + enc->platoon_count <= real.platoon_count);
            }
            printf("real ai.bin 2: %u lists, %u encounters, %u spawn lists\n", real.list_count, real.encounter_count, real.spawn_list_count);
            ai_free(&real);
        }
    }

    /* membership: references by encounter, platoon and squad (campaign.h encoding) */
    setup();
    ai_reset(&state, &campaign, &d);
    CHECK(ai_member(&state, 0, 0) && ai_member(&state, 2, 0) && !ai_member(&state, 4, 0) && ai_member(&state, 4, 1));
    CHECK(ai_member(&state, 2, 0x80010000u) && !ai_member(&state, 0, 0x80010000u) && ai_member(&state, 0, 0x80000000u));
    CHECK(ai_member(&state, 0, 0x40000000u) && ai_member(&state, 4, 0x40000001u) && !ai_member(&state, 4, 0x40010001u));
    CHECK(state.encounter[0].defending == 1 && state.encounter[1].defending == 0);   /* platoon 0 starts defending (flag 4) */

    /* ai_place: the starting command list runs; squad b is held forever and has no actor-visible effect */
    ai_place_unit(&state, &d, &campaign, 0);
    CHECK(state.unit[0].cl.list == 1);
    ai_place_unit(&state, &d, &campaign, 2);
    CHECK(ai_unit_held(&state, 2) && !ai_unit_held(&state, 0));
    ai_op(&state, &d, &campaign, &game, AI_OP_TIMER_EXPIRE, 0x80010000u, 0, 0);   /* ai_timer_expire left/b */
    ticks(&d, 2, 0.1f);
    CHECK(!ai_unit_held(&state, 2));

    /* a list: pause 0.1 s then a loop that holds until told to advance (status 2), then the advance finishes it */
    ticks(&d, 6, 0.1f);
    CHECK(ai_command_list_status(&state, &d, &campaign, 0x80000000u) == 2);       /* squad left/a: waiting for the advance */
    CHECK(game.actors[0].ai_flags & GP_AI_OBEY);
    ai_op(&state, &d, &campaign, &game, AI_OP_ADVANCE, 0x80000000u, 0, 0);
    ticks(&d, 4, 0.1f);
    CHECK(ai_command_list_status(&state, &d, &campaign, 0x80000000u) == 1);       /* finished */
    CHECK(!(game.actors[0].ai_flags & GP_AI_OBEY));

    /* go to / go to and face: set radius, keep moving to p0, stop at p1 and face p0; wait until told */
    setup();
    ai_reset(&state, &campaign, &d);
    ai_op(&state, &d, &campaign, &game, AI_OP_COMMAND_LIST, 0x80000000u, 0, 0);    /* squad left/a: list 0 */
    CHECK(ai_command_list_status(&state, &d, &campaign, 0x80000000u) == 3);
    game.actors[0].pos[0] = 0; game.actors[0].pos[1] = 0;
    ticks(&d, 1, 0.1f);
    CHECK(game.actors[0].goal_valid && fabsf(game.actors[0].goal[0] - 3) < 1e-4f && game.actors[0].goal[1] == 0);
    ticks(&d, 400, 0.05f);
    CHECK(ai_command_list_status(&state, &d, &campaign, 0x80000000u) == 2);
    CHECK(fabsf(game.actors[0].pos[0] - 3) < 0.25f && fabsf(game.actors[0].pos[1] - 3) < 0.25f);   /* at the second point */
    CHECK(fabsf(game.actors[0].yaw - atan2f(0 - game.actors[0].pos[1], 3 - game.actors[0].pos[0])) < 0.05f);   /* facing p0 */

    /* a unit that cannot arrive is moved to its destination after 20 s, so a script waiting on it cannot hang */
    setup();
    ai_reset(&state, &campaign, &d);
    ai_op(&state, &d, &campaign, &game, AI_OP_COMMAND_LIST, 0x80000000u, 0, 0);
    game.actors[1].pos[0] = 0; game.actors[1].pos[1] = 0;
    ticks(&d, 700, 0.0f);   /* never moves */
    CHECK(fabsf(game.actors[1].pos[0] - 3) < 0.3f);

    /* die */
    setup();
    ai_reset(&state, &campaign, &d);
    ai_op(&state, &d, &campaign, &game, AI_OP_COMMAND_LIST, 0x00000001u, 0, 2);
    ticks(&d, 3, 0.1f);
    CHECK(game.actors[4].state == GP_DEAD);

    /* die with the level's combat world: unit_kill is the real death, so GP_EVENT_ACTOR_DEAD reaches the level (corpse, death clip, drop) */
    setup();
    ai_reset(&state, &campaign, &d);
    ai_op(&state, &d, &campaign, &game, AI_OP_COMMAND_LIST, 0x00000001u, 0, 2);
    {
        gameplay_world_t cw = { 0 };
        cw.event = count_dead_event;
        ai_world_t aw = { 0 };
        aw.combat = &cw;
        dead_events = 0;
        for (int i = 0; i < 3; i++) { ai_update(&state, &d, &campaign, &game, &aw); walk(0.1f); }
        CHECK(game.actors[4].state == GP_DEAD && dead_events == 1 && game.actors[4].death_kind == GP_HIT_SCRIPTED);
    }

    /* ai_command_list_by_unit: only the nth living unit */
    setup();
    ai_reset(&state, &campaign, &d);
    ai_op(&state, &d, &campaign, &game, AI_OP_COMMAND_LIST_UNIT, 0x00000000u, 0, 1u | (2u << 16));   /* list 1 on the second unit of left */
    CHECK(state.unit[1].cl.list == 1 && state.unit[0].cl.list == AI_NO_LIST && state.unit[2].cl.list == AI_NO_LIST);

    /* migration: left/b -> right (the squad of the same index, else the first); identity follows */
    setup();
    ai_reset(&state, &campaign, &d);
    ai_op(&state, &d, &campaign, &game, AI_OP_MIGRATE, 0x80010000u, 0x00000001u, 0);
    CHECK(ai_member(&state, 2, 0x00000001u) && !ai_member(&state, 2, 0x80010000u) && game.actors[2].encounter == 1);
    ai_op(&state, &d, &campaign, &game, AI_OP_MIGRATE, 0x00000001u, 0x80000000u, 0);   /* everything of right -> left/a */
    CHECK(ai_member(&state, 4, 0x80000000u) && ai_member(&state, 2, 0x80000000u) && ai_member(&state, 4, 0));

    /* stances: braindead, playfight, try to fight */
    setup();
    ai_reset(&state, &campaign, &d);
    ai_op(&state, &d, &campaign, &game, AI_OP_BRAINDEAD, 0x00000000u, 0, 1);
    ai_op(&state, &d, &campaign, &game, AI_OP_PLAYFIGHT, 0x00000001u, 0, 1);
    ai_op(&state, &d, &campaign, &game, AI_OP_TRY_FIGHT, 0x00000001u, 0x00000000u, 0);
    ai_op(&state, &d, &campaign, &game, AI_OP_TRY_FIGHT_PLAYER, 0x00000000u, 0, 0);
    CHECK((game.actors[0].ai_flags & GP_AI_BRAINDEAD) && !(game.actors[4].ai_flags & GP_AI_BRAINDEAD));
    CHECK((game.actors[4].ai_flags & GP_AI_PLAYFIGHT) && game.actors[4].prefer == 0 && game.actors[0].prefer == GP_PREFER_PLAYER);
    ai_op(&state, &d, &campaign, &game, AI_OP_BRAINDEAD, 0x00000000u, 0, 0);
    CHECK(!(game.actors[0].ai_flags & GP_AI_BRAINDEAD));

    /* vehicles spec P-B5: a unit in a vehicle seat takes no orders: ai_update keeps the seat flag, sets no goal and runs no command list or squad logic for it */
    setup();
    ai_reset(&state, &campaign, &d);
    game.actors[0].pos[0] = 12;
    game.actors[1].pos[0] = 19;
    game.actors[0].ai_flags |= GP_AI_SEATED;
    ticks(&d, 3, 0.1f);
    CHECK((game.actors[0].ai_flags & GP_AI_SEATED) && !game.actors[0].goal_valid && state.unit[0].position == -1);   /* seated: no firing position chosen */
    CHECK(!(game.actors[1].ai_flags & GP_AI_SEATED) && state.unit[1].position == 1);                                 /* its neighbour still gets one */
    ai_op(&state, &d, &campaign, &game, AI_OP_BRAINDEAD, 0x00000000u, 0, 1);
    CHECK((game.actors[0].ai_flags & GP_AI_SEATED) && (game.actors[0].ai_flags & GP_AI_BRAINDEAD));                  /* a scripted order keeps the seat */
    game.actors[0].ai_flags &= (uint8_t)~GP_AI_SEATED;
    ai_op(&state, &d, &campaign, &game, AI_OP_BRAINDEAD, 0x00000000u, 0, 0);

    /* magically see: the two sides take each other as targets and keep doing so */
    setup();
    ai_reset(&state, &campaign, &d);
    game.actors[4].faction = GP_COVENANT;
    ai_op(&state, &d, &campaign, &game, AI_OP_MAGIC_SEE, 0x00000000u, 0x00000001u, 0);
    ai_op(&state, &d, &campaign, &game, AI_OP_MAGIC_SEE, 0x00000001u, 0x00000000u, 0);
    ticks(&d, 31, 0.0f);
    CHECK(game.actors[0].target == 4 && game.actors[0].last_seen > 5.0f && game.actors[4].target >= 0 && game.actors[4].target <= 3);
    ai_op(&state, &d, &campaign, &game, AI_OP_MAGIC_SEE_PLAYERS, 0x00000001u, 0, 0);
    ticks(&d, 31, 0.0f);

    /* firing positions: a guarding squad takes the nearest free position of its group; engaged and there, it holds */
    setup();
    ai_reset(&state, &campaign, &d);
    game.actors[0].pos[0] = 12;
    game.actors[1].pos[0] = 19;
    ticks(&d, 1, 0.1f);
    CHECK(state.unit[0].position == 0 && state.unit[1].position == 1);              /* each its nearest, nobody shares */
    CHECK(game.actors[0].goal_valid && fabsf(game.actors[0].goal[0] - 10) < 1e-4f);
    game.actors[0].pos[0] = 10;
    game.actors[0].target = -1; game.actors[0].last_seen = 2.0f;
    ticks(&d, 1, 0.1f);
    CHECK(!game.actors[0].goal_valid && (game.actors[0].ai_flags & GP_AI_HOLD));     /* arrived and engaged: holds */

    /* platoon rule: 50% dead flips defending off (once), and ai_defend / ai_attack are orders */
    setup();
    ai_reset(&state, &campaign, &d);
    campaign.state.spawn_dead[0] |= 0x3;   /* units 0 and 1 of the 4 in platoon 0 */
    campaign.state.spawn_active[0] |= 0x3;
    for (int i = 0; i < 16; i++) ai_update(&state, &d, &campaign, &game, NULL);
    CHECK(state.encounter[0].defending == 0);
    ai_op(&state, &d, &campaign, &game, AI_OP_DEFEND, 0x40000000u, 0, 0);
    CHECK(state.encounter[0].defending == 1);
    ai_op(&state, &d, &campaign, &game, AI_OP_ATTACK, 0x40000000u, 0, 0);
    CHECK(state.encounter[0].defending == 0);

    /* ai_disregard (ai_script.c:4044): the units of the reference are ignored by the other actors until it is switched off */
    setup();
    ai_reset(&state, &campaign, &d);
    ai_op(&state, &d, &campaign, &game, AI_OP_DISREGARD, 0x80010000u, 0, 1);   /* left/b */
    CHECK((state.unit[2].flags & AI_U_IGNORED) && (game.actors[2].ai_flags & GP_AI_IGNORED) && !(state.unit[0].flags & AI_U_IGNORED) && !(game.actors[0].ai_flags & GP_AI_IGNORED));
    ticks(&d, 3, 0.0f);
    CHECK(game.actors[2].ai_flags & GP_AI_IGNORED);                               /* ai_update mirrors it every tick */
    ai_op(&state, &d, &campaign, &game, AI_OP_DISREGARD, 0x80010000u, 0, 0);
    CHECK(!(state.unit[2].flags & AI_U_IGNORED) && !(game.actors[2].ai_flags & GP_AI_IGNORED));

    /* ai_maneuver_enable (ai_script.c:1232): a platoon with maneuver_disable does not take its maneuver squad (encounters.c:3927) */
    setup();
    ai_reset(&state, &campaign, &d);
    ai_op(&state, &d, &campaign, &game, AI_OP_MANEUVER_ENABLE, 0x40000000u, 0, 0);   /* left platoon 0 off */
    CHECK(state.encounter[0].maneuver_off == 1);
    ai_op(&state, &d, &campaign, &game, AI_OP_RETREAT, 0x40000000u, 0, 0);
    CHECK(state.encounter[0].maneuvering == 0);
    ai_op(&state, &d, &campaign, &game, AI_OP_MANEUVER_ENABLE, 0x40000000u, 0, 1);
    CHECK(state.encounter[0].maneuver_off == 0);
    ai_op(&state, &d, &campaign, &game, AI_OP_RETREAT, 0x40000000u, 0, 0);
    CHECK(state.encounter[0].maneuvering == 1);

    /* ai_conversation: unable to begin (status 5) without a required participant, a voice always plays */
    setup();
    ai_reset(&state, &campaign, &d);
    CHECK(ai_conversation_begin(&state, &d, &campaign, 0) == 1 && ai_conversation_begin(&state, &d, &campaign, 1) == 1 &&
          ai_conversation_begin(&state, &d, &campaign, 2) == 1);
    campaign.state.spawn_dead[0] |= 1u << 4;   /* the only unit of encounter 1 dies */
    CHECK(ai_conversation_begin(&state, &d, &campaign, 2) == 5 && ai_conversation_begin(&state, &d, &campaign, 1) == 1);
    ai_op(&state, &d, &campaign, &game, AI_OP_MIGRATE, 0x80010000u, 0x00000001u, 0);   /* a unit of left/b joins encounter 1 */
    CHECK(ai_conversation_begin(&state, &d, &campaign, 2) == 1);
    CHECK(ai_conversation_begin(&state, &d, &campaign, 9) == 1);   /* an unknown conversation is not blocked */

    printf("ai checks: %s\n", failed ? "FAILED" : "passed");
    return failed != 0;
}
