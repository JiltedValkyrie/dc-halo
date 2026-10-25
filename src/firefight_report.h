/* FIREFIGHT's CARNAGE REPORT: the end-of-run screen (after GAME OVER or VICTORY, before the FIREFIGHT page). Portable (no KOS), host tested by tests/firefight_report_test.c.
 * DEPARTURE, not OpenCE. OpenCE's counterpart is the multiplayer postgame carnage report (source/game/game_engine.c:2671 game_engine_post_rasterize_post_game): a bitmap panel
 * (the hud globals' carnage_report_bitmap) and, per player, place, name, score, kills, assists, deaths, the best of a column in the hilite colour (docs/plans/FIREFIGHT.md "Carnage
 * report"). Here it is flat quads, lines and the menus' own text only: no bitmap, no texture, no bytes on disc, no VRAM. The rows are Firefight's (a run has one life and no
 * assists): result, style and aim counters, the top weapons, the favourite one. ffrep_t is both the counters the run adds to and what the screen reads. */
#ifndef DCE_FIREFIGHT_REPORT_H
#define DCE_FIREFIGHT_REPORT_H

#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "firefight_record.h"
#include "firefight_waves.h"
#include "menu_widgets.h"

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
} ffrep_t;

static inline void ffrep_reset(ffrep_t *r) { memset(r, 0, sizeof(*r)); r->rank = -1; }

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

/* ---- the screen. Menu coordinates 640 x 480, the menus' fonts and palette, drawn through any mw_sink_t (the HUD sink in a level). ---- */
#define FFREP_X 40
#define FFREP_R 600
#define FFREP_GAP 16
#define FFREP_TOP 164
#define FFREP_BOTTOM 400
#define FFREP_PITCH 17
#define FFREP_TRACK 0x99324858u

static inline void ffrep_row(const mw_sink_t *s, int x, int w, int base, const char *label, const char *value, uint32_t value_argb) {
    const int value_w = s->width(s->user, MW_FONT_SMALL, value, 100);
    mw_text_fit(s, MW_FONT_SMALL, x + 14, base, label, MW_ITEM, w - 28 - value_w - 10, 100, 70, 0);
    mw_text_fit(s, MW_FONT_SMALL, x + w - 14, base, value, value_argb, w - 28 - 10, 100, 70, 1);
}
static inline void ffrep_title(const mw_sink_t *s, int x, int base, const char *text) { mw_text_fit(s, MW_FONT_SMALL, x + 14, base, text, MW_MUTE, 160, 100, 80, 0); }

