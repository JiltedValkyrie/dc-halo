/* Host test of src/mp_hud.h (MULTIPLAYER HUD text and sounds, OpenCE 1:1 but the named departures; docs/archive/multiplayer/MP_PORT_PLAN.md S6 HUD). Run by
 * tests/test_mp_engine.py. */
#include <stdio.h>
#include <string.h>
#include "mp_hud.h"
#include "mp_presets.h"

static int failures;
#define CHECK(c, msg) do { if (!(c)) { failures++; fprintf(stderr, "FAIL %s:%d %s\n", __FILE__, __LINE__, msg); } } while (0)
#define SAME(text, want, msg) do { if (strcmp((text), (want))) { failures++; fprintf(stderr, "FAIL %s:%d %s: '%s' want '%s'\n", __FILE__, __LINE__, msg, (text), (want)); } } while (0)

static void king_time_line(void) {   /* the time types print their score as m:ss, Race its laps, and keep the line up after 15 s */
    mp_game_t g;
    mp_variant_t v;
    char out[64];
    mp_variant_preset(&v, MP_PRESET_KING);
    mp_game_init(&g, &v, 2, NULL);
    g.p[0].score = 90;   /* ticks */
    g.tick = 20 * MP_TICKS_PER_SECOND;
    CHECK(mp_hud_state_line(out, sizeof(out), &g, 0, 1) && strstr(out, ":03"), "King: the score line stays up and reads m:ss");
    mp_variant_preset(&v, MP_PRESET_RACE);
    mp_game_init(&g, &v, 2, NULL);
    g.p[0].score = 2 * 33 + 1;
    g.tick = 20 * MP_TICKS_PER_SECOND;
    CHECK(mp_hud_state_line(out, sizeof(out), &g, 0, 1) && strstr(out, "2"), "Race: laps");
    mp_variant_slayer(&v, 0);
    mp_game_init(&g, &v, 2, NULL);
    g.tick = 20 * MP_TICKS_PER_SECOND;
    CHECK(!mp_hud_state_line(out, sizeof(out), &g, 0, 1), "Slayer: no line after 15 s (unchanged)");
}

static void game(mp_game_t *g, int teams, unsigned count) {
    mp_variant_t v;
    mp_variant_slayer(&v, teams);
    mp_game_init(g, &v, count, NULL);
}

/* level_multiplayer_run's online block */
static void mp_hud_test_online(mp_game_t *g, unsigned me, unsigned humans, const char *const *human, unsigned count) {
    game(g, 0, count);
    g->name[0] = mp_hud_wire_name(g, me, humans, human[me]);
    for (unsigned p = 1; p < count; p++) {
        const unsigned wire = p == me ? 0u : p;
        g->name[p] = mp_hud_wire_name(g, wire, humans, wire < humans ? human[wire] : NULL);
    }
}

static void words(void) {
    CHECK(mp_hud_text(35) == NULL && mp_hud_text(179) == NULL, "past the table: none");
    SAME(mp_hud_text(36), "1st", "place 0");
    SAME(mp_hud_text(141), "You scored %d to %d.", "CTF capture, you");
    SAME(mp_hud_text(155), "%s (%d seconds)", "King, you are on the hill");
    SAME(mp_hud_text(158), "Time", "King, the time column header");
    SAME(mp_hud_text(0x4E), "%s was killed by %s", "killed_by_player 0x4E");
    SAME(mp_hud_text(0x5E), "You killed %s (%d)", "killed_enemy_with_score 0x5E");
    SAME(mp_hud_text(0x61), "Rejoin in %d", "respawn_timer 0x61");
    SAME(mp_hud_text(0x64), "Hold BACK for score", "press_back_for_score 0x64");
    SAME(mp_hud_text(0x65), "Teleporter is blocked", "the teleporter's blocked message 0x65 (F15.tele)");
    char out[64];
    mp_hud_arg_t a[2] = { { "Bot 3", 0 }, { NULL, -2 } };
    mp_hud_format(out, sizeof(out), "You killed %s (%d)", a, 2);
    SAME(out, "You killed Bot 3 (-2)", "sd format");
    mp_hud_format(out, sizeof(out), "In %s place with %s %s", a, 1);
    SAME(out, "In Bot 3 place with", "missing arguments print nothing, trailing spaces cut");
    mp_hud_format(out, 8, "Killtacular! (%d)", a + 1, 1);
    SAME(out, "Killtac", "cut at the buffer");
}

