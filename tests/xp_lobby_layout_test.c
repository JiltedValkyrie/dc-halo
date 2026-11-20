/* The crossplay lobby's roster cards (src/menu_xp_lobby.h, SPEC 2026-11-20 sec. 1): one column, 16 slots, free for all and Team Slayer:
 * every card inside the column, 20 px high on a 22 px pitch from y 74, no two cards on one line, the team block 8 px lower than the red one, the open slots after
 * the players, and the last card's bottom where the boards put it (432 teams / 424 free for all at 16 / 16). Geometry only. */
#include "menu_xp_lobby.h"
#include <stdio.h>
static unsigned failures, checks;
#define CHECK(x) do { ++checks; if (!(x)) { ++failures; printf("FAIL %d: %s\n", __LINE__, #x); } } while (0)
enum { X = 334, W = 270, TOP = 74 };
/* the roster's last card bottom under the note's room: the experimental line sits at 66, the cards start at 74; nothing draws below the foot rule at 440 */
static void one(unsigned n, unsigned cap, int teams, const uint8_t *team) {
    xp_lobby_cell_t c[XP_LOBBY_MAX];
    const int bottom = xp_lobby_layout(n, cap, teams, team, X, W, TOP, c);
    const unsigned slots = cap > n ? cap : n;
    CHECK(bottom <= 440);
    for (unsigned i = 0; i < slots; ++i) {
        CHECK(c[i].x == X && c[i].w == W && c[i].h == XP_LOBBY_CARD_H);
        CHECK(c[i].y >= TOP && c[i].y + c[i].h <= bottom);
        CHECK(c[i].open == (i >= n));
        for (unsigned k = 0; k < i; ++k) {
            const int apart = c[i].y >= c[k].y + c[k].h || c[k].y >= c[i].y + c[i].h;   /* no two cards share a line */
            CHECK(apart);
        }
        if (teams && i < n) CHECK(c[i].column == (team[i] & 1u));
    }
}
int main(void) {
    static const uint8_t balanced[XP_LOBBY_MAX] = {0, 1, 0, 1, 1, 0, 1, 0, 0, 1, 0, 1, 1, 0, 1, 0}, all_red[XP_LOBBY_MAX] = {0},
                         all_blue[XP_LOBBY_MAX] = {1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1};
    for (unsigned n = 0; n <= XP_LOBBY_MAX; ++n)
        for (unsigned cap = n; cap <= XP_LOBBY_MAX; ++cap) {
            one(n, cap, 0, all_red); one(n, cap, 1, balanced); one(n, cap, 1, all_red); one(n, cap, 1, all_blue);
        }
    { xp_lobby_cell_t c[XP_LOBBY_MAX]; CHECK(xp_lobby_layout(0, 0, 0, all_red, X, W, TOP, c) == TOP); }   /* nobody: the top */
    { xp_lobby_cell_t c[XP_LOBBY_MAX]; const int b = xp_lobby_layout(8, 8, 0, all_red, X, W, TOP, c);
      CHECK(b == TOP + 7 * XP_LOBBY_PITCH + XP_LOBBY_CARD_H && c[7].y == TOP + 7 * XP_LOBBY_PITCH && c[7].column == 0); }   /* 8 free for all: 74 .. 248 */
    { xp_lobby_cell_t c[XP_LOBBY_MAX]; const int b = xp_lobby_layout(16, 16, 1, balanced, X, W, TOP, c);
      CHECK(b == 432);   /* the board: 74 + 15 x 22 + 8 + 20 */
      CHECK(c[0].y == TOP && c[0].column == 0);   /* the first red card on top */
      CHECK(c[1].column == 1 && c[1].y == TOP + 8 * XP_LOBBY_PITCH + XP_LOBBY_TEAM_GAP && c[1].y == 258);   /* the blue block: red 8 then 8 lower */
      CHECK(c[1].y + 7 * XP_LOBBY_PITCH == 412); }
    { xp_lobby_cell_t c[XP_LOBBY_MAX]; CHECK(xp_lobby_layout(16, 16, 0, all_red, X, W, TOP, c) == 424); }   /* 16 free for all: no gap, 74 .. 424 */
    { xp_lobby_cell_t c[XP_LOBBY_MAX]; const int b = xp_lobby_layout(5, 16, 0, all_red, X, W, TOP, c);
      CHECK(b == 424 && c[4].open == 0 && c[5].open == 1 && c[5].y == TOP + 5 * XP_LOBBY_PITCH); }   /* 5 of 16: the open slots after them */
    { xp_lobby_cell_t c[XP_LOBBY_MAX]; const int b = xp_lobby_layout(5, 16, 1, balanced, X, W, TOP, c);
      /* balanced[0..5) = 0,1,0,1,1: red 2 (74, 96), blue 3 (gap 8 after the red), open slots after the blue block */
      CHECK(c[0].y == TOP && c[2].y == TOP + XP_LOBBY_PITCH && c[1].y == TOP + 2 * XP_LOBBY_PITCH + XP_LOBBY_TEAM_GAP);
      CHECK(c[5].open && c[5].y == TOP + 2 * XP_LOBBY_PITCH + XP_LOBBY_TEAM_GAP + 3 * XP_LOBBY_PITCH + XP_LOBBY_TEAM_GAP);
      CHECK(b == c[15].y + XP_LOBBY_CARD_H); }
    { xp_lobby_cell_t c[XP_LOBBY_MAX]; CHECK(xp_lobby_layout(17, 17, 0, all_red, X, W, TOP, c) == 424); }   /* past 16: 16 drawn */
    printf("xp_lobby_layout: %u failures, %u checks\n", failures, checks);
    return failures != 0;
}
