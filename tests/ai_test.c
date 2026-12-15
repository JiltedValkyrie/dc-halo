/* Host test for src/ai.c: gcc -std=gnu17 -O2 -Wall -Wextra -Werror -Isrc -Ithird_party/SH4DER-PVR/third_party/sh4zam/include -Dmemalign\(a,n\)=malloc\(n\)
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
/* PERF_PLAN phase 8: eight group-a positions for "left" (x 10, 11, ... 17), "right" keeps the last row */
static const ai_encounter_t many_encounters[] = { { 0, 2, 0, 1, 0, 8, 0, 0 }, { 2, 1, 1, 1, 8, 1, 0, 0 } };
static const ai_position_t many_positions[] = {
    { { 10, 0, 0 }, 0, 0, 0 }, { { 11, 0, 0 }, 0, 0, 0 }, { { 12, 0, 0 }, 0, 0, 0 }, { { 13, 0, 0 }, 0, 0, 0 },
    { { 14, 0, 0 }, 0, 0, 0 }, { { 15, 0, 0 }, 0, 0, 0 }, { { 16, 0, 0 }, 0, 0, 0 }, { { 17, 0, 0 }, 0, 0, 0 },
    { { 50, 0, 0 }, 0, 0, 0 },
};
/* PERF_PLAN phase 6 item 5: the 50% rule on "right" (encounter 1) instead of "left" */
static const ai_platoon_t right_rule_platoons[] = { { 0, AI_RULE_NEVER, 0, 0 }, { AI_PLATOON_INITIALLY_DEFENDING, AI_RULE_50_DEAD, 0, 0 } };
/* the firing position line of sight: blocked from a position with x below los_clear_x; counts its rays */
static int los_calls;
static float los_clear_x = -1.0e9f;
static float counting_los(void *user, const float a[3], const float b[3]) { (void)user; (void)b; los_calls++; return a[0] >= los_clear_x ? 1.0f : 0.0f; }
static const int16_t spawn_lists[] = { 1, -1, -1, -1, -1 };
/* conversations: 0 needs a unit of encounter 0, 1 only a voice and an optional unit of encounter 1, 2 needs a unit of encounter 1 */
static const ai_conversation_t conversations[] = { { 0, 1 }, { 1, 2 }, { 3, 1 } };
static const ai_participant_t participants[] = { { 0, 0, { 0 } }, { 0xffffffffu, 0, { 0 } }, { 1, 1, { 0 } }, { 1, 0, { 0 } } };

/* work item J2a: one encounter whose squads 0 and 1 carry the automatic migration bit (squad 2 does not), attacking groups 0 and 1, two firing positions 50 wu apart */
static const ai_encounter_t auto_encounters[] = { { 0, 3, 0, 1, 0, 2, 0, 0 } };
static const ai_squad_t auto_squads[] = {
    { -1, -1, AI_SQUAD_AUTOMATIC_MIGRATION, 0.0f, AI_STATE_NONE, 0, 0, { 0x1, 0x1, 0x1, 0, 0, 0, 0 } },
    { -1, -1, AI_SQUAD_AUTOMATIC_MIGRATION, 0.0f, AI_STATE_NONE, 0, 0, { 0x2, 0x2, 0x2, 0, 0, 0, 0 } },
    { 0, -1, 0, 0.0f, AI_STATE_NONE, 0, 0, { 0, 0, 0, 0, 0, 0, 0 } },
};
static const ai_position_t auto_positions[] = { { { 10, 0, 0 }, 0, 0, 0 }, { { 60, 0, 0 }, 1, 0, 0 } };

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

/* PERF_PLAN phase 8: a firing position is chosen only on the unit's timeslice (one unit per tick, after 15 ticks of waiting, actors.c:1381).
 * Every unit starved: the next ticks hand the slice to actor slot 0, 1, 2 ... one per tick. */
static void starve(void) {
    memset(state.service, 200, state.rows);   /* the table ai_reset sized to the campaign's rows */
    state.service_now = 0;
}

static int dead_events;
static void count_dead_event(void *user, unsigned kind, uint32_t id, const float pos[3], const float target[3]) {
    (void)user; (void)id; (void)pos; (void)target;
    if (kind == GP_EVENT_ACTOR_DEAD) dead_events++;
}

/* WP7 movement stubs: a flat floor with an optional wall at x = wall_x (a move into it makes no progress and reports blocked). */
static float wall_x = 1.0e9f;
static float stub_trace(void *user, const float a[3], const float b[3], float radius) {
    (void)user; (void)a; (void)b; (void)radius;
    return 1.0f;
}
static int stub_move(void *user, float pos[3], const float delta[3]) {
    (void)user;
    if (pos[0] + delta[0] > wall_x) return 1;
    for (int k = 0; k < 3; k++) pos[k] += delta[k];
    return 0;
}
static float stub_ai_trace(void *user, const float a[3], const float b[3]) { (void)user; (void)a; (void)b; return 1.0f; }
/* a body that cannot walk toward +x (a wall) but can go every other way */
static int board_mode;                 /* work item E: what the level's board_dest answers (0 no walk, 1 a walk with a spot, 2 a walk without a spot yet) */
static float board_spot[3];
static int stub_board_dest(void *user, uint32_t spawn, float dest[3]) {
    (void)user;
    if (spawn != 2 || board_mode == 0) return 0;
    if (board_mode == 1) memcpy(dest, board_spot, sizeof(board_spot));
    return board_mode;
}
static float stub_body_trace(void *user, const float a[3], const float b[3]) { (void)user; return b[0] > a[0] + 0.01f ? 0.0f : 1.0f; }
static float danger_zone[7];           /* the vehicle danger zone the level answers: origin, velocity (wu/tick), radius */
static int danger_on;
static int stub_vehicle_danger(void *user, const float pos[3], float out[7]) { (void)user; (void)pos; if (!danger_on) return 0; memcpy(out, danger_zone, sizeof(danger_zone)); return 1; }
static unsigned dive_clip_ticks;        /* the length of every dive / evade clip the stub ops answer (0: the actor has none) */
static unsigned stub_dive_ticks(void *user, int slot, unsigned kind) { (void)user; (void)slot; (void)kind; return dive_clip_ticks; }
static int stub_dive_motion(void *user, int slot, unsigned kind, unsigned frame, float out[3]) { (void)user; (void)slot; (void)kind; (void)frame; out[0] = out[1] = out[2] = 0.0f; return 1; }
static const gameplay_dive_ops_t stub_dive_ops = { stub_dive_ticks, stub_dive_motion, NULL };
#if !defined(AI_GREN_STAGGER) || AI_GREN_STAGGER
static int body_probes;   /* #122 F-GRENADE-STAGGER: the body probes of a tick */
static float count_body_trace(void *user, const float a[3], const float b[3]) { body_probes++; return stub_body_trace(user, a, b); }
#endif
/* #656: the cheap grenade walk test. A wall toward +x for a level ray; a floor under every end but those with y > 4 */
static float wall_east_trace(void *user, const float a[3], const float b[3]) {
    (void)user;
    if (b[2] < a[2] - 1.0f) return b[1] > 4.0f ? 1.0f : 0.5f;
    return b[0] > a[0] + 0.01f ? 0.0f : 1.0f;
}
static int away(const gameplay_actor_t *m) { return m->goal_valid && fabsf(m->goal[0] - 3.25f) < 1e-3f; }   /* the grenade test's walk-off goal: 2.25 + 3.5 + 1 west of a grenade at x 10 */
static const gameplay_world_t stub_world = { .trace = stub_trace, .move = stub_move };
static const float far_feet[3] = { 0.0f, 100.0f, 0.0f };

static float yaw_between(float a, float b) {
    float d = fmodf(a - b, 6.2831853f);
    if (d > 3.14159265f) d -= 6.2831853f;
    if (d < -3.14159265f) d += 6.2831853f;
    return fabsf(d);
}

/* ---- J2b: the Jackal's active cover seeking and its cower (docs/archive/feature/ENEMY_BEHAVIOUR.md "J2b"; actions.c:1777-1859, :2170-2218, :4408-4431, action_flee.c:149-260,
 * :450-764, action_guard.c:271-350, actor_type_jackal.c:93-129), against the b30 weapons.bin v7 defense rows. Runs last: it loads the weapon tables. ---- */
#ifndef JACKAL_COVER
#define JACKAL_COVER 1
#endif
#if defined(JACKAL_PANIC) && !JACKAL_PANIC
#define JACKAL_PANIC_ON 0
#else
#define JACKAL_PANIC_ON 1
#endif
static float cover_wall = 2.0f;   /* a spot is hidden from the target when its y is at least this */
static float cover_los(void *user, const float a[3], const float b[3]) { (void)user; (void)b; return a[1] >= cover_wall ? 0.0f : 1.0f; }
static const ai_encounter_t cover_encounters[] = { { 0, 1, 0, 1, 0, 4, 0, 0 } };
static const ai_squad_t cover_squads[] = { { 0, -1, 0, 0.0f, AI_STATE_NONE, 0, 0, { 0xF, 0xF, 0xF, 0xF, 0xF, 0xF, 0 } } };
static const ai_platoon_t cover_platoons[] = { { 0, AI_RULE_NEVER, 0, 0 } };
static const ai_position_t cover_positions[] = {
    { { 1, 0, 0 }, 0, 0, 0 },    /* 0: in the open, nearest */
    { { 2, 3, 0 }, 0, 0, 0 },    /* 1: hidden, 3.6 wu: the cover spot */
    { { 0, 7, 0 }, 0, 0, 0 },    /* 2: hidden but 7 wu off, past the 6 wu search */
    { { -2, 4, 0 }, 0, 0, 0 },   /* 3: hidden, 4.5 wu: the second choice */
};
static int cover_variant(float min_crouch) {
    for (unsigned i = 0; i < wpn_variant_count(); i++) {
        const wpn_ai_fire_t *f = wpn_ai_fire_at(i);
        const wpn_defense_t *df = wpn_defense_of(f);
        if (f->gp_kind == GP_JACKAL && df && fabsf(df->min_crouch_time - min_crouch) < 1e-4f) return (int)i;
    }
    return -1;
}
static ai_data_t cover_data(void) {
    ai_data_t d;
    memset(&d, 0, sizeof(d));
    d.storage = (void *)1;
    d.encounter_count = 1; d.squad_count = 1; d.platoon_count = 1; d.position_count = 4;
    d.encounters = cover_encounters; d.squads = cover_squads; d.platoons = cover_platoons; d.positions = cover_positions;
    return d;
}
/* one Jackal of `variant` at the origin, engaged with the player 10 wu off (seen 1 s ago, not this sense pass), shield and recent body damage given */
static gameplay_actor_t *cover_setup_kind(const ai_data_t *d, int variant, unsigned kind, float shield, float recent);
static gameplay_actor_t *cover_setup(const ai_data_t *d, int variant, float shield, float recent) { return cover_setup_kind(d, variant, GP_JACKAL, shield, recent); }
static gameplay_actor_t *cover_setup_kind(const ai_data_t *d, int variant, unsigned kind, float shield, float recent) {
    memset(&campaign, 0, sizeof(campaign));
    memset(spawns, 0, sizeof(spawns));
    spawns[0].id = 0; campaign.state.spawn_active[0] = 1u;
    campaign.spawns = spawns; campaign.spawn_count = 1;
    gameplay_init(&game, 1, 1);
    const float at[3] = { 0, 0, 0 };
    int slot = gameplay_spawn(&game, 0, 0, 1, (uint8_t)kind, GP_COVENANT, at, 3.14159f);
    CHECK(slot == 0 && gameplay_set_actor_variant(&game, slot, variant) == 1 && game.actors[slot].vlink == GP_VLINK_LINKED);
    CHECK(ai_reset(&state, &campaign, d) == 0);
    gameplay_actor_t *a = &game.actors[slot];
    game.player_pos[0] = -10.0f; game.player_pos[1] = 0.0f; game.player_pos[2] = 0.0f;
    a->target = -1; a->last_seen = 1.0f;
    a->last_target[0] = -10.0f; a->last_target[1] = 0.0f; a->last_target[2] = 0.5f;
    a->shield = shield * a->max_shield; a->recent_body_damage = recent;
    cover_wall = 2.0f;
    return a;
}
static void cover_slice(const ai_data_t *d, const ai_world_t *w) { starve(); ai_update(&state, d, &campaign, &game, w); }
static int cover_walk(const ai_data_t *d, const ai_world_t *w, gameplay_actor_t *a, int max) {   /* ticks until it cowers, -1 never */
    for (int i = 0; i < max; i++) {
        ai_update(&state, d, &campaign, &game, w); walk(0.2f);
        if (a->dcrouch & GP_DCROUCH_COWER) return i;
    }
    return -1;
}
static void jackal_cover(void) {
    if (weapon_defs_load_file("assets_build/b30/weapons.bin") != 0) { puts("SKIP jackal cover: no assets_build/b30/weapons.bin"); return; }
    int minor = cover_variant(1.0f), major = cover_variant(3.0f);
    if (minor < 0 || major < 0) { puts("SKIP jackal cover: the b30 weapons.bin has no v7 Jackal defense rows"); return; }
    const wpn_defense_t *dM = wpn_defense_of(wpn_ai_fire_at((unsigned)major)), *dm = wpn_defense_of(wpn_ai_fire_at((unsigned)minor));
    CHECK(fabsf(dM->hide_shield_fraction - 0.1f) < 1e-5f && fabsf(dM->emerge_attack - 0.75f) < 1e-5f && fabsf(dM->cover_damage_threshold - 0.1f) < 1e-5f &&
          dM->max_seek_cover_distance == 0.0f);   /* the jackal major actr */
    CHECK(fabsf(dm->hide_shield_fraction - 0.8f) < 1e-5f && dm->emerge_attack == 0.0f && dm->emerge_pursue == 0.0f);   /* the minor never holds a cower */
    ai_data_t d = cover_data();
    ai_world_t w = { NULL, NULL, cover_los, NULL, NULL, NULL };

    /* the major, shield 5% (<= 0.1), hit hard: on its timeslice it takes the nearest hidden spot within 6 wu, walks there and cowers */
    gameplay_actor_t *a = cover_setup(&d, major, 0.05f, 0.5f);
    cover_slice(&d, &w);
    if (!JACKAL_COVER) {   /* the kill switch: no cover, whatever the data says */
        for (int i = 0; i < 60; i++) cover_slice(&d, &w);
        CHECK(!(a->dcrouch & (GP_DCROUCH_SEEK | GP_DCROUCH_COWER)));
        return;
    }
    CHECK((a->dcrouch & GP_DCROUCH_SEEK) && state.unit[0].position == 1);
    CHECK(cover_walk(&d, &w, a, 120) >= 0);
    CHECK(!(a->dcrouch & GP_DCROUCH_SEEK) && fabsf(a->pos[0] - 2.0f) < 0.31f && fabsf(a->pos[1] - 3.0f) < 0.31f && !a->goal_valid);
    for (int i = 0; i < 40; i++) { ai_update(&state, &d, &campaign, &game, &w); walk(0.2f); }
    CHECK((a->dcrouch & GP_DCROUCH_COWER) && !a->goal_valid && (a->ai_flags & GP_AI_HOLD));   /* shield under 0.75: it stays down */
    a->last_seen = 2.0f;   /* the target sees it (or hits it): can_stop_guarding at combat_status >= 6 -> the fight */
    ai_update(&state, &d, &campaign, &game, &w);
    CHECK(!(a->dcrouch & GP_DCROUCH_COWER));

    /* emerging: the shield back at the attack fraction ends the cower */
    a = cover_setup(&d, major, 0.05f, 0.5f);
    cover_slice(&d, &w);
    CHECK(cover_walk(&d, &w, a, 120) >= 0);
    a->shield = 0.74f * a->max_shield;
    ai_update(&state, &d, &campaign, &game, &w);
    CHECK(a->dcrouch & GP_DCROUCH_COWER);
    a->shield = 0.76f * a->max_shield;
    ai_update(&state, &d, &campaign, &game, &w);
    CHECK(!(a->dcrouch & GP_DCROUCH_COWER));

    /* the minor seeks cover at 80% shield and, its emerge fractions 0, stops cowering the tick after it arrives */
    a = cover_setup(&d, minor, 0.5f, 0.5f);
    cover_slice(&d, &w);
    CHECK(a->dcrouch & GP_DCROUCH_SEEK);
    CHECK(cover_walk(&d, &w, a, 120) >= 0);
    ai_update(&state, &d, &campaign, &game, &w);
    CHECK(!(a->dcrouch & (GP_DCROUCH_SEEK | GP_DCROUCH_COWER)));

    /* the gates: shield above the hide fraction; recent body damage under the cover damage threshold (the attempt still stamps the 30 tick retry) */
    a = cover_setup(&d, major, 0.2f, 0.5f);
    cover_slice(&d, &w);
    CHECK(!(a->dcrouch & GP_DCROUCH_SEEK));
    a = cover_setup(&d, major, 0.05f, 0.05f);
    cover_slice(&d, &w);
    CHECK(!(a->dcrouch & GP_DCROUCH_SEEK) && state.cover_last[0] == state.tick);
    a->recent_body_damage = 0.5f;
    cover_slice(&d, &w);
    CHECK(!(a->dcrouch & GP_DCROUCH_SEEK));   /* within 30 ticks of the last attempt */
    for (int i = 0; i < 30; i++) ai_update(&state, &d, &campaign, &game, &w);
    cover_slice(&d, &w);
    CHECK(a->dcrouch & GP_DCROUCH_SEEK);

    /* no hidden spot in range: OpenCE's panic (J2c, type 4, forced, tests jackal_panic); with JACKAL_PANIC 0 it fights on */
    a = cover_setup(&d, major, 0.05f, 0.5f);
    cover_wall = 100.0f;
    cover_slice(&d, &w);
    CHECK(JACKAL_PANIC_ON ? (a->dcrouch & (GP_DCROUCH_SEEK | GP_DCROUCH_PANIC)) == (GP_DCROUCH_SEEK | GP_DCROUCH_PANIC) && state.panic[0].type == AI_PANIC_NO_COVER
                          : !(a->dcrouch & GP_DCROUCH_SEEK));

    /* on the way, a spot the target can see is given up for the next hidden one; none left: back to the fight */
    a = cover_setup(&d, major, 0.05f, 0.5f);
    cover_slice(&d, &w);
    CHECK(state.unit[0].position == 1);
    cover_wall = 3.5f;   /* spot 1 (y 3) is in sight now, spot 3 (y 4) is not */
    cover_slice(&d, &w);
    CHECK((a->dcrouch & GP_DCROUCH_SEEK) && state.unit[0].position == 3);
    cover_wall = 100.0f;
    cover_slice(&d, &w);
    CHECK(!(a->dcrouch & (GP_DCROUCH_SEEK | GP_DCROUCH_COWER)));
    puts("jackal cover: checked");
}