static void kill_feed(void) {
    mp_game_t g;
    char out[96];
    int snd;
    game(&g, 0, 4);
    /* the human kills bot 2: the dead reads killed_by_player, the human killed_enemy with his score */
    mp_kill_msgs_t m = mp_player_killed(&g, 0, 2);
    CHECK(m.to_dead == MP_MSG_KILLED_BY_PLAYER && m.to_killer == MP_MSG_KILLED_ENEMY, "messages");
    mp_hud_kill_text(out, sizeof(out), &g, m.to_killer, 0, 2, &snd);
    SAME(out, "You killed AceReddick (1)", "killer, with score");
    CHECK(snd == MP_NONE, "a single kill plays nothing");
    mp_hud_kill_text(out, sizeof(out), &g, m.to_dead, 2, 0, &snd);
    SAME(out, "AceReddick was killed by Spartan", "the dead's own name first");
    /* within 4 s: a double kill, its sound */
    g.tick += 30;
    m = mp_player_killed(&g, 0, 3);
    CHECK(m.to_killer == MP_MSG_DOUBLE_KILL, "double");
    mp_hud_kill_text(out, sizeof(out), &g, m.to_killer, 0, 3, &snd);
    SAME(out, "Double Kill! (2)", "double with score");
    CHECK(snd == MP_SOUND_DOUBLE_KILL, "double_kill sound 14");
    int s2;
    CHECK(mp_hud_kill_string(MP_MSG_TRIPLE_KILL, &s2) == 0x5A && s2 == MP_SOUND_TRIPLE_KILL, "triple");
    CHECK(mp_hud_kill_string(MP_MSG_MULTI_KILL, &s2) == 0x59 && s2 == MP_SOUND_KILLTACULAR, "multi = killtacular");
    CHECK(mp_hud_kill_string(MP_MSG_FIVE_IN_ROW, &s2) == 0x5D && s2 == MP_SOUND_KILLING_SPREE, "five = killing spree");
    CHECK(mp_hud_kill_string(MP_MSG_TEN_IN_ROW, &s2) == 0x5C && s2 == MP_SOUND_RUNNING_RIOT, "ten = running riot");
    /* suicide, unknown */
    m = mp_player_killed(&g, 1, 1);
    mp_hud_kill_text(out, sizeof(out), &g, m.to_dead, 1, 1, &snd);
    SAME(out, "Gad8008 committed suicide", "self");
    CHECK(m.to_killer == MP_MSG_NONE && mp_hud_kill_text(out, sizeof(out), &g, m.to_killer, 1, 1, &snd) == 0 && out[0] == 0, "no killer message on a suicide");
    m = mp_player_killed(&g, MP_NONE, 0);
    mp_hud_kill_text(out, sizeof(out), &g, m.to_dead, 0, MP_NONE, &snd);
    SAME(out, "Spartan died", "unknown");
    /* team kill: betrayed / You betrayed, no score in the line */
    game(&g, 1, 4);   /* teams 0 1 0 1 */
    m = mp_player_killed(&g, 0, 2);
    mp_hud_kill_text(out, sizeof(out), &g, m.to_killer, 0, 2, &snd);
    SAME(out, "You betrayed Gad8008", "killed_friendly");
    mp_hud_kill_text(out, sizeof(out), &g, m.to_dead, 2, 0, &snd);
    SAME(out, "Gad8008 was betrayed by Spartan", "killed_by_friendly_fire");
    /* team score in Team Slayer: the human's team has -1, a kill makes it 0 */
    m = mp_player_killed(&g, 0, 1);
    mp_hud_kill_text(out, sizeof(out), &g, m.to_killer, 0, 1, &snd);
    SAME(out, "You killed AceReddick (0)", "get_player_score(killer, TRUE): the team's");
    /* #99: only Slayer and the terminator ball rasterize the score; KotH printed its hill ticks ("You killed AceReddick (3444)") */
    game(&g, 0, 4);
    g.v.mode = MP_MODE_KING;
    m = mp_player_killed(&g, 0, 2);
    mp_hud_kill_text(out, sizeof(out), &g, m.to_killer, 0, 2, &snd);
    SAME(out, "You killed AceReddick", "KotH: no score");
    g.tick += 30;
    m = mp_player_killed(&g, 0, 3);
    mp_hud_kill_text(out, sizeof(out), &g, m.to_killer, 0, 3, &snd);
    SAME(out, "Double Kill!", "KotH double: no score");
    CHECK(snd == MP_SOUND_DOUBLE_KILL, "KotH double keeps its sound");
    g.v.mode = MP_MODE_ODDBALL; g.v.ball_type = 0;
    CHECK(!mp_hud_rasterize_score(&g), "oddball normal ball: no score");
    g.v.ball_type = 2;
    CHECK(mp_hud_rasterize_score(&g), "oddball terminator: score (terminator_scoring_rules)");
    g.v.mode = MP_MODE_CTF;
    CHECK(!mp_hud_rasterize_score(&g), "CTF: no score");
}

