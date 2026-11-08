/* Host test for src/map.c: gcc -Isrc tests/map_test.c src/map.c && ./a.out [assets_build]
 * The campaign map table (OpenCE main.c:717 order), the per-map folder, start points and map.bin parsing. */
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
        assert(m->alpha == 0);                              /* every map is a compiled campaign since the disc 2 bring-up (2026-10-22): a10 .. b40, then c10 .. d40 */
        assert(m->bsp_count >= 2 && m->bsp_count <= MAP_MAX_BSPS);
        for (unsigned b = 0; b < m->bsp_count; b++) assert(m->bsps[b] && m->bsps[b][0]);
    }
    assert(!map_info(MAP_COUNT));
    assert(map_current() == MAP_A10 && !strcmp(map_root(), "/cd/a10"));
    assert(!map_select(MAP_A10));                            /* same map: nothing to drop */
    assert(!strcmp(map_bsp_name(0), "a10a") && !strcmp(map_bsp_name(6), "a10g"));
    assert(!map_bsp_name(7));                                /* a10_space / x10hangar are cutscene sets */
    assert(!strcmp(map_scene_bsp_name(7), "a10_space") && !strcmp(map_scene_bsp_name(8), "x10hangar") && !map_scene_bsp_name(9));   /* a baked scene's BSP: the full list (x10 opens on a10_space) */
    assert(!strcmp(map_scene_bsp_name(0), "a10a"));
    assert(map_start_count(MAP_A10) == 6 && map_start_count(1) == 2 && map_start_count(2) == 3 && map_start_count(3) == 2 && map_start_count(4) == 13 && map_start_count(5) == 6 && map_start_count(6) == 4 && map_start_count(7) == 13 && map_start_count(8) == 4 && map_start_count(9) == 8);   /* a BSP each that has a start point (a50's muster, d20's exterior and d40's terrain have none) */
    assert(map_start_bsp(2, 0) == 0 && map_start_bsp(2, 1) == 2 && map_start_bsp(2, 2) == 3 && map_start_bsp(1, 1) == 1 && map_start_bsp(MAP_A10, 3) == 3 && map_start_bsp(5, 4) == 4 && map_start_bsp(8, 0) == 0 && map_start_bsp(8, 1) == 2 && map_start_bsp(9, 7) == 7 && map_start_bsp(9, 8) == 0);   /* d20's exterior (BSP 1) has no start point, as a50's muster */
    assert(map_has_dialogue(MAP_A10) && map_has_cinematics(MAP_A10) && map_has_dialogue(1) && map_has_cinematics(1));   /* a30: dialogue and music (F4), the cave bridge scene (C3) */
    for (unsigned i = 2; i <= 4; i++) assert(map_has_dialogue(i) && map_has_cinematics(i));   /* a50, b30, b40: dialogue, music and unit vocals (disc 1 sound package); a50 and b40 their baked endings, b30 its ledge scene (map.c 2026-10-30: every map has baked scenes) */
    for (unsigned i = 5; i < MAP_COUNT; i++) assert(map_has_dialogue(i) && map_has_cinematics(i));   /* disc 2: c10 has its dialogue (2026-10-29), the others none yet; c10 x50 and its extraction, c40 its opening, d20 its four cutscenes, d40 the x70 ending; c20 none yet */
    assert(map_info(9)->bsp_count == 10 && !strcmp(map_info(9)->bsps[9], "d40_space"));   /* x70's space set (its sky only) */
    assert(map_select(4) && map_current() == 4 && !strcmp(map_root(), "/cd/b40"));
    assert(!strcmp(map_bsp_name(12), "b40_c2") && !map_bsp_name(13));
    assert(!strcmp(map_scene_bsp_name(12), "b40_c2") && !map_scene_bsp_name(13));
    assert(map_select(99) && map_current() == MAP_A10);      /* out of range: back to a10 */
    assert(map_select_folder(9, "ffmaw") && map_current() == 9 && !strcmp(map_root(), "/cd/ffmaw"));   /* FIREFIGHT's disc 1 copy of the Maw */
    assert(!map_select_folder(9, "ffmaw"));                   /* the same map and folder: nothing to drop */
    assert(map_select(9) && !strcmp(map_root(), "/cd/d40"));   /* the same map from its own folder: a change (its tables came from the other folder) */
    assert(!map_select(9) && !map_select_folder(9, NULL) && !map_select_folder(9, ""));
    assert(map_select_folder(9, "ffmaw") && map_select(MAP_A10) && !strcmp(map_root(), "/cd/a10"));   /* leaving puts the map's own folder back */
    for (unsigned i = 0; i < MAP_COUNT; i++) {   /* a baked scene sees every BSP the gameplay sees; only a10's cutscene sets (7, 8) are scene-only */
        map_select(i);
        for (unsigned b = 0; b <= map_info(i)->bsp_count; b++) {
            if (i == MAP_A10 && b >= 7 && b < map_info(i)->bsp_count) assert(!map_bsp_name(b) && map_scene_bsp_name(b));
            else assert(map_scene_bsp_name(b) == map_bsp_name(b));
        }
    }
    map_select(MAP_A10);

    unsigned char blob[MAP_DATA_SIZE] = { 'D', 'C', 'M', 'I', 3, 0, 1, 0 };
    map_data_t d;
    assert(map_data_parse(&d, blob, sizeof(blob)) < 0);       /* health / shield modifiers 0: refused */
    float one = 1.0f;
    memcpy(blob + 28, &one, 4); memcpy(blob + 32, &one, 4);
    assert(map_data_parse(&d, blob, sizeof(blob)) == 0 && d.loaded && d.alpha);
    assert(map_data_parse(&d, blob, MAP_DATA_SIZE - 1) < 0);
    assert(map_data_parse(&d, blob, MAP_DATA_SIZE_V2) < 0);   /* version 3 header, version 2 size */
    {   /* version 3 sky 1: outdoor fog (colour, opaque, density, start) and indoor fog (colour, density, start, opaque) */
        float sky[13] = { 0, 0.4f, 0.5f, 0.6f, 160.0f, 0.5f, 0.0f, 0.2f, 0.1f, 0.3f, 0.8f, 1.0f, 120.0f };
        uint32_t model = 77, count = 2;
        memcpy(blob + 64, &count, 4);
        memcpy(blob + 68 + 52, &model, 4);
        memcpy(blob + 68 + 52 + 4, sky + 1, 48);
        assert(map_data_parse(&d, blob, sizeof(blob)) == 0 && d.sky_count == 2 && d.skies[1].model == 77);
        assert(d.skies[1].fog[2] == 0.6f && d.skies[1].fog_far == 160.0f && d.skies[1].fog_density == 0.5f && d.skies[1].fog_start == 0.0f);
        assert(d.skies[1].indoor_fog[1] == 0.1f && d.skies[1].indoor_density == 0.8f && d.skies[1].indoor_start == 1.0f && d.skies[1].indoor_far == 120.0f);
        float bad = -5.0f;
        memcpy(blob + 68 + 52 + 4 + 44, &bad, 4);                 /* a negative indoor opaque distance: that fog is dropped */
        assert(map_data_parse(&d, blob, sizeof(blob)) == 0 && d.skies[1].indoor_far == 0.0f && d.skies[1].indoor_density == 0.0f);
        count = 0;
        memcpy(blob + 64, &count, 4);
        memset(blob + 68, 0, MAP_DATA_SIZE - 68);
    }
    {   /* version 2 (20 byte skies): still read, without fog */
        unsigned char v2[MAP_DATA_SIZE_V2];
        memcpy(v2, blob, sizeof(v2));
        v2[4] = 2;
        uint32_t model = 9, count = 1;
        float colour[4] = { 0.1f, 0.2f, 0.3f, 200.0f };
        memcpy(v2 + 64, &count, 4);
        memcpy(v2 + 68, &model, 4);
        memcpy(v2 + 72, colour, 16);
        assert(map_data_parse(&d, v2, sizeof(v2)) == 0 && d.skies[0].model == 9 && d.skies[0].fog_far == 200.0f && d.skies[0].fog[1] == 0.2f);
        assert(d.skies[0].fog_density == 0.0f && d.skies[0].indoor_far == 0.0f);
        assert(map_data_parse(&d, v2, sizeof(v2) - 1) < 0);
    }
    uint32_t too_many = MAP_MAX_SKIES + 1;
    memcpy(blob + 64, &too_many, 4);
    assert(map_data_parse(&d, blob, sizeof(blob)) < 0);       /* sky count past the table */
    too_many = 0;
    memcpy(blob + 64, &too_many, 4);
    blob[0] = 'X';
    assert(map_data_parse(&d, blob, sizeof(blob)) < 0 && !d.loaded);

    {   /* #85 map_far_clip_open: OpenCE's z_far is the fog's only where the fog is solid (render.c:484-490) */
        map_data_t m;
        memset(&m, 0, sizeof m);
        assert(map_far_clip_open(&m, 400.0f) == 0.0f);   /* not loaded */
        m.loaded = 1; m.far_clip = 100.0f; m.sky_count = 1;
        m.skies[0].fog_far = 100.0f; m.skies[0].fog_density = 0.4f;   /* Blood Gulch */
        assert(map_far_clip_open(&m, 400.0f) == 400.0f);
        m.skies[0].fog_density = 1.0f; m.far_clip = 90.0f; m.skies[0].fog_far = 90.0f;   /* Chill Out: solid fog keeps its clip */
        assert(map_far_clip_open(&m, 400.0f) == 90.0f);
        m.sky_count = 0;   /* no sky (Rat Race) */
        assert(map_far_clip_open(&m, 400.0f) == 400.0f);
        m.far_clip = 500.0f;
        assert(map_far_clip_open(&m, 400.0f) == 500.0f);   /* never lowers a clip */
    }

    if (argc > 1) {   /* the exported map.bin of a10, a30, a50, b30 and b40 (compiled campaigns: alpha 0) */
        char path[512];
        snprintf(path, sizeof(path), "%s/a10/map.bin", argv[1]);
        int r = parse_file(path, &d);
        if (r != -2) assert(r == 0 && !d.alpha && d.hud_sounds[0] == 1418 && d.hud_messages == 1820 && d.primary == 0xFFFFFFFFu);
        /* the a10 skies: no outdoor fog (space), black indoor fog from 1 to 120 wu at full density */
        if (r != -2) assert(d.sky_count >= 1 && d.skies[0].fog_far == 0.0f && d.skies[0].indoor_far == 120.0f && d.skies[0].indoor_start == 1.0f &&
                            d.skies[0].indoor_density == 1.0f && d.skies[0].indoor_fog[0] == 0.0f);
        snprintf(path, sizeof(path), "%s/a30/map.bin", argv[1]);
        r = parse_file(path, &d);
        if (r != -2) assert(r == 0 && !d.alpha && d.primary_loaded == 60 && d.primary_reserved == 120 && d.secondary_loaded == 12 &&
                            d.sky_count >= 2 && d.skies[1].model != 0xFFFFFFFFu && d.far_clip >= 90.0f &&
                            d.skies[0].fog_far == 160.0f && d.skies[0].fog_density == 0.5f && d.skies[0].indoor_density > 0.79f);
        snprintf(path, sizeof(path), "%s/a50/map.bin", argv[1]);   /* work item J1: a compiled campaign, alpha clear */
        r = parse_file(path, &d);
        if (r != -2) assert(r == 0 && !d.alpha);
        snprintf(path, sizeof(path), "%s/b30/map.bin", argv[1]);   /* work item K1: a compiled campaign, alpha clear */
        r = parse_file(path, &d);
        if (r != -2) assert(r == 0 && !d.alpha);
        snprintf(path, sizeof(path), "%s/b40/map.bin", argv[1]);   /* work item L1: a compiled campaign, alpha clear */
        r = parse_file(path, &d);
        if (r != -2) assert(r == 0 && !d.alpha);
    }
    puts("map_test: ok");
    return 0;
}
