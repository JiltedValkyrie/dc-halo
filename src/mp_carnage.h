/* MULTIPLAYER CARNAGE REPORT and SCOREBOARD (F15.e; 11-04 "copy how OpenCE does its carnage report"; docs/archive/multiplayer/MP_CARNAGE_SPEC.md).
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
#include "mp_colours.h"   /* MP_TEAM_*: the team hues of the cards (SPEC 2026-11-20) */

#define MP_CARNAGE_RED 0xffcc6666u    /* game_engine.c:2899-2902 */
#define MP_CARNAGE_BLUE 0xff6666ccu   /* :2850-2853 */
#define MP_CARNAGE_YOU 0x1fffffffu    /* the human's row: white 12 % (Gouache 11-04; OpenCE: his place text yellow, :2832-2835) */
#define MP_CARNAGE_PAPER_FEET 0xffa4b0b8u      /* the table's text, FEET FIRST (Gouache 11-04: one step under the menus' white, so the white best reads) */
#define MP_CARNAGE_PAPER_DOSSIER 0xffb4bec8u   /* ... DOSSIER */
#define MP_SCOREBOARD_BG 0x96101010u           /* game_engine.c:1754-1794 display.scoreboard_background 16 / 16 / 16 / 150 */
enum { MP_CARNAGE_PAUSE, MP_CARNAGE_WAIT, MP_CARNAGE_PROMPT, MP_CARNAGE_PROMPT_ROOM };   /* the pause's (B back); the postgame's first 5 s (no prompt, :5215-5220); then its prompt */

#define MP_CARNAGE_NEXT_LEN 96   /* the next-match line's buffer, the caller's */
#define MP_CARNAGE_NEXT_CHIP_W 140   /* px kept free at the left of the foot for the LEAVE chip */

/* The words of the next-match line: the map and mode with the seconds when the host announced
 * all three, the seconds alone when only the count is known, else a plain wait. Never a name
 * that was not announced. */
static inline void mp_carnage_next_text(char *out, size_t n, const char *map, const char *mode,
                                        unsigned secs) {
    const int named = map && map[0] && mode && mode[0];
    if (secs && named) snprintf(out, n, LH("Next match %s (%s) starts in %us"), map, mode, secs);
    else if (secs) snprintf(out, n, LH("Next match starts in %us"), secs);
    else snprintf(out, n, "%s", LH("Waiting for the next match"));
}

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

static inline const char *mp_carnage_place(int place) {
    const char *t = mp_hud_place(place);
    return t ? t : "";
}

/* A player's card (SPEC 2026-11-20, sec. 2 and 3): MW_CARD, then in a team game the team hue's wash (one gradient quad, alpha 150 -> 0, wash_w px wide; no gradient
 * sink, no wash) and a 2 px edge in the heading hue; free for all a 2 px edge in MP_TEAM_FFA_EDGE, the human's row in white. team -1: free for all. */
static inline void mp_carnage_card(const mw_sink_t *s, int x, int y, int w, int h, int team, int wash_w, int you) {
    s->rect(s->user, x, y, w, h, MW_CARD);
    if (team < 0) { s->rect(s->user, x, y, 2, h, you ? MW_WHITE : MP_TEAM_FFA_EDGE); return; }
    const uint32_t hue = team ? MP_TEAM_BLUE : MP_TEAM_RED;
    mw_grad(s, x, y, wash_w, h, (MP_TEAM_WASH_ALPHA << 24) | (hue & 0x00ffffffu), hue & 0x00ffffffu);
    s->rect(s->user, x, y, 2, h, team ? MP_TEAM_HEAD_BLUE : MP_TEAM_HEAD_RED);
}