static void names(void) {   /* Scholar's pick (docs/archive/multiplayer/MP_BOT_NAMES.md) */
    mp_game_t g;
    static const char *const ffa[8] = { "Spartan", "Gad8008", "AceReddick", "Baronmind", "Knuckles", "Amy", "Belladonna", "Valkyrie" };
    game(&g, 0, 8);
    for (int p = 0; p < 8; p++) SAME(mp_hud_name(&g, p), ffa[p], "free for all: row = slot");
    /* #41: the CUSTOMISE NAME is the human's (8 characters at most); empty or none: Spartan */
    mp_hud_set_human_name(&g, "VALKYRIE");
    SAME(mp_hud_name(&g, 0), "VALKYRIE", "her name");
    SAME(mp_hud_name(&g, 1), "Gad8008", "the bots keep theirs");
    g.name[0] = "ONLINE";
    SAME(mp_hud_name(&g, 0), "ONLINE", "online ticket name wins over configured offline name");
    g.name[0] = NULL;
    SAME(mp_hud_name(&g, 0), "VALKYRIE", "leaving online name restores configured offline name");
    mp_hud_set_human_name(&g, "ABCDEFGHIJ");
    SAME(mp_hud_name(&g, 0), "ABCDEFGH", "8 characters at most");
    mp_hud_set_human_name(&g, "");
    SAME(mp_hud_name(&g, 0), "Spartan", "no name: Spartan");
    mp_hud_set_human_name(&g, "VALKYRIE"); mp_hud_set_human_name(&g, NULL);
    SAME(mp_hud_name(&g, 0), "Spartan", "none: Spartan");
    mp_variant_t v;
    int8_t team[MP_MAX_PLAYERS];
    mp_variant_slayer(&v, 1);
    mp_teams_fill(team, 8, 0);   /* the human on red: bots 1 3 5 7 blue, 2 4 6 red */
    mp_game_init(&g, &v, 8, team);
    static const char *const red_own[8] = { "Spartan", "AceReddick", "Gad8008", "Knuckles", "Baronmind", "Belladonna", "Amy", "Valkyrie" };
    for (int p = 0; p < 8; p++) SAME(mp_hud_name(&g, p), red_own[p], "red odd rows, blue even; the fourth blue bot takes the free row");
    mp_teams_fill(team, 8, 1);   /* the human on blue: bots 1 3 5 7 red */
    mp_game_init(&g, &v, 8, team);
    static const char *const blue_own[8] = { "Spartan", "Gad8008", "AceReddick", "Baronmind", "Knuckles", "Amy", "Belladonna", "Valkyrie" };
    for (int p = 0; p < 8; p++) SAME(mp_hud_name(&g, p), blue_own[p], "four red bots on the odd rows, three blue on the even");
    CHECK(mp_hud_name(&g, 8)[0] == 0 && mp_hud_name(&g, -1)[0] == 0, "not a player: empty");
    /* network names by wire slot, 2 humans + 2 bots, as level.c fills them: each human's own name on both ends, every bot its wire row on both */
    { static const char *const human[2] = { "HOST", "GUEST" };
      for (unsigned me = 0; me < 2; me++) {
          mp_hud_test_online(&g, me, 2, human, 4);
          SAME(mp_hud_name(&g, 0), human[me], "your own name, not the offline Spartan");
          SAME(mp_hud_name(&g, 1), human[me ^ 1u], "the other human's own name, never a bot row");
          SAME(mp_hud_name(&g, 2), "AceReddick", "a bot's wire row, the same on both consoles");
          SAME(mp_hud_name(&g, 3), "Baronmind", "a bot's wire row, the same on both consoles");
      }
      char line[96]; int sound;
      mp_hud_test_online(&g, 0, 2, human, 4);
      CHECK(mp_hud_kill_text(line, sizeof line, &g, MP_MSG_KILLED_BY_PLAYER, 0, 1, &sound) > 0 && strstr(line, "HOST") && strstr(line, "GUEST") && !strstr(line, "Gad8008") && !strstr(line, "Spartan"), "the feed names both humans");
      { static const char *const longest[2] = { "ABCDEFGHIJK", "ABCDEFGHI-2" };   /* the longest roster names (net_roster.h): the feed's buffer holds both whole */
        mp_hud_test_online(&g, 0, 2, longest, 4);
        CHECK(mp_hud_kill_text(line, sizeof line, &g, MP_MSG_KILLED_BY_PLAYER, 0, 1, &sound) > 0 && strstr(line, longest[0]) && strstr(line, longest[1]), "the longest names fit the feed"); }
      SAME(mp_hud_wire_name(&g, 0, 1, ""), MP_HUD_HUMAN_NAME, "an empty wire name is never a blank label");
      game(&g, 0, 2);
      SAME(mp_hud_wire_name(&g, 1, 1, NULL), "Gad8008", "no draw: a lone host's first bot keeps its name");
      SAME(mp_hud_name(&g, 0), MP_HUD_HUMAN_NAME, "offline: the human stays Spartan");
      SAME(mp_hud_name(&g, 1), "Gad8008", "offline, no draw: the bot stays Gad8008");
      { /* #169 S0: the draw: seven rows of 14, no repeat, the same for the same seed (every console of a match), the names and wire names follow it */
        static mp_game_t a, b;
        unsigned new_rows = 0, seeds_differ = 0;
        for (uint32_t seed = 0; seed < 64; seed++) {
            game(&a, 0, 8); game(&b, 0, 8);
            mp_hud_bot_draw(&a, seed * 2654435761u); mp_hud_bot_draw(&b, seed * 2654435761u);
            CHECK(!memcmp(a.bot_row, b.bot_row, sizeof a.bot_row), "same seed, same seven");
            unsigned seen = 0;
            for (unsigned k = 0; k < 7; k++) {
                const unsigned row = mp_hud_bot_row(&a, k);
                CHECK(row < MP_BOT_NAME_ROWS && !(seen >> row & 1u), "seven different rows of the 14");
                seen |= 1u << row;
                SAME(mp_hud_name(&a, (int)k + 1), mp_hud_bot_names[row], "free for all: the name of the drawn row");
                SAME(mp_hud_wire_name(&a, k + 1u, 1, NULL), mp_hud_bot_names[row], "online: the wire row's draw, the same on both consoles");
            }
            new_rows |= seen >> 7;
            game(&b, 0, 8); mp_hud_bot_draw(&b, seed * 2654435761u + 1u);
            seeds_differ |= (unsigned)memcmp(a.bot_row, b.bot_row, sizeof a.bot_row) != 0;
        }
        CHECK(new_rows == 0x7Fu, "over 64 matches every one of rows 8..14 plays");
        CHECK(seeds_differ, "another seed, another seven");
        for (unsigned k = 0; k < MP_BOT_NAME_ROWS; k++) CHECK(strlen(mp_hud_bot_names[k]) <= 10, "her names 10 characters at most (Belladonna; the human callsign takes 12)");
        SAME(mp_hud_bot_names[11], "Razorwind", "row 12: her rename of Hunter (2026-11-09), kept");
        SAME(mp_hud_bot_names[0], "Gad8008", "row 1: her names (2026-11-09)");
        SAME(mp_hud_bot_names[5], "Belladonna", "row 6: her names (2026-11-09)");
        SAME(mp_hud_bot_names[13], "Asmonbald", "row 14: her names (2026-11-09)");
      }
    }
}

