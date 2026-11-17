/* The crossplay lobby's compact roster (src/menu_xp_lobby.h) for 3..8 players, free for all and Team Slayer:
 * every name inside the roster box, the two columns apart, no two names on one line, and the note under the last line
 * still above the page's footer (640 x 480 page: the plates start at 122, the footer rule at 440). Geometry only. */
#include "menu_xp_lobby.h"
#include <stdio.h>
static unsigned failures, checks;
#define CHECK(x) do { ++checks; if (!(x)) { ++failures; printf("FAIL %d: %s\n", __LINE__, #x); } } while (0)
enum { X = 24, W = 300, TOP = 122, FOOT = 440, NOTE = 18 + 14 };
static void one(unsigned n, int teams, const uint8_t *team) {
    xp_lobby_cell_t c[XP_LOBBY_MAX];
    const int bottom = xp_lobby_layout(n, teams, team, X, W, TOP, c);
    CHECK(bottom + NOTE <= FOOT);
    for (unsigned i = 0; i < n; ++i) {
        CHECK(c[i].x >= X && c[i].x + c[i].w <= X + W && c[i].y >= TOP && c[i].y + XP_LOBBY_ROW <= bottom);
        CHECK(c[i].w >= 100);   /* a 12-character callsign and YOU fit at the small font */
        if (teams) CHECK(c[i].column == (team[i] & 1u));
        if (teams) CHECK(c[i].y >= TOP + XP_LOBBY_HEAD);
        for (unsigned k = 0; k < i; ++k) {
            CHECK(!(c[i].x == c[k].x && c[i].y == c[k].y));
            if (c[i].column != c[k].column) CHECK(c[i].x >= c[k].x + c[k].w || c[k].x >= c[i].x + c[i].w);
        }
    }
}
int main(void) {
    static const uint8_t balanced[8] = {0, 1, 0, 1, 1, 0, 1, 0}, all_red[8] = {0}, all_blue[8] = {1, 1, 1, 1, 1, 1, 1, 1};
    for (unsigned n = 1; n <= XP_LOBBY_MAX; ++n) {
        one(n, 0, all_red); one(n, 1, balanced); one(n, 1, all_red); one(n, 1, all_blue);
    }
    { xp_lobby_cell_t c[8]; const int b = xp_lobby_layout(8, 0, all_red, X, W, TOP, c);
      CHECK(b == TOP + 4 * XP_LOBBY_ROW && c[3].column == 0 && c[4].column == 1 && c[4].y == TOP); }   /* 8 free for all: 4 + 4 */
    { xp_lobby_cell_t c[8]; const int b = xp_lobby_layout(8, 1, balanced, X, W, TOP, c);
      CHECK(b == TOP + XP_LOBBY_HEAD + 4 * XP_LOBBY_ROW && c[1].column == 1 && c[1].y == TOP + XP_LOBBY_HEAD); }   /* 4 v 4 */
    { xp_lobby_cell_t c[9]; CHECK(xp_lobby_layout(9, 0, all_red, X, W, TOP, c) == TOP + 4 * XP_LOBBY_ROW); }   /* past 8: 8 drawn */
    printf("xp_lobby_layout: %u failures, %u checks\n", failures, checks);
    return failures != 0;
}
