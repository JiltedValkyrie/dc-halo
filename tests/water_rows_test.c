/* WATER RIPPLES: the packed rows of a water material's second detail layer (water_rows.h). */
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include "water_rows.h"

static int near(float a, float b) { return fabsf(a - b) < 0.01f; }

int main(void) {
    water_rows_t r;
    /* an older bake's empty layer: DETAIL_NONE, func 0: no rows */
    uint32_t none[5] = { 0xFFFFFFFFu, 0, 0, 0, 0 };
    assert(!water_rows_read(none, &r));
    /* a real layer keeps its tag: never read as rows, whatever func says */
    uint32_t real[5] = { 12u, 0, 0, 0, WATER_ROWS_FLAG };
    assert(!water_rows_read(real, &r));
    /* bit 30 is LMLAYER_FLAG, a different bit: never rows */
    uint32_t lm[5] = { 0xFFFFFFFFu, 0, 0, 0, 0x40000000u };
    assert(!water_rows_read(lm, &r));
    /* river_fronta rows 1 + 2: angles 120 and 30 degrees, speeds .01 .05, offsets (0, .5) (.5, 0), repeats 1 1, weights .4 .6 */
    uint32_t pack[5] = { 0xFFFFFFFFu, (21845u << 16) | 100u, (5461u << 16) | 500u, (128u << 8) | (128u << 16), WATER_ROWS_FLAG | (102u << 8) | (1u << 4) | 1u };
    assert(water_rows_read(pack, &r));
    assert(near(r.row[0].angle, 2.094f) && near(r.row[0].speed, 0.01f) && near(r.row[0].off_u, 0.0f) && near(r.row[0].off_v, 0.5f) && near(r.row[0].repeats, 1.0f));
    assert(near(r.row[1].angle, 0.524f) && near(r.row[1].speed, 0.05f) && near(r.row[1].off_u, 0.5f) && near(r.row[1].off_v, 0.0f));
    assert(near(r.weight0, 0.4f));
    /* strength 0: row 0 alone (the option never sends it, first step 25 %); top: the weights */
    assert(near(water_row_weight(&r, 0, 0.0f), 1.0f) && near(water_row_weight(&r, 1, 0.0f), 0.0f));
    assert(near(water_row_weight(&r, 0, 1.0f), 0.4f) && near(water_row_weight(&r, 1, 1.0f), 0.6f));
    /* weight0 255: row 1 share 0, level.c draws no pass for it */
    uint32_t only[5] = { 0xFFFFFFFFu, 0, 0, 0, WATER_ROWS_FLAG | (255u << 8) };
    assert(water_rows_read(only, &r) && water_row_weight(&r, 1, 1.0f) == 0.0f);
    puts("water_rows ok");
    return 0;
}
