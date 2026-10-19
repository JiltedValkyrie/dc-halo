/* The campaign maps (OpenCE main/main.c:712 scenario_paths, interface/ui_widget.c:1520 order) and the one being played: its title,
 * disc, BSP names and the /cd/<map> folder its assets live in. Pure tables, host tested (tests/map_test.c). docs/MAPS.md. */
#ifndef DCE_MAP_H
#define DCE_MAP_H

#include <stddef.h>
#include <stdint.h>

#define MAP_COUNT 10
#define MAP_MAX_BSPS 16
#define MAP_A10 0
#define MAP_MAX_SKIES 8
#define MAP_DATA_SIZE 228   /* map.bin version 2 */

typedef struct {
    const char *id, *title;
    unsigned char disc;        /* release disc (1: a10-b40, 2: c10-d40); the dev image holds every map */
    unsigned char alpha;       /* 1: the map loads and is walkable, but has no AI, scripts, vehicles or cutscenes yet; 0: a compiled campaign (a10, a30) */
    unsigned char bsp_count;
    const char *bsps[MAP_MAX_BSPS];   /* scenario structure bsps, in order */
} map_info_t;

const map_info_t *map_info(unsigned map);   /* NULL past MAP_COUNT */
unsigned map_current(void);
/* Choose the map later loads read from. 1 when it differs from the current one (the caller drops the old map's state). */
int map_select(unsigned map);
const char *map_root(void);                 /* "/cd/<id>" of the current map */
const char *map_bsp_name(unsigned bsp);     /* of the current map, NULL past its BSPs */
/* Start points the level select offers: a10's campaign sections, an Alpha map's BSPs (OpenCE's switch_bsp dev command). */
unsigned map_start_count(unsigned map);
/* Which of the optional campaign assets a playable map carries: the dialogue and music index (audio/dialogue_index.bin) and the in-engine cutscenes
 * (campaign/cinematics.bin). a10 has both; a30 neither yet (vehicles spec adaptations 11 and 15), so its loader skips them instead of failing. */
int map_has_dialogue(unsigned map);
int map_has_cinematics(unsigned map);

/* map.bin (tools/assets/export_map_info.py): the current map's starting profile (players.c:1491 player_add_equipment) and the
 * tags the runtime used to hard-code for a10. */
typedef struct {
    int loaded, alpha;
    uint32_t primary, secondary;             /* weapon tags, 0xFFFFFFFF none */
    int16_t primary_loaded, primary_reserved, secondary_loaded, secondary_reserved;
    uint8_t frag, plasma;
    float health, shield, far_clip;
    uint32_t hud_messages, hud_sounds[5];
    unsigned sky_count;
    struct { uint32_t model; float fog[3], fog_far; } skies[MAP_MAX_SKIES];   /* scenario skies: the cluster sky index */
} map_data_t;
int map_data_load(void);           /* reads map_root()/map.bin; 0 ok */
int map_data_parse(map_data_t *out, const void *blob, size_t size);
const map_data_t *map_data(void);  /* zeroed (loaded 0) until map_data_load succeeds */

#endif
