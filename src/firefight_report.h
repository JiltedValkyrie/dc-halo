/* FIREFIGHT's CARNAGE REPORT: the end-of-run screen (after GAME OVER or VICTORY, before the FIREFIGHT page). Portable (no KOS), host tested by tests/firefight_report_test.c.
 * DEPARTURE, not OpenCE. OpenCE's counterpart is the multiplayer postgame carnage report (source/game/game_engine.c:2724 game_engine_post_rasterize_post_game): a bitmap panel
 * (the hud globals' carnage_report_bitmap) and, per player, place, name, score, kills, assists, deaths, the best of a column in the hilite colour (docs/archive/firefight/FIREFIGHT.md "Carnage
 * report"). Here it is flat quads, lines and the menus' own text only: no bitmap, no texture, no bytes on disc, no VRAM. The rows are Firefight's (a run has one life and no
 * assists): result, style and aim counters, the top weapons, the favourite one. ffrep_t is both the counters the run adds to and what the screen reads. */
#ifndef DCE_FIREFIGHT_REPORT_H
#define DCE_FIREFIGHT_REPORT_H

#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "firefight_record.h"
#include "lang.h"
#include "firefight_waves.h"
#include "menu_widgets.h"
#include "firefight_chat.h"   /* the live chat log box: ffc_log_count / ffc_log_get, the speakers' names and colours */
#include "dce_mem.h"

#define FFREP_WEAPONS FFR_WEAPONS

typedef struct {
    /* the run, filled when it ends (ffrep_finish) */
    uint8_t humans, bots;                /* the match as it started (ffr_players_text) */
    uint8_t side, arena, won, endless;   /* FF_SIDE_*, the arena number (firefight.h ff_arenas), the wave 10 was cleared, the run went on past it */
    int wave;
    uint32_t score, seconds;
    int rank;                            /* its place on the high score list (0 best), -1 not on the list */
    /* the counters the run adds to */
    uint32_t kills, headshots, melee, grenade, airborne, multikills, best_chain;
    uint32_t shots_fired, shots_hit, damage_taken;
    uint32_t shots[FFREP_WEAPONS], kill_with[FFREP_WEAPONS];
    float damage_fraction;               /* the part of a point of damage not yet added to damage_taken */
    uint32_t bot_kills[FFB_BOTS];        /* the kills each bot made (the player row of the table is kills less these) */
    uint16_t downs[1 + FFB_BOTS];        /* the times each player went down: 0 the human, 1.. the bots */
} ffrep_t;

static inline void ffrep_reset(ffrep_t *r) { dce_memset(r, 0, sizeof(*r)); r->rank = -1; }

/* A kill the run made. flags: FF_K_* (0: the player did not make it, it counts for nothing here but the kill); kind: the weapon in his hand (FFREP_WEAPONS or more: none);
 * chain: ff_wave_t.run after this kill. A chain that reaches 2 is one multikill; best_chain is the longest. */
static inline void ffrep_on_kill(ffrep_t *r, unsigned flags, unsigned kind, unsigned chain) {
    r->kills++;
    if (!flags) return;
    if (flags & FF_K_HEADSHOT) r->headshots++;
    if (flags & FF_K_MELEE) r->melee++;
    if (flags & FF_K_GRENADE) r->grenade++;
    if (flags & FF_K_AIRBORNE) r->airborne++;
    if (kind < FFREP_WEAPONS) r->kill_with[kind]++;
    if (chain == 2) r->multikills++;
    if (chain > r->best_chain) r->best_chain = chain;
}
static inline void ffrep_on_shot(ffrep_t *r, unsigned kind) { r->shots_fired++; if (kind < FFREP_WEAPONS) r->shots[kind]++; }
static inline void ffrep_on_hit(ffrep_t *r) { r->shots_hit++; }
/* A bot made a kill (d2's FFA_E_BOT_KILL), a player went down (who 0 the human, 1.. the bots). */
static inline void ffrep_on_bot_kill(ffrep_t *r, unsigned bot) { if (bot < FFB_BOTS) r->bot_kills[bot]++; }
static inline void ffrep_on_down(ffrep_t *r, unsigned who) { if (who <= FFB_BOTS && r->downs[who] < 65535u) r->downs[who]++; }
/* The drop of (health + shield) in a tick, in percent of one full health and shield bar (level.c passes (health + shield) / 2): a rise (healing, a shield recharge) is not damage. */
static inline void ffrep_on_pool(ffrep_t *r, float before, float after) {
    if (after >= before) return;
    r->damage_fraction += before - after;
    const uint32_t whole = (uint32_t)r->damage_fraction;
    r->damage_taken += whole;
    r->damage_fraction -= (float)whole;
}

