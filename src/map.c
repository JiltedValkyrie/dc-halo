#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <sys/stat.h>
#include "map.h"
#include "dce_mem.h"
#include "discio_route.h"   /* last: this file's fopen / fread read the disc through discio (docs/archive/campaign/DISC_LOAD_PLAN.md D1) */

#ifndef SERIAL_VERBOSE
#define SERIAL_VERBOSE 0
#endif
#define A10_SECTIONS (6 + SERIAL_VERBOSE)   /* campaign.c SECTION_ROWS: BEGINNING .. FINAL, + HATCH on a PARITYTEST image (#121); a30 offers its beginning only (campaign_section_count) */

static const map_info_t maps[MAP_COUNT] = {
    { "a10", "THE PILLAR OF AUTUMN", 1, 0, 9,
      { "a10a", "a10b", "a10c", "a10d", "a10e", "a10f", "a10g", "a10_space", "x10hangar" } },
    { "a30", "HALO", 1, 0, 2, { "a30_a", "a30_b" } },   /* vehicles spec P-A4: scripts, AI and checkpoints; no vehicles or cutscenes yet */
    { "a50", "THE TRUTH AND RECONCILIATION", 1, 0, 4, { "a50_exterior", "a50_muster", "a50_hangar", "a50_control" } },
    { "b30", "THE SILENT CARTOGRAPHER", 1, 0, 2, { "b30a", "b30b" } },
    { "b40", "ASSAULT ON THE CONTROL ROOM", 1, 0, 13,   /* work item L1: a compiled campaign (bring-up) */
      { "b40_a", "b40_b", "b40_c", "b40_a1", "b40_a2", "b40_a3", "b40_b1", "b40_b2", "b40_b3", "b40_b4", "b40_b5", "b40_c1", "b40_c2" } },
    { "c10", "343 GUILTY SPARK", 2, 0, 6,   /* disc 2 bring-up: a compiled campaign (campaign_maps/c10.py) */
      { "c10_exteriora", "c10_interiora", "c10_interiorb", "c10_interiorc", "c10_interiord", "c10_exteriorb" } },
    { "c20", "THE LIBRARY", 2, 0, 4, { "c20_1", "c20_2", "c20_3", "c20_4" } },   /* disc 2 bring-up: a compiled campaign (campaign_maps/c20.py) */
    { "c40", "TWO BETRAYALS", 2, 0, 13,   /* disc 2 bring-up: a compiled campaign (campaign_maps/c40.py) */
      { "c40_a", "c40_b", "c40_c", "c40_a1", "c40_a2", "c40_a3", "c40_b1", "c40_b2", "c40_b3", "c40_b4", "c40_b5", "c40_c1", "c40_c2" } },
    { "d20", "KEYES", 2, 0, 5, { "d20_start", "d20_exterior", "d20_muster", "d20_hangar", "d20_control" } },   /* disc 2 bring-up: a compiled campaign (campaign_maps/d20.py) */
    { "d40", "THE MAW", 2, 0, 10,   /* disc 2 bring-up: a compiled campaign (campaign_maps/d40.py); d40_space (BSP 9) has no surfaces: the set of x70's space shots, its sky only (convert_bsp.py convert_set) */
      { "d40a", "d40b", "d40c", "d40d", "d40e", "d40f", "d40g", "d40h", "d40_terrain", "d40_space" } },
};

#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER   /* the MP ELF's -D; the campaign never includes map_mp.h (its default lives in gameplay.h) */
#define MAP_MP 1
#include "map_mp.h"
/* The match maps (map_mp.h MAP_MP_FIRST): disc 3, one BSP each, in tools/assets/mp_maps.py order (MP_MAPS, then MP_H2_HOSTED). Row i of the CE maps is the
 * Xbox map list index i and its title that list's name (OpenCE port/assets/menus/ce/strings.xml main_menu/mp_map_list :247-259; the scenario name -> index
 * map: interface/ui_widget_game_data_input_functions.c:2431-2493). Rows 13-15: the Halo 2 maps (DEPARTURE, F15.n). */
