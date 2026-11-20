/* MULTIPLAYER CARNAGE REPORT and SCOREBOARD (F15.e; her order 11-04 "copy how OpenCE does its carnage report"; docs/archive/multiplayer/MP_CARNAGE_SPEC.md).
 * Two screens, one data (spec sec. 1), both full screen:
 *   the postgame CARNAGE REPORT: game/game_engine.c:2724-3021 game_engine_post_rasterize_post_game, absolute 640x480 places: in a team game the two team rows at
 *   y 72 / 90, the winner first (:2741-2776, "Red Team" / "Blue Team" strings 65 / 66, the team score at x 200); the header at y 126 (Place, Name, the score
 *   name, Kills, Assists, Deaths: strings 67-71) on the tab stops 50 / 125 / 250 / 350 / 410 / 500; one row a player from y 144, 18 apart, in ranking order
 *   (:2823); the names in their team's colour (:2843-2858); the best of a column in the hilite colour (postgame_statistic_get_rating == 0, :2864-2904: every
 *   tied best, the fewest deaths); place = get_place_string (:1036), no tie mark in a row (:2838); the prompt at y 410 (strings 72 / 73).
 *   the SCOREBOARD: :2037 game_engine_rasterize_scoreboard (OpenCE's full-screen one for one view): centred, the title row (the score line; the outcome over
 *   the 7 s postgame delay, :1181), the heading (Place, Name, the score name), the players; a team game in two columns, red left, blue right, the GLOBAL
 *   place (:2124-2128, :2347); the viewer's row brightened +0.4 (:1813-1818); the panel behind rgba 16 / 16 / 16 / 150, half a line of padding (:2184-2202).
 * DC (ADAPT, tracker F15.e): flat quads and the menus' own text (no carnage_report_bitmap, VRAM 0); no ping, vote, pointer menu or scroll (network / PC); no
 * fades (0.5 s scoreboard, 1 s prompt: skipped); colours (Gouache 11-04, no accent): the table's text a paper one step under the menus' white, the best of a
 * column white, the team names OpenCE's red / blue, the human's row a white 12 % bar (OpenCE: his place text yellow); a title and a quiet line with the game
 * type and the map over the table (OpenCE's bitmap art, H; Gouache judges it). Portable (no KOS): host tested by tests/mp_carnage_test.c. */
#ifndef DCE_MP_CARNAGE_H
#define DCE_MP_CARNAGE_H

#include <stdio.h>
#include "mp_hud.h"
#include "xp_name.h"   /* MP_DC_MARK (a crossplay image) */
#include "mp_types.h"   /* mp_type_names */
#include "menu_widgets.h"

#define MP_CARNAGE_RED 0xffcc6666u    /* game_engine.c:2899-2902 */
#define MP_CARNAGE_BLUE 0xff6666ccu   /* :2850-2853 */
#define MP_CARNAGE_YOU 0x1fffffffu    /* the human's row: white 12 % (Gouache 11-04; OpenCE: his place text yellow, :2832-2835) */
#define MP_CARNAGE_PAPER_FEET 0xffa4b0b8u      /* the table's text, FEET FIRST (Gouache 11-04: one step under the menus' white, so the white best reads) */
#define MP_CARNAGE_PAPER_DOSSIER 0xffb4bec8u   /* ... DOSSIER */
#define MP_SCOREBOARD_BG 0x96101010u           /* game_engine.c:1754-1794 display.scoreboard_background 16 / 16 / 16 / 150 */
enum { MP_CARNAGE_PAUSE, MP_CARNAGE_WAIT, MP_CARNAGE_PROMPT, MP_CARNAGE_PROMPT_ROOM };   /* the pause's (B back); the postgame's first 5 s (no prompt, :5215-5220); then its prompt */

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

/* the score name of the game type (format_score_name: 154 "Score", the time types 158 "Time"; Race's own string 25 is not in the port's table: "Score", H) */
static inline const char *mp_carnage_score_name(const mp_game_t *g) {
    return mp_hud_text((g->v.mode == MP_MODE_KING || (g->v.mode == MP_MODE_ODDBALL && g->v.ball_type != 2)) ? 158 : 154);
}

/* the game type's menu name from the variant (Parity 11-04: never a fixed SLAYER): mode, teams, King's moving hill */
static inline const char *mp_carnage_type_name(const mp_game_t *g) {
    const int m = g->v.mode;
    return mp_type_names[m == MP_MODE_CTF ? MP_TYPE_CTF : m == MP_MODE_KING ? (g->v.king_moving ? MP_TYPE_CRAZY_KING : MP_TYPE_KING) : m == MP_MODE_ODDBALL ? MP_TYPE_ODDBALL
                         : m == MP_MODE_RACE ? MP_TYPE_RACE : g->v.teams ? MP_TYPE_TEAM_SLAYER : MP_TYPE_SLAYER];
}

