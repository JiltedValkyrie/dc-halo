/* MULTIPLAYER GAME OPTIONS (UI-12; MP ELF only, docs/archive/ui/MP_OPTIONS_TREE.md, Gouache 2026-11-04): the pages of rules, players, items and indicators, one row per
 * mp_settings.h field (OpenCE's own gametype editor, interface/ui_widget_event_handler_functions.c :3590-3990). Pure and portable (no KOS), shared by menu.c (input) and
 * menu_draw.c (the panel), host tested by tests/mp_menu_test.c. The wording is Gouache's and Scholar's (the tree file); this header only holds it.
 *
 * Storage: menu_mp_opt_store[field] = 0 the default of the game type, else 1 + the chosen index. Session only (RAM 1 B a row, MP_SET_COUNT, HALOCFG unchanged: its 41 free bytes do not hold a
 * named game type, SAVE GAME TYPE is OPEN in FEATURE_GAPS). menu_mp_opt_apply puts the choices on a variant at the match start (level.c).
 * LIVE: the engine reads the field (mp_engine.h, mp_level.h damage scale). A row that is not live sits faint with its one value, never hidden, never a spinner that does nothing
 * (Gouache: a fixed list never jumps). */
#ifndef MENU_MP_OPT_H
#define MENU_MP_OPT_H

#include "mp_settings.h"
#include <stdio.h>
#include "mp_types.h"
#include "mp_vehicles.h"
#include "menu.h"

extern uint8_t menu_mp_opt_store[MP_SET_COUNT];

#define MPO_SCORE_MIRROR 0xf0   /* the mode page's "... TO WIN": the top page's SCORE for SLAYER (menu_t mp_score), else MP_SET_SCORE */
#define MPO_TEAM_MIRROR 0xf1    /* TEAM PLAY: the top page's GAME TYPE (SLAYER / TEAM SLAYER) */
#define MPO_DC_BASE 0xe0        /* DREAMCAST page: MPO_DC_BASE + n is the n-th DC row (menu.c mpo_dc_step) */
#define MPO_IS_DC(id) ((id) >= MPO_DC_BASE && (id) < MPO_DC_BASE + 8)

/* DREAMCAST: the video options that act inside a match, MIRRORS of VIDEO (menu.c mpo_dc_step steps the same stored value through the VIDEO handler, one value, two places).
 * FAR PROPS is campaign only (level.c xfar_on) and stays out; DRAW DISTANCE is fixed at 100 % in a match (level.c MP_DRAW_OPTION), no row. */
static const uint8_t mpo_dc_rows[] = { VROW_OBJECT_DETAIL, VROW_OBJECT_DISTANCE, VROW_DETAIL_DISTANCE, VROW_OBJECT_SHADOWS, VROW_PARTICLES, VROW_VEHICLE_PARTICLES };
#define MPO_DC_ROWS ((int)sizeof(mpo_dc_rows))

enum { MPO_HUB_MODE, MPO_HUB_PLAYERS, MPO_HUB_ITEMS, MPO_HUB_INDICATORS, MPO_HUB_DREAMCAST, MPO_HUB_RESTORE, MPO_HUB_ROWS };
enum { MPO_PAGE_MODE, MPO_PAGE_PLAYERS, MPO_PAGE_ITEMS, MPO_PAGE_INDICATORS, MPO_PAGE_DREAMCAST, MPO_PAGES };
#define MPO_MAX_ROWS 10   /* the longest page (ODDBALL: 8 rows) + RESTORE DEFAULTS, 14 fit the panel */

typedef struct {
    uint8_t set;          /* MP_SET_* or MPO_*_MIRROR / MPO_DC_BASE + n */
    uint8_t live;         /* the engine reads it */
    const char *label;
    const char *vals;     /* the values in the editor's list order, '|' between */
    const char *note;
} mpo_def_t;

/* the rows (menu.c holds the one copy; the values and notes are the tree file's, Scholar yes on the shortened words) */
extern const mpo_def_t mpo_defs[];
#define MPO_DEF_COUNT 34

static inline const mpo_def_t *mpo_def(int set) {
    for (int i = 0; i < MPO_DEF_COUNT; i++) if (mpo_defs[i].set == set) return &mpo_defs[i];
    return 0;
}

