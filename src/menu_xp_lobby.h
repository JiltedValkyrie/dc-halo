/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* The crossplay lobby's roster when more than two players fit a PC host's game (broadband: up to OPENCE_XP_PLAYERS, 16).
 * Two plates no longer fit the JOIN page's panel past four players, so a larger roster is a compact list in two columns:
 * Team Slayer red on the left and blue on the right under their team headings, each in roster order; free for all the
 * first half on the left and the rest on the right. Two players or fewer keep the two plates (the modem's page is unchanged).
 * Pure geometry, no drawing: menu_draw.c draws it and tests/xp_lobby_layout_test.c checks it. */
#ifndef DCE_MENU_XP_LOBBY_H
#define DCE_MENU_XP_LOBBY_H
#include <stdint.h>
#include "xp_name.h"   /* MP_DC_MARK: the lobby list draws it */

#define XP_LOBBY_MAX 16u   /* OPENCE_XP_PLAYERS (menu_net.c asserts it); the 16-line layout is the 8-line one grown, until Cortana's spec for it lands */
#define XP_LOBBY_ROW 18   /* one name line (MW_FONT_SMALL is 14 px tall on the 640 x 480 page) */
#define XP_LOBBY_TALL 12u       /* a column longer than this (a one-sided Team Slayer game of 13..16) ... */
#define XP_LOBBY_ROW_TIGHT 15   /* ... takes this pitch, so 16 names, the note and the experimental line still end above the footer. INTERIM: Cortana's 16-player spec replaces it */
#define XP_LOBBY_HEAD 18  /* a team heading over its column */
#define XP_LOBBY_GAP 16   /* between the two columns */

typedef struct { int16_t x, y, w; uint8_t column; } xp_lobby_cell_t;

/* n players (1..XP_LOBBY_MAX); teams: Team Slayer, team[i] 0 red / 1 blue; the roster's box from x, w wide, from top.
 * Fills out[0..n) with each player's line and returns the y under the last line (the note goes there). */
static inline int xp_lobby_layout(unsigned n, int teams, const uint8_t *team, int x, int w, int top, xp_lobby_cell_t *out) {
    if (n > XP_LOBBY_MAX) n = XP_LOBBY_MAX;
    const int col_w = (w - XP_LOBBY_GAP) / 2, first = top + (teams ? XP_LOBBY_HEAD : 0);
    unsigned rows[2] = { 0, 0 }, count[2] = { 0, 0 };
    const unsigned half = (n + 1u) / 2u;
    for (unsigned i = 0; i < n; ++i) count[teams ? (team[i] & 1u) : (i < half ? 0u : 1u)]++;
    const int pitch = (count[0] > count[1] ? count[0] : count[1]) > XP_LOBBY_TALL ? XP_LOBBY_ROW_TIGHT : XP_LOBBY_ROW;
    for (unsigned i = 0; i < n; ++i) {
        const unsigned c = teams ? (team[i] & 1u) : (i < half ? 0u : 1u);
        out[i].column = (uint8_t)c;
        out[i].x = (int16_t)(x + (int)c * (col_w + XP_LOBBY_GAP));
        out[i].w = (int16_t)col_w;
        out[i].y = (int16_t)(first + (int)rows[c] * pitch);
        rows[c]++;
    }
    const unsigned most = rows[0] > rows[1] ? rows[0] : rows[1];
    return first + (int)most * pitch;
}
#endif