/* ---- J2c: the Jackal's panic (docs/archive/feature/ENEMY_BEHAVIOUR.md "J2c"; actions.c:1104-1256 the panic stimuli, :1707-1775 the transition, :3688-3711 try_to_panic,
 * actor_stimulus.c:698-771 the killed friend / leader, :1068-1097 the maneuver, action_flee.c panic mode, actor_firing_position.c:1405-1496 pre_evaluator_panic,
 * action_guard.c:271-350, :598-656 the panicked cower), on the J2b fixture (cover_setup: spot 2, 7 wu off and hidden, is the best panic spot) ---- */
#ifndef JACKAL_PANIC
#define JACKAL_PANIC 1
#endif
static const ai_platoon_t flee_platoons[] = { { AI_PLATOON_FLEE_UPON_MANEUVER, AI_RULE_NEVER, 0, 0 } };
#define PANIC_FLEE (GP_DCROUCH_SEEK | GP_DCROUCH_PANIC)
#define PANIC_COWER (GP_DCROUCH_COWER | GP_DCROUCH_PANIC)
static int panic_variant(unsigned kind) {
    for (unsigned i = 0; i < wpn_variant_count(); i++) if (wpn_ai_fire_at(i)->gp_kind == kind) return (int)i;
    return -1;
}
static int panic_spawn(int variant, uint32_t id, unsigned kind, const float at[3]) {
    int slot = gameplay_spawn(&game, id, 0, 1, (uint8_t)kind, GP_COVENANT, at, 0.0f);
    if (slot >= 0) gameplay_set_actor_variant(&game, slot, variant);
    return slot;
}
static void panic_kill(int slot, int16_t source) { if (slot < 0 || slot >= GP_MAX_ACTORS) return; game.actors[slot].state = GP_DEAD; game.actors[slot].health = 0.0f; game.actors[slot].death_source = source; }
static int panic_cower_walk(const ai_data_t *d, const ai_world_t *w, gameplay_actor_t *a, int max) {   /* ticks until it cowers panicked, -1 never */
    for (int i = 0; i < max; i++) {
        ai_update(&state, d, &campaign, &game, w); walk(0.2f);
        if ((a->dcrouch & PANIC_COWER) == PANIC_COWER) return i;
    }
    return -1;
}
static void jackal_panic(void) {
    int minor = cover_variant(1.0f), major = cover_variant(3.0f), elite = panic_variant(GP_ELITE);
    if (minor < 0 || major < 0 || elite < 0) { puts("SKIP jackal panic: the b30 weapons.bin has no v7 Jackal defense rows"); return; }
    const wpn_defense_t *dM = wpn_defense_of(wpn_ai_fire_at((unsigned)major)), *dm = wpn_defense_of(wpn_ai_fire_at((unsigned)minor));
    if (!dM->leader_kind) { puts("SKIP jackal panic: the b30 weapons.bin predates the J2c leader byte (re-export it)"); return; }
    CHECK(dM->leader_kind == GP_ELITE + 1 && dm->leader_kind == GP_ELITE + 1 && fabsf(dM->panic_damage_threshold - 0.8f) < 1e-5f &&
          fabsf(dm->panic_damage_threshold - 0.2f) < 1e-5f && fabsf(dm->leader_panic_chance - 0.4f) < 1e-5f && fabsf(dm->friend_panic_chance - 0.2f) < 1e-5f &&
          dM->cower_time[0] == 4.0f && dM->cower_time[1] == 6.0f);   /* the jackal actrs */
    ai_data_t d = cover_data();
    ai_world_t w = { NULL, NULL, cover_los, NULL, NULL, NULL };

    /* panic from damage (type 1, not forced): hit this decision with recent body damage over the threshold; the shield is full, so no cover seeking */
    gameplay_actor_t *a = cover_setup(&d, major, 1.0f, 0.9f);
    a->dcrouch |= GP_DCROUCH_DAMAGED;
    ai_update(&state, &d, &campaign, &game, &w);
    if (!JACKAL_PANIC) {   /* the kill switch: no panic, whatever the data says */
        CHECK(!(a->dcrouch & (GP_DCROUCH_PANIC | GP_DCROUCH_SEEK)) && !(a->dcrouch & GP_DCROUCH_DAMAGED));
        a = cover_setup(&d, major, 0.05f, 0.5f);
        cover_wall = 6.5f;   /* no cover within 6 wu: J2b alone fights on */
        cover_slice(&d, &w);
        CHECK(!(a->dcrouch & (GP_DCROUCH_PANIC | GP_DCROUCH_SEEK)));
        puts("jackal panic: kill switch checked");
        return;
    }
    CHECK((a->dcrouch & PANIC_FLEE) == PANIC_FLEE && state.panic[0].type == 1 && state.panic[0].forced == 0 && state.unit[0].position == 2);
    CHECK(!(a->dcrouch & GP_DCROUCH_DAMAGED));   /* the stimulus lasts one decision */
    int t = panic_cower_walk(&d, &w, a, 200);
    CHECK(t >= 0 && fabsf(a->pos[1] - 7.0f) < 0.31f && state.panic[0].cower >= 119 && state.panic[0].cower <= 180);   /* rand(4, 6) s */
    unsigned left = state.panic[0].cower;
    for (int i = 0; i < 60; i++) ai_update(&state, &d, &campaign, &game, &w);
    CHECK((a->dcrouch & PANIC_COWER) == PANIC_COWER && (unsigned)state.panic[0].cower + 60u == left);   /* counts down; the emerge rule is not for a panicked cower */
    for (int i = 0; i < 125; i++) ai_update(&state, &d, &campaign, &game, &w);
    CHECK(!(a->dcrouch & (GP_DCROUCH_COWER | GP_DCROUCH_PANIC)) && state.unit[0].discarded[0] == 0 && state.unit[0].avoid == 2);   /* over: its spot discarded */
    /* under the threshold, or not hit this decision: no panic */
    a = cover_setup(&d, minor, 1.0f, 0.15f);
    a->dcrouch |= GP_DCROUCH_DAMAGED;
    ai_update(&state, &d, &campaign, &game, &w);
    CHECK(!(a->dcrouch & GP_DCROUCH_PANIC));
    a = cover_setup(&d, minor, 1.0f, 0.9f);
    ai_update(&state, &d, &campaign, &game, &w);
    CHECK(!(a->dcrouch & GP_DCROUCH_PANIC));
    /* a panicked cower ends early when the target sees it (can_stop_guarding at combat_status >= 6) */
    a = cover_setup(&d, major, 1.0f, 0.9f);
    a->dcrouch |= GP_DCROUCH_DAMAGED;
    CHECK(panic_cower_walk(&d, &w, a, 200) >= 0);
    a->last_seen = 2.0f;
    ai_update(&state, &d, &campaign, &game, &w);
    CHECK(!(a->dcrouch & (GP_DCROUCH_COWER | GP_DCROUCH_PANIC)));

    /* J2b's no-cover fallback: type 4, forced: 6 s of running from spot to spot, no cower before */
    if (JACKAL_COVER) {
    a = cover_setup(&d, major, 0.05f, 0.5f);
    cover_wall = 6.5f;   /* spots 1 and 3 in sight; spot 2 hidden but past the 6 wu cover search, inside the 15 wu panic search */
    cover_slice(&d, &w);
    CHECK((a->dcrouch & PANIC_FLEE) == PANIC_FLEE && state.panic[0].type == AI_PANIC_NO_COVER && state.panic[0].forced == AI_PANIC_FORCED_TICKS && state.unit[0].position == 2);
    int cowered = -1;
    for (int i = 0; i < 400 && cowered < 0; i++) {
        ai_update(&state, &d, &campaign, &game, &w); walk(0.2f);
        if (a->dcrouch & GP_DCROUCH_COWER) cowered = i;
    }
    CHECK(cowered >= AI_PANIC_FORCED_TICKS - 2);   /* forced: on arrival it takes another spot until the 6 s are out */
    }

    /* the failure stamp: a flee whose spots all go in sight is unable to flee; a new panic waits 7 ticks */
    a = cover_setup(&d, major, 1.0f, 0.9f);
    a->dcrouch |= GP_DCROUCH_DAMAGED;
    ai_update(&state, &d, &campaign, &game, &w);
    CHECK((a->dcrouch & PANIC_FLEE) == PANIC_FLEE);
    cover_wall = 100.0f;
    cover_slice(&d, &w);
    CHECK(!(a->dcrouch & PANIC_FLEE) && state.panic[0].flee_failed == state.tick + 1);
    cover_wall = 2.0f;
    a->dcrouch |= GP_DCROUCH_DAMAGED;
    ai_update(&state, &d, &campaign, &game, &w);
    CHECK(!(a->dcrouch & GP_DCROUCH_PANIC));
    for (int i = 0; i < 7; i++) ai_update(&state, &d, &campaign, &game, &w);
    a->dcrouch |= GP_DCROUCH_DAMAGED;
    ai_update(&state, &d, &campaign, &game, &w);
    CHECK((a->dcrouch & PANIC_FLEE) == PANIC_FLEE);

    /* a stuck delayed projectile (type 10, blind, forced): it panics at once, stays forced while the projectile hangs on it, and the flee ends when it is gone */
    a = cover_setup(&d, major, 1.0f, 0.0f);
    gameplay_projectile_t *pr = &game.projectiles[0];
    memset(pr, 0, sizeof(*pr));
    pr->active = 1; pr->flags = GP_PF_ATTACHED | GP_PF_WILL_SUPER; pr->attached = 0; pr->action = GP_PA_NONE; pr->target = pr->ignore = pr->owner = GP_TARGET_NONE;
    ai_update(&state, &d, &campaign, &game, &w);
    CHECK((a->dcrouch & PANIC_FLEE) == PANIC_FLEE && state.panic[0].type == AI_PANIC_ATTACHED);
    for (int i = 0; i < 30; i++) { ai_update(&state, &d, &campaign, &game, &w); walk(0.2f); }
    CHECK((a->dcrouch & PANIC_FLEE) == PANIC_FLEE && state.panic[0].forced == AI_PANIC_FORCED_TICKS);
    pr->active = 0;
    ai_update(&state, &d, &campaign, &game, &w);
    CHECK((a->dcrouch & PANIC_COWER) == PANIC_COWER);

    /* the leader killed (type 8, forced): an Elite of its faction dies within its range; the minor's chance is 0.4 */
    int fled = 0, far_fled = 0;
    for (int trial = 0; trial < 100; trial++) {
        a = cover_setup(&d, minor, 1.0f, 0.0f);
        game.rng = 0x1234567u + (uint32_t)trial * 7919u; for (int r = 0; r < 16; r++) (void)gameplay_random(&game);   /* past the xorshift's first, seed-like outputs */
        const float near[3] = { 3, 0, 0 }, far[3] = { 25, 0, 0 };
        int e = panic_spawn(elite, 1, GP_ELITE, trial & 1 ? far : near);
        ai_update(&state, &d, &campaign, &game, &w);
        panic_kill(e, -1);
        ai_update(&state, &d, &campaign, &game, &w);
        if (trial & 1) far_fled += (a->dcrouch & GP_DCROUCH_PANIC) != 0;
        else if ((a->dcrouch & PANIC_FLEE) == PANIC_FLEE && state.panic[0].type == AI_PANIC_LEADER_KILLED && state.panic[0].forced) fled++;
    }
    CHECK(fled >= 8 && fled <= 32 && far_fled == 0);   /* about 0.4 of 50 near; none 25 wu off */
    printf("jackal panic: leader killed near %d / 50\n", fled);

    /* a friend killed within 8 wu (type 3, not forced) by the target it sees facing it; the chance is 0.2 */
    int friend_fled = 0, unfaced = 0;
    for (int trial = 0; trial < 100; trial++) {
        a = cover_setup(&d, major, 1.0f, 0.0f);
        game.rng = 0x7654321u + (uint32_t)trial * 104729u; for (int r = 0; r < 16; r++) (void)gameplay_random(&game);   /* past the xorshift's first, seed-like outputs */
        a->last_seen = 2.0f;   /* it sees the player */
        const float aim[3] = { trial & 1 ? -1.0f : 1.0f, 0, 0 };   /* odd trials: the player looks away */
        gameplay_set_player_aim(&game, aim);
        const float at[3] = { 0, -3, 0 };
        int f = panic_spawn(minor, 1, GP_JACKAL, at);
        ai_update(&state, &d, &campaign, &game, &w);
        panic_kill(f, -1);
        ai_update(&state, &d, &campaign, &game, &w);
        if (trial & 1) unfaced += (a->dcrouch & GP_DCROUCH_PANIC) != 0;
        else if ((a->dcrouch & PANIC_FLEE) == PANIC_FLEE && state.panic[0].type == AI_PANIC_FRIEND_KILLED) friend_fled++;
    }
    CHECK(friend_fled >= 2 && friend_fled <= 20 && unfaced == 0);   /* about 0.2 of 50 */
    printf("jackal panic: friend killed %d / 50\n", friend_fled);

    /* the platoon flagged flee upon maneuvering retreats (ai_retreat): its Jackal panics (type 6, forced) */
    ai_data_t fd = cover_data();
    fd.platoons = flee_platoons;
    a = cover_setup(&fd, major, 1.0f, 0.0f);
    ai_op(&state, &fd, &campaign, &game, AI_OP_RETREAT, 0x00000000u, 0, 0);
    ai_update(&state, &fd, &campaign, &game, &w);
    CHECK((a->dcrouch & PANIC_FLEE) == PANIC_FLEE && state.panic[0].type == AI_PANIC_PLATOON && state.panic[0].forced);
    a = cover_setup(&d, major, 1.0f, 0.0f);
    ai_op(&state, &d, &campaign, &game, AI_OP_RETREAT, 0x00000000u, 0, 0);
    ai_update(&state, &d, &campaign, &game, &w);
    CHECK(!(a->dcrouch & GP_DCROUCH_PANIC));   /* an unflagged platoon does not */
    puts("jackal panic: checked");
}

/* ---- F-GRUNT-PANIC: the Grunt's and the Elite's panic (actor_type_grunt.c:62-103, actor_type_elite.c:70-76; actions.c:1707-1775), against the weapons.bin the export writes with
 * their danger / low shields rows (tools/assets/export_weapons.py PANIC_ACTRS). A bin from before F-GRUNT-PANIC skips. ---- */