/* The run's end: what only the director knows. */
static inline void ffrep_finish(ffrep_t *r, int side, int arena, int wave, uint32_t score, uint32_t seconds, int won, int endless, int rank) {
    r->side = (uint8_t)side; r->arena = (uint8_t)arena; r->wave = wave; r->score = score; r->seconds = seconds;
    r->won = (uint8_t)(won != 0); r->endless = (uint8_t)(endless != 0); r->rank = rank;
}

/* Hits over shots, 0..100: a shotgun blast can hit more than once, so it is capped. 0 when nothing was fired. */
static inline unsigned ffrep_accuracy(const ffrep_t *r) {
    if (!r->shots_fired) return 0;
    const uint64_t pct = (uint64_t)r->shots_hit * 100u / r->shots_fired;
    return pct > 100u ? 100u : (unsigned)pct;
}
/* The weapon kinds with kills, most first (a tie goes to the later kind), at most three. Returns how many. */
static inline int ffrep_top_weapons(const ffrep_t *r, int out[3]) {
    int n = 0;
    uint8_t used[FFREP_WEAPONS] = { 0 };
    for (; n < 3; n++) {
        int best = -1;
        for (int k = 0; k < FFREP_WEAPONS; k++) if (!used[k] && r->kill_with[k] && (best < 0 || r->kill_with[k] >= r->kill_with[best])) best = k;
        if (best < 0) break;
        used[best] = 1;
        out[n] = best;
    }
    return n;
}
/* The most fired weapon, a tie to the later kind (the same rule as ffr_favourite); -1 when nothing was fired. */
static inline int ffrep_favourite(const ffrep_t *r) {
    int best = -1;
    uint32_t most = 0;
    for (int k = 0; k < FFREP_WEAPONS; k++) if (r->shots[k] && r->shots[k] >= most) { most = r->shots[k]; best = k; }
    return best;
}
static inline void ffrep_time_text(uint32_t seconds, char *out, size_t size) { snprintf(out, size, "%u:%02u", (unsigned)(seconds / 60u), (unsigned)(seconds % 60u)); }

/* ---- the screen. Menu coordinates 640 x 480, the menus' fonts and palette, drawn through any mw_sink_t (the HUD sink in a level). ----
 * Left: the PLAYERS table (up to four: the human and the bots, the colour chip, name, score, kills, downs as OpenCE's table has place / name / score / kills / assists / deaths; the best
 * kills in the hilite colour) and the run's numbers under it, the best weapon and the favourite last. Right: the LIVE CHAT LOG: the last FFREP_CHAT_LINES lines of the chat (the
 * bots keep talking while the screen is up), newest at the bottom; when it is full the oldest fall off the top. */
#define FFREP_X 40
#define FFREP_R 600
#define FFREP_TOP 164
#define FFREP_BOTTOM 400
#define FFREP_LEFT_W 248         /* x 40 .. 288 */
#define FFREP_PLAYERS_H 76       /* the players card; the numbers card is under it */
#define FFREP_CHAT_X 296
#define FFREP_CHAT_W 308         /* x 296 .. 604: inner width 292, every canned chat line is at most 287 px */
#define FFREP_CHAT_LINES 12
#define FFREP_CHAT_PITCH 16
#define FFREP_CELL_PITCH 13
#define FFREP_CELLS 11