/* r: the run; arena_name / side_name: the director's names (firefight.h ff_arenas, ff_side_names); controller: 0 shows the footer without button hints. */
/* flags of ffrep_draw_ex: FFREP_NO_STRIP leaves out the A / B CONTINUE help strip (the pause overlay's CARNAGE tab has its own buttons); FFREP_NO_SCRIM leaves out the full screen scrim. */
#define FFREP_NO_STRIP 1u
#define FFREP_NO_SCRIM 2u
static inline void ffrep_draw_ex(const mw_sink_t *s, const ffrep_t *r, const char *arena_name, const char *side_name, int victory, unsigned flags) {
    char line[96], value[32];
    if (!(flags & FFREP_NO_SCRIM)) s->rect(s->user, 0, 0, 640, 480, MW_SCRIM);
    mw_text_fit(s, MW_FONT_HEADER, FFREP_X, 118, "CARNAGE REPORT", MW_HEAD, FFREP_R - FFREP_X, MW_HEADER_SCALE, 105, 0);
    s->rect(s->user, FFREP_X, 128, 64, 3, MW_ACCENT);
    char players[8];
    ffr_players_text(players, sizeof(players), r->humans ? r->humans : 1u, r->bots);
    snprintf(line, sizeof(line), "RUN SUMMARY    %s    %s    %s    %s", arena_name, side_name, players, victory ? "VICTORY" : "GAME OVER");
    mw_text_fit(s, MW_FONT_SMALL, FFREP_X, 152, line, MW_BODY, FFREP_R - FFREP_X, 100, 70, 0);
    if (r->rank >= 0) {
        snprintf(line, sizeof(line), "NEW HIGH SCORE  #%d", r->rank + 1);
        mw_text_fit(s, MW_FONT_SMALL, FFREP_R, 118, line, MW_WARN, 240, 100, 70, 1);
    }
    const int w = (FFREP_R - FFREP_X - FFREP_GAP) / 2, lx = FFREP_X, rx = FFREP_X + w + FFREP_GAP;
    mw_card(s, lx, FFREP_TOP, w, FFREP_BOTTOM - FFREP_TOP);
    mw_card(s, rx, FFREP_TOP, w, FFREP_BOTTOM - FFREP_TOP);
    int y = FFREP_TOP + 26;
    ffrep_title(s, lx, y, "RESULT");
    y += FFREP_PITCH + 2;
    snprintf(value, sizeof(value), "%d%s", r->wave, r->endless ? " ENDLESS" : "");
    ffrep_row(s, lx, w, y, "WAVE", value, MW_VALUE); y += FFREP_PITCH;
    ffrep_time_text(r->seconds, value, sizeof(value));
    ffrep_row(s, lx, w, y, "TIME", value, MW_VALUE); y += FFREP_PITCH;
    snprintf(value, sizeof(value), "%lu", (unsigned long)r->score);
    ffrep_row(s, lx, w, y, "SCORE", value, MW_WHITE); y += FFREP_PITCH;
    snprintf(value, sizeof(value), "%lu", (unsigned long)r->kills);
    ffrep_row(s, lx, w, y, "KILLS", value, MW_VALUE); y += FFREP_PITCH + 12;
    ffrep_title(s, lx, y, "STYLE");
    y += FFREP_PITCH + 2;
    static const char *const style_names[5] = { "HEADSHOTS", "MELEE KILLS", "GRENADE KILLS", "MULTIKILLS", "BEST CHAIN" };
    const uint32_t style_values[5] = { r->headshots, r->melee, r->grenade, r->multikills, r->best_chain };
    for (int i = 0; i < 5; i++) {
        snprintf(value, sizeof(value), "%lu", (unsigned long)style_values[i]);
        ffrep_row(s, lx, w, y, style_names[i], value, MW_VALUE);
        y += FFREP_PITCH;
    }
    y = FFREP_TOP + 26;
    ffrep_title(s, rx, y, "AIM");
    y += FFREP_PITCH + 2;
    snprintf(value, sizeof(value), "%lu", (unsigned long)r->shots_fired);
    ffrep_row(s, rx, w, y, "SHOTS FIRED", value, MW_VALUE); y += FFREP_PITCH;
    snprintf(value, sizeof(value), "%lu", (unsigned long)r->shots_hit);
    ffrep_row(s, rx, w, y, "SHOTS HIT", value, MW_VALUE); y += FFREP_PITCH;
    snprintf(value, sizeof(value), "%u %%", ffrep_accuracy(r));
    ffrep_row(s, rx, w, y, "ACCURACY", value, MW_VALUE); y += FFREP_PITCH;
    snprintf(value, sizeof(value), "%lu", (unsigned long)r->damage_taken);
    ffrep_row(s, rx, w, y, "DAMAGE TAKEN", value, MW_VALUE); y += FFREP_PITCH + 12;
    ffrep_title(s, rx, y, "WEAPONS");
    y += FFREP_PITCH + 2;
    int top[3];
    const int n = ffrep_top_weapons(r, top);
    for (int i = 0; i < n; i++) {   /* a flat bar per weapon, the longest the best one */
        snprintf(value, sizeof(value), "%lu", (unsigned long)r->kill_with[top[i]]);
        ffrep_row(s, rx, w, y, ffr_weapon_names[top[i]], value, MW_VALUE);
        const int track = w - 28, fill = (int)((uint64_t)track * r->kill_with[top[i]] / r->kill_with[top[0]]);
        s->rect(s->user, rx + 14, y + 5, track, 4, FFREP_TRACK);
        s->rect(s->user, rx + 14, y + 5, fill < 3 ? 3 : fill, 4, MW_ACCENT);
        y += FFREP_PITCH + 8;
    }
    const int fav = ffrep_favourite(r);
    ffrep_row(s, rx, w, y + (n ? 0 : 0), "FAVOURITE", fav >= 0 ? ffr_weapon_names[fav] : "NONE", MW_WHITE);
    if (flags & FFREP_NO_STRIP) return;
    static const mw_hint_t hints[2] = { { MW_BTN_A, "CONTINUE" }, { MW_BTN_B, "CONTINUE" } };
    mw_help_strip(s, hints, 2, FFREP_X, FFREP_R + 4, 432, 408, 640);
}
/* The end of run screen: the scrim, the report, the A / B CONTINUE strip. */
static inline void ffrep_draw(const mw_sink_t *s, const ffrep_t *r, const char *arena_name, const char *side_name, int victory) { ffrep_draw_ex(s, r, arena_name, side_name, victory, 0); }

#endif
