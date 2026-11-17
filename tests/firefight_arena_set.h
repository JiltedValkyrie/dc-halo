/* Host test helper (OUTPOST M2): the whole arena set the tests walk. The 4 free-play pieces are resident rows (src/firefight_arenas.h); the 19 Halo CE contract pieces are NOT rows, they are
 * read from tools/assets/outpost_arenas/<map>.bin the way a run reads one (src/firefight_arena_file.h ffaf_load). ffas_init() fills ffas_list with the rows, then every piece the files
 * hold in contract order. DCE_ARENAS_DIR names the directory (tests/test_firefight.py sets it; the default is for a run from the repo root). */
#ifndef DCE_TEST_FIREFIGHT_ARENA_SET_H
#define DCE_TEST_FIREFIGHT_ARENA_SET_H

#include <stdlib.h>
#include "firefight_arenas.h"
#include "firefight_arena_file.h"

#define FFAS_MAX (FF_BSP_ARENA_COUNT + FFAF_CONTRACTS)
static ffaf_piece_t ffas_piece[FFAF_CONTRACTS];
static const ff_bsp_arena_t *ffas_list[FFAS_MAX];
static unsigned ffas_n, ffas_loaded;

static void ffas_init(void) {
    static const char *const maps[] = { "a10", "a30", "a50", "b30", "b40", "c10", "c20", "c40", "d20", "d40" };
    const char *dir = getenv("DCE_ARENAS_DIR");
    if (!dir) dir = "tools/assets/outpost_arenas";
    ffas_n = ffas_loaded = 0;
    for (unsigned i = 0; i < FF_BSP_ARENA_COUNT; i++) ffas_list[ffas_n++] = &ff_bsp_arenas[i];
    for (int contract = 1; contract <= FFAF_CONTRACTS; contract++) {
        int resident = 0;   /* #413: a resident ARENA row with a contract number (LANDFALL 9, HIGH GROUND 10, ICEFALL 20, WHITEOUT 21) has a record in the file only for its walk graph (ff_nav_resident): not a piece */
        for (unsigned i = 0; i < FF_BSP_ARENA_COUNT; i++) if (ff_bsp_arenas[i].contract == (unsigned)contract) resident = 1;
        if (resident) continue;
        for (unsigned m = 0; m < sizeof(maps) / sizeof(maps[0]); m++) {
            char path[256];
            snprintf(path, sizeof(path), "%s/%s.bin", dir, maps[m]);
            if (ffaf_load(path, contract, &ffas_piece[ffas_loaded]) != FFAF_OK) continue;
            ffas_list[ffas_n++] = &ffas_piece[ffas_loaded++].arena;
            break;
        }
    }
}

#endif