static const map_mp_t mp_maps[MAP_MP_COUNT] = {
    { { "beavercreek", "BATTLE CREEK", 3, 0, 1, { "beavercreek" } }, "beavercreek", "mpgame.bin", "mpnav.bin", NULL, NULL },
    { { "sidewinder", "SIDEWINDER", 3, 0, 1, { "sidewinder" } }, "sidewinder", "mpgame.bin", "mpnav.bin", NULL, NULL },
    { { "damnation", "DAMNATION", 3, 0, 1, { "damnation" } }, "damnation", "mpgame.bin", "mpnav.bin", NULL, NULL },
    { { "ratrace", "RAT RACE", 3, 0, 1, { "ratrace" } }, "ratrace", "mpgame.bin", "mpnav.bin", NULL, NULL },
    { { "prisoner", "PRISONER", 3, 0, 1, { "prisoner" } }, "prisoner", "mpgame.bin", "mpnav.bin", NULL, NULL },
    { { "hangemhigh", "HANG 'EM HIGH", 3, 0, 1, { "hangemhigh" } }, "hangemhigh", "mpgame.bin", "mpnav.bin", NULL, NULL },
    { { "chillout", "CHILL OUT", 3, 0, 1, { "chillout" } }, "chillout", "mpgame.bin", "mpnav.bin", NULL, NULL },
    { { "carousel", "DERELICT", 3, 0, 1, { "carousel" } }, "carousel", "mpgame.bin", "mpnav.bin", NULL, NULL },
    { { "boardingaction", "BOARDING ACTION", 3, 0, 1, { "boardingaction" } }, "boardingaction", "mpgame.bin", "mpnav.bin", NULL, NULL },
    { { "bloodgulch", "BLOOD GULCH", 3, 0, 1, { "bloodgulch" } }, "bloodgulch", "mpgame.bin", "mpnav.bin", NULL, NULL },
    { { "wizard", "WIZARD", 3, 0, 1, { "wizard" } }, "wizard", "mpgame.bin", "mpnav.bin", NULL, NULL },
    { { "putput", "CHIRON TL34", 3, 0, 1, { "putput" } }, "putput", "mpgame.bin", "mpnav.bin", NULL, NULL },
    { { "longest", "LONGEST", 3, 0, 1, { "longest" } }, "longest", "mpgame.bin", "mpnav.bin", NULL, NULL },
    { { "midship", "MIDSHIP", 3, 0, 1, { "midship" } }, "hangemhigh", "mpgame_midship.bin", "mpnav_midship.bin", NULL, NULL },   /* Halo 2 arena in the host's bsp/ (stage_h2_arena.py) */
    { { "lockout", "LOCKOUT", 3, 0, 1, { "lockout" } }, "hangemhigh", "mpgame_lockout.bin", "mpnav_lockout.bin", NULL, NULL },
    { { "cyclotron", "IVORY TOWER", 3, 0, 1, { "cyclotron" } }, "hangemhigh", "mpgame_cyclotron.bin", "mpnav_cyclotron.bin", NULL, NULL },
    { { "zanzibar", "ZANZIBAR", 3, 0, 1, { "zanzibar" } }, "bloodgulch", "mpgame_zanzibar.bin", "mpnav_zanzibar.bin", "vehicles_zanzibar.bin", NULL },   /* Halo 2 arena hosted in bloodgulch (vehicles.bin, vehicle audio) */
    /* Halo 2 arena in the host's bsp/, with its own vehicle and weapon files */
    { { "foundation", "FOUNDATION", 3, 0, 1, { "foundation" } }, "hangemhigh",
      "mpgame_foundation.bin", "mpnav_foundation.bin", "vehicles_foundation.bin", "foundation" },
    { { "colossus", "COLOSSUS", 3, 0, 1, { "colossus" } }, "hangemhigh", "mpgame_colossus.bin", "mpnav_colossus.bin", NULL, NULL },
    /* hosted in bloodgulch (vehicles.bin, vehicle audio), with its own vehicle and weapon files */
    { { "burial_mounds", "BURIAL MOUNDS", 3, 0, 1, { "burial_mounds" } }, "bloodgulch",
      "mpgame_burial_mounds.bin", "mpnav_burial_mounds.bin", "vehicles_burial_mounds.bin",
      "burial_mounds" },
    { { "ascension", "ASCENSION", 3, 0, 1, { "ascension" } }, "hangemhigh", "mpgame_ascension.bin", "mpnav_ascension.bin", NULL, NULL },   /* #541: Halo 2 arena in the host's bsp/ */
    /* #589: the Map Pack maps (mp_maps.py MP_H2_PACK order), fixed rows whether or not this disc carries them (a row number names the same map on every console) */
    { { "dune", "RELIC", 3, 0, 1, { "dune" } }, "bloodgulch",
      "mpgame_dune.bin", "mpnav_dune.bin", "vehicles_dune.bin", "dune" },
    { { "warlock", "WARLOCK", 3, 0, 1, { "warlock" } }, "hangemhigh", "mpgame_warlock.bin", "mpnav_warlock.bin", NULL, NULL },
    { { "deltatap", "SANCTUARY", 3, 0, 1, { "deltatap" } }, "hangemhigh",
      "mpgame_deltatap.bin", "mpnav_deltatap.bin", "vehicles_deltatap.bin", "deltatap" },
    { { "gemini", "GEMINI", 3, 0, 1, { "gemini" } }, "hangemhigh", "mpgame_gemini.bin", "mpnav_gemini.bin", NULL, NULL },
    { { "elongation", "ELONGATION", 3, 0, 1, { "elongation" } }, "hangemhigh", "mpgame_elongation.bin", "mpnav_elongation.bin", NULL, NULL },
    { { "containment", "CONTAINMENT", 3, 0, 1, { "containment" } }, "bloodgulch", "mpgame_containment.bin", "mpnav_containment.bin", "vehicles_containment.bin", "containment" },   /* the Banshee: its own weapons and hulls (export_vehicles_h2.py) */
    { { "triplicate", "TERMINAL", 3, 0, 1, { "triplicate" } }, "bloodgulch", "mpgame_triplicate.bin", "mpnav_triplicate.bin", "vehicles_triplicate.bin", "triplicate" },
    { { "turf", "TURF", 3, 0, 1, { "turf" } }, "bloodgulch", "mpgame_turf.bin", "mpnav_turf.bin", "vehicles_turf.bin", NULL },
    { { "backwash", "BACKWASH", 3, 0, 1, { "backwash" } }, "hangemhigh", "mpgame_backwash.bin", "mpnav_backwash.bin", NULL, NULL },
    /* Four more retail Halo 2 maps (mp_maps.py MP_H2_RETAIL2), always on the disc; offline
     * only, as rows 16-20. Beaver Creek is h2_beavercreek: row 0 is the Halo CE map. */
    { { "coagulation", "COAGULATION", 3, 0, 1, { "coagulation" } }, "bloodgulch", "mpgame_coagulation.bin", "mpnav_coagulation.bin", "vehicles_coagulation.bin", "coagulation" },
    { { "headlong", "HEADLONG", 3, 0, 1, { "headlong" } }, "bloodgulch", "mpgame_headlong.bin", "mpnav_headlong.bin", "vehicles_headlong.bin", "headlong" },
    { { "waterworks", "WATERWORKS", 3, 0, 1, { "waterworks" } }, "bloodgulch", "mpgame_waterworks.bin", "mpnav_waterworks.bin", "vehicles_waterworks.bin", "waterworks" },
    { { "h2_beavercreek", "BEAVER CREEK", 3, 0, 1, { "h2_beavercreek" } }, "hangemhigh", "mpgame_h2_beavercreek.bin", "mpnav_h2_beavercreek.bin", NULL, NULL },
    /* Optional Halo CE Retail PC exclusive maps (mp_maps.py MP_PC_MAPS), fixed rows 34-39 so vanilla row indices 0-33 stay byte-identical. */
    { { "dangercanyon", "DANGER CANYON", 3, 0, 1, { "dangercanyon" } }, "dangercanyon", "mpgame.bin", "mpnav.bin", NULL, NULL },
    { { "deathisland", "DEATH ISLAND", 3, 0, 1, { "deathisland" } }, "deathisland", "mpgame.bin", "mpnav.bin", NULL, NULL },
    { { "gephyrophobia", "GEPHYROPHOBIA", 3, 0, 1, { "gephyrophobia" } }, "gephyrophobia", "mpgame.bin", "mpnav.bin", NULL, NULL },
    { { "icefields", "ICE FIELDS", 3, 0, 1, { "icefields" } }, "icefields", "mpgame.bin", "mpnav.bin", NULL, NULL },
    { { "infinity", "INFINITY", 3, 0, 1, { "infinity" } }, "infinity", "mpgame.bin", "mpnav.bin", NULL, NULL },
    { { "timberland", "TIMBERLAND", 3, 0, 1, { "timberland" } }, "timberland", "mpgame.bin", "mpnav.bin", NULL, NULL },
};
_Static_assert(MAP_MP_PACK_COUNT == 9 && MAP_MP_RETAIL_COUNT == 21 && MAP_MP_PC_COUNT == 6
               && MAP_MP_PC_FIRST == MAP_MP_RETAIL_COUNT + MAP_MP_PACK_COUNT + 4
               && MAP_MP_COUNT == MAP_MP_PC_FIRST + MAP_MP_PC_COUNT,
               "mp_data.h MP_DATA_PACK_* and menu.h MENU_MP_PACK_* name the Map Pack and PC rows");
