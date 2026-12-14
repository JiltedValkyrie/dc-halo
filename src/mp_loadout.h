/* MULTIPLAYER spawn loadout (F15, b3 note 15: "cannot switch back to the assault rifle after the pistol"). MP ELF only (level.c mp_level_human_loadout).
 * OpenCE players.c:1363 player_spawn gives the variant's starting equipment (game_variant_options_default, game/game_engine.c:4264-4265: primary the assault rifle,
 * secondary the pistol) as two new weapon objects in the unit's inventory (MAXIMUM_WEAPONS_PER_UNIT 2), the primary in hand; units.c:7732 unit_inventory_next_weapon
 * (unit_weapon_next_index) then cycles the carried ones, so the next-weapon press walks primary -> secondary -> primary. A new weapon's magazine
 * (items/weapons.c:870-871 weapon_new): loaded = MIN(rounds total initial, rounds loaded maximum), the rest of the initial rounds in reserve.
 * The bug: the loadout set weapon.kind to the rifle after weapon_init, which owns only the pistol (weapon.c), so the rifle's slot was never owned: the first press
 * readied the pistol, and weapon_select refused the rifle from then on (its reserve top-up was refused too: weapon_ammo_room needs an owned slot).
 * Here both are claimed through weapon.c's own inventory calls (weapon_give_raw, weapon_select). */
#ifndef DCE_MP_LOADOUT_H
#define DCE_MP_LOADOUT_H

#include <string.h>
#include "weapon.h"
#include "mp_engine.h"   /* mp_player_mask_t, MP_MAX_PLAYERS */

/* #530: the spawn loadout of each Halo 2 arena, the one table: the human, the bots and a remote player spawn with these two kinds (the secondary MP_START_NONE: one gun, as Halo 2's
 * own map default gives, decoded from the retail function 0x19ef40 in the Halo 2 notes, h2_mp_loadout.md), and the arena keeps their first person models and sounds (level.c
 * mp_sound_kinds_skipped, load_viewmodel; tools/assets/sfx_areas.py reads this table for the plan). A map not in the table, every Halo CE map, spawns with the assault rifle and
 * the pistol. One row a line: arena id, primary, secondary (WPN_* names or MP_START_NONE only),
 * grenades. */
#define MP_START_NONE 0xFFu

/* The grenades a player spawns with, from the map's weapon rule (scnr +0x128, row flags at +0x00:
 * bit 0 none, bit 1 plasma instead of frag). A Halo CE map gives frags. */
enum {
    MP_GRENADES_FRAG,
    MP_GRENADES_PLASMA,
    MP_GRENADES_NONE,
};

typedef struct {
    const char *arena;
    uint8_t primary;
    uint8_t secondary;
    uint8_t grenades;
} mp_kit_t;
#if WPN_H2_FULL   /* the Halo 2 kinds exist in the multiplayer ELF only */
static const mp_kit_t mp_kit_table[] = {
    { "midship", WPN_H2_PLASMA_RIFLE, MP_START_NONE, MP_GRENADES_PLASMA },
    { "lockout", WPN_H2_SMG, MP_START_NONE, MP_GRENADES_FRAG },
    { "cyclotron", WPN_H2_SMG, MP_START_NONE, MP_GRENADES_FRAG },
    { "foundation", WPN_H2_SMG, MP_START_NONE, MP_GRENADES_FRAG },
    { "colossus", WPN_H2_SMG, MP_START_NONE, MP_GRENADES_FRAG },
    { "ascension", WPN_H2_SMG, MP_START_NONE, MP_GRENADES_FRAG },
    { "zanzibar", WPN_H2_SMG, MP_START_NONE, MP_GRENADES_FRAG },
    { "burial_mounds", WPN_H2_SMG, MP_START_NONE, MP_GRENADES_FRAG },
    /* #589 the Map Pack maps: each map's own starting-weapon rule names the SMG (read from the maps 2026-12-11), the Halo 2 map default */
    { "dune", WPN_H2_SMG, MP_START_NONE, MP_GRENADES_FRAG },
    { "warlock", WPN_H2_SMG, MP_START_NONE, MP_GRENADES_FRAG },
    { "deltatap", WPN_H2_SMG, MP_START_NONE, MP_GRENADES_FRAG },
    { "gemini", WPN_H2_SMG, MP_START_NONE, MP_GRENADES_PLASMA },
    { "elongation", WPN_H2_SMG, MP_START_NONE, MP_GRENADES_FRAG },
    { "containment", WPN_H2_SMG, MP_START_NONE, MP_GRENADES_FRAG },
    { "triplicate", WPN_H2_SMG, MP_START_NONE, MP_GRENADES_FRAG },
    { "turf", WPN_H2_SMG, MP_START_NONE, MP_GRENADES_FRAG },
    { "backwash", WPN_H2_SMG, MP_START_NONE, MP_GRENADES_NONE },
    /* Each map's own starting-weapon rule, read from the maps: Waterworks the plasma rifle,
     * the others the SMG. */
    { "coagulation", WPN_H2_SMG, MP_START_NONE, MP_GRENADES_FRAG },
    { "headlong", WPN_H2_SMG, MP_START_NONE, MP_GRENADES_FRAG },
    { "waterworks", WPN_H2_PLASMA_RIFLE, MP_START_NONE, MP_GRENADES_FRAG },
    { "h2_beavercreek", WPN_H2_SMG, MP_START_NONE, MP_GRENADES_FRAG },
};
#endif

