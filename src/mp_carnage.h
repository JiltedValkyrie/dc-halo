/* MULTIPLAYER CARNAGE REPORT (F15.e, her b3 item 6): the match's table, from the pause menu's first row and over the end of a match. OpenCE
 * game/game_engine.c:2671-2900 game_engine_post_rasterize_post_game (the postgame carnage report): in a team game the two team rows, the winner first
 * (:2741-2776, "Red Team" / "Blue Team" strings 65 / 66); then a header (Place, Name, score name, Kills, Assists, Deaths: strings 67-71, :2779-2821) and
 * one row a player in ranking order (select_players_to_display _postgame_statistic_ranking, :2823), the name in its team's colour (:2843-2858, red 0.8 0.4 0.4,
 * blue 0.4 0.4 0.8), the best of a column in the hilite colour (postgame_statistic_get_rating == 0, :2865-2880). Place: get_place_string (:1036, strings
 * 36 + place, mp_hud.h). The rank order is mp_hud.h mp_rank_compare / mp_rank_place (sort_statistic_buffer_ranking).
 * Port: flat quads and the menus' own text (no carnage_report_bitmap, no VRAM, nothing on disc); no ASSISTS column, the port keeps no assists (mp_engine.h,
 * DEPARTURE in F15.e). Portable (no KOS): host tested by tests/mp_carnage_test.c. */
#ifndef DCE_MP_CARNAGE_H
#define DCE_MP_CARNAGE_H

#include <stdio.h>
#include "mp_hud.h"
#include "menu_widgets.h"

#define MP_CARNAGE_RED 0xffcc6666u    /* game_engine.c:2846-2849 */
#define MP_CARNAGE_BLUE 0xff6666ccu   /* :2850-2853 */
#define MP_CARNAGE_YOU 0x40ffba38u    /* the human's row: a faint accent bar (OpenCE: the local player's row in the normal colour, :2832-2835) */

typedef struct { int8_t player; uint8_t place, tied; } mp_carnage_row_t;

/* The players in the game, in rank order (a shared place keeps slot order). Returns the count. */
static inline int mp_carnage_rows(const mp_game_t *g, mp_carnage_row_t out[MP_MAX_PLAYERS]) {
    int n = 0;
    for (int i = 0; i < g->count && i < MP_MAX_PLAYERS; i++) {
        if (!g->p[i].in_game) continue;
        int tied = 0;
        const mp_carnage_row_t r = { (int8_t)i, (uint8_t)mp_rank_place(g, i, &tied), (uint8_t)tied };
        int j = n++;
        while (j > 0 && out[j - 1].place > r.place) { out[j] = out[j - 1]; j--; }
        out[j] = r;
    }
    return n;
}

/* The winning team first (game_engine_did_team_win; a tie: red first, as OpenCE's red_team_won FALSE puts blue first only when blue has more). */
static inline int mp_carnage_first_team(const mp_game_t *g) { return g->team_score[1] > g->team_score[0] ? 1 : 0; }

