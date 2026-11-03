#include <assert.h>
#include <stdio.h>
#include "spawn_cap.h"

int main(void) {
    unsigned made = 0, n = 0;
    int waiting = 0;
    for (int i = 0; i < 22; i++) n += (unsigned)spawn_cap_allow(1, 0, &made, &waiting);
    assert(n == SPAWN_CAP_UNITS && waiting);   /* the hard cap */
    made = 0; waiting = 0; n = 0;
    for (int i = 0; i < 22; i++) n += (unsigned)spawn_cap_allow(0, 0, &made, &waiting);
    assert(n == 22 && !waiting);   /* a load */
    made = 0; waiting = 0; n = 0;
    for (int i = 0; i < 22; i++) n += (unsigned)spawn_cap_allow(1, 1, &made, &waiting);
    assert(n == 22 && !waiting && made == 0);   /* riders, runtime rows, a record */
    unsigned refreshes = 0, left = 22;   /* nothing is dropped */
    while (left) { made = 0; waiting = 0; for (unsigned i = left; i-- > 0;) if (spawn_cap_allow(1, 0, &made, &waiting)) left--; refreshes++; }
    assert(refreshes == 11);
    puts("ok");
    return 0;
}