/* the n-th value word (the list's last one when n is past it) into `out` */
static inline const char *mpo_word(const char *vals, int n, char *out, int cap) {
    const char *p = vals;
    while (n > 0 && *p) { if (*p == '|') n--; p++; }
    int i = 0;
    while (*p && *p != '|' && i < cap - 1) out[i++] = *p++;
    out[i] = 0;
    return out;
}

/* the mode of a game type (MP_MODE_*), and the mode page's score row: its label and the value word of the type's own SCORE list (the first page's SCORE, same index) */
static inline int mpo_mode(int type) { mp_variant_t v; mp_type_variant(&v, type); return v.mode; }
static inline const char *mpo_score_label(int mode) { return mode == MP_MODE_SLAYER ? "KILLS TO WIN" : mode == MP_MODE_CTF ? "CAPTURES TO WIN" : mode == MP_MODE_RACE ? "LAPS TO WIN" : "SCORE TO WIN"; }
static inline void mpo_variant(mp_variant_t *v, int type);
/* the score counts points, not minutes, when the chosen ball type is JUGGERNAUT (ball_type 2; mp_setting_set keeps the number, changes the unit) */
static inline int mpo_score_points(int type) {
    mp_variant_t v;
    mpo_variant(&v, type);
    return v.mode == MP_MODE_ODDBALL && v.ball_type == 2;
}
static inline const char *mpo_score_unit(int type) { return mpo_score_points(type) ? "Points" : mp_type_score_unit(type); }
static inline void mpo_score_word(int type, int idx, char *out, int cap) {
    const int n = mp_type_score_value(type, idx), mode = mpo_mode(type);
    snprintf(out, (size_t)cap, ((mode == MP_MODE_KING || mode == MP_MODE_ODDBALL) && !mpo_score_points(type)) ? "%d MIN" : "%d", n);
}

/* The rows of a page (ids), RESTORE DEFAULTS excluded; for the mode page the game type's. Returns the count. */
static inline int mpo_page_rows(int mode, int page, uint8_t *ids) {
    static const uint8_t players[] = { MP_SET_LIVES, MP_SET_HEALTH, MP_SET_SHIELDS, MP_SET_RESPAWN, MP_SET_RESPAWN_GROWTH, MP_SET_ODD_MAN_OUT, MP_SET_INVISIBLE, MP_SET_SUICIDE };
    static const uint8_t items[] = { MP_SET_INFINITE_GRENADES, MP_SET_WEAPON_SET, MP_SET_VEHICLE_SET, MP_SET_VEHICLE_RESPAWN, MP_SET_START_EQ };
    static const uint8_t indicators[] = { MP_SET_RADAR, MP_SET_RADAR_OTHERS, MP_SET_FRIENDS_ON_SCREEN };
    static const uint8_t slayer[] = { MP_SET_DEATH_BONUS, MP_SET_KILL_PENALTY, MP_SET_KILL_IN_ORDER, MPO_SCORE_MIRROR, MPO_TEAM_MIRROR };
    static const uint8_t ctf[] = { MP_SET_ASSAULT, MP_SET_SINGLE_FLAG, MP_SET_FLAG_MUST_RESET, MP_SET_FLAG_AT_HOME, MPO_SCORE_MIRROR };
    static const uint8_t king[] = { MP_SET_MOVING_HILL, MPO_SCORE_MIRROR, MPO_TEAM_MIRROR };
    static const uint8_t oddball[] = { MP_SET_BALL_TRAIT_WITH, MP_SET_BALL_TRAIT_WITHOUT, MP_SET_BALL_SPEED, MP_SET_BALL_TYPE, MP_SET_BALL_RANDOM_START, MP_SET_BALL_COUNT, MPO_SCORE_MIRROR, MPO_TEAM_MIRROR };
    static const uint8_t race[] = { MP_SET_TEAM_SCORING, MP_SET_RACE_TYPE, MPO_SCORE_MIRROR, MPO_TEAM_MIRROR };
    const uint8_t *src = 0;
    int n = 0;
    switch (page) {
    case MPO_PAGE_PLAYERS: src = players; n = (int)sizeof(players); break;
    case MPO_PAGE_ITEMS: src = items; n = (int)sizeof(items); break;
    case MPO_PAGE_INDICATORS: src = indicators; n = (int)sizeof(indicators); break;
    case MPO_PAGE_MODE:
        switch (mode) {
        case MP_MODE_KING: src = king; n = (int)sizeof(king); break;
        case MP_MODE_ODDBALL: src = oddball; n = (int)sizeof(oddball); break;
        case MP_MODE_CTF: src = ctf; n = (int)sizeof(ctf); break;
        case MP_MODE_RACE: src = race; n = (int)sizeof(race); break;
        default: src = slayer; n = (int)sizeof(slayer); break;
        }
        break;
    default: return 0;   /* DREAMCAST: menu.c's own rows */
    }
    for (int i = 0; i < n; i++) ids[i] = src[i];
    return n;
}