static uint32_t mp_pack_mask;   /* bit i - MAP_MP_RETAIL_COUNT: that Map Pack row's netgame file is on the disc (map_mp_scan) */
static uint32_t mp_pc_mask;     /* bit i - MAP_MP_PC_FIRST: that Halo PC exclusive row's netgame file is on the disc (map_mp_scan) */
int map_mp_installed(int i) {
    if (i < 0 || i >= MAP_MP_COUNT)
        return 0;
    if (i >= MAP_MP_PC_FIRST)
        return (mp_pc_mask >> (i - MAP_MP_PC_FIRST)) & 1u;
    if (i < MAP_MP_RETAIL_COUNT || i >= MAP_MP_RETAIL_COUNT + MAP_MP_PACK_COUNT)
        return 1;   /* a retail row */
    return (mp_pack_mask >> (i - MAP_MP_RETAIL_COUNT)) & 1u;
}
void map_mp_scan(void) {
    uint32_t mask = 0, pc_mask = 0;
    for (int i = MAP_MP_RETAIL_COUNT; i < MAP_MP_RETAIL_COUNT + MAP_MP_PACK_COUNT; i++) {
        char path[48];
        struct stat st;
        snprintf(path, sizeof(path), "/cd/%s/%s", mp_maps[i].folder, mp_maps[i].netgame);
        if (stat(path, &st) == 0) mask |= 1u << (i - MAP_MP_RETAIL_COUNT);
    }
    for (int i = MAP_MP_PC_FIRST; i < MAP_MP_PC_FIRST + MAP_MP_PC_COUNT; i++) {
        char path[48];
        struct stat st;
        snprintf(path, sizeof(path), "/cd/%s/%s", mp_maps[i].folder, mp_maps[i].netgame);
        if (stat(path, &st) == 0) pc_mask |= 1u << (i - MAP_MP_PC_FIRST);
    }
    if (mask != mp_pack_mask)   /* once per change */
        printf("MAP PACK: %d of %d Map Pack maps on this disc (mask 0x%03X)\n",
               __builtin_popcount(mask), MAP_MP_PACK_COUNT, (unsigned)mask);
    if (pc_mask != mp_pc_mask)
        printf("HALO PC: %d of %d PC exclusive maps on this disc (mask 0x%02X)\n",
               __builtin_popcount(pc_mask), MAP_MP_PC_COUNT, (unsigned)pc_mask);
    mp_pack_mask = mask;
    mp_pc_mask = pc_mask;
}
#define MAP_ROOT_BYTES 24   /* "/cd/boardingaction" + NUL = 19 (the campaign ELF: 16, unchanged) */
_Static_assert(sizeof("/cd/boardingaction") <= MAP_ROOT_BYTES, "map.c root holds every MP folder");
const map_mp_t *map_mp(unsigned map) { return map >= MAP_MP_FIRST && map < MAP_ALL_COUNT ? &mp_maps[map - MAP_MP_FIRST] : NULL; }
#define MAP_IDS MAP_ALL_COUNT
#define MAP_ROW(m) map_info(m)   /* a campaign row or a match row */
#else
#define MAP_MP 0
#define MAP_IDS MAP_COUNT
#define MAP_ROW(m) (&maps[m])
#define MAP_ROOT_BYTES 16
#endif