/* The postgame CARNAGE REPORT. map_title: the menu's name of the map; mode: MP_CARNAGE_*; theme: the menus' (0 FEET FIRST, 1 DOSSIER);
 * rec_room: #231 (hard to read under FILTER REC ROOM, 320x240 + bleed): the rows and heads at MP_CARNAGE_REC_PCT, MP_CARNAGE_REC_LINE apart (the caller draws
 * them on the Halo LARGE face). Not REC ROOM (SPEC 2026-11-20 sec. 2): the cards and the team washes, 16 rows on a 17 px pitch, the foot's hairline at 404 and the hints at 424. */
#define MP_CARNAGE_REC_PCT 110   /* Gouache 11-09: B; 120 % let the heads touch */
#define MP_CARNAGE_REC_LINE 20   /* 8 rows end at y 300, clear of the strip at 410 */
#define MP_CARNAGE_CARD_X 42     /* the cards: x 42, w 556 */
#define MP_CARNAGE_CARD_W 556
#define MP_CARNAGE_ROW_TOP 128   /* row k: card top 128 + 17 k, h 15, text baseline top + 12 (the last bottom 398) */
#define MP_CARNAGE_ROW_PITCH 17
#define MP_CARNAGE_ROW_H 15
#define MP_CARNAGE_TEAM_TOP 60   /* the two team cards: tops 60 and 78 (pitch 18), h 16, the winner first */
#define MP_CARNAGE_TEAM_H 16
#define MP_CARNAGE_WASH_TEAM 139 /* 25 % of 556: the team wash ends inside the Name column, the numbers sit on the plain card */
#define MP_CARNAGE_RULE_Y 404    /* the foot's hairline, x 42..598 */
#define MP_CARNAGE_HINT_Y 424    /* the hints' baseline under it */
#define MP_CARNAGE_FULL_ROWS 16   /* up to this many rows the report lists every player */
#define MP_CARNAGE_HEAD_ROWS 3    /* past it: the top 3 places ... */
#define MP_CARNAGE_AROUND 3       /* ... and the viewer with 3 places either side */
#define MP_CARNAGE_WINDOW (2 * MP_CARNAGE_AROUND + 1)
#define MP_CARNAGE_VIS_MAX (MP_CARNAGE_FULL_ROWS + 2)
#define MP_CARNAGE_GAP (-1)       /* a ". . ." row */

/* The rows the report shows, in order (MP_CARNAGE_GAP for a ". . ." row). Returns the count. */
static inline int mp_carnage_visible(const mp_carnage_row_t *rows, int n, int16_t *vis) {
    int nv = 0;
    if (n <= MP_CARNAGE_FULL_ROWS) {
        for (int i = 0; i < n; i++)
            vis[nv++] = (int16_t)i;
        return nv;
    }
    int me = 0;
    for (int i = 0; i < n; i++)
        if (rows[i].player == 0)
            me = i;
    int w0 = me - MP_CARNAGE_AROUND;
    if (w0 > n - MP_CARNAGE_WINDOW)
        w0 = n - MP_CARNAGE_WINDOW;
    if (w0 < MP_CARNAGE_HEAD_ROWS)
        w0 = MP_CARNAGE_HEAD_ROWS;
    for (int i = 0; i < MP_CARNAGE_HEAD_ROWS; i++)
        vis[nv++] = (int16_t)i;
    if (w0 > MP_CARNAGE_HEAD_ROWS)
        vis[nv++] = MP_CARNAGE_GAP;
    for (int i = w0; i < w0 + MP_CARNAGE_WINDOW; i++)
        vis[nv++] = (int16_t)i;
    if (w0 + MP_CARNAGE_WINDOW < n)
        vis[nv++] = MP_CARNAGE_GAP;
    return nv;
}

#define MP_CARNAGE_TEAM_COL_X0 42    /* team game past 16 rows: red column x 42, blue x 324 */
#define MP_CARNAGE_TEAM_COL_X1 324
#define MP_CARNAGE_TEAM_COL_W 274
#define MP_CARNAGE_TEAM_COL_WASH 69  /* 25 % of the column */