static int kind_variant(unsigned kind) {
    for (unsigned i = 0; i < wpn_variant_count(); i++) {
        const wpn_ai_fire_t *f = wpn_ai_fire_at(i);
        const wpn_defense_t *df = wpn_defense_of(f);
        if (f->gp_kind == kind && df && df->crouch_type != WPN_CROUCH_HIDE_BEHIND_SHIELD) return (int)i;
    }
    return -1;
}
static void stuck_grenade(void) {
    gameplay_projectile_t *pr = &game.projectiles[0];
    memset(pr, 0, sizeof(*pr));
    pr->active = 1; pr->flags = GP_PF_ATTACHED | GP_PF_WILL_SUPER; pr->attached = 0; pr->action = GP_PA_NONE; pr->target = pr->ignore = pr->owner = GP_TARGET_NONE;
}
static void grunt_panic(void) {
    int grunt = kind_variant(GP_GRUNT), elite = kind_variant(GP_ELITE);
    if (grunt < 0 || elite < 0) { puts("SKIP grunt panic: the b30 weapons.bin has no Grunt / Elite defense rows (re-export it)"); return; }
    const wpn_defense_t *dg = wpn_defense_of(wpn_ai_fire_at((unsigned)grunt)), *de = wpn_defense_of(wpn_ai_fire_at((unsigned)elite));
    CHECK(dg->crouch_type == WPN_CROUCH_DANGER && de->crouch_type == WPN_CROUCH_LOW_SHIELDS && dg->leader_kind == GP_ELITE + 1 && fabsf(dg->panic_damage_threshold - 0.2f) < 1e-5f);
    ai_data_t d = cover_data();
    ai_world_t w = { NULL, NULL, cover_los, NULL, NULL, NULL };
    gameplay_actor_t *a = cover_setup_kind(&d, grunt, GP_GRUNT, 1.0f, 0.9f);
    CHECK(gameplay_actor_defense(a) == NULL && gameplay_actor_panic_defense(a) == dg && a->kind == GP_GRUNT);   /* no shield crouch, a panic row */

    /* damage over the threshold (type 1, not forced): it flees to the hidden spot (no Elite near), then cowers panicked for rand(cowering time) */
    a->dcrouch |= GP_DCROUCH_DAMAGED;
    ai_update(&state, &d, &campaign, &game, &w);
    CHECK((a->dcrouch & PANIC_FLEE) == PANIC_FLEE && state.panic[0].type == 1 && state.panic[0].forced == 0 && state.unit[0].position == 2);
    int t = panic_cower_walk(&d, &w, a, 300);
    CHECK(t >= 0 && fabsf(a->pos[1] - 7.0f) < 0.31f && state.panic[0].cower + 1u >= (unsigned)(dg->cower_time[0] * 30.0f) && state.panic[0].cower <= (unsigned)(dg->cower_time[1] * 30.0f));
    for (int i = 0; i < 40; i++) ai_update(&state, &d, &campaign, &game, &w);
    CHECK((a->dcrouch & PANIC_COWER) == PANIC_COWER);   /* the cower holds; no shield rule ends it */
    for (int i = 0; i < 400; i++) ai_update(&state, &d, &campaign, &game, &w);
    CHECK(!(a->dcrouch & (GP_DCROUCH_COWER | GP_DCROUCH_SEEK)));   /* the count ran out: it fights again */

    /* an Elite within 8 wu (area_friends_by_type): a damage panic (type 1 < 7) only shouts; 20 wu off it flees; a stuck grenade (type 10, forced) flees whatever stands near */
    for (int pass = 0; pass < 3; pass++) {
        a = cover_setup_kind(&d, grunt, GP_GRUNT, 1.0f, 0.9f);
        const float ep[3] = { pass == 1 ? 20.0f : 5.0f, 5.0f, 0 };
        CHECK(panic_spawn(elite, 1, GP_ELITE, ep) == 1);
        a->dcrouch |= GP_DCROUCH_DAMAGED;
        if (pass == 2) stuck_grenade(); else memset(&game.projectiles[0], 0, sizeof(game.projectiles[0]));
        ai_update(&state, &d, &campaign, &game, &w);
        if (pass == 0) CHECK(!(a->dcrouch & (GP_DCROUCH_PANIC | GP_DCROUCH_SEEK)));
        if (pass == 1) CHECK((a->dcrouch & PANIC_FLEE) == PANIC_FLEE && state.panic[0].type == 1);
        if (pass == 2) CHECK((a->dcrouch & PANIC_FLEE) == PANIC_FLEE && state.panic[0].type == AI_PANIC_ATTACHED);
    }
    /* a fleeing Grunt with an Elite close (under 3 wu) is done fleeing: it cowers where it stands */
    a = cover_setup_kind(&d, grunt, GP_GRUNT, 1.0f, 0.9f);
    a->dcrouch |= GP_DCROUCH_DAMAGED;
    ai_update(&state, &d, &campaign, &game, &w);
    CHECK((a->dcrouch & PANIC_FLEE) == PANIC_FLEE);
    const float close[3] = { 1.0f, 1.0f, 0 };
    CHECK(panic_spawn(elite, 1, GP_ELITE, close) == 1);
    ai_update(&state, &d, &campaign, &game, &w);
    CHECK((a->dcrouch & PANIC_COWER) == PANIC_COWER);

    /* the Elite: damage never panics it (minimum type 9), a stuck grenade does, and a berserk Elite does not */
    for (int pass = 0; pass < 3; pass++) {
        a = cover_setup_kind(&d, elite, GP_ELITE, 1.0f, 0.95f);
        CHECK(gameplay_actor_defense(a) == NULL && gameplay_actor_panic_defense(a) == de);
        a->dcrouch |= GP_DCROUCH_DAMAGED;
        if (pass == 2) a->ping_flags |= GP_UNIT_BERSERK;
        if (pass) stuck_grenade(); else memset(&game.projectiles[0], 0, sizeof(game.projectiles[0]));
        ai_update(&state, &d, &campaign, &game, &w);
        if (pass == 1) CHECK((a->dcrouch & PANIC_FLEE) == PANIC_FLEE && state.panic[0].type == AI_PANIC_ATTACHED && state.panic[0].forced);
        else CHECK(!(a->dcrouch & (GP_DCROUCH_PANIC | GP_DCROUCH_SEEK)));
    }
    /* the leader killed (type 8 >= the Grunt's force type 7): an Elite dying within range sends the Grunt fleeing though another Elite stands near (chance 1.0) */
    int fled = 0;
    for (int trial = 0; trial < 100; trial++) {
        a = cover_setup_kind(&d, grunt, GP_GRUNT, 1.0f, 0.0f);
        game.rng = 0x1234567u + (uint32_t)trial * 7919u; for (int r = 0; r < 16; r++) (void)gameplay_random(&game);
        const float n1[3] = { 3, 0, 0 }, n2[3] = { 4, 1, 0 };
        int e = panic_spawn(elite, 1, GP_ELITE, n1);
        panic_spawn(elite, 2, GP_ELITE, n2);
        ai_update(&state, &d, &campaign, &game, &w);
        panic_kill(e, -1);
        ai_update(&state, &d, &campaign, &game, &w);
        if ((a->dcrouch & PANIC_FLEE) == PANIC_FLEE && state.panic[0].type == AI_PANIC_LEADER_KILLED && state.panic[0].forced) fled++;
    }
    CHECK(fabsf(dg->leader_panic_chance - 1.0f) < 1e-5f && fled == 100);   /* the Grunt actrs: leader killed panic chance 1 */
    printf("grunt panic: leader killed %d / 100\n", fled);
    puts("grunt panic: checked");
}

/* ---- F-GRUNT-GRENADE: the Grunt (grenade stimulus seek cover) throws when perceived_danger passes the actr's attacking evasion threshold (actions.c:4321-4332,
 * actor_perception.c:3361-3411), never in a panicked flee. The player aims at it from 4 wu: shooting 1.6, quiet 0.7 (below the 1.1 / 1.3 limits). ---- */
static int grenade_variant(void) {
    for (unsigned i = 0; i < wpn_variant_count(); i++) {
        const wpn_ai_fire_t *f = wpn_ai_fire_at(i);
        const wpn_defense_t *df = wpn_defense_of(f);
        if (f->gp_kind == GP_GRUNT && df && df->evasion_attacking_pc && f->grenade_stimulus > 1.5f && f->grenade_velocity > 0.0f && f->grenade_chance > 0.0f) return (int)i;
    }
    return -1;
}
static int grunt_throws(int variant, int shooting, int aiming, int panicked, unsigned *peak) {
    ai_data_t d = cover_data();
    gameplay_actor_t *a = cover_setup_kind(&d, variant, GP_GRUNT, 1.0f, 0.0f);
    {   /* the level binds the weapon tables after gameplay_init */
        const wpn_projectile_def_t *pdefs; const wpn_response_t *resp; unsigned nd, nr;
        weapon_projectile_tables(&pdefs, &nd, &resp, &nr);
        gameplay_set_projectile_defs(pdefs, nd, resp, nr);
        gameplay_set_grenade_defs(weapon_grenade(0)->projectile_def, weapon_grenade(1)->projectile_def);
    }
    a->grenades = 3; a->grenade_type = weapon_grenade(1)->projectile_def != WPN_NO_PROJECTILE ? 1 : 0;
    a->pos[0] = 0.0f; a->pos[1] = 0.0f;
    game.player_pos[0] = -4.0f; game.player_pos[1] = 0.0f; game.player_pos[2] = 0.0f;
    const float aim[3] = { aiming ? 1.0f : 0.0f, aiming ? 0.0f : 1.0f, 0.0f };
    gameplay_set_player_aim(&game, aim);
    if (panicked) a->dcrouch |= GP_DCROUCH_SEEK | GP_DCROUCH_PANIC;
    const float far_feet[3] = { -4.0f, 0.0f, 0.0f };
    unsigned top = 0;
    int before = a->grenades;
    for (int i = 0; i < 300; i++) {
        a->last_seen = 2.0f; a->target = -1;
        if (shooting) game.player_shot_tick = game.tick;
        gameplay_update(&game, GP_STEP, far_feet, &stub_world);
        if (game.gren[0].danger > top) top = game.gren[0].danger;
        if (panicked) a->dcrouch |= GP_DCROUCH_SEEK | GP_DCROUCH_PANIC;
    }
    if (peak) *peak = top;
    return before - (int)a->grenades;
}
static void grunt_grenade(void) {
    int v = grenade_variant();
    if (v < 0 || weapon_grenade(1) == NULL) { puts("SKIP grunt grenade: the b30 weapons.bin has no Grunt row with the evasion threshold (re-export it)"); return; }
    const wpn_defense_t *df = wpn_defense_of(wpn_ai_fire_at((unsigned)v));
    CHECK(df->evasion_attacking_pc >= 100 && df->evasion_attacking_pc <= 160);
    unsigned peak = 0, quiet = 0, hurt_peak = 0;
    int shot = 0, calm = 0, panic = 0;
    for (int trial = 0; trial < 6; trial++) {   /* the chance and the throw range gate it: some of the six runs throw */
        game.rng = 0x2468ace0u + (uint32_t)trial * 7919u;
        shot += grunt_throws(v, 1, 1, 0, &peak) > 0;
    }
    calm = grunt_throws(v, 0, 1, 0, &quiet);
    panic = grunt_throws(v, 1, 1, 1, &hurt_peak);
    printf("grunt grenade: limit %u, shot-at peak %u (%d / 6 threw), aimed-at only peak %u (%d), panicked flee (%d)\n", (unsigned)df->evasion_attacking_pc, peak, shot, quiet, calm, panic);
    CHECK(peak > df->evasion_attacking_pc && peak <= 170 && shot >= 1);   /* shot at: 1.6 passes the limit */
    CHECK(quiet <= 70 && calm == 0);                                       /* only aimed at: 0.7 never reaches it */
    CHECK(panic == 0);                                                     /* a panicked flee never throws */
}

/* ---- H2: a berserk Hunter's close-range charge (action_charge.c:467-510): it walks at its target until inside the upper berserk firing range (2 wu), and a calm
 * one holds where it sees its target in range (ai.c charge). Runs after jackal_panic: the b30 tables. ---- */
#ifndef HUNTER_BERSERK
#define HUNTER_BERSERK 1
#endif
static void hunter_charge(void) {
    int hunter = panic_variant(GP_HUNTER);
    if (hunter < 0 || !wpn_ai_fire_at((unsigned)hunter)->berserk_range_hi_dwu) { puts("SKIP hunter charge: no b30 hunter row with the H2 berserk bytes"); return; }
    ai_data_t d = cover_data();
    ai_world_t w = { NULL, NULL, cover_los, NULL, NULL, NULL };
    for (int pass = 0; pass < 3; pass++) {
        memset(&campaign, 0, sizeof(campaign));
        memset(spawns, 0, sizeof(spawns));
        spawns[0].id = 0; campaign.state.spawn_active[0] = 1u;
        campaign.spawns = spawns; campaign.spawn_count = 1;
        gameplay_init(&game, 1, 1);
        const float at[3] = { pass == 2 ? 1.5f : 6.0f, 0, 0 };
        int slot = panic_spawn(hunter, 0, GP_HUNTER, at);
        CHECK(slot == 0 && ai_reset(&state, &campaign, &d) == 0);
        gameplay_actor_t *a = &game.actors[slot];
        a->target = -1; a->last_seen = 2.0f; a->vis = 1;
        a->last_target[0] = 0.0f; a->last_target[1] = 0.0f; a->last_target[2] = 0.5f;
        if (pass) a->ping_flags |= GP_UNIT_BERSERK;
        cover_slice(&d, &w);
        if (pass == 0 || !HUNTER_BERSERK) { CHECK(state.unit[0].position >= 0); continue; }   /* calm (or the kill switch): it fights from a firing position, it does not charge */
        if (pass == 1) CHECK(a->goal_valid && !(a->ai_flags & GP_AI_HOLD));   /* berserk, 6 wu: it walks at the target although it sees it in range */
        if (pass == 2) CHECK(!a->goal_valid && (a->ai_flags & GP_AI_HOLD));   /* berserk, 1.5 wu: inside 2 wu it stops */
    }
    puts("hunter charge: checked");
}

