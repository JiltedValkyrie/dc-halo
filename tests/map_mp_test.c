/* Host test of the MULTIPLAYER map table (src/map_mp.h, src/map.c built with -DDCE_MULTIPLAYER=1; MP_PORT_PLAN S7). Run by tests/test_mp_engine.py. */
#include <stdio.h>
#include <string.h>
#include "map_mp.h"

static int failures;
#define CHECK(c, msg) do { if (!(c)) { failures++; fprintf(stderr, "FAIL %s:%d %s\n", __FILE__, __LINE__, msg); } } while (0)

int main(void) {
    static const char *const ids[MAP_MP_COUNT] = { "bloodgulch", "hangemhigh", "midship" };
    static const char *const roots[MAP_MP_COUNT] = { "/cd/bloodgulch", "/cd/hangemhigh", "/cd/hangemhigh" };
    static const char *const games[MAP_MP_COUNT] = { "mpgame.bin", "mpgame.bin", "mpgame_midship.bin" };
    static const char *const navs[MAP_MP_COUNT] = { "mpnav.bin", "mpnav.bin", "mpnav_midship.bin" };
    CHECK(MAP_MP_FIRST == MAP_COUNT && MAP_ALL_COUNT == MAP_COUNT + 3, "match ids follow the campaign's");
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
        CHECK(map_select(id) == 1 && map_current() == id && !strcmp(map_root(), roots[i]), roots[i]);
        CHECK(!strcmp(map_bsp_name(0), ids[i]) && map_bsp_name(1) == NULL && !strcmp(map_scene_bsp_name(0), ids[i]), "its one BSP");
        CHECK(map_start_count(id) == 1 && map_start_bsp(id, 0) == 0, "one start BSP");
        CHECK(!map_has_dialogue(id) && !map_has_cinematics(id), "no dialogue index, no cinematics");
        CHECK(map_select(id) == 0, "same map, same folder: no change");
    }
    CHECK(map_select(MAP_A10) == 1 && !strcmp(map_root(), "/cd/a10") && !strcmp(map_bsp_name(0), "a10a") && map_bsp_name(7) == NULL, "back to a10: the campaign rows as before");
    CHECK(map_select(MAP_ALL_COUNT + 4) == 0 && map_current() == MAP_A10, "past every id: a10");
    CHECK(map_select_folder(MAP_MP_FIRST + 1, "ffc40") == 1 && !strcmp(map_root(), "/cd/ffc40"), "an explicit folder still wins");
    printf("map_mp: %d failures (%u match maps)\n", failures, (unsigned)MAP_MP_COUNT);
    return failures != 0;
}
