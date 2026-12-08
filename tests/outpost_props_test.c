/* OUTPOST arena prop profiles (70): the six new arenas change the MIX of the existing prop path, nothing else. Host test: the class of every host model, the profile lookup, an unchanged mix
 * without a profile (a checksum printed so it can be compared against the build before the profile code), and per arena the share of each class over many seeds on the three hosts' kind tables. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "firefight.h"

static int failures;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)

typedef struct { const char *model; uint8_t weight, heavy; uint16_t tris; float hx, hy, h; } row_t;
static const row_t d40[] = {
    { "scenery\\h_barricade_small\\h_barricade_small", 30, 0, 216, 0.60f, 0.28f, 0.88f },
    { "scenery\\h_barricade_small_visor\\h_barricade_small_visor", 14, 0, 252, 0.60f, 0.28f, 0.87f },
    { "scenery\\h_barricade_large\\h_barricade_large", 22, 0, 356, 1.10f, 0.40f, 0.87f },
    { "levels\\a10\\devices\\h oxy tank\\h oxy tank", 14, 0, 335, 0.25f, 0.25f, 1.40f },
    { "levels\\a10\\devices\\h computer bank\\h computer bank", 10, 0, 124, 0.50f, 0.24f, 0.95f },
    { "levels\\a10\\devices\\h gun rack\\h gun rack", 8, 0, 198, 0.50f, 0.20f, 0.90f },
    { "scenery\\c_field_generator\\c_field_generator", 4, 1, 1004, 0.40f, 0.40f, 1.30f },
};
static const row_t b30[] = {
    { "scenery\\c_storage\\c_storage", 22, 0, 112, 0.50f, 0.50f, 0.80f },
    { "scenery\\trees\\tree_leafy_fallentrunk_short\\tree_leafy_fallentrunk_short", 12, 0, 96, 0.80f, 0.20f, 0.40f },
    { "scenery\\trees\\tree_leafy_stump\\tree_leafy_stump", 10, 0, 104, 0.30f, 0.30f, 0.50f },
    { "scenery\\rocks\\boulder\\boulder", 14, 0, 31, 0.60f, 0.60f, 0.90f },
    { "scenery\\rocks\\boulder_crouch\\boulder_crouch", 10, 0, 84, 0.70f, 0.70f, 0.70f },
    { "scenery\\rocks\\boulder_doublewide\\boulder_doublewide", 8, 0, 98, 1.20f, 0.60f, 0.90f },
    { "scenery\\c_uplink\\c_uplink", 4, 1, 993, 0.60f, 0.60f, 1.50f },
};
static const row_t c40[] = {
    { "scenery\\c_storage\\c_storage", 22, 0, 112, 0.50f, 0.50f, 0.80f },
    { "levels\\b40\\scenery\\b40_metal_small\\b40_metal_small", 14, 0, 24, 0.30f, 0.30f, 0.60f },
    { "levels\\b40\\scenery\\b40_metal_wide\\b40_metal_wide", 12, 0, 48, 0.90f, 0.30f, 0.80f },
    { "levels\\b40\\scenery\\b40_metal_tall\\b40_metal_tall", 10, 0, 44, 0.30f, 0.30f, 1.80f },
    { "scenery\\rocks\\boulder_snow_small\\boulder_snow_small", 12, 0, 604, 0.60f, 0.60f, 0.60f },
    { "scenery\\trees\\tree_pine_snowsmall\\tree_pine_snowsmall", 10, 0, 249, 0.30f, 0.30f, 1.50f },
    { "levels\\c40\\scenery\\c40_snowbush_dark\\c40_snowbush_dark", 8, 0, 63, 0.40f, 0.40f, 0.50f },
    { "scenery\\c_field_generator\\c_field_generator", 4, 1, 1004, 0.40f, 0.40f, 1.30f },
};

static void fill(ff_world_t *w, const row_t *rows, unsigned n) {
    for (unsigned i = 0; i < n; i++) {
        ff_kind_t *k = &w->kind[i + 1];
        memset(k, 0, sizeof(*k));
        k->valid = 1; k->heavy = rows[i].heavy; k->weight = rows[i].weight; k->tris = rows[i].tris;
        k->hx = rows[i].hx; k->hy = rows[i].hy; k->h = rows[i].h;
        k->cls = outpost_prop_class(rows[i].model);
        k->cover = (uint8_t)ff_kind_is_cover(rows[i].tris, rows[i].heavy, 0, rows[i].h);
    }
}

typedef struct { unsigned props, cover, cls[OPC_N], tris; } stat_t;   /* tris: the kinds' triangles summed (what FF_PROP_TRIS caps per arena) */
static stat_t run(const char *arena, const row_t *rows, unsigned n, unsigned seeds) {
    stat_t s;
    memset(&s, 0, sizeof(s));
    ff_world_t *w = calloc(1, sizeof(*w));
    unsigned ai = 0;
    for (unsigned i = 0; i < FF_ARENAS; i++) if (!strcmp(ff_arenas[i].name, "PURGATORY")) ai = i;
    for (unsigned sd = 0; sd < seeds; sd++) {
        memset(w, 0, sizeof(*w));
        w->arena = &ff_arenas[ai];
        w->prof = outpost_props_profile(arena);
        w->seed = 0x1234u + sd * 7919u;
        fill(w, rows, n);
        ff_props_place(w);
        CHECK(w->count <= FF_PROPS_ALL);
        s.props += w->count; s.cover += w->cover_count;
        for (unsigned i = 0; i < w->count; i++) { s.cls[w->kind[w->prop[i].kind].cls]++; s.tris += w->kind[w->prop[i].kind].tris; }
    }
    free(w);
    return s;
}