/* The variant the match would run with: the game type's own (mp_types.h), then every choice on it. */
static inline void mpo_variant(mp_variant_t *v, int type) {
    mp_type_variant(v, type);
    for (int f = 0; f < MP_SET_COUNT; f++) if (menu_mp_opt_store[f]) mp_setting_set(v, f, menu_mp_opt_store[f] - 1);
}

/* level.c at the match start: the choices on the variant of the type about to run */
static inline void menu_mp_opt_apply(mp_variant_t *v) {
    for (int f = 0; f < MP_SET_COUNT; f++) if (menu_mp_opt_store[f]) mp_setting_set(v, f, menu_mp_opt_store[f] - 1);
}

/* one row's choice: LEFT / RIGHT steps it (wrapping); a choice equal to the type's own is stored as the default again */
static inline int mpo_step(int type, int set, int dir) {
    mp_variant_t base, cur;
    mp_type_variant(&base, type);
    mpo_variant(&cur, type);
    const int n = mp_setting_count(&cur, set);
    if (n < 2) return 0;
    int idx = mp_setting_get(&cur, set);
    if (idx < 0) idx = 0;
    idx = (idx + dir + n) % n;
    menu_mp_opt_store[set] = mp_setting_get(&base, set) == idx ? 0 : (uint8_t)(idx + 1);
    return 1;
}

/* SET UP MATCH's VEHICLES row (F-NET-VEH-OFF): the same choice as ITEMS > VEHICLE SET. On: the choice made there or the type's own; off: NONE. Oddball's own set is none, so on is ALL. */
static inline int mpo_vehicles_on(int type) { mp_variant_t v; mpo_variant(&v, type); return v.vehicle_set != MP_VEH_SET_NONE; }
static inline void mpo_vehicles_flip(int type) {
    mp_variant_t base;
    mp_type_variant(&base, type);
    const int on = base.vehicle_set == MP_VEH_SET_NONE ? MP_VEH_SET_DEFAULT : base.vehicle_set, next = mpo_vehicles_on(type) ? MP_VEH_SET_NONE : on;
    menu_mp_opt_store[MP_SET_VEHICLE_SET] = next == base.vehicle_set ? 0 : (uint8_t)(next + 1);
}

/* the page's rows are all at their defaults (the hub's DEFAULT / CUSTOM) */
static inline int mpo_page_custom(int mode, int page) {
    uint8_t ids[MPO_MAX_ROWS];
    const int n = mpo_page_rows(mode, page, ids);
    for (int i = 0; i < n; i++) if (ids[i] < MP_SET_COUNT && menu_mp_opt_store[ids[i]]) return 1;
    return 0;
}

static inline void mpo_restore_page(int mode, int page) {
    uint8_t ids[MPO_MAX_ROWS];
    const int n = mpo_page_rows(mode, page, ids);
    for (int i = 0; i < n; i++) if (ids[i] < MP_SET_COUNT) menu_mp_opt_store[ids[i]] = 0;
}

static inline int mpo_custom_any(void) {
    for (int f = 0; f < MP_SET_COUNT; f++) if (menu_mp_opt_store[f]) return 1;
    return 0;
}

static inline void mpo_restore_all(void) { memset(menu_mp_opt_store, 0, MP_SET_COUNT); }

#endif