/* 9c P3: ai_vehicle_encounter's target (ai_script.c :3063-3141), the rider migration rule (actors.c :1638-1675) and actor_change_encounter */
static void vehicle_encounter_checks(void) {
    ai_data_t d = data();
    int e, q;
    CHECK(!ai_vehicle_target(&d, CAMPAIGN_NONE, &e, &q) && e == -1 && q == -1);           /* NONE: the fake encounter is cleared */
    CHECK(ai_vehicle_target(&d, 0x00000000u, &e, &q) && e == 0 && q == 0);               /* an encounter: its squad 0 */
    CHECK(ai_vehicle_target(&d, 0x00000001u, &e, &q) && e == 1 && q == 0);
    CHECK(ai_vehicle_target(&d, 0x40000000u, &e, &q) && e == 0 && q == 0);               /* platoon 0 of "left": its first squad (a) */
    CHECK(ai_vehicle_target(&d, 0x40010001u, &e, &q) && e == 1 && q == 0);               /* a platoon no squad of "right" has: squad 0 */
    CHECK(ai_vehicle_target(&d, 0x80010000u, &e, &q) && e == 0 && q == 1);               /* a squad: that squad */
    CHECK(!ai_vehicle_target(&d, 0x80050000u, &e, &q) && e == -1);                        /* a squad the encounter does not have: invalid */
    CHECK(!ai_vehicle_target(&d, 0x00000007u, &e, &q) && e == -1);                        /* an encounter the scenario does not have */
    CHECK(!ai_vehicle_target(&d, 0xC0000003u, &e, &q));                                   /* a named biped's reference names no encounter */
    setup();
    ai_reset(&state, &campaign, &d);
    unsigned ue = 9, us = 9, up = 9;
    CHECK(ai_unit_group(&state, 2, &ue, &us, &up) && ue == 0 && us == 1 && up == 0);
    CHECK(!ai_unit_group(&state, 999, &ue, &us, &up));
    CHECK(ai_vehicle_should_migrate(&state, &d, 0, 1, 0));                               /* another encounter */
    CHECK(!ai_vehicle_should_migrate(&state, &d, 0, 0, 0));                              /* already there */
    CHECK(ai_vehicle_should_migrate(&state, &d, 0, 0, 1));                               /* another squad, the encounter does not follow */
    ai_change_encounter(&state, &d, &game, 0, 1, 0);
    CHECK(state.unit[0].encounter == 1 && state.unit[0].squad == 0 && state.unit[0].platoon == 0 && state.unit[0].position == -1);
    for (int k = 0; k < GP_MAX_ACTORS; k++) if (game.actors[k].occupied && game.actors[k].id == 0) CHECK(game.actors[k].encounter == 1);
    CHECK(ai_member(&state, 0, 0x00000001u) && !ai_member(&state, 0, 0x00000000u));
    ai_change_encounter(&state, &d, &game, 0, 0, 0);                                      /* back (the exit of the vehicle) */
    CHECK(state.unit[0].encounter == 0 && state.unit[0].squad == 0);
    /* follow + both squads automatic migration targets: a rider in another squad of the vehicle's encounter stays (actors.c :1658-1672) */
    ai_data_t am = d;
    am.encounters = auto_encounters; am.encounter_count = 1; am.squads = auto_squads; am.squad_count = 3; am.positions = auto_positions; am.position_count = 2;
    setup();
    for (unsigned i = 0; i < 5; i++) { spawns[i].encounter = 0; spawns[i].squad = i == 2 ? 1u : (i == 4 ? 2u : 0u); }
    ai_reset(&state, &campaign, &am);
    CHECK(ai_vehicle_should_migrate(&state, &am, 0, 0, 1));                              /* no follow yet */
    ai_op(&state, &am, &campaign, &game, AI_OP_FOLLOW, 0x00000000u, 0, 1);
    CHECK(!ai_vehicle_should_migrate(&state, &am, 0, 0, 1));                             /* squads 0 and 1 both carry the bit */
    CHECK(ai_vehicle_should_migrate(&state, &am, 0, 0, 2));                              /* squad 2 does not */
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
            CHECK(real.encounter_count == 22 && real.spawn_list_count == 230 && real.list_count > 0 && real.squad_count > 0);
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
    starve();
    ticks(&d, 3, 0.1f);
    CHECK((game.actors[0].ai_flags & GP_AI_SEATED) && !game.actors[0].goal_valid && state.unit[0].position == -1);   /* seated: no firing position chosen */
    CHECK(!(game.actors[1].ai_flags & GP_AI_SEATED) && state.unit[1].position == 1);                                 /* its neighbour still gets one */
    ai_op(&state, &d, &campaign, &game, AI_OP_BRAINDEAD, 0x00000000u, 0, 1);
    CHECK((game.actors[0].ai_flags & GP_AI_SEATED) && (game.actors[0].ai_flags & GP_AI_BRAINDEAD));                  /* a scripted order keeps the seat */
    game.actors[0].ai_flags &= (uint16_t)~GP_AI_SEATED;
    ai_op(&state, &d, &campaign, &game, AI_OP_BRAINDEAD, 0x00000000u, 0, 0);

    /* work item F: hs `ai false` (ai.c:556 ai_globals_ai_active, ai_update :1946): no update at all while off, every actor frozen (no sensing, moving or firing), and the squads' own
     * flags are back as they were when it is switched on again. A zeroed state is active (ai_initialize_for_new_map sets ai_active TRUE). */
    setup();
    ai_reset(&state, &campaign, &d);
    CHECK(!state.inactive);
    game.actors[0].pos[0] = 12;
    game.actors[1].pos[0] = 19;
    starve();
    ai_op(&state, &d, &campaign, &game, AI_OP_ACTIVE, 0, 0, 0);
    CHECK(state.inactive);
    ticks(&d, 3, 0.1f);
    CHECK((game.actors[0].ai_flags & GP_AI_BRAINDEAD) && (game.actors[1].ai_flags & GP_AI_BRAINDEAD) && !game.actors[0].goal_valid && state.unit[0].position == -1 && state.unit[1].position == -1);   /* no firing position either */
    CHECK(!(state.unit[0].flags & AI_U_BRAINDEAD));   /* the squad's own order is untouched */
    ai_op(&state, &d, &campaign, &game, AI_OP_ACTIVE, 0, 0, 1);
    CHECK(!state.inactive);
    ticks(&d, 3, 0.1f);
    CHECK(!(game.actors[0].ai_flags & GP_AI_BRAINDEAD) && !(game.actors[1].ai_flags & GP_AI_BRAINDEAD) && state.unit[0].position == 0 && state.unit[1].position == 1);   /* thawed: the squads pick their positions */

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
    starve();
    ticks(&d, 2, 0.1f);                                                             /* slot 0's slice, then slot 1's */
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

    /* ai_maneuver_enable (ai_script.c:1232): a platoon with maneuver_disable does not take its maneuver squad (encounters.c:3940) */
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

    /* AI_OP_LAND, the dropship interim (vehicles spec P-A5): a squad goes to a cutscene flag; resident, suspended and not-yet-resident units all end up on the ring */
    {
        static campaign_point_t pts[2];
        setup();
        ai_reset(&state, &campaign, &d);
        memset(pts, 0, sizeof(pts));
        pts[1].pos[0] = 100.0f; pts[1].pos[1] = 200.0f; pts[1].pos[2] = 10.0f;
        campaign.points = pts; campaign.point_count = 2;
        float before4[3]; memcpy(before4, game.actors[4].pos, 12);
        ai_land(&state, &campaign, &game, 0x80010000u, 1);                           /* left/b = spawn 2, to flag 1 */
        float at[3]; campaign_spawn_start_pos(&campaign, 2, at);
        CHECK(campaign.landing[2] == 2 && campaign.landing[0] == 0 && campaign.landing[4] == 0);
        CHECK(fabsf(game.actors[2].pos[0] - at[0]) < 1e-4f && fabsf(game.actors[2].pos[1] - at[1]) < 1e-4f && game.actors[2].pos[2] == 10.0f);
        float dx = at[0] - 100.0f, dy = at[1] - 200.0f, r = sqrtf(dx * dx + dy * dy);
        CHECK(fabsf(r - 0.9f) < 1e-3f || fabsf(r - 1.8f) < 1e-3f);                  /* on one of the two rings */
        CHECK(game.actors[4].pos[0] == before4[0] && game.actors[0].pos[0] == 0.0f);   /* nobody else moved */
        float again[3]; campaign_spawn_start_pos(&campaign, 2, again);
        CHECK(again[0] == at[0] && again[1] == at[1]);                              /* the same id, the same spot */
        float other[3]; campaign_spawn_start_pos(&campaign, 3, other);
        CHECK(other[0] == spawns[3].pos[0] && other[1] == spawns[3].pos[1]);        /* an untouched spawn starts at its row */
        /* a suspended unit: the record moves, and the unit comes back there */
        setup();
        ai_reset(&state, &campaign, &d);
        campaign.points = pts; campaign.point_count = 2;
        gameplay_suspend_actor(&game, 2);
        ai_land(&state, &campaign, &game, 0x80010000u, 1);
        campaign_spawn_start_pos(&campaign, 2, at);
        unsigned moved = 0;
        for (unsigned k = 0; k < game.persistent_count; k++) if (game.persistent[k].id == 2) moved = fabsf(game.persistent[k].pos[0] - at[0]) < 1e-4f;
        CHECK(moved);
        /* a dead unit, a flag that does not exist and a plain ai_op are left alone */
        setup();
        ai_reset(&state, &campaign, &d);
        campaign.points = pts; campaign.point_count = 2;
        campaign.state.spawn_dead[0] |= 1u << 2;
        ai_land(&state, &campaign, &game, 0x80010000u, 1);
        CHECK(campaign.landing[2] == 0);
        campaign.state.spawn_dead[0] = 0;
        ai_land(&state, &campaign, &game, 0x80010000u, 2);
        CHECK(campaign.landing[2] == 0);
        ai_op(&state, &d, &campaign, &game, AI_OP_LAND, 0x80010000u, 1, 1);        /* the generic path ignores it (ai_land needs a writable campaign) */
        CHECK(campaign.landing[2] == 0 && game.actors[2].pos[0] == 10.0f);
        campaign.landing[3] = 2; campaign_start(&campaign, 1);
        CHECK(campaign.landing[3] == 0);                                              /* a new game forgets it (campaign_start refuses a campaign with no package, but clears first) */
    }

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

    /* ---- WP7: movement (docs/PERF_NOTES.md "AI movement (WP7)") ---- */
    {
        const float turn = 5.2359878f / 30.0f;   /* 300 degrees a second, per tick */
        /* every actor moves every 30 Hz tick (ai/actors.c:4200-4243), the walk flag stays up through a shot (bipeds.c:3597-3624 reads the throttle) */
        setup();
        gameplay_actor_t *a = &game.actors[0];
        a->goal_valid = 1; a->goal[0] = 10.0f; a->goal[1] = 0.0f; a->goal[2] = 0.0f; a->yaw = 0.0f;
        int every_tick = 1;
        for (int i = 0; i < 12; i++) {
            float before = a->pos[0];
            if (i == 6) a->state = GP_ATTACK;                  /* what actor_shoot does */
            gameplay_update(&game, GP_STEP, far_feet, &stub_world);
            every_tick &= a->pos[0] > before + 0.07f && a->pos[0] < before + 0.0745f;   /* F-AI-SPEED: a marine's stand move-front clip, 2.175 wu/s = 0.0725 wu a tick (was the flat 1.0) */
            CHECK(a->moving > 0 && a->state == GP_MOVE);
        }
        CHECK(every_tick);

        /* a body facing away turns at the turning rate and does not move until it is within 30 degrees of the goal (actor_moving.c:2670) */
        setup();
        a = &game.actors[0];
        a->goal_valid = 1; a->goal[0] = 10.0f; a->goal[1] = 0.0f; a->goal[2] = 0.0f; a->yaw = 3.14159265f;
        int first_move = -1, step_ok = 1;
        float last = a->yaw;
        for (int i = 0; i < 40; i++) {
            gameplay_update(&game, GP_STEP, far_feet, &stub_world);
            step_ok &= yaw_between(a->yaw, last) <= turn + 1e-4f;
            last = a->yaw;
            if (first_move < 0 && a->pos[0] > 0.001f) first_move = i;
        }
        CHECK(step_ok);
        CHECK(first_move >= 13 && first_move <= 16);   /* 180 - 30 degrees at 10 degrees a tick */
        CHECK(a->moving > 0);

        /* sense() no longer snaps the body to the target while the unit walks to its goal */
        setup();
        a = &game.actors[0];
        a->faction = GP_COVENANT; a->weapon = GP_WEAPON_UNKNOWN;
        a->goal_valid = 1; a->goal[0] = 10.0f; a->goal[1] = 0.0f; a->goal[2] = 0.0f; a->yaw = 0.0f;
        float player[3] = { 0.0f, 5.0f, 0.0f }, worst = 0.0f;
        for (int i = 0; i < 24; i++) {
            gameplay_update(&game, GP_STEP, player, &stub_world);
            if (yaw_between(a->yaw, 0.0f) > worst) worst = yaw_between(a->yaw, 0.0f);
        }
        CHECK(a->last_seen > 0.0f && worst < 0.01f);   /* it saw the player (90 degrees to its side) and kept walking at its goal */

        /* no sidestep shove: against a wall the body stays on its line and counts the blocked moves */
        setup();
        a = &game.actors[0];
        wall_x = 2.0f;
        a->goal_valid = 1; a->goal[0] = 10.0f; a->goal[1] = 0.0f; a->goal[2] = 0.0f; a->yaw = 0.0f;
        for (int i = 0; i < 120; i++) gameplay_update(&game, GP_STEP, far_feet, &stub_world);
        CHECK(a->pos[1] == 0.0f && a->pos[0] > 1.9f && a->pos[0] <= 2.0f && a->blocked > 20);
        wall_x = 1.0e9f;

        /* the stuck detector: a go to behind a wall, a body that can only leave sideways: after STUCK_BLOCKED_TICKS blocked moves the unit heads for a detour */
        setup();
        ai_reset(&state, &campaign, &d);
        ai_op(&state, &d, &campaign, &game, AI_OP_COMMAND_LIST, 0x80000000u, 0, 0);   /* squad left/a: go to (3, 0) */
        wall_x = 1.0f;
        game.actors[0].pos[0] = 0.0f; game.actors[0].pos[1] = 0.0f; game.actors[0].yaw = 0.0f;
        ai_world_t aw = { NULL, NULL, stub_ai_trace, NULL, stub_body_trace, NULL };
        float detour_y = 0.0f;
        for (int i = 0; i < 90; i++) {
            ai_update(&state, &d, &campaign, &game, &aw);
            gameplay_update(&game, GP_STEP, far_feet, &stub_world);
            if (fabsf(game.actors[0].goal[1]) > fabsf(detour_y)) detour_y = game.actors[0].goal[1];
        }
        CHECK(fabsf(detour_y) > 0.5f);   /* a probe heading round the wall was set as the goal */
        wall_x = 1.0e9f;

        /* the firing position it holds is kept against a near equal (OpenCE's discard list and the port's hysteresis: no flip-flop) */
        setup();
        ai_reset(&state, &campaign, &d);
        for (int k = 1; k < 5; k++) game.actors[k].state = GP_DEAD;   /* nobody else claims a position */
        game.actors[0].pos[0] = 14.0f;                                 /* 4 from position 0 (x 10), 6 from position 1 (x 20) */
        state.unit[0].position = 1; state.unit[0].reselect = 1;
        starve(); ai_update(&state, &d, &campaign, &game, NULL);       /* slot 0 has the timeslice (phase 8) */
        CHECK(state.unit[0].position == 1);                            /* 6 - 3 < 4 */
        game.actors[0].pos[0] = 12.0f;                                 /* now 2 from position 0 and 8 from position 1 */
        state.unit[0].reselect = 1;
        starve(); ai_update(&state, &d, &campaign, &game, NULL);
        CHECK(state.unit[0].position == 0);                            /* clearly better: it does leave */
        state.unit[0].reselect = 1;
        starve(); ai_update(&state, &d, &campaign, &game, NULL);
        CHECK(state.unit[0].position == 0 && state.unit[0].avoid == 1);   /* the one it left is a discard, not chosen again while another is open */

        /* a squad with no firing position for its state chases the target it knows through the same steering as every walk (steer, not a straight line) */
        setup();
        ai_reset(&state, &campaign, &d);
        a = &game.actors[4]; state.unit[4].squad = 0;                 /* right's only squad: every mask is 0 */
        a->pos[0] = 20.0f; a->target = -1; a->last_seen = 2.0f;
        a->last_target[0] = 30.0f; a->last_target[1] = 5.0f; a->last_target[2] = 0.0f;
        ai_update(&state, &d, &campaign, &game, &aw);
        CHECK(a->goal_valid && fabsf(a->goal[0] - 30.0f) < 1e-4f && fabsf(a->goal[1] - 5.0f) < 1e-4f);
        a->last_target[0] = 22.0f; a->last_target[1] = 0.0f;           /* within 4 wu: it stops and fights */
        ai_update(&state, &d, &campaign, &game, &aw);
        CHECK(!a->goal_valid);
    }

    /* ---- work item E: a unit sent to a vehicle seat (ai/ai_script.c ai_scripting_go_to_vehicle -> actions.c actor_action_try_to_enter_vehicle -> _actor_action_vehicle) ---- */
    {
        setup();
        ai_reset(&state, &campaign, &d);
        ai_world_t bw = { NULL, NULL, stub_ai_trace, NULL, stub_body_trace, stub_board_dest };
        gameplay_actor_t *b = &game.actors[2];
        board_spot[0] = 25.0f; board_spot[1] = 5.0f; board_spot[2] = 0.0f;
        ai_set_boarding(&state, 2, 1);
        CHECK(state.unit[2].flags & AI_U_BOARD);
        ai_set_boarding(&state, 99999, 1);                               /* a spawn past the table: nothing */
        board_mode = 1;
        b->pos[0] = 0.0f; b->pos[1] = 0.0f; b->goal_valid = 0;
        ai_update(&state, &d, &campaign, &game, &bw);
        CHECK(b->goal_valid && fabsf(b->goal[0] - 25.0f) < 1e-4f && fabsf(b->goal[1] - 5.0f) < 1e-4f && (b->ai_flags & GP_AI_OBEY));   /* it walks to the spot, no command list, no firing position */
        CHECK(state.unit[2].position == -1);                             /* and chose no firing position */
        for (int k = 0; k < 5; k++) if (k != 2) CHECK(!(state.unit[k].flags & AI_U_BOARD));
        board_mode = 2;                                                  /* the walk exists, its spot is not known yet: it stands */
        ai_update(&state, &d, &campaign, &game, &bw);
        CHECK(!b->goal_valid && (state.unit[2].flags & AI_U_BOARD));
        board_mode = 0;                                                  /* the walk is over (it sat, failed, or a checkpoint restored a flag the vehicle table does not know) */
        ai_update(&state, &d, &campaign, &game, &bw);
        CHECK(!(state.unit[2].flags & AI_U_BOARD));                      /* the unit goes back to its squad by itself */
        ai_set_boarding(&state, 2, 1);
        ai_update(&state, &d, &campaign, &game, NULL);                   /* a world with no boarding answer: the same, never a stuck unit */
        CHECK(!(state.unit[2].flags & AI_U_BOARD));
        ai_set_boarding(&state, 2, 1);
        ai_set_boarding(&state, 2, 0);
        CHECK(!(state.unit[2].flags & AI_U_BOARD));
        CHECK(AI_U_BOARD == 64 && (AI_U_BOARD & (AI_U_BRAINDEAD | AI_U_FREE | AI_U_HELD | AI_U_PLAYFIGHT | AI_U_WAKE_SIGHT | AI_U_IGNORED)) == 0);
        {   /* a seated unit is not steered (GP_AI_SEATED wins), a dead one is skipped */
            ai_set_boarding(&state, 2, 1);
            board_mode = 1;
            b->ai_flags |= GP_AI_SEATED; b->goal_valid = 0;
            ai_update(&state, &d, &campaign, &game, &bw);
            CHECK(!b->goal_valid);
            b->ai_flags &= (uint16_t)~GP_AI_SEATED;
            board_mode = 0;
            ai_update(&state, &d, &campaign, &game, &bw);
        }
    }

    /* ---- vehicle danger zone (OpenCE actor_perception.c:4785-4880, actions.c:4440-4780): a unit within bounding radius + 3.5 wu of a moving vehicle's line walks off it ---- */
    {
        setup();
        ai_reset(&state, &campaign, &d);
        gameplay_actor_t *m = &game.actors[1];
        danger_zone[0] = 10.0f; danger_zone[1] = 0.0f; danger_zone[2] = 0.0f;   /* origin (10, 0), 0.2 wu/tick along +x: the line (45 ticks) runs to x = 19 */
        danger_zone[3] = 0.2f; danger_zone[4] = 0.0f; danger_zone[5] = 0.0f; danger_zone[6] = 2.0f;   /* radius 2: the escape radius is 5.5 */
        ai_world_t dw = { NULL, NULL, stub_ai_trace, NULL, stub_body_trace, NULL };
        ai_set_vehicle_danger(stub_vehicle_danger);
        danger_on = 1;
        m->pos[0] = 15.0f; m->pos[1] = 1.0f; m->pos[2] = 0.0f; m->goal_valid = 0; m->ai_flags = 0;   /* 1 wu beside the line */
        ai_update(&state, &d, &campaign, &game, &dw);
        CHECK(m->goal_valid && (m->ai_flags & GP_AI_OBEY));
        CHECK(fabsf(m->goal[0] - 15.0f) < 1e-3f && fabsf(m->goal[1] - 6.5f) < 1e-3f);   /* off the line to the side it stands on, radius + 3.5 + 1 from the line */
        m->pos[1] = 6.0f; m->goal_valid = 0; m->ai_flags = 0;   /* 6 wu off: outside the escape radius */
        ai_update(&state, &d, &campaign, &game, &dw);
        CHECK(!(m->ai_flags & GP_AI_OBEY));
        m->pos[1] = -0.5f; m->goal_valid = 0; m->ai_flags = 0;   /* the other side */
        ai_update(&state, &d, &campaign, &game, &dw);
        CHECK(m->goal_valid && m->goal[1] < -5.9f);
        m->target = -1; m->vis = 1; m->goal_valid = 0; m->ai_flags = 0;   /* firing at a target it sees: it walks off too (the dive path has no class test, actions.c:4684-4764), and keeps aiming: no order flag */
        ai_update(&state, &d, &campaign, &game, &dw);
        CHECK(m->goal_valid && !(m->ai_flags & GP_AI_OBEY) && (m->flags & GP_ACTOR_DANGER) && m->goal[1] < -5.9f);   /* it stood 0.5 wu on the -y side; the danger flag lets the walk outrank a crouch halt (gameplay.c move_actor) */
        CHECK(!(m->ai_flags & GP_AI_REMOTE_HUMAN));   /* a fighting danger escape never acquires a human owner */
        m->vis = 0;   /* a target it does not see (pursuit): walks off */
        ai_update(&state, &d, &campaign, &game, &dw);
        CHECK(m->goal_valid && (m->ai_flags & GP_AI_OBEY));
        m->target = -2; m->goal_valid = 0; m->ai_flags = 0;
        danger_on = 0;
        m->pos[1] = 1.0f; m->goal_valid = 0; m->ai_flags = 0;   /* no vehicle moving: the AI is as before */
        ai_update(&state, &d, &campaign, &game, &dw);
        CHECK(!(m->ai_flags & GP_AI_OBEY) && !(m->flags & GP_ACTOR_DANGER));
        danger_on = 1;
        ai_set_boarding(&state, 1, 1); m->goal_valid = 0; m->ai_flags = 0;   /* a unit boarding walks to the vehicle: no escape */
        ai_update(&state, &d, &campaign, &game, &dw);
        CHECK(!(m->goal_valid && fabsf(m->goal[1] - 6.5f) < 1e-3f));
        ai_set_boarding(&state, 1, 0);
        m->goal_valid = 0; m->ai_flags = 0;
        ai_set_vehicle_danger(NULL);   /* a level with no danger answer: nothing */
        ai_update(&state, &d, &campaign, &game, &dw);
        CHECK(!(m->ai_flags & GP_AI_OBEY));
    }

    /* ---- F-AI-GRENADE-DANGER (OpenCE actor_perception.c:5365-5445 zone, :6194-6260 notice, actions.c:4432 avoidance): a live grenade's zone sends the actor off, fighting or not ---- */
    {
        setup();
        ai_reset(&state, &campaign, &d);
        ai_set_vehicle_danger(NULL);
        gameplay_set_grenade_defs(7, 8);
        gameplay_actor_t *m = &game.actors[1];
        ai_world_t gw = { NULL, NULL, stub_ai_trace, NULL, stub_body_trace, NULL };
        gameplay_projectile_t *p = &game.projectiles[0];
        memset(p, 0, sizeof(*p));
        p->active = 1; p->def = 7; p->action = GP_PA_NONE; p->owner = -1; p->faction = GP_PLAYER;   /* the player's frag grenade at rest at (10, 0, 0) */
        p->pos[0] = 10.0f;
        m->pos[0] = 9.0f; m->pos[1] = 0.0f; m->pos[2] = 0.0f; m->goal_valid = 0; m->ai_flags = 0;   /* a marine 1 wu from it (the stub body trace refuses +x): the player's side, noticed at once (hostility 1) */
        ai_update(&state, &d, &campaign, &game, &gw);
        CHECK(!away(m) && !(m->flags & GP_ACTOR_DANGER));   /* #122 F-GRENADE-FLEE-OFF: the default, the grenade is ignored */
        ai_set_grenade_flee(1);   /* DEBUG RENDER GRENADE FLEE on: the OpenCE flee below */
        ai_set_grenade_probe(1);   /* the mover's walk probe: the numbers below pin it */
        ai_set_grenade_stagger(0);   /* #122 F-GRENADE-STAGGER off: the OpenCE timing these numbers pin (the staggered walk has its own block below) */
        m->goal_valid = 0; m->ai_flags = 0;
        ai_update(&state, &d, &campaign, &game, &gw);
        CHECK(m->goal_valid && (m->ai_flags & GP_AI_OBEY) && fabsf(m->goal[0] - 3.25f) < 1e-3f && fabsf(m->goal[1]) < 1e-3f);   /* radius 2.25 + 3.5 + 1 from it, away */
        m->target = -1; m->vis = 1; m->goal_valid = 0; m->ai_flags = 0;   /* fighting: it still walks off, still aims */
        ai_update(&state, &d, &campaign, &game, &gw);
        CHECK(m->goal_valid && !(m->ai_flags & GP_AI_OBEY) && (m->flags & GP_ACTOR_DANGER) && fabsf(m->goal[0] - 3.25f) < 1e-3f);
        m->target = -2; m->vis = 0;
        m->pos[0] = 3.0f; m->goal_valid = 0; m->ai_flags = 0;   /* 7 wu off: outside the escape radius 5.75 */
        ai_update(&state, &d, &campaign, &game, &gw);
        CHECK(!away(m));
        m->pos[0] = 9.0f; m->pos[2] = 6.0f; m->goal_valid = 0;   /* 6 wu above it: outside the zone in 3D */
        ai_update(&state, &d, &campaign, &game, &gw);
        CHECK(!away(m));
        m->pos[2] = 5.0f; m->goal_valid = 0;   /* 5 wu above and 1 beside: inside, a shorter horizontal step (sqrt(6.75^2 - 5^2) - 1) */
        ai_update(&state, &d, &campaign, &game, &gw);
        CHECK(m->goal_valid && fabsf(m->goal[0] - (9.0f - (sqrtf(6.75f * 6.75f - 25.0f) - 1.0f))) < 1e-3f);
        m->pos[2] = 0.0f; m->pos[0] = 9.0f;
        p->def = 3; m->goal_valid = 0; m->ai_flags = 0;   /* not a grenade def: no zone */
        ai_update(&state, &d, &campaign, &game, &gw);
        CHECK(!away(m));
        p->def = 7; p->flags = GP_PF_ATTACHED; m->goal_valid = 0;   /* stuck on a body (a parent): not this zone (actor_perception.c:5372) */
        ai_update(&state, &d, &campaign, &game, &gw);
        CHECK(!away(m));
        p->flags = 0; p->action = GP_PA_DETONATE; m->goal_valid = 0;   /* going off this tick: gone */
        ai_update(&state, &d, &campaign, &game, &gw);
        CHECK(!away(m));
        /* an enemy's grenade: acknowledged for 30 perceived ticks first (:5421 timer 30, :6205-6215), then one roll against notice_projectile_chance (1 with no actr row) */
        p->action = GP_PA_NONE; p->faction = GP_COVENANT; p->owner = 3;
        int first = 0;
        for (int i = 1; i <= 40 && !first; i++) {
            m->goal_valid = 0; m->ai_flags = 0;
            ai_update(&state, &d, &campaign, &game, &gw);
            if (m->goal_valid && fabsf(m->goal[0] - 3.25f) < 1e-3f) first = i;
        }
        CHECK(first == 30);
        p->active = 0; m->goal_valid = 0;   /* the grenade is gone: the state resets, a new one is acknowledged again */
        ai_update(&state, &d, &campaign, &game, &gw);
        p->active = 1; m->goal_valid = 0;
        ai_update(&state, &d, &campaign, &game, &gw);
        CHECK(!away(m));
        p->owner = 1;   /* the actor's own grenade (hostility 2): noticed at once */
        m->goal_valid = 0; m->ai_flags = 0;
        ai_update(&state, &d, &campaign, &game, &gw);
        CHECK(away(m));
        /* a moving vehicle in range (bounding radius + 10 wu) that does not hold the actor (escape radius 5.5) must not hide a grenade on top of it */
        p->owner = -1; p->faction = GP_PLAYER; m->goal_valid = 0; m->ai_flags = 0;
        danger_zone[0] = 30.0f; danger_zone[1] = 0.0f; danger_zone[2] = 0.0f;
        danger_zone[3] = 0.2f; danger_zone[4] = 0.0f; danger_zone[5] = 0.0f; danger_zone[6] = 2.0f;
        ai_set_vehicle_danger(stub_vehicle_danger);
        danger_on = 1;
        ai_update(&state, &d, &campaign, &game, &gw);
        CHECK(away(m));
        p->active = 0; m->goal_valid = 0; m->ai_flags = 0;
        ai_update(&state, &d, &campaign, &game, &gw);
        CHECK(!away(m));   /* the vehicle alone, 21 wu off: nothing */
        danger_on = 0;
        ai_set_vehicle_danger(NULL);
        /* a slot reused by another actor does not inherit the notice state of the dead one */
        p->active = 1; p->faction = GP_COVENANT; p->owner = 3; m->goal_valid = 0; m->ai_flags = 0;
        for (int i = 0; i < 10; i++) ai_update(&state, &d, &campaign, &game, &gw);   /* 10 of the 30 ticks counted */
        m->state = GP_DEAD;
        ai_update(&state, &d, &campaign, &game, &gw);
        m->state = GP_IDLE; m->goal_valid = 0; m->ai_flags = 0;
        int again = 0;
        for (int i = 1; i <= 40 && !again; i++) {
            m->goal_valid = 0; m->ai_flags = 0;
            ai_update(&state, &d, &campaign, &game, &gw);
            if (away(m)) again = i;
        }
        CHECK(again == 30);
        /* a unit that skips its danger tick (dormant) starts its acknowledgement over: 10 ticks counted, 5 asleep, then 30 more are needed */
        p->active = 1; p->faction = GP_COVENANT; p->owner = 3; m->goal_valid = 0; m->ai_flags = 0;
        ai_update(&state, &d, &campaign, &game, &gw);   /* a fresh zone for the walk-off of the last run: reset below */
        p->active = 0; ai_update(&state, &d, &campaign, &game, &gw);
        p->active = 1;
        for (int i = 0; i < 10; i++) ai_update(&state, &d, &campaign, &game, &gw);
        m->dormant = 1;
        for (int i = 0; i < 5; i++) ai_update(&state, &d, &campaign, &game, &gw);
        m->dormant = 0; m->goal_valid = 0; m->ai_flags = 0;
        int woke = 0;
        for (int i = 1; i <= 40 && !woke; i++) {
            m->goal_valid = 0; m->ai_flags = 0;
            ai_update(&state, &d, &campaign, &game, &gw);
            if (away(m)) woke = i;
        }
        CHECK(woke == 30);   /* the first update back sees last tick's mask (the dormant unit did not ask), clears, and counts 30 perceived ticks again (20 if it kept its 10) */
        p->active = 0; m->goal_valid = 0; m->ai_flags = 0;
        /* two grenades: the nearer one (6 wu) flies past, the farther one (8 wu) comes along a line that reaches the actor; the farther one is the zone (the nearest that holds it) */
        gameplay_projectile_t *q = &game.projectiles[1];
        memset(q, 0, sizeof(*q));
        q->active = 1; q->def = 7; q->action = GP_PA_NONE; q->owner = -1; q->faction = GP_PLAYER;
        q->pos[0] = 9.0f; q->pos[1] = 6.0f; q->vel[0] = 0.1f;   /* misses: its line ends 6 wu beside the actor (escape radius 5.75) */
        p->active = 1; p->owner = -1; p->faction = GP_PLAYER; p->pos[0] = 1.0f; p->pos[1] = 0.0f; p->vel[0] = 0.4f;   /* 8 wu west of the actor, 18 wu of line east, through it */
        m->pos[0] = 9.0f; m->pos[1] = 0.0f; m->pos[2] = 0.0f; m->goal_valid = 0; m->ai_flags = 0;
        ai_update(&state, &d, &campaign, &game, &gw);
        CHECK(m->goal_valid && fabsf(m->goal[0] - 9.0f) < 1e-3f && fabsf(m->goal[1] - 6.75f) < 1e-3f);   /* off the line to its left (+y), radius + 4.5 away */
        q->active = 0; p->active = 0; p->pos[0] = 10.0f; p->vel[0] = 0.0f; m->goal_valid = 0; m->ai_flags = 0;
    }

    /* ---- F-PARITY-EVADE (OpenCE actions.c:4433 handle_danger_avoidance, :3999 find_escape, :3495 try_to_dive, :673 dive table): the actor dives instead of walking off ---- */
    {
        setup();
        ai_reset(&state, &campaign, &d);
        ai_set_vehicle_danger(NULL);
        gameplay_set_grenade_defs(7, 8);
        gameplay_actor_t *m = &game.actors[1];
        static wpn_percep_t rows[2];
        memset(rows, 0, sizeof(rows));
        m->variant = 1;
        rows[1].dive_distance = 4.0f; rows[1].grenade_dive = 0.0f;
        gameplay_set_perception_rows(rows, 2);
        dive_clip_ticks = 12;
        gameplay_set_dive_ops(&stub_dive_ops);
        ai_set_grenade_flee(1);   /* #122: the grenade dives below need the debug switch; the vehicle dive does not */
        ai_set_grenade_probe(1);
        ai_set_grenade_stagger(0);   /* the OpenCE timing */
        ai_world_t dw = { NULL, NULL, stub_ai_trace, NULL, stub_body_trace, NULL };
        ai_set_vehicle_danger(stub_vehicle_danger);
        danger_zone[0] = 10.0f; danger_zone[1] = 0.0f; danger_zone[2] = 0.0f;   /* origin (10, 0), 0.2 wu/tick along +x: the line runs to x = 19, radius 2 */
        danger_zone[3] = 0.2f; danger_zone[4] = 0.0f; danger_zone[5] = 0.0f; danger_zone[6] = 2.0f;
        danger_on = 1;
        /* a vehicle 16 ticks away (urgency < 30): the body is in the zone (1 wu off the line), the left clip scores 2.5 against the evade direction (+y, its left at yaw 0) */
        m->pos[0] = 15.0f; m->pos[1] = 1.0f; m->pos[2] = 0.0f; m->yaw = 0.0f; m->goal_valid = 0; m->ai_flags = 0;
        ai_update(&state, &d, &campaign, &game, &dw);
        CHECK(gameplay_actor_diving(&game, m) == GP_DIVE_LEFT && !m->goal_valid && fabsf(m->yaw) < 1e-3f);
        for (int i = 0; i < 3; i++) ai_update(&state, &d, &campaign, &game, &dw);
        CHECK(gameplay_actor_diving(&game, m) == GP_DIVE_LEFT && !m->goal_valid);   /* a diving actor is left alone (no walk-off goal while the clip runs) */
        game.dive[1].kind = 0;
        /* the other side of the line: the evade direction is -y, the right clip */
        m->pos[1] = -1.0f; m->goal_valid = 0;
        ai_update(&state, &d, &campaign, &game, &dw);
        CHECK(gameplay_actor_diving(&game, m) == GP_DIVE_RIGHT);
        game.dive[1].kind = 0;
        /* facing the other way (yaw pi): +y is its right, the right clip, played from the facing (-ey, ex) = (-1, 0): the body keeps yaw pi (try_to_dive's alignment :3395-3420) */
        m->pos[1] = 1.0f; m->yaw = 3.14159265f; m->goal_valid = 0;
        ai_update(&state, &d, &campaign, &game, &dw);
        CHECK(gameplay_actor_diving(&game, m) == GP_DIVE_RIGHT && yaw_between(m->yaw, 3.14159265f) < 1e-3f);
        game.dive[1].kind = 0;
        /* 42 ticks away (the body sits near the end of the line): not urgent (urgency >= 30), a vehicle dives only when urgent: the walk-off stays */
        m->pos[0] = 20.5f; m->pos[1] = 0.0f; m->yaw = 0.0f; m->goal_valid = 0; m->ai_flags = 0;
        ai_update(&state, &d, &campaign, &game, &dw);
        CHECK(gameplay_actor_diving(&game, m) < 0 && m->goal_valid);
        /* no dive distance (a unit with no such row value), or no clip (ticks 0): the walk-off, as before */
        m->pos[0] = 15.0f; m->pos[1] = 1.0f; m->goal_valid = 0; m->ai_flags = 0;
        rows[1].dive_distance = 0.0f;
        ai_update(&state, &d, &campaign, &game, &dw);
        CHECK(gameplay_actor_diving(&game, m) < 0 && m->goal_valid && (m->ai_flags & GP_AI_OBEY));
        rows[1].dive_distance = 4.0f; dive_clip_ticks = 0; m->goal_valid = 0; m->ai_flags = 0;
        ai_update(&state, &d, &campaign, &game, &dw);
        CHECK(gameplay_actor_diving(&game, m) < 0 && m->goal_valid && (m->ai_flags & GP_AI_OBEY));
        dive_clip_ticks = 12;
        m->dcrouch = GP_DCROUCH_DOWN; m->goal_valid = 0; m->ai_flags = 0;   /* a crouched actor does not dive (the stand seat's clips only) */
        ai_update(&state, &d, &campaign, &game, &dw);
        CHECK(gameplay_actor_diving(&game, m) < 0 && m->goal_valid);
        m->dcrouch = 0;
        /* a firing position the body stands in is discarded (:4568-4583) */
        state.unit[m->id].position = 3; m->goal_valid = 0; m->ai_flags = 0;
        ai_update(&state, &d, &campaign, &game, &dw);
        CHECK(state.unit[m->id].position == -1 && state.unit[m->id].avoid == 3);
        game.dive[1].kind = 0;
        danger_on = 0;
        ai_set_vehicle_danger(NULL);
        /* a grenade at rest 1 wu from the body (urgency 0 < 7), the player's: noticed at once, the dive allowed (hostility 1) */
        gameplay_projectile_t *p = &game.projectiles[0];
        memset(p, 0, sizeof(*p));
        p->active = 1; p->def = 7; p->action = GP_PA_NONE; p->owner = -1; p->faction = GP_PLAYER;
        p->pos[0] = 10.0f;
        m->pos[0] = 9.0f; m->pos[1] = 0.0f; m->pos[2] = 0.0f; m->yaw = 0.0f; m->goal_valid = 0; m->ai_flags = 0;
        ai_update(&state, &d, &campaign, &game, &dw);
        CHECK(gameplay_actor_diving(&game, m) == GP_DIVE_LEFT || gameplay_actor_diving(&game, m) == GP_DIVE_RIGHT);   /* the side is a roll: both are 4.1 wu clear */
        game.dive[1].kind = 0;
        /* an enemy's grenade: the dive is allowed by one roll at the notice (30 ticks), against dive from grenade chance: 0 never, 1 always */
        p->active = 0; m->goal_valid = 0; ai_update(&state, &d, &campaign, &game, &dw); p->active = 1;   /* the first grenade is gone: its notice state resets */
        p->faction = GP_COVENANT; p->owner = 3;
        int first = 0;
        for (int i = 1; i <= 40 && !first; i++) {
            m->goal_valid = 0; m->ai_flags = 0; game.dive[1].kind = 0;
            ai_update(&state, &d, &campaign, &game, &dw);
            if (m->goal_valid && away(m)) first = i;
            CHECK(gameplay_actor_diving(&game, m) < 0);
        }
        CHECK(first == 30);   /* chance 0: noticed at 30, walks off */
        p->active = 0; m->goal_valid = 0;
        ai_update(&state, &d, &campaign, &game, &dw);
        p->active = 1;
        rows[1].grenade_dive = 1.0f;
        int dived = 0;
        for (int i = 1; i <= 40 && !dived; i++) {
            m->goal_valid = 0; m->ai_flags = 0;
            ai_update(&state, &d, &campaign, &game, &dw);
            if (gameplay_actor_diving(&game, m) >= 0) dived = i;
        }
        CHECK(dived == 30);   /* chance 1: the same tick it is noticed, it dives */
        game.dive[1].kind = 0;
        p->active = 0; m->goal_valid = 0; m->ai_flags = 0;
        ai_update(&state, &d, &campaign, &game, &dw);
        gameplay_set_perception_rows(NULL, 0);
        gameplay_set_dive_ops(NULL);
        ai_set_vehicle_danger(NULL);
        ai_set_grenade_flee(0);   /* #122: back to the default for the tests after */
        ai_set_grenade_stagger(1);
    }

#if !defined(AI_GREN_STAGGER) || AI_GREN_STAGGER   /* -DAI_GREN_STAGGER=0 compiles the stagger out of src/ai.c (Makefile GREN_STAGGER) */
    /* ---- #122 F-GRENADE-STAGGER: the staggered, heading-first grenade walk against the OpenCE timing: the body probes a tick for five units round one grenade ---- */
    {
        static const float ring[5][2] = { { 1.5f, 0.0f }, { -1.5f, 0.0f }, { 0.0f, 1.5f }, { 0.0f, -1.5f }, { 1.0f, 1.0f } };   /* about the grenade at (10, 0); the stub body refuses +x */
        int max_tick[2] = { 0, 0 }, total[2] = { 0, 0 }, reacted[2] = { 0, 0 };
        for (int mode = 0; mode < 2; mode++) {   /* 0 the OpenCE timing, 1 the stagger */
            setup();
            ai_reset(&state, &campaign, &d);
            ai_set_vehicle_danger(NULL);
            gameplay_set_grenade_defs(7, 8);
            ai_set_grenade_flee(1);
            ai_set_grenade_probe(1);
            ai_set_grenade_stagger(mode);
            ai_world_t cw = { NULL, NULL, stub_ai_trace, NULL, count_body_trace, NULL };
            gameplay_projectile_t *p = &game.projectiles[0];
            memset(p, 0, sizeof(*p));
            p->active = 1; p->def = 7; p->action = GP_PA_NONE; p->owner = -1; p->faction = GP_PLAYER; p->pos[0] = 10.0f;   /* the player's grenade at rest: noticed at once */
            for (int k = 0; k < 5; k++) { gameplay_actor_t *a = &game.actors[k]; a->pos[0] = 10.0f + ring[k][0]; a->pos[1] = ring[k][1]; a->pos[2] = 0.0f; a->goal_valid = 0; a->ai_flags = 0; }
            for (int t = 0; t < 30; t++) {
                body_probes = 0;
                ai_update(&state, &d, &campaign, &game, &cw);
                if (body_probes > max_tick[mode]) max_tick[mode] = body_probes;
                total[mode] += body_probes;
                int all = 1;
                for (int k = 0; k < 5; k++) all &= game.actors[k].goal_valid && (game.actors[k].flags & GP_ACTOR_DANGER) != 0;
                if (all && !reacted[mode]) reacted[mode] = t + 1;
            }
            for (int k = 0; mode && k < 5; k++) {   /* the stagger: every walk ends outside the escape radius (5.75), none toward +x (the stub's wall) once its probe is in, none toward or over the grenade */
                const gameplay_actor_t *a = &game.actors[k];
                CHECK(a->goal_valid && hypotf(a->goal[0] - 10.0f, a->goal[1]) > 5.7f && a->goal[0] <= a->pos[0] + 0.01f);
                CHECK((a->goal[0] - a->pos[0]) * (10.0f - a->pos[0]) + (a->goal[1] - a->pos[1]) * (0.0f - a->pos[1]) <= 0.01f);   /* the blocked units (slots 0, 4) take OpenCE's tangential side, not the far side across it */
            }
            printf("grenade_stagger mode %d: body probes max %d a tick, %d in 30 ticks, all walking at tick %d\n", mode, max_tick[mode], total[mode], reacted[mode]);
        }
        CHECK(reacted[0] == 1 && reacted[1] >= 1 && reacted[1] <= (int)4);   /* the stagger: every unit walks within its first 4 ticks */
        CHECK(max_tick[1] <= 2 && max_tick[1] < max_tick[0]);   /* at most two units share a look tick of four */
        CHECK(total[1] <= total[0]);
        /* #656 the cheap walk test (no mover probe): the away side (+x) is a wall, so the unit takes another side with no body probe */
        setup();
        ai_reset(&state, &campaign, &d);
        ai_set_vehicle_danger(NULL);
        ai_set_grenade_flee(1);
        ai_set_grenade_probe(0);
        gameplay_projectile_t *cp = &game.projectiles[0];
        memset(cp, 0, sizeof(*cp));
        cp->active = 1; cp->def = 7; cp->action = GP_PA_NONE; cp->owner = -1; cp->faction = GP_PLAYER; cp->pos[0] = 10.0f;
        ai_world_t cheap = { NULL, NULL, wall_east_trace, NULL, count_body_trace, NULL };
        gameplay_actor_t *cm = &game.actors[1];
        cm->pos[0] = 11.5f; cm->pos[1] = 0.0f; cm->pos[2] = 0.0f; cm->goal_valid = 0; cm->ai_flags = 0;
        body_probes = 0;
        for (int t = 0; t < 12; t++) ai_update(&state, &d, &campaign, &game, &cheap);
        CHECK(body_probes == 0);
        CHECK(cm->goal_valid && cm->goal[0] <= cm->pos[0] + 0.01f && hypotf(cm->goal[0] - 10.0f, cm->goal[1]) > 5.7f);
        cp->active = 0;
        ai_update(&state, &d, &campaign, &game, &cheap);
        ai_set_grenade_probe(1);
        /* a grenade one tick from going off: the unit still walks off (no fuse rule: OpenCE walks or dives, actions.c:4612-4617) */
        setup();
        ai_reset(&state, &campaign, &d);
        ai_set_vehicle_danger(NULL);
        gameplay_projectile_t *p = &game.projectiles[0];
        memset(p, 0, sizeof(*p));
        p->active = 1; p->def = 7; p->action = GP_PA_NONE; p->owner = -1; p->faction = GP_PLAYER; p->pos[0] = 10.0f;
        p->timer = 0.99f; p->timer_delta = 0.01f;   /* time until explosion 1 tick */
        ai_world_t fw = { NULL, NULL, stub_ai_trace, NULL, count_body_trace, NULL };
        gameplay_actor_t *m = &game.actors[1];
        m->pos[0] = 9.0f; m->pos[1] = 0.0f; m->goal_valid = 0; m->ai_flags = 0;
        for (int t = 0; t < 4; t++) ai_update(&state, &d, &campaign, &game, &fw);
        CHECK(away(m));
        p->timer = 0.0f; p->timer_delta = 0.0f;
        /* review cases: a grenade drifting (its origin moves every tick) with the away side blocked: the walk takes OpenCE's tangential side and keeps it (no flip back each tick) */
        p->vel[1] = 0.02f; m->pos[0] = 11.5f; m->pos[1] = 0.0f; m->goal_valid = 0; m->ai_flags = 0;
        int flips = 0, last_side = -1;
        for (int t = 0; t < 16; t++) {
            p->pos[1] += p->vel[1];
            ai_update(&state, &d, &campaign, &game, &fw);
            const int side = m->goal_valid ? (m->goal[1] > m->pos[1]) : -1;
            if (t >= 4 && side != last_side) flips++;
            last_side = side;
        }
        CHECK(flips == 0 && last_side == 0 && m->goal[0] <= m->pos[0] + 0.01f && hypotf(m->goal[0] - p->pos[0], m->goal[1] - p->pos[1]) > 5.7f);   /* slower than 1/30 a tick: OpenCE's left of "toward it", away from its drift */
        /* a grenade in flight (faster than 1/30 a tick): the sides are the perpendiculars of -velocity (:4073-4080); the away side (+x) blocked, the one left is across the flight line */
        p->vel[1] = 0.1f; p->pos[1] = 0.0f; m->pos[0] = 11.5f; m->pos[1] = 0.0f; m->goal_valid = 0; m->ai_flags = 0;
        p->active = 0; ai_update(&state, &d, &campaign, &game, &fw); p->active = 1;   /* a fresh zone */
        for (int t = 0; t < 8; t++) { p->pos[1] = 0.0f; ai_update(&state, &d, &campaign, &game, &fw); }
        CHECK(m->goal_valid && m->goal[0] < m->pos[0] - 1.0f);
        /* a moving vehicle in range that does not hold the unit (its zone 20 wu off) leaves the grenade walk alone on the ticks between looks */
        p->vel[1] = 0.0f; p->pos[1] = 0.0f; m->pos[0] = 9.0f; m->pos[1] = 0.0f; m->goal_valid = 0; m->ai_flags = 0;
        danger_zone[0] = 30.0f; danger_zone[1] = 0.0f; danger_zone[2] = 0.0f; danger_zone[3] = 0.2f; danger_zone[4] = 0.0f; danger_zone[5] = 0.0f; danger_zone[6] = 2.0f;
        ai_set_vehicle_danger(stub_vehicle_danger); danger_on = 1;
        int held = 0;
        for (int t = 0; t < 12; t++) { m->goal_valid = 0; ai_update(&state, &d, &campaign, &game, &fw); held += away(m); }
        CHECK(held == 12);
        danger_on = 0; ai_set_vehicle_danger(NULL);
        p->active = 0;
        ai_update(&state, &d, &campaign, &game, &fw);
        ai_set_grenade_flee(0);
    }
#endif

    /* ---- WP7b: facing while fighting (ai/actor_moving.c:2842-2917 candidate facings, ai/action_fight.c:100-122, bipeds.c:3417-3516) ---- */
    {
        const float pi = 3.14159265f;
        /* a unit that holds its place faces the target it perceives, at its turning rate (WP7 left the held body on its walking heading) */
        setup();
        for (int k = 1; k < 5; k++) game.actors[k].state = GP_DEAD;    /* nobody else to sense */
        gameplay_actor_t *a = &game.actors[0];
        a->faction = GP_COVENANT; a->weapon = GP_WEAPON_UNKNOWN; a->yaw = 0.0f;
        int held_ok = 1, held_done = -1;
        float held_last = a->yaw;
        for (int i = 0; i < 40; i++) {
            a->ai_flags = GP_AI_HOLD; a->goal_valid = 0;
            a->target = -1; a->last_seen = 2.0f; a->last_target[0] = 0.0f; a->last_target[1] = 10.0f; a->last_target[2] = 0.0f;   /* 90 degrees to its left */
            gameplay_update(&game, GP_STEP, far_feet, &stub_world);
            held_ok &= yaw_between(a->yaw, held_last) <= 5.2359878f / 30.0f + 1e-4f;
            held_last = a->yaw;
            if (held_done < 0 && yaw_between(a->yaw, pi * 0.5f) < 0.02f) held_done = i;
        }
        CHECK(held_ok && held_done >= 7 && held_done <= 10);            /* 90 degrees at 10 degrees a tick, well inside 20 ticks */
        CHECK(a->pos[0] == 0.0f && a->pos[1] == 0.0f && a->moving == 0);   /* it turned in place */
        /* a grunt turns slower (3.1416 rad/s = 6 degrees a tick), an elite faster (5.894 rad/s) */
        for (int variant = 0; variant < 2; variant++) {
            setup();
            for (int k = 1; k < 5; k++) game.actors[k].state = GP_DEAD;
            a = &game.actors[0];
            a->faction = GP_COVENANT; a->weapon = GP_WEAPON_UNKNOWN; a->yaw = 0.0f; a->kind = variant ? GP_ELITE : GP_GRUNT;
            float biggest = 0.0f, prev = a->yaw;
            for (int i = 0; i < 12; i++) {
                a->ai_flags = GP_AI_HOLD; a->goal_valid = 0;
                a->target = -1; a->last_seen = 2.0f; a->last_target[0] = -10.0f; a->last_target[1] = 0.1f; a->last_target[2] = 0.0f;   /* behind it */
                gameplay_update(&game, GP_STEP, far_feet, &stub_world);
                if (yaw_between(a->yaw, prev) > biggest) biggest = yaw_between(a->yaw, prev);
                prev = a->yaw;
            }
            const float want = (variant ? 5.894f : 3.1416f) / 30.0f;
            CHECK(biggest > want - 1e-3f && biggest < want + 1e-3f);
        }
        /* a command list unit (OBEY) with a perceived target and a weapon turns to it; not while a go-to-and-face order owns the facing, not unarmed */
        for (int variant = 0; variant < 3; variant++) {
            setup();
            for (int k = 1; k < 5; k++) game.actors[k].state = GP_DEAD;
            a = &game.actors[0];
            a->faction = GP_COVENANT; a->weapon = variant == 2 ? GP_NO_WEAPON : GP_WEAPON_UNKNOWN; a->yaw = 0.0f;
            for (int i = 0; i < 20; i++) {
                a->ai_flags = (uint16_t)(GP_AI_OBEY | (variant == 1 ? GP_AI_KEEP_YAW : 0)); a->goal_valid = 0;
                a->target = -1; a->last_seen = 2.0f; a->last_target[0] = 0.0f; a->last_target[1] = 10.0f; a->last_target[2] = 0.0f;
                gameplay_update(&game, GP_STEP, far_feet, &stub_world);
            }
            if (variant == 0) CHECK(yaw_between(a->yaw, pi * 0.5f) < 0.02f);
            else CHECK(yaw_between(a->yaw, 0.0f) < 1e-6f);
        }

        /* the direction table: a unit that faces its target and moves along +x. The body keeps the candidate facing that aims at the target,
         * the world movement stays along the movement vector (collision and steering do not see the facing) */
        static const struct { float tx, ty, yaw; int dir; } table[] = {
            { 10.0f, 0.0f, 0.0f, GP_MOVE_FRONT },            /* target ahead: front */
            { -10.0f, 0.0f, 3.14159265f, GP_MOVE_BACK },     /* target behind, the body faces it: it backs away */
            { 0.0f, 10.0f, 1.5707963f, GP_MOVE_FACE_LEFT },  /* target to the left, the body faces it: candidate m rotated +90 (moves right) */
            { 0.0f, -10.0f, -1.5707963f, GP_MOVE_FACE_RIGHT },   /* target to the right: candidate m rotated -90 (moves left) */
        };
        for (unsigned row = 0; row < sizeof(table) / sizeof(table[0]); row++) {
            setup();
            for (int k = 1; k < 5; k++) game.actors[k].state = GP_DEAD;
            a = &game.actors[0];
            a->faction = GP_COVENANT; a->weapon = GP_WEAPON_UNKNOWN; a->yaw = table[row].yaw;
            a->goal_valid = 1; a->goal[0] = 50.0f; a->goal[1] = 0.0f; a->goal[2] = 0.0f;
            int dir_ok = 1;
            for (int i = 0; i < 30; i++) {
                a->target = -1; a->last_seen = 2.0f; a->last_target[0] = a->pos[0] + table[row].tx; a->last_target[1] = a->pos[1] + table[row].ty; a->last_target[2] = 0.0f;
                gameplay_update(&game, GP_STEP, far_feet, &stub_world);
                dir_ok &= a->move_dir == table[row].dir && a->moving > 0;
            }
            CHECK(dir_ok);
            CHECK(a->pos[0] > 0.8f && fabsf(a->pos[1]) < 1e-5f);              /* moved along +x only */
            CHECK(yaw_between(a->yaw, table[row].yaw) < 1e-3f);               /* and did not turn */
        }
        /* no flip-flop at the 45 degree boundary: with the target 46 degrees off the movement the candidate it already faces is kept
         * (the hysteresis of :2913-2916), whichever of the two it started on; and it never changes in 60 ticks */
        for (int start = 0; start < 2; start++) {
            setup();
            for (int k = 1; k < 5; k++) game.actors[k].state = GP_DEAD;
            a = &game.actors[0];
            a->faction = GP_COVENANT; a->weapon = GP_WEAPON_UNKNOWN; a->yaw = start ? 1.5707963f : 0.0f;
            a->goal_valid = 1; a->goal[0] = 80.0f; a->goal[1] = 0.0f; a->goal[2] = 0.0f;
            int changes = 0, last_dir = -1;
            for (int i = 0; i < 60; i++) {
                float rad = 46.0f * (pi / 180.0f);
                a->target = -1; a->last_seen = 2.0f; a->last_target[0] = a->pos[0] + 10.0f * cosf(rad); a->last_target[1] = a->pos[1] + 10.0f * sinf(rad); a->last_target[2] = 0.0f;
                gameplay_update(&game, GP_STEP, far_feet, &stub_world);
                if (last_dir >= 0 && a->move_dir != last_dir) changes++;
                last_dir = a->move_dir;
            }
            CHECK(changes == 0 && a->move_dir == (start ? GP_MOVE_FACE_LEFT : GP_MOVE_FRONT));
        }
        /* a unit that is not engaged (no target), or is under a command list order, turns to its movement as before and plays move-front */
        for (int variant = 0; variant < 2; variant++) {
            setup();
            for (int k = 1; k < 5; k++) game.actors[k].state = GP_DEAD;
            a = &game.actors[0];
            a->faction = GP_COVENANT; a->weapon = GP_WEAPON_UNKNOWN; a->yaw = pi;
            a->goal_valid = 1; a->goal[0] = 50.0f; a->goal[1] = 0.0f; a->goal[2] = 0.0f;
            for (int i = 0; i < 30; i++) {
                if (variant) { a->ai_flags = GP_AI_OBEY; a->target = -1; a->last_seen = 2.0f; a->last_target[0] = -10.0f; a->last_target[1] = 0.0f; a->last_target[2] = 0.0f; }
                else { a->target = -2; a->last_seen = 0.0f; }
                gameplay_update(&game, GP_STEP, far_feet, &stub_world);
            }
            CHECK(a->move_dir == GP_MOVE_FRONT && a->moving > 0 && yaw_between(a->yaw, 0.0f) < 1e-3f && a->pos[0] > 0.3f);
        }
    }

    /* ---- PERF_PLAN phases 6-8 ---- */
    {
        /* phase 8: the timeslice. After a reset nobody chooses for 15 ticks, then one unit a tick (actors.c:1381-1419), and the reselect timer
         * is staggered by the unit id */
        setup();
        ai_reset(&state, &campaign, &d);
        game.actors[0].pos[0] = 12; game.actors[1].pos[0] = 19; game.actors[3].pos[0] = 25;   /* squad a: units 0, 1, 3 */
        int picked_at[5] = { -1, -1, -1, -1, -1 }, same_tick = 0;
        for (int t = 1; t <= 24; t++) {
            ai_update(&state, &d, &campaign, &game, NULL);
            int now = 0;
            for (int k = 0; k < 5; k++) if (picked_at[k] < 0 && state.unit[k].reselect) { picked_at[k] = t; now++; }
            if (now > 1) same_tick = 1;
            if (t == 15) CHECK(!state.unit[0].reselect && !state.unit[1].reselect && !state.unit[3].reselect && state.unit[0].position == -1);
        }
        CHECK(!same_tick);                                                              /* never two choices on one tick */
        CHECK(picked_at[0] == 16 && picked_at[1] == 17 && picked_at[3] == 19);         /* slot order, one a tick (slot 2 holds the 18th) */
        CHECK(state.unit[0].position == 0 && state.unit[1].position == 1 && state.unit[3].position == -1);   /* two positions, three units */
        CHECK(state.unit[1].reselect == 240 + 1 - (24 - 17) && state.unit[3].reselect == 240 + 3 - (24 - 19));   /* 240 + (id & 7), counting down */

        /* phase 8: best first. The positions are rated without rays, sorted, and the line of sight is cast in that order until nothing left
         * can win: the nearest clear position with as few rays as the bound allows */
        ai_data_t many = d;
        many.encounters = many_encounters; many.positions = many_positions; many.position_count = 9;
        ai_world_t los = { .trace = counting_los };
        setup();
        ai_reset(&state, &campaign, &many);
        for (int k = 1; k < 5; k++) game.actors[k].state = GP_DEAD;
        game.actors[0].pos[0] = 9.0f; game.actors[0].target = -1; game.actors[0].last_seen = 2.0f;   /* engaged */
        los_calls = 0; los_clear_x = -1.0e9f;
        starve(); ai_update(&state, &many, &campaign, &game, &los);
        CHECK(state.unit[0].position == 0 && los_calls == 1);                           /* all clear: the nearest, one ray (it rated 8) */
        los_calls = 0; los_clear_x = 12.5f; state.unit[0].position = -1; state.unit[0].reselect = 0; state.unit[0].avoid = -1;
        starve(); ai_update(&state, &many, &campaign, &game, &los);
        CHECK(state.unit[0].position == 3 && los_calls == 4);                           /* 10, 11, 12 blocked: the first clear one, x 13 */
        los_calls = 0; los_clear_x = 1.0e9f; state.unit[0].position = -1; state.unit[0].reselect = 0; state.unit[0].avoid = -1;
        starve(); ai_update(&state, &many, &campaign, &game, &los);
        CHECK(los_calls == 4 && state.unit[0].position == 0);                          /* all blocked: the ray budget [D], best of those it rated */
        los_calls = 0; game.actors[0].last_seen = 0.0f; game.actors[0].target = -2;    /* not engaged: no rays at all */
        state.unit[0].position = -1; state.unit[0].reselect = 0; state.unit[0].avoid = -1;
        starve(); ai_update(&state, &many, &campaign, &game, &los);
        CHECK(los_calls == 0 && state.unit[0].position == 0);

        /* phase 6 item 5: encounter phasing. An encounter's platoons run on the tick whose phase (tick % 15) is its index: "right" (1) on tick 1,
         * "left" (0) on tick 15 */
        ai_data_t phased = d;
        phased.platoons = right_rule_platoons;
        setup();
        ai_reset(&state, &campaign, &phased);
        campaign.state.spawn_dead[0] |= 1u << 4;   /* the one unit of "right" */
        CHECK(state.encounter[1].defending == 1);
        ai_update(&state, &phased, &campaign, &game, NULL);
        CHECK(state.encounter[1].defending == 0);                                       /* tick 1 = its phase */
        setup();
        ai_reset(&state, &campaign, &d);
        campaign.state.spawn_dead[0] |= 0x3;
        for (int i = 0; i < 14; i++) ai_update(&state, &d, &campaign, &game, NULL);
        CHECK(state.encounter[0].defending == 1);                                       /* "left": not before tick 15 */
        ai_update(&state, &d, &campaign, &game, NULL);
        CHECK(state.encounter[0].defending == 0);

        /* phase 7 in ai.c: a dormant unit gets no firing position; ai_force_active marks the encounter's actors; a command list that moves the
         * unit wakes it (actor_moving.c:2258) */
        setup();
        ai_reset(&state, &campaign, &d);
        game.actors[0].pos[0] = 12;
        game.actors[0].dormant = 1;
        starve(); ai_update(&state, &d, &campaign, &game, NULL);
        CHECK(state.unit[0].position == -1 && !state.unit[0].reselect && game.actors[0].dormant);
        ai_op(&state, &d, &campaign, &game, AI_OP_FORCE_ACTIVE, 0x00000000u, 0, 1);
        ai_update(&state, &d, &campaign, &game, NULL);
        CHECK((game.actors[0].ai_flags & GP_AI_FORCE_ACTIVE) && !(game.actors[4].ai_flags & GP_AI_FORCE_ACTIVE));
        ai_op(&state, &d, &campaign, &game, AI_OP_FORCE_ACTIVE, 0x00000000u, 0, 0);
        ai_update(&state, &d, &campaign, &game, NULL);
        CHECK(!(game.actors[0].ai_flags & GP_AI_FORCE_ACTIVE));
        ai_op(&state, &d, &campaign, &game, AI_OP_COMMAND_LIST, 0x80000000u, 0, 0);   /* squad a: go to (3, 0) */
        ai_update(&state, &d, &campaign, &game, NULL);
        CHECK(!game.actors[0].dormant && game.actors[0].goal_valid);
    }

    {   /* ai_link_activation (ai_script.c:3732, encounters.c:1418 / :4131-4146): an encounter stays active while a linked one is, for ENCOUNTER_REMAIN_ACTIVE_TIME (150) ticks */
        setup();
        ai_reset(&state, &campaign, &d);
        ai_op(&state, &d, &campaign, &game, AI_OP_LINK_ACTIVATION, 0x00000000u, 0, 0x00000001u);   /* encounter 0 follows encounter 1's activity */
        ai_op(&state, &d, &campaign, &game, AI_OP_LINK_ACTIVATION, 0x00000000u, 0, 0x00000001u);   /* the same link twice is one */
        CHECK(state.encounter[0].link[0] == 2 && state.encounter[0].link[1] == 0);
        for (int k = 0; k < 4; k++) game.actors[k].dormant_desire = 1;                              /* encounter 0 wants to sleep: out of the PVS */
        game.actors[4].dormant_desire = 1;
        ai_update(&state, &d, &campaign, &game, NULL);
        CHECK(!(game.actors[0].ai_flags & GP_AI_FORCE_ACTIVE));                                     /* nobody is in the PVS: asleep as before */
        game.actors[4].dormant_desire = 0;                                                          /* encounter 1 is in the players' PVS */
        ai_update(&state, &d, &campaign, &game, NULL);
        CHECK(state.encounter[1].pvs_until > state.tick);
        ai_update(&state, &d, &campaign, &game, NULL);
        CHECK((game.actors[0].ai_flags & GP_AI_FORCE_ACTIVE) && !(game.actors[4].ai_flags & GP_AI_FORCE_ACTIVE));   /* the linked encounter wakes encounter 0, not itself */
        game.actors[4].dormant_desire = 1;                                                          /* encounter 1 leaves the PVS */
        for (int k = 0; k < 100; k++) ai_update(&state, &d, &campaign, &game, NULL);
        CHECK(game.actors[0].ai_flags & GP_AI_FORCE_ACTIVE);                                        /* still inside the 150 tick window */
        for (int k = 0; k < 60; k++) ai_update(&state, &d, &campaign, &game, NULL);
        CHECK(!(game.actors[0].ai_flags & GP_AI_FORCE_ACTIVE));                                     /* the window is over: it may sleep */
    }

    {   /* work item J2a: ai_status (ai_script.c:2988 / :4578), the named biped reference, ai_automatic_migration_target and the follow rule (encounters.c:3607), ai_renew, ai_allow_dormant */
        setup();
        ai_reset(&state, &campaign, &d);
        CHECK(ai_status(&state, &campaign, &game, 0x00000000u) == 1);                  /* nobody has met an enemy: idle (mode below combat) */
        game.actors[0].seen_ever = 1;
        CHECK(ai_status(&state, &campaign, &game, 0x80000000u) == 3);                  /* it fought and lost the target: combat mode, no real target */
        game.actors[0].unseen = 569;
        CHECK(ai_status(&state, &campaign, &game, 0x80000000u) == 3);                  /* one tick before the stand down */
        game.actors[0].unseen = 570;
        CHECK(ai_status(&state, &campaign, &game, 0x80000000u) < 2);                   /* a50 mission_area5 `(< (ai_status covenant_area5) 2)`: a living unit out of sight 570 ticks lets it go on (encounters.c:337, :3119, :2027) */
        game.actors[0].target = -1; game.actors[0].last_seen = 0.0f;
        CHECK(ai_status(&state, &campaign, &game, 0x80000000u) == 1);                  /* stood down it still knows a target: the mode test comes first (ai_script.c:4586) */
        game.actors[0].dormant = 1;
        campaign.state.spawn_dead[0] |= 0x2u | 0x8u;                                    /* the rest of the squad gone: only the dormant unit reads */
        CHECK(ai_status(&state, &campaign, &game, 0x80000000u) == 0);                  /* out of the players' PVS: deactivated (encounters.c:2708-2723), status 0 */
        campaign.state.spawn_dead[0] &= ~(0x2u | 0x8u);
        game.actors[0].dormant = 0;
        game.actors[0].unseen = 0;
        CHECK(ai_status(&state, &campaign, &game, 0x80000000u) == 4);                  /* it still knows the target but does not see it */
        game.actors[0].last_seen = 2.0f;
        CHECK(ai_status(&state, &campaign, &game, 0x80000000u) == 5);                  /* a visible enemy, not shooting yet */
        game.actors[0].fire.state = AIF_BURSTING;
        CHECK(ai_status(&state, &campaign, &game, 0x80000000u) == 6);                  /* shoot_at_target */
        CHECK(ai_status(&state, &campaign, &game, 0x00000000u) == 6 && ai_status(&state, &campaign, &game, 0x00000001u) == 1);   /* the maximum over the encounter; encounter 1 is idle */
        CHECK(ai_status(&state, &campaign, &game, 0x80010000u) == 1);                  /* squad b: its one unit is idle */
        campaign.state.spawn_dead[0] |= 1u;                                             /* the shooter dies: meta.active is false, the maximum of the rest */
        CHECK(ai_status(&state, &campaign, &game, 0x80000000u) == 1);
        campaign.state.spawn_dead[0] |= 0x2u | 0x8u;
        CHECK(ai_status(&state, &campaign, &game, 0x80000000u) == 0 && ai_status(&state, &campaign, &game, 0xFFFFFFFFu) == 0);   /* no living unit: 0; the none reference */
        setup();
        ai_reset(&state, &campaign, &d);
        ai_place_unit(&state, &d, &campaign, 2);                                        /* squad b is held forever: no actor yet */
        CHECK(ai_status(&state, &campaign, &game, 0x80010000u) == 0);
        game.actors[3].occupied = 0;                                                    /* a living unit with no resident actor counts as idle */
        CHECK(ai_status(&state, &campaign, &game, 0x80000000u) == 1);

        /* ai_renew (ai_script.c:3353): the living actors of the reference get full body and shield; ai_allow_dormant (:1363): squad->disable_dormant keeps the squad's actors awake */
        setup();
        ai_reset(&state, &campaign, &d);
        game.actors[0].health = 10.0f; game.actors[0].shield = 0.0f; game.actors[1].state = GP_DEAD; game.actors[1].health = 7.0f; game.actors[2].health = 5.0f;
        CHECK(game.actors[0].max_body > 10.0f);
        ai_op(&state, &d, &campaign, &game, AI_OP_RENEW, 0x80000000u, 0, 0);            /* squad a of encounter 0: units 0, 1 and 3 */
        CHECK(game.actors[0].health == game.actors[0].max_body && game.actors[0].shield == game.actors[0].max_shield);
        CHECK(game.actors[1].health == 7.0f);                                           /* a dead actor is not renewed */
        CHECK(game.actors[2].health == 5.0f);                                           /* squad b is not in the reference */
        ai_apply_actor(&state, 0, &game.actors[0]); ai_apply_actor(&state, 2, &game.actors[2]);
        CHECK(!(game.actors[0].ai_flags & GP_AI_FORCE_ACTIVE));
        ai_op(&state, &d, &campaign, &game, AI_OP_ALLOW_DORMANT, 0x80000000u, 0, 0);    /* squad a: no dormancy */
        ai_apply_actor(&state, 0, &game.actors[0]); ai_apply_actor(&state, 2, &game.actors[2]);
        CHECK((game.actors[0].ai_flags & GP_AI_FORCE_ACTIVE) && !(game.actors[2].ai_flags & GP_AI_FORCE_ACTIVE));
        ai_op(&state, &d, &campaign, &game, AI_OP_ALLOW_DORMANT, 0x00000000u, 0, 0);    /* the whole encounter 0 */
        ai_apply_actor(&state, 2, &game.actors[2]);
        CHECK(game.actors[2].ai_flags & GP_AI_FORCE_ACTIVE);
        ai_op(&state, &d, &campaign, &game, AI_OP_ALLOW_DORMANT, 0x00000000u, 0, 1);    /* allowed again */
        ai_apply_actor(&state, 0, &game.actors[0]); ai_apply_actor(&state, 2, &game.actors[2]);
        CHECK(!(game.actors[0].ai_flags & GP_AI_FORCE_ACTIVE) && !(game.actors[2].ai_flags & GP_AI_FORCE_ACTIVE));
        /* 9c (her playtest 2): populate_actors calls ai_apply_actor on a RESIDENT unit every 8 ticks; a seated unit must stay seated (units.c unit_enter_seat), or the rider walks
         * out of the Warthog and the vehicle keeps a stale rider in its seat */
        game.actors[0].ai_flags |= GP_AI_SEATED | GP_AI_HOLD;
        ai_apply_actor(&state, 0, &game.actors[0]);
        CHECK((game.actors[0].ai_flags & GP_AI_SEATED) && !(game.actors[0].ai_flags & GP_AI_HOLD));   /* the seat kept, the rest from the unit as before */
        game.actors[0].ai_flags &= (uint16_t)~GP_AI_SEATED;

        /* ai_set_blind / ai_set_deaf (ai_script.c:1707 / :1681 -> encounters.c:1097 / :1107): the ENCOUNTER of the reference (a squad reference means its encounter), mirrored to the encounter's
         * resident actors at once and every tick, and kept per encounter in the state (ai_senses_get / _set carry it to the save) */
        setup();
        ai_reset(&state, &campaign, &d);
        ai_op(&state, &d, &campaign, &game, AI_OP_SET_BLIND, 0x80000000u, 0, 1);        /* squad a of encounter 0: the whole encounter is blind */
        CHECK(state.encounter[0].senses == AI_SENSE_BLIND && state.encounter[1].senses == 0);
        CHECK((game.actors[0].ai_flags & GP_AI_BLIND) && (game.actors[1].ai_flags & GP_AI_BLIND) && (game.actors[2].ai_flags & GP_AI_BLIND) && !(game.actors[0].ai_flags & GP_AI_DEAF));
        ai_update(&state, &d, &campaign, &game, NULL);
        CHECK((game.actors[0].ai_flags & GP_AI_BLIND) && (game.actors[3].ai_flags & GP_AI_BLIND));   /* ai_update rebuilds the flags and keeps them */
        ai_op(&state, &d, &campaign, &game, AI_OP_SET_DEAF, 0x00000000u, 0, 1);
        CHECK(state.encounter[0].senses == (AI_SENSE_BLIND | AI_SENSE_DEAF) && (game.actors[0].ai_flags & GP_AI_DEAF));
        {
            uint32_t blind[CAMPAIGN_MAX_ENCOUNTERS / 32], deaf[CAMPAIGN_MAX_ENCOUNTERS / 32], blind2[CAMPAIGN_MAX_ENCOUNTERS / 32], deaf2[CAMPAIGN_MAX_ENCOUNTERS / 32] = { 0 };
            for (unsigned k = 0; k < CAMPAIGN_MAX_ENCOUNTERS / 32; k++) blind2[k] = 0xffffffffu;
            ai_senses_get(&state, blind, deaf);
            CHECK(blind[0] == 1u && blind[1] == 0 && blind[2] == 0 && deaf[0] == 1u && deaf[1] == 0 && deaf[2] == 0);
            ai_reset(&state, &campaign, &d);
            CHECK(state.encounter[0].senses == 0);                                      /* a fresh state sees and hears */
            ai_senses_set(&state, blind, deaf);
            CHECK(state.encounter[0].senses == (AI_SENSE_BLIND | AI_SENSE_DEAF) && state.encounter[1].senses == 0);
            ai_senses_set(&state, blind2, deaf2);
            CHECK(state.encounter[0].senses == AI_SENSE_BLIND && state.encounter[CAMPAIGN_MAX_ENCOUNTERS - 1].senses == AI_SENSE_BLIND && state.encounter[5].senses == AI_SENSE_BLIND);
            ai_senses_get(&state, blind, deaf);
            CHECK(blind[0] == 0xffffffffu && blind[1] == 0xffffffffu && blind[2] == 0xffffffffu && deaf[0] == 0 && deaf[1] == 0 && deaf[2] == 0);   /* 96 encounters (disc 2) */
        }
        setup();
        ai_reset(&state, &campaign, &d);
        ai_op(&state, &d, &campaign, &game, AI_OP_SET_BLIND, 0x00000001u, 0, 1);
        ai_op(&state, &d, &campaign, &game, AI_OP_SET_BLIND, 0x00000001u, 0, 0);       /* cleared again */
        CHECK(state.encounter[1].senses == 0 && !(game.actors[2].ai_flags & GP_AI_BLIND));
        ai_op(&state, &d, &campaign, &game, AI_OP_SET_BLIND, CAMPAIGN_NONE, 0, 1);     /* the NONE reference does nothing (ai_script.c:1727) */
        ai_op(&state, &d, &campaign, &game, AI_OP_SET_DEAF, 0x0000ffffu, 0, 1);        /* an encounter past the table: ignored */
        CHECK(state.encounter[0].senses == 0 && state.encounter[1].senses == 0);
        ai_op(&state, &d, &campaign, &game, AI_OP_SET_BLIND, 0x80000000u, 0, 1);
        ai_apply_actor(&state, 0, &game.actors[0]);                                     /* a freshly made actor of a blind encounter is blind */
        CHECK(game.actors[0].ai_flags & GP_AI_BLIND);
        game.actors[3].ai_flags = GP_AI_BLIND;
        ai_op(&state, &d, &campaign, &game, AI_OP_BRAINDEAD, 0x80000000u, 0, 1);       /* another order on the unit does not drop the blind bit before the next tick... */
        ai_update(&state, &d, &campaign, &game, NULL);
        CHECK((game.actors[3].ai_flags & GP_AI_BLIND) && (game.actors[3].ai_flags & GP_AI_BRAINDEAD));   /* ...and the tick restores it */

        /* a named biped (CAMP_AI_NAMED | object name, the one spawn row whose flags carry the name): ai_op reaches it, the other units of its squad are not touched */
        setup();
        spawns[3].flags = (7u + 1u) << CAMPAIGN_SPAWN_NAMED_SHIFT;
        ai_reset(&state, &campaign, &d);
        CHECK(ai_command_list_status(&state, &d, &campaign, CAMP_AI_NAMED | 7u) == 0);
        ai_op(&state, &d, &campaign, &game, AI_OP_COMMAND_LIST_UNIT, CAMP_AI_NAMED | 7u, 2u | 1u << 16, 2u | 1u << 16);
        CHECK(state.unit[3].cl.list == 2 && state.unit[0].cl.list == -1 && state.unit[1].cl.list == -1);
        CHECK(ai_command_list_status(&state, &d, &campaign, CAMP_AI_NAMED | 7u) == 3);
        CHECK(ai_command_list_status(&state, &d, &campaign, CAMP_AI_NAMED | 8u) == 0);  /* another name: nobody */
        ai_op(&state, &d, &campaign, &game, AI_OP_BRAINDEAD, CAMP_AI_NAMED | 7u, 0, 1);
        CHECK((state.unit[3].flags & AI_U_BRAINDEAD) && !(state.unit[0].flags & AI_U_BRAINDEAD));

        /* automatic migration: the definition bit sets the target, the order flips it for the squads of the reference; follow_target_players moves the units of every
         * squad that carries the bit to the target squad whose firing positions are nearest the player (2 wu of hysteresis against the farthest living one) */
        ai_data_t am = d;
        am.encounters = auto_encounters; am.encounter_count = 1; am.squads = auto_squads; am.squad_count = 3; am.positions = auto_positions; am.position_count = 2;
        setup();
        for (unsigned i = 0; i < 5; i++) { spawns[i].encounter = 0; spawns[i].squad = i == 2 ? 1u : (i == 4 ? 2u : 0u); }
        ai_reset(&state, &campaign, &am);
        game.player_pos[0] = 58.0f; game.player_pos[1] = 0.0f; game.player_pos[2] = 0.0f;
        ai_op(&state, &am, &campaign, &game, AI_OP_FOLLOW, 0x00000000u, 0, 1);
        for (int i = 0; i < 16; i++) ai_update(&state, &am, &campaign, &game, NULL);
        CHECK(state.unit[0].squad == 1 && state.unit[1].squad == 1 && state.unit[2].squad == 1 && state.unit[3].squad == 1);   /* nearest group 1 (2 wu) beats group 0 (48 wu) */
        CHECK(state.unit[4].squad == 2);                                                /* squad 2 has no migration bit: it stays */
        ai_op(&state, &am, &campaign, &game, AI_OP_AUTO_MIGRATION, 0x80010000u, 0, 0);   /* squad 1 is no target any more */
        game.player_pos[0] = 59.0f;
        for (int i = 0; i < 15; i++) ai_update(&state, &am, &campaign, &game, NULL);
        CHECK(state.unit[0].squad == 0 && state.unit[2].squad == 0);                    /* only squad 0 is left to go to, wherever the player is */
        ai_op(&state, &am, &campaign, &game, AI_OP_AUTO_MIGRATION, 0x00000000u, 0, 0);   /* the whole encounter off: no target at all */
        ai_op(&state, &am, &campaign, &game, AI_OP_AUTO_MIGRATION, 0x80020000u, 0, 1);   /* squad 2 on, but it has no migration bit: it is not a present squad, so it is no target */
        state.unit[0].squad = 1;
        for (int i = 0; i < 15; i++) ai_update(&state, &am, &campaign, &game, NULL);
        CHECK(state.unit[0].squad == 1);                                                /* nothing to move to */
        ai_op(&state, &am, &campaign, &game, AI_OP_AUTO_MIGRATION, 0x00000000u, 0, 1);   /* the whole encounter on again: squads 0, 1 and 2 */
        for (int i = 0; i < 15; i++) ai_update(&state, &am, &campaign, &game, NULL);
        CHECK(state.unit[0].squad == 1);                                                /* the player stands by group 1 and the unit is already there */
        game.player_pos[0] = 11.0f;
        for (int i = 0; i < 15; i++) ai_update(&state, &am, &campaign, &game, NULL);
        CHECK(state.unit[0].squad == 0 && state.unit[2].squad == 0);                    /* the player came back: group 0 is nearest */
    }

    /* ai_follow_distance (ai_script.c:1508 -> encounter->follow_target_distance, :1521): the tolerance of the follow migration (encounters.c:3862). Squad 0 holds the unit
     * 48 wu from the player, group 1 is 2 wu away: a 50 wu tolerance keeps the unit (2 < 48 - 50 is false); unset (0) is the 2 wu default and the unit moves */
    {
        ai_data_t am = d;
        uint32_t bits;
        float dist;
        am.encounters = auto_encounters; am.encounter_count = 1; am.squads = auto_squads; am.squad_count = 3; am.positions = auto_positions; am.position_count = 2;
        setup();
        for (unsigned i = 0; i < 5; i++) { spawns[i].encounter = 0; spawns[i].squad = i == 2 ? 1u : (i == 4 ? 2u : 0u); }
        ai_reset(&state, &campaign, &am);
        game.player_pos[0] = 58.0f; game.player_pos[1] = 0.0f; game.player_pos[2] = 0.0f;
        dist = 50.0f; memcpy(&bits, &dist, sizeof(bits));
        ai_op(&state, &am, &campaign, &game, AI_OP_FOLLOW_DISTANCE, 0x00000000u, 0, bits);
        CHECK(state.encounter[0].follow_distance == 50.0f);
        ai_op(&state, &am, &campaign, &game, AI_OP_FOLLOW, 0x00000000u, 0, 1);
        for (int i = 0; i < 16; i++) ai_update(&state, &am, &campaign, &game, NULL);
        CHECK(state.unit[0].squad == 0);                                                /* 2 < 48 - 50 is false: the tolerance holds the unit */
        dist = 0.0f; memcpy(&bits, &dist, sizeof(bits));
        ai_op(&state, &am, &campaign, &game, AI_OP_FOLLOW_DISTANCE, 0x00000000u, 0, bits);
        CHECK(state.encounter[0].follow_distance == 0.0f);
        for (int i = 0; i < 16; i++) ai_update(&state, &am, &campaign, &game, NULL);
        CHECK(state.unit[0].squad == 1);                                                /* unset: the 2 wu default, and the unit moves to group 1 */
    }

    vehicle_encounter_checks();
    jackal_cover();   /* last: it loads the b30 weapon tables */
    jackal_panic();   /* after jackal_cover: the tables it loaded */
    grunt_panic();
    grunt_grenade();
    {   /* AIFIRE: a new map starts the counters over (gameplay_init -> gameplay_aifire_reset) */
        uint16_t shots = 7;
        gameplay_init(&game, 1, 5);
        CHECK(gameplay_aifire_worst(&shots) == -1 && shots == 0);   /* the counters start over with the map */
    }
    hunter_charge();
    printf("ai checks: %s\n", failed ? "FAILED" : "passed");
    return failed != 0;
}