static void places(void) {
    mp_game_t g;
    char out[96];
    int tied;
    game(&g, 0, 3);
    CHECK(mp_rank_place(&g, 0, &tied) == 0 && tied, "all at 0: tied first");
    mp_hud_score_line(out, sizeof(out), &g, 0);
    SAME(out, "Tied for 1st place with 0", "tied first");
    mp_player_killed(&g, 1, 2);
    mp_hud_score_line(out, sizeof(out), &g, 0);
    SAME(out, "In 2nd place with 0", "behind bot 1; bot 2 has the same score and a death more, so ranks below (fewer deaths first)");
    CHECK(mp_rank_place(&g, 0, &tied) == 1 && !tied, "second alone");
    CHECK(mp_rank_place(&g, 2, &tied) == 2 && !tied, "fewer deaths rank first");
    mp_player_killed(&g, 0, 2);
    mp_player_killed(&g, 0, 2);
    mp_hud_score_line(out, sizeof(out), &g, 0);
    SAME(out, "In 1st place with 2", "first alone");
    /* team lines */
    game(&g, 1, 4);
    mp_hud_score_line(out, sizeof(out), &g, 0);
    SAME(out, "Teams tied at 0", "teams tied");
    mp_player_killed(&g, 0, 1);
    mp_hud_score_line(out, sizeof(out), &g, 0);
    SAME(out, "Red leads Blue 1 to 0", "red leads");
    mp_player_killed(&g, 1, 0); mp_player_killed(&g, 3, 2);
    mp_hud_score_line(out, sizeof(out), &g, 1);
    SAME(out, "Blue leads Red 2 to 1", "blue leads");
}

