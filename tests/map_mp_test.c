/* Host test of the MULTIPLAYER map table (src/map_mp.h, src/map.c built with -DDCE_MULTIPLAYER=1; MP_PORT_PLAN S7). Run by tests/test_mp_engine.py. */
#include <stdio.h>
#include <string.h>
#include "map_mp.h"

static int failures;
#define CHECK(c, msg) do { if (!(c)) { failures++; fprintf(stderr, "FAIL %s:%d %s\n", __FILE__, __LINE__, msg); } } while (0)

int main(void) {
    static const char *const ids[MAP_MP_COUNT] = { "beavercreek", "sidewinder", "damnation", "ratrace", "prisoner", "hangemhigh", "chillout", "carousel",
                                                   "boardingaction", "bloodgulch", "wizard", "putput", "longest", "midship", "lockout", "cyclotron", "zanzibar", "foundation", "colossus", "burial_mounds", "ascension",
                                                   "dune", "warlock", "deltatap", "gemini", "elongation", "containment", "triplicate", "turf", "backwash",   /* #589: the Map Pack rows */
                                                   "coagulation", "headlong", "waterworks", "h2_beavercreek",   /* #594 */
                                                   "dangercanyon", "deathisland", "gephyrophobia", "icefields", "infinity", "timberland" };   /* optional Halo PC exclusive rows */
    enum { CE_ROWS = 13 };   /* tools/assets/mp_maps.py MP_MAPS; then MP_H2_RETAIL and MP_H2_PACK, in their hosts' folders */
    /* mp_maps.py MP_H2_VEHICLES: each its own vehicles table */
    static const char *const own_vehicles[] = {
        "zanzibar", "burial_mounds", "dune", "containment", "triplicate", "turf", "coagulation",
        "headlong", "waterworks", "foundation", "deltatap"
    };
    char roots[MAP_MP_COUNT][24], games[MAP_MP_COUNT][32], navs[MAP_MP_COUNT][32];
    int veh[MAP_MP_COUNT] = { 0 };
    for (unsigned i = 0; i < MAP_MP_COUNT; i++) {
        for (unsigned k = 0; k < sizeof own_vehicles / sizeof *own_vehicles; k++) veh[i] |= !strcmp(ids[i], own_vehicles[k]);
        /* Foundation and Delta Tap stay in hangemhigh */
        const int in_hang_em_high = !strcmp(ids[i], "foundation") || !strcmp(ids[i], "deltatap");
        const int in_blood_gulch = veh[i] && !in_hang_em_high;
        const char *host = in_blood_gulch ? "bloodgulch" : "hangemhigh";
        snprintf(roots[i], sizeof(roots[i]), "/cd/%s", (i < CE_ROWS || i >= MAP_MP_PC_FIRST) ? ids[i] : host);
        if (i < CE_ROWS || i >= MAP_MP_PC_FIRST) { snprintf(games[i], sizeof(games[i]), "mpgame.bin"); snprintf(navs[i], sizeof(navs[i]), "mpnav.bin"); }
        else { snprintf(games[i], sizeof(games[i]), "mpgame_%s.bin", ids[i]); snprintf(navs[i], sizeof(navs[i]), "mpnav_%s.bin", ids[i]); }
    }
    CHECK(MAP_MP_FIRST == MAP_COUNT && MAP_ALL_COUNT == MAP_COUNT + 40 && MAP_MP_RETAIL_COUNT == 21 && MAP_MP_PACK_COUNT == 9 && MAP_MP_PC_FIRST == 34 && MAP_MP_PC_COUNT == 6, "match ids follow the campaign's");
    map_mp_scan();   /* no /cd here: no Map Pack or optional PC map is on the disc */
    for (int i = -1; i <= MAP_MP_COUNT; i++) CHECK(map_mp_installed(i) == (i >= 0 && i < MAP_MP_PC_FIRST && (i < MAP_MP_RETAIL_COUNT || i >= MAP_MP_RETAIL_COUNT + MAP_MP_PACK_COUNT)), "retail rows always there, Map Pack and optional PC rows only on a disc with them");
    CHECK(!strcmp(map_info(MAP_MP_FIRST + MAP_MP_DEFAULT)->id, "bloodgulch") && !strcmp(map_info(MAP_MP_FIRST + 11)->title, "CHIRON TL34"), "the Xbox list: BLOOD GULCH 9, CHIRON TL34 11");
    CHECK(map_mp(MAP_A10) == NULL && map_mp(MAP_COUNT - 1) == NULL && map_mp(MAP_ALL_COUNT) == NULL, "map_mp: match ids only");
    CHECK(map_info(MAP_ALL_COUNT) == NULL, "map_info: NULL past the match maps");
    for (unsigned i = 0; i < MAP_MP_COUNT; i++) {
        const unsigned id = MAP_MP_FIRST + i;
        const map_mp_t *mp = map_mp(id);
        const map_info_t *m = map_info(id);
        CHECK(mp && m == &mp->info, "map_info gives the match row");
        if (!mp) continue;
        CHECK(!strcmp(m->id, ids[i]) && m->disc == 3 && !m->alpha && m->bsp_count == 1 && !strcmp(m->bsps[0], ids[i]), ids[i]);
        CHECK(!strcmp(mp->netgame, games[i]) && !strcmp(mp->nav, navs[i]), "netgame / nav files");
        CHECK(veh[i] ? mp->vehicles && strstr(mp->vehicles, ids[i]) : mp->vehicles == NULL, "only the hosted maps that place vehicles have their own vehicles table (#52, #541, #589)");
        CHECK(map_select(id) == 1 && map_current() == id && !strcmp(map_root(), roots[i]), roots[i]);
        CHECK(!strcmp(map_bsp_name(0), ids[i]) && map_bsp_name(1) == NULL && !strcmp(map_scene_bsp_name(0), ids[i]), "its one BSP");
        CHECK(map_start_count(id) == 1 && map_start_bsp(id, 0) == 0, "one start BSP");
        CHECK(!map_has_dialogue(id) && !map_has_cinematics(id), "no dialogue index, no cinematics");
        CHECK(map_select(id) == 0, "same map, same folder: no change");
    }
    CHECK(map_select(MAP_MP_FIRST + 8) == 1 && !strcmp(map_root(), "/cd/boardingaction"), "the longest folder fits root");
    CHECK(map_select(MAP_A10) == 1 && !strcmp(map_root(), "/cd/a10") && !strcmp(map_bsp_name(0), "a10a") && map_bsp_name(7) == NULL, "back to a10: the campaign rows as before");
    CHECK(map_select(MAP_ALL_COUNT + 4) == 0 && map_current() == MAP_A10, "past every id: a10");
    CHECK(map_select_folder(MAP_MP_FIRST + 1, "ffc40") == 1 && !strcmp(map_root(), "/cd/ffc40"), "an explicit folder still wins");
    printf("map_mp: %d failures (%u match maps)\n", failures, (unsigned)MAP_MP_COUNT);
    return failures != 0;
}
