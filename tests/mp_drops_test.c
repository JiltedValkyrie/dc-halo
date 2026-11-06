/* src/mp_drops.h: unique ids, 900 tick life, oldest makes room. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "mp_drops.h"
#define CHECK(c) do { if (!(c)) { fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); exit(1); } } while (0)
int main(void) {
    mp_drops_t d; uint32_t ev;
    memset(&d, 0, sizeof d);
    const uint32_t a = mp_drops_add(&d, 100, &ev); CHECK(!ev);
    const uint32_t b = mp_drops_add(&d, 200, &ev); CHECK(!ev && a != b);
    CHECK(mp_drops_expired(&d, 999) == 0);          /* 899 ticks */
    CHECK(mp_drops_expired(&d, 1000) == a);         /* 900 */
    CHECK(mp_drops_expired(&d, 1000) == 0);         /* the next is younger */
    CHECK(mp_drops_expired(&d, 1100) == b && d.count == 0);
    CHECK(mp_drops_expired(&d, 5000) == 0);
    uint32_t first = 0, last = 0;
    for (unsigned k = 0; k < MP_DROPS_MAX; k++) { last = mp_drops_add(&d, 5000, &ev); CHECK(!ev); if (!k) first = last; }
    const uint32_t over = mp_drops_add(&d, 5001, &ev);
    CHECK(ev == first && d.count == MP_DROPS_MAX && over != last);
    /* the clock wraps */
    memset(&d, 0, sizeof d);
    const uint32_t w = mp_drops_add(&d, 0xFFFFFFF0u, &ev);
    CHECK(mp_drops_expired(&d, 0x10u) == 0);
    CHECK(mp_drops_expired(&d, 0xFFFFFFF0u + MP_DROP_TICKS) == w);
    CHECK(mp_drop_worth(0, 1, 0, 0.0f) && mp_drop_worth(0, 0, 5, 0.0f) && !mp_drop_worth(0, 0, 0, 0.0f));
    CHECK(mp_drop_worth(1, 0, 0, 0.5f) && !mp_drop_worth(1, 0, 0, 1.0f));
    puts("mp_drops: 0 failures");
    return 0;
}
