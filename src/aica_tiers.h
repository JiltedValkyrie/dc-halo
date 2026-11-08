#ifndef AICA_TIERS_H
#define AICA_TIERS_H
/* The per-map exceptions to the gameplay sound load order (docs/archive/audio/AUDIO_TIERS.md: beds, variety, details, allies, chatter; level.c load_level).
 * Pure, host-tested (tests/test_aica_tiers.py). */
#include <string.h>

/* #45 (Lead ruling 2026-11-07, docs/EXECUTIVEACTIONS.md; b3 PARITYTEST d40a: variety 264 KB, chatter 0 KB): the units' chatter loads before the variety on d40 only.
 * `bsp` is the BSP name load_level has (d40a .. d40h, d40_terrain, d40_space), as the details_first rule reads it. */
/* #93 (b21 her c10_interiora: v_aussie 34, v_mendoza 57, v_grunt_c 51, v_jackal_c 19, v_flood_c 3 KB NOT loaded, variety 176 KB took the room): c10 too (Lead 11-07: the allies keep their place on c10). */
/* #111 (b6 PARITYTEST d20_muster: variety 224 KB whole, chatter 74 KB after it, carrier_boom 15,349 B NOT loaded with 3,214 B free; the variety never met its reserve, so a larger Flood slack
 * changed nothing): d20 too. The chatter loads first, the variety leaves the Flood bytes free and gives about 16 KB. */
static inline int map_tier_chatter_first(const char *bsp) { return bsp && (!strncmp(bsp, "d40", 3) || !strncmp(bsp, "c10", 3) || !strncmp(bsp, "d20", 3)); }

/* #53 (Lead ruling 2026-11-07; F137 T4a never fit on a30_a: the details' ambd0 37 KB took the room, 38 KB free for 78 KB of allies): the human allies' voices (T4a) load
 * before the ambient details on the BSP a30_a only (story voices over flavour); the beds stay first and the variety keeps its place. a30_b and every other map: unchanged. */
/* #93 #94 (Lead 11-07: the living marines on c10_exteriora speak, Bisenti 40 + Fitzgerald 33 KB): that BSP too, exact name; the c10 interiors keep the default order. */
static inline int map_tier_allies_first(const char *bsp) { return bsp && (!strcmp(bsp, "a30_a") || !strcmp(bsp, "c10_exteriora")); }

#endif