static void outcomes(void) {
    mp_game_t g;
    char out[96];
    game(&g, 0, 2);
    g.over = 1;
    mp_hud_score_line(out, sizeof(out), &g, 0);
    SAME(out, "Game ends in a draw", "free for all, shared first");
    mp_player_killed(&g, 0, 1);
    mp_hud_score_line(out, sizeof(out), &g, 0);
    SAME(out, "You won", "first");
    mp_hud_score_line(out, sizeof(out), &g, 1);
    SAME(out, "You lost", "second");
    game(&g, 1, 2);
    g.over = 1;
    mp_player_killed(&g, 1, 0);
    mp_hud_score_line(out, sizeof(out), &g, 0);
    SAME(out, "Your team lost", "team lost");
    mp_hud_score_line(out, sizeof(out), &g, 1);
    SAME(out, "Your team won", "team won");
    game(&g, 1, 1);   /* no bots: multiple_teams_alive is TRUE for one player, so the scores decide: 0 = 0 a draw */
    g.over = 1;
    mp_hud_score_line(out, sizeof(out), &g, 0);
    SAME(out, "Game ends in a draw", "one player, no score");
}

static void state_line(void) {
    mp_game_t g;
    char out[96];
    game(&g, 0, 2);
    CHECK(mp_hud_state_line(out, sizeof(out), &g, 0, 0) > 0, "not spawned yet");
    SAME(out, "Waiting for space to clear", "no timer, no unit");
    mp_hud_state_line(out, sizeof(out), &g, 0, 1);
    SAME(out, "Tied for 1st place with 0", "the first 15 s: the score line (DEPARTURE for Hold BACK for score)");
    g.tick = 15 * 30;
    CHECK(mp_hud_state_line(out, sizeof(out), &g, 0, 1) == 0 && out[0] == 0, "after 15 s alive: none");
    mp_player_killed(&g, 1, 0);   /* suicide penalty off: killed by a player, respawn_time 0 -> MAX 90 */
    CHECK(g.p[0].respawn_timer == 90, "the 3 s floor");
    mp_hud_state_line(out, sizeof(out), &g, 0, 0);
    SAME(out, "Rejoin in 3", "respawn_timer / 30");
    g.p[0].respawn_timer = 29;
    mp_hud_state_line(out, sizeof(out), &g, 0, 0);
    SAME(out, "Rejoin in 0", "integer seconds as OpenCE");
    g.over = 1;
    mp_hud_state_line(out, sizeof(out), &g, 1, 1);
    SAME(out, "You won", "the outcome once over");
}

