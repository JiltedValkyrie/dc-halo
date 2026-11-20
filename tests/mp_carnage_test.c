/* tests/mp_carnage_test.c (F15.e): src/mp_carnage.h, the match's CARNAGE REPORT (OpenCE game/game_engine.c:2724-3021) and SCOREBOARD (:2037), with
 * src/menu_widgets.c and a sink that records the text. Run by tests/test_mp_engine.py MpCarnage. */
#include <stdio.h>
#include <string.h>
#include "mp_carnage.h"

static int failures;
#define CHECK(c) do { if (!(c)) { failures++; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)

static char said[96][48];
static uint32_t said_c[96];
static int said_x[96], said_y[96], said_n, accent, rects, you_bar, scrim, board;
static void rect(void *u, int x, int y, int w, int h, uint32_t c) {
    (void)u; (void)y; (void)h;
    rects++;
    if ((c & 0x00ffffffu) == (MW_ACCENT & 0x00ffffffu)) accent++;
    if (c == MP_CARNAGE_YOU) you_bar++;
    if (x == 0 && w == 640) scrim++;
    if (c == MP_SCOREBOARD_BG) board++;
}
static void text(void *u, mw_font_t f, int x, int b, const char *s, uint32_t c, int p) {
    (void)u; (void)f; (void)p;
    if ((c & 0x00ffffffu) == (MW_ACCENT & 0x00ffffffu)) accent++;
    if (said_n < 96) { snprintf(said[said_n], sizeof(said[0]), "%s", s); said_c[said_n] = c; said_x[said_n] = x; said_y[said_n++] = b; }
}
static int width(void *u, mw_font_t f, const char *s, int p) { (void)u; (void)f; return (int)strlen(s) * 8 * p / 100; }
static int find(const char *s) { for (int i = 0; i < said_n; i++) if (!strcmp(said[i], s)) return i; return -1; }
static int find_at(const char *s, int x) { for (int i = 0; i < said_n; i++) if (!strcmp(said[i], s) && said_x[i] == x) return i; return -1; }
static void reset(void) { said_n = accent = rects = you_bar = scrim = board = 0; }