/* One team column's tab stops from its left edge: place, name, score, kills, assists, deaths. */
#define MP_CARNAGE_TEAM_STOPS { 6, 36, 146, 196, 222, 248, 272 }

/* A team game past 16 rows: red on the left, blue on the right, 16 rows each at most. */
static inline void mp_carnage_team_columns(const mw_sink_t *s, const mp_game_t *g,
                                           const mp_carnage_row_t *rows, int n, uint32_t paper,
                                           mw_font_t nface, int npct, int32_t best_score,
                                           const unsigned best[3]) {
    const char *head[6] = { mp_hud_text(67), mp_hud_text(68), mp_carnage_score_name(g),
                            mp_hud_text(69), mp_hud_text(70), mp_hud_text(71) };
    const int16_t st[7] = MP_CARNAGE_TEAM_STOPS;
    int at[2] = { 0, 0 };
    char value[16];
    for (int t = 0; t < 2; t++) {
        const int x = t ? MP_CARNAGE_TEAM_COL_X1 : MP_CARNAGE_TEAM_COL_X0;
        for (int c = 0; c < 6; c++) {
            const int cx = x + st[c];
            const int cw = st[c + 1] - st[c] - 4;
            const char *h = head[c] ? head[c] : "";
            mw_text_fit(s, MW_FONT_SMALL, cx, 122, h, MW_MUTE, cw, 100, 70, 0);
        }
    }
    for (int i = 0; i < n; i++) {
        const int who = rows[i].player;
        const mp_player_t *p = &g->p[who];
        const int team = p->team & 1;
        if (at[team] >= MP_CARNAGE_FULL_ROWS)
            continue;
        const int x = team ? MP_CARNAGE_TEAM_COL_X1 : MP_CARNAGE_TEAM_COL_X0;
        const int y = MP_CARNAGE_ROW_TOP + at[team]++ * MP_CARNAGE_ROW_PITCH;
        const int b = y + 12;
        mp_carnage_card(s, x, y, MP_CARNAGE_TEAM_COL_W, MP_CARNAGE_ROW_H, team,
                        MP_CARNAGE_TEAM_COL_WASH, who == 0);
        if (who == 0)
            s->rect(s->user, x, y, MP_CARNAGE_TEAM_COL_W, MP_CARNAGE_ROW_H, MP_CARNAGE_YOU);
        mw_text_fit(s, nface, x + st[0], b, mp_carnage_place(rows[i].place), paper,
                    st[1] - st[0] - 4, npct, 70, 0);
        mw_text_fit(s, nface, x + st[1], b, mp_hud_name(g, who), MW_WHITE, st[2] - st[1] - 4,
                    npct, 70, 0);
        mp_hud_score_text(g, p->score, 0, value);
        const uint32_t sc = p->score == best_score ? MW_WHITE : paper;
        mw_text_fit(s, nface, x + st[2], b, value, sc, st[3] - st[2] - 4, npct, 70, 0);
        const unsigned stat[3] = { p->kills, p->assists, p->deaths };
        for (int c = 0; c < 3; c++) {
            snprintf(value, sizeof(value), "%u", stat[c]);
            const uint32_t vc = stat[c] == best[c] ? MW_WHITE : paper;
            mw_text_fit(s, nface, x + st[3 + c], b, value, vc, st[4 + c] - st[3 + c] - 4, npct,
                        70, 0);
        }
    }
}

/* next_line: the line on the report's foot, right of the LEAVE chip (mp_carnage_next_text);
 * NULL for none. */
