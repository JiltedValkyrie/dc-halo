/* #265 diag (src/xxfar_band.h): band edges, the per-second maximum, one row a second, silent while empty, the row cap. Exit 1 on a failed check. */
#include <stdio.h>
#include <string.h>
#include "xxfar_band.h"

int main(void) {
    int fails = 0;
    if (xband_of(15.9f * 15.9f) != -1 || xband_of(16.0f * 16.0f) != 0 || xband_of(54.9f * 54.9f) != 0 || xband_of(55.0f * 55.0f) != 1 || xband_of(79.9f * 79.9f) != 1 || xband_of(80.0f * 80.0f) != 2) { printf("FAIL: band edges\n"); fails++; }
    xband_t x; memset(&x, 0, sizeof x);
    unsigned rows = 0;
    for (unsigned f = 0; f < XBAND_FRAMES; f++) {   /* one second: 3 in 16-55 on frame 3 only, 2 in 55-80 (1 xxfar) every frame */
        if (f == 3) for (int i = 0; i < 3; i++) xband_count(&x, 30.0f * 30.0f, 0);
        xband_count(&x, 60.0f * 60.0f, 1); xband_count(&x, 70.0f * 70.0f, 0);
        xband_count(&x, 5.0f * 5.0f, 0);   /* under 16 wu: not counted */
        if (xband_frame(&x)) {
            rows++;
            if (x.max[0] != 3 || x.max[1] != 2 || x.max_sx[1] != 1 || x.max[2] != 0) { printf("FAIL: maxima %u %u %u sx %u\n", x.max[0], x.max[1], x.max[2], x.max_sx[1]); fails++; }
            xband_sent(&x);
        }
    }
    if (rows != 1) { printf("FAIL: %u rows in a second\n", rows); fails++; }
    for (unsigned f = 0; f < XBAND_FRAMES * 3; f++) if (xband_frame(&x)) { printf("FAIL: a row while empty\n"); fails++; }
    unsigned total = 1;
    for (unsigned s = 0; s < XBAND_ROWS * 2; s++)
        for (unsigned f = 0; f < XBAND_FRAMES; f++) { xband_count(&x, 100.0f * 100.0f, 0); if (xband_frame(&x)) { total++; xband_sent(&x); } }
    printf("rows %u (cap %u)\n", total, XBAND_ROWS);
    if (total != XBAND_ROWS) { printf("FAIL: the cap\n"); fails++; }
    printf("%d fails\n", fails);
    return fails ? 1 : 0;
}