int main(void) {
    /* classes of the host models */
    CHECK(outpost_prop_class("scenery\\rocks\\boulder\\boulder") == OPC_ROCK);
    CHECK(outpost_prop_class("scenery\\trees\\tree_leafy_stump\\tree_leafy_stump") == OPC_NATURE);
    CHECK(outpost_prop_class("scenery\\h_barricade_large\\h_barricade_large") == OPC_WALL);
    CHECK(outpost_prop_class("levels\\b40\\scenery\\b40_metal_tall\\b40_metal_tall") == OPC_PILLAR);
    CHECK(outpost_prop_class("levels\\a10\\devices\\h oxy tank\\h oxy tank") == OPC_PILLAR);
    CHECK(outpost_prop_class("scenery\\c_field_generator\\c_field_generator") == OPC_TECH);
    CHECK(outpost_prop_class("scenery\\c_storage\\c_storage") == OPC_CRATE);

    /* lookup: the six names, nothing else */
    static const char *names[6] = { "LANDFALL", "SALT PAN", "KESTREL YARD", "VARGA RING", "LOW CAIRN", "DEAD LIGHT" };
    for (int i = 0; i < 6; i++) CHECK(outpost_props_profile(names[i]) != NULL);
    CHECK(!outpost_props_profile("PURGATORY") && !outpost_props_profile("TERMINUS") && !outpost_props_profile("HIGH GROUND") && !outpost_props_profile(NULL));
    CHECK(OUTPOST_PROP_PROFILES == 6);
    for (unsigned i = 0; i < OUTPOST_PROP_PROFILES; i++) CHECK(outpost_prop_profiles[i].posts <= FF_COVER_POSTS_MAX && outpost_prop_profiles[i].share > 0);

    /* no profile: the FIREFIGHT mix, unchanged (compare this checksum with the build before this patch) */
    {
        stat_t a = run(NULL, d40, 7, 20), b = run("PURGATORY", d40, 7, 20);
        CHECK(a.props == b.props && a.cover == b.cover);
        unsigned long sum = 0;
        for (int c = 0; c < OPC_N; c++) sum = sum * 131 + a.cls[c];
        printf("unprofiled d40 x20: %u props, %u cover, checksum %lu\n", a.props, a.cover, sum);
        CHECK(a.props == 345u && a.cover == 220u);   /* SH4ZAM 60eda9e's atan2f turns each prop a little differently (F-SYNC-SH4DER-PVR-3; 351 / 222 with v0.10.0's); b2 (2026-10-26): the drawn triangle budget FF_PROP_TRIS and the body's gap FF_PROP_GAP thin this table (791 / 381 before: HEAD 784d83c + 4f93c00) */
    }

    /* per arena, per host: the mix goes where the plan says */
    stat_t base[3], r[6][3];
    const row_t *hosts[3] = { d40, b30, c40 };
    const unsigned hn[3] = { 7, 7, 8 };
    for (int h = 0; h < 3; h++) base[h] = run(NULL, hosts[h], hn[h], 40);
    for (int a = 0; a < 6; a++)
        for (int h = 0; h < 3; h++) {
            r[a][h] = run(names[a], hosts[h], hn[h], 40);
            printf("%-13s host %d: %5.1f props, %4.1f cover, crate %3u wall %3u pillar %3u rock %3u nature %3u tech %3u (FIREFIGHT mix %5.1f props)\n", names[a], h, r[a][h].props / 40.0, r[a][h].cover / 40.0,
                   r[a][h].cls[0], r[a][h].cls[1], r[a][h].cls[2], r[a][h].cls[3], r[a][h].cls[4], r[a][h].cls[5], base[h].props / 40.0);
            CHECK(r[a][h].props > 0);   /* never an empty arena */
        }
    for (int h = 0; h < 3; h++) {
        CHECK(r[1][h].props * 2 < base[h].props);                        /* SALT PAN: sparse, long sight lines (b2: base is budget-capped now, x3 -> x2) */
        for (int a = 0; a < 6; a++) CHECK(a == 1 || r[1][h].props < r[a][h].props);   /* ... the sparsest of all */
        CHECK(r[2][h].tris * 10u >= 9u * FF_PROP_TRIS * 40u);            /* KESTREL YARD: dense, b2: as dense as the drawn triangle budget lets it (90 % of FF_PROP_TRIS or more) */
        CHECK(r[0][h].props < base[h].props);                            /* LANDFALL: few */
        CHECK(r[2][h].cls[OPC_ROCK] == 0 && r[2][h].cls[OPC_NATURE] == 0);   /* KESTREL YARD: walls and crates, no rocks */
    }
    CHECK(r[4][1].cls[OPC_ROCK] * 2 > r[4][1].props);                    /* LOW CAIRN on b30: more than half rocks */
    CHECK(r[3][2].cls[OPC_PILLAR] * 3 > r[3][2].props);                  /* VARGA RING on c40: a third or more pillars */
    CHECK(r[2][0].cls[OPC_WALL] * 2 > r[2][0].props);                    /* KESTREL YARD on d40: mostly barricades */
    CHECK(r[4][0].props > 0 && r[4][0].cls[OPC_ROCK] == 0);              /* LOW CAIRN on d40 (no rocks there): falls back to something, not empty */
    for (int a = 0; a < 6; a++) for (int h = 0; h < 3; h++) CHECK(r[a][h].cover > 0);   /* cover posts remain on every arena and host */

    /* determinism */
    {
        stat_t x = run("DEAD LIGHT", c40, 8, 5), y = run("DEAD LIGHT", c40, 8, 5);
        CHECK(!memcmp(&x, &y, sizeof(x)));
    }
    printf(failures ? "outpost_props_test: FAILED\n" : "outpost_props_test: ok\n");
    return failures != 0;
}