static void sound_queue(void) {
    mp_sound_queue_t q;
    CHECK(!mp_sound_queueable(MP_SOUND_COUNTDOWN_FOR_RESPAWN) && !mp_sound_queueable(MP_SOUND_PLAYER_RESPAWN) && !mp_sound_queueable(26) && !mp_sound_queueable(42),
          "26..31 and 42 play at once");
    CHECK(!mp_sound_queueable(27) && !mp_sound_queueable(28) && !mp_sound_queueable(30) && !mp_sound_queueable(MP_SOUND_TING), "QUEUE 3.8: the teleporter, flag failure, hill move and ting play at once too (not spoken lines)");
    CHECK(mp_sound_queueable(0) && mp_sound_queueable(25) && mp_sound_queueable(32) && mp_sound_queueable(41) && mp_sound_queueable(MP_SOUND_DOUBLE_KILL), "the rest queue");
    mp_sound_queue_init(&q);
    CHECK(q.count == 1 && q.q[0].sound == MP_NONE && q.q[0].delay == 60, "the 2 s empty head");
    CHECK(mp_sound_queue_play(&q, MP_SOUND_COUNTDOWN_FOR_RESPAWN, 3) == MP_SOUND_COUNTDOWN_FOR_RESPAWN && q.count == 1, "countdown: at once, not queued");
    CHECK(mp_sound_queue_play(&q, MP_SOUND_DOUBLE_KILL, 40) == MP_NONE && q.count == 2, "a kill sound waits behind the head");
    CHECK(mp_sound_queue_play(&q, MP_SOUND_TRIPLE_KILL, 10) == MP_NONE && q.count == 3, "and the next behind it");
    int started = MP_NONE, at = -1;
    for (int t = 1; t <= 60 && started == MP_NONE; t++) { started = mp_sound_queue_update(&q); at = t; }
    CHECK(started == MP_SOUND_DOUBLE_KILL && at == 60 && q.count == 2, "the double starts when the head's 60 ticks run out");
    started = MP_NONE;
    for (int t = 1; t <= 45 && started == MP_NONE; t++) { started = mp_sound_queue_update(&q); at = t; }
    CHECK(started == MP_SOUND_TRIPLE_KILL && at == 45, "the triple after the double's length + 5");
    for (int t = 0; t < 15; t++) mp_sound_queue_update(&q);
    CHECK(q.count == 0, "empty");
    CHECK(mp_sound_queue_play(&q, MP_SOUND_KILLING_SPREE, 20) == MP_SOUND_KILLING_SPREE && q.count == 1, "an empty queue plays at once");
    mp_sound_queue_init(&q);
    for (int k = 0; k < 6; k++) mp_sound_queue_play(&q, MP_SOUND_SLAYER, 1);
    CHECK(q.count == MP_SOUND_QUEUE_MAX, "five at most, the rest dropped");
    CHECK(mp_sound_queue_play(&q, -1, 0) == MP_NONE && mp_sound_queue_play(&q, MP_SOUND_COUNT, 0) == MP_NONE, "out of the enum");
}

/* every retail preset's place line with a tie (Lead 11-04, her \"Tied for 3rd place with  :00\"): a points type never prints a time, a time type prints m:ss with no blank minute and no double space */
static void place_line_audit(void) {
    for (int id = 0; id < MP_PRESET_COUNT; id++) {
        mp_game_t g;
        mp_variant_t v;
        char out[96];
        mp_variant_preset(&v, id);
        if (v.teams) continue;   /* a team game's line is the team branch ("Red leads Blue", "Teams tied at") */
        mp_game_init(&g, &v, 4, NULL);
        const int time_type = v.mode == MP_MODE_KING || (v.mode == MP_MODE_ODDBALL && v.ball_type != 2);
        for (int s = 0; s < 3; s++) {   /* 0 s, 59 s, 61 s of time; 0, 5, 40 points */
            const int32_t value = time_type ? (s == 0 ? 0 : s == 1 ? 59 * MP_TICKS_PER_SECOND : 61 * MP_TICKS_PER_SECOND) : (s == 0 ? 0 : s == 1 ? 5 : 40);
            for (int p = 0; p < 4; p++) g.p[p].score = v.mode == MP_MODE_RACE ? value * 33 : value;
            CHECK(mp_hud_score_line(out, sizeof(out), &g, 2) > 0 && strstr(out, "Tied for"), "a tie reads Tied for");
            CHECK(!strstr(out, "  ") && !strstr(out, " :"), "no double space, no blank minute");
            CHECK(!!strchr(out, ':') == time_type, time_type ? "a time type prints m:ss" : "a points type prints no time");
            if (time_type && s == 1) CHECK(strstr(out, "0:59"), "59 s reads 0:59");
            if (time_type && s == 2) CHECK(strstr(out, "1:01"), "61 s reads 1:01");
            if (!time_type && s == 0) CHECK(strstr(out, "with 0"), "0 points reads 0");
        }
    }
}

int main(void) {
    words(); names(); kill_feed(); places(); outcomes(); state_line(); sound_queue(); king_time_line(); place_line_audit();
    printf("mp_hud: %d failures\n", failures);
    return failures != 0;
}