static inline void mp_carnage_draw_next(const mw_sink_t *s, const mp_game_t *g,
                                        const char *map_title, int mode, int theme, int rec_room,
                                        const char *next_line) {
    enum { RIGHT = 590 };
    const int LINE = rec_room ? MP_CARNAGE_REC_LINE : MP_CARNAGE_ROW_PITCH;
    static const int16_t col[7] = { 50, 125, 250, 350, 410, 500, RIGHT };   /* the tab stops, then the right edge */
    const uint32_t paper = theme == 1 ? MP_CARNAGE_PAPER_DOSSIER : MP_CARNAGE_PAPER_FEET;
    char line[96], value[16];
    const int pct = rec_room ? MP_CARNAGE_REC_PCT : 100;
    int npct = pct;   /* the rows' face: the scoreboard's (Saira 14 = ITEM at 84 % under the pak), so a 15 px card holds the capitals; REC ROOM keeps the Halo face */
    const mw_font_t nface = rec_room ? MW_FONT_ITEM : mw_saira14_or_small(&npct);
    s->rect(s->user, 0, 0, 640, 480, MW_SCRIM);
    const int title_w = mw_text_fit(s, MW_FONT_HEADER, col[0], 48, "CARNAGE REPORT", MW_HEAD, RIGHT - col[0], MW_HEADER_SCALE, 70, 0);   /* y 48: inside the action-safe edge */
    snprintf(line, sizeof(line), "%s    %s    %s", mp_carnage_type_name(g), map_title ? map_title : "", g->over ? LH("GAME OVER") : LH("IN PROGRESS"));
    mw_text_fit(s, MW_FONT_SMALL, RIGHT, 48, line, MW_MUTE, RIGHT - col[0] - title_w - 16, 100, 70, 1);   /* the quiet line on the title's baseline, right-aligned */
    if (g->v.teams) {   /* the winner first: the team name on the left (the heading hue), its score at x 200 */
        const int first = mp_carnage_first_team(g);
        for (int k = 0; k < 2; k++) {
            const int t = k ? !first : first;
            if (rec_room) {   /* rows 4 and 5: "\tRed Team\t%s" on the stops 50 / 200 */
                const int y = (4 + k) * LINE;
                mw_text_fit(s, nface, col[0], y, t ? "Blue Team" : "Red Team", t ? MP_CARNAGE_BLUE : MP_CARNAGE_RED, 200 - col[0] - 6, npct, 70, 0);
                mp_hud_score_text(g, g->team_score[t], 1, value);
                mw_text_fit(s, nface, 200, y, value, paper, col[3] - 200, npct, 70, 0);
                continue;
            }
            const int y = MP_CARNAGE_TEAM_TOP + k * (MP_CARNAGE_TEAM_H + 2), base = y + 13;   /* the card's text baseline: top + 13 */
            mp_carnage_card(s, MP_CARNAGE_CARD_X, y, MP_CARNAGE_CARD_W, MP_CARNAGE_TEAM_H, t, MP_CARNAGE_WASH_TEAM, 0);
            mw_text_fit(s, nface, col[0], base, t ? "Blue Team" : "Red Team", t ? MP_TEAM_HEAD_BLUE : MP_TEAM_HEAD_RED, 200 - col[0] - 6, npct, 70, 0);
            mp_hud_score_text(g, g->team_score[t], 1, value);
            mw_text_fit(s, nface, 200, base, value, k == 0 ? MW_WHITE : paper, col[3] - 200, npct, 70, 0);
        }
    }
    const char *head[6] = { mp_hud_text(67), mp_hud_text(68), mp_carnage_score_name(g), mp_hud_text(69), mp_hud_text(70), mp_hud_text(71) };
    mp_carnage_row_t rows[MP_MAX_PLAYERS];
    const int n = mp_carnage_rows(g, rows);
    const int team_columns = !rec_room && g->v.teams && n > MP_CARNAGE_FULL_ROWS;
    for (int c = 0; c < 6 && !team_columns; c++) {
        if (rec_room) mw_text_fit(s, MW_FONT_ITEM, col[c], 7 * LINE, head[c] ? head[c] : "", paper, col[c + 1] - col[c] - 6, pct, 70, 0);
        else mw_text_fit(s, MW_FONT_SMALL, col[c], 122, head[c] ? head[c] : "", MW_MUTE, col[c + 1] - col[c] - 6, 100, 70, 0);   /* SMALL, MW_MUTE, baseline 122 */
    }
    int32_t best_score = INT32_MIN;
    unsigned best[3] = { 0, 0, ~0u };   /* the most kills, the most assists, the fewest deaths */
    for (int i = 0; i < n; i++) {
        const mp_player_t *p = &g->p[rows[i].player];
        if (p->score > best_score) best_score = p->score;
        if (p->kills > best[0]) best[0] = p->kills;
        if (p->assists > best[1]) best[1] = p->assists;
        if (p->deaths < best[2]) best[2] = p->deaths;
    }
    int16_t vis[MP_CARNAGE_VIS_MAX];
    int nv = mp_carnage_visible(rows, n, vis);
    if (team_columns) {
        mp_carnage_team_columns(s, g, rows, n, paper, nface, npct, best_score, best);
        nv = 0;
    }
    for (int k = 0; k < nv; k++) {
        const int i = vis[k];
        if (i == MP_CARNAGE_GAP) {
            int gap_y = MP_CARNAGE_ROW_TOP + k * MP_CARNAGE_ROW_PITCH + 12;
            if (rec_room)
                gap_y = (8 + k) * LINE;
            mw_text_fit(s, nface, col[1], gap_y, ". . .", MW_MUTE, col[2] - col[1] - 6,
                        npct, 70, 0);
            continue;
        }
        const int who = rows[i].player;
        const mp_player_t *p = &g->p[who];
        const int team = g->v.teams ? (p->team & 1) : -1;
        int b;   /* the text baseline of the row */
        if (rec_room) {
            const int y = (8 + k) * LINE;
            b = y;
            if (who == 0) s->rect(s->user, col[0] - 8, y - LINE + 4, RIGHT - col[0] + 16, LINE, MP_CARNAGE_YOU);
        } else {
            const int y = MP_CARNAGE_ROW_TOP + k * MP_CARNAGE_ROW_PITCH;
            b = y + 12;
            mp_carnage_card(s, MP_CARNAGE_CARD_X, y, MP_CARNAGE_CARD_W, MP_CARNAGE_ROW_H, team, MP_CARNAGE_WASH_TEAM, who == 0);
            if (who == 0) s->rect(s->user, MP_CARNAGE_CARD_X, y, MP_CARNAGE_CARD_W, MP_CARNAGE_ROW_H, MP_CARNAGE_YOU);   /* the human's row: white 12 % over the card */
        }
        mw_text_fit(s, nface, col[0], b, mp_carnage_place(rows[i].place), paper, col[1] - col[0] - 6, npct, 70, 0);
        /* the name: ITEM; team games no longer colour it (the wash carries the team); not REC ROOM: the 'DC' mark after it (SPEC rule 0) with the name shrunk
         * first so the mark stays left of the Score stop less 6 (x 244) */
        if (rec_room) mw_text_fit(s, nface, col[1], b, mp_hud_name(g, who), g->v.teams ? ((p->team & 1) ? MP_CARNAGE_BLUE : MP_CARNAGE_RED) : paper, col[2] - col[1] - 6, npct, 70, 0);
#if defined(DCE_CHUPATHINGY_POC) && DCE_CHUPATHINGY_POC
        else {   /* a Dreamcast console: "DC" 5 px after the name, SMALL, MW_MUTE */
            const int dc = g->dreamcast >> who & 1u, mark_w = dc ? s->width(s->user, MW_FONT_SMALL, MP_DC_MARK, 100) : 0;
            const int nw = mw_text_fit(s, nface, col[1], b, mp_hud_name(g, who), MW_WHITE, col[2] - col[1] - 6 - (dc ? 5 + mark_w : 0), npct, 70, 0);
            if (dc) s->text(s->user, MW_FONT_SMALL, col[1] + nw + 5, b, MP_DC_MARK, MW_MUTE, 100);
        }
#else
        else mw_text_fit(s, nface, col[1], b, mp_hud_name(g, who), MW_WHITE, col[2] - col[1] - 6, npct, 70, 0);
#endif
        mp_hud_score_text(g, p->score, 0, value);
        mw_text_fit(s, nface, col[2], b, value, p->score == best_score ? MW_WHITE : paper, col[3] - col[2] - 6, npct, 70, 0);
        const unsigned stat[3] = { p->kills, p->assists, p->deaths };
        for (int c = 0; c < 3; c++) {
            snprintf(value, sizeof(value), "%u", stat[c]);
            mw_text_fit(s, nface, col[3 + c], b, value, stat[c] == best[c] ? MW_WHITE : paper, col[4 + c] - col[3 + c] - 6, npct, 70, 0);
        }
        if (who == 0 && !rec_room) mw_text_fit(s, MW_FONT_SMALL, RIGHT + 2, b, "YOU", MW_MUTE, 40, 100, 70, 1);   /* YOU: SMALL, MW_MUTE, right-aligned at x 592 */
    }
    if (!rec_room) s->rect(s->user, MP_CARNAGE_CARD_X, MP_CARNAGE_RULE_Y, MP_CARNAGE_CARD_W, 1, MW_RULE);
    const int foot_y = rec_room ? 410 : MP_CARNAGE_HINT_Y;
    if (next_line && mode != MP_CARNAGE_PAUSE)
        mw_text_fit(s, MW_FONT_SMALL, RIGHT, foot_y, next_line, MW_MUTE,
                    RIGHT - col[0] - MP_CARNAGE_NEXT_CHIP_W, 100, 70, 1);
    if (mode == MP_CARNAGE_WAIT) return;
    /* OpenCE's string 72 "%b-button =quit    %a-button =pick game" (the DC player hosts his own match); the pause's report goes back. Drawn as the menus'
     * help strip, the OUTPOST debrief's chips (2026-11-09: no '=' on a screen; Gouache: A first, B last, the old baseline and left edge); strip_y 480: no band.
     * SPEC 2026-11-20: baseline 424 under the 404 hairline; REC ROOM keeps the 410 strip. */
    static const mw_hint_t back[1] = { { MW_BTN_B, "BACK" } }, leave[1] = { { MW_BTN_B, "LEAVE" } };
    mw_help_strip(s, mode == MP_CARNAGE_PAUSE ? back : leave, 1, col[0], RIGHT, foot_y, 480, 640);
}

