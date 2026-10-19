/* Host test for src/map.c: gcc -Isrc tests/map_test.c src/map.c && ./a.out [assets_build]
 * The campaign map table (OpenCE main.c:712 order), the per-map folder, start points and map.bin parsing. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "map.h"

static int parse_file(const char *path, map_data_t *out) {
    unsigned char blob[512];
    FILE *f = fopen(path, "rb");
    if (!f) return -2;
    size_t n = fread(blob, 1, sizeof(blob), f);
    fclose(f);
    return map_data_parse(out, blob, n);
}

int main(int argc, char **argv) {
    static const char *const order[MAP_COUNT] = { "a10", "a30", "a50", "b30", "b40", "c10", "c20", "c40", "d20", "d40" };
    for (unsigned i = 0; i < MAP_COUNT; i++) {
        const map_info_t *m = map_info(i);
        assert(m && !strcmp(m->id, order[i]));
        assert(m->disc == (i < 5 ? 1 : 2));                 /* disc 1: a10-b40, disc 2: c10-d40 */
        assert(m->alpha == (i > 1));                        /* a10 and a30 are compiled campaigns (vehicles spec P-A4) */
        assert(m->bsp_count >= 2 && m->bsp_count <= MAP_MAX_BSPS);
        for (unsigned b = 0; b < m->bsp_count; b++) assert(m->bsps[b] && m->bsps[b][0]);
    }
    assert(!map_info(MAP_COUNT));
    assert(map_current() == MAP_A10 && !strcmp(map_root(), "/cd/a10"));
    assert(!map_select(MAP_A10));                            /* same map: nothing to drop */
    assert(!strcmp(map_bsp_name(0), "a10a") && !strcmp(map_bsp_name(6), "a10g"));
    assert(!map_bsp_name(7));                                /* a10_space / x10hangar are cutscene sets */
    assert(map_start_count(MAP_A10) == 6 && map_start_count(1) == 1 && map_start_count(2) == 4 && map_start_count(4) == 13);
    assert(map_has_dialogue(MAP_A10) && map_has_cinematics(MAP_A10) && !map_has_dialogue(1) && !map_has_cinematics(1));   /* a30: neither yet */
    assert(map_select(4) && map_current() == 4 && !strcmp(map_root(), "/cd/b40"));
    assert(!strcmp(map_bsp_name(12), "b40_c2") && !map_bsp_name(13));
    assert(map_select(99) && map_current() == MAP_A10);      /* out of range: back to a10 */

    unsigned char blob[MAP_DATA_SIZE] = { 'D', 'C', 'M', 'I', 2, 0, 1, 0 };
    map_data_t d;
    assert(map_data_parse(&d, blob, sizeof(blob)) < 0);       /* health / shield modifiers 0: refused */
    float one = 1.0f;
    memcpy(blob + 28, &one, 4); memcpy(blob + 32, &one, 4);
    assert(map_data_parse(&d, blob, sizeof(blob)) == 0 && d.loaded && d.alpha);
    assert(map_data_parse(&d, blob, MAP_DATA_SIZE - 1) < 0);
    uint32_t too_many = MAP_MAX_SKIES + 1;
    memcpy(blob + 64, &too_many, 4);
    assert(map_data_parse(&d, blob, sizeof(blob)) < 0);       /* sky count past the table */
    too_many = 0;
    memcpy(blob + 64, &too_many, 4);
    blob[0] = 'X';
    assert(map_data_parse(&d, blob, sizeof(blob)) < 0 && !d.loaded);

    if (argc > 1) {   /* the exported map.bin of a10 and a30 (both compiled campaigns: alpha 0) */
        char path[512];
        snprintf(path, sizeof(path), "%s/a10/map.bin", argv[1]);
        int r = parse_file(path, &d);
        if (r != -2) assert(r == 0 && !d.alpha && d.hud_sounds[0] == 1418 && d.hud_messages == 1820 && d.primary == 0xFFFFFFFFu);
        snprintf(path, sizeof(path), "%s/a30/map.bin", argv[1]);
        r = parse_file(path, &d);
        if (r != -2) assert(r == 0 && !d.alpha && d.primary_loaded == 60 && d.primary_reserved == 120 && d.secondary_loaded == 12 &&
                            d.sky_count >= 2 && d.skies[1].model != 0xFFFFFFFFu && d.far_clip >= 90.0f);
    }
    puts("map_test: ok");
    return 0;
}
