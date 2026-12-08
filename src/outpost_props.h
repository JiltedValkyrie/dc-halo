#ifndef OUTPOST_PROPS_H
#define OUTPOST_PROPS_H

#include <stdint.h>
#include <string.h>

/* OUTPOST arena prop profiles (70, docs/archive/outpost/OUTPOST.md 3.4; Halo: DCE DEPARTURE, FIREFIGHT only, not OpenCE: OpenCE has no Firefight).
 * The six new arenas use the existing prop path (firefight.h ff_props_place: the host's scenery kinds, the cover posts, the cell scatter); a profile only changes the MIX of one arena:
 * how many cells hold a scatter prop, how many cover posts, and how often each CLASS of kind is picked. No new asset, no new model, no RAM: a class is read from the model's name at load.
 * A profile is found by the arena's name (ff_arena_t.name), so the order of the ff_arenas rows (77) does not matter; a name with no profile (PURGATORY, TERMINUS, the BSP names) is NULL = unchanged. */

enum { OPC_CRATE, OPC_WALL, OPC_PILLAR, OPC_ROCK, OPC_NATURE, OPC_TECH, OPC_N };

typedef struct {
    const char *arena;
    uint8_t share;          /* of 256: the cells that hold a scatter prop (firefight.h FF_SCATTER_SHARE is 80) */
    uint8_t posts;          /* cover posts, at most FF_COVER_POSTS (8) */
    uint8_t mult[OPC_N];    /* x/16 of a kind's weight by class; 16 = as the host table, 0 = never picked */
    float prop_tint;        /* x the prop colours: the arena row's prop_tint (77) should read the same number; 1 = as PURGATORY's */
} outpost_prop_profile_t;

/* One row per new arena. Numbers are the plan's knobs (3.4 table): LANDFALL "few crates", SALT PAN "6 props, long sight lines", KESTREL YARD "dense walls and crates, short lanes",
 * VARGA RING "pillars ring, narrow lanes", LOW CAIRN "rocks", DEAD LIGHT "night tint". */
static const outpost_prop_profile_t outpost_prop_profiles[] = {
    /*                 share posts   CRATE WALL PILLAR ROCK NATURE TECH   tint */
    { "LANDFALL",       56,   4,  { 28,   8,   8,    8,   10,    4 },  1.00f },
    { "SALT PAN",       12,   2,  { 12,   8,   8,   24,   16,   16 },  1.00f },   /* 14 until SH4ZAM 60eda9e: its atan2f places a few more props, 12 keeps SALT PAN under half the FIREFIGHT mix (13 does not) */
    { "KESTREL YARD",  150,  10,  { 32,  40,   8,    0,    0,    6 },  0.90f },
    { "VARGA RING",    100,   8,  {  8,   8,  48,    8,    4,   16 },  0.80f },
    { "LOW CAIRN",      96,   6,  {  6,   0,   4,   44,   16,    0 },  1.00f },
    { "DEAD LIGHT",     84,   6,  { 14,  14,  14,   14,   12,   12 },  0.35f },
};
#define OUTPOST_PROP_PROFILES ((unsigned)(sizeof(outpost_prop_profiles) / sizeof(outpost_prop_profiles[0])))

/* The profile of an arena by its name, or NULL (unchanged FIREFIGHT mix). */
static inline const outpost_prop_profile_t *outpost_props_profile(const char *arena) {
    if (!arena) return NULL;
    for (unsigned i = 0; i < OUTPOST_PROP_PROFILES; i++) if (!strcmp(outpost_prop_profiles[i].arena, arena)) return &outpost_prop_profiles[i];
    return NULL;
}

/* The class of a host model by its tag name (level.c firefight_load_prop_models): the part of the path that says what it is. */
static inline int outpost_prop_has(const char *s, const char *needle) { return strstr(s, needle) != NULL; }
static inline uint8_t outpost_prop_class(const char *model) {
    if (!model) return OPC_CRATE;
    if (outpost_prop_has(model, "boulder") || outpost_prop_has(model, "rock")) return OPC_ROCK;
    if (outpost_prop_has(model, "stump") || outpost_prop_has(model, "trunk") || outpost_prop_has(model, "tree") || outpost_prop_has(model, "bush")) return OPC_NATURE;
    if (outpost_prop_has(model, "barricade") || outpost_prop_has(model, "metal_wide") || outpost_prop_has(model, "gun rack")) return OPC_WALL;
    if (outpost_prop_has(model, "metal_tall") || outpost_prop_has(model, "oxy tank") || outpost_prop_has(model, "metal_small")) return OPC_PILLAR;
    if (outpost_prop_has(model, "computer") || outpost_prop_has(model, "generator") || outpost_prop_has(model, "uplink")) return OPC_TECH;
    return OPC_CRATE;   /* c_storage and anything unknown */
}

/* A kind's weight under a profile (NULL: the host's own). The result is at least 0; the caller treats an all-zero sum as "profile does not fit this host" and falls back to the host's weights. */
static inline unsigned outpost_prop_weight(const outpost_prop_profile_t *p, unsigned weight, unsigned cls) {
    if (!p || cls >= OPC_N) return weight;
    return (weight * (unsigned)p->mult[cls] + 8u) >> 4;
}

#endif