static unsigned current = MAP_A10;
static map_data_t data;
static char root[MAP_ROOT_BYTES] = "/cd/a10";

#if MAP_MP
const map_info_t *map_info(unsigned map) { return map < MAP_COUNT ? &maps[map] : map < MAP_ALL_COUNT ? &mp_maps[map - MAP_MP_FIRST].info : NULL; }
#else
const map_info_t *map_info(unsigned map) { return map < MAP_COUNT ? &maps[map] : NULL; }
#endif
unsigned map_current(void) { return current; }
const char *map_root(void) { return root; }

int map_select(unsigned map) { return map_select_folder(map, NULL); }

int map_select_folder(unsigned map, const char *folder) {
    if (map >= MAP_IDS) map = MAP_A10;
    char want[sizeof(root)];
#if MAP_MP
    if (!(folder && folder[0]) && map >= MAP_MP_FIRST) folder = mp_maps[map - MAP_MP_FIRST].folder;   /* Midship: hangemhigh's folder */
#endif
    snprintf(want, sizeof(want), "/cd/%s", folder && folder[0] ? folder : MAP_ROW(map)->id);
    if (map == current && !strcmp(want, root)) return 0;
    current = map;
    dce_memcpy(root, want, sizeof(root));
    dce_memset(&data, 0, sizeof(data));
    return 1;
}