/* map_title: the menu's name of the map; in_pause: the pause page's B BACK strip (the end of a match has none: it leaves by itself). */
static inline void mp_carnage_draw(const mw_sink_t *s, const mp_game_t *g, const char *map_title, int in_pause) {
    enum { X = 60, R = 580, COL_PLACE = 76, COL_NAME = 140, COL_SCORE = 410, COL_KILLS = 480, COL_DEATHS = 556, PITCH = 22 };
    char line[96], value[16];
    s->rect(s->user, 0, 0, 640, 480, MW_SCRIM);
    mw_text_fit(s, MW_FONT_HEADER, X, 92, "CARNAGE REPORT", MW_HEAD, R - X, MW_HEADER_SCALE, 105, 0);
    s->rect(s->user, X, 102, 64, 3, MW_ACCENT);
    snprintf(line, sizeof(line), "%s    %s    %s", g->v.teams ? "TEAM SLAYER" : "SLAYER", map_title ? map_title : "", g->over ? "GAME OVER" : "IN PROGRESS");
    mw_text_fit(s, MW_FONT_SMALL, X, 126, line, MW_BODY, R - X, 100, 70, 0);
    mp_carnage_row_t rows[MP_MAX_PLAYERS];
    const int n = mp_carnage_rows(g, rows);
    int y = 152;
    const int card_h = (g->v.teams ? 2 * PITCH + 8 : 0) + (n + 1) * PITCH + 16;
    mw_card(s, X - 10, y - 18, R - X + 20, card_h);
    if (g->v.teams) {
        const int first = mp_carnage_first_team(g);
        for (int k = 0; k < 2; k++, y += PITCH) {
            const int t = k ? !first : first;
            mw_text_fit(s, MW_FONT_SMALL, COL_PLACE, y, t ? "BLUE TEAM" : "RED TEAM", t ? MP_CARNAGE_BLUE : MP_CARNAGE_RED, 200, 100, 70, 0);
            snprintf(value, sizeof(value), "%ld", (long)g->team_score[t]);
            mw_text_fit(s, MW_FONT_SMALL, COL_SCORE, y, value, MW_WHITE, 60, 100, 70, 1);
        }
        y += 8;
    }
    mw_text_fit(s, MW_FONT_SMALL, COL_PLACE, y, "PLACE", MW_MUTE, 60, 100, 70, 0);
    mw_text_fit(s, MW_FONT_SMALL, COL_NAME, y, "NAME", MW_MUTE, 120, 100, 70, 0);
    mw_text_fit(s, MW_FONT_SMALL, COL_SCORE, y, "SCORE", MW_MUTE, 60, 100, 70, 1);
    mw_text_fit(s, MW_FONT_SMALL, COL_KILLS, y, "KILLS", MW_MUTE, 60, 100, 70, 1);
    mw_text_fit(s, MW_FONT_SMALL, COL_DEATHS, y, "DEATHS", MW_MUTE, 66, 100, 70, 1);
    int32_t best_score = INT32_MIN;
    int best_kills = -1, least_deaths = 1 << 30;
    for (int i = 0; i < n; i++) {
        const mp_player_t *p = &g->p[rows[i].player];
        if (p->score > best_score) best_score = p->score;
        if (p->kills > best_kills) best_kills = p->kills;
        if (p->deaths < least_deaths) least_deaths = p->deaths;
    }
    for (int i = 0; i < n; i++) {
        y += PITCH;
        const int who = rows[i].player;
        const mp_player_t *p = &g->p[who];
        if (who == 0) s->rect(s->user, X - 4, y - 16, R - X + 8, PITCH - 2, MP_CARNAGE_YOU);
        const char *place = mp_hud_text(MP_STR_PLACE_1ST + (rows[i].place < 15 ? rows[i].place : 15));
        snprintf(line, sizeof(line), "%s%s", place ? place : "", rows[i].tied ? "=" : "");
        mw_text_fit(s, MW_FONT_SMALL, COL_PLACE, y, line, MW_VALUE, 60, 100, 70, 0);
        const uint32_t name_c = g->v.teams ? ((p->team & 1) ? MP_CARNAGE_BLUE : MP_CARNAGE_RED) : MW_WHITE;
        mw_text_fit(s, MW_FONT_SMALL, COL_NAME, y, mp_hud_name(g, who), name_c, COL_SCORE - COL_NAME - 70, 100, 70, 0);
        snprintf(value, sizeof(value), "%ld", (long)p->score);
        mw_text_fit(s, MW_FONT_SMALL, COL_SCORE, y, value, p->score == best_score ? MW_ACCENT : MW_VALUE, 60, 100, 70, 1);
        snprintf(value, sizeof(value), "%u", (unsigned)p->kills);
        mw_text_fit(s, MW_FONT_SMALL, COL_KILLS, y, value, p->kills == best_kills ? MW_ACCENT : MW_VALUE, 60, 100, 70, 1);
        snprintf(value, sizeof(value), "%u", (unsigned)p->deaths);
        mw_text_fit(s, MW_FONT_SMALL, COL_DEATHS, y, value, p->deaths == least_deaths ? MW_ACCENT : MW_VALUE, 66, 100, 70, 1);
    }
    if (!in_pause) return;
    static const mw_hint_t hints[1] = { { MW_BTN_B, "BACK" } };
    mw_help_strip(s, hints, 1, X, R + 4, 432, 408, 640);
}

#endif
