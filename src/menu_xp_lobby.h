/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* The crossplay lobby's roster when more than two players fit a PC host's game (broadband: up to OPENCE_XP_PLAYERS, 16).
 * One column of cards on the right of the JOIN / HOST page (Cortana's SPEC 2026-11-20, sec. 1, the lobby16 boards): a card of 20 px on a 22 px pitch from y 74,
 * x 334, 270 wide. Team Slayer: the red players first (their block), then the blue block 8 px lower; free for all in roster order with no gap. The open slots
 * (capacity past the players) are quiet cards after them. Two players or fewer keep the two plates (the modem's page is unchanged).
 * Pure geometry, no drawing: menu_draw.c draws it and tests/xp_lobby_layout_test.c checks it. */
#ifndef DCE_MENU_XP_LOBBY_H
#define DCE_MENU_XP_LOBBY_H
#include <stdint.h>
#include "xp_name.h"   /* MP_DC_MARK: the lobby list draws it */

#if defined(MP_LARGE_MATCH) && MP_LARGE_MATCH
#define XP_LOBBY_MAX 32u          /* OPENCE_XP_PLAYERS: the cards and open slots of one room */
#else
#define XP_LOBBY_MAX 16u          /* OPENCE_XP_PLAYERS (menu_net.c asserts it): the cards and the open slots of one room */
#endif
#define XP_LOBBY_COLUMN_ROWS 16u  /* past this many slots the cards go in two narrow columns */
#define XP_LOBBY_NARROW_W 131     /* a card in two-column mode */
#define XP_LOBBY_NARROW_STEP 139  /* left edge of the second column: x 334 and 473 */
#define XP_LOBBY_EXP_CAP 16u      /* past this many slots the lobby shows the red EXP label */
#define XP_LOBBY_CARD_H 20        /* a card: one ITEM line (cap height 10) with air above and below */
#define XP_LOBBY_PITCH 22         /* card + 2 px */
#define XP_LOBBY_TOP 74           /* the first card: the header line at baseline 52, the experimental line at 66 */
#define XP_LOBBY_HEADER_Y 52      /* PLAYERS  n / cap, SMALL, white */
#define XP_LOBBY_NOTE_Y 66        /* Experimental: 16 players., SMALL, amber at 70 % (only past the tested count) */
#define XP_LOBBY_X 334            /* MD_CARD_X .. MD_CARD_R: the right-hand panel */
#define XP_LOBBY_W 270
#define XP_LOBBY_TEAM_GAP 8       /* between the red block and the blue one, and before the open slots of a team game */
#define XP_LOBBY_WASH_PCT 62      /* a team card's wash: 62 % of its width (167 px of 270), a gradient from alpha 150 to 0 */
#define XP_LOBBY_EDGE_TEAM 2      /* a team card's edge: the heading hue, full card height, at its left */
#define XP_LOBBY_EDGE_FFA 3       /* a free for all card's edge: the player's armour colour (the CUSTOMISE row) */
#define XP_LOBBY_EXPERIMENTAL_CAP 16u   /* the experimental line shows for a room of this size only (Gouache 2026-11-20: 9..15 are not experimental) */
#define XP_LOBBY_OPEN_ARGB 0x2e060a10u   /* an open slot: MW_CARD at alpha 46 (half the mock's 92): no outline, no word, no edge (Gouache 2026-11-20) */

/* x, y: the card's top-left; h: XP_LOBBY_CARD_H; column: 0 red / 1 blue in a team game (0 otherwise); open: 1 for an open slot (no player) */
typedef struct { int16_t x, y, w, h; uint8_t column, open; } xp_lobby_cell_t;

/* n players (0..XP_LOBBY_MAX) in roster order, cap slots of the room (n..cap are open; cap < n is raised to n); teams: Team Slayer, team[i] 0 red / 1 blue.
 * Fills out[i] for player i and out[n..cap) for the open slots, and returns the y under the last card (top when there is none). */
static inline int xp_lobby_layout(unsigned n, unsigned cap, int teams, const uint8_t *team, int x, int w, int top, xp_lobby_cell_t *out) {
    if (n > XP_LOBBY_MAX) n = XP_LOBBY_MAX;
    if (cap > XP_LOBBY_MAX) cap = XP_LOBBY_MAX;
    if (cap < n) cap = n;
    const int two_columns = cap > XP_LOBBY_COLUMN_ROWS;
    if (two_columns)
        w = XP_LOBBY_NARROW_W;
    int y = top, end = top, placed = 0;
    for (unsigned g = 0; g < 3u; ++g) {   /* group 0: red players (all of them free for all), 1: blue players, 2: open slots */
        unsigned members = 0;
        for (unsigned i = 0; i < cap; ++i) {
            const int open = i >= n;
            const unsigned c = open ? 2u : (teams ? (team[i] & 1u) : 0u);
            if (c != g) continue;
            if (!members && placed && teams && !two_columns) y += XP_LOBBY_TEAM_GAP;
            members++;
            int cx = x;
            if (two_columns) {
                const unsigned row = (unsigned)placed % XP_LOBBY_COLUMN_ROWS;
                cx = x + (int)((unsigned)placed / XP_LOBBY_COLUMN_ROWS) * XP_LOBBY_NARROW_STEP;
                y = top + (int)row * XP_LOBBY_PITCH;
            }
            out[i].x = (int16_t)cx;
            out[i].y = (int16_t)y;
            out[i].w = (int16_t)w;
            out[i].h = XP_LOBBY_CARD_H;
            out[i].column = (uint8_t)(g < 2u ? g : 0u); out[i].open = (uint8_t)open;
            if (y + XP_LOBBY_CARD_H > end)
                end = y + XP_LOBBY_CARD_H;
            y += XP_LOBBY_PITCH;
            placed++;
        }
    }
    return placed ? end : top;
}
#endif