const map_data_t *map_data(void) { return &data; }

int map_data_parse(map_data_t *out, const void *blob, size_t size) {
    const uint8_t *b = blob;
    uint16_t version, flags;
    dce_memset(out, 0, sizeof(*out));
    if (!b || size < 8 || memcmp(b, "DCMI", 4)) return -1;
    dce_memcpy(&version, b + 4, 2); dce_memcpy(&flags, b + 6, 2);
    if (!((version == 2 && size == MAP_DATA_SIZE_V2) || (version == 3 && size == MAP_DATA_SIZE))) return -1;
    const size_t stride = version == 2 ? 20 : 52;
    dce_memcpy(&out->primary, b + 8, 4); dce_memcpy(&out->primary_loaded, b + 12, 2); dce_memcpy(&out->primary_reserved, b + 14, 2);
    dce_memcpy(&out->secondary, b + 16, 4); dce_memcpy(&out->secondary_loaded, b + 20, 2); dce_memcpy(&out->secondary_reserved, b + 22, 2);
    out->frag = b[24]; out->plasma = b[25];
    dce_memcpy(&out->char_lod16, b + 26, 2);   /* #321: the pad of every older bake is 0 = the default */
    dce_memcpy(&out->health, b + 28, 4); dce_memcpy(&out->shield, b + 32, 4);
    dce_memcpy(&out->hud_messages, b + 36, 4); dce_memcpy(out->hud_sounds, b + 40, 20); dce_memcpy(&out->far_clip, b + 60, 4);
    if (!(out->health > 0.0f && out->health < 16.0f) || !(out->shield > 0.0f && out->shield < 16.0f) ||
        !(out->far_clip >= 0.0f && out->far_clip < 100000.0f)) return -1;
    uint32_t skies;
    dce_memcpy(&skies, b + 64, 4);
    if (skies > MAP_MAX_SKIES) return -1;
    out->sky_count = skies;
    for (unsigned i = 0; i < MAP_MAX_SKIES; i++) {
        dce_memcpy(&out->skies[i], b + 68 + i * stride, stride);
        for (int c = 0; c < 3; c++) {
            if (!(out->skies[i].fog[c] >= 0.0f && out->skies[i].fog[c] <= 1.0f)) out->skies[i].fog[c] = 0.0f;
            if (!(out->skies[i].indoor_fog[c] >= 0.0f && out->skies[i].indoor_fog[c] <= 1.0f)) out->skies[i].indoor_fog[c] = 0.0f;
        }
        /* a damaged distance or density draws no fog rather than garbage (opaque 0 is OpenCE's no fog) */
        float *f = &out->skies[i].fog_far, *g = &out->skies[i].indoor_far;
        if (!(*f >= 0.0f && *f < 100000.0f) || !(out->skies[i].fog_start >= 0.0f && out->skies[i].fog_start < 100000.0f) ||
            !(out->skies[i].fog_density >= 0.0f && out->skies[i].fog_density <= 1.0f)) { *f = 0.0f; out->skies[i].fog_start = out->skies[i].fog_density = 0.0f; }
        if (!(*g >= 0.0f && *g < 100000.0f) || !(out->skies[i].indoor_start >= 0.0f && out->skies[i].indoor_start < 100000.0f) ||
            !(out->skies[i].indoor_density >= 0.0f && out->skies[i].indoor_density <= 1.0f)) { *g = 0.0f; out->skies[i].indoor_start = out->skies[i].indoor_density = 0.0f; }
    }
    out->alpha = flags & 1;
    out->loaded = 1;
    return 0;
}

