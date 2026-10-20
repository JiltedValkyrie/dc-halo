/* Host test of src/placement_lod.h: the per-instance detail rule draw_models applies to every model (user decision C). */
#include <stdio.h>
#include <stdlib.h>
#include "placement_lod.h"

static int failures;
#define CHECK(cond) do { if (!(cond)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #cond); failures++; } } while (0)

static int run(int mode, int lod, int exempt, int character, int auto_low, int list_full) {
    placement_lod_in_t in = { .mode = mode, .lod = lod, .exempt = exempt, .character = character, .auto_low = auto_low,
                              .list_full = list_full };
    return placement_lod_mode(&in);
}

int main(void) {
    const int modes[] = { IMPOSTOR_DRAW_NEAR, IMPOSTOR_DRAW_FAR, IMPOSTOR_DRAW_CARD, IMPOSTOR_DRAW_NONE };
    /* AUTO is exactly the old character LOD rule: only a character's near mesh is lowered, and only when its rule fires */
    for (int m = 0; m < 4; m++)
        for (int ch = 0; ch < 2; ch++)
            for (int low = 0; low < 2; low++)
                for (int full = 0; full < 2; full++) {
                    int want = modes[m] == IMPOSTOR_DRAW_NEAR && ch && low ? IMPOSTOR_DRAW_FAR : modes[m];
                    CHECK(run(modes[m], PLOD_AUTO, 0, ch, low, full) == want);
                    CHECK(run(modes[m], 3, 0, ch, low, full) == want);          /* an unknown code reads as auto */
                }
    /* LOW: every non-hero model, characters or not, draws its far mesh; cards and drops stay */
    for (int ch = 0; ch < 2; ch++) {
        CHECK(run(IMPOSTOR_DRAW_NEAR, PLOD_LOW, 0, ch, 0, 0) == IMPOSTOR_DRAW_FAR);
        CHECK(run(IMPOSTOR_DRAW_FAR, PLOD_LOW, 0, ch, 0, 0) == IMPOSTOR_DRAW_FAR);
        CHECK(run(IMPOSTOR_DRAW_CARD, PLOD_LOW, 0, ch, 0, 0) == IMPOSTOR_DRAW_CARD);
        CHECK(run(IMPOSTOR_DRAW_NONE, PLOD_LOW, 0, ch, 0, 0) == IMPOSTOR_DRAW_NONE);
    }
    /* HIGH: never lowered by the size / pressure / character rules while the list has room; a spent object share still wins */
    for (int ch = 0; ch < 2; ch++)
        for (int low = 0; low < 2; low++) {
            CHECK(run(IMPOSTOR_DRAW_NEAR, PLOD_HIGH, 0, ch, low, 0) == IMPOSTOR_DRAW_NEAR);
            CHECK(run(IMPOSTOR_DRAW_FAR, PLOD_HIGH, 0, ch, low, 0) == IMPOSTOR_DRAW_NEAR);
            CHECK(run(IMPOSTOR_DRAW_FAR, PLOD_HIGH, 0, ch, low, 1) == IMPOSTOR_DRAW_FAR);   /* the cap, like keep_far */
            CHECK(run(IMPOSTOR_DRAW_CARD, PLOD_HIGH, 0, ch, low, 0) == IMPOSTOR_DRAW_CARD);
            CHECK(run(IMPOSTOR_DRAW_NONE, PLOD_HIGH, 0, ch, low, 0) == IMPOSTOR_DRAW_NONE);
        }
    /* heroes and cinematic movie stars: nothing changes, whatever the choice */
    for (int m = 0; m < 4; m++)
        for (int lod = 0; lod < 3; lod++)
            for (int ch = 0; ch < 2; ch++)
                CHECK(run(modes[m], lod, 1, ch, 1, 0) == modes[m]);
    if (failures) return 1;
    printf("placement lod ok\n");
    return 0;
}
