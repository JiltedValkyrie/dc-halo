/* The campaign maps (OpenCE main/main.c:717 scenario_paths, interface/ui_widget.c:1524 order) and the one being played: its title,
 * disc, BSP names and the /cd/<map> folder its assets live in. Pure tables, host tested (tests/map_test.c). docs/archive/campaign/MAPS.md. */
#ifndef DCE_MAP_H
#define DCE_MAP_H

#include <stddef.h>
#include <stdint.h>

#define MAP_COUNT 10
#define MAP_MAX_BSPS 16
#define MAP_A10 0
#define MAP_A30 1   /* map.c maps[]: HALO */
#define MAP_A50 2   /* map.c maps[]: THE TRUTH AND RECONCILIATION */
#define MAP_B30 3   /* map.c maps[]: THE SILENT CARTOGRAPHER */
#define MAP_B40 4   /* map.c maps[]: ASSAULT ON THE CONTROL ROOM */
#define MAP_C10 5   /* map.c maps[]: 343 GUILTY SPARK */
#define MAP_C20 6   /* map.c maps[]: THE LIBRARY */
#define MAP_D20 8   /* map.c maps[]: KEYES */
#define MAP_D40 9   /* map.c maps[]: THE MAW */
#define MAP_MAX_SKIES 8
#define MAP_DATA_SIZE_V2 228   /* map.bin version 2: skies without the fog density, start and indoor fog (read: no atmospheric fog) */
#define MAP_DATA_SIZE 484      /* map.bin version 3 */

typedef struct {
    const char *id, *title;
    unsigned char disc;        /* release disc (1: a10-b40, 2: c10-d40); the dev image holds every map */
    unsigned char alpha;       /* 1: the map loads and is walkable, but has no AI, scripts, vehicles or cutscenes yet; 0: a compiled campaign (all ten since the disc 2 bring-up) */
    unsigned char bsp_count;
    const char *bsps[MAP_MAX_BSPS];   /* scenario structure bsps, in order */
} map_info_t;

const map_info_t *map_info(unsigned map);   /* NULL past MAP_COUNT */
unsigned map_current(void);
/* Choose the map later loads read from. 1 when it differs from the current one (the caller drops the old map's state). The map's own folder, /cd/<id>. */
int map_select(unsigned map);
/* The same with its files read from /cd/<folder> (NULL: /cd/<id>): FIREFIGHT's host copy of a map on the other disc (level.c firefight_host, "ffmaw": the Maw's
 * FIREFIGHT-only files on disc 1). 1 when the map or the folder changed. A later map_select puts the map's own folder back. */
int map_select_folder(unsigned map, const char *folder);
const char *map_root(void);                 /* "/cd/<id>" of the current map */
const char *map_bsp_name(unsigned bsp);     /* of the current map, NULL past its BSPs */
const char *map_scene_bsp_name(unsigned bsp);   /* a baked cutscene's BSP: the full list, a10's cutscene sets included (a10_space, x10hangar); NULL past it */
/* Start points the level select offers: a10's campaign sections, an Alpha map's BSPs (OpenCE's switch_bsp dev command). */
unsigned map_start_count(unsigned map);
/* The BSP start entry `index` begins in: the index itself on a10 (a section) and an Alpha map; a compiled map skips a BSP its package has no start point for. */
unsigned map_start_bsp(unsigned map, unsigned index);
/* Which of the optional campaign assets a playable map carries: the dialogue and music index (audio/dialogue_index.bin) and the in-engine cutscenes
 * (campaign/cinematics.bin). a10 has both; a30 has the dialogue and music index but no cinematics yet (vehicles spec adaptation 15), and an Alpha map has
 * neither, so its loader skips them instead of failing. */
int map_has_dialogue(unsigned map);
int map_has_cinematics(unsigned map);

/* map.bin (tools/assets/export_map_info.py): the current map's starting profile (players.c:1497 player_add_equipment) and the
 * tags the runtime used to hard-code for a10. */
typedef struct {
    int loaded, alpha;
    uint32_t primary, secondary;             /* weapon tags, 0xFFFFFFFF none */
    int16_t primary_loaded, primary_reserved, secondary_loaded, secondary_reserved;
    uint8_t frag, plasma;
    uint16_t char_lod16;                     /* #321: the character LOD distance in 1/16 wu (her one value, written into every map's map.bin: the pad after plasma); 0 = the default 12 wu */
    float health, shield, far_clip;
    uint32_t hud_messages, hud_sounds[5];
    unsigned sky_count;
    /* scenario skies (the cluster sky index), sky tag fog (sky_definitions.h:25-41): outdoor colour / opaque distance / maximum density / start,
     * indoor colour / maximum density / start / opaque distance. Version 2 files leave the last six zero (no fog: opaque 0). */
    struct { uint32_t model; float fog[3], fog_far, fog_density, fog_start, indoor_fog[3], indoor_density, indoor_start, indoor_far; } skies[MAP_MAX_SKIES];
} map_data_t;
int map_data_load(void);           /* reads map_root()/map.bin; 0 ok */
int map_data_parse(map_data_t *out, const void *blob, size_t size);
const map_data_t *map_data(void);  /* zeroed (loaded 0) until map_data_load succeeds */

/* #85 (a match's far clip): OpenCE clamps z_far to the fog only where the outdoor fog is solid (render.c:484-490, atmospheric_maximum_density 1);
 * elsewhere z_far is rasterizer_globals.far_clip_distance (1024, rasterizer.c:568-571). far_clip is the fog's opaque distance whatever its density
 * (export_map_info.py), so Blood Gulch (fog 0.4 at 100 wu, its starts 154 wu apart) cut the far base at 100 % DRAW DISTANCE. Returns `cap` when no
 * sky's outdoor fog is solid and far_clip is below it, else far_clip. The caller picks the cap (a match: MP_FAR_CLIP). */
static inline float map_far_clip_open(const map_data_t *md, float cap) {
    if (!md->loaded || md->far_clip <= 0.0f) return 0.0f;
    for (unsigned i = 0; i < md->sky_count && i < MAP_MAX_SKIES; i++)
        if (md->skies[i].fog_density >= 1.0f && md->skies[i].fog_far > 0.0f) return md->far_clip;
    return md->far_clip < cap ? cap : md->far_clip;
}

#endif