static inline void mp_carnage_draw(const mw_sink_t *s, const mp_game_t *g, const char *map_title,
                                   int mode, int theme, int rec_room) {
    mp_carnage_draw_next(s, g, map_title, mode, theme, rec_room, NULL);
}

/* The in-game SCOREBOARD (START held; the 7 s postgame delay, the outcome its title). theme: the menus'. rec_room: as the report's (#231, 11-10): the heading and the
 * rows on the Halo face (the caller's) at MP_CARNAGE_REC_PCT on a MP_CARNAGE_REC_LINE pitch, the name column wider for the long names whole; the title line stays SMALL.
 * Not REC ROOM (SPEC 2026-11-20 sec. 3): a 17 px pitch, cards 15 px high in 262 px columns, the team washes 117 px, no Ping heading. */
#define MP_SCOREBOARD_REC_NAME 130   /* px: the name column under REC ROOM (2 columns: 574 px wide, x from 33) */
#define MP_SCOREBOARD_REC_BLUE 0xff6b6bccu   /* REC ROOM only (Gouache 11-10, look DEPARTURE): the team rows lifted for 320 + bleed, blue about +30 %, red about +15 %; every other filter keeps */
#define MP_SCOREBOARD_REC_RED 0xffb05858u    /* the canon :2250-2257 colours */
#define MP_SCOREBOARD_LINE 17        /* SPEC 2026-11-20: the line pitch 17 (was 16) */
#define MP_SCOREBOARD_CARD_H 15      /* the row's card (the report's) */
#define MP_SCOREBOARD_COL_W 262      /* place 41 + name 112 + score 71 + ping 30 + 8 px of text inset: one team column */
#define MP_SCOREBOARD_COLUMN_ROWS 16   /* free for all past this many rows: a second column */
/* The column of row i: the team in a team game, else the first 16 places left, the rest right. */
static inline int mp_scoreboard_column(const mp_game_t *g, const mp_carnage_row_t *rows, int i) {
    if (g->v.teams)
        return g->p[rows[i].player].team & 1;
    return i >= MP_SCOREBOARD_COLUMN_ROWS;
}
#define MP_SCOREBOARD_WASH 117       /* 45 % of the column: the name area; the team wash and its edge (mp_carnage_card) */
static inline void mp_scoreboard_draw(const mw_sink_t *s, const mp_game_t *g, int theme, int rec_room) {
    enum { W_PLACE = 41, W_SCORE = 71, W_PING = 30, GAP = 30 };   /* :1718-1723 at 0.75; ping counts for the width */
    const int LH = rec_room ? MP_CARNAGE_REC_LINE : MP_SCOREBOARD_LINE, W_NAME = rec_room ? MP_SCOREBOARD_REC_NAME : 112;
    const int W_COL = W_PLACE + W_NAME + W_SCORE + W_PING + (rec_room ? 0 : 8);
    const uint32_t paper = theme == 1 ? MP_CARNAGE_PAPER_DOSSIER : MP_CARNAGE_PAPER_FEET;
    char line[96], value[16];
    mp_carnage_row_t rows[MP_MAX_PLAYERS];
    const int n = mp_carnage_rows(g, rows);
    int per[2] = { 0, 0 };
    for (int i = 0; i < n; i++)
        per[mp_scoreboard_column(g, rows, i)]++;
    const int cols = g->v.teams || per[1] ? 2 : 1, shown = per[0] > per[1] ? per[0] : per[1];
    const int width = cols * W_COL + (cols - 1) * GAP, x0 = (640 - width) / 2;
    int pct;
    mw_font_t f = mw_saira14_or_small(&pct);   /* F-MP-SAIRA (Gouache 11-05): the rows (place, name, score) on Saira 14 px while the match holds the pak; the title line, the heading and the DC mark are SMALL (ff9ab7e7, lobby16 spec); REC ROOM below takes ITEM for all */
    if (rec_room) { f = MW_FONT_ITEM; pct = MP_CARNAGE_REC_PCT; }
    int top;   /* centred on the title, the heading and the rows (SPEC: (480 - (2 + rows) x 17 - 12) / 2, never nearer the top than 60) */
    if (rec_room) { top = (480 - (2 + shown) * LH) / 2; if (top < 4 * LH) top = 4 * LH; }   /* :2174-2182 */
    else { top = (480 - (2 + shown) * LH - 12) / 2; if (top < 60) top = 60; }
    if (rec_room) s->rect(s->user, x0 - LH / 2, top - LH / 2, width + LH, (3 + shown) * LH, MP_SCOREBOARD_BG);
    else s->rect(s->user, x0 - 8, top - 8, width + 16, (2 + shown) * LH + 22, MP_SCOREBOARD_BG);   /* 8 px of padding; (2 + rows) x 17 + 22 */
    mp_hud_score_line(line, sizeof(line), g, 0);
    if (rec_room) mw_text_fit(s, MW_FONT_SMALL, x0, top + LH - 4, line, 0xffb3b3b3u, width, 100, 70, 0);   /* grey 0.7 */
    else mw_text_fit(s, MW_FONT_SMALL, x0, top + 10, line, 0xffb3b3b3u, width, 100, 70, 0);   /* the title row: baseline top + 10 */
    for (int c = 0; c < cols; c++) {
        const int x = x0 + c * (W_COL + GAP);
        if (!rec_room) {   /* the heading: SMALL, baseline top + 17 + 12; a team column its heading hue, free for all grey 128 */
            const uint32_t hc = !g->v.teams ? 0xff808080u : c ? MP_TEAM_HEAD_BLUE : MP_TEAM_HEAD_RED;
            const int y = top + LH + 12;
            mw_text_fit(s, MW_FONT_SMALL, x + 8, y, mp_hud_text(67), hc, W_PLACE - 4, 100, 70, 0);
            mw_text_fit(s, MW_FONT_SMALL, x + 8 + W_PLACE, y, mp_hud_text(68), hc, W_NAME - 4, 100, 70, 0);
            mw_text_fit(s, MW_FONT_SMALL, x + 8 + W_PLACE + W_NAME, y, mp_carnage_score_name(g), hc, W_SCORE - 4, 100, 70, 0);
            continue;
        }
        const int y = top + 2 * LH - 4;
        const uint32_t hc = !g->v.teams ? 0xff808080u : c ? 0xff8c8cd9u : 0xffd98c8cu;   /* grey 0.5; a team column its colour + 0.25 (:2283-2297) */
        mw_text_fit(s, f, x + W_PLACE, y, mp_hud_text(68), hc, W_NAME - 4, pct, 70, 0);
        mw_text_fit(s, f, x + W_PLACE + W_NAME, y, mp_carnage_score_name(g), hc, W_SCORE - 4, pct, 70, 0);
    }
    int at[2] = { 0, 0 };
    for (int i = 0; i < n; i++) {
        const int who = rows[i].player, c = mp_scoreboard_column(g, rows, i);
        const int x = x0 + c * (W_COL + GAP);
        if (!rec_room) {
            const int y = top + 2 * LH + 2 + at[c]++ * LH;   /* the card top: the heading's row, then 2 px, then 17 px a row */
            const int team = g->v.teams ? (g->p[who].team & 1) : -1, b = y + 12;
            mp_carnage_card(s, x, y, MP_SCOREBOARD_COL_W, MP_SCOREBOARD_CARD_H, team, MP_SCOREBOARD_WASH, who == 0);
            if (who == 0) s->rect(s->user, x, y, MP_SCOREBOARD_COL_W, MP_SCOREBOARD_CARD_H, MP_CARNAGE_YOU);   /* the viewer: white 12 % over the row */
            const uint32_t pc = who == 0 ? MW_WHITE : paper;   /* the viewer's place and score white; the others the table's paper */
            const int nx = x + 8 + W_PLACE;   /* the name at +8 +41 */
            mw_text_fit(s, f, x + 8, b, mp_carnage_place(rows[i].place), pc, W_PLACE - 4, pct, 70, 0);
#if defined(DCE_CHUPATHINGY_POC) && DCE_CHUPATHINGY_POC
            {   /* as the report: the name white, then the 'DC' mark (SMALL, MW_MUTE) 5 px after it */
                const int dc = g->dreamcast >> who & 1u, mark_w = dc ? s->width(s->user, MW_FONT_SMALL, MP_DC_MARK, 100) : 0;
                const int nw = mw_text_fit(s, f, nx, b, mp_hud_name(g, who), MW_WHITE, W_NAME - 4 - (dc ? 5 + mark_w : 0), pct, 70, 0);
                if (dc) s->text(s->user, MW_FONT_SMALL, nx + nw + 5, b, MP_DC_MARK, MW_MUTE, 100);
            }
#else
            mw_text_fit(s, f, nx, b, mp_hud_name(g, who), MW_WHITE, W_NAME - 4, pct, 70, 0);
#endif
            if (mp_player_out_of_lives(g, who)) snprintf(value, sizeof(value), "%s", mp_hud_text(138));   /* "Dead" in place of the score (:2325-2328) */
            else mp_hud_score_text(g, g->p[who].score, 0, value);
            mw_text_fit(s, f, x + 8 + W_PLACE + W_NAME, b, value, pc, W_SCORE - 4, pct, 70, 0);
            continue;
        }
        const int y = top + (3 + at[c]++) * LH - 4;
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