/* One cell of the numbers card: label left, value right, the label shrinks to the room the value leaves. */
static inline void ffrep_cell(const mw_sink_t *s, int x, int w, int base, const char *label, const char *value, uint32_t value_argb) {
    const int value_w = s->width(s->user, MW_FONT_SMALL, value, 100);
    mw_text_fit(s, MW_FONT_SMALL, x + 8, base, label, MW_ITEM, w - 16 - value_w - 6, 100, 70, 0);
    mw_text_fit(s, MW_FONT_SMALL, x + w - 8, base, value, value_argb, w - 16, 100, 70, 1);
}
static inline void ffrep_title(const mw_sink_t *s, int x, int base, const char *text) { mw_text_fit(s, MW_FONT_SMALL, x + 10, base, text, MW_MUTE, 160, 100, 80, 0); }

/* The player rows in rank order: by kills, the more first, a tie to the lower slot. who 0 is the human. Returns the count (at most 1 + FFB_BOTS). */
typedef struct { uint8_t who; uint32_t kills, score; int has_score; uint16_t downs; } ffrep_player_t;
static inline int ffrep_players(const ffrep_t *r, ffrep_player_t out[1 + FFB_BOTS]) {
    int n = 0;
    uint32_t bots_total = 0;
    for (int b = 0; b < FFB_BOTS && b < (int)r->bots; b++) bots_total += r->bot_kills[b];
    out[n++] = (ffrep_player_t){ 0, r->kills > bots_total ? r->kills - bots_total : 0u, r->score, 1, r->downs[0] };
    for (int b = 0; b < FFB_BOTS && b < (int)r->bots; b++) out[n++] = (ffrep_player_t){ (uint8_t)(b + 1), r->bot_kills[b], 0u, 0, r->downs[b + 1] };
    for (int i = 1; i < n; i++) {   /* insertion sort, stable */
        const ffrep_player_t key = out[i];
        int j = i - 1;
        while (j >= 0 && out[j].kills < key.kills) { out[j + 1] = out[j]; j--; }
        out[j + 1] = key;
    }
    return n;
}

/* One chat line of the box: the name in its colour, then the text; the text shrinks (to 70 %) if the line is wider than the box (a typed line can be). */
static inline void ffrep_chat_line(const mw_sink_t *s, const ffc_t *chat, int x, int w, int base, int who, const char *text) {
    char head[16];
    snprintf(head, sizeof(head), "%s:", ffc_who_name_c(chat, who));
    const int hw = s->width(s->user, MW_FONT_SMALL, head, 100);
    s->text(s->user, MW_FONT_SMALL, x, base, head, ffc_who_argb(who), 100);
    mw_text_fit(s, MW_FONT_SMALL, x + hw + 6, base, text, 0xfff0faffu, w - hw - 6, 100, 70, 0);
}

