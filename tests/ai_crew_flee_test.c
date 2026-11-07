/* F-A10-CREW-FLEE (#11, OPEN): a10 containment_1's flee_crewman (squad initial state "fleeing", no command list, no move positions) never leaves its spawn in the port.
 * The REAL src/gameplay.c + src/ai.c over the real a10a collision BSP and ai.bin (the tests/ai_walk_test.c world, included below with its main renamed). The test pins the CURRENT
 * behaviour: a crew spawned at the squad's first starting location with nobody to see walks 0 wu in 30 s and stays out of volume containment_1_trigger_3 (the "all inside"
 * wait of the mission script, instr 193, then never passes). It FLIPS when Senior lands a crew flee action: the test then fails on "stood still", which is the signal to
 * turn the expectation (reaches the box) and rename the row to DONE.
 *   ai_crew_flee_test <a10a.dcc> <a10a.dcb> <a10a.dcv> <ai.bin> <spawn x y z> <box lo x y z> <box hi x y z>
 * OpenCE: ai/actions.c:689 global_default_states (initial "fleeing" 11 -> default state 8), ai/action_flee.c (flee to encounter firing positions on a threat). Port: src/ai.c
 * squad_mask 789-791 (0 unless SEARCHING / GUARDING / engaged), squad_tick 1311-1316 (`!mask` -> chase, which idles unengaged), cover_tick 1203 (no panic defense for GP_CREW). */
#define main ai_walk_main
#include "ai_walk_test.c"
#undef main

static int inside(const float p[3], const float lo[3], const float hi[3]) {
    for (int k = 0; k < 3; k++) if (p[k] < lo[k] || p[k] > hi[k]) return 0;
    return 1;
}

int main(int argc, char **argv) {
    if (argc < 14) { fprintf(stderr, "usage: ai_crew_flee_test a10a.dcc a10a.dcb a10a.dcv ai.bin sx sy sz lox loy loz hix hiy hiz\n"); return 2; }
    if (load_level(argv[1], argv[2], argv[3]) != 0) { fprintf(stderr, "level load failed\n"); return 2; }
    {
        char dcm[1024];
        snprintf(dcm, sizeof dcm, "%s", argv[1]);
        size_t n = strlen(dcm);
        if (n > 4) memcpy(dcm + n - 4, ".dcm", 4);
        amove_set_enabled(1);
        CHECK(amove_load(dcm) == 0);
        gameplay_set_move_actor(w_move_slot);
        ai_set_body_trace_actor(ai_body_actor_cb);
    }
    shot_game = &game;
    ai_data_t real;
    if (ai_load(&real, argv[4]) != 0) { fprintf(stderr, "ai.bin load failed\n"); return 2; }
    float spawn[3], lo[3], hi[3];
    for (int k = 0; k < 3; k++) { spawn[k] = (float)atof(argv[5 + k]); lo[k] = (float)atof(argv[8 + k]); hi[k] = (float)atof(argv[11 + k]); }
    /* the squad: initial state fleeing, in an encounter with a firing position within 25 wu of the spawn (containment_1) */
    int enc = -1, sq = -1;
    for (uint32_t e = 0; e < real.encounter_count && enc < 0; e++) {
        const ai_encounter_t *E = &real.encounters[e];
        int close_by = 0;
        for (uint32_t i = 0; i < E->position_count; i++) if (dist2d(real.positions[E->first_position + i].pos, spawn) < 25.0f) close_by = 1;
        for (uint32_t s = 0; s < E->squad_count; s++)
            if (close_by && real.squads[E->first_squad + s].initial == AI_STATE_FLEEING) { enc = (int)e; sq = (int)s; break; }
    }
    CHECK(enc >= 0);
    if (enc < 0) { printf("FAILED\n"); return 1; }
    printf("crew_enc %d\ncrew_squad %d\n", enc, sq);
    float feet[3];
    CHECK(floor_pos(spawn, feet));
    CHECK(!inside(feet, lo, hi));   /* the spawn is outside the box */
    uint16_t encs[1] = { (uint16_t)enc };
    uint8_t sqs[1] = { (uint8_t)sq }, pls[1] = { 0 };
    {
        const int16_t p = real.squads[real.encounters[enc].first_squad + sq].platoon;
        pls[0] = p >= 0 ? (uint8_t)p : 0;
    }
    new_campaign(1, encs, sqs, pls);
    amove_reset_all();
    gameplay_init(&game, 1, 777);
    game.player.god_mode = 1;
    memcpy(game.player_pos, far_player, 12);
    const int slot = gameplay_spawn(&game, 0, (uint16_t)enc, 100, GP_CREW, GP_HUMAN, feet, 0.0f);
    CHECK(slot >= 0);
    ai_reset(&state, &campaign, &real);
    ai_apply_actor(&state, 0, &game.actors[0]);
    float path = 0.0f, prev[3], reached_tick = -1.0f;
    memcpy(prev, game.actors[0].pos, 12);
    for (long t = 0; t < 900; t++) {   /* 30 s */
        ai_update(&state, &real, &campaign, &game, &ai_world_default);
        gameplay_update(&game, GP_STEP, far_player, &combat);
        amove_settle(game.tick, settle_slot_of, NULL);
        fall_kills(&game);
        path += dist2d(game.actors[0].pos, prev);
        memcpy(prev, game.actors[0].pos, 12);
        if (reached_tick < 0.0f && inside(game.actors[0].pos, lo, hi)) reached_tick = (float)t;
    }
    const gameplay_actor_t *a = &game.actors[0];
    printf("crew_start %.3f %.3f\ncrew_end %.3f %.3f\ncrew_path %.3f\ncrew_dead %d\ncrew_inside_tick %.0f\ncrew_goal_valid %d\n",
           (double)feet[0], (double)feet[1], (double)a->pos[0], (double)a->pos[1], (double)path, a->state == GP_DEAD, (double)reached_tick, a->goal_valid);
    CHECK(a->state != GP_DEAD);
    CHECK(dist2d(a->pos, feet) < 0.5f);       /* CURRENT behaviour: it stood still */
    CHECK(reached_tick < 0.0f);               /* ... and never reached volume containment_1_trigger_3 */
    printf(failed ? "FAILED\n" : "ok\n");
    return failed != 0;
}