int main(void) {
    const mw_sink_t sink = { NULL, rect, text, width, NULL, NULL, NULL, NULL };
    mp_variant_t v;
    mp_game_t g;

    /* free for all: 4 players ranked by score, then kills, fewer deaths, more assists; a shared place keeps slot order */
    mp_variant_slayer(&v, 0);
    mp_game_init(&g, &v, 4, NULL);
    g.p[0].score = 3; g.p[0].kills = 3; g.p[0].deaths = 2; g.p[0].assists = 1;
    g.p[1].score = 5; g.p[1].kills = 5; g.p[1].deaths = 1;
    g.p[2].score = 3; g.p[2].kills = 3; g.p[2].deaths = 2; g.p[2].assists = 1;
    g.p[3].score = 3; g.p[3].kills = 4; g.p[3].deaths = 0;
    mp_carnage_row_t r[MP_MAX_PLAYERS];
    CHECK(mp_carnage_rows(&g, r) == 4);
    CHECK(r[0].player == 1 && r[0].place == 0 && !r[0].tied);
    CHECK(r[1].player == 3 && r[1].place == 1 && !r[1].tied);   /* the same score, more kills */
    CHECK(r[2].player == 0 && r[2].place == 2 && r[2].tied && r[3].player == 2 && r[3].place == 2 && r[3].tied);
    g.p[2].assists = 0;
    CHECK(mp_carnage_rows(&g, r) == 4 && r[2].player == 0 && r[2].place == 2 && !r[2].tied && r[3].place == 3);   /* assists: the last tie break */
    g.p[2].assists = 1;
    g.p[2].in_game = 0;
    CHECK(mp_carnage_rows(&g, r) == 3 && !r[2].tied);
    g.p[2].in_game = 1;

    /* the postgame report: OpenCE's places (game_engine.c:2832-2957) */
    reset();
    mp_carnage_draw(&sink, &g, "BLOOD GULCH", MP_CARNAGE_PROMPT, 0, 0);
    CHECK(find("CARNAGE REPORT") >= 0 && find("SLAYER    BLOOD GULCH    GAME OVER") < 0 && find("SLAYER    BLOOD GULCH    IN PROGRESS") >= 0);
    CHECK(find_at("Place", 50) >= 0 && find_at("Name", 125) >= 0 && find_at("Score", 250) >= 0 && find_at("Kills", 350) >= 0 && find_at("Assists", 410) >= 0 && find_at("Deaths", 500) >= 0);
    CHECK(said_y[find("Place")] == 126);   /* row 7 */
    CHECK(find("Red Team") < 0 && find("1st") >= 0 && said_y[find("1st")] == 144 && find("3rd") >= 0 && find("3rd=") < 0);   /* no tie mark in a row (:2838) */
    CHECK(find("Gad8008") >= 0 && find("Gad8008") < find("Baronmind") && find("Baronmind") < find(MP_HUD_HUMAN_NAME) && find(MP_HUD_HUMAN_NAME) < find("AceReddick"));
    CHECK(said_x[find("Gad8008")] == 125 && said_y[find("Gad8008")] == 144 && said_y[find("Baronmind")] == 162);   /* 18 apart */
    CHECK(said_c[find("5")] == MW_WHITE && said_c[find("Gad8008")] == MP_CARNAGE_PAPER_FEET);   /* the best of a column white, the rest the paper */
    CHECK(said_c[find_at("0", 500)] == MW_WHITE);   /* the fewest deaths */
    { int lit = 0; for (int i = 0; i < said_n; i++) if (said_x[i] == 410 && !strcmp(said[i], "1")) lit += said_c[i] == MW_WHITE; CHECK(lit == 2); }   /* every tied best */
    CHECK(find("PICK GAME") >= 0 && said_y[find("PICK GAME")] == 410 && find("QUIT") > find("PICK GAME") && said_y[find("QUIT")] == 410);   /* the help strip: A first, B last */
    { int eq = 0; for (int i = 0; i < said_n; i++) eq += strchr(said[i], '=') != NULL; CHECK(eq == 0); }   /* her order 2026-11-09: no '=' on the report */
    CHECK(accent == 0 && you_bar == 1 && scrim == 1);
    reset();
    mp_carnage_draw(&sink, &g, "BLOOD GULCH", MP_CARNAGE_WAIT, 1, 0);
    CHECK(find("PICK GAME") < 0 && find("QUIT") < 0 && find("BACK") < 0 && said_c[find("Gad8008")] == MP_CARNAGE_PAPER_DOSSIER);   /* the first 5 s: no prompt */
    reset();
    mp_carnage_draw(&sink, &g, "BLOOD GULCH", MP_CARNAGE_PAUSE, 0, 0);
    CHECK(find("BACK") >= 0 && said_y[find("BACK")] == 410 && find("QUIT") < 0);
    reset();
    mp_carnage_draw(&sink, &g, "BLOOD GULCH", MP_CARNAGE_PROMPT_ROOM, 0, 0);
    CHECK(find("BACK TO ROOM") >= 0 && find("QUIT") > find("BACK TO ROOM"));
    reset();   /* #231 REC ROOM: rows MP_CARNAGE_REC_LINE apart (Gouache B), the strip where it was */
    mp_carnage_draw(&sink, &g, "BLOOD GULCH", MP_CARNAGE_PROMPT, 0, 1);
    CHECK(said_y[find("Place")] == 7 * MP_CARNAGE_REC_LINE && said_y[find("Gad8008")] == 8 * MP_CARNAGE_REC_LINE && said_y[find("Baronmind")] == 9 * MP_CARNAGE_REC_LINE);
    CHECK(said_y[find("PICK GAME")] == 410 && you_bar == 1);

    /* the scoreboard: place, name, score only; the viewer brightened; the panel behind */
    reset();
    mp_scoreboard_draw(&sink, &g, 0, 0);
    CHECK(board == 1 && find("Place") >= 0 && find("Name") >= 0 && find("Score") >= 0 && find("Kills") < 0 && find("Assists") < 0 && find("Deaths") < 0);
    CHECK(find("Tied for 3rd place with 3") >= 0 && said_y[find("Tied for 3rd place with 3")] < said_y[find("Place")]);   /* the title row: the score line */
    CHECK(said_c[find(MP_HUD_HUMAN_NAME)] != said_c[find("Gad8008")] && accent == 0);

    /* team slayer: blue ahead, its row first; names in their team's colour; the scoreboard in two columns, red left */
    mp_variant_slayer(&v, 1);
    static const int8_t teams[4] = { 0, 1, 0, 1 };
    mp_game_init(&g, &v, 4, teams);
    g.team_score[0] = 9; g.team_score[1] = 12; g.over = 1;
    reset();
    mp_carnage_draw(&sink, &g, "HANG 'EM HIGH", MP_CARNAGE_PROMPT, 0, 0);
    CHECK(find("TEAM SLAYER    HANG 'EM HIGH    GAME OVER") >= 0);
    CHECK(find("Blue Team") >= 0 && find("Blue Team") < find("Red Team") && said_y[find("Blue Team")] == 72 && said_y[find("Red Team")] == 90);
    CHECK(find_at("12", 200) == find("Blue Team") + 1);
    CHECK(said_c[find("Red Team")] == MP_CARNAGE_RED && said_c[find(MP_HUD_HUMAN_NAME)] == MP_CARNAGE_RED);
    g.team_score[1] = 9;
    CHECK(mp_carnage_first_team(&g) == 0);
    reset();
    mp_scoreboard_draw(&sink, &g, 0, 0);
    CHECK(find("Game ends in a draw") >= 0);   /* over: the outcome (strings 55-59) */
    { int xs[2] = { -1, -1 }, k = 0; for (int i = 0; i < said_n; i++) if (!strcmp(said[i], "Place") && k < 2) xs[k++] = said_x[i]; CHECK(k == 2 && xs[1] > xs[0]); }
    { int blue = -1; for (int i = 1; i < g.count; i++) if (g.p[i].team == 1) blue = i;   /* the human is red: red left, blue right */
      CHECK(g.p[0].team == 0 && blue > 0 && said_x[find(MP_HUD_HUMAN_NAME)] < said_x[find(mp_hud_name(&g, blue))]); }
    /* her yes 11-10: under REC ROOM the scoreboard as the report: the rows MP_CARNAGE_REC_LINE apart, the name column MP_SCOREBOARD_REC_NAME wide, inside 640 */
    reset();
    mp_scoreboard_draw(&sink, &g, 0, 1);
    { int xs[2] = { -1, -1 }, k = 0; for (int i = 0; i < said_n; i++) if (!strcmp(said[i], "Name") && k < 2) xs[k++] = said_x[i];
      CHECK(k == 2 && xs[1] - xs[0] == 41 + MP_SCOREBOARD_REC_NAME + 71 + 30 + 30 && xs[0] - 41 >= 32 && xs[1] + MP_SCOREBOARD_REC_NAME + 71 + 30 <= 640 - 32); }
    { int r0 = -1, r1 = -1; for (int i = 0; i < said_n; i++) if (said_x[i] == said_x[find(MP_HUD_HUMAN_NAME)]) { if (r0 < 0) r0 = said_y[i]; else if (r1 < 0 && said_y[i] != r0) r1 = said_y[i]; }
      CHECK(r1 - r0 == MP_CARNAGE_REC_LINE); }
    { int places = 0; for (int i = 0; i < said_n; i++) places += !strcmp(said[i], "Place"); CHECK(places == 0); }   /* Gouache 11-10: no Place head under REC ROOM */
    CHECK(said_c[find(MP_HUD_HUMAN_NAME)] != 0xff994d4du && said_c[find(mp_hud_name(&g, 1))] == (g.p[1].team & 1 ? MP_SCOREBOARD_REC_BLUE : MP_SCOREBOARD_REC_RED));   /* the lifted team rows */

    printf("mp_carnage: %d failures\n", failures);
    return failures != 0;
}