/* flags: FFREP_NO_STRIP leaves out the A / B CONTINUE help strip (the pause overlay's CARNAGE tab has its own buttons); FFREP_NO_SCRIM leaves out the full screen scrim. */
#define FFREP_NO_STRIP 1u
#define FFREP_NO_SCRIM 2u
/* One label / value row of a card (the pause overlay's tabs draw their rows with it). */
static inline void ffrep_row(const mw_sink_t *s, int x, int w, int base, const char *label, const char *value, uint32_t value_argb) {
    const int value_w = s->width(s->user, MW_FONT_SMALL, value, 100);
    mw_text_fit(s, MW_FONT_SMALL, x + 14, base, label, MW_ITEM, w - 28 - value_w - 10, 100, 70, 0);
    mw_text_fit(s, MW_FONT_SMALL, x + w - 14, base, value, value_argb, w - 28 - 10, 100, 70, 1);
}
/* r: the run; arena_name / side_name: the director's names (firefight.h ff_arenas, ff_side_names); chat: the live chat (NULL: an empty box). */
static inline void ffrep_draw_full(const mw_sink_t *s, const ffrep_t *r, const char *arena_name, const char *side_name, int victory, unsigned flags, const ffc_t *chat) {
    char line[96], value[32];
    if (!(flags & FFREP_NO_SCRIM)) s->rect(s->user, 0, 0, 640, 480, MW_SCRIM);
    mw_text_fit(s, MW_FONT_HEADER, FFREP_X, 118, "CARNAGE REPORT", MW_HEAD, FFREP_R - FFREP_X, MW_HEADER_SCALE, 105, 0);
    s->rect(s->user, FFREP_X, 128, 64, 3, MW_ACCENT);
    char players[8];
    ffr_players_text(players, sizeof(players), r->humans ? r->humans : 1u, r->bots);
    snprintf(line, sizeof(line), LB("RUN SUMMARY    %s    %s    %s    %s"), LB(arena_name), LB(side_name), players, LB(victory ? "VICTORY" : "GAME OVER"));
    mw_text_fit(s, MW_FONT_SMALL, FFREP_X, 152, line, MW_BODY, FFREP_R - FFREP_X, 100, 70, 0);
    if (r->rank >= 0) {
        snprintf(line, sizeof(line), LB("NEW HIGH SCORE  #%d"), r->rank + 1);
        mw_text_fit(s, MW_FONT_SMALL, FFREP_R, 118, line, MW_WARN, 240, 100, 70, 1);
    }
    const int lx = FFREP_X, w = FFREP_LEFT_W;

    /* the players table */
    mw_card(s, lx, FFREP_TOP, w, FFREP_PLAYERS_H);
    const int col_score = lx + 138, col_kills = lx + 186, col_downs = lx + 236;
    int y = FFREP_TOP + 15;
    ffrep_title(s, lx, y, "PLAYER");
    mw_text_fit(s, MW_FONT_SMALL, col_score, y, "SCORE", MW_MUTE, 50, 100, 70, 1);
    mw_text_fit(s, MW_FONT_SMALL, col_kills, y, "KILLS", MW_MUTE, 44, 100, 70, 1);
    mw_text_fit(s, MW_FONT_SMALL, col_downs, y, "DOWNS", MW_MUTE, 48, 100, 70, 1);
    ffrep_player_t rows[1 + FFB_BOTS];
    const int count = ffrep_players(r, rows);
    uint32_t best = 0;
    for (int i = 0; i < count; i++) if (rows[i].kills > best) best = rows[i].kills;
    for (int i = 0; i < count; i++) {
        y += 13;
        const ffrep_player_t *p = &rows[i];
        s->rect(s->user, lx + 10, y - 8, 8, 8, ffc_who_argb(p->who));
        mw_text_fit(s, MW_FONT_SMALL, lx + 24, y, ffc_who_name_c(chat, p->who), MW_WHITE, 62, 100, 70, 0);
        if (p->has_score) { snprintf(value, sizeof(value), "%lu", (unsigned long)p->score); mw_text_fit(s, MW_FONT_SMALL, col_score, y, value, MW_WHITE, 66, 100, 70, 1); }
        else mw_text_fit(s, MW_FONT_SMALL, col_score, y, "-", MW_FAINT, 66, 100, 70, 1);
        snprintf(value, sizeof(value), "%lu", (unsigned long)p->kills);
        mw_text_fit(s, MW_FONT_SMALL, col_kills, y, value, best && p->kills == best ? MW_ACCENT : MW_VALUE, 44, 100, 70, 1);
        snprintf(value, sizeof(value), "%u", (unsigned)p->downs);
        mw_text_fit(s, MW_FONT_SMALL, col_downs, y, value, MW_VALUE, 44, 100, 70, 1);
    }

    /* the run's numbers: one column (the menus' font is wide: two columns do not hold the worst case), the best weapon and the favourite last */
    const int ny = FFREP_TOP + FFREP_PLAYERS_H + 4, nh = FFREP_BOTTOM - ny;
    mw_card(s, lx, ny, w, nh);
    int top[3];
    const int n = ffrep_top_weapons(r, top);
    const int fav = ffrep_favourite(r);
    char tm[16];
    ffrep_time_text(r->seconds, tm, sizeof(tm));
    struct { const char *label; char value[24]; uint32_t colour; } cells[FFREP_CELLS];
    int k = 0;
#define FFREP_CELL(l, c, ...) do { cells[k].label = (l); snprintf(cells[k].value, sizeof(cells[k].value), __VA_ARGS__); cells[k].colour = (c); k++; } while (0)
    FFREP_CELL("WAVE", MW_VALUE, "%d%s", r->wave, r->endless ? " ENDLESS" : "");
    FFREP_CELL("TIME", MW_VALUE, "%s", tm);
    FFREP_CELL("HEADSHOTS", MW_VALUE, "%lu", (unsigned long)r->headshots);
    FFREP_CELL("MELEE KILLS", MW_VALUE, "%lu", (unsigned long)r->melee);
    FFREP_CELL("GRENADE KILLS", MW_VALUE, "%lu", (unsigned long)r->grenade);
    FFREP_CELL("MULTIKILLS", MW_VALUE, "%lu", (unsigned long)r->multikills);
    FFREP_CELL("BEST CHAIN", MW_VALUE, "%lu", (unsigned long)r->best_chain);
    FFREP_CELL("ACCURACY", MW_VALUE, "%u %%", ffrep_accuracy(r));
    FFREP_CELL("DAMAGE TAKEN", MW_VALUE, "%lu", (unsigned long)r->damage_taken);
    FFREP_CELL("TOP WEAPON", MW_WHITE, "%s", n > 0 ? ffr_weapon_names[top[0]] : "NONE");
    FFREP_CELL("FAVOURITE", MW_WHITE, "%s", fav >= 0 ? ffr_weapon_names[fav] : "NONE");
#undef FFREP_CELL
    for (int i = 0; i < k; i++) ffrep_cell(s, lx, w, ny + 14 + i * FFREP_CELL_PITCH, cells[i].label, cells[i].value, cells[i].colour);

    /* the live chat log */
    mw_card(s, FFREP_CHAT_X, FFREP_TOP, FFREP_CHAT_W, FFREP_BOTTOM - FFREP_TOP);
    ffrep_title(s, FFREP_CHAT_X, FFREP_TOP + 20, "CHAT LOG");
    if (chat) {
        const int total = ffc_log_count(chat), first = total > FFREP_CHAT_LINES ? total - FFREP_CHAT_LINES : 0;   /* a full box drops the oldest off the top */
        for (int i = first, row = 0; i < total; i++, row++) {
            int who = 0;
            const char *text = "";
            ffc_log_get(chat, i, &who, &text);
            ffrep_chat_line(s, chat, FFREP_CHAT_X + 8, FFREP_CHAT_W - 16, FFREP_TOP + 40 + row * FFREP_CHAT_PITCH, who, text);
        }
    }
    if (flags & FFREP_NO_STRIP) return;
    static const mw_hint_t hints[2] = { { MW_BTN_A, "CONTINUE" }, { MW_BTN_B, "CONTINUE" } };
    mw_help_strip(s, hints, 2, FFREP_X, FFREP_R + 4, 432, 408, 640);
}
/* The same without a chat box content (the older calls), and the end of run screen: the scrim, the report, the A / B CONTINUE strip. */
static inline void ffrep_draw_ex(const mw_sink_t *s, const ffrep_t *r, const char *arena_name, const char *side_name, int victory, unsigned flags) { ffrep_draw_full(s, r, arena_name, side_name, victory, flags, NULL); }
static inline void ffrep_draw(const mw_sink_t *s, const ffrep_t *r, const char *arena_name, const char *side_name, int victory) { ffrep_draw_full(s, r, arena_name, side_name, victory, 0, NULL); }

#endif