/* The loadout of arena `id` (the map id, NULL or an unknown one: the Halo CE kit). A Halo 2 kind needs the Halo 2 kinds compiled in; without them the Halo CE kit stands. */
static inline mp_kit_t mp_kit_of(const char *id) {
#if WPN_H2_FULL
    for (unsigned i = 0; id && i < sizeof mp_kit_table / sizeof *mp_kit_table; i++)
        if (!strcmp(mp_kit_table[i].arena, id)) return mp_kit_table[i];
#else
    (void)id;
#endif
    const mp_kit_t kit = { NULL, WPN_RIFLE, WPN_PISTOL, MP_GRENADES_FRAG };
    return kit;
}

/* The spawn grenades of a kit: `count` of the kit's kind (the player-count cap,
 * mp_spawn_grenade_max), none of the other. */
static inline void mp_kit_grenades(const mp_kit_t *kit, int count, uint8_t *frags,
                                   uint8_t *plasmas) {
    const uint8_t n = (uint8_t)count;
    *frags = kit->grenades == MP_GRENADES_FRAG ? n : 0u;
    *plasmas = kit->grenades == MP_GRENADES_PLASMA ? n : 0u;
}

/* How many guns the loadout gives: two, one when the secondary is none or the primary again. */
static inline unsigned mp_kit_count(const mp_kit_t *s) { return s->secondary < WPN_TYPES && s->secondary != s->primary ? 2u : 1u; }

/* weapons.c:870-871: a new weapon's loaded and reserve rounds */
static inline void mp_loadout_rounds(unsigned kind, unsigned *loaded, unsigned *reserve) {
    const wpn_def_t *d = weapon_def(kind);
    const int initial = d->rounds_total_initial > 0 ? d->rounds_total_initial : 0, cap = d->rounds_loaded_maximum > 0 ? d->rounds_loaded_maximum : 0;
    *loaded = (unsigned)(initial < cap ? initial : cap);
    *reserve = (unsigned)initial - *loaded;
}

/* w: the human's weapon state. Returns the number of weapons carried (2 when the map's data has both kinds; secondary MP_START_NONE or past the kinds: the primary alone). */
static inline unsigned mp_loadout_give(weapon_t *w, unsigned primary, unsigned secondary) {
    unsigned loaded, reserve;
    weapon_init(w);   /* weapon.c: the pistol owned and in hand */
    if (primary == WPN_PISTOL || secondary == WPN_PISTOL) {   /* weapon_init's pistol is the carried one: its rounds as a new weapon's */
        mp_loadout_rounds(WPN_PISTOL, &loaded, &reserve);
        w->mag = (int)loaded; w->reserve = (int)reserve;
    } else {
        w->slots[WPN_PISTOL].owned = 0;   /* neither is the pistol: weapon_init's is not carried (its slot free for the two below) */
    }
    const unsigned give[2] = { primary, secondary };
    for (int i = 0; i < 2; i++) {
        if (give[i] >= WPN_TYPES || give[i] == WPN_PISTOL || (i == 1 && give[1] == give[0])) continue;   /* no secondary: one gun */
        mp_loadout_rounds(give[i], &loaded, &reserve);
        weapon_give_raw(w, give[i], loaded, reserve);
    }
    if (weapon_has(w, primary) && w->kind != primary) {
        weapon_select(w, primary);
        w->cooldown = 0.0f;   /* spawned ready (weapon_select starts the ready animation's wait) */
    }
    return weapon_count(w);
}

/* The female Spartan (2026-11-03; DEPARTURE: CE has one cyborg body, docs/archive/multiplayer/MP_SPARTAN_COLOURS.md): Cortana's mesh
 * (assets_build/<map>/spartan_f.bin, tools/assets/mp_spartan_f.py) on the cyborg's own 19 nodes, skin and clips; the gender picks the mesh and the death voice only.
 * MP_FEMALE_PERSONAS: a bit per persona row (Zealot, Ultra, Ranger, Bravo, Echo, Kilo, Tango, Foxtrot, Major, Yankee, Delta, Razorwind, Hog, Grunt; their names in mp_hud_bot_names).
 * The human (F-MP-HUMAN-GENDER, 2026-11-03): main.c passes the OUTPOST profile's gender once the profile is finished (OPS_F_CREATED), else male; first person never draws
 * the body, so today the human's gender is its death voice only (mp_player_female(0)); the mesh loads only for a female body another player draws (level.c mp_female_load). Part B (F-NET-SEX, 2026-11-05): the roster's colour byte
 * carries each human's SEX (net_roster.h net_roster_female_mask), so every console draws and voices each human by their own choice. */
#define MP_FEMALE_PERSONAS ((1u << 4) | (1u << 5) | (1u << 6) | (1u << 9) | (1u << 10))   /* Echo, Kilo, Tango (Scholar's pick, Lead 11-03: Zealot / Ultra / Ranger are
                                                                                          * Sangheili ranks, Bravo male); #169 S0: Yankee, Delta (Scholar 2026-11-09) */

/* The match's female mask, bit p for player p (0 the human, bot b is player b + 1), from each bot's persona row (MP_PERSONA_NONE or past the table: male). */
static inline mp_player_mask_t mp_loadout_female_mask(int human_female, const uint8_t *persona, int bots) {
    unsigned mask = human_female ? 1u : 0u;
    for (int b = 0; b < bots && b < MP_MAX_PLAYERS - 1; b++)
        if (persona[b] < 16u && ((MP_FEMALE_PERSONAS >> persona[b]) & 1u)) mask |= 1u << (b + 1);
    return (mp_player_mask_t)mask;
}

#endif
