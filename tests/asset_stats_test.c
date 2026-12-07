/* Host test for src/asset_stats.h, the ASSETS debug tier's table (docs/archive/build/PROFILING.md "ASSETS"). */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "asset_stats.h"

static void name_is(const char *path, uint32_t tag, const char *want) {
    char out[ASSET_CODENAME + 4];
    asset_codename(path, tag, out, sizeof(out));
    if (strcmp(out, want)) { printf("codename of %s: got '%s', want '%s'\n", path ? path : "(null)", out, want); assert(0); }
}

int main(void) {
    /* codenames: the last path component, a short one (fp) with its folder, cut to 13 characters */
    name_is("levels\\a10\\devices\\h oxy tank\\h oxy tank", 149, "h oxy tank");
    name_is("scenery\\trees\\tree_pine\\tree_pine", 1, "tree_pine");
    name_is("weapons\\assault rifle\\fp\\fp", 2, "assault ri/fp");         /* the folder is cut to fit "/fp" into 13, never the component */
    name_is("weapons\\pistol\\fp\\fp", 3, "pistol/fp");
    name_is("weapons\\needler\\fp", 4, "needler/fp");
    name_is("vehicles\\warthog\\warthog", 5, "warthog");
    name_is("characters\\custom\\H2_Cortana", 6, "H2_Cortana");
    name_is("scenery\\vehicles\\lifepod_crashed\\lifepod_crashed", 7, "lifepod_crash");
    name_is("a/b/c/d/e/the long model name", 8, "the long mode");
    name_is("plain", 9, "plain");
    name_is("fp", 10, "fp");                                                  /* nothing to put in front */
    name_is(NULL, 11, "#11");
    name_is("", 12, "#12");

    asset_stats_t s;
    asset_stats_clear(&s);
    asset_stats_part(&s, 10, 100, 60);
    asset_stats_part(&s, 20, 500, 300);
    asset_stats_part(&s, 10, 50, 30);          /* a second part (or pass) of the same model adds up */
    asset_stats_part(&s, 30, 9, 3);
    assert(s.n == 3 && s.total_verts == 659 && s.total_tris == 393);
    assert(asset_stats_find(&s, 10)->verts == 150 && asset_stats_find(&s, 10)->tris == 90);
    asset_stats_instance(&s, 10, 0);
    asset_stats_instance(&s, 10, 1);
    asset_stats_instance(&s, 20, 1);
    asset_stats_instance(&s, 99, 1);           /* not in the table: nothing happens */
    assert(asset_stats_find(&s, 10)->inst == 2 && asset_stats_find(&s, 10)->far_inst == 1);
    asset_stats_t before = s;
    asset_stats_instance(&s, 99, 0);
    assert(!memcmp(&before, &s, sizeof(s)));

    asset_stat_t sorted[ASSET_STATS_ROWS];
    assert(asset_stats_sorted(&s, sorted) == 3);
    assert(sorted[0].tag == 20 && sorted[1].tag == 10 && sorted[2].tag == 30);   /* vertices (every pass), most first */
    asset_stats_clear(&s);
    asset_stats_part(&s, 5, 7, 10); asset_stats_part(&s, 4, 7, 10); asset_stats_part(&s, 6, 7, 11);
    asset_stats_sorted(&s, sorted);
    assert(sorted[0].tag == 6 && sorted[1].tag == 4 && sorted[2].tag == 5);      /* ties: triangles, then the lower tag first */
    asset_stats_clear(&s);
    asset_stats_part(&s, 7, 10, 90); asset_stats_part(&s, 8, 20, 1);
    asset_stats_sorted(&s, sorted);
    assert(sorted[0].tag == 8 && sorted[1].tag == 7);                              /* vertices beat triangles */
    assert(asset_stats_part(&s, 7, 1, 1) == asset_stats_find(&s, 7));             /* the row comes back, so the caller can mark its pass */

    /* the table fills up: later models are summed in over_*, the frame totals stay whole */
    asset_stats_clear(&s);
    uint32_t verts = 0, tris = 0;
    for (uint32_t tag = 1; tag <= ASSET_STATS_ROWS + 5; tag++) {
        asset_stats_part(&s, tag, tag * 3, tag);
        verts += tag * 3; tris += tag;
    }
    assert(s.n == ASSET_STATS_ROWS && s.total_verts == verts && s.total_tris == tris);
    assert(s.over_verts == (ASSET_STATS_ROWS + 1 + ASSET_STATS_ROWS + 5) * 5 / 2 * 3 && s.over_tris == (ASSET_STATS_ROWS + 1 + ASSET_STATS_ROWS + 5) * 5 / 2);
    asset_stats_part(&s, 3, 1, 1);             /* a model already in the table still adds to its own row when the table is full */
    assert(asset_stats_find(&s, 3)->tris == 4);
    assert(asset_stats_sorted(&s, sorted) == ASSET_STATS_ROWS);
    for (unsigned i = 1; i < ASSET_STATS_ROWS; i++) assert(sorted[i - 1].verts >= sorted[i].verts);
    assert(asset_stats_part(&s, 9999, 1, 1) == NULL);                              /* a model past the full table has no row */

    /* cells: fixed width, near / far / both flag, k units */
    asset_stat_t r = { .tag = 1, .verts = 4412, .tris = 2950, .inst = 59, .far_inst = 0 };
    char cell[ASSET_CELL_WIDTH + 8];
    asset_cell(cell, sizeof(cell), &r, "h oxy tank");
    assert(!strcmp(cell, "h oxy tank     59x  4412v 2950t        ") && strlen(cell) == ASSET_CELL_WIDTH);   /* no pass marked: blank letters */
    r.passes = ASSET_PASS_BASE | ASSET_PASS_DETAIL | ASSET_PASS_MATCAP; asset_cell(cell, sizeof(cell), &r, "h oxy tank");
    assert(!strcmp(cell, "h oxy tank     59x  4412v 2950t BDM    ") && strlen(cell) == ASSET_CELL_WIDTH);
    r.passes = 0x3ffu; asset_cell(cell, sizeof(cell), &r, "h oxy tank");
    assert(!strcmp(cell + 32, "BAIGDR+") && strlen(cell) == ASSET_CELL_WIDTH);  /* all ten: six letters, then '+' */
    r.passes = 0;
    r.far_inst = 59; asset_cell(cell, sizeof(cell), &r, "h oxy tank");
    assert(cell[18] == 'f' && strlen(cell) == ASSET_CELL_WIDTH);
    r.far_inst = 3; r.verts = 12345; r.tris = 123456; asset_cell(cell, sizeof(cell), &r, "h oxy tank");
    assert(cell[18] == '~' && strstr(cell, "12.3kv") && strstr(cell, "123kt") && strlen(cell) == ASSET_CELL_WIDTH);
    r.inst = 0; r.far_inst = 0; asset_cell(cell, sizeof(cell), &r, "pistol/fp");
    assert(strstr(cell, "  -x ") && strlen(cell) == ASSET_CELL_WIDTH);                  /* no placement (the first person weapon) */
    printf("asset_stats_test: ok\n");
    return 0;
}