static inline const char *mp_carnage_place(int place) { const char *t = mp_hud_text(MP_STR_PLACE_1ST + (place < 15 ? place : 15)); return t ? t : ""; }

/* The postgame CARNAGE REPORT. map_title: the menu's name of the map; mode: MP_CARNAGE_*; theme: the menus' (0 FEET FIRST, 1 DOSSIER);
 * rec_room: #231 (her ask: hard to read under FILTER REC ROOM, 320x240 + bleed): the rows and heads at MP_CARNAGE_REC_PCT, MP_CARNAGE_REC_LINE apart (the caller draws
 * them on the Halo LARGE face) */
#define MP_CARNAGE_REC_PCT 110   /* Gouache 11-09: B; 120 % let the heads touch */
#define MP_CARNAGE_REC_LINE 20   /* 8 rows end at y 300, clear of the strip at 410 */
static inline void mp_carnage_draw(const mw_sink_t *s, const mp_game_t *g, const char *map_title, int mode, int theme, int rec_room) {
    enum { RIGHT = 590 };
    const int LINE = rec_room ? MP_CARNAGE_REC_LINE : 18;
    static const int16_t col[7] = { 50, 125, 250, 350, 410, 500, RIGHT };   /* the tab stops, then the right edge */
    const uint32_t paper = theme == 1 ? MP_CARNAGE_PAPER_DOSSIER : MP_CARNAGE_PAPER_FEET;
    char line[96], value[16];
    const int pct = rec_room ? MP_CARNAGE_REC_PCT : 100;
    s->rect(s->user, 0, 0, 640, 480, MW_SCRIM);
    const int title_w = mw_text_fit(s, MW_FONT_HEADER, col[0], 48, "CARNAGE REPORT", MW_HEAD, RIGHT - col[0], MW_HEADER_SCALE, 70, 0);   /* y 48: inside the action-safe edge */
    snprintf(line, sizeof(line), "%s    %s    %s", mp_carnage_type_name(g), map_title ? map_title : "", g->over ? LH("GAME OVER") : LH("IN PROGRESS"));
    mw_text_fit(s, MW_FONT_SMALL, RIGHT, 48, line, MW_MUTE, RIGHT - col[0] - title_w - 16, 100, 70, 1);   /* the quiet line on the title's baseline, right-aligned */
    if (g->v.teams) {   /* rows 4 and 5: "\tRed Team\t%s" on the stops 50 / 200, the winner first */
        const int first = mp_carnage_first_team(g);
        for (int k = 0; k < 2; k++) {
            const int t = k ? !first : first, y = (4 + k) * LINE;
            mw_text_fit(s, MW_FONT_ITEM, col[0], y, t ? "Blue Team" : "Red Team", t ? MP_CARNAGE_BLUE : MP_CARNAGE_RED, 200 - col[0] - 6, pct, 70, 0);
            mp_hud_score_text(g, g->team_score[t], 1, value);
            mw_text_fit(s, MW_FONT_ITEM, 200, y, value, paper, col[3] - 200, pct, 70, 0);
        }
    }
    const char *head[6] = { mp_hud_text(67), mp_hud_text(68), mp_carnage_score_name(g), mp_hud_text(69), mp_hud_text(70), mp_hud_text(71) };
    for (int c = 0; c < 6; c++) mw_text_fit(s, MW_FONT_ITEM, col[c], 7 * LINE, head[c] ? head[c] : "", paper, col[c + 1] - col[c] - 6, pct, 70, 0);
    mp_carnage_row_t rows[MP_MAX_PLAYERS];
    const int n = mp_carnage_rows(g, rows);
    int32_t best_score = INT32_MIN;
    unsigned best[3] = { 0, 0, ~0u };   /* the most kills, the most assists, the fewest deaths */
    for (int i = 0; i < n; i++) {
        const mp_player_t *p = &g->p[rows[i].player];
        if (p->score > best_score) best_score = p->score;
        if (p->kills > best[0]) best[0] = p->kills;
        if (p->assists > best[1]) best[1] = p->assists;
        if (p->deaths < best[2]) best[2] = p->deaths;
    }
    for (int i = 0; i < n; i++) {
        const int who = rows[i].player, y = (8 + i) * LINE;
        const mp_player_t *p = &g->p[who];
        if (who == 0) s->rect(s->user, col[0] - 8, y - LINE + 4, RIGHT - col[0] + 16, LINE, MP_CARNAGE_YOU);
        mw_text_fit(s, MW_FONT_ITEM, col[0], y, mp_carnage_place(rows[i].place), paper, col[1] - col[0] - 6, pct, 70, 0);
#if defined(DCE_CHUPATHINGY_POC) && DCE_CHUPATHINGY_POC
        {   /* a Dreamcast console: "DC" a space after the name, 70 % size, 70 % light grey (menu_xp_lobby.h MP_DC_MARK) */
            const int dc = g->dreamcast >> who & 1u, gap = s->width(s->user, MW_FONT_ITEM, " ", pct), mark = dc ? gap + s->width(s->user, MW_FONT_ITEM, MP_DC_MARK, MP_DC_MARK_PCT * pct / 100) : 0;
            const int nw = mw_text_fit(s, MW_FONT_ITEM, col[1], y, mp_hud_name(g, who), g->v.teams ? ((p->team & 1) ? MP_CARNAGE_BLUE : MP_CARNAGE_RED) : paper, col[2] - col[1] - 6 - mark, pct, 70, 0);
            if (dc) s->text(s->user, MW_FONT_ITEM, col[1] + nw + gap, y, MP_DC_MARK, MP_DC_MARK_ARGB, MP_DC_MARK_PCT * pct / 100);
        }
#else
        mw_text_fit(s, MW_FONT_ITEM, col[1], y, mp_hud_name(g, who), g->v.teams ? ((p->team & 1) ? MP_CARNAGE_BLUE : MP_CARNAGE_RED) : paper, col[2] - col[1] - 6, pct, 70, 0);
#endif
        mp_hud_score_text(g, p->score, 0, value);
        mw_text_fit(s, MW_FONT_ITEM, col[2], y, value, p->score == best_score ? MW_WHITE : paper, col[3] - col[2] - 6, pct, 70, 0);
        const unsigned stat[3] = { p->kills, p->assists, p->deaths };
        for (int c = 0; c < 3; c++) {
            snprintf(value, sizeof(value), "%u", stat[c]);
            mw_text_fit(s, MW_FONT_ITEM, col[3 + c], y, value, stat[c] == best[c] ? MW_WHITE : paper, col[4 + c] - col[3 + c] - 6, pct, 70, 0);
        }
    }
    if (mode == MP_CARNAGE_WAIT) return;
    /* y 410: OpenCE's string 72 "%b-button =quit    %a-button =pick game" (the DC player hosts his own match); the pause's report goes back. Drawn as the menus'
     * help strip, the OUTPOST debrief's chips (her order 2026-11-09: no '=' on a screen; Gouache: A first, B last, the old baseline and left edge); strip_y 480: no band */
    static const mw_hint_t back[1] = { { MW_BTN_B, "BACK" } }, room[2] = { { MW_BTN_A, "BACK TO ROOM" }, { MW_BTN_B, "QUIT" } },
                           pick[2] = { { MW_BTN_A, "PICK GAME" }, { MW_BTN_B, "QUIT" } };
    mw_help_strip(s, mode == MP_CARNAGE_PAUSE ? back : mode == MP_CARNAGE_PROMPT_ROOM ? room : pick, mode == MP_CARNAGE_PAUSE ? 1 : 2, col[0], RIGHT, 410, 480, 640);
}

