/* Where the found-skull pickups lie (GitHub #33; Halo: DCE DEPARTURE, addition: OpenCE retail has no skulls). One row a place, the final picks of the session skull table (scenario placements and
 * collision probes, none invented; Junior 2026-11-06); GENERATED from tools/assets/skull_places.json by tools/assets/gen_skull_places.py (do not edit; the map editor and tests/test_skull_places.py
 * keep the two equal). `bsp` is the index in the map's structure bsps (map.h map_bsp_name), the place only exists while that BSP is loaded. Only a skull the build ships (profile.h PRF_SKULL_SHIPPED)
 * spawns, and only while its found bit is clear. The pickup is a gameplay pickup of kind GP_PICKUP_SKULL (amount = skull + 1) with the id SKULL_PICKUP_ID: taken whole by walking into its reach, no drop
 * physics. Cost: 7 x 20 B rodata. */
#ifndef DCE_SKULL_PLACES_H
#define DCE_SKULL_PLACES_H

#include <stdint.h>

typedef struct { char map[4]; uint8_t skull, bsp, pad[2]; float pos[3]; } skull_place_t;

#define SKULL_PLACE_COUNT 7
static const skull_place_t skull_places[SKULL_PLACE_COUNT] = {
    { "b30", 0, 1, { 0, 0 }, { 15.25f, -29.25f, -11.1f } },   /* Bandanna: the end of the side duct off the shaft A control chamber (floor -11.95, ceiling -10.65; Junior's reach check) */
    { "d40", 1, 1, { 0, 0 }, { -1.58f, 0.73f, 0.08f } },   /* Grunt Birthday Party: beside the flood spawn #143 (enc2_5_flood/sacrifices) in the d40b flood pit, 1.5 wu south of it (her order; the pit is not walkable by the static collision, see source) */
    { "a10", 2, 0, { 0, 0 }, { -62.57f, 3.15f, 1.4f } },   /* Spoils (was Iron): cryo deck, back of the room (placed by her 2026-11-06) */
    { "a30", 3, 0, { 0, 0 }, { 56.29f, -45.22f, 58.45f } },   /* Mythic: on top of the large boulder toward the waterfall (placed by her 2026-11-06, moved by her 2026-11-10) */
    { "a30", 4, 0, { 0, 0 }, { -20.0f, -30.0f, 59.6f } },   /* Boom: the hill above the underground entrance (placed by her 2026-11-06) */
    { "b30", 5, 0, { 0, 0 }, { -34.3f, 44.5f, 6.65f } },   /* Famine: the corner of the three shrubs on the Pelican hill (placed by her 2026-11-06) */
    { "c40", 6, 2, { 0, 0 }, { 326.7f, -668.7f, 71.6f } },   /* Pinata: flat spot in c40_c (the start BSP), 57 wu from the start by walk-flood (floor 71.23; Junior) */
};

#define SKULL_PICKUP_ID(skull) (0x53000000u | (uint32_t)(skull))   /* the pickup_save id: the high byte 'S' keeps it clear of the placements' hashes and the drops' counters */
#define SKULL_SPAWN_REACH 3.5f   /* wu from the player (3D): the pickup is in the pool inside it (residency keeps pickups within 4 wu) */
#define SKULL_SEE_REACH 45.0f    /* wu: the marker is drawn inside it */

#endif
