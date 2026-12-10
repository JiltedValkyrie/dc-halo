/* MULTIPLAYER game types the SETUP page offers (menu GAME TYPE row; level_multiplayer's `type`): the retail variants of mp_presets.h, one per row, and the SCORE
 * row of each (mp_settings.h: the spinner values of the type's own unit). Pure and portable (no KOS), host tested by tests/mp_types_test.c.
 * Every value comes from the OpenCE builders (game/game_engine.c:6152-7028) through mp_presets.h; nothing here is a new number. */
#ifndef MP_TYPES_H
#define MP_TYPES_H

#include "mp_engine.h"
#include "mp_presets.h"
#include "mp_settings.h"
#include "mp_h2_types.h"

enum { MP_TYPE_SLAYER = 0, MP_TYPE_TEAM_SLAYER, MP_TYPE_CTF, MP_TYPE_KING, MP_TYPE_CRAZY_KING, MP_TYPE_ODDBALL, MP_TYPE_RACE, MP_TYPE_COUNT };

static const char *const mp_type_names[MP_TYPE_COUNT] = { "SLAYER", "TEAM SLAYER", "CTF", "KING", "CRAZY KING", "ODDBALL", "RACE" };
static const uint8_t mp_type_preset_id[MP_TYPE_COUNT] = { MP_PRESET_SLAYER, MP_PRESET_TEAM_SLAYER, MP_PRESET_CTF, MP_PRESET_KING, MP_PRESET_CRAZY_KING, MP_PRESET_ODDBALL, MP_PRESET_RACE };

/* THE SWITCH (Lead 11-04: art not drawn ships OFF): the GAME TYPE row offers only the types whose objects draw. A bit per MP_TYPE_*; CTF (flags), ODDBALL (ball) and RACE
 * (track flags) stay hidden until their art draws (F15.mode9); set the bit when the piece is drawn and Parity has reviewed it. 0x7F = all seven: the flag, ball and track flags draw (level.c mp_art_sync, 11-04). */
#ifndef MP_TYPE_ART_READY
#define MP_TYPE_ART_READY 0x7Fu
#endif
static inline int mp_type_offered(int type) { return type >= 0 && type < MP_TYPE_COUNT && ((MP_TYPE_ART_READY >> type) & 1u); }
/* the next offered type from `type` in direction dir (+1/-1); no offered type: Slayer */
static inline int mp_type_step(int type, int dir) {
    for (int k = 0; k < MP_TYPE_COUNT; k++) { type = (type + dir + MP_TYPE_COUNT) % MP_TYPE_COUNT; if (mp_type_offered(type)) return type; }
    return MP_TYPE_SLAYER;
}

/* F-MP-H2-MODES: a Halo 2 map offers what its netgame rows can run (mp_h2_types.h, generated from the rows) */
static inline int mp_type_on_map(int type, int map) { return map < MP_H2_FIRST_MAP || map >= MP_H2_FIRST_MAP + MP_H2_MAP_COUNT || (mp_h2_types[map - MP_H2_FIRST_MAP] >> type & 1u); }

static inline int mp_type_valid(int type) { return type >= 0 && type < MP_TYPE_COUNT; }

/* the type's retail variant (an unknown type: Slayer) */
static inline void mp_type_variant(mp_variant_t *v, int type) {
    if (!mp_type_valid(type)) type = MP_TYPE_SLAYER;
    mp_variant_preset(v, mp_type_preset_id[type]);
    /* DEPARTURE (2026-11-05, F-NET-VEH-ALL): a retail Warthog-only type stands every placed vehicle (OpenCE game_engine.c:6058 /:6094 is the Warthog set). GAME OPTIONS VEHICLE SET still picks. */
    if (v->vehicle_set == 2u) v->vehicle_set = v->vehicle_set_team[0] = v->vehicle_set_team[1] = 0u;
    /* DEPARTURE (#98, design request via Lead 2026-11-07: the enemy team spawns far): Team Slayer plays with OpenCE's Teamplay FORCE TEAM SPAWNS on (game_engine.c:3575-3617, each team
     * at its own CTF starts; OpenCE's default is off, :4255 csmemset). No menu row. A map without CTF starts for both teams keeps the normal rule (mp_force_team_spawns). */
    if (type == MP_TYPE_TEAM_SLAYER) v->force_team_spawns = 1;
}
/* the type plays in teams (the TEAM row is live) */
static inline int mp_type_teams(int type) { mp_variant_t v; mp_type_variant(&v, type); return v.teams; }
/* MP_GT_* of the starts this type uses (mp_match_load_starts) */
static inline int mp_type_start_type(int type) { mp_variant_t v; mp_type_variant(&v, type); return mp_mode_start_type(v.mode); }
/* #219: the type spawns its teams at their own CTF starts (mp_force_team_spawns' variant gates), so the load keeps those starts (mp_match_load_starts_forced) */
static inline int mp_type_force_spawns(int type) { mp_variant_t v; mp_type_variant(&v, type); return v.teams && v.mode != MP_MODE_CTF && v.force_team_spawns; }

/* SCORE row: the number of values, the value shown, the index of the retail default, and score_to_win in the engine's unit (ticks for the time types) */
static inline int mp_type_score_count(int type) { mp_variant_t v; mp_type_variant(&v, type); return mp_setting_count(&v, MP_SET_SCORE); }
static inline int mp_type_score_value(int type, int idx) { mp_variant_t v; mp_type_variant(&v, type); return (int)mp_setting_value(&v, MP_SET_SCORE, idx); }
static inline int mp_type_score_default(int type) { mp_variant_t v; mp_type_variant(&v, type); const int d = mp_setting_get(&v, MP_SET_SCORE); return d < 0 ? 0 : d; }
static inline int32_t mp_type_score_to_win(int type, int idx) {
    mp_variant_t v;
    mp_type_variant(&v, type);
    if (idx < 0 || idx >= mp_setting_count(&v, MP_SET_SCORE)) return v.score_to_win;
    mp_setting_set(&v, MP_SET_SCORE, idx);
    return v.score_to_win;
}
/* what the SCORE counts, for the note ("<unit> to win") */
static inline const char *mp_type_score_unit(int type) {
    mp_variant_t v;
    mp_type_variant(&v, type);
    switch (v.mode) {
    case MP_MODE_CTF: return "Captures";
    case MP_MODE_RACE: return "Laps";
    case MP_MODE_KING: case MP_MODE_ODDBALL: return "Minutes";
    default: return "Kills";
    }
}

#endif