/* The in-game SCOREBOARD (START held; the 7 s postgame delay, the outcome its title). theme: the menus'. rec_room: as the report's (#231, her yes 11-10): the heading and the
 * rows on the Halo face (the caller's) at MP_CARNAGE_REC_PCT on a MP_CARNAGE_REC_LINE pitch, the name column wider for the long names whole; the title line stays SMALL. */
#define MP_SCOREBOARD_REC_NAME 130   /* px: the name column under REC ROOM (2 columns: 574 px wide, x from 33) */
#define MP_SCOREBOARD_REC_BLUE 0xff6b6bccu   /* REC ROOM only (Gouache 11-10, look DEPARTURE): the team rows lifted for 320 + bleed, blue about +30 %, red about +15 %; every other filter keeps */
#define MP_SCOREBOARD_REC_RED 0xffb05858u    /* the canon :2250-2257 colours */
static inline void mp_scoreboard_draw(const mw_sink_t *s, const mp_game_t *g, int theme, int rec_room) {
    enum { W_PLACE = 41, W_SCORE = 71, W_PING = 30, GAP = 30 };   /* :1718-1723 at 0.75; ping counts for the width */
    const int LH = rec_room ? MP_CARNAGE_REC_LINE : 16, W_NAME = rec_room ? MP_SCOREBOARD_REC_NAME : 112, W_COL = W_PLACE + W_NAME + W_SCORE + W_PING;
    const uint32_t paper = theme == 1 ? MP_CARNAGE_PAPER_DOSSIER : MP_CARNAGE_PAPER_FEET;
    char line[96], value[16];
    mp_carnage_row_t rows[MP_MAX_PLAYERS];
    const int n = mp_carnage_rows(g, rows);
    int per[2] = { 0, 0 };
    for (int i = 0; i < n; i++) per[g->v.teams ? (g->p[rows[i].player].team & 1) : 0]++;
    const int cols = g->v.teams ? 2 : 1, shown = per[0] > per[1] ? per[0] : per[1];
    const int width = cols * W_COL + (cols - 1) * GAP, x0 = (640 - width) / 2;
    int pct;
    mw_font_t f = mw_saira14_or_small(&pct);   /* F-MP-SAIRA (Gouache 11-05): the heading and the rows on Saira 14 px while the match holds the pak; the title line stays SMALL */
    if (rec_room) { f = MW_FONT_ITEM; pct = MP_CARNAGE_REC_PCT; }
    int top = (480 - (2 + shown) * LH) / 2;   /* centred on the title, the heading and the rows, never nearer the top than 4 lines (:2174-2182) */
    if (top < 4 * LH) top = 4 * LH;
    s->rect(s->user, x0 - LH / 2, top - LH / 2, width + LH, (3 + shown) * LH, MP_SCOREBOARD_BG);
    mp_hud_score_line(line, sizeof(line), g, 0);
    mw_text_fit(s, MW_FONT_SMALL, x0, top + LH - 4, line, 0xffb3b3b3u, width, 100, 70, 0);   /* grey 0.7 */
    for (int c = 0; c < cols; c++) {
        const int x = x0 + c * (W_COL + GAP), y = top + 2 * LH - 4;
        const uint32_t hc = !g->v.teams ? 0xff808080u : c ? 0xff8c8cd9u : 0xffd98c8cu;   /* grey 0.5; a team column its colour + 0.25 (:2283-2297) */
        if (!rec_room) mw_text_fit(s, f, x, y, mp_hud_text(67), hc, W_PLACE - 4, pct, 70, 0);   /* REC ROOM (Gouache 11-10): no Place head (75 % read as a mistake); the ordinals name the column */
        mw_text_fit(s, f, x + W_PLACE, y, mp_hud_text(68), hc, W_NAME - 4, pct, 70, 0);
        mw_text_fit(s, f, x + W_PLACE + W_NAME, y, mp_carnage_score_name(g), hc, W_SCORE - 4, pct, 70, 0);
    }
    int at[2] = { 0, 0 };
    for (int i = 0; i < n; i++) {
        const int who = rows[i].player, c = g->v.teams ? (g->p[who].team & 1) : 0;
        const int x = x0 + c * (W_COL + GAP), y = top + (3 + at[c]++) * LH - 4;
        uint32_t colour = !g->v.teams ? paper : c ? (rec_room ? MP_SCOREBOARD_REC_BLUE : 0xff4d4d99u) : (rec_room ? MP_SCOREBOARD_REC_RED : 0xff994d4du);   /* team_colors 0.6 0.3 0.3 / 0.3 0.3 0.6 (:2250-2257); free for all the table's paper */
        if (who == 0) {   /* the viewer: +0.4 a channel (:1813-1818) */
            uint32_t o = 0xff000000u;
            for (int sh = 0; sh < 24; sh += 8) { const unsigned v = ((colour >> sh) & 0xffu) + 102u; o |= (v > 255u ? 255u : v) << sh; }
            colour = o;
        }
        mw_text_fit(s, f, x, y, mp_carnage_place(rows[i].place), colour, W_PLACE - 4, pct, 70, 0);
#if defined(DCE_CHUPATHINGY_POC) && DCE_CHUPATHINGY_POC
        {   /* as the report */
            const int dc = g->dreamcast >> who & 1u, gap = s->width(s->user, f, " ", pct), mark = dc ? gap + s->width(s->user, f, MP_DC_MARK, MP_DC_MARK_PCT * pct / 100) : 0;
            const int nw = mw_text_fit(s, f, x + W_PLACE, y, mp_hud_name(g, who), colour, W_NAME - 4 - mark, pct, 70, 0);
            if (dc) s->text(s->user, f, x + W_PLACE + nw + gap, y, MP_DC_MARK, MP_DC_MARK_ARGB, MP_DC_MARK_PCT * pct / 100);
        }
#else
        mw_text_fit(s, f, x + W_PLACE, y, mp_hud_name(g, who), colour, W_NAME - 4, pct, 70, 0);
#endif
        if (mp_player_out_of_lives(g, who)) snprintf(value, sizeof(value), "%s", mp_hud_text(138));   /* "Dead" in place of the score (:2325-2328) */
        else mp_hud_score_text(g, g->p[who].score, 0, value);
        mw_text_fit(s, f, x + W_PLACE + W_NAME, y, value, colour, W_SCORE - 4, pct, 70, 0);
    }
}

#endif