int map_data_load(void) {
    char path[64];
    uint8_t blob[MAP_DATA_SIZE];
    snprintf(path, sizeof(path), "%s/map.bin", root);
    FILE *f = fopen(path, "rb");
    if (!f) return -1;
    size_t n = fread(blob, 1, sizeof(blob), f);
    int extra = fgetc(f) != EOF;
    fclose(f);
    return extra ? -1 : map_data_parse(&data, blob, n);
}

const char *map_bsp_name(unsigned bsp) {
    const map_info_t *m = MAP_ROW(current);
    if (bsp >= m->bsp_count) return NULL;
    /* a10: the campaign loads only the gameplay sections (a10_space and x10hangar are cutscene sets) */
    if (current == MAP_A10 && bsp >= 7) return NULL;
    return m->bsps[bsp];
}

/* A baked cutscene's BSP (cinematics.bin scene / CAMERA / BSP rows index the map's whole BSP list): the cutscene sets too (a10_space 7 and x10hangar 8 for x10,
 * d40_space for x70), which map_bsp_name keeps out of the gameplay. NULL past the list. */
const char *map_scene_bsp_name(unsigned bsp) {
    const map_info_t *m = MAP_ROW(current);
    return bsp < m->bsp_count ? m->bsps[bsp] : NULL;
}

/* A compiled campaign's package has a __start_<bsp> point for each BSP the scenario gives a player starting location or a bsp switch volume leads to (a50's muster
 * and d20's exterior, d40's terrain have neither: a script switches to them). Bit n set: BSP n is no start point. */
static unsigned no_start_mask(unsigned map) { return map == 2 || map == 8 ? 1u << 1 : map == 9 ? 3u << 8 : 0; }   /* d40: d40_terrain (BSP 8) has neither either, d40_space (9) is x70's set */

unsigned map_start_count(unsigned map) {
    const map_info_t *m = map_info(map);
    if (!m) return 1;
    if (m->alpha) return m->bsp_count;
    if (map == MAP_A10) return A10_SECTIONS;
    unsigned n = 0;
    for (unsigned i = 0; i < m->bsp_count; ++i) n += !(no_start_mask(map) >> i & 1u);
    return n ? n : 1;
}

unsigned map_start_bsp(unsigned map, unsigned index) {
    const map_info_t *m = map_info(map);
    if (!m || m->alpha || map == MAP_A10) return index;
    for (unsigned i = 0; i < m->bsp_count; ++i) if (!(no_start_mask(map) >> i & 1u) && index-- == 0) return i;
    return 0;
}

int map_has_dialogue(unsigned map) { return map < MAP_COUNT; }   /* a10, a30 (F4), a50, b30, b40, every campaign map since 2026-10-30: audio/dialogue_index.bin and the music, dialog and cutscene streams (tools/assets/build_map.py DIALOGUE_MAPS) */
int map_has_cinematics(unsigned map) { return map < MAP_COUNT; }   /* campaign/cinematics.bin: a10's movies, a30's cave bridge scene, a50's and b40's endings (2026-10-29: the flag was 0 for both, so neither scene played), b30's ledge scene (2026-10-30: every map has baked scenes now), c10's x50 and extraction, c40's opening, d20's four cutscenes, d40's x70 ending (campaign_maps CINEMATIC_SCENES); c20's opening and ending (2026-10-30); */
