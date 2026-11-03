/* tests/mp_carnage_test.c (F15.e): src/mp_carnage.h, the match's CARNAGE REPORT (OpenCE game/game_engine.c:2671-2900), with src/menu_widgets.c and a sink that records
 * the text. Run by tests/test_mp_engine.py MpCarnage. */
#include <stdio.h>
#include <string.h>
#include "mp_carnage.h"

static int failures;
#define CHECK(c) do { if (!(c)) { failures++; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)

static char said[64][48];
static uint32_t said_c[64];
static int said_n;
static void rect(void *u, int x, int y, int w, int h, uint32_t c) { (void)u; (void)x; (void)y; (void)w; (void)h; (void)c; }
static void text(void *u, mw_font_t f, int x, int b, const char *s, uint32_t c, int p) {
    (void)u; (void)f; (void)x; (void)b; (void)p;
    if (said_n < 64) { snprintf(said[said_n], sizeof(said[0]), "%s", s); said_c[said_n++] = c; }
}
static int width(void *u, mw_font_t f, const char *s, int p) { (void)u; (void)f; return (int)strlen(s) * 8 * p / 100; }
static int find(const char *s) { for (int i = 0; i < said_n; i++) if (!strcmp(said[i], s)) return i; return -1; }

int main(void) {
    const mw_sink_t sink = { NULL, rect, text, width, NULL, NULL };
    mp_variant_t v;
    mp_game_t g;

    /* free for all: 4 players ranked by score, then kills, then fewer deaths; a shared place keeps slot order */
    mp_variant_slayer(&v, 0);
    mp_game_init(&g, &v, 4, NULL);
    g.p[0].score = 3; g.p[0].kills = 3; g.p[0].deaths = 2;
    g.p[1].score = 5; g.p[1].kills = 5; g.p[1].deaths = 1;
    g.p[2].score = 3; g.p[2].kills = 3; g.p[2].deaths = 2;
    g.p[3].score = 3; g.p[3].kills = 4; g.p[3].deaths = 0;
    mp_carnage_row_t r[MP_MAX_PLAYERS];
    CHECK(mp_carnage_rows(&g, r) == 4);
    CHECK(r[0].player == 1 && r[0].place == 0 && !r[0].tied);
    CHECK(r[1].player == 3 && r[1].place == 1 && !r[1].tied);   /* the same score, more kills */
    CHECK(r[2].player == 0 && r[2].place == 2 && r[2].tied && r[3].player == 2 && r[3].place == 2 && r[3].tied);
    g.p[2].in_game = 0;
    CHECK(mp_carnage_rows(&g, r) == 3 && !r[2].tied);
    g.p[2].in_game = 1;

    said_n = 0;
    mp_carnage_draw(&sink, &g, "BLOOD GULCH", 1);
    CHECK(find("CARNAGE REPORT") >= 0 && find("SLAYER    BLOOD GULCH    IN PROGRESS") >= 0);
    CHECK(find("PLACE") >= 0 && find("NAME") >= 0 && find("SCORE") >= 0 && find("KILLS") >= 0 && find("DEATHS") >= 0 && find("ASSISTS") < 0);
    CHECK(find("RED TEAM") < 0 && find("1st") >= 0 && find("3rd=") >= 0 && find("BACK") >= 0);
    CHECK(find("Zealot") >= 0 && find("Zealot") < find("Ranger") && find("Ranger") < find(MP_HUD_HUMAN_NAME) && find(MP_HUD_HUMAN_NAME) < find("Ultra"));
    CHECK(find("5") >= 0 && said_c[find("5")] == MW_ACCENT);   /* the best score and kills in the hilite colour */

    /* team slayer: blue ahead, its row first; the names in their team's colour; the end of a match has no BACK */
    mp_variant_slayer(&v, 1);
    static const int8_t teams[4] = { 0, 1, 0, 1 };
    mp_game_init(&g, &v, 4, teams);
    g.team_score[0] = 9; g.team_score[1] = 12; g.over = 1;
    said_n = 0;
    mp_carnage_draw(&sink, &g, "HANG 'EM HIGH", 0);
    CHECK(find("TEAM SLAYER    HANG 'EM HIGH    GAME OVER") >= 0);
    CHECK(find("BLUE TEAM") >= 0 && find("BLUE TEAM") < find("RED TEAM") && find("12") == find("BLUE TEAM") + 1);
    CHECK(said_c[find("RED TEAM")] == MP_CARNAGE_RED && said_c[find(MP_HUD_HUMAN_NAME)] == MP_CARNAGE_RED);
    CHECK(find("BACK") < 0);
    g.team_score[1] = 9;
    CHECK(mp_carnage_first_team(&g) == 0);

    printf("mp_carnage: %d failures\n", failures);
    return failures != 0;
}
